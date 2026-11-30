// Test del procesador de Trowel (el motor se prueba aparte, sin JUCE, en TrowelDspTest.cpp).
// Compilar con: cmake -DDECIMU_TROWEL_TESTS=ON y correr TrowelEngineTest.exe.
// Con `--screenshot ruta.png` guarda una captura de la UI con una voz despareja de ejemplo.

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

    void setParam(DecimulTrowelProcessor& p, const juce::String& id, float plain)
    {
        auto* param = p.apvts.getParameter(id);
        param->setValueNotifyingHost(param->convertTo0to1(plain));
    }

    float getParam(DecimulTrowelProcessor& p, const juce::String& id) { return p.apvts.getRawParameterValue(id)->load(); }

    std::unique_ptr<DecimulTrowelProcessor> makeProcessor(bool withSidechain = false)
    {
        auto p = std::make_unique<DecimulTrowelProcessor>();
        if (withSidechain)
        {
            auto layout = p->getBusesLayout();
            layout.inputBuses.getReference(1) = juce::AudioChannelSet::stereo();
            p->setBusesLayout(layout);
        }
        p->setRateAndBufferSizeDetails(sr, blockSize);
        p->prepareToPlay(sr, blockSize);
        return p;
    }

    // Frases de "voz" (armónicos de 190 Hz) con pausas; el nivel de cada frase cambia.
    float phraseVoice(int i, const std::vector<double>& levelsDb)
    {
        const double t = i / sr;
        const int phrase = (int) (t / 2.0);
        const double inPhrase = std::fmod(t, 2.0);
        if (phrase >= (int) levelsDb.size() || inPhrase > 1.5)
            return 0.0003f * (float) std::sin(i * 1.7);   // pausa con un poco de ruido
        const double env = std::min(1.0, inPhrase * 20.0) * std::min(1.0, (1.5 - inPhrase) * 20.0);
        const double a = std::pow(10.0, levelsDb[(size_t) phrase] / 20.0) * env;
        double s = 0.0;
        for (int h = 1; h <= 8; ++h) s += std::sin(2.0 * pi * 190.0 * h * t) / h;
        return (float) (a * 0.55 * s);
    }

    double kLevel(const std::vector<float>& v, int from, int to)
    {
        trowel::KWeighting k;
        k.prepare(sr);
        double s = 0.0;
        for (int i = 0; i < to; ++i)
        {
            const double y = k.process(v[(size_t) i]);
            if (i >= from) s += y * y;
        }
        return -0.691 + 10.0 * std::log10(2.0 * s / std::max(1, to - from) + 1e-20);
    }

    // Corre mono-en-estéreo (L = R) y devuelve L; sc (opcional) va por el sidechain.
    std::vector<float> run(DecimulTrowelProcessor& p, const std::vector<float>& in, const std::vector<float>* sc = nullptr,
                           std::function<void()> every100ms = {})
    {
        juce::MidiBuffer midi;
        std::vector<float> out(in.size());
        const int chans = sc != nullptr ? 4 : 2;
        int since = 0;
        for (size_t st = 0; st < in.size(); st += blockSize)
        {
            const int n = (int) std::min<size_t>(blockSize, in.size() - st);
            juce::AudioBuffer<float> b(chans, n);
            for (int i = 0; i < n; ++i)
            {
                b.setSample(0, i, in[st + (size_t) i]);
                b.setSample(1, i, in[st + (size_t) i]);
                if (sc != nullptr) { b.setSample(2, i, (*sc)[st + (size_t) i]); b.setSample(3, i, (*sc)[st + (size_t) i]); }
            }
            p.processBlock(b, midi);
            for (int i = 0; i < n; ++i) out[st + (size_t) i] = b.getSample(0, i);
            since += n;
            if (every100ms && since >= 4800) { since = 0; every100ms(); }
        }
        return out;
    }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const std::vector<double> uneven { -30.0, -16.0, -26.0, -12.0, -22.0, -32.0, -18.0 };

    // ---- Captura de la UI ----
    if (argc >= 3 && juce::String(argv[1]) == "--screenshot")
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::range, 9.0f);
        setParam(*p, ParamIDs::speed, 65.0f);
        std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditor());
        if (const auto shotSize = juce::SystemStats::getEnvironmentVariable("DECIMU_SHOT_SIZE", {}); shotSize.contains("x"))
            editor->setSize(shotSize.upToFirstOccurrenceOf("x", false, false).getIntValue(),
                            shotSize.fromFirstOccurrenceOf("x", false, false).getIntValue());
        auto* ed = dynamic_cast<DecimulTrowelEditor*>(editor.get());
        std::vector<float> in((size_t) (sr * 11.4));
        for (size_t i = 0; i < in.size(); ++i) in[i] = phraseVoice((int) i, uneven);
        run(*p, in, nullptr, [&] { p->publishRide(); ed->pumpNow(); });
        p->publishRide();
        ed->pumpNow();
        const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f);
        const juce::File out(argv[2]);
        out.deleteFile();
        juce::PNGImageFormat png;
        juce::FileOutputStream stream(out);
        return (stream.openedOk() && png.writeImageToStream(image, stream)) ? 0 : 1;
    }

    std::vector<float> in((size_t) (sr * 14.0));
    for (size_t i = 0; i < in.size(); ++i) in[i] = phraseVoice((int) i, uneven);

    // ---- Empareja frases desparejas ----
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::target, -20.0f);
        setParam(*p, ParamIDs::range, 12.0f);
        setParam(*p, ParamIDs::speed, 70.0f);
        auto out = run(*p, in);
        double inLo = 1e9, inHi = -1e9, outLo = 1e9, outHi = -1e9;
        for (int k = 0; k < 7; ++k)
        {
            const int from = (int) ((k * 2.0 + 0.7) * sr), to = (int) ((k * 2.0 + 1.4) * sr);
            const double a = kLevel(in, from, to), b = kLevel(out, from, to);
            inLo = std::min(inLo, a); inHi = std::max(inHi, a);
            outLo = std::min(outLo, b); outHi = std::max(outHi, b);
        }
        check((outHi - outLo) < (inHi - inLo) * 0.4, "Frases con 20 dB de diferencia quedan mucho más parejas",
              "entrada " + juce::String(inHi - inLo, 1) + " dB de diferencia -> salida " + juce::String(outHi - outLo, 1) + " dB");
        check(p->getLatencySamples() == 0, "Sin latencia");
    }

    // ---- AUTO publica el fader como parámetro (lo que graba el DAW) ----
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::target, -14.0f);
        std::vector<float> quiet((size_t) (sr * 3.0));
        for (size_t i = 0; i < quiet.size(); ++i) quiet[i] = phraseVoice((int) (i % (size_t) (sr * 1.4)) + (int) (sr * 0.05), { -30.0 });
        run(*p, quiet);
        p->publishRide();
        const float ride = getParam(*p, ParamIDs::ride);
        check(ride > 3.0f && std::abs(ride - p->currentRideDb.load()) < 0.1f, "AUTO: el parámetro RIDE sigue a lo calculado",
              juce::String(ride, 2) + " dB (motor " + juce::String(p->currentRideDb.load(), 2) + ")");
    }

    // ---- Manual: aplica el RIDE fijado ----
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::autoMode, 0.0f);
        setParam(*p, ParamIDs::ride, -6.0f);
        std::vector<float> c((size_t) sr, 0.25f);
        auto out = run(*p, c);
        const double db = 20.0 * std::log10(out.back() / 0.25);
        check(std::abs(db + 6.0) < 0.05, "Manual (AUTO apagado): aplica el fader RIDE (-6 dB)", juce::String(db, 2) + " dB");
        p->publishRide();
        check(std::abs(getParam(*p, ParamIDs::ride) + 6.0f) < 0.01f, "Manual: el plugin no pisa el fader");
    }

    // ---- Bypass exacto ----
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::bypass, 1.0f);
        auto out = run(*p, in);
        double diff = 0.0;
        for (size_t i = (size_t) sr; i < in.size(); ++i) diff = std::max(diff, (double) std::abs(out[i] - in[i]));
        check(diff < 1e-6, "Bypass: sale la entrada intacta", juce::String(diff, 8));
    }

    // ---- Sidechain: la voz sigue a la música ----
    {
        auto p = makeProcessor(true);
        setParam(*p, ParamIDs::sidechain, 1.0f);
        setParam(*p, ParamIDs::range, 12.0f);
        setParam(*p, ParamIDs::speed, 70.0f);
        std::vector<float> steady((size_t) (sr * 16.0)), music(steady.size());
        std::mt19937 rng(8);
        std::normal_distribution<float> g(0.0f, 1.0f);
        for (size_t i = 0; i < steady.size(); ++i)
        {
            const double t = (double) i / sr;
            double s = 0.0;
            for (int h = 1; h <= 6; ++h) s += std::sin(2.0 * pi * 190.0 * h * t) / h;
            steady[i] = (float) (0.05 * s);
            music[i] = g(rng) * (t < 8.0 ? 0.015f : 0.06f);
        }
        auto out = run(*p, steady, &music);
        const double a = kLevel(out, (int) (sr * 5.0), (int) (sr * 8.0)), b = kLevel(out, (int) (sr * 13.0), (int) (sr * 16.0));
        check(p->sidechainConnected.load() && b - a > 8.0, "Sidechain conectado: cuando la música sube 12 dB, la voz sube con ella",
              juce::String(a, 1) + " -> " + juce::String(b, 1) + " dB");
    }

    // ---- Bloques raros y mono ----
    {
        auto p = makeProcessor();
        juce::MidiBuffer midi;
        bool finite = true;
        for (int len : { 1, 7, 64, 2048, 3, 480, 5000 })
            for (int rep = 0; rep < 30; ++rep)
            {
                juce::AudioBuffer<float> b(2, len);
                for (int i = 0; i < len; ++i) { b.setSample(0, i, 0.5f * (float) std::sin(i * 0.1)); b.setSample(1, i, 0.3f); }
                p->processBlock(b, midi);
                for (int i = 0; i < len; ++i)
                    if (!std::isfinite(b.getSample(0, i)) || !std::isfinite(b.getSample(1, i))) finite = false;
            }
        check(finite, "Bloques de 1, 7, 64, 2048, 3, 480 y 5000 muestras: salida finita");

        auto m = std::make_unique<DecimulTrowelProcessor>();
        m->setPlayConfigDetails(1, 1, sr, blockSize);
        m->prepareToPlay(sr, blockSize);
        juce::AudioBuffer<float> b(1, blockSize);
        for (int i = 0; i < blockSize; ++i) b.setSample(0, i, 0.2f);
        m->processBlock(b, midi);
        check(m->getTotalNumInputChannels() == 1 && std::isfinite(b.getSample(0, blockSize - 1)), "Pistas mono");
    }

    // ---- Estado ----
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::target, -23.5f);
        setParam(*p, ParamIDs::floorLevel, -38.0f);
        setParam(*p, ParamIDs::autoMode, 0.0f);
        setParam(*p, ParamIDs::ride, 3.25f);
        juce::MemoryBlock state;
        p->getStateInformation(state);
        auto p2 = makeProcessor();
        p2->setStateInformation(state.getData(), (int) state.getSize());
        check(std::abs(getParam(*p2, ParamIDs::target) + 23.5f) < 0.06f && std::abs(getParam(*p2, ParamIDs::floorLevel) + 38.0f) < 0.3f
                  && getParam(*p2, ParamIDs::autoMode) < 0.5f && std::abs(getParam(*p2, ParamIDs::ride) - 3.25f) < 0.02f,
              "El estado se guarda y se restaura");
    }

    // ---- UI ----
    {
        auto p = makeProcessor();
        run(*p, in);
        std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditor());
        bool ok = true;
        for (auto size : { std::pair { 980, 560 }, std::pair { 1140, 620 }, std::pair { 1700, 1000 } })
        {
            editor->setSize(size.first, size.second);
            dynamic_cast<DecimulTrowelEditor*>(editor.get())->pumpNow();
            ok = ok && editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f).getWidth() == size.first;
        }
        check(ok, "La UI se dibuja a 980x560, 1140x620 y 1700x1000");
    }

    std::cout << (failures == 0 ? "\nTODO OK" : (juce::String("\nHAY FALLAS: ") + juce::String(failures)).toRawUTF8()) << std::endl;
    return failures == 0 ? 0 : 1;
}
