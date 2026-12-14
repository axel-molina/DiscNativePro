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
status: released_web_published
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

## Resultado (2026-12-09)

1–4 cumplidos. Run 48189535353 en verde; release publicado
2026-12-09T03:08:21Z con siete assets (todos HTTP 200) y notas en español.
`appcast.xml` en main ya tiene el item `Version 1.5.3` con `sparkle:edSignature`
y `length=162274402`. Web bumpeada a v1.5.3 (commit `32cd3be`, deploy
48218949043) y verificada en vivo en escritorio y móvil.

Pendiente real: instalar la actualización 1.5.2 → 1.5.3 desde
Ajustes → Versión → Buscar actualizaciones en un Mac con 1.5.2 instalada
(el feed y la firma están verificados, pero la instalación in-app no se ha
ejercitado en hardware).

---

# Plan — Funcionalidades djay Pro 6 en DiscNativePro (alcance S/M + motor de secciones) — 2026-12-09

```yaml
request_feedback: true
user_facing: true
status: approved
```

Autorización humana explícita: «adelante». Ejecución por fases; primer entregable F0.

## Objetivo y contexto

Tras el análisis del video «Djay Pro 6: la actualización que cambia por completo
cómo pinchas» (Portal DJ, https://youtu.be/QcVvGkRX7KM) y su matriz de
factibilidad/esfuerzo/riesgo, el usuario aprobó planificar **todos los puntos de
esfuerzo S y M**, incluyendo el **motor de secciones mínimo** (Intro / Groove /
Verso / Estribillo-Buildup / Drop / Puente / Outro) como Fase 0 habilitadora, ya
que la mayoría de los puntos M dependen de él.

Alcance por fases (cada fase es independiente en compilación y entregable):

| Fase | Funcionalidad | Esfuerzo | Depende de |
|---|---|---|---|
| 0 | Motor de secciones (Track Sense mínimo) + persistencia + pintado | L (habilitador aprobado) | — |
| 1 | 8 hot cues con color | S | — |
| 2 | Tonalidad por sección (modulaciones) | M | — |
| 3 | Línea de actividad vocal (desde stems) | M | — |
| 4 | Capa Shift genérica en MIDI | M | — |
| 5 | Phrase Loop / Phrase Jump + contador de compases | S-M | F0 |
| 6 | Cues automáticos (Magic Cues básico) | M | F0 |
| 7 | Cola de pre-triggering + stems programados + relevo entre platos | M | F0, F4 |
| 8 | Ordenar biblioteca por estructura | S-M | F0 |
| 9 | Filtro como macro de efectos | M | — |

**Fuera de alcance** (esfuerzo L/XL, se re-planificará aparte si el usuario lo pide):
rejilla dinámica de tempo variable, Phrase Align, motor de reglas completo y «Learn
from Playlist», vista previa con preescucha en biblioteca, efectos por stem,
integración con Spotify/Apple Music/Tidal/Beatport, section meter dentro del jog.

**Regla transversal**: todo el análisis nuevo (secciones, tonalidad por ventanas,
sobre vocal) corre **fuera del callback de audio**, en workers con el mismo patrón
de `generation` + `publishIfCurrent` que ya usa `DeckPlayer::startAnalysis`
(src/audio/DeckPlayer.cpp:351). Nada de asignaciones ni locks en tiempo real.

## Arquitectura general

- [NEW] `src/audio/SectionAnalyzer.h/.cpp` — análisis offline de secciones.
- [NEW] `src/audio/TrackSection.h` — `enum class SectionType { Intro, Groove,
  Verse, Chorus, Buildup, Drop, Bridge, Outro }` + `struct TrackSection {
  double startSec, endSec; SectionType type; int bars; }` + helpers
  (nombre es/en, color por tipo). Lo consumen DeckPlayer, ondas, cache y UI.
- [NEW] `src/ui/SectionPanelComponent.h/.cpp` — panel por deck: sección actual,
  próxima sección y compases restantes (estilo «section meter» de djay).
- Los vectores de secciones / tonalidad / sobre vocal se persisten en
  `library_cache.json` con la misma firma de validez (modTime+size) que el resto
  del cache, para no re-analizar en cada carga.

---

## Fase 0 — Motor de secciones (Track Sense mínimo)

### Cambios

- [NEW] `src/audio/TrackSection.h` (ver arriba).
- [NEW] `src/audio/SectionAnalyzer.h/.cpp`
  - Entrada: `juce::AudioFormatReader*`, `bpm`, `firstBeatOffset` (del
    BeatDetector) y, si existe, la envolvente vocal (Fase 3; en F0 se usa una
    heurística de energía por bandas como sustituto).
  - Algoritmo (heurístico, sin ML, sin redes):
    1. Posiciones de beat: `offset + n*interval`. Por cada beat, leer una ventana
       de `interval*0.8` s y calcular RMS total, energía de graves (< 250 Hz) y
       energía de agudos (> 4 kHz) con dos filtros IIR de un polo reutilizados
       (sin FFT por beat; la FFT completa es innecesaria para RMS por banda).
    2. Suavizar con ventana móvil de 4 beats. Curva de novedad = |Δ energía| +
       |Δ graves|; candidatos a frontera = máximos locales de la novedad a
       distancia ≥ 8 beats, más el inicio y el final del track.
    3. Clasificación por heurísticas normalizadas con la media del track:
       Intro = primera sección con energía < 0.35×media; Outro = última sección
       con energía < 0.35×media; Drop = energía > 1.3×media; Buildup =
       subida sostenida segmentada; Puente = valle interior < 0.35×media.
       Si RMS de agudos > 0.45×RMS total: Chorus cuando energía > 1.1×media,
       Verso en otro caso; Groove es la etiqueta restante. No se infieren voces
       ni instrumental real. Unir secciones contiguas iguales; mínimo 8 beats
       entre fronteras interiores, extremos parciales; máximo 14 secciones.
    4. `bars` = `round((endSec - startSec) * bpm / 60 / 4)`.
  - Salida: `std::vector<TrackSection>` + `juce::String structureSignature`
    (p. ej. `I8-V16-C16-D16-O8`) para la Fase 8.
  - Limitación: sin downbeat real (se asume compás 4/4 desde
    `firstBeatOffset`). Precisión semántica no medida: las etiquetas son
    estimaciones energéticas, no identificación real de versos/voces. La cifra
    del 70-80% del borrador no estaba validada y no es un criterio de aceptación.
    Las subidas sostenidas se segmentan aparte para evitar cortes internos.
- [MODIFY] `src/audio/DeckPlayer.h/.cpp`
  - `std::vector<TrackSection> sections` (publicado solo en hilo de mensajes vía
    `publishIfCurrent`), `std::atomic<bool> sectionsReady`.
  - Getters: `getSections()`, `sectionIndexAt(double sec)`, `getCurrentSection()`,
    `getNextSection()`, `getSectionBarsRemaining(double sec)`.
  - `startAnalysis`: tras publicar tonalidad, reutilizar su reader exclusivo
    y encadenar `SectionAnalyzer::analyze` en el mismo pool de un hilo. El cache
    válido para archivo+BPM+offset+versión evita el trabajo; la publicación
    comprueba generaciones independientes de carga y grid.
  - `loadFile`: limpiar `sections` y `sectionsReady` (como ya hace con BPM/key).
- [MODIFY] `src/services/LibraryCacheManager.h/.cpp`
  - `CachedTrackMetadata`: `std::vector<TrackSection> sections;` +
    `juce::String structureSignature;`
  - `updateSections(file, sections, bpm, firstBeatOffset)` con entrada mínima y
    guardado throttled. Mantener resultados al almacenar metadatos del scanner
    con la misma firma de archivo, incluso si el scanner empezó antes del análisis.
  - JSON `"sections"`: `{ "s", "e", "t", "b" }` (inicio, fin, tipo, compases),
    `"structure"`, `"sectionsBpm"`, `"sectionsOffset"` y `"sectionsVersion"`.
    Invalidar al cambiar archivo, grid o versión de analizador; descartar caché
    malformada. Archivos viejos sin propiedades → vector vacío.
  - Cambios manuales de grid cancelan el trabajo pendiente y vuelven a analizar
    con reader propio; el pitch no modifica la estructura en tiempo-archivo.
- [MODIFY] `src/ui/ScrollingWaveform.cpp` y `src/ui/VerticalWaveform.cpp`
  - Detrás de la onda: banda de color por sección (`TrackSection` color, con
    alpha bajo) y etiqueta del nombre cuando el zoom lo permita (ancho ≥ 78 px;
    en vertical, además altura ≥ 30 px y espacio para el grid/badges). La sección
    actual tiene borde más brillante.
  - El pintado consulta `player.getSections()` (vector publicado en hilo de
    mensajes; los painter ya son de mensajes → seguro sin locks).
- [NEW] `src/ui/SectionPanelComponent.h/.cpp` + [MODIFY] `src/ui/DeckComponent.h/.cpp`
  - Panel compacto por deck debajo de la overview (22 px + 4 px de separación):
    «DROP · 4 compases» + próxima sección atenuada; textos ES/EN y tooltip
    que identifica las etiquetas como estimaciones energéticas.
  - Se oculta si `sectionsReady == false` (no ocupa layout).
- [MODIFY] `src/ui/OverviewWaveform.cpp` — opcional y barato: mini bandas de color
  en la onda de resumen (misma data, sin etiquetas).

### Verificación F0

1. Harness offline en /tmp: track sintético generado (silencio 8 s → ruido suave
   32 s → subida 8 s → ruido fuerte 32 s → silencio 8 s, a 120 BPM): esperar
   Intro/Verso/Buildup/Drop/Outro detectados en orden y con fronteras dentro de
   ±2 beats. Track aleatorio (ruido blanco): esperar ≤ 2 secciones y
   `sectionsReady` sin crash.
2. Prueba de caché: `updateSections` → `saveCache` → `loadCache` → `getTrack`
   devuelve las mismas secciones; JSON de un cache viejo (sin `"sections"`) carga
   sin error.
3. `cmake --build build --config Release -j 2` → 0 errores / 0 warnings propios.
4. Auto-relaunch (`pkill -f DiscNativePro || true`; `open
   build/DiscNativePro_artefacts/Release/DiscNativePro.app`; `pgrep -fl`).
5. QA nativo: cargar ADICTIVA y Maquillaje → bandas visibles en las 3 ondas, panel
   de sección actualizándose con la reproducción, sin regresión de seek/loop.

---

## Fase 1 — 8 hot cues con color

### Cambios

- [MODIFY] `src/audio/DeckPlayer.h/.cpp`
  - `std::array<std::atomic<double>, 4> hotCues` → `8` (ídem `hotCuesActive`,
    src/audio/DeckPlayer.h:291). Los métodos `setHotCue/jumpToHotCue/
    clearHotCue/hasHotCue/getHotCue` no cambian de firma; se validan índices 0-7.
- [MODIFY] `src/ui/DeckComponent.h/.cpp`
  - `std::array<DjButton, 4> hotCueButtons` → `8` (src/ui/DeckComponent.h:201);
    fila de 8 pads numerados 1-8 con color de paleta por índice
    (rojo/naranja/amarillo/verde/cian/azul/violeta/magenta, como los
    color-coded de djay). `refreshHotCueButtons()` y `persistHotCues()` iteran 8.
  - En modo 2 bandejas el ancho por pad se reduce (tamaño mínimo táctil 28 px);
    verificar en 1280×800 que la fila cabe.
- [MODIFY] `src/services/LibraryCacheManager.h/.cpp`
  - `CachedTrackMetadata::hotCues` `array<double,4>` → `array<double,8>`;
    `loadCache` lee `min(hcArr->size(), 8)` (caches viejos de 4 migran solos);
    `saveCache` escribe 8. `updateHotCues` firma `std::array<double, 8>`.
- [MODIFY] `src/midi/MidiMapping.cpp`
  - Registrar `pad_hotcue5_d1..pad_hotcue8_d1` y `_d2` (Pads, sin default de
    fábrica aún; el default por Shift llega en F4).

### Verificación F1

1. Harness: set/get de los 8 cues; persistencia round-trip (archivo JSON con 8
   valores); archivo viejo con 4 valores carga y completa con 0.
2. Build Release 0/0 + relaunch.
3. QA nativo: fijar/borrar/saltar los 8 cues con ratón; MIDI con Denon pads 1-4
   sin regresión; layout sin solapamiento en modo 2 bandejas y modo ONDA.

---

## Fase 2 — Tonalidad por sección (modulaciones)

### Decisiones del usuario (AskUserQuestion, 2026-12-09)

1. **UI**: el badge de clave del deck muestra la clave de la sección en curso; si
   difiere de la clave de entrada se añade el prefijo «Δ» y el borde pasa a un
   acento de modulación. Sin cambios en la forma de onda.
2. **Disparo**: automático en cada carga, cacheado en `library_cache.json`.
3. **Resolución**: ventana 8 s / hop 4 s, con histéresis de 2 ventanas
   consecutivas antes de aceptar una modulación.

### Hallazgo que obliga a un cambio no previsto

`DeckComponent::getTrackKey()` devolvía `keyBadge.getText()`
(src/ui/DeckComponent.h:84) y ese texto alimenta tres consumidores:
`library.updateTrackKey` (MainComponent.cpp:347 y :351 → columna KEY de la
biblioteca), `ctx.key` del contexto de automix (MainComponent.cpp:652) y la
clave de las sugerencias (MainComponent.cpp:1093). Si el badge pasa a mostrar la
clave de la sección, los tres recibirían una clave transitoria. Se desacopla:
`getTrackKey()` devuelve la clave del reproductor en modo audio y conserva el
texto del badge en modo vídeo, para no cambiar nada del flujo de YouTube.

### Cambios

- [MODIFY] `src/audio/KeyDetector.h`
  - [NEW] `struct KeySectionResult { double startSec, endSec; KeyAnalysisResult key; };`
  - [NEW] `static float estimateTuningCents(juce::AudioFormatReader*)` — PASO 1
    aislado (máx. 32 frames, ~6 s de audio).
  - [NEW] `static KeyAnalysisResult analyzeWindow(reader, startSec, spanSec, float tuningCents)`
    — PASO 2 y PASO 3 sobre un rango explícito con la afinación ya dada.
  - [NEW] `static std::vector<KeySectionResult> analyzeSections(reader,
    double windowSec = 8.0, double hopSec = 4.0, const std::function<bool()>& shouldCancel = {})`.
  - [NEW] `static constexpr int keySectionsVersion = 1;`
- [MODIFY] `src/audio/KeyDetector.cpp`
  - Refactor **sin cambiar resultados**: el cuerpo de `analyze` (líneas 197-476)
    se parte en dos funciones libres del TU anónimo, `estimateTuningInRange`
    (PASO 1, idéntico) y `analyzeRange` (PASO 2 y 3, idénticos). `analyze(reader,
    maxSeconds)` queda como wrapper que valida, centra la ventana, estima la
    afinación y delega → la columna KEY de la biblioteca no cambia. Los retornos
    anticipados conservan `tuningCents` exactamente como hoy (0.0f si
    `totalSamples < kFftSize`).
  - `analyzeSections`: afinación una sola vez sobre el arranque; ventanas
    deslizantes con una última ventana anclada al final de la pista; se descartan
    ventanas sin clave fiable (`rootPc < 0`); una modulación solo se acepta si la
    ventana siguiente repite la misma clave; las ventanas consecutivas con la
    misma clave se fusionan en un tramo `[start, end)`.
- [MODIFY] `src/audio/DeckPlayer.h/.cpp`
  - `std::vector<KeySectionResult> keySections` + `std::atomic<bool>
    keySectionsReady` + `juce::uint32 keySectionRevision` (hilo de mensajes,
    igual que `sections`).
  - `AnalysisShared::keySectionGeneration`.
  - Getters: `getKeySections()`, `hasKeySections()`, `getKeySectionRevision()`,
    `keySectionIndexAt(double)`, `getDisplayKey()`, `getDisplayCamelot()`,
    `getDisplayKeyColour()`, `isKeyModulating()`, `getKeyModulationTooltip()`.
  - [NEW] `startKeySectionAnalysis()`: se encadena tras `startSectionAnalysis`
    en el publish de la clave (DeckPlayer.cpp:361). Crea **su propio reader** con
    `formatManager.createReaderFor(file)` — un `AudioFormatReader` no es seguro
    para lectura concurrente y así no depende de que `analysisPool()` siga siendo
    de un solo hilo. Reusa el patrón de `startSectionAnalysis`: generación,
    `cancelled()`, `publishIfCurrent`, `modTime`/`size` antes de persistir.
    Cache-first: si `meta.keySectionsVersion == KeyDetector::keySectionsVersion`
    y los tramos son válidos para la duración, no se relanza el análisis.
  - `trackKey`/`trackCamelot` se conservan intactos como clave «de entrada» para
    biblioteca, compatibilidad armónica y automix.
- [MODIFY] `src/ui/DeckComponent.h`
  - `getTrackKey()` desacoplado del badge (ver hallazgo).
- [MODIFY] `src/ui/DeckComponent.cpp`
  - Los dos puntos de pintado del badge (línea 612, carga; línea 1843,
    `updateLabels`) pasan a `getDisplayKey()` / `getDisplayKeyColour()` y al
    estado de modulación, con estado cacheado para no repintar cada tick.
  - Prefijo «Δ» y borde de modulación; tooltip con la clave de entrada.
  - Los caminos de vídeo («YT», líneas 829 y 1050) no se tocan.
- [MODIFY] `src/services/LibraryCacheManager.h/.cpp`
  - `CachedTrackMetadata`: `std::vector<KeySectionResult> keySections;` +
    `int keySectionsVersion { 0 };`
  - [NEW] `updateKeySections(const juce::File&, const std::vector<KeySectionResult>&)`.
  - JSON `"keySections"`: array de `{ "s", "e", "k" (camelot), "m" (musicalKey) }`
    + `"keySectionsVersion"`. Carga defensiva con el mismo patrón que `sections`:
    números finitos, tramos monótonos, camelot no vacío, y `clear()` ante
    cualquier inconsistencia.
- [MODIFY] `CMakeLists.txt` — **sin cambios**: no hay archivos nuevos.

### Verificación F2

1. Harness offline: pista sintética con un acorde sostenido en Am (0-30 s) y otro
   en Bbm (30-60 s) → `analyzeSections` devuelve 2 tramos con claves distintas y
   la histéresis no produce parpadeo. Pista monótona → 1 solo tramo.
2. Harness de no-regresión: `analyze()` sobre las mismas pistas devuelve
   exactamente el mismo `camelot`/`musicalKey`/`tuningCents` antes y después del
   refactor (se compara contra una corrida previa guardada).
3. Harness de cache: round-trip `updateKeySections` → `saveCache` → `loadCache`,
   más el rechazo de JSON corrupto (tramos solapados, camelot vacío, `s > e`).
4. Medición real: ancho del texto «Δ9A / Em» con la fuente del badge, para
   confirmar que cabe en los 64 px disponibles.
5. Build Release 0 errores / 0 warnings propios + relaunch automático.
6. QA nativo: pista con modulación real → el badge cambia al cruzar la sección y
   muestra «Δ»; la columna KEY de la biblioteca y el contexto del automix siguen
   con la clave de entrada.

### Riesgos

- **Coste**: ~90 ventanas de 8 s por pista de 6 min sobre un pool de un solo
  hilo, encadenado tras las secciones. Todo en background y cacheado; se mide en
  el harness y se reporta el tiempo real.
- **Falsas modulaciones**: pasajes de solo percusión o puentes sin armonía dan
  claves poco fiables. Se mitigan descartando `rootPc < 0` y con la histéresis de
  2 ventanas. Si aun así parpadea, el umbral de confianza es el siguiente
  candidato a endurecer.
- **Fuera de alcance**: el automix y la compatibilidad armónica siguen usando la
  clave de entrada; la rueda Camelot y las sugerencias no cambian.

### Estado F2 (2026-12-09): MOTOR REFACTORIZADO, AFINACIÓN CORREGIDA, INTEGRACIÓN COMPLETADA

**Hecho y verificado**

- Refactor de `KeyDetector` completado: `analyze()` partido en
  `estimateTuningInRange` (PASO 1) + `analyzeRange` (PASO 2 y 3) con un
  `ChromaScratch` reutilizable; `analyze`, `estimateTuningCents`, `analyzeWindow`
  y `analyzeSections` implementados. `KeyDetector.h` añade `KeySectionResult` y
  `keySectionsVersion = 1`.
- **No-regresión probada en el momento del refactor**: el mismo programa compilado
  contra `/tmp/KeyDetector.orig.cpp` y contra el refactorizado produjo salida
  **idéntica en los 10 casos** (Am/Bbm puros, modulada a 60 s con ventana de 60 y
  45 s, pista de 180 s, pista de 3 s, pista de 0.09 s, mono 44.1 kHz, estéreo
  48 kHz). Esa garantía ya no aplica: el fix de afinación de abajo cambia
  `analyze()` a propósito.
- `analyzeSections` cumple los invariantes estructurales: cobertura completa
  desde 0.0 hasta el fin de la pista, tramos contiguos sin huecos ni solapes,
  frontera de modulación a 28 s frente a un cambio real en 30 s (error de 2 s
  con hop de 4 s), cancelación cooperativa y rechazo de entradas inválidas.
- El texto más largo del badge, «Δ12A / C#m» a 10.5 bold, mide **56.66 px** y
  cabe en la caja de 64 px disponible.
- Suite del harness: **33 comprobaciones correctas, 0 fallos** (antes 26 ok y 7
  fallos). Los siete fallos anteriores —«analyze Am sostenido → 8A / Am», «rootPc
  9 menor», «afinación cercana a 0 cents», «primer tramo en 8A / Am», «tramo
  único 8A cubriendo [0, 60]», «blip: la pista sigue reportando 8A» y
  «estimateTuningCents sobre tonos puros → ~0 cents»— eran todos el mismo bug de
  afinación y desaparecen con la corrección.

**Los tres problemas abiertos están resueltos**

1. **Coste: era un artefacto de medición, no un problema del detector.** La
   afirmación anterior de «48.2 s por pista de 6 min» era falsa. El benchmark
   añadido separa el generador del detector: `solo lectura sintetica (15480
   frames de 4096) = 50939 ms` frente a `analyzeSections(360 s) = 51279 ms`, o sea
   **el detector aporta ~340 ms** y el 99.3 % del tiempo era mi `ChordReader`
   sintético (48 parciales × 4096 muestras × 15 480 frames ≈ 3 000 M de `sin`).
   Contra audio real el coste es **2.7 s para 248 s, 2.9 s para 261 s y 5.8-6.4 s
   para 519 s** de pista, en un solo hilo. F2 no tiene bloqueo de rendimiento.
   La tabla `BinInfo` por bin se aplicó igualmente (resultados idénticos bit a
   bit, mejora real aunque menor) y `estimateTuningCents` pasó a usar la misma
   ventana centrada de 60 s que `analyze(reader, 60.0)`, para que la clave de
   entrada y las claves por tramo compartan una sola referencia de afinación.
2. **La afinación envenenaba todos los tramos: era un bug de cuantización, ya
   corregido.** `estimateTuningInRange` usaba `f = k * sr / kFftSize`, la
   frecuencia del **centro del bin**, no la del pico. A 44.1 kHz el espaciado es
   10.77 Hz, que a 110 Hz son ~1.7 semitonos: un La a 110 Hz cae en el bin 10
   (107.67 Hz) → −37.5 cents → bin 12 del histograma con los vecinos vacíos →
   delta parabólica exactamente 0 → **−38,000000**. Por eso el mismo −38 exacto
   aparecía tanto en la señal sintética como en una pista real. Corrección:
   interpolación gaussiana sobre log-magnitud de los tres bins del pico, en el
   bucle de picos de `estimateTuningInRange` (`src/audio/KeyDetector.cpp`).
   - Sintético: la afinación pasa de −38 / +27 cents a **+0.63 / −0.19 / +0.62 /
     +0.63 / +0.35**, y `am60`, `short3` y `mono44100` pasan de **7B/F** a
     **8A/Am**.
   - Real: «Entrada 1» pasa de −38 a **+1.98 cents** y su clave de entrada de
     11B/A a **12A/C#m**, que ahora coincide con el tramo dominante; «Entrada 2»
     pasa de 4.31 a **0.14 cents**.
   - **Impacto**: `analyze()` cambia, luego la columna KEY de la biblioteca cambia
     para las pistas que se reanalicen. La caché ya se migró una vez para
     aprovechar el fix: una migración offline reescribió **solo** el campo `key`
     (191 claves cambiaron de 8884 entradas) preservando verbatim el resto de
     datos de usuario —verificado: mismas rutas y **0** diferencias en cualquier
     campo distinto de `key`—. Copia de seguridad en
     `~/Library/DiscNativePro/library_cache.json.bak-20261209`. No se usó
     `LibraryCacheManager::clear()` porque borra ratings, hot cues, correcciones
     de grid, secciones y stems, y no existe escaneo automático de carpetas al
     arrancar que los reponga.
3. **Histéresis insuficiente ante pasajes breves: resuelto con umbral de
   confianza.** `kMinSectionConfidence = 0.05f` descarta las ventanas que no
   pueden abrir tramo ni confirmar una modulación. El blip de 2 s en Bbm dentro de
   60 s de Am ya no genera el tramo espurio «6B/Bb» (confianza 0.017): ahora
   devuelve **1 solo tramo** [0 → 60].

**Capa de integración: implementada y compilada**

- `KeyDetector.h`: validador compartido `validKeySections(sections, duration)`
  (cobertura completa [0, duración], contigua, sin solapes, sin claves `--`), que
  usan tanto la lectura de caché como la restauración en `DeckPlayer`.
- `LibraryCacheManager.h/.cpp`: `CachedTrackMetadata` gana `keySections` y
  `keySectionsVersion`; `storeTrack` preserva los tramos existentes igual que
  preserva `sections`; `updateKeySections()` escribe solo los tramos (crea una
  entrada mínima si no existe, nunca borra ratings/hotcues/grid/secciones/stems);
  `loadCache` parsea `keySections` de forma defensiva y descarta lo que no valida
  o no coincide con `KeyDetector::keySectionsVersion`; `saveCache` serializa
  `{ s, e, k, f }` por tramo más `keySectionsVersion`.
- `DeckPlayer.h/.cpp`: miembros `keySections`, `keySectionsReady`,
  `keySectionRevision`, `dominantKeySection` y `keySectionGeneration` en
  `AnalysisShared`. `startKeySectionAnalysis()` se encadena tras el análisis de
  secciones, usa **su propio `AudioFormatReader`** (un reader no es seguro para
  lectura concurrente), cancela por generación y solo publica si el archivo no
  cambió. `loadFile()` resetea los tramos y los restaura desde caché si son
  válidos. Getters: `getDisplayKey`, `getDisplayCamelot`, `getDisplayKeyColour`,
  `isKeyModulating`, `getDominantKey`, `keySectionIndexAt` (búsqueda binaria).
- `DeckComponent.h/.cpp`: `getTrackKey()` deja de leer el badge (biblioteca y
  automix siguen necesitando la clave de **entrada**); nuevo
  `refreshKeyBadge(bool force)` pinta la tonalidad del tramo actual con «Δ» y
  borde de acento cuando difiere de la dominante, más un tooltip bilingüe. Los
  dos sitios de pintado (carga y `timerCallback`) pasan por él; las rutas de
  video/YouTube (badge «YT») y la persistencia `updateBpmAndKey` con la clave de
  entrada quedan intactas.
- **Decisión sobre la referencia del «Δ»: resuelta — se usa la clave del tramo
  dominante** (el que más tiempo cubre), no la clave de entrada. Motivo medido:
  la confianza de la clave de entrada (ventana agregada de 60 s) es 0.020-0.140 en
  las tres pistas reales medidas, frente a 0.20-0.50 en los tramos de 8 s, porque
  un agregado de 60 s mezcla muchos acordes y aplana el chroma; con la entrada
  como referencia el «Δ» se encendería casi siempre. En «El Danubio Azul» la
  entrada da 8A/Am con confianza 0.035 mientras los tramos dan 10B/D con 0.50 — y
  la pieza es efectivamente en Re mayor.

**Verificación de la integración**

- Build Release (`cmake --build build --config Release`): 0 errores, 0 warnings
  propios (solo el warning preexistente del `libonnxruntime.1.dylib`).
- App relanzada desde `build/DiscNativePro_artefacts/Release/DiscNativePro.app`.
- El harness del detector sigue en `/tmp/dnp-keysec/` (`chord_reader.h`,
  `tests.cpp`, `real.cpp`, `build.sh`, `build_real.sh`, `build_fixed.sh`,
  `KeyDetector.fixed.cpp`) con los flags estrictos exactos del proyecto y los
  `.o` de JUCE precompilados; la suite sigue en **33 ok / 0 fallos**.
- Verificación interactiva completada por el usuario el 2026-12-09 sobre la app
  compilada, con resultado correcto. Evidencia en la caché real: la pista
  «ENGANCHADO CUMBIA SANTAFESINA» (90,3 min) ya tiene 159 tramos con
  `keySectionsVersion = 1`, 20 claves distintas, tramo dominante 9B/G y clave de
  entrada 3A/Bbm.
- Observaciones medidas que quedan documentadas sin tocar el motor: en ese
  mashup el «Δ» está encendido el 74 % del tiempo (caso extremo de un
  enganchado), y la longitud mínima de tramo es `hopSec` (4 s) porque la clave
  anterior solo necesita una ventana usable para cerrar su tramo.

---

## Fase 3 — Línea de actividad vocal

### Decisiones de implementación (finales)

- 512 buckets uniformes sobre la duración de la pista. RMS del stem de voz
  (media de suma de cuadrados L+R), normalizado por el percentil 95 (un pico
  aislado no aplana el resto) y suavizado con filtro de un polo (0.6). Vector
  persistido con versión (`vocalActivityVersion = 1`); si la versión o el
  tamaño no coinciden, se descarta y se recalcula.
- Tres fuentes, todas en el hilo de mensajes al publicar (el callback de audio
  nunca toca la envolvente):
  1. 4-stem en RAM: se calcula en el worker de `startStemsLoad` antes de
     publicar los buffers.
  2. 2-stem streaming: energía acumulada por bucket en el worker de
     `startStems2Stream` mientras emite; se publica al cerrar la caché. Un
     seek invalida la acumulación (no cubre la pista entera).
  3. Caché 2-stem al cargar (`loadStems2Cache`): si la biblioteca aún no tiene
     la envolvente (caché de un build anterior), se calcula una vez ahí. El
     coste queda por debajo de la lectura de los WAV que ya hace la carga.
- Sin stems no hay línea (limitación declarada en v1: sin heurística espectral).
- Persistencia: `updateVocalActivity(file, activity, version)` en
  `LibraryCacheManager`; JSON `"vocal"` (array de 512 floats) + `"vocalVersion"`.
  `storeTrack` conserva la envolvente si la firma de validez no cambió.

### Cambios

- [MODIFY] `src/audio/DeckPlayer.h/.cpp` — `vocalActivity`, `vocalActivityReady`,
  constantes `vocalActivityPoints`/`vocalActivityVersion`, `publishVocalActivity`
  (persiste + publica), helpers `finaliseVocalActivity`/`vocalActivityFromBuffer`
  en el namespace anónimo; reset y restauración en `loadFile`.
- [MODIFY] `src/ui/ScrollingWaveform.cpp/.h` y `src/ui/VerticalWaveform.cpp/.h`
  — línea de 2 px color acento, solo donde `vocalActivity > 0.25`, mismo mapping
  de tiempo que los peaks, tramos contiguos (un `fillRect` por tramo) y tamaño
  de la envolvente como disparador de repintado. Horizontal: banda interior de
  cada lane (deck 1 en `bottom-30`, deck 2 en `top+18`). Vertical: borde
  exterior de cada mitad.
- [MODIFY] `src/services/LibraryCacheManager.h/.cpp` — vector + versión,
  `updateVocalActivity`, preservación en `storeTrack`, parseo defensivo
  (valores finitos en [0,1], tamaño 1..4096) y serialización.
- [SKIP] `src/ui/OverviewWaveform.cpp` — la mancha opcional no entra en v1.

### Verificación F3

1. Build Release 0/0 + relaunch.
2. QA nativo: cargar pista con 2-stem → la línea aparece al completar la
   separación y coincide a ojo con la voz; 4-stem → línea inmediata; sin stems →
   sin línea y sin crash. Recargar la pista → línea inmediata desde la caché.

---

## Fase 4 — Capa Shift genérica en MIDI

### Cambios

- [MODIFY] `src/midi/MidiMapping.h`
  - `MidiActionDefinition`: `bool requiresShift { false };`
  - `MidiBinding shiftBinding;` + getters/setters en `MidiMappingManager`
    (persistido en el JSON de mappings como `"shiftBinding"`).
- [MODIFY] `src/midi/MidiMapping.cpp`
  - Conflictos: dos acciones colisionan solo si coinciden en binding **y** en
    `requiresShift`.
  - Defaults por perfil (decisión final): Pioneer DDJ → nota 0x3F (63) en
    cualquier canal (tabla Mixxx DDJ-SB2, canal 0 = cualquiera de los decks);
    Denon → sin asignar (el preset MC3000 no expone una nota SHIFT fiable, el
    usuario la captura si su firmware la envía); Genérico → sin asignar.
    Se persiste `shiftBindingCustom` para respetar una reasignación del usuario
    al cambiar de perfil.
- [MODIFY] `src/midi/MidiManager.h/.cpp`
  - `std::atomic<bool> shiftHeld`: un mensaje que matchea `shiftBinding`
    (NoteOn vel>0 → true; vel 0/NoteOff → false; CC ≥ 64 → true) actualiza el
    estado y no dispara acción.
  - `dispatchMappedAction`: si `shiftHeld`, solo matchean acciones con
    `requiresShift`; si no, solo las normales. Regla determinista y documentada
    (un pad con y sin shift se resuelve sin ambigüedad).
  - Los fallbacks hardcodeados Pioneer/Denon (p. ej. Shift+KeyLock →
    tempo range, src/midi/MidiManager.cpp:1279) se **conservan intactos** en esta
    fase: solo se añade la capa nueva, sin migrar combos existentes.
- [MODIFY] `src/ui/MidiMappingTableComponent.h/.cpp`
  - Columna/selector «Modificador: Ninguno / Shift» en la tabla de mapeo y en la
    captura (capturar con Shift pulsado marca la acción como shift).
  - Decisión final: se muestra como prefijo «⇧ » en la celda del control (más
    compacto que una columna extra; la captura con Shift ya marca la acción).
- [MODIFY] `src/midi/MidiMapping.cpp` — nuevas acciones shifted:
  `pad_hotcue5_d1..8_d1` (Shift+pad 1-4), `pad_hotcue5_d2..8_d2`.

### Verificación F4

1. Harness fixture (mismo patrón de tests de mappings): con shiftHeld=false un
   NoteOn dispara la acción normal; con shiftHeld=true dispara la shifted; la
   nota SHIFT por sí sola solo cambia el estado; conflicto detectado entre dos
   shifted del mismo binding; JSON round-trip de `shiftBinding`.
2. Build Release 0/0 + relaunch.
3. QA nativo con DDJ-SB2: hot cues 1-4 sin Shift siguen igual; Shift+pad 1 = hot
   cue 5; la tabla de mapeo muestra el modificador.

---

## Fase 5 — Phrase Loop / Phrase Jump + contador de compases (usa F0)

### Cambios

- [MODIFY] `src/audio/DeckPlayer.h/.cpp`
  - `phraseLoop()`: sección que contiene `getPosition()` → `setLoop(section.start,
    section.end - section.start, true)`; si ya hay loop activo dentro de esos
    límites → `exitLoop()` (toggle).
  - `phraseJump(int dir)`: `setPosition(sectionIndexAt(pos)+dir → startSec, true)`
    con clamp al primer/último índice; el salto usa el seek cuantizado existente
    (mismo camino que `jumpBeats`, src/audio/DeckPlayer.h:155).
  - Los límites respetan el grid manual override (F0 ya trabaja sobre
    `bpm`/`offset` efectivos del deck).
- [MODIFY] `src/ui/DeckComponent.h/.cpp`
  - Dos `DjButton` nuevos junto a `loopPrevButton/loopBeatsButton/loopNextButton`
    (src/ui/DeckComponent.h:195): `phraseLoopButton` («SEC») y
    `phraseJumpButton` («JMP»). Tooltips es/en.
  - El contador de compases vive en `SectionPanelComponent` (F0): «DROP · 4»
    decrementando con `getSectionBarsRemaining(pos)`.
- [MODIFY] `src/midi/MidiMapping.cpp`
  - `deck1_phrase_loop`, `deck1_phrase_jump_fwd`, `deck1_phrase_jump_back` (y
    deck 2). Defaults Pioneer: Shift+loop actuales libres; si no hay hueco, sin
    default de fábrica.
- [MODIFY] `src/ui/ScrollingWaveform.cpp` — clic sobre una banda de sección con
  arrastre corto (tap) salta a su inicio (pre-triggering con Shift llega en F7).

### Verificación F5

1. Harness: con secciones fixture (0-16 s Verso, 16-32 s Drop): `phraseLoop` en
   t=10 fija loop [0,16]; `phraseJump(+1)` en t=10 → 16 s; `phraseJump(-1)` en
   t=10 → 0 s; toggle apaga el loop; contador en t=20 → 3 compases a 120 BPM.
2. Build Release 0/0 + relaunch.
3. QA nativo: pista analizada → SEC encierra el drop completo; JMP cae al inicio
   de la sección; el panel cuenta compases en vivo; sin secciones (pista sin
   analizar) los botones no hacen nada y no crashean.

---

## Fase 6 — Cues automáticos (Magic Cues básico) (usa F0)

### Cambios

- [MODIFY] `src/audio/DeckPlayer.h/.cpp`
  - `std::array<double, 8> autoCues` + `std::atomic<bool> magicCuesActive`
    (default: valor del setting global, ver abajo).
  - Al publicar secciones (F0) + vocal (F3): preset fijo «Mezcla»:
    cue 1 = inicio del Intro (primer beat); cue 2 = 4 compases antes de la
    primera voz (o inicio del Verso si no hay vocal); cue 3 = inicio del Drop;
    cue 4 = inicio del Outro; cue 5 = Outro − 8 compases; 6-8 vacíos. Solo se
    generan si `sectionsReady` y no hay `autoCues` guardados para el archivo.
  - `getEffectiveHotCue(i)`: `magicCuesActive ? autoCues[i] : hotCues[i]`;
    `setHotCue`/`clearHotCue` del usuario apagan `magicCuesActive` para esa pista
    (los cues del usuario mandan; regla simple y sin motor de reglas).
  - `jumpToHotCue`/`hasHotCue` usan el cue efectivo.
- [MODIFY] `src/ui/DeckComponent.h/.cpp`
  - `DjButton magicToggleButton` («MAGIC») junto a la fila de cues: enciende/
    apaga `magicCuesActive` por deck; los pads muestran los cues efectivos
    (colores de paleta ya existentes de F1).
- [MODIFY] `src/services/LibraryCacheManager.h/.cpp`
  - `autoCues` (array 8) + `magicOn` (bool) en `CachedTrackMetadata`;
    `updateAutoCues(...)`; JSON `"autoCues"` / `"magicOn"`.
- [MODIFY] `src/ui/SettingsModalComponent.cpp`
  - Sección Análisis: toggle «Cues automáticos al cargar (MAGIC)» (default ON),
    persistido en settings.json como `magicCuesDefault`, consumido en `loadFile`
    para inicializar `magicCuesActive`.

### Verificación F6

1. Harness: con secciones fixture, el preset genera las 5 posiciones esperadas
   dentro de ±1 beat; `setHotCue` del usuario apaga magic y conserva los cues
   previos; round-trip de cache de `autoCues`/`magicOn`; setting global por
   defecto.
2. Build Release 0/0 + relaunch.
3. QA nativo: cargar pista sin cues → aparecen los MAGIC; pulsar MAGIC → vuelven
   los del usuario (o vacío); fijar un cue manual → MAGIC se apaga solo.

---

## Fase 7 — Cola de pre-triggering + stems programados + relevo (usa F0 y F4)

### Cambios

- [MODIFY] `src/audio/DeckPlayer.h/.cpp`
  - `struct PendingAction { enum Type { JumpSection, LoopSection, StopAtBoundary,
    StemSet } type; int sectionIndex; int stemIndex; float stemGain; int order; };`
  - Anillo lock-free de 8 con `std::atomic<int>` head/tail (escritura solo desde
    hilo de mensajes; drenado solo en el hilo de audio). `enqueueAction(...)`
    devuelve false si está lleno; `clearPendingActions()` en `loadFile` y en seek
    iniciado por usuario.
  - Drenado en `getNextAudioBlock`: si la posición cruza `sections[idx].startSec`
    (comparación por bloque, sin locks) ejecutar en orden:
    JumpSection → `applyPendingSeek(start)`; LoopSection → `setLoop(...)`;
    StopAtBoundary → `pause()`; StemSet → `stemGain[i].store(gain)`.
  - `pendingPreview()`: copia de la cola para pintar los numeritos.
- [MODIFY] `src/ui/ScrollingWaveform.cpp`
  - `Cmd/Ctrl+clic` en una banda de sección → `enqueueAction(JumpSection, idx)`
    con badge numerado sobre la banda (1, 2, ...); clic normal sigue siendo seek.
- [MODIFY] `src/ui/DeckComponent.h/.cpp`
  - Shift+clic en `stemButtons` (src/ui/DeckComponent.h:228) → encola
    `StemSet` con ganancia invertida en el borde de la sección actual (el
    «a capela en la próxima frase» de djay); el botón muestra un borde con el
    orden de cola.
  - Shift+clic en PLAY → encola `StopAtBoundary` para ese deck (y en el otro
    deck encola arranque — ver relevo abajo).
- Relevo automático entre platos ([MODIFY] `src/audio/AudioEngine.h/.cpp` o en
  `DjMixer`): flags por deck `stopAtSectionEnd` / `startAtSectionEnd`; cuando el
  hilo de audio detecta el cruce del borde del deck A con `stopAtSectionEnd`:
  pausa A y, si B tiene `startAtSectionEnd`, arranca B. UI: Shift+PLAY en A y
  Shift+PLAY en B encolan ambos flags (botones parpadean hasta ejecutarse). El
  crossfader queda manual (djay lo mueve solo; fuera de alcance M).
- [MODIFY] `src/midi/MidiMapping.cpp`
  - Acciones shifted con la capa de F4: `deck1_queue_jump_drop`,
    `deck1_queue_loop_section`, `deck1_stop_at_boundary`,
    `deck2_start_at_boundary` (defaults por perfil solo donde haya pads libres).

### Verificación F7

1. Harness (sin audio real, con fixture de transporte): encolar JumpSection en
   t=9.9 con sección en t=10 → tras el bloque que cruza 10.0 la posición es el
   inicio de la sección; orden respetado con 3 acciones; anillo lleno rechaza la
   9ª; `clearPendingActions` en load; StemSet escribe el gain atómico.
2. Build Release 0/0 + relaunch.
3. QA nativo: Cmd+clic en DROP y luego en OUTRO → la pista salta sola en cada
   borde; Shift+clic en VOC → a capela automática al terminar la sección;
   Shift+PLAY en ambos decks → relevo en el borde; todo con las manos fuera del
   teclado.

---

## Fase 8 — Ordenar biblioteca por estructura (usa F0)

### Cambios

- [MODIFY] `src/ui/LibraryComponent.cpp`
  - El `BackgroundBpmScanner` (src/ui/LibraryComponent.cpp:796) encadena, tras
    BPM+key: si la pista no tiene `sections` en cache, corre `SectionAnalyzer`
    (mismo worker, prioridad baja, guardado throttled). Esto llena la firma de
    estructura de toda la biblioteca sin bloquear el escaneo.
  - Nueva opción de orden en el menú del header: «ESTRUCTURA» → agrupar por
    `structureSignature` (orden de grupo: Intro/Verso/Chorus/Drop... duración
    normalizada) y por título dentro del grupo; icono de estructura en la celda
    de título (4-6 guiones de colores por tipo de sección).
- [MODIFY] `src/services/LibraryCacheManager.h/.cpp`
  - Ya incluido en F0 (`structureSignature`); `updateSections` lo recalcula.

### Verificación F8

1. Harness: firma de estructura estable para la pista sintética de F0
   (`I2-V8-B2-D8-O2` normalizada); dos tracks con la misma firma quedan
   adyacentes en el orden.
2. Build Release 0/0 + relaunch.
3. QA nativo: ordenar por estructura agrupa a capelas/outros largos; el escaneo
   en lote no congela la UI (secciones se pintan a medida que llegan).

---

## Fase 9 — Filtro como macro de efectos

### Cambios

- [MODIFY] `src/audio/DeckFxChain.h/.cpp`
  - `FxSlot` (src/audio/DeckFxChain.h:33): nuevos atómicos
    `int modSource { -1 }` (0 = filtro del canal, -1 = off),
    `float modDepth { 0.0f }`, `int modTarget { 0 }` (0 = wetDry, 1 = parameter)
    y `float macroFilter { 0.0f }` (escrito por el mixer cada bloque).
  - En `process()`: `efectivo = base + modDepth * macroFilter` (clamp 0..1) antes
    de usar `wetDry`/`parameter`; los atómicos base se conservan intactos (el
    knob de la UI sigue mostrando el valor base).
- [MODIFY] `src/audio/DjMixer.cpp`
  - Antes de `fxChain.process`: `slot.macroFilter = channel.filterKnob.load()`
    (sin locks, sin asignaciones).
- [MODIFY] `src/ui/FxSlotComponent.h/.cpp`
  - Mini-toggle «FILT» + profundidad por slot (visible al activar): enciende
    `modSource=0` y ajusta `modDepth` (default 0.25). La UI no toca los atómicos
    base al modular.
- Persistencia: settings.json `fxMacro` (array por deck+slot:
  `{ "modSource", "modDepth", "modTarget" }`), leído/escrito en
  `FxPanelComponent` (mismo patrón que el resto de settings).
- Fuera de alcance explícito: enrutar el efecto a un solo stem (L, requiere
  cadena FX por buffer de stem) y el combo filtro+FX completo de djay.

### Verificación F9

1. Harness: con `macroFilter=+1` y `modDepth=0.5`, el parámetro efectivo pasa de
   0.5 a 1.0 (clamp); con `modSource=-1` no cambia nada; el proceso no asigna
   memoria (revisar código, sin new en el path).
2. Build Release 0/0 + relaunch.
3. QA nativo: girar FILTER con el link activo en Echo → el eco reacciona; el knob
   de parámetro del slot sigue mostrando el valor base; sin regresión en EQ/FX.

---

## Plan de verificación global

1. Cada fase termina con: build Release 0 errores / 0 warnings propios, auto-
   relaunch de la app y chequeo del proceso (regla del proyecto).
2. Los harness offline de cada fase quedan documentados en `walkthrough.md` con
   su ruta temporal y resultados.
3. Al cierre de la última fase: QA nativa integral sobre una sesión real
   (2 bandejas + MIDI + stems + ondas) verificando que las fases conviven.

## Criterios de aceptación globales

- CA1: ninguna fase introduce asignaciones ni locks en el callback de audio.
- CA2: la biblioteca, los decks y el cache siguen usando la misma firma de
  validez (modTime/size); archivos `library_cache.json` viejos cargan sin
  migración manual.
- CA3: cada funcionalidad nueva es opcional/ocultable cuando su análisis no está
  listo (nunca bloquea ni muestra datos inventados).
- CA4: las 71 acciones MIDI actuales y los defaults de fábrica siguen
  funcionando sin cambios salvo los explícitamente nuevos.
- CA5: 0 warnings propios en cada build Release.

## Fix de arranque: overflow del AudioIODeviceCombiner de JUCE (aprobado por el usuario)

### Contexto

Tras el build de F1 la app abortaba de forma intermitente en sitios sin relación
entre sí: corrupción de la free-list de malloc, `~DynamicObject`, Keychain,
ColorSync y subida de textura en AGXMetal. Ninguno de esos sitios es el culpable:
son víctimas de un heap ya corrompido.

AddressSanitizer (build separado en `build-asan`, JUCE reutilizado con
`FETCHCONTENT_SOURCE_DIR_JUCE`) dio la causa exacta:

```
ERROR: AddressSanitizer: heap-buffer-overflow
WRITE of size 2048 at 0 bytes after 1296-byte region
  #1 AudioIODeviceCombiner::DeviceWrapper::audioDeviceIOCallbackWithContext
  #2 CoreAudioInternal::audioCallback
allocated by:
  #1 CoreAudioInternal::allocateTempBuffers
  #3 CoreAudioIODevice::open
  #5 AudioIODeviceCombiner::open
  #6 AudioIODeviceCombiner::restart
```

El dispositivo por defecto del sistema es el casco Bluetooth OneOdio A70, que
expone entrada (1 canal, 16 kHz) y salida (2 canales, 44.1 kHz) como device IDs
distintos. En `juce_CoreAudio_mac.cpp:2250`, `createDevice()` solo evita el
combinador si `inputDeviceID == outputDeviceID`; al diferir, construye
`AudioIODeviceCombiner`, que dimensiona los temp buffers con el `bufferSize` de un
dispositivo mientras el callback del otro entrega más samples. Es un bug de JUCE
8.0.6, **no de F0 ni de F1**: ninguna de las dos fases toca el código de
dispositivos de audio.

Descartado durante el diagnóstico: objetos stale / ODR (los `.o` huérfanos con
sufijo « 2» son del 5 dic y no aparecen en `link.txt`), índices fuera de rango en
los hot cues, carreras en `sections` (todos los escritores y pintores son del hilo
de mensajes), y el contenido de `library_cache.json` / `midi_mapping.json`
(restaurados, la app sigue viva con ambos). Guard Malloc no lo señala como
overflow lineal.

### Cambios

- `[MODIFY]` `src/audio/AudioEngine.cpp`:
  - `#include <CoreAudio/CoreAudio.h>` bajo `JUCE_MAC`.
  - Helper `defaultInputAndOutputShareDevice()` en el namespace anónimo: compara
    `kAudioHardwarePropertyDefaultInputDevice` y
    `kAudioHardwarePropertyDefaultOutputDevice` con `AudioObjectGetPropertyData`.
    Compara device IDs, no nombres: el setup de JUCE reporta el mismo nombre
    («OneOdio A70») para ambos aunque los IDs difieran.
  - `openDefaultAudioDevice()`: pide 0 entradas en macOS cuando los IDs difieren,
    en lugar de 2. Sin canales de entrada JUCE no construye el combinador. El
    fallback a `(0, 4)` y `micAvailable` ya existían; `Array::operator[]` de JUCE
    es seguro ante índice −1 (`getValueWithDefault`), así que la ruta sin entradas
    devuelve el dispositivo de salida puro.

### Verificación

- Build Release: 0 errores, 0 warnings propios (solo el warning previo de ONNX
  Runtime macOS 14.0 frente al target 13.3).
- Build ASan incremental: 0 errores. La app ASan corre 60 s con **cero reportes de
  AddressSanitizer**; antes del fix caía en menos de 45 s con el overflow.
- App Release relanzada y en ejecución.

### Alcance y coste

El micrófono no se activa cuando entrada y salida por defecto son dispositivos
distintos (caso Bluetooth). Con un dispositivo único (DDJ-SB2, bocinas del Mac si
comparten ID) el comportamiento no cambia. La guarda cubre la apertura por defecto;
una selección manual posterior en Settings que vuelva a mezclar dispositivos
distintos queda fuera de este fix.

## Estado: F0 Y F1 IMPLEMENTADAS Y VERIFICADAS OFFLINE — QA INTERACTIVO PENDIENTE

Autorización explícita recibida: «adelante» para F0 y «arranca con la siguiente
fase» para F1. El fix del combinador de audio se aprobó aparte, eligiendo
«Evitar el combinador» entre las tres opciones presentadas.

- F0: 182 comprobaciones de motor/cache más 73 de integración, 72 capturas
  nativas, build Release sin errores ni warnings propios y app relanzada.
- F1: 63 comprobaciones de integración (8 cues en `DeckPlayer`, round-trip y
  migración de caché de 4→8, acciones MIDI 5–8, layout de 8 pads en clásico y
  ONDA), 4 capturas nativas, sin reportes de AddressSanitizer. Ancho de pad
  medido: 29 px en clásico y 30 px en ONDA (mínimo táctil 28 px).
- Build Release de F1: 0 errores, 0 warnings propios; app relanzada (PID 23449).
- Fix de audio: build Release limpio y build ASan sin reportes tras 60 s; app
  Release relanzada y en ejecución.

La sesión interactiva con música/controladora reales permanece pendiente; las
etiquetas de sección son heurísticas sin precisión semántica medida.
Se detiene aquí para revisión. F2–F9 todavía no implementadas; sin commits,
push, cambios de versión ni cambios en la web.

---

## Fase 10 — Selector de columnas de la biblioteca (mostrar/ocultar)

request_feedback: true
user_facing: true

### Contexto y decisiones del usuario (2026-12-10)

Hallazgos en el código actual:

- Solo 3 columnas (`#`, icono, `CARGAR`) llevan `appearsOnColumnMenu`
  (src/ui/LibraryComponent.cpp:1219-1224), así que el menú nativo de clic
  derecho del header solo ofrece esas tres: las 8 columnas de datos
  (TÍTULO, ARTISTA, ÁLBUM, DURACIÓN, BPM, KEY, VALORACIÓN, ESTRUCTURA) no se
  pueden ocultar.
- `restoreColumnLayout()` (src/ui/LibraryComponent.cpp:1445) rechaza el layout
  completo si alguna columna tiene `visible="false"`, de modo que ocultar una
  columna hoy se pierde al reabrir la app.
- `tableColumnsChanged()` (src/ui/LibraryComponent.cpp:1506) está vacío: un
  cambio de visibilidad solo se guardaría al destruir el componente.
- `defaultWidths[10]` indexado por id (src/ui/LibraryComponent.cpp:1572) lee
  fuera de rango con el id 11 (ESTRUCTURA) en el doble clic de borde.

Decisiones del usuario (AskUserQuestion):

1. Botón visible «COLUMNAS» en la barra de la biblioteca **y** clic derecho en
   el header con todas las columnas.
2. Se puede ocultar cualquier columna salvo la última visible.
3. No se habilita el reordenamiento por arrastre (D9 sigue vigente).

### Cambios

- [MODIFY] `src/ui/LibraryComponent.h`
  - Nuevo miembro `DjButton columnsBtn;` junto a `addBtn` (línea 207).
  - Métodos privados nuevos: `void showColumnChooser();`,
    `void applyColumnVisibility(int columnId, bool shouldBeVisible);`,
    `int countVisibleColumns() const;`,
    `void enforceAtLeastOneVisibleColumn();`,
    `void saveColumnLayoutSoon();`
  - Nuevo miembro `int lastVisibleColumnId { 3 };` para poder revertir si el
    menú nativo de JUCE deja la tabla sin columnas visibles.

- [MODIFY] `src/ui/LibraryComponent.cpp`
  1. Flags (líneas 1219-1224): añadir `appearsOnColumnMenu` a `sortableFlags`
     para que las 8 columnas de datos aparezcan en el menú nativo de clic
     derecho. `fixedFlags` ya lo incluye. Sin `draggable` (D9).
  2. Botón (junto al alta de `addBtn`): `columnsBtn` con icono
     `LucideIcons::IconType::Sliders` (ya existe en el enum: no se añaden
     iconos ni archivos nuevos), texto «COLUMNAS», `setFontSize(11.0f)`,
     `setCornerRadius(3.0f)`, los mismos `setCustomColours` que `addBtn`,
     tooltip bilingüe «Elige qué columnas mostrar» / «Choose which columns to
     show» y `onClick = [this]() { showColumnChooser(); }`.
  3. `showColumnChooser()`: `juce::PopupMenu` con las 11 columnas en el orden
     visual actual (ids 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 10), cada ítem con
     `isTicked = header.isColumnVisible(id)`; si solo queda una visible, ese
     ítem se añade deshabilitado; separador e ítem «Mostrar todas»
     (id reservado 1000). `showMenuAsync` con callback que llama a
     `applyColumnVisibility` o muestra todas.
  4. `applyColumnVisibility(id, visible)`: si `!visible` y
     `countVisibleColumns() <= 1`, no hace nada; en el resto,
     `table.getHeader().setColumnVisible(id, visible)`.
  5. `enforceAtLeastOneVisibleColumn()`: si `countVisibleColumns() == 0`,
     vuelve a mostrar `lastVisibleColumnId` (cubre el menú nativo de JUCE, que
     no pasa por nuestro callback). En cada cambio con columnas visibles se
     actualiza `lastVisibleColumnId`.
  6. `tableColumnsChanged()` (línea 1506): pasa a llamar
     `enforceAtLeastOneVisibleColumn()`, `table.updateContent()`,
     `table.repaint()` y `saveColumnLayoutSoon()`, respetando
     `suppressLayoutSave`.
  7. `saveColumnLayoutSoon()`: `layoutSaveTimer.startTimer(300)` (mismo
     throttle que el resize).
  8. `restoreColumnLayout()` (línea 1445): se elimina el rechazo de
     `visible="false"`; se mantienen las validaciones de id (1..11), ids
     duplicados y rangos de ancho; se exige `columnCount` 10 u 11 con todas las
     ids presentes; se añade la condición «al menos una columna visible» y se
     llama a `enforceAtLeastOneVisibleColumn()` tras `restoreFromString`.
  9. `mouseDown()` (línea 1572): `defaultWidths` pasa a tabla por id de 11
     entradas (ids 1..11) para que el doble clic en el borde de ESTRUCTURA no
     lea fuera de rango.
  10. `resized()` (líneas 2870-2873): `columnsBtn` a la derecha de `addBtn`
      (96 px + 4 px de separación) y `searchBox` conserva el resto con
      `reduced(2, 0)`.

### Fuera de alcance

- Reordenar columnas arrastrando el header (D9 sigue vigente).
- Columnas nuevas o cambios de anchos por defecto.
- Nada en el hilo de audio ni en `library_cache.json`.

### Verificación

1. Build Release (`cmake --build build`): 0 errores, 0 warnings propios.
2. Auto-relaunch (`pkill -f DiscNativePro || true`, `open
   build/DiscNativePro_artefacts/Release/DiscNativePro.app`, `pgrep -fl`).
3. QA manual:
   - El botón «COLUMNAS» abre el menú con las 11 columnas y sus checks.
   - Ocultar BPM/KEY/ESTRUCTURA: desaparecen header y celdas; el orden y el
     ancho del resto no cambian; el ordenamiento por columna sigue funcionando.
   - Con una sola columna visible, su ítem aparece deshabilitado (botón) y el
     clic derecho la revierte al instante.
   - «Mostrar todas» restaura las 11 columnas.
   - Clic derecho en el header lista ahora todas las columnas.
   - Cerrar y reabrir la app: la visibilidad elegida se conserva en
     settings.json (`libraryColumnLayout`).
   - Un layout antiguo de 10 columnas y un layout con columnas ocultas cargan
     sin descartarse.
   - Doble clic en el borde de ESTRUCTURA: ancho por defecto correcto, sin
     crash.
   - 1280×800 con el panel Automix abierto: el buscador conserva ancho usable y
     la barra queda simétrica.
   - Sin regresión en selección múltiple ni en el arrastre a playlists.

### Estado

Aprobada por el usuario («procede», 2026-12-10) e implementada: build Release
con 0 errores y 0 warnings propios, app relanzada (PID 28985). Detalle y lista
de QA interactivo pendiente en `walkthrough.md` (sección «Fase 10 — Selector de
columnas de la biblioteca»).

---

## Fase 11 — Cobertura de traducciones en los developments F0–F10

request_feedback: true
user_facing: true

### Contexto

Auditoría de solo lectura (2026-12-10) de todos los developments con texto o
label. Mecanismo de la app: `LanguageManager::tr` / `trUtf8` / `TR` +
`rememberTranslation`; al cambiar el idioma, `notifyListeners()` invoca
`languageChanged()` en cada listener y `refreshTooltips()` re-sustituye tooltips
por coincidencia exacta (src/services/LanguageManager.cpp:142-145).

### Ya se adapta (verificado, sin cambios necesarios)

- **SectionPanelComponent (F5)**: `refresh()` lee `isSpanish()` en cada llamada
  (src/ui/SectionPanelComponent.cpp:26); nombres de sección, «compás/compases» y
  tooltip se construyen en el idioma activo.
- **ScrollingWaveform / VerticalWaveform (F5)**: `sectionName(type, isSpanish())`
  en tiempo de paint (src/ui/ScrollingWaveform.cpp:369,
  src/ui/VerticalWaveform.cpp:332).
- **MidiMappingTableComponent (F4/F5/F7)**: listener + `refreshLanguage()`
  (src/ui/MidiMappingTableComponent.cpp:254-274) y nombres de acción ES/EN
  elegidos en paint (431, 614, 655).
- **MidiMapping (F4/F5/F7)**: cada acción registra `nameEs`/`nameEn`
  (src/midi/MidiMapping.cpp:111-112).
- **FxSlotComponent / FxPanelComponent (F9)**: tooltips con `trUtf8`; «FILT»,
  «ON», «D»/«W», nombres de FX y textos de parámetro son neutros.
- **SettingsModalComponent (F6)**: `refreshLanguage()` (860+) re-traduce el
  toggle Magic Cues (916) y el par bilingüe del buscador (2039).
- **LibraryComponent**: `refreshLanguage()` (1755) cubre columnas 3, 4, 5, 6, 9
  y 10, `addBtn`, placeholder, botones Automix, cola, tooltips del rail y título
  de carpeta; los menús contextuales (2626-2650) y `showColumnChooser()` (1537)
  se construyen bajo demanda con `trUtf8` / nombres del header.
- **AIMatchView / YouTubeLibraryView / UsbLibraryView / SoundCloudLibraryView**:
  listener + `refreshLanguage()`.

### Gaps encontrados

- **G1 (UI, no solo traducción) — MAG/SEC/JMP sin texto visible.** `DjButton`
  (src/ui/DjButton.h:10-13) pasa el nombre a `juce::Button` pero no a
  `buttonText`, y `paintButton` dibuja `buttonText` (vacío). Los tres botones se
  declaran con texto en el constructor (src/ui/DeckComponent.h:209, 225, 226) y
  nunca reciben `setText`, así que hoy se pintan vacíos.
- **G2 — LibraryComponent::refreshLanguage() no cubre F8 ni Fase 10.** La
  columna 11 «ESTRUCTURA» (src/ui/LibraryComponent.cpp:1250) y el botón
  «COLUMNAS» (1210) quedan en español al pasar a inglés; el menú del selector
  usa los nombres del header y hereda el problema.
- **G3 — Tooltip de stems (F7) compuesto y con nombres solo en inglés.**
  src/ui/DeckComponent.cpp:521-525 concatena `trUtf8(...) +
  DeckPlayer::stemName(i) + trUtf8(...)`, y `stemName`
  (src/audio/DeckPlayer.h:97) devuelve `{"vocals","drums","bass","other"}`.
  `refreshTooltips()` solo sustituye coincidencias exactas, así que un tooltip
  compuesto nunca se re-traduce.
- **G4 — `DeckComponent::languageChanged()` incompleto**
  (src/ui/DeckComponent.cpp:555): solo actualiza título/artista cuando no hay
  pista cargada y repinta; no re-aplica los tooltips compuestos.
- **G5 — Tooltip del badge de tonalidad (F2) compuesto**
  (src/ui/DeckComponent.cpp:1839-1843): solo se reconstruye cuando cambia el
  texto del badge, por lo que puede quedarse en el idioma anterior.

### Cambios propuestos

`[MODIFY]` src/ui/DeckComponent.cpp

1. Constructor: `magicCuesButton.setText("MAG")`,
   `phraseLoopButton.setText("SEC")`, `phraseJumpButton.setText("JMP")`
   (textos neutros; el problema es de visibilidad, no de idioma).
2. Helper estático de archivo `stemLabel(int index)` que devuelve el nombre del
   stem en el idioma activo con `LanguageManager::trUtf8` (ES: voz / batería /
   bajo / otros · EN: vocals / drums / bass / other) y método privado
   `updateStemButtonTooltips()` que re-aplica los cuatro tooltips; se invoca en
   el constructor y en `languageChanged()`.
3. `languageChanged()`: añadir `updateStemButtonTooltips()` y
   `refreshKeyBadge(true)` para reescribir el tooltip del badge en el idioma
   actual.

`[MODIFY]` src/ui/DeckComponent.h

4. Declarar `void updateStemButtonTooltips();` en la sección privada.

`[MODIFY]` src/ui/LibraryComponent.cpp

5. `refreshLanguage()`: añadir
   `table.getHeader().setColumnName(11, LanguageManager::trUtf8("ESTRUCTURA", "STRUCTURE"))`
   y `columnsBtn.setText(LanguageManager::trUtf8("COLUMNAS", "COLUMNS"))`. El
   constructor ya llama a `refreshLanguage()` (línea 1408), así que cubre
   arranque y cambio de idioma.

### Fuera de alcance

- No se toca `DeckPlayer::stemName` (su único consumidor es este tooltip) ni el
  motor de audio.
- No se modifica `LanguageManager` ni el mecanismo de `refreshTooltips()`: los
  tooltips compuestos se re-aplican desde `languageChanged()`.
- No se traducen términos técnicos neutros (nombres de FX, divisiones rítmicas,
  MAG/SEC/JMP, STEMS, VOC/DRM/BAS/OTH).
- Los mensajes de estado ya emitidos (`setQueueMessage`) no se re-traducen
  retroactivamente: se construyen con `trUtf8` en el momento de emitirse.
- Sin cambios de versión, commits, push, CI ni en DiscNativeProWeb.

### Verificación

1. Build Release (`cmake --build build`): 0 errores, 0 warnings propios.
2. Auto-relaunch (`pkill -f DiscNativePro || true`, `open
   build/DiscNativePro_artefacts/Release/DiscNativePro.app`, `pgrep -fl`).
3. QA manual:
   - Los botones MAG, SEC y JMP muestran su texto.
   - Ajustes → Idioma → English: la cabecera «ESTRUCTURA» pasa a «STRUCTURE»,
     el botón «COLUMNAS» a «COLUMNS» y el menú del selector lista los nombres en
     inglés; al volver a Español se restauran.
   - Con stems separados, el tooltip de cada botón de stem aparece en el idioma
     activo (con el nombre del stem traducido) y cambia al alternar el idioma
     sin reiniciar la app.
   - Con una pista modulando («Δ» en el badge), el tooltip de tonalidad cambia
     de idioma al alternar.
   - Sin regresión en el resto de tooltips ni en los textos ya traducidos.

### Estado

Aprobada por el usuario («procede», 2026-12-10) e implementada: build Release con
0 errores y 0 warnings propios, app relanzada (PID 39883). Verificación con
captura nativa de la ventana y `tools/check-button-tooltips.sh`, además de la
lista de QA interactivo pendiente, en `walkthrough.md` (sección «Fase 11 —
Cobertura de traducciones en los developments F0–F10»).

## Fase 12 — Fila KEY / BEAT GRID legible en modo ONDA

request_feedback: true
user_facing: true

### Problema (reportado por el usuario, 2026-12-11)

En modo ONDA «casi desaparece la fila de KEY y BEAT GRID». Causa: presupuesto
de altura insuficiente en la fila de decks.

El `DeckComponent` en ONDA exige, en el peor caso (panel de secciones visible +
fila de stems visible, p. ej. pista con stems separados):

| bloque | px |
|---|---|
| márgenes `reduced(8, 6)` | 12 |
| header (track + bpm) | 44 + 6 |
| overview waveform | 28 + 6 |
| panel de secciones (F5) | 22 + 4 |
| fila hot cues | 28 + 6 |
| fila stems (F2) | 22 + 4 |
| fila performance | 24 + 6 |
| bloque inferior (transporte 36 + 8 + KEY 28 + 8) | 80 |
| **total** | **292** |

`MainComponent::resized()` recorta esa fila a 260 px (src/ui/MainComponent.cpp:830,
decisión P75) → faltan 32 px. Como el bloque inferior es el último tallado
(src/ui/DeckComponent.cpp:2346-2347), absorbe todo el déficit: `bottomSection`
recibe 48 px en vez de 80, y tras el transporte (36) y el separador (8) la
`keyRow` (28 solicitados) queda en **4 px** → los botones KEY / Δ / BEAT GRID se
dibujan casi nulos.

En el caso sin stems ni panel de secciones (240 px solicitados) hoy sí caben,
por eso se ve bien con pistas sin analizar y mal con stems cargados.

### Decisiones aprobadas por el usuario

1. **Subir la franja decks+mixer de 260 → 300 px** (no compactar filas internas).
   Coste asumido: el browser pierde ~40 px de alto; sigue respetando su mínimo
   de 190 px.
2. **Guarda con mínimo razonable** para ventanas bajas: la fila KEY no puede
   colapsar; se sacrifica aire y rueda del jog antes que la legibilidad.

### Cambios propuestos

**[MODIFY] `src/ui/MainComponent.cpp`**

- En el namespace anónimo (líneas 224-232) agregar:

  ```cpp
  // Alto fijo de la fila decks+mixer en modo ONDA. Una sola constante porque
  // libHeight (línea ~801) y el recorte de la franja (~830) deben usar la misma
  // base: si divergen, la fila KEY/BEAT GRID se come el déficit (P75 → F12).
  constexpr int kWaveDeckRowHeight = 300;
  ```

- `resized()`: sustituir el literal `260` por `kWaveDeckRowHeight` en la fórmula
  de `libHeight` y en `area = area.removeFromTop(juce::jmin(260, area.getHeight()))`,
  y actualizar los comentarios P75 para que digan 300 (no borrar la referencia
  histórica).

**[MODIFY] `src/ui/DeckComponent.cpp`** — `resized()`, bloque inferior (2343-2390)

- Reemplazar `const int bottomHeight = ondaMode ? 36 + 8 + 28 + 8 : 36;` por un
  cálculo que recorte los aires y luego la fila, con suelo de 20 px:

  ```cpp
  // F12: en ventanas cortas el bloque inferior era lo último en tallarse y la
  // fila KEY/GRID terminaba en ~4 px. Primero se comen los aires (8→4) y luego
  // la propia fila, con un mínimo de 20 px legible; el déficit restante lo
  // absorbe el jog wheel.
  int keyGap = 8, keyRowH = 28, keyAir = 8;
  if (ondaMode)
  {
      const int wanted = 36 + keyGap + keyRowH + keyAir;
      if (const int avail = area.getHeight(); avail < wanted)
      {
          keyGap = keyAir = 4;
          keyRowH = juce::jmax(20, avail - 36 - 8);
      }
  }
  const int bottomHeight = ondaMode ? 36 + keyGap + keyRowH + keyAir : 36;
  ```

- Usar `keyGap` / `keyRowH` / `keyAir` en los tres `removeFromTop` literales de
  la rama ONDA (líneas 2373, 2376 y 2389) para que reserva y reparto coincidan.

Con 300 px el peor caso (292) cabe con 8 px de holgura, así que la guarda no
activa en la ventana estándar; sólo actúa al achicar la ventana por debajo de
~300 px de alto para la franja.

### Fuera de alcance

- No se cambia el alto de las filas internas (hot cues, stems, performance,
  transporte) ni el de la franja de ondas (`wavesHeight`, P75).
- No se toca el layout del modo clásico (2 Bandejas), que usa `bottomHeight = 36`
  y apila KEY/GRID en la columna lateral.
- No hay cambios en audio, ni en el callback de tiempo real.
- Mismos valores en macOS/Windows/Linux: `resized()` es código compartido, no hay
  ramas por plataforma.

### Verificación

1. `cmake --build build -j8` → 0 errores y 0 warnings propios ( única excepción
   conocida: `ld: warning: ... libonnxruntime.1.dylib ... newer version 14.0`).
2. Relanzar la app (regla de relanzamiento de AGENTS.md) y capturar la ventana
   nativa con la técnica ya usada en F11 (`screencapture -x -l<windowID>` +
   recorte Swift).
3. Comprobar visualmente, en ONDA y con una pista con stems separados + panel de
   secciones visible: fila KEY/BEAT GRID completa (≈28 px), KEY / ▼0▲ / BEAT GRID
   legibles y clicables, sin solaparse con transporte ni con el borde del deck.
4. Comprobar que el browser sigue con ≥190 px y sin huecos/recortes nuevos, y que
   el mixer central no se deforma con 300 px de alto.
5. Volver a modo 2 Bandejas y confirmar que KEY/GRID laterales quedan igual que
   antes (regresión nula en el modo clásico).
6. QA interactivo (usuario): arrastrar la ventana a alto mínimo y verificar que
   la fila KEY no desaparece.

### Estado

Aprobada por el usuario («procede», 2026-12-11) e implementada: build Release con
0 errores y 0 warnings propios, app relanzada (PID 53047). Medición real con log
temporal ya retirado: `deckRowH=300`, `bottomH=80`, `keyRowH=28`, `libH=302`; en
el primer `resized()` sin alto la guarda actúa (`keyRowH=20`). Capturas en
`/tmp/dnp_fase12_onda.png` (ONDA) y `/tmp/dnp_fase12_final.png` (build final).
Detalle y QA interactivo pendiente en `walkthrough.md` (sección «Fase 12 — Fila
KEY / BEAT GRID legible en modo ONDA»).

---

# Correcciones de la auditoría — Lote 1 (diff F0–F12) + Lote 2 (preexistentes) — 2026-12-11

request_feedback: true
user_facing: true

## Objetivo y contexto

Dos revisiones independientes del trabajo sin commitear (37 archivos, +5.048/−270
en `axel-molina/djay-pro6-sm-plan` → ahora `axel-molina/v1.4.1`) convergieron en
un mismo núcleo: la arquitectura de audio y de secretos está sólida, y el riesgo
real está en **concurrencia/lifetimes de UI+MIDI+audio** y en la **cadena de
suministro de los ejecutables que la app baja y corre**.

Este plan corrige los defectos **verificados línea por línea en el código**. Cada
entrada cita archivo:y línea comprobada en el árbol de trabajo actual, no en el
informe original. Las afirmaciones del informe externo que no se sostuvieron
(quedan listadas en «Descartado» al final) no generan cambios.

Alcance: dos lotes. El Lote 1 son defectos introducidos o amplificados por el diff
sin commitear. El Lote 2 son bugs preexistentes de alto impacto que las mismas
revisiones confirmaron. Ningún cambio toca CI, dependencias, versiones ni el repo
hermano `DiscNativeProWeb`.

## Decisiones ya tomadas por el usuario (2026-12-11)

1. **M2** → subir el mínimo de ventana a **1120 px** (no modo compacto, no dejarlo).
2. **A3** → **debounce + worker en segundo plano** (no solo debounce, no aligerar payload).

---

# Lote 1 — defectos del diff sin commitear

## 1.1 [A1] MIDI Learn ejecuta UI y disco en el hilo MIDI — crítico

**Verificado.** `MidiManager::handleIncomingMidiMessage` (callback de JUCE = hilo
MIDI) llama `processLearningMessage` en [src/midi/MidiManager.cpp:977](src/midi/MidiManager.cpp#L977).
Ese método es **nuevo en F7** y en [src/midi/MidiMapping.cpp:338-381](src/midi/MidiMapping.cpp#L338):

- :371 `if (auto* a = findAction(targetId)) a->requiresShift = shiftHeld;` — correcto.
- :377 `onLearningFinished(targetId, findAction(targetId)->binding)` — **desreferencia
  sin null-check**. Si la acción desapareció entre :371 y :377 (importación de un
  preset, limpieza), es un crash.
- :379 `saveToUserFile()` — **E/S de disco en el hilo MIDI**.
- :374 `setBinding` → `onMappingChanged` → `callAsync` (ya correcto,
  [src/ui/MidiMappingTableComponent.cpp:226-228](src/ui/MidiMappingTableComponent.cpp#L226)).

Y en [src/ui/MidiMappingTableComponent.cpp:229-240](src/ui/MidiMappingTableComponent.cpp#L229)
el comentario de :224-225 dice *«las actualizaciones de UI se postergan al hilo de
mensajes»* pero `onLearningStarted` (:233-234) y `onLearningFinished` (:237-238)
hacen `table.updateContent(); table.repaint();` **directamente**, y solo
`handleLearningFinished` va envuelto en `callAsync` (:239). Mismo patrón de
comentario-que-miente que A2.

**Cambio — [MODIFY] `src/midi/MidiManager.cpp`**

Agregar un miembro `std::atomic<bool> learnHandoffPending { false };` en
`src/midi/MidiManager.h` y reescribir el bloque :974-979:

```cpp
    // 1. Process MIDI Learn if active
    // A1: el aprendizaje muta la tabla de mappings y guarda el preset en disco.
    // Ambos son del hilo de mensajes: el hilo MIDI solo entrega el mensaje y
    // reclama la siguiente llegada para no duplicar el aprendizaje durante el
    // traspaso (isLearning() sigue siendo true hasta que el worker lo apaga).
    if (mappingManager.isLearning())
    {
        if (!learnHandoffPending.exchange(true))
        {
            const bool shift = shiftHeld.load();
            juce::MessageManager::callAsync([this, message, shift]() mutable
            {
                learnHandoffPending.store(false);
                mappingManager.processLearningMessage(message, shift);
            });
        }
        return;
    }
```

**Cambio — [MODIFY] `src/midi/MidiMapping.cpp`** (`processLearningMessage`, :367-380)

```cpp
    juce::String targetId = learningActionId;
    learningActive = false;
    learningActionId = {};

    // A1: findAction puede devolver nullptr si el preset se importó o se limpió
    // entre el inicio del aprendizaje y este mensaje. Sin guarda, la línea del
    // callback desreferenciaba un puntero nulo.
    auto* action = findAction(targetId);
    if (action == nullptr)
    {
        if (onLearningFinished)
            onLearningFinished(targetId, {});
        return false;
    }

    action->requiresShift = shiftHeld;
    setBinding(targetId, newBinding);

    if (onLearningFinished)
        onLearningFinished(targetId, action->binding);

    // Ya se ejecuta en el hilo de mensajes (ver MidiManager.cpp): el guardado
    // del preset deja de bloquear el hilo MIDI.
    saveToUserFile();
    return true;
```

**Cambio — [MODIFY] `src/ui/MidiMappingTableComponent.cpp`** (:229-240)

```cpp
    mappingMgr.onLearningStarted = [this](const juce::String& actionId) {
        // A1: este callback llega desde el hilo de mensajes (MidiManager lo
        // posterga con callAsync); updateContent/repaint van dentro también.
        juce::MessageManager::callAsync([this, actionId]() {
            if (const auto* def = mappingMgr.findAction(actionId))
                previousBinding = def->binding;
            learningActionId = actionId;
            table.updateContent();
            table.repaint();
        });
    };
    mappingMgr.onLearningFinished = [this](const juce::String& actionId) {
        juce::MessageManager::callAsync([this, actionId]() {
            table.updateContent();
            table.repaint();
            handleLearningFinished(actionId);
        });
    };
```

Nota: `processLearningMessage` sigue pudiendo llamar `saveToUserFile()` en el hilo
de mensajes. Es un JSON pequeño y los demás caminos de la UI ya hacen lo mismo; no
se introduce un hilo para eso.

**Fuera de alcance (ver «Diferido»):** el mutex de `MidiMappingManager` (ítem 7 del
informe externo). Con A1 el único lector en el hilo MIDI es `matchMessage`; la
mutación concurrente desde la UI es preexistente y necesita diseño propio.

## 1.2 [A2] La cola SPSC de F7 tiene dos escritores de `pendingHead` — crítico

**Verificado.** [src/audio/DeckPlayer.cpp:1347-1355](src/audio/DeckPlayer.cpp#L1347):

```cpp
void DeckPlayer::clearPendingActions()
{
    // El hilo de audio es el único que avanza la cabeza; aquí solo se vacía
    pendingHead.store(pendingTail.load(std::memory_order_acquire), std::memory_order_release);
```

El comentario es exacto sobre la intención y el código lo viola: `pendingHead` se
escribe también en el drenaje del hilo de audio (:1388
`pendingHead.store((head + 1) % pendingCapacity, ...)`). `clearPendingActions()` se
llama desde `loadFile` (:274, bajo `lock`) y desde `seek(userInitiated)` (:1265).

Ventana de carrera: el hilo de audio lee `head` en :1379 y **después** hace el
`store(head + 1)` en :1388. Si `clearPendingActions` corre en medio y pone
`head = tail`, el `store` posterior mueve la cabeza a `head + 1`, que puede quedar
por debajo de `tail` → las acciones descartadas **reviven** y se ejecutan en el
bloque siguiente (p. ej. un `StopAtBoundary` obsoleto que pausa el deck nuevo).

Esto rompe el invariante documentado del anillo: productor único (hilo de mensajes)
y consumidor único (hilo de audio) sobre `pendingHead`.

**Cambio — [MODIFY] `src/audio/DeckPlayer.cpp`** (`drainPendingActions`, :1377-1388)

```cpp
    for (;;)
    {
        const int head = pendingHead.load(std::memory_order_acquire);
        if (head == pendingTail.load(std::memory_order_acquire))
            return;

        const PendingAction& next = pendingActions[(size_t)head];
        if (pos + 1e-6 < next.targetSec)
            return;

        const PendingAction action = next;

        // A2: comparación e intercambio en un solo paso. clearPendingActions()
        // (hilo de mensajes) puede mover la cabeza entre la lectura de :1379 y
        // este store; con un store simple la cabeza retrocedía y la acción
        // revivía. Si el CAS falla, la cola fue vaciada y la acción se descarta.
        int expected = head;
        if (!pendingHead.compare_exchange_strong(expected, (head + 1) % pendingCapacity,
                                                 std::memory_order_release,
                                                 std::memory_order_acquire))
            return;

        switch (action.type)
        ...
```

`clearPendingActions()` **no cambia**: con el CAS del consumidor, `store(tail)` es
seguro porque el productor (`enqueuePendingAction`) y `clearPendingActions` corren
en el mismo hilo (mensajes), y el consumidor ya no puede pisar una cabeza movida.

Además, corregir el comentario de :1349-1350 para que diga lo que hace el código:

```cpp
    // El consumidor (hilo de audio) solo avanza la cabeza con compare_exchange,
    // así que un store aquí es seguro: si el drenaje estaba a mitad, su CAS
    // falla y la acción a medio consumir queda descartada en vez de revivir.
```

## 1.3 [M1] `languageChanged()` borra el badge «YT» — alto

**Verificado.** En modo vídeo el badge muestra `«YT»` (fijado en
[src/ui/DeckComponent.cpp:912](src/ui/DeckComponent.cpp#L912) y :1133).
`languageChanged()` llama `refreshKeyBadge(true)` en :585 y
`refreshKeyBadge` (:1858-1878) **no tiene guarda de `isVideoMode`**: con `force`
sobrescribe el texto en :169 con la tonalidad de audio (`deck.getDisplayKey()`,
típicamente `--`).

Consecuencia encadenada: `DeckComponent::getTrackKey()`
([src/ui/DeckComponent.h:86](src/ui/DeckComponent.h#L86)) devuelve
`isVideoMode ? keyBadge.getText() : deck.getTrackKey()`, y ese valor se persiste en
la biblioteca ([src/ui/MainComponent.cpp:350-357](src/ui/MainComponent.cpp#L350)).
Tras un cambio de idioma, los temas de YouTube pasan a guardarse con `--` en la
columna KEY.

**Cambio — [MODIFY] `src/ui/DeckComponent.cpp`** (`refreshKeyBadge`, :1858-1862)

```cpp
void DeckComponent::refreshKeyBadge(bool force)
{
    // M1: en modo vídeo el badge es la marca «YT», no la tonalidad. Sin esta
    // guarda, languageChanged() lo fuerza a la clave de audio y getTrackKey()
    // termina persistiendo "--" en la biblioteca para los temas de YouTube.
    if (isVideoMode)
        return;

    // F2: el badge muestra la tonalidad del tramo por el que va la reproducción.
    ...
```

No se toca `getTrackKey()`: con la guarda el badge conserva `«YT»` y el valor
persistido vuelve a ser correcto.

## 1.4 [M2] La fila de performance no cabe con la ventana al mínimo — alto

**Verificado con aritmética.** [src/Main.cpp:202](src/Main.cpp#L202)
`setResizeLimits(900, 600, 3840, 2160)`. En
[src/ui/MainComponent.cpp:826-842](src/ui/MainComponent.cpp#L826): `area.reduce(6, 4)`
deja 888 px de ancho a 900 de ventana; `mixerWidth` = 508 (clásico) o 372 (ONDA)
en :841 → `deckWidth` = 184 o 252. `DeckComponent::resized()` arranca con
`reduced(8, 6)` → **168 px** (clásico) o **236 px** (ONDA) útiles.

La fila (:2323-2340) pide, con `narrow()` = ×0.85 solo en ONDA (:2281):

| modo | fijos izquierdos | fijos derechos | total | útil | déficit |
|---|---|---|---|---|---|
| clásico | 26+32+26+30+28 = 142 | 42+34 = 76 | 218 | 168 | **50** |
| ONDA | 246×0.85 = 209 | 64×0.85 = 54 | 273 | 236 | **37** |

`removeFromLeft` clampea ([juce_Rectangle.h:535-540](build/_deps/juce-src/modules/juce_graphics/geometry/juce_Rectangle.h#L535)),
así que tras agotar el izquierdo los `removeFromRight` de SLIP (:2336) y
LoopRollSize (:2337) devuelven rectángulos vacíos y ROLL (:2340) también: **SLIP
queda en ~26 px y ROLL/LoopRollSize desaparecen**. Umbral calculado: ~1120 px
(clásico) y ~1094 px (ONDA) para que quepa ROLL con 60 px.

**Cambio — [MODIFY] `src/Main.cpp`** (:202)

```cpp
            // M2: la fila de performance de la bandeja pide ~218 px fijos
            // (clásico) o ~273 px (ONDA) más ROLL. Con 900 px de mínimo cada
            // bandeja tenía 168/236 px útiles y JUCE dejaba SLIP en 26 px y
            // ROLL/LoopRollSize en ancho 0. 1120 es el ancho donde toda la fila
            // cabe con holgura para ROLL.
            setResizeLimits(1120, 600, 3840, 2160);
```

Decisión del usuario: se prefiere subir el mínimo a perder ningún control. A 900 px
cada bandeja medía 184 px, ya inutilizable en modo clásico (mixer de 508 px).

## 1.5 [L3] `stemQueuedTarget` sobrevive a la carga de otra pista — medio

**Verificado.** `stemQueuedTarget` ([src/ui/DeckComponent.h:217](src/ui/DeckComponent.h#L217))
se fija en `queueStemChangeAtBoundary` (:1922) y se limpia en el timer cuando el
gain coincide (:1738-1741). `DeckPlayer::loadFile` llama `clearPendingActions()`
(:274) pero **la UI no lo sabe**: al cargar otra pista el fader se queda marcado
como «programado» para siempre, porque el gain ya nunca coincidirá.

**Cambio — [MODIFY] `src/ui/DeckComponent.cpp`**

Helper privado nuevo (junto a `queueStemChangeAtBoundary`, :1912):

```cpp
void DeckComponent::resetStemQueueState()
{
    // L3: clearPendingActions() del deck vacía la cola de F7, pero el estado
    // visual de «programado» vive aquí. Sin este reinicio, la pista nueva
    // hereda un fader marcado que nunca se limpia.
    stemQueuedTarget.fill(-1.0f);
}
```

Declaración en `src/ui/DeckComponent.h` (zona privada, junto a `stemQueuedTarget`):
`void resetStemQueueState();`

Llamadas: al final del bloque exitoso de `loadAudioFileNow` (después de :669
`refreshJogWheelVisibility();`) y en los dos caminos de carga de vídeo
(después de `isVideoMode = true;` en :868 y :1123).

## 1.6 [L6] La guarda de F12 no acota al alto realmente disponible — medio

**Verificado.** [src/ui/DeckComponent.cpp:2350-2361](src/ui/DeckComponent.cpp#L2350):

```cpp
keyRowH = juce::jmax(20, avail - 36 - keyGap - keyAir);
...
const int bottomHeight = ondaMode ? 36 + keyGap + keyRowH + keyAir : 36;
auto bottomSection = area.removeFromBottom(bottomHeight);
```

El suelo de 20 px se aplica al **pedido**, no al `bottomHeight` que se sustrae. Si
`avail < 36 + keyGap + keyAir` (p. ej. `avail = 40`), `keyRowH` queda en 20 y
`bottomHeight = 64 > 40`: `removeFromBottom` clampea a 40, el transporte consume 36,
`keyGap` 4 y la fila KEY se solicita con `removeFromTop(20)` sobre un rectángulo
ya vacío → **0 px**. Es la misma collapse que F12 intentó evitar, solo que a otro
umbral.

Es reachable en la ventana mínima: a 900×600 en ONDA con FX + sampler abiertos,
`libHeight` tiene suelo de 190 px ([src/ui/MainComponent.cpp:808-809](src/ui/MainComponent.cpp#L808))
y se come la fila: 560 − 190 (lib) − 54 (FX) − 76 (sampler) − 150 (ondas) − 6 − 8
= **84 px para todo el deck**.

**Cambio — [MODIFY] `src/ui/DeckComponent.cpp`** (:2350-2361)

```cpp
    int keyGap = 8, keyRowH = 28, keyAir = 8;
    if (ondaMode)
    {
        const int wanted = 36 + keyGap + keyRowH + keyAir;
        if (const int avail = area.getHeight(); avail < wanted)
        {
            keyGap = keyAir = 4;
            keyRowH = juce::jmax(20, avail - 36 - keyGap - keyAir);
            // L6: el suelo de 20 px se aplicaba al pedido, no a lo que realmente
            // había. Si ni siquiera cabe el transporte, la fila KEY se sacrifica
            // entera: removeFromTop() sobre un rectángulo vacío dejaba los
            // botones en 0 px igual que antes de F12.
            if (avail < 36 + keyGap + keyAir)
                keyRowH = keyAir = 0;
        }
    }
    // L6: clamp al alto disponible real, en ambos modos.
    const int bottomHeight = juce::jmin(ondaMode ? 36 + keyGap + keyRowH + keyAir : 36,
                                        area.getHeight());
    auto bottomSection = area.removeFromBottom(bottomHeight);
```

Con `keyRowH = 0`, `bottomSection.removeFromTop(0)` devuelve un rectángulo vacío y
los `setBounds` de KEY / Δ / BEAT GRID (:2392-2402) los dejan invisibles en vez de
regalarles 0 px a los botones del transporte.

**Nota de alcance:** esto arregla el bloque inferior. Una auditoría completa del
layout en ventanas de 600 px (filas de hot cues, stems y performance también colapsan)
queda **fuera de este lote**; se documenta en «Diferido».

---

# Lote 2 — preexistentes de alto impacto

## 2.1 [B1] `updatePlaybackSpeed()` desreferencia fuera del lock — crítico

**Verificado, y peor de lo que decía el informe externo.**
[src/audio/DeckPlayer.cpp:1471-1503](src/audio/DeckPlayer.cpp#L1471) no toma `lock`
y desreferencia `stretcher` (:1485-1492) y `resamplingSource` (:1493-1501).

Caminos que la llaman **sin el lock**:

- `setPitchBend` (:1465-1469) ← `JogWheel` (:107, :124, hilo de mensajes),
  `MidiManager` (:175, :350, **hilo MIDI**), `DeckComponent` (:216, :228, mensajes)
  y **`AudioEngine::processPhaseAlign`** (:851-984), que se invoca en
  [src/audio/AudioEngine.cpp:474](src/audio/AudioEngine.cpp#L474) — **antes** de
  `deck1.getNextAudioBlock(d1Info)` (:494), o sea antes del `ScopedTryLock` que
  `DeckPlayer::getNextAudioBlock` toma en :704.
- `setKeylock` / `setKeyShiftSemitones` ([src/audio/DeckPlayer.h:69](src/audio/DeckPlayer.h#L69), :74).

`loadFile()` hace `resamplingSource.reset()` bajo `lock` en :209 y lo recrea en
:355. Un pitch-bend (MIDI o phase-align) justo durante una carga = lectura del
`unique_ptr` en paralelo con su destrucción → **uso tras free**.

Aclaración que corrige al informe: `stretcher` se construye una sola vez en el
constructor (:150) y **nunca se destruye**, y sus setters son átomicos puros
([src/audio/StretchAdapter.h:42,46,50](src/audio/StretchAdapter.h#L42)). El objeto
en riesgo es únicamente `resamplingSource`.

**Cambio — [MODIFY] `src/audio/DeckPlayer.h`**

```cpp
    // B1: updatePlaybackSpeed() se llama desde mensajes, hilo MIDI y hilo de
    // audio, y ninguno sostiene `lock`. Aquí solo se publica la intención; el
    // apply (que desreferencia resamplingSource) lo hace quien tiene el lock.
    std::atomic<bool> speedApplyPending { true };
```

```cpp
    void updatePlaybackSpeed();   // :282 — sigue pública, ahora solo publica
    void applyPlaybackSpeed();    // nuevo, privado: requiere `lock` tomado
```

**Cambio — [MODIFY] `src/audio/DeckPlayer.cpp`**

`updatePlaybackSpeed()` (:1471-1503) queda en una sola línea:

```cpp
void DeckPlayer::updatePlaybackSpeed()
{
    // B1: solo publica. Desreferenciar resamplingSource aquí es una ventana de
    // uso-tras-free contra loadFile() (:209 reset() bajo lock), y este método se
    // llama desde el hilo MIDI (:350) y desde el hilo de audio
    // (processPhaseAlign corre en AudioEngine.cpp:474, antes del try-lock).
    speedApplyPending.store(true, std::memory_order_release);
}
```

`applyPlaybackSpeed()` recibe el cuerpo actual de :1474-1502, con guardas:

```cpp
void DeckPlayer::applyPlaybackSpeed()
{
    // Requiere `lock` tomado. Lo llaman getNextAudioBlock (bajo su try-lock) y
    // los caminos que ya lo tienen: prepareToPlay (:674) y loadFile (:366).
    // 0% pitch = ratio 1.0; +8% pitch = ratio 1.08; -8% pitch = ratio 0.92
    float totalSpeed = 1.0f + (pitchPercent.load() / 100.0f) + pitchBend.load();
    totalSpeed = juce::jlimit(0.2f, 2.0f, totalSpeed);

    const int st = keyShiftSemitones.load();
    const double shift = std::pow(2.0, (double)st / 12.0);

    if (keylock.load())
    {
        if (stretcher == nullptr)
            return;
        stretcher->setTempoRate((double)totalSpeed);
        stretcher->setInputRateFactor(rateFactor.load()); // P26
        const double ratePitchCorrection = 12.0 * std::log2(rateFactor.load());
        stretcher->setTransposeSemitones((double)st + ratePitchCorrection);
        if (resamplingSource != nullptr)
            resamplingSource->setResamplingRatio(1.0);
    }
    else if (resamplingSource != nullptr)
    {
        resamplingSource->setResamplingRatio((double)totalSpeed * shift * rateFactor.load());
    }
}
```

Aplicación en `getNextAudioBlock`, justo después de la guarda de punteros (:711-715)
y **antes** del early-return de pausa (:722), para que el ratio quede vigente también
en pausa:

```cpp
    if (resamplingSource == nullptr || bufferingSource == nullptr)
    {
        bufferToFill.clearActiveBufferRegion();
        return;
    }

    // B1: el apply vive aquí porque este camino ya sostiene `lock` (try-lock en
    // :704). Un cambio de pitch desde MIDI o desde processPhaseAlign se aplica
    // en el bloque siguiente (~5-10 ms), igual que el nudge del jog.
    if (speedApplyPending.exchange(false, std::memory_order_acq_rel))
        applyPlaybackSpeed();
```

Y en los caminos que ya tienen el lock, sustituir la llamada por el apply directo:

- `loadFile` :366 → `applyPlaybackSpeed();`
- `prepareToPlay` :674 → `applyPlaybackSpeed();`

Efecto secundario positivo: `setResamplingRatio` deja de llamarse en cada evento de
bend (se llama solo cuando el flag está asserted), que era una de las quejas de
performance del informe externo.

## 2.2 [B2] Slip sin `/100` — crítico (bug determinista, una línea)

**Verificado.** [src/audio/DeckPlayer.cpp:812](src/audio/DeckPlayer.cpp#L812):

```cpp
const double tempoRate = juce::jlimit(0.25, 4.0, 1.0 + (double) pitchPercent.load());
```

`pitchPercent` se guarda **en porcentaje** (confirmado en
[src/audio/AudioEngine.cpp:769-773](src/audio/AudioEngine.cpp#L769)
`((targetBpm/bpm) - 1.0) * 100.0` y en el uso correcto de :480
`1.0f + deck.getPitchPercent() / 100.0f + deck.getPitchBend()`, y en
`updatePlaybackSpeed` :1474). Los demás sitios del slip sí dividen.

Con pitch +8 % → `1.0 + 8.0 = 9.0` → clampeado a **4.0**: la posición virtual avanza
4× de más durante el scratch. Con −8 % → `1.0 − 8.0 = −7.0` → clampeado a **0.25**:
la posición virtual corre hacia adelante al doble de lento. Al soltar, el deck
retoma en otro lugar. Commit `a1edd66`, preexistente.

**Cambio — [MODIFY] `src/audio/DeckPlayer.cpp`** (:812)

```cpp
            // B2: pitchPercent se guarda EN PORCENTAJE (AudioEngine.cpp:769-773).
            // Sin /100, +8 % pedía ratio 9.0 y el jlimit lo dejaba en 4.0: la
            // posición virtual avanzaba 4x de más y al soltar el deck retomaba
            // en otro lugar.
            const double tempoRate = juce::jlimit(0.25, 4.0,
                1.0 + (double) pitchPercent.load() / 100.0);
```

## 2.3 [A3] `saveCache()` serializa toda la caché en el hilo de mensajes — alto

**Verificado.** [src/services/LibraryCacheManager.cpp:642-730](src/services/LibraryCacheManager.cpp#L642):
`saveCache()` copia el mapa completo (:649 `snapshot = cache`, copia profunda de
todos los `std::vector`) y serializa **todo**, incluidas `sections` (:675-685),
`keySections` (:690-700) y `vocalActivity` (:702-709, hasta 4096 floats por pista
convertidos uno a uno en `juce::var`).

Sitios de guardado verificados:

| línea | función | hilo | debounce |
|---|---|---|---|
| :18 | `~LibraryCacheManager` | exit | — (flush final) |
| :55 | `clear()` | mensajes | — |
| :121-124 | `storeTrack` | scanner (background) | 5 s |
| :163-166 | `updateBpmAndKey` | mensajes | 3 s |
| :199-202 | `updateGrid` | mensajes | 3 s |
| :232-235 | `updateHotCues` | mensajes | 3 s |
| **:272** | **`updateRating`** | **mensajes (clic de estrella)** | **ninguno** |
| :301-304 | `updateStemsStatus` | mensajes | 3 s |
| :352-353 | `updateSections` (F0) | mensajes | 3 s |
| :377-378 | `updateKeySections` (F2) | mensajes | 3 s |
| :404-405 | `updateVocalActivity` (F3) | mensajes | 3 s |
| :431-432 | `updateAutoCues` (F6) | mensajes | 3 s |

El payload creció con F0/F2/F3/F6: antes de ese diff la serialización era barata,
ahora puede ser de segundos. Y `updateRating` es el único sin debounce — un clic en
una estrella serializa la biblioteca entera en el hilo de mensajes
(decisión D9 documentada en :270-271, que quedó obsoleta al engordar el payload).

**Decisión del usuario:** debounce **+ worker en segundo plano**.

**Cambio — [MODIFY] `src/services/LibraryCacheManager.h`**

```cpp
    void loadCache();
    void saveCache();          // síncrono: flush final y clear()
    void requestSave();        // A3: encola el volcado y lo hace el worker
```

```cpp
private:
    ...
    std::mutex cacheMutex;
    std::unordered_map<juce::String, CachedTrackMetadata> cache;
    bool isDirty { false };
    juce::uint32 lastSaveTick { 0 };

    // A3: el volcado serializa TODA la caché (secciones, keySections y hasta
    // 4096 floats de vocalActivity por pista). En el hilo de mensajes eso era
    // un congelamiento de segundos; ahora lo hace un worker dedicado.
    class SaveWorker final : public juce::Thread
    {
    public:
        explicit SaveWorker(LibraryCacheManager& owner) : manager(owner) {}
        void run() override;
    private:
        LibraryCacheManager& manager;
    };

    std::unique_ptr<SaveWorker> saveWorker;
    std::atomic<bool> saveRequested { false };
    std::mutex workerMutex;    // protege el arranque perezoso de saveWorker

    void ensureSaveWorker();
```

`#include <atomic>` y `#include <memory>` hacen falta (hoy solo están `<mutex>`,
`<array>`, `<unordered_map>`, `<vector>`).

**Cambio — [MODIFY] `src/services/LibraryCacheManager.cpp`**

```cpp
void LibraryCacheManager::ensureSaveWorker()
{
    std::lock_guard<std::mutex> guard(workerMutex);
    if (saveWorker == nullptr)
    {
        saveWorker = std::make_unique<SaveWorker>(*this);
        saveWorker->startThread();
    }
}

void LibraryCacheManager::SaveWorker::run()
{
    while (!threadShouldExit())
    {
        if (manager.saveRequested.exchange(false))
            manager.saveCache();   // toma cacheMutex internamente
        else
            wait(50);
    }
}

void LibraryCacheManager::requestSave()
{
    // A3: nunca bloquea al llamante. Si ya hay un volcado pedido pendiente, se
    // coalesce: el siguiente ciclo del worker escribirá el estado más reciente.
    saveRequested.store(true);
    ensureSaveWorker();
}
```

Destructor (:17-20) — parar el worker y hacer el flush final síncrono:

```cpp
LibraryCacheManager::~LibraryCacheManager()
{
    // A3: el worker se para antes del flush final para que no haya dos escritores
    // del archivo. saveCache() toma cacheMutex, así que el orden importa.
    if (saveWorker != nullptr)
    {
        saveWorker->stopThread(500);
        saveWorker.reset();
    }
    saveCache();
}
```

Sustituir por `requestSave()` los **nueve** sitios con debounce (:123, :165, :201,
:234, :303, :353, :378, :405, :432) y convertir `updateRating` (:250-273) al mismo
patrón que los demás:

```cpp
    it->second.rating = juce::jlimit(0, 5, rating);
    isDirty = true;
    }

    // A3 (reemplaza la decisión D9): el guardado ya no puede ser síncrono aquí,
    // porque saveCache() serializa toda la caché incluidas las secciones y la
    // actividad vocal. Mismo debounce de 3 s que los demás update*, y en worker.
    if (juce::Time::getMillisecondCounter() - lastSaveTick > 3000)
        requestSave();
```

`clear()` (:55) y el destructor (:18) **siguen síncronos**: son acciones raras y el
flush final no puede posponerse.

Riesgo conocido y asumido: el worker escribe `library_cache.json` en paralelo a las
lecturas de `getTrack()`. `saveCache()` ya toma `cacheMutex` para el snapshot y usa
`TemporaryFile` + `overwriteTargetFileWithTemporary()` (:725-729), así que las
lecturas nunca ven un archivo a medio escribir. La escritura atómica ya estaba bien;
lo que falta era sacarla del hilo de mensajes.

## 2.4 [B3] BroadcastService pasa un comando POSIX por `cmd.exe` en Windows — alto

**Verificado.** [src/audio/BroadcastService.cpp:7-13](src/audio/BroadcastService.cpp#L7):
`BROADCAST_POPEN` es `_popen` en Windows y `popen` en POSIX. `shellQuote` (:20-23)
envuelve en **comillas simples**, que `cmd.exe` no interpreta. El comando se arma en
:328-335 con `shellQuote(config.ingestUrl)`.

Dos problemas distintos en Windows:

1. **Inyección**: una `&`, `|` o `>` en la ingestUrl ejecuta comandos (no hay shell
   quoting que los proteja en cmd.exe).
2. **Roto de plano**: `'C:\ruta\ffmpeg.exe'` llega a cmd.exe con las comillas como
   parte del nombre → el proceso no arranca si la ruta lleva comillas simples o si
   cmd.exe la recorta. En POSIX funciona porque `shellQuote` es la convención
   correcta.

Además, en POSIX la stream key viaja en `argv`, visible en `ps` para otros usuarios
locales (riesgo bajo en un escritorio de un solo usuario; se documenta, no se arregla).

**Decisión de diseño:** POSIX **no cambia** (`popen` + `shellQuote` ya es correcto y
seguro). Solo Windows pasa a `CreateProcess` sin shell, con `CreatePipe` para el
stdin de ffmpeg.

**Cambio — [MODIFY] `src/audio/BroadcastService.h`** (:80)

```cpp
#if JUCE_WINDOWS
    // B3: sin cmd.exe. stdin de ffmpeg es el extremo de escritura de un pipe
    // creado con CreatePipe; el log lleva su propio handle de archivo.
    void* ffmpegStdin { nullptr };     // HANDLE de WriteFile
#else
    std::FILE* ffmpegPipe { nullptr };  // Rtmp
#endif
```

**Cambio — [MODIFY] `src/audio/BroadcastService.cpp`**

- `launchFfmpeg()` (:~310-350): conservar la construcción de `cmd` con `shellQuote`
  para POSIX. Para Windows, construir el command line con comillas dobles (regla del
  CRT, no de cmd.exe), abrir el archivo de log con `CreateFileW`, crear el pipe con
  `CreatePipe` + `SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0)`, y lanzar con
  `STARTUPINFO` / `STARTF_USESTDHANDLES` (`hStdInput` = extremo de lectura,
  `hStdError` = log), `bInheritHandles = TRUE`, `CREATE_NO_WINDOW`. Guardar
  `ffmpegStdin = writeEnd`.
- `writePcmToFfmpeg()` (:365-369): POSIX conserva `std::fwrite`; Windows usa
  `WriteFile` sobre `ffmpegStdin` (bucle corto, porque `WriteFile` puede escribir
  menos de lo pedido).
- `closeFfmpeg()` (:355-359): POSIX conserva `BROADCAST_PCLOSE`; Windows hace
  `CloseHandle(ffmpegStdin)`.
- Retirar los macros `BROADCAST_POPEN` / `BROADCAST_PCLOSE` (:8-12) si ya no se usan
  en ningún otro sitio (verificar con grep antes de borrarlos).

**Riesgo:** es el ítem más invasivo del lote (cambio de plataforma con handles del
SO). Se ejecuta **último** y se puede saltear sin afectar al resto: el broadcast en
Windows hoy o inyecta o no arranca, así que cualquier estado intermedio no es peor
que el actual.

---

# Diferido — requiere decisión propia (no se ejecuta en este lote)

| Ítem | Por qué no entra |
|---|---|
| **B4** UpdateService sin integridad ([src/services/UpdateService.cpp:240-243](src/services/UpdateService.cpp#L240)) | Verificado: **cero** coincidencias de `checksum`/`sha256`/`verify`/`signature` en todo el archivo. La mitigación real exige **firmar los instaladores** (Authenticode en Windows, notarización en macOS), lo que cambia CI y requiere certificados. Lo que sí se puede hacer sin decisión: piso de versión (anti-downgrade) y validación de host/nombre del asset. |
| **B5** yt-dlp de `latest` sin checksum ([src/services/YouTubeAudioDownloader.cpp:257](src/services/YouTubeAudioDownloader.cpp#L257), :399) | El patrón correcto ya existe en el repo (ffmpeg Linux pinea SHA-256 en [src/services/FfmpegLocator.cpp:337-338](src/services/FfmpegLocator.cpp#L337)), pero **pinear exige elegir**: o se fija un tag (reproducible, pero yt-dlp se queda viejo cuando YouTube cambia) o se sigue `latest` (fresco, sin verificar). Decisión de producto. |
| **Ítem 7** `MidiMappingManager` sin mutex | Con A1 el hilo MIDI ya solo lee (`matchMessage`). Mutar `actions` desde la UI en paralelo es preexistente; protegerlo con un mutex choca con `dispatchMappedAction(*matched, ...)` (:992-994), que usa el puntero devuelto después de soltar el lock. Necesita diseño (copiar el match o confinamiento total al hilo de mensajes). |
| **B6** 2-stem: `memcpy` al anillo antes de `isCurrent()` ([src/audio/DeckPlayer.cpp:1929-1939](src/audio/DeckPlayer.cpp#L1929) vs :1973) | Confirmado, pero es un bug de race condition difícil de reproducir y su arreglo toca el protocolo del anillo. Lote propio. |
| **B7** `std::thread(...).detach()` con `this` crudo ([src/ui/DeckComponent.cpp:1420-1449](src/ui/DeckComponent.cpp#L1420)) | Confirmado. El repo ya tiene `SafePointer` (usado en 20+ sitios), pero hay ~15 focos y varios con captura de `std::function`. Lote propio. |
| **B8** `~MainComponent()` sin `midiManager.shutdown()` ([src/ui/MainComponent.cpp:516-521](src/ui/MainComponent.cpp#L516)) | **No verificado por mí**: `MidiManager` tiene destructor *y* `shutdown()`, así que la magnitud real depende de qué hace el destructor. Hay que leerlo antes de prometer un fix. |
| **B9** `videoId` sin escapar en el embed ([src/ui/YouTubeEmbedHtml.cpp:18-25](src/ui/YouTubeEmbedHtml.cpp#L18)) | Confirmado, confinado al WebView (no hay bridge a nativo). Se arregla mejor junto con la validación de charset de `extractVideoId` (mi L5), que cierra las dos cosas a la vez. |
| **XXE** en importadores (Mixxx/VDJ) | Confirmado: JUCE 8.0.6 sí expande entidades `SYSTEM` ([juce_XmlDocument.cpp:804-820](build/_deps/juce-src/modules/juce_core/xml/juce_XmlDocument.cpp#L804)) y los importadores no rechazan `<!DOCTYPE`. Arreglo barato (rechazar DOCTYPE + tope de MB), pero es seguridad de superficie, no corrección. Lote propio. |
| **Performance RT** | Las 5 afirmaciones que comprobé son exactas (`sin()` por muestra en [DeckFxChain.cpp:214](src/audio/DeckFxChain.cpp#L214), `% maxDelay` por muestra en :95/:102, `log10` por muestra en [MasterLimiter.cpp:163](src/audio/MasterLimiter.cpp#L163), `reverb.setParameters()` cada bloque en [DjMixer.cpp:425-431](src/audio/DjMixer.cpp#L425)). Son optimizaciones, no bugs; requieren medición antes/después. Lote propio. |
| **Layout en ventanas de 600 px** | Con M2 el ancho queda acotado, pero la altura mínima sigue colapsando las filas superiores del deck (hot cues, stems, performance). Lote propio. |
| **CI / build / dependencias** | Fuera de alcance: no se tocan workflows, versiones ni dependencias sin pedido explícito. |

# Descartado del informe externo (verificado y refutado)

- **«API key de YouTube en la query string sin escapar»** — a medias falso. La
  búsqueda **sí** se escapa con `juce::URL::addEscapeChars(query, true)`
  ([src/services/YouTubeService.cpp:804](src/services/YouTubeService.cpp#L804)). Lo
  que no se escapa es `vid` en :539, y la key es alfanumérica (no inyecta). Pasar la
  key al header `X-Goog-Api-Key` es higiene, no vulnerabilidad. **Sin cambio.**
- **«Borrado de archivos sin confirmación»** — ya contemplado. El código lo documenta
  como decisión explícita en [src/ui/LibraryComponent.cpp:2669](src/ui/LibraryComponent.cpp#L2669)
  y no forma parte del diff. **Sin cambio.**
- **«Sin suite de tests»** — exacto (0 tests versionados, 0 jobs con sanitizers), pero
  no es un defecto del diff; el flujo del repo es build + relanzamiento + QA manual.
  Promover los harness de `/tmp` a `tests/` es un lote propio.
- **`data race` en `sections` / `keySections`** — **refutado**. Todas las escrituras
  pasan por `publishIfCurrent` → `callAsync` (hilo de mensajes) y
  `loadStems2Cache` se invoca también en ese hilo. No hay carrera.

# Plan de verificación

1. **Compilación**: `cmake --build build -j8` → 0 errores y 0 warnings propios.
   Única excepción conocida y permitida: `ld: warning: building for macOS-13.3, but
   linking with dylib '@rpath/libonnxruntime.1.dylib' which was built for newer
   version 14.0`.
2. **Relanzamiento obligatorio** (AGENTS.md): `pkill -f DiscNativePro || true`,
   esperar 1 s, `open "build/DiscNativePro_artefacts/Release/DiscNativePro.app"`,
   confirmar con `pgrep -fl DiscNativePro`.
3. **A1 — MIDI Learn**: con una controladora conectada, activar Learn sobre una
   acción, mover un control → la tabla se refresca y el binding queda guardado.
   Repetir con la controladora **desenchufada a mitad** del aprendizaje (caso del
   `findAction` nulo) → no debe crashear. Verificar que el archivo de preset se
   escribe (comprobar mtime).
4. **A2 — cola SPSC**: cargar una pista con secciones, programar un `JumpSection`
   futuro y **cargar otra pista justo antes del borde** → el deck nuevo no debe
   ejecutar la acción vieja (ni saltar ni pausar). Repetir con `StopAtBoundary`.
5. **M1 — badge YT**: cargar un vídeo de YouTube, cambiar el idioma de la app →
   el badge debe seguir diciendo «YT» y la columna KEY de la biblioteca debe
   conservar «YT» (no «--»). Volver a modo audio y comprobar que la tonalidad
   vuelve a aparecer.
6. **M2 — ancho mínimo**: intentar achicar la ventana → debe detenerse en 1120 px.
   A 1120 px, en modo clásico y en ONDA, comprobar que **ROLL**, **LoopRollSize** y
   **SLIP** son visibles y clicables (antes: 0 px y 26 px).
7. **L3 — stems programados**: programar un cambio de stem en el borde de una
   sección, cargar otra pista → el fader del stem nuevo no debe aparecer marcado
   como «programado».
8. **L6 — ventana mínima**: ONDA con FX + sampler abiertos y la ventana en su
   tamaño mínimo → PLAY / CUE / SYNC siempre visibles; la fila KEY desaparece
   entera (no se dibuja a 0 px ni se come el transporte).
9. **B1 — pitch bajo carga**: cargar una pista larga mientras se mantiene el
   pitch-bend del jog (o con el phase-align activo en los dos decks) → sin crash.
   Repetir con Key Lock ON y OFF. Comprobar que el nudge sigue respondiendo (el
   apply pasa al bloque siguiente, ~5-10 ms).
10. **B2 — slip**: poner pitch en +8 %, activar SLIP y hacer scratch → al soltar,
    la posición debe coincidir con la que el deck habría tenido al tempo nominal.
    Antes: se desplazaba ~4×. Repetir con −8 %.
11. **A3 — caché**: valorar varias estrellas en una biblioteca grande con pistas
    analizadas (secciones + vocalActivity) → la UI **no** se congela. Verificar que
    `library_cache.json` se escribe (mtime) y que al reabrir la app los ratings,
    secciones y tonalidades por tramo siguen ahí. Cerrar la app y comprobar que el
    flush final persiste (destructor síncrono).
12. **B3 — broadcast**: en macOS comprobar que el broadcast RTMP sigue arrancando y
    transmitiendo (regresión nula en POSIX). En Windows, si hay máquina para
    probarlo: arrancar broadcast con una URL válida y con una URL que contenga `&`
    → el segundo no debe ejecutar nada. Si no se puede probar en Windows, declararlo
    explícitamente en el informe y no dar el ítem por verificado.
13. **QA interactivo (usuario)**: los puntos 3, 5, 6, 7, 8 y 10 requieren
    confirmación visual.

# Criterios de aceptación

- 0 errores y 0 warnings propios en el build Release.
- Los 12 ítems (A1, A2, M1, M2, L3, L6, B1, B2, A3, B3) implementados sin
  placeholders ni TODO.
- Ningún cambio en el callback de audio introduce asignaciones ni bloqueos:
  `applyPlaybackSpeed()` solo toca átomos y setters ya existentes; el CAS de A2 es
  lock-free; `saveCache()` sale del hilo de mensajes.
- Cero regresiones visibles en el modo clásico y en ONDA (comprobación 6 y 8).
- `walkthrough.md` documenta cada ítem con su verificación.

# Orden de ejecución y riesgo

| # | Ítem | Riesgo | Archivos |
|---|---|---|---|
| 1 | B2 slip `/100` | mínimo (1 línea) | DeckPlayer.cpp |
| 2 | M2 ancho mínimo | mínimo (1 línea) | Main.cpp |
| 3 | M1 guarda badge YT | mínimo | DeckComponent.cpp |
| 4 | L3 reset stem queue | bajo | DeckComponent.cpp/.h |
| 5 | L6 guarda bottom | bajo | DeckComponent.cpp |
| 6 | A2 CAS en la cola | bajo | DeckPlayer.cpp |
| 7 | A1 MIDI Learn | medio (hilos + UI) | MidiManager.cpp/.h, MidiMapping.cpp, MidiMappingTableComponent.cpp |
| 8 | B1 apply fuera del lock | medio-alto (camino RT) | DeckPlayer.cpp/.h |
| 9 | A3 worker de caché | medio (thread nuevo + ciclo de vida) | LibraryCacheManager.cpp/.h |
| 10 | B3 broadcast sin shell | **alto** (handles del SO, solo Windows) | BroadcastService.cpp/.h |

Se compila y se relanza la app después de cada grupo (1-6, luego 7-9, luego 10), no
solo al final, para acotar cualquier regresión.

# Estado

**Aprobado y ejecutado.** El usuario autorizó la ejecución con «adelante» (2026-12-11).
Los diez ítems del lote (B2, M2, M1, L3, L6, A2, A1, B1, A3, B3) están implementados y
compilados con 0 errores / 0 warnings propios tras cada grupo (1-6, 7-9, 10), con la app
relanzada y confirmada con `pgrep` en cada checkpoint. Documentado en `walkthrough.md`,
sección «Correcciones de auditoría — Lote 1 (diff F0–F12) + Lote 2 (preexistentes)».

Única desviación respecto a lo escrito aquí: **L3** se aplicó en un sitio de llamada en vez
de tres (en la ruta híbrida de video el deck no cambia de pista; ver walkthrough).
**B3** no es verificable en macOS: la ruta Windows se escribió sin shell pero no se compiló
en este equipo, y queda pendiente de prueba en Windows.

---

# Plan: Integración QRCodeDj ↔ DiscNativePro (pedidos automatizados del público)

Plan fuente (aprobado por el usuario el 2026-12-11): `~/.qoder/plans/peaceful-gorge-stag.md`.
Este bloque documenta la parte DiscNativePro de ese plan; la parte QRCodeDj
(migración Supabase + UI del panel) vive en el repo `QRCodeDj`.

## Objetivo

Que un DJ suscripto a QRCodeDj apruebe canciones pedidas por su público y que
DiscNativePro automatice el circuito completo: buscar en YouTube → descargar con
el descargador interno → agregar a la biblioteca → playlist «Pedidos QRCodeDj» →
cola de AutoMix, con reporte de estado (searching / downloading % / added / failed)
de vuelta a la web.

## Decisiones confirmadas por el usuario

1. Transporte: polling HTTP contra Supabase (RPCs `dj_*`), ~12 s configurable.
2. Vinculación: token de conexión generado en el panel QRCodeDj, pegado en
   Ajustes → QRCodeDj, guardado en SecretStore; revocable desde la web.
3. Al aprobar: automatización total (búsqueda → descarga → biblioteca → playlist → AutoMix).
4. Reporte de estado a la web: sí.

## Fases

### Fase 1 — QRCodeDj: migración + RPCs (repo QRCodeDj)
- `migrations/20261211000000_dj_connect.sql`: tabla `connection_tokens` (token
  sha256, revocable), columnas `automation_*` en `song_requests`, RPCs
  `dj_poll` / `dj_claim` / `dj_report_status` / `dj_reset_orphans` (security
  definer, rate-limit 3 s solo en dj_poll, claim atómico con tope 1 concurrente),
  vista `public_event_queue` con las columnas de automatización.
- Panel del DJ: generar/copiar/revocar token (Web Crypto, formato `dnp_…`);
  estado de automatización visible en la lista pública (En preparación…,
  Buscando…, Descargando N%…, ¡Lista!, No disponible: motivo).
- **PENDIENTE**: aplicar la migración a Supabase (requiere credencial del
  usuario: `supabase link --project-ref chhjjmkponnueilpzdkr` o editor SQL).

### Fase 2 — DiscNativePro: servicio QrCodeDjService
- `[NEW] src/services/QrCodeDjConfig.h` — URL y anon key públicas del proyecto
  (la anon key viaja en el bundle web; el token JAMÁS se compila).
- `[NEW] src/services/QrCodeDjService.h/.cpp` — singleton con hilo propio:
  poll → claim → reporte queued/searching → `YouTubeService::search` +
  heurística de puntaje (título/artista/duración/vistas) → descarga
  `cacheOnly` con timeout 15 min y reportes de progreso ≥10 % → guardado en
  Descargas por el hilo de mensajes → evento `DownloadReady` → espera del
  handshake de integración (10 s) → reporte added/failed. Cola de reportes
  best-effort con backoff 2/4/8 s (máx 3 intentos), dedupe por título+artista
  en la sesión, pausa de 30 s ante token rechazado + evento `TokenRejected`,
  `dj_reset_orphans` una vez por arranque/token. Sin asignaciones ni locks en
  el camino de audio (vive fuera del callback RT).
- Config persistida en `settings.json` bloque `qrCodeDj` (enabled, interval,
  cooldown, url); token en SecretStore (cuenta `qrcode.token`).

### Fase 3 — DiscNativePro: notificación y pestaña Ajustes
- `[NEW] src/ui/QrCodeDjNotificationComponent.h/.cpp` — tarjeta inferior
  derecha (mismo lenguaje visual que la de actualizaciones): título, detalle,
  barra de progreso, cierre, auto-ocultado ~6 s (12 s para token rechazado).
- `[MODIFY] src/ui/SettingsModalComponent.h/.cpp` — pestaña 11 «QRCodeDj»:
  activar, badge de estado (apagado / sin token / conectando / conectado /
  token rechazado), token (enmascarado) + guardar/quitar, «Probar conexión»,
  frecuencia de consulta (10–120 s), pausa entre pedidos (10–60 s), URL del
  servidor, tarjeta informativa. Integrada en buscador de configuraciones,
  visibilidad por pestaña, sidebar (12 botones) y layout.
- `[MODIFY] src/ui/MainComponent.h/.cpp` — cableado: listener del servicio en
  el hilo de mensajes; `DownloadReady` → `library.addTrack` → playlist
  «Pedidos QRCodeDj» (creada si falta) → `addToAutomixQueue` + réplica del
  preload del deck libre si AutoMix está activo → `notifyIntegrationDone`.
- `[MODIFY] src/services/YouTubeService.h/.cpp` — `viewCount` en los
  resultados (parsea «1,2 M de vistas» / «1.2K views» con multiplicadores
  mil/millones/mil millones/K/M/B).
- `[MODIFY] src/ui/LibraryComponent.h/.cpp` — `addTrack` ahora devuelve el
  `TrackItem` agregado (o el existente en el camino de dedupe).
- `[MODIFY] CMakeLists.txt` — registra los 4 archivos nuevos.

### Fase 4 — Verificación
- Compilar `cmake --build build` con 0 errores / 0 warnings; relanzar la app
  (`pkill -f DiscNativePro || true`, `open build/DiscNativePro_artefacts/Debug/DiscNativePro.app`,
  `pgrep -fl DiscNativePro`).
- Aplicar la migración a Supabase (pendiente de credencial del usuario) y
  probar el circuito punta a punta con un pedido real.
- Plan de riesgos completo (16 filas): matriz en el plan fuente.

---

## Anexo 12-dic — Diagnóstico del pipeline atascado y visibilidad de pedidos

### Causa raíz hallada (pedidos clavados en «queued»)

- `dj_claim` responde un booleano desnudo (`true`/`false`), pero
  `juce::JSON::parse()` solo acepta objetos/arrays
  (`JSONParser::parseObjectOrArray`). En `rpcClaim` el `true` del servidor se
  parsea como `undefined` → se interpreta como `false` → se loguea «claim
  rechazado» aunque el claim **sí se conmutó en la base** (fila queda
  `queued` con `claimed_by` de nuestro token). La app sigue consultando, ya
  no ve la fila como `idle` y nunca la procesa: huérfana hasta el próximo
  arranque (`dj_reset_orphans` la libera). Explica Sigues Con Él (17:00),
  Santa (20:50) y Santa (21:34) sin ningún tercer actor.
- Efecto colateral: `rpcReport` advertía «sin efecto (0 filas)» para
  reportes exitosos por el mismo motivo de parseo.

### Fix propuesto

- `[MODIFY] src/services/QrCodeDjService.cpp` — `rpcCall()`: tras un 2xx,
  normalizar respuestas escalares: `trim == "true"` → `var(true)`,
  `"false"` → `var(false)`, resto → `juce::JSON::parse`. Corrige `rpcClaim`
  y el aviso espurio de `rpcReport`.
- `[MODIFY] src/services/QrCodeDjService.cpp` — `run()`: tras el
  `dj_reset_orphans` de arranque, adelantar `nextPollAtMs` 4 s para no chocar
  con el rate-limit de 3 s de `dj_poll` (elimina el «RATE_LIMIT» del primer
  ciclo, que hoy es ruido de log en cada arranque).

### Feature aprobada por el usuario: historial + notificación con progreso

- `[MODIFY] src/services/QrCodeDjService.h/.cpp` — historial en memoria
  (deque, máx 20) de pedidos vistos: título, artista, estado, progreso %,
  error y hora local; se registra en `emit()`; getter thread-safe
  `getHistory()`. No persiste entre sesiones (YAGNI).
- `[MODIFY] src/ui/QrCodeDjNotificationComponent.h/.cpp` — mientras
  `state == downloading` (progreso ≥ 0) la tarjeta **no** se auto-oculta y
  muestra «Descargando N %»; el contador de auto-ocultado solo corre en
  estados terminales (added/failed) y en token rechazado.
- `[MODIFY] src/ui/SettingsModalComponent.h/.cpp` — en la pestaña QRCodeDj,
  panel «Últimos pedidos»: lista de las últimas entradas del historial con
  estado legible (En cola / Buscando / Descargando N % / Listo / No
  disponible), barra de progreso y error en rojo; refresco con timer de 1 s
  mientras la pestaña está visible.

### Verificación

- `cmake --build build` con 0 errores / 0 warnings; relanzar la app con el
  protocolo de AGENTS.md y confirmar con `pgrep`.
- Con el evento activo, el arranque debe resetear «Santa» y completar el
  circuito completo: log «claim OK» → «procesando» → «buscando» →
  «descargando» → «resultado final: added»; web en «added»; archivo en
  Descargas; playlist «Pedidos QRCodeDj»; entrada en AutoMix; tarjeta de
  notificación «Pedido listo» y panel de historial en Ajustes.

---

# Anexo 13-dic — Plan de release 1.6.0

## Contexto

- `main` y la rama `axel-molina/djay-pro6-sm-plan` comparten HEAD (`52d34ce`, v1.5.3).
  Todo lo nuevo de 1.6.0 vive en el working tree sin commitear: 43 archivos
  modificados (+7289 líneas) y 14 archivos nuevos. `cmake --build build`
  verificado limpio (exit 0, 0 errores, 0 warnings propios).
- Alcance documentado en `walkthrough.md`: roadmap djay Pro 6 F0–F12
  (secciones estimadas, hot cues con color, fix de cuantización KeyDetector +
  tramos de tonalidad, línea vocal, capa Shift MIDI, Phrase Loop/Jump, Magic
  Cues, cola de pre-triggering + stems programados, estructura de biblioteca,
  filtro como macro, selector de columnas, traducciones, fila KEY/BEAT GRID en
  ONDA), correcciones de auditoría (Lote 1 diff F0–F12 + Lote 2
  preexistentes), integración QRCodeDj (incluye los fixes e2e de esta sesión:
  parse de escalares PostgREST, retardo anti rate-limit, historial y
  notificación con %) y fix de arranque del overflow de AudioIODeviceCombiner.

## Cambios propuestos

1. `[MODIFY] CMakeLists.txt` — `project(DiscNativePro VERSION 1.5.3)` → `1.6.0`.
2. `[MODIFY] docs/manual_usuario.md` — secciones nuevas: hot cues con color,
   Magic Cues, Phrase Loop/Jump, pre-trigger y stems programados, estructura
   de biblioteca, filtro como macro de efectos, selector de columnas,
   secciones estimadas/tonalidad, línea de actividad vocal, capa Shift MIDI,
   pestaña QRCodeDj en Ajustes (pedidos del público) y fixes visibles.
3. `[MODIFY] README.md` — features destacables del release.
4. Commit del árbol completo (43 modificados + 14 nuevos, incluido
   `walkthrough.md`). Se excluyen los artefactos locales sin commitear
   (`.commandcode/`, `.gitnexus/`, `build-asan/`, `build-release/`,
   `implementation_plan.md.local-backup`) que se preservan como untracked.
5. Merge fast-forward a `main`, tag `v1.6.0`, push de `main` + tag → CI
   Release Binaries (7 artefactos) y appcast Sparkle firmado.
6. Web `DiscNativeProWeb` (requiere aprobación aparte, skill release-docs-sync):
   - Obligatorio: 5 URLs en `src/lib/detectOS.ts` → v1.6.0 y `FALLBACK_TAG`
     en `src/lib/useReleaseDownloads.ts` → v1.6.0; push a master dispara el
     deploy a GitHub Pages; verificar marcador de versión en vivo (CDN tarda).
   - Propuesta de visibilidad (a elegir por el usuario): QRCodeDj como card
     nueva en FeaturesGrid; mención a Magic Cues / Phrase Loop; resto no mostrar.

## Verificación

- Build local limpio (ya verificado antes de commitear).
- CI verde en el tag con los 7 artefactos publicados.
- Web: deploy verde + marcador v1.6.0 en vivo (relectura con delay por caché CDN).
- App relanzada con el protocolo de AGENTS.md.

## Notas de QA

- QRCodeDj verificado e2e hoy (circuito completo confirmado por el usuario:
  claim → búsqueda → descarga → added → playlist → AutoMix).
- Algunos features F0–F12 conservan QA interactivo pendiente del usuario; se
  publican igualmente por decisión del usuario con esta solicitud.

---

# Issue #6 — Stems: coste en reposo, ruta de caché y arranque perezoso — 2026-12-13

request_feedback: true
user_facing: true

## Objetivo y contexto

El issue [#6](https://github.com/axel-molina/DiscNativePro/issues/6) (proscam-svg,
2026-12-13, abierto, 1 comentario) reporta que desde que los instaladores traen los
modelos ONNX, el modo Rápido de stems cuesta **2.767 MB de RAM y ~50 % de un núcleo
sin reproducir**, y que no hay forma de apagarlo. El reporteador además probó
DirectML en su fork y aporta medidas. Sobre `axel-molina/v1.4.1` (HEAD `4bca91d`).

Este lote ataca tres frentes más dos comprobaciones baratas, en este orden:
**S1** apagar el spin de los thread pools de ONNX, **S2/S2b** corrigir la ruta de
caché en Windows (y Linux) con migración, **S3** el arranque perezoso del 2-stem,
**S4** hacer visible un execution provider rechazado, **S5** coherencia de
`stemsMode` en el preview deck. DirectML queda **fuera** (ver §Fuera de alcance).

Todo lo que sigue está verificado contra el repo; las correcciones al diagnóstico
del reporteador están marcadas.

## Diagnóstico verificado

| Reclamo del issue | Veredicto | Evidencia |
|---|---|---|
| «cada carga de pista arranca `startStems2Stream`» | **CIERTO** (línea distinta) | la rama (c) de `loadFile` está en `src/audio/DeckPlayer.cpp:408-423`, no en `:233` |
| «no hay manera de apagarlo: el botón solo cambia qué se escucha» | **CIERTO** | `setStems2Active` solo hace `stems2Active.store` (`src/audio/DeckPlayer.h:107`); la condición del worker es `!stems2Quit && isCurrent()` (`src/audio/DeckPlayer.cpp:1899`) e **ignora** `stems2Active`; `stems2Quit` se pone solo en el destructor (`:180`) y nunca se limpia |
| «~170 MB por bandeja en una pista de 4 min» | **COHERENTE** | 240 s × 44 100 × 2 ch × 4 B × 2 stems = 169 MB sobre `stems2CacheBuf[2]` (`src/audio/DeckPlayer.h:481`) |
| «`stemsRoot()` usa la ruta de macOS también en Windows» | **CIERTO, y también en Linux** | `src/services/StemSeparationService.cpp:27-33` añade `"Application Support/DiscNativePro/stems"` sin guard. Causa raíz: JUCE `userApplicationDataDirectory` = `~/Library` en macOS (`juce_Files_mac.mm:209`), `%APPDATA%` en Windows (`juce_Files_windows.cpp:721`), `~/.config` en Linux (`juce_Files_linux.cpp:135`) → en macOS queda `~/Library/Application Support/DiscNativePro/stems` ✔, en Windows `%APPDATA%\Application Support\DiscNativePro\stems` ✘ |
| «el patrón correcto ya existe en el repo» | **CIERTO** | `appSupportDir()` sí está guardado por `#if JUCE_MAC` (`src/services/TwoStemEngine.cpp:51-64`, `src/services/OnnxStemEngine.cpp:44-56`) |
| «`allow_spinning`» | **CIERTO y con causa concreta** | las claves existen en el header que distribuimos (`third_party/onnxruntime/{macos:179-180,windows:221-222,linux:221-222}/include/onnxruntime_session_options_config_keys.h`) y el default es `"1"` salvo builds `ORT_CLIENT_PACKAGE_BUILD` (comentario `:177`/`:219`); nuestras ORT son estándar. Sumado a `SetIntraOpNumThreads(hw>4 ? hw-2 : 2)` (`src/services/TwoStemEngine.cpp:364`) → en un i5-1155G7 son **6 hilos girando**, lo que explica el 500-600 % que mide |
| «añadir el EP sin comprobar el resultado falla en silencio» | **CIERTO, peor de lo que dice** | `src/services/OnnxStemEngine.cpp:205-206` descarta el `OrtStatus*` sin log; `src/services/TwoStemEngine.cpp:383-388` loguea a stderr (invisible en la app empaquetada) y sigue. Además **CoreML se pide en las tres plataformas**, no solo en macOS |
| «`stemsMode` se lee solo en el constructor de `DeckPlayer`» | **PARCIALMENTE** | la lectura del archivo es en el ctor (`src/audio/DeckPlayer.cpp:168`), pero `SettingsModalComponent.cpp:614-615` **sí** actualiza el átomo en ambos decks al cambiarlo, y el átomo (`:501`) es lo que consulta `loadFile` (`:408`). El síntoma que describe tiene otra causa más probable: ver §S5 |
| «`kChunk = 343980` es obligatorio para htdemucs» | **CIERTO** | `src/services/OnnxStemEngine.cpp:13-15` (segmento de entrenamiento 39/5 s, `kStep = kChunk/2`, `kFade = kChunk/10`) |
| ~5,7 GB del 4-stem en fp32 / fp16 ahorra ~100 MB; DirectML rechaza `htdemucs_fp32.onnx`; su arranque perezoso baja a 180 MB | **NO VERIFICABLE AQUÍ** | datos del tester en su máquina; no los contradecimos, no los damos por ciertos |

## Decisiones del usuario (2026-12-13)

1. **Ruta Windows**: corregir con `#if JUCE_MAC` **y migrar** las carpetas existentes.
2. **Alcance del perezoso**: **perezoso puro** — el botón STEMS es el interruptor, sin
   opción nueva en Ajustes.
3. **RAM al apagar**: **liberar el worker y el anillo, conservar la caché terminada**
   (`stems2CacheBuf` si `stems2Cached`).
4. **Extras**: checks baratos (EP fallido visible, coherencia de modo) y **DirectML
   queda fuera** de este lote, respondido como propuesta a PR del contribuidor.

## Cambios

### S1 [MODIFY] `src/services/TwoStemEngine.cpp`, `src/services/OnnxStemEngine.cpp` — apagar el spin

- Añadir `session.intra_op.allow_spinning = "0"` y `session.inter_op.allow_spinning = "0"`
  con `AddSessionConfigEntry` (ya se usa en `src/services/OnnxStemEngine.cpp:179`, así que
  **no hace falta ninguna plumbing extra**: todo `OrtApi` es alcanzable desde la struct que
  devuelve `OrtGetApiBase()->GetApi()` con fallback 27→14 en `TwoStemEngine.cpp:26-37` y
  `OnnxStemEngine.cpp:17-30`).
- Dónde: justo tras `SetInterOpNumThreads(1)` en `src/services/TwoStemEngine.cpp:365`, y tras
  `SetInterOpNumThreads` en `src/services/OnnxStemEngine.cpp:176` (antes de la entrada
  `session.deterministic_compute` de `:179`). Un helper estático por archivo (los dos ya
  tienen su propio `ortApi()` y su macro `ORT_CHECK`, no hay header compartido que crear).
- **No** tocar `SetIntraOpNumThreads`: el problema es el reposo, no el throughput; bajar el
  número de hilos relentizaría la separación.
- El 4-stem queda cubierto porque `StemSeparationService` corre sobre `OnnxStemEngine`.
- Verificar con `grep -n "allow_spinning" src/services/*.cpp` tras editar.

### S2 [MODIFY] `src/services/StemSeparationService.cpp` — `stemsRoot()` por plataforma + migración

- `stemsRoot()` (`:27-33`): replicar el guard de `appSupportDir()` — macOS conserva
  `"Application Support/DiscNativePro/stems"` (**no cambia nada en macOS**, confirmado en
  disco: `~/Library/Application Support/DiscNativePro/` contiene `bin/`, `coreml_cache/`,
  `stems/`, `stems2/`); Windows/Linux pasan a `"DiscNativePro/stems"`.
- `[NEW] static juce::File legacyStemsRoot()`: devuelve la ruta mala histórica, y en macOS
  devuelve el mismo `stemsRoot()` (para que la migración sea un no-op por construcción).
- `[NEW] static void migrateLegacyStemsDirs()`: recorre los hijos de `legacyStemsRoot()` y de
  `legacyStemsRoot().getParentDirectory()/stems2` y los mueve a la ruta nueva con
  `juce::File::moveDirectoryTo`, **solo si** el destino no existe; si existe, deja el hijo
  viejo en su sitio (sin sobrescribir). Corre **una vez por proceso** desde un
  `static const bool migrated` dentro de `stemsRoot()`, antes de `createDirectory()`, para ir
  antes que cualquier lector (`src/audio/DeckPlayer.cpp:394` y `:1627` llaman a los helpers
  estáticos sin tocar el singleton). Nunca borra la carpeta raíz vieja.
- Nada más cambia de ruta: `stems2CacheDirFor` (`:56-60`) y `stems2DirFor` (`:62-71`) derivan
  de `stemsRoot()`, así que se corriguen en cascada.

### S2b [MODIFY] `src/services/LibraryCacheManager.{h,cpp}` — normalizar el `stemsDir` persistido

- La caché de biblioteca guarda la **ruta absoluta** del 4-stem (`src/services/LibraryCacheManager.h:32`,
  escrita desde `finalDir.getFullPathName()` en `src/services/StemSeparationService.cpp:356`,
  serializada en `LibraryCacheManager.cpp:312`/`:492`/`:683`) y `tryAttachStemsIfReady()` la
  consume tal cual (`src/audio/DeckPlayer.cpp:1626-1631`). Tras la migración, en Windows/Linux
  ese camino apunta a una carpeta ya movida y el deck dejaría de ver los stems.
- Fix: al **leer** la clave, si empieza con `legacyStemsRoot()` y esa ruta ya no existe,
  reescribir el prefijo a `stemsRoot()`. Sin writers nuevos ni re-serialización forzada: el
  próximo `saveCache()` del worker (A3) la persiste corregida.

### S3 [MODIFY] `src/audio/DeckPlayer.{h,cpp}`, `src/ui/DeckComponent.cpp` — arranque perezoso del 2-stem

Es el ítem grande. Separar **capacidad** de **worker corriendo**:

- **S3.1** `[NEW] bool stems2Capable() const` (en `src/audio/DeckPlayer.h`, junto a `:105-121`):
  pista cargada, `0 < durSec <= 900`, `!stemsPrecompute4`, y modelo disponible. El chequeo de
  modelo (`TwoStemEngine::isModelAvailable()`, que hoy solo corre en el worker,
  `:1764-1772`) se resuelve **una vez en `loadFile`** en un `std::atomic<bool> stems2ModelOk`,
  para no tocar disco desde `resized()`/`refreshStemButtons()`.
- **S3.2** `stems2Engaged` pasa a significar «worker corriendo o caché en RAM». El callback de
  audio **no cambia** (`:1028-1095` sigue leyendo `stems2Engaged`/`stems2Active`).
- **S3.3** `loadFile`: la rama (b) de caché de disco (`:402-407`) **se queda** (un cache-hit no
  cuesta CPU ni modelo). La rama (c) (`:408-423`) deja de arrancar el worker: ya no se crean el
  `AudioFormatReader` ni los anillos ni `stems2Engaged = true`. En su lugar se marca la
  capacidad y, si no hay caché de disco, se encola el precompute 4-stem solo en modo Completo
  (se conserva el `maybeEnqueue` de `:427`/`:432`).
- **S3.4** `[NEW] void startStems2FromCursor()` — **message thread, bajo `lock`**: snapshot de
  la posición, asignar `stems2Ring` **dentro del lock** (hoy `:415-419` queda fuera, después de
  que el `ScopedLock` de `:203` cierre en `:389`: con arranque en caliente eso es una carrera
  real porque el RT lee el anillo en `:1084-1085`), crear el reader, `generation =
  analysis->generation.load()` (como `:1631`), publicar `stems2Engaged = true` y llamar
  `startStems2Stream(..., origin = posiciónActual, generation)`.
  - `startStems2Stream` ya acepta `startOrigin44` y deriva `origin44`/`writeEnd44` de él
    (`:1748-1750`, `:1805-1807`), así que «arrancar desde el cursor» es expresable hoy.
  - Consecuencia documentada: los escritores de disco y el envelope vocal están condicionados
    a `origin44 == 0` (`:1830`, `:1847`). Si el usuario pulsa STEMS con la pista en el segundo 0
    (el caso normal: cargar → pulsar) la caché a disco y F3 siguen funcionando; si pulsa en
    mitad de la pista, esa pasada no genera caché persistente. No se añade código para
    «seguir separando desde 0 en segundo plano»: duplica el trabajo por un beneficio marginal.
- **S3.5** `[NEW] void stopStems2Worker()` — parar sin romper lo existente:
  - **No** usar `stems2Quit` (es de una sola vía: se pone en `:180` y nunca se limpia).
    `[NEW] std::atomic<int> s2AbortSeq`: el job captura su valor al arrancar y sale cuando
    cambia; el chequeo se añade junto a `!stems2Quit && isCurrent()` en `:1899` y en el bucle
    interno de chunks. El re-arranque toma el nuevo valor.
  - Tras señalar: `stems2Pool.removeAllJobs(true, 3000)` (un solo job, `src/audio/DeckPlayer.h:490`)
    para garantizar que el worker salió, y recién ahí liberar `stems2Ring` y bajar
    `stems2Engaged`/`stems2Covered`, todo bajo `lock`. Reutilizar el bloque de reset de `:379-386`
    como referencia de qué flags se tocan.
  - **Si `stems2Cached`**: conservar `stems2CacheBuf` (dato inerte, volver a pulsar es
    instantáneo). **Si no**: se pierde lo parcial (el anillo se libera) y el próximo arranque
    re-separa desde el cursor.
- **S3.6** `setStems2Active(on)` (`src/audio/DeckPlayer.h:107`): si `on` y no está engaged y hay
  capacidad → `startStems2FromCursor()`; si `!on` y estaba engaged → parar y liberar. Hoy hace
  no-op sin `stems2Engaged`, y `toggleStemsMaster()` (`:117-120`) depende de eso: sin este cambio
  el botón no volvería a encender nada.
- **S3.7** **Origen del hilo**: el botón (`src/ui/DeckComponent.cpp:509`) ya está en el message
  thread. **MIDI (`src/midi/MidiManager.cpp:808`) está en el hilo de MIDI**, así que crear una
  sesión ONNX desde ahí sería un problema nuevo que el perezoso introduce: same pattern que A1 —
  handoff con `juce::MessageManager::callAsync` y guarda CAS anti-duplicado. Dentro de
  `setStems2Active`, si `!MessageManager::getInstance()->isThisTheMessageThread()`
  (`juce_MessageManager.h:132`) se encola en vez de ejecutar, para no asignar un `AudioFormatReader`
  desde un hilo de audio si algún llamador futuro lo intenta.
- **S3.8** UI (`src/ui/DeckComponent.cpp`): la fila depende hoy de `isStemsReady() ||
  isStems2Engaged()` (`:2148`, `:2324`) — con arranque perezoso **nunca aparecería el botón que
  hay que pulsar**. Cambiar a `... || deck.stems2Capable()`. El rótulo VOC/INST (`:1679`, `:1694`)
  y `isStemsMasterAvailable()` (`src/audio/DeckPlayer.h:110`) pasan a usar capacidad, no engagement.
  Estado transitorio: mientras `stems2Engaged && !stems2Covered` el botón muestra el estado
  «listo» y el tooltip «separando…» (reusar el `setTooltip` ya existente de `:512-515` y
  `updateStemButtonTooltips()`), sin inventar un badge nuevo.
- **S3.9** Re-verificar tras el cambio: `stemQueuedTarget` (L3, `resetStemQueueState()`), la
  fila KEY de F12 y el badge «YT» de M1 no deben resentir el reordenamiento de `loadFile`.

### S4 [MODIFY] `src/services/OnnxStemEngine.cpp:204-206`, `src/services/TwoStemEngine.cpp:382-388` — EP fallido visible

- Envolver el append de CoreML en `#if JUCE_MAC` (hoy se pide en las tres plataformas y en
  Windows/Linux falla siempre).
- En `OnnxStemEngine.cpp`, sustituir el descarte mudo del status por
  `juce::Logger::writeToLog("stems4: CoreML no disponible, uso CPU: " + msg)`; en
  `TwoStemEngine.cpp:383-388`, además del `fprintf` a stderr, escribir también al log de JUCE.
- **No** convertir el fallo en error duro: el camino CPU debe seguir funcionando igual.

### S5 [MODIFY] `src/ui/SettingsModalComponent.cpp:614-615` — `stemsMode` también en el preview deck

- El combo aplica el modo a `getDeck(0)` y `getDeck(1)` pero **no** a `getPreviewDeck()`
  (`src/audio/AudioEngine.h:45`, `:138`), que construye su `DeckPlayer` y lee
  `loadStemsModeDefault()` una sola vez en el ctor (`src/audio/DeckPlayer.cpp:168`). Si se cambia
  de modo con el preview ya usado, ese deck queda con el valor viejo. Añadir el `setStemsPrecompute4`
  del preview deck junto a los otros dos.
- Lo que **no** hago: releer `settings.json` en cada `loadFile`. Sería el remedio literal del
  reclamo, pero `settings.json` no tiene single-writer ni save atómico (diez módulos hacen
  read-modify-write), así que re-leerlo introduce una carrera nueva por un caso que la
  sincronización en memoria ya cubre. Se responde al reporteador como problema conocido y aparte.

## Riesgos y fallos considerados

- **Liberar el anillo mientras el RT lo lee**: por eso `stems2Engaged=false` y el `setSize` van
  **después** de confirmar la salida del worker y **bajo `lock`** (S3.5). La secación inversa
  (liberar → luego bajar el flag) usaría memoria liberada.
- **Asignar anillos/reader fuera del lock** en el arranque en caliente: S3.4 los mete dentro.
- **Carrera con `play()` inmediato** al tomar la posición (comentario explícito en `:1803-1804`):
  el worker ya soporta restart por `s2SeekGen`/`s2SeekTarget44` (`:1294-1305`, `:1902-1916`), así
  que un salto posterior al arranque se recupola solo; no se intenta "arreglar" el snapshot.
- **Migración con un trabajo de separación en curso**: la migración corre en el primer
  `stemsRoot()` del proceso, antes de que `StemSeparationService` (hilo de baja prioridad) y los
  workers por deck resuelvan rutas.
- **MSIX / permisos**: el reporteador ve «Acceso denegado» creando carpetas. Bajo MSIX
  `%APPDATA%` se virtualiza; si el `moveDirectoryTo` falla, la app **no** puede quedarse sin
  stems → por eso S2 no borra la raíz vieja y S2b conserva el prefijo legado como fallback de
  lectura. Si el move falla, se sigue escribiendo en la ruta nueva y lo viejo queda intacto.
- **Regresión de rendimiento percibida**: pulsar STEMS ya no es instantáneo (init de ORT +
  separación en tiempo real, `:1764-1772`). Mitigación honesta: el tooltip «separando…» y que la
  caché de disco siga dando arranque instantáneo en la segunda carga (rama (b) intacta).
- **Primer arranque desde MIDI con el hilo de MIDI**: handoff obligatorio (S3.7); sin eso se
  pasaría un `createReaderFor` (I/O) al hilo de MIDI.
- **No verificable en esta máquina**: la migración de rutas en Windows/Linux (el guard hace que
  en macOS sea no-op por construcción) y el efecto real de `allow_spinning` sobre el CPU idle en
  Windows. Requiere la build de prueba que ofrece el propio reporteador.

## Plan de verificación

1. `cmake --build build -j8` → 0 errores, 0 warnings propios (se permite solo el de
   `libonnxruntime` built for newer version 14.0). Relanzar según AGENTS.md paso 4 y confirmar
   `pgrep -fl DiscNativePro`.
2. **Rutas en macOS (no regresión)**: antes y después, `ls ~/Library/Application\ Support/DiscNativePro`
   debe seguir mostrando `stems/` y `stems2/` con sus firmas; y `~/Library/DiscNativePro/settings.json`
   intacto (es otra raíz, no la tocamos).
3. **CPU/RAM en reposo**: cargar dos pistas, no reproducir, no pulsar STEMS. Medir con
   `ps -o pid,rss,%cpu,thcount -p $(pgrep -x DiscNativePro)` y `top -l 3 -s 1 -pid …`. Esperado:
   sin `onnxruntime` activo por deck (el worker no arranca) y, si queda una caché de disco, RAM
   del orden de los buffers de audio y no de ~170 MB/deck.
4. **Pulse STEMS**: arranca el worker, suena la suma de stems, el badge pasa a listo, y con
   `stems2Covered` activo se ve avance. Con la pista en el segundo 0, comprobar que aparecen
   `vocals.wav`/`instrumental.wav` en `stems2/<firma>` (S3.4: la caché a disco sigue viva).
5. **Apagar STEMS**: el CPU cae a ~0 (no queda el worker corriendo), y si la separación había
   terminado, volver a encender es instantáneo (caché conservada); si no, re-separa.
6. **Spin ONNX**: con STEMS activo y la pista pausada, el CPU en reposo debe ser claramente menor
   que antes del cambio (el worker sigue adelantando hasta `kAhead44`, `:1777`, y luego duerme).
7. **MIDI**: mapear un pad a `stems_active` y verificar que enciende/apaga sin colgar (S3.7).
8. **Preview deck**: usar el preview, cambiar el modo en Ajustes, volver a preescuchar otra pista
   y confirmar que respeta el modo nuevo (S5).
9. `--snapshot` (`src/Main.cpp:114-116`) para confirmar que la fila de stems y la KEY siguen
   dibujándose con la ventana al mínimo (1120×600, M2 de ayer).
10. Migración y `allow_spinning` en Windows: pedir build de prueba al reporteador (él ya ofreció
    su entorno Windows 11 i5-1155G7 y sabe medir).
11. Documentar en `walkthrough.md`.

## Criterios de aceptación

- Con dos pistas cargadas, sin reproducir y sin pulsar STEMS: el worker 2-stem **no existe** y el
  consumo de CPU en reposo attributable a ONNX es ~0.
- Con STEMS en uso, ONNX no deja hilos girando (baja el CPU idle respecto de la build actual).
- En Windows/Linux la caché vive bajo `%APPDATA%\DiscNativePro` / `~/.config/DiscNativePro` y las
  separaciones ya hechas se conservan tras la migración; si la migración falla, la app sigue
  separando y no pierde audio.
- Un execution provider rechazado queda en el log de la app, no en silencio.
- Cero regresiones audibles en stems 2-stem/4-stem, F3 (vocal activity), L3 (cola de stems) y la
  fila KEY de F12. El callback de audio no gana asignaciones ni locks nuevos.

## Fuera de alcance (quedan anotados para decidir después)

- **DirectML en el 2-stem**: requiere vendor de un runtime DistML (`third_party/onnxruntime/windows`
  hoy no trae headers ni DLL de DML; los binarios ORT están commiteados, no se descargan), más
  `CMakeLists.txt:406-414`, `installer/windows/installer.iss:48-49`,
  `tools/check-windows-packaging.sh:15-16`, `.github/workflows/build-windows.yml:58-70` y el peso
  del instalador. Ninguna de esas rutas es verificable en este equipo. El origen del runtime Windows
  actual no está registrado en el repo (no hay URL/NuGet documentado) — hay que resolverlo antes.
- El colchón de streaming que propone (anillo 30 s, adelanto 15 s, tramos 32 k) es **tuning de
  DirectML**; sin DML no lo cambio.
- `stemsMode` releído desde `settings.json` (ver §S5 y el riesgo del multi-writer).
- Issues #3 (UI con escalado alto de Windows) y #4 (yt-dlp de macOS en Windows): no tocan este lote.
- Docs: `docs/plans/plan-actual.md:17` describe mal la raíz de `settings.json` (dice
  `~/Library/Application Support/DiscNativePro`; es `~/Library/DiscNativePro`).

## Respuestas al issue (borradores listos para publicar)

Posture general: confirmar lo que es cierto con las líneas reales, corregir lo que no, y separar
claramente «esto ya está cambiado» de «te pedimos PR». Todo en español, con medidas. Las rutas con
número de línea de la 1.6.0 se mantienen a propósito: es la base que él tiene instalada; al lado va
la función del fix en `82cc4ce`.

--- INICIO BORRADOR 1 — respuesta al cuerpo del issue ---

Buenísimo el reporte con medidas, gracias. Confirmado casi todo, y ya está cambiado: va en el PR #8
(commit `82cc4ce`), sale en la próxima versión. Te dejo las líneas de la **1.6.0** (lo que tenés vos
hoy) para que veas de dónde partimos:

- El arranque en carga estaba en `src/audio/DeckPlayer.cpp:408-423` (rama (c) del `loadFile`, no en
  la 233). Los ~170 MB por bandeja te cuadran: `stems2CacheBuf[2]` con la pista entera en float32
  estéreo, 44.1 kHz.
- Tenías razón en lo de fondo: `setStems2Active()` solo hacía un `store` sobre `stems2Active`
  (`src/audio/DeckPlayer.h:107`) y la condición del worker (`src/audio/DeckPlayer.cpp:1899`) era
  `!stems2Quit && isCurrent()`, o sea que **ignoraba** el botón. Apagar STEMS dejaba separando a full
  velocidad, el anillo de 20 s asignado y los buffers en RAM. No había ninguna ruta de parada a mitad
  de sesión (`stems2Quit` solo se ponía en el destructor).

Lo que cambió:

1. **Arranque perezoso**, como proponías. `loadFile` ya no siembra el worker: solo declara capacidad
   (rama (c) en `DeckPlayer.cpp:408-416`) y la primera pulsación de STEMS lo arranca **desde la
   posición del cursor** (`startStems2FromCursor()`, `DeckPlayer.cpp:1742` —el método ya aceptaba un
   offset, así que no hubo que rehacer el streaming). Al apagar, `stopStems2Worker()` (`:1799`) corta
   el hilo y libera el anillo, y la memoria solo se suelta cuando el pool confirma que el job salió.
   Dos matices honestos:
   - Si la separación ya había terminado, conservamos `stems2CacheBuf` a propósito: es dato inerte
     (no cuesta CPU) y así volver a encender es instantáneo. Si no terminó, se descarta lo parcial.
   - Los escritores de disco y el envelope de actividad vocal siguen condicionados a
     `origin44 == 0`. Si pulsás STEMS con la pista en el segundo 0 —que es el flujo normal, cargar y
     pulsar— la caché en `stems2/` y la detección vocal funcionan igual; si pulsás en mitad de la
     pista, esa pasada no deja nada en disco y el autocue cae al inicio del verso.
   - El botón es el interruptor: no agregamos «stems automáticos al cargar» a Ajustes, menos estado
     persistente y el comportamiento es el que uno espera del botón. Para eso la UI y MIDI ahora
     preguntan por capacidad (`stems2Capable()` / `isStems2Mode()`, `DeckPlayer.h:113` y `:122`) y no
     por worker vivo: si no, con el arranque perezoso el botón nunca aparecería y no se podría
     encender nada. Ese era el huevo-gallina.
2. **CPU en reposo**: `session.intra_op.allow_spinning = "0"` e `session.inter_op.allow_spinning =
   "0"` en las dos sesiones (`TwoStemEngine.cpp:70-73`, llamada en `:376`;
   `OnnxStemEngine.cpp:63-66`, `:187`). Ojo con el dato que confirmamos: nuestras ORT son build
   estándar, y el header dice que el default de esas claves es `1` salvo builds
   `ORT_CLIENT_PACKAGE_BUILD` (`third_party/onnxruntime/windows/include/onnxruntime_session_options_config_keys.h:219`).
   Como además fijamos `SetIntraOpNumThreads(hw-2)` (`TwoStemEngine.cpp:374`, sigue igual), en tu
   i5-1155G7 son 6 hilos girando → eso explica el 500-600 % que medís. El arranque perezoso elimina
   el gasto cuando no usás stems; el spin lo baja cuando sí. No bajamos el número de hilos a
   propósito, para no relentizar la separación.
3. **Ruta de caché en Windows** (tu punto 3, verificado y corregido): `stemsRoot()` es por plataforma
   (`StemSeparationService.cpp:90`). En la 1.6.0 no tenía el `#if JUCE_MAC` que sí tiene
   `appSupportDir()`, así que en Windows quedaba
   `%APPDATA%\Application Support\DiscNativePro\stems`; la causa es que el
   `userApplicationDataDirectory` de JUCE **ya incluye** la semántica de cada plataforma
   (`~/Library` en macOS, `%APPDATA%` en Windows, `~/.config` en Linux). Como las cachés ya separadas
   no se pueden perder, va migración una vez por proceso —que no pisa un destino existente ni borra la
   raíz vieja— más normalización de los `stemsDir` persistidos al deserializar la biblioteca
   (`LibraryCacheManager.cpp:13`, aplicada en `:517`). **Afecta también a Linux**, que estaba igual de
   roto. Probable explicación de tu «Acceso denegado» al crear carpetas: esa ruta rara, y si además
   venís del paquete de la Store, la virtualización de `%APPDATA%`. Si con la build nueva te sigue
   fallando, decinos si instalaste con el Setup.exe o desde la Store.

No entra acá: el `kChunk = 343980` (es el segmento de entrenamiento de htdemucs,
`src/services/OnnxStemEngine.cpp:13-15`, no lo podemos tocar sin reexportar) y DirectML, que respondo
en el comentario de abajo.

**Build de prueba**: el job de Windows del PR está verde y deja `DiscNativePro-Windows-x64` (exe +
`WebView2Loader.dll` + las dos DLL de ONNX Runtime, ~11 MB, 90 días de retención), en
https://github.com/axel-molina/DiscNativePro/actions/runs/49199277383. Lo que me interesa medir es
CPU/RAM en reposo con una pista cargada y sin reproducir, y que las separaciones que ya tenías
aparezcan igual pese a la ruta nueva.

--- FIN BORRADOR 1 ---

--- INICIO BORRADOR 2 — respuesta al comentario (DirectML y hallazgos) ---

Excelente laburo, esto vale más que medio sprint —esto es respuesta a tu comentario de tests en
Windows (https://github.com/axel-molina/DiscNativePro/issues/6#issuecomment-7671837837). Voy punto por
punto.

**1. DirectML en el 2-stem.** No lo puedo verificar acá (desarrollo en macOS) y tus números son
demasiado buenos para descartarlos, pero **no entra en este lote**: para nosotros significa vendor
de un runtime con DML, y hoy `third_party/onnxruntime/windows` no trae ni headers ni DLL de DML, no
hay ninguna referencia a DirectML en `CMakeLists.txt`, `installer.iss`,
`tools/check-windows-packaging.sh` ni en el workflow de Windows, y encima no está registrado de qué
paquete NuGet salió el `onnxruntime.dll` que distribuimos. Si te interesa, **separamos tu parte de
DML en un PR limpio y lo revisamos**, con estas condiciones:

- Comprobar el `OrtStatus*` del append del EP y hacer fallback real a CPU (ver punto 2).
- Todo el camino DML bajo `#if JUCE_WINDOWS`, sin tocar el de macOS (CoreML) ni el de Linux.
- Los cambios de empaquetado van en el PR: `CMakeLists.txt:406-414`,
  `installer/windows/installer.iss:48-49`, `tools/check-windows-packaging.sh:15-16`,
  `.github/workflows/build-windows.yml:58-70`, y decir cuánto pesa el instalador resultante.
- El `allow_spinning=0` **no lo traigas en tu PR**: ya está en el PR #8, medido y mergeado. Tu parte
  queda reducida a DirectML, con o sin eso.

**2. DirectML en el 4-stem (rechazo del EP).** Confirmado, y era peor de lo que describís: en el
4-stem el status del append **se descartaba sin loguear nada**
(`src/services/OnnxStemEngine.cpp:205-206` en la 1.6.0), así que el fallo era invisible por diseño. En
el 2-stem sí se logueaba, pero a stderr (`src/services/TwoStemEngine.cpp:383-388`), que en la app
empaquetada no lo ve nadie. Y había un detalle extra: **pedíamos CoreML en las tres plataformas**, no
solo en macOS, o sea que en Windows ese append fallaba siempre y hace tiempo. Está hecho en el PR #8:
`#if JUCE_MAC` en el append y `juce::Logger::writeToLog` en ambos cuando el provider es rechazado
(`OnnxStemEngine.cpp:223`, `TwoStemEngine.cpp:401`). No lo convertimos en error duro: el camino CPU
tiene que seguir funcionando igual, y en Windows/Linux hoy es el único que hay hasta que entre DML.

**3. `stemsRoot()` en Windows.** Verificado y corregido, con migración de las cachés existentes y
normalización de las rutas ya persistidas en la biblioteca. Y estaba igual en Linux. Ver borrador de
arriba para la causa (JUCE y su `userApplicationDataDirectory`).

**4. `stemsMode` se lee solo en el constructor.** Acá discrepo, y creo que tu síntoma viene por otro
lado. La lectura del archivo es en el ctor (`src/audio/DeckPlayer.cpp:168`), pero el combo de Ajustes
**sí** actualiza el átomo en los dos decks al cambiarlo (`src/ui/SettingsModalComponent.cpp:614-615`),
y lo que consulta `loadFile` es el átomo (`:408`), no el archivo. Lo que sí encontramos: al
`previewDeck` no se le propagaba el cambio (`src/audio/AudioEngine.h:45`) y eso está arreglado en el
mismo commit (`SettingsModalComponent.cpp:618`). Mi hipótesis para lo tuyo sigue siendo la ruta de
caché: si `stems2DirFor()` te apuntaba a una ruta que no existe, la pista no encuentra su caché, y el
modo que ves activo depende de dónde caiga la lectura. Si con la build nueva te sigue pasando, pasame
el `stemsMode` de tu `settings.json` y el `lastError` del deck.

**5. `kChunk = 343980`.** Confirmado, es fijo por el entrenamiento de htdemucs
(`src/services/OnnxStemEngine.cpp:13-15`) y no lo tocamos. Tu lectura de que fp16/int8 ahorra ~100 MB
del pico y no el pico la doy por buena sin haberla medido.

**6. Escritura de la caché 2-stem desde la biblioteca.** Me apuntás que
`File::createDirectory()` te devolvía «Acceso denegado» incluso corriendo como tu usuario. El fix de
ruta ya está en la build de prueba del link de arriba: reintentalo con esa antes de darlo por
reproducable. Si sigue, el siguiente paso es que nos pases la ruta exacta que resulta de
`stems2CacheDirFor()` en tu máquina y si la instalación es Setup.exe o paquete de la Store. No lo
damos por cerrado.

Gracias de nuevo por medir en vez de solo quejarte: los dos hallazgos que sostienen el fix (las claves
de spinning y el huevo-gallina de la fila de stems) van acreditados en el mensaje del commit.

--- FIN BORRADOR 2 ---

## Orden de ejecución y riesgo

De menor a mayor riesgo, con build + relaunch por grupo (protocolo AGENTS.md):

1. **S1** (spinning) y **S4** (EP visible) — aislados, en `src/services/`, no tocan hilos ni UI.
2. **S5** (propagar `stemsMode` al preview deck) — una línea.
3. **S2 + S2b** (ruta + migración + normalizar `stemsDir`) — se prueban juntos; en macOS es
   no-regresión por construcción y en Windows necesita QA externo.
4. **S3** (perezoso) — al último porque toca el contrato de `stems2Engaged`, el mensaje thread,
   el hilo de MIDI y la UI de la fila. Suborden: S3.1/S3.2 → S3.4/S3.5 → S3.3 → S3.6 → S3.7 → S3.8.

## Estado

**EJECUTADO el 2026-12-13** con la autorización explícita del usuario («adelante, ejecutá el lote
S1 → S4 → S5 → S2/S2b → S3 con build y relaunch por grupo»). Los cinco grupos están escritos,
compilados (0 errores, solo el warning permitido de ORT) y relanzados; el detalle de lo ejecutado y
las desviaciones respecto a este texto vive en `walkthrough.md`, sección «Issue #6 — CPU en reposo y
arranque perezoso del 2-stem».

Dos decisiones previas del mismo día siguen en pie: el perezoso y el spinning **los implementamos
nosotros** (no se adopta el PR #7 como base, ver la sección «Comunidad»).

**Publicado en git, no en GitHub.** El lote quedó en un único commit, `82cc4ce` (amend de `1f599a2`
para agregar el crédito a @proscam-svg en el body, con la rama aún sin pushear). Con autorización
explícita del usuario se pusheó la rama y se abrió el **PR #8** contra `main` (`MERGEABLE`, sin
conflicto: el commit extra de main es el appcast del CI). Como los workflows de Windows y Linux no
corren en los PR, se despacharon a mano sobre la rama y los dos quedaron **en verde**, con artefactos
(`DiscNativePro-Windows-x64` ~11 MB, `DiscNativePro-Linux-x64` / `-AppImage` / `-deb`). Los seis
borradores pasaron a tiempo presente con el hash y el link del build de prueba, y **están publicados**
(ver la sección «Comunidad» para los enlaces).

Pendiente: el QA interactivo de la lista final y el escenario Windows de S2/S2b (acá solo se
verificó que en macOS la migración es no-op). Por eso el release **1.6.1 no se cortó todavía**:
publicar un tag dispara `release.yml` y deja el item del appcast, o sea Sparkle llevándole el cambio a
todos los usuarios de Windows antes de que alguien verifique esa migración en Windows. La secuencia
recomendada es build de prueba → confirmación del colaborador → bump, tag y release.

---

# Comunidad — PR #7 e issues en espera — 2026-12-13

request_feedback: true
user_facing: true

## Objetivo

El plan del issue #6 dejaba afuera el resto de la cola: hay un **PR abierto de un contribuidor**
que cabalga tres de nuestros ítems, y **dos issues fixeados hace 10 días que nadie cerró ni
agradeció**. Esto se responde junto con el #6, no después.

## Cola real (verificada hoy)

| Elemento | Estado | Qué espera | Evidencia |
|---|---|---|---|
| PR #7 (proscam-svg) | **ABIERTO, `CONFLICTING`** vs `main`, +171/−46, 12 archivos, 7 commits, creado 12:17Z | Revisión. Y ojo: escribió «sin PR todavía (no quiero abrir uno con la parte de caché a medias)» 14 minutos antes de abrirlo | `gh pr view 7` |
| Issue #4 (yt-dlp de macOS en Windows) | ABIERTO, **fixeado y ya publicado** | Cerrar con crédito. El reporter de #6 pidió cerrarlo al mergeear PR #5, y PR #5 se mergeó el 2026-12-03 | merge `11a6087`, follow-up `e1d3782` — **los dos dentro del tag `v1.6.0`** (verificado con `git merge-base --is-ancestor`), y en el árbol: `src/services/YouTubeAudioDownloader.cpp:110-121` (nombre del binario por plataforma) + `:369` (descarta un binario presente pero inservible, tipo Mach-O en Windows) |
| Issue #3 (UI no cabe con escalado 250 %) | ABIERTO, **parcialmente resuelto** | Confirmación del reporter antes de cerrar | el clamp al display existe (`src/Main.cpp:59-67`, `setGlobalScaleFactor`) y el mínimo de 1120 px (`src/Main.cpp:208`) viajó en `4f84277`, **publicado en la 1.6.0**; su pantalla lógica es 1200×752 → entra, pero nadie lo probó a 250 % real |
| Issue #1 (universal sin slice Intel) | ABIERTO, respondido por el dueño el 2026-11-04 con el fix del workflow | Confirmación de `japr99` reprobando, y cerrar | `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` aplicado desde v1.4.0; en Intel el 2-stem degrada a ORT 1.22 por la falta de wheels oficiales |
| PR #5 (mismo autor) | MERGED 2026-12-03 | Nada, pero es el historial del contribuidor: **dos aportes ya mergeados** | `11a6087` |
| Issue #2 | CERRADO | Nada | — |
| DiscNativeProWeb / QRCodeDj | sin issues ni PRs abiertos | Nada | `gh issue list` → `[]` en ambos |

## Revisión técnica del PR #7 — hallazgos con evidencia

Su premisa central es **cierta y la verifiqué**: el `onnxruntime.dll` que distribuimos en Windows
no exporta el proveedor DML (los EP presentes son CANN, CPU, Cuda, Dnnl, MIGraphX, OpenVINO,
TensorRT, VitisAI — no hay DML), así que sin cambiar el runtime no hay GPU. Las medidas que trae
son consistentes con lo que explica el issue. Pero tal como está no se puede mergear:

- **R1 — downgrade silencioso del runtime vendendo**: cambia `third_party/onnxruntime/windows/lib/onnxruntime.dll`
  de la build **1.31.1** actual (verificado por `strings` en el DLL del repo) a la de
  `Microsoft.ML.OnnxRuntime.DirectML **1.22.1**`. Los headers de `third_party/onnxruntime/windows/include`
  siguen declaring `ORT_API_VERSION 31` (`onnxruntime_c_api.h:43`). Mezclar header 1.31 con runtime
  1.22 funciona hoy solo por el fallback descendente `GetApi(31→14)`
  (`src/services/TwoStemEngine.cpp:26-37`), y es una trampa para el que agregue una API nueva.
  Sumado: macOS queda en 1.27, Linux en 1.31, Windows en 1.22 → tres versiones distintas. Falta
  además cualquier registro de procedencia (URL del paquete, SHA-256), que ya es deuda del repo.
- **R2 — binario basura commiteado**: `third_party/onnxruntime/windows/lib/onnxruntime-cpu.dll.bak`.
- **R3 — clave de ONNX inexistente**: usa `session.intra_op.force_spinning_stop` = `"0"`. La clave
  real es `session.force_spinning_stop` (header de Windows línea **339**), y su semántica es "1"
  (fuerza el stop tras el último `Run()`), no "0". Con lo que esa línea es un no-op silencioso; lo
  que sí hace efecto es su `allow_spinning = "0"`, que coincide con nuestro **S1**.
- **R4 — no arregla lo que él mismo denunció**: el append de DML hace
  `if (auto* st = fn(...)) api->ReleaseStatus(st);` — descarta el status sin loguear, el mismo
  patrón mudo de `src/services/OnnxStemEngine.cpp:205-206` que deja el badge en «processing». Es
  exactamente **S4**, que en su PR no entra.
- **R5 — carga dinámica por nombre**: `juce::DynamicLibrary ortLib ("onnxruntime.dll")` +
  `getFunction("OrtSessionOptionsAppendExecutionProvider_DML")`. Depende del search path (en MSIX
  hay que validarlo) y mezcla dos maneras de tener ORT en el proceso (linkado en `CMakeLists.txt:405`
  y cargado a mano).
- **R6 — empaquetado sin tocar**: ni `CMakeLists.txt:406-414`, ni
  `installer/windows/installer.iss:48-49`, ni `tools/check-windows-packaging.sh:15-16`, ni
  `.github/workflows/build-windows.yml:58-70`. `DirectML.dll` no se declara como dependencia
  (en Windows 10 1903+ suele venir en System32, así que probablemente funcione, pero va sin probar
  ni documentar).
- **R7 — scope creep y RAM en contra del issue**: adentro del PR de rendimiento hay colores por
  stem (§6) y un badge de progreso nuevo en la biblioteca (§7), y el colchón de streaming sube el
  anillo de 20 s a 30 s con `kFeed` de 16 k a 32 k (+21 MB por bandeja, él mismo lo calcula), lo
  cual pelea con el objetivo de RAM del #6. El colchón grande tiene sentido **con** GPU; sin GPU
  (nuestro caso hoy) es RAM tirada.
- **R8 — no tocó `stemsRoot()` y sé por qué le fue mal**: probó la ruta nueva en Windows, dice que
  "empeoró" y la dejó. La explicación es la que anticipamos en **S2b**: la caché de biblioteca
  persiste la ruta absoluta del 4-stem (`src/services/LibraryCacheManager.h:32`, escrita en
  `src/services/StemSeparationService.cpp:356`) y `tryAttachStemsIfReady()` la consume cruda
  (`src/audio/DeckPlayer.cpp:1626-1631`) → al cambiar la raíz sin normalizar esos caminos, todas
  sus separaciones previas "desaparecen". Su instinto de retroceder fue correcto con su código.
- **R9 — está en conflicto contra `main`** y la zona conflictiva es justo `loadFile` /
  `toggleStemsMaster`, donde aterrizan nuestros S3 y los fixes de la auditoría (B1/A2/A1/A3).
  Re-verificado después del release: `origin/main` está en `73a4d5e` (appcast de v1.6.0), el batch de
  correcciones **ya entró** con `4f84277`, y el PR sigue `OPEN`/`CONFLICTING` sin actividad desde
  12:17Z. Es decir: su diff está escrito sobre un árbol anterior a nuestras correcciones de hilos,
  por eso el conflicto cae exactamente encima del código que arreglamos.

**Solapamiento**: el PR #7 implementa S1 (spin), S3 (perezoso, con su `stems2CanStart` /
`stems2Capable`) y S5 (relectura de `stemsMode` en cada carga), además del hallazgo del huevo-gallina
de la fila de stems, que es el mismo que encontramos en `src/ui/DeckComponent.cpp:2148` y `:2324`.
Su perezoso arranca en el cursor y acepta perder la caché a disco en ese caso; el nuestro decide lo
mismo por la misma razón. Es la misma solución, dos veces.

## Borradores de respuesta (listos para publicar, falta el ok del dueño)

--- INICIO BORRADOR 3 — comentario de review del PR #7 ---

Primero: gracias. Esto es exactamente lo que necesita este proyecto, el #5 ya estaba buenísimo y acá
hay measurements reales. Te dejo el review: tu hallazgo central ya está mergeado por nuestro lado, y
lo que sigue es pedirte el resto rebaseado.

**Lo que ya está en el repo, con tu crédito en el mensaje del commit** (PR #8, `82cc4ce`):
- `allow_spinning = "0"` intra e inter en los dos motores. Verifiqué el default en el header que
  distribuimos: es `1` salvo builds `ORT_CLIENT_PACKAGE_BUILD`, y como fijamos
  `SetIntraOpNumThreads(hw-2)` en `src/services/TwoStemEngine.cpp:374`, en tu i5 son 6 hilos girando →
  tu 500-600 %.
- El arranque perezoso y el huevo-gallina de la fila: llegué a la misma conclusión por
  `DeckComponent.cpp:2148`/`:2324`, y tu `stems2Capable()` es el nombre que le puse yo también.
- Que el EP se descarta sin loguear: ahora es explícito en `OnnxStemEngine.cpp:223`, y el append de
  CoreML quedó bajo `#if JUCE_MAC`.

**Lo que te pido cambiar en el PR reducido (ninguno es de fondo, son de forma):**

1. **No bajar el runtime a 1.22.1.** Reemplazar `onnxruntime/windows/lib/onnxruntime.dll` por el
   DirectML de NuGet 1.22.1 nos deja header 1.31 (`ORT_API_VERSION 31`) con runtime 1.22, y tres
   versiones distintas en el repo (macOS 1.27, Linux 1.31, Windows 1.22). Sobrevive hoy por el
   fallback `GetApi(31→14)`, pero es una trampa. Si hay una build DML de 1.31 (o la última que
   publiques con DML), esa. Y necesito en la descripción del PR: URL del paquete exacta, versión y
   SHA-256 de los dos DLL — este repo no registra de dónde salió el runtime actual y no quiero
   repetir el error.
2. **Sacar `third_party/onnxruntime/windows/lib/onnxruntime-cpu.dll.bak`.** Un backup en git no.
3. **La clave está mal y es un no-op**: `session.intra_op.force_spinning_stop` no existe. La real es
   `session.force_spinning_stop` (header de Windows `:339`) y su valor semántico es `1` (fuerza el
   stop cuando vuelve el último `Run()`), no `0`. Como tu `allow_spinning=0` ya hace el trabajo, la
   línea sobra; si la querés, dejala bien y medida.
4. **Comprobá el status del append de DML**, no lo descartes:
   `if (st) { ReleaseStatus(st); /* y loguear */ }` es justamente lo que nos dejó el badge colgado
   en «processing» con el 4-stem. Escribí al log de JUCE (`juce::Logger::writeToLog`), que en la app
   empaquetada stderr no se ve.
5. **Empaquetado**: sin tocar `CMakeLists.txt:406-414`, `installer.iss:48-49`,
   `tools/check-windows-packaging.sh:15-16` y el workflow de Windows, el PR solo anda en tu máquina.
   Y hay que decir si `DirectML.dll` se copia o se asume del sistema (en Win10 1903+ viene en
   System32; en una VM limpia quizá no).
6. **El DynamicLibrary por nombre**: cargamos ORT linkado (`CMakeLists.txt:405`) y encima
   `juce::DynamicLibrary ("onnxruntime.dll")`. Prefiero llamar al símbolo exportado por el link
   normal o, si tiene que ser dinámico, documentar por qué y validar la ruta de búsqueda con el
   paquete de la Store (MSIX virtualiza y cambia el search path).
7. **Partí el PR**: (a) runtime+DML, (b) colores/badge de progreso, (c) colchón de streaming. La (b)
   de tu lista original —`allow_spinning`— ya no va, eso está en el #8. El colchón (anillo 30 s,
   `kFeed` 32 k, +21 MB por bandeja) tiene sentido con GPU, y el issue #6 es justamente sobre no pagar
   RAM de más: sin DML mergeado, lo dejo afuera. Los colores y el badge me gustan, pero van en su
   propio PR.

**Sobre `stemsRoot()`**: tu prueba «cambiar la ruta y empeoró» tiene explicación y no fue tu error.
La caché de biblioteca guarda la **ruta absoluta** del 4-stem (`LibraryCacheManager.h:32`, escrita en
`StemSeparationService.cpp:356`) y el deck la consume tal cual; si cambiás la raíz sin normalizar esos
caminos, todas las separaciones que ya tenías dejan de verse. Eso ya está hecho en el #8: migración de
carpetas una vez por proceso + normalización del prefijo al deserializar
(`LibraryCacheManager.cpp:13`, aplicada en `:517`). Si te interesa seguir el frente de Windows, el
missing piece ahora es verificar esa migración sobre una biblioteca con caché vieja.

**Rebase y a quién le toca** (decisión del dueño del repo el 2026-12-13, abajo en «Decisiones»):
S1/S3/S5 ya están aterrizados sobre lo que había en `main` con la 1.6.0, en el PR #8, y sobre eso te
pido el PR reducido a DirectML rebaseado. Por qué así: el perezoso toca el contrato de
`stems2Engaged`, el message thread y el hilo de MIDI, y esa parte ya la teníamos decidida y medida (con
los fixes de hilos de la auditoría en el árbol); tu parte de GPU es la que yo no puedo validar acá — no
tengo Windows ni GPU Intel en esta máquina — así que esa sí te la dejo a vos. Me interesa más que el
runtime DML entre bien, y en eso tu medición manda sobre la mía.

--- FIN BORRADOR 3 ---

--- INICIO BORRADOR 4 — cerrar issue #4 con crédito ---

Cerrado. El fix está mergeado con el PR #5 (`11a6087`) y reforzado en `e1d3782`: el instalador de
yt-dlp ahora pide el binario de su plataforma
(`src/services/YouTubeAudioDownloader.cpp:110-121`: `yt-dlp_windows` / `yt-dlp_macos` /
`yt-dlp_linux`) y si encuentra un binario inservible en el sitio (el Mach-O que quedó de la build
anterior) lo descarta y lo vuelve a bajar (`:369`). Los dos commits están dentro del tag **v1.6.0**,
así que ya te lo bajó. Actualizá y probá; si te sigue fallando, reabrilo y lo miramos.

Gracias a @GR0U8 por el reporte con los bytes mágicos (`CAFEBABE` en un `.exe` de Windows lo dice todo)
y a @proscam-svg por el PR #5 que lo arregla.

--- FIN BORRADOR 4 ---

--- INICIO BORRADOR 5 — issue #3, cerrar con confirmación ---

Creo que esto ya está resuelto, pero quiero confirmación tuya antes de cerrar porque mi pantalla no
es la tuya.

Qué cambió:
- El PR #5 (`11a6087`) agregó el ajuste al display en el arranque (`src/Main.cpp:59-67`), incluyendo
  `setGlobalScaleFactor` con piso en 0.6.
- Desde la **1.6.0** el tamaño mínimo de ventana es **1120×600** (`src/Main.cpp:208`) con la fila de
  performance recalculada, así que tu área lógica de 1200×752 entra justa. La guarda de la fila KEY
  en modo ONDA ahora se acota al alto realmente disponible en vez de al pedido.

¿Podés probar la **1.6.0** en tu pantalla a 250 % y decirme si el jog
wheel y el PLAY/CUE del deck 2 se ven completos? Con un screenshot si te es fácil. Si entra, cierro;
si recorta, el número mágico es 1120 y lo bajo, pero necesito saber cuánto.

--- FIN BORRADOR 5 ---

--- INICIO BORRADOR 6 — issue #1 ---

@japr99, retomo esto para cerrarlo. El fix del binario universal está aplicado desde v1.4.0: el job
de macOS compila con `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`, y `lipo -archs` sobre el `.app`
publicado muestra las dos arquitecturas. El `libonnxruntime` también es universal (slice arm64 de la
wheel 1.27 + slice x86_64 de la 1.22, porque ORT dejó de publicar wheels de Intel para macOS desde
1.27).

Dos cosas:
1. ¿Podés confirmar que la build actual te anda en tu Intel? Con `file DiscNativePro.app/Contents/MacOS/DiscNativePro`
   y el resultado alcanza.
2. Sabé que en Intel la separación de stems va sobre ONNX 1.22 y el modo 2-stem puede degradar a un
   camino más lento; si en tu Mac no te separa en tiempo real, no es que falte el binario, es que la
   GPU no la tenemos (Metal no expone a ONNX lo que CoreML expone en Apple Silicon).

Si confirmás que anda, cierro el issue.

--- FIN BORRADOR 6 ---

## Decisiones del 2026-12-13

Dos decisiones tomadas sobre la cola de comunidad, ambas registradas acá antes de tocar nada:

1. **Implementación de S1/S3/S5: la nuestra primero.** No se adopta el PR #7 como base. Motivo
   técnico, no de autoría: su perezoso no contempla los dos peligros estructurales que tenemos
   identificados —la visibilidad de la fila cuelga de `stems2Engaged` (`src/ui/DeckComponent.cpp:2148`
   y `:2324`, así que con el worker apagado el botón nunca aparece) y el sizing de los anillos hoy
   ocurre **fuera** del lock del deck (`src/audio/DeckPlayer.cpp:415-419`), seguro solo mientras
   `stems2Engaged` es falso; un arranque perezoso lo vuelve una asignación concurrente con el callback
   de audio. Además arrastra R1 (runtime 1.22 mezclado con headers 1.31) y R3 (clave inexistente).
   A él se le pide el PR reducido a DirectML, rebaseado sobre lo que ya mergeemos. Su crédito por
   `allow_spinning` y por el diagnóstico del huevo-gallina va igual, explícito en el mensaje.
2. **Publicación en GitHub: nada ahora.** Los seis borradores quedan escritos y sin postear. Cerrar
   #4, pedir confirmación en #3/#1 y mandar el review del #7 son acciones visibles para terceros y
   cada una necesita un ok explícito aparte.
3. **Secuencia de publicación (decidida al cerrar el lote, 2026-12-13): después del push y del CI.**
   El lote está ejecutado y comiteado, pero la rama no está pusheada: los seis borradores hablan de
   código que nadie puede ver todavía, y dos de ellos le piden a proscam-svg rebasear sobre `main`.
   Así que el orden es push de la rama → PR a `main` → builds de CI → ahí se postean los seis, con el
   hash del commit y la versión del release en el texto, y el aviso de "build de prueba lista" para
   que mida en su i5 (el único punto de la lista de verificación que no puedo cerrar acá es el
   escenario de Windows de S2/S2b, que requiere su máquina).
4. **Crédito del hallazgo, en el commit.** El `allow_spinning` y el huevo-gallina de la fila de stems
   son de proscam-svg (PR #7); la implementación va sobre `main` y es nuestra, pero el mensaje del
   commit lo nombra. Sin `Co-authored-by`: no tengo su email de GitHub y la autoría compartida es un
   paso que él no pidió.

Base del lote: `axel-molina/djay-pro6-sm-plan` con HEAD `ffe9411`; `origin/main` en `73a4d5e` y el
batch de la auditoría (B1/A2/A1/A3) **ya publicado** en `v1.6.0`. Los anclajes de línea de este plan
se re-verificaron sobre este árbol y siguen cayendo donde dice.

## Orden propuesto

1. Ejecutar el lote del issue #6 (S1 → S4 → S5 → S2/S2b → S3) **solo con aprobación explícita**,
   con build + relaunch por grupo.
2. Con la build de prueba salida de ese lote, publicar en GitHub en este orden: review del PR #7
   (borrador 3, pidiendo el PR reducido a DML rebaseado), cierre de #4 con crédito (borrador 4),
   pedido de confirmación en #3 (borrador 5) y en #1 (borrador 6), y respuesta al #6 (borradores 1 y 2).
3. Revisar su PR de DML cuando lo rebasee; si viene con runtime 1.31 + procedencia y el `OrtStatus`
   chequeado, esa es la parte que entra de él.

Paso 2 se pisa antes del 1 solo si aparece actividad nueva en el PR #7: hoy está sin tocar desde
12:17Z, así que no hay trabajo de él que esté en riesgo mientras tanto.

## Estado

**PUBLICADO el 2026-12-14** con autorización explícita del usuario («pusheá y realizá todo»). Nuestro
lote está comiteado (`82cc4ce`), pusheado, con PR #8 contra `main` y los builds de Windows y Linux
despachados a mano en verde. El PR #7 sigue **abierto y sin cerrar**: la revisión fue por comentario y
DirectML queda esperando su rebase; nada de su código se ejecutó ni compiló acá, la revisión fue solo
lectura de la API pública y del diff.

Los seis, en el orden propuesto:

1. Review del PR #7 (borrador 3) → https://github.com/axel-molina/DiscNativePro/pull/7#issuecomment-7686947223
2. Issue #4 **cerrado** con el fix y el crédito (borrador 4): el reporte con los bytes mágicos es de
   @GR0U8 y el PR #5 es de @proscam-svg — el borrador decía al revés y se corrigió antes de postear.
3. Confirmación pedida en #3 (borrador 5) → https://github.com/axel-molina/DiscNativePro/issues/3#issuecomment-7686948174
4. Confirmación pedida en #1 (borrador 6) → https://github.com/axel-molina/DiscNativePro/issues/1#issuecomment-7686948502
5. Respuesta al cuerpo de #6 (borrador 1) → https://github.com/axel-molina/DiscNativePro/issues/6#issuecomment-7686948814
6. Respuesta a su comentario de tests en Windows (borrador 2) → https://github.com/axel-molina/DiscNativePro/issues/6#issuecomment-7686949165

Ahora depende de ellos: #1 y #3 esperan confirmación con pantalla para cerrarse, y #6/PR #7 esperan la
build de prueba y el rebase de DirectML. El release 1.6.1 sigue sin cortar, a propósito, hasta tener la
migración de ruta verificada en Windows.
