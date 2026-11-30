#include "PluginEditor.h"
#include "BinaryData.h"
#include "Presets.h"

void DecimulGuitarsEditor::setupFader(juce::Slider& slider, juce::Label& label, const juce::String& text)
{
    slider.setSliderStyle(juce::Slider::LinearVertical);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 18);
    addAndMakeVisible(slider);

    label.setText("[ " + text.toUpperCase() + " ]", juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centred);
    label.setColour(juce::Label::textColourId, DecimuColours::text);
    addAndMakeVisible(label);
}

void DecimulGuitarsEditor::setupKnob(juce::Slider& knob)
{
    knob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    addAndMakeVisible(knob);
}

void DecimulGuitarsEditor::setupSelector(DecimuLedStackSelector& sel, const juce::StringArray& items,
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

DecimulGuitarsEditor::DecimulGuitarsEditor(DecimulGuitarsProcessor& p)
    : juce::AudioProcessorEditor(&p), processorRef(p)
{
    setLookAndFeel(&lookAndFeel);

    wordmarkImage = juce::ImageFileFormat::loadFrom(BinaryData::wordmark_png, (size_t) BinaryData::wordmark_pngSize);
    dogImage = juce::ImageFileFormat::loadFrom(BinaryData::dog_png, (size_t) BinaryData::dog_pngSize);

    setupFader(inputSlider, inputLabel, "Input");
    setupFader(gateSlider, gateLabel, "Gate");
    setupFader(driveSlider, driveLabel, "Drive");
    setupFader(compSlider, compLabel, "Comp");
    setupKnob(tightKnob);
    setupFader(toneSlider, toneLabel, "Tone");
    setupFader(modSlider, modLabel, "Mod");
    setupFader(spaceSlider, spaceLabel, "Space");
    setupFader(echoSlider, echoLabel, "Echo");
    setupFader(blendSlider, blendLabel, "Blend");
    setupFader(outputSlider, outputLabel, "Output");

    // Cab no tiene fader (es on/off, ver PluginProcessor.h) — solo el label bracket.
    cabLabel.setText("[ CAB ]", juce::dontSendNotification);
    cabLabel.setJustificationType(juce::Justification::centred);
    cabLabel.setColour(juce::Label::textColourId, DecimuColours::text);
    addAndMakeVisible(cabLabel);

    setupKnob(toneMidKnob);
    setupKnob(modRateKnob);
    setupKnob(spacePreDelayKnob);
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
    setupKnobLabel(toneKnobLabel, "MID FREQ");
    setupKnobLabel(modKnobLabel, "RATE");
    setupKnobLabel(spaceKnobLabel, "PRE-DELAY");
    setupKnobLabel(echoKnobLabel, "FEEDBACK");
    setupKnobLabel(limitLabel, "LIMIT");
    setupKnobLabel(tightKnobLabel, "TIGHT");
    setupKnobLabel(cabIrLabel, "");
    cabIrLabel.setMinimumHorizontalScale(0.6f);

    setupSelector(gateModeSel, { "Fast", "Med", "Slow" }, ParamIDs::gateMode);
    setupSelector(driveModeSel, { "Tube", "Fuzz", "Boost" }, ParamIDs::driveMode);
    setupSelector(toneModeSel, { "Scoop", "Flat", "Bright" }, ParamIDs::toneMode);
    setupSelector(cabModeSel, { "Combo 1x12", "Stack 4x12", "DI", "Open 2x12", "Bright 1x10", "Custom IR" }, ParamIDs::cabMode);
    setupSelector(compModeSel, { "Smooth", "Sustain", "Squash" }, ParamIDs::compMode);
    addAndMakeVisible(loadIrButton);
    loadIrButton.onClick = [this]
    {
        irChooser = std::make_unique<juce::FileChooser>("Impulse response (WAV / AIFF)", juce::File(), "*.wav;*.aif;*.aiff");
        irChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                               [this](const juce::FileChooser& fc)
                               {
                                   const auto file = fc.getResult();
                                   if (file.existsAsFile() && processorRef.loadCustomIr(file))
                                       if (auto* p = processorRef.apvts.getParameter(ParamIDs::cabMode))
                                       {
                                           p->beginChangeGesture();
                                           p->setValueNotifyingHost(p->convertTo0to1((float) cab::custom));
                                           p->endChangeGesture();
                                           auto* en = processorRef.apvts.getParameter(ParamIDs::cabEnabled);
                                           en->setValueNotifyingHost(1.0f);
                                       }
                               });
    };
    addAndMakeVisible(compGrMeter);
    addAndMakeVisible(tunerDisplay);
    presetBar = std::make_unique<DecimuPresetBar>(processorRef.apvts, guitarsPresets());
    addAndMakeVisible(*presetBar);
    driveView = std::make_unique<DriveCurveView>(processorRef.apvts);
    addAndMakeVisible(*driveView);
    setupSelector(modModeSel, { "Chorus", "Flanger", "Phaser" }, ParamIDs::modMode);
    setupSelector(spaceModeSel, { "Room", "Plate", "Hall" }, ParamIDs::spaceMode);
    setupSelector(echoDivisionSel, { "Slap", "8th", "Quarter" }, ParamIDs::echoDivision);

    // LEDs clickeables: on/off de todo el módulo (feedback directo de testing real).
    // driveLedBtn sumado en la 2da ronda (Drive era el único módulo del core sin
    // apagador propio — reportado en testing).
    for (auto* led : { &driveLedBtn, &toneLedBtn, &modLedBtn, &spaceLedBtn, &echoLedBtn, &cabLedBtn, &compLedBtn })
        addAndMakeVisible(led);

    addAndMakeVisible(bypassButton);
    addAndMakeVisible(tapTempoButton);
    tapTempoButton.onClick = [this] { processorRef.tapTempo(); };

    // Toggle de sync (2da ronda de testing: "el BPM manual no influye en nada" — es
    // porque el host manda cuando da un tempo válido; este switch deja forzar el
    // manual/Tap). No es parámetro APVTS, se guarda directo en el processor.
    hostSyncButton.setClickingTogglesState(true);
    hostSyncButton.setToggleState(processorRef.hostSyncEnabled.load(), juce::dontSendNotification);
    hostSyncButton.onClick = [this] { processorRef.hostSyncEnabled.store(hostSyncButton.getToggleState()); };
    addAndMakeVisible(hostSyncButton);

    // BPM editable: doble click para escribir a mano (alternativa al TAP, pedido en
    // testing — "no solo el tap"). Mismo alcance que TAP: fallback sin host.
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

    addAndMakeVisible(inputMeter);
    addAndMakeVisible(outputMeter);
    addAndMakeVisible(vuArc);

    auto& apvts = processorRef.apvts;
    inputAttach  = std::make_unique<SliderAttachment>(apvts, ParamIDs::inputTrim, inputSlider);
    gateAttach   = std::make_unique<SliderAttachment>(apvts, ParamIDs::gateAmount, gateSlider);
    driveAttach  = std::make_unique<SliderAttachment>(apvts, ParamIDs::driveAmount, driveSlider);
    toneAttach   = std::make_unique<SliderAttachment>(apvts, ParamIDs::toneTilt, toneSlider);
    modAttach    = std::make_unique<SliderAttachment>(apvts, ParamIDs::modAmount, modSlider);
    spaceAttach  = std::make_unique<SliderAttachment>(apvts, ParamIDs::spaceAmount, spaceSlider);
    echoAttach   = std::make_unique<SliderAttachment>(apvts, ParamIDs::echoAmount, echoSlider);
    blendAttach  = std::make_unique<SliderAttachment>(apvts, ParamIDs::blend, blendSlider);
    outputAttach = std::make_unique<SliderAttachment>(apvts, ParamIDs::outputTrim, outputSlider);

    toneMidAttach        = std::make_unique<SliderAttachment>(apvts, ParamIDs::toneMidFreq, toneMidKnob);
    modRateAttach        = std::make_unique<SliderAttachment>(apvts, ParamIDs::modRate, modRateKnob);
    spacePreDelayAttach  = std::make_unique<SliderAttachment>(apvts, ParamIDs::spacePreDelay, spacePreDelayKnob);
    limitAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, ParamIDs::limThreshold, limitKnob);
    echoFeedbackAttach   = std::make_unique<SliderAttachment>(apvts, ParamIDs::echoFeedback, echoFeedbackKnob);

    bypassAttach       = std::make_unique<ButtonAttachment>(apvts, ParamIDs::bypass, bypassButton);
    driveEnabledAttach = std::make_unique<ButtonAttachment>(apvts, ParamIDs::driveEnabled, driveLedBtn);
    toneEnabledAttach  = std::make_unique<ButtonAttachment>(apvts, ParamIDs::toneEnabled, toneLedBtn);
    modEnabledAttach   = std::make_unique<ButtonAttachment>(apvts, ParamIDs::modEnabled, modLedBtn);
    spaceEnabledAttach = std::make_unique<ButtonAttachment>(apvts, ParamIDs::spaceEnabled, spaceLedBtn);
    echoEnabledAttach  = std::make_unique<ButtonAttachment>(apvts, ParamIDs::echoEnabled, echoLedBtn);
    cabEnabledAttach   = std::make_unique<ButtonAttachment>(apvts, ParamIDs::cabEnabled, cabLedBtn);
    compAttach         = std::make_unique<SliderAttachment>(apvts, ParamIDs::compAmount, compSlider);
    tightAttach        = std::make_unique<SliderAttachment>(apvts, ParamIDs::driveTight, tightKnob);
    compEnabledAttach  = std::make_unique<ButtonAttachment>(apvts, ParamIDs::compEnabled, compLedBtn);

    // ---- Tooltips: inglés por defecto; el botón EN/ES de abajo los pasa a español ----
    addAndMakeVisible(tips.getSwitch());

    tips.add(inputSlider, "Input trim, -24 to +24 dB: the level the signal enters the plugin with.",
             "Ganancia de entrada, -24 a +24 dB: el nivel con el que entra la señal al plugin.");

    tips.add(gateSlider, "Gate amount, 0 to 100 %. 0 % = no gate; more % = higher threshold, so it cuts more noise.",
             "Cantidad de gate, 0 a 100 %. 0 % = sin gate; más % = umbral más alto, o sea que corta más ruido.");
    tips.add(gateModeSel, "Gate speed: Fast (3 ms attack, 60 ms release), Med (6 / 150 ms) or Slow (12 / 300 ms).",
             "Velocidad del gate: Fast (3 ms de ataque, 60 ms de release), Med (6 / 150 ms) o Slow (12 / 300 ms).");

    tips.add(driveSlider, "Drive amount, 0 to 100 %: gain into the saturator, up to +40 dB, oversampled 4x.",
             "Cantidad de Drive, 0 a 100 %: ganancia hacia el saturador, hasta +40 dB, con sobremuestreo 4x.");
    tips.add(driveModeSel, "Drive character: Tube (asymmetric, warm, like a valve amp), Fuzz (hard and buzzy) or Boost (gentle push).",
             "Carácter del Drive: Tube (asimétrico, cálido, como un ampli valvular), Fuzz (duro y zumbón) o Boost (empujón suave).");
    tips.add(driveLedBtn, "Drive on/off. Switches the whole module off without touching its fader.",
             "Drive on/off. Apaga el módulo entero sin tocar su fader.");

    tips.add(toneSlider, "Tone: tilt EQ, +/-12 dB. One way cuts lows and lifts highs; the other way, the opposite.",
             "Tone: EQ de inclinación, +/-12 dB. Para un lado baja graves y sube agudos; para el otro, al revés.");
    tips.add(toneMidKnob, "Mid sweep: frequency of a fixed +4 dB mid peak, 300 to 3000 Hz.",
             "Mid sweep: frecuencia de un pico fijo de +4 dB en los medios, 300 a 3000 Hz.");
    tips.add(toneModeSel, "Where the tilt shelves sit: Scoop (250 Hz / 3 kHz), Flat (400 Hz / 2 kHz) or Bright (500 Hz / 1.5 kHz).",
             "Dónde actúan los shelves del tilt: Scoop (250 Hz / 3 kHz), Flat (400 Hz / 2 kHz) o Bright (500 Hz / 1.5 kHz).");
    tips.add(toneLedBtn, "Tone on/off. Switches the whole module off without touching its fader.",
             "Tone on/off. Apaga el módulo entero sin tocar su fader.");

    tips.add(cabModeSel, "Cabinet (impulse response): Combo 1x12, Stack 4x12, Open 2x12 and Bright 1x10 are modelled responses of close-miked speakers; DI = no cabinet; Custom IR = the WAV you load with LOAD IR.",
             "Gabinete (respuesta al impulso): Combo 1x12, Stack 4x12, Open 2x12 y Bright 1x10 son respuestas modeladas de parlantes microfoneados de cerca; DI = sin gabinete; Custom IR = el WAV que cargues con LOAD IR.");
    tips.add(loadIrButton, "Load your own impulse response (a WAV of a miked cabinet, like the ones sold or shared online). It is remembered with the session.",
             "Cargá tu propia respuesta al impulso (un WAV de un gabinete microfoneado, como los que se venden o comparten en internet). Queda guardado con la sesión.");
    tips.add(compSlider, "Comp: evens out the playing and adds sustain, 0 to 100 %. It works the same whatever your input level is (the threshold follows the average level) and the volume is compensated automatically. The red bar shows how many dB it is turning down.",
             "Comp: empareja lo que tocás y suma sustain, 0 a 100 %. Funciona igual con cualquier nivel de entrada (el umbral sigue al nivel promedio) y el volumen se compensa solo. La barra roja muestra cuántos dB está bajando.");
    tips.add(compModeSel, "Comp character: Smooth (even, transparent), Sustain (long notes, the classic compressor pedal) or Squash (flattens the pick attack: country, funk).",
             "Carácter del Comp: Smooth (parejo, transparente), Sustain (notas largas, el pedal compresor clásico) o Squash (aplasta el ataque de la púa: country, funk).");
    tips.add(compLedBtn, "Comp on/off.", "Comp on/off.");
    tips.add(compGrMeter, "How many dB the compressor is turning down right now.", "Cuántos dB está bajando el compresor en este momento.");
    tips.add(tightKnob, "Tight: cuts the lows before the drive, so heavy distortion stays tight and does not get muddy. Up to 400 Hz.",
             "Tight: corta los graves antes del drive, así la distorsión fuerte queda apretada y no embarra. Hasta 400 Hz.");
    tips.add(tunerDisplay, "Tuner: the note you are playing and how many cents it is off (green = in tune). It listens to the input.",
             "Afinador: la nota que estás tocando y cuántos cents está corrida (verde = afinada). Escucha la entrada.");
    tips.add(presetBar->getBox(), "Factory presets: clean, crunch, lead, heavy rhythm, fuzz, ambient and surf. Then adjust to taste.",
             "Presets de fábrica: limpia, crunch, lead, rítmica pesada, fuzz, ambient y surf. Después ajustá a gusto.");
    tips.add(presetBar->getSlotButton(0), "A/B: two settings to compare. Switching saves the current one and loads the other (the first time B starts as a copy of A).",
             "A/B: dos ajustes para comparar. Al cambiar se guarda el actual y se carga el otro (la primera vez B arranca como copia de A).");
    tips.add(presetBar->getSlotButton(1), "A/B: two settings to compare.", "A/B: dos ajustes para comparar.");
    tips.add(*driveView, "What the Drive does to the wave: soft rounding (Tube), hard clipping (Fuzz) or a gentle push (Boost). Flat line = Drive off.",
             "Lo que le hace el Drive a la onda: redondeo suave (Tube), recorte duro (Fuzz) o empujón suave (Boost). Línea sin deformar = Drive apagado.");
    tips.add(cabLedBtn, "Cab on/off. When on it is 100 % wet: there is no partial blend.",
             "Cab on/off. Prendido es 100 % wet: no hay mezcla parcial.");

    tips.add(modSlider, "Modulation amount, 0 to 100 %.", "Cantidad de modulación, 0 a 100 %.");
    tips.add(modRateKnob, "Modulation rate, 0.1 to 5 Hz.", "Velocidad de la modulación, 0.1 a 5 Hz.");
    tips.add(modModeSel, "Modulation type: Chorus, Flanger or Phaser.", "Tipo de modulación: Chorus, Flanger o Phaser.");
    tips.add(modLedBtn, "Modulation on/off. Switches the whole module off without touching its fader.",
             "Modulation on/off. Apaga el módulo entero sin tocar su fader.");

    tips.add(spaceSlider, "Space: reverb level, 0 to 100 %. The curve is gentle: 20-40 % is a normal amount.", "Space: nivel de la reverb, 0 a 100 %. La curva es suave: 20-40 % es una cantidad normal.");
    tips.add(spacePreDelayKnob, "Reverb pre-delay, 0 to 500 ms: time before the reverb starts.",
             "Pre-delay de la reverb, 0 a 500 ms: tiempo antes de que arranque la reverb.");
    tips.add(spaceModeSel, "Reverb type: Room, Plate or Hall.", "Tipo de reverb: Room (sala), Plate (plate) o Hall.");
    tips.add(spaceLedBtn, "Space on/off. Switches the whole module off without touching its fader.",
             "Space on/off. Apaga el módulo entero sin tocar su fader.");

    tips.add(echoSlider, "Echo: level of the tempo-synced delay, 0 to 100 %.",
             "Echo: nivel del delay sincronizado al tempo, 0 a 100 %.");
    tips.add(echoDivisionSel, "Echo time, following the tempo: Slap (short slapback), 8th note or quarter note.",
             "Tiempo del eco, siguiendo el tempo: Slap (rebote corto), corchea o negra.");
    tips.add(echoFeedbackKnob, "Echo feedback, 0 to 100 %: how many repeats. 100 % repeats without dying out.",
             "Feedback del eco, 0 a 100 %: cuántas repeticiones. 100 % repite sin apagarse.");
    tips.add(echoLedBtn, "Echo on/off. Switches the whole module off without touching its fader.",
             "Echo on/off. Apaga el módulo entero sin tocar su fader.");

    tips.add(blendSlider, "Blend (dry/wet): how much of Space, Mod and Echo you hear. Gate, Drive, Tone and Cab are never diluted.",
             "Blend (dry/wet): cuánto se escucha de Space, Mod y Echo. Gate, Drive, Tone y Cab nunca se diluyen.");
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
    setSize(1400, 600);
    startTimerHz(30);
}

DecimulGuitarsEditor::~DecimulGuitarsEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void DecimulGuitarsEditor::paintContent(juce::Graphics& g)
{
    auto full = content.base().toFloat();
    DecimuChrome::paintChassisBackground(g, full, 14.0f);
    DecimuChrome::paintRackHandles(g, full);
    DecimuChrome::paintCornerScrews(g, full, 12.0f);

    DecimuChrome::paintCompartment(g, topbarRect.toFloat(), false, 8.0f);
    DecimuChrome::paintCompartment(g, inputCompRect.toFloat(), true, 8.0f);
    DecimuChrome::paintCompartment(g, mainCompRect.toFloat(), false, 8.0f);
    DecimuChrome::paintCompartment(g, toneCompRect.toFloat(), true, 8.0f);
    DecimuChrome::paintCompartment(g, modCompRect.toFloat(), true, 8.0f);
    DecimuChrome::paintCompartment(g, spaceCompRect.toFloat(), true, 8.0f);
    DecimuChrome::paintCompartment(g, echoCompRect.toFloat(), true, 8.0f);
    DecimuChrome::paintCompartment(g, blendCompRect.toFloat(), false, 8.0f);
    DecimuChrome::paintCompartment(g, outputCompRect.toFloat(), true, 8.0f);

    // Los LEDs de Tone/Mod/Space/Echo/Cab ahora son DecimuLedButton (se pintan solos).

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
    g.drawText("GUITARS", logoArea, juce::Justification::centredLeft);
    {
        const int nameW = juce::GlyphArrangement::getStringWidthInt(lookAndFeel.monoFont(22.0f), "GUITARS");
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
    g.drawText("DECIMULABS - GUITARS - GPLv3", footer, juce::Justification::centredLeft);
    g.drawText("decimulabs.com", footer, juce::Justification::centredRight);
}

void DecimulGuitarsEditor::resized()
{
    content.fit(*this);
    layoutContent();
}

void DecimulGuitarsEditor::layoutContent()
{
    tips.layout(content.base());
    content.getSizeButton().setBounds(content.base().removeFromBottom(22).reduced(16, 2).removeFromRight(190).removeFromLeft(54));

    auto content = this->content.base().reduced(22, 18);

    topbarRect = content.removeFromTop(54);
    content.removeFromTop(10);
    content.removeFromBottom(8);

    auto header = topbarRect.reduced(10, 8);
    bypassButton.setBounds(header.removeFromRight(110));
    vuArc.setBounds(header.removeFromRight(96).reduced(2));
    header.removeFromRight(14);
    tunerDisplay.setBounds(header.removeFromRight(150).reduced(0, 2));
    header.removeFromRight(14);
    presetBar->setBounds(header.removeFromRight(juce::jmin(300, header.getWidth() / 2)).reduced(0, 6));
    header.removeFromRight(14);
    driveView->setBounds(header.removeFromRight(170).reduced(0, 1));
    header.removeFromRight(10);
    headerLogoArea = header;

    constexpr int sideW = 100;
    inputCompRect = content.removeFromLeft(sideW);
    content.removeFromLeft(8);
    outputCompRect = juce::Rectangle<int>(content.getRight() - sideW, content.getY(), sideW, content.getHeight());
    content.removeFromRight(sideW + 8);
    blendCompRect = juce::Rectangle<int>(content.getRight() - sideW, content.getY(), sideW, content.getHeight());
    content.removeFromRight(sideW + 8);
    mainCompRect = content;

    {
        auto col = inputCompRect.reduced(8);
        auto labelArea = col.removeFromBottom(20);
        inputLabel.setBounds(labelArea);
        auto meterArea = col.removeFromLeft(16);
        inputMeter.setBounds(meterArea);
        inputSlider.setBounds(col);
    }

    auto mainArea = mainCompRect.reduced(8);
    auto sectionRow = mainArea.removeFromTop(18);
    const int colW = mainArea.getWidth() / 8;
    {
        sections.clear();
        sections.push_back({ sectionRow.withX(mainArea.getX()).withWidth(colW * 2), "DYNAMICS" });
        sections.push_back({ sectionRow.withX(mainArea.getX() + colW * 2).withWidth(colW * 3), "AMP" });
        sections.push_back({ sectionRow.withX(mainArea.getX() + colW * 5).withWidth(mainArea.getWidth() - colW * 5), "EFFECTS" });
    }

    auto layoutSimpleModule = [&](juce::Rectangle<int> col, DecimuLedStackSelector& sel,
                                   juce::Slider& slider, juce::Label& label)
    {
        col = col.reduced(4);
        auto labelArea = col.removeFromBottom(20);
        label.setBounds(labelArea);
        auto selArea = col.removeFromTop(48);
        sel.setBounds(selArea);
        slider.setBounds(col);
    };

    // Tamaño de LED subido de 8x8 a 18x18 (área clickeable de 22px, antes 10px): en
    // testing real costaba apuntar justo con el mouse en el tamaño anterior.
    constexpr int ledAreaH = 22;
    constexpr int ledSize = 18;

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

    // Cab (v1.0): LED + selector de 6 gabinetes + LOAD IR y el nombre del IR cargado.
    auto layoutToggleModule = [&](juce::Rectangle<int> col, DecimuLedButton& led,
                                   DecimuLedStackSelector& sel, juce::Label& label)
    {
        col = col.reduced(4);
        auto labelArea = col.removeFromBottom(20);
        label.setBounds(labelArea);

        auto ledArea = col.removeFromTop(ledAreaH);
        led.setBounds(ledArea.withSizeKeepingCentre(ledSize, ledSize));
        col.removeFromTop(8);

        sel.setBounds(col.removeFromTop(juce::jmin(132, col.getHeight() - 60)));
        col.removeFromTop(10);
        loadIrButton.setBounds(col.removeFromTop(24));
        cabIrLabel.setBounds(col.removeFromTop(16));
    };

    // Drive: como layoutSimpleModule pero con LED arriba — sumado en 2da ronda de
    // testing (Drive era el único módulo "core" sin apagador propio).
    auto layoutSimpleModuleWithLed = [&](juce::Rectangle<int> col, DecimuLedButton& led,
                                          DecimuLedStackSelector& sel, juce::Slider& slider, juce::Label& label)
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

    layoutSimpleModule(mainArea.removeFromLeft(colW), gateModeSel, gateSlider, gateLabel);
    {
        // Comp: LED + selector + fader con el medidor de reducción al costado
        auto col = mainArea.removeFromLeft(colW);
        auto c = col.reduced(4);
        c.removeFromBottom(20);
        c.removeFromTop(ledAreaH + 48);
        compGrMeter.setBounds(c.removeFromRight(26).reduced(0, 4));
        layoutSimpleModuleWithLed(col.withTrimmedRight(26), compLedBtn, compModeSel, compSlider, compLabel);
        compLabel.setBounds(col.reduced(4).removeFromBottom(20));
    }
    // Drive (v1.0): con la perilla TIGHT
    layoutKnobModule(mainArea.removeFromLeft(colW), driveLedBtn, tightKnob, tightKnobLabel, driveModeSel, driveSlider, driveLabel);
    juce::ignoreUnused(layoutSimpleModuleWithLed);

    toneCompRect = mainArea.removeFromLeft(colW);
    layoutKnobModule(toneCompRect, toneLedBtn, toneMidKnob, toneKnobLabel, toneModeSel, toneSlider, toneLabel);

    layoutToggleModule(mainArea.removeFromLeft(colW), cabLedBtn, cabModeSel, cabLabel);

    modCompRect = mainArea.removeFromLeft(colW);
    layoutKnobModule(modCompRect, modLedBtn, modRateKnob, modKnobLabel, modModeSel, modSlider, modLabel);

    spaceCompRect = mainArea.removeFromLeft(colW);
    layoutKnobModule(spaceCompRect, spaceLedBtn, spacePreDelayKnob, spaceKnobLabel, spaceModeSel, spaceSlider, spaceLabel);

    echoCompRect = mainArea;
    layoutKnobModule(echoCompRect, echoLedBtn, echoFeedbackKnob, echoKnobLabel, echoDivisionSel, echoSlider, echoLabel);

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

void DecimulGuitarsEditor::timerCallback()
{
    inputMeter.setLevelDb(processorRef.inputPeakDb.load());
    inputMeter.repaint();

    outputMeter.setLevelDb(processorRef.outputPeakDb.load());
    outputMeter.repaint();

    vuArc.setLevelDb(processorRef.outputPeakDb.load());
    vuArc.repaint();

    bypassButton.repaint();

    if (!bpmLabel.isBeingEdited())
        bpmLabel.setText(juce::String((int) processorRef.manualBpm.load()) + " BPM",
                          juce::dontSendNotification);

    auto& apvts = processorRef.apvts;
    gateModeSel.setSelectedIndex((int) apvts.getRawParameterValue(ParamIDs::gateMode)->load());
    driveModeSel.setSelectedIndex((int) apvts.getRawParameterValue(ParamIDs::driveMode)->load());
    toneModeSel.setSelectedIndex((int) apvts.getRawParameterValue(ParamIDs::toneMode)->load());
    cabModeSel.setSelectedIndex((int) apvts.getRawParameterValue(ParamIDs::cabMode)->load());
    modModeSel.setSelectedIndex((int) apvts.getRawParameterValue(ParamIDs::modMode)->load());
    spaceModeSel.setSelectedIndex((int) apvts.getRawParameterValue(ParamIDs::spaceMode)->load());
    echoDivisionSel.setSelectedIndex((int) apvts.getRawParameterValue(ParamIDs::echoDivision)->load());
    compModeSel.setSelectedIndex((int) apvts.getRawParameterValue(ParamIDs::compMode)->load());
    compGrMeter.setReduction(processorRef.compReductionDb.load());

    const int cabMode = (int) apvts.getRawParameterValue(ParamIDs::cabMode)->load();
    const auto irName = processorRef.getCustomIrName();
    cabIrLabel.setText(cabMode == cab::custom ? (irName.isNotEmpty() ? irName : juce::String("(no IR)")) : juce::String(), juce::dontSendNotification);

    updateTuner();

    // 1.0: la pantalla del drive y los módulos apagados se atenúan
    driveView->repaint();
    auto en = [&](const juce::String& id) { return apvts.getRawParameterValue(id)->load() > 0.5f; };
    auto dim = [](bool on, std::initializer_list<juce::Component*> cs) { for (auto* c : cs) c->setAlpha(on ? 1.0f : 0.3f); };
    dim(en(ParamIDs::compEnabled), { &compSlider, &compModeSel, &compGrMeter, &compLabel });
    dim(en(ParamIDs::driveEnabled), { &driveSlider, &tightKnob, &tightKnobLabel, &driveModeSel, &driveLabel });
    dim(en(ParamIDs::toneEnabled), { &toneSlider, &toneMidKnob, &toneKnobLabel, &toneModeSel, &toneLabel });
    dim(en(ParamIDs::cabEnabled), { &cabModeSel, &loadIrButton, &cabIrLabel, &cabLabel });
    dim(en(ParamIDs::modEnabled), { &modSlider, &modRateKnob, &modKnobLabel, &modModeSel, &modLabel });
    dim(en(ParamIDs::spaceEnabled), { &spaceSlider, &spacePreDelayKnob, &spaceKnobLabel, &spaceModeSel, &spaceLabel });
    dim(en(ParamIDs::echoEnabled), { &echoSlider, &echoFeedbackKnob, &echoKnobLabel, &echoDivisionSel, &echoLabel });
}

void DecimulGuitarsEditor::updateTuner()
{
    // la entrada llega a la frecuencia del host; se baja a ~24 kHz promediando de a pares (o más)
    const double sr = processorRef.getSampleRate() > 0.0 ? processorRef.getSampleRate() : 48000.0;
    const int factor = juce::jmax(1, (int) std::lround(sr / 24000.0));
    int n;
    while ((n = processorRef.readTunerAudio(tunerScratch.data(), (int) tunerScratch.size())) > 0)
    {
        for (int i = 0; i < n; ++i)
        {
            tunerDecimAcc += tunerScratch[(size_t) i];
            if (++tunerDecimCount >= factor)
            {
                tunerRing[(size_t) tunerPos] = tunerDecimAcc / (float) factor;
                tunerPos = (tunerPos + 1) % (int) tunerRing.size();
                tunerDecimAcc = 0.0f;
                tunerDecimCount = 0;
            }
        }
        if (n < (int) tunerScratch.size())
            break;
    }
    if (++tunerTick % 3 != 0)   // ~10 lecturas por segundo
        return;
    const int len = (int) tunerWork.size();
    for (int i = 0; i < len; ++i)
        tunerWork[(size_t) i] = tunerRing[(size_t) ((tunerPos - len + i + (int) tunerRing.size() * 2) % (int) tunerRing.size())];
    tunerDisplay.setReading(tuner::detect(tunerWork.data(), len, sr / factor));
}
