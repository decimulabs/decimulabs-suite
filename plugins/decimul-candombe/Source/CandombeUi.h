#pragma once

#include "CandombeLook.h"
#include "PluginProcessor.h"
#include <functional>
#include <memory>

/** Perilla con rótulo arriba y valor abajo (con su LED), como en el diseño. */
class LabeledKnob : public juce::Component
{
public:
    LabeledKnob(juce::AudioProcessorValueTreeState& state, const juce::String& paramID, const juce::String& caption,
                std::function<juce::String(float)> formatter);

    void paint(juce::Graphics&) override;
    void resized() override;

    juce::Slider slider;

private:
    juce::String caption;
    std::function<juce::String(float)> format;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

/** Botón con LED (POWER, PLAY, LOOP ON, SEQ ON, M, S). */
class LedButton : public juce::Button
{
public:
    enum Style { boxed, play, power };
    LedButton(const juce::String& text, juce::Colour ledColour, Style style = boxed);
    void paintButton(juce::Graphics&, bool over, bool down) override;

private:
    juce::Colour led;
    Style style;
};

/** Uno de los tres tambores: número, nombre, sonido, foto (clic = tocarlo, soltar un audio =
    reemplazar su sonido) y las cuatro perillas del canal. */
class DrumPanel : public juce::Component,
                  public juce::SettableTooltipClient,
                  public juce::FileDragAndDropTarget
{
public:
    DrumPanel(DecimulCandombeProcessor&, int row, int number, const juce::String& name, juce::Image photo);

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;

    bool isInterestedInFileDrag(const juce::StringArray&) override { return true; }
    void fileDragEnter(const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit(const juce::StringArray&) override { dragOver = false; repaint(); }
    void filesDropped(const juce::StringArray& files, int, int) override;

    /** Lo llama el editor en su timer: rearma el menú si cambió el pack, y el brillo al sonar. */
    void refresh();

private:
    void rebuildSoundMenu();
    juce::Rectangle<int> photoArea() const;

    DecimulCandombeProcessor& proc;
    int row, number;
    juce::String name;
    juce::Image photo;
    juce::ComboBox sound;
    LabeledKnob level, pan, tune, decay;
    LedButton mute { "M", CandColours::ledRed }, solo { "S", CandColours::ledGreen };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAttach, soloAttach;
    std::unique_ptr<juce::FileChooser> chooser;
    const void* shownPack = nullptr;
    juce::String shownSample;
    float glow = 0.0f;
    bool dragOver = false;
};

/** Forma de onda del loop que está sonando, con la regla de compases y el cursor. */
class WaveformView : public juce::Component
{
public:
    explicit WaveformView(DecimulCandombeProcessor& p) : proc(p) {}
    void paint(juce::Graphics&) override;
    void refresh();

private:
    DecimulCandombeProcessor& proc;
    DecimulCandombeProcessor::LoopOverview data;
    float phase = 0.0f;
    bool active = false;
};

/** Sección de loops: elegir un loop del pack o arrastrar uno propio, LOOP ON, nivel y vista. */
/** "ARRASTRAR AL DAW": arrastrado, suelta el WAV en el DAW; con un clic, lo guarda donde elijas.
    sequenceOnly = sólo la secuencia (botón del secuenciador). */
class RenderDragButton : public juce::TextButton
{
public:
    RenderDragButton(DecimulCandombeProcessor& p, bool seqOnly) : juce::TextButton("ARRASTRAR AL DAW"), proc(p), sequenceOnly(seqOnly) {}
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
private:
    DecimulCandombeProcessor& proc;
    bool sequenceOnly;
    bool dragged = false;
    std::unique_ptr<juce::FileChooser> chooser;
};

class LoopSection : public juce::Component,
                    public juce::FileDragAndDropTarget
{
public:
    explicit LoopSection(DecimulCandombeProcessor&);

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;

    bool isInterestedInFileDrag(const juce::StringArray&) override { return true; }
    void fileDragEnter(const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit(const juce::StringArray&) override { dragOver = false; repaint(); }
    void filesDropped(const juce::StringArray& files, int, int) override;

    void refresh();

private:
    void rebuildLoopMenu();
    juce::String statusText() const;

    DecimulCandombeProcessor& proc;
    juce::ComboBox loopBox;
    LedButton loopOn { "LOOP ON", CandColours::ledRed };
    LabeledKnob level;
    juce::TextButton barsDown { "-" }, barsUp { "+" };
    RenderDragButton dragOut { proc, false };
    WaveformView wave;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> loopOnAttach;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> dropZone, statusLine;
    const void* shownPack = nullptr;
    bool shownOwn = false;
    int shownLoop = -1;
    bool dragOver = false;
};

/** Secuenciador por pasos: una fila por tambor, chico y piano en semicorcheas, repique en fusas. */
class SequencerPage : public juce::Component,
                      public juce::FileDragAndDropTarget
{
public:
    explicit SequencerPage(DecimulCandombeProcessor&);

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseExit(const juce::MouseEvent&) override { shownVelRow = shownVelStep = -1; repaint(); }

    bool isInterestedInFileDrag(const juce::StringArray&) override { return true; }
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    void refresh();

private:
    struct Hit { int row = -1, step = -1; bool velocity = false; };
    Hit hitTest(juce::Point<int>) const;
    juce::Rectangle<float> cellBounds(int row, int step) const;
    juce::Rectangle<float> velocityBounds(int row, int step) const;
    void setVelocityFromY(int screenRow, int step, float y);
    void showCellMenu(int row, int step);
    void loadExample();
    void savePattern();
    void confirm(const juce::String& question, std::function<void()> action);
    void openPattern();

    DecimulCandombeProcessor& proc;
    std::array<juce::Rectangle<int>, 3> rowArea, labelArea;
    std::array<juce::TextButton, 3> rowLabels;
    LedButton seqOn { "SEQ ON", CandColours::ledRed };
    LabeledKnob humanize;
    juce::TextButton clearAll { "BORRAR TODO" }, example { "EJEMPLO" }, savePat { "GUARDAR" }, openPat { "ABRIR" };
    RenderDragButton dragOut { proc, true };
    std::unique_ptr<juce::FileChooser> chooser;
    int shownVelRow = -1, shownVelStep = -1;      // paso cuya velocity se muestra en número
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> seqOnAttach;
    std::array<int, 3> cursor { -1, -1, -1 };
    int paintRow = -1;             // arrastrando para agregar pasos en esta fila (nunca borra)
    int velocityRow = -1;          // arrastrando en la franja de velocity de esta fila
};
