#pragma once

// Presets de fábrica (pulida de la v0.2). Valores "reales" (%, dB, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver shared/Source/DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> factoryPresets()
{
    using namespace ParamIDs;
    return {
        { "Afinado suave", { { feedback, 70.0f }, { damping, 40.0f }, { mix, 35.0f } } },
        { "Acorde mayor", { { chord, 2.0f }, { feedback, 85.0f }, { damping, 30.0f }, { mix, 50.0f } } },
        { "Acorde menor", { { chord, 3.0f }, { feedback, 85.0f }, { damping, 30.0f }, { mix, 50.0f } } },
        { "Flanger", { { feedback, 60.0f }, { lfoDepth, 40.0f }, { lfoRate, 0.3f }, { mix, 50.0f } } },
        { "Metálico", { { feedback, -90.0f }, { damping, 10.0f }, { mix, 60.0f } } },
    };
}
