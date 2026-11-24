#pragma once

#include "PluginProcessor.h"
#include "CandombeLook.h"
#include "CandombeUi.h"
#include <memory>

/**
    UI de "La máquina de hacer candombe". Todo se diseña sobre un lienzo de 1000 x 1000 y
    se escala entero al tamaño de la ventana (así se ve igual en cualquier tamaño).
    Arriba: POWER, tempo, título, PLAY y OUTPUT. Abajo, dos páginas: TAMBORES (los tres
    tambores con sus perillas y el loop) y SECUENCIADOR.
*/
class DecimulCandombeEditor : public juce::AudioProcessorEditor,
                              private juce::Timer
{
public:
    explicit DecimulCandombeEditor(DecimulCandombeProcessor&);
    ~DecimulCandombeEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    /** Página visible: 0 = tambores, 1 = secuenciador. */
    void showPage(int page);

private:
    class Canvas : public juce::Component
    {
    public:
        explicit Canvas(DecimulCandombeEditor& e) : editor(e) {}
        void paint(juce::Graphics& g) override { editor.paintCanvas(g); }
    private:
        DecimulCandombeEditor& editor;
    };

    void timerCallback() override;
    void paintCanvas(juce::Graphics&);

    DecimulCandombeProcessor& processorRef;
    CandombeLook look;
    juce::TooltipWindow tooltipWindow { this, 700 };
    Canvas canvas { *this };

    juce::Image guarda;
    LedButton power { "POWER", CandColours::ledRed, LedButton::power };
    LedButton play { "PLAY", CandColours::ledGreen, LedButton::play };
    LabeledKnob bpmKnob, output;
    juce::TextButton pageDrums { "TAMBORES" }, pageSeq { "SECUENCIADOR" };
    std::unique_ptr<DrumPanel> chico, repique, piano;
    std::unique_ptr<LoopSection> loopSection;
    std::unique_ptr<SequencerPage> sequencer;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAttach, playAttach;

    int page = 0;
    float shownBpm = -1.0f;
    bool shownHost = false, shownRunning = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DecimulCandombeEditor)
};
