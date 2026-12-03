#pragma once

#include "PluginProcessor.h"
#include <DecimuScaledContent.h>
#include <DecimuPresetBar.h>
#include "BandView.h"
#include <DecimuLookAndFeel.h>
#include <DecimuChrome.h>
#include <DecimuLadderMeter.h>
#include <DecimuPillButton.h>
#include <DecimuTooltips.h>
#include <DecimuVuArc.h>
#include <juce_gui_basics/juce_gui_basics.h>

/**
    UI de DecimuLabs Kiln (nombre de trabajo). Chasis de la suite con acento ámbar. Arriba la pantalla de bandas
    (espectro, cruces arrastrables y curva de cada banda); abajo una tira por banda (TAPE / TUBE / CLIP, DRIVE,
    LEVEL, MIX, ON, SOLO) y a la derecha AUTO GAIN, MIX general y la salida.
*/
class DecimulKilnEditor : public juce::AudioProcessorEditor,
                          private juce::Timer
{
public:
    explicit DecimulKilnEditor(DecimulKilnProcessor&);
    ~DecimulKilnEditor() override;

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

    struct Strip
    {
        std::array<DecimuPillButton, 3> types { DecimuPillButton("TAPE"), DecimuPillButton("TUBE"), DecimuPillButton("CLIP") };
        Knob drive, level, mix;
        DecimuPillButton on { "ON" }, solo { "SOLO" };
        std::unique_ptr<ButtonAttachment> onAttach, soloAttach;
        juce::Rectangle<int> bounds;
    };

    void timerCallback() override;
    void addKnob(Knob& k, const juce::String& paramID, const juce::String& caption, const juce::String& suffix,
                 const char* en, const char* es);
    static void placeKnob(Knob& k, juce::Rectangle<int> cell, int maxSide);
    void setType(int band, int type);

    DecimulKilnProcessor& processorRef;
    DecimuLookAndFeel lookAndFeel { DecimuAccentTheme::amberGold() };

    juce::Image wordmarkImage, dogImage;
    juce::Rectangle<int> topbarRect, viewRect, stripsRect, globalRect, headerLogoArea;

    BandView view;
    std::array<Strip, 3> strips;
    Knob mixKnob;
    DecimuPillButton autoGainPill { "AUTO GAIN" };
    std::unique_ptr<ButtonAttachment> autoGainAttach;

    juce::Slider outputSlider;
    juce::Label outputLabel;
    std::unique_ptr<SliderAttachment> outputAttach;
    juce::ToggleButton bypassButton;
    std::unique_ptr<ButtonAttachment> bypassAttach;
    DecimuLadderMeter inputMeter, outputMeter;
    DecimuVuArc vuArc;

    std::vector<float> scratchIn = std::vector<float>(8192), scratchOut = std::vector<float>(8192);

    DecimuTooltips tips { *this };

    // pulida v0.2: todo se dibuja dentro de `content` al tamaño de diseño y se escala (75-150 %)
    void paintContent(juce::Graphics& g);
    void layoutContent();
    DecimuScaledContent content { 1200, 720 };
    std::unique_ptr<DecimuPresetBar> presetBar;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DecimulKilnEditor)
};
