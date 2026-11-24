// Prueba del motor de Candombe sin DAW: loops sintéticos con clicks, para medir si el
// estirado conserva el tono y si el audio queda clavado a la grilla del host.
#include "../Source/LoopRender.h"
#include "../Source/Sequencer.h"
#include <chrono>
#include <cstdio>
#include <vector>

using namespace candombe;

namespace
{
    constexpr double pi = 3.14159265358979323846;
    int failures = 0;

    void check(bool ok, const char* what, double value = 0.0)
    {
        std::printf("[%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what, value);
        if (!ok) ++failures;
    }

    // Loop de `bars` compases a `bpm`: un click (tono de `hz`, 20 ms) en cada negra; el de la
    // negra 1 de cada compás es más fuerte. `tailBars` extra: una nota larga que se apaga.
    Clip makeLoop(double bars, double bpm, double hz, double sr = 48000.0, double tailBars = 0.0)
    {
        Clip c;
        c.sampleRate = sr;
        const int n = (int) std::lround((bars + tailBars) * 240.0 / bpm * sr);
        c.l.assign((size_t) n, 0.0f);
        c.r.assign((size_t) n, 0.0f);
        const double beat = 60.0 / bpm * sr;
        const int totalBeats = (int) std::floor(bars * 4.0 + 1e-6);
        for (int b = 0; b < totalBeats; ++b)
        {
            const int start = (int) std::lround(b * beat);
            const float amp = (b % 4 == 0) ? 0.8f : 0.4f;
            const int len = (int) (0.02 * sr);
            for (int i = 0; i < len && start + i < n; ++i)
            {
                const float env = 1.0f - (float) i / (float) len;
                const float v = amp * env * (float) std::sin(2 * pi * hz * i / sr);
                c.l[(size_t) (start + i)] = v;
                c.r[(size_t) (start + i)] = v;
            }
        }
        if (tailBars > 0.0)       // nota larga al final del último compás que sigue sonando en la cola
        {
            const int start = (int) std::lround(bars * 240.0 / bpm * sr) - (int) (0.01 * sr);
            const int len = n - start;
            for (int i = 0; i < len; ++i)
            {
                const float env = std::exp(-6.0f * (float) i / (float) len);
                const float v = 0.5f * env * (float) std::sin(2 * pi * 300.0 * i / sr);
                c.l[(size_t) (start + i)] += v;
                c.r[(size_t) (start + i)] += v;
            }
        }
        return c;
    }

    // Posiciones (s) donde arranca un click: la señal pasa de silencio a más de `thr`.
    std::vector<double> onsets(const std::vector<float>& x, double sr, float thr = 0.15f, double minGapSec = 0.1)
    {
        std::vector<double> out;
        long long last = -1000000;
        for (size_t i = 0; i < x.size(); ++i)
            if (std::fabs(x[i]) > thr && (long long) i - last > (long long) (minGapSec * sr))
            {
                out.push_back((double) i / sr);
                last = (long long) i;
            }
        return out;
    }

    double goertzel(const std::vector<float>& x, size_t from, size_t to, double hz, double sr)
    {
        double re = 0, im = 0;
        for (size_t i = from; i < to; ++i)
        {
            const double ph = 2 * pi * hz * (double) i / sr;
            re += x[i] * std::cos(ph);
            im += x[i] * std::sin(ph);
        }
        return 2.0 * std::sqrt(re * re + im * im) / (double) (to - from);
    }

    // Procesa `seconds` con el motor, bloques de 256, empezando en `ppq0`.
    std::vector<float> run(LoopEngine& eng, double sr, double bpm, double ppq0, double seconds, const LoopEngine::Mix& mix)
    {
        const int total = (int) (seconds * sr);
        std::vector<float> l((size_t) total, 0.0f), r((size_t) total, 0.0f);
        double ppq = ppq0;
        for (int s = 0; s < total; s += 256)
        {
            const int n = std::min(256, total - s);
            eng.process(l.data() + s, r.data() + s, n, ppq, bpm, true, mix);
            ppq += n * bpm / 60.0 / sr;
        }
        return l;
    }
}

int main()
{
    const double sr = 48000.0;
    LoopEngine::Mix mix;

    // ---- 1. Estirado: tamaño, tono y posición de los clicks
    {
        Clip a = makeLoop(4.0, 100.0, 1000.0);
        Clip b = makeLoop(4.0, 100.0, 2000.0);
        Clip c = makeLoop(4.0, 100.0, 500.0);
        std::array<const Clip*, numLanes> lanes { &a, &b, &c };
        const auto t0 = std::chrono::steady_clock::now();
        std::unique_ptr<StretchedLoop> s(renderStretchedLoop(lanes, 1, 100.0, 120.0, sr));
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        check(s != nullptr, "el render devuelve un loop");
        check(s->cycleBars == 4, "4 compases por vuelta", s->cycleBars);
        check(std::abs(s->cycleLen - (int) (4 * 2.0 * sr)) <= 2, "a 120 BPM 4 compases duran 8 s", s->cycleLen / sr);
        check(ms < 2000.0, "el render (3 pistas, 4 compases) tarda menos de 2 s", ms);

        const auto& x = s->l[0];     // pista de 1 kHz
        const auto on = onsets(x, sr, 0.02f);   // el loop se normaliza a -3 dBFS: los clicks quedan más bajos
        bool onGrid = on.size() >= 14;
        double worst = 0;
        for (size_t i = 0; i < on.size(); ++i)
        {
            const double expected = std::round(on[i] / 0.5) * 0.5;      // negras a 120 BPM = 0.5 s
            worst = std::max(worst, std::fabs(on[i] - expected));
        }
        onGrid = onGrid && worst < 0.006;
        check(onGrid, "los clicks caen en la grilla de 120 BPM (error max < 6 ms)", worst * 1000.0);

        const double at1k = goertzel(x, (size_t) (1.0 * sr), (size_t) (6.0 * sr), 1000.0, sr);
        const double atShifted = goertzel(x, (size_t) (1.0 * sr), (size_t) (6.0 * sr), 1000.0 * 100.0 / 120.0, sr);
        check(at1k > 4.0 * atShifted, "el tono se conserva (1 kHz sigue siendo 1 kHz)", at1k / std::max(atShifted, 1e-9));
    }

    // ---- 2. Motor: arranque en el compás 1, y salto a otra posición
    {
        Clip a = makeLoop(4.0, 100.0, 1000.0);
        std::array<const Clip*, numLanes> lanes { &a, nullptr, nullptr };
        LoopEngine eng;
        eng.prepare(sr);
        eng.offer(renderStretchedLoop(lanes, 1, 100.0, 120.0, sr));
        auto out = run(eng, sr, 120.0, 0.0, 3.0, mix);
        auto on = onsets(out, sr, 0.06f);
        check(!on.empty() && on[0] < 0.004, "desde ppq 0 el primer click suena en 0 ms", on.empty() ? -1 : on[0] * 1000.0);
        check(on.size() >= 5 && std::fabs(on[1] - 0.5) < 0.006, "el segundo click a los 500 ms", on.size() > 1 ? on[1] * 1000.0 : -1);

        LoopEngine eng2;
        eng2.prepare(sr);
        eng2.offer(renderStretchedLoop(lanes, 1, 100.0, 120.0, sr));
        auto out2 = run(eng2, sr, 120.0, 2.0, 2.0, mix);          // salta a la 3ª negra
        auto on2 = onsets(out2, sr, 0.06f);
        check(on2.size() >= 2 && on2[0] < 0.004 && std::fabs(on2[1] - 0.5) < 0.006, "arrancando en ppq 2 queda en fase", on2.empty() ? -1 : on2[0] * 1000.0);
    }

    // ---- 3. Cola: un loop de 3.5 compases son 3 compases + cola
    {
        Clip a = makeLoop(3.0, 100.0, 1000.0, sr, 0.5);
        std::array<const Clip*, numLanes> lanes { &a, nullptr, nullptr };
        std::unique_ptr<StretchedLoop> s(renderStretchedLoop(lanes, 17, 100.0, 100.0, sr));
        check(s->cycleBars == 3, "3.5 compases: la vuelta es de 3", s->cycleBars);
        check(s->tailLen > 0 && std::abs(s->tailLen - (int) (0.5 * 2.4 * sr)) < 40, "queda media vuelta de cola", s->tailLen / sr);

        LoopEngine eng;
        eng.prepare(sr);
        eng.offer(s.release());
        const double cycleSec = 3 * 2.4;
        auto out = run(eng, sr, 100.0, 0.0, cycleSec + 1.0, mix);
        // En el segundo ciclo (después de t = 7.2 s) todavía suena la cola de 300 Hz de la vuelta anterior.
        const double tailEnergy = goertzel(out, (size_t) ((cycleSec + 0.05) * sr), (size_t) ((cycleSec + 0.3) * sr), 300.0, sr);
        check(tailEnergy > 0.02, "la cola suena sobre el inicio de la vuelta siguiente", tailEnergy);
    }

    // ---- 4. Cambio de loop en el compás, con crossfade
    {
        Clip a = makeLoop(4.0, 100.0, 1000.0);
        Clip b = makeLoop(4.0, 100.0, 2000.0);
        std::array<const Clip*, numLanes> la { &a, nullptr, nullptr }, lb { &b, nullptr, nullptr };
        LoopEngine eng;
        eng.prepare(sr);
        eng.offer(renderStretchedLoop(la, 1, 100.0, 120.0, sr));
        const int blk = 256;
        std::vector<float> out;
        double ppq = 0.0;
        for (int s = 0; s < (int) (10.0 * sr); s += blk)
        {
            if (s >= (int) (1.2 * sr) && s < (int) (1.2 * sr) + blk)
                eng.offer(renderStretchedLoop(lb, 2, 100.0, 120.0, sr));       // se pide a los 1.2 s; entra al terminar la vuelta (4 compases = 8 s)
            std::vector<float> l((size_t) blk), r((size_t) blk);
            eng.process(l.data(), r.data(), blk, ppq, 120.0, true, mix);
            ppq += blk * 120.0 / 60.0 / sr;
            out.insert(out.end(), l.begin(), l.end());
        }
        // Los clicks son ralos (20 ms cada 500 ms): se compara la energía de cada tono, no su nivel absoluto.
        const double before1k = goertzel(out, (size_t) (2.0 * sr), (size_t) (7.9 * sr), 1000.0, sr);
        const double before2k = goertzel(out, (size_t) (2.0 * sr), (size_t) (7.9 * sr), 2000.0, sr);
        const double afterOld = goertzel(out, (size_t) (8.1 * sr), (size_t) (9.9 * sr), 1000.0, sr);
        const double afterNew = goertzel(out, (size_t) (8.1 * sr), (size_t) (9.9 * sr), 2000.0, sr);
        check(before1k > 0.0005 && before2k < 0.2 * before1k, "hasta el final de la vuelta sigue el loop viejo (aunque pasen compases)", before1k);
        check(afterNew > 0.0005 && afterOld < 0.2 * afterNew, "al terminar la vuelta entra el nuevo", afterNew);
        eng.collectGarbage();
    }

    // ---- 4b. El loop llega listo DESPUÉS de que el host ya está en el compás 1 (transporte parado)
    {
        Clip a = makeLoop(4.0, 100.0, 1000.0);
        std::array<const Clip*, numLanes> lanes { &a, nullptr, nullptr };
        LoopEngine eng;
        eng.prepare(sr);
        std::vector<float> l(256), r(256);
        eng.process(l.data(), r.data(), 256, 0.0, 120.0, false, mix);       // parado en ppq 0, todavía sin loop
        eng.offer(renderStretchedLoop(lanes, 1, 100.0, 120.0, sr));         // termina el render
        eng.process(l.data(), r.data(), 256, 0.0, 120.0, false, mix);       // sigue parado: lo toma igual
        auto out = run(eng, sr, 120.0, 0.0, 1.2, mix);                      // arranca desde el compás 1
        auto on = onsets(out, sr);
        check(!on.empty() && on[0] < 0.004, "si el loop llega con el host parado, el primer compás suena", on.empty() ? -1 : on[0] * 1000.0);
    }

    // ---- 4c. Tres pistas a tope: la suma no pasa de -3 dBFS
    {
        Clip a = makeLoop(4.0, 100.0, 300.0), b = makeLoop(4.0, 100.0, 300.0), c = makeLoop(4.0, 100.0, 300.0);
        for (auto* clip : { &a, &b, &c })
            for (auto& v : clip->l) v *= 1.2f;      // cada pista casi a tope, en fase: la suma llega a +11 dB
        std::array<const Clip*, numLanes> lanes { &a, &b, &c };
        std::unique_ptr<StretchedLoop> s(renderStretchedLoop(lanes, 1, 100.0, 100.0, sr));
        float peak = 0.0f;
        for (size_t i = 0; i < s->l[0].size(); ++i)
        {
            const float sum = s->l[0][i] + s->l[1][i] + s->l[2][i];
            peak = std::max(peak, std::fabs(sum));
        }
        check(std::fabs(peak - 0.316f) < 0.02f, "la suma de las tres pistas queda en -10 dBFS de pico", peak);
    }

    // ---- 5. Golpes
    {
        Clip hit;
        hit.sampleRate = sr;
        hit.l.assign(4800, 0.5f);
        hit.r.assign(4800, 0.5f);
        OneShotEngine os;
        os.trigger(&hit, 1.0f);
        std::vector<float> l(2400, 0.0f), r(2400, 0.0f);
        os.process(l.data(), r.data(), 2400, sr);
        check(std::fabs(l[100] - 0.5f) < 1e-4, "el golpe suena a su nivel", l[100]);
        os.process(l.data(), r.data(), 2400, sr);
        os.process(l.data(), r.data(), 2400, sr);
        check(os.activeVoices() == 0, "el golpe termina solo");

        for (int i = 0; i < maxVoices + 5; ++i)
            os.trigger(&hit, 0.1f);
        check(os.activeVoices() == maxVoices, "con mas golpes que voces se roban las mas viejas", os.activeVoices());
    }

    // ---- 6. Otra tasa de muestreo y un tempo lejano
    {
        Clip a = makeLoop(4.0, 100.0, 1000.0, 44100.0);
        std::array<const Clip*, numLanes> lanes { &a, nullptr, nullptr };
        std::unique_ptr<StretchedLoop> s(renderStretchedLoop(lanes, 1, 100.0, 80.0, 48000.0));
        check(std::abs(s->cycleLen - (int) (4 * 3.0 * 48000.0)) <= 2, "44.1k -> 48k y 100 -> 80 BPM: 12 s", s->cycleLen / 48000.0);
        const double at1k = goertzel(s->l[0], (size_t) (1.0 * 48000), (size_t) (8.0 * 48000), 1000.0, 48000.0);
        const double off = goertzel(s->l[0], (size_t) (1.0 * 48000), (size_t) (8.0 * 48000), 1000.0 * 48000.0 / 44100.0, 48000.0);
        check(at1k > 4.0 * off, "el cambio de tasa no desafina", at1k / std::max(off, 1e-9));
    }

    // ---- 7. Golpes con paneo, afinación, decay y demora
    {
        Clip hit;
        hit.sampleRate = sr;
        hit.l.assign(48000, 0.5f);
        hit.r.assign(48000, 0.5f);
        OneShotEngine os;
        HitParams p;
        p.gainL = 1.0f; p.gainR = 0.0f;      // todo a la izquierda
        p.delaySamples = 100;
        os.trigger(&hit, p);
        std::vector<float> l(512, 0.0f), r(512, 0.0f);
        os.process(l.data(), r.data(), 512, sr);
        check(l[99] == 0.0f && std::fabs(l[100] - 0.5f) < 1e-4, "la demora arranca el golpe en la muestra pedida", l[100]);
        check(r[300] == 0.0f, "paneado a la izquierda no suena a la derecha", r[300]);

        OneShotEngine os2;
        HitParams q;
        q.rate = 2.0f;                       // una octava arriba: dura la mitad
        os2.trigger(&hit, q);
        int alive = 0;
        for (int b = 0; b < 200 && os2.activeVoices() > 0; ++b, ++alive)
        {
            std::vector<float> a(512), c(512);
            os2.process(a.data(), c.data(), 512, sr);
        }
        check(std::abs(alive * 512 - 24000) < 600, "afinado una octava arriba dura la mitad", alive * 512.0);

        OneShotEngine os3;
        HitParams d;
        d.decaySeconds = 0.05f;
        os3.trigger(&hit, d);
        std::vector<float> a(9600, 0.0f), c(9600, 0.0f);
        os3.process(a.data(), c.data(), 9600, sr);
        check(a[4800] < 0.5f * std::exp(-2.0f) * 1.05f && a[4800] > 0.0f, "el decay apaga el golpe (constante de 50 ms)", a[4800]);
    }

    // ---- 8. Secuenciador: posiciones exactas y resoluciones por tambor
    {
        Sequencer seq;
        for (int s = 0; s < 16; ++s) seq.set(0, s, makeCell(velocityNormal, -1));     // chico: todas las semicorcheas
        seq.set(2, 1, makeCell(velocityStrong, 0));                                    // repique: segunda fusa
        const double bpm = 120.0, pps = bpm / 60.0 / sr;
        std::vector<int> chico, repique;
        double ppq = 0.0;
        for (int b = 0; b < (int) (2.0 * sr / 256); ++b)                  // 2 s = 1 compás a 120
        {
            seq.collect(ppq, pps, 256, [&](int row, int, uint16_t, int off)
            {
                (row == 0 ? chico : repique).push_back(b * 256 + off);
            });
            ppq += 256 * pps;
        }
        bool exact = chico.size() == 16;
        for (size_t i = 0; i < chico.size(); ++i)
            exact = exact && std::abs(chico[i] - (int) std::lround(i * 0.125 * sr)) <= 1;
        check(exact, "chico: 16 semicorcheas exactas en un compás", (double) chico.size());
        check(repique.size() == 1 && std::abs(repique[0] - (int) std::lround(0.0625 * sr)) <= 1,
              "repique: la segunda fusa cae a los 62.5 ms", repique.empty() ? -1 : repique[0] / sr * 1000.0);

        // El mismo instante pedido dos veces no dispara dos veces; un salto atrás sí vuelve a disparar.
        Sequencer s2;
        s2.set(1, 0, makeCell(velocityNormal, -1));
        int count = 0;
        auto cnt = [&](int, int, uint16_t, int) { ++count; };
        s2.collect(0.0, pps, 256, cnt);
        s2.collect(256 * pps, pps, 256, cnt);
        s2.collect(0.0, pps, 256, cnt);      // el DAW volvió al principio
        check(count == 2, "salto atrás del DAW: el paso vuelve a sonar, sin duplicados", count);

        Sequencer s3;
        s3.set(0, 3, makeCell(117, 4));
        s3.set(2, 31, makeCell(12, -1));
        Sequencer s4;
        s4.deserialise(s3.serialise());
        check(s4.get(0, 3) == makeCell(117, 4) && s4.get(2, 31) == makeCell(12, -1) && s4.get(1, 0) == 0, "el patrón (con velocity) se guarda y se recupera igual");
        check(cellArticulation(makeCell(90, -1)) == -1 && cellArticulation(makeCell(90, 5)) == 5 && cellVelocity(makeCell(117, 5)) == 117
              && cellOn(makeCell(1, -1)) && !cellOn(0), "codificación de velocity y golpe");
    }

    std::printf("\n%s\n", failures == 0 ? "TODO OK" : "HAY FALLAS");
    return failures == 0 ? 0 : 1;
}
