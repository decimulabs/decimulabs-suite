#pragma once

// Presets de fábrica (pulida de la v0.2). Valores "reales" (%, dB, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver shared/Source/DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> factoryPresets()
{
    using namespace ParamIDs;
    return {
        { "Bombo con pegada", { { attack, 50.0f }, { sustain, -20.0f }, { speed, 60.0f } } },
        { "Redoblante seco", { { attack, 35.0f }, { sustain, -45.0f }, { speed, 70.0f } } },
        { "Batería con aire", { { attack, 10.0f }, { sustain, 40.0f }, { speed, 40.0f } } },
        { "Bajo con punch", { { attack, 30.0f }, { sustain, 0.0f }, { speed, 50.0f } } },
        { "Acústica suave", { { attack, -30.0f }, { sustain, 10.0f }, { speed, 50.0f } } },
    };
}
