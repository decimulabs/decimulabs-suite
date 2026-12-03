# DecimuLabs Plumb — Spec (nombre de trabajo)

Medidor para mezcla y máster: loudness según EBU R128 / ITU-R BS.1770 (momentáneo, corto plazo, integrado y
rango de loudness), pico real, espectro, vectorscopio y correlación estéreo, con las metas de las plataformas
(Spotify, YouTube, Apple Music, etc.) y un veredicto en criollo. No toca el audio.

"Plumb" es la plomada: la herramienta con la que se mide si algo está derecho. El nombre es de trabajo (se
cambia en `CMakeLists.txt`, `PRODUCT_NAME`, y en los textos de la UI). Búsqueda web de choques el 30/11/2026:
ningún plugin con ese nombre.

Inspirado en medidores como *Youlean Loudness Meter*, *iZotope Insight* y *TBProAudio mvMeter2*.
Implementación propia, con nombre, interfaz y código propios.

## Uso

1. Ponelo **último** en el master (después del limitador).
2. Elegí la plataforma en **TARGET**.
3. Apretá **RESET** y reproducí la canción entera desde el principio. Con **PLAY ONLY** prendido, el integrado
   solo suma con el transporte andando (parar o moverte no arruina la lectura).
4. Mirá el panel de la izquierda: el **INTEGRATED** grande, la diferencia con la meta y el veredicto
   ("Spotify la va a bajar 3 dB", "pico real pasa el techo", etc.).

## Pantalla

- **Izquierda**: integrado (grande), diferencia con la meta, corto plazo, momentáneo, LRA, pico real máximo,
  máximos de corto y momentáneo, veredicto.
- **Centro arriba**: historia de 60 s (corto plazo en color, momentáneo en gris, la meta punteada).
- **Centro abajo**: espectro de L+R (FFT de 8192, Hann), eje logarítmico, inclinado +3 dB/oct, con línea de picos.
- **Derecha**: vectorscopio (escala automática), correlación (-1 a +1) y barra de pico real con el techo de la plataforma.

## Cómo mide (`Source/PlumbDsp.h`)

- Filtro K de BS.1770 (estante + pasa-altos) con las fórmulas de libebur128 para cualquier frecuencia de muestreo.
- Bloques de 100 ms; momentáneo = 4 bloques (400 ms), corto = 30 bloques (3 s).
- Integrado: bloques de 400 ms con 75 % de solapamiento, compuerta absoluta -70 LUFS y relativa -10 LU. Los
  bloques van a un histograma de 0.02 LU con la suma real de energías (no guarda todo, no reserva memoria).
- LRA (EBU Tech 3342): valores cortos con compuerta -70 LUFS y relativa -20 LU; percentil 95 menos percentil 10.
- Pico real: interpolación polifásica de 16 coeficientes por fase (seno ventaneado con Kaiser), 4x hasta 96 kHz,
  2x hasta 192 kHz.
- Correlación: promedio exponencial de ~300 ms de L·R / √(L²·R²).
- Mono: un solo canal (BS.1770), así que mide 3 dB menos que el mismo audio en los dos canales.

## Metas (valores publicados por cada plataforma; pueden cambiar)

| Plataforma | LUFS | Techo |
|---|---|---|
| Spotify | -14 | -1 dBTP |
| YouTube | -14 | -1 dBTP |
| Apple Music | -16 | -1 dBTP |
| Amazon Music | -14 | -2 dBTP |
| Tidal | -14 | -1 dBTP |
| Deezer | -15 | -1 dBTP |
| Podcast | -16 | -1 dBTP |
| TV EBU R128 | -23 | -1 dBTP |
| TV ATSC A/85 | -24 | -2 dBTP |

## Medido (tests, TODO OK)

`PlumbDspTest` (motor, sin JUCE) con las señales de EBU Tech 3341 y 3342 generadas en el test, a 44.1, 48 y 96 kHz:
1 kHz a -23 dBFS mide -23.0 (M, S, I); -33 mide -33.0; los casos con compuertas (#3, #4, #5) dan -23.0 ±0.03;
LRA 10, 5, 20 y 15 LU exactos en los casos 1 a 4 de Tech 3342; pico real ve el pico entre muestras (error 0.06 dB a
4x; 0.6 dB a 96 kHz en el peor caso, una señal de 24 kHz); seno de 11 kHz en 10 fases con error < 0.11 dB;
correlación +1 / -1 / 0; bloques de 1 a 4096 muestras dan lo mismo; ~340x tiempo real.

`PlumbEngineTest` (procesador con JUCE): el audio pasa bit a bit, lecturas de -23 LUFS, historia de un punto cada
100 ms, el audio llega a la UI, RESET, mono, bloques raros, estado y la UI en tres tamaños.

## Límites

- Sin probar en un DAW ni por oído por mí.
- No guarda la historia completa de la canción ni exporta informes.
- Sin modo de canales 5.1 (solo mono y estéreo).

## v0.2 — pulida (1/12/2026)

- **Ventana escalable** de 75 a 150 % con botón de tamaño (`shared/Source/DecimuScaledContent.h`): letras, perillas y medidores escalan juntos.
- Medidores con marca de pico y LED de clip; versión al lado del nombre en el encabezado.
