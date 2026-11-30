#pragma once

// Presets de fábrica de Acoustic (v1.0). Valores "reales" (dB, %, Hz, índice de los selectores);
// lo que no figura vuelve a su valor de fábrica. Ver DecimuPresetBar.h.

#include "PluginProcessor.h"
#include <DecimuPresetBar.h>

inline std::vector<DecimuPreset> acousticPresets()
{
    using namespace ParamIDs;
    return {
        { "Voz pop", { { lowGain, -2.0f }, { lowMode, 0.0f }, { midGain, -2.0f }, { midFreq, 350.0f }, { highGain, 3.0f }, { highMode, 1.0f },
                       { deEss, 40.0f }, { compAmount, 55.0f }, { compMode, 1.0f },
                       { spaceAMix, 35.0f }, { spaceAType, 1.0f }, { spaceAPreDelay, 40.0f }, { echoMix, 25.0f }, { echoDivision, 1.0f }, { echoFeedback, 25.0f } } },
        { "Voz íntima", { { lowGain, 1.0f }, { midGain, -1.5f }, { midFreq, 300.0f }, { highGain, 2.0f }, { highMode, 0.0f },
                          { deEss, 30.0f }, { compAmount, 45.0f }, { compMode, 0.0f }, { spaceAMix, 30.0f }, { spaceAType, 0.0f }, { spaceAPreDelay, 20.0f } } },
        { "Voz rock", { { midGain, 2.0f }, { midFreq, 2500.0f }, { highGain, 2.0f }, { highMode, 2.0f }, { deEss, 45.0f },
                        { compAmount, 75.0f }, { compMode, 2.0f }, { spaceBMix, 30.0f }, { spaceBType, 0.0f }, { echoMix, 30.0f }, { echoDivision, 0.0f }, { echoFeedback, 15.0f } } },
        { "Podcast / locución", { { lowGain, -1.0f }, { lowMode, 1.0f }, { midGain, -2.0f }, { midFreq, 300.0f }, { highGain, 1.5f }, { highMode, 1.0f },
                                  { deEss, 45.0f }, { compAmount, 70.0f }, { compMode, 1.0f } } },
        { "Acústica limpia", { { lowGain, -3.0f }, { lowMode, 2.0f }, { highGain, 2.5f }, { highMode, 0.0f }, { compAmount, 35.0f }, { compMode, 0.0f },
                               { spaceAMix, 35.0f }, { spaceAType, 0.0f } } },
        { "Acústica con aire", { { lowGain, -2.0f }, { lowMode, 2.0f }, { highGain, 3.0f }, { highMode, 1.0f }, { compAmount, 40.0f },
                                 { spaceBMix, 45.0f }, { spaceBType, 1.0f }, { spaceBPreDelay, 30.0f }, { echoMix, 25.0f }, { echoDivision, 2.0f }, { echoFeedback, 30.0f } } },
        { "Coros", { { lowGain, -4.0f }, { lowMode, 2.0f }, { highGain, 3.0f }, { highMode, 2.0f }, { deEss, 50.0f }, { compAmount, 60.0f },
                     { spaceBMix, 45.0f }, { spaceBType, 1.0f } } },
    };
}
