#pragma once

#include <DecimuLookAndFeel.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <array>

/**
    Pantalla de Trowel: arriba el nivel de la voz que entra (gris) y el que sale (línea de color), la meta
    (punteada) y FLOOR (rojo tenue); abajo la curva del "fader" (cuánto sube o baja, centrada en 0 dB).
    Los tramos en silencio (debajo de FLOOR) se marcan más oscuros: ahí el rider no se mueve.
*/
class RideView : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr int historySize = 3000;   // ~8 s a 48 kHz (un punto cada 128 muestras)

    void push(float levelDb, float gainDb, float targetDb, bool active);
    void setFloor(float db) { floorDb = db; }
    void setRange(float db) { rangeDb = std::max(1.0f, db); }
    void paint(juce::Graphics&) override;

private:
    std::array<float, historySize> level {}, gain {}, target {};
    std::array<bool, historySize> active {};
    int head = 0, filled = 0;
    float floorDb = -45.0f, rangeDb = 6.0f;
};
