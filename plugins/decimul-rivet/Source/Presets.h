#pragma once

// Presets de fábrica (pulida de la v0.2). Valores "reales" (%, dB, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver shared/Source/DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> factoryPresets()
{
    using namespace ParamIDs;
    return {
        { "Placa de voz", { { mode, 0.0f }, { decay, 40.0f }, { predelay, 30.0f }, { size, 50.0f }, { tone, 55.0f }, { mix, 25.0f } } },
        { "Placa de redoblante", { { mode, 0.0f }, { decay, 30.0f }, { predelay, 5.0f }, { size, 35.0f }, { tone, 70.0f }, { mix, 30.0f } } },
        { "Resorte de guitarra", { { mode, 1.0f }, { decay, 45.0f }, { size, 50.0f }, { character, 50.0f }, { tone, 50.0f }, { mix, 30.0f } } },
        { "Surf", { { mode, 1.0f }, { decay, 60.0f }, { size, 35.0f }, { character, 80.0f }, { tone, 65.0f }, { mix, 40.0f } } },
        { "Dub", { { mode, 1.0f }, { decay, 75.0f }, { size, 70.0f }, { character, 70.0f }, { tone, 40.0f }, { lowCut, 200.0f }, { mix, 45.0f } } },
    };
}
