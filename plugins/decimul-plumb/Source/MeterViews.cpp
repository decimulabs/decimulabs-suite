#include "MeterViews.h"
#include <algorithm>
#include <cmath>

namespace
{
    const juce::Colour okGreen { 0xff6BE08A };
    const juce::Colour warnRed { 0xffE5533B };

    void fillBackground(juce::Graphics& g, juce::Rectangle<float> area)
    {
        g.setColour(DecimuColours::background);
        g.fillRoundedRectangle(area, 6.0f);
    }
}

// ============================================================ historia

void LoudnessHistoryView::push(float momentary, float shortTerm)
{
    mom[(size_t) head] = momentary;
    st[(size_t) head] = shortTerm;
    head = (head + 1) % historySize;
    filled = std::min(filled + 1, historySize);
}

void LoudnessHistoryView::paint(juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    fillBackground(g, area);

    constexpr float labelW = 34.0f, top = 0.0f, bottom = -48.0f;
    auto plot = area.reduced(8.0f, 10.0f);
    plot.removeFromLeft(labelW);
    auto yOf = [&](float lufs) { return plot.getY() + plot.getHeight() * (top - std::clamp(lufs, bottom, top)) / (top - bottom); };

    g.setFont(juce::Font(juce::FontOptions(10.0f)));
    for (float db = top; db >= bottom; db -= 6.0f)
    {
        const float y = yOf(db);
        g.setColour(DecimuColours::textMuted.withAlpha(0.16f));
        g.drawHorizontalLine((int) y, plot.getX(), plot.getRight());
        g.setColour(DecimuColours::textMuted);
        g.drawText(juce::String((int) db), juce::Rectangle<float>(area.getX() + 2.0f, y - 6.0f, labelW, 12.0f), juce::Justification::centredRight);
    }
    // marcas de tiempo cada 10 s
    for (int s = 10; s < 60; s += 10)
    {
        const float x = plot.getRight() - plot.getWidth() * (float) s / 60.0f;
        g.setColour(DecimuColours::textMuted.withAlpha(0.10f));
        g.drawVerticalLine((int) x, plot.getY(), plot.getBottom());
    }
    g.setColour(DecimuColours::textMuted);
    g.drawText("LOUDNESS (LUFS) - 60 s", juce::Rectangle<float>(plot.getX() + 4.0f, plot.getY() + 2.0f, 200.0f, 12.0f), juce::Justification::centredLeft);

    // meta
    {
        const float y = yOf(target);
        juce::Path line;
        line.startNewSubPath(plot.getX(), y);
        line.lineTo(plot.getRight(), y);
        const float dashes[] = { 6.0f, 4.0f };
        juce::Path dashed;
        juce::PathStrokeType(1.2f).createDashedStroke(dashed, line, dashes, 2);
        g.setColour(DecimuColours::accentSecondarySoft.withAlpha(0.9f));
        g.fillPath(dashed);
        g.drawText("TARGET " + juce::String(target, 0), juce::Rectangle<float>(plot.getRight() - 110.0f, y - 14.0f, 106.0f, 12.0f),
                   juce::Justification::centredRight);
    }

    if (filled < 2)
        return;

    const float step = plot.getWidth() / (float) (historySize - 1);
    auto xAt = [&](int k) { return plot.getRight() - (float) (filled - 1 - k) * step; };
    auto idx = [&](int k) { return (head - filled + k + historySize * 2) % historySize; };

    auto drawSeries = [&](const std::vector<float>& v, juce::Colour c, float thick, bool fill)
    {
        juce::Path p;
        bool started = false;
        for (int k = 0; k < filled; ++k)
        {
            const float val = v[(size_t) idx(k)];
            if (val < bottom - 20.0f) { started = false; continue; }
            const float x = xAt(k), y = yOf(val);
            if (!started) { p.startNewSubPath(x, y); started = true; }
            else p.lineTo(x, y);
        }
        if (fill)
        {
            g.setColour(c.withAlpha(0.18f));
            g.strokePath(p, juce::PathStrokeType(thick));
        }
        else
        {
            g.setColour(c);
            g.strokePath(p, juce::PathStrokeType(thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    };
    drawSeries(mom, DecimuColours::text, 1.0f, true);
    drawSeries(st, DecimuColours::accentPrimary, 2.0f, false);
}

// ============================================================ espectro

SpectrumView::SpectrumView()
{
    for (int i = 0; i < size; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos(2.0f * juce::MathConstants<float>::pi * (float) i / (float) (size - 1));
}

void SpectrumView::pushSamples(const float* l, const float* r, int n)
{
    for (int i = 0; i < n; ++i)
    {
        ring[(size_t) writePos] = 0.5f * (l[i] + r[i]);
        writePos = (writePos + 1) % size;
    }
}

void SpectrumView::update()
{
    for (int i = 0; i < size; ++i)
        work[(size_t) i] = ring[(size_t) ((writePos + i) % size)] * window[(size_t) i];
    std::fill(work.begin() + size, work.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform(work.data(), true);

    const float norm = 4.0f / (float) size;   // seno a 0 dBFS = 0 dB (ganancia coherente de Hann 0.5)
    for (int b = 1; b < size / 2; ++b)
    {
        const float freq = (float) (b * sampleRate / size);
        const float tilt = 3.0f * std::log2(std::max(freq, 1.0f) / 1000.0f);
        const float db = juce::Decibels::gainToDecibels(work[(size_t) b] * norm, -140.0f) + tilt;
        float& s = smoothed[(size_t) b];
        s = db > s ? s + 0.7f * (db - s) : s + 0.18f * (db - s);
        float& pk = peak[(size_t) b];
        pk = std::max(s, pk - 0.35f);
    }
}

void SpectrumView::paint(juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    fillBackground(g, area);

    constexpr float labelW = 34.0f, top = 0.0f, bottom = -84.0f;
    auto plot = area.reduced(8.0f, 10.0f);
    plot.removeFromLeft(labelW);
    plot.removeFromBottom(12.0f);
    const float lo = std::log(20.0f), hi = std::log(20000.0f);
    auto xOf = [&](float f) { return plot.getX() + plot.getWidth() * (std::log(f) - lo) / (hi - lo); };
    auto yOf = [&](float db) { return plot.getY() + plot.getHeight() * (top - std::clamp(db, bottom, top)) / (top - bottom); };

    g.setFont(juce::Font(juce::FontOptions(10.0f)));
    for (float db = top; db >= bottom; db -= 12.0f)
    {
        const float y = yOf(db);
        g.setColour(DecimuColours::textMuted.withAlpha(0.16f));
        g.drawHorizontalLine((int) y, plot.getX(), plot.getRight());
        g.setColour(DecimuColours::textMuted);
        g.drawText(juce::String((int) db), juce::Rectangle<float>(area.getX() + 2.0f, y - 6.0f, labelW, 12.0f), juce::Justification::centredRight);
    }
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xOf(f);
        g.setColour(DecimuColours::textMuted.withAlpha(0.12f));
        g.drawVerticalLine((int) x, plot.getY(), plot.getBottom());
        g.setColour(DecimuColours::textMuted);
        g.drawText(f >= 1000.0f ? juce::String((int) (f / 1000.0f)) + "k" : juce::String((int) f),
                   juce::Rectangle<float>(x - 20.0f, plot.getBottom() + 1.0f, 40.0f, 12.0f), juce::Justification::centred);
    }
    g.setColour(DecimuColours::textMuted);
    g.drawText("SPECTRUM dB (+3 dB/oct)", juce::Rectangle<float>(plot.getX() + 4.0f, plot.getY() + 2.0f, 220.0f, 12.0f), juce::Justification::centredLeft);

    // una columna por píxel: el máximo de los bins que caen ahí (en graves, interpolado)
    const int w = (int) plot.getWidth();
    if (w < 4)
        return;
    auto valueAt = [&](const std::vector<float>& v, float f0, float f1)
    {
        const float b0 = f0 * (float) size / (float) sampleRate, b1 = f1 * (float) size / (float) sampleRate;
        if (b1 - b0 < 1.0f)
        {
            const float b = 0.5f * (b0 + b1);
            const int i = std::clamp((int) b, 1, size / 2 - 2);
            const float t = std::clamp(b - (float) i, 0.0f, 1.0f);
            return v[(size_t) i] + t * (v[(size_t) i + 1] - v[(size_t) i]);
        }
        float m = -200.0f;
        for (int i = std::max(1, (int) b0); i <= std::min(size / 2 - 1, (int) b1); ++i) m = std::max(m, v[(size_t) i]);
        return m;
    };

    juce::Path fill, peakLine;
    fill.startNewSubPath(plot.getX(), plot.getBottom());
    for (int x = 0; x <= w; ++x)
    {
        const float f0 = std::exp(lo + (hi - lo) * (float) x / (float) w);
        const float f1 = std::exp(lo + (hi - lo) * (float) (x + 1) / (float) w);
        const float px = plot.getX() + (float) x;
        fill.lineTo(px, yOf(valueAt(smoothed, f0, f1)));
        const float py = yOf(valueAt(peak, f0, f1));
        if (x == 0) peakLine.startNewSubPath(px, py);
        else peakLine.lineTo(px, py);
    }
    fill.lineTo(plot.getRight(), plot.getBottom());
    fill.closeSubPath();
    g.setGradientFill(juce::ColourGradient(DecimuColours::accentPrimary.withAlpha(0.55f), 0.0f, plot.getY(),
                                           DecimuColours::accentSecondary.withAlpha(0.12f), 0.0f, plot.getBottom(), false));
    g.fillPath(fill);
    g.setColour(DecimuColours::text.withAlpha(0.45f));
    g.strokePath(peakLine, juce::PathStrokeType(1.0f));
}

// ============================================================ vectorscopio

void ScopeView::pushSamples(const float* l, const float* r, int n)
{
    for (int i = std::max(0, n - points); i < n; ++i)
    {
        xs[(size_t) head] = (r[i] - l[i]) * 0.70710678f;
        ys[(size_t) head] = (l[i] + r[i]) * 0.70710678f;
        head = (head + 1) % points;
    }
    // escala automática sobre los puntos que se dibujan: baja enseguida si se pasa, sube despacio
    float pk = 0.0f;
    for (int i = 0; i < points; ++i)
        pk = std::max(pk, xs[(size_t) i] * xs[(size_t) i] + ys[(size_t) i] * ys[(size_t) i]);
    pk = std::sqrt(pk);
    const float wanted = std::clamp(0.9f / std::max(pk, 1.0e-4f), 1.0f, 40.0f);
    scale = wanted < scale ? wanted : scale + 0.03f * (wanted - scale);
}

void ScopeView::paint(juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    fillBackground(g, area);

    auto corrArea = area.removeFromBottom(34.0f).reduced(10.0f, 6.0f);
    auto sq = area.reduced(10.0f);
    const float side = std::min(sq.getWidth(), sq.getHeight());
    sq = sq.withSizeKeepingCentre(side, side);
    const auto c = sq.getCentre();
    const float rad = side * 0.5f;

    g.setColour(DecimuColours::textMuted.withAlpha(0.18f));
    g.drawEllipse(sq, 1.0f);
    g.drawEllipse(sq.reduced(rad * 0.5f), 1.0f);
    g.drawLine(c.x, sq.getY(), c.x, sq.getBottom(), 1.0f);
    g.drawLine(sq.getX(), c.y, sq.getRight(), c.y, 1.0f);
    const float d = rad * 0.70710678f;
    g.drawLine(c.x - d, c.y - d, c.x + d, c.y + d, 1.0f);
    g.drawLine(c.x + d, c.y - d, c.x - d, c.y + d, 1.0f);

    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    g.setColour(DecimuColours::textMuted);
    g.drawText("M", juce::Rectangle<float>(c.x - 10.0f, sq.getY() + 2.0f, 20.0f, 12.0f), juce::Justification::centred);
    g.drawText("L", juce::Rectangle<float>(c.x - d - 14.0f, c.y - d - 14.0f, 14.0f, 12.0f), juce::Justification::centred);
    g.drawText("R", juce::Rectangle<float>(c.x + d, c.y - d - 14.0f, 14.0f, 12.0f), juce::Justification::centred);
    g.drawText("+S", juce::Rectangle<float>(sq.getRight() - 22.0f, c.y - 14.0f, 22.0f, 12.0f), juce::Justification::centred);
    g.drawText("-S", juce::Rectangle<float>(sq.getX(), c.y - 14.0f, 22.0f, 12.0f), juce::Justification::centred);

    g.setColour(DecimuColours::accentPrimary.withAlpha(0.55f));
    for (int i = 0; i < points; ++i)
    {
        const float x = std::clamp(xs[(size_t) i] * scale, -1.0f, 1.0f), y = std::clamp(ys[(size_t) i] * scale, -1.0f, 1.0f);
        g.fillRect(c.x + x * rad - 0.75f, c.y - y * rad - 0.75f, 1.5f, 1.5f);
    }

    // correlación
    shownCorrelation += 0.3f * (correlation - shownCorrelation);
    g.setColour(DecimuColours::panel);
    g.fillRoundedRectangle(corrArea, 3.0f);
    const float mid = corrArea.getCentreX();
    const float pos = mid + corrArea.getWidth() * 0.5f * std::clamp(shownCorrelation, -1.0f, 1.0f);
    g.setColour(shownCorrelation < 0.0f ? warnRed : okGreen);
    g.fillRect(juce::Rectangle<float>(std::min(mid, pos), corrArea.getY() + 3.0f, std::abs(pos - mid), corrArea.getHeight() - 6.0f));
    g.setColour(DecimuColours::text);
    g.fillRect(pos - 1.0f, corrArea.getY(), 2.0f, corrArea.getHeight());
    g.setColour(DecimuColours::textMuted);
    g.drawVerticalLine((int) mid, corrArea.getY(), corrArea.getBottom());
    g.setFont(juce::Font(juce::FontOptions(10.0f)));
    g.drawText("-1", corrArea.withWidth(18.0f).translated(2.0f, 0.0f), juce::Justification::centredLeft);
    g.drawText("+1", corrArea.withTrimmedLeft(corrArea.getWidth() - 20.0f), juce::Justification::centredLeft);
    g.setColour(DecimuColours::text);
    g.drawText("CORR " + juce::String(shownCorrelation, 2),
               juce::Rectangle<float>(area.getX(), corrArea.getY() - 16.0f, area.getWidth(), 12.0f), juce::Justification::centred);
}

// ============================================================ pico real

void TruePeakBar::setLevel(float db)
{
    level = std::max(db, level - 1.2f);   // cae 1.2 dB por cuadro (~36 dB/s)
    if (db >= hold) { hold = db; holdFrames = 45; }
    else if (--holdFrames <= 0) hold = std::max(-120.0f, hold - 0.8f);
}

void TruePeakBar::paint(juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    fillBackground(g, area);
    auto bar = area.reduced(6.0f, 8.0f);
    bar.removeFromBottom(14.0f);
    constexpr float top = 3.0f, bottom = -40.0f;
    auto yOf = [&](float db) { return bar.getY() + bar.getHeight() * (top - std::clamp(db, bottom, top)) / (top - bottom); };

    g.setColour(DecimuColours::panel);
    g.fillRect(bar);
    const float y = yOf(level);
    g.setGradientFill(juce::ColourGradient(warnRed, 0.0f, yOf(0.0f), okGreen, 0.0f, yOf(-18.0f), false));
    g.fillRect(juce::Rectangle<float>(bar.getX(), y, bar.getWidth(), bar.getBottom() - y));
    g.setColour(hold > ceiling ? warnRed : DecimuColours::text);
    g.fillRect(bar.getX(), yOf(hold) - 1.0f, bar.getWidth(), 2.0f);
    g.setColour(DecimuColours::accentSecondarySoft);
    g.fillRect(bar.getX() - 3.0f, yOf(ceiling) - 0.75f, bar.getWidth() + 6.0f, 1.5f);

    g.setFont(juce::Font(juce::FontOptions(10.0f)));
    g.setColour(DecimuColours::textMuted);
    g.drawText("TP", juce::Rectangle<float>(area.getX(), area.getBottom() - 18.0f, area.getWidth(), 12.0f), juce::Justification::centred);
}
