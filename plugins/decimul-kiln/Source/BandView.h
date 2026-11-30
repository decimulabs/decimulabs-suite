#pragma once

#include <DecimuLookAndFeel.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <vector>

namespace KilnColours
{
    const juce::Colour band[3] = { juce::Colour(0xffE0782E), juce::Colour(0xffFFC46A), juce::Colour(0xffFFE9B8) };
}

/**
    Pantalla de Kiln: espectro de entrada (gris) y de salida (color) sobre un eje logarítmico, las tres bandas
    teñidas con su color, el brillo de cada una según cuánto satura, y los dos cruces, que se arrastran con el mouse.
    Arriba de cada banda, su curva de saturación.
*/
class BandView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit BandView(juce::AudioProcessorValueTreeState& state);

    void setSampleRate(double sr) { sampleRate = sr; }
    void pushSamples(const float* in, const float* out, int n);
    void setActivity(int band, float a) { activity[(size_t) band] = std::max(a, activity[(size_t) band] * 0.85f); }
    void update();

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> plotArea() const;
    float xOf(float f) const;
    float fOf(float x) const;
    float param(const juce::String& id) const { return apvts.getRawParameterValue(id)->load(); }
    int crossoverNear(float x) const;

    juce::AudioProcessorValueTreeState& apvts;
    static constexpr int order = 12, size = 1 << order;
    juce::dsp::FFT fft { order };
    std::vector<float> ringIn = std::vector<float>(size, 0.0f), ringOut = std::vector<float>(size, 0.0f);
    std::vector<float> window = std::vector<float>(size, 0.0f), work = std::vector<float>(size * 2, 0.0f);
    std::vector<float> specIn = std::vector<float>(size / 2, -120.0f), specOut = std::vector<float>(size / 2, -120.0f);
    int writePos = 0;
    double sampleRate = 48000.0;
    std::array<float, 3> activity {};
    int dragging = -1;
};
