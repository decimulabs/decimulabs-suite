#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

namespace
{
    // versionHint: JUCE 8 lo usa para poder distinguir parámetros al cargar el estado
    // de una versión vieja del plugin (por si algún día se cambia el rango/tipo de un
    // parámetro). Arrancamos todos en 1; el día que se modifique alguno "en el lugar"
    // en vez de agregar uno nuevo, ese parámetro sube su versionHint.
    juce::ParameterID pid(const juce::String& id) { return { id, 1 }; }
}

DecimulAcousticProcessor::DecimulAcousticProcessor()
    : AudioProcessor(BusesProperties()
                          // Igual que los dos componentes del CLA Unplugged original
                          // (mono-to-stereo y stereo-to-stereo): declaramos stereo por
                          // default, pero isBusesLayoutSupported() también acepta mono
                          // in -> stereo out, típico para un mic/DI de guitarra o voz.
                          .withInput("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
}

DecimulAcousticProcessor::~DecimulAcousticProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout DecimulAcousticProcessor::createParameterLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;

    auto dbRange = [](float lo, float hi) { return NormalisableRange<float>(lo, hi, 0.1f); };
    auto pctRange = NormalisableRange<float>(0.0f, 100.0f, 0.1f);
    auto dbAttr = AudioParameterFloatAttributes().withLabel("dB");
    auto pctAttr = AudioParameterFloatAttributes().withLabel("%");
    auto msAttr = AudioParameterFloatAttributes().withLabel("ms");

    // --- Input ---
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::inputTrim), "Input", dbRange(-24.0f, 24.0f), 0.0f, dbAttr));

    // --- Tone: Low ---
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::lowGain), "Low", dbRange(-12.0f, 12.0f), 0.0f, dbAttr));
    params.push_back(std::make_unique<AudioParameterChoice>(
        pid(ParamIDs::lowMode), "Low Character", StringArray { "Warm", "Deep", "Air-Cut" }, 0));
    params.push_back(std::make_unique<AudioParameterBool>(
        pid(ParamIDs::lowEnabled), "Low Enabled", true));

    // --- Tone: High ---
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::highGain), "High", dbRange(-12.0f, 12.0f), 0.0f, dbAttr));
    params.push_back(std::make_unique<AudioParameterChoice>(
        pid(ParamIDs::highMode), "High Character", StringArray { "Silk", "Sheen", "Crisp" }, 0));
    params.push_back(std::make_unique<AudioParameterBool>(
        pid(ParamIDs::highEnabled), "High Enabled", true));

    // --- Mid (v1.0): campana ajustable de 150 Hz a 8 kHz ---
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::midGain), "Mid", dbRange(-12.0f, 12.0f), 0.0f, dbAttr));
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::midFreq), "Mid Freq", NormalisableRange<float>(150.0f, 8000.0f, 1.0f, 0.3f), 1000.0f,
        AudioParameterFloatAttributes().withLabel("Hz")));
    params.push_back(std::make_unique<AudioParameterBool>(
        pid(ParamIDs::midEnabled), "Mid Enabled", true));

    // --- De-ess (v1.0) ---
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::deEss), "De-Ess", pctRange, 0.0f, pctAttr));
    params.push_back(std::make_unique<AudioParameterBool>(
        pid(ParamIDs::deEssEnabled), "De-Ess Enabled", true));

    // --- Dynamics ---
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::compAmount), "Dynamics", pctRange, 0.0f, pctAttr));
    params.push_back(std::make_unique<AudioParameterChoice>(
        pid(ParamIDs::compMode), "Dynamics Character", StringArray { "Glue", "Snap", "Squash" }, 0));
    params.push_back(std::make_unique<AudioParameterBool>(
        pid(ParamIDs::compEnabled), "Dynamics Enabled", true));

    // --- Space A (reverb 1) ---
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::spaceAMix), "Space A", pctRange, 0.0f, pctAttr));
    params.push_back(std::make_unique<AudioParameterChoice>(
        pid(ParamIDs::spaceAType), "Space A Type", StringArray { "Room", "Hall", "Cathedral" }, 0));
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::spaceAPreDelay), "Space A Pre-Delay", dbRange(0.0f, 500.0f), 0.0f, msAttr));
    params.push_back(std::make_unique<AudioParameterBool>(
        pid(ParamIDs::spaceAEnabled), "Space A Enabled", true));

    // --- Space B (reverb 2) ---
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::spaceBMix), "Space B", pctRange, 0.0f, pctAttr));
    params.push_back(std::make_unique<AudioParameterChoice>(
        pid(ParamIDs::spaceBType), "Space B Type", StringArray { "Close", "Wide", "Vast" }, 0));
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::spaceBPreDelay), "Space B Pre-Delay", dbRange(0.0f, 500.0f), 0.0f, msAttr));
    params.push_back(std::make_unique<AudioParameterBool>(
        pid(ParamIDs::spaceBEnabled), "Space B Enabled", true));

    // --- Echo ---
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::echoMix), "Echo", pctRange, 0.0f, pctAttr));
    params.push_back(std::make_unique<AudioParameterChoice>(
        pid(ParamIDs::echoDivision), "Echo Division", StringArray { "Slap", "8th", "Quarter" }, 0));
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::echoFeedback), "Echo Feedback", pctRange, 35.0f, pctAttr));
    params.push_back(std::make_unique<AudioParameterBool>(
        pid(ParamIDs::echoEnabled), "Echo Enabled", true));

    // --- Blend / Output ---
    // Blend solo mezcla dry (post-core) contra los retornos de Space A/B/Echo — Low/
    // High/Dynamics son "core" y quedan siempre 100% activos (ver nota v0.2 en el .h).
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::blend), "Blend", pctRange, 100.0f, pctAttr));
    // Piso bajado de -24 a -60dB (mismo ajuste que Guitars v0.2).
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::outputTrim), "Output", dbRange(-60.0f, 24.0f), 0.0f, dbAttr));

    // Limiter de salida: techo en dB (0 = nunca pasa de 0 dBFS). Una sola perilla.
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::limThreshold), "Limiter", dbRange(-24.0f, 0.0f), 0.0f, dbAttr));

    params.push_back(std::make_unique<AudioParameterBool>(
        pid(ParamIDs::bypass), "Bypass", false));

    return { params.begin(), params.end() };
}

void DecimulAcousticProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = (juce::uint32) samplesPerBlock;
    spec.numChannels = (juce::uint32) juce::jmax(1, getTotalNumOutputChannels());

    inputGain.prepare(spec);
    outputGain.prepare(spec);
    inputGain.setRampDurationSeconds(0.02);
    outputGain.setRampDurationSeconds(0.02);
    // juce::dsp::Gain arranca en 0: sin esto el audio entraba con un fade-in de 20 ms.
    inputGain.setGainLinear(1.0f);
    outputGain.setGainLinear(1.0f);
    inputGain.reset();
    outputGain.reset();

    lowBand.prepare(sampleRate, decimu::fx::EqBand::Type::lowShelf);
    highBand.prepare(sampleRate, decimu::fx::EqBand::Type::highShelf);
    midBand.prepare(sampleRate, decimu::fx::EqBand::Type::peak, 1.0f);
    deEsser.prepare(sampleRate);

    compressor.prepare(sampleRate);

    reverbA.prepare(sampleRate, 0);
    reverbB.prepare(sampleRate, 1);
    preDelayA.prepare(sampleRate, 0.6);
    preDelayB.prepare(sampleRate, 0.6);

    echo.prepare(sampleRate);

    limiter.prepare(sampleRate);
    setLatencySamples(limiter.latencySamples());

    blendSmoothed.reset(sampleRate, 0.02);
    blendSmoothed.setCurrentAndTargetValue(apvts.getRawParameterValue(ParamIDs::blend)->load() / 100.0f);

    dryBuffer.setSize((int) spec.numChannels, samplesPerBlock);
    scratchBuffer.setSize((int) spec.numChannels, samplesPerBlock);
    reverbScratch.setSize((int) spec.numChannels, samplesPerBlock);
}

void DecimulAcousticProcessor::releaseResources()
{
}

bool DecimulAcousticProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();
    const auto mainIn = layouts.getMainInputChannelSet();

    if (mainOut != juce::AudioChannelSet::stereo())
        return false;

    // Acepta mono (mic/DI directo, como el componente "Mono-to-Stereo" del original)
    // o stereo de entrada.
    return mainIn == juce::AudioChannelSet::stereo() || mainIn == juce::AudioChannelSet::mono();
}

double DecimulAcousticProcessor::getCurrentBpm() const
{
    if (hostSyncEnabled.load())
    {
        if (auto* ph = getPlayHead())
        {
            if (auto position = ph->getPosition(); position.hasValue())
            {
                if (auto bpm = position->getBpm(); bpm.hasValue() && *bpm > 1.0)
                    return *bpm;
            }
        }
    }
    return (double) manualBpm.load();
}

float DecimulAcousticProcessor::computeEchoDelayMs(int divisionIndex, double bpm) const
{
    switch (divisionIndex)
    {
        case 0: return 120.0f;                              // Slap: fijo, no tempo-synced (slapback clásico)
        case 1: return (float) (60000.0 / bpm / 2.0);        // 8th
        case 2: return (float) (60000.0 / bpm);              // Quarter
        default: return 120.0f;
    }
}

void DecimulAcousticProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    const bool bypassed = apvts.getRawParameterValue(ParamIDs::bypass)->load() > 0.5f;

    // Widen mono->stereo (componente "Mono-to-Stereo"): si el host nos dio 1 canal de
    // entrada pero el bus de salida es stereo, duplicamos antes de procesar para que
    // todo lo que venga después (reverbs, blend) trabaje siempre en stereo real.
    if (getMainBusNumInputChannels() == 1 && numChannels > 1)
        buffer.copyFrom(1, 0, buffer, 0, 0, numSamples);

    if (bypassed)
    {
        inputPeakDb.store(juce::Decibels::gainToDecibels(buffer.getMagnitude(0, numSamples)));
        outputPeakDb.store(inputPeakDb.load());
        // en bypass el audio igual se retrasa lo que informa el plugin (alineado con las otras pistas)
        limiter.setPassThrough(true);
        limiter.process(buffer.getWritePointer(0), numChannels > 1 ? buffer.getWritePointer(1) : nullptr, numSamples);
        return;
    }
    limiter.setPassThrough(false);

    // Buffers de trabajo pueden necesitar resize si el host cambia el tamaño de bloque
    // en caliente (poco común, pero pasa en algunos hosts al hacer bounce/freeze).
    if (dryBuffer.getNumSamples() < numSamples || dryBuffer.getNumChannels() != numChannels)
    {
        dryBuffer.setSize(numChannels, numSamples, false, false, true);
        scratchBuffer.setSize(numChannels, numSamples, false, false, true);
        reverbScratch.setSize(numChannels, numSamples, false, false, true);
    }

    // --- Input Trim ---
    {
        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> context(block);
        inputGain.setGainDecibels(apvts.getRawParameterValue(ParamIDs::inputTrim)->load());
        inputGain.process(context);
    }

    inputPeakDb.store(juce::Decibels::gainToDecibels(buffer.getMagnitude(0, numSamples)));

    // --- Tone: Low + High shelving, 3 "carácter" por banda (frecuencia y ganancia suavizadas) ---
    float* chL = buffer.getWritePointer(0);
    float* chR = numChannels > 1 ? buffer.getWritePointer(1) : nullptr;

    if (apvts.getRawParameterValue(ParamIDs::lowEnabled)->load() > 0.5f)
    {
        const float lowGainDb = apvts.getRawParameterValue(ParamIDs::lowGain)->load();
        const int lowMode = (int) apvts.getRawParameterValue(ParamIDs::lowMode)->load();
        const float lowFreq = lowMode == 0 ? 200.0f : (lowMode == 1 ? 80.0f : 400.0f); // Warm/Deep/Air-Cut
        lowBand.set(lowFreq, lowGainDb);
        lowBand.process(chL, chR, numSamples);
    }
    if (apvts.getRawParameterValue(ParamIDs::highEnabled)->load() > 0.5f)
    {
        const float highGainDb = apvts.getRawParameterValue(ParamIDs::highGain)->load();
        const int highMode = (int) apvts.getRawParameterValue(ParamIDs::highMode)->load();
        const float highFreq = highMode == 0 ? 8000.0f : (highMode == 1 ? 5000.0f : 10000.0f); // Silk/Sheen/Crisp
        highBand.set(highFreq, highGainDb);
        highBand.process(chL, chR, numSamples);
    }
    if (apvts.getRawParameterValue(ParamIDs::midEnabled)->load() > 0.5f)
    {
        midBand.set(apvts.getRawParameterValue(ParamIDs::midFreq)->load(), apvts.getRawParameterValue(ParamIDs::midGain)->load());
        midBand.process(chL, chR, numSamples);
    }

    // --- De-ess (v1.0): antes del compresor, así la "s" no lo dispara ---
    if (apvts.getRawParameterValue(ParamIDs::deEssEnabled)->load() > 0.5f)
    {
        deEsser.setAmount(apvts.getRawParameterValue(ParamIDs::deEss)->load() / 100.0f);
        deEsser.process(chL, chR, numSamples);
        deEssReductionDb.store(deEsser.getGainReductionDb());
    }
    else
        deEssReductionDb.store(0.0f);

    // --- Dynamics: compresor ligado (mismo recorte en L y R) mapeado desde compAmount + compMode ---
    if (apvts.getRawParameterValue(ParamIDs::compEnabled)->load() > 0.5f)
    {
        const float amount = apvts.getRawParameterValue(ParamIDs::compAmount)->load();
        const int mode = (int) apvts.getRawParameterValue(ParamIDs::compMode)->load();

        // v1.0: Glue / Snap / Squash con el umbral RELATIVO al nivel promedio del material
        // (AMOUNT 0 no comprime, 50 % deja el umbral 3.5 dB debajo del promedio, 100 % 10 dB) y
        // makeup automático. Funciona igual con una voz grabada baja o alta.
        static const decimu::fx::AutoCompressor::Mode modes[3] = {
            { 2.0f, 20.0f, 120.0f, 8.0f, 15.0f },   // Glue: suave, empareja
            { 4.0f, 5.0f, 80.0f, 3.0f, 5.0f },      // Snap: rápido, presencia
            { 8.0f, 1.0f, 200.0f, 4.0f, 2.0f } };   // Squash: muy aplastado
        compressor.setMode(modes[juce::jlimit(0, 2, mode)]);
        compressor.setAmount(amount / 100.0f);
        compressor.process(chL, chR, numSamples);
        gainReductionDb.store(compressor.getGainReductionDb());
    }
    else
    {
        gainReductionDb.store(0.0f);
    }

    // A partir de acá, `buffer` es el "core" (Low/High/Dynamics aplicados — SIEMPRE
    // 100% activo, Blend no lo toca). Dry tap para Blend: recién ahora, después del
    // core (antes se tomaba antes del core, y eso diluía el EQ/compresor con
    // Blend < 100%; decisión revisada tras el testing real de Guitars v0.2, ver nota
    // en el .h). scratchBuffer queda para mandar el core en paralelo a Space A/B/Echo.
    for (int ch = 0; ch < numChannels; ++ch)
    {
        dryBuffer.copyFrom(ch, 0, buffer, ch, 0, numSamples);
        scratchBuffer.copyFrom(ch, 0, buffer, ch, 0, numSamples);
    }

    // --- Space A / Space B: dos reverbs FDN (variantes distintas), siempre corriendo: al
    // apagarlos o bajar el mix la cola se drena sola (no vuelve audio viejo) ---
    struct SpacePreset { float size, rt60, hf, er, mod; };
    auto runSpace = [&](decimu::fx::FdnReverb& reverb, decimu::fx::SmoothDelay& preDelay,
                        bool enabled, float mix, const SpacePreset& p, float preDelayMs)
    {
        reverb.setPreset(p.size, p.rt60, p.hf, p.er, p.mod, 1.0f);
        // v1.0: curva cuadrática (antes lineal: la reverb "entraba de golpe")
        reverb.setActive(enabled && mix > 0.0001f, decimu::fx::wetTaper(mix));
        preDelay.setMs(preDelayMs);
        for (int ch = 0; ch < numChannels; ++ch)
            reverbScratch.copyFrom(ch, 0, scratchBuffer, ch, 0, numSamples);
        float* sl = reverbScratch.getWritePointer(0);
        float* sr = numChannels > 1 ? reverbScratch.getWritePointer(1) : nullptr;
        preDelay.process(sl, sr, numSamples);
        reverb.process(sl, sr, sl, sr != nullptr ? sr : sl, numSamples);
        for (int ch = 0; ch < numChannels; ++ch)
            buffer.addFrom(ch, 0, reverbScratch, ch, 0, numSamples);
    };

    if (numChannels > 1)
    {
        {
            static const SpacePreset kA[3] = { { 0.55f, 0.55f, 0.55f, 0.9f, 0.3f },    // Room
                                               { 1.0f, 1.7f, 0.45f, 0.45f, 0.6f },     // Hall
                                               { 1.7f, 4.8f, 0.35f, 0.15f, 0.9f } };   // Cathedral
            const int type = juce::jlimit(0, 2, (int) apvts.getRawParameterValue(ParamIDs::spaceAType)->load());
            runSpace(reverbA, preDelayA,
                     apvts.getRawParameterValue(ParamIDs::spaceAEnabled)->load() > 0.5f,
                     apvts.getRawParameterValue(ParamIDs::spaceAMix)->load() / 100.0f, kA[type],
                     apvts.getRawParameterValue(ParamIDs::spaceAPreDelay)->load());
        }
        {
            static const SpacePreset kB[3] = { { 0.4f, 0.35f, 0.6f, 1.0f, 0.2f },     // Close
                                               { 1.3f, 2.4f, 0.5f, 0.3f, 0.7f },      // Wide
                                               { 2.1f, 6.5f, 0.3f, 0.05f, 1.0f } };   // Vast
            const int type = juce::jlimit(0, 2, (int) apvts.getRawParameterValue(ParamIDs::spaceBType)->load());
            runSpace(reverbB, preDelayB,
                     apvts.getRawParameterValue(ParamIDs::spaceBEnabled)->load() > 0.5f,
                     apvts.getRawParameterValue(ParamIDs::spaceBMix)->load() / 100.0f, kB[type],
                     apvts.getRawParameterValue(ParamIDs::spaceBPreDelay)->load());
        }

        // --- Echo: delay con feedback filtrado, tempo-synced (el cambio de tempo se desliza) ---
        {
            const bool enabled = apvts.getRawParameterValue(ParamIDs::echoEnabled)->load() > 0.5f;
            const float mix = apvts.getRawParameterValue(ParamIDs::echoMix)->load() / 100.0f;
            const int division = (int) apvts.getRawParameterValue(ParamIDs::echoDivision)->load();
            const float feedback = apvts.getRawParameterValue(ParamIDs::echoFeedback)->load() / 100.0f;
            echo.set(computeEchoDelayMs(division, getCurrentBpm()), feedback, decimu::fx::wetTaper(mix), enabled && mix > 0.0001f);
            echo.process(scratchBuffer.getReadPointer(0), scratchBuffer.getReadPointer(1),
                         buffer.getWritePointer(0), buffer.getWritePointer(1), numSamples);
        }
    }

    // --- Blend (dry/wet), suavizado ---
    {
        blendSmoothed.setTargetValue(apvts.getRawParameterValue(ParamIDs::blend)->load() / 100.0f);
        for (int i = 0; i < numSamples; ++i)
        {
            const float wetAmount = blendSmoothed.getNextValue();
            for (int ch = 0; ch < numChannels; ++ch)
            {
                float* wet = buffer.getWritePointer(ch);
                wet[i] = dryBuffer.getReadPointer(ch)[i] * (1.0f - wetAmount) + wet[i] * wetAmount;
            }
        }
    }

    // --- Output Trim ---
    {
        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> context(block);
        outputGain.setGainDecibels(apvts.getRawParameterValue(ParamIDs::outputTrim)->load());
        outputGain.process(context);
    }

    // --- Limiter de salida (última etapa) ---
    limiter.setThresholdDb(apvts.getRawParameterValue(ParamIDs::limThreshold)->load());
    limiter.process(buffer.getWritePointer(0), numChannels > 1 ? buffer.getWritePointer(1) : nullptr, numSamples);

    outputPeakDb.store(juce::Decibels::gainToDecibels(buffer.getMagnitude(0, numSamples)));

    // --- Correlación estéreo (meter de solo lectura) ---
    if (numChannels >= 2)
    {
        auto* left = buffer.getReadPointer(0);
        auto* right = buffer.getReadPointer(1);
        double sumLR = 0.0, sumLL = 0.0, sumRR = 0.0;
        for (int i = 0; i < numSamples; ++i)
        {
            sumLR += (double) left[i] * (double) right[i];
            sumLL += (double) left[i] * (double) left[i];
            sumRR += (double) right[i] * (double) right[i];
        }
        const double denom = std::sqrt(sumLL * sumRR);
        stereoCorrelation.store(denom > 1.0e-9 ? (float) (sumLR / denom) : 1.0f);
    }
}

juce::AudioProcessorEditor* DecimulAcousticProcessor::createEditor()
{
    return new DecimulAcousticEditor(*this);
}

void DecimulAcousticProcessor::tapTempo()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const double delta = now - lastTapTimeMs;

    // Descarta el primer tap de una secuencia nueva, o si pasó demasiado tiempo desde
    // el último (>2s: asumimos que el usuario está empezando una secuencia nueva, no
    // continuando la anterior). Rango válido: 30-300 BPM (200ms-2000ms de intervalo).
    if (delta >= 200.0 && delta <= 2000.0)
        manualBpm.store((float) (60000.0 / delta));

    lastTapTimeMs = now;
}

void DecimulAcousticProcessor::setManualBpm(float bpm)
{
    manualBpm.store(juce::jlimit(20.0f, 300.0f, bpm));
}

void DecimulAcousticProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    if (auto state = apvts.copyState(); state.isValid())
    {
        if (auto xml = state.createXml())
        {
            xml->setAttribute("manualBpm", (double) manualBpm.load());
            xml->setAttribute("hostSyncEnabled", hostSyncEnabled.load());
            copyXmlToBinary(*xml, destData);
        }
    }
}

void DecimulAcousticProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
    {
        manualBpm.store((float) xml->getDoubleAttribute("manualBpm", 120.0));
        hostSyncEnabled.store(xml->getBoolAttribute("hostSyncEnabled", true));
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
    }
}

// This creates new instances of the plugin
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DecimulAcousticProcessor();
}
