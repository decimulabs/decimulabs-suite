#pragma once

// Presets de fábrica (pulida de la v0.2). Valores "reales" (%, dB, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver shared/Source/DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> factoryPresets()
{
    using namespace ParamIDs;
    return {
        { "Bajo bajo el bombo", { { amount, 70.0f }, { attack, 5.0f }, { release, 120.0f }, { lowFreq, 20.0f }, { highFreq, 300.0f } } },
        { "Música bajo la voz", { { amount, 50.0f }, { attack, 10.0f }, { release, 200.0f }, { lowFreq, 300.0f }, { highFreq, 6000.0f }, { smooth, 40.0f } } },
        { "Guitarras bajo la voz", { { amount, 60.0f }, { attack, 8.0f }, { release, 150.0f }, { lowFreq, 500.0f }, { highFreq, 5000.0f } } },
        { "Suave", { { amount, 35.0f }, { smooth, 50.0f } } },
    };
}
