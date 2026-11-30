#pragma once

#include <DecimuLookAndFeel.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>

/** Historia de loudness: corto plazo (línea de color), momentáneo (gris) y la meta (línea punteada). */
class LoudnessHistoryView : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr int historySize = 600;   // 60 s a 10 puntos por segundo

    void push(float momentary, float shortTerm);
    void setTarget(float lufs) { target = lufs; }
    void paint(juce::Graphics&) override;

private:
    std::vector<float> mom = std::vector<float>(historySize, -200.0f), st = std::vector<float>(historySize, -200.0f);
    int head = 0, filled = 0;
    float target = -14.0f;
};

/** Espectro (FFT de 8192 con ventana de Hann sobre L+R), eje logarítmico 20 Hz-20 kHz, inclinación +3 dB/oct. */
class SpectrumView : public juce::Component, public juce::SettableTooltipClient
{
public:
    SpectrumView();
    void setSampleRate(double sr) { sampleRate = sr; }
    void pushSamples(const float* l, const float* r, int n);
    /** Calcula un cuadro nuevo (desde el timer de la UI). */
    void update();
    void paint(juce::Graphics&) override;

private:
    static constexpr int order = 13, size = 1 << order;
    juce::dsp::FFT fft { order };
    std::vector<float> ring = std::vector<float>(size, 0.0f), window = std::vector<float>(size, 0.0f), work = std::vector<float>(size * 2, 0.0f);
    std::vector<float> smoothed = std::vector<float>(size / 2, -120.0f), peak = std::vector<float>(size / 2, -120.0f);
    int writePos = 0;
    double sampleRate = 48000.0;
};

/** Vectorscopio (L/R a 45°: lo mono queda vertical, lo de los costados se abre) y barra de correlación. */
class ScopeView : public juce::Component, public juce::SettableTooltipClient
{
public:
    void pushSamples(const float* l, const float* r, int n);
    void setCorrelation(float c) { correlation = c; }
    void paint(juce::Graphics&) override;

private:
    static constexpr int points = 2048;
    std::vector<float> xs = std::vector<float>(points, 0.0f), ys = std::vector<float>(points, 0.0f);
    int head = 0;
    float scale = 1.0f;
    float correlation = 1.0f, shownCorrelation = 1.0f;
};

/** Barras de pico real L+R (máximo de los dos) con marca del techo de la plataforma. */
class TruePeakBar : public juce::Component, public juce::SettableTooltipClient
{
public:
    void setLevel(float db);
    void setCeiling(float db) { ceiling = db; }
    void paint(juce::Graphics&) override;

private:
    float level = -120.0f, hold = -120.0f;
    int holdFrames = 0;
    float ceiling = -1.0f;
};
