#pragma once

// Motor de DecimuLabs Trowel (nombre de trabajo): "rider" de voz. Mueve el volumen solo, como una mano en el
// fader, para que la voz quede pareja sin comprimirla: mide el nivel (filtro K, como el loudness), calcula
// cuánto le falta o le sobra para llegar a la meta y lleva la ganancia hacia ahí despacio, dentro de un rango.
// En los silencios (debajo de FLOOR) no hace nada: deja la ganancia quieta, así no sube el ruido de la sala.
// Con la música por sidechain, la meta pasa a ser "la música + OFFSET".
// Solo biblioteca estándar: se prueba sin JUCE en tests/TrowelDspTest.cpp. Sin latencia.

#include <algorithm>
#include <cmath>
#include <vector>

namespace trowel
{
    constexpr double kPi = 3.14159265358979323846;

    struct Params
    {
        float targetDb = -18.0f;    // nivel buscado (aprox. LUFS de corto plazo)
        float rangeDb = 6.0f;       // cuánto puede subir o bajar como máximo
        float speed = 50.0f;        // 0..100 %: 0 = muy lento (2 s), 100 = rápido (40 ms)
        float floorDb = -45.0f;     // debajo de esto es silencio: congela la ganancia
        bool useSidechain = false;  // meta = nivel de la música + offset
        float offsetDb = 0.0f;      // voz respecto de la música (con sidechain)
        float biasDb = 0.0f;        // corrimiento manual que se suma a lo que calcula
    };

    // Tiempo de respuesta para un valor de SPEED (exponencial entre 2 s y 40 ms).
    inline double speedToSeconds(float speed)
    {
        const double t = std::clamp(speed, 0.0f, 100.0f) / 100.0;
        return 2.0 * std::pow(0.04 / 2.0, t);
    }

    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double process(double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        void reset() { z1 = z2 = 0.0; }
    };

    // Filtro K de BS.1770 (pesa como el oído: menos graves, un poco más de agudos).
    struct KWeighting
    {
        Biquad shelf, highpass;
        void prepare(double fs)
        {
            {
                const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
                const double K = std::tan(kPi * f0 / fs), Vh = std::pow(10.0, G / 20.0), Vb = std::pow(Vh, 0.4996667741545416);
                const double a0 = 1.0 + K / Q + K * K;
                shelf = { (Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0,
                          2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
            }
            {
                const double f0 = 38.13547087602444, Q = 0.5003270373238773;
                const double K = std::tan(kPi * f0 / fs), a0 = 1.0 + K / Q + K * K;
                highpass = { 1.0, -2.0, 1.0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
            }
        }
        void reset() { shelf.reset(); highpass.reset(); }
        double process(double x) { return highpass.process(shelf.process(x)); }
    };

    inline double powerToDb(double p) { return p > 1.0e-14 ? -0.691 + 10.0 * std::log10(p) : -140.0; }

    // Nivel con filtro K (dB tipo LUFS) con dos promedios: uno rápido (15 ms) que dice si hay voz, y otro
    // lento que es el nivel que se corrige. El lento solo se mueve mientras el rápido supera la compuerta:
    // así las colas de las frases y las pausas no lo arrastran hacia abajo (si no, el rider subiría el
    // final de cada frase y el arranque de la siguiente).
    struct LevelDetector
    {
        KWeighting kw[2];
        double coef = 0.0, riseCoef = 0.0, fastCoef = 0.0, ms = 0.0, fastMs = 0.0;
        int silentFor = 0, phraseAge = 0, pauseLen = 4800, onsetLen = 3840;

        void prepare(double fs, double seconds)
        {
            kw[0].prepare(fs);
            kw[1].prepare(fs);
            coef = 1.0 - std::exp(-1.0 / (seconds * fs));
            riseCoef = 1.0 - std::exp(-1.0 / (std::min(seconds, 0.01) * fs));
            fastCoef = 1.0 - std::exp(-1.0 / (0.015 * fs));
            pauseLen = (int) (0.10 * fs);    // 100 ms debajo de la compuerta = pausa entre frases
            onsetLen = (int) (0.08 * fs);    // los primeros 80 ms de una frase nueva
            reset();
        }
        void reset() { kw[0].reset(); kw[1].reset(); ms = 0.0; fastMs = 0.0; primed = false; silentFor = 0; phraseAge = onsetLen; }
        void push(double l, double r, bool stereo, double gateDb)
        {
            const double a = kw[0].process(l);
            double p = a * a;
            if (stereo) { const double b = kw[1].process(r); p += b * b; }
            else p *= 2.0;   // mono cuenta como si estuviera en los dos canales (así la meta vale igual)
            fastMs += fastCoef * (p - fastMs);
            if (powerToDb(fastMs) > gateDb)
            {
                if (!primed) { ms = fastMs; primed = true; }   // la primera vez arranca del nivel real, no de cero
                if (silentFor >= pauseLen)
                    phraseAge = 0;                              // vuelve la voz después de una pausa: frase nueva
                silentFor = 0;
                if (phraseAge < onsetLen)
                {
                    // arranque de frase: el nivel sigue de cerca al real (30 ms), así una frase fuerte después de
                    // una baja (o al revés) se mide enseguida y no sale inflada
                    ++phraseAge;
                    ms += riseCoef * (fastMs - ms);
                }
                else if (fastMs > ms * 4.0)
                    ms += riseCoef * (fastMs - ms);   // salto de más de 6 dB a mitad de frase: se pone al día rápido
                else
                    ms += coef * (p - ms);            // si no, promedio parejo (sin inflar el nivel con cada sílaba)
            }
            else
                ++silentFor;
        }        double db() const { return powerToDb(ms); }
        double fastDb() const { return powerToDb(fastMs); }
        bool primed = false;
    };

    class Rider
    {
    public:
        void prepare(double fs)
        {
            sampleRate = fs;
            vocal.prepare(fs, 0.20);    // ~200 ms: sigue sílabas y frases, no cada pico
            music.prepare(fs, 1.20);    // la música se mide más lento: interesa el promedio
            controlEvery = std::max(1, (int) std::lround(fs / 1000.0));   // la ganancia se recalcula cada 1 ms
            manualCoef = 1.0 - std::exp(-(double) controlEvery / (0.02 * fs));
            lookSamples = (int) std::lround(lookaheadMs * 0.001 * fs);
            for (auto& b : look) b.assign((size_t) lookSamples + 1, 0.0f);
            reset();
        }

        /** v0.2: anticipación de 30 ms. El detector escucha la señal 30 ms antes de que salga, así el fader ya
            bajó cuando llega una frase fuerte. Agrega esa latencia (el procesador se la informa al DAW). */
        static constexpr double lookaheadMs = 30.0;
        void setLookahead(bool on) { lookOn = on; }
        int latencySamples() const { return lookOn ? lookSamples : 0; }

        void reset()
        {
            vocal.reset();
            music.reset();
            rideDb = 0.0;
            gainDb = 0.0;
            counter = 0;
            active = false;
            gainLin = 1.0;
            gainStep = 0.0;
            for (auto& b : look) std::fill(b.begin(), b.end(), 0.0f);
            lookPos = 0;
        }

        void setParams(const Params& p) { params = p; }

        /** Procesa en el lugar. scL/scR pueden ser nullptr (sin sidechain). dryL/dryR (opcionales) reciben la
            señal sin procesar con el mismo retraso que la salida (para el bypass y la mezcla alineados). */
        void process(float* L, float* R, const float* scL, const float* scR, int n, float* dryL = nullptr, float* dryR = nullptr)
        {
            const bool stereo = R != nullptr;
            const bool scOn = params.useSidechain && scL != nullptr;
            const double tau = speedToSeconds(params.speed);
            const double stepCoef = 1.0 - std::exp(-(double) controlEvery / (tau * sampleRate));

            for (int i = 0; i < n; ++i)
            {
                const double l = L[i], r = stereo ? R[i] : l;
                vocal.push(l, r, stereo, params.floorDb);
                if (scOn)
                    music.push(scL[i], scR != nullptr ? scR[i] : scL[i], scR != nullptr, -70.0);

                if (++counter >= controlEvery)
                {
                    counter = 0;
                    updateGain(scOn, stepCoef);
                }

                gainLin += gainStep;
                double ol = l, orr = r;
                if (lookOn && lookSamples > 0)
                {
                    const size_t sz = look[0].size();
                    const size_t rd = (size_t) ((lookPos + 1) % (int) sz);
                    look[0][(size_t) lookPos] = (float) l;
                    look[1][(size_t) lookPos] = (float) r;
                    ol = look[0][rd];
                    orr = look[1][rd];
                    lookPos = (int) rd;
                }
                if (dryL != nullptr) dryL[i] = (float) ol;
                if (dryR != nullptr) dryR[i] = (float) orr;
                L[i] = (float) (ol * gainLin);
                if (stereo)
                    R[i] = (float) (orr * gainLin);
            }
        }

        /** Ganancia automática actual (dB, sin el bias): es lo que el plugin publica como automatización. */
        double rideDecibels() const { return rideDb; }
        /** Ganancia total aplicada (ride + bias, recortada al rango). */
        double gainDecibels() const { return gainDb; }
        double vocalLevelDb() const { return vocal.db(); }
        /** Nivel rápido (15 ms) de la voz: el que se dibuja (muestra las pausas). */
        double vocalFastDb() const { return vocal.fastDb(); }
        double musicLevelDb() const { return music.db(); }
        /** Meta efectiva en este momento (con sidechain cambia con la música). */
        double effectiveTargetDb() const { return currentTarget; }
        /** true si la voz está por encima de FLOOR (el rider está trabajando). */
        bool isActive() const { return active; }

        /** Para el modo manual (o leyendo automatización): fija el ride desde afuera. */
        void setManualRide(double db, bool manual) { manualRide = manual; manualDb = db; }

    private:
        void updateGain(bool scOn, double stepCoef)
        {
            const double range = std::max(0.0f, params.rangeDb);
            const double level = vocal.db();

            currentTarget = params.targetDb;
            if (scOn)
            {
                const double m = music.db();
                if (m > -60.0)
                    currentTarget = std::clamp(m + params.offsetDb, -60.0, 0.0);
            }

            active = vocal.primed && vocal.fastDb() > params.floorDb;
            if (manualRide)
            {
                rideDb += manualCoef * (manualDb - rideDb);   // el fader manual o la automatización: suavizado de ~20 ms
                if (std::abs(manualDb - rideDb) < 1e-4) rideDb = manualDb;
            }
            else if (active)
            {
                // lo que falta para llegar a la meta, mirando la voz SIN la ganancia del rider
                const double desired = std::clamp(currentTarget - level, -range, range);
                // baja 3 veces más rápido de lo que sube: si después de una frase baja llega una fuerte,
                // el fader (que venía arriba) no deja pasar el arranque inflado
                // (y si está más de 6 dB arriba de lo que corresponde, 8 veces más rápido)
                const double fall = rideDb - desired > 6.0 ? (lookOn ? 25.0 : 8.0) : 3.0;   // con LOOKAHEAD la bajada ocurre antes de que llegue el audio
                const double coef = desired < rideDb ? std::min(1.0, stepCoef * fall) : stepCoef;
                rideDb += coef * (desired - rideDb);
            }
            // en silencio: la ganancia queda quieta

            rideDb = std::clamp(rideDb, -24.0, 24.0);
            const double total = std::clamp(rideDb + params.biasDb, -24.0, 24.0);
            gainDb = total;
            const double target = std::pow(10.0, total / 20.0);
            gainStep = (target - gainLin) / (double) controlEvery;   // rampa lineal hasta el próximo cálculo
        }

        Params params;
        double sampleRate = 48000.0;
        LevelDetector vocal, music;
        int controlEvery = 48, counter = 0;
        double rideDb = 0.0, gainDb = 0.0, currentTarget = -18.0;
        double gainLin = 1.0, gainStep = 0.0;
        bool active = false;
        bool manualRide = false;
        double manualDb = 0.0, manualCoef = 0.05;
        std::vector<float> look[2];
        int lookSamples = 480, lookPos = 0;
        bool lookOn = false;
    };
}
