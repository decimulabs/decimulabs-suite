#pragma once

// Afinador de Guitars v1.0: detección de altura con YIN (de Cheveigné y Kawahara, 2002) sobre la
// señal bajada a ~24 kHz (a 12 kHz las notas agudas perdían precisión: 3 cents en E5). Corre en el hilo de la UI (no en el de audio). Solo biblioteca estándar.

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace tuner
{
    struct Reading
    {
        bool valid = false;
        double hz = 0.0;
        int midi = 0;          // nota más cercana
        double cents = 0.0;    // -50..+50 respecto de esa nota
    };

    inline std::string noteName(int midi)
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int m = ((midi % 12) + 12) % 12;
        return std::string(names[m]) + std::to_string(midi / 12 - 1);
    }

    /** YIN sobre `x` (n muestras a `fs`), buscando entre 50 y 1200 Hz. */
    inline Reading detect(const float* x, int n, double fs, double a4 = 440.0)
    {
        Reading r;
        const int minLag = std::max(2, (int) (fs / 1200.0));
        const int maxLag = std::min(n / 2, (int) (fs / 50.0));
        if (maxLag <= minLag + 2)
            return r;

        // nivel mínimo para intentar (evita leer ruido)
        double energy = 0.0;
        for (int i = 0; i < n; ++i) energy += (double) x[i] * x[i];
        if (energy / n < 1e-7)
            return r;

        const int w = n - maxLag;
        std::vector<double> d((size_t) maxLag + 1, 0.0), cmnd((size_t) maxLag + 1, 1.0);
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            double s = 0.0;
            for (int i = 0; i < w; ++i) { const double e = (double) x[i] - x[i + tau]; s += e * e; }
            d[(size_t) tau] = s;
        }
        double running = 0.0;
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            running += d[(size_t) tau];
            cmnd[(size_t) tau] = running > 0.0 ? d[(size_t) tau] * tau / running : 1.0;
        }
        int best = -1;
        for (int tau = minLag; tau < maxLag; ++tau)
        {
            if (cmnd[(size_t) tau] < 0.12)
            {
                while (tau + 1 < maxLag && cmnd[(size_t) tau + 1] < cmnd[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        }
        if (best < 0)
            return r;
        // interpolación parabólica
        double t = best;
        if (best > 1 && best < maxLag)
        {
            const double a = cmnd[(size_t) best - 1], b = cmnd[(size_t) best], c = cmnd[(size_t) best + 1];
            const double den = a - 2 * b + c;
            if (std::abs(den) > 1e-12) t += 0.5 * (a - c) / den;
        }
        r.hz = fs / t;
        const double m = 69.0 + 12.0 * std::log2(r.hz / a4);
        r.midi = (int) std::lround(m);
        r.cents = (m - r.midi) * 100.0;
        r.valid = r.hz > 50.0 && r.hz < 1200.0;
        return r;
    }
}
