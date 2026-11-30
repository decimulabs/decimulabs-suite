#include "BandView.h"
#include "PluginProcessor.h"
#include <cmath>

namespace
{
    constexpr float fLo = 20.0f, fHi = 20000.0f;
    constexpr float dbTop = 0.0f, dbBottom = -84.0f;
}

BandView::BandView(juce::AudioProcessorValueTreeState& state) : apvts(state)
{
    for (int i = 0; i < size; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos(2.0f * juce::MathConstants<float>::pi * (float) i / (float) (size - 1));
}

void BandView::pushSamples(const float* in, const float* out, int n)
{
    for (int i = 0; i < n; ++i)
    {
        ringIn[(size_t) writePos] = in[i];
        ringOut[(size_t) writePos] = out[i];
        writePos = (writePos + 1) % size;
    }
}

void BandView::update()
{
    auto analyse = [this](const std::vector<float>& ring, std::vector<float>& spec)
    {
        for (int i = 0; i < size; ++i)
            work[(size_t) i] = ring[(size_t) ((writePos + i) % size)] * window[(size_t) i];
        std::fill(work.begin() + size, work.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform(work.data(), true);
        const float norm = 4.0f / (float) size;
        for (int b = 1; b < size / 2; ++b)
        {
            const float freq = (float) (b * sampleRate / size);
            const float db = juce::Decibels::gainToDecibels(work[(size_t) b] * norm, -140.0f) + 3.0f * std::log2(std::max(freq, 1.0f) / 1000.0f);
            float& s = spec[(size_t) b];
            s = db > s ? s + 0.6f * (db - s) : s + 0.15f * (db - s);
        }
    };
    analyse(ringIn, specIn);
    analyse(ringOut, specOut);
}

juce::Rectangle<float> BandView::plotArea() const
{
    auto r = getLocalBounds().toFloat().reduced(10.0f, 8.0f);
    r.removeFromBottom(14.0f);
    r.removeFromLeft(26.0f);
    return r;
}

float BandView::xOf(float f) const
{
    const auto p = plotArea();
    return p.getX() + p.getWidth() * std::log(f / fLo) / std::log(fHi / fLo);
}

float BandView::fOf(float x) const
{
    const auto p = plotArea();
    return fLo * std::pow(fHi / fLo, std::clamp((x - p.getX()) / p.getWidth(), 0.0f, 1.0f));
}

int BandView::crossoverNear(float x) const
{
    const float a = xOf(param(ParamIDs::lowXover)), b = xOf(param(ParamIDs::highXover));
    if (std::abs(x - a) < 10.0f) return 0;
    if (std::abs(x - b) < 10.0f) return 1;
    return -1;
}

void BandView::mouseMove(const juce::MouseEvent& e)
{
    setMouseCursor(crossoverNear((float) e.x) >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void BandView::mouseDown(const juce::MouseEvent& e)
{
    dragging = crossoverNear((float) e.x);
    if (dragging >= 0)
        apvts.getParameter(dragging == 0 ? ParamIDs::lowXover : ParamIDs::highXover)->beginChangeGesture();
}

void BandView::mouseDrag(const juce::MouseEvent& e)
{
    if (dragging < 0)
        return;
    auto* p = apvts.getParameter(dragging == 0 ? ParamIDs::lowXover : ParamIDs::highXover);
    float f = fOf((float) e.x);
    // que no se crucen
    if (dragging == 0) f = std::min(f, param(ParamIDs::highXover) / 1.5f);
    else f = std::max(f, param(ParamIDs::lowXover) * 1.5f);
    p->setValueNotifyingHost(p->convertTo0to1(f));
    repaint();
}

void BandView::mouseUp(const juce::MouseEvent&)
{
    if (dragging >= 0)
        apvts.getParameter(dragging == 0 ? ParamIDs::lowXover : ParamIDs::highXover)->endChangeGesture();
    dragging = -1;
}

void BandView::paint(juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour(DecimuColours::background);
    g.fillRoundedRectangle(area, 6.0f);
    const auto plot = plotArea();
    auto yOf = [&](float db) { return plot.getY() + plot.getHeight() * (dbTop - std::clamp(db, dbBottom, dbTop)) / (dbTop - dbBottom); };

    const float x1 = xOf(param(ParamIDs::lowXover)), x2 = xOf(param(ParamIDs::highXover));
    const float edges[4] = { plot.getX(), x1, x2, plot.getRight() };
    const char* names[3] = { "LOW", "MID", "HIGH" };

    // bandas teñidas, con brillo según cuánto saturan
    for (int b = 0; b < 3; ++b)
    {
        const auto r = juce::Rectangle<float>(edges[b], plot.getY(), edges[b + 1] - edges[b], plot.getHeight());
        const bool on = param(ParamIDs::on(b)) > 0.5f;
        g.setColour(KilnColours::band[b].withAlpha(on ? 0.05f + 0.25f * std::min(1.0f, activity[(size_t) b] * 2.5f) : 0.02f));
        g.fillRect(r);
        g.setColour(KilnColours::band[b].withAlpha(on ? 0.9f : 0.35f));
        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        g.drawText(names[b], r.reduced(6.0f, 4.0f).removeFromTop(14.0f), juce::Justification::centredLeft);

        // curva de saturación de la banda (entrada -1..1 en x, salida en y)
        const float drive = std::pow(10.0f, param(ParamIDs::drive(b)) / 20.0f);
        const auto type = (kiln::Type) std::clamp((int) std::lround(param(ParamIDs::type(b))), 0, 2);
        const float w = std::min(64.0f, r.getWidth() - 12.0f);
        if (w > 24.0f)
        {
            auto box = juce::Rectangle<float>(r.getRight() - w - 6.0f, r.getY() + 6.0f, w, w);
            g.setColour(DecimuColours::panel.withAlpha(0.85f));
            g.fillRoundedRectangle(box, 3.0f);
            g.setColour(DecimuColours::textMuted.withAlpha(0.3f));
            g.drawLine(box.getX(), box.getCentreY(), box.getRight(), box.getCentreY(), 0.6f);
            g.drawLine(box.getCentreX(), box.getY(), box.getCentreX(), box.getBottom(), 0.6f);
            juce::Path c;
            for (int i = 0; i <= 40; ++i)
            {
                const float x = -1.0f + 2.0f * (float) i / 40.0f;
                const float h = kiln::Saturator::headroom;
                const float peak = std::max({ 1.0f, std::abs(kiln::shape(type, drive * h) / h), std::abs(kiln::shape(type, -drive * h) / h) });
                const float y = kiln::shape(type, x * drive * h) / h / peak;
                const juce::Point<float> pt(box.getX() + box.getWidth() * (x + 1.0f) * 0.5f, box.getCentreY() - box.getHeight() * 0.45f * y);
                if (i == 0) c.startNewSubPath(pt); else c.lineTo(pt);
            }
            g.setColour(KilnColours::band[b].withAlpha(on ? 1.0f : 0.4f));
            g.strokePath(c, juce::PathStrokeType(1.5f));
        }
    }

    // grilla
    g.setFont(juce::Font(juce::FontOptions(10.0f)));
    for (float db = dbTop; db >= dbBottom; db -= 12.0f)
    {
        g.setColour(DecimuColours::textMuted.withAlpha(0.12f));
        g.drawHorizontalLine((int) yOf(db), plot.getX(), plot.getRight());
        g.setColour(DecimuColours::textMuted);
        g.drawText(juce::String((int) db), juce::Rectangle<float>(area.getX() + 2.0f, yOf(db) - 6.0f, 30.0f, 12.0f), juce::Justification::centredLeft);
    }
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        g.setColour(DecimuColours::textMuted.withAlpha(0.1f));
        g.drawVerticalLine((int) xOf(f), plot.getY(), plot.getBottom());
        g.setColour(DecimuColours::textMuted);
        g.drawText(f >= 1000.0f ? juce::String((int) (f / 1000.0f)) + "k" : juce::String((int) f),
                   juce::Rectangle<float>(xOf(f) - 20.0f, plot.getBottom() + 1.0f, 40.0f, 12.0f), juce::Justification::centred);
    }

    // espectros
    auto curve = [&](const std::vector<float>& spec, bool fill) {
        juce::Path p;
        const int w = (int) plot.getWidth();
        for (int x = 0; x <= w; ++x)
        {
            const float f0 = fOf(plot.getX() + (float) x), f1 = fOf(plot.getX() + (float) x + 1.0f);
            const float b0 = f0 * (float) size / (float) sampleRate, b1 = f1 * (float) size / (float) sampleRate;
            float v;
            if (b1 - b0 < 1.0f)
            {
                const int i = std::clamp((int) b0, 1, size / 2 - 2);
                const float t = std::clamp(b0 - (float) i, 0.0f, 1.0f);
                v = spec[(size_t) i] + t * (spec[(size_t) i + 1] - spec[(size_t) i]);
            }
            else
            {
                v = -200.0f;
                for (int i = std::max(1, (int) b0); i <= std::min(size / 2 - 1, (int) b1); ++i) v = std::max(v, spec[(size_t) i]);
            }
            const float px = plot.getX() + (float) x, py = yOf(v);
            if (x == 0) { if (fill) { p.startNewSubPath(px, plot.getBottom()); p.lineTo(px, py); } else p.startNewSubPath(px, py); }
            else p.lineTo(px, py);
        }
        if (fill) { p.lineTo(plot.getRight(), plot.getBottom()); p.closeSubPath(); }
        return p;
    };
    g.setColour(DecimuColours::textMuted.withAlpha(0.28f));
    g.fillPath(curve(specIn, true));
    g.setColour(DecimuColours::accentPrimary);
    g.strokePath(curve(specOut, false), juce::PathStrokeType(1.4f));

    // cruces arrastrables
    for (int k = 0; k < 2; ++k)
    {
        const float x = k == 0 ? x1 : x2;
        const float f = param(k == 0 ? ParamIDs::lowXover : ParamIDs::highXover);
        g.setColour(DecimuColours::text.withAlpha(dragging == k ? 1.0f : 0.7f));
        g.drawLine(x, plot.getY(), x, plot.getBottom(), dragging == k ? 2.0f : 1.2f);
        g.fillEllipse(juce::Rectangle<float>(9.0f, 9.0f).withCentre({ x, plot.getBottom() - 10.0f }));
        g.setFont(juce::Font(juce::FontOptions(11.0f)));
        g.drawText(f >= 1000.0f ? juce::String(f / 1000.0f, 2) + " kHz" : juce::String((int) f) + " Hz",
                   juce::Rectangle<float>(x + 4.0f, plot.getBottom() - 30.0f, 70.0f, 12.0f), juce::Justification::centredLeft);
    }
}
