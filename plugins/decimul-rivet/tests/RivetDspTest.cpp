// Test del motor de Rivet (reverb de placa y resorte), solo biblioteca estándar, sin JUCE.
// Se compila suelto con tests/build_dsp.bat o con cmake -DDECIMU_RIVET_TESTS=ON (objetivo RivetDspTest).
// Todo debe decir "TODO OK".

#include "RivetDsp.h"
#include <chrono>
#include <cstdio>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using namespace rivet;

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

    int secs(double s) { return (int) std::lround(s * sr); }

    struct IR { std::vector<float> l, r; };

    // Respuesta a un impulso, solo la reverb (MIX 100).
    IR impulse(Params p, double seconds, int block = 256)
    {
        p.mix = 100.0f;
        Reverb rv;
        rv.prepare(sr);
        rv.setParams(p);
        IR ir;
        ir.l.assign((size_t) secs(seconds), 0.0f);
        ir.r = ir.l;
        ir.l[0] = ir.r[0] = 1.0f;
        for (size_t st = 0; st < ir.l.size(); st += (size_t) block)
            rv.process(ir.l.data() + st, ir.r.data() + st, (int) std::min<size_t>((size_t) block, ir.l.size() - st));
        return ir;
    }

    // RT60 medido con la integración de Schroeder (de -5 a -25 dB, extrapolado a 60).
    double measureRt60(const IR& ir)
    {
        const size_t n = ir.l.size();
        std::vector<double> e(n + 1, 0.0);
        for (size_t i = n; i-- > 0;)
            e[i] = e[i + 1] + (double) ir.l[i] * ir.l[i] + (double) ir.r[i] * ir.r[i];
        const double total = e[0];
        double t5 = -1, t25 = -1;
        for (size_t i = 0; i < n; ++i)
        {
            const double db = 10.0 * std::log10(std::max(e[i] / total, 1e-30));
            if (t5 < 0 && db <= -5.0) t5 = (double) i / sr;
            if (t25 < 0 && db <= -25.0) { t25 = (double) i / sr; break; }
        }
        if (t5 < 0 || t25 < 0) return -1.0;
        return (t25 - t5) * 3.0;
    }

    double energy(const std::vector<float>& v, int from, int to)
    {
        double s = 0.0;
        for (int i = from; i < std::min(to, (int) v.size()); ++i) s += (double) v[(size_t) i] * v[(size_t) i];
        return s;
    }

    // Energía por encima de una frecuencia (DFT gruesa por bandas sobre un tramo).
    double bandEnergy(const std::vector<float>& v, int from, int len, double f0, double f1)
    {
        double s = 0.0;
        for (double f = f0; f < f1; f *= 1.06)
        {
            double re = 0.0, im = 0.0;
            for (int i = 0; i < len; ++i)
            {
                const double w = 2.0 * kPi * f * i / sr;
                const double win = 0.5 - 0.5 * std::cos(2.0 * kPi * i / (len - 1));
                re += v[(size_t) (from + i)] * win * std::cos(w);
                im += v[(size_t) (from + i)] * win * std::sin(w);
            }
            s += re * re + im * im;
        }
        return s;
    }
}

int main()
{
    std::cout << "Rivet: motor de la reverb de placa y resorte\n\n";

    // ---- MIX 0: sale la entrada exacta ----
    {
        Reverb rv;
        rv.prepare(sr);
        Params p;
        p.mix = 0.0f;
        rv.setParams(p);
        std::vector<float> l(4800), r(4800);
        for (int i = 0; i < 4800; ++i) { l[(size_t) i] = (float) std::sin(i * 0.03); r[(size_t) i] = 0.5f; }
        auto ol = l, orr = r;
        rv.process(ol.data(), orr.data(), 4800);
        double d = 0.0;
        for (int i = 0; i < 4800; ++i) d = std::max(d, (double) std::max(std::abs(ol[(size_t) i] - l[(size_t) i]), std::abs(orr[(size_t) i] - r[(size_t) i])));
        check(d == 0.0, "MIX 0: sale la entrada exacta (sin latencia)", num(d, 8));
    }

    for (Mode mode : { Mode::plate, Mode::spring })
    {
        const std::string tag = mode == Mode::plate ? "PLACA" : "RESORTE";
        Params p;
        p.mode = mode;
        p.predelayMs = 0.0f;
        p.lowCutHz = 20.0f;

        // ---- DECAY alarga la cola y el RT60 que se muestra se parece al medido ----
        double last = 0.0;
        bool monotonic = true, close = true;
        std::string detail;
        for (float d : { 20.0f, 50.0f, 80.0f })
        {
            p.decay = d;
            auto ir = impulse(p, 14.0);
            const double rt = measureRt60(ir);
            Reverb ref;
            ref.prepare(sr);
            ref.setParams(p);
            const double shown = ref.approxRt60();
            if (rt <= last) monotonic = false;
            if (rt < 0 || std::abs(rt - shown) / shown > 0.45) close = false;
            last = rt;
            detail += "DECAY " + num(d, 0) + ": " + num(rt) + " s (muestra " + num(shown) + ") ";
        }
        check(monotonic, tag + ": más DECAY, cola más larga", detail);
        check(close, tag + ": el RT60 que muestra la UI está a menos de 45 % del medido", detail);

        // ---- estéreo: L y R distintos; WIDTH 0 los iguala ----
        {
            p.decay = 50.0f;
            auto ir = impulse(p, 2.0);
            double diff = 0.0, sum = 0.0;
            for (size_t i = 0; i < ir.l.size(); ++i) { diff += std::abs(ir.l[i] - ir.r[i]); sum += std::abs(ir.l[i]) + std::abs(ir.r[i]); }
            Params mono = p;
            mono.width = 0.0f;
            auto irm = impulse(mono, 2.0);
            double dm = 0.0;
            for (size_t i = 0; i < irm.l.size(); ++i) dm = std::max(dm, (double) std::abs(irm.l[i] - irm.r[i]));
            check(diff / sum > 0.3 && dm < 1e-6, tag + ": cola estéreo (L y R distintos) y WIDTH 0 la hace mono", num(diff / sum) + " / " + num(dm, 8));
        }

        // ---- PREDELAY ----
        {
            Params q = p;
            q.predelayMs = 100.0f;
            auto ir = impulse(q, 0.5);
            const double before = energy(ir.l, 0, secs(0.099)) + energy(ir.r, 0, secs(0.099));
            const double after = energy(ir.l, secs(0.1), secs(0.4)) + energy(ir.r, secs(0.1), secs(0.4));
            check(before < 1e-12 && after > 1e-4, tag + ": PREDELAY 100 ms: nada antes, la reverb arranca después");
        }

        // ---- estable al máximo y vuelve al silencio ----
        {
            Reverb rv;
            rv.prepare(sr);
            Params q = p;
            q.decay = 100.0f;
            q.size = 100.0f;
            q.character = 100.0f;
            q.tone = 100.0f;
            q.mix = 100.0f;
            rv.setParams(q);
            std::mt19937 rng(1);
            std::normal_distribution<float> g(0.0f, 0.3f);
            std::vector<float> l((size_t) secs(20.0)), r;
            for (int i = 0; i < secs(5.0); ++i) l[(size_t) i] = g(rng);
            r = l;
            bool finite = true;
            float mx = 0.0f;
            for (size_t st = 0; st < l.size(); st += 512)
            {
                const int n = (int) std::min<size_t>(512, l.size() - st);
                rv.process(l.data() + st, r.data() + st, n);
                for (int i = 0; i < n; ++i)
                {
                    finite = finite && std::isfinite(l[st + (size_t) i]);
                    mx = std::max(mx, std::abs(l[st + (size_t) i]));
                }
            }
            const double tail = energy(l, secs(19.0), secs(20.0));
            const double body = energy(l, secs(4.0), secs(5.0));
            check(finite && mx < 8.0f && tail < body * 1e-2, tag + ": al máximo de todo es estable y la cola se apaga",
                  "pico " + num(mx) + ", cola/cuerpo " + num(10.0 * std::log10(tail / body + 1e-30), 1) + " dB");
        }
    }

    // ---- RESORTE: ancho de banda limitado y "chirrido" (dispersión) ----
    {
        Params p;
        p.mode = Mode::spring;
        p.predelayMs = 0.0f;
        p.lowCutHz = 20.0f;
        p.tone = 50.0f;
        auto ir = impulse(p, 1.0);
        const double lo = bandEnergy(ir.l, secs(0.02), 4096, 300.0, 3000.0);
        const double hi = bandEnergy(ir.l, secs(0.02), 4096, 9000.0, 18000.0);
        check(hi < lo * 0.01, "RESORTE: poca energía arriba de 9 kHz (como un resorte real)", num(10.0 * std::log10(hi / lo), 1) + " dB");

        // dispersión: el agudo (3-4.5 kHz) llega después que el grave (300-800 Hz); con DRIP alto la diferencia es mayor
        auto lag = [&](float drip)
        {
            Params q = p;
            q.character = drip;
            q.decay = 0.0f;
            auto r = impulse(q, 0.3);
            auto centroid = [&](double f0, double f1)
            {
                Biquad hp1, hp2, lp1, lp2;
                hp1.setHighpass(sr, f0, 0.707); hp2.setHighpass(sr, f0, 0.707);
                lp1.setLowpass(sr, f1, 0.707); lp2.setLowpass(sr, f1, 0.707);
                double e = 0, m = 0;
                for (int i = 0; i < secs(0.1); ++i)
                {
                    const double y = lp2.process(lp1.process(hp2.process(hp1.process(r.l[(size_t) i]))));
                    e += y * y;
                    m += y * y * i;
                }
                return m / e / sr * 1000.0;
            };
            return centroid(3000.0, 4500.0) - centroid(300.0, 800.0);
        };
        const double lLo = lag(0.0f), lHi = lag(100.0f);
        check(lHi > 4.0 && lHi > lLo + 3.0, "RESORTE: chirrido (el agudo llega después que el grave) y DRIP lo agranda",
              "DRIP 0: " + num(lLo, 1) + " ms, DRIP 100: " + num(lHi, 1) + " ms");
    }
    // ---- PLACA: densa (sin ecos sueltos) ----
    {
        Params p;
        p.mode = Mode::plate;
        p.predelayMs = 0.0f;
        p.decay = 60.0f;
        auto ir = impulse(p, 1.0);
        // en 200-400 ms, la proporción de muestras "casi cero" tiene que ser baja (cola densa)
        int zeros = 0;
        double rmsv = std::sqrt(energy(ir.l, secs(0.2), secs(0.4)) / secs(0.2));
        for (int i = secs(0.2); i < secs(0.4); ++i) if (std::abs(ir.l[(size_t) i]) < rmsv * 0.05) ++zeros;
        check((double) zeros / secs(0.2) < 0.1, "PLACA: cola densa (pocas muestras casi en cero)", num(100.0 * zeros / secs(0.2), 1) + " %");
    }

    // ---- cambio de modo sin clic ----
    {
        Reverb rv;
        rv.prepare(sr);
        Params p;
        p.mix = 50.0f;
        rv.setParams(p);
        std::vector<float> l((size_t) secs(2.0)), r;
        for (int i = 0; i < secs(2.0); ++i) l[(size_t) i] = 0.3f * (float) std::sin(2.0 * kPi * 220.0 * i / sr);
        r = l;
        double worst = 0.0;
        float prev = 0.0f;
        for (size_t st = 0; st < l.size(); st += 256)
        {
            if (st == (size_t) secs(1.0)) { p.mode = Mode::spring; rv.setParams(p); }
            const int n = (int) std::min<size_t>(256, l.size() - st);
            rv.process(l.data() + st, r.data() + st, n);
            for (int i = 0; i < n; ++i)
            {
                if (st + (size_t) i > (size_t) secs(0.9))
                    worst = std::max(worst, (double) std::abs(l[st + (size_t) i] - prev));
                prev = l[st + (size_t) i];
            }
        }
        // un seno de 220 Hz a 0.3 cambia como mucho ~0.0086 por muestra; dejamos margen para la reverb
        check(worst < 0.08, "Cambio de PLACA a RESORTE sin clic", "salto máx " + num(worst, 4));
    }

    // ---- SACUDÓN ----
    {
        Reverb rv;
        rv.prepare(sr);
        Params p;
        p.mode = Mode::spring;
        p.mix = 100.0f;
        rv.setParams(p);
        rv.shake();
        std::vector<float> l((size_t) secs(1.0), 0.0f), r = l;
        rv.process(l.data(), r.data(), (int) l.size());
        check(energy(l, 0, secs(1.0)) > 1e-2, "SHAKE: suena sin entrada (como patear el amplificador)");
    }

    // ---- mono, bloques raros y 44.1 / 96 kHz ----
    {
        bool ok = true;
        for (double rate : { 44100.0, 96000.0 })
            for (Mode m : { Mode::plate, Mode::spring })
            {
                sr = rate;
                Params p;
                p.mode = m;
                auto ir = impulse(p, 2.0, 7);
                for (float v : ir.l) ok = ok && std::isfinite(v);
                ok = ok && energy(ir.l, 0, secs(1.0)) > 1e-4;
            }
        sr = 48000.0;
        Reverb rv;
        rv.prepare(sr);
        std::vector<float> m(4096, 0.0f);
        m[0] = 1.0f;
        rv.process(m.data(), nullptr, 4096);
        for (float v : m) ok = ok && std::isfinite(v);
        check(ok, "44.1 y 96 kHz, bloques de 7 muestras y mono: todo finito y suena");
    }

    // ---- velocidad ----
    for (Mode m : { Mode::plate, Mode::spring })
    {
        Reverb rv;
        rv.prepare(sr);
        Params p;
        p.mode = m;
        rv.setParams(p);
        std::vector<float> l((size_t) secs(30.0)), r;
        for (size_t i = 0; i < l.size(); ++i) l[i] = (float) std::sin(i * 0.01) * 0.3f;
        r = l;
        const auto t0 = std::chrono::steady_clock::now();
        for (size_t st = 0; st < l.size(); st += 512)
            rv.process(l.data() + st, r.data() + st, (int) std::min<size_t>(512, l.size() - st));
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        check(30.0 / s > 20.0, std::string("Velocidad ") + (m == Mode::plate ? "PLACA" : "RESORTE") + ": más de 20x tiempo real", num(30.0 / s, 0) + "x");
    }

    std::cout << (failures == 0 ? "\nTODO OK" : "\nHAY FALLAS: " + std::to_string(failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
