// Test del procesador de Plumb (el motor se prueba aparte, sin JUCE, en PlumbDspTest.cpp).
// Compilar con: cmake -DDECIMU_PLUMB_TESTS=ON y correr PlumbEngineTest.exe.
// Con `--screenshot ruta.png` guarda una captura de la UI con una "mezcla" de ejemplo.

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

    void setParam(DecimulPlumbProcessor& p, const juce::String& id, float plain)
    {
        auto* param = p.apvts.getParameter(id);
        param->setValueNotifyingHost(param->convertTo0to1(plain));
    }

    std::unique_ptr<DecimulPlumbProcessor> makeProcessor()
    {
        auto p = std::make_unique<DecimulPlumbProcessor>();
        p->setRateAndBufferSizeDetails(sr, blockSize);
        p->prepareToPlay(sr, blockSize);
        return p;
    }

    // Corre `seconds` de señal generada por gen(i, l, r); devuelve la mayor diferencia salida-entrada.
    template <typename Gen>
    double run(DecimulPlumbProcessor& p, double seconds, Gen gen, std::function<void()> every100ms = {})
    {
        juce::MidiBuffer midi;
        const int total = (int) std::lround(seconds * sr);
        double maxDiff = 0.0;
        int sinceTick = 0;
        for (int start = 0; start < total; start += blockSize)
        {
            const int n = std::min(blockSize, total - start);
            juce::AudioBuffer<float> b(2, n), copy(2, n);
            for (int i = 0; i < n; ++i)
            {
                float l, r;
                gen(start + i, l, r);
                b.setSample(0, i, l);
                b.setSample(1, i, r);
            }
            copy.makeCopyOf(b);
            p.processBlock(b, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                    maxDiff = std::max(maxDiff, (double) std::abs(b.getSample(c, i) - copy.getSample(c, i)));
            sinceTick += n;
            if (every100ms && sinceTick >= 4800) { sinceTick = 0; every100ms(); }
        }
        return maxDiff;
    }

    // "Mezcla" de ejemplo: bombo, bajo, acordes abiertos en estéreo y ruido de platillos, con una parte más baja.
    void demoMix(int i, float& l, float& r)
    {
        static std::mt19937 rng(11);
        static std::normal_distribution<float> g(0.0f, 1.0f);
        const double t = i / sr;
        const double beat = std::fmod(t, 0.5);
        const double section = t < 12.0 ? 0.45 : 1.0;   // estrofa más baja, estribillo más fuerte
        const double kick = std::exp(-beat * 18.0) * std::sin(2.0 * pi * (50.0 + 90.0 * std::exp(-beat * 30.0)) * beat);
        const double bass = 0.25 * std::sin(2.0 * pi * 55.0 * t) * (0.6 + 0.4 * std::sin(2.0 * pi * 0.5 * t));
        double chordL = 0.0, chordR = 0.0;
        for (double f : { 220.0, 277.18, 329.63, 440.0 })
        {
            chordL += 0.06 * std::sin(2.0 * pi * f * t);
            chordR += 0.06 * std::sin(2.0 * pi * f * 1.003 * t + 0.7);
        }
        const double hat = 0.05 * g(rng) * std::exp(-std::fmod(t, 0.25) * 40.0);
        const double hatR = 0.05 * g(rng) * std::exp(-std::fmod(t, 0.25) * 40.0);
        l = (float) (section * (0.6 * kick + bass + chordL + hat));
        r = (float) (section * (0.6 * kick + bass + chordR + hatR));
    }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    // ---- Captura de la UI ----
    if (argc >= 3 && juce::String(argv[1]) == "--screenshot")
    {
        auto p = makeProcessor();
        std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditor());
        if (const auto shotSize = juce::SystemStats::getEnvironmentVariable("DECIMU_SHOT_SIZE", {}); shotSize.contains("x"))
            editor->setSize(shotSize.upToFirstOccurrenceOf("x", false, false).getIntValue(),
                            shotSize.fromFirstOccurrenceOf("x", false, false).getIntValue());
        auto* ed = dynamic_cast<DecimulPlumbEditor*>(editor.get());
        run(*p, 40.0, demoMix, [ed] { ed->pumpNow(); });
        ed->pumpNow();

        const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f);
        const juce::File out(argv[2]);
        out.deleteFile();
        juce::PNGImageFormat png;
        juce::FileOutputStream stream(out);
        return (stream.openedOk() && png.writeImageToStream(image, stream)) ? 0 : 1;
    }

    // ---- No toca el audio ----
    {
        auto p = makeProcessor();
        const double diff = run(*p, 3.0, demoMix);
        check(diff == 0.0, "El audio pasa intacto (bit a bit)", juce::String(diff, 10));
        check(p->getLatencySamples() == 0 && !p->acceptsMidi(), "Sin latencia ni MIDI");
    }

    // ---- Mide -23 LUFS con el seno de referencia (sin transporte: integra siempre) ----
    {
        auto p = makeProcessor();
        const float a = std::pow(10.0f, -23.0f / 20.0f);
        run(*p, 20.0, [a](int i, float& l, float& r) { l = r = a * (float) std::sin(2.0 * pi * 1000.0 * i / sr); });
        const auto rd = p->getReadings();
        check(std::abs(rd.integrated + 23.0f) < 0.1f && std::abs(rd.shortTerm + 23.0f) < 0.1f && std::abs(rd.momentary + 23.0f) < 0.1f,
              "Seno de 1 kHz a -23 dBFS: -23 LUFS integrado, corto y momentáneo",
              juce::String(rd.integrated, 2) + " / " + juce::String(rd.shortTerm, 2) + " / " + juce::String(rd.momentary, 2));
        check(std::abs(rd.truePeakMaxDb + 23.0f) < 0.1f && rd.correlation > 0.99f, "Pico real y correlación del seno",
              juce::String(rd.truePeakMaxDb, 2) + " dBTP, corr " + juce::String(rd.correlation, 2));

        DecimulPlumbProcessor::HistoryPoint pts[512];
        const int n = p->readHistory(pts, 512);
        check(n >= 190 && n <= 210 && std::abs(pts[n - 1].shortTerm + 23.0f) < 0.1f, "Historia: un punto cada 100 ms", juce::String(n) + " puntos");
        std::vector<float> l(40000), r(40000);
        const int frames = p->readAudio(l.data(), r.data(), 40000);
        check(frames > 30000, "El audio para el espectro y el vectorscopio llega a la UI", juce::String(frames) + " muestras");

        p->requestReset();
        run(*p, 0.05, [](int, float& l, float& r) { l = r = 0.0f; });
        const auto rd2 = p->getReadings();
        check(rd2.integrated < -150.0f && rd2.truePeakMaxDb < -150.0f, "RESET borra el integrado y el pico máximo");
    }

    // ---- Mono ----
    {
        auto m = std::make_unique<DecimulPlumbProcessor>();
        m->setPlayConfigDetails(1, 1, sr, blockSize);
        m->prepareToPlay(sr, blockSize);
        juce::MidiBuffer midi;
        bool finite = true;
        for (int k = 0; k < 100; ++k)
        {
            juce::AudioBuffer<float> b(1, blockSize);
            for (int i = 0; i < blockSize; ++i) b.setSample(0, i, 0.3f * (float) std::sin((k * blockSize + i) * 0.05));
            m->processBlock(b, midi);
        }
        const auto rd = m->getReadings();
        finite = std::isfinite(rd.momentary) && rd.momentary > -40.0f;
        check(m->getTotalNumInputChannels() == 1 && finite, "Pistas mono: mide", juce::String(rd.momentary, 2));
    }

    // ---- Bloques raros ----
    {
        auto p = makeProcessor();
        juce::MidiBuffer midi;
        bool ok = true;
        for (int len : { 1, 7, 64, 4096, 3, 480, 9000 })
            for (int rep = 0; rep < 20; ++rep)
            {
                juce::AudioBuffer<float> b(2, len);
                for (int i = 0; i < len; ++i) { b.setSample(0, i, 0.5f * (float) std::sin(i * 0.1)); b.setSample(1, i, -0.2f); }
                p->processBlock(b, midi);
            }
        const auto rd = p->getReadings();
        ok = std::isfinite(rd.momentary) && std::isfinite(rd.correlation);
        check(ok, "Bloques de 1, 7, 64, 4096, 3, 480 y 9000 muestras: lecturas finitas");
    }

    // ---- Estado ----
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::target, 7.0f);
        setParam(*p, ParamIDs::playOnly, 0.0f);
        juce::MemoryBlock state;
        p->getStateInformation(state);
        auto p2 = makeProcessor();
        p2->setStateInformation(state.getData(), (int) state.getSize());
        check((int) p2->apvts.getRawParameterValue(ParamIDs::target)->load() == 7 && p2->apvts.getRawParameterValue(ParamIDs::playOnly)->load() < 0.5f,
              "El estado (meta y PLAY ONLY) se guarda y se restaura");
    }

    // ---- La UI se abre y se dibuja en varios tamaños ----
    {
        auto p = makeProcessor();
        run(*p, 4.0, demoMix);
        std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditor());
        bool ok = true;
        for (auto size : { std::pair { 1000, 600 }, std::pair { 1200, 700 }, std::pair { 1800, 1100 } })
        {
            editor->setSize(size.first, size.second);
            dynamic_cast<DecimulPlumbEditor*>(editor.get())->pumpNow();
            const auto img = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f);
            ok = ok && img.getWidth() == size.first;
        }
        check(ok, "La UI se dibuja a 1000x600, 1200x700 y 1800x1100");
    }

    std::cout << (failures == 0 ? "\nTODO OK" : (juce::String("\nHAY FALLAS: ") + juce::String(failures)).toRawUTF8()) << std::endl;
    return failures == 0 ? 0 : 1;
}
