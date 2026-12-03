#pragma once

#include "PluginProcessor.h"
#include <DecimuScaledContent.h>
#include <DecimuPresetBar.h>
#include "TankView.h"
#include <DecimuLookAndFeel.h>
#include <DecimuChrome.h>
#include <DecimuLadderMeter.h>
#include <DecimuPillButton.h>
#include <DecimuTooltips.h>
#include <DecimuVuArc.h>
#include <juce_gui_basics/juce_gui_basics.h>

/**
    UI de DecimuLabs Rivet (nombre de trabajo). Chasis de la suite con acento cobre. A la izquierda la pantalla
    (placa o resortes que vibran y la curva de caída) con los botones PLATE / SPRING y SHAKE; en el medio ocho
    perillas; a la derecha la salida.
*/
class DecimulRivetEditor : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    explicit DecimulRivetEditor(DecimulRivetProcessor&);
    ~DecimulRivetEditor() override;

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
    static void placeKnob(Knob& k, juce::Rectangle<int> cell, int maxSide);
    void setMode(bool spring);
    void refreshModeLabels();

    DecimulRivetProcessor& processorRef;
    DecimuLookAndFeel lookAndFeel { DecimuAccentTheme::copper() };

    juce::Image wordmarkImage, dogImage;
    juce::Rectangle<int> topbarRect, viewRect, knobsRect, outputRect, headerLogoArea;

    TankView view;
    DecimuPillButton platePill { "PLATE" }, springPill { "SPRING" }, shakePill { "SHAKE" };
    Knob decayKnob, predelayKnob, sizeKnob, toneKnob, charKnob, lowCutKnob, widthKnob, mixKnob;

    juce::Slider outputSlider;
    juce::Label outputLabel;
    std::unique_ptr<SliderAttachment> outputAttach;
    juce::ToggleButton bypassButton;
    std::unique_ptr<ButtonAttachment> bypassAttach;
    DecimuLadderMeter inputMeter, outputMeter;
    DecimuVuArc vuArc;
    bool lastSpring = false;

    DecimuTooltips tips { *this };

    // pulida v0.2: todo se dibuja dentro de `content` al tamaño de diseño y se escala (75-150 %)
    void paintContent(juce::Graphics& g);
    void layoutContent();
    DecimuScaledContent content { 1140, 620 };
    std::unique_ptr<DecimuPresetBar> presetBar;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DecimulRivetEditor)
};
