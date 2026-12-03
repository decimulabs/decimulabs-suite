#pragma once

// Presets de fábrica (pulida de la v0.2). Valores "reales" (%, dB, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver shared/Source/DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> factoryPresets()
{
    using namespace ParamIDs;
    return {
        { "Voz doble", { { detune, 10.0f }, { delay, 14.0f }, { offset, 4.0f }, { spread, 55.0f }, { mix, 45.0f } } },
        { "Coros anchos", { { detune, 18.0f }, { delay, 20.0f }, { offset, 8.0f }, { spread, 85.0f }, { mix, 55.0f }, { space, 30.0f } } },
        { "Sutil", { { detune, 6.0f }, { delay, 10.0f }, { offset, 2.0f }, { spread, 40.0f }, { mix, 30.0f } } },
        { "Guitarra ancha", { { detune, 8.0f }, { delay, 18.0f }, { offset, 6.0f }, { spread, 90.0f }, { mix, 50.0f }, { mode, 0.0f } } },
    };
}
