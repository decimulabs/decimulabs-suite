#pragma once

#include "CandombeEngine.h"
#include "signalsmith/signalsmith-stretch.h"

#include <future>

namespace candombe
{
    constexpr float targetPeak = 0.316f;     // -10 dBFS: loops y golpes quedan al mismo nivel de pico

    /** Compases (con fracción) que dura un clip grabado a `srcBpm`, en 4/4. */
    inline double clipBars(const Clip& c, double srcBpm)
    {
        return (double) c.size() / c.sampleRate / (240.0 / srcBpm);
    }

    /** Un loop es "cíclico" si dura una cantidad entera de compases; si no (p. ej. 8.5 o
        3.5), los medios compases de más son la cola de la última nota. */
    inline int cycleBarsFor(double bars)
    {
        return std::max(1, (int) std::floor(bars + 0.02));
    }

    /** Estira un clip estéreo a `outLen` muestras (a `hostSR`), conservando el tono.
        Corre en un hilo de fondo: reserva memoria y tarda del orden de décimas de segundo. */
    inline void stretchClip(const Clip& in, double hostSR, int outLen, std::vector<float>& outL, std::vector<float>& outR)
    {
        const int n = in.size();
        outL.assign((size_t) outLen, 0.0f);
        outR.assign((size_t) outLen, 0.0f);
        if (n <= 0 || outLen <= 0)
            return;

        signalsmith::stretch::SignalsmithStretch<float> st;
        st.presetDefault(2, (float) in.sampleRate);
        st.setTransposeFactor((float) (in.sampleRate / hostSR));    // 1 cuando las dos tasas coinciden

        const float* ins[2] = { in.l.data(), in.r.data() };
        float* outs[2] = { outL.data(), outR.data() };
        if (!st.exact(ins, n, outs, outLen))
        {
            std::fill(outL.begin(), outL.end(), 0.0f);
            std::fill(outR.begin(), outR.end(), 0.0f);
        }
    }

    /** Estira las 3 pistas de un loop de `srcBpm` a `hostBpm`. Nunca devuelve nulo salvo que no haya pistas. */
    inline StretchedLoop* renderStretchedLoop(const std::array<const Clip*, numLanes>& lanes, int loopIndex,
                                              double srcBpm, double hostBpm, double hostSR)
    {
        const Clip* first = nullptr;
        for (auto* c : lanes) if (c != nullptr && c->size() > 0) { first = c; break; }
        if (first == nullptr || srcBpm <= 0.0 || hostBpm <= 0.0 || hostSR <= 0.0)
            return nullptr;

        const double bars = clipBars(*first, srcBpm);
        const int cycleBars = cycleBarsFor(bars);
        const bool wholeBars = std::fabs(bars - std::round(bars)) < 0.02;
        // Cuánto más largo/corto queda el audio: (tempo de origen / tempo del host) y el cambio de tasa.
        const double lenFactor = (srcBpm / hostBpm) * (hostSR / first->sampleRate);

        auto* out = new StretchedLoop();
        out->loopIndex = loopIndex;
        out->renderBpm = hostBpm;
        out->sampleRate = hostSR;
        out->cycleBars = wholeBars ? std::max(1, (int) std::lround(bars)) : cycleBars;

        const int outFull = (int) std::lround((double) first->size() * lenFactor);   // archivo entero, ya estirado

        // Cada pista se estira en su propio hilo (son independientes).
        std::vector<std::future<void>> jobs;
        for (size_t k = 0; k < numLanes; ++k)
        {
            const Clip* c = lanes[k];
            if (c == nullptr || c->size() <= 0)
                continue;
            out->present[k] = true;
            jobs.push_back(std::async(std::launch::async, [=, &out]
            {
                if (wholeBars)
                {
                    // Se estira el loop con medio segundo de contexto de cada lado (el final antes del
                    // principio y el principio después del final) y se recorta: así el empalme
                    // entre la última y la primera nota sale continuo, sin el "borde" del estirado.
                    const int ctx = std::min(c->size(), (int) (0.5 * c->sampleRate));
                    Clip ext;
                    ext.sampleRate = c->sampleRate;
                    ext.l.insert(ext.l.end(), c->l.end() - ctx, c->l.end());
                    ext.r.insert(ext.r.end(), c->r.end() - ctx, c->r.end());
                    ext.l.insert(ext.l.end(), c->l.begin(), c->l.end());
                    ext.r.insert(ext.r.end(), c->r.begin(), c->r.end());
                    ext.l.insert(ext.l.end(), c->l.begin(), c->l.begin() + ctx);
                    ext.r.insert(ext.r.end(), c->r.begin(), c->r.begin() + ctx);

                    const int ctxOut = (int) std::lround((double) ctx * lenFactor);
                    const int extOut = outFull + 2 * ctxOut;
                    std::vector<float> bl, br;
                    stretchClip(ext, hostSR, extOut, bl, br);
                    out->l[k].assign(bl.begin() + ctxOut, bl.begin() + ctxOut + (size_t) outFull);
                    out->r[k].assign(br.begin() + ctxOut, br.begin() + ctxOut + (size_t) outFull);
                }
                else
                {
                    stretchClip(*c, hostSR, outFull, out->l[k], out->r[k]);
                }
            }));
        }
        for (auto& j : jobs)
            j.get();

        if (wholeBars)
        {
            out->cycleLen = outFull;
            out->tailLen = 0;
        }
        else
        {
            out->cycleLen = (int) std::lround((double) outFull * (double) cycleBars / bars);
            out->tailLen = std::max(0, outFull - out->cycleLen);
        }
        // Las pistas vienen cada una al máximo: sumadas pasan de 0 dBFS (hasta +8 dB en el pack
        // original). Se baja el loop entero (sin tocar el balance entre pistas) para que el
        // pico de la suma quede en -3 dBFS.
        float peak = 0.0f;
        const size_t total = (size_t) (out->cycleLen + out->tailLen);
        for (size_t i = 0; i < total; ++i)
        {
            float sl = 0.0f, sr = 0.0f;
            for (size_t k = 0; k < numLanes; ++k)
                if (out->present[k] && i < out->l[k].size())
                {
                    sl += out->l[k][i];
                    sr += out->r[k][i];
                }
            peak = std::max(peak, std::max(std::fabs(sl), std::fabs(sr)));
        }
        if (peak > 1.0e-6f)
        {
            const float g = targetPeak / peak;
            for (size_t k = 0; k < numLanes; ++k)
                for (size_t i = 0; i < out->l[k].size(); ++i)
                {
                    out->l[k][i] *= g;
                    out->r[k][i] *= g;
                }
        }
        return out;
    }
}
