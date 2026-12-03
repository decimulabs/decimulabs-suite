#pragma once

// Presets de fábrica (pulida de la v0.2). Valores "reales" (%, dB, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver shared/Source/DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> factoryPresets()
{
    using namespace ParamIDs;
    return {
        { "Bus de batería", { { drive(0), 10.0f }, { type(0), 1.0f }, { drive(1), 8.0f }, { drive(2), 6.0f }, { type(2), 2.0f } } },
        { "Bajo con cuerpo", { { drive(0), 12.0f }, { type(0), 1.0f }, { drive(1), 10.0f }, { type(1), 0.0f }, { drive(2), 0.0f }, { lowXover, 150.0f }, { highXover, 2500.0f } } },
        { "Voz con presencia", { { drive(0), 0.0f }, { drive(1), 8.0f }, { type(1), 1.0f }, { drive(2), 6.0f }, { type(2), 0.0f }, { lowXover, 250.0f }, { highXover, 4000.0f } } },
        { "Master cálido", { { drive(0), 5.0f }, { drive(1), 3.0f }, { drive(2), 2.0f }, { mix, 60.0f } } },
        { "Sucio", { { drive(0), 18.0f }, { type(0), 2.0f }, { drive(1), 20.0f }, { type(1), 2.0f }, { drive(2), 16.0f }, { type(2), 2.0f } } },
    };
}
