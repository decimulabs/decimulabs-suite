#pragma once

// Presets de fábrica (pulida de la v0.2). Valores "reales" (%, dB, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver shared/Source/DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> factoryPresets()
{
    using namespace ParamIDs;
    return {
        { "Voz áspera", { { depth, 40.0f }, { sharpness, 60.0f }, { sensitivity, 50.0f }, { lowFocus, 300.0f }, { highFocus, 9000.0f } } },
        { "Guitarra con ring", { { depth, 50.0f }, { sharpness, 70.0f }, { sensitivity, 55.0f }, { lowFocus, 200.0f }, { highFocus, 6000.0f } } },
        { "Platillos", { { depth, 45.0f }, { sharpness, 50.0f }, { sensitivity, 50.0f }, { lowFocus, 2000.0f }, { highFocus, 16000.0f } } },
        { "Mix suave", { { depth, 25.0f }, { sharpness, 40.0f }, { sensitivity, 40.0f }, { mix, 80.0f } } },
    };
}
