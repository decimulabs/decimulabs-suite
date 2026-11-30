#pragma once

#include <DecimuLookAndFeel.h>
#include <juce_gui_basics/juce_gui_basics.h>

/**
    Pantalla de Rivet: dibuja la placa (una chapa colgada de cuatro remaches, con ondas) o los tres resortes, que
    vibran según cuánto suena la reverb; abajo la curva de caída (PREDELAY + RT60) y el tiempo de reverberación.
*/
class TankView : public juce::Component, public juce::SettableTooltipClient
{
public:
    void setState(bool springMode, float wetLevel, float rt60Seconds, float predelayMs, float toneAmount);
    void paint(juce::Graphics&) override;

private:
    void paintPlate(juce::Graphics&, juce::Rectangle<float>);
    void paintSprings(juce::Graphics&, juce::Rectangle<float>);
    void paintDecay(juce::Graphics&, juce::Rectangle<float>);

    bool spring = false;
    float level = 0.0f, shown = 0.0f, rt60 = 2.0f, predelay = 10.0f, tone = 0.6f;
    double phase = 0.0;
};
