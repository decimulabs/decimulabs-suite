# DecimuLabs Kiln — Spec (nombre de trabajo)

Saturador de tres bandas: parte el sonido en GRAVES, MEDIOS y AGUDOS y satura cada banda por separado, con su tipo
(TAPE, TUBE o CLIP), su DRIVE, su nivel y su mezcla. Para calentar los graves sin embarrar, darle cuerpo a los medios
o brillo a los agudos sin que raspen; en el bus de batería, el bajo, la voz o el master.

"Kiln" es el horno de cerámica: el calor que le cambia el carácter al material. Nombre de trabajo (se cambia en
`CMakeLists.txt`, `PRODUCT_NAME`, y en los textos de la UI). Búsqueda web de choques el 30/11/2026: ningún plugin
con ese nombre.

Inspirado en saturadores multibanda como *FabFilter Saturn 2* y *iZotope Trash*. Implementación propia, con nombre,
interfaz y código propios.

## Controles

- Por banda: TAPE / TUBE / CLIP, DRIVE (0-24 dB), LEVEL (-12 a +12 dB, también sirve de EQ de tres bandas),
  MIX (saturación en paralelo), ON, SOLO.
- Cruces: se arrastran en la pantalla (graves/medios 40 Hz-1 kHz, medios/agudos 800 Hz-12 kHz).
- Generales: AUTO GAIN, MIX, OUTPUT, BYPASS.
- Pantalla: espectro de entrada (gris) y salida (línea), bandas teñidas que brillan cuando saturan y la curva de
  saturación de cada una.

## Cómo funciona (`Source/KilnDsp.h`)

```
entrada ► sobremuestreo 4x (dos etapas 2x, FIR de 63 y 33 coeficientes, fase lineal)
        ► cruces Linkwitz-Riley 24 dB/oct (los graves pasan además por un allpass del cruce alto: suman plano)
        ► por banda: x · DRIVE · 0.5 ► TAPE (tanh) | TUBE (tanh desplazada: armónicos pares) | CLIP (x / (1+x^4)^¼)
          ► ÷ 0.5 ► × makeup (AUTO GAIN: DRIVE^-0.85) ► mezcla con la banda limpia (MIX de la banda) ► × LEVEL
        ► suma ► vuelta a 1x ► MIX general con la seca retrasada lo mismo ► OUTPUT
```

- Los 6 dB de margen interno (× 0.5) hacen que con DRIVE 0 una señal normal casi no sature.
- El MIX de cada banda se hace adentro de la banda, así la mezcla no se cancela en los cruces.
- Latencia fija de 40 muestras (0.8 ms a 48 kHz), informada al DAW; el bypass también sale retrasado lo mismo.

## Medido (tests, TODO OK)

`KilnDspTest` (motor, sin JUCE): latencia de 40 muestras exacta; MIX 0 exacto; sin drive, respuesta plana de 40 Hz a
15 kHz (±0.00 dB, también en los cruces) y 19 kHz con -0.03 dB; DRIVE en agudos satura un tono de 5 kHz (3er armónico
-25.9 dB) y deja limpio uno de 100 Hz (-71 dB); TAPE da impares y TUBE suma el 2º armónico (-22.5 dB); CLIP queda
limpio hasta el techo (3er armónico -64 dB contra -43 de TAPE a drive moderado); aliasing con CLIP a 24 dB en un tono
de 7 kHz por debajo de -55 dB; AUTO GAIN mueve el nivel menos de 2 dB entre drive 0 y 24; SOLO, ON y LEVEL exactos;
44.1 y 96 kHz, bloques de 7, estéreo; ~21x tiempo real.

`KilnEngineTest` (procesador con JUCE): ver la salida del test (latencia informada, bypass alineado, transparencia,
armónicos, actividad y espectro para la UI, mono, bloques raros, estado, UI).

## Límites

- Sin probar por oído ni en un DAW por mí.
- AUTO GAIN es aproximado (depende del material).
- CLIP a drive máximo con agudos muy fuertes todavía deja algo de aliasing (-55 dB en la prueba más dura).

## v0.2 — pulida (1/12/2026)

- **Presets de fábrica con A/B** (`Source/Presets.h`, `shared/Source/DecimuPresetBar.h`).
- **Ventana escalable** de 75 a 150 % con botón de tamaño (`shared/Source/DecimuScaledContent.h`): letras, perillas y medidores escalan juntos.
- Medidores con marca de pico y LED de clip; versión al lado del nombre en el encabezado.
