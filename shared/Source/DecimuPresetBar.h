#pragma once

#include "DecimuLookAndFeel.h"
#include "DecimuPillButton.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <vector>

/** Un preset de fábrica: nombre y los parámetros que cambia (valores "reales", no normalizados).
    Los que no figuran vuelven a su valor de fábrica. */
struct DecimuPreset
{
    // El nombre se decodifica como UTF-8: con un literal "..." común JUCE lo leería como Latin-1 y las
    // tildes saldrían rotas ("Voz Ã­ntima").
    DecimuPreset(const char* utf8Name, std::vector<std::pair<juce::String, float>> v)
        : name(juce::CharPointer_UTF8(utf8Name)), values(std::move(v)) {}

    juce::String name;
    std::vector<std::pair<juce::String, float>> values;
};

/**
    Barra de presets de la suite (v1.0 de Acoustic y Guitars): un menú con los presets de fábrica y
    dos botones A / B para comparar dos ajustes. Al pasar de A a B se guarda el estado actual en A y
    se carga B (la primera vez B arranca como copia de A).
*/
class DecimuPresetBar : public juce::Component
{
public:
    DecimuPresetBar(juce::AudioProcessorValueTreeState& state, std::vector<DecimuPreset> factory)
        : apvts(state), presets(std::move(factory))
    {
        box.setTextWhenNothingSelected("PRESETS");
        for (int i = 0; i < (int) presets.size(); ++i)
            box.addItem(presets[(size_t) i].name, i + 1);
        box.onChange = [this] { if (box.getSelectedId() > 0) apply(box.getSelectedId() - 1); };
        addAndMakeVisible(box);

        for (int s = 0; s < 2; ++s)
        {
            auto& b = slotButtons[(size_t) s];
            b.setClickingTogglesState(false);
            b.onClick = [this, s] { switchTo(s); };
            addAndMakeVisible(b);
        }
        slotButtons[0].setToggleState(true, juce::dontSendNotification);
    }

    juce::ComboBox& getBox() { return box; }
    DecimuPillButton& getSlotButton(int s) { return slotButtons[(size_t) s]; }

    /** Aplica el preset `index` (también lo usan los tests). */
    void apply(int index)
    {
        if (index < 0 || index >= (int) presets.size())
            return;
        for (auto* p : apvts.processor.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(p))
            {
                if (rp->getParameterID() == "bypass")
                    continue;
                float target = rp->getDefaultValue();
                for (const auto& [id, plain] : presets[(size_t) index].values)
                    if (id == rp->getParameterID())
                        target = rp->convertTo0to1(plain);
                rp->beginChangeGesture();
                rp->setValueNotifyingHost(target);
                rp->endChangeGesture();
            }
    }

    void switchTo(int slot)
    {
        if (slot == active)
            return;
        slots[(size_t) active] = apvts.copyState();
        if (!slots[(size_t) slot].isValid())
            slots[(size_t) slot] = slots[(size_t) active].createCopy();
        else
            apvts.replaceState(slots[(size_t) slot].createCopy());
        active = slot;
        for (int s = 0; s < 2; ++s)
            slotButtons[(size_t) s].setToggleState(s == active, juce::dontSendNotification);
        box.setSelectedId(0, juce::dontSendNotification);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        const int bw = std::min(40, r.getWidth() / 6);
        slotButtons[1].setBounds(r.removeFromRight(bw).reduced(1, 0));
        r.removeFromRight(4);
        slotButtons[0].setBounds(r.removeFromRight(bw).reduced(1, 0));
        r.removeFromRight(8);
        box.setBounds(r);
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
    std::vector<DecimuPreset> presets;
    juce::ComboBox box;
    std::array<DecimuPillButton, 2> slotButtons { DecimuPillButton("A"), DecimuPillButton("B") };
    std::array<juce::ValueTree, 2> slots;
    int active = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DecimuPresetBar)
};

/** Medidor de reducción de ganancia: una barra roja que cuelga desde arriba (0 a `range` dB) con
    el número abajo. Lo usan los compresores y el de-esser de Acoustic y Guitars (v1.0), así se ve
    qué están haciendo. */
class DecimuGrMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    void setRange(float db) { range = db; }
    void setReduction(float db)
    {
        // sube enseguida y baja despacio, para que se pueda leer
        shown = db > shown ? db : shown + 0.25f * (db - shown);
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        auto text = r.removeFromBottom(13.0f);
        g.setColour(DecimuColours::background);
        g.fillRoundedRectangle(r, 2.0f);
        const float h = r.getHeight() * std::clamp(shown / range, 0.0f, 1.0f);
        g.setColour(juce::Colour(0xffE5533B));
        g.fillRect(r.withSizeKeepingCentre(std::min(8.0f, r.getWidth() - 2.0f), r.getHeight()).withHeight(h));
        g.setColour(DecimuColours::textMuted.withAlpha(0.4f));
        for (float d = 3.0f; d < range; d += 3.0f)
            g.drawHorizontalLine((int) (r.getY() + r.getHeight() * d / range), r.getX(), r.getRight());
        g.setColour(shown > 0.2f ? DecimuColours::text : DecimuColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(10.0f)));
        g.drawText(shown > 0.2f ? "-" + juce::String(shown, 1) : juce::String("0"), text, juce::Justification::centred);
    }

private:
    float range = 12.0f, shown = 0.0f;
};
