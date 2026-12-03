#pragma once

// Presets de fábrica (pulida de la v0.2). Valores "reales" (%, dB, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver shared/Source/DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> factoryPresets()
{
    using namespace ParamIDs;
    return {
        { "Voz grave", { { essFreq, 5500.0f }, { essThresh, -32.0f }, { essAmount, 8.0f }, { popFreq, 100.0f }, { popThresh, -28.0f }, { popAmount, 10.0f } } },
        { "Voz aguda", { { essFreq, 7500.0f }, { essThresh, -32.0f }, { essAmount, 9.0f }, { popFreq, 140.0f }, { popThresh, -28.0f }, { popAmount, 10.0f } } },
        { "Podcast", { { essFreq, 6000.0f }, { essThresh, -34.0f }, { essAmount, 10.0f }, { essWide, 1.0f }, { popThresh, -30.0f }, { popAmount, 14.0f } } },
        { "Solo de-esser", { { popOn, 0.0f }, { essAmount, 10.0f } } },
        { "Solo golpes (p, b)", { { essOn, 0.0f }, { popAmount, 14.0f } } },
    };
}
