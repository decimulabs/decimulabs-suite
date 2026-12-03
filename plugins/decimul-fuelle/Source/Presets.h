#pragma once

// Presets de fábrica (pulida de la v0.2). Valores "reales" (%, dB, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver shared/Source/DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> factoryPresets()
{
    using namespace ParamIDs;
    return {
        { "Voz: sala que se corre", { { size, 55.0f }, { damping, 45.0f }, { predelay, 30.0f }, { duck, 70.0f }, { mix, 55.0f } } },
        { "Hall grande", { { size, 90.0f }, { damping, 35.0f }, { predelay, 40.0f }, { duck, 75.0f }, { mix, 59.0f } } },
        { "Batería", { { size, 40.0f }, { damping, 55.0f }, { predelay, 10.0f }, { lowCut, 300.0f }, { duck, 50.0f }, { mix, 50.0f } } },
        { "Guitarra limpia", { { size, 70.0f }, { damping, 40.0f }, { predelay, 25.0f }, { duck, 60.0f }, { mix, 55.0f } } },
    };
}
