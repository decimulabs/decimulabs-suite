# DecimuLabs Trowel — Spec (nombre de trabajo)

Rider de voz: mueve el volumen solo, como una mano en el fader, para que la voz quede pareja sin comprimirla.
Sirve para voces cantadas, locución y podcasts. Puede seguir a la música por sidechain y su movimiento se puede
grabar como automatización en el DAW.

"Trowel" es la llana del albañil: la que deja el revoque parejo. El nombre es de trabajo (se cambia en
`CMakeLists.txt`, `PRODUCT_NAME`, y en los textos de la UI). Búsqueda web de choques el 30/11/2026: ningún
plugin con ese nombre.

Inspirado en riders de volumen como *Waves Vocal Rider* y *Sonible smart:comp* (modo de nivel).
Implementación propia, con nombre, interfaz y código propios.

## Uso

1. Ponelo en la pista de voz, antes del compresor.
2. **TARGET**: el nivel en el que querés la voz. Mirá la pantalla: la línea de color tiene que quedar cerca de la punteada.
3. **RANGE**: cuánto puede corregir como máximo (3-6 dB natural, 12 dB para tomas muy desparejas).
4. **SPEED**: bajo sigue frases (suave), alto sigue palabras.
5. **FLOOR**: debajo de este nivel es silencio y el fader queda quieto (no sube respiraciones ni ruido de sala).
6. **MUSIC SC** (opcional): mandá la música al sidechain (en Reaper, a los canales 3/4 de la pista de la voz) y
   la voz va a quedar **OFFSET** dB arriba o abajo de la música.
7. **Grabar la automatización**: con **AUTO** prendido, poné la automatización de la pista en *Write* o *Latch*
   y reproducí: el parámetro **RIDE** queda grabado como curva. Después apagá **AUTO**: el fader sigue la curva
   grabada y la podés retocar a mano.

## Cómo funciona (`Source/TrowelDsp.h`)

```
voz ► filtro K (como el loudness) ► nivel rápido (15 ms): ¿hay voz? (compara con FLOOR)
                                  ► nivel lento (200 ms), solo se mueve si hay voz;
                                    en los primeros 80 ms de cada frase (después de 100 ms de pausa) sigue al rápido
meta = TARGET   (o música medida en 1.2 s + OFFSET, con MUSIC SC)
deseado = meta - nivel lento, recortado a ±RANGE
RIDE va hacia "deseado" con el tiempo de SPEED (2 s a 40 ms); baja 3 veces más rápido de lo que sube
(8 veces si está más de 6 dB arriba); en silencio queda quieto
ganancia = RIDE (rampas de 1 ms, sin clics) ► OUTPUT ► salida
```

- El nivel lento se congela en las pausas: así el final de cada frase y el arranque de la siguiente no se inflan
  (sin eso, el rider subía las colas).
- Cada frase nueva se mide con su propio nivel desde el arranque: si después de una frase baja llega una fuerte,
  el fader (que venía arriba) baja enseguida. Sin eso el arranque salía inflado unos 200 ms; ahora pasa la meta
  +4 dB unos 100 ms (sin lookahead no se puede evitar del todo).
- Sin latencia. Mono cuenta como si estuviera en los dos canales (TARGET vale igual en mono y estéreo).
- En AUTO el plugin publica RIDE como parámetro ~30 veces por segundo (con gesto de edición abierto), que es lo
  que graba el DAW. Con AUTO apagado aplica RIDE (fader manual o automatización) con un suavizado de 20 ms.

## Medido (tests, TODO OK)

`TrowelDspTest` (motor, sin JUCE): una voz baja (-30) y una alta (-14) terminan en -20.0 las dos; RANGE 4 dB nunca
pasa de 4 dB; en una pausa con ruido de -64 dBFS la ganancia queda quieta (se mueve 0.6 dB en los primeros 20 ms del corte y después nada en 6 s); cinco frases iguales con
pausas: la ganancia varía 0.6 dB; frase fuerte (-12) después de una baja (-34): el arranque pasa la meta +4 dB solo
100 ms; SPEED alto corrige 12 dB en medio segundo contra 2.7 dB de SPEED bajo; con
sidechain la voz sube con la música y queda a +2.97 dB con OFFSET +3; modo manual exacto; sin saltos de ganancia
(0.3 dB máx. por muestra a velocidad máxima); bloques de 7 y 2048 dan lo mismo; ~900x tiempo real.

`TrowelEngineTest` (procesador con JUCE): ver la salida del test (frases desparejas, AUTO publica RIDE, manual,
bypass, sidechain por el bus, mono, bloques raros, estado, UI).

## Límites

- Sin probar en un DAW ni por oído por mí. Falta confirmar en Reaper que la automatización se graba bien en Write,
  Latch y Touch.
- No distingue voz de otros sonidos: si la pista tiene mucho sangrado, FLOOR tiene que estar más alto.
- Sin lookahead: ante un grito repentino reacciona con el tiempo de SPEED (para los picos, un compresor o limitador después).

## v0.2 — pulida (1/12/2026)

- **Presets de fábrica con A/B** (`Source/Presets.h`, `shared/Source/DecimuPresetBar.h`).
- **Ventana escalable** de 75 a 150 % con botón de tamaño (`shared/Source/DecimuScaledContent.h`): letras, perillas y medidores escalan juntos.
- Medidores con marca de pico y LED de clip; versión al lado del nombre en el encabezado.
- **LOOKAHEAD** (opcional): el detector escucha 30 ms antes de que salga el audio (30 ms de latencia, informada al DAW) y, con anticipación, el fader baja más rápido cuando está muy arriba. Medido: frase fuerte después de una baja, el arranque pasa la meta +4 dB 40 ms (sin LOOKAHEAD 80 ms; en la v0.1 eran 100 ms: el arranque de frase ahora sigue al nivel rápido en 10 ms).
