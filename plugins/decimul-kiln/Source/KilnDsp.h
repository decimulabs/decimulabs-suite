#pragma once

// Motor de DecimuLabs Kiln (nombre de trabajo): saturador de tres bandas.
// La señal se sobremuestrea 4x (dos etapas de 2x con filtros FIR de fase lineal), se parte en GRAVES / MEDIOS /
// AGUDOS con cruces Linkwitz-Riley de 24 dB/oct (que suman plano), cada banda pasa por su saturación (TAPE, TUBE o
// CLIP) con su DRIVE, su nivel y su MIX, y se vuelve a la frecuencia original. El sobremuestreo evita el "aliasing"
// (los armónicos que rebotan por encima de Nyquist y suenan a digital sucio).
// Latencia fija de 39 muestras (se informa al DAW); la señal seca de MIX se retrasa lo mismo.
// Solo biblioteca estándar: se prueba sin JUCE en tests/KilnDspTest.cpp.

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace kiln
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr int numBands = 3;

    enum class Type { tape = 0, tube = 1, clip = 2 };

    struct BandParams
    {
        float driveDb = 0.0f;   // 0..24
        Type type = Type::tape;
        float levelDb = 0.0f;   // -12..+12
        float mix = 100.0f;     // %
        bool on = true;
        bool solo = false;
    };

    struct Params
    {
        std::array<BandParams, numBands> band {};
        float lowXoverHz = 200.0f;    // graves | medios
        float highXoverHz = 3000.0f;  // medios | agudos
        bool autoGain = true;         // compensa el volumen que suma el DRIVE
        float mix = 100.0f;           // % general
    };

    // ---------- saturaciones (pendiente 1 en el cero) ----------

    inline float shapeTape(float x) { return std::tanh(x); }

    inline float shapeTube(float x)
    {
        // asimétrica (suma armónicos pares): tanh desplazada, centrada y normalizada a pendiente 1
        constexpr float b = 0.35f;
        static const float tb = std::tanh(b);
        static const float norm = 1.0f / (1.0f - tb * tb);
        return (std::tanh(x + b) - tb) * norm;
    }

    inline float shapeClip(float x)
    {
        // recorte firme con rodilla corta: x / (1 + x^4)^(1/4) (más duro que tanh, sin la esquina que genera
        // armónicos altísimos que rebotarían aun sobremuestreando)
        const float x2 = x * x;
        return x / std::sqrt(std::sqrt(1.0f + x2 * x2));
    }

    inline float shape(Type t, float x)
    {
        switch (t)
        {
            case Type::tube: return shapeTube(x);
            case Type::clip: return shapeClip(x);
            default: return shapeTape(x);
        }
    }

    // ---------- filtros ----------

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
        void design(double fs, double f, int kind)   // 0 pasa-bajos, 1 pasa-altos, 2 pasa-todo (Q = 0.7071)
        {
            f = std::clamp(f, 10.0, fs * 0.45);
            const double w = 2.0 * kPi * f / fs, c = std::cos(w), s = std::sin(w), alpha = s / (2.0 * 0.70710678);
            const double a0 = 1.0 + alpha;
            if (kind == 0) { b0 = (1.0 - c) * 0.5; b1 = 1.0 - c; b2 = b0; }
            else if (kind == 1) { b0 = (1.0 + c) * 0.5; b1 = -(1.0 + c); b2 = b0; }
            else { b0 = 1.0 - alpha; b1 = -2.0 * c; b2 = 1.0 + alpha; }
            b0 /= a0; b1 /= a0; b2 /= a0;
            a1 = -2.0 * c / a0;
            a2 = (1.0 - alpha) / a0;
        }
    };

    // Linkwitz-Riley de 4º orden = dos Butterworth de 2º orden en cascada.
    struct LR4
    {
        Biquad a, b;
        void design(double fs, double f, bool low) { a.design(fs, f, low ? 0 : 1); b.design(fs, f, low ? 0 : 1); }
        float process(float x) { return b.process(a.process(x)); }
        void clear() { a.clear(); b.clear(); }
    };

    // FIR pasa-bajos (seno ventaneado con Kaiser), para sobremuestrear y volver.
    inline std::vector<float> designLowpass(int taps, double cutoff /* fracción de fs */, double beta)
    {
        std::vector<float> h((size_t) taps);
        const double c = (taps - 1) * 0.5;
        auto i0 = [](double x)
        {
            double s = 1.0, t = 1.0;
            for (int k = 1; k < 30; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; }
            return s;
        };
        double sum = 0.0;
        for (int i = 0; i < taps; ++i)
        {
            const double x = i - c;
            const double sinc = std::abs(x) < 1e-12 ? 2.0 * cutoff : std::sin(2.0 * kPi * cutoff * x) / (kPi * x);
            const double r = x / c;
            const double w = i0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / i0(beta);
            h[(size_t) i] = (float) (sinc * w);
            sum += sinc * w;
        }
        for (auto& v : h) v = (float) (v / sum);
        return h;
    }

    // Convolución FIR con historia circular duplicada (sin módulo en el bucle).
    class Fir
    {
    public:
        void set(const std::vector<float>& coeffs)
        {
            h = coeffs;
            n = (int) h.size();
            hist.assign((size_t) (2 * n), 0.0f);
            pos = 0;
        }
        void clear() { std::fill(hist.begin(), hist.end(), 0.0f); pos = 0; }
        void push(float x)
        {
            pos = (pos == 0 ? n : pos) - 1;
            hist[(size_t) pos] = x;
            hist[(size_t) (pos + n)] = x;
        }
        float output() const
        {
            const float* x = &hist[(size_t) pos];
            float s = 0.0f;
            for (int k = 0; k < n; ++k) s += h[(size_t) k] * x[k];
            return s;
        }

    private:
        std::vector<float> h, hist;
        int n = 1, pos = 0;
    };

    // ---------- el saturador ----------

    class Saturator
    {
    public:
        static constexpr int taps1 = 63;    // 1x <-> 2x
        static constexpr int taps2 = 33;    // 2x <-> 4x
        // (taps1 - 1) / 2 + (taps2 - 1) / 4 = 39, más una muestra por la fase en que se toman las salidas al bajar
        static constexpr int latencySamples = 40;
        static constexpr float headroom = 0.5f;   // 6 dB de margen: con DRIVE 0 una señal normal casi no satura

        void prepare(double fs)
        {
            sampleRate = fs;
            const auto h1 = designLowpass(taps1, 0.235, 8.0);   // a 2x: corta cerca del Nyquist original
            const auto h2 = designLowpass(taps2, 0.20, 7.0);    // a 4x: solo saca las imágenes de la 2ª etapa
            for (auto& c : ch)
            {
                c.up1.set(h1); c.up2.set(h2); c.down2.set(h2); c.down1.set(h1);
                c.dry.assign((size_t) latencySamples, 0.0f);
            }
            setParams(params);
            reset();
        }

        void reset()
        {
            for (auto& c : ch)
            {
                c.up1.clear(); c.up2.clear(); c.down2.clear(); c.down1.clear();
                for (auto& f : c.lowLP) f.clear();
                for (auto& f : c.lowHP) f.clear();
                for (auto& f : c.highLP) f.clear();
                for (auto& f : c.highHP) f.clear();
                c.allpass.clear();
                std::fill(c.dry.begin(), c.dry.end(), 0.0f);
                c.dryPos = 0;
            }
            peakIn.fill(0.0f);
            peakOut.fill(0.0f);
        }

        void setParams(const Params& p)
        {
            params = p;
            const double fs4 = sampleRate * 4.0;
            const double lo = std::clamp((double) p.lowXoverHz, 30.0, 1000.0);
            const double hi = std::clamp((double) p.highXoverHz, std::max(lo * 1.5, 800.0), 16000.0);
            if (lo != curLo || hi != curHi)
            {
                for (auto& c : ch)
                {
                    for (int k = 0; k < 2; ++k)
                    {
                        c.lowLP[(size_t) k].design(fs4, lo, 0); c.lowHP[(size_t) k].design(fs4, lo, 1);
                        c.highLP[(size_t) k].design(fs4, hi, 0); c.highHP[(size_t) k].design(fs4, hi, 1);
                    }
                    c.allpass.design(fs4, hi, 2);   // los graves pasan por el mismo corrimiento de fase que el cruce alto
                }
                curLo = lo;
                curHi = hi;
            }
            bool anySolo = false;
            for (const auto& b : p.band) anySolo = anySolo || b.solo;
            for (int i = 0; i < numBands; ++i)
            {
                const auto& b = p.band[(size_t) i];
                auto& s = state[(size_t) i];
                s.drive = std::pow(10.0f, std::clamp(b.driveDb, 0.0f, 36.0f) / 20.0f);
                // auto gain: compensación aproximada del volumen que suma el drive (exacta para señales chicas en
                // 1/drive; 0.85 deja que la saturación se note como "más presencia" sin saltar de nivel)
                s.makeup = p.autoGain ? std::pow(s.drive, -0.85f) : 1.0f;
                s.level = std::pow(10.0f, std::clamp(b.levelDb, -24.0f, 24.0f) / 20.0f);
                s.mix = std::clamp(b.mix, 0.0f, 100.0f) / 100.0f;
                s.on = b.on;
                s.audible = anySolo ? b.solo : true;
                s.type = b.type;
            }
            globalMix = std::clamp(p.mix, 0.0f, 100.0f) / 100.0f;
        }

        /** Procesa en el lugar (R puede ser nullptr: mono). */
        void process(float* L, float* R, int n)
        {
            const int numCh = R != nullptr ? 2 : 1;
            for (int c = 0; c < numCh; ++c)
            {
                float* x = c == 0 ? L : R;
                auto& st = ch[(size_t) c];
                for (int i = 0; i < n; ++i)
                {
                    const float in = x[i];
                    // seca retrasada lo mismo que la mojada
                    const float dry = st.dry[(size_t) st.dryPos];
                    st.dry[(size_t) st.dryPos] = in;
                    st.dryPos = (st.dryPos + 1) % (int) st.dry.size();

                    // 1x -> 2x
                    float up2x[2];
                    st.up1.push(in * 2.0f); up2x[0] = st.up1.output();
                    st.up1.push(0.0f);      up2x[1] = st.up1.output();
                    float down2x[2];
                    for (int a = 0; a < 2; ++a)
                    {
                        // 2x -> 4x
                        float up4x[2];
                        st.up2.push(up2x[a] * 2.0f); up4x[0] = st.up2.output();
                        st.up2.push(0.0f);           up4x[1] = st.up2.output();
                        for (int b = 0; b < 2; ++b)
                        {
                            const float y = processBands(c, up4x[b]);
                            st.down2.push(y);
                            if (b == 0) down2x[a] = st.down2.output();
                        }
                    }
                    st.down1.push(down2x[0]);
                    const float wet = st.down1.output();
                    st.down1.push(down2x[1]);
                    x[i] = dry * (1.0f - globalMix) + wet * globalMix;

                    peakIn[(size_t) c] = std::max(peakIn[(size_t) c], std::abs(in));
                    peakOut[(size_t) c] = std::max(peakOut[(size_t) c], std::abs(x[i]));
                }
            }
        }

        int latency() const { return latencySamples; }

        /** Cuánto "trabaja" cada banda (0..1, aprox. la compresión de la saturación), para la UI. */
        float takeBandActivity(int band) { const float v = activity[(size_t) band]; activity[(size_t) band] = 0.0f; return v; }

        /** La curva de transferencia de una banda (lo que dibuja la UI): entrada -1..1 -> salida. */
        float transfer(int band, float x) const
        {
            const auto& s = state[(size_t) band];
            return shape(s.type, x * s.drive * headroom) / headroom * s.makeup * s.level;
        }

    private:
        float processBands(int c, float x)
        {
            auto& st = ch[(size_t) c];
            float bands[numBands];
            const float lowRaw = st.lowLP[1].process(st.lowLP[0].process(x));
            const float rest = st.lowHP[1].process(st.lowHP[0].process(x));
            bands[0] = st.allpass.process(lowRaw);
            bands[1] = st.highLP[1].process(st.highLP[0].process(rest));
            bands[2] = st.highHP[1].process(st.highHP[0].process(rest));

            float sum = 0.0f;
            for (int b = 0; b < numBands; ++b)
            {
                const auto& s = state[(size_t) b];
                float v = bands[b];
                if (s.on)
                {
                    const float driven = v * s.drive * headroom;
                    const float sat = shape(s.type, driven) / headroom;
                    // actividad: cuánto se aparta la saturación de lo lineal
                    const float act = std::abs(driven) > 1e-6f ? 1.0f - std::abs(sat * headroom / driven) : 0.0f;
                    activity[(size_t) b] = std::max(activity[(size_t) b], act);
                    v = (v * (1.0f - s.mix) + sat * s.makeup * s.mix) * s.level;
                }
                if (s.audible)
                    sum += v;
            }
            return sum;
        }

        struct Channel
        {
            Fir up1, up2, down2, down1;
            std::array<Biquad, 2> lowLP, lowHP, highLP, highHP;
            Biquad allpass;
            std::vector<float> dry;
            int dryPos = 0;
        };

        struct BandState
        {
            float drive = 1.0f, makeup = 1.0f, level = 1.0f, mix = 1.0f;
            bool on = true, audible = true;
            Type type = Type::tape;
        };

        double sampleRate = 48000.0;
        Params params;
        std::array<Channel, 2> ch;
        std::array<BandState, numBands> state {};
        std::array<float, numBands> activity {};
        double curLo = -1.0, curHi = -1.0;
        float globalMix = 1.0f;

    public:
        std::array<float, 2> peakIn {}, peakOut {};
    };
}
