#include "PluginEditor.h"
#include "BinaryData.h"

namespace
{
    juce::String u8(const char* s) { return juce::String(juce::CharPointer_UTF8(s)); }

    juce::String fmt(float v, int decimals = 1)
    {
        return v <= -150.0f ? juce::String("--.-") : juce::String(v, decimals);
    }

    const juce::Colour okGreen { 0xff6BE08A };
    const juce::Colour warnYellow { 0xffFFD25A };
    const juce::Colour warnRed { 0xffE5533B };
}

DecimulPlumbEditor::DecimulPlumbEditor(DecimulPlumbProcessor& p)
    : juce::AudioProcessorEditor(&p), processorRef(p)
{
    setLookAndFeel(&lookAndFeel);

    wordmarkImage = juce::ImageFileFormat::loadFrom(BinaryData::wordmark_png, (size_t) BinaryData::wordmark_pngSize);
    dogImage = juce::ImageFileFormat::loadFrom(BinaryData::dog_png, (size_t) BinaryData::dog_pngSize);

    addAndMakeVisible(history);
    addAndMakeVisible(spectrum);
    addAndMakeVisible(scope);
    addAndMakeVisible(tpBar);

    auto* targetParam = dynamic_cast<juce::AudioParameterChoice*>(processorRef.apvts.getParameter(ParamIDs::target));
    targetBox.addItemList(targetParam->choices, 1);
    addAndMakeVisible(targetBox);
    targetAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processorRef.apvts, ParamIDs::target, targetBox);

    playOnlyPill.setClickingTogglesState(true);
    addAndMakeVisible(playOnlyPill);
    playOnlyAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processorRef.apvts, ParamIDs::playOnly, playOnlyPill);
    resetPill.onClick = [this]
    {
        processorRef.requestReset();
        history.repaint();
    };
    addAndMakeVisible(resetPill);

    tips.add(targetBox,
             "Target: the platform you are mastering for. Each one turns songs up or down to its own loudness (in LUFS) and recommends a true-peak ceiling. The panel on the left tells you how your song compares.",
             "Meta: la plataforma para la que masterizás. Cada una sube o baja las canciones a su propio loudness (en LUFS) y recomienda un techo de pico real. El panel de la izquierda te dice cómo queda tu canción.");
    tips.add(playOnlyPill,
             "Play only: the integrated loudness and the range only add up while the song is playing, so stopping or moving around does not spoil the reading. Off: it measures all the time.",
             "Play only: el integrado y el rango solo suman mientras la canción está sonando, así parar o moverte no arruina la lectura. Apagado: mide todo el tiempo.");
    tips.add(resetPill, "Reset: clears the integrated loudness, the range and the maximums to start a new measurement (play the song from the start).",
             "Reset: borra el integrado, el rango y los máximos para empezar una medición nueva (reproducí la canción desde el principio).");
    tips.add(history,
             "Loudness over the last 60 seconds. Coloured line: short-term (3 s). Grey: momentary (0.4 s). Dashed line: the platform target.",
             "Loudness de los últimos 60 segundos. Línea de color: corto plazo (3 s). Gris: momentáneo (0,4 s). Línea punteada: la meta de la plataforma.");
    tips.add(spectrum,
             "Spectrum of L+R, tilted +3 dB per octave so that a balanced mix looks roughly flat. The thin line holds the recent peaks.",
             "Espectro de L+R, inclinado +3 dB por octava para que una mezcla equilibrada se vea más o menos pareja. La línea fina guarda los picos recientes.");
    tips.add(scope,
             "Vectorscope: mono sound is a vertical line, wide sound opens to the sides, a horizontal line means the channels cancel each other. Correlation: +1 mono, 0 very wide, below 0 phase problems (it will lose bass in mono).",
             "Vectorscopio: el sonido mono es una línea vertical, lo ancho se abre a los costados, una línea horizontal es que los canales se cancelan. Correlación: +1 mono, 0 muy ancho, debajo de 0 problemas de fase (en mono pierde graves).");
    tips.add(tpBar,
             "True peak (dBTP): the real peak between samples, measured with oversampling. The blue mark is the platform ceiling.",
             "Pico real (dBTP): el pico verdadero entre muestras, medido con sobremuestreo. La marca azul es el techo de la plataforma.");
    addAndMakeVisible(tips.getSwitch());

    // pulida v0.2: ventana escalable de 75 a 150 %
    content.adoptChildrenOf(*this, [this](juce::Graphics& g) { paintContent(g); });
    tips.add(content.getSizeButton(), "Window size: 75, 100, 125 or 150 %. You can also drag the corner.",
             "Tamaño de la ventana: 75, 100, 125 o 150 %. También se puede arrastrar la esquina.");
    content.setupResizing(*this);
    setSize(1200, 700);
    startTimerHz(30);
}

DecimulPlumbEditor::~DecimulPlumbEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void DecimulPlumbEditor::paintContent(juce::Graphics& g)
{
    auto full = this->content.base().toFloat();
    DecimuChrome::paintChassisBackground(g, full, 14.0f);
    DecimuChrome::paintRackHandles(g, full);
    DecimuChrome::paintCornerScrews(g, full, 12.0f);

    DecimuChrome::paintCompartment(g, topbarRect.toFloat(), false, 8.0f);
    DecimuChrome::paintCompartment(g, numbersRect.toFloat(), true, 8.0f);
    DecimuChrome::paintCompartment(g, centreRect.toFloat(), false, 8.0f);
    DecimuChrome::paintCompartment(g, scopeRect.toFloat(), false, 8.0f);

    auto logoArea = headerLogoArea;
    if (dogImage.isValid())
    {
        auto dogArea = logoArea.removeFromLeft(logoArea.getHeight());
        g.drawImage(dogImage, dogArea.toFloat(), juce::RectanglePlacement::centred);
        logoArea.removeFromLeft(8);
    }
    if (wordmarkImage.isValid())
    {
        auto wordmarkArea = logoArea.removeFromLeft(juce::jmin(logoArea.getWidth(), 200)).reduced(0, 7);
        g.drawImage(wordmarkImage, wordmarkArea.toFloat(), juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid);
        logoArea.removeFromLeft(18);
    }
    g.setColour(DecimuColours::accentPrimary);
    g.setFont(lookAndFeel.monoFont(22.0f));
    g.drawText("PLUMB", logoArea, juce::Justification::centredLeft);
    {
        const int nameW = juce::GlyphArrangement::getStringWidthInt(lookAndFeel.monoFont(22.0f), "PLUMB");
        g.setColour(DecimuColours::textMuted);
        g.setFont(lookAndFeel.monoFont(15.0f));
        g.drawText("0.2", logoArea.withTrimmedLeft(nameW + 10), juce::Justification::centredLeft);
    }

    paintNumbers(g, numbersRect.reduced(16, 12));

    g.setColour(DecimuColours::textMuted);
    g.setFont(lookAndFeel.monoFont(13.0f));
    auto footer = this->content.base().removeFromBottom(22).reduced(16, 3);
    g.drawText("DECIMULABS - PLUMB - EBU R128 / ITU-R BS.1770 - GPLv3", footer, juce::Justification::centredLeft);
    g.drawText("decimulabs.com", footer, juce::Justification::centredRight);
}

void DecimulPlumbEditor::paintNumbers(juce::Graphics& g, juce::Rectangle<int> area)
{
    const bool es = tips.getLanguage() == DecimuLang::Lang::es;
    const int idx = std::clamp((int) processorRef.apvts.getRawParameterValue(ParamIDs::target)->load(), 0, (int) plumb::targets().size() - 1);
    const auto& t = plumb::targets()[(size_t) idx];
    const juce::String name(t.name);
    const auto& r = readings;
    const bool haveI = r.integrated > -150.0f;
    const float diff = haveI ? r.integrated - (float) t.lufs : 0.0f;
    const bool tpOver = r.truePeakMaxDb > (float) t.ceiling;

    auto caption = [&](juce::Rectangle<int> a, const juce::String& s)
    {
        g.setColour(DecimuColours::textMuted);
        g.setFont(lookAndFeel.monoFont(14.0f));
        g.drawText(s, a, juce::Justification::centredLeft);
    };

    // ---- integrado ----
    caption(area.removeFromTop(18), "INTEGRATED  LUFS");
    {
        auto big = area.removeFromTop(64);
        g.setColour(haveI ? DecimuColours::text : DecimuColours::textMuted);
        g.setFont(lookAndFeel.monoFont(64.0f));
        g.drawText(fmt(r.integrated), big, juce::Justification::centredLeft);
        if (!r.integrating)
        {
            g.setColour(warnYellow);
            g.setFont(lookAndFeel.monoFont(13.0f));
            g.drawText(es ? "EN PAUSA" : "PAUSED", big.removeFromTop(18), juce::Justification::topRight);
        }
    }
    {
        auto line = area.removeFromTop(22);
        if (haveI)
        {
            const float ad = std::abs(diff);
            g.setColour(ad <= 1.0f ? okGreen : warnYellow);
            g.setFont(lookAndFeel.monoFont(16.0f));
            g.drawText((diff >= 0.0f ? "+" : "") + juce::String(diff, 1) + " LU  vs  " + name + " " + juce::String(t.lufs, 0),
                       line, juce::Justification::centredLeft);
        }
    }
    area.removeFromTop(12);

    // ---- grilla de valores ----
    struct Cell { juce::String label, value; juce::Colour colour; };
    const Cell cells[] = {
        { "SHORT-TERM", fmt(r.shortTerm), DecimuColours::accentPrimary },
        { "MOMENTARY", fmt(r.momentary), DecimuColours::text },
        { "RANGE (LRA)", haveI ? juce::String(r.lra, 1) + " LU" : juce::String("--.-"), DecimuColours::text },
        { "TRUE PEAK MAX", fmt(r.truePeakMaxDb) + " dBTP", tpOver ? warnRed : DecimuColours::text },
        { "MAX SHORT", fmt(r.shortTermMax), DecimuColours::text },
        { "MAX MOMENTARY", fmt(r.momentaryMax), DecimuColours::text },
    };
    const int cellH = 50;
    for (int i = 0; i < 6; i += 2)
    {
        auto row = area.removeFromTop(cellH);
        for (int k = 0; k < 2; ++k)
        {
            auto cell = row.removeFromLeft(row.getWidth() / (2 - k)).reduced(0, 2);
            caption(cell.removeFromTop(16), cells[i + k].label);
            g.setColour(cells[i + k].colour);
            g.setFont(lookAndFeel.monoFont(26.0f));
            g.drawText(cells[i + k].value, cell, juce::Justification::centredLeft);
        }
    }
    area.removeFromTop(10);

    // ---- veredicto ----
    auto box = area.reduced(0, 2);
    g.setColour(DecimuColours::background.withAlpha(0.7f));
    g.fillRoundedRectangle(box.toFloat(), 6.0f);
    box = box.reduced(10, 8);

    juce::String loud, peak;
    juce::Colour loudColour = DecimuColours::text;
    if (!haveI)
    {
        loud = es ? u8("Todavía no hay integrado: reproducí la canción entera desde el principio.")
                  : u8("No integrated reading yet: play the whole song from the start.");
        loudColour = DecimuColours::textMuted;
    }
    else if (diff > 0.5f)
    {
        loud = es ? name + u8(" la va a bajar ") + juce::String(diff, 1) + u8(" dB. Pasarte de la meta no te da más volumen: solo perdés dinámica.")
                  : name + " will turn it down " + juce::String(diff, 1) + " dB. Going over the target gives you no extra loudness, only less dynamics.";
        loudColour = diff > 3.0f ? warnYellow : DecimuColours::text;
    }
    else if (diff < -0.5f)
    {
        loud = es ? u8("Está ") + juce::String(-diff, 1) + u8(" dB debajo de la meta de ") + name + u8(": va a sonar más bajo que otras canciones en la misma lista.")
                  : juce::String(-diff, 1) + " dB under the " + name + " target: it will sound quieter than other songs in the same playlist.";
        loudColour = diff < -3.0f ? warnYellow : DecimuColours::text;
    }
    else
    {
        loud = es ? u8("En la meta de ") + name + "." : "On the " + name + " target.";
        loudColour = okGreen;
    }

    if (r.truePeakMaxDb > -150.0f)
    {
        if (tpOver)
            peak = es ? u8("Pico real ") + juce::String(r.truePeakMaxDb, 1) + u8(" dBTP: pasa el techo de ") + juce::String(t.ceiling, 0)
                            + u8(" dBTP. Puede distorsionar cuando la plataforma lo convierte a MP3 o AAC.")
                      : "True peak " + juce::String(r.truePeakMaxDb, 1) + " dBTP: over the " + juce::String(t.ceiling, 0)
                            + " dBTP ceiling. It may distort when the platform converts it to MP3 or AAC.";
        else
            peak = es ? u8("Pico real dentro del techo (") + juce::String(t.ceiling, 0) + " dBTP)."
                      : "True peak within the ceiling (" + juce::String(t.ceiling, 0) + " dBTP).";
    }

    g.setFont(juce::Font(juce::FontOptions(15.0f)));
    g.setColour(loudColour);
    auto top = box.removeFromTop(box.getHeight() * 60 / 100);
    g.drawFittedText(loud, top, juce::Justification::topLeft, 4, 0.9f);
    g.setColour(tpOver ? warnRed : okGreen.withAlpha(peak.isEmpty() ? 0.0f : 1.0f));
    g.drawFittedText(peak, box, juce::Justification::topLeft, 3, 0.9f);
}

void DecimulPlumbEditor::resized()
{
    content.fit(*this);
    layoutContent();
}

void DecimulPlumbEditor::layoutContent()
{
    content.getSizeButton().setBounds(content.base().removeFromBottom(22).reduced(16, 2).removeFromRight(190).removeFromLeft(54));
    tips.layout(this->content.base());

    auto content = this->content.base().reduced(22, 18);
    content.removeFromBottom(8);

    topbarRect = content.removeFromTop(54);
    content.removeFromTop(8);

    auto header = topbarRect.reduced(10, 9);
    resetPill.setBounds(header.removeFromRight(90).reduced(2, 2));
    header.removeFromRight(6);
    playOnlyPill.setBounds(header.removeFromRight(120).reduced(2, 2));
    header.removeFromRight(10);
    targetBox.setBounds(header.removeFromRight(250).reduced(2, 3));
    header.removeFromRight(10);
    headerLogoArea = header;

    constexpr int gap = 8;
    numbersRect = content.removeFromLeft(std::clamp(content.getWidth() * 27 / 100, 290, 380));
    content.removeFromLeft(gap);
    scopeRect = content.removeFromRight(std::clamp(content.getWidth() * 33 / 100, 280, 420));
    content.removeFromRight(gap);
    centreRect = content;

    {
        auto c = centreRect.reduced(8);
        history.setBounds(c.removeFromTop(c.getHeight() * 46 / 100));
        c.removeFromTop(8);
        spectrum.setBounds(c);
    }
    {
        auto s = scopeRect.reduced(8);
        tpBar.setBounds(s.removeFromRight(40));
        s.removeFromRight(6);
        scope.setBounds(s);
    }
}

void DecimulPlumbEditor::timerCallback()
{
    spectrum.setSampleRate(processorRef.getSampleRate() > 0.0 ? processorRef.getSampleRate() : 48000.0);

    int n;
    while ((n = processorRef.readAudio(scratchL.data(), scratchR.data(), (int) scratchL.size())) > 0)
    {
        spectrum.pushSamples(scratchL.data(), scratchR.data(), n);
        scope.pushSamples(scratchL.data(), scratchR.data(), n);
        if (n < (int) scratchL.size())
            break;
    }
    spectrum.update();

    DecimulPlumbProcessor::HistoryPoint pts[256];
    while ((n = processorRef.readHistory(pts, 256)) > 0)
    {
        for (int i = 0; i < n; ++i)
            history.push(pts[i].momentary, pts[i].shortTerm);
        if (n < 256)
            break;
    }

    readings = processorRef.getReadings();
    const int idx = std::clamp((int) processorRef.apvts.getRawParameterValue(ParamIDs::target)->load(), 0, (int) plumb::targets().size() - 1);
    const auto& t = plumb::targets()[(size_t) idx];
    history.setTarget((float) t.lufs);
    tpBar.setCeiling((float) t.ceiling);
    tpBar.setLevel(processorRef.takeRecentTruePeakDb());
    scope.setCorrelation(readings.correlation);

    history.repaint();
    spectrum.repaint();
    scope.repaint();
    tpBar.repaint();
    content.repaint(numbersRect);
}
