#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <map>
#include <memory>
#include <vector>
#include "CandombeEngine.h"
#include "Articulations.h"

/**
    Pack de samples de Candombe: golpes (one shots) y loops en FLAC, descritos por un
    `manifest.xml` (lo arma `tools/PackBuilder.cpp` a partir de los WAV originales).

    - Los golpes se decodifican enteros al abrir el pack (son chicos).
    - Los loops no: sólo se anota qué archivos hay; `loadLoop()` decodifica las tres pistas
      de un loop cuando hace falta (en un hilo de fondo).
*/
class CandombePack
{
public:
    enum Lane { chico = 0, piano = 1, repique = 2 };

    struct Hit
    {
        juce::String drum;      // "chico" | "piano" | "repique"
        juce::String id;
        juce::String label;
        int note = 36;          // nota MIDI que lo dispara
        std::vector<std::unique_ptr<candombe::Clip>> takes;   // capas de velocidad, de la más suave a la más fuerte

        /** La toma que corresponde a una velocidad 0..1 (más fuerte = capa más alta). */
        const candombe::Clip* takeForVelocity(float velocity01) const
        {
            if (takes.empty()) return nullptr;
            const int n = (int) takes.size();
            const int i = juce::jlimit(0, n - 1, (int) (velocity01 * (float) n));
            return takes[(size_t) i].get();
        }
    };

    struct LoopFiles
    {
        std::array<juce::File, candombe::numLanes> lane;
    };

    /** Abre la carpeta de un pack (debe tener manifest.xml). Nulo si no es válido. */
    static std::unique_ptr<CandombePack> open(const juce::File& root);

    /** Dónde buscar un pack instalado: en orden, la carpeta que eligió el usuario, la variable
        DECIMU_CANDOMBE_PACK, el pack completo ("Full") en Documentos y en ProgramData, y el
        pack Lite que viaja dentro del plugin. */
    static std::unique_ptr<CandombePack> findInstalled(const juce::String& userFolder = {});

    const juce::String& name() const { return packName; }
    bool isFull() const { return full; }
    const juce::File& rootFolder() const { return root; }

    std::vector<std::unique_ptr<Hit>>& hits() { return hitList; }
    const std::vector<std::unique_ptr<Hit>>& hits() const { return hitList; }
    Hit* hitForNote(int note);

    /** Índices (en hits()) de los golpes de un tambor: 0 = chico, 1 = piano, 2 = repique. */
    const std::vector<int>& hitsOfDrum(int row) const { return drumHits[(size_t) juce::jlimit(0, 2, row)]; }
    /** Para el chico: golpe que corresponde a cada semicorchea del pulso (palo, mano, palo, palo); -1 si falta. */
    int chicoHitForPosition(int sixteenth) const { return chicoByPosition[(size_t) (sixteenth & 3)]; }
    static const char* drumId(int row);

    /** Golpe del pack (índice en hits()) para un golpe de la lista del tambor (Articulations.h);
        -1 si este pack no lo trae (p. ej. la Lite). `on4th`: el paso cae en la 4ª semicorchea. */
    int hitForArticulation(int row, int articulation, bool on4th = false) const;
    bool hasArticulation(int row, int articulation) const { return hitForArticulation(row, articulation) >= 0; }

    /** Tempos de origen disponibles (BPM) y números de loop disponibles. */
    const std::vector<int>& tempos() const { return tempoList; }
    const std::vector<int>& loopIndices() const { return indexList; }
    bool hasLoop(int index) const;
    int maxLoopIndex() const { return indexList.empty() ? 0 : indexList.back(); }

    /** El tempo de origen más cercano (en escala logarítmica) a `bpm`. */
    int closestTempo(double bpm) const;

    /** Decodifica las pistas del loop. Devuelve false si falta el tempo o el número. */
    bool loadLoop(int tempo, int index, std::array<std::unique_ptr<candombe::Clip>, candombe::numLanes>& out) const;

    static std::unique_ptr<candombe::Clip> decode(const juce::File& file);

private:
    CandombePack() = default;

    juce::File root;
    juce::String packName;
    bool full = false;
    std::vector<std::unique_ptr<Hit>> hitList;
    std::map<std::pair<int, int>, LoopFiles> loops;    // (tempo, índice) -> archivos
    std::vector<int> tempoList, indexList;
    std::array<std::vector<int>, 3> drumHits;
    std::array<int, 4> chicoByPosition { -1, -1, -1, -1 };
    std::array<std::array<int, candombe::maxArticulations>, 3> artHit {}, artHit4th {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CandombePack)
};
