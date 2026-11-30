#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace
{
    juce::ParameterID pid(const juce::String& id) { return { id, 1 }; }
    float toDb(double lin) { return lin > 1.0e-10 ? (float) (20.0 * std::log10(lin)) : -200.0f; }
}

DecimulPlumbProcessor::DecimulPlumbProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    audioL.assign((size_t) audioFifoSize, 0.0f);
    audioR.assign((size_t) audioFifoSize, 0.0f);
}

juce::AudioProcessorValueTreeState::ParameterLayout DecimulPlumbProcessor::createParameterLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;

    StringArray names;
    for (const auto& t : plumb::targets())
        names.add(String(t.name) + " (" + String(t.lufs, 0) + " LUFS)");
    params.push_back(std::make_unique<AudioParameterChoice>(pid(ParamIDs::target), "Target", names, 0));
    params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::playOnly), "Integrate While Playing", true));

    return { params.begin(), params.end() };
}

bool DecimulPlumbProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono())
           && layouts.getMainInputChannelSet() == out;
}

void DecimulPlumbProcessor::prepareToPlay(double sampleRate, int)
{
    meter.prepare(sampleRate);
    lastSubBlocks = 0;
    historyFifo.reset();
    audioFifo.reset();
}

void DecimulPlumbProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int n = buffer.getNumSamples();
    const int numChannels = std::min(buffer.getNumChannels(), getTotalNumInputChannels());
    if (n <= 0 || numChannels < 1)
        return;
    channelsInUse.store(numChannels);

    if (resetRequested.exchange(false))
    {
        meter.reset();
        lastSubBlocks = 0;
    }

    // ¿Suma al integrado? Con PLAY ONLY, solo con el transporte andando (si el host no informa, siempre).
    bool integrate = true;
    if (apvts.getRawParameterValue(ParamIDs::playOnly)->load() > 0.5f)
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                integrate = pos->getIsPlaying() || pos->getIsRecording();

    const float* ch[2] = { buffer.getReadPointer(0), buffer.getReadPointer(numChannels > 1 ? 1 : 0) };
    meter.process(ch, numChannels, n, integrate);

    // historia (un punto por bloque de 100 ms terminado)
    const auto done = meter.subBlocksDone();
    if (done != lastSubBlocks)
    {
        const auto points = (int) std::min<uint64_t>(done - lastSubBlocks, 8);
        lastSubBlocks = done;
        for (int k = 0; k < points; ++k)
        {
            int s1 = 0, z1 = 0, s2 = 0, z2 = 0;
            historyFifo.prepareToWrite(1, s1, z1, s2, z2);
            if (z1 <= 0)
                break;
            historyBuffer[(size_t) s1] = { (float) meter.momentary(), (float) meter.shortTerm() };
            historyFifo.finishedWrite(1);
        }
    }

    // audio para la UI (si la UI no lo lee, se descarta lo que no entra)
    {
        int s1 = 0, z1 = 0, s2 = 0, z2 = 0;
        audioFifo.prepareToWrite(n, s1, z1, s2, z2);
        auto copy = [&](int dst, int src, int len)
        {
            std::copy(ch[0] + src, ch[0] + src + len, audioL.data() + dst);
            std::copy(ch[1] + src, ch[1] + src + len, audioR.data() + dst);
        };
        if (z1 > 0) copy(s1, 0, z1);
        if (z2 > 0) copy(s2, z1, z2);
        audioFifo.finishedWrite(z1 + z2);
    }

    aMomentary.store((float) meter.momentary());
    aShort.store((float) meter.shortTerm());
    aIntegrated.store((float) meter.integrated());
    aLra.store((float) meter.loudnessRange());
    aMomentaryMax.store((float) meter.momentaryMaximum());
    aShortMax.store((float) meter.shortTermMaximum());
    aTpMax.store(toDb(meter.truePeakMaximum()));
    aSpMax.store(toDb(meter.samplePeakMaximum()));
    aCorrelation.store(numChannels > 1 ? (float) meter.correlation() : 1.0f);
    aIntegrating.store(integrate);
    const float recent = (float) meter.takeRecentTruePeak();
    float prev = aRecentTp.load();
    while (recent > prev && !aRecentTp.compare_exchange_weak(prev, recent)) {}
}

DecimulPlumbProcessor::Readings DecimulPlumbProcessor::getReadings() const
{
    Readings r;
    r.momentary = aMomentary.load();
    r.shortTerm = aShort.load();
    r.integrated = aIntegrated.load();
    r.lra = aLra.load();
    r.momentaryMax = aMomentaryMax.load();
    r.shortTermMax = aShortMax.load();
    r.truePeakMaxDb = aTpMax.load();
    r.samplePeakMaxDb = aSpMax.load();
    r.correlation = aCorrelation.load();
    r.integrating = aIntegrating.load();
    return r;
}

float DecimulPlumbProcessor::takeRecentTruePeakDb()
{
    return toDb(aRecentTp.exchange(0.0f));
}

int DecimulPlumbProcessor::readHistory(HistoryPoint* dest, int maxPoints)
{
    int s1 = 0, z1 = 0, s2 = 0, z2 = 0;
    historyFifo.prepareToRead(std::min(maxPoints, historyFifo.getNumReady()), s1, z1, s2, z2);
    int copied = 0;
    for (int i = 0; i < z1; ++i) dest[copied++] = historyBuffer[(size_t) (s1 + i)];
    for (int i = 0; i < z2; ++i) dest[copied++] = historyBuffer[(size_t) (s2 + i)];
    historyFifo.finishedRead(z1 + z2);
    return copied;
}

int DecimulPlumbProcessor::readAudio(float* left, float* right, int maxFrames)
{
    int s1 = 0, z1 = 0, s2 = 0, z2 = 0;
    audioFifo.prepareToRead(std::min(maxFrames, audioFifo.getNumReady()), s1, z1, s2, z2);
    int copied = 0;
    for (int i = 0; i < z1; ++i, ++copied) { left[copied] = audioL[(size_t) (s1 + i)]; right[copied] = audioR[(size_t) (s1 + i)]; }
    for (int i = 0; i < z2; ++i, ++copied) { left[copied] = audioL[(size_t) (s2 + i)]; right[copied] = audioR[(size_t) (s2 + i)]; }
    audioFifo.finishedRead(z1 + z2);
    return copied;
}

juce::AudioProcessorEditor* DecimulPlumbProcessor::createEditor()
{
    return new DecimulPlumbEditor(*this);
}

void DecimulPlumbProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (!state.isValid())
        return;
    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void DecimulPlumbProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DecimulPlumbProcessor();
}
