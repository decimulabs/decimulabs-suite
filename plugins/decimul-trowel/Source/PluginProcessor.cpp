#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace
{
    juce::ParameterID pid(const juce::String& id) { return { id, 1 }; }
}

DecimulTrowelProcessor::DecimulTrowelProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                         .withInput("Music", juce::AudioChannelSet::stereo(), false)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    startTimerHz(30);
}

DecimulTrowelProcessor::~DecimulTrowelProcessor()
{
    stopTimer();
    if (gestureOpen)
        if (auto* p = apvts.getParameter(ParamIDs::ride))
            p->endChangeGesture();
}

juce::AudioProcessorValueTreeState::ParameterLayout DecimulTrowelProcessor::createParameterLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;

    auto flt = [&params](const String& id, const String& name, float lo, float hi, float def, const String& unit, float step)
    {
        params.push_back(std::make_unique<AudioParameterFloat>(pid(id), name, NormalisableRange<float>(lo, hi, step), def,
                                                               AudioParameterFloatAttributes().withLabel(unit)));
    };

    flt(ParamIDs::target, "Target", -40.0f, -6.0f, -18.0f, "dB", 0.1f);
    flt(ParamIDs::range, "Range", 0.0f, 12.0f, 6.0f, "dB", 0.1f);
    flt(ParamIDs::speed, "Speed", 0.0f, 100.0f, 50.0f, "%", 1.0f);
    flt(ParamIDs::floorLevel, "Floor", -70.0f, -20.0f, -45.0f, "dB", 0.5f);
    params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::sidechain), "Follow Music", false));
    flt(ParamIDs::offset, "Offset", -12.0f, 12.0f, 0.0f, "dB", 0.1f);
    flt(ParamIDs::ride, "Ride", -12.0f, 12.0f, 0.0f, "dB", 0.01f);
    params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::autoMode), "Auto", true));
    flt(ParamIDs::outputTrim, "Output", -12.0f, 12.0f, 0.0f, "dB", 0.1f);
    params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::bypass), "Bypass", false));
    params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::lookahead), "Lookahead", false));

    return { params.begin(), params.end() };
}

bool DecimulTrowelProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (!((out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono()) && layouts.getMainInputChannelSet() == out))
        return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet(true, 1);
        if (!sc.isDisabled() && sc != juce::AudioChannelSet::stereo() && sc != juce::AudioChannelSet::mono())
            return false;
    }
    return true;
}

trowel::Params DecimulTrowelProcessor::readParams() const
{
    auto get = [this](const juce::String& id) { return apvts.getRawParameterValue(id)->load(); };
    trowel::Params p;
    p.targetDb = get(ParamIDs::target);
    p.rangeDb = get(ParamIDs::range);
    p.speed = get(ParamIDs::speed);
    p.floorDb = get(ParamIDs::floorLevel);
    p.useSidechain = get(ParamIDs::sidechain) > 0.5f;
    p.offsetDb = get(ParamIDs::offset);
    return p;
}

void DecimulTrowelProcessor::prepareToPlay(double sampleRate, int)
{
    rider.setParams(readParams());
    rider.prepare(sampleRate);

    auto get = [this](const juce::String& id) { return apvts.getRawParameterValue(id)->load(); };
    smOutput.reset(sampleRate, 0.05);
    smOutput.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(get(ParamIDs::outputTrim)));
    smBypass.reset(sampleRate, 0.02);
    smBypass.setCurrentAndTargetValue(get(ParamIDs::bypass) > 0.5f ? 1.0f : 0.0f);
    frameFifo.reset();
}

void DecimulTrowelProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    auto mainIn = getBusBuffer(buffer, true, 0);
    const int n = buffer.getNumSamples();
    const int numChannels = mainIn.getNumChannels();
    if (n <= 0 || numChannels < 1)
        return;

    const float* scL = nullptr;
    const float* scR = nullptr;
    if (getBusCount(true) > 1 && getBus(true, 1) != nullptr && getBus(true, 1)->isEnabled())
    {
        auto sc = getBusBuffer(buffer, true, 1);
        if (sc.getNumChannels() > 0)
        {
            scL = sc.getReadPointer(0);
            scR = sc.getNumChannels() > 1 ? sc.getReadPointer(1) : nullptr;
        }
    }
    sidechainConnected.store(scL != nullptr);

    float* L = mainIn.getWritePointer(0);
    float* R = numChannels > 1 ? mainIn.getWritePointer(1) : nullptr;

    auto get = [this](const juce::String& id) { return apvts.getRawParameterValue(id)->load(); };
    rider.setParams(readParams());
    const bool autoOn = get(ParamIDs::autoMode) > 0.5f;
    rider.setManualRide(get(ParamIDs::ride), !autoOn);
    rider.setLookahead(get(ParamIDs::lookahead) > 0.5f);
    smOutput.setTargetValue(juce::Decibels::decibelsToGain(get(ParamIDs::outputTrim)));
    smBypass.setTargetValue(get(ParamIDs::bypass) > 0.5f ? 1.0f : 0.0f);

    float inPeak = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        inPeak = std::max(inPeak, mainIn.getMagnitude(ch, 0, n));

    float dryL[frameChunk], dryR[frameChunk];
    for (int start = 0; start < n; start += frameChunk)
    {
        const int len = std::min(frameChunk, n - start);
        // la seca sale del rider con el mismo retraso que la procesada (LOOKAHEAD): bypass alineado
        rider.process(L + start, R != nullptr ? R + start : nullptr,
                      scL != nullptr ? scL + start : nullptr, scR != nullptr ? scR + start : nullptr, len,
                      dryL, R != nullptr ? dryR : nullptr);

        for (int i = 0; i < len; ++i)
        {
            const float out = smOutput.getNextValue();
            const float byp = smBypass.getNextValue();
            L[start + i] = (L[start + i] * out) * (1.0f - byp) + dryL[i] * byp;
            if (R != nullptr)
                R[start + i] = (R[start + i] * out) * (1.0f - byp) + dryR[i] * byp;
        }

        int s1 = 0, z1 = 0, s2 = 0, z2 = 0;
        frameFifo.prepareToWrite(1, s1, z1, s2, z2);
        if (z1 > 0)
        {
            frameBuffer[(size_t) s1] = { (float) rider.vocalFastDb(), (float) rider.gainDecibels(),
                                         (float) rider.effectiveTargetDb(), rider.isActive() };
            frameFifo.finishedWrite(1);
        }
    }

    // canales de salida que sobran (si los hay) en silencio
    for (int ch = numChannels; ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear(ch, 0, n);

    float outPeak = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        outPeak = std::max(outPeak, mainIn.getMagnitude(ch, 0, n));
    inputPeakDb.store(juce::Decibels::gainToDecibels(inPeak, -100.0f));
    outputPeakDb.store(juce::Decibels::gainToDecibels(outPeak, -100.0f));
    currentRideDb.store((float) rider.rideDecibels());
    vocalLevelDb.store((float) rider.vocalLevelDb());
    effectiveTargetDb.store((float) rider.effectiveTargetDb());
    riderActive.store(rider.isActive());
}

void DecimulTrowelProcessor::publishRide()
{
    auto* param = apvts.getParameter(ParamIDs::ride);
    const bool autoOn = apvts.getRawParameterValue(ParamIDs::autoMode)->load() > 0.5f;
    if (!autoOn)
    {
        if (gestureOpen)
        {
            param->endChangeGesture();
            gestureOpen = false;
        }
        return;
    }
    const float ride = std::clamp(currentRideDb.load(), -12.0f, 12.0f);
    const float now = apvts.getRawParameterValue(ParamIDs::ride)->load();
    if (std::abs(ride - now) < 0.05f)
        return;
    if (!gestureOpen)
    {
        param->beginChangeGesture();
        gestureOpen = true;
    }
    param->setValueNotifyingHost(param->convertTo0to1(ride));
}

int DecimulTrowelProcessor::readFrames(Frame* dest, int maxFrames)
{
    int s1 = 0, z1 = 0, s2 = 0, z2 = 0;
    frameFifo.prepareToRead(std::min(maxFrames, frameFifo.getNumReady()), s1, z1, s2, z2);
    int copied = 0;
    for (int i = 0; i < z1; ++i) dest[copied++] = frameBuffer[(size_t) (s1 + i)];
    for (int i = 0; i < z2; ++i) dest[copied++] = frameBuffer[(size_t) (s2 + i)];
    frameFifo.finishedRead(z1 + z2);
    return copied;
}

juce::AudioProcessorEditor* DecimulTrowelProcessor::createEditor()
{
    return new DecimulTrowelEditor(*this);
}

void DecimulTrowelProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (!state.isValid())
        return;
    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void DecimulTrowelProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DecimulTrowelProcessor();
}
