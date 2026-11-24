// Herramienta de prueba sin DAW para el plugin completo (pack real + render + UI):
//   CandombeUiShot.exe <pack> captura.png [loop]         -> captura de la interfaz
//   CandombeUiShot.exe <pack> --render salida.wav bpm segundos loop [nota...]
//        -> renderiza audio con un host simulado (transporte en marcha desde ppq 0) y
//           opcionalmente notas MIDI de golpes al principio; imprime un resumen por pulso.
// <pack> es la carpeta con manifest.xml (se pasa por DECIMU_CANDOMBE_PACK).
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace
{
    struct FakeHost : juce::AudioPlayHead
    {
        double bpm = 120.0, ppq = 0.0;
        bool playing = true;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm(bpm);
            info.setPpqPosition(ppq);
            info.setIsPlaying(playing);
            return info;
        }
    };

    void setParam(DecimulCandombeProcessor& p, const juce::String& id, float value)
    {
        if (auto* prm = p.apvts.getParameter(id))
            prm->setValueNotifyingHost(prm->convertTo0to1(value));
    }

    // Patrón de muestra: chico con su toque, algo de piano y repique con velocities distintas.
    void demoPattern(candombe::Sequencer& s)
    {
        s.clear();
        for (int beat = 0; beat < 4; ++beat)
        {
            s.set(0, beat * 4 + 0, candombe::makeCell(120, -1));
            s.set(0, beat * 4 + 1, candombe::makeCell(85, -1));
            s.set(0, beat * 4 + 2, candombe::makeCell(70, -1));
        }
        s.set(1, 0, candombe::makeCell(110, 0));
        s.set(1, 6, candombe::makeCell(90, 2));
        s.set(1, 8, candombe::makeCell(110, 0));
        s.set(1, 14, candombe::makeCell(60, 1));
        for (int st : { 0, 3, 6, 8, 12, 16, 19, 22, 24, 28 })
            s.set(2, st, candombe::makeCell(40 + (st * 7) % 87, st == 8 ? 4 : -1));
    }

    void pump(int ms)
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil(ms);
    }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3)
    {
        std::printf("uso: CandombeUiShot <pack> captura.png [loop]\n     CandombeUiShot <pack> --render salida.wav bpm segundos loop [nota...]\n");
        return 2;
    }
    _putenv_s("DECIMU_CANDOMBE_PACK", argv[1]);

    DecimulCandombeProcessor proc;
    const bool render = juce::String(argv[2]) == "--render";
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);

    if (render)
    {
        const juce::File outFile(argv[3]);
        const double bpm = std::atof(argv[4]);
        const double seconds = std::atof(argv[5]);
        const int loop = std::atoi(argv[6]);
        const double sr = 48000.0;
        const int block = 512;

        proc.prepareToPlay(sr, block);
        setParam(proc, ParamIDs::loop, (float) loop);
        FakeHost host;
        host.bpm = bpm;
        proc.setPlayHead(&host);

        // El hilo de render estira el loop en segundo plano: se espera a que esté listo.
        juce::AudioBuffer<float> warm(2, block);
        juce::MidiBuffer none;
        host.playing = false;
        for (int i = 0; i < 100 && proc.loopState.load() != DecimulCandombeProcessor::loopReady; ++i)
        {
            proc.processBlock(warm, none);
            juce::Thread::sleep(100);
        }
        std::printf("estado del loop: %d (2 = listo), tempo de origen %d BPM\n", proc.loopState.load(), proc.uiSourceBpm.load());

        // "seq" entre los argumentos: suena el patrón del secuenciador (sin humanizar, para medirlo)
        bool withSeq = false;
        for (int a = 7; a < argc; ++a)
            withSeq = withSeq || juce::String(argv[a]) == "seq";
        setParam(proc, ParamIDs::seqOn, withSeq ? 1.0f : 0.0f);
        if (withSeq)
            for (int beat = 0; beat < 4; ++beat)
                for (int k = 0; k < 3; ++k)
                    proc.sequencer().set(0, beat * 4 + k, candombe::makeCell(100, -1));
        setParam(proc, ParamIDs::humanize, 0.0f);

        host.playing = true;
        host.ppq = 0.0;
        const int total = (int) (seconds * sr);
        juce::AudioBuffer<float> all(2, total);
        for (int s = 0; s < total; s += block)
        {
            const int n = std::min(block, total - s);
            juce::AudioBuffer<float> b(2, n);
            juce::MidiBuffer midi;
            if (s == 0)
                for (int a = 7; a < argc; ++a)
                    midi.addEvent(juce::MidiMessage::noteOn(1, std::atoi(argv[a]), (juce::uint8) 100), 0);
            proc.processBlock(b, midi);
            for (int ch = 0; ch < 2; ++ch)
                all.copyFrom(ch, s, b, ch, 0, n);
            host.ppq += n * bpm / 60.0 / sr;
        }

        const double beat = 60.0 / bpm * sr;
        std::printf("pico general %.1f dB\nnivel RMS por negra (dBFS):", juce::Decibels::gainToDecibels(all.getMagnitude(0, total)));
        for (int b = 0; b < (int) (total / beat) && b < 32; ++b)
            std::printf(" %.0f", juce::Decibels::gainToDecibels(all.getRMSLevel(0, (int) (b * beat), (int) beat), -99.0f));
        std::printf("\n");

        if (withSeq)
        {
            // Dónde arranca cada golpe (ms), para comparar con la grilla de semicorcheas.
            std::printf("golpes detectados (ms):");
            // Energía en ventanas de 2 ms: un golpe es un salto de más de 8 dB respecto de la ventana anterior.
            const float* x = all.getReadPointer(0);
            const int win = (int) (0.002 * sr);
            double prev = 1e-9;
            int last = -100000, count = 0;
            for (int i = 0; i + win < total && count < 20; i += win)
            {
                double e = 1e-9;
                for (int k = 0; k < win; ++k) e += (double) x[i + k] * x[i + k];
                if (e > 10.0 * prev && e > win * 1e-5 && i - last > (int) (0.04 * sr))
                {
                    std::printf(" %.0f", i / sr * 1000.0);
                    last = i;
                    ++count;
                }
                prev = e;
            }
            std::printf("\n");
        }

        outFile.deleteFile();
        juce::WavAudioFormat wav;
        if (auto stream = std::unique_ptr<juce::FileOutputStream>(outFile.createOutputStream()))
            if (std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(stream.get(), sr, 2, 24, {}, 0)); w != nullptr)
            {
                stream.release();
                w->writeFromAudioSampleBuffer(all, 0, total);
            }
        auto loopFile = proc.renderCurrentLoopToFile();
        std::printf("loop exportado: %s (%lld bytes)\n", loopFile.getFullPathName().toRawUTF8(), (long long) loopFile.getSize());
        proc.setPlayHead(nullptr);
        return 0;
    }

    if (argc > 3)
        setParam(proc, ParamIDs::loop, (float) std::atoi(argv[3]));
    const int page = argc > 4 ? std::atoi(argv[4]) : 0;
    setParam(proc, ParamIDs::seqOn, 1.0f);
    demoPattern(proc.sequencer());
    proc.prepareToPlay(48000.0, 512);
    // Un bloque con host en marcha para que el estado del loop y la barra tengan algo que mostrar.
    FakeHost host;
    host.bpm = 112.0;
    host.ppq = 6.0;
    proc.setPlayHead(&host);
    juce::AudioBuffer<float> b(2, 512);
    juce::MidiBuffer m;
    for (int i = 0; i < 60; ++i)
    {
        proc.processBlock(b, m);
        host.ppq += 512 * host.bpm / 60.0 / 48000.0;
        pump(50);
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    editor->setSize(1000, 1000);
    if (auto* ed = dynamic_cast<DecimulCandombeEditor*>(editor.get()))
        ed->showPage(page);
    proc.auditionDrum(1, 1.0f);
    { juce::AudioBuffer<float> b2(2, 512); juce::MidiBuffer m2; proc.processBlock(b2, m2); }
    pump(300);
    auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f);

    juce::File out(argv[2]);
    out.deleteFile();
    juce::FileOutputStream stream(out);
    juce::PNGImageFormat png;
    const bool ok = stream.openedOk() && png.writeImageToStream(image, stream);
    editor.reset();
    proc.setPlayHead(nullptr);
    return ok ? 0 : 1;
}
