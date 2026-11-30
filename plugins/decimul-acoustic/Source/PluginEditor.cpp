#include "PluginEditor.h"
#include "BinaryData.h"
#include "Presets.h"

void DecimulAcousticEditor::setupFader(juce::Slider& slider, juce::Label& label, const juce::String& text)
{
    slider.setSliderStyle(juce::Slider::LinearVertical);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 18);
    addAndMakeVisible(slider);

    // Estilo "[ NAV ]" del sitio (ver [ESTUDIO] [MÚSICA] [VISUAL] [CONTACTO] en el header real).
    label.setText("[ " + text.toUpperCase() + " ]", juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centred);
    label.setColour(juce::Label::textColourId, DecimuColours::text);
    addAndMakeVisible(label);
}

void DecimulAcousticEditor::setupKnob(juce::Slider& knob)
{
    knob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    addAndMakeVisible(knob);
}

void DecimulAcousticEditor::setupSelector(DecimuLedStackSelector& sel, const juce::StringArray& items,
                                           const juce::String& paramID)
{
    sel.setOptions(items);
    sel.setSelectedIndex((int) processorRef.apvts.getRawParameterValue(paramID)->load());
    addAndMakeVisible(sel);

    sel.onChange = [this, paramID, count = items.size()](int idx)
    {
        if (auto* param = processorRef.apvts.getParameter(paramID))
            param->setValueNotifyingHost(idx / (float) juce::jmax(1, count - 1));
    };
}

DecimulAcousticEditor::DecimulAcousticEditor(DecimulAcousticProcessor& p)
    : juce::AudioProcessorEditor(&p), processorRef(p)
{
    setLookAndFeel(&lookAndFeel);

    wordmarkImage = juce::ImageFileFormat::loadFrom(BinaryData::wordmark_png, (size_t) BinaryData::wordmark_pngSize);
    dogImage = juce::ImageFileFormat::loadFrom(BinaryData::dog_png, (size_t) BinaryData::dog_pngSize);

    setupFader(inputSlider, inputLabel, "Input");
    setupFader(lowSlider, lowLabel, "Low");
    setupFader(highSlider, highLabel, "High");
    setupFader(compSlider, compLabel, "Dynamics");
    setupFader(midSlider, midLabel, "Mid");
    setupFader(deEssSlider, deEssLabel, "De-Ess");
    setupKnob(midFreqKnob);
    setupFader(spaceASlider, spaceALabel, "Space A");
    setupFader(spaceBSlider, spaceBLabel, "Space B");
    setupFader(echoSlider, echoLabel, "Echo");
    setupFader(blendSlider, blendLabel, "Blend");
    setupFader(outputSlider, outputLabel, "Output");

    setupKnob(spaceAPreDelayKnob);
    setupKnob(spaceBPreDelayKnob);
    setupKnob(echoFeedbackKnob);
    setupKnob(limitKnob);

    auto setupKnobLabel = [this](juce::Label& l, const juce::String& text)
    {
        l.setText(text, juce::dontSendNotification);
        l.setJustificationType(juce::Justification::centred);
        l.setFont(juce::Font(juce::FontOptions(10.0f)));
        l.setColour(juce::Label::textColourId, DecimuColours::textMuted);
        addAndMakeVisible(l);
    };
    setupKnobLabel(spaceAKnobLabel, "PRE-DELAY");
    setupKnobLabel(spaceBKnobLabel, "PRE-DELAY");
    setupKnobLabel(echoKnobLabel, "FEEDBACK");
    setupKnobLabel(limitLabel, "LIMIT");
    setupKnobLabel(midKnobLabel, "FREQ");

    setupSelector(lowModeSel, { "Warm", "Deep", "Air-Cut" }, ParamIDs::lowMode);
    setupSelector(highModeSel, { "Silk", "Sheen", "Crisp" }, ParamIDs::highMode);
    setupSelector(compModeSel, { "Glue", "Snap", "Squash" }, ParamIDs::compMode);
    setupSelector(spaceATypeSel, { "Room", "Hall", "Cathedral" }, ParamIDs::spaceAType);
    setupSelector(spaceBTypeSel, { "Close", "Wide", "Vast" }, ParamIDs::spaceBType);
    setupSelector(echoDivisionSel, { "Slap", "8th", "Quarter" }, ParamIDs::echoDivision);

    // LEDs clickeables: on/off de todo el módulo (generalizado desde el testing de Guitars).
    for (auto* led : { &lowLedBtn, &highLedBtn, &compLedBtn, &spaceALedBtn, &spaceBLedBtn, &echoLedBtn, &midLedBtn, &deEssLedBtn })
        addAndMakeVisible(led);

    addAndMakeVisible(bypassButton);
    addAndMakeVisible(tapTempoButton);
    tapTempoButton.onClick = [this] { processorRef.tapTempo(); };

    // Toggle de sync, generalizado desde Guitars (2da ronda de testing: "el BPM manual
    // no influye en nada" — es porque el host manda cuando da un tempo válido; este
    // switch deja forzar el manual/Tap). No es parámetro APVTS.
    hostSyncButton.setClickingTogglesState(true);
    hostSyncButton.setToggleState(processorRef.hostSyncEnabled.load(), juce::dontSendNotification);
    hostSyncButton.onClick = [this] { processorRef.hostSyncEnabled.store(hostSyncButton.getToggleState()); };
    addAndMakeVisible(hostSyncButton);

    // BPM editable: doble click para escribir a mano (alternativa al TAP, pedido en
    // testing — "no solo el tap"). Mismo alcance que TAP: fallback sin host, el host
    // (cuando da un tempo válido) manda por encima de esto.
    bpmLabel.setJustificationType(juce::Justification::centred);
    bpmLabel.setColour(juce::Label::textColourId, DecimuColours::textMuted);
    bpmLabel.setEditable(false, true, false);
    bpmLabel.onEditorShow = [this]
    {
        if (auto* ed = bpmLabel.getCurrentTextEditor())
            ed->setInputRestrictions(3, "0123456789");
    };
    bpmLabel.onTextChange = [this]
    {
        if (auto bpm = bpmLabel.getText().getFloatValue(); bpm > 0.0f)
            processorRef.setManualBpm(bpm);
    };
    addAndMakeVisible(bpmLabel);

    addAndMakeVisible(compGrMeter);
    addAndMakeVisible(deEssGrMeter);
    deEssGrMeter.setRange(12.0f);
    presetBar = std::make_unique<DecimuPresetBar>(processorRef.apvts, acousticPresets());
    addAndMakeVisible(*presetBar);
    toneView = std::make_unique<ToneCurveView>(processorRef.apvts);
    addAndMakeVisible(*toneView);
    addAndMakeVisible(inputMeter);
    addAndMakeVisible(outputMeter);
    addAndMakeVisible(vuArc);

    auto& apvts = processorRef.apvts;
    inputAttach   = std::make_unique<SliderAttachment>(apvts, ParamIDs::inputTrim, inputSlider);
    lowAttach     = std::make_unique<SliderAttachment>(apvts, ParamIDs::lowGain, lowSlider);
    highAttach    = std::make_unique<SliderAttachment>(apvts, ParamIDs::highGain, highSlider);
    compAttach    = std::make_unique<SliderAttachment>(apvts, ParamIDs::compAmount, compSlider);
    spaceAAttach  = std::make_unique<SliderAttachment>(apvts, ParamIDs::spaceAMix, spaceASlider);
    spaceBAttach  = std::make_unique<SliderAttachment>(apvts, ParamIDs::spaceBMix, spaceBSlider);
    echoAttach    = std::make_unique<SliderAttachment>(apvts, ParamIDs::echoMix, echoSlider);
    blendAttach   = std::make_unique<SliderAttachment>(apvts, ParamIDs::blend, blendSlider);
    outputAttach  = std::make_unique<SliderAttachment>(apvts, ParamIDs::outputTrim, outputSlider);
    spaceAPreDelayAttach = std::make_unique<SliderAttachment>(apvts, ParamIDs::spaceAPreDelay, spaceAPreDelayKnob);
    spaceBPreDelayAttach = std::make_unique<SliderAttachment>(apvts, ParamIDs::spaceBPreDelay, spaceBPreDelayKnob);
    limitAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, ParamIDs::limThreshold, limitKnob);
    echoFeedbackAttach   = std::make_unique<SliderAttachment>(apvts, ParamIDs::echoFeedback, echoFeedbackKnob);

    bypassAttach        = std::make_unique<ButtonAttachment>(apvts, ParamIDs::bypass, bypassButton);
    lowEnabledAttach     = std::make_unique<ButtonAttachment>(apvts, ParamIDs::lowEnabled, lowLedBtn);
    highEnabledAttach    = std::make_unique<ButtonAttachment>(apvts, ParamIDs::highEnabled, highLedBtn);
    compEnabledAttach    = std::make_unique<ButtonAttachment>(apvts, ParamIDs::compEnabled, compLedBtn);
    spaceAEnabledAttach  = std::make_unique<ButtonAttachment>(apvts, ParamIDs::spaceAEnabled, spaceALedBtn);
    spaceBEnabledAttach  = std::make_unique<ButtonAttachment>(apvts, ParamIDs::spaceBEnabled, spaceBLedBtn);
    echoEnabledAttach    = std::make_unique<ButtonAttachment>(apvts, ParamIDs::echoEnabled, echoLedBtn);
    midAttach            = std::make_unique<SliderAttachment>(apvts, ParamIDs::midGain, midSlider);
    midFreqAttach        = std::make_unique<SliderAttachment>(apvts, ParamIDs::midFreq, midFreqKnob);
    deEssAttach          = std::make_unique<SliderAttachment>(apvts, ParamIDs::deEss, deEssSlider);
    midEnabledAttach     = std::make_unique<ButtonAttachment>(apvts, ParamIDs::midEnabled, midLedBtn);
    deEssEnabledAttach   = std::make_unique<ButtonAttachment>(apvts, ParamIDs::deEssEnabled, deEssLedBtn);

    // ---- Tooltips: inglés por defecto; el botón EN/ES de abajo los pasa a español ----
    addAndMakeVisible(tips.getSwitch());

    tips.add(inputSlider, "Input trim, -24 to +24 dB: the level the signal enters the plugin with.",
             "Ganancia de entrada, -24 a +24 dB: el nivel con el que entra la señal al plugin.");
    tips.add(lowSlider, "Low: low-shelf boost or cut, +/-12 dB. The selector above chooses where the shelf sits.",
             "Low: realce o recorte de graves (shelf), +/-12 dB. El selector de arriba elige dónde actúa.");
    tips.add(lowModeSel, "Low character = shelf frequency: Warm 200 Hz, Deep 80 Hz, Air-Cut 400 Hz.",
             "Carácter de Low = frecuencia del shelf: Warm 200 Hz, Deep 80 Hz, Air-Cut 400 Hz.");
    tips.add(lowLedBtn, "Low on/off. Switches the whole module off without touching its fader.",
             "Low on/off. Apaga el módulo entero sin tocar su fader.");
    tips.add(highSlider, "High: high-shelf boost or cut, +/-12 dB. The selector above chooses where the shelf sits.",
             "High: realce o recorte de agudos (shelf), +/-12 dB. El selector de arriba elige dónde actúa.");
    tips.add(highModeSel, "High character = shelf frequency: Silk 8 kHz, Sheen 5 kHz, Crisp 10 kHz.",
             "Carácter de High = frecuencia del shelf: Silk 8 kHz, Sheen 5 kHz, Crisp 10 kHz.");
    tips.add(highLedBtn, "High on/off. Switches the whole module off without touching its fader.",
             "High on/off. Apaga el módulo entero sin tocar su fader.");
    tips.add(compSlider, "Dynamics: how much it evens out the vocal, 0 to 100 %. It works the same whether the track was recorded quiet or loud (the threshold follows the average level) and the volume is compensated automatically. The red bar shows how many dB it is turning down: 2-4 dB is natural, 6-10 dB is very compressed.",
             "Dynamics: cuánto empareja la voz, 0 a 100 %. Funciona igual si la pista se grabó baja o alta (el umbral sigue al nivel promedio) y el volumen se compensa solo. La barra roja muestra cuántos dB está bajando: 2-4 dB es natural, 6-10 dB es muy comprimido.");
    tips.add(compGrMeter, "How many dB the compressor is turning down right now.", "Cuántos dB está bajando el compresor en este momento.");
    tips.add(midSlider, "Mid: bell boost or cut, +/-12 dB, at the frequency of the knob above. Cut around 300-500 Hz to remove the boxy sound; boost 2-4 kHz for presence.",
             "Mid: realce o recorte en campana, +/-12 dB, en la frecuencia de la perilla de arriba. Recortá cerca de 300-500 Hz para sacar lo 'encajonado'; subí 2-4 kHz para presencia.");
    tips.add(midFreqKnob, "Mid frequency, 150 Hz to 8 kHz.", "Frecuencia de Mid, 150 Hz a 8 kHz.");
    tips.add(midLedBtn, "Mid on/off.", "Mid on/off.");
    tips.add(deEssSlider, "De-Ess: turns down the harsh 's' and 'sh' sounds only when they appear, 0 to 100 %. It compares the highs with the whole voice, so it does not depend on the recording level. 30-50 % is usually enough.",
             "De-Ess: baja las 's' y 'sh' molestas solo cuando aparecen, 0 a 100 %. Compara los agudos con toda la voz, así no depende del nivel de grabación. Con 30-50 % suele alcanzar.");
    tips.add(deEssGrMeter, "How many dB the de-esser is turning down the highs right now.", "Cuántos dB está bajando los agudos el de-esser en este momento.");
    tips.add(deEssLedBtn, "De-Ess on/off.", "De-Ess on/off.");
    tips.add(presetBar->getBox(), "Factory presets: a starting point for vocals, podcast and acoustic guitar. Then adjust to taste.",
             "Presets de fábrica: un punto de partida para voces, podcast y guitarra acústica. Después ajustá a gusto.");
    tips.add(presetBar->getSlotButton(0), "A/B: two settings to compare. Switching saves the current one and loads the other (the first time B starts as a copy of A).",
             "A/B: dos ajustes para comparar. Al cambiar se guarda el actual y se carga el otro (la primera vez B arranca como copia de A).");
    tips.add(presetBar->getSlotButton(1), "A/B: two settings to compare.", "A/B: dos ajustes para comparar.");
    tips.add(*toneView, "What the EQ is doing: Low, Mid and High together (+/-12 dB, 30 Hz to 18 kHz).",
             "Lo que hace el ecualizador: Low, Mid y High juntos (+/-12 dB, de 30 Hz a 18 kHz).");
    tips.add(compModeSel, "Compressor character: Glue (2:1, slow and smooth), Snap (4:1, fast attack), Squash (8:1, very fast and heavy).",
             "Carácter del compresor: Glue (2:1, lento y suave), Snap (4:1, ataque rápido), Squash (8:1, muy rápido y pesado).");
    tips.add(compLedBtn, "Dynamics on/off. Switches the whole module off without touching its fader.",
             "Dynamics on/off. Apaga el módulo entero sin tocar su fader.");

    tips.add(spaceASlider, "Space A: level of reverb A, 0 to 100 %. A and B run in parallel. The curve is gentle: 20-40 % is a normal amount.",
             "Space A: nivel de la reverb A, 0 a 100 %. A y B corren en paralelo. La curva es suave: 20-40 % es una cantidad normal.");
    tips.add(spaceATypeSel, "Reverb A size: Room, Hall or Cathedral.",
             "Tamaño de la reverb A: Room (sala), Hall o Cathedral (catedral).");
    tips.add(spaceAPreDelayKnob, "Pre-delay of reverb A, 0 to 500 ms: time before the reverb starts.",
             "Pre-delay de la reverb A, 0 a 500 ms: tiempo antes de que arranque la reverb.");
    tips.add(spaceALedBtn, "Space A on/off. Switches the whole module off without touching its fader.",
             "Space A on/off. Apaga el módulo entero sin tocar su fader.");
    tips.add(spaceBSlider, "Space B: level of reverb B, 0 to 100 %. A and B run in parallel.",
             "Space B: nivel de la reverb B, 0 a 100 %. A y B corren en paralelo.");
    tips.add(spaceBTypeSel, "Reverb B size: Close, Wide or Vast.",
             "Tamaño de la reverb B: Close (cerca), Wide (ancha) o Vast (inmensa).");
    tips.add(spaceBPreDelayKnob, "Pre-delay of reverb B, 0 to 500 ms: time before the reverb starts.",
             "Pre-delay de la reverb B, 0 a 500 ms: tiempo antes de que arranque la reverb.");
    tips.add(spaceBLedBtn, "Space B on/off. Switches the whole module off without touching its fader.",
             "Space B on/off. Apaga el módulo entero sin tocar su fader.");

    tips.add(echoSlider, "Echo: level of the tempo-synced delay, 0 to 100 %.",
             "Echo: nivel del delay sincronizado al tempo, 0 a 100 %.");
    tips.add(echoDivisionSel, "Echo time, following the tempo: Slap (short slapback), 8th note or quarter note.",
             "Tiempo del eco, siguiendo el tempo: Slap (rebote corto), corchea o negra.");
    tips.add(echoFeedbackKnob, "Echo feedback, 0 to 100 %: how many repeats. 100 % repeats without dying out.",
             "Feedback del eco, 0 a 100 %: cuántas repeticiones. 100 % repite sin apagarse.");
    tips.add(echoLedBtn, "Echo on/off. Switches the whole module off without touching its fader.",
             "Echo on/off. Apaga el módulo entero sin tocar su fader.");

    tips.add(blendSlider, "Blend (dry/wet): how much of Space A, Space B and Echo you hear. Low, High and Dynamics are never diluted.",
             "Blend (dry/wet): cuánto se escucha de Space A, Space B y Echo. Low, High y Dynamics nunca se diluyen.");
    tips.add(outputSlider, "Output trim, -60 to +24 dB.", "Ganancia de salida, -60 a +24 dB.");
    tips.add(limitKnob, "Limiter threshold, -24 to 0 dB: nothing leaves the plugin louder than this. At 0 dB it only stops peaks above full scale. Adds 1 ms of latency.",
             "Umbral del limiter, -24 a 0 dB: nada sale del plugin más fuerte que esto. En 0 dB solo frena los picos que pasan del máximo. Suma 1 ms de latencia.");
    tips.add(bypassButton, "Bypass: the audio passes through untouched (the dot goes grey).",
             "Bypass: el audio pasa sin tocarse (el punto se pone gris).");
    tips.add(tapTempoButton, "Tap the tempo here. Used when the host gives no tempo (or SYNC is off).",
             "Tocá el tempo acá. Se usa cuando el host no da tempo (o SYNC está apagado).");
    tips.add(bpmLabel, "Manual tempo for the Echo (fallback without host): double-click to type it, or use TAP.",
             "Tempo manual del Echo (sin host): doble click para escribirlo, o usá TAP.");
    tips.add(hostSyncButton, "SYNC on: the host tempo wins when it is available (default). Off: forces the manual BPM / TAP even with a host.",
             "SYNC on: manda el tempo del host cuando está disponible (default). Off: fuerza el BPM manual / TAP aunque haya host.");

    content.adoptChildrenOf(*this, [this](juce::Graphics& g) { paintContent(g); });
    tips.add(content.getSizeButton(), "Window size: 75, 100, 125 or 150 %. You can also drag the corner.",
             "Tamaño de la ventana: 75, 100, 125 o 150 %. También se puede arrastrar la esquina.");
    content.setupResizing(*this);
    setSize(1400, 580);
    startTimerHz(30);
}

DecimulAcousticEditor::~DecimulAcousticEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void DecimulAcousticEditor::paintContent(juce::Graphics& g)
{
    auto full = content.base().toFloat();
    DecimuChrome::paintChassisBackground(g, full, 14.0f);
    DecimuChrome::paintRackHandles(g, full);
    DecimuChrome::paintCornerScrews(g, full, 12.0f);

    DecimuChrome::paintCompartment(g, topbarRect.toFloat(), false, 8.0f);
    DecimuChrome::paintCompartment(g, inputCompRect.toFloat(), true, 8.0f);
    DecimuChrome::paintCompartment(g, mainCompRect.toFloat(), false, 8.0f);
    DecimuChrome::paintCompartment(g, spaceACompRect.toFloat(), true, 8.0f);
    DecimuChrome::paintCompartment(g, spaceBCompRect.toFloat(), true, 8.0f);
    DecimuChrome::paintCompartment(g, blendCompRect.toFloat(), false, 8.0f);
    DecimuChrome::paintCompartment(g, outputCompRect.toFloat(), true, 8.0f);

    // Los LEDs de cada módulo ahora son DecimuLedButton (se pintan solos).

    // Copia local: headerLogoArea es un miembro (calculado una vez en resized()) — si
    // le hiciéramos removeFromLeft() directo se iría achicando en cada repintado.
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
    // 1.0: nombre y versión, como en el resto de la suite
    g.setColour(DecimuColours::accentPrimary);
    g.setFont(lookAndFeel.monoFont(22.0f));
    g.drawText("ACOUSTIC", logoArea, juce::Justification::centredLeft);
    {
        const int nameW = juce::GlyphArrangement::getStringWidthInt(lookAndFeel.monoFont(22.0f), "ACOUSTIC");
        g.setColour(DecimuColours::textMuted);
        g.setFont(lookAndFeel.monoFont(15.0f));
        g.drawText("1.0", logoArea.withTrimmedLeft(nameW + 10), juce::Justification::centredLeft);
    }

    // 1.0: títulos de sección
    g.setFont(lookAndFeel.monoFont(13.0f));
    for (const auto& s : sections)
    {
        auto a = s.area.reduced(6, 0);
        g.setColour(DecimuColours::accentPrimary.withAlpha(0.35f));
        g.drawHorizontalLine(a.getCentreY(), (float) a.getX(), (float) a.getRight());
        const int tw = juce::GlyphArrangement::getStringWidthInt(lookAndFeel.monoFont(13.0f), s.name) + 16;
        g.setColour(DecimuColours::panel);
        g.fillRect(a.withSizeKeepingCentre(tw, a.getHeight()));
        g.setColour(DecimuColours::accentPrimary.withAlpha(0.85f));
        g.drawText(s.name, a, juce::Justification::centred);
    }

    g.setColour(DecimuColours::textMuted);
    g.setFont(lookAndFeel.monoFont(13.0f));
    auto footer = content.base().removeFromBottom(22).reduced(16, 3);
    g.drawText("DECIMULABS - ACOUSTIC - GPLv3", footer, juce::Justification::centredLeft);
    g.drawText("decimulabs.com", footer, juce::Justification::centredRight);
}

void DecimulAcousticEditor::resized()
{
    content.fit(*this);
    layoutContent();
}

void DecimulAcousticEditor::layoutContent()
{
    tips.layout(content.base());
    content.getSizeButton().setBounds(content.base().removeFromBottom(22).reduced(16, 2).removeFromRight(190).removeFromLeft(54));

    auto content = this->content.base().reduced(22, 18);

    topbarRect = content.removeFromTop(54);
    content.removeFromTop(10);
    content.removeFromBottom(8);

    // --- Header: logo + VU en arco + bypass/REC ---
    auto header = topbarRect.reduced(10, 8);
    bypassButton.setBounds(header.removeFromRight(110));
    vuArc.setBounds(header.removeFromRight(96).reduced(2));
    header.removeFromRight(10);
    header.removeFromRight(14);
    presetBar->setBounds(header.removeFromRight(juce::jmin(330, header.getWidth() / 2)).reduced(0, 6));
    header.removeFromRight(14);
    toneView->setBounds(header.removeFromRight(200).reduced(0, 1));
    header.removeFromRight(10);
    headerLogoArea = header;

    // --- Compartimentos: Input | banco principal (8 módulos) | Blend | Output ---
    constexpr int sideW = 108;
    inputCompRect = content.removeFromLeft(sideW);
    content.removeFromLeft(8);
    outputCompRect = juce::Rectangle<int>(content.getRight() - sideW, content.getY(), sideW, content.getHeight());
    content.removeFromRight(sideW + 8);
    blendCompRect = juce::Rectangle<int>(content.getRight() - sideW, content.getY(), sideW, content.getHeight());
    content.removeFromRight(sideW + 8);
    mainCompRect = content;

    // --- Input ---
    {
        auto col = inputCompRect.reduced(8);
        auto labelArea = col.removeFromBottom(20);
        inputLabel.setBounds(labelArea);
        auto meterArea = col.removeFromLeft(16);
        inputMeter.setBounds(meterArea);
        inputSlider.setBounds(col);
    }

    // --- Banco principal: 8 columnas (v0.7: + Mid y De-Ess) ---
    auto mainArea = mainCompRect.reduced(8);
    auto sectionRow = mainArea.removeFromTop(18);
    const int colW = mainArea.getWidth() / 8;
    {
        sections.clear();
        sections.push_back({ sectionRow.withX(mainArea.getX()).withWidth(colW * 3), "TONE" });
        sections.push_back({ sectionRow.withX(mainArea.getX() + colW * 3).withWidth(colW * 2), "DYNAMICS" });
        sections.push_back({ sectionRow.withX(mainArea.getX() + colW * 5).withWidth(mainArea.getWidth() - colW * 5), "SPACE" });
    }

    // Tamaño de LED subido de 8x8 a 18x18 (área clickeable de 22px, antes 10px) —
    // generalizado desde Guitars (2da ronda de testing: costaba apuntar justo con el
    // mouse en el tamaño anterior).
    constexpr int ledAreaH = 22;
    constexpr int ledSize = 18;

    // Low/High/Dynamics: LED + selector + fader (sin knob).
    auto layoutSimpleModule = [&](juce::Rectangle<int> col, DecimuLedButton& led, DecimuLedStackSelector& sel,
                                   juce::Slider& slider, juce::Label& label)
    {
        col = col.reduced(4);
        auto labelArea = col.removeFromBottom(20);
        label.setBounds(labelArea);

        auto ledArea = col.removeFromTop(ledAreaH);
        led.setBounds(ledArea.withSizeKeepingCentre(ledSize, ledSize));

        auto selArea = col.removeFromTop(48);
        sel.setBounds(selArea);
        slider.setBounds(col);
    };

    // Space A/Space B/Echo: LED + knob + selector + fader.
    auto layoutKnobModule = [&](juce::Rectangle<int> col, DecimuLedButton& led,
                                 juce::Slider& knob, juce::Label& knobLabel,
                                 DecimuLedStackSelector& sel, juce::Slider& slider, juce::Label& label)
    {
        col = col.reduced(4);
        auto labelArea = col.removeFromBottom(20);
        label.setBounds(labelArea);

        auto ledArea = col.removeFromTop(ledAreaH);
        led.setBounds(ledArea.withSizeKeepingCentre(ledSize, ledSize));

        auto knobArea = col.removeFromTop(52);
        knob.setBounds(knobArea.withSizeKeepingCentre(46, 46));

        knobLabel.setBounds(col.removeFromTop(14));

        auto selArea = col.removeFromTop(48);
        sel.setBounds(selArea);
        slider.setBounds(col);
    };

    // Mid: LED + perilla de frecuencia + fader (sin selector)
    auto layoutMid = [&](juce::Rectangle<int> col)
    {
        col = col.reduced(4);
        midLabel.setBounds(col.removeFromBottom(20));
        midLedBtn.setBounds(col.removeFromTop(ledAreaH).withSizeKeepingCentre(ledSize, ledSize));
        midFreqKnob.setBounds(col.removeFromTop(52).withSizeKeepingCentre(46, 46));
        midKnobLabel.setBounds(col.removeFromTop(14));
        col.removeFromTop(34);
        midSlider.setBounds(col);
    };
    // fader + medidor de reducción al costado
    auto withGr = [&](juce::Rectangle<int> col, DecimuGrMeter& meter)
    {
        auto c = col.reduced(4);
        c.removeFromBottom(20);
        c.removeFromTop(ledAreaH + 48);
        meter.setBounds(c.removeFromRight(24).reduced(0, 4));
        return col.withTrimmedRight(26);
    };

    layoutSimpleModule(mainArea.removeFromLeft(colW), lowLedBtn, lowModeSel, lowSlider, lowLabel);
    layoutMid(mainArea.removeFromLeft(colW));
    layoutSimpleModule(mainArea.removeFromLeft(colW), highLedBtn, highModeSel, highSlider, highLabel);
    {
        auto col = mainArea.removeFromLeft(colW);
        auto c = col.reduced(4);
        deEssLabel.setBounds(c.removeFromBottom(20));
        deEssLedBtn.setBounds(c.removeFromTop(ledAreaH).withSizeKeepingCentre(ledSize, ledSize));
        c.removeFromTop(48);
        deEssGrMeter.setBounds(c.removeFromRight(26).reduced(0, 4));
        deEssSlider.setBounds(c);
    }
    {
        auto col = mainArea.removeFromLeft(colW);
        const auto full = col;
        col = withGr(col, compGrMeter);
        layoutSimpleModule(col, compLedBtn, compModeSel, compSlider, compLabel);
        compLabel.setBounds(full.reduced(4).removeFromBottom(20));
    }

    spaceACompRect = mainArea.removeFromLeft(colW);
    layoutKnobModule(spaceACompRect, spaceALedBtn, spaceAPreDelayKnob, spaceAKnobLabel,
                      spaceATypeSel, spaceASlider, spaceALabel);

    spaceBCompRect = mainArea.removeFromLeft(colW);
    layoutKnobModule(spaceBCompRect, spaceBLedBtn, spaceBPreDelayKnob, spaceBKnobLabel,
                      spaceBTypeSel, spaceBSlider, spaceBLabel);

    layoutKnobModule(mainArea, echoLedBtn, echoFeedbackKnob, echoKnobLabel,
                      echoDivisionSel, echoSlider, echoLabel);

    // --- Blend: comparte columna con el botón de Tap Tempo + BPM ---
    {
        auto col = blendCompRect.reduced(8);
        auto tapArea = col.removeFromTop(24);
        tapTempoButton.setBounds(tapArea);
        auto bpmArea = col.removeFromTop(16);
        bpmLabel.setBounds(bpmArea);
        auto syncArea = col.removeFromTop(18);
        hostSyncButton.setBounds(syncArea);
        auto labelArea = col.removeFromBottom(20);
        blendLabel.setBounds(labelArea);
        blendSlider.setBounds(col);
    }

    // --- Output ---
    {
        auto col = outputCompRect.reduced(8);
        auto limitArea = col.removeFromTop(70);
        limitKnob.setBounds(limitArea.removeFromTop(52).withSizeKeepingCentre(46, 46));
        limitLabel.setBounds(limitArea.removeFromTop(14));
        auto labelArea = col.removeFromBottom(20);
        outputLabel.setBounds(labelArea);
        auto meterArea = col.removeFromLeft(16);
        outputMeter.setBounds(meterArea);
        outputSlider.setBounds(col);
    }
}

void DecimulAcousticEditor::timerCallback()
{
    inputMeter.setLevelDb(processorRef.inputPeakDb.load());
    inputMeter.repaint();

    outputMeter.setLevelDb(processorRef.outputPeakDb.load());
    outputMeter.repaint();

    vuArc.setLevelDb(processorRef.outputPeakDb.load());
    vuArc.repaint();

    bypassButton.repaint(); // anima el pulso del punto "REC" (ver DecimuLookAndFeel)

    // No pisar el texto mientras se está editando (si no, cada tick del timer borra
    // lo que el usuario está tipeando antes de que termine de escribir el número).
    if (!bpmLabel.isBeingEdited())
        bpmLabel.setText(juce::String((int) processorRef.manualBpm.load()) + " BPM",
                          juce::dontSendNotification);

    // Sincroniza los selectores tipo LED con el valor real del parámetro (por si
    // cambió por automatización de host o al cargar un preset, no solo por click).
    auto& apvts = processorRef.apvts;
    lowModeSel.setSelectedIndex((int) apvts.getRawParameterValue(ParamIDs::lowMode)->load());
    highModeSel.setSelectedIndex((int) apvts.getRawParameterValue(ParamIDs::highMode)->load());
    compModeSel.setSelectedIndex((int) apvts.getRawParameterValue(ParamIDs::compMode)->load());
    spaceATypeSel.setSelectedIndex((int) apvts.getRawParameterValue(ParamIDs::spaceAType)->load());
    spaceBTypeSel.setSelectedIndex((int) apvts.getRawParameterValue(ParamIDs::spaceBType)->load());
    echoDivisionSel.setSelectedIndex((int) apvts.getRawParameterValue(ParamIDs::echoDivision)->load());

    compGrMeter.setReduction(processorRef.gainReductionDb.load());
    deEssGrMeter.setReduction(processorRef.deEssReductionDb.load());

    // 1.0: la pantalla de tono y los módulos apagados se atenúan (se ve de un vistazo qué suena)
    toneView->setSampleRate(processorRef.getSampleRate());
    toneView->repaint();
    auto en = [&](const juce::String& id) { return apvts.getRawParameterValue(id)->load() > 0.5f; };
    auto dim = [](bool on, std::initializer_list<juce::Component*> cs) { for (auto* c : cs) c->setAlpha(on ? 1.0f : 0.3f); };
    dim(en(ParamIDs::lowEnabled), { &lowSlider, &lowModeSel, &lowLabel });
    dim(en(ParamIDs::midEnabled), { &midSlider, &midFreqKnob, &midKnobLabel, &midLabel });
    dim(en(ParamIDs::highEnabled), { &highSlider, &highModeSel, &highLabel });
    dim(en(ParamIDs::deEssEnabled), { &deEssSlider, &deEssGrMeter, &deEssLabel });
    dim(en(ParamIDs::compEnabled), { &compSlider, &compModeSel, &compGrMeter, &compLabel });
    dim(en(ParamIDs::spaceAEnabled), { &spaceASlider, &spaceAPreDelayKnob, &spaceAKnobLabel, &spaceATypeSel, &spaceALabel });
    dim(en(ParamIDs::spaceBEnabled), { &spaceBSlider, &spaceBPreDelayKnob, &spaceBKnobLabel, &spaceBTypeSel, &spaceBLabel });
    dim(en(ParamIDs::echoEnabled), { &echoSlider, &echoFeedbackKnob, &echoKnobLabel, &echoDivisionSel, &echoLabel });
}
