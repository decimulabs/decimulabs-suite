// Test de las piezas nuevas de shared/Source/DecimuFx.h para la v1.0 de Acoustic y Guitars:
// AutoCompressor (compresor que no depende del nivel de grabación), DeEsser y wetTaper.
// Solo biblioteca estándar: tests/build_fx.bat. Todo debe decir "TODO OK".

#include "DecimuFx.h"
#include <cstdio>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using namespace decimu::fx;

namespace
{
    int failures = 0;
    const double sr = 48000.0;

    void check(bool ok, const std::string& what, const std::string& detail = {})
    {
        std::cout << (ok ? "[ OK ] " : "[FAIL] ") << what << (detail.empty() ? "" : "  -> " + detail) << std::endl;
        if (!ok) ++failures;
    }
    std::string num(double v, int p = 2) { char b[64]; std::snprintf(b, sizeof b, "%.*f", p, v); return b; }
    double db(double v) { return 20.0 * std::log10(std::max(v, 1e-12)); }

    // "Voz" de juguete: sílabas de 180 ms que alternan fuerte y suave (8 dB), con pausas cortas.
    std::vector<float> syllables(double levelDb, double seconds)
    {
        std::vector<float> v((size_t) (seconds * sr));
        const double a = std::pow(10.0, levelDb / 20.0);
        for (size_t i = 0; i < v.size(); ++i)
        {
            const double t = i / sr;
            const int syl = (int) (t / 0.22);
            const double in = std::fmod(t, 0.22);
            const double env = in < 0.18 ? std::sin(kPi * in / 0.18) : 0.0;
            const double loud = (syl % 2 == 0) ? 1.0 : std::pow(10.0, -8.0 / 20.0);
            double s = 0.0;
            for (int h = 1; h <= 6; ++h) s += std::sin(2.0 * kPi * 200.0 * h * t) / h;
            v[i] = (float) (a * loud * env * s * 0.6);
        }
        return v;
    }

    double rms(const std::vector<float>& v, size_t a, size_t b)
    {
        double s = 0.0;
        for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i];
        return std::sqrt(s / (double) (b - a));
    }

    // diferencia en dB entre las sílabas fuertes y las suaves (en el segundo tramo)
    double syllableSpread(const std::vector<float>& v)
    {
        double loud = 0.0, soft = 0.0;
        int nl = 0, ns = 0;
        for (int s = 10; s < 30; ++s)
        {
            const size_t a = (size_t) ((s * 0.22 + 0.04) * sr), b = (size_t) ((s * 0.22 + 0.14) * sr);
            if (b >= v.size()) break;
            const double r = rms(v, a, b);
            if (s % 2 == 0) { loud += r; ++nl; } else { soft += r; ++ns; }
        }
        return db((loud / nl) / (soft / ns));
    }
}

int main()
{
    std::cout << "DecimuFx v1.0: compresor automático, de-esser y curva de efectos\n\n";

    // ---- wetTaper ----
    check(std::abs(db(wetTaper(0.1f)) + 40.0) < 0.1 && std::abs(db(wetTaper(0.5f)) + 12.04) < 0.1 && wetTaper(1.0f) == 1.0f && wetTaper(0.0f) == 0.0f,
          "Curva de efectos: 10 % = -40 dB, 50 % = -12 dB, 100 % = 0 dB");

    // ---- AutoCompressor ----
    {
        auto run = [](std::vector<float> v, float amount, AutoCompressor::Mode m, float* grOut = nullptr)
        {
            AutoCompressor c;
            c.prepare(sr);
            c.setMode(m);
            c.setAmount(amount);
            float grMax = 0.0f;
            for (size_t st = 0; st < v.size(); st += 256)
            {
                const int n = (int) std::min<size_t>(256, v.size() - st);
                c.process(v.data() + st, nullptr, n);
                if (st > (size_t) (2.0 * sr)) grMax = std::max(grMax, c.getGainReductionDb());
            }
            if (grOut) *grOut = grMax;
            return v;
        };
        const AutoCompressor::Mode glue { 2.0f, 20.0f, 120.0f, 8.0f, 15.0f };
        const AutoCompressor::Mode snap { 4.0f, 5.0f, 80.0f, 3.0f, 5.0f };

        auto quiet = syllables(-32.0, 7.0), hot = syllables(-10.0, 7.0);
        float grQ = 0, grH = 0;
        auto oq = run(quiet, 0.5f, glue, &grQ);
        auto oh = run(hot, 0.5f, glue, &grH);
        check(grQ > 2.0f && std::abs(grQ - grH) < 1.0f, "Comprime lo mismo una voz grabada a -32 dBFS que a -10 dBFS (no depende del nivel)",
              "reducción máx " + num(grQ, 1) + " dB y " + num(grH, 1) + " dB");

        auto oq7 = run(quiet, 0.75f, glue);
        const double spreadIn = syllableSpread(quiet), spreadOut = syllableSpread(oq7);
        check(spreadOut < spreadIn - 2.0, "Empareja (AMOUNT 75 %, Glue): la diferencia entre sílabas fuertes y suaves se achica",
              num(spreadIn, 1) + " dB -> " + num(spreadOut, 1) + " dB");

        auto o0 = run(quiet, 0.0f, glue);
        double d = 0.0;
        for (size_t i = 0; i < o0.size(); ++i) d = std::max(d, (double) std::abs(o0[i] - quiet[i]));
        check(d == 0.0, "AMOUNT 0: no toca nada");

        const size_t a = (size_t) (3.0 * sr), b = (size_t) (7.0 * sr);
        double worst = 0.0;
        std::string det;
        for (float am : { 0.25f, 0.5f, 0.75f, 1.0f })
        {
            for (auto m : { glue, snap })
            {
                auto o = run(quiet, am, m);
                const double g = db(rms(o, a, b) / rms(quiet, a, b));
                worst = std::max(worst, std::abs(g));
                det += num(g, 1) + " ";
            }
        }
        check(worst < 3.0, "Makeup automático: el volumen se mueve menos de 3 dB en todo el recorrido", det + "dB");

        float grMore = 0, grLess = 0;
        run(quiet, 1.0f, glue, &grMore);
        run(quiet, 0.25f, glue, &grLess);
        check(grMore > grLess + 3.0f, "Más AMOUNT, más compresión", num(grLess, 1) + " -> " + num(grMore, 1) + " dB");
    }

    // ---- DeEsser ----
    {
        std::mt19937 rng(4);
        std::normal_distribution<float> g(0.0f, 1.0f);
        auto make = [&](double levelDb)
        {
            // 1 s de vocal (armónicos hasta ~2.5 kHz), 150 ms de "sss" (ruido filtrado arriba de 5 kHz), 1 s de vocal
            std::vector<float> v((size_t) (2.15 * sr));
            const double a = std::pow(10.0, levelDb / 20.0);
            float hp1 = 0, prev = 0;
            for (size_t i = 0; i < v.size(); ++i)
            {
                const double t = i / sr;
                if (t >= 1.0 && t < 1.15)
                {
                    const float x = g(rng);
                    hp1 = 0.2f * (hp1 + x - prev);   // pasa-altos tosco
                    prev = x;
                    v[i] = (float) (a * 2.5 * hp1);
                }
                else
                {
                    double s = 0.0;
                    for (int h = 1; h <= 12; ++h) s += std::sin(2.0 * kPi * 210.0 * h * t) / (h * h * 0.3 + 1);
                    v[i] = (float) (a * 0.5 * s);
                }
            }
            return v;
        };
        auto run = [](std::vector<float> v, float amount)
        {
            DeEsser d;
            d.prepare(sr);
            d.setAmount(amount);
            for (size_t st = 0; st < v.size(); st += 256) d.process(v.data() + st, nullptr, (int) std::min<size_t>(256, v.size() - st));
            return v;
        };
        for (double lvl : { -30.0, -8.0 })
        {
            auto in = make(lvl);
            auto out = run(in, 0.6f);
            const size_t s0 = (size_t) (1.03 * sr), s1 = (size_t) (1.14 * sr), v0 = (size_t) (1.5 * sr), v1 = (size_t) (2.1 * sr);
            const double sss = db(rms(out, s0, s1) / rms(in, s0, s1)), vowel = db(rms(out, v0, v1) / rms(in, v0, v1));
            check(sss < -4.0 && std::abs(vowel) < 0.5, "De-esser a " + num(lvl, 0) + " dBFS: baja la \"s\" y deja la vocal",
                  "s " + num(sss, 1) + " dB, vocal " + num(vowel, 2) + " dB");
        }
        auto in = make(-20.0);
        auto o0 = run(in, 0.0f);
        double d = 0.0;
        for (size_t i = 1000; i < in.size(); ++i) d = std::max(d, (double) std::abs(o0[i] - in[i]));
        check(d < 1e-5, "De-esser en 0: sale igual (la división en bandas suma exacto)", num(d, 7));
    }

    std::cout << (failures == 0 ? "\nTODO OK" : "\nHAY FALLAS: " + std::to_string(failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
