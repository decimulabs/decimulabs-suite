#pragma once

#include "DecimuLookAndFeel.h"
#include "DecimuPillButton.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

/**
    Escalado de la ventana en pasos (75 / 100 / 125 / 150 %) para los editores de la suite que se
    diagramaron a un tamaño fijo (Acoustic y Guitars 1.0). Todo lo del editor pasa a vivir adentro de
    este componente, que se dibuja siempre al tamaño de diseño y se agranda o achica con una
    transformación: así letras, perillas y medidores escalan juntos (antes, al estirar la ventana,
    algunas cosas no acompañaban).

    Uso en el editor:
        DecimuScaledContent content { 1400, 580 };            // miembro
        // al final del constructor, después de crear y agregar todo:
        content.adoptChildrenOf(*this, [this](juce::Graphics& g) { paintContent(g); });
        content.setupResizing(*this);
        // resized():
        content.fit(*this);
        layoutContent();   // diagrama con content.base() en vez de getLocalBounds()
*/
class DecimuScaledContent : public juce::Component
{
public:
    DecimuScaledContent(int width, int height) : baseW(width), baseH(height)
    {
        sizeButton.setClickingTogglesState(false);
        sizeButton.onClick = [this]
        {
            static const float steps[] = { 0.75f, 1.0f, 1.25f, 1.5f };
            int next = 0;
            for (int i = 0; i < 4; ++i)
                if (std::abs(steps[i] - scale) < 0.06f) next = (i + 1) % 4;
            if (auto* parent = getParentComponent())
                parent->setSize(juce::roundToInt((float) baseW * steps[next]), juce::roundToInt((float) baseH * steps[next]));
        };
    }

    juce::Rectangle<int> base() const { return { baseW, baseH }; }
    DecimuPillButton& getSizeButton() { return sizeButton; }
    float getScale() const { return scale; }

    /** Pasa todos los hijos del editor a este componente (menos la ventana de tooltips). */
    void adoptChildrenOf(juce::Component& editor, std::function<void(juce::Graphics&)> paintFn)
    {
        painter = std::move(paintFn);
        juce::Array<juce::Component*> kids;
        for (int i = 0; i < editor.getNumChildComponents(); ++i)
            if (auto* c = editor.getChildComponent(i); c != this && dynamic_cast<juce::TooltipWindow*>(c) == nullptr)
                kids.add(c);
        for (auto* c : kids)
            addAndMakeVisible(c);
        addAndMakeVisible(sizeButton);
        editor.addAndMakeVisible(this);
    }

    /** Ventana redimensionable con la proporción fija, de 75 a 150 %. */
    template <typename Editor>
    void setupResizing(Editor& editor)
    {
        editor.setResizable(true, true);
        editor.setResizeLimits(baseW * 3 / 4, baseH * 3 / 4, baseW * 3 / 2, baseH * 3 / 2);
        if (auto* c = editor.getConstrainer())
            c->setFixedAspectRatio((double) baseW / (double) baseH);
    }

    void fit(juce::Component& editor)
    {
        scale = (float) editor.getWidth() / (float) baseW;
        setTransform({});
        setBounds(0, 0, baseW, baseH);
        setTransform(juce::AffineTransform::scale(scale));
        sizeButton.setButtonText(juce::String(juce::roundToInt(scale * 100.0f)) + "%");
    }

    void paint(juce::Graphics& g) override
    {
        if (painter)
            painter(g);
    }

private:
    int baseW, baseH;
    float scale = 1.0f;
    std::function<void(juce::Graphics&)> painter;
    DecimuPillButton sizeButton { "100%" };
};
