#include "CandombeUi.h"
#include "Articulations.h"
#include <cmath>

// ================================ Secuenciador ================================

namespace
{
    juce::Font displayFont(juce::Component& c, float h)
    {
        if (auto* l = dynamic_cast<CandombeLook*>(&c.getLookAndFeel())) return l->display(h);
        return juce::Font(juce::FontOptions(h));
    }

    juce::String utf8(const char* s) { return juce::String(juce::CharPointer_UTF8(s)); }

    const char* rowName(int row) { return row == 0 ? "CHICO" : (row == 1 ? "PIANO" : "REPIQUE"); }

    // Orden de las filas en pantalla: chico, repique, piano (como en el diseño).
    constexpr int screenRowToDrum[3] = { 0, 2, 1 };

    // Columna de un paso dentro de la banda de la fila (con un hueco entre pulsos).
    juce::Rectangle<float> stepColumn(juce::Rectangle<float> band, int drum, int step)
    {
        const int steps = candombe::stepsInRow(drum);
        const float beatGap = 12.0f;
        const float w = (band.getWidth() - beatGap * 3.0f) / (float) steps;
        const int perBeat = candombe::stepsPerBeat(drum);
        const float x = band.getX() + (float) step * w + (float) (step / perBeat) * beatGap;
        return { x + 2.0f, band.getY(), w - 4.0f, band.getHeight() };
    }
}

SequencerPage::SequencerPage(DecimulCandombeProcessor& p)
    : proc(p),
      humanize(p.apvts, ParamIDs::humanize, "HUMANIZAR", [](float v) { return juce::String((int) std::lround(v)) + "%"; })
{
    for (int s = 0; s < 3; ++s)
    {
        const int drum = screenRowToDrum[s];
        auto& b = rowLabels[(size_t) s];
        b.setButtonText(rowName(drum));
        b.setTooltip("Tocar el " + juce::String(rowName(drum)).toLowerCase() + utf8(" (soltá un audio acá para cambiar su sonido)"));
        b.onClick = [this, drum] { proc.auditionDrum(drum, 0.85f); };
        b.getProperties().set("cream", true);
        b.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff1d1611));
        b.setColour(juce::TextButton::textColourOnId, juce::Colour(0xff1d1611));
        addAndMakeVisible(b);
    }
    addAndMakeVisible(seqOn);
    seqOnAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, ParamIDs::seqOn, seqOn);
    addAndMakeVisible(humanize);
    clearAll.onClick = [this] { confirm(utf8("¿Borrar toda la secuencia (los tres tambores)?"), [this] { proc.sequencer().clear(); }); };
    example.onClick = [this] { loadExample(); };
    example.setTooltip(utf8("Carga un patrón de chico para empezar"));
    addAndMakeVisible(clearAll);
    addAndMakeVisible(example);
    savePat.onClick = [this] { savePattern(); };
    openPat.onClick = [this] { openPattern(); };
    savePat.setTooltip(utf8("Guardar esta secuencia en un archivo"));
    openPat.setTooltip(utf8("Abrir una secuencia guardada"));
    dragOut.setTooltip(utf8("Arrastralo al DAW: suelta la secuencia como audio (un compás). Con un clic, la guarda como WAV."));
    addAndMakeVisible(savePat);
    addAndMakeVisible(openPat);
    addAndMakeVisible(dragOut);
}

namespace
{
    juce::File patternFolder()
    {
        auto d = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                     .getChildFile("La Maquina de Hacer Candombe").getChildFile("Secuencias");
        d.createDirectory();
        return d;
    }
}

void SequencerPage::savePattern()
{
    chooser = std::make_unique<juce::FileChooser>(utf8("Guardar la secuencia"), patternFolder().getChildFile("Secuencia.candombe"), "*.candombe");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                         [this](const juce::FileChooser& fc)
                         {
                             auto f = fc.getResult();
                             if (f == juce::File())
                                 return;
                             juce::XmlElement xml("CandombeSecuencia");
                             xml.setAttribute("version", 1);
                             xml.setAttribute("pattern2", juce::String(proc.sequencer().serialise()));
                             f.withFileExtension("candombe").replaceWithText(xml.toString());
                         });
}

void SequencerPage::openPattern()
{
    chooser = std::make_unique<juce::FileChooser>(utf8("Abrir una secuencia"), patternFolder(), "*.candombe");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [this](const juce::FileChooser& fc)
                         {
                             auto f = fc.getResult();
                             if (!f.existsAsFile())
                                 return;
                             auto xml = juce::XmlDocument::parse(f);
                             if (xml == nullptr || !xml->hasAttribute("pattern2"))
                             {
                                 juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Candombe",
                                                                        utf8("Ese archivo no es una secuencia del candombe."));
                                 return;
                             }
                             proc.sequencer().deserialise(xml->getStringAttribute("pattern2").toStdString());
                             proc.stateEdited();
                             repaint();
                         });
}

void SequencerPage::confirm(const juce::String& question, std::function<void()> action)
{
    auto opts = juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::QuestionIcon)
                    .withTitle("Candombe").withMessage(question)
                    .withButton("BORRAR").withButton("CANCELAR").withAssociatedComponent(this);
    juce::Component::SafePointer<SequencerPage> safe(this);
    juce::AlertWindow::showAsync(opts, [safe, action](int result)
    {
        if (safe == nullptr || result != 1)
            return;
        action();
        safe->proc.stateEdited();
        safe->repaint();
    });
}

void SequencerPage::loadExample()
{
    auto& s = proc.sequencer();
    s.clear();
    // Chico: palo, mano y palo suave en las tres primeras semicorcheas de cada pulso.
    for (int beat = 0; beat < 4; ++beat)
    {
        s.set(0, beat * 4 + 0, candombe::makeCell(candombe::velocityStrong, -1));
        s.set(0, beat * 4 + 1, candombe::makeCell(candombe::velocityNormal, -1));
        s.set(0, beat * 4 + 2, candombe::makeCell(candombe::velocityNormal, -1));
    }
    proc.stateEdited();
    repaint();
}

void SequencerPage::resized()
{
    auto r = getLocalBounds().reduced(22, 0);
    r.removeFromTop(118);                         // título y explicación
    auto bottom = r.removeFromBottom(112);
    for (int s = 0; s < 3; ++s)
    {
        auto band = r.removeFromTop(r.getHeight() / (3 - s));
        rowArea[(size_t) s] = band;
        labelArea[(size_t) s] = band.withWidth(140).withSizeKeepingCentre(130, 64);
        rowLabels[(size_t) s].setBounds(labelArea[(size_t) s]);
    }

    bottom.removeFromTop(16);
    auto bar = bottom.removeFromTop(90);
    seqOn.setBounds(bar.removeFromLeft(150).withSizeKeepingCentre(150, 42));
    bar.removeFromLeft(20);
    humanize.setBounds(bar.removeFromLeft(120));
    bar.removeFromLeft(16);
    auto buttons = bar.withSizeKeepingCentre(bar.getWidth(), 42);
    const int gap = 8;
    savePat.setBounds(buttons.removeFromLeft(98));     buttons.removeFromLeft(gap);
    openPat.setBounds(buttons.removeFromLeft(86));     buttons.removeFromLeft(gap);
    dragOut.setBounds(buttons.removeFromLeft(172));    buttons.removeFromLeft(gap);
    clearAll.setBounds(buttons.removeFromRight(128));  buttons.removeFromRight(gap);
    example.setBounds(buttons);
}

juce::Rectangle<float> SequencerPage::cellBounds(int screenRow, int step) const
{
    // La banda de la fila: arriba los pasos, abajo la franja de velocity.
    auto band = rowArea[(size_t) screenRow].withTrimmedLeft(160).toFloat().reduced(0.0f, 24.0f);
    band.removeFromBottom(40.0f);
    return stepColumn(band, screenRowToDrum[screenRow], step);
}

juce::Rectangle<float> SequencerPage::velocityBounds(int screenRow, int step) const
{
    auto band = rowArea[(size_t) screenRow].withTrimmedLeft(160).toFloat().reduced(0.0f, 24.0f);
    band = band.removeFromBottom(34.0f);
    return stepColumn(band, screenRowToDrum[screenRow], step);
}

SequencerPage::Hit SequencerPage::hitTest(juce::Point<int> p) const
{
    for (int s = 0; s < 3; ++s)
    {
        const int drum = screenRowToDrum[s];
        for (int st = 0; st < candombe::stepsInRow(drum); ++st)
        {
            if (cellBounds(s, st).expanded(2.0f, 0.0f).contains(p.toFloat()))
                return { s, st, false };
            if (velocityBounds(s, st).expanded(2.0f, 3.0f).contains(p.toFloat()))
                return { s, st, true };
        }
    }
    return {};
}

void SequencerPage::paint(juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour(CandColours::panel);
    g.fillRoundedRectangle(r, 12.0f);
    g.setColour(CandColours::brass.withAlpha(0.75f));
    g.drawRoundedRectangle(r.reduced(0.5f), 12.0f, 1.2f);

    // Tornillos en las esquinas, como la placa del diseño
    for (auto c : { r.getTopLeft(), r.getTopRight(), r.getBottomLeft(), r.getBottomRight() })
    {
        auto p = c + juce::Point<float>(c.x < r.getCentreX() ? 18.0f : -18.0f, c.y < r.getCentreY() ? 18.0f : -18.0f);
        g.setColour(juce::Colour(0xff8f8a82));
        g.fillEllipse(p.x - 7, p.y - 7, 14, 14);
        g.setColour(juce::Colour(0xff3b3833));
        g.drawLine(p.x - 4, p.y - 4, p.x + 4, p.y + 4, 1.5f);
    }

    g.setColour(CandColours::cream);
    g.setFont(displayFont(*this, 64.0f));
    g.drawText("S E C U E N C I A D O R", getLocalBounds().removeFromTop(78).translated(0, 14), juce::Justification::centred);
    g.setColour(CandColours::muted);
    g.setFont(displayFont(*this, 20.0f));
    g.drawText(utf8("CLIC: PONER / SACAR · CLIC DERECHO: GOLPE Y VELOCITY · FRANJA DE ABAJO O RUEDITA: VELOCITY · REPIQUE EN FUSAS"),
               getLocalBounds().removeFromTop(118).removeFromBottom(30), juce::Justification::centred);

    auto& s = proc.sequencer();
    for (int sr = 0; sr < 3; ++sr)
    {
        const int drum = screenRowToDrum[sr];
        const int steps = candombe::stepsInRow(drum);
        const int perBeat = candombe::stepsPerBeat(drum);

        // Números arriba de cada paso (en el repique, uno por medio para que entren)
        g.setFont(displayFont(*this, 17.0f));
        for (int st = 0; st < steps; ++st)
        {
            if (drum == 2 && st % 2 == 1) continue;
            auto c = cellBounds(sr, st);
            g.setColour(st % perBeat == 0 ? CandColours::text : CandColours::muted);
            g.drawText(juce::String(st + 1), juce::Rectangle<float>(c.getX() - 6, c.getY() - 22, c.getWidth() + 12, 18), juce::Justification::centred);
        }

        // Riel rojo debajo de la fila
        auto band = rowArea[(size_t) sr].toFloat();
        g.setColour(CandColours::brick.withAlpha(0.7f));
        g.fillRect(band.getX() + 4.0f, band.getBottom() - 8.0f, band.getWidth() - 8.0f, 3.0f);

        for (int st = 0; st < steps; ++st)
        {
            auto c = cellBounds(sr, st);
            const uint16_t v = s.get(drum, st);
            const bool on = candombe::cellOn(v);
            const float vel = (float) candombe::cellVelocity(v) / 127.0f;
            const bool isCursor = cursor[(size_t) sr] == st;

            juce::DropShadow(juce::Colours::black.withAlpha(0.6f), 6, { 0, 3 }).drawForRectangle(g, c.toNearestInt());
            if (!on)
            {
                g.setColour(juce::Colour(0xff2b2420));
                g.fillRoundedRectangle(c, 5.0f);
                g.setColour(CandColours::brickDark.brighter(0.4f));
                g.drawRoundedRectangle(c.reduced(1.0f), 5.0f, 2.0f);
                g.setColour(juce::Colour(0xff1a1614));
                g.fillRoundedRectangle(c.reduced(c.getWidth() * 0.14f, c.getHeight() * 0.08f), 4.0f);
            }
            else
            {
                // Más velocity, más encendido
                const juce::Colour base = CandColours::brick.darker(0.9f).interpolatedWith(CandColours::brickHot, 0.25f + 0.75f * vel);
                g.setColour(base);
                g.fillRoundedRectangle(c, 5.0f);
                g.setColour(base.brighter(0.3f));
                g.drawRoundedRectangle(c.reduced(1.0f), 5.0f, 1.5f);
                const int art = candombe::cellArticulation(v);
                if (art >= 0)
                {
                    g.setColour(CandColours::cream.withAlpha(0.95f));
                    g.setFont(displayFont(*this, juce::jmin(18.0f, c.getWidth() * 0.62f)));
                    g.drawText(candombe::articulation(drum, art).shortLabel, c.withTrimmedTop(c.getHeight() - 24.0f),
                               juce::Justification::centred);
                }
            }
            if (isCursor)
            {
                g.setColour(CandColours::cream.withAlpha(on ? 0.45f : 0.18f));
                g.fillRoundedRectangle(cellBounds(sr, st), 5.0f);
            }

            // Franja de velocity: una barrita por paso encendido
            auto vb = velocityBounds(sr, st);
            g.setColour(juce::Colour(0xff0d0b09));
            g.fillRect(vb);
            if (on)
            {
                g.setColour(CandColours::brickHot.withAlpha(0.9f));
                g.fillRect(vb.withTop(vb.getBottom() - vb.getHeight() * vel));
                if (sr == shownVelRow && st == shownVelStep)
                {
                    // El número exacto (1..127) del paso que se está ajustando
                    auto tag = c.withHeight(26.0f).withSizeKeepingCentre(46.0f, 26.0f).withY(c.getY() - 28.0f);
                    g.setColour(juce::Colour(0xf0110e0c));
                    g.fillRoundedRectangle(tag, 4.0f);
                    g.setColour(CandColours::cream);
                    g.setFont(displayFont(*this, 20.0f));
                    g.drawText(juce::String(candombe::cellVelocity(v)), tag, juce::Justification::centred);
                }
            }
        }
    }
}

void SequencerPage::refresh()
{
    std::array<int, 3> now { -1, -1, -1 };
    if (proc.running.load())
        for (int sr = 0; sr < 3; ++sr)
            now[(size_t) sr] = candombe::Sequencer::stepAt(screenRowToDrum[sr], proc.uiPpq.load());
    if (now != cursor)
    {
        cursor = now;
        repaint();
    }
}

void SequencerPage::setVelocityFromY(int screenRow, int step, float y)
{
    const int drum = screenRowToDrum[screenRow];
    const uint16_t v = proc.sequencer().get(drum, step);
    if (!candombe::cellOn(v))
        return;
    auto vb = velocityBounds(screenRow, step);
    const float t = juce::jlimit(0.0f, 1.0f, (vb.getBottom() - y) / vb.getHeight());
    proc.sequencer().set(drum, step, candombe::makeCell(juce::jmax(1, (int) std::lround(t * 127.0f)), candombe::cellArticulation(v)));
    shownVelRow = screenRow;
    shownVelStep = step;
    repaint();
}

void SequencerPage::mouseDown(const juce::MouseEvent& e)
{
    paintRow = velocityRow = -1;
    const auto h = hitTest(e.getPosition());
    if (h.row < 0)
        return;
    const int drum = screenRowToDrum[h.row];
    auto& s = proc.sequencer();
    const uint16_t v = s.get(drum, h.step);

    if (e.mods.isPopupMenu())
    {
        showCellMenu(h.row, h.step);
        return;
    }
    if (h.velocity)
    {
        velocityRow = h.row;
        setVelocityFromY(h.row, h.step, (float) e.y);
        return;
    }
    // Clic: pone o saca (sin sonar: suena cuando pasa la secuencia, como en el FL).
    if (candombe::cellOn(v))
    {
        s.set(drum, h.step, 0);
    }
    else
    {
        s.set(drum, h.step, candombe::makeCell(candombe::velocityDefault, -1));
    }
    repaint();
}

void SequencerPage::mouseDrag(const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;
    if (velocityRow >= 0)
    {
        // Arrastrando en la franja: dibuja la velocity de los pasos por donde pasa.
        for (int st = 0; st < candombe::stepsInRow(screenRowToDrum[velocityRow]); ++st)
        {
            auto vb = velocityBounds(velocityRow, st);
            if ((float) e.x >= vb.getX() - 2.0f && (float) e.x <= vb.getRight() + 2.0f)
                setVelocityFromY(velocityRow, st, (float) e.y);
        }
        return;
    }
    // Arrastrar sobre los pasos no hace nada: cada paso se pone o se saca con su propio clic.
}

void SequencerPage::mouseUp(const juce::MouseEvent& e)
{
    paintRow = velocityRow = -1;
    shownVelRow = shownVelStep = -1;
    repaint();
    if (!e.mods.isPopupMenu())
        proc.stateEdited();
}

void SequencerPage::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    // Ruedita sobre un paso encendido: sube o baja su velocity de a 1 (con SHIFT, de a 10).
    const auto h = hitTest(e.getPosition());
    if (h.row < 0)
        return;
    const int drum = screenRowToDrum[h.row];
    const uint16_t v = proc.sequencer().get(drum, h.step);
    if (!candombe::cellOn(v))
        return;
    const int amount = e.mods.isShiftDown() ? 10 : 1;
    const float dy = w.deltaY != 0.0f ? w.deltaY : w.deltaX;      // con SHIFT, Windows manda el giro como horizontal
    const int delta = dy > 0 ? amount : (dy < 0 ? -amount : 0);
    shownVelRow = h.row;
    shownVelStep = h.step;
    proc.sequencer().set(drum, h.step, candombe::makeCell(juce::jlimit(1, 127, candombe::cellVelocity(v) + delta), candombe::cellArticulation(v)));
    proc.stateEdited();
    repaint();
}

void SequencerPage::showCellMenu(int screenRow, int step)
{
    const int drum = screenRowToDrum[screenRow];
    const uint16_t v = proc.sequencer().get(drum, step);
    const bool on = candombe::cellOn(v);
    const int art = candombe::cellArticulation(v);
    const int vel = on ? candombe::cellVelocity(v) : candombe::velocityDefault;
    auto pack = proc.getPack();

    juce::PopupMenu m;
    m.addSectionHeader(juce::String(rowName(drum)) + utf8(" · PASO ") + juce::String(step + 1)
                       + (on ? " · VELOCITY " + juce::String(vel) : juce::String()));
    // Golpes del tambor (los que la Lite no trae aparecen apagados)
    m.addItem(10, drum == 0 ? utf8("AUTOMÁTICO (SEGÚN LA SEMICORCHEA)") : utf8("EL DEL MENÚ SOUND"), true, on && art < 0);
    for (int i = 0; i < candombe::numArticulations(drum); ++i)
    {
        const bool has = pack != nullptr && pack->hasArticulation(drum, i);
        m.addItem(20 + i, juce::String(candombe::articulation(drum, i).label) + (has ? "" : "  (FULL)"), has, on && art == i);
    }
    m.addSeparator();
    juce::PopupMenu velMenu;
    for (int pv : { 127, 110, 100, 90, 75, 60, 45, 30 })
        velMenu.addItem(100 + pv, juce::String(pv) + (pv == 127 ? "  (FUERTE)" : (pv == 45 ? "  (SUAVE)" : "")), true, on && vel == pv);
    m.addSubMenu("VELOCITY", velMenu);
    m.addItem(4, "SACAR EL GOLPE", on);
    m.addSeparator();
    // Lo de toda la fila va aparte, en un submenú, para no borrarla de un clic errado.
    juce::PopupMenu rowMenu;
    rowMenu.addItem(90, "LLENAR LA FILA");
    rowMenu.addItem(91, utf8("VACIAR LA FILA…"));
    m.addSubMenu("FILA ENTERA", rowMenu);

    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(),
                    [this, drum, step, vel, art](int id)
                    {
                        auto& s = proc.sequencer();
                        if (id == 4) s.set(drum, step, 0);
                        else if (id == 10) s.set(drum, step, candombe::makeCell(vel, -1));
                        else if (id >= 20 && id < 90) s.set(drum, step, candombe::makeCell(vel, id - 20));
                        else if (id >= 100) s.set(drum, step, candombe::makeCell(id - 100, art));
                        else if (id == 90)
                            for (int st = 0; st < candombe::stepsInRow(drum); ++st)
                                s.set(drum, st, candombe::makeCell(candombe::velocityDefault, -1));
                        else if (id == 91)
                        {
                            confirm(utf8("¿Vaciar toda la fila del ") + juce::String(rowName(drum)).toLowerCase() + "?", [this, drum]
                            {
                                for (int st = 0; st < candombe::stepsInRow(drum); ++st)
                                    proc.sequencer().set(drum, st, 0);
                            });
                            return;
                        }
                        proc.stateEdited();
                        repaint();
                    });
}

void SequencerPage::filesDropped(const juce::StringArray& files, int x, int y)
{
    if (files.isEmpty())
        return;
    for (int s = 0; s < 3; ++s)
        if (rowArea[(size_t) s].contains(x, y))
        {
            proc.loadDrumSample(screenRowToDrum[s], juce::File(files[0]));
            return;
        }
}
