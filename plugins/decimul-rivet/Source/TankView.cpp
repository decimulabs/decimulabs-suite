#include "TankView.h"
#include <cmath>

void TankView::setState(bool springMode, float wetLevel, float rt60Seconds, float predelayMs, float toneAmount)
{
    spring = springMode;
    level = wetLevel;
    rt60 = rt60Seconds;
    predelay = predelayMs;
    tone = toneAmount;
    // el dibujo sube rápido y cae despacio (como la cola)
    shown = level > shown ? level : shown * 0.9f;
    phase += 0.35;
}

void TankView::paint(juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour(DecimuColours::background);
    g.fillRoundedRectangle(area, 6.0f);

    auto inner = area.reduced(14.0f, 12.0f);
    auto decayArea = inner.removeFromBottom(inner.getHeight() * 0.30f);
    inner.removeFromBottom(10.0f);

    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    g.setColour(DecimuColours::textMuted);
    g.drawText(spring ? "SPRING TANK" : "PLATE", inner.removeFromTop(14.0f), juce::Justification::centredLeft);

    if (spring) paintSprings(g, inner);
    else paintPlate(g, inner);
    paintDecay(g, decayArea);
}

void TankView::paintPlate(juce::Graphics& g, juce::Rectangle<float> r)
{
    const auto plate = r.reduced(r.getWidth() * 0.10f, r.getHeight() * 0.14f);
    const float amp = std::min(1.0f, shown * 3.0f);

    // chapa
    juce::ColourGradient grad(DecimuColours::panel.brighter(0.25f), plate.getX(), plate.getY(),
                              DecimuColours::panel.darker(0.2f), plate.getRight(), plate.getBottom(), false);
    g.setGradientFill(grad);
    g.fillRect(plate);
    g.setColour(DecimuColours::textMuted.withAlpha(0.5f));
    g.drawRect(plate, 1.0f);

    // ondas desde el punto donde entra la señal (el "transductor")
    const juce::Point<float> src(plate.getX() + plate.getWidth() * 0.32f, plate.getY() + plate.getHeight() * 0.42f);
    g.saveState();
    g.reduceClipRegion(plate.toNearestInt());
    for (int k = 0; k < 9; ++k)
    {
        const float rad = (float) std::fmod(phase * 14.0 + k * 38.0, 9 * 38.0);
        const float a = amp * (1.0f - rad / (9 * 38.0f));
        if (a <= 0.01f) continue;
        g.setColour(DecimuColours::accentPrimary.withAlpha(0.65f * a));
        g.drawEllipse(src.x - rad, src.y - rad * 0.62f, rad * 2.0f, rad * 1.24f, 1.4f);
    }
    g.restoreState();

    // remaches y resortes de suspensión en las esquinas
    for (auto corner : { plate.getTopLeft(), plate.getTopRight(), plate.getBottomLeft(), plate.getBottomRight() })
    {
        const juce::Point<float> anchor(corner.x + (corner.x < plate.getCentreX() ? -18.0f : 18.0f),
                                        corner.y + (corner.y < plate.getCentreY() ? -14.0f : 14.0f));
        g.setColour(DecimuColours::textMuted.withAlpha(0.7f));
        g.drawLine(juce::Line<float>(anchor, corner), 1.2f);
        g.setColour(DecimuColours::text);
        g.fillEllipse(juce::Rectangle<float>(7.0f, 7.0f).withCentre(corner));
        g.setColour(DecimuColours::background);
        g.fillEllipse(juce::Rectangle<float>(2.5f, 2.5f).withCentre(corner));
    }
}

void TankView::paintSprings(juce::Graphics& g, juce::Rectangle<float> r)
{
    const float amp = std::min(1.0f, shown * 3.0f);
    auto body = r.reduced(r.getWidth() * 0.06f, r.getHeight() * 0.10f);
    // tanque
    g.setColour(DecimuColours::panel.brighter(0.1f));
    g.fillRoundedRectangle(body, 5.0f);
    g.setColour(DecimuColours::textMuted.withAlpha(0.5f));
    g.drawRoundedRectangle(body, 5.0f, 1.0f);

    const float left = body.getX() + 26.0f, right = body.getRight() - 26.0f;
    for (int s = 0; s < 3; ++s)
    {
        const float y = body.getY() + body.getHeight() * (0.25f + 0.25f * (float) s);
        const float coilH = 7.0f;
        juce::Path p;
        const int turns = 70;
        for (int i = 0; i <= turns * 8; ++i)
        {
            const float t = (float) i / (float) (turns * 8);
            const float x = left + (right - left) * t;
            // la vibración: una onda que viaja por el resorte, más fuerte en el medio
            const float wobble = amp * 6.0f * std::sin((float) (t * 18.0 - phase * (1.6 + 0.3 * s)))
                                 * std::sin(t * juce::MathConstants<float>::pi);
            const float yy = y + coilH * std::sin(t * turns * juce::MathConstants<float>::twoPi) + wobble;
            if (i == 0) p.startNewSubPath(x, yy);
            else p.lineTo(x, yy);
        }
        g.setColour(DecimuColours::accentPrimary.withAlpha(0.35f + 0.6f * amp));
        g.strokePath(p, juce::PathStrokeType(1.1f));
        // soportes
        g.setColour(DecimuColours::text);
        g.fillRect(juce::Rectangle<float>(6.0f, 18.0f).withCentre({ left - 4.0f, y }));
        g.fillRect(juce::Rectangle<float>(6.0f, 18.0f).withCentre({ right + 4.0f, y }));
    }
}

void TankView::paintDecay(juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour(DecimuColours::panel);
    g.fillRoundedRectangle(r, 4.0f);
    auto plot = r.reduced(8.0f, 6.0f);
    plot.removeFromTop(14.0f);

    const float total = std::max(1.0f, std::min(12.0f, rt60 * 1.15f + predelay * 0.001f));
    auto xOf = [&](float sec) { return plot.getX() + plot.getWidth() * sec / total; };
    auto yOf = [&](float db) { return plot.getY() + plot.getHeight() * (-std::clamp(db, -60.0f, 0.0f) / 60.0f); };

    g.setColour(DecimuColours::textMuted.withAlpha(0.2f));
    for (float db : { -20.0f, -40.0f })
        g.drawHorizontalLine((int) yOf(db), plot.getX(), plot.getRight());

    juce::Path fill;
    const float pd = predelay * 0.001f;
    fill.startNewSubPath(plot.getX(), plot.getBottom());
    fill.lineTo(xOf(pd), plot.getBottom());
    fill.lineTo(xOf(pd), yOf(0.0f));
    for (int i = 1; i <= 60; ++i)
    {
        const float t = pd + rt60 * (float) i / 60.0f;
        fill.lineTo(xOf(std::min(t, total)), yOf(-60.0f * (float) i / 60.0f));
    }
    fill.lineTo(plot.getRight(), plot.getBottom());
    fill.closeSubPath();
    g.setColour(DecimuColours::accentPrimary.withAlpha(0.25f + 0.2f * tone));
    g.fillPath(fill);

    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    g.setColour(DecimuColours::textMuted);
    g.drawText("DECAY  -60 dB", r.reduced(8.0f, 3.0f).removeFromTop(14.0f), juce::Justification::centredLeft);
    g.setColour(DecimuColours::text);
    g.setFont(juce::Font(juce::FontOptions(18.0f, juce::Font::bold)));
    g.drawText("RT60 " + juce::String(rt60, rt60 < 10.0f ? 1 : 0) + " s", r.reduced(10.0f, 4.0f), juce::Justification::topRight);
}
