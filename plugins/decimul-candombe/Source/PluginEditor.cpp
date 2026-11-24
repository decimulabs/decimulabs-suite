#include "PluginEditor.h"
#include <cmath>

namespace
{
    constexpr int canvasSize = 1000;

    juce::Image loadJpg(const void* data, int size)
    {
        return juce::ImageFileFormat::loadFrom(data, (size_t) size);
    }

    juce::String utf8(const char* s) { return juce::String(juce::CharPointer_UTF8(s)); }
}

DecimulCandombeEditor::DecimulCandombeEditor(DecimulCandombeProcessor& p)
    : juce::AudioProcessorEditor(&p), processorRef(p),
      bpmKnob(p.apvts, ParamIDs::bpm, {}, [](float v) { return juce::String(v, 1); }),
      output(p.apvts, ParamIDs::master, "OUTPUT", [](float v) { return juce::String(v, 1); })
{
    setLookAndFeel(&look);
    addAndMakeVisible(canvas);
    canvas.setLookAndFeel(&look);

    guarda = loadJpg(CandombeData::guarda_jpg, CandombeData::guarda_jpgSize);

    // ---- Barra de arriba
    canvas.addAndMakeVisible(power);
    canvas.addAndMakeVisible(play);
    canvas.addAndMakeVisible(bpmKnob);
    canvas.addAndMakeVisible(output);
    power.setTooltip("Prender / apagar el plugin");
    play.setTooltip(utf8("Hace correr los loops y el secuenciador con el tempo de acá, aunque el DAW esté parado"));
    bpmKnob.slider.setTooltip(utf8("Tempo cuando el DAW está parado o no hay DAW. Con el DAW en play manda el tempo del proyecto."));
    powerAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, ParamIDs::power, power);
    playAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, ParamIDs::play, play);

    for (auto* b : { &pageDrums, &pageSeq })
    {
        b->setClickingTogglesState(false);
        canvas.addAndMakeVisible(*b);
    }
    pageDrums.onClick = [this] { showPage(0); };
    pageSeq.onClick = [this] { showPage(1); };

    // ---- Páginas
    chico = std::make_unique<DrumPanel>(p, 0, 1, "CHICO", loadJpg(CandombeData::drumchico_jpg, CandombeData::drumchico_jpgSize));
    repique = std::make_unique<DrumPanel>(p, 2, 2, "REPIQUE", loadJpg(CandombeData::drumrepique_jpg, CandombeData::drumrepique_jpgSize));
    piano = std::make_unique<DrumPanel>(p, 1, 3, "PIANO", loadJpg(CandombeData::drumpiano_jpg, CandombeData::drumpiano_jpgSize));
    loopSection = std::make_unique<LoopSection>(p);
    sequencer = std::make_unique<SequencerPage>(p);
    for (juce::Component* c : { (juce::Component*) chico.get(), (juce::Component*) repique.get(), (juce::Component*) piano.get(),
                                (juce::Component*) loopSection.get(), (juce::Component*) sequencer.get() })
        canvas.addChildComponent(*c);

    showPage(0);

    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio(1.0);
    setResizeLimits(560, 560, 1500, 1500);
    setSize(820, 820);
    startTimerHz(30);
}

DecimulCandombeEditor::~DecimulCandombeEditor()
{
    stopTimer();
    canvas.setLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
}

void DecimulCandombeEditor::showPage(int newPage)
{
    page = newPage;
    chico->setVisible(page == 0);
    repique->setVisible(page == 0);
    piano->setVisible(page == 0);
    loopSection->setVisible(page == 0);
    sequencer->setVisible(page == 1);
    pageDrums.setToggleState(page == 0, juce::dontSendNotification);
    pageSeq.setToggleState(page == 1, juce::dontSendNotification);
}

void DecimulCandombeEditor::resized()
{
    // El lienzo se diseña en 1000 x 1000 y se escala entero.
    const float scale = (float) juce::jmin(getWidth(), getHeight()) / (float) canvasSize;
    canvas.setBounds(0, 0, canvasSize, canvasSize);
    canvas.setTransform(juce::AffineTransform::scale(scale));

    // ---- Barra de arriba (y 22..170)
    power.setBounds(50, 76, 64, 60);
    bpmKnob.setBounds(268, 56, 76, 110);
    play.setBounds(742, 78, 150, 60);
    output.setBounds(892, 34, 92, 130);

    pageDrums.setBounds(330, 178, 160, 34);
    pageSeq.setBounds(510, 178, 160, 34);

    // ---- Tambores (y 222..664) y loop (y 676..930)
    const int top = 222, panelH = 420, gap = 12, side = 26;
    const int w = (canvasSize - 2 * side - 2 * gap) / 3;
    chico->setBounds(side, top, w, panelH);
    repique->setBounds(side + w + gap, top, w, panelH);
    piano->setBounds(side + 2 * (w + gap), top, w, panelH);
    loopSection->setBounds(side, top + panelH + 12, canvasSize - 2 * side, 278);

    sequencer->setBounds(side, top, canvasSize - 2 * side, panelH + 12 + 278);
}

void DecimulCandombeEditor::paint(juce::Graphics& g)
{
    g.fillAll(CandColours::bg);
}

void DecimulCandombeEditor::paintCanvas(juce::Graphics& g)
{
    auto full = juce::Rectangle<float>(0, 0, (float) canvasSize, (float) canvasSize);
    juce::ColourGradient bg(juce::Colour(0xff1b1714), 500.0f, 300.0f, CandColours::bg, 0.0f, 1000.0f, true);
    g.setGradientFill(bg);
    g.fillRect(full);
    g.setColour(CandColours::brass.withAlpha(0.35f));
    g.drawRoundedRectangle(full.reduced(8.0f), 12.0f, 1.2f);

    // ---- Barra de arriba
    auto bar = juce::Rectangle<float>(26.0f, 22.0f, 948.0f, 148.0f);
    g.setColour(CandColours::panel);
    g.fillRoundedRectangle(bar, 10.0f);
    g.setColour(CandColours::brass.withAlpha(0.75f));
    g.drawRoundedRectangle(bar, 10.0f, 1.2f);
    for (auto c : { bar.getTopLeft() + juce::Point<float>(14, 14), bar.getTopRight() + juce::Point<float>(-14, 14),
                    bar.getBottomLeft() + juce::Point<float>(14, -14), bar.getBottomRight() + juce::Point<float>(-14, -14) })
    {
        g.setColour(juce::Colour(0xff5d554b));
        g.fillEllipse(c.x - 5, c.y - 5, 10, 10);
        g.setColour(juce::Colour(0xff201c18));
        g.drawLine(c.x - 3, c.y, c.x + 3, c.y, 1.2f);
    }

    g.setFont(look.display(24.0f));
    g.setColour(CandColours::text);
    g.drawText("POWER", juce::Rectangle<float>(40, 34, 84, 24), juce::Justification::centred);
    const bool on = power.getToggleState();
    g.setColour(on ? CandColours::ledRed : CandColours::brickDark);
    g.fillEllipse(77, 60, 10, 10);
    if (on) { g.setColour(CandColours::ledRed.withAlpha(0.3f)); g.fillEllipse(73, 56, 18, 18); }

    // Tempo: display rojo tipo LED + perilla
    const bool host = processorRef.hasHost.load() && processorRef.running.load() && !play.getToggleState();
    g.setColour(CandColours::text);
    g.drawText(host ? "BPM (DAW)" : "BPM", juce::Rectangle<float>(140, 34, 130, 24), juce::Justification::centred);
    auto display = juce::Rectangle<float>(148, 76, 114, 56);
    g.setColour(juce::Colour(0xff0a0807));
    g.fillRoundedRectangle(display, 4.0f);
    g.setColour(CandColours::brass.withAlpha(0.6f));
    g.drawRoundedRectangle(display, 4.0f, 1.0f);
    g.setColour(CandColours::ledRed);
    g.setFont(look.digits(44.0f));
    g.drawText(juce::String(processorRef.uiBpm.load(), 1), display, juce::Justification::centred);

    // Título
    g.setColour(CandColours::cream);
    g.setFont(look.display(52.0f));
    g.drawFittedText(utf8("LA MÁQUINA DE HACER CANDOMBE"), juce::Rectangle<int>(338, 42, 414, 60), juce::Justification::centred, 1, 0.8f);
    g.setColour(CandColours::brickHot);
    g.setFont(look.display(30.0f));
    g.drawText(utf8("C H I C O  ·  R E P I Q U E  ·  P I A N O"), juce::Rectangle<float>(350, 104, 390, 34), juce::Justification::centred);
    g.setColour(CandColours::muted);
    g.setFont(look.display(16.0f));
    g.drawText("MUNDO MARINI + DECIMULABS", juce::Rectangle<float>(350, 138, 390, 20), juce::Justification::centred);

    g.setColour(CandColours::text);
    g.setFont(look.display(24.0f));
    g.drawText("PLAY", juce::Rectangle<float>(742, 34, 150, 24), juce::Justification::centred);

    // Pack (LITE / FULL) junto a las pestañas
    if (auto pack = processorRef.getPack())
    {
        auto badge = juce::Rectangle<float>(690, 180, 60, 30);
        g.setColour((pack->isFull() ? CandColours::brickHot : CandColours::muted).withAlpha(0.2f));
        g.fillRoundedRectangle(badge, 4.0f);
        g.setColour(pack->isFull() ? CandColours::brickHot : CandColours::muted);
        g.drawRoundedRectangle(badge, 4.0f, 1.0f);
        g.setFont(look.display(22.0f));
        g.drawText(pack->isFull() ? "FULL" : "LITE", badge, juce::Justification::centred);
    }

    // Guarda de abajo
    if (guarda.isValid())
        g.drawImage(guarda, juce::Rectangle<float>(26.0f, 940.0f, 948.0f, 948.0f * (float) guarda.getHeight() / (float) guarda.getWidth()),
                    juce::RectanglePlacement::stretchToFit);
}

void DecimulCandombeEditor::timerCallback()
{
    chico->refresh();
    repique->refresh();
    piano->refresh();
    loopSection->refresh();
    if (page == 1)
        sequencer->refresh();

    const float bpm = processorRef.uiBpm.load();
    const bool host = processorRef.hasHost.load();
    const bool running = processorRef.running.load();
    if (bpm != shownBpm || host != shownHost || running != shownRunning)
    {
        shownBpm = bpm;
        shownHost = host;
        shownRunning = running;
        canvas.repaint(0, 0, canvasSize, 220);
    }
}
