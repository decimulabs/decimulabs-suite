#pragma once

#include "PluginProcessor.h"
#include <DecimuScaledContent.h>
#include <DecimuPresetBar.h>
#include "RideView.h"
#include <DecimuLookAndFeel.h>
#include <DecimuChrome.h>
#include <DecimuLadderMeter.h>
#include <DecimuPillButton.h>
#include <DecimuTooltips.h>
#include <DecimuVuArc.h>
#include <juce_gui_basics/juce_gui_basics.h>

/**
    UI de DecimuLabs Trowel (nombre de trabajo). Mismo chasis que el resto de la suite (shared/) con acento rosa.
    A la izquierda la pantalla (nivel, meta y la curva del fader); en el medio seis perillas y los botones AUTO y
    MUSIC; a la derecha el fader RIDE (se mueve solo en AUTO) y la salida.
*/
class DecimulTrowelEditor : public juce::AudioProcessorEditor,
                            private juce::Timer
{
public:
    explicit DecimulTrowelEditor(DecimulTrowelProcessor&);
    ~DecimulTrowelEditor() override;

    void paint(juce::Graphics& g) override { g.fillAll(DecimuColours::background); }
    void resized() override;

    void pumpNow() { timerCallback(); }

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<SliderAttachment> attachment;
    };

    void timerCallback() override;
    void addKnob(Knob& k, const juce::String& paramID, const juce::String& caption, const juce::String& suffix,
                 const char* en, const char* es);
    void addPill(DecimuPillButton& pill, std::unique_ptr<ButtonAttachment>& att, const juce::String& paramID, const char* en, const char* es);
    static void placeKnob(Knob& k, juce::Rectangle<int> cell, int maxSide);

    DecimulTrowelProcessor& processorRef;
    DecimuLookAndFeel lookAndFeel { DecimuAccentTheme::rose() };

    juce::Image wordmarkImage, dogImage;
    juce::Rectangle<int> topbarRect, viewRect, knobsRect, rideRect, headerLogoArea;

    RideView view;
    Knob targetKnob, rangeKnob, speedKnob, floorKnob, offsetKnob, outputKnob;
    DecimuPillButton autoPill { "AUTO" }, musicPill { "MUSIC SC" }, lookPill { "LOOKAHEAD" };
    std::unique_ptr<ButtonAttachment> autoAttach, musicAttach, lookAttach;
    juce::Label scStatus;

    juce::Slider rideSlider;
    juce::Label rideLabel;
    std::unique_ptr<SliderAttachment> rideAttach;

    juce::ToggleButton bypassButton;
    std::unique_ptr<ButtonAttachment> bypassAttach;
    DecimuLadderMeter inputMeter, outputMeter;
    DecimuVuArc vuArc;

    DecimuTooltips tips { *this };

    // pulida v0.2: todo se dibuja dentro de `content` al tamaño de diseño y se escala (75-150 %)
    void paintContent(juce::Graphics& g);
    void layoutContent();
    DecimuScaledContent content { 1140, 620 };
    std::unique_ptr<DecimuPresetBar> presetBar;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DecimulTrowelEditor)
};
