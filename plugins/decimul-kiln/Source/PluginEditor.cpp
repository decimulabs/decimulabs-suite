#include "PluginEditor.h"
#include "BinaryData.h"
#include "Presets.h"

void DecimulKilnEditor::addKnob(Knob& k, const juce::String& paramID, const juce::String& caption, const juce::String& suffix,
                                const char* en, const char* es)
{
    k.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 16);
    k.slider.setTextValueSuffix(suffix);
    addAndMakeVisible(k.slider);
    k.label.setText(caption, juce::dontSendNotification);
    k.label.setJustificationType(juce::Justification::centred);
    k.label.setFont(juce::Font(juce::FontOptions(13.0f)));
    k.label.setColour(juce::Label::textColourId, DecimuColours::text);
    addAndMakeVisible(k.label);
    k.attachment = std::make_unique<SliderAttachment>(processorRef.apvts, paramID, k.slider);
    tips.add(k.slider, en, es);
}

void DecimulKilnEditor::placeKnob(Knob& k, juce::Rectangle<int> cell, int maxSide)
{
    const auto labelCell = cell;
    cell.removeFromTop(18);
    const int side = std::clamp(std::min(cell.getWidth(), cell.getHeight() - 18), 36, maxSide);
    const int width = std::max(side, 60);
    k.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, width, 16);
    const auto sliderBounds = cell.withSizeKeepingCentre(width, side + 18);
    k.slider.setBounds(sliderBounds);
    k.label.setBounds(labelCell.getX(), sliderBounds.getY() - 18, labelCell.getWidth(), 18);
}

DecimulKilnEditor::DecimulKilnEditor(DecimulKilnProcessor& p)
    : juce::AudioProcessorEditor(&p), processorRef(p), view(p.apvts)
{
    setLookAndFeel(&lookAndFeel);
    wordmarkImage = juce::ImageFileFormat::loadFrom(BinaryData::wordmark_png, (size_t) BinaryData::wordmark_pngSize);
    dogImage = juce::ImageFileFormat::loadFrom(BinaryData::dog_png, (size_t) BinaryData::dog_pngSize);

    addAndMakeVisible(view);
    tips.add(view,
             "The three bands over the spectrum (grey: input, line: output). Drag the white lines to move the crossovers. Each band glows when it saturates; the small graph is its saturation curve.",
             "Las tres bandas sobre el espectro (gris: entrada, línea: salida). Arrastrá las líneas blancas para mover los cruces. Cada banda brilla cuando satura; el gráfico chico es su curva de saturación.");

    const char* typeEn[3] = { "TAPE: soft and round, like pushing a tape machine. Odd harmonics, warm compression.",
                              "TUBE: asymmetric, like a valve: adds even harmonics, fuller and sweeter.",
                              "CLIP: clean until it hits the ceiling and then it cuts: firmer and more aggressive." };
    const char* typeEs[3] = { "TAPE: suave y redonda, como empujar una cinta. Armónicos impares, compresión cálida.",
                              "TUBE: asimétrica, como una válvula: suma armónicos pares, más llena y dulce.",
                              "CLIP: limpia hasta que llega al techo y ahí recorta: más firme y agresiva." };
    for (int b = 0; b < 3; ++b)
    {
        auto& s = strips[(size_t) b];
        for (int t = 0; t < 3; ++t)
        {
            auto& pill = s.types[(size_t) t];
            pill.setClickingTogglesState(false);
            pill.onClick = [this, b, t] { setType(b, t); };
            addAndMakeVisible(pill);
            tips.add(pill, typeEn[t], typeEs[t]);
        }
        addKnob(s.drive, ParamIDs::drive(b), "DRIVE", " dB",
                "Drive: how hard this band hits the saturation. With AUTO GAIN on, the level stays about the same and you hear the colour.",
                "Drive: qué tan fuerte entra esta banda a la saturación. Con AUTO GAIN prendido el nivel queda parecido y oís el color.");
        addKnob(s.level, ParamIDs::level(b), "LEVEL", " dB",
                "Level of this band after the saturation (-12 to +12 dB): it also works as an EQ of the three bands.",
                "Nivel de esta banda después de la saturación (-12 a +12 dB): también sirve de ecualizador de las tres bandas.");
        addKnob(s.mix, ParamIDs::bandMix(b), "MIX", " %",
                "Mix of this band: how much saturated signal against the clean one (parallel saturation).",
                "Mix de esta banda: cuánta señal saturada contra la limpia (saturación en paralelo).");
        s.on.setClickingTogglesState(true);
        s.solo.setClickingTogglesState(true);
        addAndMakeVisible(s.on);
        addAndMakeVisible(s.solo);
        s.onAttach = std::make_unique<ButtonAttachment>(processorRef.apvts, ParamIDs::on(b), s.on);
        s.soloAttach = std::make_unique<ButtonAttachment>(processorRef.apvts, ParamIDs::solo(b), s.solo);
        tips.add(s.on, "ON: switches this band's saturation on or off (off, the band passes clean).",
                 "ON: prende o apaga la saturación de esta banda (apagada, la banda pasa limpia).");
        tips.add(s.solo, "SOLO: listen to this band only, to find what you are saturating.",
                 "SOLO: escuchar solo esta banda, para encontrar qué estás saturando.");
    }

    addKnob(mixKnob, ParamIDs::mix, "MIX", " %",
            "Global mix: everything saturated against the original (aligned, with no phase problems).",
            "Mix general: todo lo saturado contra la original (alineadas, sin problemas de fase).");
    autoGainPill.setClickingTogglesState(true);
    addAndMakeVisible(autoGainPill);
    autoGainAttach = std::make_unique<ButtonAttachment>(processorRef.apvts, ParamIDs::autoGain, autoGainPill);
    tips.add(autoGainPill, "AUTO GAIN: compensates the volume the drive adds, so you judge the colour and not the loudness.",
             "AUTO GAIN: compensa el volumen que suma el drive, así juzgás el color y no el volumen.");

    outputSlider.setSliderStyle(juce::Slider::LinearVertical);
    outputSlider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 18);
    addAndMakeVisible(outputSlider);
    outputAttach = std::make_unique<SliderAttachment>(processorRef.apvts, ParamIDs::outputTrim, outputSlider);
    outputLabel.setText("[ OUTPUT ]", juce::dontSendNotification);
    outputLabel.setJustificationType(juce::Justification::centred);
    outputLabel.setColour(juce::Label::textColourId, DecimuColours::text);
    addAndMakeVisible(outputLabel);
    tips.add(outputSlider, "Output trim, -24 to +12 dB.", "Ganancia de salida, -24 a +12 dB.");

    addAndMakeVisible(inputMeter);
    addAndMakeVisible(outputMeter);
    addAndMakeVisible(vuArc);
    addAndMakeVisible(bypassButton);
    bypassAttach = std::make_unique<ButtonAttachment>(processorRef.apvts, ParamIDs::bypass, bypassButton);
    tips.add(bypassButton, "Bypass: the audio passes through untouched (the dot goes grey).", "Bypass: el audio pasa sin tocarse (el punto se pone gris).");
    addAndMakeVisible(tips.getSwitch());

    // pulida v0.2: presets de fábrica con A/B
    presetBar = std::make_unique<DecimuPresetBar>(processorRef.apvts, factoryPresets());
    addAndMakeVisible(*presetBar);
    tips.add(presetBar->getBox(), "Factory presets: a starting point. Then adjust to taste.", "Presets de fábrica: un punto de partida. Después ajustá a gusto.");
    tips.add(presetBar->getSlotButton(0), "A/B: two settings to compare. Switching saves the current one and loads the other (the first time B starts as a copy of A).",
             "A/B: dos ajustes para comparar. Al cambiar se guarda el actual y se carga el otro (la primera vez B arranca como copia de A).");
    tips.add(presetBar->getSlotButton(1), "A/B: two settings to compare.", "A/B: dos ajustes para comparar.");
    // pulida v0.2: ventana escalable de 75 a 150 %
    content.adoptChildrenOf(*this, [this](juce::Graphics& g) { paintContent(g); });
    tips.add(content.getSizeButton(), "Window size: 75, 100, 125 or 150 %. You can also drag the corner.",
             "Tamaño de la ventana: 75, 100, 125 o 150 %. También se puede arrastrar la esquina.");
    content.setupResizing(*this);
    setSize(1200, 720);
    startTimerHz(30);
}

DecimulKilnEditor::~DecimulKilnEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void DecimulKilnEditor::setType(int band, int type)
{
    auto* p = processorRef.apvts.getParameter(ParamIDs::type(band));
    p->beginChangeGesture();
    p->setValueNotifyingHost(p->convertTo0to1((float) type));
    p->endChangeGesture();
}

void DecimulKilnEditor::paintContent(juce::Graphics& g)
{
    auto full = this->content.base().toFloat();
    DecimuChrome::paintChassisBackground(g, full, 14.0f);
    DecimuChrome::paintRackHandles(g, full);
    DecimuChrome::paintCornerScrews(g, full, 12.0f);
    DecimuChrome::paintCompartment(g, topbarRect.toFloat(), false, 8.0f);
    DecimuChrome::paintCompartment(g, viewRect.toFloat(), false, 8.0f);
    for (int b = 0; b < 3; ++b)
    {
        const auto r = strips[(size_t) b].bounds.toFloat();
        DecimuChrome::paintCompartment(g, r, true, 8.0f);
        g.setColour(KilnColours::band[b]);
        g.fillRect(r.reduced(10.0f, 0.0f).removeFromTop(3.0f).translated(0.0f, 6.0f));
        const char* names[3] = { "LOW", "MID", "HIGH" };
        const float lo = b == 0 ? 20.0f : processorRef.apvts.getRawParameterValue(b == 1 ? ParamIDs::lowXover : ParamIDs::highXover)->load();
        const float hi = b == 2 ? 20000.0f : processorRef.apvts.getRawParameterValue(b == 0 ? ParamIDs::lowXover : ParamIDs::highXover)->load();
        auto fmt = [](float f) { return f >= 1000.0f ? juce::String(f / 1000.0f, 1) + "k" : juce::String((int) f); };
        g.setFont(lookAndFeel.monoFont(16.0f));
        g.drawText(juce::String(names[b]) + "  " + fmt(lo) + "-" + fmt(hi) + " Hz", r.reduced(14.0f, 12.0f).removeFromTop(18.0f), juce::Justification::centredLeft);
    }
    DecimuChrome::paintCompartment(g, globalRect.toFloat(), true, 8.0f);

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
    g.drawText("KILN", logoArea, juce::Justification::centredLeft);
    {
        const int nameW = juce::GlyphArrangement::getStringWidthInt(lookAndFeel.monoFont(22.0f), "KILN");
        g.setColour(DecimuColours::textMuted);
        g.setFont(lookAndFeel.monoFont(15.0f));
        g.drawText("0.2", logoArea.withTrimmedLeft(nameW + 10), juce::Justification::centredLeft);
    }

    g.setColour(DecimuColours::textMuted);
    g.setFont(lookAndFeel.monoFont(13.0f));
    auto footer = this->content.base().removeFromBottom(22).reduced(16, 3);
    g.drawText("DECIMULABS - KILN - GPLv3", footer, juce::Justification::centredLeft);
    g.drawText("decimulabs.com", footer, juce::Justification::centredRight);
}

void DecimulKilnEditor::resized()
{
    content.fit(*this);
    layoutContent();
}

void DecimulKilnEditor::layoutContent()
{
    content.getSizeButton().setBounds(content.base().removeFromBottom(22).reduced(16, 2).removeFromRight(190).removeFromLeft(54));
    tips.layout(this->content.base());
    auto content = this->content.base().reduced(22, 18);
    content.removeFromBottom(8);
    topbarRect = content.removeFromTop(54);
    content.removeFromTop(8);

    auto header = topbarRect.reduced(10, 8);
    bypassButton.setBounds(header.removeFromRight(110));
    vuArc.setBounds(header.removeFromRight(96).reduced(2));
    header.removeFromRight(10);
    header.removeFromRight(14);
    presetBar->setBounds(header.removeFromRight(juce::jmin(300, header.getWidth() / 2)).reduced(0, 6));
    headerLogoArea = header;

    constexpr int gap = 8;
    globalRect = content.removeFromRight(150);
    content.removeFromRight(gap);
    viewRect = content.removeFromTop(content.getHeight() * 44 / 100);
    content.removeFromTop(gap);
    stripsRect = content;
    view.setBounds(viewRect.reduced(8));

    const int sw = (stripsRect.getWidth() - 2 * gap) / 3;
    for (int b = 0; b < 3; ++b)
    {
        auto& s = strips[(size_t) b];
        s.bounds = juce::Rectangle<int>(stripsRect.getX() + b * (sw + gap), stripsRect.getY(), sw, stripsRect.getHeight());
        auto a = s.bounds.reduced(12, 10);
        a.removeFromTop(26);
        auto typesRow = a.removeFromTop(30);
        const int tw = typesRow.getWidth() / 3;
        for (int t = 0; t < 3; ++t)
            s.types[(size_t) t].setBounds(typesRow.removeFromLeft(tw).reduced(3, 1));
        a.removeFromTop(4);
        auto bottomRow = a.removeFromBottom(30);
        s.on.setBounds(bottomRow.removeFromLeft(bottomRow.getWidth() / 2).reduced(3, 1));
        s.solo.setBounds(bottomRow.reduced(3, 1));
        a.removeFromBottom(4);
        const int kw = a.getWidth() / 3;
        placeKnob(s.drive, a.removeFromLeft(kw), 72);
        placeKnob(s.level, a.removeFromLeft(kw), 72);
        placeKnob(s.mix, a, 72);
    }

    {
        auto col = globalRect.reduced(10);
        autoGainPill.setBounds(col.removeFromTop(34).reduced(0, 2));
        col.removeFromTop(4);
        placeKnob(mixKnob, col.removeFromTop(110), 64);
        col.removeFromTop(6);
        outputLabel.setBounds(col.removeFromBottom(20));
        inputMeter.setBounds(col.removeFromLeft(14));
        col.removeFromLeft(3);
        outputMeter.setBounds(col.removeFromLeft(14));
        col.removeFromLeft(3);
        outputSlider.setBounds(col);
    }
}

void DecimulKilnEditor::timerCallback()
{
    view.setSampleRate(processorRef.getSampleRate() > 0.0 ? processorRef.getSampleRate() : 48000.0);
    int n;
    while ((n = processorRef.readAudio(scratchIn.data(), scratchOut.data(), (int) scratchIn.size())) > 0)
    {
        view.pushSamples(scratchIn.data(), scratchOut.data(), n);
        if (n < (int) scratchIn.size())
            break;
    }
    view.update();
    for (int b = 0; b < 3; ++b)
    {
        view.setActivity(b, processorRef.bandActivity[(size_t) b].exchange(0.0f));
        const int type = (int) std::lround(processorRef.apvts.getRawParameterValue(ParamIDs::type(b))->load());
        for (int t = 0; t < 3; ++t)
            strips[(size_t) b].types[(size_t) t].setToggleState(t == type, juce::dontSendNotification);
    }
    view.repaint();
    content.repaint(stripsRect);

    inputMeter.setLevelDb(processorRef.inputPeakDb.load());
    inputMeter.repaint();
    const float outDb = processorRef.outputPeakDb.load();
    outputMeter.setLevelDb(outDb);
    outputMeter.repaint();
    vuArc.setLevelDb(outDb);
    vuArc.repaint();
    bypassButton.repaint();
}
