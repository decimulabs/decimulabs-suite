// Test de las piezas nuevas de Guitars v1.0 (sin JUCE): gabinetes modelados y afinador.
// tests/build_v07.bat. Todo debe decir "TODO OK".

#include "CabModels.h"
#include "Tuner.h"
#include <cstdio>
#include <iostream>
#include <random>
#include <string>

namespace
{
    int failures = 0;
    void check(bool ok, const std::string& what, const std::string& detail = {})
    {
        std::cout << (ok ? "[ OK ] " : "[FAIL] ") << what << (detail.empty() ? "" : "  -> " + detail) << std::endl;
        if (!ok) ++failures;
    }
    std::string num(double v, int p = 1) { char b[64]; std::snprintf(b, sizeof b, "%.*f", p, v); return b; }
    double db(double v) { return 20.0 * std::log10(std::max(v, 1e-12)); }
}

int main()
{
    std::cout << "Guitars v1.0: gabinetes modelados y afinador\n\n";

    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (int m : { cab::combo112, cab::stack412, cab::open212, cab::bright110 })
        {
            const auto ir = cab::makeImpulse(m, fs);
            bool finite = true;
            for (float v : ir) finite = finite && std::isfinite(v);
            const double at1k = db(cab::magnitudeAt(ir, fs, 1000.0));
            const double lo = db(cab::magnitudeAt(ir, fs, 40.0)), hi = db(cab::magnitudeAt(ir, fs, 10000.0));
            const double pres = std::max({ db(cab::magnitudeAt(ir, fs, 2300.0)), db(cab::magnitudeAt(ir, fs, 2800.0)), db(cab::magnitudeAt(ir, fs, 3500.0)) });
            const bool ok = finite && std::abs(at1k) < 0.01 && lo < -12.0 && hi < -18.0 && pres > 0.5;
            if (!ok || fs == 48000.0)
                check(ok, std::string(cab::modelName(m)) + " @" + num(fs / 1000.0) + " kHz: 0 dB en 1 kHz, cae en graves y agudos, presencia en 2-3.5 kHz",
                      "40 Hz " + num(lo) + ", presencia " + num(pres) + ", 10 kHz " + num(hi) + " dB");
        }
    {
        const double fs = 48000.0;
        const auto c = cab::makeImpulse(cab::combo112, fs), s = cab::makeImpulse(cab::stack412, fs), b = cab::makeImpulse(cab::bright110, fs);
        const double c100 = db(cab::magnitudeAt(c, fs, 100.0)), s100 = db(cab::magnitudeAt(s, fs, 100.0)), b100 = db(cab::magnitudeAt(b, fs, 100.0));
        check(s100 > c100 + 1.0 && c100 > b100 + 1.0, "Los gabinetes se distinguen: el 4x12 tiene más graves que el combo y el 1x10 menos",
              "100 Hz: 4x12 " + num(s100) + ", combo " + num(c100) + ", 1x10 " + num(b100) + " dB");
    }

    // ---- afinador ----
    {
        const double fs = 24000.0;
        double worst = 0.0;
        std::string det;
        for (double f : { 82.41, 110.0, 146.83, 196.0, 246.94, 329.63, 440.0, 659.26 })
        {
            std::vector<float> x(2048);
            for (int i = 0; i < 2048; ++i)
            {
                const double t = i / fs;
                // cuerda con armónicos fuertes (el 2º y 3º más fuertes que la fundamental en las graves)
                x[(size_t) i] = (float) (0.3 * std::sin(2 * cab::kPi * f * t) + 0.45 * std::sin(2 * cab::kPi * 2 * f * t) + 0.3 * std::sin(2 * cab::kPi * 3 * f * t));
            }
            const auto r = tuner::detect(x.data(), 2048, fs);
            const double c = r.valid ? 1200.0 * std::log2(r.hz / f) : 999.0;
            worst = std::max(worst, std::abs(c));
            det += tuner::noteName(r.midi) + " ";
        }
        check(worst < 2.0, "Afinador: las seis cuerdas y algunas notas agudas, error menor a 2 cents (con armónicos fuertes)", det + "| peor " + num(worst, 2) + " cents");

        std::vector<float> x(2048);
        for (int i = 0; i < 2048; ++i) x[(size_t) i] = (float) (0.3 * std::sin(2 * cab::kPi * 110.0 * std::pow(2.0, 15.0 / 1200.0) * i / fs));
        const auto r = tuner::detect(x.data(), 2048, fs);
        check(r.valid && tuner::noteName(r.midi) == "A2" && std::abs(r.cents - 15.0) < 1.0, "Afinador: A2 desafinada +15 cents", tuner::noteName(r.midi) + " " + num(r.cents, 2));

        std::mt19937 rng(1);
        std::normal_distribution<float> g(0.0f, 0.0001f);
        for (auto& v : x) v = g(rng);
        check(!tuner::detect(x.data(), 2048, fs).valid, "Afinador: en silencio (ruido muy bajo) no inventa una nota");
    }

    std::cout << (failures == 0 ? "\nTODO OK" : "\nHAY FALLAS: " + std::to_string(failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
