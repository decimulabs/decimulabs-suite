#pragma once

// Presets de fábrica de Guitars (v1.0). Valores "reales" (dB, %, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> guitarsPresets()
{
    using namespace ParamIDs;
    return {
        { "Limpia", { { gateAmount, 20.0f }, { compAmount, 40.0f }, { compMode, 0.0f }, { driveEnabled, 0.0f }, { toneTilt, 1.0f },
                      { cabEnabled, 1.0f }, { cabMode, 0.0f }, { modAmount, 45.0f }, { modMode, 0.0f }, { modRate, 0.8f },
                      { spaceAmount, 40.0f }, { spaceMode, 0.0f } } },
        { "Crunch", { { gateAmount, 30.0f }, { compAmount, 20.0f }, { driveAmount, 45.0f }, { driveMode, 0.0f }, { driveTight, 30.0f },
                      { toneTilt, 1.0f }, { toneMidFreq, 900.0f }, { cabEnabled, 1.0f }, { cabMode, 0.0f }, { spaceAmount, 35.0f } } },
        { "Lead", { { gateAmount, 35.0f }, { compAmount, 35.0f }, { compMode, 1.0f }, { driveAmount, 70.0f }, { driveMode, 0.0f }, { driveTight, 45.0f },
                    { toneTilt, 2.0f }, { toneMode, 2.0f }, { toneMidFreq, 1200.0f }, { cabEnabled, 1.0f }, { cabMode, 1.0f },
                    { echoAmount, 45.0f }, { echoDivision, 1.0f }, { echoFeedback, 35.0f }, { spaceAmount, 40.0f }, { spaceMode, 2.0f } } },
        { "Rítmica pesada", { { gateAmount, 50.0f }, { gateMode, 0.0f }, { driveAmount, 80.0f }, { driveMode, 0.0f }, { driveTight, 70.0f },
                              { toneTilt, -2.0f }, { toneMode, 0.0f }, { cabEnabled, 1.0f }, { cabMode, 1.0f }, { spaceAmount, 25.0f } } },
        { "Fuzz", { { gateAmount, 25.0f }, { driveAmount, 75.0f }, { driveMode, 1.0f }, { driveTight, 10.0f }, { cabEnabled, 1.0f }, { cabMode, 3.0f },
                    { spaceAmount, 35.0f } } },
        { "Ambient", { { compAmount, 45.0f }, { compMode, 1.0f }, { driveEnabled, 0.0f }, { cabEnabled, 1.0f }, { cabMode, 4.0f },
                       { modAmount, 55.0f }, { modMode, 0.0f }, { modRate, 0.4f }, { spaceAmount, 65.0f }, { spaceMode, 2.0f }, { spacePreDelay, 60.0f },
                       { echoAmount, 50.0f }, { echoDivision, 2.0f }, { echoFeedback, 50.0f } } },
        { "Surf", { { driveAmount, 15.0f }, { driveMode, 2.0f }, { cabEnabled, 1.0f }, { cabMode, 4.0f }, { toneTilt, 2.0f },
                    { spaceAmount, 60.0f }, { spaceMode, 1.0f }, { echoAmount, 35.0f }, { echoDivision, 0.0f }, { echoFeedback, 15.0f } } },
    };
}
