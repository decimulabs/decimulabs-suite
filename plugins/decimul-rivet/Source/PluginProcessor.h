#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include "RivetDsp.h"

namespace ParamIDs
{
    static const juce::String mode       = "mode";        // 0 placa, 1 resorte
    static const juce::String decay      = "decay";       // %
    static const juce::String predelay   = "predelay";    // ms
    static const juce::String size       = "size";        // % (placa: tamaño; resorte: tensión)
    static const juce::String tone       = "tone";        // %
    static const juce::String character  = "character";   // % (placa: modulación; resorte: drip)
    static const juce::String lowCut     = "lowCut";      // Hz
    static const juce::String width      = "width";       // %
    static const juce::String mix        = "mix";         // %
    static const juce::String outputTrim = "outputTrim";  // dB
    static const juce::String bypass     = "bypass";
}

/**
    DecimuLabs Rivet (nombre de trabajo) — reverb de placa (tanque de Dattorro) y de resorte (allpasses estirados
    en un lazo), con PREDELAY, LOW CUT, ancho y un botón SHAKE que sacude el resorte. Sin latencia. Ver SPEC.md.
*/
class DecimulRivetProcessor : public juce::AudioProcessor
{
public:
    DecimulRivetProcessor();
    ~DecimulRivetProcessor() override = default;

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
    double getTailLengthSeconds() const override { return 12.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    rivet::Params readParams() const;

    juce::AudioProcessorValueTreeState apvts;

    /** Sacudón (botón SHAKE): se aplica en el próximo bloque. */
    void requestShake() { shakeRequested.store(true); }

    std::atomic<float> inputPeakDb { -100.0f }, outputPeakDb { -100.0f }, wetPeak { 0.0f }, rt60 { 2.0f };

private:
    rivet::Reverb reverb;
    juce::SmoothedValue<float> smOutput, smBypass;
    std::atomic<bool> shakeRequested { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DecimulRivetProcessor)
};
