// Test del procesador de Guitars v0.5: Drive calibrado, gate ligado, Tone/Cab suavizados,
// Space/Echo/Modulation propios. Compilar con: cmake -DDECIMU_GUITARS_TESTS=ON y correr
// GuitarsEngineTest.exe. Al final imprime "TODO OK" si no falló nada.

#include "../Source/PluginProcessor.h"
#include "../Source/Presets.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <chrono>
#include <cmath>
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

    double dbOf(double lin) { return 20.0 * std::log10(std::max(lin, 1.0e-12)); }

    double rmsOf(const std::vector<float>& v, size_t from = 0)
    {
        double s = 0.0;
        for (size_t i = from; i < v.size(); ++i) s += (double) v[i] * v[i];
        return std::sqrt(s / (double) std::max<size_t>(1, v.size() - from));
    }

    std::vector<float> whiteNoise(int n, float amp, unsigned seed)
    {
        std::mt19937 rng(seed);
        std::uniform_real_distribution<float> d(-1.0f, 1.0f);
        std::vector<float> v((size_t) n);
        for (auto& x : v) x = d(rng) * amp;
        return v;
    }

    std::vector<float> sine(int n, double freq, float amp)
    {
        std::vector<float> v((size_t) n);
        for (int i = 0; i < n; ++i)
            v[(size_t) i] = amp * (float) std::sin(2.0 * juce::MathConstants<double>::pi * freq * i / sr);
        return v;
    }

    bool allFinite(const std::vector<float>& v, float limit = 50.0f)
    {
        for (float x : v)
            if (!std::isfinite(x) || std::abs(x) > limit)
                return false;
        return true;
    }

    void setParam(DecimulGuitarsProcessor& p, const juce::String& id, float plain)
    {
        auto* param = p.apvts.getParameter(id);
        param->setValueNotifyingHost(param->convertTo0to1(plain));
    }

    void runStereo(DecimulGuitarsProcessor& p, std::vector<float>& l, std::vector<float>& r)
    {
        juce::MidiBuffer midi;
        for (size_t start = 0; start < l.size(); start += blockSize)
        {
            const int n = (int) std::min<size_t>(blockSize, l.size() - start);
            juce::AudioBuffer<float> b(2, n);
            for (int i = 0; i < n; ++i)
            {
                b.setSample(0, i, l[start + (size_t) i]);
                b.setSample(1, i, r[start + (size_t) i]);
            }
            p.processBlock(b, midi);
            for (int i = 0; i < n; ++i)
            {
                l[start + (size_t) i] = b.getSample(0, i);
                r[start + (size_t) i] = b.getSample(1, i);
            }
        }
    }

    // Todo apagado salvo lo que se prenda a mano.
    std::unique_ptr<DecimulGuitarsProcessor> makeProcessor()
    {
        auto p = std::make_unique<DecimulGuitarsProcessor>();
        p->setRateAndBufferSizeDetails(sr, blockSize);
        p->prepareToPlay(sr, blockSize);
        setParam(*p, ParamIDs::toneEnabled, 0.0f);
        return p;
    }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    // Con  guarda una captura de la UI (DECIMU_SHOT_SIZE=1700x1000 estira la ventana).
    if (argc >= 3 && juce::String(argv[1]) == "--screenshot")
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::limThreshold, -9.0f);
        auto l = whiteNoise((int) (sr * 0.3), 0.2f, 3);
        auto r = l;
        runStereo(*p, l, r);
        std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditor());
        if (const auto shotSize = juce::SystemStats::getEnvironmentVariable("DECIMU_SHOT_SIZE", {}); shotSize.contains("x"))
            editor->setSize(shotSize.upToFirstOccurrenceOf("x", false, false).getIntValue(),
                            shotSize.fromFirstOccurrenceOf("x", false, false).getIntValue());
        juce::MessageManager::getInstance()->runDispatchLoopUntil(500);
        const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f);
        const juce::File out(argv[2]);
        out.deleteFile();
        juce::PNGImageFormat png;
        juce::FileOutputStream stream(out);
        return (stream.openedOk() && png.writeImageToStream(image, stream)) ? 0 : 1;
    }

    // ---- Drive calibrado: misma sonoridad (RMS) que la entrada con una guitarra típica ----
    {
        double worst = 0.0;
        juce::String detail;
        for (int mode = 0; mode < 3; ++mode)
            for (float amount : { 10.0f, 35.0f, 60.0f, 85.0f, 100.0f })
            {
                auto p = makeProcessor();
                setParam(*p, ParamIDs::driveMode, (float) mode);
                setParam(*p, ParamIDs::driveAmount, amount);
                auto l = sine((int) sr, 1000.0, 0.178f); // -15 dBFS de pico
                auto r = l;
                runStereo(*p, l, r);
                // el Drive agrega latencia (oversampling): se mide al final, ya en régimen
                const double diff = dbOf(rmsOf(l, 24000)) - dbOf(0.178 / std::sqrt(2.0));
                if (std::abs(diff) > std::abs(worst)) { worst = diff; detail = "modo " + juce::String(mode) + ", " + juce::String(amount, 0) + " %"; }
            }
        check(std::abs(worst) < 1.0, "Drive: el nivel queda igual que la entrada en los 3 modos de 10 a 100 %",
              "peor caso " + juce::String(worst, 2) + " dB (" + detail + ")");
    }
    {
        // Antes (1/sqrt(pre)) al 100 % la salida quedaba unos 18 dB abajo: ya no.
        auto p = makeProcessor();
        setParam(*p, ParamIDs::driveAmount, 100.0f);
        auto l = sine((int) sr, 1000.0, 0.05f);
        auto r = l;
        runStereo(*p, l, r);
        check(rmsOf(l, 24000) > 0.08 && rmsOf(l, 24000) < 1.0, "Drive 100 %: con una señal suave igual hay sonido fuerte y sin pasarse (sustain)",
              juce::String(dbOf(rmsOf(l, 24000)), 1) + " dBFS RMS");
    }
    {
        // Mover Drive de golpe no pega escalones (ganancias rampadas entre bloques).
        auto p = makeProcessor();
        auto l = sine((int) (sr * 2), 440.0, 0.1f);
        auto r = l;
        std::vector<float> l1(l.begin(), l.begin() + 48000), r1 = l1, l2(l.begin() + 48000, l.end()), r2 = l2;
        setParam(*p, ParamIDs::driveAmount, 20.0f);
        runStereo(*p, l1, r1);
        setParam(*p, ParamIDs::driveAmount, 90.0f);
        runStereo(*p, l2, r2);
        double maxStep = 0.0;
        for (size_t i = 1; i < l2.size(); ++i) maxStep = std::max(maxStep, (double) std::abs(l2[i] - l2[i - 1]));
        check(maxStep < 0.5, "Drive: subir de 20 a 90 % de golpe no pega escalones", juce::String(maxStep, 3));
    }

    // ---- Gate ligado ----
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::gateAmount, 60.0f);
        // L = ráfagas fuertes, R = soplido constante bajo: el gate se abre por L y R pasa igual.
        auto l = std::vector<float>((size_t) sr * 2, 0.0f);
        for (size_t i = 0; i < l.size(); ++i)
            if ((i / 12000) % 2 == 0) l[i] = 0.4f * (float) std::sin(2.0 * juce::MathConstants<double>::pi * 300.0 * (double) i / sr);
        auto r = sine((int) (sr * 2), 500.0, 0.002f); // -54 dBFS: por sí solo no abre el gate (umbral -44 dB)
        const auto r0 = r;
        runStereo(*p, l, r);
        // en los tramos con L fuerte (abierto) R sale como entró; en los silencios de L, los dos se cierran
        const double rOpen = rmsOf(std::vector<float>(r.begin() + 6000, r.begin() + 11000)) / rmsOf(std::vector<float>(r0.begin() + 6000, r0.begin() + 11000));
        const double rClosed = rmsOf(std::vector<float>(r.begin() + 22000, r.begin() + 23500)) / rmsOf(std::vector<float>(r0.begin() + 22000, r0.begin() + 23500));
        check(rOpen > 0.9 && rClosed < 0.1, "Gate ligado: R abre y cierra junto con L (la imagen no se mueve)",
              "abierto " + juce::String(rOpen, 2) + ", cerrado " + juce::String(rClosed, 3));
    }

    // ---- Tone / Cab suavizados y transparentes en cero ----
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::toneEnabled, 1.0f);
        setParam(*p, ParamIDs::toneMode, 1.0f);
        // Tone en plano igual agrega el peak fijo de +4 dB del mid-sweep: se compara contra el cálculo de JUCE.
        auto l = sine((int) sr, 800.0, 0.1f);
        auto r = l;
        runStereo(*p, l, r);
        const double gain = dbOf(rmsOf(l, 24000)) - dbOf(0.1 / std::sqrt(2.0));
        check(std::abs(gain - 4.0) < 0.3, "Tone: el peak del mid-sweep sube 4 dB en su frecuencia", juce::String(gain, 2) + " dB");
    }
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::cabEnabled, 1.0f);
        setParam(*p, ParamIDs::cabMode, 0.0f);
        auto n1 = whiteNoise((int) sr * 2, 0.3f, 31);
        auto n2 = n1;
        runStereo(*p, n1, n2);
        check(allFinite(n1, 3.0f) && rmsOf(n1, 24000) < 0.3 * 0.58, "Cab: recorta graves y agudos (menos energía que el ruido blanco)");
    }

    // ---- Modulación ----
    {
        // Chorus estéreo: una guitarra mono sale con L y R distintos.
        auto p = makeProcessor();
        setParam(*p, ParamIDs::modAmount, 100.0f);
        setParam(*p, ParamIDs::modMode, 0.0f);
        auto l = whiteNoise((int) sr * 3, 0.2f, 41);
        auto r = l;
        runStereo(*p, l, r);
        double lr = 0.0, ll = 0.0, rr = 0.0;
        for (size_t i = 24000; i < l.size(); ++i) { lr += (double) l[i] * r[i]; ll += (double) l[i] * l[i]; rr += (double) r[i] * r[i]; }
        const double corr = lr / std::sqrt(ll * rr);
        check(corr < 0.97 && allFinite(l, 3.0f), "Chorus: con entrada mono, L y R salen distintos", juce::String(corr, 3));
        for (int mode : { 1, 2 })
        {
            auto q = makeProcessor();
            setParam(*q, ParamIDs::modAmount, 100.0f);
            setParam(*q, ParamIDs::modMode, (float) mode);
            auto a = whiteNoise((int) sr * 3, 0.2f, 42);
            auto b = a;
            runStereo(*q, a, b);
            check(allFinite(a, 5.0f) && allFinite(b, 5.0f), mode == 1 ? "Flanger: estable" : "Phaser: estable");
        }
    }

    // ---- Space / Echo ----
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::spaceAmount, 70.0f);
        setParam(*p, ParamIDs::spaceMode, 2.0f);
        setParam(*p, ParamIDs::echoAmount, 50.0f);
        setParam(*p, ParamIDs::echoDivision, 2.0f);
        setParam(*p, ParamIDs::echoFeedback, 100.0f);
        setParam(*p, ParamIDs::modAmount, 60.0f);
        setParam(*p, ParamIDs::driveAmount, 50.0f);
        setParam(*p, ParamIDs::cabEnabled, 1.0f);
        setParam(*p, ParamIDs::toneEnabled, 1.0f);
        auto l = whiteNoise((int) (sr * 10), 0.3f, 51);
        auto r = whiteNoise((int) (sr * 10), 0.3f, 52);
        const auto t0 = std::chrono::steady_clock::now();
        runStereo(*p, l, r);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        check(allFinite(l, 10.0f) && allFinite(r, 10.0f), "Guitars: cadena completa con feedback 100 %, sin NaN ni explosión");
        check(10.0 / secs > 15.0, "Guitars: rendimiento", juce::String(10.0 / secs, 1) + "x tiempo real");
    }
    {
        // Apagar el Space (LED) y volver a prenderlo: no vuelve la cola vieja.
        auto p = makeProcessor();
        setParam(*p, ParamIDs::spaceAmount, 100.0f);
        setParam(*p, ParamIDs::spaceMode, 2.0f);
        auto burst = whiteNoise(24000, 0.5f, 61);
        auto burstR = burst;
        runStereo(*p, burst, burstR);
        const double tailPeak = rmsOf(burst, 12000);
        setParam(*p, ParamIDs::spaceEnabled, 0.0f);
        std::vector<float> silL((size_t) sr * 2, 0.0f), silR = silL;
        runStereo(*p, silL, silR);
        setParam(*p, ParamIDs::spaceEnabled, 1.0f);
        std::vector<float> aL((size_t) sr, 0.0f), aR = aL;
        runStereo(*p, aL, aR);
        check(dbOf(rmsOf(aL) / tailPeak) < -60.0, "Space: apagar y prender no devuelve audio viejo", juce::String(dbOf(rmsOf(aL) / tailPeak), 1) + " dB");
    }
    {
        // Latencia informada = la del oversampling del Drive, constante.
        auto p = makeProcessor();
        check(p->getLatencySamples() > 48 && p->getLatencySamples() < 120, "Guitars: latencia informada = oversampling del Drive + 1 ms del limiter", juce::String(p->getLatencySamples()) + " muestras");
    }
    {
        // Limiter dentro del plugin: Drive al 100 % + salida +12 dB, techo en -6 dB.
        auto p = makeProcessor();
        setParam(*p, ParamIDs::driveAmount, 100.0f);
        setParam(*p, ParamIDs::outputTrim, 12.0f);
        setParam(*p, ParamIDs::limThreshold, -6.0f);
        auto l = whiteNoise((int) (sr * 3), 0.5f, 91);
        auto r = whiteNoise((int) (sr * 3), 0.5f, 92);
        runStereo(*p, l, r);
        float peak = 0.0f;
        for (size_t i = 0; i < l.size(); ++i) peak = std::max({ peak, std::abs(l[i]), std::abs(r[i]) });
        check(peak <= juce::Decibels::decibelsToGain(-6.0f) * 1.0005f && peak > 0.3f, "Guitars: el limiter de salida frena todo en el techo (-6 dB)", juce::String(dbOf(peak), 2) + " dBFS");
    }

    // ================================================================== v1.0
    // La convolución del gabinete carga el IR en un hilo aparte: se le da tiempo.
    auto settle = [&](DecimulGuitarsProcessor& p)
    {
        for (int k = 0; k < 6; ++k)
        {
            std::vector<float> z((size_t) blockSize * 8, 0.0f), z2 = z;
            runStereo(p, z, z2);
            juce::Thread::sleep(80);
        }
    };
    auto toneLevel = [&](DecimulGuitarsProcessor& p, double f)
    {
        auto l = sine((int) sr, f, 0.05f), r = l;
        runStereo(p, l, r);
        return dbOf(rmsOf(l, 24000) / (0.05 / std::sqrt(2.0)));
    };
    {
        auto p = makeProcessor();
        setParam(*p, ParamIDs::cabEnabled, 1.0f);
        setParam(*p, ParamIDs::cabMode, 1.0f);   // Stack 4x12
        p->syncCabNow();
        settle(*p);
        const double hi = toneLevel(*p, 10000.0), mid = toneLevel(*p, 1000.0);
        check(hi < -20.0 && std::abs(mid) < 3.0, "v1.0 Cab (IR modelado Stack 4x12): 1 kHz pasa y 10 kHz cae fuerte, como un parlante",
              "1 kHz " + juce::String(mid, 1) + " dB, 10 kHz " + juce::String(hi, 1) + " dB");
        setParam(*p, ParamIDs::cabMode, 2.0f);   // DI
        const double di = toneLevel(*p, 10000.0);
        check(std::abs(di) < 0.5, "v1.0 Cab DI: no colorea", juce::String(di, 2) + " dB");
    }
    {
        // IR propio: un WAV con un promedio de 24 muestras (pasa-bajos fuerte)
        const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("decimu-test-ir.wav");
        file.deleteFile();
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os(file.createOutputStream().release());
            std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(os.get(), sr, 1, 24, {}, 0));
            if (w != nullptr)
            {
                os.release();
                juce::AudioBuffer<float> ir(1, 256);
                ir.clear();
                for (int i = 0; i < 24; ++i) ir.setSample(0, i, 1.0f / 24.0f);
                w->writeFromAudioSampleBuffer(ir, 0, 256);
            }
        }
        auto p = makeProcessor();
        const bool loaded = p->loadCustomIr(file);
        setParam(*p, ParamIDs::cabEnabled, 1.0f);
        setParam(*p, ParamIDs::cabMode, 5.0f);
        settle(*p);
        const double hi = toneLevel(*p, 6000.0);
        check(loaded && p->getCustomIrName() == "decimu-test-ir" && hi < -15.0, "v1.0 Custom IR: carga un WAV propio y suena con él",
              juce::String(hi, 1) + " dB a 6 kHz");
        juce::MemoryBlock state;
        p->getStateInformation(state);
        auto p2 = makeProcessor();
        p2->setStateInformation(state.getData(), (int) state.getSize());
        p2->syncCabNow();
        check(p2->getCustomIrName() == "decimu-test-ir", "v1.0 Custom IR: queda guardado con la sesión");
        file.deleteFile();
    }
    {
        // Comp: trabaja igual con poco o mucho nivel
        auto grFor = [&](float amp)
        {
            auto p = makeProcessor();
            setParam(*p, ParamIDs::compAmount, 60.0f);
            std::vector<float> l((size_t) (sr * 4));
            for (size_t i = 0; i < l.size(); ++i)
            {
                const double t = (double) i / sr, ph = std::fmod(t, 0.4);
                l[i] = (float) (amp * std::exp(-ph * 6.0) * std::sin(2.0 * juce::MathConstants<double>::pi * 196.0 * t));
            }
            auto r = l;
            float mx = 0.0f;
            juce::MidiBuffer midi;
            for (size_t st = 0; st < l.size(); st += blockSize)
            {
                const int n = (int) std::min<size_t>(blockSize, l.size() - st);
                juce::AudioBuffer<float> b(2, n);
                b.copyFrom(0, 0, l.data() + st, n);
                b.copyFrom(1, 0, r.data() + st, n);
                p->processBlock(b, midi);
                if (st > (size_t) (2.0 * sr)) mx = std::max(mx, p->compReductionDb.load());
            }
            return mx;
        };
        const float q = grFor(0.03f), h = grFor(0.5f);
        check(q > 2.0f && std::abs(q - h) < 1.5f, "v1.0 Comp: comprime igual una guitarra a -30 dBFS que a -6 dBFS", juce::String(q, 1) + " / " + juce::String(h, 1) + " dB");
    }
    {
        // TIGHT corta graves antes del drive
        auto p = makeProcessor();
        setParam(*p, ParamIDs::driveTight, 100.0f);
        const double lo = toneLevel(*p, 82.0), mid = toneLevel(*p, 1500.0);
        check(lo < -12.0 && std::abs(mid) < 1.0, "v1.0 TIGHT al 100 %: el Mi grave (82 Hz) baja fuerte y 1.5 kHz no", juce::String(lo, 1) + " / " + juce::String(mid, 1) + " dB");
    }
    {
        // Drive Tube asimétrico: aparece el 2º armónico y no queda continua
        auto p = makeProcessor();
        setParam(*p, ParamIDs::driveAmount, 50.0f);
        auto l = sine((int) sr, 200.0, 0.178f), r = l;
        runStereo(*p, l, r);
        double re = 0, im = 0, re1 = 0, im1 = 0, dc = 0;
        for (int i = 12000; i < 36000; ++i)
        {
            const double w = 2.0 * juce::MathConstants<double>::pi * i / sr;
            re += l[(size_t) i] * std::cos(400.0 * w); im += l[(size_t) i] * std::sin(400.0 * w);
            re1 += l[(size_t) i] * std::cos(200.0 * w); im1 += l[(size_t) i] * std::sin(200.0 * w);
            dc += l[(size_t) i];
        }
        const double h2 = dbOf(std::sqrt(re * re + im * im) / std::sqrt(re1 * re1 + im1 * im1));
        check(h2 > -40.0 && std::abs(dc / 24000.0) < 1e-3, "v1.0 Drive Tube asimétrico: 2º armónico presente y sin continua",
              "2º " + juce::String(h2, 1) + " dB, continua " + juce::String(dc / 24000.0, 5));
    }
    {
        // Curva de efectos: Space al 30 % ~21 dB debajo del 100 %
        auto wetFor = [&](float amt)
        {
            auto p = makeProcessor();
            setParam(*p, ParamIDs::spaceAmount, amt);
            auto l = whiteNoise((int) (sr * 2), 0.2f, 3), r = whiteNoise((int) (sr * 2), 0.2f, 4);
            auto dry = makeProcessor();
            auto dl = l, dr = r;
            runStereo(*dry, dl, dr);
            runStereo(*p, l, r);
            double s = 0.0;
            for (size_t i = (size_t) sr; i < l.size(); ++i) { const double d = l[i] - dl[i]; s += d * d; }
            return 10.0 * std::log10(s + 1e-20);
        };
        const double d = wetFor(30.0f) - wetFor(100.0f);
        check(std::abs(d + 20.9) < 1.0, "v1.0 Space al 30 % suena 21 dB más bajo que al 100 % (antes 10 dB)", juce::String(d, 1) + " dB");
    }
    {
        // Afinador: la entrada llega a la UI; presets
        auto p = makeProcessor();
        auto l = sine(8192, 110.0, 0.2f), r = l;
        runStereo(*p, l, r);
        std::vector<float> buf(16384);
        check(p->readTunerAudio(buf.data(), 16384) == 8192, "v1.0 Afinador: el audio de la entrada llega a la UI");
        DecimuPresetBar bar(p->apvts, guitarsPresets());
        bar.apply(2);   // Lead
        check(std::abs(p->apvts.getRawParameterValue(ParamIDs::driveAmount)->load() - 70.0f) < 0.6f && (int) p->apvts.getRawParameterValue(ParamIDs::cabMode)->load() == 1,
              "v1.0 Presets: \"Lead\" carga drive 70 % y Stack 4x12");
    }

    std::cout << (failures == 0 ? "\nTODO OK" : "\nHAY FALLAS: ") << (failures == 0 ? "" : std::to_string(failures).c_str()) << std::endl;
    return failures == 0 ? 0 : 1;
}
