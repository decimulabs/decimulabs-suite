#pragma once

/**
    Golpes que ofrece cada tambor en el secuenciador y en el menú SOUND, como los pidió
    Nicolás Marini (quien grabó el pack). Cada uno apunta a un golpe del pack (por su id en
    el manifest) y puede tocarse más suave (escala la intensidad, así elige las capas más
    bajas). Sin JUCE: lo usan el motor, la UI y los tests.
*/
namespace candombe
{
    struct Articulation
    {
        const char* label;
        const char* shortLabel;     // lo que se escribe dentro del paso del secuenciador
        const char* hitId;          // id del golpe en el manifest
        const char* hitIdOn4th;     // chico: en la 4ª semicorchea se usa este (o nullptr)
        float velocityScale;        // 1 = tal cual; menos = "suave"
    };

    constexpr int maxArticulations = 8;

    inline int numArticulations(int row)
    {
        return row == 0 ? 4 : (row == 1 ? 6 : 6);
    }

    /** row: 0 = chico, 1 = piano, 2 = repique. */
    inline const Articulation& articulation(int row, int index)
    {
        static const Articulation chico[] = {
            { "PALO SUAVE", "PS", "palo3",  nullptr,  1.0f },   // el palo más bajo (3ª semicorchea)
            { "PALO",       "P", "palo1",  "palo4",  1.0f },
            { "MANO",       "M", "mano2",  nullptr,  1.0f },
            { "MADERA",     "MAD", "madera", nullptr,  1.0f },
        };
        static const Articulation piano[] = {
            { "PALO",         "P", "palotono",      nullptr, 1.0f },
            { "PALO MUTE",    "PMU", "palomuted",     nullptr, 1.0f },
            { "PALO Y MANO",  "P+M", "palomanomuted", nullptr, 1.0f },
            { "MANO TONO",    "MT", "manotono",      nullptr, 1.0f },
            { "MANO MUTE",    "MMU", "manotraq",      nullptr, 1.0f },   // el pack no trae "mano muted": se usa mano traqueteo
            { "MADERA",       "MAD", "madera",        nullptr, 1.0f },
        };
        static const Articulation repique[] = {
            { "PALO SUAVE", "PS", "palo",   nullptr, 0.45f },
            { "PALO",       "P", "palo",   nullptr, 1.0f },
            { "MANO SUAVE", "MS", "mano",   nullptr, 0.45f },
            { "MANO",       "M", "mano",   nullptr, 1.0f },
            { "PRRR",       "PRR", "prr",    nullptr, 1.0f },
            { "MADERA",     "MAD", "madera", nullptr, 1.0f },
        };
        const int n = numArticulations(row);
        index = index < 0 ? 0 : (index >= n ? n - 1 : index);
        return row == 0 ? chico[index] : (row == 1 ? piano[index] : repique[index]);
    }

    /** Chico "automático": qué golpe va en cada semicorchea del pulso (palo, mano, palo suave, palo). */
    inline int chicoAutoArticulation(int sixteenth)
    {
        static const int byPos[4] = { 1, 2, 0, 1 };
        return byPos[sixteenth & 3];
    }

    /** Golpe por defecto de cada tambor (índice en su lista). */
    inline int defaultArticulation(int row) { return row == 1 ? 0 : 1; }     // chico y repique: palo; piano: palo
}
