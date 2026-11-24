#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

/**
    Motor de DecimuLabs Candombe (nombre de trabajo). C++ puro, sin JUCE, para poder
    probarlo aparte: toca golpes sueltos (one shots) y reproduce loops clavados al
    compás del DAW.

    Los loops no se estiran en tiempo real: un hilo de fondo (ver `StretchedLoop` y
    `renderStretchedLoop`) los estira al tempo del host y el audio thread sólo los lee
    por fase (posición del compás), así quedan clavados a la grilla sin latencia ni
    pérdida de sincronía aunque el DAW salte de lugar.
*/
namespace candombe
{
    constexpr int numLanes = 4;                // chico, piano, repique y un loop propio (audio del usuario)
    constexpr int laneOwn = 3;
    constexpr int maxVoices = 24;
    constexpr int crossfadeSamples = 256;

    /** Audio estéreo en memoria (planar). */
    struct Clip
    {
        std::vector<float> l, r;
        double sampleRate = 48000.0;
        int size() const { return (int) l.size(); }
    };

    /** Un loop (las 3 pistas) ya estirado al tempo `renderBpm`. */
    struct StretchedLoop
    {
        int loopIndex = 0;
        double renderBpm = 0.0;
        double sampleRate = 0.0;
        int cycleBars = 0;          // compases por vuelta (entero)
        int cycleLen = 0;           // muestras por vuelta, a renderBpm
        int tailLen = 0;            // cola (muestras) que se mezcla sobre el inicio de la vuelta siguiente
        std::array<std::vector<float>, numLanes> l, r;   // cycleLen + tailLen cada una
        std::array<bool, numLanes> present { false, false, false, false };
    };

    // ------------------------------------------------------------------ golpes

    /** Cómo suena un golpe: nivel por canal (ya con el paneo), afinación y decay. */
    struct HitParams
    {
        float gainL = 1.0f, gainR = 1.0f;
        float rate = 1.0f;              // 1 = tono original; 2 = una octava arriba
        float decaySeconds = 0.0f;      // 0 = suena entero; si no, se apaga con esa constante de tiempo
        int delaySamples = 0;           // arranca dentro del bloque (secuenciador / humanizar)
    };

    class OneShotEngine
    {
    public:
        /** Dispara un clip. El puntero tiene que seguir vivo mientras suene. */
        void trigger(const Clip* clip, const HitParams& p)
        {
            if (clip == nullptr || clip->size() <= 1)
                return;
            Voice* v = nullptr;
            for (auto& c : voices)
                if (!c.active) { v = &c; break; }
            if (v == nullptr)       // sin lugar: se roba la más vieja
            {
                v = &voices[(size_t) stealIndex];
                stealIndex = (stealIndex + 1) % maxVoices;
            }
            v->clip = clip;
            v->pos = 0;
            v->p = p;
            v->env = 1.0f;
            v->active = true;
        }

        void trigger(const Clip* clip, float gain)
        {
            HitParams p;
            p.gainL = p.gainR = gain;
            trigger(clip, p);
        }

        void killAll() { for (auto& v : voices) v.active = false; }

        int activeVoices() const
        {
            int n = 0;
            for (auto& v : voices) n += v.active ? 1 : 0;
            return n;
        }

        /** Suma las voces en l/r (no las pisa). */
        void process(float* l, float* r, int n, double hostSampleRate)
        {
            for (auto& v : voices)
            {
                if (!v.active)
                    continue;
                const double step = v.clip->sampleRate / hostSampleRate * (double) v.p.rate;
                const float decayMul = v.p.decaySeconds > 0.0f
                                         ? (float) std::exp(-1.0 / ((double) v.p.decaySeconds * hostSampleRate))
                                         : 1.0f;
                const int len = v.clip->size();
                int i = 0;
                if (v.p.delaySamples > 0)
                {
                    const int wait = std::min(v.p.delaySamples, n);
                    v.p.delaySamples -= wait;
                    i = wait;
                }
                for (; i < n; ++i)
                {
                    const int p = (int) v.pos;
                    if (p >= len - 1 || v.env < 0.0005f) { v.active = false; break; }
                    const float f = (float) (v.pos - p);
                    const float sl = v.clip->l[(size_t) p] + f * (v.clip->l[(size_t) p + 1] - v.clip->l[(size_t) p]);
                    const float sr = v.clip->r[(size_t) p] + f * (v.clip->r[(size_t) p + 1] - v.clip->r[(size_t) p]);
                    l[i] += v.p.gainL * v.env * sl;
                    r[i] += v.p.gainR * v.env * sr;
                    v.env *= decayMul;
                    v.pos += step;
                }
            }
        }

    private:
        struct Voice { const Clip* clip = nullptr; double pos = 0; HitParams p; float env = 1.0f; bool active = false; };
        std::array<Voice, maxVoices> voices;
        int stealIndex = 0;
    };

    // ------------------------------------------------------------------- loops

    class LoopEngine
    {
    public:
        struct Mix
        {
            std::array<float, numLanes> gainL { 1.0f, 1.0f, 1.0f, 1.0f };   // lineal, con paneo; mute/solo ya resueltos
            std::array<float, numLanes> gainR { 1.0f, 1.0f, 1.0f, 1.0f };
            int startBarOffset = 0;                                 // corre la grilla del loop, en compases
        };

        ~LoopEngine()
        {
            delete cur; delete old;
            delete pending.exchange(nullptr);
            for (auto& s : retired) delete s.exchange(nullptr);
        }

        void prepare(double newSampleRate)
        {
            sampleRate = newSampleRate;
            runGain = 0.0f;
            fadeLeft = 0;
        }

        /** Desde otro hilo: deja un loop listo para el próximo compás. Se queda con la propiedad. */
        void offer(StretchedLoop* loop)
        {
            delete pending.exchange(loop);      // si había uno sin tomar, se descarta
        }

        /** Desde otro hilo: libera lo que el audio thread ya soltó. */
        void collectGarbage()
        {
            for (auto& s : retired)
                delete s.exchange(nullptr);
        }

        /** Loop que suena ahora (sólo informativo, para decidir si hay que re-renderizar). */
        int currentLoopIndex() const { return shownIndex.load(); }
        double currentRenderBpm() const { return shownBpm.load(); }
        bool isPending() const { return pending.load() != nullptr; }
        float phaseForUi() const { return uiPhase.load(); }

        /** Audio thread. `ppq` = posición (negras) de la primera muestra del bloque. */
        void process(float* outL, float* outR, int n, double ppq, double bpm, bool playing, const Mix& mix)
        {
            if (bpm < 1.0) bpm = 120.0;
            const double ppqPerSample = bpm / 60.0 / sampleRate;
            const float rampStep = (float) (1.0 / (0.005 * sampleRate));
            const float targetRun = playing ? 1.0f : 0.0f;
            double ppqNow = ppq;

            for (int i = 0; i < n; ++i, ppqNow += ppqPerSample)
            {
                // El loop nuevo entra cuando termina la vuelta del que está sonando (así se
                // arma un arreglo en vivo cambiando de loop). Si todavía no hay ninguno, si el que
                // suena es "sin loop", o si el transporte está parado, entra enseguida o en el compás.
                const double cycleQ = (cur != nullptr && cur->cycleBars > 0) ? cur->cycleBars * 4.0 : 4.0;
                const long long cycle = (long long) std::floor((ppqNow - mix.startBarOffset * 4.0) / cycleQ);
                const bool barChanged = cycle != lastBar;
                lastBar = cycle;
                if (barChanged || cur == nullptr || !playing)
                {
                    if (auto* p = pending.exchange(nullptr))
                    {
                        retire(old);
                        old = cur;
                        cur = p;
                        fadeLeft = old != nullptr ? crossfadeSamples : 0;
                        shownIndex.store(cur->loopIndex);
                        shownBpm.store(cur->renderBpm);
                        if (fadeLeft == 0) { retire(old); old = nullptr; }
                    }
                }

                runGain += std::clamp(targetRun - runGain, -rampStep, rampStep);
                for (size_t k = 0; k < numLanes; ++k)
                {
                    laneGainL[k] += 0.002f * (mix.gainL[k] - laneGainL[k]);
                    laneGainR[k] += 0.002f * (mix.gainR[k] - laneGainR[k]);
                }

                if (cur == nullptr || runGain <= 0.0f)
                    continue;

                float sl = 0.0f, sr = 0.0f;
                const float wNew = fadeLeft > 0 ? 1.0f - (float) fadeLeft / (float) crossfadeSamples : 1.0f;
                readLoop(*cur, ppqNow, mix.startBarOffset, sl, sr, wNew);
                if (fadeLeft > 0 && old != nullptr)
                {
                    readLoop(*old, ppqNow, mix.startBarOffset, sl, sr, 1.0f - wNew);
                    if (--fadeLeft == 0) { retire(old); old = nullptr; }
                }
                outL[i] += runGain * sl;
                outR[i] += runGain * sr;
            }

            if (cur != nullptr && cur->cycleBars > 0)
            {
                const double q = std::fmod(ppqNow - mix.startBarOffset * 4.0, cur->cycleBars * 4.0);
                uiPhase.store((float) ((q < 0 ? q + cur->cycleBars * 4.0 : q) / (cur->cycleBars * 4.0)));
            }
        }

    private:
        void retire(StretchedLoop*& s)
        {
            if (s == nullptr) return;
            for (auto& slot : retired)
            {
                StretchedLoop* expected = nullptr;
                if (slot.compare_exchange_strong(expected, s)) { s = nullptr; return; }
            }
            s = nullptr;    // sin lugar en la cola: se pierde (fuga mínima) antes que bloquear el audio
        }

        void readLoop(const StretchedLoop& s, double ppq, int barOffset, float& outL, float& outR, float weight) const
        {
            if (s.cycleLen <= 1 || s.cycleBars <= 0)
                return;
            const double cycleQ = s.cycleBars * 4.0;
            double q = std::fmod(ppq - barOffset * 4.0, cycleQ);
            if (q < 0) q += cycleQ;
            const double idx = q / cycleQ * (double) s.cycleLen;
            const int i0 = (int) idx;
            const float f = (float) (idx - i0);
            const int total = s.cycleLen + s.tailLen;

            for (size_t k = 0; k < numLanes; ++k)
            {
                if (!s.present[k])
                    continue;
                const float gl = laneGainL[k] * weight, gr = laneGainR[k] * weight;
                if (gl <= 0.0f && gr <= 0.0f)
                    continue;
                auto sample = [&](const std::vector<float>& buf, int a, int b)
                {
                    float x = buf[(size_t) a] + f * (buf[(size_t) b] - buf[(size_t) a]);
                    return x;
                };
                const int i1 = std::min(i0 + 1, total - 1);
                float vl = sample(s.l[k], i0, i1), vr = sample(s.r[k], i0, i1);
                // La cola de la vuelta anterior suena sobre el inicio de ésta.
                if (s.tailLen > 0 && i0 < s.tailLen)
                {
                    const int t0 = s.cycleLen + i0, t1 = std::min(t0 + 1, total - 1);
                    vl += sample(s.l[k], t0, t1);
                    vr += sample(s.r[k], t0, t1);
                }
                outL += gl * vl;
                outR += gr * vr;
            }
        }

        double sampleRate = 48000.0;
        StretchedLoop* cur = nullptr;
        StretchedLoop* old = nullptr;
        std::atomic<StretchedLoop*> pending { nullptr };
        std::array<std::atomic<StretchedLoop*>, 8> retired {};
        long long lastBar = -1;
        int fadeLeft = 0;
        float runGain = 0.0f;
        std::array<float, numLanes> laneGainL { 1.0f, 1.0f, 1.0f, 1.0f };
        std::array<float, numLanes> laneGainR { 1.0f, 1.0f, 1.0f, 1.0f };
        std::atomic<int> shownIndex { 0 };
        std::atomic<double> shownBpm { 0.0 };
        std::atomic<float> uiPhase { 0.0f };
    };
}
