#pragma once

// Presets de fábrica (pulida de la v0.2). Valores "reales" (%, dB, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver shared/Source/DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> factoryPresets()
{
    using namespace ParamIDs;
    return {
        { "Bombeo clásico", { { depth, 100.0f }, { smooth, 3.0f } } },
        { "Suave", { { depth, 50.0f }, { smooth, 10.0f } } },
        { "Solo graves", { { depth, 100.0f }, { band, 1.0f }, { crossover, 150.0f } } },
        { "Estéreo que se mueve", { { depth, 80.0f }, { spread, 30.0f } } },
    };
}
