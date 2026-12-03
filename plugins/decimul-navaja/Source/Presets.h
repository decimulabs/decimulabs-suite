#pragma once

// Presets de fábrica (pulida de la v0.2). Valores "reales" (%, dB, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver shared/Source/DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> factoryPresets()
{
    using namespace ParamIDs;
    return {
        { "Graves al centro", { { bassMono, 1.0f }, { bassHz, 120.0f } } },
        { "Más ancho", { { width, 140.0f }, { bassMono, 1.0f }, { bassHz, 100.0f } } },
        { "Mono (chequeo)", { { mono, 1.0f } } },
        { "Arreglar fase de L", { { invertL, 1.0f } } },
    };
}
