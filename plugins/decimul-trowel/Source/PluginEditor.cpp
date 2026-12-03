#include "PluginEditor.h"
#include "BinaryData.h"
#include "Presets.h"

void DecimulTrowelEditor::addKnob(Knob& k, const juce::String& paramID, const juce::String& caption, const juce::String& suffix,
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

void DecimulTrowelEditor::addPill(DecimuPillButton& pill, std::unique_ptr<ButtonAttachment>& att, const juce::String& paramID,
                                  const char* en, const char* es)
{
    pill.setClickingTogglesState(true);
    addAndMakeVisible(pill);
    att = std::make_unique<ButtonAttachment>(processorRef.apvts, paramID, pill);
    tips.add(pill, en, es);
}

void DecimulTrowelEditor::placeKnob(Knob& k, juce::Rectangle<int> cell, int maxSide)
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

DecimulTrowelEditor::DecimulTrowelEditor(DecimulTrowelProcessor& p)
    : juce::AudioProcessorEditor(&p), processorRef(p)
{
    setLookAndFeel(&lookAndFeel);

    wordmarkImage = juce::ImageFileFormat::loadFrom(BinaryData::wordmark_png, (size_t) BinaryData::wordmark_pngSize);
    dogImage = juce::ImageFileFormat::loadFrom(BinaryData::dog_png, (size_t) BinaryData::dog_pngSize);

    addAndMakeVisible(view);

    addKnob(targetKnob, ParamIDs::target, "TARGET", " dB",
            "Target: the level you want the vocal to sit at (similar to short-term LUFS). Watch the screen: the coloured line should stay close to the dashed one.",
            "Target: el nivel en el que querés la voz (parecido a los LUFS de corto plazo). Mirá la pantalla: la línea de color tiene que quedar cerca de la punteada.");
    addKnob(rangeKnob, ParamIDs::range, "RANGE", " dB",
            "Range: the most it may turn the vocal up or down. 3-6 dB keeps the performance natural; 12 dB evens out very uneven takes.",
            "Range: lo máximo que puede subir o bajar la voz. 3-6 dB respeta la interpretación; 12 dB empareja tomas muy desparejas.");
    addKnob(speedKnob, ParamIDs::speed, "SPEED", " %",
            "Speed: how fast the fader moves. Low follows whole phrases (smooth); high follows words and syllables (closer to a compressor).",
            "Speed: qué tan rápido se mueve el fader. Bajo sigue frases enteras (suave); alto sigue palabras y sílabas (más parecido a un compresor).");
    addKnob(floorKnob, ParamIDs::floorLevel, "FLOOR", " dB",
            "Floor: below this level it is considered silence and the fader stays still, so breaths and room noise between phrases are not turned up. The red line on the screen.",
            "Floor: debajo de este nivel se considera silencio y el fader queda quieto, así las respiraciones y el ruido de la sala entre frases no suben. La línea roja de la pantalla.");
    addKnob(offsetKnob, ParamIDs::offset, "OFFSET", " dB",
            "Offset (with MUSIC SC): how far above (+) or below (-) the music the vocal should sit. The target then follows the music.",
            "Offset (con MUSIC SC): cuánto arriba (+) o abajo (-) de la música tiene que quedar la voz. La meta pasa a seguir a la música.");
    addKnob(outputKnob, ParamIDs::outputTrim, "OUTPUT", " dB",
            "Output trim, -12 to +12 dB, after the rider.", "Ganancia de salida, -12 a +12 dB, después del rider.");

    addPill(autoPill, autoAttach, ParamIDs::autoMode,
            "AUTO: the plugin moves the RIDE fader by itself. Put the track automation in Write or Latch and the movement is recorded as a curve. To play that curve back (and retouch it by hand), turn AUTO off.",
            "AUTO: el plugin mueve solo el fader RIDE. Poné la automatización de la pista en Write o Latch y el movimiento queda grabado como curva. Para reproducir esa curva (y retocarla a mano), apagá AUTO.");
    addPill(lookPill, lookAttach, ParamIDs::lookahead,
            "Lookahead: the rider listens 30 ms ahead, so the fader is already down when a loud phrase arrives (no jump at the start). Adds 30 ms of latency, reported to the DAW.",
            "Lookahead: el rider escucha 30 ms antes, así el fader ya bajó cuando llega una frase fuerte (sin salto al arrancar). Suma 30 ms de latencia, que se le informa al DAW.");
    addPill(musicPill, musicAttach, ParamIDs::sidechain,
            "MUSIC SC: the vocal follows the music sent to the sidechain input (in Reaper: route the music to channels 3/4 of this track). When the music gets louder, the vocal goes up with it.",
            "MUSIC SC: la voz sigue a la música que entra por el sidechain (en Reaper: mandá la música a los canales 3/4 de esta pista). Cuando la música sube, la voz sube con ella.");

    scStatus.setJustificationType(juce::Justification::centred);
    scStatus.setFont(juce::Font(juce::FontOptions(12.0f)));
    scStatus.setColour(juce::Label::textColourId, DecimuColours::textMuted);
    addAndMakeVisible(scStatus);

    tips.add(view,
             "Last few seconds. Grey: the vocal coming in. Coloured line: the vocal going out. Dashed: the target. Bottom: the fader movement; darker parts are silence, where it stays still.",
             "Últimos segundos. Gris: la voz que entra. Línea de color: la voz que sale. Punteada: la meta. Abajo: el movimiento del fader; lo más oscuro es silencio, donde queda quieto.");

    rideSlider.setSliderStyle(juce::Slider::LinearVertical);
    rideSlider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 18);
    rideSlider.setTextValueSuffix(" dB");
    addAndMakeVisible(rideSlider);
    rideAttach = std::make_unique<SliderAttachment>(processorRef.apvts, ParamIDs::ride, rideSlider);
    rideLabel.setText("[ RIDE ]", juce::dontSendNotification);
    rideLabel.setJustificationType(juce::Justification::centred);
    rideLabel.setColour(juce::Label::textColourId, DecimuColours::text);
    addAndMakeVisible(rideLabel);
    tips.add(rideSlider,
             "RIDE: the fader. With AUTO on it moves by itself (this is what the DAW records); with AUTO off you move it, or the DAW automation does.",
             "RIDE: el fader. Con AUTO prendido se mueve solo (es lo que graba el DAW); con AUTO apagado lo movés vos o la automatización del DAW.");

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
    setSize(1140, 620);
    startTimerHz(30);
}

DecimulTrowelEditor::~DecimulTrowelEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void DecimulTrowelEditor::paintContent(juce::Graphics& g)
{
    auto full = this->content.base().toFloat();
    DecimuChrome::paintChassisBackground(g, full, 14.0f);
    DecimuChrome::paintRackHandles(g, full);
    DecimuChrome::paintCornerScrews(g, full, 12.0f);

    DecimuChrome::paintCompartment(g, topbarRect.toFloat(), false, 8.0f);
    DecimuChrome::paintCompartment(g, viewRect.toFloat(), false, 8.0f);
    DecimuChrome::paintCompartment(g, knobsRect.toFloat(), true, 8.0f);
    DecimuChrome::paintCompartment(g, rideRect.toFloat(), true, 8.0f);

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
    g.drawText("TROWEL", logoArea, juce::Justification::centredLeft);
    {
        const int nameW = juce::GlyphArrangement::getStringWidthInt(lookAndFeel.monoFont(22.0f), "TROWEL");
        g.setColour(DecimuColours::textMuted);
        g.setFont(lookAndFeel.monoFont(15.0f));
        g.drawText("0.2", logoArea.withTrimmedLeft(nameW + 10), juce::Justification::centredLeft);
    }

    g.setColour(DecimuColours::textMuted);
    g.setFont(lookAndFeel.monoFont(13.0f));
    auto footer = this->content.base().removeFromBottom(22).reduced(16, 3);
    g.drawText("DECIMULABS - TROWEL - GPLv3", footer, juce::Justification::centredLeft);
    g.drawText("decimulabs.com", footer, juce::Justification::centredRight);
}

void DecimulTrowelEditor::resized()
{
    content.fit(*this);
    layoutContent();
}

void DecimulTrowelEditor::layoutContent()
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
    rideRect = content.removeFromRight(150);
    content.removeFromRight(gap);
    knobsRect = content.removeFromRight(std::clamp(content.getWidth() * 40 / 100, 330, 480));
    content.removeFromRight(gap);
    viewRect = content;

    view.setBounds(viewRect.reduced(8));

    {
        auto area = knobsRect.reduced(12, 10);
        auto bottom = area.removeFromBottom(62);
        area.removeFromBottom(4);
        const int rows = 3, cols = 2;
        const int cellW = area.getWidth() / cols, cellH = area.getHeight() / rows;
        Knob* order[] = { &targetKnob, &rangeKnob, &speedKnob, &floorKnob, &offsetKnob, &outputKnob };
        for (int i = 0; i < 6; ++i)
        {
            const juce::Rectangle<int> cell(area.getX() + (i % cols) * cellW, area.getY() + (i / cols) * cellH, cellW, cellH);
            placeKnob(*order[i], cell.reduced(3), 78);
        }
        auto pills = bottom.removeFromTop(40);
        const int pw = pills.getWidth() / 3;
        autoPill.setBounds(pills.removeFromLeft(pw).reduced(5, 3));
        lookPill.setBounds(pills.removeFromLeft(pw).reduced(5, 3));
        musicPill.setBounds(pills.reduced(5, 3));
        scStatus.setBounds(bottom.withTrimmedLeft(pw));
    }

    {
        auto col = rideRect.reduced(10);
        rideLabel.setBounds(col.removeFromBottom(20));
        inputMeter.setBounds(col.removeFromLeft(14));
        col.removeFromLeft(3);
        outputMeter.setBounds(col.removeFromLeft(14));
        col.removeFromLeft(6);
        rideSlider.setBounds(col);
    }
}

void DecimulTrowelEditor::timerCallback()
{
    DecimulTrowelProcessor::Frame frames[256];
    int count;
    while ((count = processorRef.readFrames(frames, 256)) > 0)
    {
        for (int i = 0; i < count; ++i)
            view.push(frames[i].levelDb, frames[i].gainDb, frames[i].targetDb, frames[i].active);
        if (count < 256)
            break;
    }
    view.setFloor(processorRef.apvts.getRawParameterValue(ParamIDs::floorLevel)->load());
    view.setRange(processorRef.apvts.getRawParameterValue(ParamIDs::range)->load());
    view.repaint();

    const bool scOn = processorRef.apvts.getRawParameterValue(ParamIDs::sidechain)->load() > 0.5f;
    const bool es = tips.getLanguage() == DecimuLang::Lang::es;
    if (!scOn)
        scStatus.setText({}, juce::dontSendNotification);
    else if (processorRef.sidechainConnected.load())
        scStatus.setText(es ? juce::String(juce::CharPointer_UTF8("siguiendo la música")) : juce::String("following the music"), juce::dontSendNotification);
    else
        scStatus.setText(es ? juce::String(juce::CharPointer_UTF8("sin música en el sidechain")) : juce::String("no music on the sidechain"), juce::dontSendNotification);
    offsetKnob.slider.setAlpha(scOn ? 1.0f : 0.45f);
    targetKnob.slider.setAlpha(scOn ? 0.45f : 1.0f);
    rideSlider.setAlpha(autoPill.getToggleState() ? 0.85f : 1.0f);

    inputMeter.setLevelDb(processorRef.inputPeakDb.load());
    inputMeter.repaint();
    const float outDb = processorRef.outputPeakDb.load();
    outputMeter.setLevelDb(outDb);
    outputMeter.repaint();
    vuArc.setLevelDb(outDb);
    vuArc.repaint();
    bypassButton.repaint();
}
