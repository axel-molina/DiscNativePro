# Plan de implementación — Selector de layout + fix margen SMP en modo ONDA (2026-11-30)

## Objetivo y contexto

Dos cambios en la UI de DiscNativePro (rama `axel-molina/p48-precision-waves`, HEAD `f90349b`):

1. **Selector de distribución**: convertir el badge decorativo "2 Bandejas" en un selector
   desplegable con opciones mutuamente excluyentes **2 Bandejas** / **Modo Ondas**, y
   **eliminar** el botón "ONDA" independiente (absorbido por el selector).
2. **Fix del margen superior del sampler en modo ONDA**: al activar SMP en modo ondas queda
   un hueco entre la botonera de sampler y las bandejas. Causa: la altura de la franja de
   ondas se calcula dos veces con bases distintas (`wavesH` sobre el alto total en la
   línea 481 vs `wavesHeight` sobre un área ya reducida en la 509); la diferencia
   `wavesH - wavesHeight` queda como espacio ocioso bajo las bandejas. Al unificar el
   cálculo, el hueco desaparece y el browser gana ese alto.

Decisiones confirmadas con el usuario:
- ONDA se elimina (absorbida por el selector). ✅
- Opciones del selector: "2 Bandejas" + "Modo Ondas". ✅
- Comportamiento mutuamente excluyente. ✅

## Cambios

### [MODIFY] `src/ui/TopBarComponent.h`
- Eliminar el miembro `DjButton wavesButton;`.
- Conservar `void setWavesActive(bool)` (reutilizado para reflejar el estado en el badge).
- Conservar `std::function<void()> onWavesClicked` como disparador del toggle.
- `layoutBadge` sigue siendo `DjButton` (hereda de `juce::Button`: tiene `onClick`).

### [MODIFY] `src/ui/TopBarComponent.cpp`
- Quitar la creación/config del `wavesButton` (~43-50) y su `setBounds` en `resized()` (~333).
- `layoutBadge`: `setInterceptsMouseClicks(false,false)` → `(true,true)`; añadir icono
  chevron (`LucideIcons::IconType::ChevronDown`); `onClick` que muestre un `juce::PopupMenu`
  con `addItem(1, "2 Bandejas")` y `addItem(2, "Modo Ondas")`, check del activo, y
  `showMenuAsync` → al elegir distinto del estado actual, llama `onWavesClicked()`.
- `setWavesActive(bool)`: además del color, `layoutBadge.setText(active ? "Modo Ondas" : "2 Bandejas")`.
- `refreshLanguage()`: textos del menú y del badge es/en.

### [MODIFY] `src/ui/MainComponent.cpp` (resized, ~478-512)
- Calcular la altura de la franja de ondas **una sola vez** (`wavesHeight`) sobre el alto
  total tras la top bar y reutilizarla tanto en `libHeight` (línea 481) como en la
  colocación real de `precisionWaves` (línea 509). Elimina el hueco `wavesH - wavesHeight`.
- La asignación `topBar.onWavesClicked = ...` (~84-93) **se conserva sin cambios** (único
  punto que alterna `precisionWaves` + `setOndaMode` de mixer/decks).

## Plan de verificación
1. `cmake --build build --config Release -j 4` → 0 errores / 0 warnings propios.
2. Auto-relaunch: `pkill -x DiscNativePro` + `open build/DiscNativePro_artefacts/Release/DiscNativePro.app` → confirmar PID.
3. QA manual:
   - Selector despliega "2 Bandejas" / "Modo Ondas"; alternar actualiza vista y texto del badge.
   - En modo ONDA con SMP activo: sin hueco entre sampler y bandejas; browser más alto.
   - Sin regresiones en FX/SMP/settings/fullscreen.
4. Documentar en `walkthrough.md`.

## Criterios de aceptación
- CA1: el badge "2 Bandejas" abre menú con las 2 opciones; el botón ONDA ya no existe.
- CA2: elegir "Modo Ondas" enciende la vista full-width; "2 Bandejas" la apaga (excluyentes).
- CA3: el texto/icono del badge refleja la opción activa (es/en).
- CA4: en ONDA+SMP no hay margen superior entre sampler y bandejas; el browser recupera ese alto.
- CA5: build 0/0 y app relanzada.


---

## Estado: IMPLEMENTADO (2026-12-01)

Los tres cambios se implementaron y compilaron (Release, 0 errores / 0 warnings propios) y la app se relanzó (PID 28160).

- Selector de layout: badge "2 Bandejas" desplegable (PopupMenu) con opciones excluyentes; botón ONDA eliminado.
- Fix margen SMP: franja ONDA calculada una sola vez (wavesHeight) y reutilizada → sin hueco bajo el sampler.
- Video YouTube oculto en ONDA: videoPlayer->setVisible(isVideoMode && !ondaMode) en ambos decks.

Pendiente: QA visual en la app relanzada.


---

# Plan — Stems listos de fábrica: modelos empaquetados + descarga integrada (P77)

## Objetivo y contexto

El usuario reportó que **no ve los stems**. Diagnóstico confirmado: falta el modelo 2-stem
(`uvr_mdxnet_voc_ft_fp16.onnx`, 33 MB) en las 3 rutas que busca la app:
`Contents/Resources/models/`, `Contents/MacOS/models/`, y
`~/Library/Application Support/DiscNativePro/models/`. Sin él,
`TwoStemEngine::isModelAvailable()` → false y `DeckPlayer::loadAudioFile` cae al
`else` que solo encola 4-stem (sin `stemsReady` ni `stems2Engaged`), así que la fila
STEMS no se muestra. El modelo existe solo en el backup:
`DiscNativePro-corrupto-20261124/assets/models/uvr_mdxnet_voc_ft_fp16.onnx`.

**Requisito del usuario**: los stems deben aparecer solos, sin que el usuario corra
comandos. Solución profesional = empaquetar los modelos en el bundle (CMake ya tiene el
patrón `if (EXISTS ...)` → `Contents/Resources/models/`, y `modelFile()` ya busca ahí
primero) + mecanismo de descarga integrado en Ajustes como fallback.

Decisiones confirmadas con el usuario:
- Empaquetar **ambos** modelos (2-stem 33 MB + 4-stem htdemucs 171 MB). ✅
- Añadir **descarga en la app** para el modelo 4-stem cuando falte. ✅

## Cambios

### [NEW] `assets/models/uvr_mdxnet_voc_ft_fp16.onnx` (gitignored)
- Copiar desde el backup (33 MB). No sube a git (ya ignorado en .gitignore).

### [NEW] `assets/models/htdemucs_fp32.onnx` (gitignored)
- Copiar desde el backup (171 MB). No sube a git.

### [MODIFY] `CMakeLists.txt` — empaquetar ambos modelos al bundle
- En el bloque P23 (APPLE), además del actual `if (EXISTS "${STEMS_MODEL}")`, añadir:
  `set(TWOSTEM_MODEL "${CMAKE_CURRENT_SOURCE_DIR}/assets/models/uvr_mdxnet_voc_ft_fp16.onnx")`
  y un `if (EXISTS "${TWOSTEM_MODEL}")` con `add_custom_command POST_BUILD` que copie a
  `Contents/Resources/models/`. Así la app queda autocontenida: 2-stem y 4-stem listos.
- Revisar/ajustar el bloque WIN32 para que también copie ambos modelos junto al exe
  (patrón equivalente al actual `if (EXISTS ...)`).

### [MODIFY] `src/services/TwoStemEngine.cpp` — tolerancia a modelo faltante
- `modelFile()` ya busca bundle→exe→app-support. Se mantiene; ahora el bundle lo trae.

### [MODIFY] `src/ui/SettingsModalComponent.cpp` — sección Stems con descarga integrada
- Añadir botón "Descargar modelo 4-stem (htdemucs)" visible cuando
  `StemSeparationService::isModelAvailable()` es false, que lance la descarga a
  `~/Library/Application Support/DiscNativePro/models/htdemucs_fp32.onnx` usando el
  patrón de `UpdateService::downloadAndOpenReleaseAsset` (URL de release de assets,
  progreso, hilo en background, verificación de tamaño).
- Actualizar `stemsStatusDescription()` para reflejar "disponible tras descargar".
- Mantener el mensaje "no disponible" solo si el usuario cancela.

### [MODIFY] `src/services/StemSeparationService.*` — helper de ruta del modelo 4-stem
- Añadir `static juce::File modelFile()` y `static bool isModelAvailable()` equivalentes
  a los de `TwoStemEngine` pero para `htdemucs_fp32.onnx`, para centralizar la ruta que
  usa la UI y el servicio.

## Plan de verificación
1. Copiar modelos a `assets/models/` y confirmar tamaños (33 MB / 171 MB).
2. `cmake --build build --config Release -j 4` → 0 errores / 0 warnings propios.
3. Verificar que el bundle quedó autocontenido:
   `ls build/DiscNativePro_artefacts/Release/DiscNativePro.app/Contents/Resources/models/`
   → debe contener `uvr_mdxnet_voc_ft_fp16.onnx` y `htdemucs_fp32.onnx`.
4. Auto-relaunch + QA: cargar una pista sin stems previos → la fila STEMS aparece y el
   modo Rápido (VOC/INST) funciona en vivo.
5. QA descarga: simular falta del 4-stem (mover el modelo) → el botón "Descargar" aparece
   en Ajustes y baja a App Support. Documentar en `walkthrough.md`.

## Criterios de aceptación
- CA1: la app empaquetada trae ambos modelos en `Contents/Resources/models/`.
- CA2: sin comandos del usuario, al cargar una pista la fila STEMS aparece y el modo
  Rápido 2-stem funciona en vivo.
- CA3: el modo Completo 4-stem funciona (precalc) con el modelo embebido.
- CA4: si el 4-stem falta, Ajustes ofrece descargarlo dentro de la app.
- CA5: build 0/0 y app relanzada; documentado en walkthrough.

## Desvíos esperados
- No hay URL pública documentada para los modelos (se exportan con `tools/export_stems_model.py`).
  La descarga integrada usará una URL de release configurable; como fallback robusto, la UI
  permitirá elegir el archivo local. Si el usuario publica los modelos en un release de
  GitHub, basta cambiar una constante.


---

# PLAN FINAL P77 — Stems listos de fábrica (actualizado 2026-12-01)

## Decisiones finales del usuario
- **Ambos modelos incluidos** en el bundle (2-stem 33 MB + 4-stem htdemucs 171 MB). La app
  queda autocontenida: STEMS funciona desde el primer arranque, sin red ni comandos.
- **Publicar los .onnx como assets de un release de GitHub** → URL real para el fallback.
- La **descarga automática en Ajustes es el respaldo** (solo aparece si el modelo falta,
  p. ej. builds experimentales/CI sin modelos).

## Comportamiento esperado
- Default: modo **Rápido — 2 stems**. Al cargar una pista, la fila STEMS (VOC/INST) aparece
  al instante (separación en vivo).
- Cambiar a **Completo — 4 stems**: sin descarga (modelo embebido); arranca el precalculo
  de la pista y la fila pasa a VOC/DRM/BAS/OTH.
- Si el modelo falta: Ajustes muestra botón "Descargar modelo" → baja desde el release de
  GitHub (patrón UpdateService) a App Support/models, con progreso.

## Cambios
1. [NEW] assets/models/uvr_mdxnet_voc_ft_fp16.onnx + assets/models/htdemucs_fp32.onnx (gitignored).
2. [MODIFY] CMakeLists.txt: copiar AMBOS modelos a Contents/Resources/models/ (patrón if EXISTS existente); equivalente WIN32.
3. [MODIFY] src/services/TwoStemEngine.cpp: sin cambios funcionales (ya busca bundle primero).
4. [NEW] src/services/StemSeparationService: helpers modelFile()/isModelAvailable() para htdemucs_fp32.onnx.
5. [MODIFY] src/ui/SettingsModalComponent.cpp: estado real del modelo en la sección Stems; botón de descarga (fallback) con URL del release de GitHub + opción de elegir archivo local.
6. [MODIFY] tools o docs: documentar la URL del release para el modelo.

## Verificación
- Build 0/0; bundle contiene ambos .onnx en Contents/Resources/models/.
- Relaunch: cargar pista sin stems → fila STEMS visible; modo Rápido en vivo.
- QA: quitar el 4-stem del bundle → botón de descarga en Ajustes; descarga OK a App Support.


---

# ANEXO — Análisis multiplataforma de rutas (P77)

## Hallazgo clave
La **copia al bundle en CMake ya es multiplataforma y correcta** (bloques APPLE/WIN32/LINUX
existentes para STEMS_MODEL y STEMS2_MODEL):

| SO | 2-stem (uvr) | 4-stem (htdemucs) |
|---|---|---|
| macOS | Contents/Resources/models/ | Contents/Resources/models/ |
| Windows | <exe>/models/ | <exe>/models/ |
| Linux | <exe>/models/ | <exe>/models/ |

Y `TwoStemEngine::modelFile()` / `OnnxStemEngine::modelFile()` ya buscan exactamente esas
rutas (bundle→exe→app-support). **La infraestructura de empaquetado no necesita cambios.**

## Único problema real: appSupportDir()
`appSupportDir()` (en TwoStemEngine.cpp y OnnxStemEngine.cpp) usa el string literal
`"Application Support/DiscNativePro/models"` en TODOS los SO:
- macOS: ~/Library/Application Support/DiscNativePro/models (correcto).
- Windows: AppData\Roaming\Application Support\DiscNativePro\models (incorrecto: Windows
  no usa "Application Support").
- Linux: ~/.local/share/Application Support/DiscNativePro/models (incorrecto).

Esto solo afecta al **fallback de descarga** (escribir el modelo en App Support). El resto
del proyecto ya usa la convención correcta: `userApplicationDataDirectory` + "DiscNativePro"
(SecrStore, YouTubeAudioDownloader, etc.), que JUCE resuelve por SO.

## Cambios añadidos (multiplataforma)
- [MODIFY] `TwoStemEngine.cpp` y `OnnxStemEngine.cpp`: reemplazar `appSupportDir()` por la
  convención del proyecto (`userApplicationDataDirectory` + "DiscNativePro/models"), que en
  macOS da ~/Library/Application Support/... y en Windows/Linux la ruta nativa correcta.
  Alternativa: `#if JUCE_MAC / JUCE_WINDOWS / JUCE_LINUX` explícito (patrón ya usado en
  SecretStore/InstallContext).
- [MODIFY] `CMakeLists.txt`: **sin cambios** — la copia a bundle ya cubre los 3 SO.
- Verificación multiplataforma: el CI de Linux (build-linux.yml) compilará; revisar por
  código que `modelFile()` en Win/Linux encuentre `<exe>/models`.

## Notas de diseño (para no romper en otros SO)
1. La descarga de fallback SIEMPRE escribe al dir writable del SO (AppData/local share),
   NUNCA a Contents/Resources (read-only en macOS firmado).
2. Nombres de archivo en constantes exactas (`htdemucs_fp32.onnx`, `uvr_mdxnet_voc_ft_fp16.onnx`)
   porque Linux es case-sensitive.
3. `existsAsFile()` + `createDirectory()` antes de escribir (patrón ya usado en SecretStore).


---

## Estado FINAL P77 (2026-12-01)

**IMPLEMENTADO, COMPILADO Y PUBLICADO:**
1. Modelos empaquetados en el bundle: `Contents/Resources/models/{htdemucs_fp32,uvr_mdxnet_voc_ft_fp16}.onnx` (verificado ls).
2. Fix multiplataforma `appSupportDir()` (#if JUCE_MAC) en TwoStemEngine y OnnxStemEngine.
3. `StemSeparationService::downloadModelIfMissingAsync` + botón en Ajustes (fallback).
4. **Release GitHub creado**: `models-v1` con asset `htdemucs_fp32.onnx` (171 MB). URL real en código:
   `https://github.com/axel-molina/DiscNativePro/releases/download/models-v1/htdemucs_fp32.onnx` (verificado HTTP 200, 171373582 bytes).
5. Build Release 0 errores; app relanzada PID 5857.

Pendiente: QA visual de stems (fila STEMS al cargar pista, modo Completo 4-stem).


---

# Plan — Flujo YouTube sin mouse + Sampler por controladora (P78)

## Objetivo y contexto
Dos features de workflow en vivo para la controladora (perilla de navegación del
browser y pads), para operar sin mouse:

**A) YouTube sin mouse**
1. Al entrar al modo YouTube (rail, IA o descargas), el foco va **automáticamente** al
   buscador (`searchBox` de `YouTubeLibraryView`) para tipear de inmediato.
2. **Enter de la controladora** (`browser_push` = NoteOn ch7 nota 65, 0x96) → dispara la
   búsqueda con el texto actual del buscador (SIEMPRE busca, decisión del usuario).
3. **Rueda** (`browser_rotate` = CC ch7 cc64) → navega los resultados de YouTube igual que
   las pistas locales (resalta la fila).
4. **Load d1/d2** (`browser_load_d1/d2` = NoteOn ch7 notas 70/71) → cargan el resultado
   de YouTube resaltado en el deck correspondiente.
5. Tras cada carga, **re-enfocar** el buscador (decisión del usuario).

**B) Sampler por controladora**
1. Botón **toggle del panel** = NoteOn ch1 nota 34 (0x90) → activa/desactiva `samplerPanel`
   (misma lógica que `topBar.onSmpClicked`).
2. **Pads** (solo disparo; la carga de sample sigue por mouse/arrastre, decisión usuario):
   - ch8 (0x97) notas 48,49,50,51 → SamplerBank slots 0,1,2,3 (deck A / 4 primeros).
   - ch9 (0x98) notas 48,49,50,51 → SamplerBank slots 4,5,6,7 (deck B / 4 restantes).
3. Los pads **siempre disparan** aunque el panel esté oculto (decisión usuario):
   `audioEngine.getSampler().trigger(slot)`.

## Verificación de rutas/colisiones MIDI (ya confirmadas)
- 1:34, 8:48-51, 9:48-51 → **libres**.
- 7:65 (browser_push), 7:70 (load d1), 7:71 (load d2) → ya existen, se reutilizan.
- `numSlots = 8` en SamplerBank; slot index = índice de pad (0-7).

## Cambios propuestos

### [MODIFY] `src/ui/YouTubeLibraryView.h/.cpp`
- Publicar: `void focusSearchBox()` (`searchBox.enterKeyJustPressed`→ ya `onReturnKey` hace
  `performSearch`; se agrega método que hace `searchBox.grabKeyboardFocus()` + select all).
- Publicar: `void navigateResults(int delta)` (mueve `table` selectedRow dentro de
  `searchResults`, `scrollToEnsureRowIsOnscreen`).
- Publicar: `int selectedRow() const` y `void loadSelectedToDeck(int deckIndex)` (usa
  `onLoadTrack` existente con `searchResults[row]`).
- Publicar: `void runSearchFromBox()` → `performSearch(searchBox.getText())`.
- En `performSearch`: al terminar (resultados listos), mover foco a la tabla para que la
  rueda resalte filas (o dejarlo, según pruebe). [detalle a validar en vivo]

### [MODIFY] `src/ui/LibraryComponent.h/.cpp`
- `navigateBrowser/handleBrowseClick/loadSelectedTrack`: despachar por `currentMode`.
  - Local/otro → comportamiento actual.
  - YouTube → delegar en `youtubeView->navigateResults/runSearchFromBox/loadSelectedToDeck`.
- `setLibraryMode`: cuando `isYt`, además de `updateApiStatus()`, llamar
  `youtubeView->focusSearchBox()`.
- Nuevo getter `bool isYouTubeMode() const { return currentMode == LibraryMode::YouTube; }`.

### [MODIFY] `src/ui/MainComponent.h/.cpp`
- Extraer `void toggleSamplerPanel()` (bloque actual de `topBar.onSmpClicked`).
- Conectar `midiManager.onToggleSampler = [this](){ toggleSamplerPanel(); }`.
- Conectar `midiManager.onSamplerPad = [this](int slot){ if (slot>=0 && slot<SamplerBank::numSlots) audioEngine.getSampler().trigger(slot); }`.
- Tras cargar YouTube (en `library.onLoadYouTubeTrack`), re-enfocar: `library.refocusYouTubeSearch()` (nuevo método que delega a youtubeView->focusSearchBox()).

### [MODIFY] `src/midi/MidiMapping.h/.cpp`
- Nuevas acciones: `toggle_sampler` (NoteOn ch1 nota 34), `sampler_pad1..8`
  (ch8 notas 48-51 = pads 1-4; ch9 notas 48-51 = pads 5-8). Registrar en la lista de ids
  (línea ~77) y en `add(...)` (sección Browser/Pads) con deckIndex -1 (no depende de deck).
- `browser_push/rotate/load`: ya existen; sin cambio de mapeo.

### [MODIFY] `src/midi/MidiManager.h/.cpp`
- Nuevos callbacks: `std::function<void()> onToggleSampler`, `std::function<void(int)> onSamplerPad`.
- En `handleIncomingMidiMessage`: caso `toggle_sampler` → onToggleSampler; `sampler_padN` →
  onSamplerPad(N-1). Solo en NoteOn.

## Plan de verificación
1. Compilar con `/opt/homebrew/bin/cmake --build build --config Release -j 2` → 0 errores/warnings propios.
2. Auto-relaunch (regla AGENTS.md).
3. QA con controladora real (DDJ/SB2 del usuario):
   - Entrar a YouTube con el rail → foco en buscador automático.
   - Tipear, perilla push (0x96) → búsqueda se ejecuta.
   - Girar perilla → recorre resultados.
   - Load d1/d2 → carga en deck y re-enfoca buscador.
   - Botón sampler (0x90/34) → alterna panel.
   - Pads 48-51 (ch8/ch9) → disparan slots 0-3 y 4-7.
4. Documentar en `walkthrough.md`.

## Notas
- El sistema está actualizando el SO y con RAM al límite: el build podrá fallar por fork;
  si pasa, reintentar o pedir cierre de Brave.
- `enterKeyJustPressed` del `TextEditor` ya existe (`onReturnKey`), pero el foco por teclado
  físico del Mac es aparte del botón de la controladora; el botón usa `runSearchFromBox`.


---

## P78 ESTADO: IMPLEMENTADO (2026-12-01)
Build Release 0 errores, app relanzada PID 7752. YouTube sin mouse + sampler por controladora (toggle 1:34, pads 8:48-51→0-3, 9:48-51→4-7). Pendiente QA del usuario.

---

# Plan — P79: Video de YouTube con cue (híbrido imagen muda + audio por mixer) + prefetch

## Objetivo
Que el modo Video de YouTube respete la controladora (cue/PFL/crossfader): el **audio pasa por el DeckPlayer/mixer** (cue funciona) mientras el **video WKWebView queda mudo como imagen sincronizada**, con **prefetch** del audio al navegar resultados (±1) para que el Load sea casi instantáneo, y **stopgap** (audio del sistema mientras baja) para nunca tener silencio.

Decisiones del usuario:
- Reconvertir **modo Video** en híbrido (imagen muda + audio por mixer). Se mantiene un toggle avanzado para video puro (salida del sistema) por compatibilidad.
- Prefetch **resaltado ±1**.
- **Stopgap**: si el audio no terminó al pulsar Load, el video suena por el sistema unos segundos y al terminar la descarga se hace crossfade al audio del mixer.
- **Re-sync periódico**: re-seek del video si la deriva supera ~1.5 s (costo CPU bajo).

## Contexto técnico (verificado en código)
- Modo video hoy: WKWebView con iframe YouTube → audio sale por CoreAudio default (NO por el mixer) → sin cue. deck.stop() y isVideoMode=true; togglePlayPause solo maneja videoPlayer y pausa el deck.
- YouTubeVideoComponent::setVolume(vol) → JS setVolume() (se puede poner 0 = mudo). Existen seekTo/play/pause.
- Modo audio hoy: descarga completa (yt-dlp -f ba[ext=m4a]) → loadAudioFileNow (cue OK, sin imagen, latencia 1ª vez). Caché por videoId.
- P78 ya navega resultados por rueda → hook natural para el prefetch.

## Cambios propuestos

### 1) Modo Video → híbrido (DeckComponent)
- En loadYouTubeVideoNow (rama !audioMode): mantener WKWebView (imagen) pero videoPlayer->setVolume(0) (mudo). No deck.stop() ni bloquear el deck: usar el deck como motor de audio.
- Cargar el audio: si caché existe → loadAudioFileNow inmediato (instantáneo, cue OK). Si no → descarga en background; stopgap (video suena por el sistema) mientras baja; al completar, crossfade al deck (audio por mixer).
- isVideoPlaying se sincroniza con deck.isPlaying() (play/pause del deck controlan ambos).
- togglePlayPause/playVideo/pauseVideo: en híbrido delegar en deck.play()/pause() y reflejar en el video (play/pause del WebView para que la imagen siga).
- Timer resync: si |videoPosition - deck.getPosition()| > 1.5 s → videoPlayer->seekTo(deckPos) (cada ~1 s, solo si diferencia grande).
- isVideoMode=true para la UI (imagen), pero el audio vive en el deck; hotcues/loops/cue siguen sobre el deck.

### 2) Prefetch en navegación (YouTubeLibraryView + DeckComponent hook)
- En navigateResults(delta) (P78): si el resultado resaltado y ±1 no están cacheados, disparar YouTubeAudioDownloader::downloadAudioAsync en background (dedupe por videoId con isDownloading).
- Exponer DeckComponent::prefetchYouTubeAudio(id, title, artist) que use el mismo downloader y meta al caché.

### 3) Stopgap + crossfade
- El stopgap es el estado actual del modo video (video suena por el sistema) hasta que el audio termine. Al completar: loadAudioFileNow(file) + deck.play() si corresponde, y el video pasa a mudo (volumen 0). Transición suave (mismo audio, no corte).
- Si el usuario pausa durante el stopgap, pausar también el video (ya cableado).

### 4) UI: toggle avanzado 'video puro' (opcional)
- Mantener el botón 'Video' como híbrido (default). Añadir en Ajustes o en la vista un toggle 'Salida directa (sin cue)' para volver al comportamiento actual (WKWebView con audio por el sistema) si alguien lo necesita.

## Plan de verificación
1. Compilar --build build --config Release -j 2 → 0 errores/warnings propios.
2. Auto-relaunch.
3. QA con controladora: cargar video → suena por el cue (headphones) al pre-escuchar; play → suena por master; rueda navega y hace prefetch; load de pista nueva → stopgap + crossfade sin silencio; hotcues/loops sobre el audio real; deriva de imagen re-sincroniza.
4. Documentar en walkthrough.md.

## GATE de decisión (acordado)
Si el prefetch/latencia no convence en vivo, se descarta el prefetch y se va por la variante SIN prefetch (esperar 1-4 s la primera vez, más simple y seguro). El resto (híbrido + stopgap) se mantiene.

## Riesgos / notas
- La imagen puede desfasarse con pitch extremo (±8 %) o salto a hotcue; el re-sync periódico lo corrige en ~1.5 s. Aceptable para cue/pre-escucha.
- CPU extra del WebView en un Mac de 8 GB ya ajustado: monitorizar; si molesta, congelar imagen en pitch (opción de respaldo documentada).
- El audio por el mixer no es 'igual' al del sistema (el deck aplica pitch/gain); es el esperado.

---

## P79 ESTADO: IMPLEMENTADO (2026-12-01)
Build Release 0 errores, app relanzada PID 16522. Híbrido + prefetch ±1 + stopgap + resync. Pendiente QA del usuario (GATE: descartar prefetch si no convence).

---

# Plan — P80: borrar canciones del disco + retención de caché de YouTube (P79)

## Objetivo
1) Poder eliminar canciones de cualquier carpeta (biblioteca local, Descargas, caché YouTube)
   desde menú contextual (clic derecho), **sin confirmación** (decisión usuario).
2) Los audios temporales del modo híbrido P79 **se borran al cerrar la app** y además hay
   **límite de caché de 500 MB con borrado automático** (decisión usuario).

## Contexto verificado
- Caché P79: ~/Library/Caches/DiscNativePro/YouTubeAudio/<videoId>.m4a (persistente,
  `YouTubeAudioDownloader::getCacheFolder()`). getCachedAudioFile busca primero en Descargas
  (permanente) y luego en esta caché.
- Biblioteca local: `LibraryComponent::showTrackContextMenu(rowNumber)` ya tiene menú con
  'Editar BPM / beat grid', 'Quitar de playlist',等. `filteredTracks[i].file`.
- Vista YouTube (`YouTubeLibraryView`): tabla de resultados con компонент `YtDownloadButtonComponent`;
  **no tiene menú contextual aún**.
- Shutdown: `Main.cpp::shutdown()` ya llama a SparkleBridge/StemSeparationService/AppFonts shutdown.
- Descargas: carpeta configurable en Ajustes (`YouTubeService::getDownloadsFolder()`).

## Cambios propuestos

### A) Borrar canción del disco (menú contextual, sin confirmación)
- LibraryComponent::showTrackContextMenu: añadir item 'Eliminar archivo del disco' que
  para cada fila seleccionada borra `track.file.deleteFile()` (y elimina del modelo/cache).
  Solo para filas de archivo real (no items de playlist vacíos). No tocar eliminación de playlist.
- YouTubeLibraryView: añadir menú contextual en la tabla de resultados (mouseUp con
  isPopupMenu) con item 'Eliminar audio en caché' → borra el .m4a cacheado de ese videoId
  (si existe). No borra el archivo permanente de Descargas a menos que el usuario lo elija
  explícitamente en la vista de Descargas.
- Vista de Descargas (LibraryComponent modo Local apuntando a la carpeta de descargas): el
  mismo menú contextual de la biblioteca local ya permite borrar el archivo del disco.

### B) Retención de caché de P79
- YouTubeAudioDownloader: nuevo `static void clearCache()` (borra todos los .m4a en
  getCacheFolder) y `static void enforceCacheLimit(int maxMB = 500)` que ordena por
  getLastModificationTime y borra los más viejos hasta bajar de 500 MB.
- Llamar `clearCache()` en `Main.cpp::shutdown()` → los audios del modo híbrido NO sobreviven
  al reinicio (decisión usuario).
- Llamar `enforceCacheLimit(500)` al terminar cada descarga (en downloadAudioAsync, tras
  mover el archivo al caché) → acotación automática por si se descarganMany videos en una sesión.
- UI: en Ajustes → sección Descargas/Stems, botón 'Limpiar caché de YouTube' (opcional, útil).

## Plan de verificación
1. Build Release 0 errores; auto-relaunch.
2. QA: clic derecho en canción local → se borra del disco sin diálogo; en resultado YouTube →
   se borra su caché .m4a.
3. QA: descargar videos hasta superar 500 MB → se borran los más viejos; cerrar app → caché vacía.
4. Documentar en walkthrough.md.

## Notas
- 'Sin confirmación' es decisión explícita del usuario; se documenta en el menú con tooltip.
- Borrar la caché al cerrar NO afecta a los archivos permanentes en la carpeta Descargas.
- getCachedAudioFile sigue priorizando Descargas, así que esos audios sí sobreviven al reinicio.
---

# P80b — Prefetch solo del video en highlight (reduce basura en caché)

## Objetivo
El usuario reportó que descargar los videos aledaños (±1) generaba mucha basura. Cambiar el
prefetch de P79 para que **solo se descargue el video resaltado (highlight)** al navegar con
la rueda. Queda integrado con P80 (borrado al cerrar + límite 500 MB).

## Cambio
- YouTubeLibraryView::navigateResults(): en lugar de invocar onPrefetchResult para cur-1, cur,
  cur+1, invocar **solo para `cur`** (el resaltado). Se mantiene el dedupe interno del
  downloader por videoId.
- Efecto: al girar la rueda, se descarga únicamente el video donde se detiene el highlight.
  Los vecinos ya no se bajan. Menos datos y menos archivos temporales.

## Verificación
- Build 0/0 + QA: girar rueda → solo se descarga el resaltado (verificar caché con un solo .m4a
  nuevo tras parar en un video).

---

## P80/P80b ESTADO: IMPLEMENTADO (2026-12-01)
Build 0 errores, app relanzada PID 21551. Incluye regla de descargas (toggle=manguar, auto=solo caché), prefetch solo highlight, borrado de caché al cerrar + límite 500MB, menú Eliminar archivo. Pendiente QA usuario.

---

# Plan — P82: seguir la salida de audio de la controladora detectada

## Objetivo
Cuando el usuario lo active (toggle default OFF), al conectar una controladora la app
cambia su salida de audio al dispositivo de audio de esa controladora, y al desconectar
restaura el dispositivo anterior. Evita el problema del cue saliendo por el SO.

## Decisiones del usuario
- Toggle en Ajustes→Dispositivos 'Seguir salida de la controladora', **default OFF**.
- Emparejamiento **por nombre del MIDI**: buscar dispositivo de audio cuyo nombre contenga
  el mismo identificador (p.ej. MIDI 'DDJ-SB2' → audio 'DDJ-SB2 Audio'). Si no coincide, no cambiar.
- Al desconectar: **restaurar exactamente el dispositivo que estaba activo antes** de conectar.

## Contexto verificado
- MidiManager: `connectedDevices` (StringArray de nombres MIDI), `updateControllerProfile()`
  detecta la familia y dispara `onDevicesChanged()` al conectar/desconectar.
- AudioEngine: `getDeviceManager()` expone juce::AudioDeviceManager; `setAudioDeviceSetup(setup,true)`
  ya se usa en SettingsModalComponent.cpp:3112.
- SettingsModalComponent: `setupDevicesTab()` tiene AudioDeviceSelectorComponent y la sección
  'Enrutamiento de Salidas de Audio (Pioneer DDJ / Multi-Canal)'.

## Cambios propuestos

### 1) Preferencia persistente (nuevo helper)
- En YouTubeService o un nuevo SettingsHelper: `static bool isFollowControllerAudioEnabled()`
  (default false) y setter, guardado en settings.json (clave 'followControllerAudio').
  [Mejor: ponerlo en un namespace de settings general, pero se reutiliza el patrón existente.]

### 2) MidiManager: observar conexiones con nombre
- Callback existente `onDevicesChanged` ya dispara. Añadir `onControllerConnected(const StringArray& names)`
  y `onControllerDisconnected()` con los nombres de connectedDevices (o reutilizar onDevicesChanged
  y que MainComponent consulte `midiManager.getConnectedDevices()`).
- Exponer getter `const juce::StringArray& getConnectedDevices() const`.

### 3) MainComponent: lógica de seguimiento (nuevo método)*
- Miembro `juce::String audioDeviceBeforeController;` (vacío = no guardado).
- Al conectar (onDevicesChanged, si toggle activo):
  - Para cada nombre MIDI, buscar en `deviceManager.getAvailableDeviceTypes()` →
    `getDeviceNames(true,false)` un dispositivo de audio cuyo nombre contenga el token del MIDI
    (normalizado: quitar espacios, lowercase; p.ej. 'ddj-sb2' en 'ddj-sb2 audio').
  - Si encuentra: guardar el setup actual (`deviceManager.getAudioDeviceSetup()`) en
    audioDeviceBeforeController SOLO si aún no guardado; crear setup con el nuevo deviceName
    (mismo sampleRate/bufferSize/outputChannels), aplicar `setAudioDeviceSetup(setup,true)`.
- Al desconectar (connectedDevices vacío y audioDeviceBeforeController no vacío):
  - Restaurar el setup guardado (deviceName + sampleRate + bufferSize) y limpiar el string.
- Solo actuar si el toggle está activo; si se desactiva mientras hay controladora conectada,
  restaurar también.

### 4) UI: toggle en Ajustes→Dispositivos
- SettingsModalComponent: `ToggleButton followControllerToggle` en la sección Dispositivos,
  texto 'Seguir la salida de audio de la controladora conectada'. Al cambiar: guardar preferencia.
  Añadir a resized/updateTabVisibility/accesibilidad (patrón existente).

## Verificación
1. Build 0 errores, auto-relaunch.
2. QA: toggle OFF (default) → conectar controladora no cambia salida.
3. QA: toggle ON → conectar DDJ-SB2 → salida pasa a 'DDJ-SB2 Audio'; desconectar → vuelve al dispositivo anterior.
4. QA: conectar controladora sin dispositivo de audio coincidente → no cambia nada.

## Riesgos / notas
- Cambiar el AudioDeviceManager mientras suena puede causar un corte breve; se hace solo en
  el evento de conexión/desconexión, no en cada tick.
- Emparejar por nombre es heurístico: si el MIDI es 'DDJ-SB2' y el audio 'Pioneer DDJ-SB2',
  coincide; si no, no se cambia (seguro).
- JUCE enumera dispositivos de audio por tipo (CoreAudio, WASAPI, ALSA); hay que iterar tipos.
---

# P82b — Categoría 'Stems' en el modal MIDI

## Requerimiento
El usuario quiere poder mapear los stems desde la configuración. Hoy las 10 acciones de
stems están dentro de la categoría 'Pads' en Ajustes→MIDI, mezcladas con hotcues/performance.

## Decisión
- Crear una categoría nueva `MidiActionCategory::Stems` en MidiMapping.h/.cpp.
- Mover las 10 acciones `pad_stems_active_d1/d2` y `pad_stem_{vocals,drums,bass,other}_d1/d2`
  de la categoría Pads a la nueva Stems (IDs, defaults y comportamiento NO cambian).
- En MidiMappingTableComponent: añadir item 'Stems' al combo de categorías (índice 7) y
  filtrar `a.category == MidiActionCategory::Stems`. Actualizar también refreshLanguage().

## Verificación
- Ajustes→MIDI→categoría 'Stems' muestra las 10 acciones y permite aprender/remapearlas.

---

# P83 — Borde del árbol de carpetas redimensionable (persistente)

## Requerimiento
El usuario quiere poder expandir el árbol de archivos (sidebar izquierdo de la biblioteca)
arrastrando su borde derecho, igual que redimensiona las columnas de la tabla. Hoy el ancho
es un fijo de 216 px (LibraryComponent.cpp:2504).

## Decisión confirmada (AskUserQuestion)
- Ancho **persistente**: guardado en settings.json clave `library.folderTreeWidth`;
  al reiniciar conserva el tamaño.
- Límites: 160–420 px; default 216 px si la clave no existe.
- Cursor ⇔ sobre el borde; realce sutil (azul accent) en hover/drag para que el
  agarre sea visible.

## Cambios
### 1) [MODIFY] src/ui/LibraryComponent.h
- Struct mínimo `TreeEdgeGrip : juce::Component` (mouseDown/mouseDrag/mouseUp +
  std::function callbacks, mouseCursor LeftRightResizeCursor, paint transparente).
- Miembros: `TreeEdgeGrip treeEdgeGrip;`, `int folderTreeWidth { 216 };`,
  `bool treeEdgeDragging { false };`, `int treeDragStartWidth/X;`.

### 2) [MODIFY] src/ui/LibraryComponent.cpp
- Ctor: cargar `library.folderTreeWidth` de settings.json (patrón merge JSON igual a
  readFloatSetting de AudioEngine.cpp:91, vía AudioEngine::getSettingsFile()), clamp 160..420;
  addAndMakeVisible(treeEdgeGrip).
- resized(): `area.removeFromLeft(folderTreeWidth)` en vez de 216 fijo; grip de 5 px de ancho
  pegado al borde derecho del sidebar (visible solo en modo Mis Archivos; ocultar en los
  early-return de USB/YouTube/AIMatch/SoundCloud).
- Drag: `folderTreeWidth = jlimit(160, 420, treeDragStartWidth + dx)` + `resized()` en vivo.
- Drag end (mouseUp): persistir el ancho una sola vez (evita escrituras a disco por pixel).
- Highlight: grip pinta azul accent conAlpha 0.35 en hover/drag, invisible en reposo.

## Verificación
1. Build Release 0 errores / 0 warnings con /opt/homebrew/bin/cmake --build build
   --config Release -j 2; auto-relaunch (pkill + open Release + pgrep).
2. QA: arrastrar borde → árbol cambia entre 160 y 420 px, la tabla se reacomoda sin solapes.
3. QA: reiniciar la app → el ancho elegido se conserva.
4. QA: modos YouTube/USB/AI Match/SoundCloud sin grip ni cambio de layout.

---

# P84 — Bug: play() tras fin de pista no reproduce

## Causa (diagnosticada)
- Check End of Track (DeckPlayer.cpp:854-859): al terminar, `playing=false` y el cursor
  queda parked EN la duración (`seekTargetSec = trackDurationSeconds`).
- `DeckPlayer::play()` (:906-912) solo hace `playing=true`; con el cursor en la duración,
  el check de fin se re-dispara en el primer bloque y vuelve a apagar el transporte.
  Todos los caminos (botón PLAY DeckComponent.cpp:1341, teclas q/p vía togglePlayPause,
  MIDI play) pasan por aquí.
- El orden del callback es seguro para el fix: `seekPending` se consume ANTES del check
  de fin (DeckPlayer.cpp:429 vs :854), así que un seek a 0 desde play() se aplica en el
  mismo bloque y el transporte arranca sin carrera.

## Fix
### [MODIFY] src/audio/DeckPlayer.cpp — `play()` (:906)
```cpp
void DeckPlayer::play()
{
    if (loaded.load())
    {
        // P84: tras llegar al fin, el cursor queda parked en la duración y el
        // check de fin re-apagaba el transporte. Comportamiento estándar DJ:
        // play desde el final reinicia desde el principio.
        const double dur = trackDurationSeconds.load();
        if (dur > 0.0 && getPosition() >= dur - 1e-4)
            setPosition(0.0);
        playing.store(true);
    }
}
```
- Decisión: reinicia desde 0.0 (no desde el cue point); el cue tiene su propio botón.
- Cero asignaciones/bloqueos nuevos en el callback (el cambio es solo en play(), hilo UI).

## Verificación
1. Build Release 0 errores / 0 warnings (-j 2); auto-relaunch + pgrep.
2. QA: dejar una canción llegar al final → PLAY vuelve a sonar desde el inicio.
3. QA: tecla q/p y botón PLAY de ambas bandejas; CUE y seek no cambian de comportamiento.
4. QA: play normal en medio de pista y pausa/play sin salto a 0 (regresión).
---

# P83b — Bug visual: divisoria fantasma en medio del árbol de carpetas

## Causa (diagnosticada)
- Reporte del usuario: "funciona, pero hay una línea rara en medio" (árbol arrastrado
  a ~410px en el screenshot).
- `LibraryComponent::paint()` (LibraryComponent.cpp:2512) dibuja la divisoria vertical
  del sidebar en x=258 FIJA ("42 rail + 216 ancho original"). Con P83 el ancho ahora es
  variable (160–420), así que al arrastrar el árbol la línea queda flotando dentro
  del panel. La línea clara del borde derecho es el grip (comportamiento normal).

## Fix
### [MODIFY] src/ui/LibraryComponent.cpp — `paint()` (:2512)
```cpp
g.drawVerticalLine(42 + folderTreeWidth, 0.0f, bounds.getHeight()); // after "Mis Archivos" sidebar (P83: sigue al ancho arrastrable)
```
- Cambio de 1 línea; sin impacto en el audio ni en otros modos (el early-return de
  modos != Local queda igual).

## Verificación
1. Build Release 0 errores / 0 warnings (-j 2); auto-relaunch + pgrep.
2. QA: arrastrar el borde del árbol → la divisoria oscura acompaña al borde en todo
   momento, sin línea fantasma en el medio.

---

# P85 — Bug: la onda de la bandeja muda salta en bucle (TEMPO BLEND)

## Causa (diagnosticada)
- Con TEMPO BLEND activo y ambas bandejas reproduciendo, el controlador de fase
  (AudioEngine::processPhaseAlign) mantiene la fase seekeando SOLO la bandeja
  inaudible (por diseño: un seek en la que suena sería audible).
- Si la diferencia de BPM supera el rango de pitch (pitchClamped), la fase nunca
  converge: deriva >25 ms → auto re-armado (:815) que resetea el contador de seeks
  (:818) → seeks de re-anclaje en bucle infinito sobre la bandeja muda. Cada seek
  es un salto visible de su onda. La bandeja audible (master) no se mueve → fluida.

## Fix
### [MODIFY] src/audio/AudioEngine.cpp — `processPhaseAlign()`
1. Guarda en el auto re-armado: no re-armar si `masterDeck.isPitchClamped() ||
   slaveDeck.isPitchClamped()` (alineación imposible).
2. Guarda en el re-anclaje por seek (:861): con pitch clampeado decae a nudge
   (≤1 %) en vez de saltar la bandeja muda en bucle.
- Sin cambios en el camino de audio en tiempo real (mismos hilos, cero allocs).

## Verificación
1. Build Release 0 errores / 0 warnings (-j 2); auto-relaunch + pgrep.
2. QA: dos bandejas con diferencia de BPM > rango de pitch, TEMPO BLEND ON, ambas
   reproduciendo con el fader de un lado → la onda de la bandeja muda avanza fluida.
3. QA: dos bandejas con BPM alcanzables → la alineación de fase sigue funcionando
   (la muda se re-ancla puntualmente, sin bucle).

---

# P86 — Loop por pad en el banco de sampler

## Requerimiento
- Los samples deben poder reproducirse en bucle (ej: kick cargado como pad que
  suene continuo). Aprobado: toggle en el menú contextual del pad, sin toggle MIDI.

## Cambios
### [MODIFY] src/audio/SamplerBank.h / .cpp
- `SamplerSlot::looping` atómico + `setLooping()/isLooping()`.
- `loadSlot()`: YA NO hornea el fade-out de 8 ms (un loop de kick con fade horneado
  bombea en cada vuelta); el fade se aplica al vuelo solo en one-shots.
  Sample nuevo arranca en one-shot; loop se resetea al descargar.
- `process()`: al llegar al fin, si loop → envuelve a 0 y sigue (loop continuo,
  hasta 64 vueltas por bloque); si no → comportamiento actual con fade-out de 8 ms
  aplicado al vuelo. Ruta volumen 0 también envuelve.

### [MODIFY] src/ui/SamplerPanelComponent.cpp
- Menú del pad: ítem "Reproducir en bucle" con checkmark (toggle).
- Pad en bucle: texto/borde esmeralda (52,211,153) y tooltip "- EN BUCLE".

## Verificación
1. Build Release 0 errores / 0 warnings (-j 2); auto-relaunch + pgrep.
2. QA: cargar un kick → clic derecho → "Reproducir en bucle" → suena continuo sin
   bombeo; re-disparo reinicia desde 0; STOP lo detiene; toggle off vuelve a one-shot.
3. QA: one-shot normal conserva el fade final sin clics.

---

# P87 — Fix MIDI Learn: "Aprender" aprendía la acción equivocada

## Diagnóstico (confirmado con el usuario)
- Síntoma: en Ajustes → MIDI, el botón "Aprender" de la fila "Stems ON/OFF (Deck 1)"
  no entra en modo aprender (no cambia a "Cancelar"). El monitor de actividad MIDI
  sí recibe la tecla del controlador.
- Causa raíz: `MidiMappingTableComponent::refreshComponentForCell` (columna 4)
  captura el `actId` de la fila SOLO la primera vez que crea la celda
  (`ActionButtonsCell` guarda los callbacks con el id embebido). JUCE
  `TableListBox` RECICLA los componentes de celda al hacer scroll o al cambiar el
  filtro de categoría / idioma: la celda visible en la fila de stems conserva el
  callback de la acción que ocupaba esa posición antes. Resultado: "Aprender"
  arranca el learn de otra acción (o de una fila fuera del filtro), y la fila
  visible nunca muestra "Cancelar". Afecta a TODAS las filas que entren en
  pantalla por scroll, no solo a stems.
- La cadena learn→captura→persistencia→dispatch (`pad_stems_active_*` →
  `toggleStemsMaster()`) está intacta; no se toca.

## Cambios
### [MODIFY] src/ui/MidiMappingTableComponent.cpp
- `ActionButtonsCell`: añadir `setCallbacks(onLearn, onClear)` que reasigna los
  dos `std::function` (los `DjButton` y su estado visual se conservan).
- `refreshComponentForCell`: al REUTILIZAR una celda existente, llamar
  SIEMPRE `setCallbacks` con lambdas frescas para el `actId` de la fila actual
  (además del `updateState(isLearningThis)` ya existente).

## Verificación
1. Build Release 0 errores / 0 warnings (-j 2); auto-relaunch + pgrep.
2. QA: Ajustes → MIDI → categoría "Stems" → "Aprender" en "Stems ON/OFF (Deck 1)"
   → la fila pasa a "Cancelar" / "Mueve un botón..." → apretar tecla del
   controlador → se asigna y la tecla alterna stems.
3. QA de regresión: con la tabla en "Todas las Categorías", hacer scroll hasta
   stems y aprender → el learn corresponde a la fila visible (no a otra).

---

# P88 — Cinco fixes del modo USB (biblioteca USB)

## Diagnóstico
1. **Sidebar no redimensionable**: UsbLibraryView tiene `sidebarW = 210` clavado en
   `paint()`/`resized()`; nunca se adoptó el arrastre de P83 de la biblioteca local.
2. **Ordenamiento inexistente**: la tabla USB nunca implementa `sortOrderChanged`;
   los headers son clickeables pero no ordenan nada.
3. **Scroll no se resetea**: al cambiar de carpeta/drive, `filterTracks()` no
   reposiciona el viewport; la tabla queda donde estaba el scroll anterior.
4. **Controladora muda en USB**: `LibraryComponent::navigateBrowser/handleBrowseClick/
   loadSelectedTrack` solo rutean Local y YouTube (`LibraryMode::USB` cae al default
   que navega la tabla local OCULTA). La vista USB no expone selección/carga por MIDI.
5. **Botones Cargar con filas recicladas**: `UsbLibraryView::refreshComponentForCell`
   captura `rowNumber` solo al CREAR la celda (mismo defecto que P87); al hacer
   scroll el botón dispara con un índice viejo (fuera de rango → silencio, en
   rango → pista equivocada). El mismo patrón está en la columna CARGAR (10) de la
   biblioteca local. La protección Load Lock (P7, diálogo si la bandeja suena) es
   correcta y se conserva: local y USB quedan idénticas.

## Cambios
### [MODIFY] src/ui/UsbLibraryView.h / .cpp
- Miembro `usbSidebarWidth` (default 210, límites 140–420, persistido como
  `library.usbSidebarWidth` en settings.json igual que P83); divisor arrastrable
  en `mouseDrag`/`mouseDown`; `paint()`/`resized()` usan el miembro.
- `sortOrderChanged(newSortColumnId, forwards)` + `applySorting()` sobre
  `filteredUsbTracks`: Título/Artista `compareNatural`, BPM y Duración numéricos,
  Key por orden Camelot (igual criterio que la biblioteca local).
- Reset de scroll a la fila 0 al cambiar carpeta (`selectFolder`) y drive
  (`selectDrive`): `table.getViewport()->setViewPosition(0, 0)` tras
  `filterTracks()`.
- Soporte MIDI: `navigateTracks(delta)` (mueve selección en la tabla USB),
  `selectFolderByIndex(i)` (recorre "Todas las pistas" + carpetas), y
  `loadSelectedToDeck(deckIndex)` (carga la fila seleccionada).
- Fix celdas recicladas: `UsbLoadButtonsComponent::setCallbacks()` + reasignación
  con `rowNumber` actual en cada `refreshComponentForCell` (patrón P87).

### [MODIFY] src/ui/LibraryComponent.cpp
- `navigateBrowser/handleBrowseClick/loadSelectedTrack`: branch
  `currentMode == LibraryMode::USB && usbView != nullptr` que delega en la vista
  USB (misma lógica de foco carpeta↔tabla que Local/YouTube).
- Columna 10 (CARGAR) local: mismo fix de callbacks reasignados por refresh.

## Verificación
1. Build Release 0 errores / 0 warnings (-j 2); auto-relaunch + pgrep.
2. QA USB: arrastrar el borde del sidebar (ancho persiste al reiniciar); clic en
   headers Título/Artista/BPM/Key/Duración ordena asc/desc; cambiar de carpeta
   deja la tabla arriba; perilla del controlador navega filas, push alterna
   carpeta/tabla, load d1/d2 carga la pista seleccionada; botones 1/2 de fila
   cargan la pista correcta tras scroll, con y sin bandejas reproduciendo.

---

# P89 — Nombres truncados en el sidebar USB al expandirlo

## Diagnóstico
En `UsbLibraryView::refreshDrives` los botones tienen ancho FIJO (unidades 196 px,
carpetas 182 px) sin importar `usbSidebarWidth`: al agrandar el sidebar (P88) el
espacio extra queda vacío y los nombres largos ("Axel ssd / DJ / PACK VERANO DJ 202/")
siguen cortos con elipsis. Además los botones no tienen tooltip con el nombre completo.

## Cambios
### [MODIFY] src/ui/UsbLibraryView.h / .cpp
- Nuevo `layoutSidebarButtons()`: recalcula posiciones/anchos de `driveButtons` y
  `folderButtons` según `usbSidebarWidth` (unidades: ancho-14; carpetas: ancho-28,
  misma indentación actual). Llamado desde `resized()` (sigue al arrastre del grip
  en vivo) y al final de `refreshDrives()`.
- Tooltips con el nombre completo en unidades y carpetas.

## Verificación
1. Build Release 0 errores / 0 warnings (-j 2); auto-relaunch + pgrep.
2. QA: expandir el sidebar → los nombres ocupan el nuevo ancho; tooltip muestra
   la ruta completa; achicar también reacomoda.

---

# P90 — Sidebar USB: etiquetas sin prefijo del disco + árbol jerárquico (estilo Finder lista)

## Diagnóstico
- El prefijo "Axel ssd / ..." en cada carpeta viene de
  `AsyncFolderScanner::processAudioFile` (AsyncFolderScanner.cpp:141-159):
  `folder = baseFolderTag + " / " + subrutaRelativa`, donde `baseFolderTag` es el
  nombre de la raíz escaneada (el disco). El nombre del disco ya se muestra en el
  botón de unidad del sidebar → redundante en cada carpeta.
- `availableFolders` es una lista PLANA de strings `folder` completos; el sidebar
  los pinta todos al mismo nivel de indentación (x=18). No hay expandir/contraer.
- `TrackItem.folder` contiene la ruta relativa completa bajo la raíz escaneada,
  separada por " / " → se puede partir en componentes y construir un árbol real.
- Decisión del usuario (Paso 1): al seleccionar una carpeta se muestran sus pistas
  Y las de todas sus subcarpetas (acumulativo).

## Diseño
- El string `folder` completo (con prefijo del disco) queda como CLAVE canónica:
  lo usan `filterTracks`, `knownUsbPaths`-dedup, búsqueda y `TrackItem` sin cambios.
- Nuevo modelo en la vista USB: árbol de nodos derivado de `availableFolders`,
  etiqueta visible = ÚLTIMO componente del path (sin el prefijo del disco).
  Se recalcula al vuelo mientras llegan batches del escáner (onTracksDiscovered ya
  dispara refreshDrives vía filterTracks → se reconstruye el árbol barato).
- Nodos intermedios se crean aunque no tengan pistas directas (p.ej. "DJ" con solo
  subcarpetas dentro).
- Selección acumulativa: carpeta seleccionada ⇒ tabla incluye `t.folder == nodo` OR
  `t.folder.startsWith(nodo + " / ")`. "Todas las pistas" sigue mostrando todo.
- Chevrons: LucideIcons ya tiene ChevronRight (contraída) / ChevronDown (expandida).
- Estados de expansión se conservan entre refreshes del escáner (la reconstrucción
  del árbol reutiliza `expandedPaths` por ruta completa).

## Cambios
### [MODIFY] src/ui/UsbLibraryView.h
- `struct UsbFolderNode { juce::String fullPath; juce::String label; int depth;
  bool hasChildren; bool expanded; }` + `std::vector<UsbFolderNode> folderNodes;`
  (lista plana en orden DFS de nodos VISIBLES, lista para render) y
  `std::unordered_set<juce::String> expandedPaths;`.
- Métodos nuevos: `rebuildFolderTree()`, `visibleNodeCount()` y acceso interno;
  `layoutSidebarButtons()` pasa a posicionar filas del árbol con indent por depth.

### [MODIFY] src/ui/UsbLibraryView.cpp
- `rebuildFolderTree()`: parte cada `folder` de `availableFolders` en componentes
  (quitando el prefijo `nombreDelDisco / ` del drive seleccionado), arma nodos
  intermedios, aplica `expandedPaths` y produce la lista plana visible.
- `refreshDrives()`: reemplaza el bucle plano de `availableFolders` por render de
  `folderNodes`: por cada fila un botón-carpeta (icono Folder, label sin prefijo,
  indent 18 + depth*16) y si `hasChildren` un mini-boton chevron (12 px) a la
  izquierda que alterna expand/collapse (`expandedPaths` insert/erase +
  rebuildFolderTree + layout). Tooltip conserva la ruta COMPLETA (P89).
- `layoutSidebarButtons()`: recorre `folderNodes` visibles (indent por depth,
  chevron dentro de la fila) en vez de `folderButtons` plano.
- `filterTracks()`: matching acumulativo (`t.folder == selectedFolderName ||
  t.folder.startsWith(selectedFolderName + " / ")`); header conserva la ruta
  completa seleccionada.
- MIDI (P88): `browseNavigate`/`browsePush` operan sobre `folderNodes` visibles
  (índice 0 = "Todas las pistas", i+1 = folderNodes[i-1] en orden visible); push
  selecciona la carpeta apuntada. El conteo deja de usar `availableFolders.size()`.
- Chevrons no interfieren con navegación MIDI: push sobre carpeta con hijos NO
  expande (solo mouse), el foco/índice es sobre las filas visibles.

## Verificación
1. Build Release 0 errores / 0 warnings (-j 2); auto-relaunch + pgrep.
2. QA: sidebar muestra árbol jerárquico — "Axel ssd / DJ /PACK VERANO DJ 202/" se
   ve como "PACK VERANO DJ 202" dentro de "DJ", con chevron y subniveles colapsados.
   Expandir/contraer funciona por clic en el chevron; los estados persisten
   mientras el escáner sigue encontrando pistas.
3. QA: seleccionar carpeta padre muestra sus pistas + las de subcarpetas;
   seleccionar una hoja muestra solo sus pistas; "Todas las pistas" todo el disco.
4. QA MIDI: perilla navega por las filas VISIBLES del árbol (profundidades
   incluidas), push selecciona carpeta, load d1/d2 carga pista.
5. Regresión: búsqueda por texto sigue funcionando, orden por columnas intacto,
   scroll resetea al cambiar carpeta, unidades manuales (custom) también arman árbol.

---

# P91 — Panel de Automix disponible también en modo USB

## Diagnóstico
- `LibraryComponent::setLibraryMode` oculta el panel Automix (header, Comenzar,
  Inteligente, vaciar, título COLA, AutomixQueueView) fuera de Local
  (`setVisible(isLocal)`), y `resized()` en modo USB le entrega TODO el ancho a
  `usbView` con return temprano — el panel derecho (250 px) desaparece.
- El arrastre desde la tabla USB ya produce el mismo formato que el local (rutas
  separadas por "\\n") y `handleAutomixDropTracks` tiene fallback que construye
  TrackItem desde cualquier archivo local válido leyendo metadata real → el
  drag&drop funciona apenas el panel sea visible; solo falta que busque primero en
  las pistas USB escaneadas para conservar BPM/Key/duración ya analizados.
- El motor de automix carga por archivo (onLoadTrack), compatible con rutas USB.

## Cambios
### [MODIFY] src/ui/LibraryComponent.h
- Helper privado `bool automixPanelVisible() const` (Local o USB).
- Método privado `void layoutAutomixPanel(juce::Rectangle<int> panelArea)`.

### [MODIFY] src/ui/LibraryComponent.cpp
- `setLibraryMode`: visibilidad de los 6 widgets del panel con
  `automixPanelVisible()` en lugar de `isLocal`.
- `resized()`: extraer el layout del panel (líneas del bloque 3) a
  `layoutAutomixPanel()`; en Local se pasa `area.removeFromRight(250)` como hoy y
  en USB se reserva el mismo 250 px derecho antes de dar el resto a `usbView`.
- `handleAutomixDropTracks`: paso previo al fallback — buscar el path en
  `usbView->getAllTracks()` para conservar metadata escaneada (BPM/Key/duración).
- `clearQueueBtn.setVisible(...)` en todos los call sites (add/clear/update):
  gate con `automixPanelVisible()` para que nunca flote en modos YT/AI/SC.

## Verificación
1. Build Release 0 errores / 0 warnings (-j 2); auto-relaunch + pgrep.
2. QA: entrar al modo USB → panel Automix visible a la derecha (Comenzar,
   Inteligente, COLA); arrastrar pista USB a la cola → entra con metadata
   (BPM/Key correctos); Comenzar Automix mezcla pistas USB; vaciar cola funciona.
3. QA de regresión: modo Local intacto; YT/AI/SoundCloud siguen SIN panel (sin
   botones flotantes); navegación MIDI USB (P88) sigue operativa con el ancho
   reducido de la tabla.

---

# P92 — Panel Automix: borde izquierdo arrastrable + pestaña ocultar/mostrar

## Decisiones del usuario (Paso 1)
- Pestaña toggle con chevron + borde arrastrable para ajustar el ancho.
- Al ocultar queda una pestaña angosta visible para volver a mostrarlo.
- Aplica en Local y USB (el panel existe en ambos).

## Diseño
- `automixPanelWidth` (default 250, límites 180–420) y `automixPanelHidden`
  (default false), persistidos en settings.json como
  `library.automixPanelWidth` / `library.automixPanelHidden` (mismo patrón P83).
- Grip del borde izquierdo del panel (patrón TreeEdgeGrip/EdgeGrip): arrastre
  redimensiona el panel en vivo; si el arrastre pasa el mínimo (<160) colapsa y
  oculta; al soltar persiste ancho + estado.
- Pestaña de 20 px con chevron (DjButton): panel visible → chevron ">" (clic
  oculta); oculto → pestaña al borde derecho con chevron "<" (clic muestra).
- Widgets del panel centralizados: `updateAutomixPanelWidgets()` reemplaza los
  `clearQueueBtn.setVisible(...)` dispersos (add/clear/delete/running/etc.) y
  considera modo (Local/USB) + estado oculto + cola vacía.

## Cambios
### [MODIFY] src/ui/LibraryComponent.h
- Clase anidada `AutomixEdgeGrip` (copia del patrón EdgeGrip), miembros
  `automixEdgeGrip`, `automixToggleBtn`, `automixPanelWidth`, `automixPanelHidden`,
  métodos `updateAutomixPanelWidgets()`, `toggleAutomixPanel()`,
  `saveAutomixPanelSetting()`.

### [MODIFY] src/ui/LibraryComponent.cpp
- Helpers settings (lectura/escritura de las dos propiedades nuevas).
- Constructor: leer settings, armar grip (drag) y pestaña (toggle), addAndMakeVisible.
- `resized()`: panel = `automixPanelHidden ? 0 : automixPanelWidth` en Local y USB;
  grip/pestaña posicionados en el borde; pestaña al borde derecho si oculto;
  `automixDropArea` vacío cuando oculto.
- `paint()`: línea vertical derecha usa el ancho real del panel (no 250 fijo) y no
  se dibuja si el panel está oculto.
- `itemDropped`: zona de drop solo si panel visible y no oculto (ancho real).
- `setLibraryMode` y métodos de cola: delegar visibilidad a
  `updateAutomixPanelWidgets()`.

## Verificación
1. Build Release 0 errores / 0 warnings (-j 2); auto-relaunch + pgrep.
2. QA Local y USB: pestaña oculta/muestra el panel; grip ajusta el ancho en vivo y
   persiste al reiniciar; arrastrar al mínimo oculta; drop zone solo con panel visible.
3. QA de regresión: Local sin cambios visibles; USB mantiene tabla + árbol (P88–P91);
   cola/vaciar/comenzar siguen operativos; YT/AI/SC sin panel ni pestaña.

---

# P93 — Loop de golpes del sampler sincronizado con las bandejas

```yaml
request_feedback: true
user_facing: true
status: implemented_offline_verified_native_qa_pending
```

## Objetivo y decisiones confirmadas (2026-12-03)
- Sincronizar golpes sueltos (kick, clap, hi-hat), no estirar loops completos.
- Pads 1–4 toman tempo de la bandeja 1; pads 5–8, de la bandeja 2.
- Intervalo de repetición elegible por pad.
- Al pausar la bandeja, el sampler continúa al último BPM válido; al reanudar,
  vuelve a alinearse con la canción.
- C++20 / JUCE 8: conservar el timbre y la velocidad original de cada golpe;
  sincronizar los disparos, no remuestrear ni aplicar time-stretch.

## Comportamiento propuesto para aprobación
- El modo «Reproducir en bucle» pasa a ser «Loop sincronizado»; desactivado,
  el pad mantiene el disparo único inmediato actual, también desde MIDI.
- Menú contextual por pad: intervalo de 1/2, 1, 2 o 4 beats; predeterminado 1.
  A 120 BPM, un kick a 1 beat se dispara cada 500 ms; a 1/2 beat, cada 250 ms.
- Con la bandeja reproduciendo, el primer golpe espera al siguiente beat de su
  grid. Los siguientes se separan por el intervalo elegido. No se promete detectar
  el primer tiempo del compás: 4 beats es un intervalo, no detección de compases.
- Cambios de tempo se siguen en vivo. Pausar no detiene ni congela el reloj del
  sampler; reanudar o saltar en la canción realinea en una frontera musical sin
  producir dobles golpes. Cambiar el intervalo entra en la siguiente frontera.
- Si la bandeja todavía no proporcionó un BPM válido, el loop queda en espera
  hasta tenerlo, con indicación visible; no inventar un tempo. Si ya lo proporcionó,
  conservarlo cuando se pause o descargue la pista.
- Cada golpe se reproduce una vez, con silencio hasta el próximo disparo si es
  corto. Si dura más que el intervalo, el nuevo golpe sustituye al anterior con
  transición breve anticlic, sin acumular voces indefinidamente.
- STOP cancela también disparos pendientes; desactivar loop deja terminar el
  golpe actual sin agendar otro. Recargar/descargar limpia el estado del pad.
- La asignación a bandeja es SOLO de reloj: el audio continúa al master
  post-crossfader como hoy, sin modificar EQ, faders ni rutas de salida.
- Sin persistencia de pads, nuevos mapeos MIDI, secuenciador ni loops completos.

## Cambios propuestos
### [MODIFY] src/audio/SamplerBank.h / .cpp
- Configuración atómica de intervalo por pad y solicitudes de disparo/parada;
  el hilo de audio es dueño de cursores y estado de programación de golpes.
- Dos relojes musicales, uno por bandeja, y estado fijo por pad para cuantización
  y transición anticlic. Mantener el reloj al último tempo durante la pausa.
- Recibir contexto de transporte por bloque (tempo, posición musical y validez).
  Agendar eventos dentro del bloque con precisión de muestra y acumulación
  fraccional para evitar deriva a BPM no enteros; no usar timers de UI.
- No repetir por longitud de archivo en modo sincronizado. Procesar de forma
  coherente silencio entre golpes, volumen cero, muestras cortas y STOP.
- Cero asignaciones dinámicas, esperas o locks nuevos en el callback; memoria
  necesaria preparada fuera del hilo de audio.

### [MODIFY] src/audio/AudioEngine.h / .cpp
- Conservar el último serial de seek consumido por el sampler para detectar
  también saltos pequeños aplicados dentro del render del bloque.
- Capturar contexto de ambas bandejas correspondiente al inicio del bloque de
  audio y entregarlo al sampler. No usar la fase final del bloque como inicial.
- Derivar tempo/fase del transporte real y del grid existentes; comprobar pitch,
  pitch bend y Key Lock para no confundir BPM nominal con avance de reproducción.
- Mantener ubicación de mezcla del sampler, grabación y demás DSP intactos.

### [MODIFY] src/ui/SamplerPanelComponent.h / .cpp
- Reutilizar menú contextual y DjButton: toggle «Loop sincronizado» y submenú
  de intervalo, con traducciones ES/EN y selección marcada.
- Indicar bandeja e intervalo en el pad/tooltip sin rediseñar el panel;
  mostrar espera si falta tempo y actualizar el indicador al obtenerlo.
- Conservar carga, volumen, STOP y disparo desde mouse/MIDI existentes.

### [MODIFY] walkthrough.md
- Tras implementar y verificar, registrar resultados reales y limitaciones,
  sin sobrescribir el trabajo local previo de P86–P92.

## Verificación prevista
1. Prueba offline con impulsos sintéticos: pads 1 y 5 siguen relojes distintos
   (120/90 BPM); comprobar intervalos 1/2, 1, 2 y 4 beats, primer golpe cuantizado
   y BPM fraccionales durante varios minutos sin deriva acumulativa.
2. Probar varios tamaños de bloque y tasas de 44,1/48 kHz; silencio/volumen cero,
   samples más cortos y más largos que el intervalo, cambio de tempo/intervalo,
   pausa prolongada, reanudación, seek, BPM desconocido y descarga de bandeja.
3. Regresión: one-shot inmediato, MIDI, retrigger, STOP sin disparos residuales,
   toggle off, recarga de pad y mezcla/grabación post-crossfader intactas.
4. Compilar con `cmake --build build`; objetivo 0 errores y 0 warnings. Informar
   por separado cualquier warning preexistente, sin declararlo inexistente.
5. Tras build correcto, relanzar la app según AGENTS.md y verificar el proceso.
6. QA en la aplicación nativa: cargar un kick, seleccionar loop a 1 beat en pad 1,
   reproducir bandeja 1 a 120 BPM, comprobar alineación, cambiar pitch, pausar y
   reanudar. Repetir pad 5 con otro tempo; comprobar menú, intervalos y STOP.
   Distinguir mediciones offline de comprobación auditiva; indicar expresamente
   cualquier prueba de interfaz/audio que no se haya podido realizar.

## Autorización
Aprobado explícitamente por el usuario en el chat con «procede» el 2026-12-03.
Build local configurado en Release: relanzar el bundle Release recién compilado,
no el bundle Debug de las instrucciones genéricas.

---

# P94 — Stems de fábrica en las build oficiales (bloqueo previo al tag v1.5.0)

```yaml
request_feedback: true
user_facing: true
status: implemented_offline_verified_user_qa_approved
```

## Objetivo y contexto
Los paquetes oficiales no incluyen ningún modelo de stems (`assets/models/*.onnx` está
gitignoreado, así que el runner nunca lo tiene, y cada instalador copia listas explícitas de
archivos). P77 resolvió el 4-stem con un botón de descarga en Ajustes, pero el modo Rápido
(2 stems) —el **default**— queda en las build oficiales sin modelo y sin vía de recuperación:
`TwoStemEngine::modelFile()` devuelve vacío e `init()` reporta «modelo 2-stem no incluido en
esta build» (:344-350). Es el mismo requisito que ya motivó P77: los stems tienen que
funcionar sin que el usuario corra comandos ni busque archivos.

Decisión del usuario (2026-12-03): **opción B** — empaquetar el modelo 2-stem (33 MB) en las
build oficiales y que el 4-stem (171 MB) se auto-descargue al elegir Modo Completo. Coste
aceptado: DMG 31→~62 MB, Setup 9→~42 MB, .deb 45→~76 MB, AppImage 68→~99 MB.

## Cambios propuestos

### 1. CI: bajar el modelo 2-stem antes de configurar (`release.yml`)
- Nuevo paso «Fetch bundled 2-stem model» en los tres jobs (macOS, Windows, Linux) **antes**
  de `Configure CMake`: `curl` desde
  `https://github.com/axel-molina/DiscNativePro/releases/download/models-v1/uvr_mdxnet_voc_ft_fp16.onnx`
  a `assets/models/`. Debe correr antes del configure porque los bloques
  `if (EXISTS "${STEMS2_MODEL}")` de `CMakeLists.txt:419-455` se evalúan en configure.
- Guarda de regresión igual que la de las DLL de ONNX: abortar el job si el archivo no queda
  con ~33 MB, para no publicar nunca un paquete «sin stems» en silencio.
- `build-linux.yml` / `build-windows.yml` (builds por push a main) no se tocan: siguen sin
  modelo y servían solo como smoke test.

### 2. Que el modelo llegue al layout instalado
- **macOS**: nada. El `.zip` y el DMG copian el `.app` completo y CMake ya mete el modelo en
  `Contents/Resources/models/`.
- **Windows**: el paso Inno copia solo archivos explícitos a `dist\`; añadir
  `dist\models\uvr_mdxnet_voc_ft_fp16.onnx` (+ sumarlo al array `$required` de la guarda) y
  en `installer/windows/installer.iss` una línea `Source: "..\..\dist\models\...onnx";
  DestDir: "{app}\models"`. `TwoStemEngine::modelFile()` ya busca `<exe>/models/` (:79-81).
- **MSIX**: copiar a `msix\models\` en el staging; `makeappx` empaqueta el directorio completo.
- **Linux**: en el paso `.tar.gz`, copiar el `models/` que deja CMake dentro de `dist/`.
- **`.deb`**: `install(FILES "${STEMS2_MODEL}" DESTINATION share/DiscNativePro/models)` en el
  bloque UNIX-NOT-APPLE de `CMakeLists.txt` (el binario vive en `/usr/bin`, así que
  `<exe>/models` no es una ruta válida ahí).
- **AppImage**: `installer/linux/build-appimage.sh` copia el exe a `$APPDIR/usr/bin/`; añadir
  el modelo a `$APPDIR/usr/share/DiscNativePro/models/`.
- **`TwoStemEngine::modelFile()`**: dos candidatos nuevos después de `<exe>/models` y antes de
  app-support — `<exe>/../share/DiscNativePro/models/<name>` (AppImage montado) y
  `/usr/share/DiscNativePro/models/<name>` (`.deb`). Solo se busca si los anteriores fallan,
  así no cambia nada en macOS/Windows.

### 3. Runtime: auto-descarga del 4-stem y fallback del 2-stem
- `StemSeparationService::downloadModelIfMissingAsync(url, nombreArchivo, minBytes, onComplete)`:
  hoy el nombre está fijado a `"htdemucs_fp32.onnx"` (:104) y el umbral a `> 100 MB` (:115 y
  :162), que rechazaría un archivo de 33 MB. El destino sigue siendo el mismo directorio de
  app-support que ya buscan ambos motores.
- `static void resetModelAvailabilityCache()` → pone `modelAvailable` en 0 para que
  `isModelAvailable()` (:73-82) reevalúe tras una descarga en vez de devolver el negativo
  cacheado en el arranque.
- Extraer el cuerpo del click del botón 4-stem a un método reutilizable
  `startStemsModelDownload()` y llamarlo también desde `stemsModeCombo.onChange` (:575-580)
  cuando el usuario elige **Completo** y falta el modelo: avisa del tamaño, descarga en
  background y refresca `stemsStatusDescLabel`. Sin弹窗 bloqueante ni reinicio.
- Nuevo `DjButton stems2DownloadBtn` junto al de 4-stem (`SettingsModalComponent.h:110`) con el
  mismo estilo y flujo, visible solo si `!TwoStemEngine::isModelAvailable()`: cubre una build
  local sin `assets/models/` o un paquete al que el paso de CI le falló.
  Visibilidad aplicada en los tres sitios actuales (:562, `refreshLanguage()` :865, sección por
  pestaña :2841 respetando `isGeneral`) + entrada en el índice del buscador (:1956).
- `stemsStatusDescription()` (:24-32): informar por separado motor 2-stem y 4-stem y dónde se
  consigue cada uno.

### 4. Operación externa
- `gh release upload models-v1 assets/models/uvr_mdxnet_voc_ft_fp16.onnx` (33,400,054 bytes) y
  verificar que la URL pública responde: de ella dependen tanto el paso de CI como el botón.

### 5. Docs
- README y manual: las build oficiales traen el modelo 2-stem empaquetado; el 4-stem se baja
  solo al elegir Modo Completo (o con el botón de Ajustes → Stems). Sustituye el texto actual,
  que dice que ningún modelo viaja empaquetado.

## Verificación prevista
1. `cmake --build build -j 2` (Release) con 0 errores; reportar aparte el warning preexistente
   del linker de libonnxruntime (14.0 vs 13.3), sin declararlo inexistente.
2. Simular el paso de CI: borrar `assets/models/uvr_mdxnet_voc_ft_fp16.onnx`, descargarlo de
   `models-v1` y comprobar que el tamaño coincide y que `cmake -B build` vuelve a imprimir
   «Bundling 2-stem model» y deja el archivo en `Contents/Resources/models/`.
3. Probar la auto-descarga del 4-stem moviendo el modelo local a un backup: elegir Modo Completo
   debe escribir `~/Library/Application Support/DiscNativePro/models/htdemucs_fp32.onnx` con
   171 MB, poner el estado en «listo» y ocultar el botón sin reiniciar.
4. Probar el botón 2-stem con el modelo ausente: descarga los 33 MB a app-support y
   `TwoStemEngine::isModelAvailable()` pasa a true sin reiniciar (init es perezoso por pista).
5. Regresión macOS: con ambos modelos presentes, la app no muestra botones y la fila STEMS
   aparece al cargar una pista.
6. El `.deb`/AppImage/Setup no se pueden probar localmente en macOS; se verifica leyendo el log
   del run de CI de v1.5.0 (tamaños de asset y presencia de `models/` en el staging).
   Distinguir explícitamente lo verificado de lo que queda pendiente de CI.
7. Relanzar el bundle Release según AGENTS.md y QA del usuario antes del tag.
8. Tag `v1.5.0` solo después del QA: commit del batch, push de la rama, fast-forward de `main`
   sin cambiar de rama (hay otros agentes compilando en este working tree) y push del tag para
   disparar *Release Binaries*.

## Autorización
El alcance anterior fue aprobado el 2026-12-03 con la selección «Bundler 2-stem,
4-stem se auto-descarga». La revisión siguiente sustituye esa distribución y su
verificación; requiere aprobación explícita antes de modificar código o CI.

## Revisión — ambos modelos incluidos (2026-12-03)

### Objetivo
El usuario aclaró «aunque pese más la app no importa». Empaquetar tanto
`uvr_mdxnet_voc_ft_fp16.onnx` (33.400.054 bytes) como `htdemucs_fp32.onnx`
(171.373.582 bytes): 204.773.636 bytes sin comprimir en total. El tamaño final de
cada instalador se medirá, no se deduce sumando tamaños comprimidos.
Ambos modos deben poder separar canciones locales desde el primer inicio sin
internet ni descargas adicionales. Tener archivos presentes no demuestra por sí
solo que la inferencia funcione: verificar también separación de audio real.

### Cambios que sustituyen la propuesta anterior
- [MODIFY] `.github/workflows/release.yml`: obtener ambos modelos desde el release
  `models-v1` antes de configurar cada plataforma; verificar tamaño exacto y
  SHA-256 contra los archivos locales conocidos. Abortar si falta o falla alguno.
  Verificar ambos en el bundle macOS y copiarlos explícitamente al staging de
  Inno, MSIX y tar.gz. No publicar instaladores oficiales con un modelo ausente.
- [MODIFY] `installer/windows/installer.iss`: instalar también htdemucs en
  `{app}/models`, manteniendo el modelo 2-stem ya agregado.
- [MODIFY] `CMakeLists.txt`: instalar ambos modelos en
  `share/DiscNativePro/models` para el paquete .deb. Conservar el bundling de
  macOS/Windows/Linux existente y añadir una validación requerida por el build
  oficial para que el paquete no omita modelos silenciosamente.
- [MODIFY] `installer/linux/build-appimage.sh`: incluir ambos modelos en
  `usr/share/DiscNativePro/models`; el empaquetado oficial falla si falta alguno.
  Mantener explícita la distinción con los builds de desarrollo/smoke sin modelos.
- [MODIFY] `src/services/OnnxStemEngine.cpp`: agregar bajo `JUCE_LINUX` la búsqueda
  `<exe>/../share/DiscNativePro/models/htdemucs_fp32.onnx`, igual que la ruta
  agregada a TwoStemEngine. Cubre .deb y AppImage sin alterar macOS/Windows.
- [MODIFY] `src/ui/SettingsModalComponent.cpp`: describir ambos modelos incluidos
  y mostrar descargas solamente como recuperación cuando falte un archivo.
  Con ambos presentes, elegir Completo no inicia ninguna descarga.
- [MODIFY] `README.md`, `docs/manual_usuario.md`: sustituir «4-stem se descarga»
  por ambos modelos incluidos en los releases oficiales desde 1.5.0; conservar
  la explicación de recuperación para instalaciones incompletas/builds propias.
- [MODIFY] `walkthrough.md`: registrar esta revisión y comprobaciones reales,
  diferenciando presencia de modelos, inferencia, QA nativa y CI pendiente.
- Sin nuevas subidas de modelos ni edición de la web: ambos modelos ya están en
  `models-v1`; la web sigue requiriendo aprobación separada.

### Verificación de la revisión
1. Descargar a una carpeta temporal y comparar SHA-256 con los modelos locales;
   no borrar ni mover originales o modelos del bundle para esta prueba.
2. Validar sintaxis del workflow/scripts y comprobar que cada staging oficial
   exige los dos archivos, no solo que el paso de descarga termina correctamente.
3. Compilar con `cmake --build build -j 2` en Release, informar errores y warnings
   reales, y verificar ambos modelos en el bundle con tamaños y hashes correctos.
4. Relanzar inmediatamente el bundle Release y confirmar el nuevo proceso.
   Dejar la app completa para el usuario, sin retirar modelos para el QA.
5. QA offline: cargar una canción local no separada previamente; comprobar voz e
   instrumental en Rápido y, tras precálculo, voz/batería/bajo/otros en Completo.
   Verificar ausencia de descargas y de botones de modelos faltantes. Si la GUI
   no puede automatizarse, declarar esta limitación y esperar prueba del usuario.
6. Comprobar los paquetes finales y pruebas nativas de Windows/Linux en sus
   entornos; un log de copia o un tamaño mayor no prueba la separación de audio.
7. Mantener v1.5.0 sin tag hasta completar el QA local acordado. La aprobación de
   este cambio no equivale a afirmar que CI o QA multiplataforma ya pasaron.

### Aprobación de la revisión
Aprobado explícitamente el 2026-12-03: «si, incluiremos ambos modelos en todos los
instals, procede». La confirmación previa «ya funciona» corresponde al QA local
realizado por el usuario; no se atribuye a plataformas o modos no especificados.

### Resultado de implementación y comprobaciones locales
Implementado. Ambos modelos descargados y verificados por SHA-256, incluidos en
el bundle y en el ZIP local de prueba. Diez escenarios de la guarda CMake y la
sintaxis YAML/Bash pasaron. Build Release estricto y relanzamiento correctos;
persiste el aviso preexistente de enlace ONNX/macOS, sin errores de compilación.
Ambos motores C++ pasaron inferencia con audio sintético y red bloqueada (2-stem
con CoreML y 4-stem CPU). Evidencia y límites en `walkthrough.md`, revisión P94.
El usuario confirmó el QA local el 2026-12-03: «ya esta validado, funciona bien
todo». Se cierra el gate local para publicar v1.5.0. CI y QA nativa Windows/Linux
se comprobarán en sus entornos; la confirmación no se atribuye a esas plataformas.
La web sigue sin cambios, pendiente de aprobación separada.

---

# ffmpeg en Linux — instalación nativa y detección fiable (2026-12-05)

```yaml
request_feedback: true
user_facing: true
status: implemented_native_linux_and_ui_qa_pending
```

## Objetivo y alcance

Corregir el botón «Instalar ffmpeg» para Linux x86_64 en DiscNativePro
(C++20 / JUCE 8), con descarga verificada y sin privilegios de administrador.
Reutilizar una instalación válida y no mostrar «ffmpeg listo» por la mera
presencia de un archivo. Actualizar únicamente la documentación afectada.

La autorización «dale prepara eso» permite preparar este plan, no ejecutar los
cambios. Estado del workspace al prepararlo: rama
`axel-molina/hotfix-long-track-freeze`; no cambiar de rama, tocar los archivos
locales no rastreados ni sobrescribir trabajo del hotfix.

## Evidencia y límites del diagnóstico

- `src/services/FfmpegLocator.cpp:6-17,47-71`: ruta con «Application Support» en
  todas las plataformas, descarga de evermeet/macOS sin rama Linux y aceptación
  por existencia/permisos de escritura/tamaño, sin ejecutar el binario.
- `src/ui/SettingsModalComponent.cpp:1632-1643,1822-1840`: el badge depende de
  esa detección; el callback de instalación captura `this` durante una tarea
  asíncrona y necesita proteger el cierre del modal al modificar este flujo.
- `src/services/YouTubeAudioDownloader.cpp:450-461`: descarga AAC/M4A mediante
  yt-dlp sin una conversión explícita por ffmpeg. Este plan NO resuelve ni da por
  resuelto el reporte original de YouTube en Linux: falta reproducir el error
  concreto (versión, distribución, paquete y mensaje/log) para diagnosticarlo.
- `src/audio/BroadcastService.cpp:316-335`: ffmpeg codifica AAC y entrega FLV
  por RTMP/RTMPS. `src/audio/Mp3Exporter.cpp` usa LAME integrado: la exportación
  MP3 no depende de ffmpeg; corregir el tooltip que todavía afirma lo contrario.
- Linux oficial es x86_64 sobre Ubuntu 24.04/glibc 2.39. No se encontró un
  framework de pruebas propio; CI compila/empaqueta, no prueba esta instalación.

## Distribución Linux propuesta

Usar el build estático **LGPL, no shared**, de FFmpeg-Builds (repositorio al que
redirige BtbN/FFmpeg-Builds). El transporte actual necesita AAC, FLV y RTMP/RTMPS,
no x264/x265; comprobar estas capacidades antes de aceptar el paquete.

Metadatos consultados en GitHub, sin descargar ni ejecutar el binario:

- Release mensual: `autobuild-2026-11-30-12-45`.
- Asset: `ffmpeg-n8.1.3-1018-g945159fc5b-linux64-lgpl-8.1.tar.xz`.
- URL: https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/download/autobuild-2026-11-30-12-45/ffmpeg-n8.1.3-1018-g945159fc5b-linux64-lgpl-8.1.tar.xz
- SHA-256 publicado: `254dbd9798cfd2248168239121a3385f06c6d41919051ebe11a5317c2ac2af5e`.
- Tamaño publicado: 56.481.012 bytes (unos 54 MiB).
- Requisitos upstream declarados: glibc >= 2.28, kernel >= 4.18.

Fijar URL y hash juntos; no usar `latest` ni descargar silenciosamente otra
versión si falla la comprobación. El proveedor conserva builds mensuales dos
años y diarios catorce días: la URL mensual evita la caducidad inmediata, pero
no es una garantía permanente. Si desaparece, informar el fallo y ofrecer la
instalación del sistema; actualizar el pin en un cambio posterior revisado.
Conservar los avisos de licencia y procedencia del paquete. Sin redistribuir
assets ni modificar releases externos en este trabajo.

## Cambios propuestos

### [MODIFY] `src/services/FfmpegLocator.h` y `.cpp`

1. Separar las ramas de plataforma: Linux nunca descarga evermeet. Mantener la
   instalación macOS y no incorporar un instalador Windows en este alcance.
2. En Linux guardar en `userApplicationDataDirectory/DiscNativePro/bin/ffmpeg`,
   coherente con el directorio de yt-dlp. No instalar en `/usr/bin` ni usar sudo.
3. Buscar candidatos en el directorio de la app y PATH. Ignorar archivos
   incompatibles, no ejecutables o corruptos; un Mach-O antiguo no debe ocultar
   un ffmpeg válido del sistema. No borrar automáticamente archivos heredados.
4. Separar búsqueda y validación: `ffmpeg -version`, salida esperada y código
   cero con timeout acotado. Ejecutar las comprobaciones en un hilo de trabajo,
   nunca en el callback de audio ni bloqueando el hilo de mensajes; al fallar un
   candidato, comprobar el siguiente. Un archivo escribible no prueba validez.
5. Descargar por HTTPS con las capacidades existentes de JUCE, en un directorio
   temporal privado de la app; comprobar respuesta, límites de tiempo y SHA-256
   antes de extraer o ejecutar. No introducir una dependencia del CLI `curl`.
6. Para `.tar.xz`, comprobar `tar`, `xz` y `sha256sum`; no están garantizados
   por el paquete actual. Si faltan, informar cómo instalarlos (`tar`, `xz-utils`,
   `coreutils` en Debian/Ubuntu), sin ejecutar un gestor de paquetes automáticamente.
7. Invocar procesos mediante argumentos separados, no comandos interpolados de
   shell. Tras verificar el hash, inspeccionar el índice y extraer solo el
   ejecutable esperado y avisos de licencia, sin rutas absolutas, escapes `..`
   ni enlaces que salgan del staging. Permitir solo Linux x86_64 en esta descarga;
   en otras arquitecturas reutilizar el ffmpeg del sistema o explicar el límite.
8. Dar permiso de ejecución al usuario sobre el archivo verificado en staging,
   validar el ejecutable y las capacidades AAC/FLV/RTMP/RTMPS, y publicar mediante
   reemplazo seguro en el mismo filesystem. No sustituir una instalación válida
   antes de validar la nueva.
   Limpiar solo temporales propios, también ante error/timeout.
9. Devolver a la UI un resultado con el motivo del fallo (red, integridad,
   extracción, permisos o ejecución), no solamente un booleano. Detener los
   procesos propios que excedan su timeout; no dejar una instalación parcial.

### [MODIFY] `CMakeLists.txt`

- Habilitar `JUCE_USE_CURL=1` solo en Linux y el enlace `NEEDS_CURL` de JUCE
  para permitir HTTPS; no modificar CI ni las dependencias ya declaradas.

### [MODIFY] `src/ui/SettingsModalComponent.h` y `.cpp`

- Adaptar instalación y comprobación de estado al resultado del servicio,
  fuera del hilo de mensajes; no lanzar comprobaciones simultáneas del modal.
- Mostrar «Comprobando», «Descargando», «Listo» o un error concreto. «Listo»
  requiere validación real; ante fallo, dejar disponible el reintento.
- Proteger el retorno al modal con `Component::SafePointer`: cerrar Ajustes
  durante la descarga no debe causar acceso a memoria liberada.
- Corregir el tooltip ES/EN del botón: ffmpeg sirve a la emisión RTMP/RTMPS,
  no a la exportación MP3 ni a la extracción de YouTube de este flujo.

### [MODIFY] `README.md` y `docs/manual_usuario.md`

- Documentar el botón para Linux x86_64, descarga bajo demanda, tamaño aproximado,
  ruta de usuario, requisitos `tar`/`xz`/`sha256sum` y reutilización del ffmpeg del sistema.
- Indicar `sudo apt install ffmpeg` como alternativa manual en Debian/Ubuntu;
  no generalizar ese comando a todas las distribuciones.
- Distinguir yt-dlp (audio de YouTube), WebKitGTK/GStreamer (vídeo embebido),
  ffmpeg (RTMP/RTMPS) y LAME integrado (MP3). No afirmar descarga automática
  funcional en plataformas que no hayan sido implementadas y probadas.
- No anunciar un número de versión ni publicación hasta cerrar las pruebas.

### [MODIFY] `walkthrough.md` al ejecutar

Registrar cambios y resultados reales, separando comprobaciones macOS, Linux,
AppImage y QA pendiente. Sin cambios a CI, empaquetadores, web, motor de audio,
YouTubeAudioDownloader ni BroadcastService; sin commit, push o tag automático.

## Verificación paso a paso

1. Revisar el diff y comprobar que el cambio queda limitado a los archivos
   anteriores. Preparar un harness temporal sobre el código real, sin añadir
   un framework ni modificar CI para este arreglo.
2. Casos de instalación con HOME/datos temporales: ffmpeg válido del sistema;
   instalación nueva; segunda ejecución idempotente; Mach-O heredado; binario
   truncado o sin permiso; rutas con espacios; destino no escribible; falta de
   tar/xz; arquitectura no soportada; red caída/404; hash incorrecto;
   extracción fallida; timeout. No alterar la instalación ni datos del usuario.
3. En cada fallo: no marcar «Listo», conservar la instalación válida y comprobar
   limpieza de temporales. Nunca ejecutar contenido cuyo hash no coincida.
4. Linux x86_64 nativo, Ubuntu 24.04: descargar/validar el asset fijado, ejecutar
   `ffmpeg -version`, comprobar AAC/FLV/RTMP/RTMPS y generar un FLV AAC con audio
   sintético local. Probar RTMP/RTMPS contra un receptor local de prueba, sin
   usar cuentas, claves ni destinos de emisión reales.
5. Repetir desde `.deb` y AppImage real; inspeccionar el entorno efectivo del
   launcher y comprobar que `tar`, `xz` y ffmpeg arrancan con sus bibliotecas.
   No cambiar variables globales ni desactivar aislamiento como workaround.
6. QA nativa del modal: instalación, error/reintento, cierre durante descarga,
   estado correcto al reabrir y ausencia de congelamientos. Verificar en macOS
   que Homebrew/bundle/instalación existente y la emisión no retrocedan.
7. Compilar `/opt/homebrew/bin/cmake --build build --config Release -j 2` y
   revisar errores y warnings completos; objetivo cero nuevos. Informar cualquier
   aviso preexistente, sin presentar el build como cero warnings si no lo es.
   Tras éxito, relanzar el bundle Release recién compilado y confirmar el proceso.
8. Esta máquina es macOS ARM64: un build macOS no valida Linux. La aceptación
   de Linux requiere un entorno Linux y pruebas nativas; si no está disponible,
   declarar el gate pendiente, sin afirmar solución del reporte de YouTube.

## Aprobación

Aprobado explícitamente por el usuario con «apruebo». Se ejecuta sin cambiar de
rama, publicar releases ni iniciar emisiones externas. Durante la revisión se
confirmó que Linux tenía `JUCE_USE_CURL=0`, incompatible con la descarga HTTPS
prevista: se habilita el backend de libcurl y `NEEDS_CURL` en `CMakeLists.txt`;
libcurl ya consta en las dependencias de CI y del paquete, que no se modifican.
También se requiere `sha256sum` (coreutils) para verificar el archivo sin agregar
otro módulo JUCE. El idioma de los errores se captura en el hilo de mensajes;
los workers no acceden al registro mutable de traducciones.

---

# Plan — Audio duplicado al terminar la descarga de YouTube (modo video híbrido)

## Objetivo y contexto

Reporte en vivo: al cargar un video de YouTube en una bandeja, el video suena por
sistema mientras se descarga el audio; al terminar la descarga suenan **ambas
fuentes a la vez, desfasadas** (eco). El usuario pidió conservar la descarga si es
corregible. Aprobado explícitamente con «avanza con esa correccion».

Causas confirmadas en código:
1. `YouTubeEmbedHtml.cpp`: `play()` enviaba `unMute` incondicional → cualquier
   reanudación (UI, MIDI, timer) reactivaba el audio del iframe ya silenciado.
2. `DeckComponent.cpp`: el callback de descarga cargaba el audio y llamaba
   `deck.play()` sin confirmar que el iframe estuviera mudo; `loadAudioFileNow`
   podía además disparar el autoplay global.
3. La posición del video se estimaba con reloj de pared, no con la posición real
   del reproductor → desfase audible.

## Cambios

### [MODIFY] `src/ui/YouTubeEmbedHtml.h` / `.cpp`
- `buildYouTubeEmbedHtml(..., int generation)`: identifica cada carga.
- Puente con la IFrame API (`onReady`, `isMuted`, `getCurrentTime`,
  `getPlayerState`): `play()` ya no hace `unMute`; el silencio es persistente.
- `readPlaybackState(muteAudio, generation)` reafirma el silencio y devuelve
  JSON con `videoId`, `muted`, `position`, `state`; rechaza generaciones viejas.

### [MODIFY] `src/ui/YouTubeVideoComponent.h` / `.mm` / `_win.cpp` / `_linux.cpp`
- `requestPlaybackState(bool, callback)` con resultado asíncrono real
  (WKWebView `completionHandler`, JUCE `EvaluationResult`), filtrado por
  `SafePointer` + generación de carga.

### [MODIFY] `src/audio/DeckPlayer.h` / `.cpp`
- `setExternalAudioActive(bool)`: compuerta atómica que silencia la salida nativa
  mientras el audio lo emite el video (ningún control puede duplicar fuentes).

### [MODIFY] `src/ui/DeckComponent.h` / `.cpp`
- `loadAudioFileNow` devuelve `bool` y no auto-reproduce durante el swap híbrido.
- `loadHybridAudio`: carga en pausa, silencia el iframe y deja la compuerta
  cerrada; `updateVideoPlaybackState` (timer) confirma `muted` y la posición real
  antes de abrir la compuerta y alinear `deck.setPosition(posicionReal, false)`.
- `cancelHybridAudioHandoff`: ante fallo o tope de 3 s, el video queda como única
  fuente (sin eco y sin silencio total). Watchdog de 2 s para WebView sin respuesta.
- La posición/estado del video vienen del reproductor, no del reloj de pared.

## Verificación

1. `cmake --build build --config Release -j 4` → 0 errores, 0 warnings propios.
2. Harness Node sobre el script real del wrapper: el silencio sobrevive a
   `play()`, pause/resume y seek; la telemetría lo reafirma; generación vieja
   rechazada; el fallback devuelve el audio al video. 9/9 ok.
3. Auto-relaunch: app Release corriendo (PID 31396).

## Pendiente de QA en vivo (no automatizable aquí)

Carga sin caché y con caché en ambas bandejas, pausa durante la descarga,
reanudación por MIDI, PFL/auriculares, crossfader, cambio rápido de pista y fallo
de descarga: confirmar una sola fuente audible y sin desfase.

---

## P95 — El botón Descargar dice "Listo" pero la canción no aparece en Descargas

`request_feedback: true` · `user_facing: true`

### Contexto y evidencia

Caso real: video de YouTube cargado en una bandeja (`TyuFDbypL9M`, "MIX PREVIA
PERREO BOLICHERO VERANO"). El archivo **sí se guardó** en disco:
`~/Music/DiscNativePro/Downloads/Dj Paradox RLP - MIX PREVIA ... [TyuFDbypL9M].m4a`
(17.941.472 bytes, 5-dic 17:27). El toggle `saveDownloadedTracks` está en `true`
y no hay `downloadsFolder` personalizado en `~/Library/DiscNativePro/settings.json`.

Lo que falla es la **visibilidad en la biblioteca**, no la descarga:

1. Al cargar un video en la bandeja, la extracción corre con `cacheOnly=true`
   (`DeckComponent.cpp:764`, `:852`, `:986`) → el audio queda solo en la caché
   temporal. Por eso el botón ya muestra "Listo" antes de pulsarlo
   (`YouTubeLibraryView.cpp:102-106` usa `getCachedAudioFile`).
2. Al pulsar Descargar, la ruta rápida P80 copia de caché a Descargas con
   `YouTubeAudioDownloader::saveCachedToDownloads` (`YouTubeLibraryView.cpp:65`).
   Esa función **nunca dispara `onTrackSavedToDownloads`** — solo lo hace la ruta
   de descarga completa (`YouTubeAudioDownloader.cpp:632`).
3. `LibraryComponent` se entera de las nuevas canciones únicamente por ese
   callback (`LibraryComponent.cpp:1326`) o por el escaneo inicial
   (`scanDownloadsFolder`, `:1323`). Sin callback, la pista no entra a `allTracks`
   ni al árbol "Descargas" hasta reiniciar la app o cambiar la carpeta en
   Preferencias (`MainComponent.cpp:1148`).
4. Además, `updateState` (`YouTubeLibraryView.cpp:116-126`) pisa el texto
   "Guardado" con "Listo" siempre que exista el archivo de caché, así que el
   botón no distingue "en caché temporal" de "guardado en disco".

### Cambios propuestos

#### [MODIFY] `src/services/YouTubeAudioDownloader.h` / `.cpp`
- `saveCachedToDownloads`: al terminar una **copia nueva** con éxito, disparar
  `getInstance().onTrackSavedToDownloads(persistent, videoId, title, artist)`.
  Se llama desde el hilo de mensajes (onClick), igual que el callback existente.
- Sacar el disparo de `onTrackSavedToDownloads` del `if (onComplete)` en la ruta
  de descarga completa: el aviso a la biblioteca no debe depender de que el
  llamante haya pasado callback de finalización.
- Nuevo helper estático `getSavedDownloadsFile(videoId)`: busca en
  `YouTubeService::getDownloadsFolder()` un archivo cuyo nombre termine en
  `[videoId].m4a` con tamaño > 10000. Devuelve `{}` si no está. Sin wildcards
  raros: `findChildFiles("*.m4a")` + `endsWith`.

#### [MODIFY] `src/ui/YouTubeLibraryView.cpp`
- `YtDownloadButtonComponent::updateState`: tres estados reales en vez de dos —
  **Guardado** (existe en Descargas, check verde), **Listo** (solo caché temporal,
  comportamiento actual), **Descargando/Descargar**. La consulta a Descargas se
  hace solo cuando no está descargando, para no escanear el directorio en cada
  tick de progreso.
- El resto del flujo (progreso, error, `setTrack`) queda igual.

### Verificación

1. `cmake --build build --config Release -j 4` → 0 errores, 0 warnings propios.
2. Auto-relaunch obligatorio (`pkill` → `open` → `pgrep`).
3. QA en vivo: buscar un video ya cargado en bandeja (caché caliente), pulsar
   Descargar y confirmar que (a) el botón pasa a "Guardado" y (b) la pista
   aparece en la biblioteca → Descargas **sin reiniciar**, con BPM/key y
   cargable en ambas bandejas. Repetir con un video sin caché (descarga real).
4. Confirmar que no se duplican filas al pulsar Descargar varias veces
   (`addTrack` deduplica por path).

### Fuera de alcance

- La carpeta de Descargas de la app es `~/Music/DiscNativePro/Downloads` (no la
  `~/Downloads` de macOS); se cambia en Preferencias. No se toca esa política.
- No se modifica la poda de caché ni la ruta híbrida de audio (P94).

---

# Release 1.5.1 — batch de fixes de YouTube + ffmpeg nativo en Linux

`request_feedback: true` · `user_facing: true`

## Alcance (aprobado por el usuario: «Todo el árbol»)

Todo el trabajo sin commit del árbol, sin filtrar por autor:

1. **fix YouTube híbrido**: una sola fuente de audio en el traspaso
   video→mixer (mute persistente + telemetría real del IFrame API + compuerta
   atómica en `DeckPlayer` + handoff confirmado). Ya validado en vivo por el
   usuario («funciona bien, estoy satisfecho»).
2. **fix P95**: la descarga de YouTube aparece en Biblioteca → Descargas sin
   reiniciar; el botón distingue Guardado / Listo. Validado en vivo («funciona»).
3. **feat Linux**: instalador nativo de ffmpeg x86_64 y detección fiable
   (`FfmpegLocator`, `SettingsModalComponent`, `JUCE_USE_CURL=1` / `NEEDS_CURL`).
   Aprobado por el usuario en su plan y validado con harness (19+2 checks) en
   macOS ARM64. **Sigue sin QA nativa en Linux**; README y manual ya lo declaran.

Base: `v1.5.0` = `e346713` = `main` = `origin/main` = HEAD de
`axel-molina/hotfix-long-track-freeze`. No hay commits intermedios: el release
sale del working tree actual.

## Cambios

### [MODIFY] `docs/manual_usuario.md` (sync directo, skill release-docs-sync)
- Sección **YouTube / Video**: el traspaso al mixer es de una sola fuente (sin
  eco ni audio duplicado al terminar la descarga); botón **Descargar** con
  estados **Guardado** (en disco) vs **Listo** (solo caché temporal); la pista
  entra al instante en **Biblioteca → Descargas**; carpeta por defecto
  `~/Music/DiscNativePro/Downloads` (cambiable en Ajustes), no la `~/Downloads`
  de macOS.
- Sección **Solución de problemas**: entrada «Descargué una canción de YouTube
  y no la veo en Descargas».
- La sección de ffmpeg Linux ya escrita por el otro agente se conserva tal cual.

### [MODIFY] `README.md`
- Línea del **modo video híbrido**: una sola fuente de audio durante y después
  de la descarga.
- Bullet de biblioteca/descargas: guardado instantáneo en Descargas y estados
  del botón. Sin tocar el bloque de ffmpeg Linux ya escrito.

### [MODIFY] `CMakeLists.txt`
- `project(DiscNativePro VERSION 1.5.1)` y el comentario de la línea ~61 que
  cita la versión del proyecto. El cambio de curl para Linux ya está en el
  árbol y entra en el commit de ffmpeg.

### Commits (3, en este orden; sin `git add -A`)
1. `fix(youtube): una sola fuente de audio en el traspaso híbrido y descarga visible en Descargas`
   → `src/ui/YouTubeEmbedHtml.*`, `src/ui/YouTubeVideoComponent.h/.mm/_win.cpp/_linux.cpp`,
   `src/audio/DeckPlayer.*`, `src/ui/DeckComponent.*`,
   `src/services/YouTubeAudioDownloader.*`, `src/ui/YouTubeLibraryView.cpp`.
2. `feat(linux): instalador nativo de ffmpeg y detección fiable`
   → `src/services/FfmpegLocator.*`, `src/ui/SettingsModalComponent.*`,
   `CMakeLists.txt` (solo curl, todavía 1.5.0).
3. `chore(release): 1.5.1 y sync de manual y README`
   → `CMakeLists.txt` (bump), `README.md`, `docs/manual_usuario.md`,
   `walkthrough.md`, `implementation_plan.md`.

**Nunca** se agregan los untracked `.commandcode/`, `.gitnexus/`,
`build-release/`, `implementation_plan.md.local-backup` (no están ignorados).

## Publicación

1. Build Release local + relanzamiento obligatorio; verificar
   `CFBundleShortVersionString = 1.5.1` y los dos modelos bundled.
2. Push de la rama a `origin`.
3. Fast-forward de `main` al batch **sin cambiar el checkout compartido**
   (`git fetch . <rama>:main` + `git push origin main`).
4. Tag anotado `v1.5.1` sobre ese commit y push del tag → dispara
   `.github/workflows/release.yml` ("Release Binaries").
5. Seguir el run hasta éxito en macOS Universal + Windows x64 + Linux x64 y la
   publicación de los 7 assets (DMG, zip, Setup.exe, MSIX, .deb, tar.gz,
   AppImage). El job final actualiza `appcast.xml` y lo pushea a main solo.
6. Verificar el release publicado y el appcast (Sparkle apunta a
   `raw.githubusercontent.com/.../main/appcast.xml`).

## Web (propuesta aparte, requiere aprobación explícita)

`DiscNativeProWeb` se redeploya solo cada 30 min tras la publicación
(`auto-deploy-release.yml`) y los links resuelven el último release por API.
Cambios propuestos:
- **Mantenimiento**: `FALLBACK_TAG` en `src/lib/useReleaseDownloads.ts` y las 5
  URLs fijas de `src/lib/detectOS.ts` → `v1.5.1`, para que el primer render y el
  modo sin red apunten a un release que existe.
- **Merece mención**: el instalador de ffmpeg para Linux (transmisión RTMP) en
  la sección de specs o una card pequeña.
- **No mostrar**: los dos fixes de YouTube son correcciones, no features nuevas.
Sin editar la web hasta que el usuario apruebe.

## Verificación y límites

- Local: 0 errores / 0 warnings propios, app relanzada, versión 1.5.1 en el
  bundle, modelos presentes por hash.
- CI: run verde en las 3 plataformas + 7 assets + appcast actualizado.
- **No puedo verificar yo**: escucha nativa en Windows y Linux, ni la
  instalación real de ffmpeg en una distro Linux. Queda en testers; el
  instalador de ffmpeg se publica con esa limitación documentada.
- Si el CI o un tester detecta una rotura, la salida es un 1.5.2 correctivo
  (las instalaciones ya descargadas no se arreglan solas).

---

# Aviso de nueva versión en la esquina inferior derecha (2026-12-07)

```yaml
request_feedback: true
user_facing: true
status: implemented_native_qa_pending
```

## Objetivo

Reemplazar ACTUALIZAR de la barra superior por una tarjeta flotante pequeña,
no bloqueante, dentro de la ventana principal de DiscNativePro (C++20/JUCE 8).
Mostrarla solo después de comprobar al iniciar que existe una versión más nueva
que la que está ejecutándose. Ajustes → Versión conserva sus controles y flujos.

## Diagnóstico verificado

- `TopBarComponent.cpp:122-123`: `setVisible(false)` se revierte inmediatamente
  mediante `addAndMakeVisible`; el botón nace visible sin comprobar versiones.
- `MainComponent.cpp:1231-1255`: el chequeo automático solo cubre Windows Setup
  y Linux portable; solo enciende el botón ante una actualización, pero no lo
  apaga cuando no hay actualización. macOS queda delegado a Sparkle.
- `UpdateService.cpp:80-87,113-127`: ya existe la versión runtime y una comparación
  numérica que no confunde 1.10 con 1.9 ni un sufijo local con una actualización.
- `MainComponent.cpp:1151-1153`: la consulta de Ajustes actualiza el botón; explica
  que desaparezca recién al abrir Versión y finalizar la comprobación manual.
- `UpdateService.cpp:354-356`: `available` también respeta un tag omitido persistente.
  El nuevo aviso no debe usar una omisión permanente para «Recordar más tarde».
- Sparkle usa su propio aviso automático en macOS. La activación de claves/feed
  no forma parte de este cambio; no depender del feed para mostrar la tarjeta.

## Diseño y comportamiento propuestos

- Tarjeta aproximada de 340 × 150 px, margen de 16 px al borde inferior/derecho;
  ajustada al espacio de la ventana y a ambos idiomas, sin desplazar la biblioteca.
- Fondo oscuro del tema, borde discreto y acento azul existente de UiPalette;
  tipografía AppFonts/UiType y botones DjButton. Sin nuevas fuentes ni colores
  de marca, animaciones llamativas, oscurecimiento global o bloqueo de la mezcla.
- Contenido: «Nueva versión disponible», «DiscNativePro {versión}»; acciones de
  texto «Descargar» (énfasis azul) y «Recordar más tarde», con X arriba a la derecha.
- Oculta por defecto. Un único chequeo asíncrono al iniciar, diferido 3 s como hoy.
  Mientras comprueba, si no hay red o si la versión es igual/inferior, no aparece.
- «Recordar más tarde» y X hacen exactamente lo mismo: ocultar solo esta sesión.
  Al reiniciar se consulta otra vez; no escribir skippedUpdateTag ni un “no mostrar”.
- No reaparecer por callbacks tardíos ni al abrir/cerrar Ajustes después de diferir.
  No tomar el foco al aparecer; controles accesibles por teclado al enfocarlos.
- «Descargar» inicia la descarga existente directamente, sin abrir Ajustes.
  Mostrar progreso en la tarjeta e impedir descargas duplicadas desde ella.
  Si se cierra durante la descarga, esta continúa y no vuelve a abrir la tarjeta.
- Tras descargar correctamente, ocultar el aviso de disponibilidad durante esta
  sesión. Conservar la instalación actual: macOS abre el paquete; Windows Setup
  y Linux portable usan la preparación para instalar al salir/reiniciar existente.
  Descargar no significa que el proceso en ejecución ya tenga la versión nueva:
  al siguiente inicio se compara la versión realmente ejecutada.
- Ante error de descarga, mantener un mensaje legible y permitir reintentar o
  posponer. Si solo se abrió una página de releases, no afirmar que se instaló.
- Microsoft Store y .deb mantienen sus canales gestionados: sin ofrecerles un
  instalador interno ni cambiar su comportamiento en Ajustes.

## Cambios por componente

### [MODIFY] `src/ui/TopBarComponent.h` y `.cpp`
- Eliminar updateButton, setUpdateAvailable, onUpdateClicked y su espacio de layout;
  conservar el resto de la barra sin cambios de proporciones innecesarios.

### [MODIFY] `src/ui/MainComponent.h` y `.cpp`
- Añadir componente de aviso definido en el .cpp y poseído por MainComponent;
  estados en memoria para visibilidad, posposición y descarga. Sin archivos nuevos.
- Colocarlo desde resized() sobre la esquina inferior derecha, sin modal nativo
  separado y sin robar foco; respetar ventanas de Ajustes/bienvenida ya abiertas.
- Extender el chequeo de inicio a macOS con UpdateService existente. Resolver cada
  respuesta tanto positiva como negativa y comprobar latestVersion contra la
  versión runtime; no basar el aviso en un flag persistido de disponibilidad.
- Para este aviso, usar la comparación explícita aun si un skippedUpdateTag
  heredado coincide. No borrar preferencias ni cambiar la semántica de Ajustes.
- Sustituir la conexión al botón desde Ajustes: una respuesta negativa limpia el
  aviso; una positiva no invalida una posposición ni crea avisos sin metadatos.
- Reutilizar downloadAndOpenReleaseAsset; preservar el marcado Windows de
  instalación al salir y el flujo Linux ya presente. Callbacks con SafePointer,
  sin trabajo de red en el hilo de mensajes ni acceso de workers a traducciones.

### [MODIFY] `src/services/MacSparkleUpdater.mm`
- Evitar los avisos programados automáticos de Sparkle para no duplicar la nueva
  tarjeta ni contradecir «Recordar más tarde» durante la sesión. Mantener intacta
  la búsqueda manual desde Ajustes, el arranque y el mecanismo de instalación.
- No modificar claves, feed, firma, permisos, CI ni configuración externa.

### [MODIFY] `src/services/UpdateService.cpp` — corrección detectada en revisión
- La tarjeta introduce un segundo punto de descarga junto a Ajustes: impedir
  operaciones simultáneas sobre el mismo archivo/staging mediante exclusión atómica.
- Comprobar HTTP, escritura/flush, errores del stream y longitud anunciada antes
  de informar éxito; eliminar descargas parciales. Evita ocultar el aviso o preparar
  instalación de archivos truncados. Sin cambios en los controles de Ajustes.

### [MODIFY] `walkthrough.md` al ejecutar
- Registrar las verificaciones reales y pendientes sin sobrescribir la entrada
  ajena que ya tiene cambios locales. Sin bump, commit, push, release o web.

## Verificación

1. Pruebas con datos controlados de versión: mayor/igual/inferior, v/V, sufijos,
   1.9 frente a 1.10, ausencia de resultados, error de red y tag omitido heredado.
2. Aviso invisible antes del resultado; versión nueva lo muestra; igual/menor no.
   X y Recordar más tarde lo ocultan hasta el siguiente inicio comprobado.
3. Descargar/progreso/éxito/error/reintento; doble clic; cerrar aviso o app con
   callback pendiente; no anunciar instalación por mera descarga; abrir de nuevo
   la versión actualizada nunca muestra la tarjeta para ese mismo release.
4. Verificar visualmente la tarjeta ES/EN, ancho mínimo y pantalla completa;
   interacción sin bloquear decks ni atajos, coexistencia con Ajustes/bienvenida.
   Usar un harness/fixture de actualización sin publicar releases ni instalar
   paquetes de prueba sobre la app real. Si falta acceso a GUI, declararlo.
5. Regresión de Ajustes → Versión: mismas acciones y comportamiento, sin editar
   SettingsModalComponent. Comprobar ausencia del botón antiguo en la barra.
6. Compilar `cmake --build build --config Release -j 2`, revisar errores/warnings,
   relanzar inmediatamente el bundle Release y confirmar el proceso. Documentar
   el warning preexistente de ONNX si persiste. Windows/Linux requieren sus entornos.

## Aprobación

Aprobado explícitamente por el usuario mediante «procede». Implementado y
compilado en macOS; pruebas locales y capturas offscreen realizadas. QA nativa
interactiva y ejecución Windows/Linux pendientes; resultados en walkthrough.md.

---

# Headphone Mix DDJ-SB2 — decodificar un único control de 14 bits (2026-12-07)

```yaml
request_feedback: true
user_facing: true
status: implemented_offline_verified
```

## Objetivo y evidencia

Corregir en C++20/JUCE el control MIDI de la mezcla CUE/MASTER sin cambiar el
volumen de auriculares ni la salida del público. El knob físico LEVEL regula
la tarjeta de sonido de la DDJ-SB2; no es el CC5 que le asigna el código actual.

- El mapeo público de Mixxx `Pioneer-DDJ-SB2.midi.xml:1559-1577` asigna ambos
  mensajes de canal 7 a `headMix`: CC5 (0x05) MSB y CC37 (0x25) LSB.
  Fuente: https://github.com/mixxxdj/mixxx/blob/main/res/controllers/Pioneer-DDJ-SB2.midi.xml
- `MidiMapping.cpp:156-158` y `MidiManager.cpp:1083-1088` los interpretan como
  dos perillas independientes, volumen y mezcla. CC37 aislado no representa
  la posición completa. El monitor muestra cada mensaje y puede acabar en CC37.
- `CenterColumnComponent.cpp:128-130` refleja `phonesVolume`; el movimiento de
  PHONES que describe el usuario es consistente con el CC5 mal interpretado.
- El mapeo local leído ahora tiene MIX en CC5 y volumen sin asignar, diferente
  de la lectura anterior. No lo sobrescribimos: CC37 aún cae en el fallback
  incorrecto. Cambiar solo ese JSON no resuelve la decodificación completa.
- Captura de Dispositivos y sistema actual: DDJ-SB2, cuatro salidas, Master 1/2
  y auriculares 3/4. Prueba previa de DjMixer: 8/8 casos de mezcla correctos.
  El fallo MIDI está confirmado; la escucha física y el síntoma anterior con
  el slider en pantalla requieren validación posterior, no se dan por resueltos.

## Cambios propuestos

### [MODIFY] `src/midi/MidiManager.h/.cpp`
- Mantener MSB/LSB del MIX y combinar `(MSB << 7) | LSB`, normalizado a 0..1,
  siguiendo el patrón existente del crossfader de 14 bits.
- Corregir dispatch y fallback Pioneer para que ambos mensajes actualicen solo
  `cueMix`, nunca `phonesVolume`; preservar MIDI Learn y asignaciones explícitas.
- No interpretar CC37 aislado como mezcla de 7 bits ni reutilizar valores del
  crossfader/tempo. Preservar los controles de volumen de otras familias.

### [MODIFY] `src/midi/MidiMapping.cpp`
- Defaults Pioneer: MIX en CC5, volumen físico sin asignación MIDI ficticia.
- Corregir únicamente las asignaciones heredadas exactas del default erróneo
  al cargar un perfil Pioneer; no resetear el resto del mapa ni reemplazar
  asignaciones personalizadas. Conservar el mapa local ya corregido parcialmente.
- Revisar Learn de este control para no terminar con su LSB como control separado.

### [MODIFY] `walkthrough.md` después de implementar
- Registrar cambios y comprobaciones, distinguiendo pruebas digitales y escucha.
- No cambiar DjMixer, ruteo de audio, semántica post-fader de CUE, diseño de UI,
  versión, release, web ni el trabajo concurrente de actualizaciones.

## Verificación

1. Inyectar pares MIDI reales de canal 7: extremos, centro y barrido; comprobar
   mezcla 0..1 sin saltos grandes, volumen PHONES constante y Master sin cambios.
2. Cubrir defaults nuevos, mapa antiguo, mapa local MIX=CC5/LEVEL=none, fallback,
   Learn y mapas personalizados; regresión de volumen Denon/genérico y crossfader.
3. Repetir pruebas de audio con fuentes distintas, CUE apagados/uno/ambos y
   mezcla CUE/centro/MASTER; el extremo MASTER debe oírse sin seleccionar CUE.
4. Compilar `cmake --build build`, revisar errores/warnings, relanzar el bundle
   Release generado y verificar el proceso; no abrir el Debug antiguo.
5. Validar con DDJ-SB2: LEVEL regula volumen sin MIDI; MIX mezcla las fuentes y
   no mueve PHONES; contrastar el slider de Ajustes y confirmar escucha real.

## Aprobación

Autorizado explícitamente por el usuario mediante «procede». Implementado,
compilado y relanzado; 37 grupos de regresiones aisladas aprobados, 0 fallos.
Resultados y límites de la comprobación física en walkthrough.md. No incluye
publicación ni cambios ajenos a auriculares.

---

# LED de CUE que permanece encendido en DDJ-SB2 (2026-12-07)

```yaml
request_feedback: true
user_facing: true
status: implemented_offline_verified
```

## Diagnóstico y objetivo

El proveedor de estado consulta correctamente `ChannelStrip::isCue()` para cada
bandeja. El apagado en `MidiManager::updateLeds` envía NoteOff (0x80/0x81), pero
el mapeo DDJ-SB2 usa NoteOn (0x90/0x91) con velocidad 0 para apagar el LED y 127
para encenderlo; nota 0x54. Corregir el mensaje sin modificar la preescucha.
Referencia contrastada: `Pioneer-DDJ-SB2-scripts.js:806-826` del repo Mixxx.

## Cambios propuestos

- [MODIFY] `src/midi/MidiManager.cpp`: en el apagado de `mixer_cue_d1/d2` del
  perfil Pioneer, enviar NoteOn con velocidad 0. Mantener canal/nota del binding,
  deduplicación, reenvío al reconectar y comportamiento de otros perfiles/LEDs.
- [MODIFY] `walkthrough.md`: registrar pruebas digitales y validación física.

## Verificación

1. Capturar mensajes CUE ON/OFF de ambas bandejas: 90/91 54 7F y 90/91 54 00.
2. Confirmar estado inicial apagado, cambios desde MIDI y UI, ausencia de envíos
   repetidos sin cambio y reenvío al reconectar. No alterar los estados de audio.
3. Compilar, relanzar y verificar proceso; comprobar el apagado real en DDJ-SB2.

## Aprobación

Autorizado explícitamente por el usuario mediante «apruebo la correccion del led».
Implementado, compilado y relanzado; 42 grupos de regresiones aisladas aprobados,
0 fallos (37 de MIX y 5 de LED). El apagado físico queda pendiente de comprobar
con la DDJ-SB2. Resultados y límites documentados en walkthrough.md.

---

# Release 1.5.2 — integrar todos los cambios y publicar (2026-12-08)

```yaml
request_feedback: true
user_facing: true
status: released_web_published
```

## Objetivo y alcance

Publicar la siguiente versión de mantenimiento de DiscNativePro C++20/JUCE 8.
El usuario solicitó subir todos los cambios de la rama, pushear a main y crear
un nuevo release. Último release remoto verificado: v1.5.1, con siete assets y
CI satisfactorio. La rama axel-molina/hotfix-long-track-freeze, main y origin/main
parten de ff009ac; los cambios nuevos todavía están sin commit.

Incluir íntegramente el trabajo de todos los agentes: MIX DDJ-SB2 de 14 bits,
apagado LED CUE, conservación/migración de mappings, notificación de BPM tardío
a biblioteca y Automix, tarjeta de actualización no bloqueante, retirada del
botón superior obsoleto y validaciones de descarga/concurrencia del updater.
No presentar como resuelto el incidente de pistas largas: este lote no cambia
su motor de reproducción ni la precisión musical del detector de BPM.

## Cambios y publicación propuestos

- [MODIFY] `CMakeLists.txt`: versión del proyecto 1.5.2 y referencia local
  asociada, sin cambiar dependencias ni configuración de CI.
- [MODIFY] `docs/manual_usuario.md` y `README.md`: sincronizar auriculares DDJ-SB2,
  LEDs, BPM de biblioteca y flujo real del nuevo aviso de actualización.
  Mantener claras las limitaciones de Sparkle; no generar claves ni secrets.
- [INCLUDE] Los diez archivos de código modificados actualmente y toda la
  documentación de seguimiento existente, sin seleccionar por autor.
- [MODIFY] `walkthrough.md`: registrar pruebas, commits, tag, CI y assets reales.
- Crear commits nuevos, publicar la rama y avanzar main por fast-forward si
  continúa siendo posible; refrescar referencias antes de integrar y no forzar
  el remoto. No descartar trabajo concurrente ni usar stash global.
- Crear y pushear el tag anotado v1.5.2 sobre el commit de main validado; el
  workflow existente publica el release solo después de sus tres builds.
  Añadir notas de versión concretas, sin crear antes un release público vacío.
- No versionar `.commandcode/`, `.gitnexus/`, `build-release/` ni
  `implementation_plan.md.local-backup`: son estado local, builds y backup;
  conservarlos en disco. No cambiar permisos, claves ni workflows.

## Propuesta web — requiere aprobación expresa

Después de que v1.5.2 tenga los siete assets publicados:

- [MODIFY] `DiscNativeProWeb/src/lib/detectOS.ts` y `src/lib/useReleaseDownloads.ts`:
  actualizar URLs fijas/fallback a v1.5.2 conservando la resolución dinámica.
- [MODIFY] `DiscNativeProWeb/src/components/SpecsTicker.tsx`: sustituir
  «IN-APP UPDATER: Auto-Update Silencioso» por «ACTUALIZACIONES: Aviso sin
  Interrumpir tu Mezcla» y añadir «PREESCUCHA DDJ-SB2: MIX CUE / MASTER · LED CUE».
  Sin rediseño ni nuevas promesas de instalación automática.
- Compilar, previsualizar en navegador, verificar enlaces y publicar la web
  mediante el procedimiento existente, solo si el usuario aprueba este alcance.

## Verificación

1. Releer estado/diff final, revisar ausencia de secretos y `git diff --check`.
2. Verificar coherencia de versiones en fuentes, runtime y bundle; compilar con
   `cmake --build build`, relanzar inmediatamente el bundle Release generado y
   confirmar proceso. Registrar el warning ONNX preexistente si persiste.
3. Ejecutar las regresiones aisladas disponibles tras el bump: MIX/LED (42 grupos),
   BPM y updater; comprobar correspondencia con las fuentes finales. La interacción
   nativa, el LED físico y el MIX en la DDJ-SB2 quedaron confirmados por el usuario
   en la controladora; los fixtures por sí solos no prueban hardware.
4. Confirmar que rama, main y tag publicados contienen el lote completo. Vigilar
   CI y verificar siete assets, tamaños y URLs de descarga antes de darlo por cerrado.
5. Si se aprueba la web: probar versión/descargas con y sin respuesta de la API,
   comprobar escritorio/móvil y contenido publicado tras el refresco de CDN.

## Aprobación

Aprobado explícitamente por el usuario mediante «apruebo», incluyendo el release
v1.5.2, commit/push de todo el lote, integración en main y actualización/publicación
de la web con el alcance descrito. Ejecución en curso.

# Release 1.5.3 — activar Sparkle (2026-12-08)

```yaml
request_feedback: true
user_facing: true
status: approved_in_progress
```

## Objetivo

El usuario pidió explicación de Sparkle y luego «haz todo lo que esté a tu
alcance». Alcance: generar el par EdDSA, cargar el secreto privado, inyectar la
clave pública en el build de CI, bumpear a 1.5.3 y publicar el release que
estrena el feed firmado.

## Cambios

- [MODIFY] `.github/workflows/release.yml`: `-DSPARKLE_EDDSA_PUBLIC_KEY` en el
  configure de macOS.
- [MODIFY] `CMakeLists.txt`: versión 1.5.3.
- [MODIFY] `README.md`, `docs/manual_usuario.md`: Sparkle activo desde 1.5.3.

## Verificación

1. Build Release local con la clave inyectada y `SUPublicEDKey` en el plist.
2. Relanzar la app y confirmar proceso.
3. Tag v1.5.3; CI verde y siete assets.
4. `appcast.xml` recibe el item firmado y `sign_update` produce la firma.
