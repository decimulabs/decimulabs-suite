# decimulabs suite

Suite de plugins de audio (VST3) de [decimulabs](https://www.decimulabs.com), pensada como
**freeware / donationware**: una alternativa gratuita y de código abierto a colecciones tipo
Waves CLA. No son copias — cada plugin toma la *idea* de un tipo de procesador clásico
("channel strip todo-en-uno para X") y la reinterpreta con su propia cadena de señal,
su propio nombre de controles, y funciones que las originales no tienen (ver "valor
agregado" en cada spec).

## Por qué freeware/donationware cambia las decisiones técnicas

- **Framework: [JUCE](https://juce.com/)**, bajo su licencia **GPLv3 gratuita** (no la
  paga "Indie/Pro"). Esa licencia es gratis solo si el proyecto también se libera como
  open source — lo cual encaja perfecto con el modelo donationware. Ver
  [docs/licensing-notes.md](docs/licensing-notes.md).
- Todo el DSP de terceros que usemos tiene que ser compatible con GPLv3 (Airwindows es
  MIT, fluidsynth y Dragonfly Reverb son LGPL — todos compatibles).
- Botón de "donar" (Ko-fi/Patreon/Buy Me a Coffee) en el about-box de cada plugin, nada de
  paywall ni trial.

## `shared/`: la base visual de toda la suite

Todos los plugins de la línea "channel strip" (Acoustic, y a futuro Guitars/Bass/Drums/
Vocals, siguiendo la idea de colección tipo CLA Artist Series) comparten la misma
identidad de hardware — chasis de metal cepillado, compartimentos con bisel, knobs con
relieve real, tornillos Phillips, manijas de rack, selectores tipo LED-stack, meters
segmentados, VU en arco — para que la suite se sienta como una familia de productos, no
como plugins sueltos con estilos distintos.

Esa estética vive **una sola vez**, en [`shared/`](shared), no copiada en cada plugin:

- `shared/Source/DecimuLookAndFeel.h/.cpp` — paleta, tipografías (Chakra Petch + VT323,
  las mismas del sitio), y el dibujo de knobs/faders/combos/botones.
- `shared/Source/DecimuChrome.h/.cpp` — funciones de dibujo del "chasis" (fondo,
  tornillos, manijas de rack, compartimentos con bisel, LED de knob). Son funciones
  libres, no Componentes — cada plugin arma su propio layout de módulos y llama a estas
  funciones desde su `PluginEditor::paint()`.
- `shared/Source/DecimuLedStackSelector.h/.cpp`, `DecimuLadderMeter.h/.cpp`,
  `DecimuVuArc.h/.cpp` — Componentes reutilizables (selector de 2-4 opciones, meter
  segmentado, VU en arco).
- `shared/Source/DecimuTooltips.h` — textos de ayuda al pasar el puntero, **en inglés por
  defecto** y con un botón EN/ES abajo de la ventana (la elección queda guardada por
  usuario en `%APPDATA%decimulabssuite-settings.txt` y vale para toda la suite). Cada
  editor tiene un `DecimuTooltips tips { *this }`, registra sus controles con
  `tips.add(control, "English", "Español")` y llama a `tips.layout()` en `resized()`. Trae la
  ventana de tooltips (`juce::TooltipWindow`): sin ella los `setTooltip()` no se ven nunca.
- `shared/Assets/` — logo (`wordmark.png`, `dog.png`), tipografías OFL, foto del estudio.
  Ver [shared/Assets/README.md](shared/Assets/README.md) para origen y licencias.

Un plugin nuevo linkea `shared/` desde su `CMakeLists.txt` (`add_subdirectory` +
`target_link_libraries(... decimu_shared_ui)`, ver el de
[plugins/decimul-acoustic](plugins/decimul-acoustic/CMakeLists.txt)) y solo tiene que
escribir su propio DSP (`PluginProcessor`) y componer su propio layout de módulos
(`PluginEditor`) — la identidad visual sale gratis.

## Plugins planeados

| Plugin | Estado | Carpeta |
|---|---|---|
| **DecimuLabs Acoustic** — multiefecto para voz/instrumentos acústicos | 🟢 DSP propio (v0.5: reverb FDN, compresor ligado, echo filtrado) + UI completa | [plugins/decimul-acoustic](plugins/decimul-acoustic) |
| **DecimuLabs Guitars** — multiefecto para guitarra eléctrica (Gate/Drive/Tone/Cab/Modulation/Space/Echo) | 🟢 DSP propio en reverb/echo/modulación/EQ (v0.5; Drive y Cab simples) + UI completa, tema ámbar | [plugins/decimul-guitars](plugins/decimul-guitars) |
| **DecimuLabs Versus (AB)** — comparador A/B de mezclas y masterings contra referencias, con volumen igualado por LUFS | 🟢 MVP funcionando + test de motor, tema violeta | [plugins/decimul-versus](plugins/decimul-versus) |
| **DecimuLabs Gap** — bombeo de volumen sincronizado (sidechain "de mentira") con curva dibujable, trigger MIDI/audio y banda baja | 🟢 MVP funcionando + test de motor, tema lima | [plugins/decimul-gap](plugins/decimul-gap) |
| **DecimuLabs Trigger** (nombre de trabajo) — trigger de batería: detecta golpes y su intensidad, sale MIDI con velocity y reproductor propio con capas y round-robin | 🟢 v0.5 funcionando (calibrar, polaridad/desfase/ganancia/afinación por muestra, MIDI de entrada y exportación a .mid, además de la huella contra bleed y la captura de muestras) + test de motor, tema coral | [plugins/decimul-trigger](plugins/decimul-trigger) |
| **DecimuLabs Flank** (nombre de trabajo) — ensanchador de voces: dos copias desafinadas (fijas o móviles) con retardo, corridas hacia los costados, ambiente corto y chequeo en mono | 🟢 v0.1 funcionando + test de motor, tema menta | [plugins/decimul-flank](plugins/decimul-flank) |
| **DecimuLabs Ataque** (nombre de trabajo) — modulador de transientes: más o menos pegada (Attack) y cola (Sustain), sin latencia, canales ligados | 🟢 v0.1 funcionando + test de motor, tema índigo | [plugins/decimul-ataque](plugins/decimul-ataque) |
| **DecimuLabs FM** — sintetizador que imita al chip YM2612 de la Mega Drive (4 operadores, 8 algoritmos, LFO, SSG-EG, distorsión del DAC), 6 voces, mismo motor en C que la página web | 🟢 v0.7: motor + PSG (SN76489, 3 cuadradas + ruido, en capa o solo) + MIDI + 46 sonidos de fábrica + UI de la suite con estética 16 bits propia (grilla, 512 colores, letra 5x7, pantallas de tubo, ventanas tipo RPG, arranque, góndola de cartuchos con íconos 48x48), tema cobre + test | [plugins/decimul-fm](plugins/decimul-fm) |
| **Decimul SF2** — reproductor de soundfonts (sampler) | ⚪ pendiente | [plugins/sf2-player](plugins/sf2-player) |
| **Bass / Drums / Vocals** (a definir) | ⚪ ideas abiertas, reusarían `shared/` | — |

## Estructura del repo

```
decimulabs-suite/
├── docs/
│   ├── research/           → análisis de plugins de referencia y de módulos DSP libres
│   └── mockups/            → mockups HTML de UI (previos a implementar en JUCE)
├── shared/                 → LookAndFeel + chrome + componentes + assets de marca,
│                              comunes a toda la suite (ver sección de arriba)
├── plugins/
│   ├── decimul-acoustic/   → primer plugin (DSP + UI completos)
│   └── sf2-player/         → segundo plugin (pendiente)
└── third_party/            → DSP vendorizado de terceros con su licencia (Airwindows, etc.)
```

## Cómo compilar

Cada plugin es un proyecto CMake independiente que descarga JUCE vía `FetchContent` y
linkea `shared/`. Requisitos en Windows: **Visual Studio 2022** (Desktop development with
C++) + **CMake**.

```bash
cd plugins/decimul-acoustic
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release
```
