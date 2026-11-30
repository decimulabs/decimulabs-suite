#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace
{
    juce::ParameterID pid(const juce::String& id) { return { id, 1 }; }
}

DecimulRivetProcessor::DecimulRivetProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout DecimulRivetProcessor::createParameterLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;

    auto flt = [&params](const String& id, const String& name, float lo, float hi, float def, const String& unit,
                          float step, float centre = 0.0f)
    {
        NormalisableRange<float> r(lo, hi, step);
        if (centre > 0.0f)
            r.setSkewForCentre(centre);
        params.push_back(std::make_unique<AudioParameterFloat>(pid(id), name, r, def, AudioParameterFloatAttributes().withLabel(unit)));
    };

    params.push_back(std::make_unique<AudioParameterChoice>(pid(ParamIDs::mode), "Mode", StringArray { "Plate", "Spring" }, 0));
    flt(ParamIDs::decay, "Decay", 0.0f, 100.0f, 45.0f, "%", 1.0f);
    flt(ParamIDs::predelay, "Predelay", 0.0f, 250.0f, 10.0f, "ms", 1.0f, 40.0f);
    flt(ParamIDs::size, "Size / Tension", 0.0f, 100.0f, 50.0f, "%", 1.0f);
    flt(ParamIDs::tone, "Tone", 0.0f, 100.0f, 60.0f, "%", 1.0f);
    flt(ParamIDs::character, "Mod / Drip", 0.0f, 100.0f, 40.0f, "%", 1.0f);
    flt(ParamIDs::lowCut, "Low Cut", 20.0f, 1000.0f, 100.0f, "Hz", 1.0f, 150.0f);
    flt(ParamIDs::width, "Width", 0.0f, 150.0f, 100.0f, "%", 1.0f);
    flt(ParamIDs::mix, "Mix", 0.0f, 100.0f, 30.0f, "%", 1.0f);
    flt(ParamIDs::outputTrim, "Output", -24.0f, 12.0f, 0.0f, "dB", 0.1f);
    params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::bypass), "Bypass", false));

    return { params.begin(), params.end() };
}

bool DecimulRivetProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono())
           && (layouts.getMainInputChannelSet() == out || layouts.getMainInputChannelSet() == juce::AudioChannelSet::mono());
}

rivet::Params DecimulRivetProcessor::readParams() const
{
    auto get = [this](const juce::String& id) { return apvts.getRawParameterValue(id)->load(); };
    rivet::Params p;
    p.mode = get(ParamIDs::mode) > 0.5f ? rivet::Mode::spring : rivet::Mode::plate;
    p.decay = get(ParamIDs::decay);
    p.predelayMs = get(ParamIDs::predelay);
    p.size = get(ParamIDs::size);
    p.tone = get(ParamIDs::tone);
    p.character = get(ParamIDs::character);
    p.lowCutHz = get(ParamIDs::lowCut);
    p.width = get(ParamIDs::width);
    p.mix = get(ParamIDs::mix);
    return p;
}

void DecimulRivetProcessor::prepareToPlay(double sampleRate, int)
{
    reverb.prepare(sampleRate);
    reverb.setParams(readParams());
    auto get = [this](const juce::String& id) { return apvts.getRawParameterValue(id)->load(); };
    smOutput.reset(sampleRate, 0.05);
    smOutput.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(get(ParamIDs::outputTrim)));
    smBypass.reset(sampleRate, 0.02);
    smBypass.setCurrentAndTargetValue(get(ParamIDs::bypass) > 0.5f ? 1.0f : 0.0f);
}

void DecimulRivetProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numOut = getTotalNumOutputChannels();
    const int numIn = getTotalNumInputChannels();
    if (n <= 0 || numOut < 1)
        return;

    // entrada mono en pista estéreo: copiar al canal derecho para que la reverb salga estéreo
    if (numIn == 1 && numOut > 1)
        buffer.copyFrom(1, 0, buffer, 0, 0, n);

    float* L = buffer.getWritePointer(0);
    float* R = numOut > 1 ? buffer.getWritePointer(1) : nullptr;

    auto get = [this](const juce::String& id) { return apvts.getRawParameterValue(id)->load(); };
    reverb.setParams(readParams());
    if (shakeRequested.exchange(false))
        reverb.shake();
    smOutput.setTargetValue(juce::Decibels::decibelsToGain(get(ParamIDs::outputTrim)));
    smBypass.setTargetValue(get(ParamIDs::bypass) > 0.5f ? 1.0f : 0.0f);

    float inPeak = 0.0f;
    for (int ch = 0; ch < std::min(numOut, 2); ++ch)
        inPeak = std::max(inPeak, buffer.getMagnitude(ch, 0, n));

    constexpr int chunk = 256;
    float dryL[chunk], dryR[chunk];
    for (int start = 0; start < n; start += chunk)
    {
        const int len = std::min(chunk, n - start);
        std::copy(L + start, L + start + len, dryL);
        if (R != nullptr)
            std::copy(R + start, R + start + len, dryR);
        reverb.process(L + start, R != nullptr ? R + start : nullptr, len);
        for (int i = 0; i < len; ++i)
        {
            const float out = smOutput.getNextValue();
            const float byp = smBypass.getNextValue();
            L[start + i] = L[start + i] * out * (1.0f - byp) + dryL[i] * byp;
            if (R != nullptr)
                R[start + i] = R[start + i] * out * (1.0f - byp) + dryR[i] * byp;
        }
    }

    float outPeak = 0.0f;
    for (int ch = 0; ch < std::min(numOut, 2); ++ch)
        outPeak = std::max(outPeak, buffer.getMagnitude(ch, 0, n));
    inputPeakDb.store(juce::Decibels::gainToDecibels(inPeak, -100.0f));
    outputPeakDb.store(juce::Decibels::gainToDecibels(outPeak, -100.0f));
    const float wp = reverb.takeWetPeak();
    float prev = wetPeak.load();
    while (wp > prev && !wetPeak.compare_exchange_weak(prev, wp)) {}
    rt60.store((float) reverb.approxRt60());
}

juce::AudioProcessorEditor* DecimulRivetProcessor::createEditor()
{
    return new DecimulRivetEditor(*this);
}

void DecimulRivetProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (!state.isValid())
        return;
    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void DecimulRivetProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DecimulRivetProcessor();
}
