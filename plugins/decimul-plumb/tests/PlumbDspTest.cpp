// Test del motor de Plumb (medidor de loudness), solo biblioteca estándar, sin JUCE.
// Usa las señales de prueba de EBU Tech 3341 (loudness) y 3342 (rango de loudness), generadas acá mismo.
// Se compila suelto con tests/build_dsp.bat o con cmake -DDECIMU_PLUMB_TESTS=ON (objetivo PlumbDspTest).
// Todo debe decir "TODO OK".

#include "PlumbDsp.h"
#include <chrono>
#include <cstdio>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using namespace plumb;

namespace
{
    int failures = 0;
    double sr = 48000.0;

    void check(bool ok, const std::string& what, const std::string& detail = {})
    {
        std::cout << (ok ? "[ OK ] " : "[FAIL] ") << what << (detail.empty() ? "" : "  -> " + detail) << std::endl;
        if (!ok)
            ++failures;
    }

    std::string num(double v, int prec = 2)
    {
        char buf[64];
        std::snprintf(buf, sizeof buf, "%.*f", prec, v);
        return buf;
    }

    double dbOf(double lin) { return 20.0 * std::log10(std::max(lin, 1.0e-12)); }

    struct Stereo { std::vector<float> l, r; };

    // Tramos de seno de 1 kHz en los dos canales: (segundos, dBFS de pico).
    Stereo segments(std::initializer_list<std::pair<double, double>> parts, double freq = 1000.0)
    {
        Stereo s;
        double phase = 0.0;
        for (auto [secs, db] : parts)
        {
            const int n = (int) std::lround(secs * sr);
            const double a = std::pow(10.0, db / 20.0);
            for (int i = 0; i < n; ++i)
            {
                const float v = (float) (a * std::sin(phase));
                phase += 2.0 * kPi * freq / sr;
                s.l.push_back(v);
                s.r.push_back(v);
            }
        }
        return s;
    }

    void feed(LoudnessMeter& m, const Stereo& s, int block = 512, bool integrate = true)
    {
        for (size_t start = 0; start < s.l.size(); start += (size_t) block)
        {
            const int n = (int) std::min<size_t>((size_t) block, s.l.size() - start);
            const float* ch[2] = { s.l.data() + start, s.r.data() + start };
            m.process(ch, 2, n, integrate);
        }
    }

    LoudnessMeter measure(const Stereo& s, int block = 512)
    {
        LoudnessMeter m;
        m.prepare(sr);
        feed(m, s, block);
        return m;
    }
}

int main()
{
    std::cout << "Plumb: motor del medidor (EBU Tech 3341 / 3342)\n\n";

    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        sr = rate;
        const std::string tag = " @" + num(rate / 1000.0, 1) + " kHz";

        // 3341 caso 1: seno estéreo de 1 kHz a -23 dBFS -> M, S, I = -23.0 (+-0.1)
        {
            auto m = measure(segments({ { 20.0, -23.0 } }));
            check(std::abs(m.momentary() + 23.0) < 0.1 && std::abs(m.shortTerm() + 23.0) < 0.1 && std::abs(m.integrated() + 23.0) < 0.1,
                  "3341 #1: 1 kHz a -23 dBFS mide -23 LUFS (M, S, I)" + tag,
                  num(m.momentary()) + " / " + num(m.shortTerm()) + " / " + num(m.integrated()));
        }
        // 3341 caso 2: -33 dBFS -> -33.0
        {
            auto m = measure(segments({ { 20.0, -33.0 } }));
            check(std::abs(m.integrated() + 33.0) < 0.1, "3341 #2: -33 dBFS mide -33 LUFS" + tag, num(m.integrated()));
        }
        // 3341 caso 3: -36 / -23 / -36 (10 / 60 / 10 s) -> I = -23 (compuerta relativa)
        {
            auto m = measure(segments({ { 10.0, -36.0 }, { 60.0, -23.0 }, { 10.0, -36.0 } }));
            check(std::abs(m.integrated() + 23.0) < 0.1, "3341 #3: la compuerta relativa saca los tramos bajos" + tag, num(m.integrated()));
        }
        // 3341 caso 4: -72 / -36 / -23 / -36 / -72 -> I = -23 (compuerta absoluta)
        {
            auto m = measure(segments({ { 10.0, -72.0 }, { 10.0, -36.0 }, { 60.0, -23.0 }, { 10.0, -36.0 }, { 10.0, -72.0 } }));
            check(std::abs(m.integrated() + 23.0) < 0.1, "3341 #4: compuerta absoluta (-70 LUFS) y relativa" + tag, num(m.integrated()));
        }
        // 3341 caso 5: -26 / -20 / -26 (20 / 20.1 / 20 s) -> I = -23
        {
            auto m = measure(segments({ { 20.0, -26.0 }, { 20.1, -20.0 }, { 20.0, -26.0 } }));
            check(std::abs(m.integrated() + 23.0) < 0.1, "3341 #5: -26 / -20 / -26 da -23 LUFS" + tag, num(m.integrated()));
        }
    }
    sr = 48000.0;

    // ---- K-weighting: graves pesan menos, agudos un poco más ----
    {
        auto lo = measure(segments({ { 5.0, -23.0 } }, 40.0));
        auto hi = measure(segments({ { 5.0, -23.0 } }, 4000.0));
        check(lo.integrated() < -23.0 - 0.5 && hi.integrated() > -23.0 + 2.0,
              "Filtro K: 40 Hz mide menos y 4 kHz mide más que 1 kHz", num(lo.integrated()) + " / " + num(hi.integrated()));
    }

    // ---- Momentáneo y corto siguen al material ----
    {
        LoudnessMeter m;
        m.prepare(sr);
        feed(m, segments({ { 5.0, -20.0 } }));
        feed(m, segments({ { 0.5, -40.0 } }));
        const double mAfter = m.momentary(), sAfter = m.shortTerm();
        check(std::abs(mAfter + 40.0) < 0.2 && sAfter > -30.0, "Momentáneo (400 ms) baja enseguida; corto (3 s) todavía no",
              num(mAfter) + " / " + num(sAfter));
        check(std::abs(m.momentaryMaximum() + 20.0) < 0.1, "Guarda el máximo momentáneo", num(m.momentaryMaximum()));
    }

    // ---- Tamaños de bloque raros dan lo mismo ----
    {
        auto s = segments({ { 10.0, -18.0 } });
        auto a = measure(s, 512), b = measure(s, 7), c = measure(s, 4096);
        check(std::abs(a.integrated() - b.integrated()) < 0.01 && std::abs(a.integrated() - c.integrated()) < 0.01,
              "Bloques de 512, 7 y 4096 muestras dan el mismo integrado", num(a.integrated(), 3) + " / " + num(b.integrated(), 3) + " / " + num(c.integrated(), 3));
    }

    // ---- Mono: un solo canal mide 3 dB menos que el mismo seno en los dos ----
    {
        LoudnessMeter m;
        m.prepare(sr);
        auto s = segments({ { 10.0, -20.0 } });
        for (size_t st = 0; st < s.l.size(); st += 512)
        {
            const float* ch[1] = { s.l.data() + st };
            m.process(ch, 1, (int) std::min<size_t>(512, s.l.size() - st), true);
        }
        check(std::abs(m.integrated() + 23.01) < 0.1, "Mono: -20 dBFS en un canal da -23 LUFS (3 dB menos que en los dos canales, BS.1770)", num(m.integrated()));
    }

    // ---- Integrar solo cuando se pide (transporte) ----
    {
        LoudnessMeter m;
        m.prepare(sr);
        feed(m, segments({ { 10.0, -30.0 } }), 512, false);
        feed(m, segments({ { 10.0, -18.0 } }), 512, true);
        check(std::abs(m.integrated() + 18.0) < 0.15, "Con el transporte parado no suma al integrado", num(m.integrated()));
        m.reset();
        check(m.integrated() <= kSilenceLufs && m.truePeakMaximum() == 0.0, "RESET borra integrado y máximos");
    }

    // ---- Rango de loudness (EBU Tech 3342) ----
    {
        auto a = measure(segments({ { 20.0, -20.0 }, { 20.0, -30.0 } }));
        check(std::abs(a.loudnessRange() - 10.0) < 1.0, "3342 #1: -20 / -30 dBFS da LRA 10 LU (+-1)", num(a.loudnessRange()));
        auto b = measure(segments({ { 20.0, -20.0 }, { 20.0, -15.0 } }));
        check(std::abs(b.loudnessRange() - 5.0) < 1.0, "3342 #2: -20 / -15 dBFS da LRA 5 LU (+-1)", num(b.loudnessRange()));
        auto c = measure(segments({ { 20.0, -40.0 }, { 20.0, -20.0 } }));
        check(std::abs(c.loudnessRange() - 20.0) < 1.0, "3342 #3: -40 / -20 dBFS da LRA 20 LU (+-1)", num(c.loudnessRange()));
        auto d = measure(segments({ { 20.0, -50.0 }, { 20.0, -35.0 }, { 20.0, -20.0 }, { 20.0, -35.0 }, { 20.0, -50.0 } }));
        check(std::abs(d.loudnessRange() - 15.0) < 1.0, "3342 #4: la compuerta relativa (-20 LU) saca los -50", num(d.loudnessRange()));
        auto e = measure(segments({ { 30.0, -18.0 } }));
        check(e.loudnessRange() < 0.3, "Material parejo: LRA casi 0", num(e.loudnessRange()));
    }

    // ---- Pico real ----
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        sr = rate;
        // seno a fs/4 con fase 45°: las muestras quedan en +-0.707 pero el pico verdadero es 1.0 (0 dBTP)
        Stereo s;
        for (int i = 0; i < (int) sr; ++i)
        {
            const float v = (float) std::sin(2.0 * kPi * 0.25 * i + kPi / 4.0) * 0.5f;
            s.l.push_back(v);
            s.r.push_back(v);
        }
        auto m = measure(s);
        const double tpDb = dbOf(m.truePeakMaximum()), spDb = dbOf(m.samplePeakMaximum());
        check(std::abs(tpDb - dbOf(0.5)) < (rate < 96000.0 ? 0.3 : 0.7) && std::abs(spDb - dbOf(0.5 * 0.7071)) < 0.05,
              "Pico real ve el pico entre muestras (fs/4, fase 45°; a 96 kHz sobremuestrea 2x y tolera 0.7 dB) @" + num(rate / 1000.0, 1) + " kHz",
              "muestra " + num(spDb) + " dB, real " + num(tpDb) + " dBTP (esperado " + num(dbOf(0.5)) + ")");
    }
    sr = 48000.0;
    {
        // 997 Hz a -6 dBFS: el pico real coincide con el de las muestras (+-0.1)
        auto m = measure(segments({ { 2.0, -6.0 } }, 997.0));
        check(std::abs(dbOf(m.truePeakMaximum()) + 6.0) < 0.1, "Seno grave: pico real = pico de muestra", num(dbOf(m.truePeakMaximum())));
        // seno agudo con pico entre muestras: 11 kHz, varias fases
        double worst = 0.0;
        for (double ph = 0.0; ph < 1.0; ph += 0.1)
        {
            Stereo s;
            for (int i = 0; i < 24000; ++i)
            {
                const float v = (float) (0.5 * std::sin(2.0 * kPi * 11000.0 * i / sr + ph));
                s.l.push_back(v);
                s.r.push_back(v);
            }
            auto mm = measure(s);
            worst = std::max(worst, std::abs(dbOf(mm.truePeakMaximum()) - dbOf(0.5)));
        }
        check(worst < 0.5, "Seno de 11 kHz en distintas fases: pico real con error < 0.5 dB", "peor " + num(worst) + " dB");
    }

    // ---- Correlación ----
    {
        LoudnessMeter m;
        m.prepare(sr);
        auto s = segments({ { 3.0, -12.0 } });
        feed(m, s);
        const double same = m.correlation();
        for (auto& v : s.r) v = -v;
        feed(m, s);
        const double inv = m.correlation();
        std::mt19937 rng(3);
        std::normal_distribution<float> g(0.0f, 0.1f);
        for (size_t i = 0; i < s.l.size(); ++i) { s.l[i] = g(rng); s.r[i] = g(rng); }
        feed(m, s);
        const double unc = m.correlation();
        check(same > 0.99 && inv < -0.99 && std::abs(unc) < 0.15, "Correlación: +1 mono, -1 fase invertida, ~0 ruido distinto",
              num(same) + " / " + num(inv) + " / " + num(unc));
    }

    // ---- Silencio y valores extremos ----
    {
        LoudnessMeter m;
        m.prepare(sr);
        Stereo s;
        s.l.assign(48000 * 5, 0.0f);
        s.r = s.l;
        feed(m, s);
        check(m.integrated() <= kSilenceLufs && m.loudnessRange() == 0.0 && m.momentary() <= kSilenceLufs, "Silencio: sin lectura (no NaN)");
        Stereo loud = segments({ { 3.0, 6.0 } });
        feed(m, loud);
        check(std::isfinite(m.integrated()) && m.integrated() > 0.0, "Señal muy fuerte (+6 dBFS): lectura finita", num(m.integrated()));
    }

    // ---- Velocidad ----
    {
        auto s = segments({ { 60.0, -18.0 } });
        LoudnessMeter m;
        m.prepare(sr);
        const auto t0 = std::chrono::steady_clock::now();
        feed(m, s);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        const double speed = 60.0 / std::max(secs, 1e-6);
        check(speed > 40.0, "Velocidad: más de 40x tiempo real en estéreo a 48 kHz", num(speed, 0) + "x");
    }

    std::cout << (failures == 0 ? "\nTODO OK" : "\nHAY FALLAS: " + std::to_string(failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
