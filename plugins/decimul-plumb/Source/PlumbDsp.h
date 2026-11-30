#pragma once

// Motor de DecimuLabs Plumb (nombre de trabajo): medidor de loudness según ITU-R BS.1770-4 / EBU R128
// (momentáneo 400 ms, corto 3 s, integrado con compuertas, rango de loudness EBU Tech 3342), pico real
// por sobremuestreo (4x hasta 96 kHz, 2x hasta 192 kHz) y correlación estéreo.
// Solo biblioteca estándar: se prueba sin JUCE en tests/PlumbDspTest.cpp.
//
// Tiempo real: no reserva memoria en process(); todo se dimensiona en prepare().

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace plumb
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kSilenceLufs = -200.0;

    inline double energyToLufs(double e) { return e > 1.0e-20 ? -0.691 + 10.0 * std::log10(e) : kSilenceLufs; }
    inline double lufsToEnergy(double l) { return std::pow(10.0, (l + 0.691) / 10.0); }

    // ---- Filtro K (dos biquads, fórmulas de libebur128 para cualquier frecuencia de muestreo) ----
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double z1 = 0, z2 = 0;
        double process(double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        void reset() { z1 = z2 = 0.0; }
    };

    struct KWeighting
    {
        Biquad shelf, highpass;

        void prepare(double fs)
        {
            {
                const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
                const double K = std::tan(kPi * f0 / fs);
                const double Vh = std::pow(10.0, G / 20.0);
                const double Vb = std::pow(Vh, 0.4996667741545416);
                const double a0 = 1.0 + K / Q + K * K;
                shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
                shelf.b1 = 2.0 * (K * K - Vh) / a0;
                shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
                shelf.a1 = 2.0 * (K * K - 1.0) / a0;
                shelf.a2 = (1.0 - K / Q + K * K) / a0;
            }
            {
                const double f0 = 38.13547087602444, Q = 0.5003270373238773;
                const double K = std::tan(kPi * f0 / fs);
                const double a0 = 1.0 + K / Q + K * K;
                highpass.b0 = 1.0;
                highpass.b1 = -2.0;
                highpass.b2 = 1.0;
                highpass.a1 = 2.0 * (K * K - 1.0) / a0;
                highpass.a2 = (1.0 - K / Q + K * K) / a0;
            }
            reset();
        }
        void reset() { shelf.reset(); highpass.reset(); }
        double process(double x) { return highpass.process(shelf.process(x)); }
    };

    // ---- Histograma para las compuertas (integrado y LRA) sin guardar todos los bloques ----
    // Bins de 0.02 LU entre -70 y +10 LUFS; cada bin guarda cantidad y suma de energías reales.
    struct GatedHistogram
    {
        static constexpr double lo = -70.0, hi = 10.0, step = 0.02;
        static constexpr int numBins = (int) ((hi - lo) / step) + 1;

        std::vector<uint32_t> count;
        std::vector<double> energy;
        uint64_t total = 0;

        void init() { count.assign((size_t) numBins, 0u); energy.assign((size_t) numBins, 0.0); total = 0; }
        void clear() { std::fill(count.begin(), count.end(), 0u); std::fill(energy.begin(), energy.end(), 0.0); total = 0; }

        static double binCentre(int b) { return lo + (b + 0.5) * step; }

        void add(double e)
        {
            const double l = energyToLufs(e);
            if (l < lo)   // compuerta absoluta de -70 LUFS
                return;
            const int b = std::clamp((int) ((l - lo) / step), 0, numBins - 1);
            ++count[(size_t) b];
            energy[(size_t) b] += e;
            ++total;
        }

        static int firstBinAtOrAbove(double l) { return std::clamp((int) std::ceil((l - lo) / step - 0.5), 0, numBins); }

        // Loudness (energía media) de los bloques con loudness >= l.
        double meanAbove(double l, uint64_t* n = nullptr) const
        {
            double sum = 0.0;
            uint64_t c = 0;
            for (int b = firstBinAtOrAbove(l); b < numBins; ++b)
            {
                sum += energy[(size_t) b];
                c += count[(size_t) b];
            }
            if (n != nullptr)
                *n = c;
            return c > 0 ? energyToLufs(sum / (double) c) : kSilenceLufs;
        }
    };

    // ---- Pico real: interpolación polifásica (seno ventaneado con Kaiser) ----
    class TruePeak
    {
    public:
        static constexpr int tapsPerPhase = 16;

        void prepare(double fs)
        {
            factor = fs < 96000.0 ? 4 : (fs < 192000.0 ? 2 : 1);
            const int total = tapsPerPhase * factor;
            std::vector<double> h((size_t) total);
            const double centre = (total - 1) * 0.5;
            const double cutoff = 0.90 / factor;          // pasa-bajos al 90 % del Nyquist original
            const double beta = 8.0;
            auto bessel0 = [](double x)
            {
                double s = 1.0, t = 1.0;
                for (int k = 1; k < 30; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; }
                return s;
            };
            for (int i = 0; i < total; ++i)
            {
                const double x = i - centre;
                const double sinc = std::abs(x) < 1e-12 ? 1.0 : std::sin(kPi * cutoff * x) / (kPi * cutoff * x);
                const double r = x / centre;
                const double win = bessel0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / bessel0(beta);
                h[(size_t) i] = sinc * win;
            }
            for (int p = 0; p < 4; ++p)
            {
                double sum = 0.0;
                for (int k = 0; k < tapsPerPhase; ++k)
                    sum += (p < factor) ? h[(size_t) (k * factor + p)] : 0.0;
                for (int k = 0; k < tapsPerPhase; ++k)
                    phases[(size_t) p][(size_t) k] = (p < factor && sum != 0.0) ? h[(size_t) (k * factor + p)] / sum : 0.0;
            }
            reset();
        }

        void reset() { hist.fill(0.0); pos = 0; }

        // Devuelve el máximo absoluto entre la muestra y los puntos interpolados.
        double process(double x)
        {
            hist[(size_t) pos] = x;
            hist[(size_t) (pos + tapsPerPhase)] = x;
            pos = (pos + 1) % tapsPerPhase;
            double peak = std::abs(x);
            if (factor > 1)
            {
                const double* window = &hist[(size_t) pos];   // las últimas tapsPerPhase muestras, de la más vieja a la más nueva
                for (int p = 0; p < factor; ++p)
                {
                    double y = 0.0;
                    const auto& c = phases[(size_t) p];
                    for (int k = 0; k < tapsPerPhase; ++k)
                        y += window[tapsPerPhase - 1 - k] * c[(size_t) k];
                    peak = std::max(peak, std::abs(y));
                }
            }
            return peak;
        }

        int oversampling() const { return factor; }

    private:
        int factor = 4;
        std::array<std::array<double, tapsPerPhase>, 4> phases {};
        std::array<double, tapsPerPhase * 2> hist {};
        int pos = 0;
    };

    // ---- El medidor completo ----
    class LoudnessMeter
    {
    public:
        static constexpr int maxChannels = 2;
        static constexpr int shortBlocks = 30;   // 30 x 100 ms = 3 s
        static constexpr int momentBlocks = 4;   // 4 x 100 ms = 400 ms

        void prepare(double fs)
        {
            sampleRate = fs;
            hop = std::max(1, (int) std::lround(fs * 0.1));
            for (auto& k : kw) k.prepare(fs);
            for (auto& t : tp) t.prepare(fs);
            integratedHist.init();
            shortHist.init();
            corrCoef = 1.0 - std::exp(-1.0 / (0.3 * fs));
            reset();
        }

        /** Borra todo lo acumulado (integrado, LRA, máximos) y los filtros. */
        void reset()
        {
            for (auto& k : kw) k.reset();
            for (auto& t : tp) t.reset();
            subEnergy.fill(0.0);
            subCount = 0;
            acc = 0.0;
            accN = 0;
            integratedHist.clear();
            shortHist.clear();
            momentaryLufs = shortTermLufs = kSilenceLufs;
            momentaryMax = shortTermMax = kSilenceLufs;
            truePeakMax = samplePeakMax = 0.0;
            truePeakRecent = 0.0;
            sLL = sRR = sLR = 0.0;
            integratedDirty = true;
        }

        /** Mide un bloque. `integrate` decide si este audio suma al integrado y al LRA
            (el procesador lo apaga con el transporte parado). */
        void process(const float* const* ch, int numChannels, int n, bool integrate)
        {
            numChannels = std::clamp(numChannels, 1, maxChannels);
            for (int i = 0; i < n; ++i)
            {
                double power = 0.0;
                for (int c = 0; c < numChannels; ++c)
                {
                    const double x = ch[c][i];
                    const double y = kw[(size_t) c].process(x);
                    power += y * y;   // pesos de canal G = 1 para L y R
                    const double p = tp[(size_t) c].process(x);
                    truePeakRecent = std::max(truePeakRecent, p);
                    samplePeakMax = std::max(samplePeakMax, std::abs(x));
                }
                if (numChannels > 1)
                {
                    const double l = ch[0][i], r = ch[1][i];
                    sLL += corrCoef * (l * l - sLL);
                    sRR += corrCoef * (r * r - sRR);
                    sLR += corrCoef * (l * r - sLR);
                }
                acc += power;
                if (++accN >= hop)
                    finishSubBlock(integrate);
            }
            truePeakMax = std::max(truePeakMax, truePeakRecent);
        }

        double momentary() const { return momentaryLufs; }
        double shortTerm() const { return shortTermLufs; }
        double momentaryMaximum() const { return momentaryMax; }
        double shortTermMaximum() const { return shortTermMax; }

        double integrated() const
        {
            if (integratedDirty)
            {
                const double ungated = integratedHist.meanAbove(-70.0);
                cachedIntegrated = ungated <= kSilenceLufs ? kSilenceLufs : integratedHist.meanAbove(ungated - 10.0);
                integratedDirty = false;
            }
            return cachedIntegrated;
        }

        /** Rango de loudness (LU), EBU Tech 3342: percentiles 10 y 95 de los valores cortos con compuerta relativa de -20 LU. */
        double loudnessRange() const
        {
            const double ungated = shortHist.meanAbove(-70.0);
            if (ungated <= kSilenceLufs)
                return 0.0;
            const double gate = ungated - 20.0;
            const int first = GatedHistogram::firstBinAtOrAbove(gate);
            uint64_t n = 0;
            for (int b = first; b < GatedHistogram::numBins; ++b) n += shortHist.count[(size_t) b];
            if (n < 2)
                return 0.0;
            auto percentile = [&](double q)
            {
                const uint64_t target = (uint64_t) std::floor(q * (double) (n - 1));
                uint64_t seen = 0;
                for (int b = first; b < GatedHistogram::numBins; ++b)
                {
                    seen += shortHist.count[(size_t) b];
                    if (seen > target)
                        return GatedHistogram::binCentre(b);
                }
                return GatedHistogram::binCentre(GatedHistogram::numBins - 1);
            };
            return std::max(0.0, percentile(0.95) - percentile(0.10));
        }

        /** Pico real máximo desde el último reset (lineal). */
        double truePeakMaximum() const { return truePeakMax; }
        double samplePeakMaximum() const { return samplePeakMax; }

        /** Pico real desde la última llamada (y lo vuelve a cero): para la aguja de la UI. */
        double takeRecentTruePeak() { const double p = truePeakRecent; truePeakRecent = 0.0; return p; }

        /** Correlación estéreo -1..+1 (promedio de ~300 ms); 1 si está en silencio o mono. */
        double correlation() const
        {
            const double d = std::sqrt(sLL * sRR);
            return d > 1.0e-10 ? std::clamp(sLR / d, -1.0, 1.0) : 1.0;
        }

        /** Cuántos bloques de 100 ms se midieron (para la historia de la UI). */
        uint64_t subBlocksDone() const { return subBlocks; }

        int oversampling() const { return tp[0].oversampling(); }

    private:
        void finishSubBlock(bool integrate)
        {
            subEnergy[(size_t) (subCount % shortBlocks)] = acc / (double) accN;
            ++subCount;
            ++subBlocks;
            acc = 0.0;
            accN = 0;

            if (subCount >= momentBlocks)
            {
                double s = 0.0;
                for (int k = 0; k < momentBlocks; ++k)
                    s += subEnergy[(size_t) ((subCount - 1 - k) % shortBlocks)];
                const double e = s / momentBlocks;
                momentaryLufs = energyToLufs(e);
                if (integrate)
                {
                    momentaryMax = std::max(momentaryMax, momentaryLufs);
                    integratedHist.add(e);   // bloques de 400 ms con 75 % de solapamiento
                    integratedDirty = true;
                }
            }
            if (subCount >= shortBlocks)
            {
                double s = 0.0;
                for (double v : subEnergy) s += v;
                const double e = s / shortBlocks;
                shortTermLufs = energyToLufs(e);
                if (integrate)
                {
                    shortTermMax = std::max(shortTermMax, shortTermLufs);
                    shortHist.add(e);
                }
            }
            else if (subCount >= momentBlocks)
            {
                // los primeros 3 s: el corto usa lo que hay (así la UI no queda vacía)
                double s = 0.0;
                for (int k = 0; k < subCount; ++k) s += subEnergy[(size_t) k];
                shortTermLufs = energyToLufs(s / subCount);
            }
        }

        double sampleRate = 48000.0;
        int hop = 4800;
        std::array<KWeighting, maxChannels> kw;
        std::array<TruePeak, maxChannels> tp;

        std::array<double, shortBlocks> subEnergy {};
        int64_t subCount = 0;
        uint64_t subBlocks = 0;
        double acc = 0.0;
        int accN = 0;

        GatedHistogram integratedHist, shortHist;
        mutable double cachedIntegrated = kSilenceLufs;
        mutable bool integratedDirty = true;

        double momentaryLufs = kSilenceLufs, shortTermLufs = kSilenceLufs;
        double momentaryMax = kSilenceLufs, shortTermMax = kSilenceLufs;
        double truePeakMax = 0.0, samplePeakMax = 0.0, truePeakRecent = 0.0;

        double corrCoef = 0.0, sLL = 0.0, sRR = 0.0, sLR = 0.0;
    };

    // ---- Metas de las plataformas (valores publicados por cada una; pueden cambiar) ----
    struct Target
    {
        const char* name;
        double lufs;      // loudness integrado al que normaliza
        double ceiling;   // pico real máximo recomendado (dBTP)
    };

    inline const std::array<Target, 9>& targets()
    {
        static const std::array<Target, 9> t { {
            { "Spotify", -14.0, -1.0 },
            { "YouTube", -14.0, -1.0 },
            { "Apple Music", -16.0, -1.0 },
            { "Amazon Music", -14.0, -2.0 },
            { "Tidal", -14.0, -1.0 },
            { "Deezer", -15.0, -1.0 },
            { "Podcast", -16.0, -1.0 },
            { "TV EBU R128", -23.0, -1.0 },
            { "TV ATSC A/85", -24.0, -2.0 },
        } };
        return t;
    }
}
