# Plan de implementación — P0 verificables (2026-11-22)

## Objetivo y contexto

Arreglar los defectos de audio del informe de auditoría (`discnativepro-auditoria.md`, sección 2)
que **se pueden verificar con el banco offline** sin poder compilar la app completa en esta
máquina (JUCE 8 no soporta MinGW; MSVC exige administrador).

Criterio de alcance: entran los cambios de bajo riesgo con evidencia medida de antes/después.
**Queda fuera** el loop sample-accurate y el detector de BPM: son reescrituras del camino de
render y del análisis que exigen escucha real en una bandeja, y aquí no hay audio ni deck.
Meterlos a ciegas sería peor que dejarlos documentados.

## Cambios

### [MODIFY] `src/audio/SamplerBank.cpp` — ratio de resample invertido
- `ratio = reader->sampleRate / deviceSampleRate` (entrada por salida, como `DeckPlayer::updateRateFactor`).
- `outLen = ceil(srcLen / ratio) + 64` para no truncar el sample.
- Motivo: JUCE `setResamplingRatio` es *samplesInPerOutputSample*. Medido antes: −2,92 st, −15,5 % de velocidad, 84,6 % del material.

### [MODIFY] `src/audio/DjMixer.h` / `DjMixer.cpp` — suavizado de ganancias
- `ChannelStrip`: `juce::SmoothedValue` para trim y fader de canal, aplicados con `applyGainRamp`.
- `DjMixer`: interpolación por muestra de las ganancias del crossfader entre el bloque anterior y el actual (`lastGain1/lastGain2`), 1 bloque de rampa.
- `masterVolume` y `phonesVolume` con `SmoothedValue` (20 ms).
- Motivo: medido, master 1,0 → 0,5 produce un salto de 0,5 en **una** muestra.

### [MODIFY] `src/audio/DeckFxChain.h` / `DeckFxChain.cpp` — flancos del Gate
- `FxSlot`: nuevos miembros `gatePhasePos` y `gateEnv`, reseteados en `prepare`/`reset`.
- El pulso duro se sustituye por una exponencial de ~1,5 ms hacia el objetivo (0,05 / 1,00).
- Motivo: medido, 8 discontinuidades de 0,475 en 2 s.

### [MODIFY] `src/audio/AudioEngine.cpp`, `DjMixer.cpp`, `MasterLimiter.cpp` — denormales
- `juce::ScopedNoDenormals` en el callback de audio y en `ChannelStrip::process` / `MasterLimiter::process`.
- Motivo: IIR del EQ sin `snapToZero` en pasajes silenciosos.

### [MODIFY] `src/audio/DeckPlayer.cpp` — no bloquear el hilo de audio
- `getNextAudioBlock`: `ScopedTryLock`; si no se obtiene, silencio y salida.
- Efecto aceptado y documentado: durante una carga hay un bloque (o dos) de silencio en vez de
  un *dropout* por inversión de prioridad.
- `setLoop`: ignorar longitudes no positivas (evita el re-seek continuo cuando `length == 0`).

## Verificación

1. Recompilar el banco (`bench/`) con los fuentes modificados y ejecutar:
   - sampler → la frecuencia medida debe pasar de 844,6 Hz a 1000 Hz (±1) y el material al 100 %;
   - master 1,0 → 0,5 → el salto de una muestra debe desaparecer (rampa);
   - gate → 0 discontinuidades y rango 0,025..0,5 (sigue modulando).
2. Compilar sin errores (`-c`) `DeckPlayer.cpp`, `AudioEngine.cpp`, `DjMixer.cpp`,
   `DeckFxChain.cpp`, `MasterLimiter.cpp` y `SamplerBank.cpp` con los mismos flags del banco.
3. Revisar que el diff no toque nada fuera de lo listado.

## Lo que NO se puede verificar aquí (y por qué)

- Compilación de la app completa y `cmake --build`: sin MSVC/administrador. La regla de
  relanzar la app de `AGENTS.md` es de macOS y no aplica en esta máquina.
- Escucha real y test de deck: no hay dispositivo de audio ni GUI.
- Loop y BPM: se quedan como propuesta en el informe; su arreglo exige escucha.
---

# P70: correcciones post-auditoría PR #5 (puntos 1-5)

> Usuario (2026-11-28): aplicar los puntos 1-5 del reporte; dejar BeatDetector y loop recursivo para revisión con pistas reales. `request_feedback: true` · `user_facing: true`.

## Cambios
1. `YouTubeService.cpp`: default VIDEO (`return false`) — ya en working tree, se incluye en el commit.
2. `YouTubeAudioDownloader.cpp`: `setExecutePermission` bajo `#if JUCE_POSIX` (Windows siempre false); no borrar binarios fuera del directorio propio; `getBinaryPath(bool onlyOwn)` para ignorar binarios externos fallidos.
3. `Main.cpp`: `setUsingNativeTitleBar(true)` solo en Windows; en macOS barra no nativa para que el kiosco/F11/ESC funcione.
4. `Main.cpp`: reservar 40 px para la title bar en el tamaño inicial de Windows.
5. `CMakeLists.txt`: builds locales entre tags reportan `PROJECT_VERSION` (1.4.4) en vez del último tag (1.4.3); releases con `-DAPP_VERSION` del tag siguen intactos.

## Verificación
- `cmake --build build` → 0 errores, 0 warnings propios; relanzamiento.
- Sin tocar main, sin push/tag.
---

# P71: decodificación 14-bit del crossfader DDJ-SB2

> Usuario (2026-11-28): "al mover el fader central que mezcla las bandejas, la UI se vuelve loco" con controladora conectada. Causa: el DDJ-SB2 envía crossfader como CC31 (MSB) + CC63 (LSB) en 14 bits; el fallback (modificado en P68) trata ambos como valores absolutos de 7 bits y dos caminos (mapping + fallback) setean el mismo fader con valores distintos. `request_feedback: true` · `user_facing: true`.

## Cambios
- `[MODIFY]` `src/midi/MidiManager.h/.cpp`: estado `crossMsb/crossLsb` y helper `applyPioneerCrossfader(cc,val)` que compone `val14 = (msb<<7)|lsb`, normaliza `/16383` y llama a `engine.setCrossfader(norm*2-1)`.
- `[MODIFY]` hardware fallback: CC31/CC63 en ch7 pasan por el helper; CC8 genérico sigue con norm simple.
- `[MODIFY]` `dispatchMappedAction` (`mixer_crossfader`): si perfil Pioneer y ch7+CC31/63 usa el mismo helper; si no, mantiene el valor simple. Un solo camino por mensaje.

## Verificación
1. `cmake --build build` → 0 errores, 0 warnings propios; relanzamiento.
2. Con DDJ-SB2: crossfader sigue el dedo sin saltos; UI estable.
---

# P72: waves centrales congelados — timer robusto

> Usuario (2026-11-28): canción sonando en bandeja 2 pero el wave central quedó paralizado; al reproducir bandeja 1, también. Causa probable: P52/P48 arrancan el timer solo desde `visibilityChanged()` con `isShowing()`; si el evento no se dispara (arranque, kiosco PR#5, escalado), el timer queda detenido. `request_feedback: true` · `user_facing: true`.

## Cambios
- `[MODIFY]` `VerticalWaveform.cpp` y `ScrollingWaveform.cpp`: arrancar `startTimerHz(60)` en el constructor; `visibilityChanged()` usa `isVisible()` (no `isShowing()`) para detener/arrancar, evitando estados transitorios donde la ventana aún no es "showing".

## Verificación
1. `cmake --build build` → 0 errores, 0 warnings propios; relanzamiento.
2. Con pista sonando en 2 decks, el wave central avanza; alternar ONDA y volver no lo congela.
---

# P73: fila KEY LOCK + Key Shift + GRID debajo de PLAY/CUE/SYNC (modo ONDA)

> Usuario (2026-11-28): última edición del modo ONDA — los botones de key y el editor de beat deben ir uno al lado del otro, alineados como PLAY/CUE/SYNC, en una nueva fila debajo. Decisión: KEY LOCK + Key Shift (▼ 0 ▲) + GRID. `request_feedback: true` · `user_facing: true`.

## Cambios
- `[MODIFY]` `DeckComponent::resized()`: en modo ONDA crear una fila nueva (28 px) justo debajo de la barra PLAY|CUE|SYNC, repartida en tres celdas: `keyLockButton`, fila `keyShiftDown/keyShiftLabel/keyShiftUp` y `gridButton`. Se omiten esos tres bloques en `pitchArea` cuando ONDA está activo (sin duplicados). En 2 decks se mantiene el apilado original en la columna lateral.

## Verificación
1. `cmake --build build` → 0 errores, 0 warnings propios; relanzamiento.
2. Modo ONDA: fila KEY LOCK | ▼ 0 ▲ | GRID alineada bajo PLAY|CUE|SYNC; columna lateral sin esos controles; 2 decks sin cambios.
---

# P75: achicar fila decks/mixer a 260 px y knobs EQ en modo ONDA

> Usuario (2026-11-28): sobra espacio arriba de PLAY/CUE/SYNC → achicar bandejas para más browser y bajar knobs HIGH/MID/LOW/FILTER. Decisiones: fila 300→260 px, knobs 44–72→36–56 px, ancho del centro se mantiene en 180 px. `request_feedback: true` · `user_facing: true`.

## Cambios
- `[MODIFY]` `src/ui/MainComponent.cpp`: `libHeight` y recorte de fila usan 260 en vez de 300 (ONDA).
- `[MODIFY]` `src/ui/ChannelStripComponent.cpp`: en ONDA `knobH = jlimit(36, 56, ...)` (antes 44–72).
- 2 decks y ancho del centro (180 px) sin cambios.

## Verificación
1. `cmake --build build` → 0 errores, 0 warnings propios; relanzamiento.
2. Modo ONDA: fila más baja, browser más alto, knobs más chicos; pitch y controles sin solapes.
