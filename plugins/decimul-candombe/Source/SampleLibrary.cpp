#include "SampleLibrary.h"
#include <algorithm>
#include <cmath>

namespace
{
    constexpr int packLanes = 3;    // el pack trae chico, piano y repique (la 4ª pista es el loop propio del usuario)
    const char* laneNames[packLanes] = { "chico", "piano", "repique" };

    juce::File resolve(const juce::File& root, const juce::String& relative)
    {
        // El manifiesto usa "/" siempre; se rechaza cualquier intento de salirse del pack.
        if (relative.contains("..") || relative.startsWithChar('/') || relative.containsChar(':'))
            return {};
        return root.getChildFile(relative);
    }
}

std::unique_ptr<candombe::Clip> CandombePack::decode(const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > 48000LL * 120)
        return nullptr;

    const int n = (int) reader->lengthInSamples;
    juce::AudioBuffer<float> buf((int) std::max(2u, reader->numChannels), n);
    reader->read(&buf, 0, n, 0, true, true);
    if (reader->numChannels == 1)
        buf.copyFrom(1, 0, buf, 0, 0, n);

    auto clip = std::make_unique<candombe::Clip>();
    clip->sampleRate = reader->sampleRate;
    clip->l.assign(buf.getReadPointer(0), buf.getReadPointer(0) + n);
    clip->r.assign(buf.getReadPointer(1), buf.getReadPointer(1) + n);
    return clip;
}

std::unique_ptr<CandombePack> CandombePack::open(const juce::File& root)
{
    auto manifest = root.getChildFile("manifest.xml");
    if (!manifest.existsAsFile())
        return nullptr;
    auto xml = juce::XmlDocument::parse(manifest);
    if (xml == nullptr || !xml->hasTagName("CandombePack"))
        return nullptr;

    std::unique_ptr<CandombePack> pack(new CandombePack());
    pack->root = root;
    pack->packName = xml->getStringAttribute("name", "Candombe");
    pack->full = xml->getStringAttribute("level") == "full";

    for (auto* drum : xml->getChildWithTagNameIterator("Drum"))
    {
        for (auto* hitXml : drum->getChildWithTagNameIterator("Hit"))
        {
            auto hit = std::make_unique<Hit>();
            hit->drum = drum->getStringAttribute("id");
            hit->id = hitXml->getStringAttribute("id");
            hit->label = hitXml->getStringAttribute("label", hit->id);
            hit->note = juce::jlimit(0, 127, hitXml->getIntAttribute("note", 36));
            for (auto* take : hitXml->getChildWithTagNameIterator("Take"))
            {
                auto file = resolve(root, take->getStringAttribute("file"));
                if (auto clip = decode(file))
                    hit->takes.push_back(std::move(clip));
            }
            // Las tomas vienen grabadas a distintas intensidades pero numeradas sin orden:
            // se ordenan por energía (RMS) para que la velocidad MIDI elija de suave a fuerte.
            auto rms = [](const candombe::Clip& k)
            {
                double e = 0.0;
                for (size_t i = 0; i < k.l.size(); ++i) e += (double) k.l[i] * k.l[i] + (double) k.r[i] * k.r[i];
                return k.l.empty() ? 0.0 : e / (double) k.l.size();
            };
            std::stable_sort(hit->takes.begin(), hit->takes.end(),
                             [&](const auto& a, const auto& b) { return rms(*a) < rms(*b); });
            // Cada golpe se normaliza para que su toma más fuerte pique en -10 dBFS (igual que los
            // loops), sin tocar la diferencia entre capas suaves y fuertes.
            float hitPeak = 0.0f;
            for (auto& k : hit->takes)
                for (size_t i = 0; i < k->l.size(); ++i)
                    hitPeak = std::max(hitPeak, std::max(std::fabs(k->l[i]), std::fabs(k->r[i])));
            if (hitPeak > 1.0e-6f)
                for (auto& k : hit->takes)
                {
                    const float g = 0.316f / hitPeak;
                    for (auto& v : k->l) v *= g;
                    for (auto& v : k->r) v *= g;
                }
            if (!hit->takes.empty())
                pack->hitList.push_back(std::move(hit));
        }
    }

    for (auto* tempo : xml->getChildWithTagNameIterator("Tempo"))
    {
        const int bpm = tempo->getIntAttribute("bpm");
        for (auto* loop : tempo->getChildWithTagNameIterator("Loop"))
        {
            const int index = loop->getIntAttribute("index");
            LoopFiles files;
            int found = 0;
            for (auto* lane : loop->getChildWithTagNameIterator("Lane"))
                for (int k = 0; k < packLanes; ++k)
                    if (lane->getStringAttribute("inst") == laneNames[k])
                    {
                        files.lane[(size_t) k] = resolve(root, lane->getStringAttribute("file"));
                        found += files.lane[(size_t) k].existsAsFile() ? 1 : 0;
                    }
            if (bpm > 0 && index > 0 && found > 0)
            {
                pack->loops[{ bpm, index }] = files;
                if (std::find(pack->tempoList.begin(), pack->tempoList.end(), bpm) == pack->tempoList.end())
                    pack->tempoList.push_back(bpm);
                if (std::find(pack->indexList.begin(), pack->indexList.end(), index) == pack->indexList.end())
                    pack->indexList.push_back(index);
            }
        }
    }
    for (int row = 0; row < 3; ++row)
        for (int i = 0; i < (int) pack->hitList.size(); ++i)
            if (pack->hitList[(size_t) i]->drum == drumId(row))
                pack->drumHits[(size_t) row].push_back(i);
    const char* chicoIds[4] = { "palo1", "mano2", "palo3", "palo4" };
    for (int p = 0; p < 4; ++p)
        for (int i : pack->drumHits[0])
            if (pack->hitList[(size_t) i]->id == chicoIds[p])
                pack->chicoByPosition[(size_t) p] = i;

    // Golpes de la lista de cada tambor -> golpes del pack (por id).
    for (int row = 0; row < 3; ++row)
        for (int a = 0; a < candombe::maxArticulations; ++a)
        {
            pack->artHit[(size_t) row][(size_t) a] = pack->artHit4th[(size_t) row][(size_t) a] = -1;
            if (a >= candombe::numArticulations(row))
                continue;
            const auto& art = candombe::articulation(row, a);
            for (int i : pack->drumHits[(size_t) row])
            {
                if (pack->hitList[(size_t) i]->id == art.hitId)
                    pack->artHit[(size_t) row][(size_t) a] = i;
                if (art.hitIdOn4th != nullptr && pack->hitList[(size_t) i]->id == art.hitIdOn4th)
                    pack->artHit4th[(size_t) row][(size_t) a] = i;
            }
        }

    std::sort(pack->tempoList.begin(), pack->tempoList.end());
    std::sort(pack->indexList.begin(), pack->indexList.end());

    if (pack->hitList.empty() && pack->loops.empty())
        return nullptr;
    return pack;
}

std::unique_ptr<CandombePack> CandombePack::findInstalled(const juce::String& userFolder)
{
    juce::Array<juce::File> candidates;
    if (userFolder.isNotEmpty())
        candidates.add(juce::File(userFolder));
    auto env = juce::SystemStats::getEnvironmentVariable("DECIMU_CANDOMBE_PACK", {});
    if (env.isNotEmpty())
        candidates.add(juce::File(env));
    using SL = juce::File::SpecialLocationType;
    candidates.add(juce::File::getSpecialLocation(SL::userDocumentsDirectory).getChildFile("DecimuLabs/Candombe/Full"));
    candidates.add(juce::File::getSpecialLocation(SL::commonApplicationDataDirectory).getChildFile("DecimuLabs/Candombe/Full"));

    // El pack Lite viaja dentro del bundle VST3: <bundle>/Contents/Resources/Lite.
    // El ejecutable está en <bundle>/Contents/x86_64-win/.
    auto exe = juce::File::getSpecialLocation(SL::currentExecutableFile);
    candidates.add(exe.getParentDirectory().getParentDirectory().getChildFile("Resources/Lite"));
    candidates.add(exe.getParentDirectory().getChildFile("Lite"));      // Standalone (build de desarrollo)

    for (auto& c : candidates)
        if (auto pack = open(c))
            return pack;
    return nullptr;
}

int CandombePack::hitForArticulation(int row, int articulation, bool on4th) const
{
    if (row < 0 || row > 2 || articulation < 0 || articulation >= candombe::numArticulations(row))
        return -1;
    const int h4 = artHit4th[(size_t) row][(size_t) articulation];
    if (on4th && h4 >= 0)
        return h4;
    return artHit[(size_t) row][(size_t) articulation];
}

const char* CandombePack::drumId(int row)
{
    return row == 0 ? "chico" : (row == 1 ? "piano" : "repique");
}

CandombePack::Hit* CandombePack::hitForNote(int note)
{
    for (auto& h : hitList)
        if (h->note == note)
            return h.get();
    return nullptr;
}

bool CandombePack::hasLoop(int index) const
{
    return std::find(indexList.begin(), indexList.end(), index) != indexList.end();
}

int CandombePack::closestTempo(double bpm) const
{
    int best = 0;
    double bestDist = 1e9;
    for (int t : tempoList)
    {
        const double d = std::fabs(std::log(std::max(1.0, bpm) / (double) t));
        if (d < bestDist) { bestDist = d; best = t; }
    }
    return best;
}

bool CandombePack::loadLoop(int tempo, int index, std::array<std::unique_ptr<candombe::Clip>, candombe::numLanes>& out) const
{
    auto it = loops.find({ tempo, index });
    if (it == loops.end())
        return false;
    bool any = false;
    for (size_t k = 0; k < candombe::numLanes; ++k)
    {
        out[k] = it->second.lane[k].existsAsFile() ? decode(it->second.lane[k]) : nullptr;
        any = any || out[k] != nullptr;
    }
    return any;
}
