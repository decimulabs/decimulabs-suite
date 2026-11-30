// Test del procesador de Rivet (el motor se prueba aparte, sin JUCE, en RivetDspTest.cpp).
// Compilar con: cmake -DDECIMU_RIVET_TESTS=ON y correr RivetEngineTest.exe.
// Con `--screenshot ruta.png [spring]` guarda una captura de la UI con golpes de ejemplo.

#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cmath>
#include <functional>
#include <iostream>
#include <random>

namespace
{
    int failures = 0;
    constexpr double sr = 48000.0;
    constexpr int blockSize = 512;

    void check(bool ok, const juce::String& what, const juce::String& detail = {})
    {
        std::cout << (ok ? "[ OK ] " : "[FAIL] ") << what.toRawUTF8()
                  << (detail.isNotEmpty() ? juce::String("  -> ") + detail : juce::String()).toRawUTF8() << std::endl;
        if (!ok)
            ++failures;
    }

    void setParam(DecimulRivetProcessor& p, const juce::String& id, float plain)
    {
        auto* param = p.apvts.getParameter(id);
        param->setValueNotifyingHost(param->convertTo0to1(plain));
    }

    std::unique_ptr<DecimulRivetProcessor> makeProcessor()
    {
        auto p = std::make_unique<DecimulRivetProcessor>();
        p->setRateAndBufferSizeDetails(sr, blockSize);
        p->prepareToPlay(sr, blockSize);
        return p;
    }

    // golpes cortos tipo redoblante cada 0.5 s durante `hitsFor` segundos
    float hits(int i, double hitsFor)
    {
        static std::mt19937 rng(3);
        static std::normal_distribution<float> g(0.0f, 1.0f);
        const double t = i / sr;
        if (t > hitsFor) return 0.0f;
        const double ph = std::fmod(t, 0.5);
        return (float) (0.5 * std::exp(-ph * 40.0)) * (0.6f * g(rng) + 0.4f * (float) std::sin(2.0 * 3.14159265 * 190.0 * t));
    }

    void run(DecimulRivetProcessor& p, std::vector<float>& l, std::vector<float>& r, std::function<void()> tick = {})
    {
        juce::MidiBuffer midi;
        int since = 0;
        for (size_t st = 0; st < l.size(); st += blockSize)
        {
            const int n = (int) std::min<size_t>(blockSize, l.size() - st);
            juce::AudioBuffer<float> b(2, n);
            for (int i = 0; i < n; ++i) { b.setSample(0, i, l[st + (size_t) i]); b.setSample(1, i, r[st + (size_t) i]); }
            p.processBlock(b, midi);
            for (int i = 0; i < n; ++i) { l[st + (size_t) i] = b.getSample(0, i); r[st + (size_t) i] = b.getSample(1, i); }
            since += n;
            if (tick && since >= 1600) { since = 0; tick(); }
        }
    }

    double energy(const std::vector<float>& v, int from, int to)
    {
        double s = 0.0;
        for (int i = from; i < to; ++i) s += (double) v[(size_t) i] * v[(size_t) i];
        return s;
    }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    if (argc >= 3 && juce::String(argv[1]) == "--screenshot")
    {
        auto p = makeProcessor();
        const bool spring = argc >= 4 && juce::String(argv[3]) == "spring";
        setParam(*p, ParamIDs::mode, spring ? 1.0f : 0.0f);
        setParam(*p, ParamIDs::decay, 60.0f);
        std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditor());
        auto* ed = dynamic_cast<DecimulRivetEditor*>(editor.get());
        std::vector<float> l((size_t) (sr * 3.05)), r;
        for (size_t i = 0; i < l.size(); ++i) l[i] = hits((int) i, 3.1);
        r = l;
        run(*p, l, r, [ed] { ed->pumpNow(); });
        ed->pumpNow();
        const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f);
        const juce::File out(argv[2]);
        out.deleteFile();
        juce::PNGImageFormat png;
        juce::FileOutputStream stream(out);
        return (stream.openedOk() && png.writeImageToStream(image, stream)) ? 0 : 1;
    }

    // ---- MIX 0 y bypass: sale la entrada ----
    for (int mode = 0; mode < 2; ++mode)
    {
        auto p = makeProcessor();
        setParam(*p, mode == 0 ? ParamIDs::mix : ParamIDs::bypass, mode == 0 ? 0.0f : 1.0f);
        std::vector<float> l((size_t) sr), r;
        for (size_t i = 0; i < l.size(); ++i) l[i] = hits((int) i, 1.0);
        r = l;
        auto inL = l;
        run(*p, l, r);
        double d = 0.0;
        for (size_t i = 2000; i < l.size(); ++i) d = std::max(d, (double) std::abs(l[i] - inL[i]));
        check(d < 1e-6, mode == 0 ? "MIX 0: sale la entrada intacta (sin latencia)" : "Bypass: sale la entrada intacta", juce::String(d, 8));
    }

    // ---- placa y resorte: la cola sigue después de la entrada ----
    for (int m = 0; m < 2; ++m)
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::mode, (float) m);
        setParam(*p, ParamIDs::mix, 100.0f);
        std::vector<float> l((size_t) (sr * 3.0)), r;
        for (size_t i = 0; i < l.size(); ++i) l[i] = hits((int) i, 1.0);
        r = l;
        run(*p, l, r);
        const double tail = energy(l, (int) (sr * 1.3), (int) (sr * 1.6));
        check(tail > 1e-4 && p->rt60.load() > 0.3f, juce::String(m == 0 ? "PLACA" : "RESORTE") + ": hay cola después de los golpes",
              "RT60 " + juce::String(p->rt60.load(), 2) + " s");
    }

    // ---- SHAKE ----
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::mode, 1.0f);
        setParam(*p, ParamIDs::mix, 100.0f);
        p->requestShake();
        std::vector<float> l((size_t) sr, 0.0f), r = l;
        run(*p, l, r);
        check(energy(l, 0, (int) sr) > 1e-3, "SHAKE: suena sin entrada");
    }

    // ---- entrada mono en salida estéreo ----
    {
        auto m = std::make_unique<DecimulRivetProcessor>();
        auto layout = m->getBusesLayout();
        layout.inputBuses.getReference(0) = juce::AudioChannelSet::mono();
        check(m->setBusesLayout(layout), "Acepta entrada mono con salida estéreo");
        m->setRateAndBufferSizeDetails(sr, blockSize);
        m->prepareToPlay(sr, blockSize);
        setParam(*m, ParamIDs::mix, 100.0f);
        juce::MidiBuffer midi;
        double diff = 0.0;
        for (int k = 0; k < 100; ++k)
        {
            juce::AudioBuffer<float> b(2, blockSize);
            b.clear();
            for (int i = 0; i < blockSize; ++i) b.setSample(0, i, hits(k * blockSize + i, 0.6));
            m->processBlock(b, midi);
            for (int i = 0; i < blockSize; ++i) diff += std::abs(b.getSample(0, i) - b.getSample(1, i));
        }
        check(diff > 1.0, "Con entrada mono la reverb sale estéreo (L y R distintos)");
    }

    // ---- bloques raros ----
    {
        auto p = makeProcessor();
        juce::MidiBuffer midi;
        bool finite = true;
        for (int len : { 1, 7, 64, 2048, 3, 480, 5000 })
            for (int rep = 0; rep < 20; ++rep)
            {
                juce::AudioBuffer<float> b(2, len);
                for (int i = 0; i < len; ++i) { b.setSample(0, i, 0.5f * (float) std::sin(i * 0.1)); b.setSample(1, i, 0.3f); }
                p->processBlock(b, midi);
                for (int i = 0; i < len; ++i) finite = finite && std::isfinite(b.getSample(0, i)) && std::isfinite(b.getSample(1, i));
            }
        check(finite && p->getLatencySamples() == 0 && p->getTailLengthSeconds() >= 10.0, "Bloques raros: salida finita; sin latencia; cola informada al DAW");
    }

    // ---- estado ----
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::mode, 1.0f);
        setParam(*p, ParamIDs::decay, 72.0f);
        setParam(*p, ParamIDs::predelay, 33.0f);
        juce::MemoryBlock state;
        p->getStateInformation(state);
        auto p2 = makeProcessor();
        p2->setStateInformation(state.getData(), (int) state.getSize());
        auto v = [&](const juce::String& id) { return p2->apvts.getRawParameterValue(id)->load(); };
        check(v(ParamIDs::mode) > 0.5f && std::abs(v(ParamIDs::decay) - 72.0f) < 0.6f && std::abs(v(ParamIDs::predelay) - 33.0f) < 0.6f,
              "El estado se guarda y se restaura");
    }

    // ---- UI ----
    {
        auto p = makeProcessor();
        std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditor());
        bool ok = true;
        for (auto size : { std::pair { 980, 560 }, std::pair { 1140, 620 }, std::pair { 1700, 1000 } })
        {
            editor->setSize(size.first, size.second);
            dynamic_cast<DecimulRivetEditor*>(editor.get())->pumpNow();
            ok = ok && editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f).getWidth() == size.first;
        }
        check(ok, "La UI se dibuja a 980x560, 1140x620 y 1700x1000");
    }

    std::cout << (failures == 0 ? "\nTODO OK" : (juce::String("\nHAY FALLAS: ") + juce::String(failures)).toRawUTF8()) << std::endl;
    return failures == 0 ? 0 : 1;
}
