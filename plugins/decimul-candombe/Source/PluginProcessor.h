#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include "CandombeEngine.h"
#include "Sequencer.h"
#include "SampleLibrary.h"

namespace ParamIDs
{
    static const juce::String power      = "power";        // apagado = silencio
    static const juce::String bpm        = "bpm";          // tempo cuando no hay host (o el host está parado)
    static const juce::String play       = "play";         // reloj propio (sin host, o con el host parado)
    static const juce::String master     = "master";       // OUTPUT, dB
    static const juce::String loop       = "loop";         // 0 = sin loop, 1..17 del pack, 18 = loop propio
    static const juce::String loopOn     = "loopOn";
    static const juce::String loopLevel  = "loopLevel";    // dB
    static const juce::String startBar   = "startBar";     // 0..7: compás de la grilla donde arranca el loop
    static const juce::String seqOn      = "seqOn";
    static const juce::String humanize   = "humanize";     // 0..100 %

    /** Parámetros de cada tambor: "chicoLevel", "pianoPan", "repiqueTune"... */
    inline juce::String drum(int row, const char* what)
    {
        static const char* names[3] = { "chico", "piano", "repique" };
        return juce::String(names[juce::jlimit(0, 2, row)]) + what;
    }
}

class DecimulCandombeProcessor;

/** Hilo de fondo: decodifica y estira el loop pedido al tempo del host. */
class CandombeLoopRenderer : private juce::Thread
{
public:
    explicit CandombeLoopRenderer(DecimulCandombeProcessor&);
    ~CandombeLoopRenderer() override;

private:
    void run() override;
    DecimulCandombeProcessor& owner;
};

/**
    La máquina de hacer candombe (Mundo Marini + DecimuLabs). Instrumento: tambores de
    candombe grabados (chico, piano y repique) con capas de velocidad, un secuenciador por
    pasos (chico y piano en semicorcheas, repique en fusas), loops del pack de tres pistas
    clavados al compás del DAW, y la posibilidad de arrastrar audio propio (un loop o el
    sonido de cada tambor).
*/
class DecimulCandombeProcessor : public juce::AudioProcessor
{
public:
    static constexpr int ownLoopIndex = 28;       // ver LoopSlots.h (1..10 lista, 11..27 loops del pack enteros)

    DecimulCandombeProcessor();
    ~DecimulCandombeProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState apvts;

    // ---- Pack (message thread) ----
    std::shared_ptr<CandombePack> getPack() const;
    bool loadPackFolder(const juce::File& folder);
    juce::String getUserPackFolder() const { return userPackFolder; }

    // ---- Sonido de cada tambor (message thread) ----
    /** Golpe que usa el tambor por defecto (índice en su lista, ver Articulations.h). */
    int getDefaultSound(int row) const { return defaultSound[(size_t) row].load(); }
    void setDefaultSound(int row, int soundIndex) { defaultSound[(size_t) row].store(soundIndex); }
    /** Reemplaza todos los golpes de un tambor por un archivo de audio propio. */
    bool loadDrumSample(int row, const juce::File& file);
    void clearDrumSample(int row);
    juce::String getDrumSampleName(int row) const;

    // ---- Loop propio (message thread) ----
    bool loadOwnLoop(const juce::File& file);
    void setOwnLoopBars(int bars);
    int getOwnLoopBars() const { return ownBars.load(); }
    double getOwnLoopBpm() const;
    juce::String getOwnLoopName() const;
    bool hasOwnLoop() const;

    /** Toca un golpe desde la UI. `row` = tambor; usa su sonido por defecto. */
    void auditionDrum(int row, float velocity = 0.8f);

    candombe::Sequencer& sequencer() { return seq; }

    /** Message thread: avisa al DAW que cambió algo que no es un parámetro (el patrón, el sonido
        de un tambor...). Así el DAW lo guarda y crea su punto de "deshacer": sin esto, un Ctrl+Z
        en el DAW devolvía el plugin a un estado viejo y el patrón desaparecía de golpe. */
    void stateEdited() { updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true)); }

    // ---- Lecturas para la UI ----
    enum LoopState { loopNone = 0, loopRendering = 1, loopReady = 2, loopMissing = 3 };
    std::atomic<int> loopState { loopNone };
    std::atomic<int> uiSourceBpm { 0 };
    std::atomic<float> uiBpm { 120.0f };
    std::atomic<bool> running { false };        // suena (host en play o PLAY propio)
    std::atomic<bool> hasHost { false };
    std::atomic<double> uiPpq { 0.0 };
    std::atomic<float> outputPeakDb { -100.0f };
    std::array<std::atomic<float>, 3> drumActivity {};   // brillo de cada tambor al sonar (0..1)
    float loopPhase() const { return loops.phaseForUi(); }
    int activeLoopIndex() const { return loops.currentLoopIndex(); }

    struct LoopOverview { std::vector<float> peaks; int cycleBars = 0; int version = 0; };
    LoopOverview getLoopOverview() const;

    /** Message thread: escribe en un WAV temporal lo que sale del plugin (loop + secuencia, con la
        mezcla y el OUTPUT), una vuelta del loop o un compás, para arrastrarlo al DAW. */
    /** sequenceOnly: sólo la secuencia (un compás), sin el loop; para el botón del secuenciador. */
    juce::File renderCurrentLoopToFile(bool sequenceOnly = false);
    /** Volumen según la velocity (0..1): curva marcada, 45 suena unos 20 dB abajo de 127. */
    static float velocityGain(float v) { return std::pow(juce::jlimit(0.0f, 1.0f, v), 2.2f); }
    juce::String currentLoopName() const;

    // ---- Lo usa el hilo de render ----
    candombe::LoopEngine& loopEngine() { return loops; }
    std::atomic<int> wantedLoop { 0 };
    std::atomic<int> wantedBpmTimes10 { 1200 };
    std::atomic<double> hostSampleRate { 48000.0 };

private:
    friend class CandombeLoopRenderer;

    struct Channel { float gainL = 1, gainR = 1, rate = 1, decay = 0; };
    void computeChannels(std::array<Channel, 3>& out) const;
    void playHit(int row, int hitIndex, float velocity, int delaySamples, const Channel& ch);
    int resolveSound(int row, int step, uint16_t cell, float& velocityScale) const;
    int resolveSoundIn(const CandombePack* pack, int row, int step, uint16_t cell, float& velocityScale) const;

    candombe::OneShotEngine hits;
    candombe::LoopEngine loops;
    candombe::Sequencer seq;
    juce::AudioBuffer<float> loopScratch, hitScratch;
    juce::SmoothedValue<float> masterGain { 1.0f };
    juce::Random random;

    // Pack: el dueño vive en el message thread; el audio thread usa el puntero crudo y los packs
    // viejos no se liberan hasta cerrar el plugin (cambiar de pack es raro y los golpes pesan poco).
    mutable std::mutex packLock;
    std::shared_ptr<CandombePack> packOwner;
    std::vector<std::shared_ptr<CandombePack>> retiredPacks;
    std::atomic<CandombePack*> activePack { nullptr };
    CandombePack* audioPack = nullptr;
    juce::String userPackFolder;

    std::array<std::atomic<int>, 3> defaultSound {};

    // Samples propios por tambor (mismo esquema: los viejos quedan vivos hasta cerrar)
    std::array<std::shared_ptr<candombe::Clip>, 3> drumSample;
    std::array<std::atomic<const candombe::Clip*>, 3> drumSampleRaw {};
    std::array<juce::String, 3> drumSamplePath;
    std::vector<std::shared_ptr<candombe::Clip>> retiredClips;

    // Loop propio
    mutable std::mutex ownLock;
    std::shared_ptr<candombe::Clip> ownClip;
    juce::String ownPath;
    std::atomic<int> ownBars { 4 };
    std::atomic<int> ownVersion { 0 };

    // Vista del loop para la UI y copia del último loop estirado (la escribe el hilo de render)
    mutable std::mutex overviewLock;
    LoopOverview overview;
    std::shared_ptr<const candombe::StretchedLoop> lastLoop;

    // UI -> audio: golpes de prueba (tambor, velocidad)
    juce::AbstractFifo auditionFifo { 32 };
    std::array<std::pair<int, float>, 32> auditionSlots {};

    double internalPpq = 0.0;
    bool wasPlayParam = false;
    std::unique_ptr<CandombeLoopRenderer> renderer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DecimulCandombeProcessor)
};
