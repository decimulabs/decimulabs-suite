#pragma once

// Gabinetes de fábrica de Guitars v1.0: respuestas al impulso (IR) MODELADAS, no grabadas.
// Cada modelo es una cadena de filtros que imita la respuesta típica de un parlante de guitarra
// microfoneado de cerca (resonancia del cono en graves, pozo en medios-graves, picos de presencia,
// el "breakup" y la caída fuerte arriba de 5-7 kHz) más, en los de caja abierta, el rebote de la
// parte de atrás (un filtro peine suave). Se renderizan a un IR corto que después se convoluciona
// igual que un IR grabado (y el usuario puede cargar los suyos: "Custom IR").
// Solo biblioteca estándar: se prueba sin JUCE en tests/GuitarsV07Test.cpp.

#include <algorithm>
#include <cmath>
#include <vector>

namespace cab
{
    constexpr double kPi = 3.14159265358979323846;

    // Índices en el selector (respetan los de la v0.6: Combo=0, Stack=1, DI=2).
    enum Model { combo112 = 0, stack412 = 1, di = 2, open212 = 3, bright110 = 4, custom = 5 };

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
    };

    inline Biquad rbj(double fs, int kind, double f, double q, double gainDb = 0.0)
    {
        // kind: 0 pasa-bajos, 1 pasa-altos, 2 pico
        f = std::clamp(f, 10.0, fs * 0.45);
        const double w = 2.0 * kPi * f / fs, c = std::cos(w), s = std::sin(w), alpha = s / (2.0 * q);
        const double A = std::pow(10.0, gainDb / 40.0);
        Biquad b;
        double a0;
        if (kind == 0) { b.b0 = (1 - c) / 2; b.b1 = 1 - c; b.b2 = (1 - c) / 2; a0 = 1 + alpha; b.a1 = -2 * c; b.a2 = 1 - alpha; }
        else if (kind == 1) { b.b0 = (1 + c) / 2; b.b1 = -(1 + c); b.b2 = (1 + c) / 2; a0 = 1 + alpha; b.a1 = -2 * c; b.a2 = 1 - alpha; }
        else { b.b0 = 1 + alpha * A; b.b1 = -2 * c; b.b2 = 1 - alpha * A; a0 = 1 + alpha / A; b.a1 = -2 * c; b.a2 = 1 - alpha / A; }
        b.b0 /= a0; b.b1 /= a0; b.b2 /= a0; b.a1 /= a0; b.a2 /= a0;
        return b;
    }

    struct Spec
    {
        double hpF, hpQ;
        struct Peak { double f, q, db; };
        std::vector<Peak> peaks;
        double lpF;
        int lpStages;          // biquads de pasa-bajos en cascada (2 = 24 dB/oct, 3 = 36 dB/oct)
        double backDelayMs;    // caja abierta: rebote de atrás (0 = caja cerrada)
        double backDb;
    };

    inline Spec specFor(int model)
    {
        switch (model)
        {
            case stack412:   // 4x12 cerrado: más graves y "thump", medios-agudos marcados, cae temprano
                return { 70.0, 1.1, { { 105.0, 1.4, 5.0 }, { 800.0, 1.0, -2.5 }, { 1800.0, 1.2, 2.0 }, { 2800.0, 2.0, 4.0 }, { 4200.0, 3.0, -6.0 } },
                         4800.0, 3, 0.0, 0.0 };
            case open212:    // 2x12 abierto: amplio, medios un poco ahuecados
                return { 75.0, 0.7, { { 120.0, 1.2, 2.0 }, { 600.0, 0.8, -3.0 }, { 2000.0, 1.2, 3.0 }, { 3200.0, 2.0, 4.0 }, { 4800.0, 3.0, -4.0 } },
                         6000.0, 2, 0.8, -10.0 };
            case bright110:  // 1x10 chico: menos graves, más brillo y "quack"
                return { 120.0, 0.7, { { 180.0, 1.0, 1.5 }, { 1200.0, 1.0, 2.0 }, { 3500.0, 1.4, 5.0 }, { 5600.0, 3.0, -3.0 } },
                         7000.0, 2, 0.6, -10.0 };
            case combo112:
            default:         // 1x12 combo abierto: el sonido clásico de amplificador chico
                return { 85.0, 0.8, { { 110.0, 1.2, 3.0 }, { 400.0, 1.0, -2.0 }, { 2300.0, 1.5, 4.0 }, { 3800.0, 2.0, 3.0 }, { 5200.0, 3.0, -6.0 } },
                         5500.0, 2, 1.1, -9.0 };
        }
    }

    /** Magnitud (lineal) de un IR a una frecuencia (DFT directa). */
    inline double magnitudeAt(const std::vector<float>& ir, double fs, double f)
    {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < ir.size(); ++i)
        {
            const double w = 2.0 * kPi * f * (double) i / fs;
            re += ir[i] * std::cos(w);
            im -= ir[i] * std::sin(w);
        }
        return std::sqrt(re * re + im * im);
    }

    /** IR del modelo a la frecuencia de muestreo dada (≈60 ms), normalizado a 0 dB en 1 kHz. */
    inline std::vector<float> makeImpulse(int model, double fs)
    {
        const Spec s = specFor(model);
        const int n = (int) std::lround(0.06 * fs);
        std::vector<double> x((size_t) n, 0.0);
        x[0] = 1.0;
        // rebote de atrás (caja abierta): copia retrasada, invertida y apagada
        if (s.backDelayMs > 0.0)
        {
            const int d = (int) std::lround(s.backDelayMs * 0.001 * fs);
            if (d < n) x[(size_t) d] -= std::pow(10.0, s.backDb / 20.0);
        }
        std::vector<Biquad> chain;
        chain.push_back(rbj(fs, 1, s.hpF, s.hpQ));
        chain.push_back(rbj(fs, 1, s.hpF * 0.8, 0.6));
        for (const auto& p : s.peaks) chain.push_back(rbj(fs, 2, p.f, p.q, p.db));
        const double qs[3][3] = { { 0.7071, 0, 0 }, { 0.5412, 1.3066, 0 }, { 0.5176, 0.7071, 1.9319 } };
        for (int k = 0; k < s.lpStages; ++k) chain.push_back(rbj(fs, 0, s.lpF, qs[s.lpStages - 1][k]));

        std::vector<float> ir((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            double v = x[(size_t) i];
            for (auto& b : chain) v = b.process(v);
            // cola: fundido en el último 30 % para que no corte en seco
            const double t = (double) i / n;
            const double fade = t < 0.7 ? 1.0 : 0.5 + 0.5 * std::cos(kPi * (t - 0.7) / 0.3);
            ir[(size_t) i] = (float) (v * fade);
        }
        const double m = magnitudeAt(ir, fs, 1000.0);
        if (m > 1e-9)
            for (auto& v : ir) v = (float) (v / m);
        return ir;
    }

    inline const char* modelName(int model)
    {
        switch (model)
        {
            case combo112: return "Combo 1x12";
            case stack412: return "Stack 4x12";
            case di: return "DI";
            case open212: return "Open 2x12";
            case bright110: return "Bright 1x10";
            default: return "Custom IR";
        }
    }
}
