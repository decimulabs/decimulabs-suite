#include "RideView.h"
#include <cmath>

void RideView::push(float levelDb, float gainDb, float targetDb, bool isActive)
{
    level[(size_t) head] = levelDb;
    gain[(size_t) head] = gainDb;
    target[(size_t) head] = targetDb;
    active[(size_t) head] = isActive;
    head = (head + 1) % historySize;
    filled = std::min(filled + 1, historySize);
}

void RideView::paint(juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour(DecimuColours::background);
    g.fillRoundedRectangle(area, 6.0f);

    constexpr float labelW = 36.0f;
    auto plot = area.reduced(8.0f, 8.0f);
    plot.removeFromLeft(labelW);
    auto levelArea = plot.removeFromTop(plot.getHeight() * 0.62f);
    plot.removeFromTop(18.0f);
    auto rideArea = plot;

    g.setFont(juce::Font(juce::FontOptions(10.0f)));

    // ---- nivel ----
    constexpr float top = 0.0f, bottom = -60.0f;
    auto yL = [&](float db) { return levelArea.getY() + levelArea.getHeight() * (top - std::clamp(db, bottom, top)) / (top - bottom); };
    for (float db = top; db >= bottom; db -= 12.0f)
    {
        const float y = yL(db);
        g.setColour(DecimuColours::textMuted.withAlpha(0.16f));
        g.drawHorizontalLine((int) y, levelArea.getX(), levelArea.getRight());
        g.setColour(DecimuColours::textMuted);
        g.drawText(juce::String((int) db), juce::Rectangle<float>(area.getX() + 2.0f, y - 6.0f, labelW, 12.0f), juce::Justification::centredRight);
    }
    g.setColour(DecimuColours::textMuted);
    g.drawText("LEVEL dB", juce::Rectangle<float>(levelArea.getX() + 4.0f, levelArea.getY() + 2.0f, 120.0f, 12.0f), juce::Justification::centredLeft);

    // ---- ride ----
    auto yR = [&](float db) { return rideArea.getCentreY() - rideArea.getHeight() * 0.5f * std::clamp(db, -rangeDb, rangeDb) / rangeDb; };
    for (float k : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f })
    {
        const float db = k * rangeDb;
        const float y = yR(db);
        g.setColour(DecimuColours::textMuted.withAlpha(k == 0.0f ? 0.45f : 0.16f));
        g.drawHorizontalLine((int) y, rideArea.getX(), rideArea.getRight());
        g.setColour(DecimuColours::textMuted);
        g.drawText((db > 0.0f ? "+" : "") + juce::String(db, std::abs(db - std::round(db)) < 0.05f ? 0 : 1),
                   juce::Rectangle<float>(area.getX() + 2.0f, y - 6.0f, labelW, 12.0f), juce::Justification::centredRight);
    }
    g.drawText("RIDE dB", juce::Rectangle<float>(rideArea.getX() + 4.0f, rideArea.getY() - 15.0f, 120.0f, 12.0f), juce::Justification::centredLeft);

    // floor
    g.setColour(juce::Colour(0xffE5533B).withAlpha(0.55f));
    g.drawHorizontalLine((int) yL(floorDb), levelArea.getX(), levelArea.getRight());
    g.drawText("FLOOR", juce::Rectangle<float>(levelArea.getRight() - 60.0f, yL(floorDb) + 1.0f, 56.0f, 12.0f), juce::Justification::centredRight);

    if (filled < 2)
        return;

    const float step = levelArea.getWidth() / (float) (historySize - 1);
    auto xAt = [&](int k) { return levelArea.getRight() - (float) (filled - 1 - k) * step; };
    auto idx = [&](int k) { return (head - filled + k + historySize * 2) % historySize; };

    // tramos en silencio
    g.setColour(DecimuColours::panel.withAlpha(0.8f));
    for (int k = 0; k < filled; ++k)
        if (!active[(size_t) idx(k)])
            g.fillRect(juce::Rectangle<float>(xAt(k) - step, rideArea.getY(), step + 0.6f, rideArea.getHeight()));

    juce::Path in, out, tgt, ride;
    in.startNewSubPath(xAt(0), levelArea.getBottom());
    for (int k = 0; k < filled; ++k)
    {
        const auto i = (size_t) idx(k);
        const float x = xAt(k);
        in.lineTo(x, yL(level[i]));
        const float o = level[i] + gain[i];
        if (k == 0) { out.startNewSubPath(x, yL(o)); tgt.startNewSubPath(x, yL(target[i])); ride.startNewSubPath(x, yR(gain[i])); }
        else { out.lineTo(x, yL(o)); tgt.lineTo(x, yL(target[i])); ride.lineTo(x, yR(gain[i])); }
    }
    in.lineTo(xAt(filled - 1), levelArea.getBottom());
    in.closeSubPath();

    g.setColour(DecimuColours::textMuted.withAlpha(0.32f));
    g.fillPath(in);

    juce::Path dashed;
    const float dashes[] = { 6.0f, 4.0f };
    juce::PathStrokeType(1.2f).createDashedStroke(dashed, tgt, dashes, 2);
    g.setColour(DecimuColours::accentSecondarySoft);
    g.fillPath(dashed);

    g.setColour(DecimuColours::accentPrimary);
    g.strokePath(out, juce::PathStrokeType(1.8f));
    g.strokePath(ride, juce::PathStrokeType(2.0f));

    // valor actual
    const float last = gain[(size_t) idx(filled - 1)];
    g.setColour(DecimuColours::text);
    g.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold)));
    g.drawText((last >= 0.0f ? "+" : "") + juce::String(last, 1) + " dB", levelArea.reduced(8.0f, 4.0f), juce::Justification::topRight);
}
