#pragma once

#include "PluginProcessor.h"
#include "MeterViews.h"
#include <DecimuLookAndFeel.h>
#include <DecimuChrome.h>
#include <DecimuPillButton.h>
#include <DecimuTooltips.h>
#include <juce_gui_basics/juce_gui_basics.h>

/**
    UI de DecimuLabs Plumb (nombre de trabajo). Mismo chasis que el resto de la suite (shared/) con acento cian.
    A la izquierda los números (integrado grande, corto, momentáneo, LRA, pico real y el veredicto para la
    plataforma elegida); en el medio la historia de loudness y el espectro; a la derecha el vectorscopio con la
    correlación y la barra de pico real.
*/
class DecimulPlumbEditor : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    explicit DecimulPlumbEditor(DecimulPlumbProcessor&);
    ~DecimulPlumbEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    /** Para las capturas: procesa lo pendiente de una vez. */
    void pumpNow() { timerCallback(); }

private:
    void timerCallback() override;
    void paintNumbers(juce::Graphics&, juce::Rectangle<int> area);

    DecimulPlumbProcessor& processorRef;
    DecimuLookAndFeel lookAndFeel { DecimuAccentTheme::cyanBlue() };

    juce::Image wordmarkImage, dogImage;
    juce::Rectangle<int> topbarRect, numbersRect, centreRect, scopeRect, headerLogoArea;

    LoudnessHistoryView history;
    SpectrumView spectrum;
    ScopeView scope;
    TruePeakBar tpBar;

    juce::ComboBox targetBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> targetAttach;
    DecimuPillButton playOnlyPill { "PLAY ONLY" }, resetPill { "RESET" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> playOnlyAttach;

    DecimulPlumbProcessor::Readings readings;
    std::vector<float> scratchL = std::vector<float>(8192), scratchR = std::vector<float>(8192);

    DecimuTooltips tips { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DecimulPlumbEditor)
};
