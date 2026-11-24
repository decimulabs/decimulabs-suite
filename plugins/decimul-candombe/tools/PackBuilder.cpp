// Convierte los WAV originales del pack de tambores a FLAC (sin pérdida) y arma el
// manifest.xml que lee el plugin.
//
// Uso: CandombePackBuilder.exe <carpeta con los WAV> <carpeta de salida> <lite|full>
//
// Entrada (la carpeta del pack tal como llegó):
//   ONE SHOTS/<TAMBOR>/<golpe>/1.wav..4.wav
//   SAMPLES <bpm> BPM/<TAMBOR>/<NN>.wav            (CHICO, PIANO, REPIQUE y CUERDA)
// La pista CUERDA no se incluye en el plugin: es la suma de las otras tres.
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace
{
    struct HitDef { const char* drum; const char* folder; const char* id; const char* label; int note; bool inLite; };

    // Las notas quedan agrupadas por tambor: chico 36-40, piano 42-48, repique 50-53.
    const HitDef hitDefs[] = {
        { "chico",   "Palo (primer semicorchea)",  "palo1",         "Palo 1",           36, true  },
        { "chico",   "Mano (segunda semicorchea)", "mano2",         "Mano 2",           37, true  },
        { "chico",   "Palo (tercer semicorchea)",  "palo3",         "Palo 3",           38, false },
        { "chico",   "palo (cuarta semicorchea)",  "palo4",         "Palo 4",           39, false },
        { "chico",   "Madera",                     "madera",        "Madera",           40, false },
        { "piano",   "Palo tono",                  "palotono",      "Palo tono",        42, true  },
        { "piano",   "Mano tono",                  "manotono",      "Mano tono",        43, false },
        { "piano",   "Palo muted",                 "palomuted",     "Palo muted",       44, false },
        { "piano",   "Palo y Mano muted",          "palomanomuted", "Palo+Mano muted",  45, true  },
        { "piano",   "Palo traqueteo",             "palotraq",      "Palo traqueteo",   46, false },
        { "piano",   "Mano traqueteo",             "manotraq",      "Mano traqueteo",   47, false },
        { "piano",   "Madera",                     "madera",        "Madera",           48, false },
        { "repique", "Palo",                       "palo",          "Palo",             50, true  },
        { "repique", "Mano",                       "mano",          "Mano",             51, true  },
        { "repique", "Prr",                        "prr",           "Prr",              52, false },
        { "repique", "Madera",                     "madera",        "Madera",           53, false },
    };

    const char* laneFolders[3] = { "CHICO", "PIANO", "REPIQUE" };
    const char* laneIds[3]     = { "chico", "piano", "repique" };

    juce::File findChildNoCase(const juce::File& dir, const juce::String& name)
    {
        for (auto& f : dir.findChildFiles(juce::File::findFilesAndDirectories, false))
            if (f.getFileName().trim().equalsIgnoreCase(name.trim()))
                return f;
        return {};
    }

    // Si se pasa bpm, un loop que dura N compases y medio (el 01 trae medio compás de levare
    // al principio) se recorta desde adelante para que arranque en el 1.
    bool convert(juce::AudioFormatManager& fm, const juce::File& wav, const juce::File& flac, int bpm = 0)
    {
        std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(wav));
        if (reader == nullptr)
        {
            std::printf("  no se pudo leer %s\n", wav.getFullPathName().toRawUTF8());
            return false;
        }
        flac.getParentDirectory().createDirectory();
        flac.deleteFile();
        auto stream = std::make_unique<juce::FileOutputStream>(flac);
        if (!stream->openedOk())
            return false;

        juce::FlacAudioFormat flacFormat;
        std::unique_ptr<juce::AudioFormatWriter> writer(flacFormat.createWriterFor(
            stream.get(), reader->sampleRate, reader->numChannels, 24, {}, 5));
        if (writer == nullptr)
            return false;
        stream.release();       // el writer es el dueño del stream
        juce::int64 start = 0;
        if (bpm > 0)
        {
            const double bar = reader->sampleRate * 240.0 / bpm;
            const double bars = (double) reader->lengthInSamples / bar;
            const double frac = bars - std::floor(bars);
            if (std::abs(frac - 0.5) < 0.05)
            {
                start = (juce::int64) std::llround(bar * frac);
                std::printf("  %s: recorto %.2f s de levare\n", wav.getFullPathName().toRawUTF8(), start / reader->sampleRate);
            }
        }
        return writer->writeFromAudioReader(*reader, start, reader->lengthInSamples - start);
    }
}

int main(int argc, char** argv)
{
    if (argc < 4)
    {
        std::printf("Uso: CandombePackBuilder <carpeta WAV> <salida> <lite|full>\n");
        return 2;
    }
    const juce::File src(argv[1]), out(argv[2]);
    const bool lite = juce::String(argv[3]) == "lite";

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    auto manifest = std::make_unique<juce::XmlElement>("CandombePack");
    manifest->setAttribute("name", lite ? "Candombe Lite" : "Candombe Full");
    manifest->setAttribute("level", lite ? "lite" : "full");
    manifest->setAttribute("version", 1);

    int files = 0, failed = 0;
    juce::int64 bytesIn = 0, bytesOut = 0;

    // ---- golpes
    auto oneShots = findChildNoCase(src, "ONE SHOTS");
    juce::String currentDrum;
    juce::XmlElement* drumXml = nullptr;
    for (auto& d : hitDefs)
    {
        if (lite && !d.inLite)
            continue;
        auto folder = findChildNoCase(findChildNoCase(oneShots, juce::String(d.drum).toUpperCase()), d.folder);
        if (!folder.isDirectory())
        {
            std::printf("falta el golpe %s / %s\n", d.drum, d.folder);
            ++failed;
            continue;
        }
        if (currentDrum != d.drum)
        {
            drumXml = manifest->createNewChildElement("Drum");
            drumXml->setAttribute("id", d.drum);
            currentDrum = d.drum;
        }
        auto* hit = drumXml->createNewChildElement("Hit");
        hit->setAttribute("id", d.id);
        hit->setAttribute("label", d.label);
        hit->setAttribute("note", d.note);
        for (int take = 1; take <= 8; ++take)
        {
            auto wav = folder.getChildFile(juce::String(take) + ".wav");
            if (!wav.existsAsFile())
                break;
            const juce::String rel = juce::String("oneshots/") + d.drum + "/" + d.id + "/" + juce::String(take) + ".flac";
            if (convert(fm, wav, out.getChildFile(rel)))
            {
                hit->createNewChildElement("Take")->setAttribute("file", rel);
                bytesIn += wav.getSize();
                bytesOut += out.getChildFile(rel).getSize();
                ++files;
            }
            else
                ++failed;
        }
    }

    // ---- loops
    for (auto& tempoDir : src.findChildFiles(juce::File::findDirectories, false))
    {
        const auto name = tempoDir.getFileName();
        if (!name.startsWithIgnoreCase("SAMPLES"))
            continue;
        const int bpm = name.retainCharacters("0123456789").getIntValue();
        if (bpm <= 0 || (lite && bpm != 100))
            continue;
        auto* tempoXml = manifest->createNewChildElement("Tempo");
        tempoXml->setAttribute("bpm", bpm);

        // La Lite lleva sólo los loops que usan los 10 botones (ver LoopSlots.h).
        const int liteLoops[] = { 1, 2, 3, 5, 6, 7, 8, 9, 10, 11 };
        for (int index = 1; index <= 17; ++index)
        {
            if (lite && std::find(std::begin(liteLoops), std::end(liteLoops), index) == std::end(liteLoops))
                continue;
            const juce::String nn = juce::String(index).paddedLeft('0', 2);
            auto* loopXml = tempoXml->createNewChildElement("Loop");
            loopXml->setAttribute("index", index);
            for (int k = 0; k < 3; ++k)
            {
                auto wav = findChildNoCase(tempoDir, laneFolders[k]).getChildFile(nn + ".wav");
                if (!wav.existsAsFile())
                    continue;
                const juce::String rel = "loops/" + juce::String(bpm) + "/" + laneIds[k] + "/" + nn + ".flac";
                if (convert(fm, wav, out.getChildFile(rel), index == 1 ? bpm : 0))   // sólo el 01 trae levare (Nicolás)
                {
                    auto* lane = loopXml->createNewChildElement("Lane");
                    lane->setAttribute("inst", laneIds[k]);
                    lane->setAttribute("file", rel);
                    bytesIn += wav.getSize();
                    bytesOut += out.getChildFile(rel).getSize();
                    ++files;
                }
                else
                    ++failed;
            }
        }
    }

    out.getChildFile("manifest.xml").replaceWithText(manifest->toString());
    std::printf("%s: %d archivos, %.1f MB de WAV -> %.1f MB de FLAC, %d con error\n",
                lite ? "Lite" : "Full", files, bytesIn / 1048576.0, bytesOut / 1048576.0, failed);
    return failed == 0 ? 0 : 1;
}
