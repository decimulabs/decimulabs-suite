#include "PluginEditor.h"
#include "BinaryData.h"
#include "Presets.h"

void DecimulRivetEditor::addKnob(Knob& k, const juce::String& paramID, const juce::String& caption, const juce::String& suffix,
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

void DecimulRivetEditor::placeKnob(Knob& k, juce::Rectangle<int> cell, int maxSide)
{
    const auto labelCell = cell;
    cell.removeFromTop(18);
    const int side = std::clamp(std::min(cell.getWidth(), cell.getHeight() - 18), 40, maxSide);
    const int width = std::max(side, 64);
    k.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, width, 16);
    const auto sliderBounds = cell.withSizeKeepingCentre(width, side + 18);
    k.slider.setBounds(sliderBounds);
    k.label.setBounds(labelCell.getX(), sliderBounds.getY() - 18, labelCell.getWidth(), 18);
}

DecimulRivetEditor::DecimulRivetEditor(DecimulRivetProcessor& p)
    : juce::AudioProcessorEditor(&p), processorRef(p)
{
    setLookAndFeel(&lookAndFeel);
    wordmarkImage = juce::ImageFileFormat::loadFrom(BinaryData::wordmark_png, (size_t) BinaryData::wordmark_pngSize);
    dogImage = juce::ImageFileFormat::loadFrom(BinaryData::dog_png, (size_t) BinaryData::dog_pngSize);

    addAndMakeVisible(view);
    tips.add(view, "The plate or the springs vibrate with the reverb. Below: how the tail falls to -60 dB (after the predelay) and the reverb time (RT60).",
             "La placa o los resortes vibran con la reverb. Abajo: cómo cae la cola hasta -60 dB (después del predelay) y el tiempo de reverberación (RT60).");

    for (auto* pill : { &platePill, &springPill })
    {
        pill->setClickingTogglesState(false);
        addAndMakeVisible(*pill);
    }
    platePill.onClick = [this] { setMode(false); };
    springPill.onClick = [this] { setMode(true); };
    tips.add(platePill, "PLATE: a big sheet of metal, dense and smooth, bright. The classic vocal and snare reverb of the 70s and 80s.",
             "PLATE (placa): una chapa grande de metal, densa y suave, brillante. La reverb clásica de voces y redoblantes de los 70 y 80.");
    tips.add(springPill, "SPRING: the springs inside a guitar amp: metallic, with a 'boing' on every hit. Great for guitars, surf, dub and vintage vocals.",
             "SPRING (resorte): los resortes de un amplificador de guitarra: metálico, con un 'boing' en cada golpe. Ideal para guitarras, surf, dub y voces de época.");

    shakePill.setClickingTogglesState(false);
    shakePill.onClick = [this] { processorRef.requestShake(); };
    addAndMakeVisible(shakePill);
    tips.add(shakePill, "SHAKE: kicks the tank, like bumping a guitar amp (it sounds even with no input). Best on SPRING.",
             "SHAKE: sacude el tanque, como cuando se golpea un amplificador de guitarra (suena aunque no entre nada). Va mejor en SPRING.");

    addKnob(decayKnob, ParamIDs::decay, "DECAY", " %",
            "Decay: how long the tail lasts. The screen shows the time it takes to fall 60 dB (RT60).",
            "Decay: cuánto dura la cola. La pantalla muestra el tiempo que tarda en caer 60 dB (RT60).");
    addKnob(predelayKnob, ParamIDs::predelay, "PREDELAY", " ms",
            "Predelay: a gap before the reverb starts, so the dry sound stays clear in front (20-60 ms on vocals).",
            "Predelay: un espacio antes de que arranque la reverb, así el sonido seco queda claro adelante (20-60 ms en voces).");
    addKnob(sizeKnob, ParamIDs::size, "SIZE", " %",
            "PLATE: size of the plate (bigger is deeper and slower). SPRING: tension (tighter is shorter and faster).",
            "PLATE: tamaño de la placa (más grande, más profunda y lenta). SPRING: tensión (más tenso, más corto y rápido).");
    addKnob(toneKnob, ParamIDs::tone, "TONE", " %",
            "Tone: how bright the tail is. Low is dark and warm, high is bright and metallic.",
            "Tone: qué tan brillante es la cola. Bajo es oscuro y cálido, alto es brillante y metálico.");
    addKnob(charKnob, ParamIDs::character, "MOD", " %",
            "PLATE: MOD, a slow movement that makes the tail richer. SPRING: DRIP, how much the springs 'chirp' on each hit.",
            "PLATE: MOD, un movimiento lento que hace la cola más rica. SPRING: DRIP, cuánto 'chirrían' los resortes en cada golpe.");
    addKnob(lowCutKnob, ParamIDs::lowCut, "LOW CUT", " Hz",
            "Low cut: removes the lows that go into the reverb, so it does not muddy the mix (the dry sound keeps its lows).",
            "Low cut: saca los graves que entran a la reverb, así no embarra la mezcla (el sonido seco conserva sus graves).");
    addKnob(widthKnob, ParamIDs::width, "WIDTH", " %",
            "Width of the reverb: 0 % mono, 100 % normal, 150 % extra wide.",
            "Ancho de la reverb: 0 % mono, 100 % normal, 150 % extra ancho.");
    addKnob(mixKnob, ParamIDs::mix, "MIX", " %",
            "Mix: how much reverb. On an aux send, use 100 %.",
            "Mix: cuánta reverb. En un envío auxiliar, usalo al 100 %.");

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

    lastSpring = processorRef.apvts.getRawParameterValue(ParamIDs::mode)->load() > 0.5f;
    refreshModeLabels();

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
    setSize(1140, 620);
    startTimerHz(30);
}

DecimulRivetEditor::~DecimulRivetEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void DecimulRivetEditor::setMode(bool spring)
{
    auto* param = processorRef.apvts.getParameter(ParamIDs::mode);
    param->beginChangeGesture();
    param->setValueNotifyingHost(spring ? 1.0f : 0.0f);
    param->endChangeGesture();
}

void DecimulRivetEditor::refreshModeLabels()
{
    platePill.setToggleState(!lastSpring, juce::dontSendNotification);
    springPill.setToggleState(lastSpring, juce::dontSendNotification);
    sizeKnob.label.setText(lastSpring ? "TENSION" : "SIZE", juce::dontSendNotification);
    charKnob.label.setText(lastSpring ? "DRIP" : "MOD", juce::dontSendNotification);
}

void DecimulRivetEditor::paintContent(juce::Graphics& g)
{
    auto full = this->content.base().toFloat();
    DecimuChrome::paintChassisBackground(g, full, 14.0f);
    DecimuChrome::paintRackHandles(g, full);
    DecimuChrome::paintCornerScrews(g, full, 12.0f);
    DecimuChrome::paintCompartment(g, topbarRect.toFloat(), false, 8.0f);
    DecimuChrome::paintCompartment(g, viewRect.toFloat(), false, 8.0f);
    DecimuChrome::paintCompartment(g, knobsRect.toFloat(), true, 8.0f);
    DecimuChrome::paintCompartment(g, outputRect.toFloat(), true, 8.0f);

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
    g.drawText("RIVET", logoArea, juce::Justification::centredLeft);
    {
        const int nameW = juce::GlyphArrangement::getStringWidthInt(lookAndFeel.monoFont(22.0f), "RIVET");
        g.setColour(DecimuColours::textMuted);
        g.setFont(lookAndFeel.monoFont(15.0f));
        g.drawText("0.2", logoArea.withTrimmedLeft(nameW + 10), juce::Justification::centredLeft);
    }

    g.setColour(DecimuColours::textMuted);
    g.setFont(lookAndFeel.monoFont(13.0f));
    auto footer = this->content.base().removeFromBottom(22).reduced(16, 3);
    g.drawText("DECIMULABS - RIVET - GPLv3", footer, juce::Justification::centredLeft);
    g.drawText("decimulabs.com", footer, juce::Justification::centredRight);
}

void DecimulRivetEditor::resized()
{
    content.fit(*this);
    layoutContent();
}

void DecimulRivetEditor::layoutContent()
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
    outputRect = content.removeFromRight(124);
    content.removeFromRight(gap);
    knobsRect = content.removeFromRight(std::clamp(content.getWidth() * 46 / 100, 400, 600));
    content.removeFromRight(gap);
    viewRect = content;

    {
        auto v = viewRect.reduced(8);
        auto pills = v.removeFromBottom(40);
        v.removeFromBottom(6);
        view.setBounds(v);
        const int pw = pills.getWidth() / 3;
        platePill.setBounds(pills.removeFromLeft(pw).reduced(6, 3));
        springPill.setBounds(pills.removeFromLeft(pw).reduced(6, 3));
        shakePill.setBounds(pills.reduced(6, 3));
    }
    {
        auto area = knobsRect.reduced(12, 10);
        const int rows = 2, cols = 4;
        const int cellW = area.getWidth() / cols, cellH = area.getHeight() / rows;
        Knob* order[] = { &decayKnob, &predelayKnob, &sizeKnob, &toneKnob, &charKnob, &lowCutKnob, &widthKnob, &mixKnob };
        for (int i = 0; i < 8; ++i)
        {
            const juce::Rectangle<int> cell(area.getX() + (i % cols) * cellW, area.getY() + (i / cols) * cellH, cellW, cellH);
            placeKnob(*order[i], cell.reduced(3), 84);
        }
    }
    {
        auto col = outputRect.reduced(10);
        outputLabel.setBounds(col.removeFromBottom(20));
        inputMeter.setBounds(col.removeFromLeft(14));
        col.removeFromLeft(3);
        outputMeter.setBounds(col.removeFromLeft(14));
        col.removeFromLeft(3);
        outputSlider.setBounds(col);
    }
}

void DecimulRivetEditor::timerCallback()
{
    const bool spring = processorRef.apvts.getRawParameterValue(ParamIDs::mode)->load() > 0.5f;
    if (spring != lastSpring)
    {
        lastSpring = spring;
        refreshModeLabels();
    }
    view.setState(spring, processorRef.wetPeak.exchange(0.0f), processorRef.rt60.load(),
                  processorRef.apvts.getRawParameterValue(ParamIDs::predelay)->load(),
                  processorRef.apvts.getRawParameterValue(ParamIDs::tone)->load() / 100.0f);
    view.repaint();

    inputMeter.setLevelDb(processorRef.inputPeakDb.load());
    inputMeter.repaint();
    const float outDb = processorRef.outputPeakDb.load();
    outputMeter.setLevelDb(outDb);
    outputMeter.repaint();
    vuArc.setLevelDb(outDb);
    vuArc.repaint();
    bypassButton.repaint();
}
