#include "DecimuLadderMeter.h"

void DecimuLadderMeter::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black);

    constexpr int numSegments = 16;
    constexpr float minDb = -48.0f, maxDb = 0.0f;
    auto segmentsFor = [&](float db)
    {
        const float norm = juce::jlimit(0.0f, 1.0f, (db - minDb) / (maxDb - minDb));
        return juce::roundToInt(norm * (float) numSegments);
    };
    const int litSegments = segmentsFor(levelDb);
    const int peakSegment = segmentsFor(peakDb) - 1;

    auto bounds = getLocalBounds();
    // LED de clip arriba de todo (queda prendido ~2 s si la señal pasó 0 dBFS)
    auto clipRect = bounds.removeFromTop(juce::jmax(4, bounds.getWidth() / 2));
    bounds.removeFromTop(2);
    g.setColour(clipFrames > 0 ? DecimuColours::accentRec : DecimuColours::accentRec.withAlpha(0.12f));
    g.fillRect(clipRect);

    constexpr int segGap = 1;
    const int segHeight = juce::jmax(1, (bounds.getHeight() - segGap * (numSegments - 1)) / numSegments);

    for (int i = 0; i < numSegments; ++i)
    {
        // i = 0 es el segmento de más abajo.
        auto segRect = juce::Rectangle<int>(bounds.getX(),
                                             bounds.getBottom() - (i + 1) * (segHeight + segGap) + segGap,
                                             bounds.getWidth(), segHeight);
        juce::Colour c = DecimuColours::accentPrimary;
        if (i >= numSegments - 2)      c = DecimuColours::accentRec;   // últimos 2: zona de clip
        else if (i >= numSegments - 5) c = juce::Colours::yellow;      // siguientes 3

        const bool lit = i < litSegments || (i == peakSegment && peakSegment >= 0);
        g.setColour(lit ? c : DecimuColours::textMuted.withAlpha(0.15f));
        g.fillRect(segRect);
    }
}
