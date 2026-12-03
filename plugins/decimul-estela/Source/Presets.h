#pragma once

// Presets de fábrica (pulida de la v0.2). Valores "reales" (%, dB, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver shared/Source/DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> factoryPresets()
{
    using namespace ParamIDs;
    return {
        { "Voz: corchea con puntillo", { { division, 5.0f }, { feedback, 35.0f }, { duck, 70.0f }, { mix, 55.0f }, { highCut, 5000.0f }, { lowCut, 200.0f } } },
        { "Slapback", { { sync, 0.0f }, { timeMs, 110.0f }, { feedback, 10.0f }, { duck, 40.0f }, { mix, 50.0f } } },
        { "Ping-pong", { { division, 4.0f }, { pingPong, 1.0f }, { feedback, 45.0f }, { duck, 60.0f }, { mix, 55.0f } } },
        { "Cinta", { { division, 1.0f }, { feedback, 50.0f }, { wobble, 45.0f }, { highCut, 3500.0f }, { duck, 60.0f }, { mix, 55.0f } } },
        { "Ambiente largo", { { division, 0.0f }, { feedback, 65.0f }, { duck, 80.0f }, { mix, 59.0f }, { highCut, 4000.0f } } },
    };
}
