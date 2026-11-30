#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include "PlumbDsp.h"

namespace ParamIDs
{
    static const juce::String target     = "target";       // plataforma (índice en plumb::targets())
    static const juce::String playOnly   = "playOnly";     // el integrado solo suma con el transporte andando
}

/**
    DecimuLabs Plumb (nombre de trabajo) — medidor: loudness EBU R128 (momentáneo, corto, integrado, LRA),
    pico real, espectro, vectorscopio y correlación, con las metas de las plataformas. No toca el audio.
    Ver SPEC.md y PlumbDsp.h.
*/
class DecimulPlumbProcessor : public juce::AudioProcessor
{
public:
    DecimulPlumbProcessor();
    ~DecimulPlumbProcessor() override = default;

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

    juce::AudioProcessorValueTreeState apvts;

    /** Pide borrar el integrado, el LRA y los máximos (se hace en el próximo bloque de audio). */
    void requestReset() { resetRequested.store(true); }

    // ---- Lecturas para la UI (LUFS, LU, dB) ----
    struct Readings
    {
        float momentary = -200.0f, shortTerm = -200.0f, integrated = -200.0f, lra = 0.0f;
        float momentaryMax = -200.0f, shortTermMax = -200.0f;
        float truePeakMaxDb = -200.0f, samplePeakMaxDb = -200.0f, correlation = 1.0f;
        bool integrating = false;
    };
    Readings getReadings() const;
    /** Pico real desde la última lectura (para las barras de la UI), en dBTP. */
    float takeRecentTruePeakDb();

    // Historia de loudness: un punto cada 100 ms.
    struct HistoryPoint { float momentary, shortTerm; };
    int readHistory(HistoryPoint* dest, int maxPoints);

    // Audio para el espectro y el vectorscopio (pares L/R).
    int readAudio(float* left, float* right, int maxFrames);

    int getNumInputChannelsInUse() const { return channelsInUse.load(); }

private:
    plumb::LoudnessMeter meter;
    std::atomic<bool> resetRequested { false };
    uint64_t lastSubBlocks = 0;

    std::atomic<float> aMomentary { -200.0f }, aShort { -200.0f }, aIntegrated { -200.0f }, aLra { 0.0f };
    std::atomic<float> aMomentaryMax { -200.0f }, aShortMax { -200.0f }, aTpMax { -200.0f }, aSpMax { -200.0f };
    std::atomic<float> aCorrelation { 1.0f }, aRecentTp { 0.0f };
    std::atomic<bool> aIntegrating { false };
    std::atomic<int> channelsInUse { 2 };

    juce::AbstractFifo historyFifo { 2048 };
    std::array<HistoryPoint, 2048> historyBuffer {};

    static constexpr int audioFifoSize = 32768;
    juce::AbstractFifo audioFifo { audioFifoSize };
    std::vector<float> audioL, audioR;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DecimulPlumbProcessor)
};
