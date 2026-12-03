# DecimuLabs Rivet — Spec (nombre de trabajo)

Reverb de carácter con dos modos: **PLATE** (placa: una chapa grande de metal, densa, suave y brillante; la de voces
y redoblantes de los 70 y 80) y **SPRING** (resorte: los resortes de un amplificador de guitarra, metálico, con el
"boing" de cada golpe; surf, dub, guitarras y voces de época). Con un botón **SHAKE** que sacude el tanque.

"Rivet" es el remache, el que une las chapas de metal que suenan. Nombre de trabajo (se cambia en
`CMakeLists.txt`, `PRODUCT_NAME`, y en los textos de la UI). Búsqueda web de choques el 30/11/2026: ningún plugin
con ese nombre ("Anvil" se descartó: ya hay un preamp de guitarra con ese nombre).

Inspirado en reverbs de placa y resorte como *Valhalla Plate*, *UAD EMT 140* y los resortes de *Softube Spring
Reverb*. Implementación propia, con nombre, interfaz y código propios.

## Controles

DECAY (cola: placa 0.3 a 12 s de RT60, resorte 0.4 a 6 s), PREDELAY (0-250 ms), SIZE (placa) / TENSION (resorte),
TONE (oscuro a brillante), MOD (placa: movimiento lento de la cola) / DRIP (resorte: cuánto chirría), LOW CUT
(saca graves de lo que entra a la reverb), WIDTH (0 mono, 100 normal, 150 extra ancho), MIX, OUTPUT, PLATE / SPRING,
SHAKE, BYPASS. En un envío auxiliar, MIX 100 %.

## Cómo funciona (`Source/RivetDsp.h`)

- **Placa**: el tanque en figura de ocho de Jon Dattorro (JAES, 1997): pasa-bajos de entrada, cuatro difusores
  allpass, y dos ramas cruzadas con allpass modulado, retardo, amortiguación, ganancia de caída y otro allpass; la
  salida estéreo sale de siete "taps" por lado. SIZE escala todos los retardos; DECAY fija el RT60 y de ahí sale la
  ganancia del tanque.
- **Resorte**: tres resortes en paralelo, cada uno un lazo de realimentación con una cascada de 80 allpasses de
  primer orden "estirados" (H = (a + z^-K) / (1 + a z^-K), K ≈ fs / 9 kHz) que dispersan el sonido (el agudo llega
  después que el grave: el chirrido), dos pasa-bajos (el resorte no pasa agudos), un pasa-altos y el retardo del
  largo del resorte (36-47 ms × la tensión). DRIP mueve el coeficiente a. Salida: L = resorte 1 + 0.55 × resorte 3,
  R = resorte 2 - 0.55 × resorte 3.
- PREDELAY y LOW CUT antes de la reverb; WIDTH en M/S sobre lo mojado. Cambiar de modo baja la reverb 20 ms, cambia
  y vuelve a subir (sin clic). SHAKE mete 30 ms de ruido que decae en el tanque.
- Sin latencia. Cola informada al DAW: 12 s.

## Medido (tests, TODO OK)

`RivetDspTest` (motor, sin JUCE): MIX 0 exacto; RT60 medido con integración de Schroeder contra el que muestra la UI:
placa 0.73 / 1.89 / 5.33 s (muestra 0.63 / 1.90 / 5.74) y resorte 0.68 / 1.54 / 3.36 s (muestra 0.69 / 1.55 / 3.49)
en DECAY 20 / 50 / 80; cola estéreo y WIDTH 0 mono exacto; PREDELAY 100 ms exacto; al máximo de todo es estable y se
apaga; resorte con poca energía arriba de 9 kHz y chirrido (el agudo llega 5.4 ms después que el grave con DRIP 100,
al revés con DRIP 0); placa densa (4.6 % de muestras casi en cero); cambio de modo sin clic; SHAKE suena sin entrada;
44.1 y 96 kHz, bloques de 7 y mono; placa ~260x y resorte ~25x tiempo real.

`RivetEngineTest` (procesador con JUCE): MIX 0 y bypass exactos, cola en los dos modos, SHAKE, entrada mono con
salida estéreo, bloques raros, estado, UI en tres tamaños.

## Límites

- Sin probar por oído ni en un DAW por mí.
- El resorte es el más pesado (~4 % de un núcleo por instancia).
- No modela el "crash" mecánico de un resorte real más allá del SHAKE ni la saturación de los transductores.

## v0.2 — pulida (1/12/2026)

- **Presets de fábrica con A/B** (`Source/Presets.h`, `shared/Source/DecimuPresetBar.h`).
- **Ventana escalable** de 75 a 150 % con botón de tamaño (`shared/Source/DecimuScaledContent.h`): letras, perillas y medidores escalan juntos.
- Medidores con marca de pico y LED de clip; versión al lado del nombre en el encabezado.
