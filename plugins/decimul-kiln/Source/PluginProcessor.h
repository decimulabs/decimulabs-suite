#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include "KilnDsp.h"

namespace ParamIDs
{
    // por banda: sufijo 0 (graves), 1 (medios), 2 (agudos)
    inline juce::String drive(int b) { return "drive" + juce::String(b); }   // dB
    inline juce::String type(int b)  { return "type" + juce::String(b); }    // 0 tape, 1 tube, 2 clip
    inline juce::String level(int b) { return "level" + juce::String(b); }   // dB
    inline juce::String bandMix(int b) { return "mix" + juce::String(b); }   // %
    inline juce::String on(int b)    { return "on" + juce::String(b); }
    inline juce::String solo(int b)  { return "solo" + juce::String(b); }

    static const juce::String lowXover   = "lowXover";    // Hz
    static const juce::String highXover  = "highXover";   // Hz
    static const juce::String autoGain   = "autoGain";
    static const juce::String mix        = "mix";         // %
    static const juce::String outputTrim = "outputTrim";  // dB
    static const juce::String bypass     = "bypass";
}

/**
    DecimuLabs Kiln (nombre de trabajo) — saturador de tres bandas (TAPE, TUBE o CLIP en cada una), con
    sobremuestreo 4x y cruces Linkwitz-Riley. Latencia fija de 40 muestras, informada al DAW. Ver SPEC.md.
*/
class DecimulKilnProcessor : public juce::AudioProcessor
{
public:
    DecimulKilnProcessor();
    ~DecimulKilnProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    kiln::Params readParams() const;

    juce::AudioProcessorValueTreeState apvts;

    std::atomic<float> inputPeakDb { -100.0f }, outputPeakDb { -100.0f };
    std::array<std::atomic<float>, kiln::numBands> bandActivity {};

    /** Audio para el espectro de la UI: entrada y salida (mono, L+R). */
    int readAudio(float* in, float* out, int maxFrames);

private:
    kiln::Saturator sat;
    juce::SmoothedValue<float> smOutput, smBypass;
    std::vector<float> dryDelayL, dryDelayR;   // para el bypass alineado con la latencia
    int dryPos = 0;

    static constexpr int fifoSize = 32768;
    juce::AbstractFifo fifo { fifoSize };
    std::vector<float> fifoIn, fifoOut;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DecimulKilnProcessor)
};
