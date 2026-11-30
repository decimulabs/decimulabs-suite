// Test del motor de Kiln (saturador de tres bandas), solo biblioteca estándar, sin JUCE.
// Se compila suelto con tests/build_dsp.bat o con cmake -DDECIMU_KILN_TESTS=ON (objetivo KilnDspTest).
// Todo debe decir "TODO OK".

#include "KilnDsp.h"
#include <chrono>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

using namespace kiln;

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

    double dbOf(double v) { return 20.0 * std::log10(std::max(v, 1e-12)); }

    std::vector<float> sine(double f, double db, int n)
    {
        std::vector<float> v((size_t) n);
        const double a = std::pow(10.0, db / 20.0);
        for (int i = 0; i < n; ++i) v[(size_t) i] = (float) (a * std::sin(2.0 * kPi * f * i / sr));
        return v;
    }

    std::vector<float> run(const std::vector<float>& in, const Params& p, int block = 512)
    {
        Saturator s;
        s.prepare(sr);
        s.setParams(p);
        auto out = in;
        for (size_t st = 0; st < out.size(); st += (size_t) block)
            s.process(out.data() + st, nullptr, (int) std::min<size_t>((size_t) block, out.size() - st));
        return out;
    }

    // Amplitud de un tono (DFT con ventana de Hann) en un tramo.
    double toneAmp(const std::vector<float>& v, double f, int from, int len)
    {
        double re = 0.0, im = 0.0, wsum = 0.0;
        for (int i = 0; i < len; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * i / (len - 1));
            const double ph = 2.0 * kPi * f * (from + i) / sr;
            re += v[(size_t) (from + i)] * w * std::cos(ph);
            im += v[(size_t) (from + i)] * w * std::sin(ph);
            wsum += w;
        }
        return 2.0 * std::sqrt(re * re + im * im) / wsum;
    }

    double rms(const std::vector<float>& v, int from, int to)
    {
        double s = 0.0;
        for (int i = from; i < to; ++i) s += (double) v[(size_t) i] * v[(size_t) i];
        return std::sqrt(s / (to - from));
    }

    Params neutral()
    {
        Params p;
        for (auto& b : p.band) { b.driveDb = 0.0f; b.type = Type::tape; }
        return p;
    }
}

int main()
{
    std::cout << "Kiln: motor del saturador de tres bandas\n\n";
    const int n = (int) sr;   // 1 s
    const int from = 12000, len = 24000;

    // ---- latencia ----
    {
        std::vector<float> imp(4096, 0.0f);
        imp[100] = 0.001f;
        auto out = run(imp, neutral());
        int peak = 0;
        for (int i = 0; i < 4096; ++i) if (std::abs(out[(size_t) i]) > std::abs(out[(size_t) peak])) peak = i;
        check(peak - 100 == Saturator::latencySamples, "Latencia: el impulso sale exactamente " + std::to_string(Saturator::latencySamples) + " muestras después",
              std::to_string(peak - 100) + " muestras");

        Params p = neutral();
        p.mix = 0.0f;
        auto in = sine(440.0, -6.0, 9600);
        auto o = run(in, p);
        double d = 0.0;
        for (int i = Saturator::latencySamples; i < 9600; ++i) d = std::max(d, (double) std::abs(o[(size_t) i] - in[(size_t) (i - Saturator::latencySamples)]));
        check(d < 1e-7, "MIX 0: sale la entrada exacta, retrasada lo mismo", num(d, 9));
    }

    // ---- sin drive y a nivel bajo: respuesta plana (los cruces suman plano) ----
    {
        double worst = 0.0;
        std::string detail;
        for (double f : { 40.0, 150.0, 200.0, 1000.0, 3000.0, 8000.0, 15000.0 })
        {
            auto in = sine(f, -40.0, n);
            auto o = run(in, neutral());
            const double g = dbOf(toneAmp(o, f, from + Saturator::latencySamples, len) / toneAmp(in, f, from, len));
            worst = std::max(worst, std::abs(g));
            detail += num(f, 0) + " Hz " + num(g, 2) + "  ";
        }
        check(worst < 0.25, "Sin drive: respuesta plana de 40 Hz a 15 kHz (±0.25 dB), también justo en los cruces", detail);
        auto in = sine(19000.0, -40.0, n);
        auto o = run(in, neutral());
        const double g = dbOf(toneAmp(o, 19000.0, from + Saturator::latencySamples, len) / toneAmp(in, 19000.0, from, len));
        check(g > -1.5, "19 kHz pasa (pérdida menor a 1.5 dB) a 48 kHz", num(g) + " dB");
    }

    // ---- cada banda trabaja sola ----
    {
        Params p = neutral();
        p.band[2].driveDb = 24.0f;   // solo agudos
        auto lo = sine(100.0, -18.0, n), hi = sine(5000.0, -18.0, n);
        auto oLo = run(lo, p), oHi = run(hi, p);
        const int f0 = from + Saturator::latencySamples;
        const double h3lo = toneAmp(oLo, 300.0, f0, len) / toneAmp(oLo, 100.0, f0, len);
        const double h3hi = toneAmp(oHi, 15000.0, f0, len) / toneAmp(oHi, 5000.0, f0, len);
        check(dbOf(h3lo) < -60.0 && dbOf(h3hi) > -30.0, "DRIVE en AGUDOS: satura un tono de 5 kHz y deja limpio uno de 100 Hz",
              "3er armónico: 100 Hz " + num(dbOf(h3lo), 1) + " dB, 5 kHz " + num(dbOf(h3hi), 1) + " dB");
    }

    // ---- tipos: TUBE suma pares, TAPE impares ----
    {
        Params p = neutral();
        p.band[1].driveDb = 12.0f;
        auto in = sine(1000.0, -12.0, n);
        const int f0 = from + Saturator::latencySamples;
        p.band[1].type = Type::tape;
        auto ot = run(in, p);
        p.band[1].type = Type::tube;
        auto ou = run(in, p);
        const double tape2 = dbOf(toneAmp(ot, 2000.0, f0, len) / toneAmp(ot, 1000.0, f0, len));
        const double tape3 = dbOf(toneAmp(ot, 3000.0, f0, len) / toneAmp(ot, 1000.0, f0, len));
        const double tube2 = dbOf(toneAmp(ou, 2000.0, f0, len) / toneAmp(ou, 1000.0, f0, len));
        check(tape2 < -60.0 && tape3 > -40.0 && tube2 > -35.0, "TAPE da armónicos impares; TUBE suma pares (el 2º)",
              "TAPE 2º " + num(tape2, 1) + " / 3º " + num(tape3, 1) + " dB; TUBE 2º " + num(tube2, 1) + " dB");

        // CLIP queda limpio hasta llegar al techo y ahí recorta: a drive moderado da mucho menos 3er armónico que TAPE
        in = sine(1000.0, -12.0, n);
        p.band[1].driveDb = 7.6f;
        p.band[1].type = Type::clip;
        auto oc = run(in, p);
        p.band[1].type = Type::tape;
        auto ot2 = run(in, p);
        const double clip3 = dbOf(toneAmp(oc, 3000.0, f0, len) / toneAmp(oc, 1000.0, f0, len));
        const double tape3m = dbOf(toneAmp(ot2, 3000.0, f0, len) / toneAmp(ot2, 1000.0, f0, len));
        check(clip3 < tape3m - 10.0, "CLIP queda limpio hasta el techo (a drive moderado, mucho menos 3er armónico que TAPE)",
              "CLIP " + num(clip3, 1) + " dB, TAPE " + num(tape3m, 1) + " dB");
    }
    // ---- sobremuestreo: casi sin aliasing ----
    {
        Params p = neutral();
        for (auto& b : p.band) { b.driveDb = 24.0f; b.type = Type::clip; }
        const double f = 7000.0;
        auto in = sine(f, -3.0, n);
        auto o = run(in, p);
        const int f0 = from + Saturator::latencySamples;
        const double fund = toneAmp(o, f, f0, len);
        double worst = -200.0;
        double worstF = 0.0;
        for (int h = 2; h < 60; ++h)
        {
            double fa = std::fmod(h * f, sr);
            if (fa > sr * 0.5) fa = sr - fa;
            if (fa < 30.0 || fa > 20000.0) continue;
            if (std::abs(std::fmod(fa, f)) < 1.0 || std::abs(std::fmod(fa, f) - f) < 1.0) continue;   // es un armónico de verdad
            const double a = dbOf(toneAmp(o, fa, f0, len) / fund);
            if (a > worst) { worst = a; worstF = fa; }
        }
        check(worst < -55.0, "Aliasing: con CLIP a 24 dB en un tono de 7 kHz, lo que rebota queda debajo de -55 dB",
              "peor " + num(worst, 1) + " dB en " + num(worstF, 0) + " Hz");
    }

    // ---- AUTO GAIN mantiene el nivel ----
    {
        auto in = sine(1000.0, -18.0, n);
        const double ref = rms(in, from, from + len);
        std::string detail;
        double worst = 0.0;
        for (float d : { 0.0f, 12.0f, 24.0f })
        {
            Params p = neutral();
            for (auto& b : p.band) b.driveDb = d;
            auto o = run(in, p);
            const double g = dbOf(rms(o, from + Saturator::latencySamples, from + len + Saturator::latencySamples) / ref);
            worst = std::max(worst, std::abs(g));
            detail += "drive " + num(d, 0) + ": " + num(g, 1) + " dB  ";
        }
        check(worst < 4.0, "AUTO GAIN: con -18 dBFS el nivel se mueve menos de 4 dB entre drive 0 y 24", detail);
        Params p = neutral();
        p.autoGain = false;
        for (auto& b : p.band) b.driveDb = 12.0f;
        auto o = run(in, p);
        const double g = dbOf(rms(o, from + Saturator::latencySamples, from + len + Saturator::latencySamples) / ref);
        check(g > 6.0, "Sin AUTO GAIN el drive sube el volumen", num(g, 1) + " dB");
    }

    // ---- SOLO, ON y LEVEL ----
    {
        Params p = neutral();
        p.band[0].solo = true;
        auto o = run(sine(5000.0, -12.0, n), p);
        const int f0 = from + Saturator::latencySamples;
        const double solo = dbOf(toneAmp(o, 5000.0, f0, len) / std::pow(10.0, -12.0 / 20.0));
        check(solo < -40.0, "SOLO en graves: un tono de 5 kHz casi no sale", num(solo, 1) + " dB");

        p = neutral();
        p.band[1].on = false;
        p.band[1].driveDb = 24.0f;
        p.band[1].type = Type::clip;
        auto in = sine(1000.0, -6.0, n);
        o = run(in, p);
        const double h3 = dbOf(toneAmp(o, 3000.0, f0, len) / toneAmp(o, 1000.0, f0, len));
        check(h3 < -70.0, "Banda apagada: el drive no hace nada", num(h3, 1) + " dB de 3er armónico");

        p = neutral();
        p.band[1].levelDb = -6.0f;
        o = run(sine(1000.0, -40.0, n), p);
        const double lvl = dbOf(toneAmp(o, 1000.0, f0, len) / std::pow(10.0, -40.0 / 20.0));
        check(std::abs(lvl + 6.0) < 0.3, "LEVEL de medios -6 dB baja un tono de 1 kHz 6 dB", num(lvl, 2) + " dB");
    }

    // ---- otras frecuencias de muestreo, bloques raros y estéreo ----
    {
        bool ok = true;
        for (double rate : { 44100.0, 96000.0 })
        {
            sr = rate;
            Params p = neutral();
            for (auto& b : p.band) b.driveDb = 18.0f;
            auto o = run(sine(440.0, -6.0, (int) sr), p, 7);
            for (float v : o) ok = ok && std::isfinite(v);
            ok = ok && rms(o, 1000, (int) sr) > 0.05;
        }
        sr = 48000.0;
        Saturator s;
        s.prepare(sr);
        Params p = neutral();
        p.band[1].driveDb = 12.0f;
        s.setParams(p);
        auto l = sine(1000.0, -6.0, 4800), r = sine(1000.0, -6.0, 4800);
        s.process(l.data(), r.data(), 4800);
        double d = 0.0;
        for (int i = 0; i < 4800; ++i) d = std::max(d, (double) std::abs(l[(size_t) i] - r[(size_t) i]));
        check(ok && d < 1e-7, "44.1 y 96 kHz, bloques de 7 muestras y estéreo (L y R iguales dan lo mismo)");
    }

    // ---- velocidad ----
    {
        Saturator s;
        s.prepare(sr);
        Params p = neutral();
        for (auto& b : p.band) b.driveDb = 12.0f;
        s.setParams(p);
        auto l = sine(440.0, -6.0, (int) (sr * 20)), r = l;
        const auto t0 = std::chrono::steady_clock::now();
        for (size_t st = 0; st < l.size(); st += 512)
            s.process(l.data() + st, r.data() + st, (int) std::min<size_t>(512, l.size() - st));
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        check(20.0 / secs > 20.0, "Velocidad: más de 20x tiempo real en estéreo", num(20.0 / secs, 0) + "x");
    }

    std::cout << (failures == 0 ? "\nTODO OK" : "\nHAY FALLAS: " + std::to_string(failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
