// Test del motor de Trowel (rider de voz), solo biblioteca estándar, sin JUCE.
// Se compila suelto con tests/build_dsp.bat o con cmake -DDECIMU_TROWEL_TESTS=ON (objetivo TrowelDspTest).
// Todo debe decir "TODO OK".

#include "TrowelDsp.h"
#include <chrono>
#include <cstdio>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using namespace trowel;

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

    // Una "voz" de juguete: armónicos de 200 Hz con un poco de vibrato, a un nivel de pico dado.
    void voice(std::vector<float>& v, int from, int n, double db)
    {
        const double a = std::pow(10.0, db / 20.0);
        double ph = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double f = 200.0 * (1.0 + 0.01 * std::sin(2.0 * kPi * 5.0 * i / sr));
            ph += 2.0 * kPi * f / sr;
            double s = 0.0;
            for (int h = 1; h <= 8; ++h) s += std::sin(h * ph) / h;
            v[(size_t) (from + i)] = (float) (a * s * 0.55);
        }
    }

    // Nivel con filtro K (como mide el rider) de un tramo, en dB (mono contado como dos canales).
    double levelOf(const std::vector<float>& v, int from, int to)
    {
        KWeighting k;
        k.prepare(sr);
        double s = 0.0;
        int n = 0;
        for (int i = 0; i < to; ++i)
        {
            const double y = k.process(v[(size_t) i]);
            if (i >= from) { s += y * y; ++n; }
        }
        return -0.691 + 10.0 * std::log10(2.0 * s / std::max(1, n) + 1e-20);
    }

    struct Out { std::vector<float> l; std::vector<double> gain; };

    Out run(const std::vector<float>& in, const Params& p, const std::vector<float>* sc = nullptr, int block = 256)
    {
        Rider r;
        r.setParams(p);
        r.prepare(sr);
        Out o;
        o.l = in;
        o.gain.resize(in.size());
        for (size_t st = 0; st < in.size(); st += (size_t) block)
        {
            const int n = (int) std::min<size_t>((size_t) block, in.size() - st);
            r.process(o.l.data() + st, nullptr, sc != nullptr ? sc->data() + st : nullptr, nullptr, n);
            for (int i = 0; i < n; ++i) o.gain[st + (size_t) i] = r.gainDecibels();
        }
        return o;
    }
}

int main()
{
    std::cout << "Trowel: motor del rider de voz\n\n";

    Params base;
    base.targetDb = -20.0f;
    base.rangeDb = 12.0f;
    base.speed = 60.0f;
    base.floorDb = -50.0f;

    // ---- Lleva una voz baja y una alta a la meta ----
    {
        std::vector<float> in((size_t) secs(12.0), 0.0f);
        voice(in, 0, secs(6.0), -26.0);          // baja
        voice(in, secs(6.0), secs(6.0), -10.0);  // alta
        const double inLo = levelOf(in, secs(3.0), secs(6.0)), inHi = levelOf(in, secs(9.0), secs(12.0));
        auto o = run(in, base);
        const double outLo = levelOf(o.l, secs(3.0), secs(6.0)), outHi = levelOf(o.l, secs(9.0), secs(12.0));
        check(std::abs(outLo - base.targetDb) < 1.0 && std::abs(outHi - base.targetDb) < 1.0,
              "Voz baja y voz alta terminan cerca de la meta (-20)",
              "entrada " + num(inLo) + " / " + num(inHi) + " -> salida " + num(outLo) + " / " + num(outHi));
        check(o.gain[(size_t) secs(5.9)] > 3.0 && o.gain[(size_t) secs(11.9)] < -3.0, "Sube la parte baja y baja la alta",
              num(o.gain[(size_t) secs(5.9)]) + " dB / " + num(o.gain[(size_t) secs(11.9)]) + " dB");
    }

    // ---- Respeta el rango ----
    {
        Params p = base;
        p.rangeDb = 4.0f;
        std::vector<float> in((size_t) secs(6.0), 0.0f);
        voice(in, 0, secs(6.0), -36.0);   // muy baja: necesitaría unos +16 dB
        auto o = run(in, p);
        double mx = 0.0;
        for (double g : o.gain) mx = std::max(mx, std::abs(g));
        check(mx <= 4.0 + 1e-6 && o.gain.back() > 3.8, "RANGE 4 dB: nunca corrige más de 4 dB", "máx " + num(mx) + " dB");
    }

    // ---- En el silencio no sube el ruido ----
    {
        std::vector<float> in((size_t) secs(10.0), 0.0f);
        voice(in, 0, secs(4.0), -14.0);             // voz fuerte: el rider baja
        std::mt19937 rng(9);
        std::normal_distribution<float> g(0.0f, 0.0006f);   // ruido de sala ~ -64 dBFS
        for (int i = secs(4.0); i < secs(10.0); ++i) in[(size_t) i] = g(rng);
        auto o = run(in, base);
        const double atEnd = o.gain[(size_t) secs(4.0) - 1];
        const double settled = o.gain[(size_t) secs(4.2)];
        const double later = o.gain.back();
        check(std::abs(later - settled) < 0.05 && std::abs(later - atEnd) < 1.0,
              "Debajo de FLOOR congela la ganancia: el ruido de la pausa no sube",
              "al cortar la voz " + num(atEnd) + " dB, 0.2 s después " + num(settled) + " dB, 6 s después " + num(later) + " dB");
    }

    // ---- Frases con pausas al mismo nivel: la ganancia no se mueve entre frases ----
    {
        std::vector<float> in((size_t) secs(12.0), 0.0f);
        std::mt19937 rng(2);
        std::normal_distribution<float> g(0.0f, 0.0004f);
        for (auto& v : in) v = g(rng);
        for (int k = 0; k < 5; ++k)
            voice(in, secs(0.2 + k * 2.4), secs(1.6), -26.0);
        auto o = run(in, base);
        double lo = 1e9, hi = -1e9;
        for (int i = secs(5.0); i < secs(12.0); ++i) { lo = std::min(lo, o.gain[(size_t) i]); hi = std::max(hi, o.gain[(size_t) i]); }
        check(hi - lo < 1.5, "Frases iguales separadas por pausas: la ganancia queda casi quieta (no infla colas ni arranques)",
              "varía " + num(hi - lo) + " dB, alrededor de " + num(0.5 * (hi + lo)) + " dB");
    }

    // ---- Frase fuerte después de una baja: el arranque inflado dura poco ----
    {
        Params p = base;
        p.rangeDb = 9.0f;
        std::vector<float> in((size_t) secs(6.0), 0.0f);
        voice(in, 0, secs(3.0), -34.0);                // baja: el rider sube a +9
        voice(in, secs(3.3), secs(2.7), -12.0);        // fuerte, después de una pausa
        auto o = run(in, p);
        int over = 0;
        const int win = secs(0.02);
        for (int st = secs(3.3); st + win < secs(4.3); st += win)
            if (levelOf(o.l, st, st + win) > p.targetDb + 4.0) over += win;
        const double overMs = 1000.0 * over / sr;
        check(overMs < 150.0, "Frase fuerte después de una baja: el arranque pasa la meta +4 dB menos de 150 ms", num(overMs, 0) + " ms");
    }

    // ---- v0.2 LOOKAHEAD: el arranque de la frase fuerte casi no se pasa, y la salida es la entrada retrasada 10 ms ----
    {
        Params p = base;
        p.rangeDb = 9.0f;
        std::vector<float> in((size_t) secs(6.0), 0.0f);
        voice(in, 0, secs(3.0), -34.0);
        voice(in, secs(3.3), secs(2.7), -12.0);
        Rider r;
        r.setParams(p);
        r.prepare(sr);
        r.setLookahead(true);
        auto o = in;
        for (size_t st = 0; st < o.size(); st += 256)
            r.process(o.data() + st, nullptr, nullptr, nullptr, (int) std::min<size_t>(256, o.size() - st));
        const int lat = r.latencySamples();
        // se mide alineado: la salida está retrasada `lat`
        std::vector<float> al(o.begin() + lat, o.end());
        int over = 0;
        const int win = secs(0.02);
        for (int st = secs(3.3); st + win < secs(4.3); st += win)
            if (levelOf(al, st, st + win) > p.targetDb + 4.0) over += win;
        const double overMs = 1000.0 * over / sr;
        check(lat == secs(0.03) && overMs < 60.0, "LOOKAHEAD: la frase fuerte después de una baja pasa la meta +4 dB menos de 60 ms (sin: ~100 ms)",
              num(overMs, 0) + " ms, latencia " + std::to_string(lat) + " muestras");

        Rider m;
        m.setParams(base);
        m.prepare(sr);
        m.setLookahead(true);
        m.setManualRide(0.0, true);
        std::vector<float> t((size_t) secs(0.5));
        for (size_t i = 0; i < t.size(); ++i) t[i] = (float) std::sin(i * 0.05);
        auto t0 = t;
        m.process(t.data(), nullptr, nullptr, nullptr, (int) t.size());
        double d = 0.0;
        for (size_t i = (size_t) secs(0.03); i < t.size(); ++i) d = std::max(d, (double) std::abs(t[i] - t0[i - (size_t) secs(0.03)]));
        check(d < 1e-6, "LOOKAHEAD con ganancia 0 dB: sale la entrada exacta, retrasada 30 ms", num(d, 8));
    }

    // ---- SPEED: rápido llega antes que lento ----
    {
        std::vector<float> in((size_t) secs(4.0), 0.0f);
        voice(in, 0, secs(4.0), -30.0);
        Params fast = base, slow = base;
        fast.speed = 100.0f;
        slow.speed = 0.0f;
        auto a = run(in, fast), b = run(in, slow);
        const double ga = a.gain[(size_t) secs(0.5)], gb = b.gain[(size_t) secs(0.5)];
        check(ga > gb + 4.0, "SPEED alto corrige más rápido que bajo (medio segundo después)", num(ga) + " dB vs " + num(gb) + " dB");
        check(std::abs(speedToSeconds(0.0f) - 2.0) < 1e-9 && std::abs(speedToSeconds(100.0f) - 0.04) < 1e-9,
              "SPEED va de 2 s a 40 ms");
    }

    // ---- Con sidechain sigue a la música ----
    {
        Params p = base;
        p.useSidechain = true;
        p.offsetDb = 3.0f;
        std::vector<float> in((size_t) secs(16.0), 0.0f), music((size_t) secs(16.0), 0.0f);
        voice(in, 0, secs(16.0), -20.0);   // la voz no cambia
        std::mt19937 rng(4);
        std::normal_distribution<float> g(0.0f, 1.0f);
        for (int i = 0; i < secs(16.0); ++i)
            music[(size_t) i] = g(rng) * (i < secs(8.0) ? 0.02f : 0.08f);   // la música sube ~12 dB a los 8 s
        auto o = run(in, p, &music);
        const double vQuiet = levelOf(o.l, secs(5.0), secs(8.0)), vLoud = levelOf(o.l, secs(13.0), secs(16.0));
        const double mQuiet = levelOf(music, secs(5.0), secs(8.0)), mLoud = levelOf(music, secs(13.0), secs(16.0));
        check(vLoud - vQuiet > 8.0, "Sidechain: cuando la música sube, la voz sube con ella",
              "voz " + num(vQuiet) + " -> " + num(vLoud) + ", música " + num(mQuiet) + " -> " + num(mLoud));
        check(std::abs((vLoud - mLoud) - 3.0) < 1.5, "Sidechain: la voz queda OFFSET (+3 dB) arriba de la música",
              num(vLoud - mLoud) + " dB");
    }

    // ---- Modo manual: aplica el valor fijado ----
    {
        Rider r;
        r.setParams(base);
        r.prepare(sr);
        r.setManualRide(-6.0, true);
        std::vector<float> in((size_t) secs(1.0), 0.5f);
        r.process(in.data(), nullptr, nullptr, nullptr, (int) in.size());
        check(std::abs(20.0 * std::log10(in.back() / 0.5f) + 6.0) < 0.05, "Modo manual: aplica el ride fijado (-6 dB)",
              num(20.0 * std::log10(in.back() / 0.5f)) + " dB");
    }

    // ---- Sin clics: la ganancia cambia en rampas ----
    {
        std::vector<float> in((size_t) secs(3.0), 0.0f);
        voice(in, 0, secs(3.0), -40.0);
        Params p = base;
        p.speed = 100.0f;
        p.floorDb = -80.0f;
        auto o = run(in, p, nullptr, 1);
        double worstJump = 0.0;
        for (size_t i = 1; i < o.gain.size(); ++i) worstJump = std::max(worstJump, std::abs(o.gain[i] - o.gain[i - 1]));
        check(worstJump < 0.5, "Ganancia sin saltos grandes de una muestra a otra (velocidad máxima)", "salto máx " + num(worstJump, 3) + " dB");
    }

    // ---- Bloques raros y finitos ----
    {
        std::vector<float> in((size_t) secs(3.0), 0.0f);
        voice(in, 0, secs(3.0), -24.0);
        auto a = run(in, base, nullptr, 7), b = run(in, base, nullptr, 2048);
        double diff = 0.0;
        bool finite = true;
        for (size_t i = 0; i < in.size(); ++i)
        {
            diff = std::max(diff, (double) std::abs(a.l[i] - b.l[i]));
            finite = finite && std::isfinite(a.l[i]);
        }
        check(diff < 1e-5 && finite, "Bloques de 7 y 2048 muestras dan lo mismo", num(diff, 7));
    }

    // ---- Velocidad ----
    {
        std::vector<float> in((size_t) secs(60.0), 0.0f);
        voice(in, 0, secs(60.0), -20.0);
        std::vector<float> r = in;
        Rider rider;
        rider.setParams(base);
        rider.prepare(sr);
        const auto t0 = std::chrono::steady_clock::now();
        for (size_t st = 0; st < in.size(); st += 512)
        {
            const int n = (int) std::min<size_t>(512, in.size() - st);
            rider.process(in.data() + st, r.data() + st, nullptr, nullptr, n);
        }
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        check(60.0 / s > 50.0, "Velocidad: más de 50x tiempo real en estéreo", num(60.0 / s, 0) + "x");
    }

    std::cout << (failures == 0 ? "\nTODO OK" : "\nHAY FALLAS: " + std::to_string(failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
