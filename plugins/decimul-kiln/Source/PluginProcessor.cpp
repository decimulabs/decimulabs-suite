#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace
{
    juce::ParameterID pid(const juce::String& id) { return { id, 1 }; }
}

DecimulKilnProcessor::DecimulKilnProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    setLatencySamples(kiln::Saturator::latencySamples);
    fifoIn.assign((size_t) fifoSize, 0.0f);
    fifoOut.assign((size_t) fifoSize, 0.0f);
}

juce::AudioProcessorValueTreeState::ParameterLayout DecimulKilnProcessor::createParameterLayout()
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

    const char* names[] = { "Low", "Mid", "High" };
    const float defDrive[] = { 6.0f, 4.0f, 3.0f };
    const int defType[] = { 1, 0, 0 };
    for (int b = 0; b < kiln::numBands; ++b)
    {
        const String n(names[b]);
        flt(ParamIDs::drive(b), n + " Drive", 0.0f, 24.0f, defDrive[b], "dB", 0.1f);
        params.push_back(std::make_unique<AudioParameterChoice>(pid(ParamIDs::type(b)), n + " Type", StringArray { "Tape", "Tube", "Clip" }, defType[b]));
        flt(ParamIDs::level(b), n + " Level", -12.0f, 12.0f, 0.0f, "dB", 0.1f);
        flt(ParamIDs::bandMix(b), n + " Mix", 0.0f, 100.0f, 100.0f, "%", 1.0f);
        params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::on(b)), n + " On", true));
        params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::solo(b)), n + " Solo", false));
    }
    flt(ParamIDs::lowXover, "Low/Mid Crossover", 40.0f, 1000.0f, 200.0f, "Hz", 1.0f, 200.0f);
    flt(ParamIDs::highXover, "Mid/High Crossover", 800.0f, 12000.0f, 3000.0f, "Hz", 1.0f, 3000.0f);
    params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::autoGain), "Auto Gain", true));
    flt(ParamIDs::mix, "Mix", 0.0f, 100.0f, 100.0f, "%", 1.0f);
    flt(ParamIDs::outputTrim, "Output", -24.0f, 12.0f, 0.0f, "dB", 0.1f);
    params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::bypass), "Bypass", false));

    return { params.begin(), params.end() };
}

bool DecimulKilnProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono())
           && layouts.getMainInputChannelSet() == out;
}

kiln::Params DecimulKilnProcessor::readParams() const
{
    auto get = [this](const juce::String& id) { return apvts.getRawParameterValue(id)->load(); };
    kiln::Params p;
    for (int b = 0; b < kiln::numBands; ++b)
    {
        auto& bp = p.band[(size_t) b];
        bp.driveDb = get(ParamIDs::drive(b));
        bp.type = (kiln::Type) std::clamp((int) std::lround(get(ParamIDs::type(b))), 0, 2);
        bp.levelDb = get(ParamIDs::level(b));
        bp.mix = get(ParamIDs::bandMix(b));
        bp.on = get(ParamIDs::on(b)) > 0.5f;
        bp.solo = get(ParamIDs::solo(b)) > 0.5f;
    }
    p.lowXoverHz = get(ParamIDs::lowXover);
    p.highXoverHz = get(ParamIDs::highXover);
    p.autoGain = get(ParamIDs::autoGain) > 0.5f;
    p.mix = get(ParamIDs::mix);
    return p;
}

void DecimulKilnProcessor::prepareToPlay(double sampleRate, int)
{
    sat.prepare(sampleRate);
    sat.setParams(readParams());
    auto get = [this](const juce::String& id) { return apvts.getRawParameterValue(id)->load(); };
    smOutput.reset(sampleRate, 0.05);
    smOutput.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(get(ParamIDs::outputTrim)));
    smBypass.reset(sampleRate, 0.02);
    smBypass.setCurrentAndTargetValue(get(ParamIDs::bypass) > 0.5f ? 1.0f : 0.0f);
    dryDelayL.assign((size_t) kiln::Saturator::latencySamples, 0.0f);
    dryDelayR.assign((size_t) kiln::Saturator::latencySamples, 0.0f);
    dryPos = 0;
    fifo.reset();
}

void DecimulKilnProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numCh = std::min(buffer.getNumChannels(), getTotalNumInputChannels());
    if (n <= 0 || numCh < 1)
        return;

    float* L = buffer.getWritePointer(0);
    float* R = numCh > 1 ? buffer.getWritePointer(1) : nullptr;

    auto get = [this](const juce::String& id) { return apvts.getRawParameterValue(id)->load(); };
    sat.setParams(readParams());
    smOutput.setTargetValue(juce::Decibels::decibelsToGain(get(ParamIDs::outputTrim)));
    smBypass.setTargetValue(get(ParamIDs::bypass) > 0.5f ? 1.0f : 0.0f);

    float inPeak = 0.0f;
    for (int ch = 0; ch < numCh; ++ch)
        inPeak = std::max(inPeak, buffer.getMagnitude(ch, 0, n));

    constexpr int chunk = 256;
    float dryL[chunk], dryR[chunk], inMono[chunk];
    for (int start = 0; start < n; start += chunk)
    {
        const int len = std::min(chunk, n - start);
        for (int i = 0; i < len; ++i)
        {
            // seca retrasada lo mismo que el procesamiento (bypass sin saltos de tiempo)
            const float l = L[start + i], r = R != nullptr ? R[start + i] : l;
            inMono[i] = 0.5f * (l + r);
            dryL[i] = dryDelayL[(size_t) dryPos];
            dryR[i] = dryDelayR[(size_t) dryPos];
            dryDelayL[(size_t) dryPos] = l;
            dryDelayR[(size_t) dryPos] = r;
            dryPos = (dryPos + 1) % (int) dryDelayL.size();
        }
        sat.process(L + start, R != nullptr ? R + start : nullptr, len);
        for (int i = 0; i < len; ++i)
        {
            const float out = smOutput.getNextValue();
            const float byp = smBypass.getNextValue();
            L[start + i] = L[start + i] * out * (1.0f - byp) + dryL[i] * byp;
            if (R != nullptr)
                R[start + i] = R[start + i] * out * (1.0f - byp) + dryR[i] * byp;
        }

        // espectro: entrada (sin retrasar) y salida
        int s1 = 0, z1 = 0, s2 = 0, z2 = 0;
        fifo.prepareToWrite(len, s1, z1, s2, z2);
        for (int i = 0; i < z1; ++i)
        {
            fifoIn[(size_t) (s1 + i)] = inMono[i];
            fifoOut[(size_t) (s1 + i)] = R != nullptr ? 0.5f * (L[start + i] + R[start + i]) : L[start + i];
        }
        for (int i = 0; i < z2; ++i)
        {
            fifoIn[(size_t) (s2 + i)] = inMono[z1 + i];
            fifoOut[(size_t) (s2 + i)] = R != nullptr ? 0.5f * (L[start + z1 + i] + R[start + z1 + i]) : L[start + z1 + i];
        }
        fifo.finishedWrite(z1 + z2);
    }

    float outPeak = 0.0f;
    for (int ch = 0; ch < numCh; ++ch)
        outPeak = std::max(outPeak, buffer.getMagnitude(ch, 0, n));
    inputPeakDb.store(juce::Decibels::gainToDecibels(inPeak, -100.0f));
    outputPeakDb.store(juce::Decibels::gainToDecibels(outPeak, -100.0f));
    for (int b = 0; b < kiln::numBands; ++b)
    {
        const float a = sat.takeBandActivity(b);
        float prev = bandActivity[(size_t) b].load();
        while (a > prev && !bandActivity[(size_t) b].compare_exchange_weak(prev, a)) {}
    }
}

int DecimulKilnProcessor::readAudio(float* in, float* out, int maxFrames)
{
    int s1 = 0, z1 = 0, s2 = 0, z2 = 0;
    fifo.prepareToRead(std::min(maxFrames, fifo.getNumReady()), s1, z1, s2, z2);
    int c = 0;
    for (int i = 0; i < z1; ++i, ++c) { in[c] = fifoIn[(size_t) (s1 + i)]; out[c] = fifoOut[(size_t) (s1 + i)]; }
    for (int i = 0; i < z2; ++i, ++c) { in[c] = fifoIn[(size_t) (s2 + i)]; out[c] = fifoOut[(size_t) (s2 + i)]; }
    fifo.finishedRead(z1 + z2);
    return c;
}

juce::AudioProcessorEditor* DecimulKilnProcessor::createEditor()
{
    return new DecimulKilnEditor(*this);
}

void DecimulKilnProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (!state.isValid())
        return;
    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void DecimulKilnProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DecimulKilnProcessor();
}
