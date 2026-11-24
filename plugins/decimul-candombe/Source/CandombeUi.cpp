#include "CandombeUi.h"
#include "LoopSlots.h"
#include <cmath>

namespace
{
    CandombeLook* look(juce::Component& c) { return dynamic_cast<CandombeLook*>(&c.getLookAndFeel()); }

    juce::Font displayFont(juce::Component& c, float h)
    {
        if (auto* l = look(c)) return l->display(h);
        return juce::Font(juce::FontOptions(h));
    }

    juce::String utf8(const char* s) { return juce::String(juce::CharPointer_UTF8(s)); }

    const char* rowName(int row) { return row == 0 ? "CHICO" : (row == 1 ? "PIANO" : "REPIQUE"); }

    // Caja con borde dorado fino y esquinas redondeadas, como los paneles del diseño.
    void drawFrame(juce::Graphics& g, juce::Rectangle<float> r, float radius = 8.0f)
    {
        g.setColour(CandColours::panel);
        g.fillRoundedRectangle(r, radius);
        g.setColour(CandColours::brass.withAlpha(0.75f));
        g.drawRoundedRectangle(r.reduced(0.5f), radius, 1.2f);
    }
}

// ================================ Perilla ================================

LabeledKnob::LabeledKnob(juce::AudioProcessorValueTreeState& state, const juce::String& paramID,
                         const juce::String& captionText, std::function<juce::String(float)> formatter)
    : caption(captionText), format(std::move(formatter))
{
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible(slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state, paramID, slider);
}

void LabeledKnob::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop(caption.isEmpty() ? 0 : 22);
    r.removeFromBottom(30);
    slider.setBounds(r);
}

void LabeledKnob::paint(juce::Graphics& g)
{
    auto r = getLocalBounds();
    if (caption.isNotEmpty())
    {
        g.setColour(CandColours::text);
        g.setFont(displayFont(*this, 22.0f));
        g.drawText(caption, r.removeFromTop(22), juce::Justification::centred);
    }
    auto bottom = r.removeFromBottom(30);
    // LED rojo encima del valor
    auto led = bottom.removeFromTop(8).withSizeKeepingCentre(6, 6).toFloat();
    g.setColour(CandColours::ledRed.withAlpha(0.85f));
    g.fillEllipse(led);
    g.setColour(CandColours::ledRed.withAlpha(0.25f));
    g.fillEllipse(led.expanded(3.0f));
    g.setColour(CandColours::cream);
    g.setFont(displayFont(*this, 21.0f));
    g.drawText(format ? format((float) slider.getValue()) : juce::String(slider.getValue(), 1), bottom, juce::Justification::centred);
}

// ================================ LED ================================

LedButton::LedButton(const juce::String& text, juce::Colour ledColour, Style s)
    : juce::Button(text), led(ledColour), style(s)
{
    setClickingTogglesState(true);
}

void LedButton::paintButton(juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced(1.0f);
    const bool on = getToggleState();

    juce::ColourGradient grad(juce::Colour(0xff2a2420).brighter(over ? 0.1f : 0.0f), r.getX(), r.getY(),
                              juce::Colour(0xff0e0c0a), r.getX(), r.getBottom(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(r, 4.0f);
    g.setColour(down ? CandColours::cream : (style == boxed && on ? CandColours::brickHot : CandColours::brass.withAlpha(0.7f)));
    g.drawRoundedRectangle(r, 4.0f, 1.2f);

    auto ledDot = [&](juce::Rectangle<float> a)
    {
        g.setColour(on ? led : led.darker(2.5f).withAlpha(0.8f));
        g.fillEllipse(a);
        if (on)
        {
            g.setColour(led.withAlpha(0.3f));
            g.fillEllipse(a.expanded(a.getWidth() * 0.7f));
        }
    };

    if (style == play)
    {
        auto ledArea = r.removeFromRight(r.getHeight() * 0.55f);
        g.setColour(CandColours::brass.withAlpha(0.5f));
        g.drawLine(ledArea.getX(), r.getY() + 4, ledArea.getX(), r.getBottom() - 4, 1.0f);
        ledDot(ledArea.withSizeKeepingCentre(10.0f, 10.0f));
        juce::Path tri;
        auto c = r.getCentre();
        const float s = r.getHeight() * 0.26f;
        tri.addTriangle(c.x - s * 0.8f, c.y - s, c.x - s * 0.8f, c.y + s, c.x + s, c.y);
        g.setColour(on ? CandColours::brickHot : CandColours::brick);
        g.fillPath(tri);
        return;
    }
    if (style == power)
    {
        g.setColour(on ? CandColours::brickHot : CandColours::brickDark);
        g.fillRoundedRectangle(r.withSizeKeepingCentre(r.getWidth() * 0.32f, 3.0f), 1.5f);
        return;
    }

    if (r.getWidth() < 44.0f)
    {
        // Botón chico (M / S): sin LED aparte, se enciende entero
        if (on)
        {
            g.setColour(led.withAlpha(0.85f));
            g.fillRoundedRectangle(r.reduced(2.0f), 3.0f);
        }
        g.setColour(on ? juce::Colour(0xff140f0c) : CandColours::text);
        g.setFont(displayFont(*this, r.getHeight() * 0.8f));
        g.drawText(getButtonText(), r, juce::Justification::centred);
        return;
    }
    auto ledArea = r.removeFromLeft(juce::jmin(r.getHeight(), 26.0f));
    ledDot(ledArea.withSizeKeepingCentre(9.0f, 9.0f));
    g.setColour(on ? CandColours::cream : CandColours::text);
    g.setFont(displayFont(*this, r.getHeight() * 0.7f));
    g.drawText(getButtonText(), r.reduced(2.0f, 0.0f), juce::Justification::centred);
}

// ================================ Tambor ================================

DrumPanel::DrumPanel(DecimulCandombeProcessor& p, int r, int num, const juce::String& n, juce::Image img)
    : proc(p), row(r), number(num), name(n), photo(std::move(img)),
      level(p.apvts, ParamIDs::drum(r, "Level"), "NIVEL", [](float v) { return v <= -59.9f ? juce::String("-INF") : juce::String(v, 1); }),
      pan(p.apvts, ParamIDs::drum(r, "Pan"), "PANEO", [](float v)
          {
              const int i = (int) std::lround(v);
              return i == 0 ? juce::String("C") : (i < 0 ? "L" + juce::String(-i) : "R" + juce::String(i));
          }),
      tune(p.apvts, ParamIDs::drum(r, "Tune"), "AFINAR", [](float v) { return (v > 0.04f ? "+" : "") + juce::String(v, 1); }),
      decay(p.apvts, ParamIDs::drum(r, "Decay"), "DECAY", [](float v) { return v >= 99.5f ? juce::String("NAT") : juce::String((int) std::lround(v)); })
{
    sound.onChange = [this]
    {
        const int id = sound.getSelectedId();
        if (id >= 1 && id < 90)
        {
            proc.clearDrumSample(row);
            proc.setDefaultSound(row, id - 1);
            proc.stateEdited();
            proc.auditionDrum(row);
        }
        else if (id == 100)
        {
            chooser = std::make_unique<juce::FileChooser>(utf8("Elegí un audio para el ") + name.toLowerCase(), juce::File(),
                                                          "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
            chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                 [this](const juce::FileChooser& fc)
                                 {
                                     if (fc.getResult().existsAsFile())
                                         proc.loadDrumSample(row, fc.getResult());
                                     rebuildSoundMenu();
                                 });
        }
        else if (id == 101)
        {
            proc.clearDrumSample(row);
            rebuildSoundMenu();
        }
    };
    addAndMakeVisible(sound);
    for (auto* k : { &level, &pan, &tune, &decay })
        addAndMakeVisible(*k);
    addAndMakeVisible(mute);
    addAndMakeVisible(solo);
    mute.setTooltip("Silenciar este tambor (golpes y su pista del loop)");
    solo.setTooltip(utf8("Escuchar sólo este tambor"));
    muteAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, ParamIDs::drum(r, "Mute"), mute);
    soloAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, ParamIDs::drum(r, "Solo"), solo);
    setTooltip(utf8("Clic en el tambor para escucharlo. Soltá un audio encima para usarlo como su sonido."));
    rebuildSoundMenu();
}

void DrumPanel::rebuildSoundMenu()
{
    sound.clear(juce::dontSendNotification);
    auto pack = proc.getPack();
    shownPack = pack.get();
    shownSample = proc.getDrumSampleName(row);
    for (int i = 0; i < candombe::numArticulations(row); ++i)
    {
        const bool has = pack != nullptr && pack->hasArticulation(row, i);
        sound.addItem(juce::String(candombe::articulation(row, i).label) + (has ? "" : "  (FULL)"), i + 1);
        sound.setItemEnabled(i + 1, has);
    }
    if (shownSample.isNotEmpty())
        sound.addItem("PROPIO: " + shownSample.toUpperCase(), 99);
    sound.addSeparator();
    sound.addItem("CARGAR AUDIO PROPIO...", 100);
    if (shownSample.isNotEmpty())
        sound.addItem("QUITAR AUDIO PROPIO", 101);

    sound.setSelectedId(shownSample.isNotEmpty() ? 99 : proc.getDefaultSound(row) + 1, juce::dontSendNotification);
}

void DrumPanel::refresh()
{
    if (proc.getPack().get() != shownPack || proc.getDrumSampleName(row) != shownSample)
        rebuildSoundMenu();
    const float a = proc.drumActivity[(size_t) row].load();
    if (std::fabs(a - glow) > 0.02f)
    {
        glow = a;
        repaint(photoArea());
    }
}

juce::Rectangle<int> DrumPanel::photoArea() const
{
    return { 14, 102, getWidth() - 28, 186 };
}

void DrumPanel::resized()
{
    auto r = getLocalBounds().reduced(14, 0);
    auto header = r.removeFromTop(60);
    auto ms = header.removeFromRight(76).withSizeKeepingCentre(76, 30);
    mute.setBounds(ms.removeFromLeft(35));
    ms.removeFromLeft(6);
    solo.setBounds(ms);
    sound.setBounds(r.removeFromTop(36).withSizeKeepingCentre(juce::jmin(r.getWidth() - 40, 230), 32));

    auto knobs = getLocalBounds().withTop(photoArea().getBottom() + 14).reduced(6, 4);
    const int w = knobs.getWidth() / 4;
    for (auto* k : { &level, &pan, &tune, &decay })
        k->setBounds(knobs.removeFromLeft(w));
}

void DrumPanel::paint(juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawFrame(g, r, 10.0f);

    // Encabezado: número en círculo, línea roja y nombre
    auto header = getLocalBounds().reduced(14, 0).removeFromTop(60).toFloat();
    auto badge = header.removeFromLeft(36.0f).withSizeKeepingCentre(34.0f, 34.0f);
    g.setColour(CandColours::brick);
    g.drawEllipse(badge, 1.6f);
    g.setFont(displayFont(*this, 26.0f));
    g.drawText(juce::String(number), badge.translated(0.0f, 1.0f), juce::Justification::centred);
    g.setColour(CandColours::brick.withAlpha(0.8f));
    g.drawLine(badge.getRight() + 4.0f, badge.getCentreY(), badge.getRight() + 26.0f, badge.getCentreY(), 1.2f);
    g.setColour(CandColours::cream);
    g.setFont(displayFont(*this, 50.0f));
    g.drawText(name, header.withTrimmedRight(76.0f).translated(0.0f, 3.0f), juce::Justification::centred);

    // Foto del tambor (clic para escucharlo); brilla cuando suena
    auto pa = photoArea().toFloat();
    if (photo.isValid())
        g.drawImage(photo, pa, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
    if (glow > 0.02f)
    {
        g.setColour(CandColours::brickHot.withAlpha(0.18f * glow));
        g.fillRect(pa);
        g.setColour(CandColours::brickHot.withAlpha(0.8f * glow));
        g.drawRect(pa, 2.0f);
    }
    if (shownSample.isNotEmpty())
    {
        auto tag = pa.removeFromBottom(26.0f);
        g.setColour(juce::Colours::black.withAlpha(0.7f));
        g.fillRect(tag);
        g.setColour(CandColours::brickHot);
        g.setFont(displayFont(*this, 20.0f));
        g.drawText("AUDIO PROPIO: " + shownSample.toUpperCase(), tag.reduced(6.0f, 0.0f), juce::Justification::centredLeft);
    }
    if (dragOver)
    {
        g.setColour(CandColours::brickHot.withAlpha(0.25f));
        g.fillRoundedRectangle(r.reduced(4.0f), 8.0f);
        g.setColour(CandColours::cream);
        g.setFont(displayFont(*this, 28.0f));
        g.drawText(utf8("SOLTÁ PARA USARLO COMO ") + name, photoArea(), juce::Justification::centred);
    }

    // Separador sobre las perillas
    g.setColour(CandColours::brass.withAlpha(0.45f));
    g.drawHorizontalLine(photoArea().getBottom() + 10, 22.0f, r.getRight() - 22.0f);
}

void DrumPanel::mouseDown(const juce::MouseEvent& e)
{
    if (photoArea().contains(e.getPosition()))
        proc.auditionDrum(row, 0.85f);
}

void DrumPanel::filesDropped(const juce::StringArray& files, int, int)
{
    dragOver = false;
    if (!files.isEmpty())
        proc.loadDrumSample(row, juce::File(files[0]));
    rebuildSoundMenu();
    repaint();
}

// ================================ Forma de onda ================================

void WaveformView::refresh()
{
    const auto fresh = proc.getLoopOverview();
    bool dirty = false;
    if (fresh.version != data.version)
    {
        data = fresh;
        dirty = true;
    }
    const float ph = proc.loopPhase();
    const bool act = proc.running.load() && proc.activeLoopIndex() > 0 && data.cycleBars > 0;
    if (dirty || act != active || std::fabs(ph - phase) > 0.001f)
    {
        phase = ph;
        active = act;
        repaint();
    }
}

void WaveformView::paint(juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto ruler = r.removeFromTop(26.0f);
    auto plot = r.reduced(10.0f, 4.0f);

    // Grilla: una línea por pulso, más marcada en cada compás
    const int bars = juce::jmax(1, data.cycleBars);
    const int beats = bars * 4;
    for (int b = 0; b <= beats; ++b)
    {
        const float x = plot.getX() + plot.getWidth() * (float) b / (float) beats;
        const bool barLine = b % 4 == 0;
        g.setColour(CandColours::brass.withAlpha(barLine ? 0.45f : 0.16f));
        g.drawVerticalLine((int) x, plot.getY(), plot.getBottom());
        // Rótulos "compás,pulso" (con muchos compases, sólo los compases)
        if (b < beats && (bars <= 2 || barLine))
        {
            g.setColour(CandColours::text);
            g.setFont(displayFont(*this, 20.0f));
            const juce::String label = bars <= 2 ? juce::String(b / 4 + 1) + "," + juce::String(b % 4 + 1) : juce::String(b / 4 + 1);
            g.drawText(label, juce::Rectangle<float>(x - 20.0f, ruler.getY(), 40.0f, ruler.getHeight()), juce::Justification::centred);
        }
    }
    for (int i = 1; i < 4; ++i)
    {
        g.setColour(CandColours::brass.withAlpha(0.12f));
        g.drawHorizontalLine((int) (plot.getY() + plot.getHeight() * i / 4.0f), plot.getX(), plot.getRight());
    }

    // Forma de onda en espejo
    if (!data.peaks.empty())
    {
        juce::Path wave;
        const float mid = plot.getCentreY();
        const float half = plot.getHeight() * 0.46f;
        const int n = (int) data.peaks.size();
        float top = 0.0f;
        for (float p : data.peaks) top = juce::jmax(top, p);
        const float norm = top > 0.0001f ? 1.0f / top : 1.0f;
        wave.startNewSubPath(plot.getX(), mid);
        for (int i = 0; i < n; ++i)
            wave.lineTo(plot.getX() + plot.getWidth() * (float) i / (float) (n - 1), mid - half * data.peaks[(size_t) i] * norm);
        for (int i = n - 1; i >= 0; --i)
            wave.lineTo(plot.getX() + plot.getWidth() * (float) i / (float) (n - 1), mid + half * data.peaks[(size_t) i] * norm);
        wave.closeSubPath();
        g.setColour(CandColours::brickHot.withAlpha(0.85f));
        g.fillPath(wave);
    }
    else
    {
        g.setColour(CandColours::muted);
        g.setFont(displayFont(*this, 24.0f));
        g.drawText("SIN LOOP", plot, juce::Justification::centred);
    }

    // Corchetes dorados en los bordes del loop y cursor
    g.setColour(CandColours::brass.brighter(0.4f));
    for (float x : { plot.getX(), plot.getRight() })
    {
        g.fillRect(x - 2.0f, plot.getY(), 4.0f, plot.getHeight());
        g.fillRect(x - 6.0f, plot.getY(), 12.0f, 3.0f);
        g.fillRect(x - 6.0f, plot.getBottom() - 3.0f, 12.0f, 3.0f);
    }
    if (active)
    {
        const float x = plot.getX() + plot.getWidth() * phase;
        g.setColour(CandColours::cream);
        g.drawLine(x, plot.getY(), x, plot.getBottom(), 2.0f);
    }
}

// ================================ Loops ================================

LoopSection::LoopSection(DecimulCandombeProcessor& p)
    : proc(p),
      level(p.apvts, ParamIDs::loopLevel, "NIVEL", [](float v) { return v <= -59.9f ? juce::String("-INF") : juce::String(v, 1); }),
      wave(p)
{
    loopBox.onChange = [this]
    {
        const int id = loopBox.getSelectedId();
        if (id == 0)
            return;
        auto setLoop = [this](int v)
        {
            if (auto* prm = proc.apvts.getParameter(ParamIDs::loop))
                prm->setValueNotifyingHost(prm->convertTo0to1((float) v));
        };
        if (id == 1000)         // "Cargar audio propio..."
        {
            chooser = std::make_unique<juce::FileChooser>(utf8("Elegí un loop (audio estéreo)"), juce::File(),
                                                          "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
            chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                 [this, setLoop](const juce::FileChooser& fc)
                                 {
                                     if (fc.getResult().existsAsFile() && proc.loadOwnLoop(fc.getResult()))
                                         setLoop(DecimulCandombeProcessor::ownLoopIndex);
                                     shownLoop = -1;
                                     refresh();
                                 });
            return;
        }
        setLoop(id == 999 ? 0 : id);
    };
    addAndMakeVisible(loopBox);

    addAndMakeVisible(loopOn);
    loopOnAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, ParamIDs::loopOn, loopOn);
    addAndMakeVisible(level);

    barsDown.onClick = [this] { proc.setOwnLoopBars(juce::jmax(1, proc.getOwnLoopBars() / 2)); repaint(); };
    barsUp.onClick = [this] { proc.setOwnLoopBars(juce::jmin(16, proc.getOwnLoopBars() * 2)); repaint(); };
    barsDown.setTooltip(utf8("El loop dura la mitad de compases (el tempo de origen baja a la mitad)"));
    barsUp.setTooltip(utf8("El loop dura el doble de compases"));
    addChildComponent(barsDown);
    addChildComponent(barsUp);

    addAndMakeVisible(wave);
    dragOut.setTooltip(utf8("Arrastrá este botón a una pista del DAW: suelta como audio lo que sale del plugin: el loop y la secuencia (una vuelta del loop, al tempo del proyecto y con tu mezcla). Con un clic lo guardás como WAV."));
    addAndMakeVisible(dragOut);
    rebuildLoopMenu();
}

void LoopSection::rebuildLoopMenu()
{
    auto pack = proc.getPack();
    shownPack = pack.get();
    shownOwn = proc.hasOwnLoop();
    loopBox.clear(juce::dontSendNotification);
    loopBox.addItem("SIN LOOP", 999);
    for (int i = 1; i <= candombe::numLoopSlots; ++i)
    {
        const auto& slot = candombe::loopSlot(i);
        const bool has = pack != nullptr && pack->hasLoop(slot.sourceIndex);
        loopBox.addItem(juce::String(i) + ". " + slot.label + (has ? "" : "  (FULL)"), i);
        loopBox.setItemEnabled(i, has);
    }
    // En la Full, además, los 17 loops del pack enteros.
    if (pack != nullptr && pack->isFull())
    {
        loopBox.addSectionHeading("LOOPS DEL PACK (CUERDA COMPLETA)");
        for (int i = 1; i <= candombe::numRawLoops; ++i)
            if (pack->hasLoop(i))
                loopBox.addItem("PACK " + juce::String(i).paddedLeft('0', 2), candombe::firstRawLoop + i - 1);
    }
    loopBox.addSeparator();
    if (shownOwn)
        loopBox.addItem("PROPIO: " + proc.getOwnLoopName().toUpperCase(), DecimulCandombeProcessor::ownLoopIndex);
    loopBox.addItem("CARGAR AUDIO PROPIO...", 1000);
    shownLoop = -1;
}

static juce::String loopName(int loop)
{
    if (loop <= 0) return "SIN LOOP";
    if (loop == DecimulCandombeProcessor::ownLoopIndex) return "PROPIO";
    if (loop <= candombe::numLoopSlots) return juce::String(candombe::loopSlot(loop).label);
    return "PACK " + juce::String(loop - candombe::firstRawLoop + 1).paddedLeft('0', 2);
}

juce::String LoopSection::statusText() const
{
    const int loop = (int) std::lround(proc.apvts.getRawParameterValue(ParamIDs::loop)->load());
    switch (proc.loopState.load())
    {
        case DecimulCandombeProcessor::loopRendering: return utf8("AJUSTANDO AL TEMPO…");
        case DecimulCandombeProcessor::loopMissing:   return utf8("ESE LOOP NO ESTÁ EN ESTE PACK");
        case DecimulCandombeProcessor::loopReady:
            if (proc.loopEngine().isPending() && proc.running.load())
                return utf8("PRÓXIMO: ") + loopName(loop) + utf8(" · ENTRA AL TERMINAR LA VUELTA");
            return loopName(loop) + utf8(" · DE ") + juce::String(proc.uiSourceBpm.load()) + " A " + juce::String(proc.uiBpm.load(), 1) + " BPM";
        default: break;
    }
    return "SIN LOOP";
}

void LoopSection::refresh()
{
    if (proc.getPack().get() != shownPack || proc.hasOwnLoop() != shownOwn)
        rebuildLoopMenu();
    const int loop = (int) std::lround(proc.apvts.getRawParameterValue(ParamIDs::loop)->load());
    if (loop != shownLoop)
    {
        shownLoop = loop;
        loopBox.setSelectedId(loop <= 0 ? 999 : loop, juce::dontSendNotification);
        const bool own = loop == DecimulCandombeProcessor::ownLoopIndex;
        barsDown.setVisible(own);
        barsUp.setVisible(own);
        repaint();
    }
    wave.refresh();
    repaint(statusLine);
    repaint(dropZone);
}

void LoopSection::resized()
{
    auto r = getLocalBounds().reduced(16, 12);
    auto left = r.removeFromLeft(330);
    r.removeFromLeft(18);

    left.removeFromTop(30);                                   // título "LOOP"
    loopBox.setBounds(left.removeFromTop(36));
    left.removeFromTop(10);
    auto bottom = left.removeFromBottom(92);
    dropZone = left.reduced(0, 2);
    auto ctrl = bottom;
    loopOn.setBounds(ctrl.removeFromLeft(130).withSizeKeepingCentre(130, 38));
    level.setBounds(ctrl.removeFromRight(110));
    auto bars = ctrl.withSizeKeepingCentre(76, 30);
    barsDown.setBounds(bars.removeFromLeft(34));
    barsUp.setBounds(bars.removeFromRight(34));

    statusLine = r.removeFromBottom(34);
    dragOut.setBounds(statusLine.removeFromRight(200).reduced(0, 2));
    wave.setBounds(r);
}

void LoopSection::paint(juce::Graphics& g)
{
    drawFrame(g, getLocalBounds().toFloat(), 10.0f);

    auto title = getLocalBounds().reduced(16, 12).removeFromTop(28);
    g.setColour(CandColours::brass.withAlpha(0.6f));
    g.drawHorizontalLine(title.getCentreY(), (float) title.getX(), (float) title.getX() + 6.0f);
    g.setColour(CandColours::cream);
    g.setFont(displayFont(*this, 28.0f));
    g.drawText("LOOP", title.withTrimmedLeft(12), juce::Justification::centredLeft);

    // Zona para soltar un audio (o el nombre del loop propio y sus compases)
    auto z = dropZone.toFloat();
    g.setColour(juce::Colour(0xff0c0a08));
    g.fillRoundedRectangle(z, 6.0f);
    juce::Path border;
    border.addRoundedRectangle(z.reduced(1.0f), 6.0f);
    juce::Path dashed;
    const float dashes[] = { 6.0f, 5.0f };
    juce::PathStrokeType(1.4f).createDashedStroke(dashed, border, dashes, 2);
    g.setColour(dragOver ? CandColours::cream : CandColours::brick);
    g.fillPath(dashed);

    const int loop = (int) std::lround(proc.apvts.getRawParameterValue(ParamIDs::loop)->load());
    if (loop == DecimulCandombeProcessor::ownLoopIndex && proc.hasOwnLoop())
    {
        g.setColour(CandColours::cream);
        g.setFont(displayFont(*this, 26.0f));
        g.drawFittedText(proc.getOwnLoopName().toUpperCase(), z.reduced(12.0f, 8.0f).removeFromTop(64.0f).toNearestInt(),
                         juce::Justification::centred, 2);
        g.setColour(CandColours::brickHot);
        g.setFont(displayFont(*this, 22.0f));
        g.drawText(juce::String(proc.getOwnLoopBars()) + utf8(proc.getOwnLoopBars() == 1 ? " COMPÁS" : " COMPASES")
                       + utf8(" · ORIGEN ≈ ") + juce::String(proc.getOwnLoopBpm(), 1) + " BPM",
                   z.reduced(10.0f).removeFromBottom(30.0f), juce::Justification::centred);
    }
    else
    {
        // Icono de onda + texto
        auto icon = z.withSizeKeepingCentre(90.0f, 34.0f).translated(0.0f, -16.0f);
        const float heights[] = { 0.25f, 0.45f, 0.7f, 1.0f, 0.8f, 0.55f, 0.9f, 0.6f, 0.35f };
        const float bw = icon.getWidth() / 9.0f;
        g.setColour(CandColours::brick);
        for (int i = 0; i < 9; ++i)
        {
            const float h = icon.getHeight() * heights[i];
            g.fillRoundedRectangle(icon.getX() + i * bw + bw * 0.2f, icon.getCentreY() - h * 0.5f, bw * 0.6f, h, bw * 0.3f);
        }
        g.setFont(displayFont(*this, 26.0f));
        g.drawText(utf8(dragOver ? "SOLTALO ACÁ" : "ARRASTRÁ UN AUDIO ESTÉREO ACÁ"),
                   z.withTop(icon.getBottom() + 6.0f).withHeight(32.0f), juce::Justification::centred);
    }

    g.setColour(CandColours::muted);
    g.setFont(displayFont(*this, 21.0f));
    g.drawText(statusText(), statusLine, juce::Justification::centredLeft);
}

void LoopSection::mouseDown(const juce::MouseEvent& e)
{
    if (dropZone.contains(e.getPosition()))
        loopBox.setSelectedId(1000, juce::sendNotificationSync);       // abre el selector de archivos
}

void LoopSection::filesDropped(const juce::StringArray& files, int, int)
{
    dragOver = false;
    if (!files.isEmpty() && proc.loadOwnLoop(juce::File(files[0])))
        if (auto* prm = proc.apvts.getParameter(ParamIDs::loop))
            prm->setValueNotifyingHost(prm->convertTo0to1((float) DecimulCandombeProcessor::ownLoopIndex));
    shownLoop = -1;
    refresh();
    repaint();
}

void RenderDragButton::mouseDrag(const juce::MouseEvent& e)
{
    if (dragged || e.getDistanceFromDragStart() < 6)
        return;
    dragged = true;
    auto file = proc.renderCurrentLoopToFile(sequenceOnly);
    if (file.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles({ file.getFullPathName() }, false, this);
}

void RenderDragButton::mouseUp(const juce::MouseEvent& e)
{
    juce::TextButton::mouseUp(e);
    if (dragged)
    {
        dragged = false;
        return;
    }
    // Clic sin arrastrar: guardar el loop como WAV donde elijas.
    auto file = proc.renderCurrentLoopToFile(sequenceOnly);
    if (!file.existsAsFile())
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "Candombe",
            sequenceOnly ? utf8("La secuencia está vacía: poné algunos golpes primero.")
                         : utf8("No hay nada sonando: elegí un loop o prendé el secuenciador (SEQ ON)."));
        return;
    }
    chooser = std::make_unique<juce::FileChooser>("Guardar el loop como WAV",
                                                  juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(file.getFileName()),
                                                  "*.wav");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                         [file](const juce::FileChooser& fc)
                         {
                             auto dest = fc.getResult();
                             if (dest != juce::File())
                                 file.copyFileTo(dest.withFileExtension("wav"));
                         });
}

