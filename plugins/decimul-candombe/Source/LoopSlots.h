#pragma once

/**
    Los 10 loops que muestra el plugin, como los ordenó Nicolás Marini: cada uno toma un
    loop del pack (por número) y elige qué tambores suenan. En la Full, además, están los
    17 loops del pack enteros (números 11 a 27 del parámetro).
*/
namespace candombe
{
    enum LaneMask { maskChico = 1, maskPiano = 2, maskRepique = 4, maskAll = 7 };

    struct LoopSlot
    {
        const char* label;
        int sourceIndex;    // loop del pack (01..17)
        int lanes;          // tambores que suenan (LaneMask)
    };

    constexpr int numLoopSlots = 10;
    constexpr int firstRawLoop = 11;       // parámetro 11..27 = loops 01..17 del pack, enteros
    constexpr int numRawLoops = 17;
    constexpr int ownLoopParam = 28;       // loop propio (audio del usuario)

    inline const LoopSlot& loopSlot(int slot)    // slot 1..10
    {
        static const LoopSlot slots[numLoopSlots] = {
            // Números del pack según lo que suena (ver Nicolás, 24/11): 02-04 son madera
            // (clave); 01 y 05-17 son cuerda completa. El 01 viene recortado (traía levare).
            { "CUERDA COMPLETA 1",  1, maskAll },
            { "CUERDA COMPLETA 2",  9, maskAll },
            { "SIN REPIQUE 1",     10, maskChico | maskPiano },
            { "SIN REPIQUE 2",     11, maskChico | maskPiano },
            { "SIN CHICO 1",        5, maskPiano | maskRepique },
            { "SIN CHICO 2",        6, maskPiano | maskRepique },
            { "SIN PIANO 1",        7, maskChico | maskRepique },
            { "SIN PIANO 2",        8, maskChico | maskRepique },
            { "MADERA 1",           2, maskAll },
            { "MADERA 2",           3, maskAll },
        };
        slot = slot < 1 ? 1 : (slot > numLoopSlots ? numLoopSlots : slot);
        return slots[slot - 1];
    }

    /** Del valor del parámetro "loop" al loop del pack y los tambores que suenan.
        Devuelve false para "sin loop" o el loop propio. */
    inline bool resolveLoopParam(int param, int& sourceIndex, int& lanes)
    {
        if (param >= 1 && param <= numLoopSlots)
        {
            sourceIndex = loopSlot(param).sourceIndex;
            lanes = loopSlot(param).lanes;
            return true;
        }
        if (param >= firstRawLoop && param < firstRawLoop + numRawLoops)
        {
            sourceIndex = param - firstRawLoop + 1;
            lanes = maskAll;
            return true;
        }
        return false;
    }
}
