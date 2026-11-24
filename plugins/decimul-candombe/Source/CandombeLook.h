#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"
#include "CandombeData.h"

/**
    Estética de "La máquina de hacer candombe", sacada del diseño de Mundo Marini: fondo
    casi negro cálido, bordes dorados finos, crema para los rótulos, rojo ladrillo para lo
    activo, perillas oscuras con aro dorado. Tipografías: Bebas Neue (títulos, rótulos) y
    VT323 (el display del tempo).
*/
namespace CandColours
{
    const juce::Colour bg        { 0xff110e0c };
    const juce::Colour panel     { 0xff191512 };
    const juce::Colour panelHi   { 0xff231e19 };
    const juce::Colour brass     { 0xff9c7a45 };
    const juce::Colour brassDim  { 0xff4d3d26 };
    const juce::Colour cream     { 0xffeadcc0 };
    const juce::Colour text      { 0xffd9cbb0 };
    const juce::Colour muted     { 0xff8b7b64 };
    const juce::Colour brick     { 0xffc4432a };
    const juce::Colour brickHot  { 0xffef5b3c };
    const juce::Colour brickDark { 0xff5a2318 };
    const juce::Colour ledGreen  { 0xff72e86c };
    const juce::Colour ledRed    { 0xffff4a2e };
}

class CandombeLook : public juce::LookAndFeel_V4
{
public:
    CandombeLook()
    {
        bebas = juce::Typeface::createSystemTypefaceFor(CandombeData::BebasNeueRegular_ttf, (size_t) CandombeData::BebasNeueRegular_ttfSize);
        digitsFace = juce::Typeface::createSystemTypefaceFor(BinaryData::VT323Regular_ttf, (size_t) BinaryData::VT323Regular_ttfSize);

        setColour(juce::ResizableWindow::backgroundColourId, CandColours::bg);
        setColour(juce::Label::textColourId, CandColours::text);
        setColour(juce::ComboBox::textColourId, CandColours::brickHot);
        setColour(juce::ComboBox::backgroundColourId, CandColours::panel);
        setColour(juce::ComboBox::outlineColourId, CandColours::brass);
        setColour(juce::ComboBox::arrowColourId, CandColours::brickHot);
        setColour(juce::PopupMenu::backgroundColourId, CandColours::panel);
        setColour(juce::PopupMenu::textColourId, CandColours::text);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, CandColours::brickDark);
        setColour(juce::PopupMenu::highlightedTextColourId, CandColours::cream);
        setColour(juce::PopupMenu::headerTextColourId, CandColours::brass);
        setColour(juce::TextButton::buttonColourId, CandColours::panel);
        setColour(juce::TextButton::textColourOffId, CandColours::text);
        setColour(juce::TextButton::textColourOnId, CandColours::cream);
        setColour(juce::Slider::textBoxTextColourId, CandColours::cream);
        setColour(juce::TooltipWindow::backgroundColourId, CandColours::panelHi);
        setColour(juce::TooltipWindow::textColourId, CandColours::text);
        setColour(juce::TooltipWindow::outlineColourId, CandColours::brass);
    }

    juce::Font display(float height) const { return juce::Font(juce::FontOptions {}.withTypeface(bebas).withHeight(height)); }
    juce::Font digits(float height) const { return juce::Font(juce::FontOptions {}.withTypeface(digitsFace).withHeight(height)); }

    // ---- Perilla: cuerpo oscuro, aro dorado, marcas alrededor y aguja crema
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos,
                          float startAngle, float endAngle, juce::Slider& slider) override
    {
        auto area = juce::Rectangle<float>((float) x, (float) y, (float) w, (float) h).reduced(4.0f);
        const float size = juce::jmin(area.getWidth(), area.getHeight());
        auto knob = area.withSizeKeepingCentre(size, size);
        const auto c = knob.getCentre();
        const float r = size * 0.5f;
        const float angle = startAngle + pos * (endAngle - startAngle);
        const bool on = slider.isEnabled();

        // Marcas: las que quedan antes de la aguja, en rojo encendido.
        for (int i = 0; i <= 10; ++i)
        {
            const float t = (float) i / 10.0f;
            const float a = startAngle + t * (endAngle - startAngle);
            const float r0 = r * 0.86f, r1 = r * 0.98f;
            g.setColour(t <= pos + 0.001f && on ? CandColours::brickHot : CandColours::brassDim);
            g.drawLine(c.x + r0 * std::sin(a), c.y - r0 * std::cos(a), c.x + r1 * std::sin(a), c.y - r1 * std::cos(a), 1.6f);
        }

        auto body = knob.reduced(r * 0.2f);
        juce::DropShadow(juce::Colours::black.withAlpha(0.7f), (int) (r * 0.25f), { 0, (int) (r * 0.08f) })
            .drawForRectangle(g, body.toNearestInt());

        // Aro dorado
        juce::ColourGradient ring(CandColours::brass.brighter(0.5f), body.getX(), body.getY(),
                                  CandColours::brassDim, body.getRight(), body.getBottom(), false);
        g.setGradientFill(ring);
        g.fillEllipse(body);

        // Cuerpo
        auto inner = body.reduced(body.getWidth() * 0.07f);
        juce::ColourGradient bodyGrad(juce::Colour(0xff3a332c), inner.getCentreX(), inner.getY(),
                                      juce::Colour(0xff0d0b09), inner.getCentreX(), inner.getBottom(), false);
        g.setGradientFill(bodyGrad);
        g.fillEllipse(inner);
        g.setColour(juce::Colours::white.withAlpha(0.06f));
        g.drawEllipse(inner.reduced(1.0f), 1.0f);

        // Aguja
        const float pr = inner.getWidth() * 0.5f;
        g.setColour(on ? CandColours::cream : CandColours::muted);
        g.drawLine(c.x + pr * 0.15f * std::sin(angle), c.y - pr * 0.15f * std::cos(angle),
                   c.x + pr * 0.92f * std::sin(angle), c.y - pr * 0.92f * std::cos(angle), juce::jmax(1.6f, r * 0.06f));
    }

    // ---- Menús desplegables: caja oscura con borde dorado, texto rojo y flecha en su cajita
    void drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto b = juce::Rectangle<float>(0, 0, (float) w, (float) h).reduced(0.5f);
        g.setColour(CandColours::panel.darker(0.3f));
        g.fillRect(b);
        g.setColour(box.isEnabled() ? CandColours::brass : CandColours::brassDim);
        g.drawRect(b, 1.0f);
        auto arrowBox = b.removeFromRight((float) h);
        g.drawLine(arrowBox.getX(), arrowBox.getY(), arrowBox.getX(), arrowBox.getBottom(), 1.0f);
        juce::Path tri;
        auto ac = arrowBox.getCentre();
        const float s = (float) h * 0.18f;
        tri.addTriangle(ac.x - s, ac.y - s * 0.6f, ac.x + s, ac.y - s * 0.6f, ac.x, ac.y + s * 0.8f);
        g.setColour(CandColours::brickHot);
        g.fillPath(tri);
    }

    juce::Font getComboBoxFont(juce::ComboBox& box) override { return display((float) box.getHeight() * 0.72f); }

    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds(4, 1, box.getWidth() - box.getHeight() - 8, box.getHeight() - 2);
        label.setFont(getComboBoxFont(box));
        label.setJustificationType(juce::Justification::centred);
    }

    juce::Font getPopupMenuFont() override { return display(19.0f); }

    void drawPopupMenuBackground(juce::Graphics& g, int w, int h) override
    {
        g.fillAll(CandColours::panel);
        g.setColour(CandColours::brass);
        g.drawRect(0, 0, w, h, 1);
    }

    // ---- Botones de texto: caja oscura; encendidos, rojo ladrillo
    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced(0.5f);
        const bool on = b.getToggleState();
        if (b.getProperties()["cream"])
        {
            // Teclas color crema (rótulos de las filas del secuenciador)
            juce::DropShadow(juce::Colours::black.withAlpha(0.6f), 8, { 0, 4 }).drawForRectangle(g, r.toNearestInt());
            juce::ColourGradient cg(CandColours::cream.brighter(over ? 0.1f : 0.0f), r.getX(), r.getY(),
                                    CandColours::cream.darker(0.18f), r.getX(), r.getBottom(), false);
            g.setGradientFill(cg);
            g.fillRoundedRectangle(r, 6.0f);
            g.setColour(down ? CandColours::brick : juce::Colour(0xff9c8e72));
            g.drawRoundedRectangle(r, 6.0f, 1.2f);
            return;
        }
        g.setColour(on ? CandColours::brick : (over ? CandColours::panelHi : CandColours::panel));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(down ? CandColours::cream : (on ? CandColours::brickHot : CandColours::brass.withAlpha(0.8f)));
        g.drawRoundedRectangle(r, 3.0f, 1.0f);
    }

    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override { return display((float) buttonHeight * 0.62f); }

private:
    juce::Typeface::Ptr bebas, digitsFace;
};
