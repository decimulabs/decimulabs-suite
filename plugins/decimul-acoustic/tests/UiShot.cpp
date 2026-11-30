// Renderiza el editor de Acoustic a un PNG sin DAW ni ventana.
// Uso: AcousticUiShot.exe ruta.png [preset] [escala]   (preset: índice de los de fábrica; escala: 0.75..1.5)
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/Presets.h"
#include <cmath>

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    DecimulAcousticProcessor proc;
    proc.setRateAndBufferSizeDetails(48000.0, 512);
    proc.prepareToPlay(48000.0, 512);
    if (argc > 2)
    {
        DecimuPresetBar bar(proc.apvts, acousticPresets());
        bar.apply(juce::String(argv[2]).getIntValue());
    }
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    if (argc > 3)
    {
        const float s = (float) juce::String(argv[3]).getDoubleValue();
        editor->setSize(juce::roundToInt(1400 * s), juce::roundToInt(580 * s));
    }

    // una "voz" de juguete (sílabas fuertes y suaves, con algo de "s") para que se muevan medidores y reducción
    juce::MidiBuffer midi;
    juce::Random rnd(3);
    for (int k = 0; k < 280; ++k)
    {
        juce::AudioBuffer<float> b(2, 512);
        for (int i = 0; i < 512; ++i)
        {
            const double t = (k * 512 + i) / 48000.0, ph = std::fmod(t, 0.25);
            const double env = ph < 0.2 ? std::sin(juce::MathConstants<double>::pi * ph / 0.2) * (((int) (t / 0.25)) % 2 ? 0.4 : 1.0) : 0.0;
            double s = 0.0;
            for (int h = 1; h <= 8; ++h) s += std::sin(2.0 * juce::MathConstants<double>::pi * 210.0 * h * t) / h;
            const double sss = ((int) (t / 0.25)) % 4 == 3 && ph < 0.08 ? 0.15 * (rnd.nextFloat() * 2.0f - 1.0f) : 0.0;
            const float v = (float) (0.12 * env * s + sss);
            b.setSample(0, i, v);
            b.setSample(1, i, v);
        }
        proc.processBlock(b, midi);
        if (k % 8 == 0)
            juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
    }
    if (auto* ed = dynamic_cast<DecimulAcousticEditor*>(editor.get()))
        for (int i = 0; i < 4; ++i) ed->pumpNow();
    juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
    auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.0f);

    juce::File out(argc > 1 ? argv[1] : "acoustic.png");
    out.deleteFile();
    juce::FileOutputStream stream(out);
    juce::PNGImageFormat png;
    return stream.openedOk() && png.writeImageToStream(image, stream) ? 0 : 1;
}
