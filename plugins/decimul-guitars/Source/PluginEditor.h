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
#include "Tuner.h"
#include <juce_gui_basics/juce_gui_basics.h>

/**
    UI de DecimuLabs Guitars — mismo chasis/compartimentos/knobs que Acoustic (todo
    sale de shared/), con tema de acento **ámbar/dorado** en vez de cian/azul (ver
    DecimuAccentTheme::amberGold() en shared/Source/DecimuLookAndFeel.h) para que se
    sienta parte de la misma familia sin ser un clon idéntico. Layout de 7 módulos en
    el banco principal (Gate, Drive, Tone, Cab, Modulation, Space, Echo) en vez de los
    6 de Acoustic — ver SPEC.md.

    Tras el primer testing real (feedback de un guitarrista probando el plugin):
    los LEDs de Tone/Mod/Space/Echo (y ahora también Cab) son botones de verdad
    (DecimuLedButton), no solo un indicador — apagan/prenden el módulo entero sin
    tener que bajarle el fader a cero. Cab perdió su fader (ahora es on/off puro,
    ver PluginProcessor.h para el porqué).
*/
/** Afinador (v1.0): nota grande y una aguja de -50 a +50 cents (verde cuando está afinado). */
class TunerDisplay : public juce::Component, public juce::SettableTooltipClient
{
public:
    void setReading(const tuner::Reading& r)
    {
        if (r.valid)
        {
            reading = r;
            shownCents += 0.5 * (r.cents - shownCents);
            hold = 20;
        }
        else if (hold > 0)
            --hold;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour(DecimuColours::background);
        g.fillRoundedRectangle(r, 5.0f);
        const bool on = hold > 0;
        const bool inTune = on && std::abs(shownCents) < 3.0;
        auto noteArea = r.removeFromLeft(r.getWidth() * 0.38f);
        g.setColour(on ? (inTune ? juce::Colour(0xff6BE08A) : DecimuColours::accentPrimary) : DecimuColours::textMuted.withAlpha(0.5f));
        g.setFont(juce::Font(juce::FontOptions(20.0f, juce::Font::bold)));
        g.drawText(on ? juce::String(tuner::noteName(reading.midi)) : juce::String("--"), noteArea, juce::Justification::centred);

        auto bar = r.reduced(6.0f, r.getHeight() * 0.3f);
        g.setColour(DecimuColours::textMuted.withAlpha(0.35f));
        g.drawLine(bar.getX(), bar.getCentreY(), bar.getRight(), bar.getCentreY(), 1.0f);
        g.drawLine(bar.getCentreX(), bar.getY() - 3.0f, bar.getCentreX(), bar.getBottom() + 3.0f, 1.0f);
        if (on)
        {
            const float x = bar.getCentreX() + bar.getWidth() * 0.5f * (float) std::clamp(shownCents / 50.0, -1.0, 1.0);
            g.setColour(inTune ? juce::Colour(0xff6BE08A) : DecimuColours::accentPrimary);
            g.fillRoundedRectangle(juce::Rectangle<float>(4.0f, bar.getHeight() + 8.0f).withCentre({ x, bar.getCentreY() }), 2.0f);
        }
        g.setFont(juce::Font(juce::FontOptions(9.0f)));
        g.setColour(DecimuColours::textMuted);
        g.drawText(on ? juce::String(juce::roundToInt(shownCents)) + " c" : juce::String("TUNER"), r.removeFromBottom(11.0f), juce::Justification::centred);
    }

private:
    tuner::Reading reading;
    double shownCents = 0.0;
    int hold = 0;
};

/** 1.0: mini pantalla con la curva del Drive (cómo se deforma la onda según el modo y la cantidad). */
class DriveCurveView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DriveCurveView(juce::AudioProcessorValueTreeState& s) : apvts(s) {}

    void paint(juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour(DecimuColours::background);
        g.fillRoundedRectangle(r, 4.0f);
        auto plot = r.reduced(6.0f, 4.0f);
        auto get = [this](const juce::String& id) { return apvts.getRawParameterValue(id)->load(); };
        const bool on = get(ParamIDs::driveEnabled) > 0.5f;
        const float amount = on ? get(ParamIDs::driveAmount) / 100.0f : 0.0f;
        const int mode = juce::jlimit(0, 2, (int) get(ParamIDs::driveMode));
        const float pre = juce::Decibels::decibelsToGain(amount * 40.0f) * 0.178f;   // nivel típico de guitarra
        auto shape = [&](float x) { return amount > 0.001f ? DecimulGuitarsProcessor::driveShape(mode, x * pre) : x * 0.178f; };
        const float peak = juce::jmax(1.0e-6f, std::abs(shape(1.0f)), std::abs(shape(-1.0f)));

        g.setColour(DecimuColours::textMuted.withAlpha(0.3f));
        g.drawHorizontalLine((int) plot.getCentreY(), plot.getX(), plot.getRight());
        g.drawVerticalLine((int) plot.getCentreX(), plot.getY(), plot.getBottom());
        // una onda de ejemplo (seno) pasada por el drive: lo que le pasa a la señal
        juce::Path wave;
        const int w = (int) plot.getWidth();
        for (int i = 0; i <= w; ++i)
        {
            const float t = (float) i / (float) w;
            const float y = shape(std::sin(t * juce::MathConstants<float>::twoPi * 2.0f)) / peak;
            const float px = plot.getX() + (float) i, py = plot.getCentreY() - plot.getHeight() * 0.42f * y;
            if (i == 0) wave.startNewSubPath(px, py); else wave.lineTo(px, py);
        }
        g.setColour(on ? DecimuColours::accentPrimary : DecimuColours::textMuted);
        g.strokePath(wave, juce::PathStrokeType(1.5f));
        g.setColour(DecimuColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(9.0f)));
        g.drawText("DRIVE", plot.removeFromTop(10.0f), juce::Justification::topLeft);
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
};

class DecimulGuitarsEditor : public juce::AudioProcessorEditor,
                              private juce::Timer
{
public:
    explicit DecimulGuitarsEditor(DecimulGuitarsProcessor&);
    ~DecimulGuitarsEditor() override;

    void paint(juce::Graphics& g) override { g.fillAll(DecimuColours::background); }
    void resized() override;

    /** Para las capturas: actualiza medidores, selectores y pantallas ya. */
    void pumpNow() { timerCallback(); }

private:
    void timerCallback() override;
    // 1.0: todo se dibuja dentro de `content` al tamaño de diseño y se escala (75-150 %)
    void paintContent(juce::Graphics& g);
    void layoutContent();
    DecimuScaledContent content { 1400, 600 };
    // 1.0: títulos de sección arriba de los grupos de módulos
    struct Section { juce::Rectangle<int> area; juce::String name; };
    std::vector<Section> sections;

    void setupFader(juce::Slider& slider, juce::Label& label, const juce::String& text);
    void setupKnob(juce::Slider& knob);
    void setupSelector(DecimuLedStackSelector& sel, const juce::StringArray& items, const juce::String& paramID);

    DecimulGuitarsProcessor& processorRef;
    DecimuLookAndFeel lookAndFeel { DecimuAccentTheme::amberGold() };

    juce::Image wordmarkImage, dogImage;

    juce::Rectangle<int> topbarRect, inputCompRect, mainCompRect, blendCompRect, outputCompRect;
    juce::Rectangle<int> toneCompRect, modCompRect, spaceCompRect, echoCompRect;
    juce::Rectangle<int> headerLogoArea;

    // v1.0: COMP, TIGHT, gabinetes con IR, afinador y presets con A/B
    juce::Slider compSlider, tightKnob;
    juce::Label compLabel, tightKnobLabel, cabIrLabel;
    DecimuLedButton compLedBtn;
    DecimuLedStackSelector compModeSel;
    DecimuGrMeter compGrMeter;
    juce::TextButton loadIrButton { "LOAD IR" };
    std::unique_ptr<juce::FileChooser> irChooser;
    TunerDisplay tunerDisplay;
    std::vector<float> tunerRing = std::vector<float>(4096, 0.0f), tunerScratch = std::vector<float>(16384, 0.0f), tunerWork = std::vector<float>(2048, 0.0f);
    int tunerPos = 0, tunerTick = 0;
    float tunerDecimAcc = 0.0f;
    int tunerDecimCount = 0;
    void updateTuner();
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> compAttach, tightAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> compEnabledAttach;
    std::unique_ptr<DecimuPresetBar> presetBar;
    std::unique_ptr<DriveCurveView> driveView;

    juce::Slider inputSlider, gateSlider, driveSlider, toneSlider,
                 modSlider, spaceSlider, echoSlider, blendSlider, outputSlider;
    juce::Label inputLabel, gateLabel, driveLabel, toneLabel, cabLabel,
                modLabel, spaceLabel, echoLabel, blendLabel, outputLabel;

    juce::Slider toneMidKnob, modRateKnob, spacePreDelayKnob, echoFeedbackKnob;
    juce::Label toneKnobLabel, modKnobLabel, spaceKnobLabel, echoKnobLabel;

    // Botones LED (no solo indicador): apagan/prenden el módulo entero. driveLedBtn
    // sumado en la 2da ronda de testing (Drive era el único módulo del core sin
    // apagador propio).
    DecimuLedButton driveLedBtn, toneLedBtn, modLedBtn, spaceLedBtn, echoLedBtn, cabLedBtn;

    DecimuLedStackSelector gateModeSel, driveModeSel, toneModeSel, cabModeSel,
                            modModeSel, spaceModeSel, echoDivisionSel;

    juce::ToggleButton bypassButton;
    juce::TextButton tapTempoButton { "TAP" };
    juce::Label bpmLabel;

    // Testing real (2da ronda): "el BPM manual no hace nada" — es por diseño cuando el
    // host da un tempo válido (tiene prioridad). Este toggle deja forzar el manual/Tap
    // por encima del host. No es parámetro APVTS (gesto de UI, como manualBpm).
    DecimuPillButton hostSyncButton { "SYNC" };   // 1.0: antes ToggleButton, que el LookAndFeel dibujaba como "BYPASS"

    // Limiter de salida: una perilla rotativa de Threshold arriba del fader Output.
    juce::Slider limitKnob;
    juce::Label limitLabel;

    DecimuLadderMeter inputMeter, outputMeter;
    DecimuVuArc vuArc;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> limitAttach;

    std::unique_ptr<SliderAttachment> inputAttach, gateAttach, driveAttach, toneAttach,
                                       modAttach, spaceAttach, echoAttach, blendAttach, outputAttach,
                                       toneMidAttach, modRateAttach, spacePreDelayAttach, echoFeedbackAttach;
    std::unique_ptr<ButtonAttachment> bypassAttach, driveEnabledAttach, toneEnabledAttach, modEnabledAttach,
                                       spaceEnabledAttach, echoEnabledAttach, cabEnabledAttach;

    // Textos de ayuda al pasar el puntero (inglés por defecto, botón EN/ES abajo).
    DecimuTooltips tips { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DecimulGuitarsEditor)
};
