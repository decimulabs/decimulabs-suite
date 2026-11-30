#pragma once

#include "PluginProcessor.h"
#include <DecimuLookAndFeel.h>
#include <DecimuChrome.h>
#include <DecimuLedStackSelector.h>
#include <DecimuLadderMeter.h>
#include <DecimuVuArc.h>
#include <DecimuLedButton.h>
#include <DecimuTooltips.h>
#include <DecimuPillButton.h>
#include <DecimuPresetBar.h>
#include <DecimuScaledContent.h>
#include <juce_gui_basics/juce_gui_basics.h>

/**
    UI de DecimuLabs Acoustic — implementa el mockup 3 ("realista", ver
    docs/mockups/acoustic-panel-realistic-mockup.html): chasis de metal cepillado,
    compartimentos con bisel y tinte alternado (Input/Space A/Space B/Output en
    celeste, el resto oscuro — mismo patrón que Input/Reverb1/Reverb2/Output en la
    referencia de hardware), knobs con relieve real, tornillos Phillips, manijas de
    rack, VU en arco funcional en el header. Todo el "look" (LookAndFeel, chrome,
    selectores, meters, VU) vive en shared/ — este archivo solo compone el layout
    específico de Acoustic. Ver shared/Source/DecimuChrome.h.

    v0.2 (generalizado desde el testing real de Guitars, ver su SPEC.md): cada uno de
    los 6 módulos principales tiene un LED clickeable (on/off, `DecimuLedButton`) — y
    `bpmLabel` ahora también es editable (doble click para escribir el BPM a mano,
    alternativa al botón TAP).
*/
/** 1.0: mini pantalla con la curva de Low + Mid + High (lo que hace el ecualizador). */
class ToneCurveView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit ToneCurveView(juce::AudioProcessorValueTreeState& s) : apvts(s) {}
    void setSampleRate(double sr) { sampleRate = sr > 0.0 ? sr : 48000.0; }

    void paint(juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour(DecimuColours::background);
        g.fillRoundedRectangle(r, 4.0f);
        auto plot = r.reduced(6.0f, 4.0f);
        auto get = [this](const juce::String& id) { return apvts.getRawParameterValue(id)->load(); };
        using C = juce::dsp::IIR::Coefficients<double>;
        std::vector<C::Ptr> bands;
        if (get(ParamIDs::lowEnabled) > 0.5f)
        {
            const int m = (int) get(ParamIDs::lowMode);
            bands.push_back(C::makeLowShelf(sampleRate, m == 0 ? 200.0 : (m == 1 ? 80.0 : 400.0), 0.70710678,
                                            juce::Decibels::decibelsToGain((double) get(ParamIDs::lowGain))));
        }
        if (get(ParamIDs::highEnabled) > 0.5f)
        {
            const int m = (int) get(ParamIDs::highMode);
            bands.push_back(C::makeHighShelf(sampleRate, m == 0 ? 8000.0 : (m == 1 ? 5000.0 : 10000.0), 0.70710678,
                                             juce::Decibels::decibelsToGain((double) get(ParamIDs::highGain))));
        }
        if (get(ParamIDs::midEnabled) > 0.5f)
            bands.push_back(C::makePeakFilter(sampleRate, get(ParamIDs::midFreq), 1.0, juce::Decibels::decibelsToGain((double) get(ParamIDs::midGain))));

        const float range = 12.0f;
        auto yOf = [&](double db) { return plot.getCentreY() - plot.getHeight() * 0.5f * (float) juce::jlimit(-1.0, 1.0, db / range); };
        g.setColour(DecimuColours::textMuted.withAlpha(0.3f));
        g.drawHorizontalLine((int) plot.getCentreY(), plot.getX(), plot.getRight());
        for (double f : { 100.0, 1000.0, 10000.0 })
        {
            const float x = plot.getX() + plot.getWidth() * (float) (std::log(f / 30.0) / std::log(18000.0 / 30.0));
            g.drawVerticalLine((int) x, plot.getY(), plot.getBottom());
        }
        juce::Path p;
        const int w = (int) plot.getWidth();
        for (int i = 0; i <= w; ++i)
        {
            const double f = 30.0 * std::pow(18000.0 / 30.0, (double) i / w);
            double mag = 1.0;
            for (auto& b : bands) mag *= b->getMagnitudeForFrequency(f, sampleRate);
            const float x = plot.getX() + (float) i, y = yOf(juce::Decibels::gainToDecibels(mag));
            if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y);
        }
        g.setColour(DecimuColours::accentPrimary);
        g.strokePath(p, juce::PathStrokeType(1.6f));
        g.setColour(DecimuColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(9.0f)));
        g.drawText("TONE", plot.removeFromTop(10.0f), juce::Justification::topLeft);
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
    double sampleRate = 48000.0;
};

class DecimulAcousticEditor : public juce::AudioProcessorEditor,
                               private juce::Timer
{
public:
    explicit DecimulAcousticEditor(DecimulAcousticProcessor&);
    ~DecimulAcousticEditor() override;

    void paint(juce::Graphics& g) override { g.fillAll(DecimuColours::background); }
    void resized() override;

    /** Para las capturas: actualiza medidores, selectores y pantallas ya. */
    void pumpNow() { timerCallback(); }

private:
    void timerCallback() override;
    // 1.0: todo se dibuja dentro de `content` al tamaño de diseño y se escala (75-150 %)
    void paintContent(juce::Graphics& g);
    void layoutContent();
    DecimuScaledContent content { 1400, 580 };
    // 1.0: títulos de sección arriba de los grupos de módulos
    struct Section { juce::Rectangle<int> area; juce::String name; };
    std::vector<Section> sections;

    void setupFader(juce::Slider& slider, juce::Label& label, const juce::String& text);
    void setupKnob(juce::Slider& knob);
    void setupSelector(DecimuLedStackSelector& sel, const juce::StringArray& items, const juce::String& paramID);

    DecimulAcousticProcessor& processorRef;
    DecimuLookAndFeel lookAndFeel;

    juce::Image wordmarkImage, dogImage;

    // Rectángulos calculados en resized() y usados en paint() para dibujar el chasis
    // y los compartimentos.
    juce::Rectangle<int> topbarRect, inputCompRect, mainCompRect, blendCompRect, outputCompRect;
    juce::Rectangle<int> spaceACompRect, spaceBCompRect;
    juce::Rectangle<int> headerLogoArea;

    // v1.0: MID (campana ajustable), DE-ESS, medidores de reducción y presets con A/B
    juce::Slider midSlider, midFreqKnob, deEssSlider;
    juce::Label midLabel, midKnobLabel, deEssLabel;
    DecimuLedButton midLedBtn, deEssLedBtn;
    DecimuGrMeter compGrMeter, deEssGrMeter;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> midAttach, midFreqAttach, deEssAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> midEnabledAttach, deEssEnabledAttach;
    std::unique_ptr<DecimuPresetBar> presetBar;
    std::unique_ptr<ToneCurveView> toneView;

    juce::Slider inputSlider, lowSlider, highSlider, compSlider,
                 spaceASlider, spaceBSlider, echoSlider, blendSlider, outputSlider;
    juce::Label inputLabel, lowLabel, highLabel, compLabel,
                spaceALabel, spaceBLabel, echoLabel, blendLabel, outputLabel;

    juce::Slider spaceAPreDelayKnob, spaceBPreDelayKnob, echoFeedbackKnob;
    juce::Label spaceAKnobLabel, spaceBKnobLabel, echoKnobLabel;

    // Botones LED (no solo indicador): apagan/prenden el módulo entero.
    DecimuLedButton lowLedBtn, highLedBtn, compLedBtn, spaceALedBtn, spaceBLedBtn, echoLedBtn;

    DecimuLedStackSelector lowModeSel, highModeSel, compModeSel,
                            spaceATypeSel, spaceBTypeSel, echoDivisionSel;

    // Se dibuja como el indicador "REC" del sitio (ver DecimuLookAndFeel::drawToggleButton).
    juce::ToggleButton bypassButton;
    juce::TextButton tapTempoButton { "TAP" };
    juce::Label bpmLabel; // editable: doble click para escribir el BPM manual a mano

    // Generalizado desde Guitars (2da ronda de testing): "el BPM manual no hace nada"
    // es por diseño cuando el host da un tempo válido (prioridad del host). Este
    // toggle deja forzar el manual/Tap por encima del host. No es parámetro APVTS.
    DecimuPillButton hostSyncButton { "SYNC" };   // 1.0: antes ToggleButton, que el LookAndFeel dibujaba como "BYPASS"

    // Limiter de salida: una perilla rotativa de Threshold arriba del fader Output.
    juce::Slider limitKnob;
    juce::Label limitLabel;

    DecimuLadderMeter inputMeter, outputMeter;
    DecimuVuArc vuArc;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> limitAttach;

    std::unique_ptr<SliderAttachment> inputAttach, lowAttach, highAttach, compAttach,
                                       spaceAAttach, spaceBAttach, echoAttach, blendAttach, outputAttach,
                                       spaceAPreDelayAttach, spaceBPreDelayAttach, echoFeedbackAttach;
    std::unique_ptr<ButtonAttachment> bypassAttach, lowEnabledAttach, highEnabledAttach, compEnabledAttach,
                                       spaceAEnabledAttach, spaceBEnabledAttach, echoEnabledAttach;

    // Textos de ayuda al pasar el puntero (inglés por defecto, botón EN/ES abajo).
    DecimuTooltips tips { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DecimulAcousticEditor)
};
