#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include "TrowelDsp.h"

namespace ParamIDs
{
    static const juce::String target     = "target";      // dB (aprox. LUFS de corto plazo)
    static const juce::String range      = "range";       // dB
    static const juce::String speed      = "speed";       // %
    static const juce::String floorLevel = "floor";       // dB
    static const juce::String sidechain  = "sidechain";   // seguir a la música (entrada de sidechain)
    static const juce::String offset     = "offset";      // dB, voz respecto de la música
    static const juce::String ride       = "ride";        // dB: el "fader" (lo escribe el plugin en AUTO)
    static const juce::String autoMode   = "auto";        // AUTO: calcula y mueve RIDE; apagado: RIDE manual/automatización
    static const juce::String outputTrim = "outputTrim";  // dB
    static const juce::String lookahead  = "lookahead";   // v0.2: anticipación de 30 ms (suma latencia)
    static const juce::String bypass     = "bypass";
}

/**
    DecimuLabs Trowel (nombre de trabajo) — rider de voz: mueve el volumen solo para que la voz quede pareja,
    sin comprimir. En AUTO mueve el parámetro RIDE (el DAW lo puede grabar como automatización); apagado,
    RIDE se mueve a mano o lo lee el DAW. Sin latencia. Ver SPEC.md y TrowelDsp.h.
*/
class DecimulTrowelProcessor : public juce::AudioProcessor,
                               private juce::Timer
{
public:
    DecimulTrowelProcessor();
    ~DecimulTrowelProcessor() override;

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

    // ---- Lecturas para la UI ----
    std::atomic<float> inputPeakDb { -100.0f }, outputPeakDb { -100.0f };
    std::atomic<float> currentRideDb { 0.0f }, vocalLevelDb { -140.0f }, effectiveTargetDb { -18.0f };
    std::atomic<bool> riderActive { false }, sidechainConnected { false };

    struct Frame
    {
        float levelDb = -140.0f;   // nivel de la voz que entra (filtro K)
        float gainDb = 0.0f;       // ganancia aplicada
        float targetDb = -18.0f;   // meta en ese momento (con sidechain cambia)
        bool active = false;       // voz por encima de FLOOR
    };
    int readFrames(Frame* dest, int maxFrames);

    /** Publica el RIDE calculado como parámetro (lo hace el timer; público para los tests). */
    void publishRide();
    /** Para los tests: corre ya lo que hace el timer (RIDE y latencia). */
    void syncNow() { timerCallback(); }

private:
    void timerCallback() override
    {
        publishRide();
        // la latencia se informa desde el hilo de mensajes (cambia con LOOKAHEAD)
        const int lat = apvts.getRawParameterValue(ParamIDs::lookahead)->load() > 0.5f ? (int) std::lround(trowel::Rider::lookaheadMs * 0.001 * getSampleRate()) : 0;
        if (lat != getLatencySamples())
            setLatencySamples(lat);
    }
    trowel::Params readParams() const;

    static constexpr int frameChunk = 128;

    trowel::Rider rider;
    juce::SmoothedValue<float> smOutput, smBypass;
    bool gestureOpen = false;

    juce::AbstractFifo frameFifo { 4096 };
    std::array<Frame, 4096> frameBuffer {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DecimulTrowelProcessor)
};
