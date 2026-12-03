#pragma once

// Presets de fábrica (pulida de la v0.2). Valores "reales" (%, dB, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver shared/Source/DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> factoryPresets()
{
    using namespace ParamIDs;
    return {
        { "Sutil", { { magnitude, 50.0f } } },
        { "Vinilo viejo", { { noiseType, 0.0f }, { noiseAmt, 35.0f }, { wobAmt, 20.0f }, { disAmt, 20.0f }, { disType, 0.0f }, { digOn, 0.0f }, { spaceAmt, 15.0f }, { magAmt, 20.0f }, { eqHigh, 9000.0f }, { eqLow, 60.0f } } },
        { "Cassette", { { noiseType, 1.0f }, { noiseAmt, 30.0f }, { wobAmt, 45.0f }, { wobBalance, 40.0f }, { disAmt, 30.0f }, { disType, 1.0f }, { digOn, 0.0f }, { magAmt, 45.0f }, { magDropouts, 30.0f }, { eqHigh, 7000.0f }, { spaceAmt, 10.0f } } },
        { "VHS", { { noiseType, 4.0f }, { noiseAmt, 35.0f }, { wobAmt, 55.0f }, { magAmt, 50.0f }, { digAmt, 25.0f }, { eqHigh, 6000.0f }, { spaceAmt, 20.0f } } },
        { "Lo-fi digital", { { noiseType, 3.0f }, { noiseAmt, 15.0f }, { wobOn, 0.0f }, { digAmt, 60.0f }, { digBalance, 60.0f }, { disAmt, 15.0f }, { magOn, 0.0f }, { spaceAmt, 15.0f } } },
        { "Radio AM", { { eqLow, 300.0f }, { eqHigh, 3500.0f }, { noiseType, 3.0f }, { noiseAmt, 25.0f }, { disAmt, 40.0f }, { disType, 2.0f }, { digOn, 0.0f }, { wobAmt, 10.0f }, { magOn, 0.0f }, { spaceOn, 0.0f } } },
    };
}
