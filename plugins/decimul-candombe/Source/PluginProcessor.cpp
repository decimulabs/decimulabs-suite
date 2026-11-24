#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "LoopRender.h"
#include "LoopSlots.h"
#include <cmath>

namespace
{
    juce::ParameterID pid(const juce::String& id) { return { id, 1 }; }

    float dbToGain(float db) { return db <= -59.9f ? 0.0f : std::pow(10.0f, db / 20.0f); }


    constexpr int ownBarChoices[] = { 1, 2, 4, 8, 16 };

    /** Compases más probables para un loop de `seconds`: el que da un tempo entre 70 y 150 BPM,
        lo más cerca posible de 110. */
    int guessBars(double seconds)
    {
        int best = 4;
        double bestDist = 1e9;
        for (int bars : ownBarChoices)
        {
            const double bpm = bars * 240.0 / std::max(0.1, seconds);
            if (bpm < 70.0 || bpm >= 150.0)
                continue;
            const double d = std::fabs(std::log(bpm / 110.0));
            if (d < bestDist) { bestDist = d; best = bars; }
        }
        return best;
    }
}

// ============================ Hilo de render ============================

CandombeLoopRenderer::CandombeLoopRenderer(DecimulCandombeProcessor& p)
    : juce::Thread("Candombe loop renderer"), owner(p)
{
    startThread(juce::Thread::Priority::background);
}

CandombeLoopRenderer::~CandombeLoopRenderer()
{
    stopThread(10000);
}

void CandombeLoopRenderer::run()
{
    int doneLoop = -1, doneBpm = -1, doneOwnVersion = -1, lastLoop = -1, lastBpm = -1, stableMs = 0;
    double doneSr = 0.0;
    const CandombePack* donePack = nullptr;

    std::array<std::unique_ptr<candombe::Clip>, candombe::numLanes> lanes;
    int laneTempo = -1, laneIndex = -1;
    const CandombePack* lanePack = nullptr;

    while (!threadShouldExit())
    {
        wait(100);
        owner.loopEngine().collectGarbage();

        const int loop = owner.wantedLoop.load();
        const int bpm10 = owner.wantedBpmTimes10.load();
        const double sr = owner.hostSampleRate.load();
        const int ownVersion = owner.ownVersion.load();
        auto pack = owner.getPack();

        if (loop == lastLoop && bpm10 == lastBpm) stableMs += 100;
        else { stableMs = 0; lastLoop = loop; lastBpm = bpm10; }

        const bool first = doneLoop < 0;
        const bool ownChanged = loop == DecimulCandombeProcessor::ownLoopIndex && ownVersion != doneOwnVersion;
        const bool changed = loop != doneLoop || std::abs(bpm10 - doneBpm) >= 1 || sr != doneSr
                             || pack.get() != donePack || ownChanged;
        if (!changed)
            continue;
        // Un cambio de loop se aplica enseguida; un cambio de tempo espera a que se estabilice
        // (un acelerando del host no dispara un render por cada paso).
        if (!first && !ownChanged && stableMs < (loop != doneLoop ? 100 : 400))
            continue;

        doneLoop = loop;
        doneBpm = bpm10;
        doneSr = sr;
        donePack = pack.get();
        doneOwnVersion = ownVersion;

        auto publish = [this](const candombe::StretchedLoop* s)
        {
            DecimulCandombeProcessor::LoopOverview ov;
            if (s != nullptr && s->cycleLen > 0)
            {
                // Picos de la suma de las pistas, en 800 columnas (para dibujar la forma de onda).
                constexpr int cols = 800;
                ov.peaks.assign(cols, 0.0f);
                ov.cycleBars = s->cycleBars;
                for (int i = 0; i < s->cycleLen; ++i)
                {
                    float sum = 0.0f;
                    for (size_t k = 0; k < candombe::numLanes; ++k)
                        if (s->present[k])
                            sum += 0.5f * (s->l[k][(size_t) i] + s->r[k][(size_t) i]);
                    const int c = (int) ((long long) i * cols / s->cycleLen);
                    ov.peaks[(size_t) c] = std::max(ov.peaks[(size_t) c], std::fabs(sum));
                }
            }
            // Copia para "arrastrar al DAW" (el original pasa al audio thread).
            std::shared_ptr<const candombe::StretchedLoop> copy;
            if (s != nullptr && s->cycleLen > 0)
                copy = std::make_shared<candombe::StretchedLoop>(*s);
            std::lock_guard<std::mutex> lock(owner.overviewLock);
            ov.version = owner.overview.version + 1;
            owner.overview = std::move(ov);
            owner.lastLoop = std::move(copy);
        };

        // ---- Sin loop o loop que no está en este pack
        const bool own = loop == DecimulCandombeProcessor::ownLoopIndex;
        int source = 0, laneMask = candombe::maskAll;
        const bool packLoop = candombe::resolveLoopParam(loop, source, laneMask);
        if (loop <= 0 || (!own && (!packLoop || pack == nullptr || !pack->hasLoop(source))) || (own && !owner.hasOwnLoop()))
        {
            owner.loopState.store(loop <= 0 ? DecimulCandombeProcessor::loopNone : DecimulCandombeProcessor::loopMissing);
            owner.loopEngine().offer(new candombe::StretchedLoop());     // vacío: silencia en el próximo compás
            publish(nullptr);
            continue;
        }

        owner.loopState.store(DecimulCandombeProcessor::loopRendering);
        const double hostBpm = bpm10 / 10.0;
        std::array<const candombe::Clip*, candombe::numLanes> ptrs {};
        double srcBpm = 0.0;
        std::shared_ptr<candombe::Clip> ownKeep;

        if (own)
        {
            {
                std::lock_guard<std::mutex> lock(owner.ownLock);
                ownKeep = owner.ownClip;
            }
            ptrs[candombe::laneOwn] = ownKeep.get();
            srcBpm = owner.getOwnLoopBpm();
        }
        else
        {
            const int tempo = pack->closestTempo(hostBpm);
            if (lanePack != pack.get() || laneTempo != tempo || laneIndex != source)
            {
                for (auto& l : lanes) l.reset();
                if (!pack->loadLoop(tempo, source, lanes))
                {
                    owner.loopState.store(DecimulCandombeProcessor::loopMissing);
                    continue;
                }
                lanePack = pack.get();
                laneTempo = tempo;
                laneIndex = source;
            }
            // Cada loop de la lista elige qué tambores suenan (p. ej. "sin repique").
            for (size_t k = 0; k < 3; ++k)
                ptrs[k] = (laneMask & (1 << k)) != 0 ? lanes[k].get() : nullptr;
            srcBpm = tempo;
        }

        if (auto* s = candombe::renderStretchedLoop(ptrs, loop, srcBpm, hostBpm, sr))
        {
            owner.uiSourceBpm.store((int) std::lround(srcBpm));
            publish(s);
            owner.loopEngine().offer(s);
            owner.loopState.store(DecimulCandombeProcessor::loopReady);
        }
        else
            owner.loopState.store(DecimulCandombeProcessor::loopMissing);
    }
}

// ============================== Procesador ==============================

DecimulCandombeProcessor::DecimulCandombeProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    packOwner = std::shared_ptr<CandombePack>(CandombePack::findInstalled().release());
    activePack.store(packOwner.get());
    for (int row = 0; row < 3; ++row) defaultSound[(size_t) row].store(candombe::defaultArticulation(row));
    for (auto& c : drumSampleRaw) c.store(nullptr);
    for (auto& a : drumActivity) a.store(0.0f);

    renderer = std::make_unique<CandombeLoopRenderer>(*this);
}

DecimulCandombeProcessor::~DecimulCandombeProcessor()
{
    renderer.reset();       // el hilo usa al procesador: se frena antes de que se destruya el resto
}

juce::AudioProcessorValueTreeState::ParameterLayout DecimulCandombeProcessor::createParameterLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;

    auto db = [&](const String& id, const String& name, float minDb, float def)
    {
        params.push_back(std::make_unique<AudioParameterFloat>(
            pid(id), name, NormalisableRange<float>(minDb, 6.0f, 0.1f, minDb < -40.0f ? 2.5f : 1.0f), def,
            AudioParameterFloatAttributes().withLabel("dB")));
    };

    params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::power), "Power", true));
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::bpm), "Tempo", NormalisableRange<float>(40.0f, 240.0f, 0.1f), 120.0f,
        AudioParameterFloatAttributes().withLabel("BPM")));
    params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::play), "Play", false));
    db(ParamIDs::master, "Output", -30.0f, 0.0f);

    params.push_back(std::make_unique<AudioParameterInt>(
        pid(ParamIDs::loop), "Loop", 0, ownLoopIndex, 2,
        AudioParameterIntAttributes().withStringFromValueFunction([](int v, int)
        {
            if (v <= 0) return String("Off");
            if (v == ownLoopIndex) return String("Propio");
            if (v <= candombe::numLoopSlots) return String(candombe::loopSlot(v).label);
            return "Pack " + String(v - candombe::firstRawLoop + 1).paddedLeft('0', 2);
        })));
    params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::loopOn), "Loop On", true));
    db(ParamIDs::loopLevel, "Loop Level", -60.0f, 0.0f);
    params.push_back(std::make_unique<AudioParameterInt>(
        pid(ParamIDs::startBar), "Start Bar", 0, 7, 0,
        AudioParameterIntAttributes().withStringFromValueFunction([](int v, int) { return String(v + 1); })));
    params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::seqOn), "Sequencer On", false));
    params.push_back(std::make_unique<AudioParameterFloat>(
        pid(ParamIDs::humanize), "Humanize", NormalisableRange<float>(0.0f, 100.0f, 1.0f), 30.0f,
        AudioParameterFloatAttributes().withLabel("%")));

    const char* names[3] = { "Chico", "Piano", "Repique" };
    for (int row = 0; row < 3; ++row)
    {
        const String n(names[row]);
        db(ParamIDs::drum(row, "Level"), n + " Level", -60.0f, 0.0f);
        params.push_back(std::make_unique<AudioParameterFloat>(
            pid(ParamIDs::drum(row, "Pan")), n + " Pan", NormalisableRange<float>(-100.0f, 100.0f, 1.0f), 0.0f));
        params.push_back(std::make_unique<AudioParameterFloat>(
            pid(ParamIDs::drum(row, "Tune")), n + " Tune", NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f,
            AudioParameterFloatAttributes().withLabel("st")));
        params.push_back(std::make_unique<AudioParameterFloat>(
            pid(ParamIDs::drum(row, "Decay")), n + " Decay", NormalisableRange<float>(0.0f, 100.0f, 1.0f), 100.0f,
            AudioParameterFloatAttributes().withLabel("%")));
        params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::drum(row, "Mute")), n + " Mute", false));
        params.push_back(std::make_unique<AudioParameterBool>(pid(ParamIDs::drum(row, "Solo")), n + " Solo", false));
    }

    return { params.begin(), params.end() };
}

bool DecimulCandombeProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void DecimulCandombeProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    hostSampleRate.store(sampleRate);
    loops.prepare(sampleRate);
    hits.killAll();
    loopScratch.setSize(2, std::max(samplesPerBlock, 512));
    hitScratch.setSize(2, std::max(samplesPerBlock, 512));
    masterGain.reset(sampleRate, 0.02);
    masterGain.setCurrentAndTargetValue(dbToGain(apvts.getRawParameterValue(ParamIDs::master)->load()));
}

// ------------------------------ Pack ------------------------------

std::shared_ptr<CandombePack> DecimulCandombeProcessor::getPack() const
{
    std::lock_guard<std::mutex> lock(packLock);
    return packOwner;
}

bool DecimulCandombeProcessor::loadPackFolder(const juce::File& folder)
{
    std::shared_ptr<CandombePack> fresh(CandombePack::open(folder).release());
    if (fresh == nullptr)
        return false;
    {
        std::lock_guard<std::mutex> lock(packLock);
        if (packOwner != nullptr)
            retiredPacks.push_back(packOwner);
        packOwner = fresh;
    }
    userPackFolder = folder.getFullPathName();
    activePack.store(fresh.get());
    return true;
}

// ------------------------- Audio propio -------------------------

bool DecimulCandombeProcessor::loadDrumSample(int row, const juce::File& file)
{
    auto clip = std::shared_ptr<candombe::Clip>(CandombePack::decode(file).release());
    if (clip == nullptr || row < 0 || row > 2)
        return false;
    if (drumSample[(size_t) row] != nullptr)
        retiredClips.push_back(drumSample[(size_t) row]);
    drumSample[(size_t) row] = clip;
    drumSamplePath[(size_t) row] = file.getFullPathName();
    drumSampleRaw[(size_t) row].store(clip.get());
    return true;
}

void DecimulCandombeProcessor::clearDrumSample(int row)
{
    if (row < 0 || row > 2 || drumSample[(size_t) row] == nullptr)
        return;
    drumSampleRaw[(size_t) row].store(nullptr);
    retiredClips.push_back(drumSample[(size_t) row]);
    drumSample[(size_t) row].reset();
    drumSamplePath[(size_t) row].clear();
}

juce::String DecimulCandombeProcessor::getDrumSampleName(int row) const
{
    return row >= 0 && row <= 2 && drumSamplePath[(size_t) row].isNotEmpty()
               ? juce::File(drumSamplePath[(size_t) row]).getFileNameWithoutExtension() : juce::String();
}

bool DecimulCandombeProcessor::loadOwnLoop(const juce::File& file)
{
    auto clip = std::shared_ptr<candombe::Clip>(CandombePack::decode(file).release());
    if (clip == nullptr)
        return false;
    {
        std::lock_guard<std::mutex> lock(ownLock);
        ownClip = clip;
        ownPath = file.getFullPathName();
    }
    ownBars.store(guessBars((double) clip->size() / clip->sampleRate));
    ownVersion.fetch_add(1);
    return true;
}

void DecimulCandombeProcessor::setOwnLoopBars(int bars)
{
    ownBars.store(juce::jlimit(1, 16, bars));
    ownVersion.fetch_add(1);
}

double DecimulCandombeProcessor::getOwnLoopBpm() const
{
    std::lock_guard<std::mutex> lock(ownLock);
    if (ownClip == nullptr || ownClip->size() <= 0)
        return 0.0;
    return ownBars.load() * 240.0 / ((double) ownClip->size() / ownClip->sampleRate);
}

juce::String DecimulCandombeProcessor::getOwnLoopName() const
{
    std::lock_guard<std::mutex> lock(ownLock);
    return ownPath.isNotEmpty() ? juce::File(ownPath).getFileNameWithoutExtension() : juce::String();
}

bool DecimulCandombeProcessor::hasOwnLoop() const
{
    std::lock_guard<std::mutex> lock(ownLock);
    return ownClip != nullptr;
}

DecimulCandombeProcessor::LoopOverview DecimulCandombeProcessor::getLoopOverview() const
{
    std::lock_guard<std::mutex> lock(overviewLock);
    return overview;
}

juce::String DecimulCandombeProcessor::currentLoopName() const
{
    const int loop = (int) std::lround(apvts.getRawParameterValue(ParamIDs::loop)->load());
    juce::String name = loop == ownLoopIndex ? getOwnLoopName()
                      : (loop <= 0 ? juce::String("Candombe")
                         : "Candombe " + apvts.getParameter(ParamIDs::loop)->getCurrentValueAsText());
    return name + " - " + juce::String(uiBpm.load(), 1).replace(".0", "") + " BPM";
}

juce::File DecimulCandombeProcessor::renderCurrentLoopToFile(bool sequenceOnly)
{
    // Lo mismo que sale del plugin: el loop (si está prendido) y la secuencia (si SEQ ON), con
    // la mezcla de cada tambor y el OUTPUT. Dura una vuelta del loop (o un compás si sólo hay
    // secuencia); las colas que pasan del final caen sobre el principio, así el audio loopea.
    auto get = [this](const juce::String& id) { return apvts.getRawParameterValue(id)->load(); };
    std::shared_ptr<const candombe::StretchedLoop> s;
    {
        std::lock_guard<std::mutex> lock(overviewLock);
        s = lastLoop;
    }
    const bool loopActive = !sequenceOnly && s != nullptr && s->cycleLen > 0 && get(ParamIDs::loopOn) > 0.5f
                            && (int) std::lround(get(ParamIDs::loop)) > 0;
    bool anyStep = false;
    for (int row = 0; row < 3; ++row)
        for (int st = 0; st < candombe::stepsInRow(row); ++st)
            anyStep = anyStep || candombe::cellOn(seq.get(row, st));
    const bool seqActive = (sequenceOnly || get(ParamIDs::seqOn) > 0.5f) && anyStep;
    if (!loopActive && !seqActive)
        return {};

    const double sr = loopActive ? s->sampleRate : (hostSampleRate.load() > 0 ? hostSampleRate.load() : 48000.0);
    const double bpm = loopActive ? s->renderBpm : (double) uiBpm.load();
    const int bars = loopActive ? juce::jmax(1, s->cycleBars) : 1;
    const int len = loopActive ? s->cycleLen : (int) std::lround(4.0 * 60.0 / bpm * sr);
    if (len <= 0)
        return {};

    std::array<Channel, 3> ch;
    computeChannels(ch);
    juce::AudioBuffer<float> out(2, len);
    out.clear();

    if (loopActive)
    {
        const float loopG = dbToGain(get(ParamIDs::loopLevel));
        const int total = s->cycleLen + s->tailLen;
        for (size_t k = 0; k < candombe::numLanes; ++k)
        {
            if (!s->present[k])
                continue;
            const float gl = loopG * (k < 3 ? ch[k].gainL : 1.0f);
            const float gr = loopG * (k < 3 ? ch[k].gainR : 1.0f);
            for (int i = 0; i < total; ++i)
            {
                out.addSample(0, i % len, gl * s->l[k][(size_t) i]);
                out.addSample(1, i % len, gr * s->r[k][(size_t) i]);
            }
        }
    }

    if (seqActive)
    {
        auto pack = getPack();
        for (int bar = 0; bar < bars; ++bar)
            for (int row = 0; row < 3; ++row)
                for (int st = 0; st < candombe::stepsInRow(row); ++st)
                {
                    const uint16_t cell = seq.get(row, st);
                    if (!candombe::cellOn(cell))
                        continue;
                    float scale = 1.0f;
                    const int hitIndex = resolveSoundIn(pack.get(), row, st, cell, scale);
                    const float vel = (float) candombe::cellVelocity(cell) / 127.0f * scale;
                    const candombe::Clip* clip = drumSample[(size_t) row].get();
                    if (clip == nullptr && pack != nullptr && hitIndex >= 0)
                        clip = pack->hits()[(size_t) hitIndex]->takeForVelocity(vel);
                    if (clip == nullptr || clip->size() < 2)
                        continue;
                    const double beats = bar * 4.0 + (double) st / candombe::stepsPerBeat(row);
                    const int start = (int) std::lround(beats * 60.0 / bpm * sr);
                    const float g = velocityGain(vel);
                    const auto& c = ch[(size_t) row];
                    const double step = clip->sampleRate / sr * c.rate;
                    const float decayMul = c.decay > 0.0f ? (float) std::exp(-1.0 / ((double) c.decay * sr)) : 1.0f;
                    float env = 1.0f;
                    for (double pos = 0.0; pos < clip->size() - 1 && env > 0.0005f; pos += step)
                    {
                        const int p = (int) pos;
                        const float f = (float) (pos - p);
                        const float l = clip->l[(size_t) p] + f * (clip->l[(size_t) p + 1] - clip->l[(size_t) p]);
                        const float r = clip->r[(size_t) p] + f * (clip->r[(size_t) p + 1] - clip->r[(size_t) p]);
                        const int dst = (start + (int) ((pos) / step)) % len;
                        out.addSample(0, dst, c.gainL * g * env * l);
                        out.addSample(1, dst, c.gainR * g * env * r);
                        env *= decayMul;
                    }
                }
    }

    out.applyGain(dbToGain(get(ParamIDs::master)));

    auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("La Maquina de Hacer Candombe");
    dir.createDirectory();
    const juce::String fname = sequenceOnly ? "Candombe secuencia - " + juce::String(bpm, 1).replace(".0", "") + " BPM"
                                            : currentLoopName() + (seqActive ? " + secuencia" : "");
    auto file = dir.getChildFile(juce::File::createLegalFileName(fname) + ".wav");
    file.deleteFile();
    if (auto stream = std::unique_ptr<juce::FileOutputStream>(file.createOutputStream()))
    {
        juce::WavAudioFormat wav;
        if (std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(stream.get(), sr, 2, 24, {}, 0)); w != nullptr)
        {
            stream.release();
            w->writeFromAudioSampleBuffer(out, 0, out.getNumSamples());
            return file;
        }
    }
    return {};
}

// ----------------------------- Golpes -----------------------------

void DecimulCandombeProcessor::auditionDrum(int row, float velocity)
{
    int start1, size1, start2, size2;
    auditionFifo.prepareToWrite(1, start1, size1, start2, size2);
    if (size1 > 0)
    {
        auditionSlots[(size_t) start1] = { row, velocity };
        auditionFifo.finishedWrite(1);
    }
}

void DecimulCandombeProcessor::computeChannels(std::array<Channel, 3>& out) const
{
    auto get = [this](const juce::String& id) { return apvts.getRawParameterValue(id)->load(); };
    bool anySolo = false;
    for (int row = 0; row < 3; ++row)
        anySolo = anySolo || get(ParamIDs::drum(row, "Solo")) > 0.5f;

    for (int row = 0; row < 3; ++row)
    {
        auto& ch = out[(size_t) row];
        const bool audible = anySolo ? get(ParamIDs::drum(row, "Solo")) > 0.5f : get(ParamIDs::drum(row, "Mute")) < 0.5f;
        const float g = audible ? dbToGain(get(ParamIDs::drum(row, "Level"))) : 0.0f;
        const float pan = get(ParamIDs::drum(row, "Pan")) * 0.01f;
        ch.gainL = g * (pan > 0.0f ? 1.0f - pan : 1.0f);
        ch.gainR = g * (pan < 0.0f ? 1.0f + pan : 1.0f);
        ch.rate = std::pow(2.0f, get(ParamIDs::drum(row, "Tune")) / 12.0f);
        const float decay = get(ParamIDs::drum(row, "Decay"));
        // 100 % = el golpe suena entero; más abajo se apaga con una constante de 30 ms a 1.5 s.
        ch.decay = decay >= 99.5f ? 0.0f : 0.03f * std::pow(50.0f, decay / 100.0f);
    }
}

int DecimulCandombeProcessor::resolveSound(int row, int step, uint16_t cell, float& velocityScale) const
{
    return resolveSoundIn(audioPack, row, step, cell, velocityScale);
}

int DecimulCandombeProcessor::resolveSoundIn(const CandombePack* pk, int row, int step, uint16_t cell, float& velocityScale) const
{
    velocityScale = 1.0f;
    if (pk == nullptr)
        return -1;
    int art = candombe::cellArticulation(cell);
    // Sin golpe elegido: el chico toca según la semicorchea (palo, mano, palo suave, palo);
    // el piano y el repique, el golpe de su menú SOUND.
    if (art < 0)
        art = (row == 0 && step >= 0) ? candombe::chicoAutoArticulation(step) : defaultSound[(size_t) row].load();
    art = juce::jlimit(0, candombe::numArticulations(row) - 1, art);
    velocityScale = candombe::articulation(row, art).velocityScale;
    const bool on4th = row == 0 && step >= 0 && (step & 3) == 3;
    int h = pk->hitForArticulation(row, art, on4th);
    if (h < 0)
    {
        // Este pack no trae ese golpe (Lite): suena el primero que tenga el tambor.
        const auto& list = pk->hitsOfDrum(row);
        h = list.empty() ? -1 : list.front();
    }
    return h;
}

void DecimulCandombeProcessor::playHit(int row, int hitIndex, float velocity, int delaySamples, const Channel& ch)
{
    const candombe::Clip* clip = drumSampleRaw[(size_t) row].load();
    float layerGain = 1.0f;
    if (clip == nullptr)
    {
        if (audioPack == nullptr || hitIndex < 0 || hitIndex >= (int) audioPack->hits().size())
            return;
        clip = audioPack->hits()[(size_t) hitIndex]->takeForVelocity(velocity);
    }
    // Las capas cambian el timbre; el volumen sigue a la velocity con una curva marcada.
    layerGain = velocityGain(velocity);

    candombe::HitParams p;
    p.gainL = ch.gainL * layerGain;
    p.gainR = ch.gainR * layerGain;
    p.rate = ch.rate;
    p.decaySeconds = ch.decay;
    p.delaySamples = std::max(0, delaySamples);
    hits.trigger(clip, p);
    drumActivity[(size_t) row].store(std::max(drumActivity[(size_t) row].load(), velocity));
}

// ---------------------------- Audio ----------------------------

void DecimulCandombeProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (n <= 0 || buffer.getNumChannels() < 2)
        return;
    if (n > loopScratch.getNumSamples())
    {
        // Un host puede mandar bloques más grandes que lo anunciado: se procesa en tandas.
        juce::AudioBuffer<float> part;
        for (int start = 0; start < n; start += loopScratch.getNumSamples())
        {
            const int len = std::min(loopScratch.getNumSamples(), n - start);
            part.setDataToReferTo(buffer.getArrayOfWritePointers(), buffer.getNumChannels(), start, len);
            juce::MidiBuffer sub;
            for (auto m : midi)
                if (m.samplePosition >= start && m.samplePosition < start + len)
                    sub.addEvent(m.getMessage(), m.samplePosition - start);
            processBlock(part, sub);
        }
        return;
    }

    auto get = [this](const juce::String& id) { return apvts.getRawParameterValue(id)->load(); };
    const double sr = getSampleRate() > 0 ? getSampleRate() : 48000.0;

    // ---- Pack vigente (los golpes en vuelo se cortan si cambió)
    if (auto* current = activePack.load(); current != audioPack)
    {
        hits.killAll();
        audioPack = current;
    }

    std::array<Channel, 3> ch;
    computeChannels(ch);
    const float human = get(ParamIDs::humanize) * 0.01f;

    // ---- Tiempo: el host manda si está en play; si no, el PLAY propio corre un reloj interno.
    double bpm = (double) get(ParamIDs::bpm);
    bool hostPlaying = false;
    double hostPpq = 0.0;
    bool host = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm(); b.hasValue() && *b > 1.0)
                bpm = *b;
            if (auto p = pos->getPpqPosition(); p.hasValue())
            {
                host = true;
                hostPpq = *p;
                hostPlaying = pos->getIsPlaying();
            }
        }
    const bool playParam = get(ParamIDs::play) > 0.5f;
    if (playParam && !wasPlayParam)
        internalPpq = 0.0;                // el PLAY propio arranca siempre desde el compás 1
    wasPlayParam = playParam;

    const bool isRunning = hostPlaying || playParam;
    const double ppq = hostPlaying ? hostPpq : internalPpq;
    const double ppqPerSample = bpm / 60.0 / sr;
    if (!hostPlaying && playParam)
        internalPpq += n * ppqPerSample;

    hasHost.store(host);
    running.store(isRunning);
    uiBpm.store((float) bpm);
    uiPpq.store(ppq);
    wantedLoop.store((int) std::lround(get(ParamIDs::loop)));
    wantedBpmTimes10.store((int) std::lround(bpm * 10.0));

    if (get(ParamIDs::power) < 0.5f)
    {
        hits.killAll();
        outputPeakDb.store(-100.0f);
        return;
    }

    // ---- MIDI: cada nota toca el golpe que tiene asignado
    for (const auto metadata : midi)
    {
        const auto msg = metadata.getMessage();
        if (msg.isNoteOn() && audioPack != nullptr)
        {
            const auto& list = audioPack->hits();
            for (int i = 0; i < (int) list.size(); ++i)
                if (list[(size_t) i]->note == msg.getNoteNumber())
                {
                    const int row = list[(size_t) i]->drum == "chico" ? 0 : (list[(size_t) i]->drum == "piano" ? 1 : 2);
                    playHit(row, i, msg.getFloatVelocity(), metadata.samplePosition, ch[(size_t) row]);
                    break;
                }
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            hits.killAll();
    }

    // ---- Golpes de prueba desde la UI
    {
        int start1, size1, start2, size2;
        auditionFifo.prepareToRead(auditionFifo.getNumReady(), start1, size1, start2, size2);
        auto fire = [&](const std::pair<int, float>& a)
        {
            const int row = juce::jlimit(0, 2, a.first);
            float scale = 1.0f;
            const int hit = resolveSound(row, -1, 0, scale);
            playHit(row, hit, a.second * scale, 0, ch[(size_t) row]);
        };
        for (int i = 0; i < size1; ++i) fire(auditionSlots[(size_t) (start1 + i)]);
        for (int i = 0; i < size2; ++i) fire(auditionSlots[(size_t) (start2 + i)]);
        auditionFifo.finishedRead(size1 + size2);
    }

    // ---- Secuenciador
    if (isRunning && get(ParamIDs::seqOn) > 0.5f)
    {
        seq.collect(ppq, ppqPerSample, n, [&](int row, int step, uint16_t cell, int offset)
        {
            float scale = 1.0f;
            const int hit = resolveSound(row, step, cell, scale);
            float vel = (float) candombe::cellVelocity(cell) / 127.0f * scale;
            int delay = offset;
            if (human > 0.0f)
            {
                // Humanizar: un poco de variación de intensidad y un retraso de hasta 12 ms.
                vel = juce::jlimit(0.05f, 1.0f, vel + (random.nextFloat() * 2.0f - 1.0f) * 0.15f * human);
                delay += (int) (random.nextFloat() * human * 0.012f * (float) sr);
            }
            playHit(row, hit, vel, delay, ch[(size_t) row]);
        });
    }

    // ---- Loops: cada pista del pack va por el canal de su tambor; el loop propio, por el suyo
    const float loopG = get(ParamIDs::loopOn) > 0.5f ? dbToGain(get(ParamIDs::loopLevel)) : 0.0f;
    candombe::LoopEngine::Mix mix;
    for (size_t k = 0; k < 3; ++k)
    {
        mix.gainL[k] = loopG * ch[k].gainL;
        mix.gainR[k] = loopG * ch[k].gainR;
    }
    mix.gainL[candombe::laneOwn] = mix.gainR[candombe::laneOwn] = loopG;
    mix.startBarOffset = (int) std::lround(get(ParamIDs::startBar));

    loopScratch.clear();
    hitScratch.clear();
    loops.process(loopScratch.getWritePointer(0), loopScratch.getWritePointer(1), n, ppq, bpm, isRunning, mix);
    hits.process(hitScratch.getWritePointer(0), hitScratch.getWritePointer(1), n, sr);

    masterGain.setTargetValue(dbToGain(get(ParamIDs::master)));
    float* outL = buffer.getWritePointer(0);
    float* outR = buffer.getWritePointer(1);
    const float* ll = loopScratch.getReadPointer(0);
    const float* lr = loopScratch.getReadPointer(1);
    const float* hl = hitScratch.getReadPointer(0);
    const float* hr = hitScratch.getReadPointer(1);
    for (int i = 0; i < n; ++i)
    {
        const float g = masterGain.getNextValue();
        outL[i] = g * (ll[i] + hl[i]);
        outR[i] = g * (lr[i] + hr[i]);
    }

    // El brillo de cada tambor en la UI se apaga solo.
    const float fall = std::exp(-(float) n / (0.25f * (float) sr));
    for (auto& a : drumActivity)
        a.store(a.load() * fall);

    outputPeakDb.store(juce::Decibels::gainToDecibels(buffer.getMagnitude(0, 0, n), -100.0f));
}

juce::AudioProcessorEditor* DecimulCandombeProcessor::createEditor()
{
    return new DecimulCandombeEditor(*this);
}

// ------------------------------ Estado ------------------------------

void DecimulCandombeProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (!state.isValid())
        return;
    if (auto xml = state.createXml())
    {
        xml->setAttribute("packFolder", userPackFolder);
        xml->setAttribute("pattern2", juce::String(seq.serialise()));
        for (int row = 0; row < 3; ++row)
        {
            xml->setAttribute("sound" + juce::String(row), defaultSound[(size_t) row].load());
            xml->setAttribute("drumSample" + juce::String(row), drumSamplePath[(size_t) row]);
        }
        {
            std::lock_guard<std::mutex> lock(ownLock);
            xml->setAttribute("ownLoop", ownPath);
        }
        xml->setAttribute("ownBars", ownBars.load());
        copyXmlToBinary(*xml, destData);
    }
}

void DecimulCandombeProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr)
        return;

    const auto folder = xml->getStringAttribute("packFolder");
    if (xml->hasAttribute("pattern2"))
        seq.deserialise(xml->getStringAttribute("pattern2").toStdString());
    std::array<juce::String, 3> samples;
    for (int row = 0; row < 3; ++row)
    {
        defaultSound[(size_t) row].store(juce::jlimit(0, candombe::numArticulations(row) - 1,
                                                      xml->getIntAttribute("sound" + juce::String(row), candombe::defaultArticulation(row))));
        samples[(size_t) row] = xml->getStringAttribute("drumSample" + juce::String(row));
    }
    const auto own = xml->getStringAttribute("ownLoop");
    const int bars = xml->getIntAttribute("ownBars", 4);
    for (auto* attr : { "packFolder", "pattern", "pattern2", "sound0", "sound1", "sound2", "drumSample0", "drumSample1", "drumSample2", "ownLoop", "ownBars" })
        xml->removeAttribute(attr);
    apvts.replaceState(juce::ValueTree::fromXml(*xml));

    // Si algún archivo ya no existe, queda lo que había (no se rompe el proyecto).
    if (folder.isNotEmpty() && folder != userPackFolder)
        loadPackFolder(juce::File(folder));
    for (int row = 0; row < 3; ++row)
    {
        if (samples[(size_t) row].isNotEmpty())
            loadDrumSample(row, juce::File(samples[(size_t) row]));
        else
            clearDrumSample(row);
    }
    if (own.isNotEmpty() && loadOwnLoop(juce::File(own)))
        setOwnLoopBars(bars);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DecimulCandombeProcessor();
}
