#pragma once

#include "DecimuLookAndFeel.h"

/**
    Meter tipo ladder (varios segmentos LED verde/amarillo/rojo). Actualizalo desde un Timer
    (~30 por segundo) con setLevelDb() + repaint().
    Desde Acoustic/Guitars 1.0: marca de pico que queda ~1 s y aviso de clip (un LED rojo arriba
    que queda prendido ~2 s si la señal pasó 0 dBFS).
*/
class DecimuLadderMeter : public juce::Component
{
public:
    void setLevelDb(float db)
    {
        levelDb = db;
        if (db >= peakDb || holdFrames <= 0)
        {
            peakDb = db;
            holdFrames = 30;
        }
        else
            --holdFrames;
        if (db >= -0.01f)
            clipFrames = 60;
        else if (clipFrames > 0)
            --clipFrames;
    }
    void paint(juce::Graphics&) override;

private:
    float levelDb = -100.0f, peakDb = -100.0f;
    int holdFrames = 0, clipFrames = 0;
};
