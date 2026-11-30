// Test del procesador de Kiln (el motor se prueba aparte, sin JUCE, en KilnDspTest.cpp).
// Compilar con: cmake -DDECIMU_KILN_TESTS=ON y correr KilnEngineTest.exe.
// Con `--screenshot ruta.png` guarda una captura de la UI con una mezcla de ejemplo.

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
    constexpr double pi = 3.14159265358979323846;

    void check(bool ok, const juce::String& what, const juce::String& detail = {})
    {
        std::cout << (ok ? "[ OK ] " : "[FAIL] ") << what.toRawUTF8()
                  << (detail.isNotEmpty() ? juce::String("  -> ") + detail : juce::String()).toRawUTF8() << std::endl;
        if (!ok)
            ++failures;
    }

    void setParam(DecimulKilnProcessor& p, const juce::String& id, float plain)
    {
        auto* param = p.apvts.getParameter(id);
        param->setValueNotifyingHost(param->convertTo0to1(plain));
    }

    std::unique_ptr<DecimulKilnProcessor> makeProcessor()
    {
        auto p = std::make_unique<DecimulKilnProcessor>();
        p->setRateAndBufferSizeDetails(sr, blockSize);
        p->prepareToPlay(sr, blockSize);
        return p;
    }

    float demo(int i)
    {
        static std::mt19937 rng(7);
        static std::normal_distribution<float> g(0.0f, 1.0f);
        const double t = i / sr, beat = std::fmod(t, 0.5);
        const double kick = std::exp(-beat * 16.0) * std::sin(2.0 * pi * (48.0 + 80.0 * std::exp(-beat * 30.0)) * beat);
        const double bass = 0.25 * std::sin(2.0 * pi * 55.0 * t);
        const double keys = 0.08 * (std::sin(2.0 * pi * 330.0 * t) + std::sin(2.0 * pi * 415.3 * t) + std::sin(2.0 * pi * 493.9 * t));
        const double hat = 0.05 * g(rng) * std::exp(-std::fmod(t, 0.25) * 30.0);
        return (float) (0.5 * kick + bass + keys + hat);
    }

    void run(DecimulKilnProcessor& p, std::vector<float>& l, std::vector<float>& r, std::function<void()> tick = {})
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
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const int lat = kiln::Saturator::latencySamples;

    if (argc >= 3 && juce::String(argv[1]) == "--screenshot")
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::drive(0), 14.0f);
        setParam(*p, ParamIDs::drive(1), 9.0f);
        setParam(*p, ParamIDs::type(2), 2.0f);
        setParam(*p, ParamIDs::drive(2), 6.0f);
        std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditor());
        auto* ed = dynamic_cast<DecimulKilnEditor*>(editor.get());
        std::vector<float> l((size_t) (sr * 3.0)), r;
        for (size_t i = 0; i < l.size(); ++i) l[i] = demo((int) i);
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

    // ---- latencia informada y bypass alineado ----
    {
        auto p = makeProcessor();
        check(p->getLatencySamples() == lat, "Informa la latencia al DAW", juce::String(p->getLatencySamples()) + " muestras");
        setParam(*p, ParamIDs::bypass, 1.0f);
        std::vector<float> l((size_t) sr), r;
        for (size_t i = 0; i < l.size(); ++i) l[i] = demo((int) i);
        r = l;
        auto in = l;
        run(*p, l, r);
        double d = 0.0;
        for (size_t i = 2000; i < l.size(); ++i) d = std::max(d, (double) std::abs(l[i] - in[i - (size_t) lat]));
        check(d < 1e-6, "Bypass: sale la entrada con el mismo retraso (no salta al prender/apagar)", juce::String(d, 8));
    }

    // ---- satura: suma armónicos; drive 0 a nivel bajo es casi transparente ----
    {
        auto p = makeProcessor();
        for (int b = 0; b < 3; ++b) setParam(*p, ParamIDs::drive(b), 0.0f);
        std::vector<float> l((size_t) sr), r;
        for (size_t i = 0; i < l.size(); ++i) l[i] = 0.01f * (float) std::sin(2.0 * pi * 1000.0 * i / sr);
        r = l;
        auto in = l;
        run(*p, l, r);
        // los cruces corren la fase (suman plano en nivel, no muestra a muestra): se mide nivel y armónicos
        auto tone = [&](const std::vector<float>& v, double f)
        {
            double re = 0.0, im = 0.0;
            for (int i = 12000; i < 36000; ++i) { re += v[(size_t) i] * std::cos(2.0 * pi * f * i / sr); im += v[(size_t) i] * std::sin(2.0 * pi * f * i / sr); }
            return std::sqrt(re * re + im * im);
        };
        const double lvl = 20.0 * std::log10(tone(l, 1000.0) / tone(in, 1000.0));
        const double h3clean = 20.0 * std::log10(tone(l, 3000.0) / tone(l, 1000.0) + 1e-12);
        check(std::abs(lvl) < 0.1 && h3clean < -80.0, "Drive 0 a nivel bajo: mismo nivel y sin armónicos",
              juce::String(lvl, 3) + " dB, 3er armónico " + juce::String(h3clean, 1) + " dB");

        auto q = makeProcessor();
        setParam(*q, ParamIDs::drive(1), 18.0f);
        std::vector<float> a((size_t) sr), bR;
        for (size_t i = 0; i < a.size(); ++i) a[i] = 0.3f * (float) std::sin(2.0 * pi * 1000.0 * i / sr);
        bR = a;
        run(*q, a, bR);
        double re = 0.0, im = 0.0, re1 = 0.0, im1 = 0.0;
        for (int i = 12000; i < 36000; ++i)
        {
            re += a[(size_t) i] * std::cos(2.0 * pi * 3000.0 * i / sr); im += a[(size_t) i] * std::sin(2.0 * pi * 3000.0 * i / sr);
            re1 += a[(size_t) i] * std::cos(2.0 * pi * 1000.0 * i / sr); im1 += a[(size_t) i] * std::sin(2.0 * pi * 1000.0 * i / sr);
        }
        const double h3 = 20.0 * std::log10(std::sqrt(re * re + im * im) / std::sqrt(re1 * re1 + im1 * im1));
        check(h3 > -30.0, "Drive de medios 18 dB: aparece el 3er armónico", juce::String(h3, 1) + " dB");
        check(q->bandActivity[1].load() > 0.05f, "La actividad de la banda llega a la UI", juce::String(q->bandActivity[1].load(), 2));
        float in2[4096], out2[4096];
        check(q->readAudio(in2, out2, 4096) == 4096, "El audio para el espectro llega a la UI");
    }

    // ---- mono, bloques raros ----
    {
        auto m = std::make_unique<DecimulKilnProcessor>();
        m->setPlayConfigDetails(1, 1, sr, blockSize);
        m->prepareToPlay(sr, blockSize);
        juce::MidiBuffer midi;
        bool finite = true;
        for (int len : { 1, 7, 64, 2048, 3, 480, 5000 })
            for (int rep = 0; rep < 10; ++rep)
            {
                juce::AudioBuffer<float> b(1, len);
                for (int i = 0; i < len; ++i) b.setSample(0, i, 0.7f * (float) std::sin(i * 0.1));
                m->processBlock(b, midi);
                for (int i = 0; i < len; ++i) finite = finite && std::isfinite(b.getSample(0, i));
            }
        check(finite && m->getTotalNumInputChannels() == 1, "Mono y bloques de 1 a 5000 muestras: salida finita");
    }

    // ---- estado ----
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::drive(2), 17.5f);
        setParam(*p, ParamIDs::type(0), 2.0f);
        setParam(*p, ParamIDs::lowXover, 333.0f);
        setParam(*p, ParamIDs::solo(1), 1.0f);
        juce::MemoryBlock state;
        p->getStateInformation(state);
        auto p2 = makeProcessor();
        p2->setStateInformation(state.getData(), (int) state.getSize());
        auto v = [&](const juce::String& id) { return p2->apvts.getRawParameterValue(id)->load(); };
        check(std::abs(v(ParamIDs::drive(2)) - 17.5f) < 0.06f && (int) v(ParamIDs::type(0)) == 2 && std::abs(v(ParamIDs::lowXover) - 333.0f) < 2.0f
                  && v(ParamIDs::solo(1)) > 0.5f,
              "El estado se guarda y se restaura");
    }

    // ---- UI ----
    {
        auto p = makeProcessor();
        std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditor());
        bool ok = true;
        for (auto size : { std::pair { 1040, 640 }, std::pair { 1200, 720 }, std::pair { 1800, 1100 } })
        {
            editor->setSize(size.first, size.second);
            dynamic_cast<DecimulKilnEditor*>(editor.get())->pumpNow();
            ok = ok && editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f).getWidth() == size.first;
        }
        check(ok, "La UI se dibuja a 1040x640, 1200x720 y 1800x1100");
    }

    std::cout << (failures == 0 ? "\nTODO OK" : (juce::String("\nHAY FALLAS: ") + juce::String(failures)).toRawUTF8()) << std::endl;
    return failures == 0 ? 0 : 1;
}
