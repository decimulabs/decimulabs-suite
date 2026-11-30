#pragma once

// Motor de DecimuLabs Rivet (nombre de trabajo): reverb de PLACA y de RESORTE.
//  - PLACA: la topología de "tanque en figura de ocho" publicada por Jon Dattorro (J. Audio Eng. Soc., 1997):
//    cuatro difusores de entrada y dos ramas con allpass modulado, retardos, amortiguación y realimentación cruzada.
//  - RESORTE: tres resortes, cada uno un lazo de realimentación con una cascada de allpasses "estirados" (lo que da
//    el chirrido descendente característico, el "boing"), un pasa-bajos que limita el ancho de banda como en un
//    resorte real y un retardo (la longitud/tensión del resorte).
// Solo biblioteca estándar: se prueba sin JUCE en tests/RivetDspTest.cpp. Sin latencia (salvo el PREDELAY).
// Tiempo real: toda la memoria se reserva en prepare().

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace rivet
{
    constexpr double kPi = 3.14159265358979323846;

    enum class Mode { plate = 0, spring = 1 };

    struct Params
    {
        Mode mode = Mode::plate;
        float decay = 50.0f;       // 0..100 %
        float predelayMs = 10.0f;  // 0..250
        float size = 50.0f;        // PLACA: tamaño; RESORTE: tensión (largo del resorte) 0..100 %
        float tone = 60.0f;        // 0 oscuro .. 100 brillante
        float character = 40.0f;   // PLACA: modulación; RESORTE: "drip" (cuánto chirría) 0..100 %
        float lowCutHz = 80.0f;    // pasa-altos de la entrada a la reverb
        float width = 100.0f;      // 0 mono .. 100 normal .. 150 extra ancho
        float mix = 30.0f;         // %
    };

    // ---------- piezas ----------

    class DelayLine
    {
    public:
        void prepare(int maxSamples)
        {
            size = 1;
            while (size < maxSamples + 4) size <<= 1;
            buf.assign((size_t) size, 0.0f);
            mask = size - 1;
            pos = 0;
        }
        void clear() { std::fill(buf.begin(), buf.end(), 0.0f); pos = 0; }
        void push(float x) { buf[(size_t) pos] = x; pos = (pos + 1) & mask; }
        // d = 1 devuelve la última muestra escrita
        float tap(int d) const { return buf[(size_t) ((pos - d) & mask)]; }
        float tapFrac(float d) const
        {
            const int i = (int) d;
            const float f = d - (float) i;
            return tap(i) + f * (tap(i + 1) - tap(i));
        }

    private:
        std::vector<float> buf;
        int size = 1, mask = 0, pos = 0;
    };

    // Allpass de Schroeder con su línea interna (para poder leer "taps" de adentro, como en Dattorro).
    struct Allpass
    {
        DelayLine line;
        float length = 1.0f;
        float g = 0.5f;
        void prepare(int maxSamples) { line.prepare(maxSamples); }
        void clear() { line.clear(); }
        float process(float x, float modOffset = 0.0f)
        {
            const float d = std::max(1.0f, length + modOffset);
            const float delayed = line.tapFrac(d);
            const float v = x - g * delayed;
            line.push(v);
            return delayed + g * v;
        }
    };

    struct OnePole   // pasa-bajos de un polo: y += (1 - d) (x - y)
    {
        float d = 0.0f, y = 0.0f;
        float process(float x) { y += (1.0f - d) * (x - y); return y; }
    };

    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float process(float xf)
        {
            const double x = xf, y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return (float) y;
        }
        void clear() { z1 = z2 = 0.0; }
        void setLowpass(double fs, double f, double q) { set(fs, f, q, true); }
        void setHighpass(double fs, double f, double q) { set(fs, f, q, false); }

    private:
        void set(double fs, double f, double q, bool low)
        {
            f = std::clamp(f, 10.0, fs * 0.45);
            const double w = 2.0 * kPi * f / fs, c = std::cos(w), s = std::sin(w), alpha = s / (2.0 * q);
            const double a0 = 1.0 + alpha;
            if (low) { b0 = (1.0 - c) * 0.5 / a0; b1 = (1.0 - c) / a0; b2 = b0; }
            else { b0 = (1.0 + c) * 0.5 / a0; b1 = -(1.0 + c) / a0; b2 = b0; }
            a1 = -2.0 * c / a0;
            a2 = (1.0 - alpha) / a0;
        }
    };

    // ---------- PLACA (Dattorro) ----------

    class Plate
    {
    public:
        void prepare(double fs)
        {
            sampleRate = fs;
            const double k = fs / 29761.0 * 1.6;   // escala máxima (SIZE 100 %)
            auto mx = [k](int n) { return (int) std::ceil(n * k) + 40; };
            const int inLens[4] = { 142, 107, 379, 277 };
            for (int i = 0; i < 4; ++i) inAp[i].prepare(mx(inLens[i]));
            apL1.prepare(mx(672 + 32)); dlL1.prepare(mx(4453)); apL2.prepare(mx(1800)); dlL2.prepare(mx(3720));
            apR1.prepare(mx(908 + 32)); dlR1.prepare(mx(4217)); apR2.prepare(mx(2656)); dlR2.prepare(mx(3163));
            clear();
        }

        void clear()
        {
            for (auto& a : inAp) a.clear();
            apL1.clear(); dlL1.clear(); apL2.clear(); dlL2.clear();
            apR1.clear(); dlR1.clear(); apR2.clear(); dlR2.clear();
            bandwidth.y = dampL.y = dampR.y = 0.0f;
            fbL = fbR = 0.0f;
            lfoPhase = 0.0;
        }

        /** decayGain 0..1, size 0.5..1.6 (escala de los retardos), damping 0..1, modDepth en muestras a 29.7 kHz */
        void set(float decayGain, float sizeScale, float damping, float modDepth)
        {
            decay = decayGain;
            const double k = sampleRate / 29761.0 * sizeScale;
            scale = (float) (sampleRate / 29761.0);
            const int inLens[4] = { 142, 107, 379, 277 };
            const float inG[4] = { 0.75f, 0.75f, 0.625f, 0.625f };
            for (int i = 0; i < 4; ++i) { inAp[i].length = (float) (inLens[i] * k); inAp[i].g = inG[i]; }
            apL1.length = (float) (672 * k); apL1.g = -0.70f;
            apR1.length = (float) (908 * k); apR1.g = -0.70f;
            apL2.length = (float) (1800 * k); apL2.g = 0.50f;
            apR2.length = (float) (2656 * k); apR2.g = 0.50f;
            lenL1 = (int) (4453 * k); lenL2 = (int) (3720 * k);
            lenR1 = (int) (4217 * k); lenR2 = (int) (3163 * k);
            tapK = (float) k;
            dampL.d = dampR.d = damping;
            bandwidth.d = 0.0005f;
            modAmount = modDepth * scale;
            lfoInc = 2.0 * kPi * 0.9 / sampleRate;
        }

        /** Tiempo aproximado de una vuelta del tanque (para calcular el RT60 a mostrar). */
        double loopSeconds() const { return (672.0 + 4453.0 + 1800.0 + 3720.0) * tapK / sampleRate; }

        void process(float in, float& outL, float& outR)
        {
            float x = bandwidth.process(in);
            for (auto& a : inAp) x = a.process(x);

            lfoPhase += lfoInc;
            if (lfoPhase > 2.0 * kPi) lfoPhase -= 2.0 * kPi;
            const float mod = (float) std::sin(lfoPhase) * modAmount;

            // rama izquierda
            float l = x + decay * fbR;
            l = apL1.process(l, mod);
            dlL1.push(l);
            l = dampL.process(dlL1.tap(lenL1)) * decay;
            l = apL2.process(l);
            dlL2.push(l);
            const float endL = dlL2.tap(lenL2);

            // rama derecha
            float r = x + decay * fbL;
            r = apR1.process(r, -mod);
            dlR1.push(r);
            r = dampR.process(dlR1.tap(lenR1)) * decay;
            r = apR2.process(r);
            dlR2.push(r);
            const float endR = dlR2.tap(lenR2);

            fbL = endL;
            fbR = endR;

            auto t = [this](int n) { return std::max(1, (int) (n * tapK)); };
            outL = 0.6f * (dlR1.tap(t(266)) + dlR1.tap(t(2974)) - apR2.line.tap(t(1913)) + dlR2.tap(t(1996))
                           - dlL1.tap(t(1990)) - apL2.line.tap(t(187)) - dlL2.tap(t(1066)));
            outR = 0.6f * (dlL1.tap(t(353)) + dlL1.tap(t(3627)) - apL2.line.tap(t(1228)) + dlL2.tap(t(2673))
                           - dlR1.tap(t(2111)) - apR2.line.tap(t(335)) - dlR2.tap(t(121)));
        }

    private:
        double sampleRate = 48000.0;
        std::array<Allpass, 4> inAp;
        Allpass apL1, apL2, apR1, apR2;
        DelayLine dlL1, dlL2, dlR1, dlR2;
        int lenL1 = 1, lenL2 = 1, lenR1 = 1, lenR2 = 1;
        OnePole bandwidth, dampL, dampR;
        float decay = 0.5f, fbL = 0.0f, fbR = 0.0f, tapK = 1.0f, scale = 1.0f, modAmount = 0.0f;
        double lfoPhase = 0.0, lfoInc = 0.0;
    };

    // ---------- RESORTE ----------

    // Allpass de primer orden "estirado": H(z) = (a + z^-K) / (1 + a z^-K). En cascada da la dispersión del resorte.
    class StretchedAllpassChain
    {
    public:
        static constexpr int maxStages = 80;
        static constexpr int maxK = 16;

        void prepare() { clear(); }
        void clear() { for (auto& s : xs) s.fill(0.0f); for (auto& s : ys) s.fill(0.0f); pos = 0; }
        void set(int stagesIn, int kIn, float aIn) { stages = std::clamp(stagesIn, 1, maxStages); k = std::clamp(kIn, 1, maxK - 1); a = aIn; }

        float process(float x)
        {
            const int rd = (pos - k + maxK) % maxK;
            for (int s = 0; s < stages; ++s)
            {
                auto& xb = xs[(size_t) s];
                auto& yb = ys[(size_t) s];
                const float y = a * x + xb[(size_t) rd] - a * yb[(size_t) rd];
                xb[(size_t) pos] = x;
                yb[(size_t) pos] = y;
                x = y;
            }
            pos = (pos + 1) % maxK;
            return x;
        }

    private:
        std::array<std::array<float, maxK>, maxStages> xs {}, ys {};
        int stages = 60, k = 5, pos = 0;
        float a = 0.6f;
    };

    class Spring
    {
    public:
        void prepare(double fs, double maxDelaySeconds)
        {
            sampleRate = fs;
            line.prepare((int) std::ceil(maxDelaySeconds * fs) + 8);
            chain.prepare();
            clear();
        }
        void clear() { line.clear(); chain.clear(); lp1.clear(); lp2.clear(); hp.clear(); fb = 0.0f; }

        void set(double delaySeconds, float feedback, float drip, float toneHz)
        {
            delay = std::max(2, (int) std::lround(delaySeconds * sampleRate));
            g = feedback;
            // K estira la dispersión: la transición del chirrido queda cerca de fs / (2K) (~4.5 kHz)
            const int K = std::clamp((int) std::lround(sampleRate / (2.0 * 4500.0)), 1, StretchedAllpassChain::maxK - 1);
            chain.set(80, K, drip);
            lp1.setLowpass(sampleRate, toneHz, 0.707);
            lp2.setLowpass(sampleRate, toneHz * 1.3, 0.6);
            hp.setHighpass(sampleRate, 90.0, 0.707);
        }

        float process(float x)
        {
            float v = x + g * fb;
            v = chain.process(v);
            v = lp2.process(lp1.process(v));
            v = hp.process(v);
            line.push(v);
            fb = line.tap(delay);
            return fb;
        }

        double loopSeconds() const { return (double) delay / sampleRate; }

    private:
        double sampleRate = 48000.0;
        DelayLine line;
        StretchedAllpassChain chain;
        Biquad lp1, lp2, hp;
        int delay = 2000;
        float g = 0.7f, fb = 0.0f;
    };

    class SpringTank
    {
    public:
        static constexpr double baseDelays[3] = { 0.0361, 0.0413, 0.0467 };

        void prepare(double fs)
        {
            sampleRate = fs;
            for (auto& s : springs) s.prepare(fs, 0.0467 * 1.8);
            clear();
        }
        void clear() { for (auto& s : springs) s.clear(); }

        /** tension 0..1 (más tensión = resorte más corto), rt60 en segundos, drip 0..1, tono en Hz */
        void set(float tension, double rt60, float drip, float toneHz)
        {
            const double lenScale = 1.7 - 1.1 * tension;   // 1.7 (flojo, largo) .. 0.6 (tenso, corto)
            const float a = 0.05f + 0.55f * drip;   // 0.05: casi sin dispersión; 0.6: chirrido máximo cerca de 4 kHz
            for (int i = 0; i < 3; ++i)
            {
                const double d = baseDelays[i] * lenScale;
                const float fb = (float) std::pow(10.0, -3.0 * d / std::max(0.05, rt60));
                springs[(size_t) i].set(d, std::min(fb, 0.985f), a, toneHz * (1.0f - 0.06f * (float) i));
            }
            loop = baseDelays[1] * lenScale;
        }

        double loopSeconds() const { return loop; }

        void process(float in, float& outL, float& outR)
        {
            const float a = springs[0].process(in);
            const float b = springs[1].process(in);
            const float c = springs[2].process(in);
            outL = 0.7f * (a + 0.55f * c);
            outR = 0.7f * (b - 0.55f * c);
        }

    private:
        double sampleRate = 48000.0;
        std::array<Spring, 3> springs;
        double loop = 0.04;
    };

    // ---------- la reverb completa ----------

    class Reverb
    {
    public:
        void prepare(double fs)
        {
            sampleRate = fs;
            plate.prepare(fs);
            springs.prepare(fs);
            predelay.prepare((int) std::ceil(0.26 * fs) + 4);
            fadeStep = (float) (1.0 / (0.02 * fs));
            reset();
        }

        void reset()
        {
            plate.clear();
            springs.clear();
            predelay.clear();
            lowCut.clear();
            lowCut2.clear();
            shakeLeft = 0;
            wetGain = 1.0f;
            activeMode = params.mode;
            fresh = true;
            peak = 0.0f;
        }

        void setParams(const Params& p)
        {
            params = p;
            if (fresh)
                activeMode = p.mode;   // todavía no sonó nada: arranca directo en el modo pedido
            const float decay01 = std::clamp(p.decay, 0.0f, 100.0f) / 100.0f;
            const float tone01 = std::clamp(p.tone, 0.0f, 100.0f) / 100.0f;
            const float size01 = std::clamp(p.size, 0.0f, 100.0f) / 100.0f;
            const float char01 = std::clamp(p.character, 0.0f, 100.0f) / 100.0f;

            // PLACA: DECAY 0..100 -> RT60 0.3..12 s; la ganancia del tanque sale de la duración de una rama
            // (cada vuelta completa pasa por las dos ramas: dos ganancias por cada 2 ramas recorridas)
            plate.set(0.5f, 0.55f + 1.05f * size01, 0.65f - 0.6f * tone01, 16.0f * char01);
            plateRt60 = 0.3 * std::pow(40.0, decay01);
            const double plateGain = std::min(0.98, std::pow(10.0, -1.5 * plate.loopSeconds() / plateRt60));
            plate.set((float) plateGain, 0.55f + 1.05f * size01, 0.65f - 0.6f * tone01, 16.0f * char01);
            plateRt60 = -1.5 * plate.loopSeconds() / std::log10(plateGain);
            // RESORTE: DECAY 0..100 -> RT60 0.4..6 s
            springRt60 = 0.4 * std::pow(15.0, decay01);
            springs.set(size01, springRt60, char01, 3000.0f + 5000.0f * tone01);

            lowCut.setHighpass(sampleRate, std::clamp(p.lowCutHz, 20.0f, 1000.0f), 0.707);
            lowCut2.setHighpass(sampleRate, std::clamp(p.lowCutHz, 20.0f, 1000.0f), 0.707);
            predelaySamples = std::clamp((int) std::lround(p.predelayMs * 0.001 * sampleRate), 0, (int) (0.25 * sampleRate));
        }

        /** RT60 aproximado del modo activo (segundos), para mostrar. */
        double approxRt60() const
        {
            return params.mode == Mode::spring ? springRt60 : plateRt60;
        }

        /** Sacudón: mete un golpe de ruido en la reverb (como patear el amplificador). */
        void shake() { shakeLeft = (int) (0.03 * sampleRate); }

        /** Procesa en el lugar (R puede ser nullptr: mono). */
        void process(float* L, float* R, int n)
        {
            const float mix = std::clamp(params.mix, 0.0f, 100.0f) / 100.0f;
            const float width = std::clamp(params.width, 0.0f, 150.0f) / 100.0f;
            if (n > 0)
                fresh = false;
            for (int i = 0; i < n; ++i)
            {
                const float l = L[i], r = R != nullptr ? R[i] : l;
                float in = 0.5f * (l + r);
                if (shakeLeft > 0)
                {
                    noise = noise * 1664525u + 1013904223u;
                    const float white = (float) ((int32_t) noise) / 2147483648.0f;
                    in += white * 0.9f * (float) shakeLeft / (float) (0.03 * sampleRate);
                    --shakeLeft;
                }
                in = lowCut2.process(lowCut.process(in));
                predelay.push(in);
                const float x = predelaySamples > 0 ? predelay.tap(predelaySamples) : in;

                // cambio de modo: baja la reverb 20 ms, cambia y vuelve a subir (sin clic)
                if (activeMode != params.mode)
                {
                    wetGain -= fadeStep;
                    if (wetGain <= 0.0f)
                    {
                        wetGain = 0.0f;
                        activeMode = params.mode;
                        plate.clear();
                        springs.clear();
                    }
                }
                else if (wetGain < 1.0f)
                    wetGain = std::min(1.0f, wetGain + fadeStep);

                float wl = 0.0f, wr = 0.0f;
                if (activeMode == Mode::plate) plate.process(x, wl, wr);
                else springs.process(x, wl, wr);
                wl *= wetGain;
                wr *= wetGain;

                // ancho estéreo de la reverb (M/S)
                const float m = 0.5f * (wl + wr), s = 0.5f * (wl - wr) * width;
                wl = m + s;
                wr = m - s;
                peak = std::max(peak, std::max(std::abs(wl), std::abs(wr)));

                if (R != nullptr)
                {
                    L[i] = l * (1.0f - mix) + wl * mix;
                    R[i] = r * (1.0f - mix) + wr * mix;
                }
                else
                    L[i] = l * (1.0f - mix) + 0.5f * (wl + wr) * mix;
            }
        }

        /** Pico de la reverb (sin la señal seca) desde la última llamada; lo usa la animación de la UI. */
        float takeWetPeak() { const float p = peak; peak = 0.0f; return p; }

    private:
        double sampleRate = 48000.0;
        Params params;
        Plate plate;
        SpringTank springs;
        DelayLine predelay;
        Biquad lowCut, lowCut2;
        int predelaySamples = 0;
        double springRt60 = 2.0, plateRt60 = 2.0;
        bool fresh = true;
        int shakeLeft = 0;
        uint32_t noise = 12345u;
        Mode activeMode = Mode::plate;
        float wetGain = 1.0f, fadeStep = 0.001f;
        float peak = 0.0f;
    };
}
