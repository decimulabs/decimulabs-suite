#pragma once

// Presets de fábrica (pulida de la v0.2). Valores "reales" (%, dB, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver shared/Source/DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> factoryPresets()
{
    using namespace ParamIDs;
    return {
        { "Pegamento de mix", { { threshold, -18.0f }, { ratio, 2.0f }, { attack, 30.0f }, { autoRelease, 1.0f }, { knee, 6.0f }, { autoMakeup, 1.0f }, { scHp, 90.0f } } },
        { "Bus de batería", { { threshold, -20.0f }, { ratio, 4.0f }, { attack, 10.0f }, { release, 150.0f }, { knee, 3.0f }, { autoMakeup, 1.0f }, { mix, 70.0f } } },
        { "Paralela fuerte", { { threshold, -30.0f }, { ratio, 10.0f }, { attack, 1.0f }, { release, 100.0f }, { knee, 0.0f }, { autoMakeup, 1.0f }, { mix, 40.0f } } },
        { "Master suave", { { threshold, -12.0f }, { ratio, 1.5f }, { attack, 30.0f }, { autoRelease, 1.0f }, { knee, 10.0f }, { autoMakeup, 1.0f }, { rms, 1.0f }, { scHp, 120.0f } } },
    };
}
