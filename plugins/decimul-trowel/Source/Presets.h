#pragma once

// Presets de fábrica (pulida de la v0.2). Valores "reales" (%, dB, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver shared/Source/DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> factoryPresets()
{
    using namespace ParamIDs;
    return {
        { "Voz cantada", { { target, -18.0f }, { range, 6.0f }, { speed, 45.0f }, { floorLevel, -45.0f } } },
        { "Locución / podcast", { { target, -18.0f }, { range, 9.0f }, { speed, 60.0f }, { floorLevel, -40.0f } } },
        { "Toma muy despareja", { { target, -18.0f }, { range, 12.0f }, { speed, 65.0f }, { floorLevel, -45.0f } } },
        { "Sigue a la música", { { sidechain, 1.0f }, { offset, 2.0f }, { range, 6.0f }, { speed, 40.0f } } },
    };
}
