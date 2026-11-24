#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>

/**
    Secuenciador por pasos de Candombe (C++ puro, sin JUCE). Un compás de 4/4, con
    resolución propia por tambor: chico y piano en semicorcheas (16 pasos), repique en
    fusas (32 pasos). La grilla está anclada a la posición del host (ppq), así que un
    patrón siempre cae igual respecto de los compases del proyecto.

    Cada paso guarda un valor de 16 bits (atómico, lo escribe la UI y lo lee el audio):
      bit 0:     encendido
      bits 1-7:  velocity (1..127)
      bits 8-11: golpe (0 = el que corresponda por defecto; n = golpe n-1 de la lista del
                 tambor, ver Articulations.h)
*/
namespace candombe
{
    constexpr int numRows = 3;             // mismo orden que las pistas: chico, piano, repique
    constexpr int maxSteps = 32;
    constexpr double beatsPerBar = 4.0;

    inline int stepsPerBeat(int row) { return row == 2 ? 8 : 4; }
    inline int stepsInRow(int row) { return stepsPerBeat(row) * (int) beatsPerBar; }

    constexpr int velocitySoft = 45, velocityNormal = 90, velocityStrong = 125, velocityDefault = 100;

    inline uint16_t makeCell(int velocity, int articulation)
    {
        velocity = velocity < 1 ? 1 : (velocity > 127 ? 127 : velocity);
        return (uint16_t) (1 | (velocity << 1) | (((articulation + 1) & 15) << 8));
    }
    inline bool cellOn(uint16_t c) { return (c & 1) != 0; }
    inline int cellVelocity(uint16_t c) { return (c >> 1) & 127; }
    inline int cellArticulation(uint16_t c) { return ((c >> 8) & 15) - 1; }    // -1 = por defecto

    class Sequencer
    {
    public:
        Sequencer() { clear(); }

        void clear()
        {
            for (auto& row : cells)
                for (auto& c : row)
                    c.store(0);
        }

        uint16_t get(int row, int step) const { return cells[(size_t) row][(size_t) step].load(); }
        void set(int row, int step, uint16_t v) { cells[(size_t) row][(size_t) step].store(v); }

        /** Texto para guardar en el proyecto: tres filas de hex (4 dígitos por paso) separadas por '|'. */
        std::string serialise() const
        {
            static const char* hex = "0123456789abcdef";
            std::string out;
            for (int r = 0; r < numRows; ++r)
            {
                if (r > 0) out += '|';
                for (int s = 0; s < stepsInRow(r); ++s)
                {
                    const uint16_t v = get(r, s);
                    for (int shift = 12; shift >= 0; shift -= 4)
                        out += hex[(v >> shift) & 15];
                }
            }
            return out;
        }

        void deserialise(const std::string& text)
        {
            clear();
            int row = 0, step = 0;
            auto nib = [](char ch) { return ch >= '0' && ch <= '9' ? ch - '0' : (ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : -1); };
            for (size_t i = 0; i < text.size() && row < numRows; )
            {
                if (text[i] == '|') { ++row; step = 0; ++i; continue; }
                if (i + 3 >= text.size()) break;
                int v = 0;
                bool ok = true;
                for (int k = 0; k < 4; ++k) { const int d = nib(text[i + (size_t) k]); ok = ok && d >= 0; v = v * 16 + d; }
                i += 4;
                if (!ok) continue;
                if (step < stepsInRow(row))
                    set(row, step, (uint16_t) v);
                ++step;
            }
        }

        /** Audio thread: llama a f(row, step, cell, sampleOffset) por cada paso encendido que
            empieza dentro de [ppqStart, ppqStart + n * ppqPerSample). Recuerda el último paso
            disparado de cada fila para no repetirlo si el host vuelve a pedir el mismo instante. */
        template <class Fn>
        void collect(double ppqStart, double ppqPerSample, int n, Fn&& f)
        {
            const double ppqEnd = ppqStart + n * ppqPerSample;
            // Un salto hacia atrás (loop del DAW, reposicionar) habilita los pasos otra vez.
            if (ppqStart < lastEnd - 1.0e-3 || ppqStart > lastEnd + 0.5)
                lastIndex.fill(-1LL << 40);
            lastEnd = ppqEnd;

            for (int row = 0; row < numRows; ++row)
            {
                const double len = 1.0 / stepsPerBeat(row);
                long long k = (long long) std::ceil(ppqStart / len - 1.0e-7);
                for (; (double) k * len < ppqEnd - 1.0e-9; ++k)
                {
                    if (k <= lastIndex[(size_t) row])
                        continue;
                    lastIndex[(size_t) row] = k;
                    const int steps = stepsInRow(row);
                    const int step = (int) (((k % steps) + steps) % steps);
                    const uint16_t c = get(row, step);
                    if (!cellOn(c))
                        continue;
                    int offset = (int) std::floor(((double) k * len - ppqStart) / ppqPerSample);
                    offset = offset < 0 ? 0 : (offset >= n ? n - 1 : offset);
                    f(row, step, c, offset);
                }
            }
        }

        /** Paso que está sonando ahora en una fila (para dibujar el cursor). */
        static int stepAt(int row, double ppq)
        {
            const int steps = stepsInRow(row);
            const long long k = (long long) std::floor(ppq * stepsPerBeat(row) + 1.0e-7);
            return (int) (((k % steps) + steps) % steps);
        }

    private:
        std::array<std::array<std::atomic<uint16_t>, maxSteps>, numRows> cells;
        std::array<long long, numRows> lastIndex { -1LL << 40, -1LL << 40, -1LL << 40 };
        double lastEnd = -1.0e9;
    };
}
