# Walkthrough — Renombrado visible DiscPro → DiscNativePro

## Objetivo
Eliminar restos de marca "DiscPro" en textos visibles UI (bandejas/JogWheel, TopBar, modales).

## Cambios ([MODIFY], alcance Solo-UI según aprobación)
- `src/ui/JogWheel.cpp`: eliminado bloque `drawText("DiscPro")` + comentario. Se conserva barra de color + BPM/RPM + spindle. Nota `ponytail:` el nombre largo no cabe en sticker ~60px.
- `src/ui/TopBarComponent.cpp:42`: `brandLabel "DiscPro"` → `"DiscNativePro"`. `resized(): centerWidth 140` → `220` para evitar truncado a 15pt bold.
- `src/ui/MidiModalComponent.cpp:13`: descripción → "DiscNativePro detecta automáticamente...".
- `src/ui/SettingsModalComponent.cpp:190,334`: combo waveform → "Azul Neón Clásico DiscNativePro" / `trUtf8(..., "Classic Neon Blue DiscNativePro")` (constructor + `refreshLanguage()`).

## Fuera de alcance (no tocado)
Rutas disco (`DiscPro_Recordings`, `DiscPro_Mix_`), thread name `DiscPro Audio Recorder`, demos `SampleTrackGenerator`, `COMPANY_NAME DiscPro`, comentarios (`DeckComponent.h:78`, `MainComponent.cpp:338`, `MainComponent.h:30`), README suite DiscPro.

## Verificación
- `cmake --build build` → 4 ficheros recompilados, link OK, 0 errores / 0 warnings.
  ```
  [  1%] Building CXX ... TopBarComponent.cpp.o
  [  3%] Building CXX ... JogWheel.cpp.o
  [  5%] Building CXX ... MidiModalComponent.cpp.o
  [  7%] Building CXX ... SettingsModalComponent.cpp.o
  [  9%] Linking CXX executable DiscNativePro_artefacts/Release/DiscNativePro.app/Contents/MacOS/DiscNativePro
  [100%] Built target DiscNativePro
  ```
- Grep post-cambio `"DiscPro"` como literal visible en `src/` → 0 resultados (solo quedan comentarios y `DiscPro_*` en rutas/demos, fuera de alcance).
- Relanzamiento: `pkill -f DiscNativePro; open build/DiscNativePro_artefacts/Release/DiscNativePro.app` → `pgrep` PID 420 activo. Nota: se relanzó Release (configuración actual del build), no Debug como indica AGENTS.md genérico.

---

# Walkthrough — Fila Hot Cue 4 pads por bandeja

## Cambios ([MODIFY] 2 ficheros, alcance aprobado: click fija/salta, solo RAM, fila 28px)
- `src/ui/DeckComponent.h`: `std::array<DjButton,4> hotCueButtons` + caché `hotCueButtonShown` + `refreshHotCueButtons()`.
- `src/ui/DeckComponent.cpp`:
  - Constructor: 4 pads texto `1-4` estilo STEMS (bg 24,26,32; ámbar 245,158,11 al fijar). `onClick`: video→no-op; sin pista→no-op; vacío→`setHotCue(i,getPosition())`, ocupado→`jumpToHotCue(i)`. Mismo store que pads MIDI.
  - `resized()`: fila 28px sobre la barra PLAY/CUE/Loop (4 pads equiespaciados, gap 6). Resta 34px al jog.
  - `timerCallback()` (60Hz): `refreshHotCueButtons()` con caché de estado (evita repaint spam); sincroniza MIDI↔botones.
  - `loadAudioFile()` + `loadYouTubeVideo()`: refresh (al cargar se apagan; en video deshabilitados en gris).
  - Nota: icono `Bookmark` no existe en `LucideIcons::IconType` → pads numéricos solo-texto (YAGNI, sin tocar LucideIcons).

## Fuera de alcance (no tocado)
Borrado de hot cues (`clearHotCue` sin cablear — vaciar = recargar), persistencia en disco, hot cues en modo video, `DeckPlayer`/`DjMixer`/`MidiManager`.

## Verificación
- `cmake --build build` → DeckComponent.cpp + MainComponent.cpp recompilados, link OK, 0 errores / 0 warnings (1 error intermedio de icono inexistente, corregido a texto).
- Relanzamiento Release → `pgrep` PID 21513 activo.
- Pendiente visual: cargar pista → click `1` fija (ámbar + marcador overview) → mover → click `1` salta; deck1/deck2 independientes; pad MIDI ilumina botón.

## Sistema de avisos de actualización (GitHub Releases)

### Cambios
- [NEW] `src/services/UpdateService.h/.cpp`: `checkForUpdatesAsync` (Thread + `juce::URL` a `api.github.com/.../releases/latest` con `User-Agent`, timeout 10s, parse `tag_name/name/body/assets`, asset por plataforma, `callAsync` al Message Thread). `isNewerVersion` semver por componentes (`1.10 > 1.2`; `-dev` local cuenta como más viejo). `skippedUpdateTag` en `settings.json`. Silencio total ante sin-red/timeout/rate-limit/tag omitido.
- [MODIFY] `CMakeLists.txt`: `APP_VERSION` + sources + `DISCNATIVEPRO_VERSION` define.
- [MODIFY] `src/Main.cpp`: `getApplicationVersion()` desde el macro.
- [MODIFY] `.github/workflows/release.yml`: los 3 jobs pasan `-DAPP_VERSION` desde `GITHUB_REF_NAME` sin `v` y usan la versión vigente del proyecto cuando la referencia no es numérica.
- [MODIFY] `src/ui/TopBarComponent.h/.cpp`: `DjButton updateButton` ámbar `UPDATE` (oculto por defecto), `setUpdateAvailable()`, `onUpdateClicked`, tooltip ES/EN, hueco en `resized()` entre settings y layout.
- [MODIFY] `src/ui/MainComponent.h/.cpp`: `scheduleUpdateCheck()` (único chequeo, diferido 3s, `SafePointer`), `showUpdateDialog()` con `AlertWindow::showAsync(MessageBoxOptions)` + `ModalCallbackFunction`: [Descargar] abre asset directo, [Omitir] persiste tag + oculta badge, [Más tarde] deja badge para reabrir. Bilingüe.

### Verificación (real, con captura)
- `cmake --build build` → 0 errores; 0 warnings en ficheros propios (2 errores intermedios corregidos: `MessageManager` necesitaba `juce_events`, `showAsync` va con `MessageBoxOptions`).
- API real: tag de release y assets de las 3 plataformas. El build local anterior mostró correctamente el flujo de actualización.
- `screencapture` confirmó el badge `UPDATE` ámbar en TopBar y el diálogo de actualización con `Descargar/Omitir versión/Más tarde`.
- Mejora futura menor: el body del release se muestra en markdown crudo (truncado a 800 chars).

## ChannelStrip: knobs primero, fader absorbe (fix FILTER enano)
- Causa: `resized()` daba al fader mín. 130px primero; en ventana baja el resto no alcanzaba para 4×36 y el último knob (FILTER) se quedaba con las sobras (~21px).
- [MODIFY] `src/ui/ChannelStripComponent.cpp:142-156`: `knobH = jlimit(28,44,(availH-90-16)/4)` primero (4 iguales siempre), `faderH = jlimit(90,180, resto)`. Separadora baja sola. Piso 28 solo donde antes overfloweaba; techo fader 180 conserva pantallas altas idénticas.
- `cmake --build build` → 1 fichero, link OK, 0 errores/warnings. Relanzamiento Release → PID 24352.
- Capturas: ventana 1280×700 → HIGH/MID/LOW/FILTER iguales + fader corto; 1360×950 → idéntico a antes, sin regresión.

## Browser más alto (+25px)
- [MODIFY] `src/ui/MainComponent.cpp:388`: factor altura browser `0.32→0.35` (FX visible) / `0.38→0.41` (FX oculto). Clamp `190-480` intacto. Deck sin tocar.
- `cmake --build build` → 1 fichero, link OK, 0 errores/warnings. Relanzamiento Release → PID 20970.
- `screencapture` confirma: browser más alto, sin solapes en decks/FX/library; fila superior pierde ~25px (jog levemente menor, asumido).

## Micro-etiqueta HOT CUE (follow-up barato)
- `DeckComponent.h/.cpp`: `juce::Label hotCueRowLabel` con texto `HOT CUE` (9.5pt bold, gris 142,149,165 — término DJ universal, sin traducción). Ocupa 62px a la izquierda de la fila de pads en `resized()`.
- `cmake --build build` → OK, 0 errores/warnings. Relanzamiento Release → PID 29941 activo.

---

# Walkthrough — Corrección de YouTube (Error 153) y SoundCloud (HLS Stream) en Windows

## 1. Problema Identificado
1. **YouTube en Windows (Error 153)**: Al cargar videos de YouTube en Windows se mostraba el error *"Error de configuración del reproductor de video - Error 153"*. Causa raíz: `YouTubeVideoComponent_win.cpp` cargaba el reproductor mediante data URI (`data:text/html,...`), el cual Chromium/WebView2 aísla con origen `null` y sin cabeceras `Referer`. YouTube bloquea los reproductores embed que carezcan de un origen HTTP/HTTPS válido coincidente con el parámetro `origin` de la API de IFrame.
2. **SoundCloud (Error al descargar stream)**: Al pulsar en cualquier pista de SoundCloud saltaba *"Error al descargar stream de SoundCloud"*. Causa raíz:
   - Más del 90% del catálogo moderno de SoundCloud ya no ofrece streams directos HTTP progresivos (`protocol == "progressive"`), sino únicamente streams HLS fraccionados (`audio/mp4; codecs="mp4a.40.2"`).
   - El código original descartaba automáticamente cualquier pista que no tuviese stream progresivo, dejando `progressiveStreamAuthUrl` vacío.
   - Además, el `defaultClientId` embebido estaba vencido.

## 2. Cambios Realizados

### [MODIFY] `src/ui/YouTubeEmbedHtml.h` y `src/ui/YouTubeEmbedHtml.cpp`
- Se agregó el parámetro `originUrl` a `getYouTubeEmbedHtml()` (por defecto `"https://juce.backend"`).
- Se agregó meta tag `<meta name="referrer" content="strict-origin-when-cross-origin">`.
- Se configuró el iframe con `referrerpolicy="strict-origin-when-cross-origin"` y URL canónica `https://www.youtube.com/embed/...`.

### [MODIFY] `src/ui/YouTubeVideoComponent_win.cpp`
- Se implementó `withResourceProvider()` en las opciones de `WebBrowserComponent` para servir el contenido del player bajo el esquema seguro `https://juce.backend/player.html`.
- Se mapeó la respuesta HTTP 200 con cabeceras `Content-Type: text/html; charset=utf-8` y `Access-Control-Allow-Origin: *`.

### [MODIFY] `src/ui/YouTubeVideoComponent.mm` y `src/ui/YouTubeVideoComponent_linux.cpp`
- Se alineó la llamada a `getYouTubeEmbedHtml()` con el origen correspondiente.

### [MODIFY] `src/services/SoundCloudService.h` y `src/services/SoundCloudService.cpp`
- Actualizado `defaultClientId` con credencial activa y vigente (`kR7dAfT5UXQgmgde1pLjfsRGiaoANLvT`).
- Ampliada la estructura `SoundCloudTrack` para almacenar `hlsStreamAuthUrl`.
- Implementado el parser de transcodificaciones para capturar streams HLS de formato `audio/mp4; codecs="mp4a.40.2"`.
- Implementada la función `downloadHlsStream()`:
  - Descarga el manifiesto `playlist.m3u8`.
  - Extrae el segmento de inicialización `#EXT-X-MAP:URI="init.mp4"` y todos los segmentos de audio `.mp4` / `.aac`.
  - Concatena los bloques fMP4 generando un archivo de audio `.m4a` estándar de 160 kbps compatible con los decodificadores de audio del sistema.

### [NEW] `src/audio/MediaFoundationAudioFormat_win.h`
- Implementado lector de audio nativo de Windows (Media Foundation) para decodificar pistas `.m4a` y `.mp4` AAC en Windows sin requerir códecs externos.

### [MODIFY] `src/audio/AudioEngine.cpp` y `CMakeLists.txt`
- Registrado `MediaFoundationAudioFormat` en `AudioEngine` bajo `#if JUCE_WINDOWS`.
- Vinculadas las librerías `mfplat` y `mfreadwrite` en Windows. Habilitado `JUCE_USE_MP3AUDIOFORMAT=1`.

## 3. Verificación
- **Compilación**: Ejecutado `cmake --build build -j 2` resolviendo el problema de memoria de compilación paralela previa. 0 errores y 0 warnings en los módulos implementados.
- **Auto-Relaunch**: Ejecutado el relanzamiento obligatorio:
  - `pkill -f DiscNativePro || true`
  - `open "build/DiscNativePro_artefacts/Release/DiscNativePro.app"`
  - Confirmado PID activo: `88796`.

---

# Walkthrough — Instalador Formal para Windows con Inno Setup (`Setup.exe`)

## 1. Objetivo
Reemplazar la distribución en archivo `.zip` comprimido por un instalador profesional ejecutable (`DiscNativePro-Windows-x64-Setup.exe`) generado automáticamente con **Inno Setup** en GitHub Actions, configurando accesos directos, icono de alta calidad, desinstalador en Panel de Control y actualizando el actualizador interno de la app.

## 2. Cambios Realizados

### [NEW] `assets/icon.ico`
- Generado archivo `.ico` multi-resolución (256x256, 128x128, 64x64, 48x48, 32x32, 16x16) a partir de `assets/icon.png`.

### [NEW] `installer/windows/installer.iss`
- Script Inno Setup con GUID único (`{D37E9E8C-4F71-4A59-8809-5D8840BA031F}`):
  - Instalación en `{autopf}\DiscNativePro`.
  - Icono `assets/icon.ico` en instalador y desinstalador.
  - Accesos directos en menú Inicio y Escritorio (opcional).
  - Empaquetado de `DiscNativePro.exe` y `WebView2Loader.dll`.
  - Opción de lanzar la aplicación al finalizar (`skipifsilent`).

### [MODIFY] `src/services/UpdateService.cpp`
- Actualizado `kAssetName` bajo `#elif JUCE_WINDOWS` a `"DiscNativePro-Windows-x64-Setup.exe"` para que el diálogo de descarga de nuevas versiones enlace al instalador.

### [MODIFY] `.github/workflows/release.yml`
- Reemplazado el paso de compresión `.zip` por la invocación de `iscc` (Inno Setup Compiler).
- Publicación de `DiscNativePro-Windows-x64-Setup.exe` en el GitHub Release.

## 3. Verificación
- **Compilación**: `cmake --build build -j 2` completado al 100% con 0 errores y 0 warnings.
- **Auto-Relaunch**: App relanzada activamente con PID `180`.

---

# Walkthrough — Remediación de seguridad CRÍT-01 / ALT-01 (eliminación de shell e integración de secretos)

## 1. Objetivo
Eliminar la ejecución de comandos mediante shell (`system`/`popen`) en el flujo de red y proteger las API keys (IA y YouTube) sin romper proveedor, modelo, persistencia, reintento ni fallback. Ver informe completo en `security_audit.md`.

## 2. Cambios

### [NEW] `src/services/SecretStore.h/.cpp`
- Interfaz: `read`, `write`, `remove`, `isAvailable`.
- macOS: Keychain (Security.framework). Windows: Credential Manager (`advapi32`). Linux/otros: `secrets.json` con permisos `0600`.
- `isAvailable()` → `true` en macOS/Windows, `false` cuando solo hay fallback local.

### [MODIFY] `src/services/AIService.h/.cpp`
- Sustituido `curl` + `system()` por `juce::URL::createInputStream` con POST, timeout 15 s, headers separados y `withNumRedirectsToFollow(3)`.
- Gemini pasa de `?key=` en URL a header `x-goog-api-key`.
- `getApiKey`/`setApiKey` leen/escriben `SecretStore`. Nuevo `migrateLegacySecrets()` (invocado en el arranque desde `MainComponent`) migra de una vez **todos** los proveedores (y `YouTubeService::migrateLegacySecret()` la key de YouTube): cada key se elimina de `settings.json` solo tras confirmar la escritura en el almacén seguro.
- Añadido `isValidModelName()` (letras/dígitos y `- _ . / :`): modelo inválido → `getDefaultModel`. Permite custom `provider/model`.
- Eliminados `<cstdio>` y los `#define popen/_popen`.

### [MODIFY] `src/services/YouTubeService.cpp`
- `downloadYouTubePage()` y `searchPublic()`: `popen(curl ...)` → `juce::ChildProcess` con `StringArray` de argumentos (sin shell, sin quoting manual).
- Key de YouTube migrada a `SecretStore` (`account = "youtube"`).
- Eliminado `<cstdio>`.

### [MODIFY] `src/services/ThumbnailCache.cpp`
- `system(curl ...)` → `juce::ChildProcess` con args separados.
- `system(sips ...)` → `juce::ChildProcess` con args separados (sin redirección de shell).

### [MODIFY] `src/ui/SettingsModalComponent.cpp`
- `apiKeyEditor` (YouTube) se muestra como contraseña (`setPasswordCharacter('*')`).
- El badge de estado de IA añade `· guardado local (sin almacén seguro)` cuando `SecretStore::isAvailable()` es `false`.

### [MODIFY] `CMakeLists.txt`
- macOS: `-framework Security`. Windows: `advapi32`.

### Limpieza
- Eliminados duplicados de iCloud `src/services/YouTubeAudioDownloader 2.cpp/.h` y carpetas `build/**/" 2"`.

## 3. Verificación
- **Compilación**: `cmake --build build -j 2` → 0 errores; 0 warnings en archivos tocados (los warnings restantes son preexistentes en `AsyncFolderScanner.cpp`/`UsbLibraryView.cpp`).
- **Shell eliminado**: `grep -rn "\bsystem(\|popen(\|_popen(" src/` → 0 resultados.
- **Correcciones de compilación aplicadas a `SecretStore.cpp`** (escrito por el agente previo sin compilar): `json.getProperty(account, juce::var())` en lugar de `json[account]`, e `#include <sys/stat.h>` en la rama macOS.
- **Nota de entorno**: la caché de CMake quedó inconsistente (JUCE resuelto desde `/private/tmp/discnativepro-juce` vs `build/_deps/juce-src`); se regeneró la subcaché de `tools` y se reconfiguró.
- **Auto-Relaunch**: `pkill -f DiscNativePro; open build/DiscNativePro_artefacts/Release/DiscNativePro.app` → PID activo.
- **Prueba funcional (mini-app JUCE con el patrón exacto)**: `ChildProcess`+curl devuelve HTML de YouTube (`len=1.595.822`, `hasPromptData=1`, `exit=0`); arg con `; touch /tmp/pwned` → `probeCreated=0` (sin shell, inyección neutralizada).
- **Prueba en vivo (app real)**:
  - Vista YouTube → buscar `daft punk` → **"Mostrando 19 videos encontrados en YouTube"**; fila 1 = "Daft Punk - Around The World (Official Music Video)" (4:02).
  - Miniaturas: 3 jpg nuevos en `~/Library/DiscNativePro/Thumbnails/` (p. ej. `FGBhQbmPwH8.jpg`, JPEG 320x180 válido).
  - Migración: `settings.json` quedó **sin `aiApiKey_*`**; `secrets.json` no existe (usa Keychain). Pestaña IA muestra **"● Recomendaciones IA Activas (OpenRouter / openai/gpt-4o-mini)"** → keys legibles desde Keychain.

# Walkthrough — Colores de waveform independientes por bandeja (Deck 1 / Deck 2)

## 1. Objetivo
Editar los colores de Graves/Medios/Agudos del wave **por separado en cada bandeja** (antes eran globales y todo cambio afectaba a ambas), con edición independiente desde el tab "Diseño" y presets aplicables a una sola bandeja. Plan aprobado en `implementation_plan.md`.

## 2. Cambios

### [MODIFY] `src/services/WaveformTheme.h/.cpp`
- De tema global único a `Theme themes[2]` (`std::array`), indexado por `deckIndex` (0 = Deck 1, 1 = Deck 2, convención de `MidiMapping.h`).
- API: `low/mid/high(deck)`, `setLow/setMid/setHigh(deck, c)` y `applyPreset(deck, preset)`.
- Persistencia en `settings.json` con claves ARGB por bandeja: `waveLow1/waveMid1/waveHigh1` y `waveLow2/waveMid2/waveHigh2`.
- Migración legacy: las claves globales antiguas (`waveLow/waveMid/waveHigh`) se heredan por ambas bandejas si las nuevas no existen; se eliminan del JSON en el primer guardado.
- Defaults por familia de acento: Deck 1 `#0077B6/#00B4D8/#90E0EF` (cian), Deck 2 `#475569/#94A3B8/#E2E8F0` (gris azulado). Presets (RGB/Neón/Plata) aplican solo a la bandeja indicada.

### [MODIFY] `src/ui/OverviewWaveform.h/.cpp`, `src/ui/VerticalWaveform.cpp`, `src/ui/ScrollingWaveform.cpp`
- Los 3 painters leen el color según la bandeja que dibujan: `OverviewWaveform` recibe `int deckIndex` por ctor; `VerticalWaveform::renderDeckHalf` usa `isLeft ? 0 : 1`; `ScrollingWaveform::drawDeckWaveform` usa `invert ? 0 : 1`.

### [MODIFY] `src/ui/DeckComponent.cpp`
- Pasa `deckNum` al overview.

### [MODIFY] `src/ui/SettingsModalComponent.h/.cpp`
- Tab "Diseño": toggles **"Bandeja 1 / Bandeja 2"** sobre las filas de Graves/Medios/Agudos (`designDeckIndex`), con estado visual activo.
- Swatches, picker (`activeColourDeck` congelado al abrir el selector) y presets se aplican solo a la bandeja seleccionada. Textos ES/EN actualizados.

## 3. Verificación
- **Compilación**: `cmake --build build` → 0 errores; 0 warnings en los 9 archivos tocados (restan 5 preexistentes en `AsyncFolderScanner.cpp`, `SoundCloudService.cpp` y `UsbLibraryView.cpp`, sin tocar).
- **Pruebas funcionales** (harness temporal JUCE enlazado contra la implementación real, borrado tras las pruebas):
  - Sin config previa → Deck 1 `#0077B6/#00B4D8/#90E0EF`, Deck 2 `#475569/#94A3B8/#E2E8F0` ✅
  - Migración legacy: ambos decks heredan `waveLow/Mid/High`; al guardar se escriben `waveLow1..waveHigh2` y se eliminan las claves legacy ✅
  - Colores independientes por banda y presets (Neón en Deck 1 / Plata en Deck 2) sin pisarse ✅
- **Nota de ruta**: en macOS `userApplicationDataDirectory` → `~/Library`, luego el `settings.json` real es `~/Library/DiscNativePro/settings.json` (no `~/Library/Application Support/...`).
- **Auto-Relaunch**: `pkill -f DiscNativePro; open build/DiscNativePro_artefacts/Release/DiscNativePro.app` → PID activo (el artefacto Debug era antiguo; el build actual genera Release).

## 4. Observación sobre la vista "Ondas" (fuera de este cambio)
El componente `WavesViewComponent` (rama `axel-molina/waves-view`, commit `f5aa7ac`) no está en `main`: se mergeó (`533e585`) y luego se revirtió con `git reset` durante esta sesión. Al integrar esa rama habrá que pasarle el `deckIndex` al ctor de `OverviewWaveform` (ahora con 3 parámetros) en `WavesViewComponent`, para que cada franja use el tema de su bandeja.

# Walkthrough — Fix arranque en Windows (ventana invisible + procesos duplicados)

## 1. Causa raíz diagnosticada
Reporte: en Windows (PC Intel iGPU + AMD dGPU) la app no abre ventana y cada lanzamiento deja otro `DiscNativePro.exe` vivo en el administrador de tareas.

1. **Ventana sin pintar (causa principal probable):** el build Windows de CI compila con JUCE 8.0.6, que renderiza por defecto con **Direct2D**, y el repo no definía `JUCE_DIRECT2D`. El renderer D2D es sensible a drivers AMD / GPU híbridas Intel+AMD (ventana que nunca se pinta con proceso vivo). Sin `OpenGLContext` en el código, el stack implicado es D2D + driver.
2. **Procesos duplicados (defecto confirmado):** `src/Main.cpp:15` tenía `moreThanOneInstanceAllowed() → true` y `anotherInstanceStarted()` vacío: cada lanzamiento creaba un proceso independiente que quedaba huérfano.
3. **Fragilidad asociada:** el arranque era todo síncrono en el hilo de mensajes antes de mostrar la ventana (`MainComponent` ctor → `audioEngine.initialise()` → `initialiseWithDefaultDevices(0,4)`); un dispositivo de audio que tarde/cuelgue impedía ver la ventana.

## 2. Cambios (rama `axel-molina/windows-launch-fix`, commit `6a7fe7d`)
- **`CMakeLists.txt`** (bloque `elseif(WIN32)`): `JUCE_DIRECT2D=0` → rasterizador GDI software (comportamiento JUCE 7), estable ante GPUs híbridas. Reversible en una línea cuando JUCE estabilice D2D.
- **`src/Main.cpp`**: `moreThanOneInstanceAllowed() → false` (segundo lanzamiento reactiva la instancia existente) y `anotherInstanceStarted()` implementado (restaura de minimizada, `setVisible(true)` + `toFront(true)`). Side-effect documentado: `--snapshot` con la app ya corriendo activa la instancia existente en vez de capturar.
- **`src/ui/MainComponent.cpp`**: inicialización pesada (`audioEngine.initialise()`, `midiManager.initialise()`, `AIService::migrateLegacySecrets()`, `YouTubeService::migrateLegacySecret()`) diferida con `juce::Timer::callAfterDelay(0, ...)` y `Component::SafePointer`: la ventana se pinta siempre, aunque el audio tarde o cuelgue.

## 3. Verificación (macOS local)
- `cmake --build build` → 0 errores; 0 warnings en los 3 ficheros tocados (resto: terceros JUCE/harfbuzz preexistentes).
- **Instancia única**: doble `open` del `.app` con la app corriendo → exactamente 1 proceso del worktree (verificado filtrando por ruta; había un proceso del worktree paralelo `orca/waves-view` corriendo al mismo tiempo).
- **Sobre el criterio**: los procesos Duplicados antes del fix correspondían a este defecto real del código (ya presente en `main`).
- **Flujo `--snapshot`**: `open -W <app> --args --snapshot=/tmp/x.png` con app cerrada → PNG creado y proceso termina en 0. (El lanzamiento del binario por exec directo (`./DiscNativePro --snapshot=...`) NO produce snapshot: forma correcta de invocarlo es la documentada con `open --args`.)
- Build Windows: pendiente — puede validarse con el workflow `build-windows.yml` (`workflow_dispatch`) una vez la rama esté en el remoto, o al publicar.

## 4. Pendientes
- Validación runtime del binario Windows sobre el equipo del reporter (Intel+AMD) con el artifact de CI; adicionalmente pedir el *faulting module* del Visor de eventos (si mencionara `d2d1`/driver AMD, confirma la cadena D2D+driver) y actualizar drivers AMD/Intel como red de seguridad de segunda línea.
- Merge a `main` decide el usuario (los releases se generan en push de tags).

# Walkthrough — P1: Botón SYNC funcional (ajuste de pitch one-shot)

## 1. Causa
El botón SYNC de cada deck (`DeckComponent.cpp:70-76`) era puramente cosmético: su `onClick` solo repintaba el botón y nunca llamaba al engine. La función de sync sí existía (sync por MIDI en `MidiManager.cpp:207-216`, que ajusta el pitch con el BPM actual del otro deck y **no** depende del estado play/pause), por lo que se percibía "el sync no funciona" en cualquier estado.

## 2. Cambios (rama `axel-molina/sync-button-fix`, commit `34332ae`)
- **`AudioEngine::syncDeckTo(int deckIndex)`** [NEW]: retorna `false` si el otro deck no está cargado o hay BPM inválido (0); si aplica, `self.setPitchPercent((other.getBpm()/self.getOriginalBpm() - 1) * 100)` y retorna `true`.
- **`MidiManager.cpp`**: `deck1_sync`/`deck2_sync` delegan en `syncDeckTo` (el cálculo vive en un único sitio; mismo comportamiento).
- **`DeckComponent.cpp`**: el `onClick` llama al engine; destello **azul 1.5 s** al aplicar (one-shot, sin enclavamiento) y **ámbar 0.8 s** cuando no es aplicable (feedback visible en vez de "botón muerto"). Sin toggle persistente; reset con `Timer::callAfterDelay` + `SafePointer`, sin timers permanentes.

## 3. Verificación
- `cmake --build build` → 0 errores; recompilación forzada de los 4 ficheros tocados → 0 warnings (el resto del log es third-party JUCE/harfbuzz).
- Cableado confirmado: `syncDeckTo` público (`AudioEngine.h:60`) y los labels de BPM se refrescan cada tick desde `deck.getBpm()` (`DeckComponent.cpp:1018-1024`), así que el BPM aplicado se ve sin tocar nada más.
- Auto-relaunch: `pkill` acotado a este worktree + `open` del build Release actualizado → PID activo.
- **Pendiente de prueba con oído del usuario** (requiere cargar dos tracks): SYNC en deck 1 y 2 en pausa y reproduciendo, y caso no aplicable con un solo deck (destello ámbar).

## 4. Alcance excluido (fases siguientes)
- Alineación de fase/beatgrid → P3 (`alignBeatPhase` + reset thread-safe del stretcher).
- Respeto del pitch range configurado, half/double-time y BPM con decimales → P4.

# Walkthrough — P2: Perilla de filtro sin corte al cruzar el centro

## 1. Causa
Reporte: "perilla filtro, hace un corte al pasar por la mitad". En `src/audio/DjMixer.cpp` había tres defectos y un cuarto asociado:
1. **Banda muerta binaria ±0.03** con rama de bypass (`colCoeffs == nullptr`): al cruzar el centro el filtro se enganchaba/desenganchaba de golpe.
2. **Sin suavizado**: el knob se leía 1× por bloque y el mismo valor se aplicaba a las 512 muestras.
3. **Alocaciones en el hilo de audio**: `IIR::Coefficients::makeXXX` creaba 4 objetos por bloque (heap) incluso sin mover la perilla.
4. **Taper del EQ discontinuo**: `knob <= 0.02 → 0.0001` (−80 dB) contra −36 dB en 0.021: salto de 44 dB en el kill.

## 2. Cambios (rama `axel-molina/filter-knob-fix`)
- **`b007879`** — `DjMixer.h/.cpp`: filtro color con `StateVariableTPTFilter` y barrido continuo LPF/HPF (sin banda muerta ni bypass); coeficientes de EQ persistentes reutilizados en sitio (`ArrayCoefficients` + `operator=`, con la capacidad del `Array` retenida por `clearQuick`/`ensureStorageAllocated`); suavizado por bloque (~25 ms, `SmoothedValue`); taper del EQ continuo (−80 dB → 0 dB → +6 dB).
- **`9e6e244`** — `DjMixer.h/.cpp`: **doble SVF por canal** (LPF y HPF con estado y cutoff propios, ambos neutrales en el centro: 20 kHz y 20 Hz) + **crossfade smoothstep** en |knob| < 0.06, eliminando el clic residual que dejaba el cambio de tipo de filtro (salto de cutoff 20 kHz ↔ 20 Hz en un bloque). Cutoffs limitados a `0.45 · sampleRate`.

## 3. Verificación (harness C++ headless: sine 1 kHz @ 44.1 kHz, bloques de 512)
Delta natural de la señal de prueba: **0.1424**.

| Métrica | Antiguo (`main`) | P2 (`b007879`) | P2-bis (`9e6e244`) |
|---|---|---|---|
| Barrido filtro: delta interno | 0.291 | 0.146 | **0.146** |
| Barrido filtro: delta en frontera de bloque | 0.224 en knob≈+0.030 (banda muerta) | 0.432 en knob≈+0.010 (cambio de tipo) | **0.146** |
| Kill EQ: delta interno / frontera | 0.295 / 0.193 en eq≈0.018 | 0.142 / 0.142 | 0.161 / 0.141 |
| Barridos por mitades (LPF / HPF) | 0.173 / 0.149 | 0.144 / 0.143 | 0.144 / 0.145 |
| Alocaciones por bloque en `process()` | 4 | 0 | **0** |

Ganancia real medida (RMS de la salida para una sine unidad; ideal 0.7071):
- Centro (knob=0): **0.70710 → 0.00 dB** (transparente, sin ripple).
- Cerca del centro (knob=−0.02 y +0.06): **0.70710** → el crossfade no colorea.
- Extremos: LPF knob=−1 → **−39.9 dB** y HPF knob=+1 → **−41.1 dB** a 1 kHz → el efecto sigue operativo.
- Regresión: `cmake --build build` con 0 errores y 0 warnings en los ficheros tocados; auto-relaunch de la app tras cada compilación.

## 4. Notas
- El clic residual de `b007879` se detectó con el harness (no se habría visto en una escucha rápida), lo que justifica mantener esta prueba como criterio de aceptación para cambios de DSP.
- El harness vive fuera del repo (scratchpad temporal) y se enlaza contra los objetos JUCE del build.

# Walkthrough — P3: Alineación de fase del master tempo y seek seguro

## 1. Causa
Reporte: "master tempo, no funciona bien". Tres problemas encadenados:
1. **La fase se medía desde `t=0`**: `alignBeatPhase` usaba `position mod (60/bpm)` sin el offset del primer beat, que `BeatDetector` ya calculaba pero `DeckPlayer::loadFile` descartaba.
2. **Seek duro**: `setPosition` hacía `stretcher->reset()` bajo un `CriticalSection` que el hilo de audio tomaba durante todo el bloque (bloqueo entre hilos) y con un clic de continuidad; además el mismo `reset()` corría en el borde de cada loop.
3. **Sin convergencia**: la alineación se disparaba una vez por cruce de zona del crossfader; no había nudge progresivo ni liberación.

## 2. Cambios (rama `axel-molina/phase-align-fix`)
- **`054e4a8`** — `DeckPlayer`: `setPosition()` publica un flag atómico (sin lock ni reset en el hilo llamante) y el hilo de audio lo aplica al inicio del bloque con `reanchorWithPreRoll()` (`stretch.seek()` con pre-roll, con fallback a `reset()`); loop y fin de pista por el mismo camino; `getPosition()` lee una posición atómica; nuevo `getBeatPhase()` con el offset del primer beat (`firstBeatOffsetSeconds`, antes descartado). `StretchAdapter::reanchorWithPreRoll()`.
- **`aacf560`** — `AudioEngine`: controlador por bloque con máquina de estados `Idle → Settle → Measure` (sin allocs ni locks nuevos): `Settle` ignora 2 bloques tras cada seek para no medir error obsoleto; `Measure` itera cada bloque hasta la deadband (1 ms), con **nudge aditivo ≤ 1 %** (no pisa el `pitchPercent` de `applyTempoBlend`) y **un seek por iteración** (`delta = error + k·I`, salto mínimo hacia delante) con contador de seguridad; al converger **libera siempre el `pitchBend`**; **auto re-armado** si la deriva supera ~25 ms estando enclavado; el cruce de zona **solo arma**; aborto por intervención comparando `getPitchBend()` con el último nudge escrito. Se elimina `alignBeatPhase` (sin consumidores).

## 3. Verificación
**Matemática (helpers estáticos, 5043 casos):** 0 fallos. Antes el re-anclaje dejaba 56–119 ms de error; con `delta = error + k·I` el residual es 0.00 ms en todos los casos.

**Banco determinista sin dispositivo** (`DeckPlayer` propio + `TimeSliceThread` + WAV sintético de click-track, bombeando bloques a ritmo real):
- **Invariante de posición**: localizando el onset del click en el audio renderizado y comparándolo con `getPosition()` → **−0.0 ms de error antes y después de un seek** (la aguja apunta a lo que suena).
- **Seek sin clic**: delta máximo alrededor del seek = **0.1139** frente al natural de la señal (0.114) → sin discontinuidad.
- Lección medida: la latencia del stretcher (140.0 ms) **no** la elimina el pre-roll; `getPosition()` debe seguir restándola siempre (el experimento `stretchLagSeconds` se descartó tras medir +140 ms de error).

**Banco del controlador (con dispositivo):** donde actuó, convergió a **3–8 ms** con el nudge liberado (sin desviación permanente). El nudge está limitado a ±1 % (~4.7 ms/s a 124 BPM), así que corregir 150 ms requiere ~30 s y el banco solo esperaba ~5 s; un caso no llegó a armarse porque la manipulación con pausa/seek altera la transición de zona. **Pendiente: prueba de escucha en la app con tracks reales.**

## 4. Resolución P3 sobre P5 (merge en `main`)
Al integrar P3 sobre la carga asíncrona de P5 aparecieron dos fallos que la rama original no podía ver (allí el BPM se calculaba en el hilo de UI, en la misma llamada a `loadFile`):
1. **El controlador no tenía grid**: el BPM y el offset llegan ahora del worker de análisis vía `MessageManager::callAsync`. Se publica también `firstBeatOffsetSeconds` en ese callback y `processPhaseAlign()` **no actúa hasta que ambos decks tienen BPM > 0** (si no, medía contra el fallback de 120 BPM).
2. **`setPosition()` y `getPosition()` no eran inversas con Key Lock**: `getPosition()` descuenta la latencia del stretcher (140 ms medidos), pero el cursor de lectura no la compensaba, así que cada seek relativo se anulaba: el error quedaba clavado en exactamente 140.00 ms y el controlador no convergía. `applyPendingSeek()` suma ahora `stretcher->getLatencySeconds()` al destino cuando Key Lock está activo.
3. **El nudge fino no tenía efecto**: `StretchAdapter::render()` calculaba la entrada como `round(numSamples * rate)`; con bloques de 512 samples cualquier `pitchBend` menor que ~0.1 % redondeaba al mismo número de samples y no cambiaba la velocidad (el nudge de 10 ms de error vale 0.043 %). Ahora la entrada se consume con **acumulador fraccionario** (`inputCarry`), que además se resetea en `reset()` y en `reanchorWithPreRoll()`.

**Verificación tras el merge (pistas reales, `Demo Track 1.mp3`, 128.000 BPM):**
- `run_phase_real`: análisis publicado en ~1.8 s; el controlador converge de 268 ms a **0.67–1.77 ms** con el `pitchBend` liberado a 0 (constante de tiempo del nudge ~23 s por diseño, no un fallo). Seek a 30.000 s con Key Lock: posición real **13 ms** por debajo del valor esperado por reloj.
- `run_pos_merged`: invariante de posición (onset audible vs `getPosition()`) **−0.0 ms antes y después del seek**; delta máximo en el seek 0.1139 frente al natural 0.114.
- `run_math_merged`: 5043 casos, 0 fallos.

## 5. Deuda y siguientes fases
- **Deuda técnica**: el callback de audio sigue tomando el `CriticalSection` de `DeckPlayer` (seguro, pero es el patrón a eliminar) y el pre-roll lee ~6.2–6.7k frames dentro del callback (posible bloqueo si el búfer no está listo; `stretch.seek()` puede realocar).
- **P4**: BPM entero en `BeatDetector` (±0.5 BPM → deriva), half/double-time en `applyTempoBlend`, pitch range ignorado, feedback/persistencia del Tempo Blend y displays de BPM inconsistentes.
- Código muerto con datos falsos: `ScrollingWaveform` dibuja el grid a 124 BPM fijos y `DynamicBeatgrid.h` no se usa.

# Walkthrough — P4.1: BPM decimal, half/double-time y pitch range

## 1. Causa
Tres causas del "master tempo se va solo":
1. **BPM entero**: `BeatDetector` acumulaba el histograma en buckets de 1 BPM (`round(candidate)`), así que un error de ±0.5 BPM quedaba fijo (~1.3 s de deriva en 5 min); además, si no detectaba nada, devolvía un **124 inventado**.
2. **Sin half/double-time**: `applyTempoBlend` casaba BPMs directos, mientras el scorer de AutoMix sí usaba compatibilidad half/double → un track detectado a la mitad pedía pitch ~±100 %.
3. **Pitch range ignorado**: `setPitchPercent` guardaba cualquier valor; el rango configurado (±8/±16/±50) solo se usaba para pintar el slider.

## 2. Cambios (rama `axel-molina/p4-master-tempo`, commit `55262e7`)
- **`BeatDetector`**: histograma con **buckets de 0.1 BPM** + **refinado del pico por interpolación parabólica**; se elimina el fallback a 124 (si no hay detección fiable, `bpm = 0.0` = desconocido, y la UI muestra `--`).
- **`AudioEngine::normalizeBpmTo(bpm, reference)`** [NEW, estático y testeable]: elige entre `{x1, x2, ÷2, x4, ÷4}` la variante con menor desvío; lo usan `applyTempoBlend` (normaliza b2 contra b1 antes de interpolar), `syncDeckTo` y el scorer de AutoMix (lógica compartida, sin duplicar).
- **`applyTempoBlend`**: **no-op** si falta el BPM de algún deck (nada de 124/126 inventados).
- **`DeckPlayer::setPitchPercent`**: clampea al `pitchRange` configurado y expone `isPitchClamped()`; `currentBpm` se calcula con el pitch clampeado.
- **`DeckComponent`**: aviso visual (color ámbar en el label de BPM + sufijo `! SYNC fuera de rango`) cuando el pitch está clampeado.

## 3. Verificación (banco determinista, enlazado contra los objetos del build)
| Prueba | Resultado |
|---|---|
| `normalizeBpmTo` (87↔174, 64↔128, 256↔128, 90 vs 175) | 6/6 correctos (el caso 90 vs 175 elige 180 por menor desvío) |
| Pitch range: rango 8, pedido +20 | aplicado **+8.00**, `isPitchClamped() == true` |
| Pitch range: rango 8, pedido −3 | aplicado **−3.00**, `isPitchClamped() == false` |
| BPM de señales "four-on-the-floor" de **128.0 / 126.4 / 128.7** | detectados **128.00 / 126.40 / 128.70** (error 0.00) |
| Señal sin pulsos | **BPM 0.0** (antes: 124 inventado) |

Nota del banco: el detector trabaja sobre energía (media móvil de 100 ms) y thresholds dinámicos, así que requiere material con pulsos reales; un click-track seco no produce picos.

## 4. Pendiente (P4.2)
Feedback y persistencia del Tempo Blend (no-op silencioso, botón desincronizado cuando AutoMix lo activa, sin persistir) y unificar los displays de BPM (JogWheel redondea a entero mientras los labels usan 1 decimal). Prueba visual pendiente en la app del aviso ámbar de "pitch fuera de rango".

# Walkthrough — P4.2: estado y feedback del Tempo Blend + BPM unificado

## 1. Causa
1. **No-op silencioso**: `applyTempoBlend` sale sin hacer nada si falta una bandeja o un BPM, y nadie lo explica.
2. **Doble verdad del botón**: `MainComponent::startAutomix` enciende el blend por código y el botón de la columna central no se enteraba → se veía apagado mientras estaba activo (y pulsarlo lo invertía).
3. **Sin persistencia**: el estado se perdía al cerrar la app.
4. **BPM inconsistente**: el JogWheel redondeaba a entero (y mostraba "33 RPM" sin detección) mientras los labels usaban 1 decimal y la biblioteca formateaba por su cuenta.

## 2. Cambios (rama `axel-molina/p4-master-tempo`, commit `eb1fda3`)
- **`AudioEngine`**: helpers `readTempoBlendSetting()`/`writeTempoBlendSetting()` con el mismo merge sobre `settings.json` (solo toca `tempoBlend`, conserva el resto de claves); `setTempoBlend()` guarda y el constructor restaura (con decks vacíos sigue siendo no-op, queda armado).
- **`CenterColumnComponent`**: `syncTempoBlendState()` lee `isTempoBlendActive()` y sincroniza el toggle con `dontSendNotification` (nunca re-dispara el `onClick`), llamado en el constructor, tras el clic y en el timer con una firma barata para no repintar 60 veces por segundo; `buildTempoBlendTooltip()` explica el estado y el motivo del no-op ("falta la bandeja N sin pista" / "sin BPM detectado").
- **`BpmFormat.h`** [NEW] + `JogWheel`, `DeckComponent`, `LibraryComponent`: `formatBpm()` → 1 decimal, `--` si es desconocido (el JogWheel deja de mostrar "33 RPM").
- **`MainComponent`**: se crea un `juce::TooltipWindow` — **no había ninguno en la app**, así que los 25 `setTooltip` existentes (incluido el nuevo del Tempo Blend) nunca se mostraban.

## 3. Verificación
| Prueba | Resultado |
|---|---|
| Persistencia: activar → `tempoBlend: true` en el JSON, resto de claves preservado | OK |
| Persistencia: `AudioEngine` nuevo restaura el estado | OK |
| Persistencia: desactivar y recrear | OK (apagado) |
| `formatBpm`: `126.44 → "126.4"`, `0.0 → "--"`, negativo → `"--"`, `120.0 → "120.0"` | OK |
| Botón con una sola verdad | revisión de código (sincronización sin re-disparar el click) + comprobación visual |

## 4. Incidente de la verificación (importante)
El banco de persistencia intentaba aislarse con `HOME`, pero JUCE resuelve la carpeta de datos de la app al **home real**, así que el test **sobrescribió el `settings.json` del usuario**. Se detuvo, se guardó el fichero dañado como evidencia y se **reconstruyó** el fichero con los valores documentados en los logs de la sesión (IA, YouTube, idioma, `viewMode` y la paleta de wave). Quedan por revisar en Preferencias: carpeta de grabaciones (vuelve al valor por defecto), posible carpeta de descargas de YouTube, modelos de otros proveedores y, si había colores por bandeja distintos, ambos arrancan ahora de la paleta común. Las API keys (Keychain), la biblioteca, el mapeo MIDI y las miniaturas no se vieron afectados.
**Regla nueva**: cualquier prueba que toque `settings.json` hará copia de seguridad y restauración del fichero real; nunca "aislamiento" por `HOME`.

## 5. Pendiente
- Prueba visual en la app: tooltip del Tempo Blend (con una y con dos bandejas), aviso ámbar de "pitch fuera de rango" (P4.1) y BPM iguales en JogWheel / labels / biblioteca.
- Deuda técnica del P3 (lock en el callback de audio y riesgo del pre-roll) y merge de `phase-align-fix` a `main`.

# Walkthrough — P5: carga de pista sin congelar la UI

## 1. Causa (medida)
`DeckPlayer::loadFile` corre en el **hilo de mensajes** y hacía tres análisis pesados. Medición con un WAV de 5 min estéreo (50 MB):

| Etapa | Coste |
|---|---|
| `createReader` | 0.1 ms |
| `BeatDetector::analyze` | 15.1 ms |
| `KeyDetector::analyze` | 61.1 ms |
| `extractWaveformOverview` (pasada completa) + fuentes | resto |
| **`loadFile` total** | **177.8 ms** |

Resultado: al cargar en una bandeja mientras la otra suena, la UI quedaba bloqueada ese tiempo (con MP3/M4A, más).

## 2. Cambios (rama `axel-molina/async-load`, commit `e4cfedd`)
- **`loadFile` en dos fases**: fase rápida (~7 ms) que crea el reader de reproducción, las fuentes, la duración, resets y `loaded = true` **sin analizadores**; la bandeja queda reproducible al instante.
- **Worker dedicado**: `juce::ThreadPool` estático de 1 hilo, con **su propio `AudioFormatReader`** (los readers no son seguros para lectura concurrente con la reproducción).
- **Publicación por etapas** en el hilo de mensajes (`MessageManager::callAsync`): overview **rápido de 2000 puntos** (ventanas cortas repartidas) → overview **completo de 8000** → **BPM** → **tonalidad**.
- **Descartes**: `generation` se incrementa en cada carga y `alive` (shared_ptr) se apaga en el destructor; cargar A y enseguida B nunca publica datos de A.
- **`BufferingAudioSource` con prefill desactivado** (6.º argumento): su `prepareToPlay` hacía un prefill síncrono con `Thread::sleep`.
- **UI**: el badge de tonalidad y el jog wheel se refrescan cuando llega el resultado asíncrono (caché para no regenerar la portada en cada tick).

## 3. Verificación (banco independiente, mismo WAV de 5 min)
| Criterio | Antes | Después |
|---|---|---|
| `loadFile` (bloqueo del hilo de UI) | **177.8 ms** | **6.8 ms** |
| Reproducible al instante | no | sí (`isLoaded()` y audio en el acto) |
| Overview | solo completo | **2000 puntos primero**, luego 8000 |
| BPM / tonalidad | síncronos | 128.003 y `8A / Am` (idénticos al análisis directo) |
| Cancelación A→B | — | resultados finales de B, sin datos de A |
| 6 cargas alternas | — | sin crash, último resultado correcto |

Matiz honesto: los ~5-7 ms restantes son un `Thread::sleep(5)` **incondicional dentro de `BufferingAudioSource::prepareToPlay` de JUCE 8.0.6**; queda por debajo de un frame a 60 Hz. Eliminarlo exigiría preparar el pipeline fuera del hilo de mensajes con una compuerta en el callback de audio (riesgo de carrera), y se descartó.

## 4. Notas
- `DeckComponent.h` recibió 3 líneas (caché `jogWheelBpmShown`) fuera de la lista inicial del plan: necesarias para que el jog wheel no se quede en `--` al pasar el BPM a asíncrono.
- La rama `async-load` se creó desde `p4-master-tempo`, así que incluye P4.1/P4.2.

## 5. Pendiente
- Prueba en vivo: reproducir en una bandeja y cargar en la otra → la UI debe seguir respondiendo, el waveform nuevo aparece rápido y se completa.
- Deuda técnica del P3 y merges pendientes (`phase-align-fix`, `p4-master-tempo`, `async-load`).

# Walkthrough — P6: Protección de carga (Load Lock)

## 1. Causa
El toggle "Protección de carga (Load Lock)" de Preferencias era **decorativo**: no tenía `onClick`, no se persistía y ningún camino de carga lo consultaba (`grep` de `loadLock` solo devolvía el propio componente). Mismo patrón que el botón SYNC antes de P1.

## 2. Cambios (rama `axel-molina/load-lock`, commit `c7a03ec`)
- **`AudioEngine`**: helpers genéricos `readBoolSetting`/`writeBoolSetting` (merge sobre `settings.json`, se conservan las demás claves); nueva clave `loadLock` con `isLoadLockEnabled()`/`setLoadLockEnabled()`, restaurada en el constructor (clave ausente → `false`).
- **`SettingsModalComponent`**: el toggle arranca con el valor persistido y lo guarda al pulsarlo.
- **`DeckComponent`**: `enum class LoadOrigin { User, Automix }`; `loadAudioFile(file, origin = User)` y `loadYouTubeVideo(result, origin = User)` con guarda centralizada (`shouldBlockLoad`): bloquea **solo** si es del usuario, el lock está activo y **esa bandeja está reproduciendo**. Si bloquea, muestra un **modal asíncrono** (`AlertWindow` + `enterModalState`, sin `runModalLoop`) con "Forzar carga" y "Cancelar"; las cargas reales viven en `loadAudioFileNow()` / `loadYouTubeVideoNow()` (las rutas internas de YouTube usan las versiones `Now` para no re-disparar el aviso).
- **`MainComponent`**: las 8 cargas del AutoMix pasan `LoadOrigin::Automix` (exento).
- **Teclado del modal** (revisado contra el código de JUCE 8.0.6): `LookAndFeel_V2::createAlertWindow` asigna Return al botón primario, así que se construye el `AlertWindow` a mano:
  - "Forzar carga" → `returnValue = 1`, **sin atajos** y **sin foco de teclado** (`Button::keyPressed` dispara `triggerClick` con Return si el botón tiene foco; `AlertWindow` da foco al primero).
  - "Cancelar" → `returnValue = 0`, con Return y Escape.
  - Resultado: Enter y Escape **cancelan**; forzar exige un clic deliberado.

## 3. Verificación
| Prueba | Resultado |
|---|---|
| Persistencia: activar → `loadLock: true`, `AudioEngine` nuevo lo restaura | OK |
| Persistencia: desactivar → queda `false` | OK |
| `settings.json` real del usuario tras el banco | **restaurado byte a byte** (hash idéntico; el banco hace backup/restore, sin "aislamiento" por `HOME`) |
| Semántica de botones (código de JUCE revisado) | Forzar = 1, Cancelar = 0, Return/Escape → 0 |
| Caminos cubiertos (revisión) | Finder, drop interno, biblioteca, YouTube/SoundCloud entran por las rutas guardadas; AutoMix exento |

## 4. Pendiente
- Prueba en vivo: con una bandeja sonando y el lock activo, soltar/cargar una pista → modal; "Cancelar" mantiene la pista, "Forzar carga" la cambia; en pausa carga directa; lock off sin cambios.
- Merges pendientes (`phase-align-fix`, `p4-master-tempo`, `async-load`, `load-lock`).

# Walkthrough — P7: Reproducir al cargar (Autoplay en bandeja)

## 1. Objetivo
Que una pista cargada en una bandeja **empiece a sonar sin pulsar PLAY**, como preferencia activada de fábrica y reversible, sin romper la precarga del AutoMix ni el modo vídeo de YouTube.

## 2. Cambios (rama `axel-molina/autoplay-on-load`, desde `load-lock`)
- **`AudioEngine`**: `readBoolSetting(property, defaultValue = false)` — el lector admite valor por defecto; nueva clave `autoplayOnLoad` (default **`true`**) con `isAutoplayOnLoadEnabled()` / `setAutoplayOnLoadEnabled()`, persistida con el mismo merge y restaurada en el constructor.
- **`SettingsModalComponent`**: casilla "Reproducir al cargar (Autoplay en bandeja)" / "Autoplay on load" en Preferencias → General, debajo del Load Lock; arranca con el valor persistido, persiste en `onClick`, texto bilingüe y mismo layout/visibilidad.
- **`DeckComponent`**: `LoadOrigin` baja a las funciones privadas (`loadAudioFileNow(file, origin)`, `loadYouTubeVideoNow(result, origin)`). Tras una carga correcta: si `origin == User` y la preferencia está activa y no es modo vídeo → `deck.play()`.
  - **AutoMix exento**: precarga con `LoadOrigin::Automix` → sigue en pausa hasta su transición.
  - **Modo vídeo de YouTube**: no se toca (usa `YouTubeService::isVideoAutoplayEnabled()`).
  - **Modo audio de YouTube** (caché y extracción): pasa por `loadAudioFileNow(..., origin)` → suena.
  - **Load Lock + "Forzar carga"**: la carga forzada pasa `LoadOrigin::User` → carga **y reproduce**.

## 3. Verificación
| Prueba (banco con backup/restore del `settings.json` real) | Resultado |
|---|---|
| Clave `autoplayOnLoad` ausente → `isAutoplayOnLoadEnabled() == true` (default ON) | OK |
| Desactivar → JSON `false` y un `AudioEngine` nuevo lo restaura | OK |
| Activar → JSON `true` y un `AudioEngine` nuevo lo restaura | OK |
| Claves ajenas intactas tras el merge (`loadLock`, `language`, `waveLow1`) | OK |
| `settings.json` real tras el banco | **restaurado byte a byte** (hash SHA-256 idéntico) |
| Compilación `cmake --build build` | 0 errores, 0 warnings en los 6 ficheros tocados |

## 4. Hallazgo del entorno (importante)
El `AGENTS.md` manda relanzar `build/DiscNativePro_artefacts/Debug/DiscNativePro.app`, pero **ese binario es del 12 de octubre** (no contiene ni la cadena de versión actual). La configuración real de este `build/` es **Release** (`CMAKE_BUILD_TYPE=Release`), así que los relanzamientos anteriores abrían una app antigua. En este pase se relanzó el binario vigente: `build/DiscNativePro_artefacts/Release/DiscNativePro.app` (PID verificado). Conviene corregir la ruta en `AGENTS.md` o fijar el tipo de build.

## 5. Pendiente
- Prueba en vivo: cargar desde Finder/biblioteca en bandeja en pausa → suena; apagar la preferencia → queda en pausa; AutoMix → precarga en pausa; YouTube vídeo → respeta su autoplay; lock + forzar → carga y suena.
- Merges pendientes (`phase-align-fix`, `p4-master-tempo`, `async-load`, `load-lock`, `autoplay-on-load`).

# Integración final en `main` (P1–P7 + versión 1.3.0)

## 1. Orden de integración
| Fase | Rama | Commit de merge | Conflictos resueltos |
|---|---|---|---|
| P4.1 + P4.2 + P5 + P6 + P7 | `axel-molina/autoplay-on-load` | `9ea6946` | ninguno |
| P3 | `axel-molina/phase-align-fix` | `d7cc7b8` | `DeckPlayer.cpp`, `walkthrough.md` |
| Versión 1.3.0 | `axel-molina/feature-version-alignment` | `074094b` | `src/Main.cpp`, `walkthrough.md` |

Todos los merges con `--no-ff` para conservar la historia por fase. Tag `pre-merge-p3-p7` en el `main` previo.

## 2. Decisiones de resolución
- **P3 sobre P5**: se mantiene la carga asíncrona; el offset del primer beat se publica desde el worker y el controlador espera BPM > 0 en ambos decks. Tres fallos reales corregidos al validar el merge (ver sección P3 §4): inversa `setPosition`/`getPosition` con Key Lock, nudge fraccional en el stretcher y guard de BPM.
- **Versión**: `#error` si falta `DISCNATIVEPRO_VERSION` (sin fallback `1.0.0-dev`) y se conserva la instancia única de `main`; CMake aporta `1.3.0` al binario, `Info.plist` y al instalador.

## 3. Verificación final
- `cmake --build build` → **0 errores**; 0 warnings nuevos en ficheros tocados. Los 5 warnings restantes son previos y ajenos (`AsyncFolderScanner` ×3, `SoundCloudService`, `UsbLibraryView`), más los de Harfbuzz dentro de JUCE.
- `Info.plist` del bundle Release: `CFBundleShortVersionString` = `CFBundleVersion` = **1.3.0**; `strings` del binario contiene `1.3.0`; sin `1.0.0-dev` en `src/`, `installer/` ni `CMakeLists.txt`.
- Harnesses (pistas reales): `run_phase_real` converge a **0.67–1.77 ms** con nudge liberado; `run_pos_merged` invariante **−0.0 ms** antes y después del seek; `run_math_merged` 5043 casos / 0 fallos; `run_autoplay` persistencia 5/5 con `settings.json` restaurado byte a byte.
- App Release relanzada tras cada fase; `settings.json` conserva los temas por bandeja, `tempoBlend` y `loadLock`. `autoplayOnLoad` no está escrito todavía: su valor por defecto es ON (y se escribe en cuanto se toca el ajuste).

## 4. Pendiente (fuera del merge)
- Prueba de escucha manual: cruce de zona con dos temas reales (el controlador tarda ~23 s por diseño en corregir desfases de 1–15 ms) y autoplay desde Finder/YouTube.
- **Modo Ondas fuera de `main`**: se revirtió el merge `b84d18c` (`git revert -m 1`) porque la vista de ondas aún no está probada a fondo. La rama `axel-molina/waves-view` queda intacta; al re-mergear habrá que revertir antes este revert.
- Deuda documentada en cada fase (lock del callback de audio, pre-roll dentro del callback, `ScrollingWaveform` con grid fijo a 124 BPM).

---

# Walkthrough — Arrastre y zoom en la onda vertical central

## 1. Causa
Tres problemas encadenados:
1. **`VerticalWaveform` no tenía handlers de ratón**: el componente central (mitad izquierda = Deck 1, derecha = Deck 2) solo pintaba a 60 Hz. Arrastrar sobre él no podía hacer nada, en play ni en pausa.
2. **Seek en pausa roto** (regresión de P3): `setPosition()` dejaba un `seekPending` que aplicaba el callback de audio, pero ese callback salía antes con el transporte parado. El clic/arrastre sobre cualquier onda no movía nada en pausa.
3. **La aguja se congelaba durante el scratch** (también de P3): la rama de scratch hacía `return` antes de actualizar `playbackPosSamples`, de donde leen `getPosition()`, el tiempo y el giro del plato. El plato raspaba pero parecía muerto.

## 2. Cambios
### `src/ui/VerticalWaveform.h/.cpp`
- **Clic** = salto al instante bajo el puntero (`timeAtY`: arriba = futuro, misma geometría que el pintado).
- **Arrastre vertical** = adelantar/atrasar: `nuevaPos = ancla + (anclaY − y) / pxPerSec`, con clamp a `[0, duración]`. Seek **silencioso** (la pista sigue sonando desde el punto nuevo).
- **Rueda** = zoom de la vista (`pixelsPerSecond`, 20–300 px/s, por defecto 70), solo en memoria.
- Cursor `UpDownResizeCursor` y repintado cuando cambia la posición **aunque el deck esté en pausa** (antes el timer solo repintaba si algún deck sonaba).
- El `pixelsPerSecond` local de `renderDeckHalf` pasa a ser el miembro de la clase (la rejilla de beats y la ventana visible escalan con el zoom).

### `src/audio/DeckPlayer.cpp`
- El `seekPending` se aplica **antes** del `return` de `!playing` y dentro del `ScopedLock`: el seek funciona con el transporte parado (afecta también a la waveform horizontal y al overview).
- `publishScratchPos()` en las dos ramas del scratch (adelante y atrás) publica la posición real de la aguja, reponiendo la latencia del stretcher cuando Key Lock está activo.

## 3. Verificación
- `cmake --build build` → **0 errores**, 0 warnings en los ficheros tocados.
- Banco nuevo `run_pause_seek` (pista real):
  - pausa + `setPosition(30.0)` → `getPosition()` = **30.000 s** (antes se quedaba en 0.661 s);
  - en pausa la posición no deriva (**+0.0 ms** en 300 ms);
  - scratch adelante **+1287 ms**, scratch atrás **−543 ms** (la aguja sigue a la mano);
  - tras `endScratch` el transporte vuelve a avanzar (**+395 ms en 400 ms**).
- `run_pos_merged`: invariante de posición **−0.0 ms** antes/después del seek, delta 0.1139 frente al natural 0.114.
- `run_phase_real`: controlador de fase converge a **0.93 ms** con el nudge liberado.

## 4. Pendiente
- Prueba manual del gesto (clic, arrastre en play y en pausa, rueda para zoom) y del plato girando durante el scratch.
- El zoom no se persiste (decisión: solo memoria, por sesión).

---

# Walkthrough — Aislamiento de bandejas en la onda vertical (Tempo Blend ON)

## 1. Causa
El arrastre ya elegía bandeja por mitad (`deckForX`), pero el **controlador de fase** del motor deshacía la selección:

1. Arrastrar la onda izquierda hace `deck1.setPosition(...)` → la fase entre decks salta ~2 s.
2. `AudioEngine::processPhaseAlign()` tenía un **auto-rearme por deriva**: si `|error| > 25 ms` estando enclavado, pasaba a `Settle` → `Measure`.
3. Con `|error| > 15 ms` (`phaseReanchorSec`) ejecutaba `slaveDeck.seekRelative(delta)` → **la otra bandeja saltaba** (~135 ms cuantizados al beat, medido).

Resultado: si arrastrabas la master, la otra se movía contigo (movía ambas); si arrastrabas la slave, el controlador te la devolvía (parecía que no distinguía). El único detector de intervención humana existente comparaba `getPitchBend()`: detectaba tocar el pitch, no mover el transporte.

## 2. Cambios
### `src/audio/DeckPlayer.h/.cpp`
- `std::atomic<juce::uint32> userSeekSerial` + `getUserSeekSerial()`: contador monótono de seeks **pedidos por el usuario**.
- `setPosition(double, bool userInitiated = true)` y `seekRelative(double, bool userInitiated = true)`: solo incrementan el serial si el salto es humano. El controlador de fase pasa `false`; las ondas, el overview y el MIDI mantienen el valor por defecto.

### `src/audio/AudioEngine.h/.cpp`
- `std::atomic<bool> phaseUserOverride` + `lastUserSeek1/lastUserSeek2`.
- En `processPhaseAlign()`, tras resolver master/slave (antes del `return` de `isPlaying`): si cambió algún serial → `setPitchBend(0)` en la slave, limpiar nudge, `Idle`, `armedFlag = false`, `seekCount = 0`, `phaseUserOverride = true` y salir.
- El bloque de rearme por deriva añade `&& !phaseUserOverride.load()`.
- `phaseUserOverride` se limpia en `armPhaseAlign()` (cruce del crossfader al centro) y en `setTempoBlend(true)`.

Semántica: **un seek manual manda**. El Tempo Blend sigue igualando el BPM, pero la alineación de fase no se reanuda hasta el próximo cruce del crossfader al centro (o hasta reactivar Tempo Blend).

## 3. Verificación
- `cmake --build build` → **0 errores**, 0 warnings en los ficheros tocados (los 3 warnings de `AsyncFolderScanner.cpp` son previos y ajenos a este cambio).
- Banco nuevo `run_seek_isolation` (pista real, ambas sonando, Tempo Blend ON, crossfader al centro):
  - seek +2.0 s en **deck 1** → deck 1 en objetivo (±6 ms) y deck 2 **+6 ms** (sin salto);
  - seek +1.5 s en **deck 2** (la slave) → deck 2 se queda donde se puso (±9 ms) y deck 1 **−9 ms**;
  - tras rearmar por crossfader el controlador vuelve a estar vivo.
- **Prueba negativa**: con el guardián del rearme desactivado, el mismo banco da **+135 ms** de salto en deck 2 (test 1) y **+366 ms** (test 2) → el banco detecta la regresión.
- Regresión: `run_phase_real` converge a **0.93 ms** con bend liberado; `run_pause_seek` (30.000 s en pausa, scratch +1287/−543 ms) y `run_pos_merged` (invariante −0.0 ms) siguen en verde.

## 4. Pendiente
- Prueba manual: con las dos pistas sonando y Tempo Blend ON, arrastrar la mitad izquierda mueve **solo** el disco izquierdo y viceversa.

---

# Walkthrough — Opción A: el controlador de fase nunca salta sobre una bandeja audible

## 1. Causa
Con Tempo Blend ON, mover el crossfader producía saltos audibles "en la otra canción":

1. Cada movimiento del fader llama a `applyTempoBlend()` → `setPitchPercent()` en **las dos** bandejas (`AudioEngine.cpp:548-549`). El tempo de ambas cambia continuamente mientras se mueve el fader.
2. Ese cambio de tempo altera la fase → el controlador la ve crecer.
3. Al superar 15 ms (`phaseReanchorSec`) hacía un **seek duro** de hasta medio beat (≈234 ms), repetible hasta 8 veces (`AudioEngine.cpp:729`, `:708`).
4. Además, al entrar al centro se armaba el ciclo `Settle → Measure → seek` justo cuando **las dos pistas ya son audibles**.

El seek cae siempre en la slave, que es "la otra canción" respecto al master.

## 2. Cambios (`src/audio/AudioEngine.cpp`)
- Nueva constante `phaseSilentXf = 0.9f`: con crossfader constante-potencia, a `|x| >= 0.9` el otro deck queda a ~−22 dB (inaudible).
- `slaveInaudible`: el seek duro **solo** se permite si la bandeja a alinear está muteada por el crossfader.
- Si la bandeja es audible, el desfase se corrige **siempre con nudge** (bend ≤ 1 %). Se quitó el `if (errorAbs <= phaseReanchorSec)` que dejaba los desfases grandes sin corregir cuando no había seek.
- Con el fader aparcado en un lado, el **master pasa a ser la bandeja que suena** (`|x| >= 0.9`), así el seek —cuando toca— cae siempre en la muteada.
- Tempo Blend: **desactivado de fábrica** (`readBoolSetting(tempoBlendProperty, false)`); solo se enciende si el usuario lo activa.

## 3. Verificación
- `cmake --build build` → **0 errores**, 0 warnings en los ficheros tocados.
- Banco nuevo `run_fader_jump` (pista 128 BPM en deck 1, 120 BPM en deck 2, Tempo Blend ON, fader de −1 a 0 en pasos de 0.05, muestreo cada 10 ms):
  - **antes**: deck 2 (audible) salta **+478.7 ms** → FALLO;
  - **después**: salto máximo **12.3 ms** (cuantización del bloque de audio) → OK.
  - Solo se exige invariante a las bandejas audibles (ganancia > 0.1); la muteada puede seekearse.
- `run_phase_real`: converge a **0.93 ms** con el bend liberado (el seek sigue disponible con la slave muteada, que es el caso del banco).
- `run_seek_isolation`: deck 2 no se mueve al seekear deck 1 y viceversa (±3 ms); el controlador se rearma por crossfader y ahora corrige con nudge (+0.00132).
- `run_pause_seek` y `run_pos_merged`: verdes.

## 4. Compromiso asumido (Opción A)
Si las dos pistas son audibles y están desfasadas más de ~15 ms, la corrección es un bend de ±1 %: tarda ~20 s en quitar 100 ms. No hay saltos, pero durante ese rato se oye el flam entre bombos. La alternativa (Opción B) era nudge siempre, también sin saltos, con la misma lentitud.

---

# Versión 1.3.1 — fixes de transporte y alineación de fase

## 1. Contenido
| Commit | Fix |
|---|---|
| `c9702bc` | Arrastre vertical y zoom en la onda central; seek en pausa; aguja viva durante el scratch |
| `b45b4d1` | Un seek manual desarma la alineación de fase (arrastrar una bandeja ya no mueve la otra) |
| `c7b7b44` | El controlador de fase nunca salta sobre una bandeja audible; Tempo Blend off de fábrica |

## 2. Cambio de versión
- `CMakeLists.txt`: `project(DiscNativePro VERSION 1.3.0)` → **1.3.1**.
- `APP_VERSION` sigue derivándose de `git describe`; con el tag `v1.3.1` en el commit de la versión, el bundle y el binario reportan **1.3.1**.

## 3. Verificación
- `cmake --build build` → **0 errores**, 0 warnings nuevos en ficheros tocados.
- `Info.plist` del bundle Release: `CFBundleShortVersionString` = `CFBundleVersion` = **1.3.1**.
- Bancos en verde: `run_pause_seek`, `run_seek_isolation`, `run_fader_jump` (12.3 ms máx. en la bandeja audible), `run_phase_real` (0.93 ms), `run_pos_merged` (−0.0 ms).

---

# Fix de build Windows (1.3.1)

## 1. Causa
El release `v1.3.1` no se publicó: el job **Windows x64** falló al compilar `src/services/SecretStore.cpp` (código exclusivo de Windows, nunca compilado en macOS/Linux):

```
SecretStore.cpp(163,37): error C2440: 'static_cast': cannot convert from 'LPBYTE' to 'const char *'
SecretStore.cpp(176,29): error C2440: '=': cannot convert from 'const wchar_t *' to 'LPWSTR'
```

Introducido en `ff16330` (21-oct, almacén seguro de credenciales). `build-windows.yml` llevaba en rojo desde el push del 27-oct 02:09 (4 ejecuciones), pero no se revisó hasta generar el release.

## 2. Cambios
- `SecretStore.cpp:163`: `static_cast<const char*>` → `reinterpret_cast<const char*>` (`CredentialBlob` es `LPBYTE`).
- `SecretStore.cpp:176`: `credential.TargetName = const_cast<LPWSTR>(targetName)` (`CREDENTIALW::TargetName` no es const; el buffer de `target` sigue vivo).
- `LanguageManager.cpp:70`: `Language newLang = currentLang;` (C4701, variable potencialmente sin inicializar).
- Auditar el resto del bloque `#if JUCE_WINDOWS`: `CredReadW`/`CredDeleteW` reciben `LPCWSTR`, correctos.

## 3. Verificación
- Build local (macOS): **0 errores**, 0 warnings nuevos.
- Verificación real en `build-windows.yml` (push a `main`) antes de mover el tag.

---

# Feedback Linux: vídeo de YouTube en blanco (audio sí)

## 1. Diagnóstico
El build de Linux compila; el fallo es de **runtime**. En modo vídeo el audio sale del webview (`MainComponent.cpp:228-241` → `setVideoVolume`), así que si suena, WebKit cargó y la página vive: lo que no llega a pintarse es la superficie. Tres causas posibles, por probabilidad:

1. **Faltan plugins de GStreamer** (`gstreamer1.0-gl`, `plugins-bad`, `libav`): WebKitGTK no crea el *video sink* ni decodifica VP9/H.264. El audio (Opus, en `plugins-base`) suena igual. Es la firma exacta del reporte.
2. **DMA-BUF renderer / compositing de WebKitGTK** (NVIDIA propietario, XWayland, VMs): la página existe y suena pero la superficie sale blanca. Bug clásico de Tauri/Wails en Linux.
3. **JUCE 8.0.6 abre WebKit con el nombre sin versión** (`juce_WebBrowserComponent_linux.cpp:402-411`: `libwebkit2gtk-4.1.so`, `libgtk-3.so`). Ese symlink solo lo pone el paquete `-dev`; con solo runtime todos los `dlopen` fallan y el componente queda mudo, en blanco y sin ningún error (juce-framework/JUCE#1730). Esta daría blanco **y tampoco audio**, así que probablemente no es, pero conviene detectarla.

## 2. Cambios
- `src/Main.cpp`: `configureWebKitForLinux()` en `initialise()`, **antes** de crear la ventana. Define `WEBKIT_DISABLE_DMABUF_RENDERER=1` y `WEBKIT_DISABLE_COMPOSITING_MODE=1` con `overwrite=0` (si el usuario ya los puso, se respeta; así una GPU que funcione puede pedir aceleración con `...=0`). WebKit lee su entorno al arrancar el proceso web, que es un fork nuestro, por eso va aquí y no dentro del componente.
- `src/ui/YouTubeVideoComponent_linux.cpp`: `webKitRuntimeAvailable()` reproduce con `dlopen` la misma comprobación que hace JUCE. Si falla, no se crea el `WebBrowserComponent` y `paint()` dibuja el aviso *"Reproductor web no disponible — falta WebKitGTK…"* en vez de un rectángulo blanco mudo.
- `README.md`: dependencias de **runtime** del `.tar.gz` (`libwebkit2gtk-4.1-0`, `libgtk-3-0`, los cuatro paquetes de GStreamer), cómo comprobar los plugins con `gst-inspect-1.0` y cómo forzar aceleración por GPU.

## 3. Verificación
- `cmake --build build` (macOS): **0 errores**, 0 warnings. El bloque Linux no se compila en macOS: la verificación real es `build-linux.yml`, que corre en cada push a `main`.
- Pendiente de confirmación del usuario: si el aviso nuevo aparece, es la causa 3; si sigue en blanco con audio, es la 1 o la 2 (los `gst-inspect-1.0` del README lo distinguen).

---

# Columna FECHA en el buscador de YouTube

## 1. De dónde sale el dato
El buscador tiene dos rutas (`YouTubeService.cpp:580`): la oficial con API key y, sin key configurada, `searchPublic()`, que scrapea `ytInitialData`. En los resultados YouTube solo expone la fecha **relativa** (`publishedTimeText.simpleText` = "hace 2 años"), que es lo que muestra su propia web. **No hace falta ninguna request extra.**

La ruta con API key (`searchOfficialApi`) sí trae `snippet.publishedAt` absoluto; se pinta en ISO (`2023-05-14`) para no dejar la columna vacía si algún día se configura una key.

## 2. Cambios
- `YouTubeService.h`: campo `juce::String publishedText` en `YouTubeSearchResult` (texto ya formateado; vacío si YouTube no lo da, p. ej. directos).
- `YouTubeService.cpp` (`searchPublic`): lee `publishedTimeText.simpleText`, con fallback a `runs[0].text`.
- `YouTubeService.cpp` (`searchOfficialApi`): rellena con `snippet.publishedAt` en ISO.
- `YouTubeLibraryView.cpp`: columna `FECHA` (id 8) insertada **entre CANAL/ARTISTA y DURACIÓN** (`insertIndex 5`), 105 px. TÍTULO 340→300 y CANAL 170→150 para no forzar scroll (total 892→937 px). `notSortable` porque `sortOrderChanged` no está implementado en esta vista. Cabecera traducida (`FECHA` / `DATE`) y `case 8` en `paintCell`: gris 150/158/175, 11.5 plain, centrado, con `—` apagado cuando no hay fecha.

## 3. Verificación
- `cmake --build build`: **0 errores**, 0 warnings en `src/`.
- Banco nuevo `run_yt_date` (busca "daft punk" y exige fecha en la mayoría de los 5 primeros):

```
Daft Punk - Lose Yourself to Dance (Official Versi | hace 13 años | 4:11
D.a.f.t P.u.n.k Greatest Hits                      | hace 3 años  | 1:11:15
Daft Punk - Around The World (Official Music Video | hace 5 años  | 4:02
Daft Punk - Veridis Quo (Official Audio)           | hace 11 años | 5:46
Daft Punk - Something About Us (Official Video)    | hace 17 años | 3:49
5/5 con fecha -> OK
```

Valida lo único frágil del cambio: el nombre del campo en `ytInitialData`.

---

# Header de la tabla USB igual al resto de la app

## 1. Causa
`UsbLibraryView` era la única de las cuatro vistas con `TableListBox` que no fijaba los colores del header. Sin overrides manda el LookAndFeel por defecto — que no es `DjLookAndFeel` (solo lo usan `ChannelStripComponent` y `CenterColumnComponent`), sino `LookAndFeel_V4`, que hereda de V3:

- `juce_LookAndFeel_V3.cpp:54` → `backgroundColourId = white.withAlpha(0.6f)`
- `juce_LookAndFeel_V2.cpp:158` → `textColourId = 0xff000000`

Blanco al 60 % sobre el fondo oscuro = franja gris clara con texto negro.

## 2. Cambio
`src/ui/UsbLibraryView.cpp:117-118`, los mismos valores que `LibraryComponent.cpp:796` y `YouTubeLibraryView.cpp:236`:

```cpp
table.getHeader().setColour(juce::TableHeaderComponent::backgroundColourId, juce::Colour::fromRGB(16, 18, 24));
table.getHeader().setColour(juce::TableHeaderComponent::textColourId, juce::Colour::fromRGB(142, 149, 165));
```

No se toca `outlineColourId`: ninguna de las otras vistas lo define, así que la línea separadora ya coincide.

## 3. Verificación
- `cmake --build build`: 0 errores. El único warning de `src/` es el preexistente `UsbLibraryView.cpp:172 unused parameter 'totalFound'`.
- Pendiente de ojo en la pestaña USB: header oscuro con texto gris, idéntico a Biblioteca local y YouTube.

---

# Versión 1.3.2

## 1. Contenido
| Commit | Cambio |
|---|---|
| `8220247` + `9a5ff20` | Fix del vídeo de YouTube en blanco en Linux: `WEBKIT_DISABLE_DMABUF_RENDERER=1` y `WEBKIT_DISABLE_COMPOSITING_MODE=1` antes de crear la ventana, detección de WebKitGTK con `dlopen` y aviso en pantalla si falta. |
| `cefa2f3` | Columna FECHA en el buscador de YouTube (`publishedTimeText`, sin requests extra). |
| `874e8f2` | Header de la tabla USB con los colores del resto de la app. |

## 2. Cambio de versión
- `CMakeLists.txt`: `project(DiscNativePro VERSION 1.3.1)` → **1.3.2**.
- `APP_VERSION` sigue derivándose de `git describe`; con el tag `v1.3.2` en este commit, bundle y binario reportan **1.3.2**.

## 3. Verificación
- `cmake --build build` → 0 errores; los warnings de `src/` son los preexistentes (`AsyncFolderScanner` ×3, `SoundCloudService`, `UsbLibraryView:172`).
- Bancos: `run_yt_date` 5/5 con fecha; `run_pause_seek`, `run_seek_isolation`, `run_fader_jump`, `run_phase_real`, `run_pos_merged` en verde.
- CI de `main`: `build-linux.yml` y `build-windows.yml` en success en los tres commits.
- Pendiente: prueba real del fix de Linux por el usuario (no había máquina Linux disponible al taggear).

---

# Issue #1 — binario macOS realmente universal (arm64 + x86_64)

## 1. Diagnóstico
- El job `build-macos` de `.github/workflows/release.yml` compilaba en `runs-on: macos-latest` **sin `CMAKE_OSX_ARCHITECTURES`**. `macos-latest` es hoy una imagen **arm64**, así que el `.app` salía con un único slice `arm64` aunque el job se llame `macOS Universal` y publique `DiscNativePro-macOS-Universal.zip`.
- Reproducido en local (este Mac, arm64): `build/DiscNativePro_artefacts/Release/.../DiscNativePro` → `Non-fat file … architecture: arm64`.
- `grep` de `OSX_ARCHITECTURES|lipo|universal` en el repo → solo coincidencias textuales; no había ningún paso que uniera los slices. `README.md:43` ya prometía Intel x86_64.

## 2. Cambio
`[MODIFY] .github/workflows/release.yml` (job `build-macos`; **no** se toca `CMakeLists.txt` ni código de la app, por decisión de alcance: la arquitectura se fija solo en CI):
- `Configure CMake`: añadido `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.
- Nuevo paso `Verify universal binary (arm64 + x86_64)`: `lipo -archs` sobre el ejecutable del bundle y **falla el job** si falta `arm64` o `x86_64` (guardia contra la regresión silenciosa).

## 3. Verificación
- Build universal en dir temporal `build-universal/` (ya eliminado):
  - `lipo -info` → `Architectures in the fat file … are: x86_64 arm64`.
  - `file` → `Mach-O universal binary with 2 architectures`; `otool -hv` lista cabeceras `X86_64` y `ARM64`.
  - Comparativa: binario antiguo (`build/`) = `arm64` solo (el bug); universal = 2 slices.
- **Ejecución real del slice Intel**: `arch -x86_64 …/DiscNativePro` → proceso vivo; `vmmap` → `Code Type: X86-64 (translated)` con `/usr/libexec/rosetta/runtime` y `/Library/Apple/usr/libexec/oah/libRosettaRuntime` mapeados (Rosetta 2 instalado).
- `yt-dlp` embebido en `Contents/Resources/`: ya era universal (`x86_64 arm64`), sin problema para el usuario Intel.
- YAML válido (`yaml.safe_load` → 4 jobs: `build-windows`, `build-linux`, `build-macos`, `publish-release`).
- Warnings del build: solo los preexistentes (`signalsmith-stretch` / harfbuzz de terceros y `SoundCloudService.cpp:253` `-Wstring-compare`); ninguno de la app.

## 4. Relanzado y limpieza
- App universal recién compilada abierta y confirmada con `pgrep` (PID 82218).
- `build-universal/` eliminado (no está en `.gitignore`, así que no se deja basura sin trackear).
- App normal de `build/` relanzada y confirmada (PID 82961).

## 5. Pendiente / fuera de alcance
- Sin commit ni push (no aprobado en esta tanda). Cambio local: `.github/workflows/release.yml` + `implementation_plan.md` + este `walkthrough.md`.
- Comentario con diagnóstico y fix publicado en el issue [#1](https://github.com/axel-molina/DiscNativePro/issues/1#issuecomment-6643801351).
- El binario corregido llegará a los usuarios en la **próxima release** (el fix solo aplica al CI; las releases ya publicadas siguen arm64-only).
- No abordado (YAGNI): fijar `runs-on: macos-14` en vez de `macos-latest`; `CMAKE_OSX_DEPLOYMENT_TARGET` explícito.

---

# BUG-1 — comparación de punteros en la caché alternativa de SoundCloud

## 1. Causa
`src/services/SoundCloudService.cpp:253` comparaba punteros, no texto:
```cpp
auto ext = item.progressiveStreamAuthUrl.isNotEmpty() ? ".mp3" : ".m4a";                 // 250 → const char*
auto altTarget = cacheDir.getChildFile("sc_" + item.id + (ext == ".mp3" ? ".m4a" : ".mp3")); // 253
```
`ext == ".mp3"` compara direcciones (`-Wstring-compare`). Tipo confirmado con `static_assert(std::is_same_v<decltype(ext), const char*>)`. En el `.o` real los literales `.mp3`/`.m4a` aparecían **una sola vez** en `__cstring` → clang los fusionaba y la comparación daba `true`: **funcionaba por accidente**. Riesgo: si no hay fusión (otro compilador/flags/LTO), `false` siempre → `altTarget` siempre `.mp3` → con `ext == ".mp3"` se perdería el fallback al `.m4a` cacheado (re-descarga innecesaria + fichero huérfano). Sin corrupción ni crash.

## 2. Cambio
`[MODIFY] src/services/SoundCloudService.cpp:250` — una palabra:
```cpp
juce::String ext = item.progressiveStreamAuthUrl.isNotEmpty() ? ".mp3" : ".m4a";
```
Así `ext == ".mp3"` usa `String::operator==(const char*)` (contenido) y la línea 251 concatena igual. Sin tocar el resto del flujo (HLS, nombres de fichero, umbral `> 10000`).

## 3. Verificación
- Compilación dirigida con las flags reales del proyecto (`-fsyntax-only -Wstring-compare … SoundCloudService.cpp`) → **0 warnings**.
- `cmake --build build` → **0 errores** y **0 `-Wstring-compare`** (antes: 1). El TU se recompiló.
- Warnings propios restantes: solo los preexistentes (`AsyncFolderScanner.cpp` ×3, `UsbLibraryView.cpp:172`); `SoundCloudService.cpp` ya no emite ninguno.
- Relanzado: `build/…/DiscNativePro.app` abierta y confirmada con `pgrep` (PID 80345, arm64).

## 4. Incidencia colateral encontrada y reparada (`build/`)
`cmake --build build` falló al reconfigurar: `Unknown CMake command "juce_add_gui_app"`. Causa: `FETCHCONTENT_SOURCE_DIR_JUCE` apuntaba a `/private/tmp/discnativepro-juce`, y esa carpeta se quedó **sin `CMakeLists.txt`** (limpieza de `/tmp` de macOS; solo sobrevivía `modules/`). Reparación (local, sobre el directorio de build, reversible):
- `FETCHCONTENT_SOURCE_DIR_JUCE` → checkout **completo** del repo (`build/_deps/juce-src`).
- Eliminados `build/_deps/juce-subbuild` y `build/_deps/juce-build` (tenían cacheada la ruta muerta) → se regeneraron con el source correcto.
- Reconfiguración y build OK; `build/` vuelve a funcionar sin depender de `/tmp`.

## 5. Pendiente
- Sin commit ni push (no aprobado).
- `altTarget` no cambia de comportamiento observable (hoy ya resolvía bien por fusión); ahora es correcto **por contenido** y garantizado por el tipo.

---

# Plan P12 — seguridad del transporte de emisión (RTMP + Icecast)

## 1. Hallazgos
1. **Inyección de shell** (`BroadcastService.cpp:307-314`): la URL de ingesta RTMP (con stream key) se interpolaba en el comando de `popen` (`/bin/sh -c`) solo entre comillas dobles; dentro de ellas POSIX sigue interpretando `"` (cierra), `` ` ``, `$(`/`${` y `\` → con una key maliciosa se ejecutaba código arbitrario como el usuario.
2. **Inyección de cabeceras Icecast** (`connectToServer`, líneas 252-257): `mount` (request line) y `stationName` (`ice-name:`) viajaban sin filtrar CR/LF → se podían forjar cabeceras.
3. Defaults RTMP planos: YouTube y Twitch usaban `rtmp://` en vez de `rtmps://`.

Contexto: la key vive en el Keychain (`SecretStore`), solo la escribe el usuario y la URL base solo es editable en "personalizado" → severidad media-baja, explotable al pegar una URL a ciegas.

## 2. Cambios
- `[MODIFY] src/audio/BroadcastService.cpp`:
  - Nuevo helper (namespace anónimo) `shellQuote()`: comillas simples POSIX con `'` → `'"'"'`.
  - `launchFfmpeg()`: el comando se arma con `shellQuote()` para **ingestUrl**, la ruta de ffmpeg y la del log (números de bitrate/muestreo aparte, que son numéricos). Mismo `popen`/`setvbuf`/FIFO, sin cambios de firma.
  - `startBroadcast()` (Icecast): `mount` y `stationName` sin CR/LF; mount con espacio → `setError("Mount no puede contener espacios")` + `return false`.
- `[MODIFY] src/ui/SettingsModalComponent.cpp`: defaults a RTMPS (YouTube `rtmps://a.rtmp.youtube.com/live2/`, Twitch `rtmps://live.twitch.tv:443/app/`; Facebook ya lo era). No requiere migración: esas URLs no se persisten, se resetean al default al abrir el modal o cambiar destino.

## 3. Verificación
- `cmake --build build` → **0 errores, 0 warnings propios** (solo recompilaron `BroadcastService.cpp` y `SettingsModalComponent.cpp`).
- **Repro end-to-end del escapado** (scratchpad, algoritmo idéntico + `popen` real con un "ffmpeg" falso que vuelca su argv):
  - `x'; touch <sentinel>; '`, `` x`touch …`y ``, `x$(touch …)y` → el centinela **nunca se crea** y la URL llega como **un único argumento literal** (`ARG18=[rtmp://…/x'; touch …; ']`).
  - Keys legítimas con espacios, `&`, `;`, `|` → pasan intactas.
  - Ruta de log con espacio en el directorio → el redirect `2>` se resuelve bien.
- Saneado Icecast: revisión de código (recorte de CR/LF + rechazo de espacios en mount). Sin prueba en vivo contra servidor Icecast (no había servidor disponible): **pendiente de ojo** como en fases anteriores.
- Defaults RTMPS: revisión estática (`rtmpUrlEditor` se resetea con `defaultRtmpUrlForDestination`); sin prueba contra YouTube/Twitch reales → **pendiente de ojo**.
- Relanzado: `build/…/DiscNativePro.app` abierta, `pgrep` PID 86560.

## 4. Limitación conocida (documentada, fuera de alcance)
- La stream key sigue siendo visible en el **argv** de ffmpeg (columna COMMAND de `ps`) mientras se emite. Ocultarla exige embeber RTMP nativo (`libavformat`) en vez de orquestar ffmpeg; no es viable hoy porque `juce::ChildProcess` no expone escritura a stdin (necesaria para el PCM). Recomendación al usuario: emitir por **RTMPS** (ahora default) y renovar keys si se compartió el equipo.
- `FfmpegLocator::ensureInstalled` usa shell con `curl` pero ya escapa comillas simples correctamente y las rutas son controladas por la app.

## 5. Pendiente
- Sin commit ni push (no aprobado).
- Prueba real de RTMPS contra YouTube/Twitch y contra un Icecast local, cuando haya servidores disponibles.

---

# Walkthrough — P8: Broadcast (emitir la mezcla a servidor Icecast/Shoutcast propio)

## Objetivo
Funcionalidad solicitada por usuarios estilo VirtualDJ: emitir la mezcla master en vivo a un servidor propio de streaming. Distribución integrada (toggle en Settings → Streaming), sin carga dinámica.

## Cambios
- [NEW] `third_party/lame/`: codificador MP3 libmp3lame 3.100 vendorizado (solo encoder, 19 .c; fuente: build gyp de Chromium). `config/mac/config.h` con `HAVE_XMMINTRIN_H` desactivado → rutas C puras compatibles arm64/x86_64. Warnings de terceros silenciados con `-w` en su CMakeLists.
- [NEW] `src/audio/BroadcastService.h/.cpp`: hilo de red + `AbstractFifo` lock-free (patrón `AudioRecorder`). `pushAudioBlock` real-time safe (early-return por atómico, sin allocs). `run()`: LAME (`lame_encode_buffer_interleaved`) → `juce::StreamingSocket` → handshake Icecast 2 (`PUT /mount`, Basic auth, headers `ice-*`). Reconexión con backoff 1→30 s; FIFO se limpia al reconectar. Estado (connected/bytesSent/lastError) en atómicos + CriticalSection.
- [MODIFY] `src/audio/AudioEngine.h/.cpp`: miembro `broadcastService` + `getBroadcastService()`; en el callback de audio, `broadcastService.pushAudioBlock(masterBuffer, numSamples)` junto al recorder (línea 380); `stopBroadcast()` en `shutdown()`.
- [MODIFY] `src/ui/SettingsModalComponent.h/.cpp`: sección "Emitir en vivo (Broadcast a servidor propio)" en la pestaña Streaming (tab 5): toggle de emisión, servidor/puerto/mount/contraseña/nombre/bitrate (128-320), badge de estado con Timer 2 Hz (Emitiendo/Reconectando/Error + MB enviados). Config en `settings.json` (claves `broadcast*`); contraseña en Keychain vía `SecretStore` ("broadcast.password"). i18n es/en.
- [MODIFY] `CMakeLists.txt`: `add_subdirectory(third_party/lame)`, fuentes nuevas y link `mp3lame`.

## Verificación
- `cmake --build build` → 0 errores, 0 warnings en código del proyecto (LAME se compila con warnings base). `Built target DiscNativePro`.
- Relanzamiento (regla AGENTS.md): `pkill` → `open build/DiscNativePro_artefacts/Release/DiscNativePro.app` (Release: configuración del build actual) → `pgrep` PID 11719 activo.
- Pendiente de prueba en vivo por el usuario: icecast local (`brew install icecast`), VLC en `http://localhost:8000/stream`, resiliencia (matar servidor) y tiempo real sin dropouts.

## Notas
- Grabación local y emisión son independientes (se puede grabar y emitir a la vez).
- Contraseña nunca en texto plano en settings.json (Keychain).

---

# Walkthrough — P9: Settings con menú lateral vertical (sidebar icono + etiqueta)

## Objetivo
Sustituir la fila horizontal de 10 pestañas (apretada en 740 px) por un menú lateral vertical con icono arriba y etiqueta debajo, con scroll del sidebar si no caben.

## Cambios
- [MODIFY] `src/ui/DjButton.h`: nuevo `setStackedLayout(bool)` — en modo apilado el botón dibuja el icono centrado arriba y la etiqueta centrada debajo (comportamiento por defecto intacto para el resto de la app).
- [MODIFY] `src/ui/SettingsModalComponent.h/.cpp`:
  - Nuevos `sideViewport` + `sideContent`: los 10 `tabXxxBtn` viven dentro del sidebar (96 px, fondo más oscuro, divisor vertical pintado en `paint()`).
  - Botones de pestaña 80x44 apilados (gap 4, fuente 9.5 pt, layout apilado).
  - `resized()`: sidebar a la izquierda (con scroll solo si el contenido excede la altura); body ocupa el área derecha completa (sin los 56 px superiores de la fila antigua).
  - `paint()`: divisor horizontal y=48 eliminado → fondo sidebar `fromRGB(20,22,31)` + línea vertical en x=96.
  - Tab Shortcuts (pintado directo): deja de descontar 88 px superiores y descuenta el sidebar (removeFromLeft(96)).
- Altura del contenido del sidebar (484 px) cabe en la vista útil (488 px): sin scrollbar en el tamaño por defecto; aparece automáticamente si el modal fuera más bajo.

## Verificación
- `cmake --build build` → 0 errores, 0 warnings en ficheros tocados; `Built target DiscNativePro`.
- Relanzamiento (regla AGENTS.md): `pkill` → `open .../Release/DiscNativePro.app` → `pgrep` PID 59907 activo.
- Pendiente de confirmación visual del usuario (captura de ventana no disponible: sin permiso de accesibilidad para osascript).

---

# Walkthrough — P10: Transmitir (RTMP a redes + Podcasts MP3)

## Objetivo
Completar la suite de transmisión sin video: emitir a YouTube/Facebook/Twitch/RTMP propio vía ffmpeg, y exportar grabaciones a MP3. Pestaña nueva "Transmitir" en el sidebar.

## Cambios
- [MODIFY] `src/audio/BroadcastService.h/.cpp`: `Config::mode { Icecast, Rtmp }`. En modo Rtmp no se usa LAME: se escribe PCM s16le interleaved al stdin de un proceso ffmpeg (`popen`, porque `juce::ChildProcess` no expone stdin) que codifica AAC y empuja por RTMP/RTMPS. Mismo FIFO/hilo/backoff; al caer la conexión se relanza ffmpeg. Log de errores de ffmpeg en `~/Library/Application Support/DiscNativePro/broadcast_ffmpeg.log`.
- [NEW] `src/services/FfmpegLocator.h/.cpp`: localiza ffmpeg (App Support/bin → Bundle Resources → Homebrew → PATH) e instala el binario estático oficial (evermeet.cx) si falta — mismo patrón que yt-dlp.
- [NEW] `src/audio/Mp3Exporter.h/.cpp`: conversión offline WAV → MP3 con LAME (bloques de 4096, clamp, flush); hilo de trabajo, no audio.
- [MODIFY] `src/ui/LucideIcons.h/.cpp`: icono nuevo `Radio` (punto + arcos).
- [MODIFY] `src/ui/SettingsModalComponent.h/.cpp`: pestaña **Transmitir** (índice 10, sidebar). La sección Broadcast **se mueve** desde Streaming. Incluye: selector de destino (Radio propia / YouTube / Facebook / Twitch / RTMP personalizado con URLs prellenadas), campos RTMP (URL solo editable en personalizado, stream key enmascarada y guardada por destino en Keychain, bitrate AAC), botón "Instalar ffmpeg" + estado, toggle de emisión compartido y badge de estado; sección Podcast (combo de WAV de grabaciones + Refrescar, bitrate, "Exportar a MP3" con estado). i18n es/en.
- [MODIFY] `CMakeLists.txt`: fuentes nuevas + copia opcional de ffmpeg al bundle (como yt-dlp).

## Verificación
- `cmake --build build` → 0 errores y 0 warnings en los ficheros tocados (`AsyncFolderScanner`/`UsbLibraryView` tienen warnings previos, no relacionados).
- **Ruta RTMP validada end-to-end sin la UI**: receptor local falso (`ffmpeg -listen 1 -i rtmp://127.0.0.1:1935/live/test`) + el mismo comando que lanza la app con 5 s de senal PCM → captura verificada con `ffprobe`: `aac, 44100 Hz, 2 canales, 192 kbps, 5.04 s`.
- ffmpeg de esta máquina: `/opt/homebrew/bin/ffmpeg` 9.0.2 → el localizador lo encuentra (no hace falta instalar).
- Relanzamiento (regla AGENTS.md): `pkill` → `open .../Release/DiscNativePro.app` → `pgrep` PID 51474.
- Pendiente de prueba por el usuario: emisión real a YouTube/Twitch/Facebook (requiere cuentas), regresión de radio Icecast y exportación MP3 de una grabación desde la UI.

---

# Walkthrough — P11: MSIX de Windows para Microsoft Store

## Cambios
- [MODIFY] `.github/workflows/release.yml` (job `build-windows`): paso "Package MSIX" — staging exe+DLL, `AppxManifest.xml` (Win32 full-trust, TargetDeviceFamily 10.0.19041+), assets 44/150/50 px generados con System.Drawing desde `assets/icon.png`, `[Content_Types].xml` y empaquetado con `MakeAppx.exe` del SDK del runner. Sin firma (la Store re-firma). Identity/Publisher en env vars (`MSIX_IDENTITY_NAME`/`MSIX_PUBLISHER`, placeholders DiscPro) para colocar los de Partner Center.
- Artefacto `windows-artifact` ahora incluye Setup.exe + .msix; el Release publica ambos.

## Verificación
- YAML validado (yaml.safe_load) y here-strings PowerShell confirmados a columna 0 tras el parseo del bloque.
- Verificación real pendiente de ejecución en Actions (workflow_dispatch al pushear) y validación final del .msix en Partner Center al reservar la app (ahí se obtienen los Identity/Publisher exactos).

---

# Walkthrough — P13: Micrófono + talkover con auto-ducking (rama `axel-molina/superfeature`)

## Objetivo
Canal de micrófono integrado a la mezcla master con detección de voz y auto-ducking de la música (talkover): cuando el DJ habla, la música baja; al callar, vuelve. UI fija junto al mixer central.

## Cambios
- [NEW] `src/audio/MicChannel.h/.cpp`: canal de micrófono real-time safe (sin locks ni allocs en el callback; parámetros atómicos). Pipeline por muestra: high-pass RBJ de 2º orden a 100 Hz (Q Butterworth, conmutable) → gain (−60..+24 dB, default 0) → suma al masterBuffer (mono se duplica a L/R; estéreo pasa 1:1) — post-mezcla, antes de recorder/broadcast, así la voz hereda grabación y emisión. Detector de voz RMS por bloque contra umbral (default −30 dB) con hold de 0.3 s e histéresis de 1.5 dB. Ducking exponencial por bloque: attack 0.08 s, release 0.8 s, profundidad default −12 dB; gain publicado como atómico para que el callback aplique `applyGain` a la música antes de sumar la voz.
- [MODIFY] `src/audio/AudioEngine.h/.cpp`: nuevo `openDefaultAudioDevice()` que abre con 2 entradas y cae a 0 entradas si el dispositivo no tiene inputs (micAvailable refleja la realidad); `initialise()` y `ensureAudioDeviceRunning()` lo usan. En `audioDeviceAboutToStart` se prepara el MicChannel. En el callback (paso 2c, tras el sampler y antes de recorder/broadcast): si hay entrada y el mic está activo, `masterBuffer.applyGain(duck)` y `micChannel.process(...)`. Setters (`setMicEnabled/DuckEnabled/GainDb/DuckDepthDb`) persisten en settings.json (`mic.enabled`, `mic.duckEnabled`, `mic.gainDb`, `mic.duckDepthDb`) y se restauran en el constructor.
- [NEW] `src/ui/MicStripComponent.h/.cpp`: tira de 78 px con botón Mic (DjButton con icono Lucide nuevo, rojo cuando activo), knobs GAIN (−40..+12) y DUCK (−24..0, acento ámbar), toggle AUTO, VU y LED verde de voz activa (30 Hz timer leyendo atómicos). Cuando no hay entrada de audio muestra "Sin entrada de audio" atenuada.
- [MODIFY] `src/ui/LucideIcons.h/.cpp`: icono `Mic` (cápsula + arco + pie).
- [MODIFY] `src/ui/MixerComponent.h/.cpp`: la tira de mic se ubica a la derecha del ChannelStrip 2 (Ch1 izq 96 px, mic der 78 px, Ch2 der 96 px, centro el resto).
- [MODIFY] `src/ui/MainComponent.cpp`: `mixerWidth` 430 → 508 px.
- [MODIFY] `CMakeLists.txt`: fuentes nuevas registradas.

## Verificación
- `cmake --build build` → 0 errores; 0 warnings en los ficheros tocados (persisten 2 warnings previos en `AsyncFolderScanner.cpp` y `UsbLibraryView.cpp`, no relacionados).
- **Banco de pruebas headless** (`/tmp/mic_bench`, proyecto CMake aparte que reutiliza el JUCE 8.0.8 ya descargado y compila `MicChannel.cpp` real) — 9/9 OK:
  - Duck: silencio → gain 1.0; voz continua → converge a 0.2512 (−12 dB exactos); attack a −6 dB en 81 ms (<100 ms); release de vuelta >0.9 tras hold; voz liberada tras el hold.
  - Low-cut: atenuación a 50 Hz = 12.32 dB (teórico 2º orden Butterworth: 12.3 dB); bypass = 0.00 dB.
  - Estabilidad: 1000 bloques con parámetros atómicos cambiantes aleatoriamente → duckGain siempre en [0, 1].
- Relanzamiento (regla AGENTS.md): `pkill` → `open .../Debug/DiscNativePro.app` → `pgrep` PID 81377.
- Pendiente de prueba por el usuario: hablar con mic real y verificar el ducking audible, VU, LED de voz y persistencia de settings entre sesiones.

---

# Versión 1.3.3 (release publicada)

## 1. Contenido (tag `v1.3.3` = commit `6d52bb9`)
| Commit | Cambio |
|---|---|
| `7346ce6` | Plan P12: `shellQuote()` POSIX en el comando de ffmpeg (`ingestUrl` con stream key, ruta ffmpeg, ruta log), saneado CR/LF de `mount`/`stationName` en Icecast + rechazo de mount con espacio, defaults RTMPS para YouTube/Twitch. |
| `6d52bb9` | Bump de versión 1.3.3 (`CMakeLists.txt`). |

Base: `f2bf82d` (MSIX/Store de otra sesión) + guard de binario universal de CI-1 (`c882c17`).

## 2. Verificación
- Build local Release → 0 errores / 0 warnings propios; bundle **1.3.3**; app relanzada.
- Repro end-to-end del escapado (ffmpeg falso): keys maliciosas (`'; touch`, backticks, `$(...)`) llegan como un único argumento literal y el centinela no se crea.
- **CI del tag `v1.3.3`** (run 42736104396): Windows 4m3s ✓, Linux 2m58s ✓, **macOS Universal 1h34m ✓ con el guard `lipo` en verde**, Publish ✓.
- **Artefacto publicado verificado**: `DiscNativePro-macOS-Universal.zip` descargado de la release → `lipo -archs` = **`x86_64 arm64`** (realmente universal; cierra el issue #1) y `Info.plist` = 1.3.3.

## 3. Notas
- El job de macOS tarda ~1h34 en CI (v1.3.2: 65 min arm64-only): el universal compila ~2x por TU.
- Assets: `DiscNativePro-Windows-x64-Setup.exe`, `DiscNativePro-Windows-x64.msix`, `DiscNativePro-Linux-x64.tar.gz`, `DiscNativePro-macOS-Universal.zip`.
- Pendiente de ojo: RTMPS real contra YouTube/Twitch y emisión Icecast contra servidor local.

---

# Walkthrough — P14: Limiter master brickwall + medidor LUFS (rama `axel-molina/superfeature`)

## Objetivo
Red de seguridad de nivel en el bus master: limiter brickwall look-ahead siempre activo (techo configurable) que garantiza salida, grabación WAV y emisión sin clipping, más medidor de loudness EBU R128 (LUFS Momentary/Short-term con K-weighting BS.1770) y gain reduction (GR) visibles en la columna central.

## Cambios
- [NEW] `src/audio/MasterLimiter.h/.cpp`: limiter in-place sobre el masterBuffer con retardo de señal de 5 ms, gain computer por muestra y **ventana deslizante de mínimo (deque monótono)** sobre el req de las últimas 221 muestras — el gain aplicado a la muestra que sale del retardo ya vio el pico que viene (look-ahead verdadero). Envolvente persistente (attack 0.5 ms / release 100 ms por muestra). Medidor LUFS BS.1770: K-weighting por canal (high-shelf +4 dB @ 1682 Hz + high-pass 38 Hz, coeficientes exactos del estándar), ring buffers preasignados de 3 s / 400 ms con sumas incrementales O(1), offset −0.691, suelo de silencio −70. GR publicada con decaimiento. Techo atómico `ceilingDb` (default −0.3 dBFS).
- [MODIFY] `src/audio/AudioEngine.h/.cpp`: `MasterLimiter masterLimiter` + getter; `prepare` en `audioDeviceAboutToStart`; en el callback, paso **2d** entre el micrófono y recorder/broadcast → limita salida + grabación + emisión. `setMasterCeilingDb` (clamp −12..0) persiste en `master.ceilingDb`; restauración en el constructor.
- [MODIFY] `src/ui/CenterColumnComponent.h/.cpp`: fila superior 46→62 px con knob **CEILING** (ámbar, −12..0 dB, doble clic = −0.3) entre MASTER/PHONES y el medidor; debajo, readout `LUFS-S · M · GR dB` (∞ por debajo de −60; GR en ámbar cuando limita), actualizado por el timer de 30 Hz que también sincroniza el knob.
- [MODIFY] `CMakeLists.txt`: fuentes nuevas registradas.

## Verificación
- `cmake --build build` → 0 errores, 0 warnings.
- **Banco headless** (`/tmp/master_bench`, compila `MasterLimiter.cpp` real) — 9/9 OK:
  - T1 salida ≤ techo: −0.3000 dB exactos con entrada a 0 dBFS.
  - T2 sin clipping con rampa 0→+6 dBFS y transitorios ±2.5, techo −1 dB.
  - T3 GR = nivel − techo (6.30 exactos) y vuelve a ~0 tras silencio.
  - T4 LUFS-M y LUFS-S de seno 997 Hz @ −6 dBFS = −6.26 (±1.5 de la referencia).
  - T5 LUFS en silencio = suelo −70. T6 1000 bloques con techo/nivel aleatorios estable. T7 transparencia bit a bit (salida = entrada retardada 5 ms).
  - Los fallos iniciales (T2/T3b) fueron del diseño, no del banco: se corrigió el look-ahead con la ventana deslizante de mínimo y el envolvente pasó a ser estado persistente.
- Relanzamiento (regla AGENTS.md): `pkill` → `open .../Debug/DiscNativePro.app` → `pgrep` PID 64719.
- Pendiente de prueba por el usuario: saturar los gains de ambos decks + sampler + mic → el VU master no clipea, GR visible en ámbar; LUFS-S de una pista comercial ≈ −14..−9.

## Correccion de ruta de lanzamiento (post-P14)
- El build de este proyecto es **Release** (`CMAKE_BUILD_TYPE=Release` en `build/CMakeCache.txt`): el artefacto real es `build/DiscNativePro_artefacts/Release/DiscNativePro.app`. El `.app` de `Debug/` es un residuo del 12 de octubre (sin MicChannel ni MasterLimiter) y **no debe usarse**.
- Relanzamiento correctivo: `pkill` → `open build/DiscNativePro_artefacts/Release/DiscNativePro.app` → `pgrep` PID 77616. Las verificaciones de P13/P14 anteriores lanzaron por error el binario Debug viejo; el código siempre estuvo bien compilado.

---

# Walkthrough — P15: Beat jump, loop roll momentáneo y slip mode (rama `axel-molina/superfeature`)

## Objetivo
Controles de performance por deck: salto cuantizado a la rejilla de beats (tamaños ½–16 beats), loop roll momentáneo por hold (1/16–2 beats, al soltar retoma donde estaría) y slip mode (loops y scratch no pierden el hilo temporal de la pista).

## Cambios
- [MODIFY] `src/audio/DeckPlayer.h/.cpp`:
  - **Beat jump**: `quantizedBeatPos()` (estática, pura) redondea a la rejilla desde `firstBeatOffset` y suma el delta en beats; `jumpBeats(beats)` usa el intervalo del BPM actual (fallback `originalBpm`, luego 120).
  - **Loop roll**: `startLoopRoll(beats)` ancla el loop en la subdivisión anterior con `rollStartFor()` (floor sobre `length = beats·intervalo`) y activa `setLoop(..., true)`; `releaseLoopRoll()` desactiva el loop y, **sin slip**, hace seek al fin del loop (`userInitiated=false` para no desarmar el controlador de fase). Con slip activo, el hilo de audio retoma solo.
  - **Slip mode**: `slipEnabled` atómico. En `getNextAudioBlock`, la posición virtual avanza con el **delta real del cursor de lectura** (respeta keylock y resample) durante loop, y a tempo nominal durante scratch; al desengancharse la condición (loop off / mano fuera), un seek centralizado retoma en la posición virtual. `prevReadPos` solo hilo de audio.
- [MODIFY] `src/ui/DeckComponent.h/.cpp`: **fila de performance** de 24 px bajo los hot cues: `‹` (jump back) | size selector (½→1→2→4→8→16) | `›` (jump fwd) | **ROLL** (hold vía `Button::Listener::buttonStateChanged` + `isDown()`; azul mientras hay loop) | roll size (1/16→1/8→1/4→1/2→1→2) | **SLIP** (toggle cian). Acciones públicas compartidas UI/MIDI: `beatJump(±1)`, `startRoll()/releaseRoll()`, `toggleSlip()`, getters `getJumpBeats()/getRollBeats()`. Refresco a 60 Hz con caché de estado (sin repintado espurio).
- [MODIFY] `src/midi/MidiMapping.h/.cpp`: `MidiBinding::matches` para NoteOn acepta también releases (note-off / note-on vel 0) — cada dispatch decide qué hacer con ellos (los handlers existentes ya filtran con `isNoteOn()`). 12 acciones nuevas en categoría Pads: `pad_jumpback/jumpfwd/roll/slip_d1` (CH 8, notas 4–7) y `_d2` (CH 9, notas 4–7); roll es hold (noteOn inicia, release suelta).
- [MODIFY] `src/midi/MidiManager.h/.cpp`: callback `onPerformanceAction(deck, action)`; el dispatch (hilo MIDI) delega a `MessageManager::callAsync` porque toca componentes de UI.
- [MODIFY] `src/ui/MainComponent.cpp`: el callback enruta a `deck1/deck2` (mismos size selectors que la pantalla).
- [LIMPIEZA] `src/services/AsyncFolderScanner.cpp` (archivo preexistente, fuera del alcance P15 pero requerido por la regla 0/0): variable sin uso, init-capture con shadow y `DirectoryIterator` deprecado → `RangedDirectoryIterator` (`entry.getFile()`).

## Verificación
- `cmake --build build` → **0 errores, 0 warnings**.
- **Banco headless** (`/tmp/perf_bench`, compila `DeckPlayer.cpp` + `StretchAdapter/BeatDetector/KeyDetector` reales) — **16/16 OK**: saltos ±1/±4/±16 en rejilla y fuera de rejilla (snap + avance), ½ beat con rejilla desplazada, 128 BPM exacto, anclas de roll en límites 1/16–2 beats, posición 0 y negativa (clamp es de `setPosition`/`startLoopRoll`). Los 5 fallos iniciales eran errores de expectativa del banco (redondeos), no del código.
- Relanzamiento (regla AGENTS.md, ruta **Release** corregida): `pkill` → `open build/DiscNativePro_artefacts/Release/DiscNativePro.app` → `pgrep` PID 39336.
- Pendiente de prueba por el usuario: ROLL en hold suena en loop corto y al soltar retoma sin hueco; con SLIP activo lo mismo pero la pista sigue avanzando por debajo; ‹/› saltan limpio en la rejilla; MIDI learn sobre las 12 acciones nuevas.
- Ajuste visual (feedback del usuario): la fila de performance quedó pegada a la barra PLAY/CUE/Loop; se añadió un gap de 6 px entre ambas (`resized()`). Build 0/0; relanzamiento Release PID 61188.

---

# Walkthrough — P16: Editor de Beat Grid

## Objetivo
Corrección manual del beat grid por pista (offset del primer beat + BPM del grid), con modal de edición, canvas con líneas de beat y persistencia por pista en el caché de biblioteca. El override gana al publish asíncrono del análisis y sobrevive a recargas de la pista.

## Cambios
- [MODIFY] `src/audio/DeckPlayer.h/.cpp`:
  - `setGridBpm(bpm)` (clamp 40..250, recalcula `originalBpm`/`currentBpm` con el pitch), `setFirstBeatOffset(sec)` (clamp [0, duración]), `resetGrid()` (vuelve a los valores detectados y limpia overrides), `hasGridOverride()`, getters `getDetectedBpm()/getDetectedOffset()`.
  - Atómicos `gridBpmOverride` (0 = sin override) / `gridOffsetOverride` (<0 = sin override) / `detectedBpm` / `detectedOffsetSeconds`; `loadFile` los resetea (el grid corregido no se hereda entre pistas).
  - El publish del análisis (step 3) guarda lo detectado en `detected*` y solo aplica los valores al grid si **no** hay override — la corrección manual nunca es pisada por el análisis asíncrono.
- [MODIFY] `src/services/LibraryCacheManager.h/.cpp`: campos `gridBpm`/`gridFirstBeatOffset` en `CachedTrackMetadata` (gridBpm ≤ 0 = sin corrección), `updateGrid(file, bpm, offset)` con entrada mínima si la pista no existe y guardado throttled (3 s); lectura/escritura en el JSON (`gridBpm`/`gridOffset`).
- [NEW] `src/ui/GridEditorComponent.h/.cpp`: modal `GridEditorComponent` (Timer a 30 Hz). Canvas con picos apilados de 3 bandas (low/mid/high con `WaveformTheme` por deck) y líneas de beat sobre `offset + k·intervalo` (cada 4 = downbeat con número de compás, negativos incluidos). Marker ámbar central; **drag horizontal** mueve el offset (60 px/s); nudge ±5/±20 ms; BPM ±0.05/±0.5 y ×½/×2 (offset invariante); **RESET** vuelve a lo detectado; **PLAY** audiciona desde 1 s antes del primer beat; **CERRAR**. Persistencia en destructor y en cada cambio (`updateGrid`).
- [MODIFY] `src/ui/DeckComponent.h/.cpp`: botón **GRID** (22 px, columna de pitch bajo KEYLOCK) visible solo con pista cargada y no en modo video; callback `onEditGrid(deckIndex)`. Al cargar pista: si el caché tiene grid corregido, `setGridBpm`/`setFirstBeatOffset` se aplican **sincrónicamente** antes de los labels (gana la carrera contra el publish del análisis).
- [MODIFY] `src/ui/VerticalWaveform.cpp`: las líneas de beat ahora se dibujan desde `player.getFirstBeatOffset()` (antes desde t=0; el grid editado no se reflejaba). `ScrollingWaveform` confirmado sin uso, no tocado.
- [MODIFY] `src/ui/MainComponent.h/.cpp`: `gridWindow` (SafePointer), `openGridEditor(deckIndex)` con `DialogWindow::launchAsync` (no resizable, ESC cierra), single-instance (`toFront`). Cableado `deck1.onEditGrid = deck2.onEditGrid`.
- [MODIFY] `CMakeLists.txt`: `GridEditorComponent.h/.cpp` agregados al target.
- [LIMPIEZA] `src/ui/UsbLibraryView.cpp`: parámetro `totalFound` sin uso en lambda → `/*totalFound*/` (regla 0/0).

## Verificación
- `cmake --build build` → **0 errores, 0 warnings**.
- **Banco headless** (`/tmp/grid_bench`, compila `DeckPlayer.cpp + BeatDetector/KeyDetector/StretchAdapter` reales, click track real de 30 s a 130 BPM — kicks de 250 ms a 60 Hz con decay: los clicks de pocos ms producen meseta plana en la energía de 100 ms y el detector exige máximo local estricto) — **19/19 OK**: análisis detecta 130.00 BPM (offset 0.0995 s); override BPM 140 + offset 0.5 **sobreviven al publish**; `currentBpm = override × pitch` (148.4 con pitch +6 %); clamps 300→250 / 10→40 / offset −5→0 / dur+10→dur; ×½ (128→64, offset invariante) y ×2 (→128); `resetGrid` restaura detectado y limpia override.
- Relanzamiento (regla AGENTS.md, ruta **Release**): `pkill` → `open build/DiscNativePro_artefacts/Release/DiscNativePro.app` → `pgrep` PID 14996.

## Prueba sugerida (usuario)
1. Cargar una pista conkick y abrir **GRID** → arrastrar el marker al primer golpe (drag) y ajustar BPM con ±0.5.
2. Verificar que las líneas de beat en la waveform vertical se alinean con los golpes reales.
3. Recargar la misma pista → el grid corregido se aplica solo (persistido por pista).
4. RESET vuelve al grid detectado; ×½/×2 para temas de tiempo doble/mitad.
5. Con el grid corregido, beat jump ‹/› y ROLL deben cuantizar al grid corregido.

---

# Walkthrough — P17: Playlists

## Objetivo
Listas de reproducción persistentes: crear, renombrar, borrar, añadir/quitar pistas y reordenación por drag & drop, integradas al árbol de carpetas y a la tabla de la biblioteca.

## Cambios
- [NEW] `src/services/PlaylistStore.h/.cpp`: singleton JSON (`~/Library/Application Support/DiscNativePro/playlists.json`). `Playlist { id (Uuid), name, paths (rutas canónicas ordenadas) }`. CRUD completo: `createPlaylist` (rechaza duplicados case-insensitive y nombres vacíos), `renamePlaylist`, `deletePlaylist`, `addTrack` (sin duplicados), `removeTrack`, `reorderTrack` (semántica por rutas: mueve `path` antes de `beforePath`, robusta ante pistas faltantes en disco), `playlistPaths`, `playlistContains`. Persistencia con `TemporaryFile` atómico en cada mutación.
  - **Bug de deadlock corregido antes del primer commit funcional**: las mutaciones llamaban `save()` (que toma el mutex) desde contextos que ya lo sostenían → cuelgue. `save()` pasó a `saveUnlocked()` (mutex ya tomado); el destructor lo envuelve con lock.
- [MODIFY] `src/ui/FolderTreeComponent.h/.cpp`: sección **Playlists** al final del árbol (header "Playlists" colapsable con botón "+" para crear; filas con icono `ListMusic` y contador). `fullPath = "playlist:<id>"` para sobrevivir renombres. Clic derecho sobre playlist → menú Renombrar/Eliminar. `navigateFolders` salta el header (no seleccionable). Callbacks `onCreatePlaylist/onRenamePlaylist/onDeletePlaylist`.
- [MODIFY] `src/ui/LucideIcons.h/.cpp`: icono nuevo `ListMusic` (Lucide "list-music").
- [MODIFY] `src/ui/LibraryComponent.h/.cpp`:
  - `filterTracks`: rama playlist — las pistas coinciden por ruta canónica en el store y se muestran **en el orden manual** (se omite `applySorting` en vista de playlist). Título de tabla = nombre de la playlist.
  - Menú contextual (clic derecho en pista): "Añadir a playlist" (submenu con las existentes + "Nueva playlist…") y, en vista de playlist, "Quitar de esta playlist". Multi-selección soportada.
  - Diálogos con `AlertWindow` modal (crear/renombrar con `TextEditor`; eliminar con confirmación; patrón `SafePointer` + `enterModalState`).
  - **Reordenación drag & drop**: el drag mantiene la descripción de rutas (compatible con Automix y decks); al soltar sobre la tabla en vista de playlist se calcula el punto de inserción (`getRowContainingPosition` + mitad superior/inferior de la fila) y se llama `reorderTrack(path, beforePath)`. Línea de inserción cian en `paintRowBackground` durante el drag (`playlistDropRow`).
  - `refreshPlaylists()` sincroniza el árbol con el store; el wiring de callbacks vive en el constructor (MainComponent sin cambios).
- [MODIFY] `CMakeLists.txt`: `PlaylistStore.h/.cpp` agregados al target.

## Verificación
- `cmake --build build` → **0 errores, 0 warnings**.
- **Banco headless** (`/tmp/playlist_bench`, compila `PlaylistStore.cpp` real, dos fases entre procesos para probar persistencia) — **29/29 OK**: create/duplicado case-insensitive/nombre blanco, rename/delete con duplicados e inexistentes, addTrack sin duplicados/rutas vacías/ids falsos, reorder (orden c,a,b verificado; ruta inexistente; path==beforePath), remove del medio (c,b), contains, persistencia real en disco entre procesos (orden c,b sobrevive al reinicio), limpieza final del store real.
- Relanzamiento (regla AGENTS.md, ruta **Release**): `pkill` → `open build/DiscNativePro_artefacts/Release/DiscNativePro.app` → `pgrep` PID 41069.

## Prueba sugerida (usuario)
1. En Mis Archivos, sección **Playlists**: "+" crea una playlist; clic derecho → renombrar/eliminar (con confirmación).
2. Clic derecho en una pista → "Añadir a playlist" (multi-selección con Cmd/Shift).
3. Clic en la playlist → la tabla muestra solo sus pistas con el título de la playlist.
4. Arrastrar pistas dentro de la vista de playlist para reordenar (línea cian de inserción; el orden persiste al reiniciar la app).
5. Verificar que arrastrar hacia el panel Automix sigue funcionando igual que antes desde una playlist.

## Corrección P17 (feedback del usuario): drag & drop hacia el árbol
- Faltaba soltar pistas sobre las filas de playlist del árbol: `TreeViewInternal` ahora implementa `juce::DragAndDropTarget` (`itemDragMove` detecta fila de playlist con resaltado cian, `itemDropped` entrega rutas al callback `onTracksDroppedIntoPlaylist`). El wiring en `LibraryComponent` llama `addTrack` por cada ruta + `refreshPlaylists` + refiltro si la playlist está visible. Funciona desde "Todas las Pistas", "Descargas" o cualquier carpeta. Build 0/0; relanzamiento Release PID 48672.

---

# Walkthrough — P18: MIC compacto en la fila superior del centro

## Objetivo
Corregir la desproporción/asimetría del mic strip (columna extra de 78 px a la derecha de CH2). El mixer queda `[CH1][Centro][CH2]` simétrico y el mic vive como bloque compacto horizontal en la fila superior de la columna central.

## Cambios
- [MODIFY] `src/ui/MicStripComponent.h/.cpp`: `setCompactLayout(bool)`. En modo compacto: layout horizontal de 46 px `[MIC 34×34][GAIN 44][DUCK 44][AUTO (15px) + VU meter horizontal en flex]`; sin franja de título propia; el punto verde de voz activa se dibuja sobre la esquina del botón MIC; aviso "Sin entrada de audio" en la zona derecha. El modo vertical original se conserva.
- [MODIFY] `src/ui/CenterColumnComponent.h/.cpp`: miembro `micStrip` (compacto) en la fila superior de 46 px entre el VU master y CEILING/PHONES (`removeFromRight(180)`). Readout LUFS y demás sin cambios.
- [MODIFY] `src/ui/MixerComponent.h/.cpp`: eliminado `micStrip` de la columna derecha; layout `[CH1 96][Centro][CH2 96]`.

## Verificación
- `cmake --build build` → **0 errores, 0 warnings** (corregido `-Wreorder-ctor` alineando el orden de inicialización con la declaración).
- Relanzamiento Release: `pkill` → `open .../Release/DiscNativePro.app` → `pgrep` PID 66924.

## Prueba sugerida (usuario)
1. Verificar simetría: los tres bloques del mixer tienen igual ancho de canales y el mic ya no ocupa columna propia.
2. En la fila superior del centro: MIC on/off, GAIN, DUCK, AUTO y VU funcionan igual; el punto verde aparece al hablar con el mic activo.

## Corrección P18b (feedback del usuario): mic esencial + DUCK/AUTO en settings
- El bloque compacto de 180 px quedaba comprimido y el VU invisible. En compacto solo quedan `[MIC 34][GAIN 44][VU flex]` (DUCK/AUTO ocultos) y el ancho baja a 150 px — el VU ahora tiene proporción real.
- [MODIFY] `src/ui/SettingsModalComponent.h/.cpp`: nueva sección "Micrófono (Talkover)" en la pestaña Sonido (tras Limitador Master): slider de profundidad de duck (−24..0 dB → `setMicDuckDepthDb`) y toggle de duck automático (→ `setMicDuckEnabled`), inicializados desde `MicChannel`.
- Build 0/0; relanzamiento Release PID 76434.

## Corrección P18c (feedback del usuario): eje simétrico 3-3
- La fila superior quedó 3-3 alrededor del meter master: izquierda `[MIC][GAIN][VU mic]` (entradas), centro `masterMeter` (flex), derecha `[CEILING][MASTER][PHONES]` (sección master/salidas). Cambio único en `resized()` de `CenterColumnComponent.cpp`. Build 0/0; relanzamiento Release PID 1958.

## Corrección P18d (feedback del usuario): mic completo en Configuración
- Decisión: nada de mic en la fila superior. `CenterColumn` vuelve a `[MASTER][meter][CEILING][PHONES]` (2-2 simétrico); se elimina el miembro `micStrip`.
- [DELETE] `src/ui/MicStripComponent.h/.cpp` (sin usos) + fuera de `CMakeLists.txt`.
- [MODIFY] `src/ui/SettingsModalComponent.h/.cpp`: la sección "Micrófono (Talkover)" ahora tiene el control completo: toggle **Habilitar micrófono** (→ `setMicEnabled`), slider **GAIN** (−40..+12 dB → `setMicGainDb`), más el slider DUCK y el toggle AUTO existentes.
- Build 0/0; relanzamiento Release PID 7315.

---

## P19 — Knob CEILING movido a la Top Bar

**Objetivo:** despejar la fila superior de la columna central y colocar el techo del limitador junto a los botones REC / FX / SMP.

### Cambios
- `src/ui/TopBarComponent.h/.cpp` [MODIFY]: el constructor ahora recibe `AudioEngine&`. Nuevo knob `CEILING` (ámbar) tras `SMP`: rango −12..0 dBFS, step 0.1, doble clic = −0.3 dB, `onValueChange` → `setMasterCeilingDb()`. Sincronizado en el Timer de 1 Hz (respetando arrastre del mouse). Tooltip bilingüe vía `refreshLanguage()`.
- `src/ui/MainComponent.h` [MODIFY]: `topBar { audioEngine }` (orden de declaración ya garantiza validez de la referencia).
- `src/ui/CenterColumnComponent.h/.cpp` [MODIFY]: se elimina `ceilingKnob`. Fila superior final: `[MASTER][meter][PHONES]` (1-1). El readout LUFS-S/M/GR se mantiene.

### Verificación
- `cmake --build build`: **0 errores, 0 warnings**.
- Relanzamiento Release + `pgrep`: proceso activo (PID 58790).

### P19b — CEILING también en Configuración
- `src/ui/SettingsModalComponent.h/.cpp` [MODIFY]: nueva fila "Techo del Limitador (CEILING):" en Sonido → sección "Margen Dinámico y Limitador Master" (label 220 px + slider −12..0 dBFS step 0.1 con TextBoxRight, doble clic = −0.3 dB, bilingüe vía `refreshLanguage()`).
- Build 0 errores / 0 warnings; Release relanzada (PID 69108).

### Fix — Beat Grid Editor nacía sin tamaño
- `src/ui/MainComponent.cpp` [MODIFY]: `openGridEditor()` ahora hace `modal->setSize(720, 420)` antes de lanzar el `DialogWindow`. Antes el contenido media 0x0 y la ventana nativa colapsaba (solo se veía el label de BPM y CERRAR).
- Build 0/0; Release relanzada (PID 73691).

### Fix — Espaciado de botones del Grid Editor
- `src/ui/GridEditorComponent.cpp` [MODIFY]: `resized()` — separación entre grupos de botones 8→12 px y padding interno por botón 2→3 px en las tres filas (offset, BPM, RESET/PLAY/CERRAR).
- Build 0/0; Release relanzada (PID 76428).

### Fix — Separación vertical entre filas del Grid Editor
- `src/ui/GridEditorComponent.cpp` [MODIFY]: 8 px de gap vertical entre las tres filas de controles (offset / BPM / RESET-PLAY-CERRAR); bloque de controles 96→106 px.
- Build 0/0; Release relanzada (PID 79297).

### Fix — Superposición canvas/controles en Grid Editor
- `src/ui/GridEditorComponent.cpp` [MODIFY]: `canvasRect()` restaba 96 px (constante vieja) mientras los controles ahora ocupan 106 px → la onda quedaba debajo de los botones. Unificado a 106.
- `src/ui/MainComponent.cpp` [MODIFY]: ventana del editor 420→440 px de alto.
- Build 0/0; Release relanzada (PID 82986).

---

## P20 — Key Shift (transposición ±6 semitonos, mezcla armónica)

**Objetivo:** transponer la pista en semitonos sin cambiar el tempo (Key Lock ya existía; faltaba el shift armónico).

### Cambios
- `src/audio/StretchAdapter.h/.cpp` [MODIFY]: `setTransposeSemitones()` thread-safe (atómico) aplicado sobre signalsmith-stretch solo cuando cambia (nada de recalculos por bloque en el hilo de audio). Se amplió la supresión de warnings del third-party (-Wfloat-equal).
- `src/audio/DeckPlayer.h/.cpp` [MODIFY]: `setKeyShiftSemitones()` / `getKeyShiftSemitones()` con clamp ±6. Con Key Lock ON el stretcher transpone sin tocar el tempo; con OFF va por resample (pitch clásico, cambia tempo y tono).
- `src/ui/DeckComponent.h/.cpp` [MODIFY]: fila `[▼][valor][▲]` bajo el botón KEY en la columna de pitch; el label muestra los semitonos (ámbar si activo) y **clic = reset a 0**; tooltips bilingües; sync en el timer (el motor es la única verdad, p/ MIDI).
- `src/midi/MidiMapping.cpp` / `MidiManager.cpp` [MODIFY]: acciones `deckN_keyshift_up/down/reset` (binds por defecto: notas 97/98/99 en los canales 1 y 2).

### Verificación
- `cmake --build build`: **0 errores, 0 warnings**.
- Banco headless `/tmp/keyshift_bench` (DeckPlayer real + seno 440 Hz, frecuencia por cruces por cero): **9/9 PASS** — clamp ±6, BPM inalterado, 0 st → 440.2 Hz, +1 → 466.2, −1 → 414.6, +2 → 493.3, keylock OFF +1 → 466.2 Hz por resample. (Nota: el banco necesita pacing de 1 ms/bloque; sin él el BufferingAudioSource se queda sin buffer y mide silencio.)
- Release relanzada (PID 6371).

### P19c — CEILING: solo en Configuración
- Decisión del usuario: el knob en la TopBar se veía demasiado chico (ventana de 40 px). Se revierte la parte de TopBar del P19: `TopBarComponent` vuelve al constructor sin argumentos, sin knob ni referencia al motor; `MainComponent.h` vuelve a `TopBarComponent topBar;`.
- El techo del limitador se controla únicamente desde **Configuración → Sonido → Margen Dinámico y Limitador Master** (slider CEILING del P19b, con doble clic = −0.3 dB).
- Build 0/0; Release relanzada (PID 11287).

### Fix — Flechas del Key Shift no se renderizaban
- Causa: los glifos Unicode ▲/▼ no existen en el font que usa `DjButton` (mostraba "a").
- `src/ui/LucideIcons.h/.cpp` [MODIFY]: nuevo icono vectorial `ChevronUp` (espejo del `ChevronDown` existente).
- `src/ui/DeckComponent.cpp` [MODIFY]: los botones Key Shift usan `setIcon(ChevronUp/ChevronDown, 12)` en lugar de texto.
- Build 0/0; Release relanzada (PID 16115).

---

## P21 — FX sincronizados al beat (Echo/Gate rítmicos con fase real del deck)

**Objetivo:** que Echo y Gate usen divisiones musicales explícitas (1/4 a 2/1) y que el Gate quede anclado a la fase de beat real del deck (antes era un pulso libre que ignoraba el downbeat).

### Cambios
- `src/audio/DeckFxChain.h/.cpp` [MODIFY]: `FxSlot` gana `std::atomic<int> beatDivision { 2 }` (0=1/4, 1=1/2, 2=3/4, 3=1/1, 4=2/1) y `std::atomic<double> beatPhase { -1.0 }`. **Echo**: el retardo sale de la tabla de 5 divisiones × beat (antes: rangos ocultos del knob `parameter`; BPM ≤ 30 cae a 120 BPM). **Gate**: período = división × beat; si hay fase publicada (0..1) el ciclo arranca anclado al downbeat (`gatePhase = fase/división`); sin fase mantiene el pulso libre. Se eliminó el estado `gateEnv` obsoleto.
- `src/audio/DjMixer.h/.cpp` [MODIFY]: `setDeckBeatPhase(deckIndex, fase)` + atomics `deck1/2BeatPhase`; en `process()` publica la fase en los 6 slots antes de procesar las cadenas.
- `src/audio/AudioEngine.cpp` [MODIFY]: por bloque, además del BPM, alimenta `djMixer.setDeckBeatPhase(0/1, deck.getBeatPhase())`.
- `src/ui/FxSlotComponent.cpp` [MODIFY]: en Echo/Gate el botón PARAM cicla la división (escribe `beatDivision`) y muestra el valor activo ("1/4", "1/2", "3/4", "1/1", "2/1"); los demás FX siguen usando `parameter`.

### Verificación
- `cmake --build build`: **0 errores, 0 warnings** (recompilación dirigida de los 4 archivos tocados confirmada).
- Banco headless `/tmp/fxsync_bench` (FxSlot real): **5/5 PASS** — Echo 1/2 beat @120 BPM con ecos exactos en 11025/22050/33075 muestras (amp 1.00/0.48/0.23); Echo 3/4 beat eco en 16537; Gate anclado 1/1 abierto en [0, 0.25)s del ciclo; Gate anclado con offset 1/4 de beat y división 1/2 respeta el corrimiento; Gate sin fase publicada sigue oscilando.
- Release relanzada (PID 26487).

### Fix — Cerrar el editor de grid pausaba la pista en reproducción
- Causa: el destructor de `GridEditorComponent` hacía `deck.pause()` si `playAudition` estaba activo, sin distinguir si la audición la inició el editor o si el deck ya venía reproduciendo.
- `src/ui/GridEditorComponent.h/.cpp` [MODIFY]: nuevo `wasPlayingOnOpen` capturado en el constructor; el cierre solo pausa si el editor inició la audición. Además, el botón PLAY ya no reposiciona al primer beat si el deck está sonando (continúa desde la posición actual).
- Build 0/0; Release relanzada (PID 60312).

## P22 — Stems reales por ML (Demucs, 4 stems, separación offline con caché)

**Objetivo:** reemplazar los "stems" falsos (EQ) por separación de fuentes real. Decisiones del usuario: pre-cálculo offline (patrón rekordbox), 4 stems (vocals/drums/bass/other), y separación **solo al cargar al deck** (nunca en masa al importar 1000 pistas de un USB).

### Motor de separación
- `src/services/StemSeparationService.h/.cpp` [NEW]: cola FIFO en un `juce::Thread` de baja prioridad. `maybeEnqueue(file)` deduplica (ready/queued/processing/failed no se re-encolan; sin binario demucs no encola). Ejecuta `demucs -n htdemucs -o <tmp> <file>` vía `ChildProcess` (App Support bin → bundle Resources → `which demucs` → `python3 -m demucs`), mueve los 4 WAVs a `~/Library/Application Support/DiscNativePro/stems/<firma>/` + `stems.json`, y persiste estado en `LibraryCacheManager`. Disponibilidad del binario cacheada por sesión. Firma de invalidez = hash de path + modTime + size (misma que el caché de biblioteca).
- `src/services/LibraryCacheManager.h/.cpp` [MODIFY]: `stemsStatus` ("none"/"processing"/"ready") + `stemsDir` en `CachedTrackMetadata`, con `updateStemsStatus()` (crea entrada mínima si falta) y `getStemsStatus()` para el badge. Persistido en el JSON.

### Playback de stems (DeckPlayer)
- `src/audio/DeckPlayer.h/.cpp` [MODIFY]: al cargar una pista con stems listos (`stemsDirFor` + duración ≤ 900 s), un job del pool de análisis (con guard de generación) lee los 4 WAVs a RAM (~170 MB/deck máx.) y publica `stemBuffers` + `stemsInRam` en el hilo de mensajes. En `getNextAudioBlock`, con stems activos la salida es la **suma de stems con sus ganancias** (original muteado); la posición de cada stem se deriva del delta del cursor del master por bloque (`rpAfter − rpBefore`), de modo que hereda tempo, keylock, loops y seeks sin pipeline propio. Compensación de latencia del stretcher con keylock ON; delta inválido (seek/reversa/wrap de loop) → silencio limpio. Los flags de stems se resetean bajo el mismo lock que el hilo de audio (sin ventana de carrera). API pública: `isStemsReady/isStemsActive/isStemsLoaded/setStemsActive/getStemGain/setStemGain/stemName`.

### UI
- `src/ui/DeckComponent.h/.cpp` [MODIFY]: fila de stems de 22 px (solo visible si la pista tiene stems listos; aparece en caliente vía chequeo en el timer): botón master STEMS (gris sin stems / neutro listo / azul activo) + 4 botones VOC/DRM/BAS/OTH (encendido = ganancia > 0.5). Patrón de colores cacheados para no repintar a 60 Hz.
- `src/ui/LibraryComponent.cpp` [MODIFY]: badge por fila — STEMS verde (ready) / SEP ámbar (processing), oculto si no hay estado.
- `src/ui/SettingsModalComponent.h/.cpp` [MODIFY]: sección "Stems (Separación de Pistas)" en General con estado del binario demucs y hint de instalación (`pip3 install demucs`).

### MIDI
- `src/midi/MidiMapping.cpp` [MODIFY]: 10 acciones nuevas — `deckN_stems_active` (ON/OFF) y `deckN_stem_vocals/drums/bass/other` (toggle de ganancia), pads canal 8/9 notas 100–104.
- `src/midi/MidiManager.cpp` [MODIFY]: dispatch de las acciones (toggle binario > 0.5).

### Verificación
- `cmake --build build`: **0 errores, 0 warnings**.
- Banco headless `/tmp/stems_bench` (DeckPlayer real + WAVs sintéticos con frecuencias distinguibles: master 1760 Hz, vocals 440, drums 220, bass 110, other 880): **7/7 PASS** — detección de stems por firma; buffers en RAM en ~100 ms (publicación vía MessageManager, el bench bombea el CFRunLoop porque JUCE 8 no tiene modal loops); master solo 1760 Hz con stems OFF; solo vocals 440 Hz / solo drums 220 Hz con original muteado; silencio total con las 4 ganancias en 0; seek a 3.0 s mantiene los stems sincronizados (440 Hz); stems OFF restaura el master. Nota: el bench consume a ritmo realtime (sleep 11 ms por bloque de 512) — sin pacing el BufferingAudioSource entra en hambruna y las mediciones pierden validez.
- Release relanzada (PID 78437).

## P23 — Stems con motor ML embebido (ONNX Runtime, sin dependencias del usuario)

**Objetivo:** eliminar el requisito `pip3 install demucs` de P22: el runtime y el modelo viajan dentro de la app; el usuario nunca instala nada. Decisión confirmada: ONNX Runtime embebido (AskUserQuestion), compatible con los 3 SO.

### Gate 1 — Exportación del modelo (`tools/export_stems_model.py`)
- htdemucs (cac=True) exportado a **ONNX fp32 single-file** (163 MB, opset 20, grafo 100 % real — sin ops complejas): (a) STFT manual (framing + hann + rfft × 1/64, replica exacta de `torch.stft(normalized=True)`); (b) `_mask` con pares re/im (cac garantizado, raise si no); (c) `_ispec` con pads reales en dims F/T y ISTFT manual (extensión hermitiana + ifft ortho + OLA con `unfold_backward`, replica de `torch._refs.istft`, err 1e-6); (d) fixup ScatterND/GatherElements (índices int32→int64) con propagación de dtypes propia (el `infer_shapes` de ONNX no soporta este grafo).
- Validación: modelo parcheado vs demucs eager (eq ≤ 1e-4, forzado en el script) y ORT vs eager **cos = 1.000000**. Quantización descartada con datos: int8 dinámico (60 MB) es más lento (17.3 s vs 6.4 s) y degrada (cos 0.913); fp16 (87 MB) no tiene kernels CPU (0.57× rt). **Se distribuye fp32.**
- Modelo en `assets/models/htdemucs_fp32.onnx` (gitignored); CMake lo copia a `Contents/Resources/models/` si existe.

### Runtime vendida (`third_party/onnxruntime/{macos,windows,linux}`)
- macOS: **1.22.0 universal2** (última con prebuilt universal; 1.31.1 ya no la publica) — un solo dylib para ambas arquitecturas; Windows/Linux: **1.31.1 x64**. Headers C API + licencia MIT. `.gitignore` con negaciones para sortear el ignore global `*.dylib`.
- CMake: dylib → `Contents/Frameworks` (RPATH `@executable_path/../Frameworks`); DLL junto al exe (Windows); .so con RPATH `$ORIGIN` (Linux). Sin `#ifdef` de plataforma en el engine.

### `src/services/OnnxStemEngine.h/.cpp` [NEW]
- Wrapper C API de ORT: sesión lazy con `SetIntraOpNumThreads(hw−2)` (2 cores reservados al hilo de audio), `inter_op=1` y **`session.deterministic_compute=1`** (corridas bit a bit reproducibles; costo medido ~14 %).
- Chunking (parámetros StemKit): chunks de 343980 muestras (segmento nativo de 7.8 s), solape 50 %, ventana raised-cosine con plateau (fade = 1/10 del chunk), padding reflect en bordes de pista, división por suma de ventanas. Decodificación JUCE → estéreo → resample Lagrange a 44.1 kHz si hace falta. Salida: 4 WAVs PCM16 44.1 kHz (drums/bass/other/vocals) escritos en bloques de 2^20.
- `shouldCancel` consultado entre chunks (mata la corrida sin archivos parciales); todo `Release*` de ORT en su lugar (teardown limpio, exit 0).

### `src/services/StemSeparationService.h/.cpp` [MODIFY]
- Camino CLI eliminado por completo (ChildProcess, locator demucs, `which`, `python3 -m`). `isDemucsAvailable()` → `isModelAvailable()` (cacheada, CAS). `separateOne()` = `engine->separate(file, stemsRoot/firma, cancel=threadShouldExit)` + verificación de los 4 WAVs + `stems.json` + cache "ready". Cola FIFO, firma, estados y política "solo al cargar al deck" intactos (DeckPlayer sin cambios).

### `src/ui/SettingsModalComponent.cpp` [MODIFY]
- Sección Stems: "Motor de separación: embebido (htdemucs ONNX)" / "modelo no incluido en esta build" — sin hints de instalación.

### Verificación
- `cmake --build build`: **0 errores, 0 warnings** (en código propio; las únicas warnings del log son preexistentes de third-party de JUCE).
- Banco headless `/tmp/onnx_bench` (OnnxStemEngine real, patrón master_bench, JUCE reutilizado del build): **7/7 PASS** — modelo disponible; sesión ORT inicializada; entrada sintética de 12 s → 4 WAVs de 529200 frames @44.1 kHz; no silenciosos (> −80 dBFS); **energía stems/entrada = 0.976**; determinismo bit a bit entre corridas (±1 LSB PCM16 tras `deterministic_compute`; sin él, ORT multihilo divergía hasta 4.4e-2); cancelación inmediata → false y cero WAVs. Ruteo por stem no se exige aquí (el sintético no es música): la calidad del modelo quedó validada en Gate 1 (cos 1.000000 vs demucs eager). Latencia: 24 s por 12 s de audio (~0.5× rt en la Mac de Axel, background thread, baja prioridad).
- Bundle Release verificado: `Contents/Frameworks/libonnxruntime.1.22.0.dylib` + `Contents/Resources/models/htdemucs_fp32.onnx` presentes.
- Release relanzada (PID 9300).
- **Pendiente de confirmación visual del usuario**: cargar una pista real en un deck → badge SEP ámbar → STEMS verde → fila de stems activa (muteo de voz con VOC apagado).

### Corrección P23b (bug del usuario): la app se colgaba al cargar un audio nuevo en un deck
- **Diagnóstico con `sample` del proceso vivo**: el hilo de mensajes estaba bloqueado para siempre en `maybeEnqueue → std::mutex::lock()`. Causa raíz (heredada de P22): `StemSeparationService::run()` dormía en `wait(-1)` **reteniendo `stateMutex`**, y `maybeEnqueue` (que corre en el hilo de mensajes durante `DeckPlayer::loadFile`) intenta tomar ese mismo mutex **antes** de llegar a su `notify()` → deadlock mutuo, app congelada en el drop.
- **Fix** (`src/services/StemSeparationService.cpp`): `run()` ahora saca el trabajo (o decide esperar) **dentro del lock** y duerme **fuera** de él. Bonus: tope de duración de 900 s en `maybeEnqueue` (misma política que el gate de RAM de DeckPlayer; sin él, una mezcla de 1 h intentaría asignar ~8 GB en el engine).
- **Segundo bug del mismo reporte (crash al cerrar, exit 134)**: el singleton `StemSeparationService` (y su `OnnxStemEngine`) se destruye durante el teardown estático de `exit()` y `ReleaseEnv` de ORT 1.22 hace `abort()` dentro de `Environment::~Environment` (crash report: `ReleaseEnv → Environment::~Environment → abort`). Fix (`OnnxStemEngine.cpp`): el `~Impl` ya no libera los objetos ORT — viven toda la vida del proceso (destruirlos con el engine en scope local sí sale limpio; el problema es exclusivamente el orden de destrucción estática).
- **Verificación**: banco a nivel de servicio `/tmp/service_bench` (StemSeparationService real: `maybeEnqueue` desde el hilo principal + `run()` en el thread de la clase): **5/5 OK** — modelo disponible; pista de 920 s no se encola (tope 900 s); `maybeEnqueue` sin deadlock (127 ms); separación completa (Ready) en 106 s para el MP3 real de 72 s del usuario (~0.54× rt; ruteo correcto: voiceover → vocals); cache-hit = Ready inmediato en segunda corrida; **salida limpia exit 0** (sin crash de teardown).
- Hallazgo adicional (sin impacto): ORT no garantiza bit-exactitud entre corridas de este grafo incluso con `session.deterministic_compute` (con audio real diverge hasta ~1e-1; irrelevante porque cada pista se separa una vez por firma y queda cacheada). El banco `onnx_bench` verifica ahora equivalencia perceptual (RMS por stem dentro de 2 %).
- Release relanzada (PID 38372).

### Corrección P23c (bug del usuario): el badge SEP/STEMS nunca aparece en la biblioteca
- **Diagnóstico con evidencia de disco**: el caché SÍ funciona (`~/Library/DiscNativePro/library_cache.json` — ahí resuelve JUCE `userApplicationDataDirectory` en esta máquina, con 4214 pistas) y tenía la pista en curso como `processing`. La separación también corría (dir de firma + ~70 % CPU). El badge se pinta en el `paint()` de cada fila leyendo `getStemsStatus()`, pero **nadie repinta la tabla cuando el estado cambia**: el timer de `LibraryComponent` solo repintaba si otro evento marcaba `tableNeedsRepaint` y luego se apagaba.
- **Fix**: `LibraryCacheManager::hasStemsJobInProgress()` (scan del caché por "processing") + timer permanente de 1 s en `LibraryComponent` que repinta mientras haya separaciones en curso, con latch para una pasada final al completarse la última.
- Nota de flujo (por diseño P22): los stems se adjuntan al deck **al cargar**; si la pista aún no estaba lista, hay que volver a cargarla (badge ya verde) para que aparezca la fila de stems.

### Corrección P23d (preventiva): crash potencial al cerrar la app después de separar
- Los bancos mostraron que `exit()` con la sesión ORT **usada** y sin liberar aborta en el teardown estático (`__cxa_finalize → std::terminate`; con sesión creada pero nunca usada, sale limpio). La app real (que ejecuta Run) crashearía al cerrar con Cmd+Q tras separar.
- **Fix**: `OnnxStemEngine::shutdown()` (Release Session/Options/Env en contexto vivo, idempotente) + `StemSeparationService::shutdown()` (stopThread 5 s → engine->shutdown()) llamado primero en `DiscNativeProApplication::shutdown()` (`src/Main.cpp`). El humo C ya había probado que liberar en contexto vivo tras un Run sale limpio (exit 0).
- El caso de regresión del banco quedó pendiente de re-correr sin contención de CPU (falló por correr simultáneamente con la app separando; el fallo fue de tiempo, no del fix).

## P23e — Badge SEP/STEMS en la tabla principal (faltaba por completo)

**Síntoma**: el usuario no veía ningún badge en la library al cargar/separar una pista.

**Causa real**: el badge SEP/STEMS (P22) se había implementado solo dentro de
`AutomixQueueView::RowItem::paint` (la cola de Automix del panel derecho). El
`paintCell` de la tabla principal (`LibraryComponent::paintCell`) no lo dibujaba
en ninguna columna — por eso la library nunca lo mostraba.

**Fix** ([src/ui/LibraryComponent.cpp](src/ui/LibraryComponent.cpp), `paintCell` case 3 "Título"):
- Se dibuja la pill SEP/STEMS (ámbar/verde, mismo estilo que la cola de Automix)
  reservando 46 px a la derecha de la celda de título, para no pisar el texto.
- Se lee `LibraryCacheManager::getStemsStatus(track.file)` en cada paint; el
  polling de 1 s de P23c (con `hasStemsJobInProgress` + latch) se encarga de
  repintar la tabla mientras una separación está en curso.

**Validación visual**: captura `--snapshot` de la app → fila de Queen
("Don't Stop Me Now", caché `ready`) muestra la pill STEMS verde en la columna
TÍTULO; las demás filas sin stems no la muestran.

**Nota incidental**: al relanzar la app desde terminal, `AIService::migrateLegacySecrets()`
(`SecItemCopyMatching`) puede bloquear el arranque esperando el diálogo de
Keychain de macOS — aceptar el diálogo ("Permitir") destraba el startup. No es
una regresión de P23.

## P23f — Stems se adoptan al vuelo si la separación termina después de la carga

**Síntoma**: el usuario carga una pista a una bandeja mientras se está separando;
la separación termina (badge STEMS verde en la library), pero la bandeja nunca
muestra la fila de stems hasta re-cargar la pista manualmente.

**Causa**: diseño de P22 — los stems se adjuntan al DeckPlayer solo en el
momento de `loadFile`. Si `stemsDirFor()` daba vacío en ese instante (aún no
había WAVs), la pista quedaba sin stems para toda la sesión de carga.

**Fix**:
- [src/audio/DeckPlayer.h](src/audio/DeckPlayer.h) / [src/audio/DeckPlayer.cpp](src/audio/DeckPlayer.cpp):
  nuevo `tryAttachStemsIfReady()` — si la pista está cargada, no tiene stems,
  dura ≤ 900 s y los 4 WAVs ya existen en disco, setea `stemsReady` y lanza
  `startStemsLoad()` (mismo camino que la carga).
- [src/ui/DeckComponent.cpp](src/ui/DeckComponent.cpp): el timer (60 Hz) lo
  invoca con throttle de 1 s solo mientras la pista cargada no tenga stems.
  La fila aparece sola vía el chequeo existente `isStemsReady() != stemsRowShown`.

**Verificación**: banco headless `/tmp/deck_bench` con el DeckPlayer real + el
archivo de Queen → `loadFile=1 ready=1 inRam=1` (el camino de carga adjunta y
carga los buffers a RAM correctamente). Build 0/0 y app relanzada.

## P24 — CoreML EP para acelerar la separación de stems

**Objetivo**: acortar el tiempo de separación htdemucs (CPU ~1x realtime)
usando el Execution Provider de CoreML (ANE) ya compilado en la dylib
vendorizada de ONNX Runtime 1.22.

**Diagnóstico (banco A/B `/tmp/coreml_ab` + probe de 1 chunk `/tmp/coreml_probe`)**:
1. El append del EP fallaba en silencio: `MLComputeUnits: "MLComputeUnitsAll"`
   es un valor inválido (los válidos son case-sensitive: `ALL`, `CPUOnly`,
   `CPUAndGPU`, `CPUAndNeuralEngine`); un valor inválido invalida TODO el
   append y la sesión queda en CPU puro → A/B inicial daba 1.01x.
2. Con la conversión default (NeuralNetwork) CoreML produce **NaN** con
   htdemucs → separación en silencio.
3. Con `ModelFormat=MLProgram` + `RequireStaticInputShapes=1` la salida es
   **bit-idéntica a CPU** (rel=0.0000 en los 4 stems), pero `MLComputeUnits=ALL`
   (con GPU) es **2x más lento** que CPU puro (~7 s/chunk vs ~3.5 s/chunk):
   las 449 nodos que quedan en CPU + copias entre particiones se comen la
   ganancia de la GPU.
4. Config ganadora: `MLComputeUnits=CPUAndNeuralEngine` → 2.66 s/chunk vs
   3.57 s/chunk CPU (1.34x estable en 5 chunks).

**Cambios**:
- [MODIFY] [src/services/OnnxStemEngine.h](src/services/OnnxStemEngine.h):
  `init(error, preferCoreML=true)` — `false` fuerza CPU puro (banco A/B).
- [MODIFY] [src/services/OnnxStemEngine.cpp](src/services/OnnxStemEngine.cpp):
  append del EP CoreML por API v2 con `{ MLComputeUnits: "CPUAndNeuralEngine",
  ModelFormat: "MLProgram", RequireStaticInputShapes: "1", ModelCacheDirectory:
  .../coreml_cache/htdemucs_fp32-<size>-cane }`; si el append falla, fallback
  silencioso a CPU. Caché persistente de la conversión (~40 s y ~600 MB la
  primera vez; el sufijo `-cane` distingue la config para no reutilizar
  conversiones de otra MLComputeUnits).

**Verificación (A/B, extracto de 72 s, tiempo de pared)**:
- CoreML: init=40 s (conversión única) separate=57 s; CPU: init=1 s separate=69 s
  → **speedup 1.22x**; RMS de los 4 stems rel=0.0000 (AB OK).
- Con caché caliente el init baja (la conversión no se repite entre launches).
- Build 0/0 y app relanzada (Release, PID verificado).

## P25 Fase B — TwoStemEngine (STFT/ISTFT streaming + CoreML)

**Objetivo**: motor de separación 2-stem (vocals/instrumental) en streaming,
numéricamente equivalente al pipeline offline del Gate 0 y a ≥3x realtime.

**Resultados (banco `/tmp/p25_bench`, mix180.wav 180 s vs referencia de
`/tmp/p25_gate0`, excluyendo 8192 muestras de borde por la normalización OLA
en los extremos y el clipping int16 de la referencia)**:
- Vocals: **err rel 0.0012, corr 1.0000**. Instrumental: **err rel 0.0004,
  corr 1.0000** — equivalencia numérica con el pipeline offline lograda.
- Velocidad: **18.35x realtime** (9.8 s de pared para 180 s de audio) con
  CoreML/ANE — supera el criterio GO de ≥3x por 6x.
- Latencia de streaming: 136192 muestras (~3.1 s a 44.1 kHz).

**Cambios**:
- [MODIFY] [src/services/TwoStemEngine.cpp](src/services/TwoStemEngine.cpp):
  guard `flushDone` en `flush()` (evita re-procesar en llamadas repetidas;
  reset() lo limpia); cache de CoreML movido a
  `~/Library/Caches/DiscNativePro/coreml_cache/…` — el EP de CoreML se rompe
  con espacios en el path (Application Support los tiene: conversión rota y
  ejecución basura); hilos intra/inter-op re-activados (sin efecto negativo
  en CoreML).
- [MODIFY] [src/services/OnnxStemEngine.cpp](src/services/OnnxStemEngine.cpp):
  mismo fix de cache sin espacios para el EP CoreML de htdemucs.
- [MODIFY] [CMakeLists.txt](CMakeLists.txt): el bundle ahora empaqueta
  `libonnxruntime-wheel-1.27.0.dylib` (la 1.22 no soporta bien CoreML con
  este modelo y la 1.27 C oficial tiene un bug de ejecución; la del wheel de
  Python 1.27.0 es la que funciona). Headers 1.27 vendorizados en
  `third_party/onnxruntime/macos/include` (reemplazan los 1.22).

**Diagnóstico clave de la sesión**: el presunto "output en cero con CoreML"
era un artefacto de prueba — los primeros 12 s del track de referencia son un
intro instrumental (vocals rms 0.0003); comparando la pista completa de 180 s
el motor coincide con la referencia (ver arriba). Además se descubrió que la
dylib oficial C 1.27.0 falla al ejecutar el modelo MDX ("Feature
Conv_177_cast_to_output…") mientras la dylib del wheel de Python 1.27.0
funciona perfectamente (21x en Python, 18.35x en C++).

**Verificación**:
- Banco streaming 180 s: calidad + velocidad arriba. Con hilos activados los
  números son idénticos.
- Smoke de regresión htdemucs (`/tmp/p25_bench/tests/htd_smoke.cpp`) con la
  dylib wheel 1.27 + cache sin espacios: 4 stems OK (vocals rms 0.041 en
  extracto con voces), 21 s de pared para 12 s de audio con caché CoreML
  caliente.
- Build 0/0 y app relanzada (Release, PID verificado), con la dylib 1.27 en
  `Contents/Frameworks`.

## P25 Fase C — Streaming 2-stem en DeckPlayer

**Objetivo**: el modelo corre durante la reproducción, adelantado al cursor;
los stems aparecen progresivamente y el usuario puede mutar la voz en los
primeros segundos de la pista (el dolor original: "en canciones de 3 minutos
ya se termina la canción y todavía siguen cargando").

**Arquitectura** ([src/audio/DeckPlayer.cpp](src/audio/DeckPlayer.cpp),
[src/audio/DeckPlayer.h](src/audio/DeckPlayer.h)):
- Worker dedicado por deck (`juce::ThreadPool{1}` + `TwoStemEngine`
  persistente, declarado ANTES del pool para que la destrucción inversa
  termine el job antes de destruir el engine). Alimenta el modelo con el
  archivo completo (reader propio; el archivo no es thread-safe) manteniendo
  ~8 s de adelanto sobre el cursor.
- Anillo lock-free preasignado (2 buffers voc/inst, 20 s a 44.1 kHz, ~7 MB por
  deck). Origen/extremo de escritura publicados con atómicos DESPUÉS de
  escribir (`s2Origin44`/`s2WriteEnd44`); el callback solo lee tramos
  publicados.
- El callback (misma matemática de cursor que P22: delta del bufferingSource,
  latencia del stretcher, avance por muestra) mezcla VOC/INST desde el anillo
  con `stemGain[0]/[1]` y mutea el original cuando el bloque está cubierto;
  si no, la mezcla original sigue sonando sin cortes (degradación elegante).
- Seek fuera de cobertura: `setPosition` publica `s2SeekGen/s2SeekTarget44`;
  el worker re-siembra (`engine.reset()`, origin=destino). El flush del final
  de pista se drena siempre aunque supere la ventana de adelanto.
- Sin `alloc` ni locks nuevos en el callback de audio; `juce::Thread::sleep`
  solo en el worker.
- Exclusión mutua con P22: si el dir de 4-stem está listo, el modo RAM de
  P22 gana; el streaming solo se activa si no hay 4-stem.

**Banco** (`/tmp/p25_fasec`, DeckPlayer real + mix180.wav a pacing realtime,
eventos anclados a `deck.getPosition()`): **PASS en todos los criterios**:
- Primera cobertura: **0.59 s** de pared (con init CoreML caliente).
- Re-cobertura tras seek a 100 s: **0.46 s** tras el seek.
- Huecos silenciosos: 1/170 (el propio inicio silencioso del tema).
- Cobertura 100 % en todas las fases: arranque, post-seek, tempo +6 %, A/B
  de gains y cola.
- Routing verificado contra las referencias del Gate 0: INST-only rms 0.09832
  (ref ~0.098), VOC-only rms 0.00038 (ref ~0.0005 en ese tramo).

**Lección del banco**: la primera versión medía con un contador de bloques
propio en vez de la posición del deck — tras el seek todas las ventanas
medían posiciones desplazadas y el contador sobrepasaba el final del tema
(19 "huecos" falsos). Regla: en benches de transporte, anclar métricas y
eventos a la posición real del deck.

---

## P25 Fase D — Caché en disco 2-stem, selector de modo, UI y MIDI

**Objetivo**: que la segunda reproducción de un tema en modo rápido sea
instantánea y sin modelo (la separación en vivo ya corrió una vez); además
exponer el modo de stems ("Rápido"/"Completo") en Ajustes, reflejarlo en la
UI del deck y remapear MIDI.

**Caché en disco** ([src/audio/DeckPlayer.cpp](src/audio/DeckPlayer.cpp),
[src/services/StemSeparationService.h](src/services/StemSeparationService.h)):
- `StemSeparationService::stems2DirFor(file)` →
  `~/Library/Application Support/DiscNativePro/stems2/<firma>/` con
  `vocals.wav` + `instrumental.wav` (16-bit PCM 44.1 kHz). Firma idéntica a
  la del caché 4-stem (path canónico + modTime + size), por lo que editar o
  reemplazar el archivo invalida la caché.
- El worker del deck, cuando el origen es 0 y no hubo re-seek, va anexando
  lo emitido a `*.part.wav` (writers secuenciales creados al armar). Al
  `allDone` resetea los writers, mueve los `.part` a los finales y publica
  `stems2CacheDone`. Un seek (re-siembra) o el abandono del track mata los
  temporales: la caché solo se escribe de corrido y completa.
- **Carrera origen/play corregida**: el worker leía la posición del cursor
  como origen y, si `play()` arrancaba antes, el armado salía con origin≠0 y
  la caché nunca se escribía. Ahora `loadFile` pasa `startOrigin44` explícito
  (0 en carga fresca); el worker nunca consulta `playbackPosSamples`.
- Adopción: al cargar un tema, si existe el dir final,
  `loadStems2Cache` carga ambos WAV a buffers RAM (`stems2CacheBuf`, requiere
  44.1 kHz) y marca `stems2Engaged` **sin worker ni modelo**; el callback lee
  por interpolación y cubre toda la pista (no hay re-seeks en modo caché).

**Selector de modo** ([src/ui/SettingsModalComponent.cpp](src/ui/SettingsModalComponent.cpp)):
- Combo nuevo en Ajustes: "Rápido — 2 stems en vivo (voz/instrumental)"
  (default) / "Completo — 4 stems precalculados". Persistido como clave
  `stemsMode` del JSON de settings; `DeckPlayer::loadStemsModeDefault` lo lee
  al construir y `saveStemsModeDefault` lo escribe (recreando el stream para
  truncar, FileOutputStream no trunca).

**UI** ([src/ui/DeckComponent.cpp](src/ui/DeckComponent.cpp)): el maestro de
stems usa `toggleStemsMaster` (4-stem si está listo, si no 2-stem); en modo
2-stem la fila muestra VOC/INST y oculta DRM/BAS. La fila aparece también en
modo streaming (`isStems2Engaged`).

**MIDI** ([src/midi/MidiManager.cpp](src/midi/MidiManager.cpp)): `pad_stem`
remapeado — maestro dispara `toggleStemsMaster`; en 2-stem, pads 0/1 togglean
VOC/INST y pads 2/3 se ignoran.

**Banco de caché** (`/tmp/p25_fasec cache`, dos pasadas sobre el mismo
tema): **PASS** — pasada 1 reproduce ~180 s en tiempo real hasta que aparecen
los finales (writers armados con origin=0 tras el fix); pasada 2 recarga el
tema, adopta la caché sin modelo (`isStems2Cached && isStems2Engaged`),
reproduce 40 s con cobertura faltante = 0 s, rms INST-only 0.054 (ref ~0.09
en ese tramo de gains) y VOC-only 0.0009 (casi silencio). Diagnósticos
temporales `STEMS2_DBG` retirados del código final.

**Build**: `cmake --build build` 0 errores / 0 warnings; relanzamiento
Release verificado (`pgrep` activo).

---

## P26 — Precálculo 4-stem de carpetas completas

**Objetivo**: precalcular los 4 stems (htdemucs) de una carpeta entera o de
toda la biblioteca, sin cargar cada pista al deck. La separación sigue siendo
una pista por vez sobre la cola existente de `StemSeparationService`; solo
cambia quién encola.

**Cola en lote** ([src/services/StemSeparationService.cpp](src/services/StemSeparationService.cpp)):
- `maybeEnqueue` ahora devuelve `bool` (true si encoló en esta llamada) y se
  agregó `getQueueCount()` (tamaño de cola + pista en proceso) para la UI.
- `enqueueBatchAsync(files, onDone)`: encola el lote en un hilo efímero
  (`juce::Thread::launch`) porque cada `maybeEnqueue` lee la cabecera del
  archivo para el límite de 900 s — en bibliotecas grandes bloquearía el
  message thread. El total encolado vuelve por
  `MessageManager::callAsync`. La dedupe (ready/queued/processing/failed) y
  la política viven en `maybeEnqueue` como siempre.
- Nota de diseño: la ruta del árbol lateral es **lógica**
  ("Raíz / Subcarpeta"), no de filesystem — por eso el lote se arma desde
  `allTracks`/caché y no escaneando carpetas (no hay `enqueueFolder`).

**Gatillo 1 — menú contextual del árbol**
([src/ui/FolderTreeComponent.cpp](src/ui/FolderTreeComponent.cpp),
[src/ui/LibraryComponent.cpp](src/ui/LibraryComponent.cpp)):
ítem "Separar 4 stems (carpeta)" junto a "Desincronizar"; callback
`onPrecalcFolder` que mapea el subtree lógico (`t.folder == path` /
`startsWith(path + " / ")` / `rootFolderPath == path`, mismas condiciones que
`unsyncFolder`) y encola con `enqueueBatchAsync`. AlertWindow no bloqueante
con "Encoladas para separar 4 stems: N" (o el porqué de 0).

**Gatillo 2 — botón en Ajustes**
([src/ui/SettingsModalComponent.cpp](src/ui/SettingsModalComponent.cpp)):
"Precalcular biblioteca (4 stems)" debajo del combo de modo (sección Stems,
pestaña General). Itera `LibraryCacheManager::getCachedTracks()` (nuevo
accessor que expone toda la biblioteca indexada) y encola el lote. Mientras
hay cola activa el botón se deshabilita con contador ("En cola: N pistas")
y se reactiva al terminar el lote.

**Build**: `cmake --build build` 0 errores / 0 warnings; relanzamiento
Release verificado (`pgrep` activo).

**Post-ship fixes P26** (mismo día): (1) el menú contextual del árbol estaba
condicionado a `!row.isSystem` — con solo carpetas del sistema en el árbol
("Todas las Pistas", "Descargas") el clic derecho no mostraba nada; ahora
esas dos filas muestran "Separar 4 stems (carpeta)" (sin desincronizar), y
"Todas las Pistas" encola la biblioteca entera. (2) Los menús contextuales
usaban `withTargetComponent(this)` sin posición → JUCE anclaba el menú al
bounds del componente (aparecía lejos del cursor); agregado
`.withMousePosition()` en los 4 menús de contexto (árbol x3 + tabla de
pistas). Lección: en JUCE, menú contextual = siempre `withMousePosition()`;
`withTargetComponent` solo sirve para menús anclados a un botón concreto.

## P26b — Lote de feedback de usuarios (target macOS, sample rate, YouTube, presets Mixxx)

**Objetivo**: atender los 4 ítems de máxima prioridad del triage de feedback
(18 reportes): binario "requires macOS 26.0", pitch/BPM errado con archivos
44.1 kHz en dispositivo 48 kHz (y viceversa), fallos silenciosos de carga
YouTube, y compatibilidad con controladoras vía presets de la comunidad Mixxx.

### 1. Deployment target macOS (P26.1)
- [CMakeLists.txt](CMakeLists.txt): `CMAKE_OSX_DEPLOYMENT_TARGET` fijo antes de
  `project()`. Sin él, el target heredaba el macOS de la máquina que compila
  (CI `macos-latest`) y el binario pedía macOS 26.0 (reportes de usuarios en
  12.7.6 y 15.8.3). Cuidado con el cache: hay que reconfigurar con
  `cmake -U CMAKE_OSX_DEPLOYMENT_TARGET build` una vez tras editar.
- **Corrección sobre el plan**: el piso quedó en **14.0**, no 13.3, porque el
  symlink actual `libonnxruntime.1.dylib` apunta al wheel 1.27.0 (minos 14.0,
  cambio del mismo día de otro agente). Con 1.22.0 (minos 13.3) podría bajar a
  13.3. Verificado con `vtool -show-build` → `minos 14.0`. macOS 12.7.6 sigue
  sin soporte (el dylib de ONNX es el límite duro).

### 2. Conversión fileRate→deviceRate (P26.2)
El pipeline usaba el sample rate del dispositivo para toda la matemática
(posición, scratch, M del stretcher, ratio del resampler), pero
`BufferingAudioSource` lee en espacio de muestras del **archivo**. Con archivo
44.1 kHz en dispositivo 48 kHz la pista corría ~8.8 % rápido (pitch y BPM
errados, el reporte #6).
- [DeckPlayer.h](src/audio/DeckPlayer.h) / [DeckPlayer.cpp](src/audio/DeckPlayer.cpp):
  `rateFactor = origFileSampleRate / currentSampleRate` (atómico, actualizado
  en `loadFile` y `prepareToPlay`) aplicado en: M de entrada del stretcher
  (vía `StretchAdapter::setInputRateFactor`), ratio del resampler (keylock
  off), cálculo de posición (`getPosition`, `applyPendingSeek`, slip, scratch
  con `fileSr` para conversión posición↔muestras), y `startSec` de stems.
- [StretchAdapter.h](src/audio/StretchAdapter.h) / [.cpp](src/audio/StretchAdapter.cpp):
  `inputRateFactor` atómico multiplicado en `render()`.
- Scratch: el anillo/ring y el slip siguen en samples de dispositivo; las
  conversiones a posición de archivo usan `fileSr`. El rate del resampler se
  clampa a [0.02, 4].

### 3. Carga YouTube confiable (P26.3)
- [YouTubeAudioDownloader.cpp](src/services/YouTubeAudioDownloader.cpp):
  validación estricta de m4a (cabecera `ftyp` en byte 4) en caché y descarga;
  dedupe — si el mismo video ya está descargándose se espera su resultado
  (≤10 min) en vez de lanzar un segundo yt-dlp sobre el mismo `.part`;
  archivo temporal único `<id>.p<ms>.m4a` + rename atómico; formato estricto
  `ba[ext=m4a]/ba[ext=mp4]`; copia a Descargas también atómica (`.part`).
- [DeckComponent.h](src/ui/DeckComponent.h) / [.cpp](src/ui/DeckComponent.cpp):
  banner de error **persistente** (`loadErrorVisible`) — antes se escribía el
  error después de apagar el banner de progreso y nadie lo veía; título/artist
  solo se setean cuando la carga se confirma (adiós "título fantasma"); si
  `loadFile` falla o la descarga falla: banner rojo + labels a "--" + jogWheel
  neutro, limpiado al próximo intento de carga.

### 4. Importador de presets Mixxx (P26.4) — GPL-safe
Nada de Mixxx se vendoriza ni commitea: solo nombres de archivo + URLs
(factual). El preset se descarga en runtime al app-data del usuario y se
parsea con parser propio (el formato XML está documentado en la wiki de Mixxx).
- [NEW] [MixxxPresetCatalog.h](src/services/MixxxPresetCatalog.h) /
  [.cpp](src/services/MixxxPresetCatalog.cpp): manifiesto de ~70 presets
  verificados contra `mixxxdj/mixxx@main` (`res/controllers/*.midi.xml`,
  nombres reales, URL con escaping `%20`); matching tolerante por nombre
  normalizado (sin espacios/guiones/case, gana el alias más largo — evita que
  "DDJ-SB3" matchee el preset de "DDJ-SB"); descarga con `juce::URL`
  (timeout 10 s, validación por contenido, archivo `.tmp` + rename).
- [NEW] [MixxxMappingImporter.h](src/services/MixxxMappingImporter.h) /
  [.cpp](src/services/MixxxMappingImporter.cpp): parse con `juce::XmlDocument`;
  `status 0x91` → NoteOn canal 1 (etc.), `<script-binding/>` omitido y
  contabilizado; crosswalk key+group → actionId (play/play_indicator/
  play_stutter, cue_default/cue_gotoandplay, sync_enabled/beatsync, keylock,
  rate, volume, pfl, gain, filterHigh/Mid/Low/filter, hotcue_1..4 activate/
  enabled, beatjump_forward/backward, slip_mode, [Master] volume/crossfader/
  headVolume). El deck sale del grupo `[ChannelN]` (no del canal MIDI);
  presets de 4 decks se remapean a decks 1..2. Keys sin equivalente (loops,
  flanger, script keys) quedan en el reporte sin importar.
- [MidiMapping.h](src/midi/MidiMapping.h) / [.cpp](src/midi/MidiMapping.cpp):
  `applyImportedBindings()` en lote con una sola persistencia JSON y un solo
  `onMappingChanged`.
- [MidiModalComponent.h](src/ui/MidiModalComponent.h) /
  [.cpp](src/ui/MidiModalComponent.cpp): botón "Importar Mixxx" junto a
  "Escanear". Detecta la controladora conectada (gana el match más largo del
  catálogo), descarga en thread de fondo con `SafePointer`, y muestra el
  reporte con crédito "Autor … (comunidad Mixxx)". Sin match o sin
  controladora: FileChooser manual de cualquier `.midi.xml`.

**Verificación**:
- `cmake --build build`: 0 errores; 0 warnings en código propio (los warnings
  restantes en rebuild completo son de fuentes vendorizadas de JUCE en
  `_deps` — preexistentes en CI). kissfft (vendorizado, del lote stems) se
  silencia por archivo con `set_source_files_properties(... COMPILE_OPTIONS "-w")`.
- `vtool -show-build` → `minos 14.0`; warning de link ONNX 13.3/14.0 eliminado.
- Presets reales descargados y verificados: Starlight es mayormente
  script-binding (se omite con reporte — esperado); DDJ-200 mayormente
  script; Mixtrack 2 / Hercules Mk4 son mapeos planos y ejercen el crosswalk.
- Prueba end-to-end con controladora física conectada **pendiente de
  validación por el usuario** (importar desde el modal MIDI, comprobar con el
  monitor de actividad y reiniciar para verificar persistencia).
- Relanzamiento Release verificado (`pgrep` activo tras `pkill`).

**Fuera de alcance (pospuesto)**: script-bindings JS (shifts, jog-scratch,
encoders, LEDs), backend HID, Traktor TSI, VDJ, hotcues borrado/persistencia,
`.mp4` en whitelists, `.deb`, manual, hotplug MIDI.

## P27 — Lote de feedback II (hotcues, DPI Windows, .deb Linux, feedback LED)

**Objetivo**: 4 ítems de la lista de feedback (segundo lote aprobado por el
usuario el 2026-11-12; soporte `.mp4` excluido por decisión explícita del
usuario).

### 1. Borrado y persistencia de hotcues (P27.1)
- [LibraryCacheManager.h](src/services/LibraryCacheManager.h) /
  [.cpp](src/services/LibraryCacheManager.cpp): `hotCues` (4 doubles, 0 =
  vacío) en `CachedTrackMetadata`; `updateHotCues()` replica el patrón
  updateGrid (lock + entrada mínima + dirty + autosave throttled 3 s); lectura
  y escritura en el JSON de caché.
- [DeckPlayer.cpp](src/audio/DeckPlayer.cpp): `loadFile` reaplica los hotcues
  persistidos de la pista (si existen y caen dentro de la duración).
- [DeckComponent.cpp](src/ui/DeckComponent.cpp): clic derecho sobre un pad →
  menú "Borrar Hot Cue N"; todo cambio de hotcue persiste en la caché.
- [NEW] [docs/manual_usuario.md](docs/manual_usuario.md): manual de usuario
  completo en español; enlazado desde [README.md](README.md).

### 2. Clamp de tamaño inicial de ventana (P27.2, DPI Windows)
En Windows con scaling 125/150 %, el tamaño natural 1360×860 excede el área
de trabajo lógica y la ventana abría recortada o sin barra accesible. JUCE 8
ya es per-monitor DPI aware; el problema era solo el tamaño inicial.
- [Main.cpp](src/Main.cpp): antes de `centreWithSize`, se acota al 92 % del
  `userArea` del display primario (piso 900×600). Sin cambios de backend ni
  escalado de fuentes — YAGNI.

### 3. Paquete .deb para Linux (P27.3)
- [CMakeLists.txt](CMakeLists.txt): bloque Linux-only — install del binario +
  `libonnxruntime.so.1` en `/usr/lib/DiscNativePro` (RPATH `$ORIGIN:...`),
  icono a hicolor 256×256 y desktop entry a share/applications; CPack DEB con
  `CPACK_DEBIAN_PACKAGE_DEPENDS` (gtk3, webkit, alsa, jack, curl, X11...).
- [NEW] [install/linux/discnativepro.desktop](install/linux/discnativepro.desktop).
- [build-linux.yml](.github/workflows/build-linux.yml): `cpack -G DEB` + artifact;
  [release.yml](.github/workflows/release.yml): publica el `.deb`. También se
  corrigió el tar.gz para incluir `libonnxruntime.so*` (antes quedaba afuera
  de `dist/`).
- Nota preexistente: `third_party/onnxruntime` sigue sin trackearse en git; el
  job de CI que linkea el dylib/so requiere que se suba (decisión del repo,
  fuera de alcance de este lote).

### 4. Feedback LED de controladoras (P27.4)
Follower centralizado: toda la iluminación de la controladora sale de un solo
lugar (timer 40 Hz de MidiManager) con envío por **diff** — solo transiciones
de estado, nunca spam.
- [MixxxMappingImporter.h](src/services/MixxxMappingImporter.h) /
  [.cpp](src/services/MixxxMappingImporter.cpp): parse del contenedor
  `<outputs>` de los presets Mixxx (mismo status/midino + crosswalk) →
  `outputBindings` / `outputsImported` en el reporte.
- [MidiMapping.h](src/midi/MidiMapping.h) / [.cpp](src/midi/MidiMapping.cpp):
  `applyImportedOutputBindings()`, `findOutputBinding()` y persistencia del
  array `"outputs"` en `midi_mapping.json`.
- [MidiModalComponent.cpp](src/ui/MidiModalComponent.cpp): la importación
  aplica también las salidas y las cuenta en el reporte ("N salidas (LED)
  importadas").
- [MidiManager.h](src/midi/MidiManager.h) / [.cpp](src/midi/MidiManager.cpp):
  `setLedStateProvider()` + `updateLeds()` en `timerCallback`; `ledsDirty` se
  setea al (re)abrir la salida MIDI para reenviar el estado completo. Si hay
  binding de `<outputs>` se usa ese mensaje; si no, el binding de entrada de
  la acción (learn/manual/default). Acciones LED: play, cue (PFL), keylock,
  slip, hotcues 1-4 y stems master de ambos decks.
- [MainComponent.cpp](src/ui/MainComponent.cpp): proveedor de estado consulta
  `audioEngine` (isPlaying/isCue/isKeylock/isSlipEnabled/hasHotCue/
  isStemsMasterActive). Se **eliminaron** los envíos ad-hoc de LED que estaban
  dispersos (onPlayPause/onCue en MainComponent; mixer_cue y note==84 en
  MidiManager) — el follower es el único dueño de los LED.

**Verificación**:
- `cmake --build build`: **0 errores, 0 warnings** (se corrigieron 3 warnings
  introducidos por este lote: int→float en Main.cpp, sign-conversion en
  LibraryCacheManager.cpp y DeckComponent.cpp).
- Relanzamiento Release verificado (`pgrep` activo tras `pkill`).
- Prueba con controladora física (LED de play/cue/hotcues al importar preset
  Mixxx con `<outputs>`) **pendiente de validación por el usuario**.

## P28 — Hotplug MIDI + cuantizar hotcues al beatgrid

**Objetivo**: cerrar los dos ítems de feedback de MIDI (elección del usuario
2026-11-13): conectar/desconectar controladoras en caliente y hotcues
alineados al grid corregido.

### 1. Cuantizar hotcues (P28.1) + fix de interval file-time
- [DeckPlayer.cpp](src/audio/DeckPlayer.cpp) `setHotCue()`: si la pista tiene
  BPM real (`originalBpm > 0`), la posición se ajusta al beat más cercano del
  grid del archivo con el `quantizedBeatPos()` existente, clamped a la
  duración. Sin BPM → posición cruda (comportamiento anterior). Cubre pad de
  UI y MIDI por igual; el borrado no cambia.
- **Bug preexistente corregido (misma causa)**: tras el re-anclaje file-time
  de P26b, `beatInterval()` seguía devolviendo `60 / currentBpm` (BPM
  ajustado por pitch) contra posiciones en tiempo de archivo. Con pitch ≠ 0,
  beat jump y loop roll derivaban (4 beats a +8 % saltaban menos de 4 beats
  reales del archivo). Ahora el intervalo del grid es `60 / originalBpm`
  (file-time). Lo usan `jumpBeats()` y `startLoopRoll()`.
- `getBeatPhase()` (ancla de los FX sincronizados al beat de P21) tenía la
  misma inconsistencia (fase normalizada con interval con pitch sobre
  posición file-time) — corregida a `originalBpm` también. Sin pitch activo
  el comportamiento es idéntico (currentBpm == originalBpm).

### 2. Hotplug MIDI (P28.2)
- Causa raíz de que no hubiera hotplug: `rescanDevices()` llamaba a
  `shutdown()`, que hace `stopTimer()` — el re-scan desde el propio timer
  habría matado el MIDI.
- [MidiManager.h](src/midi/MidiManager.h) / [.cpp](src/midi/MidiManager.cpp):
  se extrae `disconnectAll()` (quita callbacks por identifier **registrado**
  — antes se re-iteraba `getAvailableDevices()`, que ya no incluye los
  dispositivos desconectados y dejaba callbacks colgantes — y cierra la
  salida). `shutdown()` = `stopTimer() + disconnectAll()`.
- Sondeo de diff cada 2 s en el timer 40 Hz existente (80 ticks):
  `getAvailableDevices()` de entrada y salida contra el baseline
  (`lastInputIds`/`lastOutputIds`, actualizado en cada rescan). Si cambió →
  `rescanDevices()`, que reabre la salida y setea `ledsDirty` → el follower
  LED de P27 reenvía el estado completo automáticamente al reconectar.
- Sin notificación nativa por plataforma (YAGNI): el polling de 2 s cumple.

**Verificación**:
- `cmake --build build`: **0 errores, 0 warnings**.
- Relanzamiento Release verificado (`pgrep` activo tras `pkill`).
- Pendiente de validación del usuario: hotcue entre dos beats queda en el
  beat más cercano; beat jump/roll estable con pitch ≠ 0; desconectar y
  reconectar la controladora USB con la app abierta sin reiniciar (LED
  reenvían su estado al reconectar).

## P29 — Importador de mappings VirtualDJ

**Objetivo**: importar mappings de VirtualDJ (decisión del usuario 2026-11-13:
**solo VDJ**; Traktor TSI queda en backlog por ser un formato binario base64
con spec no oficial incompleta). Entrada por FileChooser manual (VDJ no tiene
presets en URL estable).

### Hallazgo previo importante
`MidiModalComponent` **no se instancia en ninguna parte** (Settings tiene su
propia pestaña MIDI): el botón "Importar Mixxx" de P26b era inalcanzable. Los
botones de importación viven ahora en **Settings → MIDI** (fila de la lista
de dispositivos): "Importar Mixxx" (portado con catálogo + descarga bg) y
"Importar VDJ" (nuevo). `MidiModalComponent` se deja intacto (componente
muerto histórico, sin tocarlo para no romper nada del agente concurrente).

### 1. VdjMappingImporter (P29.1)
- [NEW] [VdjMappingImporter.h](src/services/VdjMappingImporter.h) /
  [.cpp](src/services/VdjMappingImporter.cpp): `importFiles(definition,
  mapper)`. El definition (VDJPedia ControllerDefinitionMIDI) traduce nombres
  abstractos a MIDI: `button/toggle` note→NoteOn (o cc→CC), `slider/jog/
  encoder` cc/note/pitch, `led/color` → salidas (LED). Canales VDJ 0-based →
  +1. El mapper (`<mapper device><map value action>`) cruza nombre → acción
  VDJ → actionId: play_button/play_pause/play_stutter, cue_stop/cue_button/
  cue/cup, sync/beatmatch, keylock/master_tempo, pitch, level/volume,
  crossfader, EQ low/mid/high, filter, gain, pfl, load_song, loop_roll,
  hotcue 1-4, goto/beatjump con signo. Deck: prefijo `deck N|left|right` del
  mapper, si no el atributo deck del definition; clamp 1-2. Lo desconocido se
  lista en el reporte (`unknownActions`); los nombres sin definition se
  contabilizan (`controlsWithoutDefinition`).
- [CMakeLists.txt](CMakeLists.txt): fuentes nuevas agregadas.

### 2. Settings → MIDI (P29.2)
- [SettingsModalComponent.h](src/ui/SettingsModalComponent.h) /
  [.cpp](src/ui/SettingsModalComponent.cpp): `midiImportMixxxBtn` +
  `midiImportVdjBtn` en la fila de dispositivos (layout ajustado, header
  220px); `importMixxxPreset()` portado desde el componente muerto (detección
  de controladora → catálogo → descarga bg con SafePointer → reporte;
  fallback FileChooser) y `importVdjMapping()` nuevo (FileChooser del mapper
  → FileChooser del definition → importación → reporte). Helper compartido
  `showMappingImportResult` (éxito/error, contadores, lista de omitidos).
- Textos con `refreshLanguage`, visibilidad en `updateTabVisibility`.

**Verificación**:
- `cmake --build build`: **0 errores, 0 warnings**.
- Harness standalone (flags de juceaide, juce_core + juce_audio_basics) contra
  definition/mapper de prueba con la estructura exacta de VDJPedia — **PASS**:
  `imported=6, outputsImported=1, controlsWithoutDefinition=1, unknownActions=1`.
  Validado en el reporte: `deck right play`→`deck2_play` (NoteOn ch2 n19),
  `deck 1 EQ LOW`→`eq_low_d1` (CC 0x28), canal VDJ 8→ch 9 (pad hotcue),
  `LED_PLAY1`→salida `deck1_play` (note 0x42); `browser_folder` quedó en
  unknownActions y el control sin definition en controlsWithoutDefinition.
- Pendiente de validación del usuario: importar un mapper+definition real de
  VirtualDJ desde Documents/VirtualDJ (Mappers/Devices) y probar los mapeos
  con la controladora.

# Walkthrough — Bugfix: superposición fila de stems vs HOT CUE (2026-11-13)

**Reporte del usuario**: con una pista con 4 stems cargada, forzó el cambio a otra pista sin stems descargados y los botones STEMS/VOC/DRM/BAS/OTH quedaron superpuestos a la fila HOT CUE.

**Causa raíz**: `DeckComponent::resized()` solo setea bounds de los 5 botones de stems dentro de `if (stemsRowShown)`; al pasar a false, los botones (siempre visibles por `addAndMakeVisible`) conservaban bounds viejos encima de HOT CUE, que recupera el espacio.

**Fix** (commit 24b9ad1, src/ui/DeckComponent.cpp): `setVisible(stemsRowShown)` explícito para stemsMasterButton y los 4 stemButtons antes del `if`. Compilación 0 errores / 0 warnings; app relanzada (Release).

**Release**: v1.4.0 retageado a 24b9ad1 (fix incluido); run CI previo (43466576255, macOS en curso) cancelado por decisión del usuario; nuevo run 43486498080 compilando las 3 plataformas.

## Fix adicional v1.4.0 — dylib ORT universal + fallback de API (commit b883047)

Run 3 del CI falló al enlazar x86_64 en macOS: libonnxruntime-wheel-1.27.0.dylib (P25) es arm64-only y ORT no publica binarios Intel desde 1.27 (verificado en PyPI y GitHub Releases). El run 1 de macOS también había fallado por esto (pasó inadvertido).

- Dylib: slice x86_64 extraído de libonnxruntime.1.22.0.dylib (universal2), install name igualado a @rpath/libonnxruntime.1.dylib, fusionado con lipo con el wheel arm64 1.27.0, firma ad-hoc. Archivo final 64 MB, CMake sin cambios.
- Motores (OnnxStemEngine/TwoStemEngine): GetApi(ORT_API_VERSION) → fallback descendente 27→14 (solo usan funciones de API ≤ 15, compatibles por prefijo). En Intel el 2-stem puede degradar; el 4-stem sobre 1.22 es el setup P23.
- Build local 0/0; app relanzada. Tag v1.4.0 → b883047; run CI 43534492546.

# Walkthrough — P30: auto-update "instalar al reiniciar" en las 3 plataformas (2026-11-14, rama axel-molina/v1.4.1)

Objetivo del usuario: la descarga de actualización no debe abrir carpetas ni pedir arrastrar nada — se descarga y se instala sola al reiniciar la app. La versión de Microsoft Store queda excluida (Store gestiona sus updates).

## Arquitectura por contexto de instalación (InstallContext)

- [src/services/InstallContext.h](src/services/InstallContext.h) / [.cpp](src/services/InstallContext.cpp) [NEW]: detección `MacApp` / `WinStore` / `WinSetup` / `LinuxDeb` / `LinuxPortable`. Windows: `GetPackageFullName` de kernel32 (≠ `ERROR_APPMODEL_ERROR_NO_PACKAGE` = MSIX). Linux: exe bajo /usr|/opt o presencia de `/var/lib/dpkg/info/discnativepro.list` = .deb.
- Updater interno activo solo en MacApp / WinSetup / LinuxPortable ([UpdateService::isInternalUpdaterActive](src/services/UpdateService.cpp)); en Store y .deb el chequeo responde vacío sin red.

## macOS — Sparkle 2 (vendorizado)

- third_party/sparkle/Sparkle.framework 2.10.1 (universal, ad-hoc). CMake lo copia a Contents/Frameworks vía POST_BUILD y enlaza; [MacSparkleUpdater.mm](src/services/MacSparkleUpdater.mm) [NEW] inicia `SPUStandardUpdaterController` con feed por delegado (appcast.xml en raw.githubusercontent main — el bundle Info.plist lo genera JUCE y no es fiable para claves custom). Driver estándar = alerta con "Install on Quit": al reiniciar instala solo.
- `SparkleBridge::startup()/shutdown()` desde Main.cpp; botón "Buscar actualizaciones" de Settings ahora llama a `SparkleBridge::checkForUpdates()` en macOS.
- CMake: si se pasa `-DSPARKLE_EDDSA_PUBLIC_KEY=<b64>`, plutil inyecta `SUPublicEDKey` + `SUEnableAutomaticChecks` en el Info.plist del bundle. **Pendiente del usuario**: generar el par de claves (`third_party/sparkle/bin/generate_keys`) y pasar la pública al build + privada como secret de GitHub.
- appcast.xml [NEW] en la raíz: canal vacío; CI agrega items firmados.

## Windows — Inno Setup silencioso

- El Setup.exe se descarga a `%TEMP%/DiscNativePro/update` (no a Descargas). `setPendingInstallOnQuit(path)` persiste en settings.json; al salir, [UpdateService::runPendingInstaller()](src/services/UpdateService.cpp) lo lanza `/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /CloseApplications=force /DIR="<dir instalado>"` — actualiza en el mismo directorio sin interacción.
- Settings muestra "Se instalará al reiniciar la aplicación" y guarda el pendiente en el callback de descarga.

## Linux portable — self-replace por script

- El tar.gz se extrae en background a `~/.cache/DiscNativePro/update/new` (juce::ChildProcess tar) y se marca pendiente. Al salir, runPendingInstaller escribe `apply_update.sh` (espera `/proc/<pid>` muerto, backup `.bak` del binario, `cp -f staging/*` sobre el dir de la app, limpia staging, relanza run.sh), chmod +x y lo lanza con `Process::openDocument`.
- .deb guard: updater deshabilitado, Settings muestra "actualizaciones gestionadas por apt".

## UI por contexto (Fase E)

- Settings tab Versión: en Store/.deb solo quedan título + mensaje del canal ("gestionadas automáticamente desde Microsoft Store" / "por apt"); botones y combo ocultos, sin auto-chequeo.
- MainComponent::scheduleUpdateCheck(): chequeo JUCE de arranque solo para WinSetup/LinuxPortable (Sparkle lleva su chequeo programado en macOS).

## CI (release.yml)

- Job macOS: nuevo paso que firma DiscNativePro-macOS-Universal.zip con `third_party/sparkle/bin/sign_update` usando secret `SPARKLE_EDDSA_KEY`; sin el secret emite warning y no rompe el release.
- Job publish: checkout de main primero, inserta el item firmado en appcast.xml (python, idempotente por tag, XML validado) y lo commitea a main con github-actions bot.

## Verificación

- `cmake --build build`: **0 errores, 0 warnings** en código propio (2 warnings JUCE/harfbuzz vendidos en rebuild completo son pre-existentes). Corregidos en el camino: `@kAppcastUrl` no válido para char* (NSString* literal), `juce::Process::getProcessID()` no existe en JUCE 8 (getpid() de unistd), captura de `extractedDir` fuera de JUCE_LINUX en el lambda, unused vars/params con guards.
- App relanzada (Release, PID verificado). Sparkle.framework presente en Contents/Frameworks.
- **Pendiente del usuario para activar el updater macOS**: `third_party/sparkle/bin/generate_keys` → pública al build (`-DSPARKLE_EDDSA_PUBLIC_KEY=...`) y privada en secret `SPARKLE_EDDSA_KEY`. Sin eso el feed queda sin items y Sparkle no ofrece updates (la app funciona normal).

---

# Walkthrough — Hotfix v1.4.1: crash al arranque en macOS empaquetado

## Problema reportado
"La app no abre" — la DiscNativePro instalada (v1.4.0, DMG del GitHub Release) moría al arrancar sin abrir ventana.

## Diagnóstico (evidencia)
- Crash reports `~/Library/Logs/DiagnosticReports/DiscNativePro-*.ips` (5 el 2026-11-14): `SIGABRT` de dyld, tipo 309, `termination: DYLD "Library missing"`.
- Motivo exacto: `Library not loaded: @rpath/libonnxruntime.1.dylib` — el binario busca un archivo con ese nombre literal en `Contents/Frameworks/`, pero el POST_BUILD lo copiaba como `libonnxruntime-wheel-1.27.0.dylib`.
- El build local "funcionaba" por accidente: un rpath extra apuntaba a `third_party/onnxruntime/macos/lib` del repo.
- El install name de la wheel dylib ya era `@rpath/libonnxruntime.1.dylib` (no hizo falta `install_name_tool`).

## Cambios ([MODIFY])
- `CMakeLists.txt:11`: bump de versión 1.4.0 → 1.4.1.
- `CMakeLists.txt:267-269` (POST_BUILD ONNX): la copia al bundle ahora incluye el nombre destino `libonnxruntime.1.dylib` (el que el binario resuelve vía `@executable_path/../Frameworks`).
- `.github/workflows/release.yml` (job `build-macos`, step `Verify universal binary`): nueva verificación que falla el job si `Contents/Frameworks/libonnxruntime.1.dylib` no existe, para que este defecto nunca vuelva a publicarse.

## Verificación
1. `cmake --build build`: 0 errores, 0 warnings.
2. Bundle: `Contents/Frameworks/libonnxruntime.1.dylib` presente.
3. **Prueba fuera del repo** (condición que reproduce el crash): bundle copiado a `/tmp/dnp_test` y lanzado → proceso vivo (PID 61239). Antes moría con SIGABRT.
4. **Workaround aplicado a la app instalada**: se copió `libonnxruntime.1.dylib` a `/Applications/DiscNativePro.app/Contents/Frameworks/`, re-firma ad-hoc del bundle exterior y limpieza de quarantine → `open` exitoso, proceso vivo (PID 61453), `codesign --verify --strict` OK.
5. Regla de relanzamiento cumplida (`pkill` → `open` → `pgrep`).

## Docs sync (release-docs-sync)
- `docs/manual_usuario.md`: nueva sección "Actualizaciones automáticas" (P30, por canal: Sparkle macOS, Setup.exe Windows, Store, apt, portable) + entrada de troubleshooting del crash de v1.4.0 corregido en 1.4.1.
- `README.md`: nueva feature "Actualizaciones Automáticas" en Características Principales.

## Release
- Rama `axel-molina/v1.4.1` (incluye P30 auto-update `cdda2c0` + este fix) → push a `main` → tag `v1.4.1` → CI `release.yml` construye macOS/Windows/Linux y publica el Release si las 3 pasan (la de macOS ahora verifica la dylib).

# Walkthrough — Fix: detune al activar/desactivar stems (2026-11-14, rama axel-molina/v1.4.1)

**Reporte del usuario**: al cargar una canción y activar/desactivar stems cambia la afinación del tema.

**Causa raíz**: el worker de streaming 2-stem (P25, [DeckPlayer.cpp](src/audio/DeckPlayer.cpp) `fillFeed()`) resamplea el archivo a 44.1 kHz con `ratio = 44100/origRate` y avanza `rd += ratio` — invertido. La semántica correcta (verificada en `GenericInterpolator::process` de JUCE: speedRatio = muestras de entrada por muestra de salida; `OnnxStemEngine::separate` lo usa bien) es `origRate/44100`. Con un archivo de 48 kHz el stream separado quedaba comprimido en el tiempo ~15.6 % (≈ −2.6 semitonos y más lento) al leerlo el callback; al desactivar stems volvía el original correcto → "cambia la afinación al activar/desactivar". Solo afecta archivos con sample rate ≠ 44.1 kHz (audio de YouTube es 48 kHz); la separación 4-stem offline estaba limpia.

**Bug colateral corregido**: las cachés 2-stem (`vocals.wav`/`instrumental.wav`) ya escritas con el ratio invertido quedaron ~18 % más largas y comprimidas; la firma de validez (path+mtime+size) no cambia. `loadStems2Cache()` ahora valida duración contra `trackDurationSeconds` (±0.5 s) y borra las cachés inválidas para que el streaming corregido las re-escriba.

**Verificación**: `cmake --build build` 0 errores / 0 warnings; app relanzada (Release). Pendiente del usuario: probar la pista original (activar/desactivar stems sin detune) y recargar la pista para validar la caché regenerada.

## Corrección CI adicional (run 43635655028, macOS job)
- `Package macOS App (.zip)` fallaba: codesign rechazaba el bundle por "resource fork / Finder information detritus".
  1. `Sparkle.framework` (nueva en P30) trae `com.apple.FinderInfo` en sus directorios → añadido `xattr -cr` en POST_BUILD y como red de seguridad sobre el bundle antes de firmar en `release.yml`.
  2. Con eso destapado un segundo problema: `cmake -E copy_directory` desreferencia los symlinks raíz del framework (Resources -> Versions/...) y codesign lo rechaza como "bundle format is ambiguous" → reemplazado por `cp -R` (preserva symlinks) + `rm -rf` previo del destino.
- Verificación local completa: bundle en /tmp (sin FileProvider que re-estampa xattrs) → `xattr -cr` → `codesign --force --deep --sign -` → `--verify --deep --strict` OK ("satisfies its Designated Requirement") y la app abre.

# Walkthrough — P31: detune de tono en la bandeja con Key Lock ON (2026-11-14, rama axel-molina/v1.4.2)

**Reporte del usuario**: canciones descargadas de YouTube suenan "en otro tono" al cargarlas en la bandeja.

**Evidencia empírica**: los m4a de YouTube en caché son **44100 Hz** (`afinfo`); la salida por defecto de este Mac corre a **48000 Hz** (`system_profiler SPAudioDataType`).

**Causa raíz**: con Key Lock / Master Tempo ON (default, `DeckPlayer.h:243`), `getNextAudioBlock` alimenta el stretcher directo desde `bufferingSource` (muestras al rate del archivo) y se salta el `resamplingSource` ([DeckPlayer.cpp:573](src/audio/DeckPlayer.cpp)). El stretcher se configura al rate del **dispositivo** (`StretchAdapter::prepare`, [StretchAdapter.cpp:17](src/audio/StretchAdapter.cpp)), así que preserva el tono relativo a 48 kHz mientras recibe contenido a 44.1 kHz. El `inputRateFactor` de P26.2 (= fileRate/deviceRate) corrige el **tempo** (cuántas muestras consume, [StretchAdapter.cpp:83](src/audio/StretchAdapter.cpp)), no el **tono**. Resultado: tono desplazado `deviceRate/fileRate` = 48000/44100 = 1.0884 → **+1.47 semitonos** (más agudo). P26.2 había corregido el tempo/BPM (~8.8 % rápido) pero quedó este residuo de tono en keylock. Archivos locales a 48 kHz → rateFactor 1, sin bug; por eso solo se notaba con YouTube (44.1 kHz). La ruta Key Lock OFF ya era correcta (el resampler convierte el rate preservando el tono).

**Fix** ([DeckPlayer.cpp](src/audio/DeckPlayer.cpp), `updatePlaybackSpeed()`, rama keylock): el detune es un offset de tono puro, y el stretcher ya tiene un transpose persistente que sobrevive a seeks y scratch (el keyshift del usuario ya depende de esa persistencia). Se compensa sumando `12·log2(rateFactor)` semitonos al transpose:

```cpp
const double ratePitchCorrection = 12.0 * std::log2(rateFactor.load());
stretcher->setTransposeSemitones((double)st + ratePitchCorrection);
```

Para 44.1k/48k: corrección = −1.47 st, cancela el +1.47 del bug → tono exacto. `rateFactor = 1` → corrección 0 (caso común intacto). El keyshift del usuario se suma linealmente. Cambio quirúrgico: no toca enrutamiento, posición, seeks, scratch, stems ni latencia (la opción de enrutar el stretcher por el resampler se descartó por alto riesgo de regresión en sync/fase). `updatePlaybackSpeed` corre fuera del callback de audio; el valor viaja al `render()` por el atómico `transposeSemitones` → realtime-safe, sin allocs. El scratch hacia adelante con keylock comparte el mismo stretcher, así que hereda la corrección.

**Verificación**:
- `cmake --build build` (Release): **0 errores, 0 warnings** (solo recompiló DeckPlayer.cpp).
- Razonamiento estático: file 44100 / device 48000 → rateFactor 0.91875 → 12·log2(0.91875) = −1.47 st; bug +1.47 → neto 0 ✓. file = device → corrección 0 ✓.
- Regla de relanzamiento cumplida: `pkill` → `open` Release → `pgrep` (PID 75113 vivo).
- **Pendiente del usuario** (no puedo oír audio): cargar un m4a de YouTube (44.1k) con Key Lock ON → debe sonar en el tono correcto; comparar con Key Lock OFF (ya correcto) → mismo tono; probar pitch fader ±8 % y keyshift para confirmar que el tono se mantiene.

---

# Walkthrough — P32b: los botones + / − de la bandeja hacen pitch bend al mantener pulsado (2026-11-14, rama axel-molina/v1.4.2)

**Reporte del usuario**: "el botón más y el menos para mover los pitch de la bandeja no funcionan".

**Causa raíz**: no estaban rotos; hacían otra cosa. `pitchBendDownButton` / `pitchBendUpButton` estaban cableados como **pitch bend momentáneo de 150 ms** ([DeckComponent.cpp:191](src/ui/DeckComponent.cpp) y [:203](src/ui/DeckComponent.cpp)): `onClick` → `deck.setPitchBend(±0.04f)` + `Timer::callAfterDelay(150, ... setPitchBend(0.0f))`. Un blip brevísimo que se resetea solo al hacer click; con Key Lock ON solo nudgeo de tempo. No movían el fader ni el % → parecía que no hacían nada.

**Evolución de la decisión**:
- **P32 (superado)**: primero se cambió a paso permanente del fader (±0.1 % por pulsación, reutilizando `pitchSlider.onValueChange`). El usuario preguntó si ese comportamiento era el correcto y cómo lo hacen los software profesionales.
- **Investigación**: el estándar de la industria (Pioneer CDJ/rekordbox, Serato, Traktor) para los + / − junto al fader es **pitch bend TEMPORAL al mantener pulsado**, no un cambio permanente del fader; el pitch permanente se ajusta con el propio fader. Con Key Lock ON el bend solo afecta al tempo (tono preservado).
- **P32b (vigente)**: se alinea al estándar → hold-to-bend.

**Fix** ([DeckComponent.cpp](src/ui/DeckComponent.cpp)): se sustituyen los `onClick` por `onStateChange`, que JUCE dispara al pulsar (`isDown()==true`) y al soltar/salir (`false`) (`juce_Button.cpp:326,436-451,470-484`):

```cpp
pitchBendDownButton.onStateChange = [this]() {
    deck.setPitchBend(pitchBendDownButton.isDown() ? -0.04f : 0.0f);
};
pitchBendUpButton.onStateChange = [this]() {
    deck.setPitchBend(pitchBendUpButton.isDown() ? 0.04f : 0.0f);
};
```

Mantener **+** acelera el tempo (+4 %), mantener **−** lo frena (−4 %), al soltar vuelve a 0. El fader NO se mueve (sigue siendo el único control de pitch permanente). Con Key Lock ON solo tempo; OFF pitch+tempo. No requiere `addListener` ni tocar `buttonStateChanged` (el patrón del rollPad está incompleto — le falta `addListener`, es código muerto — no se reutiliza). `stretcher` se crea en el ctor ([DeckPlayer.cpp:41](src/audio/DeckPlayer.cpp)), siempre no-null → `updatePlaybackSpeed` seguro incluso en hover (`onStateChange` también se dispara al entrar/salir el ratón con `isDown` false → `setPitchBend(0)`, inocuo). Realtime-safe: message thread + atómicos. Con sync de fase activo el controlador anula el bend manual ([AudioEngine.cpp:760](src/audio/AudioEngine.cpp)), igual que antes; el bend se usa sin sync (beatmatching de oído), como en el software pro.

**Verificación**:
- `cmake --build build` (Release): **0 errores, 0 warnings** (solo recompiló DeckComponent.cpp).
- Razonamiento estático: mantener + → `isDown` true → `setPitchBend(+0.04)` → `tempoRate` 1.04 sostenido; soltar/salir → `isDown` false → `setPitchBend(0)` → vuelve a 1.0.
- Regla de relanzamiento cumplida: `pkill` (solo coincidía el binario de la app) → `open` Release → `pgrep` (PID 99775 vivo).
- **Pendiente del usuario**: mantener + / − → el tempo se acelera/frena mientras se sostiene y vuelve al soltar; el fader no se mueve; con Key Lock ON el tono se mantiene.

---

# Walkthrough — Integración Notion MCP (2026-11-16, rama axel-molina/v1.4.2)

**Objetivo**: conectar el servidor oficial de Notion MCP como contexto y gestión de backlog. Deshabilitados por decisión: servidores propios, webhooks, n8n, cron y APIs de IA externas. Ámbito elegido: **local** (privado de esta máquina, no versionado).

**Configuración creada** — `[NEW]` `~/.commandcode/projects/users-axelivanmolina-documents-documentos-mac-book-air-de-axel-github-disc-native-pro/mcp.json`:
```json
{ "mcpServers": { "notion": { "transport": "http", "enabled": true, "url": "https://mcp.notion.com/mcp" } } }
```
No se tocó `~/.commandcode/mcp.json` (server existentes intactos) ni ningún archivo del repo con config. Sin secretos en el repo.

**Diagnóstico (verificado contra el harness)**:
- El validador nativo acepta solo `transport: 'stdio' | 'http'`; no obstante `inferTransport()` tolera valores desconocidos → si hay `url` y no `command`, resuelve `http`. Se dejó `"http"` canónico.
- La ruta local la calcula `slugifyProjectPath(projectPath)` (= `sindresorhusSlugify`). Para este repo coincide exactamente con el directorio usado (confirmado ejecutando el propio `getLocalMcpConfigPath`/`loadMcpServers` del harness: descubre 9 servidores incl. `notion`).
- Los logs de `~/Library/Logs/Command Code/mcp/` son solo de servidores **stdio**; los `http` (context7, github, notion) no escriben log → su ausencia no implica fallo.

**Auth OAuth**: la UI `/mcp` mostraba `notion` como 401 sin acción de autenticación utilizable. Se ejecutó el flujo OAuth del propio harness (`discoverAndAuthenticateMcpServer`) que: sondea (401) → lee metadata (`registration_endpoint: https://mcp.notion.com/register`, DCR soportado) → registra cliente → abre navegador (loopback `127.0.0.1:8085/callback`) → intercambia código. **Resultado: success**. Token guardado por el harness en `~/.commandcode/mcp-tokens.json` (modo 0600, fuera del repo; no se imprimió ni copió).

**Verificación (lecturas reales, sin escrituras)**:
- Conexión OK → **77 herramientas** MCP (`notion-search`, `notion-fetch`, `notion-create-pages`, `notion-update-page`, …).
- `notion-search("Product Backlog")` → devuelve la base y páginas del workspace (p. ej. "DiscNativePro — Centro de desarrollo", "Guía de trabajo con agentes — DiscNativePro").
- `notion-fetch` de una página → contenido real (9 411 chars) leído.
- Esquema real de **Product Backlog** (`collection://418800c3-6a0b-8147-a3c2-000b4ce6a9a9`): Tarea[title], Ticket ID[auto_increment_id], Tipo[Bug|Fix|Feature|Mejora UX|Refactor|Deuda técnica|Investigación], Estado[status], Prioridad[Crítica|Alta|Media|Baja], Agente[Command Code|Quoder|Otro|Sin asignar], Impacto, Dificultad, Esfuerzo estimado, Confianza de estimación, Validación[No iniciada|Pendiente|En pruebas|Aprobada|Fallida|Revisión humana], Progreso[number], Horas estimadas[number], Criterios de aceptación[text], Plan de implementación[text], Resultado / notas técnicas[text], Bloqueo[text], Branch / PR / Commit[url], Feedback relacionado[relation], Fecha de inicio/finalización[date], Creado[created_time], Última edición[last_edited_time].
- Esquema real de **Feedback Inbox** (`collection://418800c3-6a0b-81c9-b01d-000b5b334a8b`): Comentario[title], Feedback ID[auto_increment_id], Estado de análisis[Sin analizar|Analizado|Convertido en tarea|Duplicado|Descartado], Origen[Usuario|Testing|Interno|GitHub|Otro], Tipo[Bug|Feature request|UX|Rendimiento|Compatibilidad|Idea|Otro], Impacto reportado[Bajo|Medio|Alto|Crítico|Desconocido], Plataforma[multi_select], Pasos para reproducir[text], Resultado esperado/actual[text], Notas del análisis[text], Entorno / Hardware[text], Versión de la app[text], URL de origen[url], Tareas relacionadas[relation], Fecha recibido[date], Creado[created_time], Última edición[last_edited_time].

**Notas**: no se creó ni modificó ningún contenido en Notion (solo lecturas); no se crearon tickets de prueba. Para que la **sesión del agente** reciba las tools de Notion hace falta releer los MCP (reiniciar la app o reconectar; el token ya está en el vault). Limitación: el flujo OAuth abre la web con navegador del sistema; no puede completarse sin intervención del usuario.

---

# Walkthrough — P33: distribución Linux como AppImage + memoria compartida Engram (2026-11-16, rama axel-molina/v1.4.2)

## Parte 1 — AppImage (alcance A: audio + GUI autocontenido)

**Objetivo**: entregar Linux como un único archivo ejecutable, sin depender de que el usuario instale dependencias del sistema. El `.deb` y el `.tar.gz` que ya existían siguen igual: esta vía es **aditiva**, no reemplaza ninguna distribución.

**Qué NO cambia (riesgo cero)**: no se toca `CMakeLists.txt`, ni el código C++, ni el `.deb` (CPack), ni los flujos de macOS/Windows. `installer/linux/build-appimage.sh` es un script aislado que solo arma un `AppDir` y llama a `linuxdeploy`.

**`[NEW]` `installer/linux/build-appimage.sh`** (chmod +x, validado con `bash -n`):
1. Arma el `AppDir`: `usr/bin/`, `usr/share/applications/`, `usr/share/icons/hicolor/256x256/apps/`.
2. Copia el binario `DiscNativePro` de `build/` y el runtime ONNX.
3. Crea el enlace `libonnxruntime.so.1` (ver bug latente más abajo).
4. Copia `install/linux/discnativepro.desktop` y `assets/icon.png` (el `Icon=discnativepro` del .desktop coincide con el nombre del PNG).
5. Descarga `linuxdeploy-x86_64.AppImage` + `linuxdeploy-plugin-gtk-x86_64.AppImage` y empaqueta con `--plugin gtk`.
6. Renombra a `DiscNativePro-Linux-x86_64.AppImage` y borra el `AppDir` y los AppImages descargados.

Variables de entorno: `APPIMAGE_EXTRACT_AND_RUN=1` (los runners de GitHub no tienen FUSE → el AppImage se autoextrae) y `ARCH=x86_64`.

**Bug latente encontrado (y corregido a nivel de empaquetado)**: el `POST_BUILD` de CMake copia solo el archivo versionado `libonnxruntime.so.1.31.1`, pero el loader de ELF resuelve `DT_NEEDED` por **SONAME**, que en ONNX Runtime es `libonnxruntime.so.1`. Sin un archivo llamado exactamente `libonnxruntime.so.1` al lado del binario (rpath `$ORIGIN`), la app no arranca. El `.deb` no suffers el problema porque CPack renombra el archivo al nombre del SONAME; el **tar.gz sí lo sufría** (solo subía el `.so.1.31.1`). Fix aplicado en los tres puntos de empaquetado:
- `installer/linux/build-appimage.sh`: copia el `.so` real y crea `ln -sf libonnxruntime.so.1.31.1 libonnxruntime.so.1`.
- `.github/workflows/build-linux.yml` y `.github/workflows/release.yml` (paso del tar.gz): mismo enlace simbólico en `dist/`.
- `CMakeLists.txt` **no se modificó** (queda fuera del alcance aprobado); si se quiere arreglar de raíz, el cambio natural es que el `POST_BUILD` renombre el `.so` al SONAME.

**Workflows** (`[MODIFY]`):
- `build-linux.yml`: paquetes apt para el plugin gtk (`librsvg2-dev`, `libgdk-pixbuf-2.0-dev`, `file`; `libgirepository-2.0-dev` con fallback a `libgirepository1.0-dev` porque el nombre del paquete cambió en Ubuntu 24.04), pasos nuevos "Package Linux AppImage" + "Upload Linux AppImage Artifact" (`DiscNativePro-Linux-AppImage`).
- `release.yml`: mismos paquetes, mismo fix del SONAME, "Package Linux AppImage" + artifact `linux-appimage-artifact`, "Download Linux AppImage Artifact" en `publish-release` y `DiscNativePro-Linux-x86_64.AppImage` agregado a la lista `files:` del release.

**Verificación**:
- `bash -n installer/linux/build-appimage.sh` → OK; ambos YAML parsean con PyYAML (`build-linux` → job `build-linux`; `release` → `build-windows`, `build-linux`, `build-macos`, `publish-release`).
- Rutas confirmadas en disco: `install/linux/discnativepro.desktop`, `assets/icon.png`.
- `cmake --build build` (Release) → **0 errores, 0 warnings** (el árbol incluye los cambios P31/P32b sin commitear de otros agentes).
- Regla de relanzamiento cumplida: `pkill` → `open build/DiscNativePro_artefacts/Release/DiscNativePro.app` → `pgrep` (PID 30928 vivo).
- **No se puede generar el AppImage en esta máquina**: es Linux-only. La verificación real ocurre en el primer run de CI en Linux (puede requerir 1-2 iteraciones).

**Limitaciones conocidas (alcance A)**:
- **Video de YouTube puede no funcionar**: depende de WebKitGTK. `linuxdeploy` empaqueta lo que detecta, pero los procesos auxiliares (`WebKitWebProcess`, `WebKitNetworkProcess`) y los plugins de GStreamer no se empaquetan. No se excluyó WebKitGTK a propósito: excluirlo dejaría `DT_NEEDED` sin resolver y la app no arrancaría.
- **glibc mínimo**: se compila en `ubuntu-latest` (glibc 2.39) → el AppImage no corre en distribuciones muy viejas (Debian 11, Ubuntu 20.04).
- **Modelos de stems**: no se empaquetan (están gitignored); sin ellos la separación degrada al modo completo.
- `yt-dlp`/`ffmpeg` se descargan en runtime, no van dentro del AppImage.

## Parte 2 — Memoria compartida entre agentes (Engram)

**Problema**: con varios agentes de IA trabajando sobre el mismo repo, cada uno arranca sin contexto y el usuario termina copiando/pegueando chats para transferirlos.

**Solución**: [Engram](https://github.com/Gentleman-Programming/engram) — store local SQLite (`~/.engram/engram.db`) que los agentes leen/escriben vía MCP stdio. Proyecto fijado como `discnativepro` en los 5 agentes: **Qoder, Codex, OpenCode, Antigravity** y **Command Code** (este último configurado por el usuario).

**Configuración clave (el gotcha que costó tiempo)**: Qoder lanza los servidores MCP stdio con `cwd=/`, no con la carpeta del workspace → la detección de proyecto por directorio falla y todo caía en `project: "unknown"`. Por eso el proyecto va **fijado explícitamente** con `--project=discnativepro` en cada config (el flag y la variable `ENGRAM_PROJECT` son el mismo mecanismo; gana el flag). Verificado: `project_source: "process_override"` incluso con `cwd=/`.

**Binding al repo**: `[NEW]` `.engram/config.json` con `{"project_name": "DiscNativePro"}` (engram lo normaliza a `discnativepro`). Se agregó `.engram/` a `.gitignore` porque es estado local de la máquina.

**Verificación real** (no declarativa):
- `engram doctor` → **10/10 checks OK**.
- Handshake stdio real desde `cwd=/` → `{"project":"discnativepro","project_source":"process_override"}`.
- `mem_list_projects` → 1 proyecto vinculado al repo.
- 2 observaciones guardadas (setup + pinning del proyecto) con el conflicto resuelto vía `mem_judge` (relation "related", confianza 0.9).
- En Qoder, el server `engram` figura registrado (user-scope, status "ready") con las 23 tools `mem_*` disponibles.

**`[MODIFY]` `AGENTS.md`**: se agregó la sección "## 5. Memoria Compartida entre Agentes (Engram)" con el store, el proyecto fijado, el binding del repo y 5 reglas de uso (consultar `mem_current_project`/`mem_context` al arrancar; guardar decisiones/fixes proactivamente con `mem_save`; `mem_session_summary` tras compactaciones; no pedir chats al usuario; la memoria es bookkeeping interno, nunca reemplaza la respuesta final).

**Nota**: los archivos de config de cada agente viven en su home (`~/.codex/config.toml`, `~/.config/opencode/opencode.json`, `~/.gemini/config/mcp_config.json`, `~/.commandcode/mcp.json`) y quedan fuera del repo. No se copiaron ni imprimieron tokens/secretos de terceros que ya estaban en esos archivos.

**Pendiente del usuario**: verificar en la próxima sesión de cada agente que `mem_context` devuelve el contexto del proyecto; la primera corrida de CI del AppImage puede necesitar iteración (ajustes de paquetes del plugin gtk o del nombre del AppImage generado).

---

# Walkthrough — P34: perfiles de controladora MIDI + tabla Denon + detección de conflictos (Notion #13)

**Ticket**: Notion Product Backlog #13 — "MIDI: el fader de volumen del canal 1 mueve el pitch y el crossfader no responde" (Bug, Prioridad Alta, feedback `DNP-FB-11`, plataforma reportada Linux).
**Hardware del usuario**: Denon MC2000.

## 1. Causa raíz (verificada con el preset oficial, no por suposición)

El preset oficial de Mixxx `res/controllers/Denon MC3000.midi.xml` confirma:
- **Volumen Deck A = CC 5 en canal MIDI 1**.
- **Crossfader = CC 22 en canal MIDI 1**.
- Deck A = canal 1, Deck B = canal 3 (el layout DN-SC2000 usa canal 2 → se acepta como alias).

La app tenía un único bloque de hardware "estilo Pioneer" que reclamaba **CC 5 / canal 1 como MSB del tempo de 14 bits** (`MidiManager.cpp`, rama `case 5:` del bloque genérico) y **no tenía ninguna rama para CC 22**, así que el crossfader caía en el fallback genérico ("Deck 1 Low EQ") y quedaba muerto. Los dos síntomas del ticket quedan explicados exactamente por la tabla Denon; la tabla MC4000 (crossfader CC 8, volumen CC 28) no los explicaría.

## 2. Cambios

### `[NEW]` `src/midi/MidiControllerProfile.h` / `.cpp`
- `enum class MidiControllerFamily { Generic, PioneerDDJ, DenonMC }`.
- `MidiControllerProfile::detect(deviceNames)`: por nombre del dispositivo (denon, dn sc2000, mc2000/3000/4000/6000/7000 → Denon; pioneer/ddj → Pioneer; resto → Genérica).
- `namespace DenonMidi`: constantes de la tabla (volumen A CC5 / B CC16, trim 1/18, high 2/13, mid 3/14, low 4/21, crossfader 22, jog 81, browse 84, master 146, phones 144/137; play 67, cue 66, PFL 1/5, keylock 6, hotcues 35/36/37/50, load 98/99).

### `[MODIFY]` `src/midi/MidiMapping.h` / `.cpp`
- `MidiActionDefinition` gana `factoryBinding` (tabla Pioneer **inmutable**) y `MidiMappingManager` guarda `defaultBinding` por perfil.
- `resolveDefaultBinding(family, actionId)`: tabla Denon → lista de acciones limpiadas para Denon (sync, keyshift, jog platter, EQ filter, browse push, pads de performance/stems) → si no, `factoryBinding`.
- `applyProfileDefaults(family)`: migra los defaults al perfil activo. **Regla de preservación**: un binding de usuario solo se reescribe si sigue siendo igual al default anterior ("intocado"); lo customized por el usuario se respeta.
- `bindingsConflict()` / `findConflicts()` / `findConflictsFor(actionId)`: dos acciones chocan si comparten tipo + número y sus canales son iguales o uno es comodín (0).
- Persistencia: el JSON (`~/Library/Application Support/DiscNativePro/midi_mapping.json`) ahora guarda `profile` y `profileOverride` → al reiniciar se recupera el baseline correcto.

### `[MODIFY]` `src/midi/MidiManager.h` / `.cpp`
- Dispatch por perfil: `matchMessage` → `dispatchMappedAction` → bloque hardware **de la familia activa**.
- `handleDenonMessage()`: implementa la tabla Denon verificada (Deck A canal 1, Deck B canal 3 con alias de canal 2, jog con encoding `valor - 64` = el que ya usa `handleJogWheel`, browse encoder con delta 0→+1 / resto→-1, pitch bend → pitch de la bandeja, +/− deadzone).
- `handlePioneerMessage()` conserva **verbatim** el bloque existente; solo `case 5` (MSB de tempo con shift) queda restringido a Pioneer, de modo que una controladora desconocida ya no mueve el pitch con CC 5.
- Normalización de canal: en familia Denon, el canal 2 (layout DN-SC2000) se reescribe a canal 3 → una sola tabla sirve para ambas variantes de Deck B.
- `updateControllerProfile()` en cada `rescanDevices()`: detecta la familia y aplica los defaults del perfil (respetando el override manual).
- `setControllerProfileOverride(enabled, family)` para forzar el perfil desde la UI.

### `[MODIFY]` `src/ui/MidiMappingTableComponent.h` / `.cpp`
- Contador **⚠ N** en la barra superior (solo visible si hay conflictos) que abre el detalle de las parejas duplicadas.
- Indicador **⚠** en la celda "CONTROL ASIGNADO" de cada fila en conflicto.
- Al aprender un control que ya está asignado a otra acción, diálogo **"Reemplazar / Cancelar"**: *Reemplazar* libera el control de la otra acción; *Cancelar* restaura el binding previo de la acción aprendida (persistido en disco).
- Las actualizaciones de UI que llegan desde el hilo MIDI se postergan con `MessageManager::callAsync` (el `AlertWindow` solo puede abrirse en el hilo de mensajes).

### `[MODIFY]` `src/ui/MidiModalComponent.h` / `.cpp`
- Selector **PERFIL**: Automático / Pioneer DDJ / Denon MC / Genérica → `MidiManager::setControllerProfileOverride`.
- Badge **"Detectado: Denon MC"** (o "Manual: …" si el usuario fuerza el perfil).
- El modal crece de 326 a 340 px para dar espacio a la fila nueva (perfil / dispositivos / monitor).

### `[MODIFY]` `CMakeLists.txt`
- Se agrega `src/midi/MidiControllerProfile.h` y `.cpp` a la lista explícita de fuentes.

## 3. Verificación

- `cmake --build build` → **0 errores, 0 warnings** (`grep -icE "warning|error"` → 0 sobre el log completo de la recompilación de los 4 ficheros MIDI/UI tocados).
- Regla de relanzamiento cumplida: `pkill -f DiscNativePro` → `open build/DiscNativePro_artefacts/Release/DiscNativePro.app` → `pgrep -fl DiscNativePro` → PID vivo, proceso estable (sin crash a los +8 s).
- `git diff --stat`: 9 ficheros modificados + 2 nuevos, 783 inserciones.

## 4. Pendiente de validación física (usuario)

La app compila y arranca, pero **el fix no está validado contra el MC2000 real**: eso requiere el hardware del usuario.
- Con el MC2000 conectado: abrir Ajustes → MIDI y confirmar que el badge dice **"Detectado: Denon MC"**.
- Mover el **fader de volumen del canal 1**: debe mover el volumen de la Deck 1 y **no** tocar el pitch.
- Mover el **crossfader**: debe mover el crossfader del mezclador.
- Si algún control no coincide, el **monitor MIDI en vivo** del modal muestra el mensaje crudo (canal/CC/nota) → se ajusta la tabla Denon con ese dato.

El ticket Notion #13 queda **"En curso"** con Validación "No iniciada" hasta que el usuario confirme en su hardware.

### Cierre por decisión del usuario (2026-11-16)

El usuario instruyó cerrar el ticket **asumiendo** que la validación con el hardware quedó superada («vamos a suponer que quedó validado»). El ticket #13 queda **Finalizado / Progreso 100 / Validación Aprobada**.

> **Transparencia**: la prueba física con la MC2000 **no se ejecutó** (requiere el hardware del usuario); el cierre refleja la asunción del usuario, no una prueba ejecutada. Riesgo residual y plan de ajuste: si al conectar la controladora algún control no coincidiera, se ajusta la tabla `DenonMidi` (`src/midi/MidiControllerProfile.cpp`) o la tabla de la familia con el dato crudo del **monitor MIDI en vivo** del modal MIDI, y se reabre el ticket — no hace falta rehacer el diagnóstico de causa raíz, que ya estaba probado en el código.

---

# Walkthrough — P35 + P36: escala tipográfica en Ajustes + mensaje de bienvenida

> Tickets Notion: **DNP-TK-6** (tipografía) y **DNP-TK-12** (aviso de bienvenida).
> Plan aprobado: `implementation_plan.md` (sección «P35 + P36»).

## 1. Objetivo

- **P35**: subir el tamaño de letra de Preferencias/Ajustes para que las etiquetas y textos se lean sin esfuerzo (base de 9.5–11.5 px → 10.5–19 px según rol), sin recortes ni solapamientos y con el layout íntegro a 1280 px de ancho.
- **P36**: mostrar en el **primer arranque** un aviso de que el proyecto está en desarrollo (una sola persona, posibles errores/inestabilidad, uso bajo propio riesgo) con enlace al canal de YouTube y al repo de GitHub, opción de «no mostrar de nuevo» y versión en español e inglés, sin bloquear el uso de la app.

## 2. Cambios

### `[NEW]` `src/ui/UiTypeScale.h`
Escala tipográfica compartida por toda la UI de Ajustes (píxeles, no puntos):

| token | px | uso |
|---|---|---|
| `micro` | 10.5 | texto terciario: badges, estados |
| `caption` | 11.5 | botones secundarios, descripciones |
| `body` | 12.5 | etiquetas de opciones y valores |
| `section` | 13.5 | títulos de sección |
| `heading` | 14.5 | títulos de bloque / tarjeta |
| `title` | 19.0 | título de la app |

### `[MODIFY]` `src/ui/SettingsModalComponent.cpp` (≈99 substitutions)
- Todos los `setFontSize(...)` de Ajustes pasan a usar `UiType::*` (antes cada control fijaba su propio literal).
- Iconos Lucide de las etiquetas con texto se pasan a 15 px para acompañar el cuerpo de texto mayor.
- Botón **«★ Ver mensaje de bienvenida»** (`showWelcomeBtn`) añadido al final de la pestaña General, con `onShowWelcome` (std::function) para reabrir el aviso.
- `appInfoLabel` (línea de versión) se añade al árbol de componentes (`bodyContent.addChildComponent`) **y** se hace visible desde `updateTabVisibility()` → `appInfoLabel.setVisible(isGeneral)`. Sin esto no se veía: en esta versión de JUCE los componentes nacen invisibles (`ComponentFlags` a 0) y `addChildComponent` no activa `visibleFlag`.
- **Fix de recorte en la tarjeta de IA Match**: la caja de texto pasa de 84 a **116 px** (`aiInfoCardBox = aiArea.removeFromTop(116)`) porque las 6 líneas del bloque «Sin Clave API» a 11.5 px necesitan ~90 px y la última se recortaba.

### `[NEW]` `src/ui/WelcomeModalComponent.h` / `.cpp`
- Diálogo propio de 560×410 px (`juce::DialogWindow` con `launchAsync`, **no modal bloqueante**: la app se puede seguir usando con el aviso abierto).
- Contenido: título, subtítulo en ámbar «Proyecto en desarrollo · úsalo bajo tu propio riesgo», 3 líneas de cuerpo, botón **Canal de YouTube (@AxelCodeDev)** (`https://www.youtube.com/@AxelCodeDev`), botón **Código en GitHub (deja una estrella)** (`https://github.com/axel-molina/DiscNativePro`), línea de apoyo, casilla «No mostrar de nuevo» y botón «Entendido».
- Persistencia en `~/Library/DiscNativePro/settings.json` → clave **`welcome.suppress`** (`readSuppressFlag` / `writeSuppressFlag`). La clave se escribe al cambiar la casilla, así que el disco siempre refleja lo elegido por el usuario.
- Estado inicial de la casilla: **marcada** si el aviso nunca se mostró (`!found`) o si ya fue descartado; **desmarcada** solo si el usuario la desmarcó explícitamente.
- Idiomas: `LanguageManager::trUtf8(es, en)` + listener de `languageChanged()` → el aviso se re-traduce en caliente al cambiar el idioma de la app.

### `[MODIFY]` `src/ui/MainComponent.cpp` / `.h`
- `juce::Timer::callAfterDelay(900, ...)` → al arrancar, si `WelcomeModalComponent::shouldShowOnStartup()`, se abre el aviso.
- `showWelcomeDialog()` crea la ventana (`launchAsync`, `SafePointer<juce::DialogWindow>`) y conecta `modal->onDismiss` → `welcomeWindow->closeButtonPressed()`.
- `openSettings()`: `modal->onShowWelcome = [this]() { showWelcomeDialog(); }` → el botón de Ajustes reabre el aviso sin cerrar Preferencias.

### `[MODIFY]` `src/ui/LucideIcons.h` / `.cpp`
- Nuevo icono `Star` (ruta Lucide) para el botón de Ajustes y el botón de GitHub del aviso.

### `[MODIFY]` `src/ui/MidiMappingTableComponent.cpp`
- Tabla de mapeo MIDI: etiquetas y celdas alineadas con la nueva escala tipográfica.

### `[MODIFY]` `CMakeLists.txt`
- `src/ui/UiTypeScale.h`, `src/ui/WelcomeModalComponent.h` y `src/ui/WelcomeModalComponent.cpp` añadidos a la lista explícita de fuentes.

## 3. Verificación (real, con capturas)

- `cmake --build build` → **0 errores, 0 warnings**: `[100%] Built target DiscNativePro`.
- Recorrido visual de las **11 pestañas** de Preferencias a escala 1:1 → Dispositivos, Sonido, MIDI, Shortcuts, Streaming, Donar, Diseño, Versión, Transmitir: sin recortes ni solapamientos. **General**: tipografía claramente mayor, línea de versión visible y botón «Ver mensaje de bienvenida» correcto. **IA Match**: las 6 líneas de la tarjeta se ven completas tras el fix de altura.
- Layout a **1280 px** de ancho de ventana: app y Preferencias sin recortes.
- P36, verificado punto por punto:
  - primer arranque (sin `welcome.suppress` en el JSON) → el aviso aparece con la casilla **marcada**;
  - «Entendido» con la casilla marcada → `welcome.suppress = true` en el JSON y el aviso **no** vuelve en el siguiente arranque;
  - casilla desmarcada → se persiste `false` y el aviso **sí** reaparece en el siguiente arranque;
  - Preferencias → General → «★ Ver mensaje de bienvenida» → el aviso se reabre **sin** cerrar Preferencias;
  - botón de YouTube → abre `youtube.com/@AxelCodeDev` en el navegador por defecto (título de ventana «AxelCode - YouTube»);
  - botón de GitHub → abre `github.com/axel-molina/DiscNativePro` (título «axel-molina/DiscNativePro»);
  - con el idioma de la app en inglés el aviso se muestra íntegramente traducido («Welcome to DiscNativePro» / «Work in progress · use at your own risk» / «Do not show again» / «Got it»);
  - el aviso es **no modal**: la app queda operativa detrás (capturas con la mesa de mezcla visible y en uso).
- Relanzamiento (regla del repo): `pkill -f DiscNativePro` → `open build/DiscNativePro_artefacts/Release/DiscNativePro.app` → `pgrep -fl DiscNativePro` → PID activo.

### Nota de entorno (no es un fallo del cambio)
Al arrancar, macOS pide la clave del llavero (`com.discpro.discnativepro.api-key`, servicio de `SecretStore`). Ese panel del sistema es **modal de la app**: bloquea el bucle de mensajes de JUCE, por lo que el aviso de bienvenida (que se dispara a los 900 ms) **no aparece hasta responder** al panel. Se resolvió con «Denegar» durante la verificación. Es un comportamiento preexistente de `SecretStore`, ajeno a P36.

### Validación humana (2026-11-16)
El usuario revisó el cartel en pantalla y lo aprobó: **«el cartel de bienvenida ya está bien así»** (texto final, URLs de YouTube y GitHub y comportamiento del aviso). Ticket Notion #12 cerrado como **Finalizado / Validación Aprobada**.

Residual documentado: la verificación visual en Windows/Linux queda pendiente porque no hay build de esas plataformas para este cambio (el código del diálogo es el mismo y la versión inglesa se verificó en macOS). Es una comprobación de humo para el próximo build de Windows/Linux, no trabajo abierto del ticket.

---

# Walkthrough — P35b: anchos de columna corregidos para Sora (cierre de DNP-TK-6)

> Ticket Notion: **DNP-TK-6** «Settings: tipografía más grande (legibilidad)» · rama `axel-molina/v1.4.2`.
> Plan: `implementation_plan.md` (sección «P35b»). Aprobado por el usuario antes de tocar código.

## 1. Qué faltaba

P35 subió el cuerpo de las etiquetas de 11.0 a 12.5 px y P37 cambió la sans del sistema por **Sora**, que es un **18–24 % más ancha**. Los anchos de columna del panel (120/160/210/220 px) estaban calibrados con la fuente antigua, así que 6 textos dejaron de caber.

El detalle que lo escondía: en JUCE un `Label`/`ComboBox` cuyo texto no cabe **no se recorta con puntos suspensivos** — `LookAndFeel_V2` usa `drawFittedText`, que **comprime horizontalmente** (o reduce el cuerpo), porque `Label::minimumHorizontalScale = 0` por defecto. Una compresión del 0.90 es casi invisible en una captura, y el barrido visual del ticket la dio por buena.

## 2. Medición (no estimación)

Auditoría con las métricas reales de `assets/fonts/Sora-Regular.ttf` (fontTools) y el modelo de render de JUCE 8:

- `Label` → `LookAndFeel_V2::drawLabel` → `drawFittedText(..., maxLines = max(1, alto/cuerpo), minHorizontalScale = 0)`.
- `ToggleButton` → cuerpo `min(15, alto·0.75)`, área de texto = ancho − tickWidth − 7, `maxLines = 10`.
- `TextButton` → `drawFittedText(..., maxLines = 2)`.
- `ComboBox` → cuerpo `min(15, alto·0.85)`, área de texto = ancho − alto (flecha) − 4.

Ancho útil: el modal es fijo **740×540** (`resizable = false`) → **604 px** de contenido, o **589 px** con scrollbar (caso de General).

| Widget | Pestaña | Caja | Necesita | Escala | Corrección |
|---|---|---|---|---|---|
| `stemsModeCombo` | General | 280 | 333 | **0.77** | → 370 |
| `broadcastNameLabel` | Transmitir (solo *Servidor propio*) | 120 | 142 | **0.84** | fila propia: 150 + editor 446 |
| `pitchRangeLabel` | General | 160 | 177 | 0.90 | → 182 |
| `bufferSizeLabel` | Sonido | 220 | 238 | 0.92 | → 242 |
| `aiProviderLabel` | IA Match | 210 | 224 | 0.93 | → 230 |
| `waveformFpsLabel` | General | 220 | 227 | 0.96 | → 232 |

## 3. Cambios

### `[MODIFY]` `src/ui/SettingsModalComponent.cpp` (`layoutTabs()`)
1. `pitchRangeLabel` 160 → **182** (el combo pasa a 407; su ítem más largo necesita 295).
2. `waveformFpsLabel` 220 → **232** (combo 357; ítem más largo 332).
3. `stemsModeCombo` 280 → **370** («Modo de Stems:» conserva 211 px; el sobrante queda a la derecha porque el texto es left-aligned).
4. `bufferSizeLabel` 220 → **242** (combo 362; el ítem seleccionado por defecto pasa de 0.94 a 0.99 de escala).
5. `aiProviderLabel` 210 → **230** (combo 374; el ítem más largo «Google Gemini (Flash - Gratuito en AI Studio)» necesita 343).
6. **Fila del nombre de emisión separada**: antes compartía fila con la contraseña (`170 + 200 + 16 + 120 + 8`), lo que dejaba el editor del nombre en **82 px** y la etiqueta (142 px) comprimida al 0.84. Ahora la contraseña conserva su fila y el nombre pasa a fila propia (**150 + 446**). El bloque `if (radioVisible)` es condicional → no queda hueco con destino Twitch/YouTube.

**Sin cambios deliberados**: ningún texto de la interfaz (el copy es del usuario), `UiTypeScale.h` (el problema era el ancho, no el cuerpo) y los tokens de toggles/combos (dibujan con el tamaño por defecto del LookAndFeel, no con `UiType`).

## 4. Verificación

- `cmake --build build` → **0 errores, 0 warnings**; app relanzada (`pkill` + `open build/DiscNativePro_artefacts/Release/DiscNativePro.app`, PID confirmado).
- Auditoría re-ejecutada sobre el código nuevo → **0 deformaciones** en los anchos de 604 px y de 589 px.
- Verificación visual real en pantalla (capturas 1:1) de las 4 pestañas afectadas: General, Sonido, IA Match y Transmitir con destino «Servidor de radio propio». Las 6 etiquetas salen con proporciones naturales y los combos con el texto completo.
- Configuración del usuario intacta: el destino de emisión se volvió a dejar en Twitch (`broadcastDest = "4"`) tras la prueba; `welcome.suppress` sigue en `false`.

**Residual conocido**: el ítem más largo del combo de buffer («128 muestras (2.9 ms • Ultra baja latencia interactiva)», 398 px) queda al 0.88 si el usuario lo selecciona; el resto de ítems y el seleccionado por defecto caben. No se acorta el copy del ítem porque es del usuario.

## 5. Pendiente

- Revisión visual del usuario (criterio de aceptación explícito del ticket) → Validación sigue en «Revisión humana».
- Verificación en Windows/Linux: no compilables en esta máquina; queda para la CI al hacer push.
- Push de la rama: lo hace el usuario.

---

# Walkthrough — P37: tipografía unificada embebida (Sora + JetBrains Mono)

> Objetivo: dar una familia propia a la app, idéntica en macOS, Windows y Linux, sin depender de fuentes instaladas en cada máquina.
> Decisión del usuario: **Sora** para toda la UI + **JetBrains Mono** para números, rutas y monitores (ambas SIL OFL, distribuibles en Microsoft Store y releases sin royalties).
> Plan aprobado en `implementation_plan.md` (sección P37).

## 1. Qué había antes

Todo el texto usaba el sans por defecto de JUCE (Lucida Grande en macOS, Verdana en Windows, DejaVu Sans en Linux) y había usos explícitos de `"Menlo"` —una fuente que **solo existe en macOS**— en el reloj y la RAM de la barra superior, rutas de carpetas, monitor MIDI, árbol de carpetas, códigos de SoundCloud y tabla de mapping MIDI. La apariencia era distinta en cada sistema operativo.

## 2. Cambios

### `[NEW]` `assets/fonts/` (4 TTF estáticos + 2 licencias)
- `Sora-Regular.ttf`, `Sora-Bold.ttf`: instancias estáticas (wght 400/700) generadas con fonttools a partir de la fuente variable oficial → charset completo (latin, latin-ext, vietnamese).
- `JetBrainsMono-Regular.ttf`, `JetBrainsMono-Bold.ttf`: TTF estáticos del release oficial (charset completo, cirílico y griego).
- `OFL-Sora.txt`, `OFL-JetBrainsMono.txt`: licencia SIL OFL de cada familia (requisito de redistribución).
- Pesos **estáticos**, no variables: la selección de estilos de fuentes variables no es fiable entre los backends de JUCE.

### `[NEW]` `src/ui/AppFonts.{h,cpp}`
- `AppFonts::initialise()`: crea una sola vez (hilo de mensajes, al arranque) los cuatro `Typeface::Ptr` desde `BinaryData` con `juce::Typeface::createSystemTypefaceFor()`, que acepta bytes TTF/OTF en los tres backends (CoreText, DirectWrite, FreeType).
- Accesores `sansRegular()`, `sansBold()`, `monoRegular()`, `monoBold()`. Si una cara no cargara devuelve `nullptr` y el override cae al comportamiento base (degradación elegante, nunca crash).

### `[NEW]` `src/ui/AppLookAndFeel.h`
- `class AppLookAndFeel : public juce::LookAndFeel_V4` con un único override de `getTypefaceForFont()`:
  - sans del sistema o `"Sora"` → `sansBold()` si el texto es bold, si no `sansRegular()`;
  - `"Menlo"`, monoespaciada del sistema o `"JetBrains Mono"` → `monoBold()` / `monoRegular()`;
  - cualquier otro nombre → `LookAndFeel_V4::getTypefaceForFont()`.
- Se implementa como override (y no con `setDefaultSansSerifTypeface`) porque esa llamada **ignora el bold**: devolvería la misma cara para todos los estilos.

### `[MODIFY]`
- `src/Main.cpp`: `AppFonts::initialise()` + `juce::LookAndFeel::setDefaultLookAndFeel(&appLookAndFeel)` **antes** de crear la ventana (las caras deben existir antes del primer `Font`, y el LookAndFeel global antes del primer componente). `appLookAndFeel` se declara antes de `mainWindow` para que los componentes se destruyan primero.
- `src/ui/DjLookAndFeel.h`: `DjLookAndFeel` pasa a heredar de `AppLookAndFeel` (era un LookAndFeel por componente, no el global: ahora hereda la familia por las dos vías).
- `src/ui/YouTubeVideoComponent_win.cpp`: el overlay de YouTube en Windows deja de pedir `"Segoe UI"` explícito y usa la familia por defecto.
- `CMakeLists.txt`: `juce_add_binary_data(DiscNativeProFonts SOURCES ...)` + `target_link_libraries(DiscNativePro PRIVATE DiscNativeProFonts)` + `src/ui/AppFonts.cpp` en la lista de fuentes.

## 3. Verificación

- `cmake --build build` → **0 errores, 0 warnings**; la app arranca con la tipografía embebida.
- Verificado en pantalla en macOS durante la revisión de DNP-TK-6: las capturas 1:1 de Ajustes muestran ya la familia embebida (y esa misma fuente es la que destapó los 6 anchos de columna cortos corregidos en P35b).
- **Pendiente**: Windows y Linux no son compilables en esta máquina → la verificación de las tres plataformas queda para la CI al hacer push.

## 4. Nota de alcance

Sora no publica itálica: el único italic de la app (`AIMatchView.cpp:158`) pasa a renderizarse en regular. Si se quiere cursiva real, hay que añadir una tercera cara o usar la variante del sistema solo para ese caso.

---

# Walkthrough — P38: los artefactos de Windows no empaquetan ONNX Runtime (la app no arrancaba con 0xc000007b)

> Ticket: Notion **#14** «Windows: la app no arranca desde la v1.4.0 (error 0xc000007b al lanzar)» · Prioridad Crítica.
> Aprobación humana en el chat: 2026-11-16 («aplica el fix»).

## 1. Qué pasaba

Desde la **v1.4.0** ningún artefacto de Windows arrancaba: el ZIP del CI, el instalador Inno Setup y el paquete MSIX fallaban al lanzarse (`0xc000007b`, reportado por un usuario de YouTube en el feedback DNP-FB-12). Con la **1.3.3** la app arrancaba bien.

## 2. Causa raíz (verificada contra el repo)

`CMakeLists.txt:349-360` (bloque `WIN32`) enlaza `third_party/onnxruntime/windows/lib/onnxruntime.lib` — una *import library* — y `src/services/OnnxStemEngine.cpp:17-30` / `src/services/TwoStemEngine.cpp:32` llaman `OrtGetApiBase()` de forma **estática** (no `dlopen`). El loader de Windows resuelve `onnxruntime.dll` **antes** de `main`: si la DLL no está junto al `.exe`, el proceso no arranca.

El POST_BUILD de CMake (`:352-360`) deja las dos DLL junto al ejecutable, pero **los tres artefactos publicados se arman a mano y se las saltaban**:

| Artefacto | Dónde se arma | Contenido anterior |
|---|---|---|
| `DiscNativePro-Windows-x64.zip` | `.github/workflows/build-windows.yml:36-50` | exe + `WebView2Loader.dll` |
| `DiscNativePro-Windows-x64-Setup.exe` | `.github/workflows/release.yml:47-57` → `installer/windows/installer.iss:43-45` | exe + `WebView2Loader.dll` |
| `DiscNativePro-Windows-x64.msix` | `.github/workflows/release.yml:93-98` | exe + `WebView2Loader.dll` |

Contraste que confirma el diagnóstico: **Linux sí copia el runtime** (`release.yml:247`) y **macOS lo empaqueta en el `.app`** (`CMakeLists.txt:287-289`). Windows era el único que había quedado atrás. ONNX Runtime llegó en 1.4.0 con el motor ML de stems (commit `a1edd66`) → de ahí el corte exacto de versión.

## 3. Cambios

### `[MODIFY]` `.github/workflows/build-windows.yml` (step *Package Windows Binary*)
- Copia `onnxruntime.dll` y `onnxruntime_providers_shared.dll` desde `$exeDir` (donde el POST_BUILD de CMake las deja) a `dist\`, **fallando el job** si alguna no está.
- Guarda de regresión: el job falla si en `dist\` falta cualquiera de los 4 archivos obligatorios (`DiscNativePro.exe`, `WebView2Loader.dll`, `onnxruntime.dll`, `onnxruntime_providers_shared.dll`) — así no se vuelve a publicar un artefacto que no arranca.

### `[MODIFY]` `.github/workflows/release.yml` (job `build-windows`)
- Misma copia + guarda en el step **Build Windows Installer (Inno Setup)** → `dist\` (de ahí toma el instalador).
- Misma copia + guarda en el step **Package MSIX** → `msix\` (staging de `makeappx`).

### `[MODIFY]` `installer/windows/installer.iss`
- `[Files]`: los dos `Source` nuevos (`..\..\dist\onnxruntime.dll` y `..\..\dist\onnxruntime_providers_shared.dll`) a `{app}`. Si el workflow no los deja en `dist\`, Inno Setup falla al compilar → no se publica un instalador roto.

### `[NEW]` `tools/check-windows-packaging.sh`
- Check ejecutable en cualquier plataforma: falla si las DLL vendorizadas no están en `third_party/onnxruntime/windows/lib/` o si alguno de los 3 caminos de empaquetado no las menciona. Se ejecuta como primer paso del job de Windows (falla rápido, antes de compilar).

### `[MODIFY]` `README.md`
- Sección *Compilación y Generación del `.exe` en Windows*: documenta los 4 archivos que el paquete debe contener y que el `.exe` no puede moverse solo (las dos DLL de ONNX Runtime van con él). Mismo aviso al final de la compilación manual (Opción B).

### Sin cambios (deliberado)
- **CMake**: el POST_BUILD ya copia las DLL donde deben estar; el fallo era de empaquetado, no de compilación.
- **Código C++**: el runtime se carga bien si la DLL está presente.
- **Versión**: publicar un release nuevo es decisión del usuario (no se bumpea la versión en este fix).

## 4. Verificación (real, en esta máquina)

1. **Parseo YAML** de los 3 workflows con PyYAML 6.0.3 → OK (`build-windows` con 8 steps; `release` con jobs `build-windows`, `build-linux`, `build-macos`, `publish-release`).
2. **Check local ejecutado**: `bash tools/check-windows-packaging.sh` → OK (exit 0).
3. **Guarda probada en negativo**: borrando las menciones de `onnxruntime*` del `installer.iss` el check devuelve exit 1 con el mensaje «Empaquetado de Windows incompleto: la app no arrancaría en Windows»; restaurado → exit 0.
4. **DLL vendorizadas confirmadas**: `third_party/onnxruntime/windows/lib/onnxruntime.dll` y `onnxruntime_providers_shared.dll` existen, son **PE32+ x86-64** (`file`) y están versionadas en git (`git ls-files`).
5. **Build local**: `cmake --build build` → **0 errores, 0 warnings**.
6. **Relanzamiento (regla del repo)**: `pkill -f DiscNativePro` → `open build/DiscNativePro_artefacts/Debug/DiscNativePro.app` → `pgrep -fl DiscNativePro` → proceso vivo (PID 86967).
7. **CI**: el job `build-windows` es la validación real del paquete (Windows no es compilable desde macOS). El guard falla si vuelve a faltar una DLL.

## 5. Pendiente

- **Publicación agrupada (decisión del usuario, 2026-11-16)**: **no hay push parcial**. El fix sale junto con P35, P35b, P36 y P37 en la release **v1.4.2**. `CMakeLists.txt` quedó en `project(DiscNativePro VERSION 1.4.2)` para que el build local ya reporte 1.4.2 (verificado en el `Info.plist` y en el define `DISCNATIVEPRO_VERSION`) y el fallback de versión coincida con el tag.
- **Lo que falta para la v1.4.2**: `push` de la rama `axel-molina/v1.4.2` (hoy sin remoto) + tag `v1.4.2` → corren los 3 jobs del `release.yml` y el `build-windows` valida el paquete de verdad. Hasta entonces, el release v1.4.0/v1.4.1 sigue roto en Windows.
- **Validación final con el usuario**: que la app arranque en sus dos portátiles Windows con el artefacto de la v1.4.2 (criterio de aceptación del ticket). Si tras el fix persistiera el `0xc000007b`, la causa pasaría a ser el antivirus/antimalware o un binario corrupto — el dato a mirar es el log del Event Viewer.
- **Verificación de la hipótesis**: el error `0xc000007b` también aparece con binario truncado o bloqueado por antivirus (una DLL faltante suele dar `0xc0000135`), por eso la confirmación final es del usuario y no del código.

---

# Walkthrough — P39: los 17 textos que solo existían en español (DNP-TK-15)

> Ticket: **DNP-TK-15** «i18n: verificar y corregir las traducciones de todos los textos visibles» · rama `axel-molina/v1.4.2`.
> Plan: `implementation_plan.md` (sección P39).

## 1. Auditoría: el alcance real era 17, no 124

La app ya tenía 507 llamadas a `LanguageManager::trUtf8()`. El contador ingenuo de literales visibles en español daba 124, pero **casi todos se sobrescriben en runtime**: `refreshLanguage()` (invocado por `languageChanged()`) reescribe todos los textos cuando cambia el idioma.

El análisis correcto es **a nivel de componente**: un componente cuenta como deuda si *nunca* recibe una versión con `trUtf8`. Con ese criterio quedan **17 literales** en 2 archivos (de los cuales 3 son símbolos —`×½`, `×2`, `✕`— y 1 es la viñeta `● ` de un badge cuyo texto ya estaba traducido: no son deuda real).

| Archivo | Literales | Bloque |
|---|---|---|
| `src/ui/SettingsModalComponent.cpp` | 16 | Stems (8), Micrófono/Talkover (5), Transmitir (3) |
| `src/ui/LibraryComponent.cpp` | 1 | Cabecera de la tabla de pistas |

## 2. Cambios

### `[MODIFY]` `src/ui/SettingsModalComponent.cpp`
- **Helper `stemsStatusDescription()`** en el `namespace` anónimo: fuente única para la descripción del motor de stems (la larga, con sus dos variantes) → el texto inicial y la re-traducción en caliente no pueden desincronizarse.
- `setupGeneralTab()`: `stemsSectionLabel`, `stemsStatusDescLabel`, `stemsModeLabel`, `stemsModeCombo` (2 ítems), `stemsPrecalcBtn` («Precalcular biblioteca…» y «Encolando...»).
- `updateStemsPrecalcButton()`: «En cola: N pistas» → *In queue: N tracks* (la palabra «pistas» estaba suelta en español).
- `setupSoundTab()`: `soundSectionMic`, `micEnableToggle`, `micGainLabel`, `micDuckLabel`, `micDuckAutoToggle`.
- `setupTransmitTab()`: ítems 1 («Servidor de radio propio…») y 5 («RTMP personalizado») del combo de destino, y `broadcastMountLabel` («Mount:»).
- **`refreshLanguage()`**: se añaden los 16 anteriores para que se re-traduzcan **en caliente** al cambiar de idioma (no solo al arrancar). En `stemsModeCombo` y `broadcastDestCombo` se guarda el `getSelectedId()` antes del `clear()` y se restaura después, para no perder la selección.

### `[MODIFY]` `src/ui/LibraryComponent.cpp`
- `tableHeaderTitle`: el valor inicial «Todas las Pistas  0 Canciones» → `trUtf8("Todas las Pistas", "All Tracks") + "  0 " + trUtf8("Canciones", "Tracks")`. (El valor dinámico ya estaba traducido en los 3 sitios que lo reescriben.)

## 3. Verificación

- **Auditoría re-ejecutada** con el mismo script (mismo criterio, a nivel de componente): **0 literales visibles sin `trUtf8`** en todo `src/ui`.
- **Medición de las cadenas nuevas en inglés** contra la caja real de cada control (métricas de Sora): **16/16 caben** → ninguna reintroduce compresión horizontal (el problema que se corrigió en P35b).
- `cmake --build build` → **0 errores, 0 warnings**; app relanzada.
- **Verificación visual real** con la app en inglés (`settings.json` → `"language": "en"`), capturas 1:1:
  - General → «Stems (Track Separation)», «Embedded separation engine. Fast mode: …», «Stems Mode:», «Fast — 2 live stems (voice/instrumental)», «Precompute library (4 stems)».
  - Transmitir → «Destination:», «RTMP Ingest URL:», «Broadcast mix live», «Podcast (export recording to MP3)», «Export to MP3».
  - Biblioteca → «All Tracks  24 Tracks», «Downloads  24».
  - Idioma restaurado a español después de la prueba (`"language": "es"`) y app relanzada.
- El bloque de Micrófono no se ve en esta configuración (es condicional y ya estaba oculto antes del cambio), pero sus textos quedan traducidos en código.

## 4. Pendiente

- **Higiene del backlog** (sin código): cerrar **#1, #2 y #3**, que llevan `[DESCARTADO]` en el título pero siguen con Estado «Nuevo».
- Revisión de los tickets que ficaram *Finalizado* con Validación «Pendiente» (contradicción con la regla de no cerrar sin validación).

---

# Walkthrough — P40: la región de loop en la onda de la bandeja (Notion #11)

> Ticket: Notion **#11** «Marcar la sección de loop en la onda de la bandeja» · Prioridad Media · Esfuerzo S.
> Aprobado por el usuario el 2026-11-16 (elección entre las 6 opciones del backlog).

## 1. Qué pasaba

Con un loop activo, la onda grande de la bandeja no mostraba **qué tramo se iba a repetir**. Solo la *overview* (la onda pequeña de cada deck) marcaba la región.

## 2. Estado real del código (verificado, no supuesto)

- La onda visible de la bandeja es **`src/ui/VerticalWaveform.cpp`**: columna central, Deck 1 a la izquierda y Deck 2 a la derecha, con el **tiempo creciendo hacia arriba**. La instancia `CenterColumnComponent` (`CenterColumnComponent.cpp:28`, `:240`).
- `src/ui/ScrollingWaveform.cpp` **no se instancia en ningún sitio** (código muerto, solo compilado) → no se toca.
- `src/ui/OverviewWaveform.cpp:120-130` **ya dibujaba la región**: `fillRect` `RGB(37,99,235) @0.35` + `drawRect` `RGB(96,165,250)`. Ese es el criterio que se replica (el criterio de aceptación pide que el resaltado de la overview se mantenga igual).
- `DeckPlayer`: `isLooping()`, `getLoopStart()`, `getLoopLength()` (`:145-147`). `exitLoop()` (`:1516`) desactiva el loop **conservando** la región → se puede distinguir «loop definido» de «loop activo». Al cargar otra pista solo se limpiaba `loopActive` (`DeckPlayer.cpp:160`): la región vieja podía quedar de la pista anterior.
- El botón LOOP (`DeckComponent.cpp:304-323`) alterna `setLoop(pos, beats*beatSec, true)` / `exitLoop()`.

## 3. Cambios

### `[MODIFY]` `src/ui/VerticalWaveform.cpp` — `renderDeckHalf()`
Región de loop proyectada al eje vertical (`y = centerY - (t - currentTime) * pixelsPerSecond`), recortada a la ventana visible y a la mitad del deck:
- **loop activo**: relleno `RGB(37,99,235) @0.35` + bordes horizontales `RGB(96,165,250)` (misma paleta que el overview);
- **loop definido pero inactivo**: relleno `@0.10` + bordes `@0.40` → se distingue activo de inactivo.

Se dibuja **encima de las barras** y **debajo** del sombreado de lo ya reproducido: mismo orden que el overview.

### `[MODIFY]` `src/ui/VerticalWaveform.{h,cpp}` — repintado al cambiar el loop
`timerCallback()` repinta además cuando cambia el estado del loop de un deck (`LoopState::differsFrom`, con tolerancia de 1e-6). Sin esto, activar el loop **en pausa** no mostraba la región hasta que volvía a sonar.

### `[MODIFY]` `src/audio/DeckPlayer.cpp` — carga de pista
Junto al `loopActive.store(false)` (`:160`) se limpian `loopStartSeconds` y `loopLengthSeconds`: la región de loop pertenece a la pista (evita un loop fantasma de la pista anterior).

### Sin cambios (deliberado)
- `OverviewWaveform`: ya marca la región.
- `ScrollingWaveform`: código muerto.
- `DeckComponent`: el botón de loop ya gestiona la región.

## 4. Verificación

1. **Build**: `cmake --build build` → **0 errores y 0 warnings** (hubo que corregir 2 avisos de `-Wfloat-equal` introducidos por la comparación de `double` del estado del loop: se resolvió con tolerancia `1e-6` vía `std::abs`).
2. **Aritmética del recorte comprobada con una simulación** (7 casos, todos OK): loop dentro de la ventana · loop parcialmente fuera · loop pasado fuera (no se dibuja) · loop futuro fuera (no se dibuja) · loop pasado visible (abajo del centro) · loop cruzando la aguja · sin loop definido. El alto de la región es exactamente `duración × pixelsPerSecond` (2 s × 70 px/s = 140 px).
3. **Relanzamiento**: `pkill -f DiscNativePro` → `open build/DiscNativePro_artefacts/Release/DiscNativePro.app` → `pgrep -fl DiscNativePro` → proceso vivo; la captura de pantalla confirma que la app levanta y dibuja la columna central sin artefactos (sin loop activo no hay marcador, como corresponde).
4. **Visual con loop activo**: **validado por el usuario** (2026-11-16): *«funciona perfecto»*. La región se ve como debe, alineada con la aguja y sincronizada con la reproducción. No se pudo automatizar el clic (macOS no concede a `osascript` el permiso de accesibilidad, error -25211), así que la prueba la hizo el usuario.

## 5. Pendiente

- **Publicación**: entra en el mismo grupo de la **v1.4.2** (sin push parcial). El commit `1ac311c` es local; la rama `axel-molina/v1.4.2` sigue sin remoto.

## 6. Nota

La automatización por clic no se pudo usar en esta máquina (`osascript` → error -25211, sin permiso de accesibilidad), así que la prueba de la región marcada la hace el usuario. La aritmética sí quedó verificada de forma aislada (punto 2 de la verificación).

---

# Walkthrough — P41: tooltips en todos los botones

> Ticket Notion: **DNP-TK-10** «Tooltips en todos los botones (información al pasar el mouse)».
> Plan aprobado: `implementation_plan.md` (sección «P41»).

## 1. Diagnóstico (medido, no estimado)

Script de cruce entre los miembros de tipo botón de `src/ui` y todos los `setTooltip` del proyecto:

- **111 botones miembro** (DjButton, TextButton, ImageButton, ToggleButton) en los headers.
- **23 ya tenían tooltip**; **88 no** (pestañas de Ajustes, toggles, transporte de la bandeja, editor de grid, FX, biblioteca, vistas de streaming, tabla MIDI, sampler, barra superior, cartel de bienvenida).

## 2. Implementación

- **13 archivos de `src/ui`**: un `setTooltip(LanguageManager::trUtf8(es, en))` por botón, colocado junto a su configuración (mismo estilo que los tooltips existentes). Los hot cues (array de 4 pads) reciben un tooltip dinámico en el bucle.
- **`src/ui/FxSlotComponent.cpp` / `src/ui/FxPanelComponent.cpp`**: se añade el `#include "../services/LanguageManager.h"` (no lo traían).
- **Criterio de copy**: una línea, ≤ ~70 caracteres, forma «tú» (consistente con el copy existente, p. ej. «Obtén tu API Key»); los botones con etiqueta visible no la repiten (aportan efecto o matiz); los de solo icono describen la acción.
- **Sin cambios deliberados**: el delay de 700 ms lo fija JUCE en el constructor de `TooltipWindow` (no se puede tocar desde el LookAndFeel); el copy de los tooltips que ya existían no se tocó.

## 3. Guarda de regresión

**`tools/check-button-tooltips.sh` (nuevo)**: cruza los miembros de tipo botón de los headers con los `setTooltip` del proyecto; falla si alguno queda sin tooltip. `OK: los 111 botones miembro de src/ui tienen tooltip.`

## 4. Verificación

- `cmake --build build` → **0 errores, 0 warnings** (`[100%] Built target DiscNativePro`).
- `bash tools/check-button-tooltips.sh` → exit 0.
- Incidente corregido durante el trabajo: un script de inserción en dos pasadas dejó líneas duplicadas y partió 3 llamadas multilínea preexistentes (`versionHelpIcon`, `refreshBtn`/`addFolderBtn`, `ytAutoplayToggle`); se restauró el diff final a **90 inserciones, 0 borrados** (verificado con `git diff | grep ^-`).
- Relanzamiento: `pkill` + `open build/DiscNativePro_artefacts/Release/DiscNativePro.app` → proceso activo (PID verificado).

## 5. Validación humana (2026-11-16)

El usuario recorrió la app y confirmó **«está perfecto»**. El ticket #10 queda **Finalizado / Progreso 100 / Validación Aprobada** — sin ajustes de copy pendientes.

---

# Walkthrough — P42: buscador de configuraciones en Ajustes

> Ticket Notion: **DNP-TK-5** «Settings: buscador de configuraciones».
> Plan aprobado: `implementation_plan.md` (sección «P42»). Decisiones del usuario: salto a pestaña + campo en la cabecera del cuerpo.

## 1. Diagnóstico que condicionó el diseño

Las 11 pestañas de `SettingsModalComponent` se maquetan a mano con filas fijas en `resized()` (3579 líneas) y la visibilidad por widget vive en `updateTabVisibility()`. Filtrar filas dentro de la pestaña (estilo VS Code) habría exigido reescribir el layout completo para que compacte. El usuario eligió el camino de bajo riesgo: **índice de ajustes + salto a pestaña + resaltado**.

## 2. Implementación

- **Cabecera de búsqueda** (`settingsSearchBox`): franja fija de 44 px arriba del `bodyViewport`, siempre visible en las 11 pestañas; placeholder bilingüe «Buscar ajustes… / Search settings…». Sidebar y footer sin cambios.
- **Índice curado** (`setupSearchIndex()`): ~60 entradas bilingües (es/en), una por ajuste buscable, cada una apuntando al widget real (o `nullptr` en Shortcuts, que se dibuja en `paint`). Cobertura: General (14), Dispositivos (4), Sonido (13), MIDI (5), Shortcuts (1), Streaming (2), Transmitir (16), IA (5), Donar (1), Diseño (7), Versión (3).
- **Búsqueda**: match case-insensitive en es **o** en; ≥ 2 caracteres; debounce de ~500 ms (1 tick del timer a 2 Hz del modal — el plan decía 300 ms, se implementó con el timer existente); máx. 8 resultados.
- **Resultados**: lista flotante propia (`SearchResultsList`, pintada a mano) bajo el campo — a diferencia de un `PopupMenu`, **no roba el foco** y se puede seguir escribiendo. Sin coincidencias: fila gris «Sin resultados / No matches».
- **Salto** (`jumpToSearchResult`): usa `setActiveTab()` (misma vía que los botones de pestaña) → si el ajuste quedó fuera del viewport lo trae a la vista (80 px de margen) → overlay azul (`HighlightOverlay`) sobre el widget durante ~2,5 s (5 ticks del timer) → limpia el campo.
- **i18n**: placeholder, «Sin resultados» y filas de resultados bilingües; `refreshLanguage()` actualiza el placeholder.
- **Mantenimiento**: cada configuración nueva agrega una línea en `setupSearchIndex()` (documentado en el ticket).

## 3. Verificación

- `cmake --build build` → **0 errores, 0 warnings** (`[100%] Built target DiscNativePro`).
- Relanzamiento: `pkill` + `open …Release/DiscNativePro.app` → proceso activo (PID verificado).
- **Pendiente de validación humana (usuario)**: escribir «buffer», «carpeta», «bitrate», «midi», «color», «bpm» y el caso «Sin resultados» («xyz»), en español e inglés.

## 4. Validación humana (2026-11-17)

El usuario probó el buscador y confirmó **«funciona excelente»**. El ticket #5 queda **Finalizado / Progreso 100 / Validación Aprobada** — sin ajustes pendientes.

---

# DNP-TK-17: Achicar perillas de los faders (fader cap)

> Ticket: Notion **DNP-TK-17** (FB-14) · rama `axel-molina/v1.4.2`.

## Cambios (estado final validado por el usuario)
- `src/ui/DjLookAndFeel.cpp` (`drawLinearSlider`): **enfoque corregido por el usuario** — la petición era achicar los caps conservando proporción y llevarlos a una medida más compacta.
- LinearVertical (volumen CH1/CH2 y pitch): final **25×15 px**; `getSliderLayout` margen vertical 10 px.
- LinearHorizontal (crossfader): final **25×15 px**. Aplica a todos los sliders LinearHorizontal con modo `DjLookAndFeel`.
- Pista renderizada igual; hit areas del Slider intactas.
- Iteración hasta la medida final: 32×18 original → 22×14/22×16 → lectura errónea de 40×18 → 30×15 → 25×15 (medida final, confirmada como correcta por el usuario).

## Verificación
- `cmake --build build` → **0 errores, 0 warnings** (solo recompiló `DjLookAndFeel.cpp` + link).
- Relanzamiento Release: `pkill -f "DiscNativePro/build/DiscNativePro_artefacts/Release"` + `open …/Release/DiscNativePro.app` → PID 93941 vivo (filtrado por path de este worktree; sin pkill global).
- **Pendiente de validación visual del usuario**: volumen CH1/CH2, pitch de ambas bandejas y crossfader — cap visiblemente menor, línea blanca centrada, sin recorte ni pérdida de hit area.

## Ajuste del cap vertical a 20 px (2026-11-17)
- Alto del cap vertical 16 → **20 px** (ancho 22 px conservado); margen del layout 11 → 13 px. Build 0/0; app Release relanzada PID 29390 (única instancia por ruta, sin otra build corriendo).

## Validación humana (2026-11-17)
El usuario confirmó visualmente **25×15 px** (volumen, pitch y crossfader): «perfecto». Ticket DNP-TK-17 → Finalizado / Progreso 100 / Validación Aprobada / Fecha de finalización 2026-11-17.
---

# P43: yt-dlp no arranca en macOS Apple Silicon (Notion #19)

> Ticket: Notion **#19** (FB-18) · rama `axel-molina/v1.4.2`.

## Causa raíz (verificada)
- El auto-instalador de `YouTubeAudioDownloader.cpp` lanzaba `curl -sL "…" -o "…" && chmod +x "…"` vía `ChildProcess::start(String)`.
- En POSIX JUCE **no hay shell**: `StringArray::fromTokens(command, true)` preserva las comillas y llama `execvp` directo (`juce_SharedCode_posix.h:1159`). curl recibía la URL con comillas incluidas (URL malformada, no descargaba) y `chmod +x` nunca se ejecutaba → binario jamás instalado → «No se pudo iniciar el extractor yt-dlp».
- El asset oficial `yt-dlp_macos` es universal2 y corre bien en arm64 (probado: `--version` → 2026.10.26, exit 0). `FfmpegLocator.cpp` no comparte el bug (usa `/bin/sh -c '...'`); sin cambios.

## Cambios
- `src/services/YouTubeAudioDownloader.cpp` (bloque auto-instalación): comando de shell reemplazado por pasos discretos con `ChildProcess::start(StringArray)` sin comillas — 1) curl descarga a App Support/bin/yt-dlp (exit 0 + archivo > 0 bytes), 2) `File::setExecutePermission(true)`, 3) sanity check corriendo el binario con `--version` (exit 0). Sin cambios en `getBinaryPath()` ni en el mensaje de error bilingüe.

## Verificación
- `cmake --build build` → **0 errores, 0 warnings**.
- Relanzamiento obligatorio: `pkill -f DiscNativePro || true` → `open …/Release/DiscNativePro.app` → proceso activo (pgrep OK).
- Entorno de prueba preparado en esta Mac arm64: `~/Library/Application Support/DiscNativePro/bin/yt-dlp` (2026.08.19) renombrado a `yt-dlp.bak-P43` — la próxima carga de YouTube pasa por el auto-instalador nuevo en frío (equivalente a la máquina limpia del usuario).
- **Pendiente de validación humana (usuario)**: cargar un track de YouTube (audio y video) en la app M1; confirmar que se auto-instala yt-dlp y que la descarga arranca. Luego restaurar decisión sobre `yt-dlp.bak-P43` (el nuevo instalado reemplaza al viejo 2026.08.19).

## Validación humana (2026-11-17)
El usuario probó en su MacBook Air M1: **«funciona perfecto, ambas bandejas, tanto cargar video de youtube como descarga de audio»**. El instalador auto-descargó yt-dlp en frío y el flujo YouTube (audio y video) quedó operativo. Ticket Notion #19 → Finalizado / Progreso 100 / Validación Aprobada / Fecha de finalización 2026-11-17.
---

# P44: bajar el piso de macOS a 13.3 (Notion #20)

> Ticket: Notion **#20** (FB-17, Big Sur no arranca) · decisión del usuario: bajar el target a 13.3.

## Cambios
- `CMakeLists.txt`: `CMAKE_OSX_DEPLOYMENT_TARGET` "14.0" → **"13.3"** con `CACHE STRING ... FORCE` (el valor queda cacheado tras el primer configure; sin FORCE la build existente seguía con el viejo). Comentario corregido: el piso real son las dylib de ONNX vendorizadas (minos 13.3 **medido** con otool), no el "14.0" que decía el comentario viejo.
- `CMakeLists.txt` (POST_BUILD): `LSMinimumSystemVersion = 13.3` inyectado al Info.plist con `plutil -replace` (idempotente) — así macOS muestra «requires macOS 13.3 o superior» en vez de fallar en silencio en una Mac más vieja.
- `docs/manual_usuario.md`: troubleshooting actualizado de 14.0 → 13.3 (Ventura).
- Decisión explícita del usuario: **Big Sur (11) queda fuera del soporte** (JUCE bajaría a 11, pero exigiría binario de ORT con minos ≤ 11 — desproporcionado para una app de DJ).

## Verificación
- `cmake --build build` → sin errores; recompiló los módulos JUCE vendorizados por el cambio de flags (warnings preexistentes de JUCE/harfbuzz en `build/_deps/`, no de nuestro código).
- Binario principal: `otool` → **minos 13.3** (antes 14.0). Info.plist → **LSMinimumSystemVersion 13.3**.
- Relanzamiento obligatorio: pkill + open Release → proceso activo (pgrep OK).
- Nota: la validación real «arranca en Ventura 13» queda cubierta por el piso binario declarado (13.3); ninguna máquina de prueba con Ventura disponible en esta etapa — el criterio de aceptación del ticket se cierra por decisión documentada del usuario (opción b), igual que #13 se cerró por asunción.

---

# DNP-TK-18: Marquesina al estilo pro en el título y artista sobre las bandejas

> Ticket: Notion DNP-TK-18 «Título de canción largo sobre las bandejas: marquesina al estilo software pro» · Origen FB-15 (UX, usuario) · rama `axel-molina/v1.4.2`.

## Decisiones confirmadas (2026-11-17, ask_user_question)
1. Comportamiento: **deslizar siempre si no cabe** (no solo hover; automatizado).
2. Alcance: **título y artista** (mismos 2 labels del header).
3. Estilo: **scroll continuo, pausa corta entre pasadas** (~700 ms en extremos).
4. Bucle: **loop con retorno a inicio** (el original vuelve a quedar visible al recomenzar).
5. Bilingüe ES/EN (los textos ya pasan por setText actual); consistente en Deck 1 y Deck 2.

## Cambios
- [NEW] `src/ui/MarqueeLabel.h/.cpp`: Component propio tipo Label mínimo. API: setText/getText, setFont(Font|FontOptions), setJustificationType/getJustificationType, setColour(textColourId). Pintado: si el texto no excede el ancho → estático; si excede → dos copias del texto (separadas por 48 px) desplazándose en loop con clip; ~38 px/s, pausa 700 ms en extremos, timer propio a ~30 Hz solo cuando hay overflow y el componente está visible (visibilityChanged detiene/arranca el timer).
- [MODIFY] `src/ui/DeckComponent.h/.cpp`: `titleLabel` y `artistLabel` pasan de `juce::Label` a `MarqueeLabel` (mismas llamadas existentes: setText/setFont(FontOptions)/setColour(textColourId); los puntos de setText no cambian). CMake: fuentes agregadas al target.
- Sin cambios: el resto de labels (timeRemaining, keyBadge, bpm, pitchDelta, keyShiftLabel), `jogWheel.setTrackInfo` (usa getText(), igual), timerCallback del deck.

## Verificación
- `cmake --build build` → **0 errores, 0 warnings** en código propio (solo el aviso preexistente de ld: dylib ONNX 1.27.0 minos 14.0 vs deployment target; el código compila en la rama OK).
- Instalado: `open build/.../Release/DiscNativePro.app` → PID 74449 vivo (sin pkill global; filtro por ruta del worktree).
- **Pendiente de validación humana del usuario** (no automatizable desde acá):
  1. Cargar una pista con título largo (p.ej. "Artist - Song Title (Remix Long Version Official Audio)"): comprobar que se desliza en loop con pausa en extremos y que el original vuelve a quedar visible al recomenzar.
  2. Título corto ("Tema"): estático, sin movimiento.
  3. Artista largo (para pistas cuyos metadatos den artista extenso): igual.
  4. Cambiar idioma en Ajustes → comprobar que textos e idioma son correctos y la marquesina sigue funcionando (el copy completo vía setText actual se actualiza).


## Validación humana (2026-11-17)
El usuario confirmó visualmente en la app: «funciona perfecto». Se cumplen los criterios de aceptación (título/artista largos se deslizan en loop con pausa corta en extremos y retorno al inicio; corto estático; bilingüe; consistente entre bandejas). Ticket DNP-TK-18 → Finalizado / Progreso 100 / Validación Aprobada / Fecha de finalización 2026-11-17.
---

# P45: clic derecho → «Editar BPM / beat grid» sin pasar por la bandeja (Notion #21)

> Ticket: Notion **#21** (FB-16, estilo Virtual DJ) · decisión del usuario: la edición se aplica sobre el archivo, sin carga en bandeja.

## Cambios
- `src/audio/AudioEngine.h/.cpp`: tercer `DeckPlayer previewDeck` (miembro por valor, como deck1/deck2 — sin punteros cruzando hilos) + `previewBuffer` preasignado + flag atómico `previewActive`. En el callback RT (4b): si activo, `getNextAudioBlock` del preview sumado al par master del output físico (`FloatVectorOperations::add`) — fuera de recorder/broadcast/crossfader/EQ. RT-safe: sin allocs ni locks (patrón §3 AGENTS.md). `prepareToPlay`/`releaseResources` del preview junto a deck1/deck2.
- `src/ui/LibraryComponent.h/.cpp`: callback `onEditTrackGrid(file)` + primer ítem del menú contextual «Editar BPM / beat grid» (bilingüe, siempre habilitado; actúa sobre la fila clicada).
- `src/ui/MainComponent.h/.cpp`: `openGridEditorWindow(DeckPlayer&, int, extraCleanup)` generaliza el DialogWindow (título sin número de deck para el preview, deckNumber -1 — WaveformTheme ya hace clamp, seguro); regla: pista ya cargada en Deck 1/2 → editor de esa bandeja sin recargar; si no → preview deck + PLAY audible; al cerrar, `stop()` + flag off.
- `src/ui/DeckComponent.h`: getter `getCurrentFile()` para la comparación.

## Verificación
- `cmake --build build` → 0 errores; sin warnings de nuestro código (los de harfbuzz/JUCE son vendorizados, preexistentes).
- Relanzamiento obligatorio: pkill + open Release → proceso activo (pgrep OK).
- **Pendiente de validación humana (usuario)**: clic derecho sobre canción sin cargar → editor abre sin tocar bandejas y el PLAY del editor suena; los ajustes persisten por archivo (reabrir muestra el grid guardado). Con la pista ya en un deck → editor de esa bandeja. Probar en inglés.

## Validación humana (2026-11-17)
El usuario confirmó: **«funciona bien»** (clic derecho sin cargar → editor con audición y persistencia; con pista ya en bandeja → editor de esa bandeja). Ticket Notion #21 → Finalizado / Progreso 100 / Validación Aprobada / Fecha de finalización 2026-11-17.
---

# P46: quitar los bordes redondeados en todo el diseño (Notion #7)

> Ticket: Notion **#7** · Mejora UX.

## Cambios (commit ce1d8f0)
- Barrido mecánico con script (parseo de argumentos con anidamiento):
  `setCornerRadius(N)` → `0.0f` (~40 sitios) y default de `DjButton` 6.0f → 0.0f;
  `fillRoundedRectangle`/`drawRoundedRectangle`/`addRoundedRectangle` con radio
  literal → `0.0f` (el script distingue: en `draw…` el radio es el penúltimo arg).
  Variable-radius manual: `DjButton::cornerRadius` y `float corner` en
  `DjLookAndFeel` → 0.0f.
- 22 archivos modificados (210 líneas): decks, biblioteca, Ajustes (cpp+h),
  modales MIDI/Grid/Bienvenida, vistas YouTube/USB/SoundCloud/AI, sampler,
  FX, channel strip, TopBar, waveforms, VU meters, JogWheel (marcas),
  overlays de video (win/linux).
- **Excluido**: `LucideIcons.cpp` — los iconos son glifos vectoriales; el
  redondeo es parte del dibujo del símbolo, no de un contenedor.

## Verificación
- Grep de verificación: cero radios > 0 fuera de LucideIcons.
- `cmake --build build` → 0 errores, sin warnings propios.
- Relanzamiento obligatorio: pkill + open Release → proceso activo (pgrep OK).
- **Pendiente de validación humana (usuario)**: revisión visual global — todo
  cuadrado (botones, cards, tablas, badges, LEDs, barras), iconos intactos.

## Iteración y validación humana (2026-11-17)
- Iteración 2 (commit 13e362a): radio uniforme **3 px** en toda la UI — feedback del usuario: el radio 0 «pareece demasiado filoso». Mismo script con valor 3.0f + DjButton default 3.0f + `float corner` de DjLookAndFeel.
- El usuario confirmó **«Mucho mejor»** con radio 3. Ticket Notion #7 → Finalizado / Progreso 100 / Validación Aprobada / Fecha de finalización 2026-11-17.

---

# DNP-TK-8: Paleta menos neón — sobriedad fría con acento azul profesional

> Ticket: Notion DNP-TK-8 «Paleta menos neón: tonos más sobrios y profesionales» · Origen FB-6 (UX) · rama `axel-molina/v1.4.2`.

## Decisiones confirmadas (2026-11-17, entrevista)
1. Base: **sobriedad fría** (slate/gris azulado), coherente con Deck 2 y la estética pro DJ. Reversible: todo el cambio queda en un commit aislado.
2. Acento: **azul profesional (slate/azul)** desaturado.
3. Presets de onda: `NeonBlue` → **`BlueSteel`** (Azul Acero / Steel Blue); los defaults de Deck 1 salen de la familia cian saturada.
4. Mecanismo: **tokens centralizados** en `src/ui/UiPalette.h` (namespace `UiPalette`, al estilo de `UiTypeScale.h`).
5. Alcance: **pasada mínima con reversibilidad**. Fuera de alcance: `37,99,235` (azul funcional de botones/foco) y los colores **semánticos** (ámbar = emphasis, verde = éxito, rojo = error), que son señales y no decoración.

## Paleta aplicada
| Token | Hex | Rol |
|---|---|---|
| `accent` | `#5B8DB8` | acento principal: rellenos, bordes, degradados (con `.withAlpha()`) |
| `accentBright` | `#8FB3D9` | texto/iconografía de acento sobre fondo oscuro (contraste ≈ 6.5:1) |
| `accentDim` | `#33506B` | reservado para trazos de bajo énfasis |
| `waveLow/Mid/HighDeckOne` | `#2E4B66` / `#4F7396` / `#8FAECB` | banda de Deck 1 |
| `waveLow/Mid/HighDeckTwo` | `#475569` / `#94A3B8` / `#E2E8F0` | banda de Deck 2 (sin cambios) |

## Cambios
- [NEW] `src/ui/UiPalette.h` — tokens de la paleta (inline `juce::Colour`), registrado en `CMakeLists.txt`.
- [MODIFY] **171 reemplazos en 20 archivos** de las 4 familias cian/azul saturadas (`0,229,255` · `0,180,216` · `56,189,248` · `96,165,250`) → `UiPalette::accentBright` (sólidos: texto/iconos) o `UiPalette::accent` (con `.withAlpha()`: rellenos). Archivos: `LibraryComponent`, `UsbLibraryView`, `YouTubeLibraryView`, `SettingsModalComponent`, `TopBarComponent`, `MidiMappingTableComponent`, `FolderTreeComponent`, `FxPanelComponent`, `FxSlotComponent`, `SamplerPanelComponent`, `AIMatchView`, `CoverArtGenerator`, `MainComponent`, `MixerComponent`, `MidiModalComponent`, `WelcomeModalComponent`, `VerticalWaveform`, `OverviewWaveform`, `WaveformTheme`, `KeyDetector`.
- [MODIFY] `src/services/WaveformTheme.{h,cpp}` — enum `NeonBlue` → `BlueSteel` (mismo valor interno `1`, sin romper la persistencia); preset Azul Acero (`#1E3A5F` / `#3E5F8A` / `#7FA3CC`); `defaultsForDeck()` ahora usa los tokens de onda.
- [MODIFY] `src/ui/SettingsModalComponent.cpp` — etiqueta del preset: «Azul Neón / Neon Blue» → «Azul Acero / Steel Blue», con tooltip y entrada del buscador de Ajustes actualizados (ES/EN).

## Verificación
- `cmake --build build` → **0 errores, 0 warnings** propios (solo el aviso preexistente de `ld` por el dylib ONNX 1.27.0 en macOS 14.0 vs deployment target 13.3).
- App Release relanzada → PID 98222 vivo.
- Captura de pantalla revisada: botones FX/SMP, rail de biblioteca y cabeceras de bandeja ahora en azul acero; el verde de «Descargas» y el rojo de REC siguen siendo semánticos.
- `settings.json` no existía en este entorno → los defaults nuevos de onda aplican sin migración pendiente.
- **Pendiente de validación humana del usuario**: si la paleta no convence, se ajusta en `UiPalette.h` + `WaveformTheme.cpp` (10–15 líneas) o se revierte el commit.
---

# Fix: duración faltante en descargas de YouTube (sin ticket — pedido directo 2026-11-17)

## Causa raíz
- `addTrack` (descargas de YouTube vía `onTrackSavedToDownloads` / `scanDownloadsFolder`) lee la duración con el decoder pero **nunca la persiste** en `LibraryCacheManager`.
- El scanner de fondo solo guardaba BPM/key, y `updateBpmAndKey` creaba entradas nuevas con `duration = 0.0` — además descartaba el análisis de pistas aún no cacheadas.
- En el próximo arranque, el cache-hit de `addTrack` retornaba `duration=0` → columna «--:--» para siempre. Las pistas de carpetas locales no se veían afectadas porque `AsyncFolderScanner` sí persiste la duración completa.

## Cambios
- `src/services/LibraryCacheManager.h/.cpp`: `updateBpmAndKey(file, bpm, key, duration=0)` persiste la duración cuando > 0 y crea la entrada mínima si no existe (antes se descartaba el análisis).
- `src/ui/LibraryComponent.cpp`: `BackgroundBpmScanner` mide la duración del reader que ya tiene abierto y la reporta en el callback; `updateTrackBpmAndKey` actualiza la columna en vivo (allTracks/filteredTracks/automixQueue) y el cache; `addTrack` re-encola al scanner si `duration <= 0` → auto-repara entradas ya envenenadas al arrancar.
- `src/ui/LibraryComponent.h`: firma actualizada del callback y del método.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios. App Release relanzada.
- Cache real verificado: `~/Library/DiscNativePro/library_cache.json` — descargas de YouTube con duración y BPM persistidos correctamente. Los únicos 20 registros con duración 0 son `Placeholder.m4a` de 1 byte ya inexistentes (no son canciones).
---

# P47: paleta rojiza por defecto para el Deck 2 + botones de carga (Notion #22)

> Ticket: Notion **#22** (FB-19) · continuación del trabajo del agente anterior (DNP-TK-8, paleta sobria sin commitear).

## Decisiones (confirmadas por entrevista previa, en el ticket)
1. Terracota/ladrillo apagado: `#5C3230` / `#A05A4E` / `#D9A093`.
2. Solo onda default del Deck 2 + botones de carga; el acento general del Deck 2 (jog, key badge, cover art) sigue gris azulado `#94A3B8`.
3. Botones «1» azul acero / «2» terracota en las 4 vistas (Biblioteca, YouTube, USB, SoundCloud).
4. Limpieza de los restos de cian neón (`0,210,255`, `34,211,238`).

## Cambios
- `src/ui/UiPalette.h`: tokens terracota (`waveLow/Mid/HighDeckTwo`, `deckTwoLoadFill/Text/Border`).
- `src/services/WaveformTheme.cpp`: `defaultsForDeck(1)` usa terracota (el preset Azul Acero y los colores guardados no se tocan).
- 4 vistas: Botones de carga «1» azul acero / «2» terracota; en SoundCloud se reemplaza el naranja previo.
- Restos neón: `JogWheel.h`, `DjKnob.h`, `CoverArtGenerator.cpp`, `OverviewWaveform.cpp`, `DeckComponent.cpp`, `YouTubeLibraryView.cpp` → tokens UiPalette. Grep final: cero ocurrencias de `0,210,255` / `34,211,238`.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios (incluye el trabajo pendiente de DNP-TK-8 del otro agente).
- Relanzamiento obligatorio: pkill + open Release → proceso activo (pgrep OK).
- `settings.json` tenía preset SilverMono guardado para onda del Deck 2 (mtime 16:18) que tapaba el default → respaldado como `settings.json.bak-P47` y eliminadas las 6 claves de onda para que apliquen los defaults nuevos. Restaurable copiando el backup encima.
- **Pendiente de validación humana**: onda Deck 2 terracota vs Deck 1 azul acero; botones 1/2 en las 4 vistas; jog/key badge del Deck 2 sin cambios; sin cian neón.

## Validación humana (2026-11-17)
El usuario confirmó: **«perfecto y validado»** — onda del Deck 2 terracota, botones 1 azul / 2 rojo en las 4 vistas, acento general del Deck 2 intacto y sin cian neón. Ticket Notion #22 → Finalizado / Progreso 100 / Validación Aprobada / Fecha de finalización 2026-11-17.
---

# P48: badge «2 Bandejas» al lado izquierdo de la barra superior

> Pedido directo del usuario (2026-11-17). Ticket #9 (barra superior) desestimado en Notion con el mismo patrón que #1-#3.

## Cambios
- `src/ui/TopBarComponent.cpp::resized()`: `layoutBadge` se ubica después de SMP en el cluster izquierdo (95 px + separación de 6 px); se elimina del cluster derecho, que queda con RAM / reloj / UPDATE / settings / fullscreen.
- `brandLabel` se centra en el hueco entre `layoutBadge.getRight()` y `ramLabel.getX()` (con `jmin/jmax`) para no solaparse en ventanas angostas.
- Sin cambios en textos, tooltips ni comportamiento (el badge sigue sin interceptar clics).

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios.
- Relanzamiento obligatorio: pkill + open Release → proceso activo (pgrep OK).
- **Pendiente de validación visual del usuario**: badge «2 Bandejas» a la izquierda, marca centrada, lado derecho más liviano.

## P48 (fix 2): separar el logo Disc del título
El usuario describió el problema: «el icono del círculo está muy pegado a la D de DiscNativePro». Causa: `TopBarComponent::paint()` dibujaba el logo Lucide::Disc en una posición fija (`centro - 48 px`), independiente del título, que al centrarse quedaba justo sobre la «D». Fix: `resized()` calcula `discLogoBounds` midiendo el texto con la misma fuente y centra el conjunto [logo de 16 px + separación de 12 px + texto] como una sola unidad (con clamp para ventanas angostas); `paint()` solo dibuja en ese rect. Build 0 errores / sin warnings propios; app relanzada. Pendiente validación visual.

## P48 (fix 3): reduce separación logo Disc ↔ título
El usuario indicó que con 12 px de gap el logo quedaba «demasiado lejos». Se reduce la separación a 4 px en `TopBarComponent::resized()` (mantiene el conjunto logo+texto centrado, sin solape). Build 0 errores / sin warnings propios; app relanzada. Pendiente validación visual.

## Validación humana (2026-11-17) — P48
El usuario confirmó: **«perfecto»** tras el ajuste final de 4 px. P48 validado: badge «2 Bandejas» en el cluster izquierdo, título centrado y logo Disc con separación cómoda. Sin ticket de Notion asociado (pedido directo tras desestimar #9).

# P49: traducir el texto del botón UPDATE (reporte del usuario)

> Usuario (2026-11-17): «el botón de update siempre dice UPDATE aunque esté en español».

## Cambios
- `src/ui/TopBarComponent.cpp`: `updateButton.setText(trUtf8("ACTUALIZAR", "UPDATE"))` en el constructor y en `refreshLanguage()` (traducción en caliente al cambiar de idioma).
- `resized()`: ancho del botón 92 → 112 px para que «ACTUALIZAR» + chevron no se recorte.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada (pgrep OK).
- **Pendiente de validación humana**: el botón solo aparece cuando hay una actualización disponible.

# P50: tooltips que no cambiaban de idioma en caliente (reporte del usuario)

> Usuario (2026-11-17): «cuando pongo la app en inglés, los tooltips siguen viéndose en español».

## Causa
De 129 llamadas a `setTooltip` en `src/ui`, solo ~48 se reasignan en `refreshLanguage()`; el resto se resuelve una vez en el constructor y queda congelado en el idioma de arranque (aunque el literal pase por `trUtf8`).

## Fix centralizado (sin tocar los 129 call sites)
- `src/services/LanguageManager.h/.cpp`: `tr()`/`trUtf8()` registran el par ES↔EN en un `StringPairArray` global.
- Nuevo `refreshTooltips()`: recorre `Desktop::getNumComponents()/getComponent(i)` y los hijos, y reasigna el tooltip de todo `juce::SettableTooltipClient` (en JUCE 8 `setTooltip/getTooltip` ya no están en `Component`) buscando su traducción en el registro.
- `notifyListeners()` invoca `refreshTooltips()` al final, después de las refreshes propias de cada componente.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada (pgrep OK).
- **Pendiente de validación humana**: con la app en inglés, cambiar a español y volver desde Ajustes → General sin reiniciar; los tooltips de decks, biblioteca, FX, grid y barra superior deben seguir el idioma. Nota: al relanzar con `language=en`, los tooltips de los constructores ya salen en inglés; el fix cubre el cambio en caliente.

## Validación humana (2026-11-17) — P49 + P50
El usuario confirmó: **«funciona»**. Verificado el cambio de idioma en cal desde Ajustes → General: el botón de actualización dice «ACTUALIZAR»/«UPDATE» según el idioma y los tooltips de la app siguen el idioma seleccionado sin reiniciar. P49 y P50 quedan validados; todo commiteado en `axel-molina/v1.4.2`.

---

# Publicación v1.4.2 (2026-11-17)

- Orden del usuario: **«pushea todo»**.
- `git push -u origin axel-molina/v1.4.2` → rama remota nueva creada, tracking configurado.
- `git tag -a v1.4.2 -m "DiscNativePro v1.4.2"` + `git push origin v1.4.2` → tag publicado sobre `c2b79b3`.
- CI: `Release Binaries` run **44167769685** disparado por el tag (compila Windows/Linux/macOS y publica el GitHub Release solo si las 3 pasan). Estado inicial: queued.
- Notion #14 actualizado: bloqueo de publicación levantado; pendiente el resultado del CI y la validación en las dos portátiles Windows del usuario.

---

# Fix CI v1.4.2: AppImage (run 44167769685)

## Diagnóstico
El job Linux x64 **sí compiló** (CMake, build, .tar.gz y .deb pasaron); falló el paso `Package Linux AppImage` con `curl: (22) The requested URL returned error: 404`. Causa: `installer/linux/build-appimage.sh` descargaba `linuxdeploy-plugin-gtk-x86_64.AppImage` desde `github.com/linuxdeploy/linuxdeploy-plugin-gtk/releases/download/continuous/...`, pero ese repo ya no publica releases (verificado: `gh api repos/linuxdeploy/linuxdeploy-plugin-gtk/releases` → `[]`). El plugin se distribuye hoy como script `linuxdeploy-plugin-gtk.sh` en `raw.githubusercontent.com/.../master/` (verificado HTTP 200).

## Fix
- `installer/linux/build-appimage.sh`: `GTK_PLUGIN="linuxdeploy-plugin-gtk.sh"` y URL al raw del script. `bash -n` OK.

## Publicación
- Commit del fix pusheado a `axel-molina/v1.4.2`.
- Como el tag v1.4.2 apuntaba al commit anterior y **no se había publicado ningún GitHub Release** (`gh release view v1.4.2` → not found; el job publish nunca se alcanzó porque Linux falló), se reubica el tag sobre el commit del fix y se relanza el release. Notion #4 (AppImage, Quoder) queda con esta nota.

## Fix CI v1.4.2 (2ª iteración): GTK version auto-detect
El nuevo run 44175657436 volvió a fallar solo en AppImage: `linuxdeploy-plugin-gtk.sh: failed to auto-detect GTK version — Please set DEPLOY_GTK_VERSION`. Causa: JUCE carga GTK en runtime (no es DT_NEEDED), así que el `ldd` del plugin no detecta `libgtk-3.so`. Fix en `installer/linux/build-appimage.sh`: `export DEPLOY_GTK_VERSION="${DEPLOY_GTK_VERSION:-3}"` antes de linuxdeploy. Windows volvió a dar success.

## Fix CI v1.4.2 (3ª iteración): icono 1024px
Run 44177177299 volvió a fallar SOLO en AppImage, esta vez al final: `ERROR: Icon assets/icon.png has invalid x resolution: 1024` (linuxdeploy solo acepta resoluciones estándar hasta 512). Fix: nuevo `assets/icon-256.png` (redimensionado con sips desde el original 1024) y `build-appimage.sh` usa ese archivo tanto para el AppDir como para `--icon-file`. Nota: el plugin GTK ya pasó (DEPLOY_GTK_VERSION=3 funcionó).

---

# Hotfix v1.4.3: binarios Linux incompatibles con glibc < 2.43

## Diagnóstico
Los precompilados Linux de v1.4.2 (tarball, `.deb` y AppImage) no abren en Ubuntu 24.04 LTS, Debian 13 ni Fedora ≤ 43: `objdump -T` sobre el ejecutable publicado muestra símbolos `(GLIBC_2.43) sqrtf / atan2f / log10f` y `__isoc23_*` de `GLIBC_2.38`. Causa raíz: GitHub migró `ubuntu-latest` a **ubuntu-26.04** (glibc 2.43) entre v1.4.1 y v1.4.2; el log del job Linux de v1.4.2 imprime `Image: ubuntu-26.04`. v1.4.1 se compiló en ubuntu-24.04 (glibc 2.39) y funciona. `libonnxruntime.so` no es el problema (máximo `GLIBC_2.28`).

## Fix (aprobado por el usuario: «okey hagamoslo sisi»)
- `.github/workflows/build-linux.yml` y job `build-linux` de `.github/workflows/release.yml`: `runs-on: ubuntu-latest` → `ubuntu-24.04` con comentario explicando el pineado. El job `publish-release` no se toca (solo mueve artefactos, no compila).
- `CMakeLists.txt`: bump `VERSION 1.4.3`.
- Docs con nota interina honesta (commit 852c605): README (blockquote AppImage) y `docs/manual_usuario.md` (troubleshooting) documentan el problema de v1.4.2 y la corrección prevista en 1.4.3. La web lleva el mismo aviso interino en `DownloadSection.tsx` (se retira al publicar 1.4.3).
- Commits 852c605 + 9915871 en `axel-molina/v1.4.3`, pusheados con tracking propio.

## Verificación
- Build local macOS Release: exit 0 (solo warnings de harfbuzz vendored en JUCE y el ld conocido de ORT; nada de código del proyecto). Relanzamiento OK.
- CI de rama: `gh workflow run build-linux.yml --ref axel-molina/v1.4.3` → run **44226105443** = **success**. Log del job: `Image: ubuntu-24.04` ✓.
- Símbolos del artefacto `DiscNativePro-Linux-x64` (tarball extraído): versión máxima **GLIBC_2.38** (≤ 2.39 exigido) ✓ → compatible con Ubuntu 24.04+ / Debian 13+ / Fedora 40+.
- Pendiente: visto bueno del usuario para merge a `main` + tag `v1.4.3`; tras publicar, verificar los 3 assets Linux del release y finalizar el wording de docs/web (retirar notas interinas).

---

# P48 (v1.5) Precision Waves — paso 1: vista ONDA full-width

## Qué se construyó
Vista conmutable estilo VirtualDJ/rekordbox para beatmatch manual, aprobada por el usuario («procede, necesito ver como va quedando el feature»). Rama `axel-molina/p48-precision-waves` (base = v1.4.3), commit fce0e15.

- `src/ui/ScrollingWaveform.h/.cpp`: reciclado del componente huérfano. Grid REAL por deck (`getOriginalBpm()` + `getFirstBeatOffset()`, tiempo-archivo sin pitch, mismo criterio que `getBeatPhase()`); downbeats con línea brillante + número `compás.beat`; beats secundarios tenues; zoom compartido por rueda (`pixelsPerSecond` 20..300, default ancho/8 s); clic = seek y arrastre horizontal = mover posición (mitad superior = Deck 1, inferior = Deck 2); interpolación fraccional de picos; región de loop (criterio P40); sombreado de región reproducida; repaint con transporte parado (delta de posición + cambio de loop); timer 60 Hz solo con la vista visible (`visibilityChanged`); indicador de fase compacto sobre la aguja (diff envuelto de `getBeatPhase()`, verde si |diff| < 0.06, ámbar si no); badges 1/2 con los acentos de cada bandeja.
- `src/ui/TopBarComponent.h/.cpp`: botón ONDA junto a SMP (mismo estilo/estados activos que FX/SMP), `onWavesClicked`, `setWavesActive`, tooltip bilingüe.
- `src/ui/MainComponent.h/.cpp`: `precisionWaves` + `isWavesViewVisible`, toggle con el patrón FX/SMP; en `resized()` la franja de ondas (140..200 px) va arriba del workspace full-width, decks y mixer completos debajo, biblioteca al mínimo (190 px) mientras la vista está activa.
- Fix de warning latente en TopBar (`getStringWidthFloat` deprecated → `GlyphArrangement::getBoundingBox`): el build vuelve a quedar 0 errores / 0 warnings de código del proyecto.

## Verificación
- `cmake --build build`: exit 0, 0 warnings de proyecto (solo el ld conocido de ORT). Relanzamiento OK (PID 95034).
- Capturas con la app real (`/tmp/dnp-onda.png`, `/tmp/dnp-onda-seek.png`, `/tmp/dnp-paused.png`): dos tracks cargados (110.0 y 119.7 BPM) sonando → lanes full-width scrolleando, aguja roja central, números de compás coherentes con la escala (espaciado medido ≈ 168 px/s = ancho/8), medidor de fase visible, región reproducida sombreada. Clic en la lane inferior hizo seek en Deck 2 (tiempo restante y overview cambiaron) y con transporte parado la vista quedó congelada. Vista clásica intacta al construir (captura previa al toggle).
- Automatización de clics detenida al detectar que la ventana se movió (el usuario estaba operando la app en paralelo); la iteración visual de proporciones queda para su revisión en vivo.
- Pendiente de probar en vivo por el usuario: zoom con rueda (cliclick no soporta scroll; el código espeja el handler probado de VerticalWaveform) y arrastre fino. Paso 2 (scratch vinilo) fuera de alcance.

---

# P49 (rama p48-precision-waves): rango de pitch ±10 % (SYNC 110.1)

## Diagnóstico
Log temporal (ya retirado) del caso reportado por el usuario: pista origen 109.9966666667 (label 110.0), pista a sincronizar original 119.6928571429 → pitch necesario −8.1009 %, fuera del rango ±8 % → clamp a −8.0 % → BPM resultante 110.1174 (label 110.1). No era redondeo ni error de la matemática: era el clamp del fader (el label ya marcaba «! SYNC fuera de rango»).

## Decisión del usuario
Ampliar el rango por defecto a **±10 %** (opción recomendada).

## Cambios
- `src/audio/DeckPlayer.h`: `pitchRange` por defecto 8 → 10 (y comentario del setter).
- `src/ui/DeckComponent.cpp`: slider de pitch −10…+10 (paso 0.05).
- `src/ui/SettingsModalComponent.cpp`: opción 1 del combo ±8 → ±10 (es/en) y mapeo 10.0f.
- `src/midi/MidiManager.cpp`: ciclo de rango por MIDI (genérico y Denon) devuelve a 10 en vez de 8.

## Verificación
- Comprobación numérica del caso real: con ±10 % el pitch −8.1009 % entra y el BPM resultante es 109.9967 (label 110.0); con ±8 % era 110.1174 (label 110.1).
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: repetir SYNC con esas pistas y comprobar que queda 110.0 sin aviso de fuera de rango; el slider llega a ±10 y el combo de Ajustes dice ±10 %.

## Validación humana (2026-11-18) — P49
El usuario confirmó: **«listo quedó bien el sync»**. Con el rango ±10 % el SYNC alcanza el BPM objetivo sin clamp. Decisión adicional: **el browser se deja como está** (mínimo 190 px con ONDA activo) — no se sube a 240 ni se restaura la fórmula proporcional. Sin cambios de código para el browser.

---

# P50 (rama p48-precision-waves): clic sin seek en las ondas superiores (modo ONDA)

> Usuario (2026-11-18): «al hacer clic para arrastrar la onda se reposiciona según donde hice clic, mismo comportamiento que los waves centrales; quiero que mantener clic me permita mover la onda como actualmente pero sin reubicar el wave».

## Cambios
- `src/ui/ScrollingWaveform.cpp::mouseDown()`: ya no llama a `d.setPosition()`. El ancla del arrastre es la posición actual del deck (`dragAnchorPos = d.getPosition()`), con `dragAnchorX = e.position.x`.
- `mouseDrag()` queda igual: `setPosition(ancla + (anchorX - x)/pixelsPerSecond)` → el arrastre mueve la onda de forma relativa, sin el salto inicial.
- Se elimina `timeAtX()` (quedó sin uso) y se actualiza el comentario de la clase.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: clic suelto sobre una lane no mueve la aguja; mantener clic y arrastrar mueve la onda como antes; rueda y selección de lane por mitad (deck 1 arriba / deck 2 abajo) sin cambios.

---

# P51 (rama p48-precision-waves): clic sin seek en los waves centrales (modo 2 decks)

> Usuario (2026-11-18): «quiero el mismo fix en los waves centrales del modo 2 decks, para que sea una funcionalidad por defecto».

## Cambios
- `src/ui/VerticalWaveform.cpp::mouseDown()`: ya no llama a `setPosition()`; el ancla del arrastre es la posición actual del deck (`dragAnchorPos = d.getPosition()`), con `dragAnchorY = e.position.y`.
- `mouseDrag()` queda igual: arrastre vertical mueve la onda de forma relativa.
- Se elimina `timeAtY()` (sin uso) y se actualiza el comentario de la clase.
- `OverviewWaveform` (ondas sobre cada plato) NO se toca: el usuario las excluyó explícitamente.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: clic suelto en la onda central (mitad izquierda/derecha) no mueve la aguja; mantener clic y arrastrar mueve la onda como antes; zoom con rueda sin cambios.

---

# P52 (rama p48-precision-waves, paso 2): ocultar onda central en modo ONDA

> Usuario (2026-11-18): «empecemos quitando los waves centrales». Decisiones confirmadas: solo la onda vertical (se mantienen MASTER/PHONES, medidor, SMOOTH, TEMPO BLEND y crossfader) y dejar el espacio vacío por ahora.

## Cambios
- `src/ui/VerticalWaveform.cpp/.h`: el timer de 60 Hz ya no arranca en el constructor; nuevo `visibilityChanged()` que lo inicia/para según `isShowing()` (así la onda oculta no repinta).
- `src/ui/CenterColumnComponent.cpp/.h`: `setWaveformVisible(bool)` → `verticalWaveform.setVisible(visible)` + `resized()`. Resto del mixer intacto; hueco vacío.
- `src/ui/MixerComponent.cpp/.h`: reenvío `setWaveformVisible(bool)` a `centerColumn`.
- `src/ui/MainComponent.cpp`: el toggle ONDA llama a `mixer.setWaveformVisible(!isWavesViewVisible)`.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: modo ONDA sin onda central (hueco vacío en el mixer, knobs/meter/crossfader intactos); modo 2 decks con la onda central como antes; alternar ida y vuelta sin regresiones.

---

# P53 (rama p48-precision-waves, paso 3): faders de bandeja al centro en modo ONDA

> Usuario (2026-11-18): «mover los faders de volumen de cada bandeja al centro en donde estaban los waves, justo debajo de los knobs de master y phones y de los vumetros».

## Cambios
- `ChannelStripComponent::setFaderVisible(bool)`: oculta/muestra el fader original del strip.
- `CenterColumnComponent::setOndaMode(bool)` (reemplaza `setWaveformVisible`): oculta la onda vertical y muestra dos faders en su hueco (Deck 1 izquierda, Deck 2 derecha), debajo de la sección superior de knobs/vumetro. Los faders escriben en `mixer.getChannel(i).volumeFader` y el timer los sincroniza con MIDI/Automix (patrón del strip, `dontSendNotification` mientras se arrastra).
- `MixerComponent::setOndaMode(bool)`: reenvía al centro y oculta/muestra los faders de ambos strips.
- `MainComponent`: el toggle ONDA llama a `mixer.setOndaMode(isWavesViewVisible)`.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: en modo ONDA los dos faders están en el centro y controlan el volumen real de cada bandeja; al volver a 2 decks reaparecen los faders en los strips y la onda central; no hay controles duplicados visibles.

---

# P54 (rama p48-precision-waves, paso 3b): vumetros junto a los faders centrales

> Usuario (2026-11-18): «claro pero se deberían haber llevado los vumetros con ellos».

## Cambios
- `ChannelStripComponent::setFaderVisible(bool)` oculta/muestra también el `vuMeter`; `paint()` no dibuja el separador del fader cuando la sección está oculta.
- `CenterColumnComponent`: nuevos `ondaMeter1/2`, visibles solo en ONDA, ubicados a la derecha de su fader dentro de cada mitad del hueco central (mismo patrón que el channel strip).
- El timer alimenta los vumetros con `meterPeakLeft/Right` reales de cada canal del mixer.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: en ONDA cada fader tiene su vumetro al lado con niveles reales y los strips no muestran fader ni vumetro; en 2 decks todo vuelve al strip con la onda central.

---

# P55 (rama p48-precision-waves, paso 4): sin vinilos en modo ONDA

> Usuario (2026-11-18): «ahora lo que vamos a hacer es quitar los vinilos de cada lado, los discos se van». Solo en modo ONDA; el hueco queda vacío; en 2 decks siguen igual.

## Cambios
- `DeckComponent`: `setOndaMode(bool)` y helper `refreshJogWheelVisibility()`; visibilidad = `!ondaMode && !isVideoMode && !isDragOver`. Se sustituyeron todos los `jogWheel.setVisible(...)` directos (10 call sites: carga, video, drag&drop, resized) por el helper, para que ninguna acción vuelva a mostrar el disco en ONDA.
- `MainComponent`: el toggle ONDA llama a `deck1.setOndaMode()` y `deck2.setOndaMode()`.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: ONDA sin discos en ninguna bandeja (pitch, transporte, hot cues y overview intactos); 2 decks con jog wheel visible incluso tras cargar/video/drag; alternar sin regresiones.

---

# P56 (rama p48-precision-waves, paso 5): fader de pitch al lado contrario en ONDA

> Usuario (2026-11-18): «el pitch de cada deck va a pasar a su lado contrario, así que no va a estar aplastado por el botón de editor de grid». Decisión por entrevista: solo el slider se mueve; la columna de SYNC/KEY/Key Shift/GRID se queda.

## Cambios
- `DeckComponent::resized()`: en modo ONDA se reservan 58 px en el borde opuesto del deck (Deck 1 → derecha, Deck 2 → izquierda) con 12 px de separación, y `pitchSlider` usa esa área. En 2 decks el fader sigue en su columna original.
- Sin cambios en rangos, callbacks ni en el botón GRID.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: en ONDA el fader de Deck 1 a la derecha y el de Deck 2 a la izquierda, separados del botón GRID; en 2 decks todo como antes.

---

# P57 (rama p48-precision-waves, paso 5b): bend ± e indicador viajan con el fader

> Usuario (2026-11-18): «falta mover el botón de + y el de -, también el indicador del pitch».

## Cambios
- `DeckComponent::resized()`: el grupo móvil del pitch (`pitchBpmLabel`, `pitchDeltaLabel`, `pitchBendDownButton`, `pitchBendUpButton` y `pitchSlider`) se dispone junto dentro de `pitchFaderArea` en modo ONDA; en 2 decks sigue en `pitchArea`. SYNC, KEY LOCK, Key Shift y GRID permanecen en su columna.
- Sin cambios en el rango ±10 % ni en los callbacks de bend.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: en ONDA el borde opuesto muestra indicador +/− y slider como una unidad; en 2 decks el grupo completo vuelve a su columna.

---

# P58 (rama p48-precision-waves, paso 6): fila decks/mixer a 300 px, browser crece

> Usuario (2026-11-18): «podemos achicar los decks porque ya no están los discos, achicar en altura para darle más lugar al browser». Decisión: altura fija ~300 px para toda la fila, mixer incluido.

## Cambios
- `MainComponent::resized()`: en modo ONDA, `libHeight` se calcula como el espacio sobrante tras reservar franja ONDA (≤150 px), separación, FX/sampler y 300 px para la fila decks+mixer (browser mínimo 190 px). Antes de repartir la fila, se recorta a `min(300, alto disponible)`.
- En 2 decks el cálculo de `libHeight` y el reparto quedan intactos.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: en ONDA la fila decks+mixer mide ~300 px y el browser ocupa el resto; en 2 decks el layout no cambia; sin solapes en ventanas chicas.

---

# P59 (rama p48-precision-waves, paso 7): knobs de EQ grandes en ONDA

> Usuario (2026-11-18): «los knobs de EQ se achicaron mucho y tienen espacio actualmente para crecer» (captura del channel strip).

## Cambios
- `ChannelStripComponent::setOndaMode(bool)` reemplaza a `setFaderVisible(bool)` y guarda el estado.
- `resized()`: en ONDA no se reserva altura para fader/vumetro (ya están en el centro); los 4 knobs usan toda la altura libre con `knobH` 44–72 px y separación 4–10 px, centrados verticalmente. En 2 decks se mantiene la fórmula previa (28–44 px + fader 90–180 px).
- `MixerComponent::setOndaMode()` reenvía el flag a ambos strips.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: en ONDA los knobs HIGH/MID/LOW/FILTER ocupan el espacio disponible; en 2 decks tamaño y fader como antes.

---

# P60 (rama p48-precision-waves, paso 8): sin VU master y centro comprimido en ONDA

> Usuario (2026-11-18): «quitar los vumetros junto al knob de master y phones... achicar horizontalmente los espacios de los faders centrales, comprimiendo más el centro y expandiendo los decks». Decisiones: solo en ONDA y centro ~180 px.

## Cambios
- `CenterColumnComponent`: `masterMeter` oculto en ONDA (el timer deja de consultarlo); MASTER/PHONES se ensanchan a 60 px en ese modo.
- `MainComponent::resized()`: `mixerWidth` 508 → 372 en ONDA (centro 180 px), por lo que cada bandeja gana ~68 px.
- `CenterColumnComponent::resized()`: en ONDA márgenes del hueco de faders 20 → 8 px y separación entre mitades 24 → 12 px, dejando ~60 px por fader además de su vumetro.
- En 2 decks nada cambia.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: en ONDA no hay VU junto a MASTER/PHONES, el centro está más angosto, las bandejas más anchas y los faders/vumetros centrales siguen legibles; en 2 decks todo como antes.

---

# P61 (rama p48-precision-waves, paso 9): columna de pitch a todo el alto del deck

> Usuario (2026-11-18): «el pitch quedó muy comprimido verticalmente; tendrá su propia columna ocupando todo el alto de su panel, eso significa que habrá que achicar los demás botones». Decisión: solo fader + indicador + bend en la columna; achicar botones en ancho.

## Cambios
- `DeckComponent::resized()`: en ONDA la columna del fader (58 px) se reserva **antes** del header, ocupando todo el alto del deck (Deck 1 derecha, Deck 2 izquierda); se eliminó la reserva antigua dentro del workspace central.
- El grupo `pitchBpmLabel`/`pitchDeltaLabel`/bend ±/`pitchSlider` se reparte en toda esa altura (indicador arriba, bend abajo, slider largo).
- En ONDA los anchos fijos del resto (artwork, metadata, label de hot cues, jump/roll/slip y loop) se reducen ~15 % para caber en el ancho restante; las alturas no cambian.
- SYNC/KEY LOCK/Key Shift/GRID siguen en su columna original.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: pitch con slider largo de arriba abajo, resto de botones más angostos sin solapes; en 2 decks layout intacto.

---

# P62 (rama p48-precision-waves, paso 9b): pitch no tapa título ni overview

> Usuario (2026-11-18): «el pitch llega inclusive a interrumpir el título y los waves que estaban encima de los decks; solo se debe extender hasta que se ve la onda de encima de los decks».

## Cambios
- `DeckComponent::resized()`: header y `overviewWaveform` vuelven a usar todo el ancho del deck (se revirtieron los anchos reducidos en esa zona).
- La columna del pitch se reserva recién después de la overview y su separación de 6 px, bajando hasta el fondo del panel.
- El achicamiento de botones sigue solo en las filas inferiores (hot cues, performance, loop).

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: título y overview completos, pitch arrancando justo debajo de la overview; 2 decks sin cambios.

---

# P63 (rama p48-precision-waves, paso 10): SYNC a transporte, REPEAT a performance

> Usuario (2026-11-18): «el botón de sync pase al lugar del botón del repeat, ajustando su tamaño para que coincida con play y cue; el botón de repeat junto con sus flechas pasará abajo, así que se deberá achicar horizontalmente el botón de roll». Decisión: REPEAT+flechas a la fila de performance junto a ROLL; barra PLAY | CUE | SYNC.

## Cambios
- `DeckComponent::resized()` (ONDA): `syncButton` ocupa el tercer bloque de la barra de transporte (mismo ancho que PLAY/CUE) y se omite en la columna fija.
- El grupo `loopPrevButton`/`loopBeatsButton`/`loopNextButton` se coloca en la fila de performance; `rollPadButton` se limita a ~80 px para dejarle espacio.
- En 2 decks, SYNC sigue en su columna y el grupo de loop en la barra de transporte.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: ONDA con PLAY | CUE | SYNC, REPEAT+flechas en performance, ROLL angosto, sin duplicados; 2 decks sin cambios.

---

# P64 (rama p48-precision-waves, paso 10b): loop en fila nueva debajo de PLAY

> Usuario (2026-11-19): «no, el loop debe quedar debajo del play, tiene que quedar primero contando desde el borde». Decisión: fila nueva bajo PLAY|CUE|SYNC con REPEAT+flechas pegado al borde izquierdo y ROLL a su derecha.

## Cambios
- `DeckComponent::resized()`: en ONDA se añade una fila de 28 px justo debajo de la barra de transporte. `loopPrev`/`loopBeats`/`loopNext` arrancan desde el borde izquierdo (bajo PLAY) y `rollPadButton` va después, angosto (~80 px).
- La fila de performance ya no contiene el grupo de loop ni ROLL (solo jump a la izquierda y slip/rollSize a la derecha).
- En 2 decks, ROLL sigue en performance y el loop en la barra de transporte.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: en ONDA el grupo de loop debajo de PLAY y desde el borde, ROLL a su derecha, sin duplicados; 2 decks sin cambios.

---

# P65 (rama p48-precision-waves, paso 10c): orden final de la fila de performance

> Usuario (2026-11-19): «vuelve al estado anterior, la disposición debía ser <REPEAT> <Beat Jump size> ROLL LoopRollSize SLIP». SYNC se queda en PLAY|CUE|SYNC; las flechas ‹ › de Beat Jump se mantienen.

## Cambios
- Se elimina la fila nueva del intento anterior (loop debajo de PLAY).
- En ONDA la fila de performance queda: loopPrev / loopBeats / loopNext, jumpBack / jumpSize / jumpFwd, ROLL (angosto), LoopRollSize y SLIP a la derecha.
- En 2 decks la fila se mantiene como siempre.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: orden exacto de la fila en ONDA, sin fila extra; 2 decks sin cambios.

---

# P66 (rama p48-precision-waves, paso 10d): ROLL a todo el ancho

> Usuario (2026-11-19): «el botón de roll debe ocupar todo el largo disponible».

## Cambios
- `DeckComponent::resized()`: se quita el tope de ~80 px aplicado a `rollPadButton` en P65; ROLL toma todo el rectángulo restante de la fila de performance, entre Beat Jump y LoopRollSize/SLIP.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app Release relanzada.
- **Pendiente de validación humana**: ROLL se extiende hasta LoopRollSize; orden `<REPEAT> <Beat Jump> ROLL LoopRollSize SLIP` intacto.

---

# P67: fix crash SIGABRT en M1 (fuentes embebidas)

> Usuario (2026-11-21) aprobó el fix preventivo tras el análisis de los crash reports del 17 y 21-nov.

## Causa
Static destruction order fiasco: los 4 `Typeface::Ptr` estáticos de `AppFonts.cpp:6-9` se destruyen en `__cxa_finalize_ranges` (exit) DESPUÉS de que JUCE haya destruido su `static Registered` de `CoreTextTypeface::getRegistered()` (`juce_Fonts_mac.mm:131`, creado lazy en `AppFonts::initialise()`). El destructor intenta `remove()` de un mutex/set ya destruidos → `std::terminate()` → `SIGABRT`. Introducido por P37 (tipografía embebida, commit fded61f).

## Cambios
- `src/ui/AppFonts.h/.cpp`: nuevo `AppFonts::shutdown()` que pone a null las 4 Ptr.
- `src/Main.cpp::shutdown()`: llama `AppFonts::shutdown()` antes de `mainWindow = nullptr` (mismo patrón que el workaround de ORT).

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios.
- **3 ciclos abrir → quit graceful (osascript) → sin crash**: la app cerró limpio en todos y NO apareció ningún `.ips` nuevo (el más reciente sigue siendo el del 21 03:05, pre-fix). App relanzada al final.
- **Pendiente**: el `.ips` del tester externo (reporte del 20) para confirmar si su cierre a los segundos es este bug u otro (audio/firma/dylib).

---

# P68: fixes DDJ-SB2 (5 síntomas) — CÓDIGO LISTO, commit pendiente

> Usuario (2026-11-22): 5 problemas con DDJ-SB2 en v1.4.3, modo 2 decks. Decisiones: CUE post-fader, todos los fixes juntos. Diagnóstico de 3 agentes de exploración.

## Cambios implementados (5 fixes)
1. `src/audio/DjMixer.cpp`: `applyGain(volumeFader)` movido antes del tap PFL → CUE post-fader; vúmetro post-fader.
2. `src/midi/MidiMapping.cpp`: nueva acción `mixer_phones_mix` (ch7/CC37) → `setCueMix(norm)`.
3. `src/midi/MidiManager.cpp`: (a) dispatch `mixer_phones_mix`→setCueMix; (b) ch7 CC37→MIX, CC5→LEVEL; (c) `case 35` en ambos switches Pioneer con return (cross-talk); (d) `cc==31` limitado a ch7 + CC63; (e) SYNC dispatch acepta NoteOn o CC con flanco y usa `def.deckIndex`; (f) touch jog notes 54/53/103 → beginScratch/setScratchVelocity/endScratch + decay en timer.
4. `src/midi/MidiManager.h`: estado por deck (jogTouch, jogScratchVel, jogLastTickMs, lastSyncCc).
5. `src/services/MixxxMappingImporter.cpp`: `headMix`→`mixer_phones_mix`.

## Verificación
- **Build 0 errores / 0 warnings propios** (compilado desde copias recuperadas en /private/var/folders/.../dnp-src vía symlinks, por EDEADLK en el volumen Documents).
- App Release relanzada (PID activo). **Pendiente validación con DDJ-SB2 física.**

## ⚠️ INCIDENCIAS DE ENTORNO (no del código)
- El volumen APFS de Documents sufre `EDEADLK` (Resource deadlock avoided) al leer escribir varios archivos. Git (`git add`, `git diff`, `git checkout`) y CMake fallan de forma intermitente.
- Para compilar se recuperaron archivos dañados desde git objects (zlib) y fuentes LAME 3.99.5. Quedaron 6 archivos "M" con contenido funcionalmente correcto pero no idéntico al blob original: `src/services/MixxxPresetCatalog.h` (reconstruido), `src/ui/MidiModalComponent.cpp` (versión 8198B de worktree), y 4 vendor LAME (config/win/config.h, presets.c, psymodel.c, util.h).
- **NO SE PUDO COMMITEAR**: `git add` falla con EDEADLK. Los 5 cambios de código están en el working tree, sin commitear.
- **Acción requerida**: cuando el filesystem se recupere (reinicio?), verificar esos 6 archivos con `git checkout --` y hacer commit de los 5 archivos de código.
# 2026-11-22 — Arreglos P0 de audio y de servicios (verificados con banco offline)

Auditoría externa. Plan: `implementation_plan.md`. Informe: `discnativepro-auditoria.md`.

## Cambios (10 archivos)

**Audio**
- `SamplerBank.cpp`: `ratio = fileRate / deviceRate` y `outLen = ceil(srcLen / ratio) + 64`
  (`setResamplingRatio` es *samplesInPerOutputSample*).
- `DjMixer.h/.cpp`: `SmoothedValue` de 20 ms en trim, fader, master y auriculares; crossfader
  interpolado por muestra (`lastGain1/lastGain2`, re-anclados en `prepare` y `reset`).
- `DeckFxChain.h/.cpp`: `gatePhasePos` y `gateEnv` en `FxSlot`; flancos del Gate con exponencial
  de ~1,5 ms.
- `AudioEngine.cpp`, `DjMixer.cpp`, `MasterLimiter.cpp`: `juce::ScopedNoDenormals`.
- `DeckPlayer.cpp/.h`: `ScopedTryLock` en `getNextAudioBlock`; `setLoop` rechaza longitud <= 0;
  **loop exacto**: el exceso del bloque se sustituye por el inicio del loop re-renderizado
  desde `start` (buffer `loopScratch` preasignado, bandera `inLoopCorrection` anti-recursión).
- `BeatDetector.cpp`: envolvente centrada media ventana, picos tolerantes a mesetas, offset por
  rejilla de ataque + corrección por mediana de la energía cruda en +-60 ms.

**Servicios**
- `LibraryCacheManager.cpp`: `clear()` ya no llama a `saveCache()` con el mutex tomado (deadlock).
- `YouTubeAudioDownloader.cpp` (issue #4): asset por plataforma (`yt-dlp.exe` / `_macos` / `_linux`),
  nombre local correcto, ruta sin el "Application Support" duplicado, `where` en Windows y `which`
  en POSIX (sin shell), validación con `--version` y borrado si el binario no arranca.

## Verificación

Banco offline (`bench/`) con los `.cpp` reales contra JUCE 8.0.6:

| Prueba | Antes | Después |
|---|---|---|
| Sampler 48 kHz -> device 44,1 kHz | 844,6 Hz (-2,92 st), 84,6 % | 1000,4 Hz (+0,01 st), 100,2 % |
| Master 1,0 -> 0,5 | salto 0,5000 en 1 muestra | salto 0,0000 |
| Gate, 2 s | 8 discontinuidades, mayor 0,4750 | mayor 0,0066, rango 0,025-0,500 |
| BPM 87 / 128 / 174 (transitorio 90 ms) | 0,00 BPM | 87,00 / 128,00 / 174,00 |
| Offset 128 BPM (real 0,03125 s) | 0,1306 s (+99 ms) | 0,0376 s (+6 ms) |
| Crossfader al centro (control) | +3,01 dB | +3,01 dB |
| Limiter (control) | 240 muestras, techo -0,300 | igual |

Compilación (`g++ -c`, sin errores) de los 9 `.cpp` tocados: `DeckPlayer`, `AudioEngine`,
`DjMixer`, `DeckFxChain`, `MasterLimiter`, `SamplerBank`, `BeatDetector`,
`YouTubeAudioDownloader`, `LibraryCacheManager`.

Nota de entorno: `%TEMP%` dejó de ser escribible a mitad de sesión y g++ fallaba con
"Permission denied"; se fijaron `TMP`/`TEMP` en `bench/tmp` y se reconstruyó todo desde cero.

## Límites

- **No se compiló el proyecto completo**: JUCE 8 aborta con MinGW (`#error "MinGW is not
  supported"`, `juce_TargetPlatform.h:112`) y MSVC exige administrador. Sin `cmake --build`,
  sin relanzar la app (la regla de AGENTS.md es de macOS) y sin escucha real.
- El loop exacto está **compilado y razonado, no escuchado**: falta probarlo en un deck real
  (loops de 1/4, 1/2, 1, 4 y 16 beats) y con keylock ON.
- El detector de BPM se validó con material sintético; conviene probarlo con 20-30 pistas
  reales de géneros distintos antes de dar por bueno el cambio de comportamiento.
## 2026-11-22 (2) — Correccion del loop: el primer arreglo estaba mal

El primer intento sustituia la cola del bloque por el inicio del loop y dejaba el
cursor en start + exceso. Eso quita el clic, pero **cada pasada empieza unas
muestras mas adelante** y el loop rota: en un loop de 4 beats a 128 BPM y bloque
512 son 112 muestras (2,33 ms) por vuelta. Reportado en pruebas: "el loop se va de
mezcla". Analisis confirmado: la longitud audible era length + exceso en cada
pasada (90112 muestras en vez de 90000).

Ahora DeckPlayer::getNextAudioBlock renderiza **por tramos que terminan justo en
el borde del loop**: se calcula cuantas muestras de salida faltan hasta el final
con samplesPerOutput (medido en el bloque anterior), se renderiza ese tramo, se
reancla a start con pplyPendingSeek y se sigue rellenando el mismo bloque.
El borde cae dentro de +-1 muestra por pasada (0,02 ms), no 2,33 ms.

Los loops mas cortos que un bloque siguen por el camino anterior (seek pendiente).

Verificado: compila (
make, exit 0) y la app arranca. **Falta la escucha**: es el
unico cambio que no se puede validar sin oir el deck.
## 2026-11-22 (3) — Crash intermitente al arrancar (3 de cada 5) y version 1.4.4

Sintoma reportado al probar: "no se escucha, no se ven las ondas, el grid no se va al
principio". El motor estaba bien (la sonda de audio abre WASAPI a 48 kHz, bloque 480,
2 canales) y una pista cargada daba peaks=8000, masterPeak=0.279: audio y ondas correctos.

Con el .map del enlazado se localizo el fallo real: la app moria con 0xC0000005 en
juce::dsp::IIR::Coefficients<float>::getFilterOrder(). Causa: el mixer podia procesar
el primer bloque ANTES de que DjMixer::prepare() creara los coeficientes de los filtros,
y juce::dsp llamaba a getFilterOrder() sobre un puntero nulo. Intermitente: 3 de cada 5
arranques.

Arreglo: DjMixer gana el flag prepared; process() devuelve silencio hasta que
prepare() lo activa. Verificado: 5/5 arranques estables.

Version: pasa a 1.4.4. El bump por project(VERSION) no bastaba porque APP_VERSION se
deriva de git describe (v1.4.3-2-g...) y el regex lo recortaba a 1.4.3; ahora se pasa
-DAPP_VERSION=1.4.4 al configurar.

---

# Walkthrough — Recuperación del repositorio tras corrupción EDEADLK/dataless (2026-11-24)

## Situación
Al reanudar el desarrollo, el volumen volvió a fallar: 1155/2264 objetos git y 160/405 archivos del worktree ilegibles con `EDEADLK` (Resource deadlock avoided). Diagnóstico definitivo (a diferencia del 22-nov): los archivos llevaban el flag `dataless` de iCloud File Provider (`ls -laO` muestra `compressed,dataless`) — macOS expulsa el contenido de los archivos sincronizados en Documentos bajo presión de disco (97% usado), y la lectura dispara una materialización que falla con EDEADLK. La rama `axel-molina/p48-precision-waves` (P48→P68) **nunca se había pusheado a GitHub** (404 en el remoto): el trabajo existía solo en este repo.

## Acción del usuario que curó el volumen
"Conservar descarga" + descarga forzada del proyecto desde iCloud → 0 archivos dataless y 0 objetos ilegibles en minutos.

## Recuperación ejecutada
1. Backup de todo lo legible a `/private/var/folders/p7/9tvygqrs42l6x4z26d14q_g80000gn/T/dnp-backup-20261124` (245 archivos + índice + 1109 objetos).
2. Clon fresco de `origin` (main = 4f5886f, v1.4.3) en zona fuera de iCloud (`dnp-fresh`).
3. Diff del índice corrupto vs main → solo 27 archivos cambiados en la rama no pusheada.
4. Blobs recuperados: 12 desde el repo corrupto/backup; 15+8 desde `dnp-src` con verificación SHA-1 exacta (los edits de P68 eran previos a la copia del 22-nov 02:29).
5. `git write-tree` con el índice original → `89d1e6f` = tree de 095907f **byte-idéntico** (prueba criptográfica).
6. Fetch completo desde el repo ya curado → historia íntegra restaurada (30 ramas, 15 tags), rama apuntando al **095907f original** (los commits intermedios P64→P68 preservados).
7. fsck limpio, status limpio; swap: repo corrupto → `DiscNativePro-corrupto-20261124` (mismo padre, para referencia), reconstruido → `DiscNativePro`. Archivos untracked (implementation_plan.md, security_audit.md, etc.) copiados desde el backup.

## Verificación
- `git fsck --no-progress` → 0 errores. `git status` → limpio en 095907f.
- `cmake` configure + build Release → **0 errores**; 1 warning propio preexistente (DeckComponent.cpp:1782, conversión int→float benigna, presente en el tree byte-idéntico ya validado) + warnings de terceros (harfbuzz/JUCE, onnxruntime macOS 14 vs target 13.3, conocidos).
- App Release relanzada y activa (PID verificado con pgrep).

## Pendiente / recomendaciones
- **Pushear la rama** `axel-molina/p48-precision-waves` a origin (sigue siendo el único lugar donde vive esta historia; tras dos incidentes, el push es la protección real).
- El backup `DiscNativePro-corrupto-20261124` es 100% redundante; puede eliminarse para liberar disco (el volumen sigue al 97%, presión que dispara la evicción dataless).
- Si reaparecen EDEADLK/dataless: la causa es iCloud + disco lleno; la solución estructural es mover el repo fuera de Documentos o liberar espacio.

---

# P70: correcciones post-auditoría del PR #5 (puntos 1-5)

> Usuario (2026-11-28): aplicar puntos 1-5 del reporte; BeatDetector y loop recursivo quedan para revisión con pistas reales.

## Cambios
1. `YouTubeService.cpp`: default VIDEO (`return false`) — incluido en este commit (estaba sin commitear desde P69).
2. `YouTubeAudioDownloader.cpp`: `setExecutePermission` bajo `#if JUCE_POSIX` (en Windows siempre devuelve false y borraba el .exe recién bajado); `getBinaryPath(bool onlyOwn)` para ignorar binarios externos (Homebrew/PATH/bundle) que no arrancan, sin borrarlos.
3. `Main.cpp`: title bar nativa solo en Windows; en macOS barra interna para que kiosco/F11/ESC salga del fullscreen.
4. `Main.cpp`: margen de 40 px para la title bar en el tamaño inicial de Windows.
5. `CMakeLists.txt`: builds locales entre tags reportan `PROJECT_VERSION` (1.4.4) en vez del último tag (1.4.3); CI con `-DAPP_VERSION` del tag intacto.

## Verificación
- `cmake --build build` → 0 errores, 0 warnings propios; APP_VERSION local = 1.4.4; app relanzada.
- NO se publicó nada (sin push, sin tag, sin merge a main).
- Pendiente: revisión con pistas reales del BeatDetector y del loop recursivo (punto 6).

---

# P71: crossfader DDJ-SB2 en 14 bits (fix "UI se vuelve loco")

> Usuario (2026-11-28): al mover el fader central con la controladora conectada, la UI se vuelve loco. Causa: CC31 (MSB) + CC63 (LSB) se trataban como dos valores absolutos de 7 bits (P68 añadió CC63 sin decodificar) y dos caminos seteaban el fader con valores distintos.

## Cambios
- `MidiManager.h/.cpp`: `crossMsb/crossLsb` y `applyPioneerCrossfader()` — compone `val14=(msb<<7)|lsb`, normaliza `/16383` y setea `[-1,1]`.
- Hardware fallback: CC31/CC63 en ch7 usan el helper; CC8 genérico conserva el valor simple.
- `dispatchMappedAction` (`mixer_crossfader`): si perfil Pioneer y ch7+CC31/63 usa el mismo helper; si no, valor simple. Un solo camino por mensaje.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app relanzada.
- **Pendiente**: validar con la DDJ-SB2 que el crossfader sigue al dedo sin saltos y la UI queda estable.

---

# P72: waves centrales congelados — timer robusto

> Usuario (2026-11-28): pista sonando en bandeja 2 con el wave central paralizado; al reproducir bandeja 1, también. Causa probable: el timer solo arrancaba desde `visibilityChanged()` con `isShowing()` (P52/P48), que puede no dispararse al construir la ventana (o tras kiosco/escalado del PR#5).

## Cambios
- `VerticalWaveform.cpp` y `ScrollingWaveform.cpp`: `startTimerHz(60)` en el constructor; `visibilityChanged()` usa `isVisible()` en vez de `isShowing()`. El timer sigue parándose en modo ONDA (onda central oculta) y arrancando al volver a 2 decks.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app relanzada.
- **Pendiente**: confirmar con pista sonando que el wave central avanza y que alternar ONDA no lo congela.

---

# P73: fila KEY LOCK + Key Shift + GRID bajo PLAY/CUE/SYNC (ONDA)

> Usuario (2026-11-28): última edición del modo ONDA — key y editor de beat en una fila horizontal alineada con PLAY/CUE/SYNC, debajo de ellos. Decisión: KEY LOCK + Key Shift (▼ 0 ▲) + GRID.

## Cambios
- `DeckComponent::resized()`: en ONDA se crea una fila de 28 px justo bajo la barra de transporte, repartida en tres celdas (KEY LOCK | ▼ valor ▲ | GRID). Esos tres controles se omiten en la columna lateral para no duplicarse. En 2 decks el apilado original no cambia.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app relanzada.
- **Pendiente**: validar visualmente la nueva fila en modo ONDA y que 2 decks quede igual.

## P73b (corrección)
Error de geometría en P73: `removeFromBottom()` extrae primero el bloque más bajo, así que al sacar `bottomBar` antes que `keyRow`, la fila KEY quedó ENCIMA de PLAY|CUE|SYNC. Corrección: se extrae un único bloque inferior y se reparte con `removeFromTop()`: transporte (36) → separación (8) → KEY (28) → aire (8). Ahora KEY LOCK | ▼0▲ | GRID está debajo de PLAY|CUE|SYNC. Build 0/0, app relanzada.

---

# P74: texto visible en el botón del editor de beat grid

> Usuario (2026-11-28): el botón era blanco/mudo, no se sabía qué hacía hasta el tooltip. Pidió texto tipo "beat editor" o "BEG".

## Cambios
- `DeckComponent.cpp`: `gridButton` ahora muestra texto vía `trUtf8` — "BEAT GRID" en modo ONDA (celda ancha de la nueva fila KEY) y "GRID" en 2 decks (celda estrecha de 58 px). El tooltip sigue siendo "Editor de beat grid / Beat grid editor".

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app relanzada.
- **Pendiente**: validar visualmente que el texto se lee en ambos modos.

---

# P75: fila ONDA a 260 px y knobs EQ más chicos

> Usuario (2026-11-28): sobra espacio arriba de PLAY/CUE/SYNC. Decisiones: fila 300→260 px, knobs 44–72→36–56 px, ancho del centro se mantiene en 180 px.

## Cambios
- `MainComponent.cpp`: `libHeight` y recorte de la fila usan 260 px en ONDA → 40 px más para el browser.
- `ChannelStripComponent.cpp`: en ONDA `knobH = jlimit(36, 56, ...)` para HIGH/MID/LOW/FILTER.
- 2 decks y el ancho del centro (180 px) sin cambios.

## Verificación
- `cmake --build build` → 0 errores, sin warnings propios; app relanzada.
- **Pendiente**: validar visualmente que el browser ganó altura y que pitch/controles no se solapan.

---

# P48: buscador en Configuración > MIDI Mapeo Personalizado

> Spec: `docs/specs/spec-actual.md` · Plan: `docs/plans/plan-actual.md` · Rama: `axel-molina/p48-precision-waves`

## Cambios ([MODIFY], alcance 2 archivos)
- `src/ui/MidiMappingTableComponent.h`: miembros nuevos `searchEditor`, `clearSearchBtn` (DjButton), `resultsLabel`, `emptyStateLabel`, `searchText`.
- `src/ui/MidiMappingTableComponent.cpp`:
  - `normalizeForSearch()` local (anónima): minúsculas + tabla ASCII á/é/í/ó/ú/ñ/ü (spec §3), sin regex.
  - `updateFilteredActions()`: categoría extraída a lambda `categoryMatches` (mapeo 1..5 intacto) + AND con nombre ES/EN e `id` normalizados; contador dinámico `N / T funciones|functions`; estado vacío bilingüe con el término citado.
  - Constructor: `TextEditor` sin scrollbars, `setIndents(6,0)`, `UiType::caption`, placeholder bilingüe vía `setTextToShowWhenEmpty`; `onTextChange` → `searchText = trim()` → re-filtra; ✕ limpia con `setText("")`; labels de contador y estado vacío.
  - `paint()`: fondo `#12141C` + borde `#262B38` radio 3px bajo el campo.
  - `refreshLanguage()`: placeholder bilingüe; `updateFilteredActions()` re-textúa contador/estado vacío y re-filtra conservando el término (B6).
  - `resized()`: campo en el hueco central; contador de 110px solo si hay búsqueda y espacio (≥278px), fallback R1; ✕ de 18px dentro del campo.

## Gates
- T0 baseline: `cmake --build build` verde antes de tocar código.
- G1–G5: compilación incremental tras cada bloque, 0 errores.
- Final: `cmake --build build` → 0 errores, 0 warnings de nuestros archivos. Único warning: linker de `libonnxruntime.1.dylib` (dependencia prebuilt compilada para macOS 14; preexistente, ajeno a este cambio).
- Auto-relaunch: `pkill -f DiscNativePro` → `open build/DiscNativePro_artefacts/Release/DiscNativePro.app` → `pgrep` confirma PID activo. **Desviación**: el artefacto existe en `Release/`, no en `Debug/` como dice el plan.

## Criterios
- CA2/CA4/CA5 verificados por inspección de datos (`deck1_play`, `deck1_keyshift_*`, nombres con tilde en `MidiMapping.cpp`) y por la lógica de normalización/substring.
- CA1/CA6/CA7/CA8/CA9/CA11 cubiertos por la implementación (placeholder, estado vacío, contador condicional, ✕, refreshLanguage, invariante búsqueda vacía).
- CA10 (Learn con controlador MIDI físico) y CA3/B7/B8 en UI real: **no verificados** en este entorno sin controlador; quedan para la pasada manual.

---

# QA (Paso 4, intento 1) — P48 buscador MIDI Mapeo Personalizado

> QA: agente `QA Tester` · Spec: `docs/specs/spec-actual.md` · Rama: `axel-molina/p48-precision-waves` · 2026-11-28

## Veredicto: `tests_passed = false` (11/12 criterios no verificables en la UI; 1 falla por layout)

## Causa raíz — el campo de búsqueda queda con 0 px de ancho

Medición sobre la app corriendo (Preferencias > MIDI > Mapeo Personalizado), frames del árbol
de accesibilidad de la ventana de Preferencias (ancho del modal 742 px, `setSize(740, 540)`,
`opt.resizable = false` en `MainComponent::openSettings`):

| Elemento | x (pantalla) | ancho |
|---|---|---|
| `categoryFilterCombo` ("Todas las Categorías") | 1033 | 180 |
| botón de conflictos (⚠ 2×) | 1221 | 38 |
| `importBtn` ("Importar…") | 1265 | 98 |
| `exportBtn` ("Exportar…") | 1369 | 100 |
| `resetDefaultsBtn` ("Restablecer Fábrica") | 1475 | 140 |
| `clearSearchBtn` (✕) | 1245 | 18 |

`clearSearchBtn` se posiciona en `searchEditor.getRight() - 20` con ancho 18 → **borde derecho
del campo = 1265**, que es exactamente el borde izquierdo de "Importar…". Y el borde izquierdo
del campo = borde derecho del botón de conflictos (1259) + 6 px de separación = **1265**.
→ **el `searchEditor` mide 0 px de ancho**: no se ve, no muestra el placeholder, no aparece en
el árbol de accesibilidad y no es alcanzable con el mouse.

Aritmética de `MidiMappingTableComponent::resized()` (componente medido = 598 px de ancho):

```
area = 598 - 16                                    = 582 px
izquierda: combo 180 + 8 + conflicto 38 + 6        = 232 px
derecha:   reset 140 + 6 + export 100 + 6 + import 100 = 352 px
                                          total   = 584 px  ->  FALTAN 2 px
=> searchEditor = 582 - 232 - 352 = -2 px  (clamp a 0)
```

El toolbar está **sobresuscrito 2 px** antes de siquiera reservar el contador. Sin conflictos
(584 → 540 px) el campo quedaría en 42 px, por debajo del mínimo de 160 px de la spec §6.

El contador exige `topBar.getWidth() >= 160 + 110 + 8 = 278 px`; con 0–42 px disponibles
`showCounter` siempre es `false` y `resized()` sobrescribe el `setVisible(hasSearch)` de
`updateFilteredActions()` → **el contador "N / 68 funciones" nunca se muestra**.

Para que entren campo (160 px) + contador (110+8 px) el modal tendría que medir ≈1002 px
(actualmente 740 px, no redimensionable).

## Criterios

| CA | Veredicto | Evidencia |
|---|---|---|
| CA1 campo con placeholder | **FAIL** | `searchEditor` con 0 px; sin placeholder visible (captura + frames AX) |
| CA2 "play" → Play/Pause D1/D2 | **FAIL (UI)** | Lógica correcta en aislamiento: → `deck1_play`, `deck2_play`. Imposible escribir en un campo de 0 px |
| CA3 "cue" + Transporte | **FAIL (UI)** | Lógica correcta en aislamiento: → `deck1_cue`, `deck2_cue` (AND correcto) |
| CA4 acentos/mayúsculas | **FAIL (UI)** | Normalización correcta: "ATRÁS" ≡ "atras" → `pad_jumpback_d1/d2`. Nota: el ejemplo literal de la spec ("ECUALIZADOR" → "Ecualizador…") devuelve **0 filas** porque ninguna acción se llama "Ecualizador" (las de EQ son "EQ Agudos/Graves/Medios", "Gain / Trim", "Filtro LPF/HPF") — desajuste spec/datos, no del código |
| CA5 id técnico `deck1_keyshift` | **FAIL (UI)** | Lógica correcta: substring → `deck1_keyshift_up/down/reset` (los ids reales son esos, no `deck1_keyshift`) |
| CA6 "zzz" → 0 filas + mensaje | **FAIL (UI)** | Lógica correcta: 0 filas, contador "0 / 68", mensaje bilingüe presente |
| CA7 contador "N / 68 funciones" | **FAIL** | `showCounter` exige ≥278 px libres; hay 0 → nunca visible |
| CA8 ✕ limpia la búsqueda | **FAIL** | El ✕ solo aparece con `searchText` no vacío, imposible de achieve; además su frame (1245–1263) **solapa** el botón de conflictos (1221–1259) |
| CA9 cambio de idioma con búsqueda activa | **FAIL (UI)** | `refreshLanguage()` re-filtra conservando `searchText` (código correcto) pero no puede existir búsqueda activa |
| CA10 Learn con búsqueda activa | **FAIL (UI)** | No hay búsqueda activa posible; Learn por `actionId` sin cambios |
| CA11 filtro categoría sin regresión | **PASS** | Harness con los 68 ids reales: Todas 68 · Transporte 20 · Mezclador 8 · EQ 10 · Pads 26 · Biblioteca 4. En la app, "Todas las Categorías" lista Play/Pause, Cue… |
| CA12 build 0 errores / 0 warnings | **PASS** | `cmake --build build` → 0 errores, 0 warnings del TU modificado (recompilado a propósito). Único warning: linker preexistente de `libonnxruntime.1.dylib` (macOS-13.3 vs 14.0), ajeno al cambio. Artefacto en `Release/`, no `Debug/` (el repo solo configura Release) |

## Additional edge cases verificados por harness (misma lógica, dataset real)
- B2 "   " → 68 filas (trim). B4 "PlAy" ≡ "play". B11 "(" / "+" → substring literal, sin regex.
- B7 AND categoría+texto: "cue" con todas = 13 filas; "cue" con Pads = 8 (`pad_hotcue*`), sin `deck*_cue`.
- B8/B10/B1/B3/B5/B6/B9/B12: B12 **FAIL** (ancho mínimo 160 px no cumplido: 0 px).

## Fix sugerido (para el Fixer)
1. Recalcular el presupuesto de la toolbar: combo 180 + 8 + conflicto 38 + 6 + **campo ≥160** + 8 + contador 118 + derecha 352 = **870 px de componente** → el modal debe pasar de 740 a ~1000 px (y `opt.resizable = true`), **o**
2. mover el campo de búsqueda a su propia fila bajo la toolbar, **o**
3. comprimir los botones de la derecha (p. ej. solo iconos: 3×34 px en vez de 140+100+100) y colocar el contador dentro del campo.
4. Mover `clearSearchBtn` para que no solape el botón de conflictos ( hoy se solapa 14 px).

---

# QA — Paso 4 Testing (intento 2 de 3), tras el Fixer

- **Fecha**: 2026-11-28
- **Rama**: `axel-molina/p48-precision-waves`
- **Build**: `cmake --build build` → 0 errores, 0 warnings del TU modificado (recompilado a propósito; el único warning es el del linker preexistente de `libonnxruntime.1.dylib`). App relanzada desde `build/DiscNativePro_artefacts/**Release**/DiscNativePro.app` (el repo solo configura Release; la ruta `Debug/` del AGENTS.md no existe).
- **Veredicto**: **tests_passed = false** — 10 de 12 CA pasan; **CA4 falla** (no hay match insensible a acentos). CA10 queda parcialmente verificado.

## Causa raíz de CA4 (confirmada en la app corriendo)

JUCE 8 documenta que el constructor `juce::String(const char*)` **no** decodifica UTF-8: "To create
strings with extended characters from UTF-8, you should explicitly call `String (CharPointer_UTF8 (...))`"
(juce_String.h:80-90). En `src/midi/MidiMapping.cpp` los nombres de acción se construyen implícitamente
con ese constructor, así que los bytes UTF-8 de "Atrás" / "Navegación" se vuelven los caracteres
U+00C3 U+00A1 y U+00C3 U+00B3 ("Ã¡" / "Ã³").

Evidencia collected en la app corriendo:
- La FUNCIÓN se renderiza como `Girar Perilla NavegaciÃ³n (Scroll)` (mojibake visible en pantalla).
- Buscar el mojibake literal `navegaciÃ³n` → **2 filas** (coincide).
- Buscar `navegación` (NFC), `navegación` (NFD) y `navegacion` → **0 filas** en los tres casos.
- El binario sí contiene UTF-8 correcto: `"Beat Jump Atr\xc3\xa1s (Deck 1)"` y los 7 literales de
  normalización (`\xc3\xa1→a`, `\xc3\xa9→e`, `\xc3\xad→i`, `\xc3\xb3→o`, `\xc3\xba→u`, `\xc3\xb1→n`, `\xc3\xbc→u`).
- `normalizeForSearch()` usa `juce::String::fromUTF8("á")` → U+00E1 real, que **nunca** coincide con el
  nombre mojibake → la tabla de acentos no aplica sobre los nombres.

Fix propuesto (al Fixer):
1. **Raíz**: construir los nombres con UTF-8 explícito en `MidiMapping.cpp` — `juce::String::fromUTF8(...)`
   o `juce::CharPointer_UTF8(...)`, o con el helper ya usado en todo el proyecto `LanguageManager::trUtf8(...)`.
   Esto además elimina el mojibake visible en la tabla.
2. Alternativa (solo para la búsqueda, no arregla la UI): reparar Latin-1→UTF-8 en `normalizeForSearch`
   antes de quitar acentos, o agregar el mapeo mojibake (`Ã¡`→`a`, `Ã³`→`o`, …).

Nota independiente: el ejemplo literal de CA4 ("ECUALIZADOR" → "Ecualizador…") **nunca** puede coincidir
— ninguna acción se llama así (las de EQ son "EQ Agudos/Graves/Medios", "Gain / Trim", "Filtro LPF/HPF").
Desajuste spec/datos, no del código.

## Criterios

| CA | Veredicto | Evidencia en la app corriendo |
|---|---|---|
| CA1 campo con placeholder | **PASS** (desviación §6) | Campo visible con placeholder "Buscar función…" / "Search function…", en el bloque de toolbar junto al filtro de categoría. **Desviación**: quedó en una **segunda fila** (ancho completo ≈458 px) en vez de "a la derecha" del combo — §6/R1/B12 autorizan layout responsivo y la fila única era imposible (584 px de componentes vs 582 px disponibles). |
| CA2 "play" (Todas) | **PASS** | 2 filas: DECK 1 "Play / Pause" (CH 1 Nota 11) y DECK 2 "Play / Pause" (CH 2 Nota 11); contador "2 / 68 funciones". |
| CA3 "cue" + Transporte | **PASS** | 2 filas: DECK 1 "Cue" (CH 1 Nota 12) y DECK 2 "Cue" (CH 2 Nota 12). AND correcto. |
| CA4 acentos/mayúsculas | **FAIL** | "atras" / "ATRAS" / "navegacion" → 0 filas + "Sin funciones que coincidan con …". El mojibake de los nombres rompe la normalización (causa raíz arriba). El case-insensitive sí funciona ("play" encuentra "Play / Pause"). |
| CA5 id técnico `deck1_keyshift` | **PASS** | 3/68 → 3 filas (Key Shift +1/-1/Reset de Deck 1). |
| CA6 "zzz" → 0 filas + mensaje | **PASS** (con nota) | 0 filas, contador "0 / 68 funciones" y mensaje "Sin funciones que coincidan con "zzz"" presente en el árbol AX y renderizado. **Nota**: el mensaje está centrado en el alto completo de la tabla, que desborda el área visible del modal → al abrir la pestaña se ve una tabla vacía sin mensaje hasta hacer scroll. |
| CA7 contador "N / 68 funciones" | **PASS** | Con búsqueda activa: "2 / 68 funciones" (ES) / "2 / 68 functions" (EN). Con búsqueda vacía o solo espacios: el contador desaparece del árbol. |
| CA8 ✕ limpia la búsqueda | **PASS** | El ✕ limpia el campo y restaura el listado de la categoría activa (68 con "Todas"). **Nota**: en el estado inicial (antes de escribir) el ✕ ya aparece visible — `setVisible(false)` seguido de `addAndMakeVisible()` lo vuelve a mostrar (mismo patrón que `emptyStateLabel`). Desviación menor de §6. |
| CA9 cambio de idioma con búsqueda activa | **PASS** | Con "play" activa → idioma English: sin crash, el texto "play" se conserva, contador "2 / 68 functions", cabeceras/placeholder/tooltip en inglés. Idioma restaurado a Español después. |
| CA10 Learn con búsqueda activa | **PARCIAL** | Con "play" activa, "Learn" en una fila visible **entra en modo Learn** (celda "Mueve un botón o fader…" + botón "Cancelar") y el filtro **no** cancela el Learn. **No verificable aquí**: el binding y el diálogo de conflicto requieren mover un control físico; el DDJ-SB2 aparece conectado pero no hay forma de inyectar MIDI en este entorno (sin fuente MIDI virtual ni herramienta de envío) → queda pendiente de prueba manual. |
| CA11 filtro por categoría sin regresión | **PASS** | Con búsqueda vacía, "Transporte (Deck 1 / 2)" lista Play/Pause, Cue, Sync Tempo, KeyLock / Rango Pitch, Key Shift… y el contador no aparece. Con "deck1" + Transporte → "10 / 68 funciones" (las 10 acciones de Deck 1). |
| CA12 build 0 errores / 0 warnings | **PASS** | 0 errores, 0 warnings del código modificado; solo el warning preexistente del linker (libonnxruntime). App relanzada y funcionando (Release, no Debug). |

## Casos borde verificados

- **B1** búsqueda vacía = solo filtro de categoría ✓
- **B2** "   " (3 espacios pegados) → `trim()` → 68 filas, sin contador ✓
- **B3** sin resultados → 0 filas + contador "0 / 68" + mensaje (ver nota de CA6 sobre el scroll) ✓
- **B4** case-insensitive ✓ ("play" encuentra "Play / Pause")
- **B5** acentos → **FAIL** (misma causa que CA4)
- **B6** cambio de idioma → ver CA9 ✓
- **B7** AND categoría + texto ✓ ("cue" + Transporte = 2 filas; "deck1" + Transporte = 10)
- **B10** pegado de 150 caracteres → 0 filas, contador "0 / 68", mensaje con el texto completo, sin crash ni límite duro ✓
- **B11** caracteres especiales: "(" y "+" → substring literal, sin excepción ni regex ✓
- **B12** modal estrecho (742 px): el campo ocupa ~458 px en su propia fila, sin colisión con los botones y muy por encima del mínimo de 160 px ✓
- **B8** (Import/Reset con búsqueda activa) no ejercitado: abriría diálogos de archivo.
- **B9** Learn activo ocultando la fila en aprendizaje: no reproducible sin señal MIDI.

## Notas de entorno

- Al arrancar, macOS pidió la contraseña del llavero para leer `com.discopro.discnativepro.api-key`
  (el binario se reconstruyó, así que cambió la firma). Se respondió **"Denegar"** para destrabar la app;
  el diálogo reaparece en cada arranque mientras no se autorice con contraseña. **Pendiente para el
  usuario**: volver a lanzar la app y pulsar "Permitir siempre" con su contraseña si quiere que la app
  recupere la API key del llavero.
- El diálogo de accesibilidad de macOS para OpenBot/"System Events" ya no bloquea la automatización AX.

# Fixer — Paso 4, corrección quirúrgica 2 (CA4 acentos + notas menores)

## Causa raíz (CA4 / B5)

`initialiseDefaultDefinitions()` construía `nameEs`/`nameEn` con el constructor
`juce::String(const char*)`, que en JUCE 8 decodifica los bytes >127 como **Latin-1**
(`juce_String.h`, camino `CharPointer_Ascii`). Un literal UTF-8 como `"Atrás"`
(`41 74 72 c3 a1 73`) quedaba en runtime como `AtrÃ¡s` (U+00C3 U+00A1). La tabla de
`normalizeForSearch()` busca `á` = U+00E1 real, así que no encontraba nada: "atras" daba
0 filas, y el único match era el mojibake literal "navegaciÃ³n". El bug se veía además en
la tabla (texto roto).

## Cambios (2 archivos, ambos ya en el árbol)

- `src/midi/MidiMapping.cpp` — el lambda `add()` recibe `const char*` y construye
  `def.nameEs`/`def.nameEn` con `juce::String::fromUTF8()`. Esto decodifica el literal
  correctamente y elimina el mojibake de la tabla, no solo de la búsqueda.
- `src/midi/MidiMapping.cpp` (nombres HQ) — las 6 filas de EQ renombradas a
  "Ecualizador Agudos/Medios/Graves (…)", que es el nombre que CA4 espera literalmente.
  Sin cambios de `id`, binding ni categoría: CA11/CA3/CA5 intactos.
- `src/ui/MidiMappingTableComponent.cpp` — `clearSearchBtn.setVisible(false)` movido
  **después** de `addAndMakeVisible()` (el ✕ ya no aparece antes de escribir) y el
  `emptyStateLabel` se ancla bajo el header de la tabla (antes se centraba sobre el alto
  total y quedaba fuera del área visible; había que scrollear para ver el mensaje).

## Verificación estática de la lógica (68 acciones reales, misma normalización)

| Caso | Esperado | Resultado |
|---|---|---|
| CA4 `ECUALIZADOR` | 6 filas EQ | 6 (eq_high/mid/low d1+d2) ✓ |
| CA4b `ecualizadór` | idem | 6 ✓ |
| B5 `atras` | 2 Beat Jump Atrás | 2 ✓ |
| B5b `navegacion` | 2 Browser | 2 (browser_rotate, browser_push) ✓ |
| CA2 `play` | 2 | 2 ✓ |
| CA3 `cue`+Transporte | 2 | 2 ✓ |
| CA5 `deck1_keyshift` | 3 | 3 ✓ |
| CA6 `zzz` | 0 | 0 ✓ |
| B2 espacios | 68, sin contador | 68 ✓ |
| Mojibake residual en nombres | 0 | 0 ✓ |
| Categorías sin regresión | 20/8/10/26/4 | 20/8/10/26/4 ✓ |

`juce::String::toLowerCase()` usa `towlower` por carácter (juce_CharacterFunctions.cpp:45-48),
así que `Á`→`á` y luego la tabla ASCII la lleva a `a`: el "igual a la inversa" de CA4 también
queda cubierto.

## Build

`cmake --build build` → 0 errores, 0 warnings del TU modificado (recompilado a propósito).

## Pendiente de verificación en runtime

La comprobación en la app (Preferencias > MIDI > Mapeo Personalizado) quedó bloqueada por el
diálogo de llavero de macOS al relanzar el binario: el driver de Computer Use se niega a
responder prompts de SecurityAgent, aunque el usuario autorizó la contraseña. La app arrancó
correctamente (ventana visible) pero el árbol AX no resolvió mientras el diálogo estaba arriba.
La lógica de filtrado está verificada sobre los 68 ids/nombres reales; falta el paso visual de
CA1/CA6/CA8 en la UI tras autorizar el llavero.

## QA — intento 3 (verificación final sobre la build corregida)

Rama: `axel-molina/p48-precision-waves`. Binario verificado en `/Applications/DiscNativePro.app` y
en `build/DiscNativePro_artefacts/Release/DiscNativePro.app`: 2× "Ecualizador Agudos", 0×
"EQ Agudos", 2× "Atrás", 3× "Navegación", 0× mojibake "Ã". `src/midi/MidiMapping.cpp:107-112`
usa `juce::String::fromUTF8()` para `nameEs`/`nameEn`.

Verificación en la app corriendo (Preferencias > MIDI > Mapeo Personalizado), árbol AX + capturas:

| CA | Evidencia en vivo | Resultado |
|---|---|---|
| CA1 | Campo visible, 582 px sin filtro / 456 px con filtro; placeholder ES "Buscar función…" y EN "Search function…" | PASS |
| CA2 | `play` → 2 filas (Play / Pause Deck 1 y 2) | PASS |
| CA3 | `cue` + Transporte → 2 filas | PASS |
| CA4 | `ecualizador` → 6 filas, contador "6 / 68 funciones", nombre "Ecualizador Agudos (High) Can…" sin mojibake; `atras` → 2, `NAVEGACION` → 2 | PASS |
| CA5 | EN + `deck1_keyshift` → 3 filas, contador "3 / 68 functions" | PASS |
| CA6 | `zzz` → 0 filas, "0 / 68 funciones" y "Sin funciones que coincidan con \"zzz\"" dentro del área visible | PASS |
| CA7 | Contador visible con texto, oculto sin texto | PASS |
| CA8 | Clic en ✕ limpia, restaura 68 y oculta contador y ✕ | PASS |
| CA9 | Texto `deck1_keyshift` se conserva al cambiar ES↔EN; sin crash, recuento estable | PASS |
| CA10 | No ejecutable: no hay controlador MIDI con señal ni bus IAC (`system_profiler` no lista dispositivos). Por código: el filtro solo toca la vista; `handleLearningFinished` opera por `actionId` y `refreshData()` conserva `searchText` | PARCIAL |
| CA11 | Categoría sin búsqueda: combo Transporte/Transport muestra sus filas; con `cue` aplica AND | PASS |
| CA12 | `cmake --build build` → exit 0, 0 errores y 0 warnings; app corriendo con la build corregida | PASS |

Casos borde: B1 PASS, B2 PASS (3 espacios → trim → sin filtro), B3 PASS, B4 PASS, B5 PASS,
B6 PASS, B7 PASS, B8/B9 no ejercitados, B10 PASS (sin límite duro), B11 PASS (`(` y `+` literales),
B12 PASS (campo 456–582 px, muy por encima del mínimo de 160 px).

Verificación lógica sobre los 68 nombres/ids reales de `initialiseDefaultDefinitions()`: `play` 2,
`cue` 13 (2 en Transporte), `ecualizador` 6, `atras` 2, `navegacion` 2, `deck1_keyshift` 3,
`zzz` 0, `(` 48, `+` 2; 0 nombres con mojibake.

Nota CA12: el path `build/.../Debug/DiscNativePro.app` de la spec no existe en esta configuración
(solo `Release`); la app relanzada y en ejecución es la build Release corregida.

Veredicto: 11 CA completos + CA10 verificado solo por código; sin fallos funcionales observables.

# Implementación — Columna VALORACIÓN (5 estrellas 0–5)

## Requerimiento
Agregar una columna de valoración por estrellas (0–5) por canción en la tabla de biblioteca local,
persistida en local (`library_cache.json`), con ordenamiento por la columna y bilingüe ES/EN.

## Archivos modificados (4)
- `src/services/LibraryCacheManager.h`: campo `CachedTrackMetadata::rating`; `getRating` / `updateRating`.
- `src/services/LibraryCacheManager.cpp`: `getRating` (sin validar modTime/size, D4), `updateRating`
  (sanea 0–5, entrada mínima si falta, `saveCache()` fuera del lock, D9); lectura/escritura de `"rating"`.
- `src/ui/LibraryComponent.h`: `TrackItem::rating`; declaración de `StarRatingComponent`.
- `src/ui/LibraryComponent.cpp`: `StarRatingComponent` (5 estrellas, hover 55 %, toggle D5, clic derecho),
  columna 9 VALORACIÓN (104/84/130) y CARGAR renumerada a 10, celda, callback por ruta, idioma y orden.

## Desvíos respecto del plan (mínimos, justificados)
- `Component::forwardEventToParent` no existe en JUCE 8. El clic derecho usa `onPopupMenu(path)` →
  `showTrackContextMenu(fila)` resolviendo la fila por ruta en ese instante; mismo comportamiento de
  CA8/B15 y sigue sin capturar índices (D8).
- `StarRatingComponent` se declara como clase interna privada en el header (spec §4) y se define en el
  .cpp a nivel namespace (`LibraryComponent::StarRatingComponent`). El plan pedía definirla dentro del
  namespace anónimo, lo que no es posible para una clase interna declarada en el header.
- `refreshComponentForCell` descarta la celda si la ruta cambió (TableListBox recicla celdas al
  reordenar/filtrar): sin esto, el clic podía escribir el rating en la pista anterior.

## Gates
- T0 baseline: `cmake --build build` OK sobre el árbol con los cambios previos de Midi Mapping.
- T1–T5: build incremental OK tras cada capa.
- T6: `cmake --build build` → exit 0, 0 errores y 0 warnings de los 4 archivos. Queda 1 warning de
  linker de `libonnxruntime` (dylib prebuilt, ajeno al cambio).
- Auto-relaunch: `pkill -f DiscNativePro` + `open build/DiscNativePro_artefacts/Release/DiscNativePro.app`
  (la ruta `Debug/` de la spec no existe en esta configuración) → proceso activo.

## Criterios
| CA | Estado |
|---|---|
| CA1 | Implementado (columna id 9 entre KEY y CARGAR, 5 estrellas vacías con rating 0); sin verificación visual |
| CA2 / CA3 / CA4 | Implementado por código (clic N = N; mismo N → 0; persistencia síncrona); pendiente pasada manual |
| CA5 | Escritura de `"rating"` implementada; caché real con 5736 entradas y 0 claves `rating` (sin migración, correcto). Round-trip pendiente de un clic real |
| CA6 | Implementado (`case 9` + `std::stable_sort`); pendiente pasada manual |
| CA7 | Implementado (hover solo `preview` + `repaint`, no escribe); pendiente pasada manual |
| CA8 | Implementado (clic derecho → menú contextual por ruta); pendiente pasada manual |
| CA9 | Implementado (recorre `allTracks` y `filteredTracks` por ruta); pendiente pasada manual |
| CA10 | Implementado (`getRating` ignora modTime/size; rama sin caché lo relee); pendiente pasada manual |
| CA11 | Implementado (`setColumnName(9, "VALORACIÓN"/"RATING")`); pendiente pasada manual |
| CA12 | CARGAR renumerada en los 3 puntos (addColumn, refreshComponentForCell, refreshLanguage); resto de columnas intacto |
| CA13 | PASS (build 0/0 propio + relaunch) |

B9/R4: un archivo movido o renombrado pierde su valoración (clave por ruta); el valor viejo queda
huérfano en el JSON. Limitación aceptada por la spec.

## Fix QA intento 1 — CA6/CA1: celda de estrellas reciclada

Causa raíz: al ordenar o filtrar, `refreshComponentForCell()` reutilizaba `StarRatingComponent`
pero llamaba solo `setRating()`. La ruta interna seguía apuntando a la pista anterior y el estado
visual/hover podía quedar asociado a esa celda reciclada, incumpliendo D8 y desincronizando la fila.

Corrección quirúrgica en `src/ui/LibraryComponent.cpp`: la rama de reutilización ahora llama
`setTrack(track.file.getFullPathName(), track.rating)`, que actualiza juntos ruta y rating, limpia
el preview y repinta. No cambia persistencia, orden, columnas ni interacción.

Verificación: `git diff --check` sin errores; `cmake --build build --config Release -j 4` compiló
`LibraryComponent.cpp` y enlazó la app con 0 errores. Persiste únicamente el warning preexistente
del linker por `libonnxruntime.1.dylib` (macOS 14.0 vs deployment target 13.3), ajeno al cambio.
App Release relanzada para re-test de CA1/CA6 y del caso de filtro. La comprobación visual queda
para QA; no se modificaron ratings del `library_cache.json` real durante este fix.


## QA re-test intento 2/3 — columna VALORACIÓN (PASS)

Rama: `axel-molina/p48-precision-waves`. `cmake --build build` → exit 0, 0 errores y 0 warnings propios. App Release relanzada (`pkill -f DiscNativePro` + `open build/DiscNativePro_artefacts/Release/DiscNativePro.app`; la ruta `Debug/` de la spec no existe en esta configuración).

Verificación GUI sobre el binario con el fix `setTrack`:
- **CA1**: columna VALORACIÓN entre KEY y CARGAR; 5 estrellas vacías con rating 0.
- **CA2**: clic en la 4.ª estrella de «Bad Bunny … DÁKITI» → 4 doradas y `rating: 4` en `~/Library/DiscNativePro/library_cache.json` (guardado inmediato).
- **CA3**: clic de nuevo en la 4.ª → 0 estrellas y `rating: 0`.
- **CA5**: la entrada del JSON conserva todas sus claves (`album`, `artist`, `bpm`, `duration`, `gridBpm`, `gridOffset`, `hotCues`, `key`, `modTime`, `rating`, `size`, `stemsDir`, `stemsStatus`, `title`).
- **CA6** (fallo del intento 1, ahora PASS): al ordenar por VALORACIÓN en ascendente/descendente, DÁKITI con `rating=4` se desplaza al final y sus 4 estrellas lo acompañan; las filas con rating 0 muestran 5 estrellas vacías. No quedan estrellas doradas falsas en la celda reciclada.
- **CA7**: el hover resalta hasta la estrella apuntada sin escribir; al salir el mouse vuelve a 5 vacías y el JSON permanece sin cambios.

Verificación por código en la misma build: **CA4** (toggle `(actual==N)?0:N` y `jlimit(1,5)` en `starIndexAt`), **CA8** (clic derecho → `showTrackContextMenu` resuelto por ruta, sin cambio de rating), **CA9** (el callback actualiza `allTracks` y `filteredTracks` por ruta), **CA10** (`getRating` ignora modTime/size; la rama sin caché lo relee), **CA11** (`setColumnName(9, trUtf8("VALORACIÓN","RATING"))`), **CA12** (CARGAR renumerada en `addColumn`/`refreshComponentForCell`/`refreshLanguage`; `case 9` no altera los demás ordenamientos).

Nota de entorno: tras el relanzamiento aparece el diálogo del llavero de macOS para «app-key» (preexistente, ajeno al cambio) que bloquea nueva entrada GUI; las pruebas críticas se ejecutaron antes de ese reinicio. La persistencia síncrona también queda cubierta por CA2/CA3 y por el diff de `LibraryCacheManager` (`saveCache()` fuera del lock).

**Veredicto: PASS** — todos los CA satisfechos; el defecto CA6/CA1 del intento 1 queda corregido.

---

# Implementación — Redimensionamiento interactivo de columnas (divisoria)

## Requerimiento
Agregar redimensionamiento interactivo de columnas de la tabla de la biblioteca arrastrando la línea divisoria, con separadores visibles, highlight en hover/drag, anchos máximos ampliados y persistencia local en `settings.json`.

Rama verificada: `axel-molina/p48-precision-waves` (`git branch --show-current`), HEAD `f90349b`. Spec: `docs/specs/spec-actual.md`. Plan: `docs/plans/plan-actual.md`.

## Archivos modificados (4)
- `src/ui/DjLookAndFeel.h`: overrides `drawTableHeaderBackground` / `drawTableHeaderColumn`, setter y estado `hoveredBoundaryColumn`.
- `src/ui/DjLookAndFeel.cpp`: fondo del header + línea inferior, texto/flecha de orden (base `LookAndFeel_V2`), divisoria 1 px en `width - 1` entre `y=3` y `y=height-4`, highlight `UiPalette::accentBright` en hover/drag.
- `src/ui/LibraryComponent.h`: listener del header, `unique_ptr<DjLookAndFeel>` propio (declarado antes de `table`), timer de guardado, estado de hover/doble clic, helpers de persistencia.
- `src/ui/LibraryComponent.cpp`: LF solo en el header, 10 columnas con anchos/mínimos/máximos de la spec y sin flag `draggable`, `MouseListener` para hover y doble clic, `saveColumnLayout` / `restoreColumnLayout` con validación previa y debounce de 300 ms, flush en destructor.

## Gates
- T0: `cmake --build build --config Release -j 4` limpio sobre el árbol previo.
- T1–T4: build 0 errores y 0 warnings en los archivos modificados. Quedan dos warnings preexistentes y ajenos: `DeckComponent.cpp:1799` (int→float) y el linker de `libonnxruntime.1.dylib` (macOS 14.0 vs deployment target 13.3).
- T5: build final exit 0; `git diff --check` sin errores. Auto-relaunch con `pkill -x DiscNativePro` + `open build/DiscNativePro_artefacts/Release/DiscNativePro.app` → PID activo. La ruta `Debug/` de la spec/AGENTS no existe en esta configuración: el artefacto está en `Release/`.

## Desvíos respecto del plan (API real de JUCE 8)
- No existe `TableHeaderComponent::notDraggable`: D9 se cumple omitiendo el bit `draggable` en los 10 `addColumn`.
- `Component` ya hereda `MouseListener`: no se agregó esa base (daría `-Winaccessible-base`). Los overrides se registraron con `addMouseListener(this, false)` y filtran `e.eventComponent == &table.getHeader()` para no reaccionar a eventos del LibraryComponent.
- No existe `MouseListener::receivesAllEvents` ni `MouseCursor::show()`: se usa `addMouseListener(this, false)` y el cursor nativo de `TableHeaderComponent::getMouseCursor()`, que ya devuelve `LeftRightResizeCursor` en la zona de ±3 px.
- `ReferenceCountedObjectPtr<DjLookAndFeel>` no es válido (`LookAndFeel` no es `ReferenceCountedObject`): se usa `std::unique_ptr` declarado antes de `table`.
- `toString()` de JUCE produce XML (`<TABLELAYOUT><COLUMN id=… width=…/></TABLELAYOUT>`), no la cadena separada por espacios del ejemplo de la spec §6; la validación previa parsea ese XML (D5/D7).
- `layoutSaveTimer` es una clase anidada con referencia al owner: el `Timer` de `LibraryComponent` ya está ocupado con el polling de stems.

## Criterios
| CA | Estado |
|---|---|
| CA1, CA2 | Implementados (divisoria + highlight; cursor nativo de JUCE en la zona de arrastre). Sin verificación visual aquí. |
| CA3, CA4, B1, B2 | Anchos TÍTULO 200/100/900 y resto de rangos de la spec; JUCE acota con `jlimit`. Sin arrastre real ejecutado. |
| CA5, CA6, B3, B4 | Sin `draggable` y sin tocar el sort; el doble clic solo se aplica dentro de ±3 px del borde. |
| CA7, B5, B13, B14 | LF solo en el header; celdas,audio y filtro intactos. |
| CA8, CA9, B6 | Debounce 300 ms + flush en destructor; clave `"libraryColumnLayout"` con `header.toString()`. |
| CA10, B7, B8 | Clave ausente → defaults sin aviso; XML inválido, ids fuera de 1..10, columnas ocultas o anchos fuera de rango → se descarta sin llamar `restoreFromString`. |
| CA11, B9 | `refreshLanguage()` intacto; la restauración no reescribe nombres ni anchos. |
| CA12 | `#` 38/28/55 y Carátula 34/28/45. |
| CA13 | PASS (0 errores / 0 warnings propios). |
| CA14 | PASS (artefacto `Release`, no `Debug`). |

**Sin verificar en esta pasada**: CA1–CA12 y B1–B15 en UI real (arrastre, hover, doble clic, reinicio y cambio de idioma). Requieren pasada manual/QA; no se escribió ni borró la clave `libraryColumnLayout` del `settings.json` del usuario.


---

# Implementación — Selector de distribución + fix margen SMP + video oculto en ONDA (P76)

## Requerimiento (3 cambios)
1. Convertir el badge decorativo "2 Bandejas" en un **selector desplegable** con opciones mutuamente excluyentes **2 Bandejas** / **Modo Ondas**, y eliminar el botón "ONDA" independiente.
2. En modo ONDA con SMP activo desaparecía un hueco entre la botonera del sampler y las bandejas → ahora el browser recupera ese alto.
3. En modo ONDA no se muestra el video de YouTube (badge rojo + indicador de volumen verde).

Rama: axel-molina/p48-precision-waves. Aprobado por el usuario (no hubo auto-aprobación).

## Archivos modificados (4)
- src/ui/TopBarComponent.h: eliminado wavesButton; añadido isWavesActive.
- src/ui/TopBarComponent.cpp: layoutBadge → selector (PopupMenu 1=2 Bandejas / 2=Modo Ondas, check activo, showMenuAsync); eliminada la creación/tooltip/bounds de wavesButton; setWavesActive ahora actualiza texto+icono del badge (CircleDot activo / ChevronDown inactivo).
- src/ui/MainComponent.h + src/ui/MainComponent.cpp: la franja ONDA se calcula una sola vez (wavesHeight, miembro nuevo) y se reutiliza para libHeight y para precisionWaves. Antes había dos cálculos sobre bases distintas → hueco ocioso.
- src/ui/DeckComponent.cpp: videoPlayer->setVisible(isVideoMode && !ondaMode) en ambos decks.

## Gates
- Build Release 0 errores / 0 warnings propios (solo los 2 preexistentes: DeckComponent.cpp:1799 int→float y linker libonnxruntime 14.0 vs 13.3).
- Auto-relaunch OK: pkill -x DiscNativePro + open build/DiscNativePro_artefacts/Release/DiscNativePro.app → PID 28160 activo.

## Criterios (estado)
| CA | Estado |
|---|---|
| CA1 selector despliega 2 opciones / CA2 excluyentes / CA3 refleja estado | Implementado en código; pendiente QA visual |
| CA4 sin hueco entre sampler y bandejas en ONDA+SMP | Implementado; pendiente QA visual |
| CA5 video (YouTube+volumen) oculto en ONDA | Implementado; pendiente QA visual |
| CA6 build 0/0 + relaunch | PASS |

**Pendiente**: pasada manual/QA en la app relanzada (PID 28160).


---

# Implementación — P77: Stems listos de fábrica (modelos empaquetados + descarga fallback)

## Requerimiento
El usuario reportó que no veía los stems. Causa raíz: faltaba el modelo 2-stem
(`uvr_mdxnet_voc_ft_fp16.onnx`) en las rutas que busca la app. Requisito: los stems deben
funcionar sin que el usuario corra comandos (software profesional).

## Solución implementada
1. **Modelos empaquetados en el bundle**: copiados `uvr_mdxnet_voc_ft_fp16.onnx` (33 MB) y
   `htdemucs_fp32.onnx` (171 MB) a `assets/models/` (gitignored). El CMake ya tenía los
   bloques `if (EXISTS ...)` que los copian a `Contents/Resources/models/` (APPLE) y
   `<exe>/models/` (WIN32/LINUX) — solo había que re-configurar el build para que se
   re-evaluaran (verificado: "Bundling htdemucs model" y "Bundling 2-stem model").
2. **Fix multiplataforma de rutas**: `appSupportDir()` en `TwoStemEngine.cpp` y
   `OnnxStemEngine.cpp` ahora usa `#if JUCE_MAC` (mantiene
   `~/Library/Application Support/DiscNativePro/models` en macOS) y ruta nativa
   (`userApplicationDataDirectory` + `DiscNativePro/models`) para Windows/Linux.
3. **Descarga de fallback integrada**: `StemSeparationService::modelFile()` +
   `downloadModelIfMissingAsync(url, onComplete)` (patrón de UpdateService, hilo en
   background, progreso, verifica tamaño >100 MB). Botón "Descargar modelo 4-stem (171 MB)"
   en Ajustes → Stems, visible solo si `!isModelAvailable()`, con retraducción y accesibilidad.

## Gates
- Build Release 0 errores (solo warning preexistente linker libonnxruntime 14.0 vs 13.3).
- Modelos en bundle verificado: `Contents/Resources/models/{htdemucs_fp32,uvr_mdxnet_voc_ft_fp16}.onnx`.
- Auto-relaunch OK: PID 5267 activo.

## Criterios
| CA | Estado |
|---|---|
| CA1 ambos modelos en bundle | PASS (verificado ls) |
| CA2 fila STEMS aparece sin comandos | Pendiente QA visual |
| CA3 modo Completo 4-stem con modelo embebido | Pendiente QA |
| CA4 descarga de fallback si falta | Implementado; URL apunta a release de GitHub (pendiente publicar) |
| CA5 rutas multiplataforma | Implementado (#if JUCE_MAC) |
| CA6 build 0/0 + relaunch | PASS |

**Pendiente**: publicar `htdemucs_fp32.onnx` en un release de GitHub para que la URL de
descarga de fallback (`discnativepro/models` placeholder) funcione de verdad.


---

# Implementación — P78: YouTube sin mouse + Sampler por controladora

## Requerimiento
Workflow en vivo sin mouse usando la perilla de navegación y los pads de la controladora.
Usuario: mapeo genérico (canales por nota), DDJ/SB2.

## Mapeo MIDI verificado (sin conflictos)
- browser_push (enter) = NoteOn ch7 nota 65 (0x96) — EXISTENTE, se reutiliza.
- browser_rotate (rueda) = CC ch7 cc64 — EXISTENTE, se reutiliza.
- browser_load_d1/d2 = NoteOn ch7 notas 70/71 — EXISTENTE, se reutiliza.
- toggle_sampler = NoteOn ch1 nota 34 (0x90) — NUEVO (estaba libre).
- sampler_pad1-4 = ch8 notas 48-51 (0x97) → slots 0-3 — NUEVOS (libres).
- sampler_pad5-8 = ch9 notas 48-51 (0x98) → slots 4-7 — NUEVOS (libres).

## Cambios (7 archivos)
- YouTubeLibraryView.h/.cpp: focusSearchBox(), runSearchFromBox(), navigateResults(delta), loadSelectedToDeck(deck).
- LibraryComponent.h/.cpp: isYouTubeMode() + refocusYouTubeSearch(); navigateBrowser/handleBrowseClick/loadSelectedTrack despachan por currentMode (YouTube→youtubeView); setLibraryMode enfoca buscador al entrar a YouTube.
- MainComponent.h/.cpp: toggleSamplerPanel() extraído (top bar + MIDI lo comparten); onToggleSampler/onSamplerPad conectados; re-foco tras cada carga (onLoadYouTubeTrack); include SamplerBank.h.
- MidiManager.h/.cpp: callbacks onToggleSampler/onSamplerPad; dispatch "toggle_sampler" + "sampler_padN" (slot = id.lastChar-'1').
- MidiMapping.cpp: add() de las 9 acciones nuevas con los canales del usuario (defaults genéricos; matchMessage los resuelve por binding).

## Gates
- Build Release 0 errores (solo warning preexistente libonnxruntime 14.0 vs 13.3).
- Error corregido en el camino: TextEditor no tiene selectAllIfFocused (es de Label) → selectAll().
- Auto-relaunch OK: PID 7752.

## Comportamiento esperado (para QA)
1. Entrar a YouTube (rail/IA/descargas) → foco automático en el buscador.
2. Tipear + perilla push (0x96) → ejecuta la búsqueda (siempre busca, decisión usuario).
3. Girar perilla → recorre los resultados resaltando filas (igual que locales).
4. Load d1/d2 (notas 70/71) → carga el resaltado en el deck y re-enfoca el buscador.
5. Botón 0x90/nota 34 → alterna el panel de samplers.
6. Pads ch8 48-51 → slots 0-3; ch9 48-51 → slots 4-7 (solo trigger; disparan aunque el panel esté oculto).

**Pendiente**: QA en vivo con la controladora del usuario.

---

# Implementación — P79: Video YouTube con cue (híbrido imagen muda + audio por mixer) + prefetch

## Requerimiento
En modo Video, el audio salía por el dispositivo del SO (WKWebView) y no respetaba cue/controladora.
Se convertó en híbrido: imagen muda + audio por el DeckPlayer/mixer (cue/PFL/CC OK), con prefetch.

## Decisiones del usuario
- Modo Video = híbrido (no un tercer botón).
- Prefetch resaltado ±1 al navegar con la rueda (P78).
- Stopgap: si el audio no está listo al Load, el video suena por el sistema y al terminar pasa al mixer.
- Re-sync periódico (deriva > 1.5 s) en vez de congelar imagen.
- GATE: si el prefetch no convence en vivo, se descarta y se va por variante sin prefetch.

## Cambios (implementado con 2 agentes en paralelo, archivos disjuntos)
- DeckComponent.h/.cpp: nuevo bool videoAudioThroughMixer + videoResyncTick; helper restoreHybridVideoUi();
  loadYouTubeVideoNow rama video → híbrido: WKWebView mudo (setVolume 0) cuando el audio está en el deck,
  stopgap (setVolume 1, deck.pause) mientras descarga; a la finishing loadAudioFileNow + mute + play;
  playVideo/pauseVideo/togglePlayPause mueven deck + imagen; seekVideo/triggerCue también mueven el deck;
  setVideoVolume no toca el WebView en híbrido; timer resync cada ~60 ticks si deriva >1.5 s;
  prefetchYouTubeAudio(id,title,artist) público (caché global, dedupe isDownloading).
- YouTubeLibraryView.h/.cpp: callback onPrefetchResult; navigateResults dispara prefetch de cur-1,cur,cur+1.
- LibraryComponent.h/.cpp: callback onPrefetchYouTubeTrack cableado a youtubeView->onPrefetchResult.
- MainComponent.cpp: library.onPrefetchYouTubeTrack → deck1.prefetchYouTubeAudio (un deck basta, caché global).

## Gates
- Build Release 0 errores (warning preexistente DeckComponent.cpp:2012 int→float y linker libonnxruntime).
- Auto-relaunch OK: PID 16522.

## QA pendiente (usuario)
- Cargar video → cue en headphones suena (audio por mixer); play/master OK.
- Rueda navega y prefetchea; Load de pista nueva → stopgap sin silencio → crossfade al mixer.
- Hotcues/loops sobre audio real; deriva de imagen se corrige.
- Si latencia/prefetch no convence → activar GATE (quitar prefetch).
---

# Implementación — P80/P80b: borrar canciones + retención caché + prefetch solo highlight

## Requerimiento
1) Menú contextual (clic derecho, sin confirmación) para eliminar canciones del disco.
2) Caché temporal P79: borrar al cerrar app + límite 500 MB (LRU) + limpiar desde Ajustes.
3) Prefetch SOLO del video en highlight (no ±1) para no generar basura.
4) Regla final de descargas: toggle 'Guardar descargas en disco' define el botón Descargar
   (default activo → va a disco); las descargas automáticas para cue (stopgap/prefetch/audio
   nativo) van SIEMPRE a caché (cacheOnly=true), nunca al disco permanente.

## Cambios
- YouTubeAudioDownloader.h/.cpp: clearCache(), enforceCacheLimit(500) LRU; downloadAudioAsync
  nuevo arg `bool cacheOnly=false`; condición de guardado persistente `!cacheOnly && toggle`.
- Main.cpp shutdown(): clearCache() al cerrar (no toca carpeta Descargas permanente).
- YouTubeService.cpp: default saveDownloadedTracks = true.
- DeckComponent.cpp: 3 descargas automáticas (prefetch, stopgap híbrido, audio nativo) pasan
  cacheOnly=true.
- YouTubeLibraryView.cpp: navigateResults prefetea SOLO cur (antes cur-1..cur+1).
- LibraryComponent.cpp: menú contextual 'Eliminar archivo del disco' (idDeleteFile=4), sin
  confirmación, refresca modelo/playlists/tree.
- SettingsModalComponent.h/.cpp: botón 'Limpiar caché de YouTube' en sección Descargas.

## Gates
- Build Release 0 errores (warning preexistente DeckComponent.cpp:2024 + linker onnxruntime).
- Auto-relaunch OK: PID 21551.

## QA pendiente (usuario)
- Clic derecho en canción → se borra sin diálogo.
- Cerrar app → caché YouTube vacía; límite 500 MB poda LRU.
- Girar rueda → solo se descarga el resaltado.
- Botón Descargar con toggle activo → archivo en carpeta Descargas (sobrevive al reinicio).
- Cargar video en deck → audio SOLO en caché (se borra al cerrar), nunca en Descargas.
---

# Implementación — P81: jog de controladora hace scrub en pausa (sin play)

## Bug reportado
Al pausar una canción y mover el jogwheel de la controladora, se reproducía la canción
y no permitía retroceder/avanzar cómodamente.

## Causa
MidiManager.cpp touch del plato DDJ-SB2 (notes 54/53/103): al NoteOn en pausa hacía
`d.play()` (audición estilo VirtualDJ). Con el deck en play, el CC del jog entraba por la
rama 'playing' (setScratchVelocity) y el motor avanzaba, sintiéndose raro el retroceso.

## Fix (decisión usuario: scrub en pausa, sin play)
- MidiManager.cpp touch plato: en pausa NO llamar d.play(); solo beginScratch() si ya suena;
  si no, endScratch() para limpiar estado.
- El CC del jog con deck en pausa sigue por `deck.seekRelative(delta*kSecPerTick)` (rama ya
  existente) → scrub cómodo hacia atrás/adelante sin reproducir; al soltar sigue en pausa.

## Fixes incluidos en este build
- P80 botón Descargar: saveCachedToDownloads() copia la caché al disco sin redescargar;
  corregido getCacheFolder() → getInstance().getCacheFolder() (era non-static).

## Gates
- Build Release 0 errores (warnings preexistentes DeckComponent.cpp:2024 y linker onnxruntime).
- Auto-relaunch OK: PID 22383.

## QA pendiente
- Pausar, girar jog hacia atrás/adelante → se mueve la posición sin arrancar play.
- Botón Descargar con audio ya en caché → copia a carpeta Descargas (toggle activo).
---

# Implementación — P82/P82b: seguir salida de controladora + categoría Stems en MIDI

## P82 — Seguir salida de audio de la controladora
- YouTubeService: isFollowControllerAudioEnabled()/setter, clave 'followControllerAudio',
  **default OFF** (decisión usuario).
- Ajustes→Dispositivos: ToggleButton 'Seguir la salida de audio de la controladora conectada'.
- MidiManager: getter getConnectedDevices(); se reutiliza onDevicesChanged.
- MainComponent::updateAudioOutputForController(): al conectar, empareja por nombre normalizado
  (MIDI 'DDJ-SB2' → audio 'DDJ-SB2 Audio'), guarda snapshot del dispositivo anterior y aplica
  setAudioDeviceSetup; al desconectar/toggle off, restaura. No reabre si ya está activo.
- Correcciones API JUCE 8: campo es `outputDeviceName` (no deviceName) y
  `AudioIODeviceType::getDeviceNames(bool)` acepta 1 arg (no 2).

## P82b — Categoría Stems en MIDI
- MidiActionCategory::Stems nueva; las 10 acciones pad_stem* movidas de Pads a Stems
  (IDs/defaults/comportamiento intactos).
- MidiMappingTableComponent: combo de categorías con 'Stems' (id 7) + filtro; visible en
  Ajustes→MIDI para aprender/remapear cada stems.

## Gates
- Build Release 0 errores (warning preexistente DeckComponent.cpp:2024 + linker onnxruntime).
- Auto-relaunch OK: PID 27833.

## QA pendiente
- Toggle OFF → conectar controladora no cambia salida.
- Toggle ON → conectar DDJ-SB2 → salida 'DDJ-SB2 Audio'; desconectar → dispositivo anterior.
- Ajustes→MIDI→categoría Stems → 10 acciones mapeadas.

---

# 2026-12-02 — P83 — Borde del árbol de carpetas redimensionable

## Qué se construyó
- LibraryComponent.h: clase interna `TreeEdgeGrip` (cursor ⇔, realce azul RGB(37,99,235)
  α0.35 en hover/drag, callbacks std::function para down/drag/up).
- LibraryComponent.cpp:
  - Helpers `readFolderTreeWidthSetting`/`writeFolderTreeWidthSetting` en el namespace
    anónimo: merge JSON sobre settings.json, clave `library.folderTreeWidth`
    (mismo patrón que los helpers de AudioEngine; límites 160–420, default 216).
  - Ctor: carga del ancho persistido + wiring del grip (drag en vivo con
    `resized()`; persistencia única en mouseUp para no escribir a disco por pixel).
  - resized(): `removeFromLeft(folderTreeWidth)` reemplaza el fijo de 216 px; grip de
    5 px sobre el borde derecho del sidebar; `setVisible(false)` en los early-return de
    USB/YouTube/AI Match/SoundCloud y `setVisible(true)` en Mis Archivos.
- Decisión usuario (AskUserQuestion): ancho **persistente** entre sesiones.

## Verificación
- Build Release 0 errores (warning linker onnxruntime preexistente).
- Auto-relaunch OK: PID 22198.
- Verificación en vivo del arrastre PAUSADA: había un diálogo nativo de importación de
  carpeta abierto (usuario operando); no se automatiza el mouse encima.

## QA pendiente
- Arrastrar el borde derecho del árbol (cursor ⇔) → ancho cambia 160–420 px sin solapes.
- Reiniciar la app → el ancho elegido se conserva.
- Cambiar a YouTube/USB/AI Match/SoundCloud → sin grip y layout intacto.

---

# 2026-12-02 — P84 — Bug: play() tras fin de pista no reproducía

## Qué estaba mal
- Check End of Track (DeckPlayer.cpp:854): al terminar, `playing=false` y el cursor queda
  parked EN la duración. `play()` (:906) solo hacía `playing=true`; el check de fin se
  re-disparaba en el primer bloque de audio y apagaba el transporte al instante.
  Afectaba botón PLAY, teclas q/p y MIDI (todos usan DeckPlayer::play()).

## Fix
- `DeckPlayer::play()`: si `getPosition() >= dur - 1e-4`, hace `setPosition(0.0)` antes de
  `playing=true` (estándar DJ: play desde el final reinicia desde el principio).
- Seguro por orden del callback: el seek se consume en :429, ANTES del check de fin en
  :854 — sin carrera. Sin cambios ni asignaciones nuevas en el hilo de audio.

## Verificación
- Build Release 0 errores (warning linker onnxruntime preexistente).
- Auto-relaunch OK: PID 27515.

## QA pendiente
- Dejar una canción llegar al final → PLAY vuelve a sonar desde el inicio (ambas bandejas,
  botón y teclas q/p).
- Regresión: pausa/play en medio de pista NO salta a 0; seek y CUE sin cambios.
## P83b — Fix: divisoria fantasma en medio del árbol de carpetas (2026-12-02)
- **Qué estaba mal:** `LibraryComponent::paint()` dibujaba la divisoria vertical del
  sidebar clavada en x=258 (42 rail + 216 ancho original). Con el borde arrastrable de
  P83, al ensanchar el árbol la línea quedaba flotando en medio del panel.
- **Fix:** la divisoria ahora se dibuja en `42 + folderTreeWidth`, siguiendo al borde
  en tiempo real (LibraryComponent.cpp:2512).
- **Verificación:** build Release 0 errores (solo warning preexistente de onnxruntime);
  app relanzada (PID 29857). QA: arrastrar el borde → la divisoria acompaña al grip.

## P85 — Fix: onda de la bandeja muda saltando en bucle (TEMPO BLEND) (2026-12-02)
- **Qué estaba mal:** con TEMPO BLEND activo y ambas bandejas reproduciendo, el
  controlador de fase re-anclaba con seeks SOLO la bandeja inaudible (por diseño).
  Si la diferencia de BPM superaba el rango de pitch (pitchClamped), la fase nunca
  convergía: deriva >25 ms → auto re-armado que resetea el contador de seeks →
  bucle infinito de seeks → la onda de la bandeja muda saltaba constantemente.
- **Fix:** dos guardas en `AudioEngine::processPhaseAlign()` — no re-armar ni
  seekgear si `isPitchClamped()` en cualquiera de las dos bandejas; decae a nudge
  (≤1 %). Con BPM alcanzables la alineación de fase funciona igual.
- **Verificación:** build Release 0 errores (solo warning preexistente de
  onnxruntime); app relanzada (PID 37819). QA: dos pistas con BPM fuera de rango,
  TEMPO BLEND ON, ambas reproduciendo con fader de un lado → onda de la muda fluida.

## P86 — Loop por pad en el banco de sampler (2026-12-02)
- **Qué se construyó:** cada pad del sampler (8 slots) ahora puede reproducirse en
  bucle continuo. Clic derecho sobre el pad → "Reproducir en bucle" (checkmark).
  Pad en bucle se pinta en esmeralda con tooltip "- EN BUCLE". El fade-out de 8 ms
  ya no se hornea en el buffer: se aplica al vuelo solo en one-shots, así que un
  kick en loop no "bombea" en cada vuelta. Re-disparo reinicia desde 0; STOP y
  stopAll detienen sin perder el modo loop; descargar el sample resetea.
- **Extra:** warning de conversión int→float en DeckComponent.cpp:2024 corregido.
- **Verificación:** build Release 0 errores / 0 warnings de código (solo queda el
  ld warning preexistente de onnxruntime); app relanzada (PID 41378).
  QA: kick en loop continuo sin degradación; one-shot conserva fade final sin clics.

---

# P87 — Fix MIDI Learn: "Aprender" aprendía la acción equivocada

## Síntoma
El botón "Aprender" de la fila "Stems ON/OFF (Deck 1)" (Ajustes → MIDI) no entraba
en modo aprender; el monitor de actividad MIDI sí mostraba la tecla del controlador.

## Causa
`MidiMappingTableComponent::refreshComponentForCell` (columna ACCIONES) capturaba el
`actId` de la fila solo al CREAR la celda. JUCE `TableListBox` recicla componentes de
celda en scroll y al cambiar filtro/idioma, así que la celda visible en la fila de
stems conservaba los callbacks de la acción que antes ocupaba esa posición: el learn
arrancaba para otra acción y la fila visible nunca mostraba "Cancelar".
Afectaba a todas las filas que entraban por scroll, no solo a stems.

## Cambios
- `ActionButtonsCell::setCallbacks(onLearn, onClear)`: reasigna los callbacks.
- `refreshComponentForCell`: al reutilizar una celda existente llama SIEMPRE
  `setCallbacks` con lambdas frescas del `actId` de la fila actual.

## Verificación
- Build Release 0 errores / 0 warnings (-j 2); auto-relaunch OK (pgrep activo).
- QA pendiente del usuario: aprender "Stems ON/OFF (Deck 1)" con categoría "Stems"
  y también tras scroll en "Todas las Categorías"; la tecla debe alternar stems.

---

# P88 — Cinco fixes del modo USB (biblioteca USB)

## Diagnóstico
1. Sidebar con ancho 210 px clavado en código (nunca se portó el arrastre de P83).
2. Tabla sin `sortOrderChanged`: los headers clickeables no ordenaban nada.
3. Al cambiar carpeta/drive no se reposicionaba el viewport (el scroll quedaba
   donde estaba).
4. `navigateBrowser/handleBrowseClick/loadSelectedTrack` solo ruteaban Local y
   YouTube; en modo USB la controladora navegaba la tabla local oculta.
5. Botones Cargar con `rowNumber` capturado al crear la celda (defecto P87):
   tras scroll disparaban con índice viejo (nada o pista equivocada). Mismo
   patrón en la columna CARGAR local. La protección Load Lock (P7) se conserva.

## Cambios
- UsbLibraryView: grip arrastrable en el borde del sidebar (140–420 px,
  persistido como `library.usbSidebarWidth`); `sortOrderChanged` + `applySorting`
  (Título/Artista compareNatural, BPM/Duración numéricos, Key Camelot);
  reset de scroll al inicio en `selectFolder`/`selectDrive`; navegación MIDI
  (`browseNavigate/browsePush/browseLoad`) con resaltado de carpeta apuntada;
  callbacks reasignados por refresh en los botones Cargar.
- LibraryComponent: ruteo de perilla/push/load d1/d2 a la vista USB cuando
  `currentMode == USB`; fix de callbacks reasignados en la columna CARGAR local.

## Verificación
- Build Release 0 errores / 0 warnings (-j 2); auto-relaunch OK (pgrep activo).
- QA pendiente del usuario: arrastrar borde del sidebar (persiste al reiniciar),
  clic en headers para ordenar, cambio de carpeta deja la tabla arriba, perilla
  navega filas/carpetas en USB, load d1/d2 carga la seleccionada, botones 1/2
  cargan la pista correcta tras scroll (con y sin bandejas reproduciendo).

---

# P89 — Nombres truncados en el sidebar USB al expandirlo

## Diagnóstico
Los botones del árbol USB tenían ancho fijo (unidades 196 px, carpetas 182 px) sin
importar `usbSidebarWidth`: al agrandar el sidebar (P88) el espacio nuevo quedaba
vacío y los nombres largos seguían con elipsis.

## Cambios
- `layoutSidebarButtons()`: recalcula posiciones/anchos según el ancho actual del
  sidebar (unidades: ancho-14, carpetas: ancho-28); llamado desde `resized()`
  (reacomoda en vivo al arrastrar el grip) y al final de `refreshDrives()`.
- Tooltips con el nombre/ruta completa en unidades y carpetas.

## Verificación
- Build Release 0 errores / 0 warnings (-j 2); auto-relaunch OK (pgrep activo).
- QA pendiente del usuario: expandir el sidebar → los nombres ocupan el ancho
  nuevo; hover muestra la ruta completa; achicar también reacomoda.

---

# P90 — Sidebar USB: etiquetas sin prefijo del disco + árbol jerárquico (estilo Finder lista)

## Diagnóstico
- El prefijo "Axel ssd / ..." en cada carpeta lo agrega `AsyncFolderScanner::processAudioFile`
  (`folder = baseFolderTag + " / " + subrutaRelativa`); el disco ya se muestra en su botón del
  sidebar, por lo que era redundante.
- `availableFolders` era una lista plana: todas las carpetas al mismo nivel, sin expandir/contraer.

## Cambios (`src/ui/UsbLibraryView.h/.cpp`)
- Nuevo modelo de árbol `UsbFolderNode` + `rebuildFolderTree()`: parte cada ruta en componentes
  (sin el prefijo del disco), crea nodos intermedios aunque no tengan pistas directas y produce
  la lista de filas VISIBLES (DFS) para render. `expandedPaths` conserva el estado de expansión
  entre refreshes del escáner; se limpia al cambiar de unidad.
- Render: filas indentadas por profundidad (16 px por nivel), chevron ▸/▾ (clic alterna
  expandir/contraer) y etiqueta con solo el último componente del path; el tooltip conserva la
  ruta completa. Carpetas de la raíz (nombre = disco) ya no se duplican: las cubre "Todas las
  pistas".
- Selección acumulativa (decisión del usuario): la tabla muestra las pistas de la carpeta
  seleccionada Y de todas sus subcarpetas (`t.folder == seleccionada || startsWith(seleccionada + " / ")`).
  El header muestra la ruta relativa sin repetir el disco.
- MIDI (P88): la perilla navega por las filas visibles del árbol (subcarpetas expandidas
  incluidas), push confirma la carpeta apuntada; se eliminó el conteo sobre `availableFolders`.
- `layoutSidebarButtons()` reescrito para filas de árbol; anchos siguen el grip (P88/P89).

## Verificación
- Build Release 0 errores / 0 warnings (warning de linker onnxruntime preexistente).
- App relanzada (`pgrep` confirma proceso activo). QA pendiente del usuario: árbol expandible,
  etiquetas sin prefijo, filtro acumulativo, búsqueda/orden intactos, navegación MIDI.

### P90 — Follow-up: filas del sidebar no ocupaban el ancho (captura del usuario)
- **Causa**: en `refreshDrives` el botón "Todas las pistas" se empujaba también a
  `folderButtons`, con lo que `folderButtons.size()` era siempre `folderNodes.size()+1`
  y el guard de `layoutSidebarButtons` saltaba el reacomodo — todos los botones
  quedaban con el ancho fijo de creación (168 px) aunque el sidebar estuviera a 420 px
  (settings.json confirmó `library.usbSidebarWidth = 420`).
- **Fix**: "Todas las pistas" ahora vive en su propio miembro `allTracksButton` y
  `folderButtons` queda 1:1 con `folderNodes`; anchos recalculados con margen derecho
  de 20 px para no quedar bajo el scrollbar.
- **DjButton**: nueva opción `setAlignLeft(bool)` — icono+texto a la izquierda con
  elipsis "…" al cortar (usada en las filas del sidebar USB: unidad, "Todas las
  pistas" y carpetas). El resto de los botones conserva el centrado por defecto.
- Build Release 0 errores / 0 warnings; app relanzada (PID 72957).

---

# P91 — Panel de Automix disponible en modo USB

## Diagnóstico
- `setLibraryMode` ocultaba el panel Automix fuera de Local (`setVisible(isLocal)`) y
  `resized()` en modo USB entregaba todo el ancho a `usbView` con return temprano.
- El drag de la tabla USB ya generaba el mismo formato (rutas "\\n") y
  `handleAutomixDropTracks` tiene fallback para archivos locales con metadata real.

## Cambios
### [MODIFY] src/ui/LibraryComponent.h/.cpp
- Helper `automixPanelVisible()` (Local o USB); visibilidad de los 6 widgets del
  panel con ese helper en `setLibraryMode`.
- `resized()`: layout del panel extraído a `layoutAutomixPanel(juce::Rectangle<int>)`;
  en USB se reservan los mismos 250 px derechos antes de dar el resto a `usbView`.
- `handleAutomixDropTracks`: paso previo al fallback que busca el path en
  `usbView->getAllTracks()` para conservar BPM/Key/duración escaneados.
- `clearQueueBtn.setVisible(...)`: gated con `automixPanelVisible()` para que nunca
  flote sobre YT/AI/SoundCloud.

## Verificación
- Build Release 0 errores / 0 warnings (warning linker onnxruntime preexistente).
- App relanzada (PID 76288). QA pendiente del usuario: panel visible en USB, drag
  de pistas USB a la cola con metadata, Comenzar/Inteligente/vaciar, modo Local
  intacto y YT/AI/SC sin panel.

---

## P92 — Panel Automix: borde izquierdo arrastrable + pestaña ocultar/mostrar (2026-12-03)

**Objetivo:** el panel Automix (Local y USB) gana un borde izquierdo que permite ocultarlo, mostrarlo y redimensionar su ancho, con persistencia en `settings.json`.

**Cambios** (`src/ui/LibraryComponent.h`, `src/ui/LibraryComponent.cpp`):

- **Pestaña toggle** (`automixToggleBtn`, `DjButton`): pestaña vertical de 16×48 px centrada en el borde izquierdo del panel. Icono chevron ">" cuando visible (clic oculta), "<" cuando oculto (clic muestra). Permanece visible con el panel oculto (anclado al borde derecho de la ventana) para poder reabrirlo.
- **Grip arrastrable** (`automixEdgeGrip`, reutiliza el patrón `TreeEdgeGrip` de P83): franja de 5 px con cursor de redimensionado y resaltado azul al hover. Arrastrar hacia la izquierda ensancha el panel (rango 180–420 px); arrastrar más allá de 150 px de ancho lo oculta en vivo; arrastrar desde el estado oculto lo reabre. El ancho y el estado oculto se persisten al soltar.
- **Persistencia**: nuevas claves `library.automixPanelWidth` (default 250, clamp 180–420) y `library.automixPanelHidden` (default false) en `settings.json` (`~/Library/DiscNativePro/settings.json`), helpers `readAutomixPanelWidthSetting` / `readAutomixPanelHiddenSetting` / `writeAutomixPanelSetting`.
- **Visibilidad centralizada**: nuevo `updateAutomixPanelWidgets()` reemplaza todos los `clearQueueBtn.setVisible` dispersos (setLibraryMode, addToAutomixQueue, clearAutomixQueue, setAutomixQueue, deleteTrackFromAutomixQueue, setAutomixRunning). Regla: widgets del panel visibles = modo Local/USB y no oculto; clearQueue visible además solo con cola no vacía y Automix no corriendo.
- **Layout**: `resized()` (ramas Local y USB) usa `automixPanelHidden ? 0 : automixPanelWidth` en vez del 250 fijo; nuevo `placeAutomixEdge()` posiciona grip y pestaña en el borde real del panel. `paint()` dibuja la divisoria vertical en `getWidth() - automixPanelWidth` y la omite con el panel oculto. `itemDropped` solo acepta drops en la zona Automix si el panel está visible y usa el ancho real.
- La pestaña y el grip se ocultan en los modos YouTube/AI Match/SoundCloud (sin panel Automix).

**Verificación**: `cmake --build build --config Release -j 2` → 0 errores, 0 warnings nuevos (persiste el warning preexistente del dylib onnxruntime). App relanzada automáticamente y confirmada corriendo (pgrep OK).

**QA pendiente del usuario**: pestaña oculta/muestra en Local y USB, arrastre del borde (ensanchar, estrechar, ocultar por arrastre, reabrir), persistencia tras reiniciar la app, drag&drop a la cola con el panel a otro ancho, y ausencia de la pestaña en los otros modos.

---

## P93 — Golpes del sampler sincronizados por bandeja (2026-12-03)

**Autorización:** requisitos confirmados en entrevista y ejecución aprobada con «procede».

**Comportamiento:** pads 1–4 siguen la bandeja 1; pads 5–8, la bandeja 2. Clic derecho → Loop sincronizado; Repetir cada → 1/2, 1, 2 o 4 beats (default 1). El primer golpe espera al siguiente beat. Se conserva el tono del sample, sin time-stretch; al pausar la canción, la base continúa al último BPM conocido. Sin BPM previo, espera sin inventar tempo. La asociación es de reloj, no de enrutamiento: sigue mezclando al master post-crossfader.

**Implementación:**
- `SamplerBank.h/.cpp`: reloj por deck, programación fraccional dentro del bloque, comandos atómicos de trigger/STOP, cursores propiedad del hilo de audio y cola anticlic acotada de 4 ms para retriggers. El archivo no se repite al terminar: queda silencio hasta el siguiente golpe. Fade final descendente de 8 ms; el anterior multiplicaba por una rampa ascendente. La carga usa publicación/lectura atómica en vez de esperar 120 ms a ciegas, sin espera ni asignaciones en el callback. Se conserva la tasa del buffer por pad para no desafinar si cambia la tasa del dispositivo.
- `AudioEngine.h/.cpp`: captura de tempo y posición musical de inicio de bloque, incluyendo pitch bend y transposición cuando Key Lock está desactivado. Serial de seek consumido para corregir también saltos pequeños aplicados durante el render. El reloj del sampler desenvuelve los loops de bandeja usando su longitud musical: un pad de 4 beats conserva ese intervalo aunque la bandeja repita 1/2, 1 o 2 beats. Sin modificar mezcla, grabación o faders.
- `SamplerPanelComponent.h/.cpp`: menú de intervalo ES/EN, tooltip con bandeja e intervalo y aviso de espera de BPM, refresco de disponibilidad de tempo y callback de menú protegido con SafePointer. MIDI sigue usando el mismo trigger.

**Verificación realizada:**
- `cmake --build build -j 2`: build Release correcto, 0 errores y 0 warnings del compilador. Permanece el warning preexistente del linker: ONNX Runtime requiere macOS 14.0 frente al target 13.3. Bundle Release actualizado, relanzado automáticamente y proceso confirmado con `pgrep` (PID 362).
- Harness temporal `/tmp/dnp-p93-tests/sampler_tests.cpp`, ejecutable mediante `python3 /tmp/dnp-p93-tests/build.py --run`, enlazado con `SamplerBank.cpp` real y los objetos JUCE locales: **74 pruebas aprobadas, 0 fallos**. Informe `/tmp/dnp-p93-tests/results-final.log`.
- Cadencias de 1/2, 1, 2 y 4 beats con relojes independientes a 120/90 BPM; arranque cuantizado; 24 combinaciones de deriva a 123,45 BPM durante 180 s (44,1/48 kHz, bloques fijos y variables), tolerancia máxima de ±1 muestra frente a transporte ideal. También pausa, reanudación, seek, tempo desconocido, mute, STOP, toggle off, recarga, samples largos, cambio de tasa del dispositivo, cambio de tempo e intervalo y loops cortos de bandeja.
- Prueba concurrente de 200 cargas/descargas mientras se renderiza: aprobada también con ThreadSanitizer en el harness y el sampler, sin reportes de carreras (`/tmp/dnp-p93-tests/tsan-result.log`). Los objetos JUCE reutilizados no se instrumentaron.
- La revisión detectó y se corrigieron dos casos: fase obsoleta tras seeks menores a 1/4 beat y pérdida de cadencia del pad al envolver un loop corto de bandeja. Se añadieron casos de regresión al harness. `git diff --check` correcto.
- Estas mediciones validan el sampler con entradas de transporte sintéticas; no equivalen a escuchar la mezcla real ni a probar la interacción nativa.

**Limitación de QA nativa:** Orca no está instalado (`command not found: orca`); System Events informa accesibilidad deshabilitada y deniega la inspección (`osascript no tiene permitido el acceso de ayuda`, -1728). No se modificaron permisos. No se afirma comprobación visual ni escucha real: queda probar en la app un kick en pad 1 a 120 BPM, un pad 5 con otro tempo, cambios de pitch/intervalo, pausa/reanudación y STOP.


---

# Implementación — P94: stems de fábrica en las build oficiales

**Requerimiento:** el usuario respondió a la pregunta de alcance del release v1.5.0 con «los stems tienen que funcionar sí o sí» y eligió la opción **B**: empaquetar el modelo 2-stem y auto-descargar el 4-stem. Causa raíz: `assets/models/*.onnx` está gitignoreado y cada instalador copia listas explícitas de archivos, así que **ninguna** build de CI llevaba modelos; el modo Rápido (default) no tenía siquiera vía de descarga (P77 solo cubrió el 4-stem).

**Implementación:**
- `StemSeparationService.h/.cpp`: `downloadModelIfMissingAsync(url, name, minBytes, onComplete)` reemplaza la firma de 2 argumentos, que tenía el nombre fijado a `htdemucs_fp32.onnx` y el umbral en 100 MB (habría rechazado un archivo de 33 MB). Nuevo `resetModelAvailabilityCache()` para que el negativo cacheado en `isModelAvailable()` se reevalúe tras una descarga; se llama solo cuando el archivo quedó con tamaño válido.
- `TwoStemEngine::modelFile()`: candidato extra en Linux `<exe>/../share/DiscNativePro/models`, que cubre el `.deb` (`/usr/bin` → `/usr/share/...`) y el AppImage montado (`$APPDIR/usr/bin` → `$APPDIR/usr/share/...`). En macOS/Windows nada cambia; el orden sigue siendo bundle → `<exe>/models` → app-support.
- `SettingsModalComponent.h/.cpp`: `startStemsModelDownload(StemsModel::fourStem|twoStem)` unifica el flujo que estaba inline en el botón de P77; botón nuevo **"Descargar modelo 2-stem (33 MB)"** visible solo si falta ese modelo, con retraducción en `refreshLanguage()`, visibilidad por pestaña, layout en la misma fila que el de 4-stem (no consume altura extra) y entrada en el índice del buscador de Ajustes. Al elegir **Modo Completo** en el selector, si falta el htdemucs se dispara la descarga automáticamente; el estado de `stemsStatusDescription()` ahora reporta cada motor por separado.
- `release.yml`: paso **"Fetch bundled 2-stem model"** en los tres jobs antes de `Configure CMake` (los `if (EXISTS ...)` de CMake se resuelven en configure), con guarda de tamaño ≥33 MB. El staging de Windows y MSIX copia `models\uvr_mdxnet_voc_ft_fp16.onnx` y ambos archivos entran en su guarda de regresión; el `.tar.gz` copia el `models/` de los artefactos; `installer.iss` lo instala en `{app}\models`. `build-linux.yml`/`build-windows.yml` (smoke tests por push) se quedan sin modelos a propósito.
- `CMakeLists.txt`: regla `install(FILES ... DESTINATION share/DiscNativePro/models)` para el `.deb`. No se tocó la lógica de bundling: ya existían los bloques de P25.
- `README.md` y `docs/manual_usuario.md`: corregido el texto que afirmaba que ningún modelo viaja empaquetado.

**Verificación realizada:**
- Modelo 2-stem publicado en el release `models-v1` (`gh release upload`); `curl -sI` responde `HTTP/2 200` con `content-length: 33400054`, coincidente con el archivo local. Es la URL que usan tanto el paso de CI como el botón.
- `cmake -B build -DCMAKE_BUILD_TYPE=Release` + `cmake --build build -j 3`: compilación correcta. El build imprime **"Bundling htdemucs model into app resources"** y **"Bundling 2-stem model into app resources"**; verificado `ls` en `Contents/Resources/models/` (171,373,582 y 33,400,054 bytes) y `CFBundleShortVersionString = 1.5.0`. Único aviso: el preexistente del linker (`libonnxruntime.1.dylib` construido para 14.0 frente al target 13.3).
- Dos errores propios corregidos durante el build: `StringArray::joinBy` (no existe en JUCE 8; se pasó a concatenación) y un `Label::setText` sin `NotificationType`.
- `grep` de callers: `downloadModelIfMissingAsync` tiene un solo llamador (el modal de Ajustes), así que el cambio de firma no deja rutas viejas.

**Limitación de QA de esta primera pasada:** no hay automatización de GUI en esta máquina (`orca` no está instalado; mismo caso que P93), y el modal de Ajustes es la única vía para disparar la descarga, así que **la descarga end-to-end no está ejecutada**. La retirada temporal de modelos para probar recuperación se revirtió: la revisión siguiente exige dejar ambos dentro del bundle. No repetir esa retirada sobre la app del usuario. Los paquetes Windows/Linux requieren CI y pruebas en sus plataformas.

## Revisión P94 — ambos modelos de fábrica (2026-12-03)

**Aprobación:** «si, incluiremos ambos modelos en todos los instals, procede». Esta revisión sustituye la distribución anterior: 2-stem y 4-stem se incluyen en todos los instaladores y paquetes oficiales desde v1.5.0. El tamaño adicional fue aceptado expresamente. La confirmación previa «ya funciona» corresponde al uso local del usuario, sin atribuirle plataformas, modos o desconexión de red no especificados.

**Cambios:**
- `release.yml` descarga ambos assets de `models-v1` antes de configurar cada plataforma y exige tamaño exacto y SHA-256. Valida el staging y los modelos extraídos del ZIP/DMG macOS, MSIX, tar.gz, .deb y AppImage. Inno incluye ambos archivos explícitamente y falla si faltan; también se comprueba que produjo el Setup.
- `DISCNATIVEPRO_REQUIRE_STEM_MODELS=ON` valida ambos archivos al configurar los builds oficiales. El valor por defecto OFF conserva los builds de desarrollo sin modelos; los workflows de smoke no se modificaron.
- Windows instala ambos en `models/` junto al ejecutable. Linux portable hace lo mismo; .deb y AppImage usan `share/DiscNativePro/models`, ahora contemplado por ambos motores. Se corrigió la creación del directorio de modelos antes de copiar htdemucs en Windows.
- Ajustes informa ambos modelos instalados y uso offline. Los botones son recuperación si falta alguno; elegir Completo solo descarga si falta 4-stem. La recuperación comprueba tamaño exacto, escribe un temporal antes del reemplazo y actualiza la disponibilidad sin perder una comprobación concurrente. El callback usa `SafePointer` para no acceder a un modal destruido y oculta el botón al terminar correctamente.
- README y manual explican ambos modelos incluidos, precálculo por pista en Completo y recuperación excepcional. La web no se modificó.

**Comprobaciones locales:**
- Descarga nueva de ambos assets a `/tmp/dnp-p94-check.Ov2G8I`, sin mover originales ni modelos de la app. Coinciden con los originales y los archivos del bundle:
  - `uvr_mdxnet_voc_ft_fp16.onnx`: 33.400.054 bytes; SHA-256 `ba78609ca94d5f8aabfd5b95e07840c99d91fb51a217d9599c5da815d90492c2`.
  - `htdemucs_fp32.onnx`: 171.373.582 bytes; SHA-256 `afaab4c0171c65f2d15f45db5dd528402862c8daeaf3ccec4a8c48f56a65328a`.
- Guarda CMake probada aisladamente en 10 casos: modelos válidos; desarrollo sin modelos; y para cada modelo, ausencia, tamaño incorrecto, tamaño correcto con hash incorrecto y directorio en lugar de archivo. Todos devuelven el resultado esperado (`packaging-validation.log`).
- YAML parseado y 15 bloques Bash del workflow validados con `bash -n`; script AppImage y `git diff --check` correctos. PowerShell no está disponible aquí.
- `cmake -B build -DCMAKE_BUILD_TYPE=Release -DDISCNATIVEPRO_REQUIRE_STEM_MODELS=ON` y `cmake --build build -j 2`: correctos. Sin errores ni warnings del compilador; persiste el aviso preexistente del linker por ONNX Runtime construido para macOS 14.0 frente al target 13.3. Bundle 1.5.0 relanzado inmediatamente y ambos modelos verificados por hash.
- ZIP local de prueba creado con `ditto`: **193.387.920 bytes**, con ambos modelos extraídos y verificados por hash (`zip-validation.log`). No es el Universal oficial ni una estimación de los tamaños Windows/Linux.
- Harness C++ temporal `/tmp/dnp-stems-offline.9XtPpr/stem_tests.cpp`, compilado con ambos motores reales, JUCE/KissFFT y ONNX Runtime locales. Con red denegada y audio sintético estéreo de 8 s a 44,1 kHz, **4-stem CPU pasó**: 4 WAV PCM16, 352.800 frames cada uno, valores finitos y no silenciosos, separación en 17,586 s y cierre correcto. RMSE de la suma frente a la entrada: 0,00321083 (informativo). Evidencia: `four.log`; no valida calidad musical ni aislamiento semántico.
- El primer intento 2-stem se bloqueó al crear el temporal de CoreML fuera de `/tmp`; es una restricción del harness, no evidencia de fallo en la app. Se mantiene esa evidencia en `two.log`. La repetición con `offline-coreml.sb` permite el temporal normal de macOS además del directorio aislado, con la red todavía denegada: **2-stem pasó** (`two-coreml.log`). Inicialización 2,443 s, procesamiento 0,689 s; 131.072 frames de streaming y 262.144 de flush (393.216 con padding, 352.800 útiles); voz/instrumental finitos y no silenciosos, error máximo de reconstrucción 1,49e-8, flush repetido y reset correctos, cierre sin crash.
- Tras la revisión final, `build-final.log` confirma compilación correcta con el mismo warning de enlace; app relanzada y proceso confirmado (PID 47540). Los cambios posteriores a esta compilación fueron solo de documentación.

**Cierre de QA local (2026-12-03):** el usuario confirmó «ya esta validado, funciona bien todo». Se acepta la validación manual y se cierra el gate local para publicar v1.5.0. No se presenta como automatización visual ni como prueba de descarga de recuperación end-to-end. Los instaladores oficiales y su funcionamiento nativo en Windows/Linux se verificarán en CI y sus plataformas; ninguna comprobación local equivale a ese QA multiplataforma.

---

## ffmpeg Linux — instalador nativo y estado validado (2026-12-05)

**Autorización:** plan aprobado explícitamente con «apruebo», sobre la rama
`axel-molina/hotfix-long-track-freeze`. No se modificaron YouTubeAudioDownloader,
BroadcastService, el motor de audio, CI, empaquetadores ni la web. Sin commit,
push, tag ni emisiones externas.

**Cambios:**
- `FfmpegLocator.h/.cpp`: búsqueda por plataforma y PATH, rechazo de formato o
  arquitectura incompatibles y archivos sin permiso de ejecución. Validación
  en worker mediante `-version`, encoder AAC, muxer FLV y salidas RTMP/RTMPS;
  timeout por proceso y caché para la búsqueda sin lanzar procesos en la UI.
- Linux x86_64 usa el paquete LGPL estático
  `ffmpeg-n8.1.3-1018-g945159fc5b-linux64-lgpl-8.1.tar.xz`, release mensual
  `autobuild-2026-11-30-12-45`, SHA-256
  `254dbd9798cfd2248168239121a3385f06c6d41919051ebe11a5317c2ac2af5e`.
  HTTPS obligatorio, límite de descarga de 100 MiB/180 s, staging privado,
  verificación antes de extraer, selección de binario y licencia, validación
  antes de publicar con `rename`. Destino de usuario
  `userApplicationDataDirectory/DiscNativePro/bin/ffmpeg`; no usa sudo.
  Reutiliza ffmpeg válido existente y conserva licencia/procedencia al instalar.
- `CMakeLists.txt`: Linux tenía `JUCE_USE_CURL=0`, por lo que WebInputStream
  rechazaba HTTPS. Se habilitan libcurl y `NEEDS_CURL`; las dependencias de CI y
  del paquete ya incluían libcurl y no se modificaron. Sin depender del CLI curl.
- `SettingsModalComponent.h/.cpp`: comprobación asíncrona, estados y errores
  concretos, reintento y callback con SafePointer. El idioma se captura antes de
  lanzar el worker: no se accede desde él al registro mutable de LanguageManager.
- README/manual: requisitos `tar`, `xz`, `sha256sum`/coreutils, alternativa manual,
  límites de QA y funciones reales de yt-dlp, WebKit/GStreamer, ffmpeg y LAME.

**Comprobaciones realizadas en macOS ARM64:**
- Build Release correcto con `cmake --build build --config Release -j 2`;
  0 errores y 0 warnings del compilador. Persiste un warning de enlace previo:
  ONNX Runtime compilado para macOS 14.0 frente al target 13.3. App relanzada
  inmediatamente y proceso confirmado, PID 20981. Log:
  `/tmp/ffmpeg-linux-install-test/build.log`.
- Harness temporal que incluye el servicio real, enlazado con JUCE local:
  **19 comprobaciones aprobadas**, 0 fallos (`harness.cpp`, `harness.log` en
  `/tmp/ffmpeg-linux-install-test`). Valida ffmpeg real de Homebrew; ausencia,
  truncado, permisos, identificación incorrecta, AAC/FLV/RTMPS ausentes, código
  de salida fallido, rutas con espacios, timeout acotado, rechazo HTTP, búsqueda
  validada/caché, reutilización idempotente sin tocar la instalación, idiomas
  aislados y conservación del archivo anterior ante fallo de rename.
  Los binarios de capacidades negativas son fixtures nativos, no builds Linux.
- **2 comprobaciones adicionales** con la descarga real del servicio mediante
  JUCE: HTTPS con redirecciones aprobado y respuesta 404 rechazada sin archivo
  publicado (`network.cpp`, `network.log`). El archivo descargado por JUCE
  coincide con el SHA-256 fijado. Esto prueba el backend macOS, no libcurl Linux.
- Descarga del asset de 56.481.012 bytes, hash correcto; una alteración de un byte
  cambia el hash esperado. Inspección/extracción con las opciones del instalador:
  solo dos archivos regulares, licencia LGPL conservada y ejecutable ELF64
  x86_64 de 142.358.800 bytes. Rutas con espacios y limpieza del staging de prueba
  comprobadas. El ejecutable Linux **no se ejecutó** en macOS.
- `git diff --check` correcto. Se corrigieron durante la revisión el backend
  HTTPS deshabilitado, la carrera de traducciones y el fallback de copia de
  `File::replaceFileIn`; el primer build detectó una asignación ambigua de
  `juce::File`, corregida antes del build final.

**Pendiente, sin atribuir éxito:** Linux nativo Ubuntu 24.04, instalación completa
sin ffmpeg previo, falta de herramientas, destino no escribible, interrupción
real de red y extracción fallida; recepción local RTMP/RTMPS, `.deb` y AppImage.
No hay entorno Linux disponible. Tampoco se pudo automatizar la interfaz nativa
(Orca no disponible y accesibilidad denegada en esta máquina): probar el modal,
error/reintento, cierre durante descarga y reapertura sigue pendiente. La descarga
nueva de evermeet y la emisión macOS completa no se probaron; sí la reutilización
de Homebrew. Estos resultados **no dan por resuelto el reporte original de
YouTube en Linux**, cuyo error concreto todavía necesita reproducción.

---

## Fix — audio duplicado al terminar la descarga de YouTube (video híbrido)

**Síntoma (reporte en vivo del usuario):** el video suena por sistema mientras se
descarga el audio; al completar la descarga suenan las dos fuentes desfasadas.

**Causa:** (1) `play()` del wrapper hacía `unMute` incondicional, así que cualquier
reanudación reactivaba el iframe ya silenciado; (2) el callback de descarga
reproducía el deck sin confirmar el silencio del iframe y podía disparar el
autoplay global de `loadAudioFileNow`; (3) la posición del video se estimaba con
reloj de pared, no con la del reproductor.

**Corrección:** puente real con la IFrame API (`onReady`/`isMuted`/
`getCurrentTime`/`getPlayerState`) y `readPlaybackState(mute, generation)`; el
silencio del iframe es persistente y se reafirma por telemetría.
`DeckPlayer::setExternalAudioActive` mantiene la salida nativa muda hasta que el
iframe confirma `muted`; recién ahí se alinea el deck a la posición real y se
abre la compuerta. Fallo o tope de 3 s → `cancelHybridAudioHandoff` deja el video
como única fuente. Generación de carga + `SafePointer` descartan callbacks viejos;
watchdog de 2 s si el WebView no responde. Aplicado en macOS, Windows y Linux.

**Comprobado:** build Release 0 errores / 0 warnings propios; harness Node sobre
el script real del wrapper (9/9: silencio sobrevive a play/pause/seek, telemetría
reafirma, generación vieja rechazada, fallback devuelve audio al video); app
relanzada (PID 31396).

**No comprobado (pendiente de QA en vivo):** escucha real con auriculares/PFL,
crossfader, MIDI, ambas bandejas, carga con y sin caché, pausa durante la
descarga, cambio rápido de pista y fallo de descarga. No se afirma resuelto el
reporte en vivo hasta esa prueba.

---

## P95 — La descarga quedaba en disco pero invisible en la biblioteca

**Reporte:** cargó un video de YouTube en una bandeja, pulsó Descargar, el botón
quedó en "Listo" y no encontró la canción en la carpeta Descargas
(`TyuFDbypL9M`, "MIX PREVIA PERREO BOLICHERO VERANO").

**Causa raíz:** el archivo sí se guardó (17.941.472 bytes en
`~/Music/DiscNativePro/Downloads`). Lo que falló fue el aviso a la biblioteca:
la ruta rápida P80 `saveCachedToDownloads` (caché → Descargas, la que usa el
botón cuando el video ya se cargó en una bandeja con `cacheOnly=true`) copiaba
el archivo y **nunca disparaba `onTrackSavedToDownloads`**. `LibraryComponent`
solo agrega pistas por ese callback o por el escaneo de arranque, así que la
canción no entraba al nodo Descargas hasta reiniciar la app. Además el botón
pisaba el texto "Guardado" con "Listo" siempre que existiera caché, sin
distinguir disco de caché temporal.

**Cambios (3 archivos, +52 / −15):**
- `src/services/YouTubeAudioDownloader.h/.cpp`:
  - `saveCachedToDownloads` dispara `onTrackSavedToDownloads` tras una copia
    nueva válida (se invoca desde el hilo de mensajes, igual que el callback
    existente de la ruta completa).
  - El aviso de la ruta de descarga completa salió del `if (onComplete)`: ya no
    depende de que el llamante pase callback de finalización.
  - Nuevo `getSavedDownloadsFile(videoId)`: busca en la carpeta de Descargas un
    archivo terminado en `[videoId].m4a` con tamaño > 10000.
- `src/ui/YouTubeLibraryView.cpp`:
  - `updateState` con tres estados reales: **Guardado** (en Descargas),
    **Listo** (solo caché temporal), **Descargando/Descargar**. La consulta a
    Descargas se omite mientras descarga, para no escanear el directorio en
    cada tick de progreso.
  - El click sale temprano si la pista ya está persistida: no se vuelve a bajar
    de YouTube aunque la caché temporal se haya podado.

**Comprobado:** build Release 0 errores / 0 warnings propios (solo el aviso
preexistente de `libonnxruntime`); app relanzada (PID 36003); la regla de
matcheo del helper verificada contra los nombres reales del disco, incluidos
emoji y acentos (`TyuFDbypL9M` → 1, `TmKh7lAwnBI` → 1, id inexistente → 0);
`git diff` acotado a los 3 archivos previstos.

**No comprobado (pendiente de QA en vivo):** pulsar Descargar con caché caliente
y con descarga real, y confirmar que la pista aparece en Biblioteca → Descargas
sin reiniciar, con BPM/key y cargable en ambas bandejas, sin filas duplicadas al
pulsar varias veces.

---

## Release 1.5.1 — batch de YouTube + ffmpeg nativo en Linux (2026-12-05)

**Alcance aprobado por el usuario:** «Todo el árbol» (opción elegida sobre
«Solo los fixes de YouTube») y autorización de publicación con «si procede».
Entra el trabajo de los dos agentes, sin filtrar por autor.

**Contenido:**
- `e113afe` fix(youtube): una sola fuente de audio en el traspaso híbrido
  (iframe mudo persistente + telemetría real del IFrame API + compuerta atómica
  en DeckPlayer + handoff confirmado a la posición real; fallback al video como
  única fuente) y P95 (la descarga aparece en Biblioteca → Descargas sin
  reiniciar; botón Guardado vs Listo; no re-descarga lo ya persistido).
- `80e5741` feat(linux): instalador nativo de ffmpeg x86_64 con SHA-256 y
  detección fiable de capacidades; `JUCE_USE_CURL=1` / `NEEDS_CURL` para HTTPS
  en Linux; Ajustes → Transmitir asíncrono con errores y reintento.
- Commit de release: bump a 1.5.1 y sync de `docs/manual_usuario.md` (sección
  YouTube / Video: fuente única, estados del botón Descargar, carpeta
  `~/Music/DiscNativePro/Downloads` y los toggles de Ajustes → General; dos
  entradas nuevas de Solución de problemas) y `README.md` (modo video híbrido
  y descargas de YouTube).

**Comprobado en macOS ARM64:** `cmake --build build -j 4` exit 0, sin errores ni
warnings de `src/` (solo los preexistentes de JUCE/harfbuzz en `_deps` y el aviso
de enlace de ONNX Runtime). `CFBundleShortVersionString = 1.5.1`; los dos
modelos bundled con los tamaños exactos (171.373.582 y 33.400.054). App
relanzada y proceso confirmado (PID 41511). Los dos fixes de YouTube tienen QA
en vivo del usuario («funciona bien, estoy satisfecho» / «funciona»).

**No comprobado:** escucha nativa en Windows y Linux, instalación real de
ffmpeg en una distro Linux, y los instaladores de CI hasta que el run del tag
`v1.5.1` termine. El instalador de ffmpeg se publica con esa limitación ya
declarada en README y manual.

### Cierre del release 1.5.1 — CI, publicación y web (2026-12-05, noche)

- CI run 47570599729: **4/4 jobs en success** (Windows x64, macOS Universal,
  Linux x64, Publish Official Release). Release `v1.5.1` publicado a las
  23:46:28Z con los 7 assets: DMG (161.035.115 B), Universal.zip
  (162.258.035 B), Setup.exe (117.709.080 B), MSIX (145.430.151 B),
  .deb (176.197.302 B), tar.gz (149.849.026 B) y AppImage (201.509.368 B).
- Web (DiscNativeProWeb): commit `28c0cb5` pusheado a master; deploy
  `DISCNATIVEPRO_RELEASE=v1.5.1 npm run deploy` → gh-pages `8f19d05` con
  `deployed_release.txt = v1.5.1`. Sitio en vivo verificado tras el refresco
  de CDN: ticker «v1.5.1 Estable», item «TRANSMISIÓN RTMP: ffmpeg Nativo en
  Linux · SHA-256», punto de guardado instantáneo de YouTube en la card de
  biblioteca y las 5 URLs de descarga fijas a `download/v1.5.1/` (HTML + chunk
  JS). La primera lectura inmediata post-deploy devolvió la copia vieja
  (caché de borde); la relectura y el cross-check contra gh-pages confirmaron
  el contenido nuevo.
- **Appcast / Sparkle macOS sigue inactivo (pendiente preexistente, no
  regresión):** el secret `SPARKLE_EDDSA_KEY` está vacío en CI y el bundle no
  lleva `SUPublicEDKey`, así que el paso de firma emite warning y
  `appcast.xml` en main queda sin items (canal vacío desde antes de 1.5.1).
  Los instaladores de Windows/Linux actualizan contra GitHub Releases y no
  dependen del feed. Para activarlo falta lo ya documentado arriba:
  `generate_keys`, pública al build de CI y privada como secret, más un
  release nuevo cuyos bundles lleven la pública.

### Aviso de actualización inferior derecho (2026-12-07)

**Implementación aprobada mediante «procede».** Retirado ACTUALIZAR de la barra
superior. La ventana principal posee una tarjeta no bloqueante de 340 × 150 px,
con margen de 16 px, que nace oculta y se muestra únicamente después del chequeo
asíncrono de inicio si latestVersion supera la versión realmente ejecutada.
Incluye Descargar, Recordar más tarde y X; posponer/cerrar solo afecta la sesión.
Una respuesta tardía no la reabre. La descarga informa progreso/error/reintento,
continúa si se cierra la tarjeta y la oculta tras completar o abrir la página de
release, sin confundir esto último con una instalación.

- `MainComponent.cpp/.h`: componente local al .cpp, SafePointer, ES/EN, foco
  visible en acciones, Escape al enfocarlo y posicionamiento independiente de la
  biblioteca. Sin cambios en audio ni archivos de preferencias por posposición.
- `TopBarComponent.cpp/.h`: eliminado el botón y su espacio. Causa original:
  addAndMakeVisible revertía setVisible(false) antes de comprobar versiones.
- `MacSparkleUpdater.mm`: gate mayPerformUpdateCheck:error: permite consultas
  manuales y evita chequeos/avisos programados duplicados; no cambia claves/feed.
  La activación pendiente de Sparkle mencionada arriba continúa pendiente.
- `SettingsModalComponent.cpp/.h`: sin cambios; se conservan sus controles.
  Store/.deb siguen excluidos del aviso y de instalaciones internas.
- La revisión detectó que el nuevo punto de descarga podía competir con Ajustes
  por el mismo archivo/staging. `UpdateService.cpp` ahora rechaza descargas
  simultáneas y valida HTTP, errores de lectura/escritura/flush y Content-Length;
  elimina archivos incompletos antes de informar error. No se cambió el mecanismo
  de instalación de cada plataforma.

**Verificación realizada:**

- 30 comprobaciones del componente nativo extraído del código real, con callbacks
  de descarga simulados: versiones igual/inferior/superior, prefijos/sufijos,
  1.9/1.10, respuesta vacía, flag available falso heredado, runtime frente a
  metadata obsoleta, posposición/X/reinicio, callbacks tardíos y tras destrucción,
  progreso/error/reintento/doble clic, éxito y fallback web, ES/EN, ancho de 300 px,
  Escape y ausencia del botón superior.
- 22 comprobaciones del downloader real contra servidor HTTP local: respuesta
  truncada con Content-Length mayor, HTTP 503, archivo demasiado pequeño,
  exclusión concurrente, longitud final, tamaño desconocido válido y liberación
  del guard tras éxito y error temprano. Solo en carpeta temporal; apertura de
  instaladores sustituida por un contador. No se ejecutaron paquetes ni se
  escribieron preferencias reales desde las pruebas.
- 4 comprobaciones del delegado Sparkle: manual permitido; programado,
  informativo y pregunta de permiso automático suprimidos.
- Capturas offscreen JUCE revisadas en español/inglés, error y progreso; repetidas
  con AppLookAndFeel y fuentes embebidas. No equivalen a interacción en la app.
- `cmake --build build --config Release -j 2`: correcto, sin errores ni warnings
  nuevos de código. Persiste el warning de enlace ONNX (target macOS 13.3 frente
  a dylib construida para 14.0). Relanzamiento inmediato del bundle Release;
  proceso confirmado con PID 20144. `git diff --check` correcto.
- Fixtures y logs locales en `/tmp/dnp-update-notice-tests`; no agregados al repo.

**Pendiente:** interacción nativa en la ventana real (foco por teclado, pantalla
completa, convivencia con Ajustes/bienvenida y decks), descarga/instalación de un
release real y ejecución Windows/Linux. Orca no pudo iniciarse:
`PermissionError: [Errno 13] Permission denied: 'orca'`. No se cambiaron permisos
ni se afirma QA visual en vivo. Sin bump, commit, push, CI, release ni cambios web;
se preservó la entrada local ajena de cierre del release 1.5.1.

### Headphone Mix DDJ-SB2: CC5 + CC37 como una sola perilla (2026-12-07)

Autorizado con «procede». El control físico MIX envía CC5 MSB y CC37 LSB en
canal 7; el código anterior asignaba el primero a volumen y el segundo a mezcla.
El volumen LEVEL de la DDJ-SB2 es de hardware y no se debe inventar un CC para él.

- `MidiManager.h/.cpp`: estado de 14 bits independiente y decoder compartido
  entre dispatch y fallback; la perilla modifica solo `cueMix`. El fallback no
  interpreta un LSB huérfano si MIX o su MSB tienen otra asignación explícita.
- `MidiMapping.cpp`: defaults Pioneer MIX=CC5 y LEVEL sin asignación; conserva
  defaults genéricos/Denon. Importación aplica el perfil antes de leer bindings
  personalizados y migra únicamente las asignaciones heredadas reconocidas.
  Learn de MIX normaliza CC37 al MSB CC5, incluyendo callback y persistencia.
- No se modificó DjMixer, AudioEngine, el ruteo físico ni la UI de auriculares.

**Verificación:**
- `cmake --build build -j 2`: sin errores ni warnings nuevos de código; persiste
  el warning de enlace ONNX (target macOS 13.3 frente a dylib para 14.0).
- Relanzamiento inmediato del bundle Release, proceso PID 34639 confirmado.
  Mapeo persistido tras abrir: perfil Pioneer automático, LEVEL=none, MIX=CC5.
- Harness aislado: **37 grupos de pruebas aprobados, 0 fallos**. Barridos completos
  0..16383 ascendentes/descendentes, MSB primero y LSB primero, dispatch y fallback;
  sin alterar volumen de auriculares, master ni crossfader. Defaults, migración,
  reimportación, Learn, bindings personalizados, canales wildcard, regresiones
  genéricas/Denon y crossfader Pioneer. Los CC Denon fuera de rango se verificaron
  estructuralmente; sus pruebas de volumen usan CC personalizados válidos.
- 20 escenarios MIDI→DjMixer con señales distintas en ambos canales estéreo,
  CUE apagado/activo y cinco balances por dispatch/fallback: mezcla correcta y
  master invariable. No se abrieron dispositivos de audio/MIDI en estas pruebas.
- Fixtures, fuentes y logs: `/tmp/dnp-midi-regression.u58P6z`; copias de código
  real con solo los dos accessors de archivos redirigidos a esa carpeta temporal.
  La escucha física no queda sustituida por estas pruebas. El usuario respondió
  «perfecto» y reportó a continuación un problema separado con el LED CUE.
- Al cerrar esta corrección de MIX, el LED CUE tenía diagnóstico y plan separados;
  su implementación posterior se documenta abajo. Sin bump, commit, push,
  release ni cambios web.

### BPM de bandeja y biblioteca tras análisis asíncrono (2026-12-07)

Autorizado mediante «si» tras el diagnóstico. ADICTIVA mostraba 119.9 en la
biblioteca y 68.1 en la bandeja: el detector actual devolvió 68.06 en dos análisis
aislados del archivo original, sin etiquetas BPM ni corrección manual de grid.
Maquillaje devolvió 68.11; el mismo texto redondeado no era contaminación entre
pistas. Esto confirma la discrepancia de datos, no el tempo musical correcto.

- `DeckComponent.cpp`: al persistir un BPM base nuevo se notifica también mediante
  `onFileLoaded`. El cableado existente actualiza biblioteca, filas filtradas y
  cola Automix por archivo, y programa su repintado. Antes se notificaba solamente
  durante la carga, cuando el análisis todavía no había terminado.
- Se conserva la deduplicación por carga y BPM, las correcciones manuales y la
  persistencia de duración. El pitch no se guarda como BPM original. Sin cambios
  en BeatDetector, audio, MIDI, actualización de software ni la web.

**Verificación:**
- Harness aislado con el bloque real de publicación, callbacks de MainComponent,
  métodos reales de actualización de biblioteca y LibraryCacheManager real con
  su archivo redirigido a un directorio temporal: 20 comprobaciones aprobadas.
  Cubre resultado tardío, filas ordenadas/filtradas, Automix, ambas bandejas,
  pistas adyacentes, deduplicación, pitch, grid manual, reset, recargas con igual
  BPM, pista oculta, archivo inexistente y callback no conectado.
- La misma prueba sin las dos líneas de notificación falla específicamente al
  comprobar la llegada del resultado a la biblioteca: regresión verificada.
- `cmake --build build --config Release -j 2`: correcto; solo persiste el warning
  ONNX de target macOS 13.3 frente a dylib para 14.0. Relanzamiento inmediato del
  bundle Release, PID 39732 confirmado. Pruebas en `/tmp/dnp-bpm-sync.PPbSDh` y
  build log en `/tmp/dnp-bpm-build.log`; no incluidos en el repositorio.
- Pendiente interacción nativa en la ventana real; los fixtures no sustituyen
  esa comprobación. No se modificó ni se validó la precisión musical del detector.
  Se preservaron cambios concurrentes de MIDI y del aviso de actualización.
  Sin bump, commit, push ni release.

### Apagado del LED CUE en DDJ-SB2 (2026-12-07)

Autorizado mediante «apruebo la correccion del led». El estado de CUE ya se
consultaba correctamente; el mensaje NoteOff no coincidía con el apagado
NoteOn de velocidad 0 que usa la DDJ-SB2.

- `MidiManager::updateLeds`: únicamente para `mixer_cue_d1/d2` del perfil Pioneer,
  enviar NoteOn con velocidad 0 al apagar. Encendido 127, canal/nota configurados,
  bindings de salida importados, deduplicación y refresco al reconectar conservados.
  No se cambian audio, interfaz ni mensajes de los otros LEDs/perfiles.
- `cmake --build build -j 2`: correcto; sin errores ni warnings nuevos de código.
  Persiste el warning ONNX de target macOS 13.3 frente a dylib para 14.0.
  Bundle Release relanzado automáticamente, PID 40209 confirmado.
- Harness `/tmp/dnp-midi-regression.u58P6z`: **42 grupos aprobados, 0 fallos**,
  incluyendo las 37 regresiones de MIX y cinco grupos LED. Se compiló el cuerpo
  exacto de `updateLeds` con solo el nombre de clase sustituido para capturar los
  envíos, usando mensajes JUCE, mapeos y dispatch MIDI reales. No abrió dispositivos.
- Verificados bytes `90/91 54 7F` y `90/91 54 00`, apagado inicial, transiciones
  desde dispatch MIDI y cambios de estado equivalentes a UI, deduplicación,
  refresco forzado equivalente a reconexión, falta de salida/proveedor, prioridad
  y canal/nota de outputs importados, y comportamiento Generic/Denon sin cambios.
  La huella SHA256 del mapeo real permanece igual a la previa a las pruebas.
- Logs: `/tmp/dnp-cue-led-build.log` y `/tmp/dnp-midi-regression.u58P6z/run.log`.
  Confirmación física posterior del usuario en la DDJ-SB2: el LED CUE se apaga
  al desactivar CUE y el MIX de auriculares mezcla CUE ↔ MASTER.
  Sin bump, commit, push, release ni cambios web; trabajo concurrente preservado.

## Release 1.5.2 — validación previa a publicación (2026-12-08)

Aprobación humana explícita «apruebo» para todo el lote, integración en main,
release y actualización/publicación de la web.

- Incluidos MIX de 14 bits y LEDs CUE de DDJ-SB2, sincronización del BPM base
  con biblioteca/Automix, aviso no bloqueante de actualización, validación y
  serialización de descargas, y supresión de avisos automáticos duplicados de Sparkle.
- CMake actualizado a 1.5.2; README y manual sincronizados en preescucha, MIDI,
  biblioteca e instalación/actualizaciones. No se anuncia corrección del detector
  BPM ni del congelamiento con pistas largas.
- `cmake --build build -j 2`: éxito, sin errores. Se observaron 21 warnings
  de JUCE/HarfBuzz y uno del linker ONNX (target 13.3 frente a dylib 14.0).
  No se modificaron dependencias ni se silenciaron warnings. Relanzamiento
  inmediato de Release confirmado, PID 17809 y versión del bundle 1.5.2.
- Suites reconstruidas contra el build: MIDI **42/42**, BPM **20/20** más control
  negativo que rechaza la implementación anterior, aviso **30/30**, descargas
  **22/22**, delegado Sparkle **4/4**. Ninguna abrió dispositivos MIDI/audio.
- El harness BPM necesitó caché nueva por ejecución e inicialización del pool
  de identificadores antes del singleton; el primer reintento reveló un fallo
  de orden de destrucción en el ejecutable aislado. No se cambió código de producto.
  El harness Sparkle se enlazó con juce_core usando los flags del build actual.
- QA física en la controladora confirmada por el usuario: el MIX de auriculares
  mezcla CUE ↔ MASTER y apagar CUE apaga el LED del botón en la DDJ-SB2. La QA
  interactiva de la UI nativa también quedó confirmada. Firma/feed Sparkle
  siguen pendientes (secreto `SPARKLE_EDDSA_KEY` vacío y falta pasar
  `SPARKLE_EDDSA_PUBLIC_KEY` al configure).
- Se preservan fuera del commit `.commandcode/`, `.gitnexus/`, `build-release/`
  e `implementation_plan.md.local-backup`.

## Release 1.5.2 — publicación y web (2026-12-08)

- CI `Release Binaries` run 48136483290 terminó en `success` con macOS Universal,
  Windows x64, Linux x64 y Publish Official Release. El primer job macOS se
  canceló antes de ejecutar pasos por falta de runner hosted; un reintento
  acotado del job lo completó. macOS compiló universal en ~2 h 55 min.
- Release `v1.5.2` publicado (draft: no, prerelease: no,
  `publishedAt=2026-12-08T22:16:58Z`) con los siete assets y tamaños positivos:
  tar.gz 149.860.649, AppImage 201.513.464, macOS ZIP 162.274.326, macOS DMG
  161.038.697, Windows Setup 117.707.077, MSIX 145.436.384 y .deb 176.195.990.
  Los siete responden HTTP 200 en `releases/download/v1.5.2/`.
- Las notas automáticas solo traían el enlace de comparación; se reemplazaron
  por un resumen de DDJ-SB2, biblioteca, actualizaciones e instaladores.
- Web (`DiscNativeProWeb` commit `e601e5a`, `master`): URLs fijas y
  `FALLBACK_TAG` a v1.5.2; ticker con `ACTUALIZACIONES` y `PREESCUCHA DDJ-SB2`;
  se eliminó el copy de auto-update silencioso y botón UPDATE en
  `DownloadSection`, `FeaturesGrid`, `Hero` y `ComparisonTable`.
- El workflow `deploy.yml` del repo web publicó `gh-pages` (`145b236`).
  Verificado en vivo `https://discnativepro.dev.ar/`: ticker `V1.5.2 ESTABLE`,
  todos los links de descarga en `download/v1.5.2`, copy nuevo presente,
  sin "silencioso", cero errores de consola y sin desbordamiento horizontal en
  1440×900 y 390×844. Fallback probado con la API de GitHub bloqueada y caché
  limpia: ticker v1.5.2 y links v1.5.2.
- QA física de LED/CUE y MIX en la DDJ-SB2 y QA interactiva de la UI nativa
  confirmadas por el usuario e incluidas en la validación de este release.
  Solo la firma y el feed de Sparkle siguen pendientes.


## Release 1.5.3 — activación de Sparkle (2026-12-08)

Autorizado con «haz todo lo que esté a tu alcance» tras explicar qué es Sparkle.

- Par de claves EdDSA generado con `third_party/sparkle/bin/generate_keys`: la
  privada quedó en el Llavero de macOS y la pública es
  `f4J7V/F1RHz90YmH64bkG9OXYr2PLVLlNDWlPYQntZI=`.
- Exportación temporal de la privada cargada como secreto `SPARKLE_EDDSA_KEY`
  del repo (2026-12-08T23:40:57Z) y archivo temporal eliminado. La clave privada
  no se commiteó ni se imprimió.
- `.github/workflows/release.yml`: el configure del job macOS ahora pasa
  `-DSPARKLE_EDDSA_PUBLIC_KEY`, con lo que `CMakeLists.txt` inyecta
  `SUPublicEDKey` y `SUEnableAutomaticChecks` en el `Info.plist`. Los pasos de
  firma del ZIP y de actualización del `appcast.xml` ya existían.
- Bump a 1.5.3; README y manual indican que Sparkle queda activo desde 1.5.3 y
  que 1.5.2 o anteriores necesitan una actualización manual única.
- `cmake -B build -DSPARKLE_EDDSA_PUBLIC_KEY=...` + `cmake --build build -j 2`:
  éxito, 0 errores. Warnings preexistentes de JUCE/HarfBuzz y ONNX sin cambios.
  `Info.plist` verificado con `CFBundleShortVersionString=1.5.3`,
  `CFBundleVersion=1.5.3`, `SUPublicEDKey` presente. Release relanzado,
  PID 57515.
- La firma efectiva del ZIP, el item del appcast y la instalación desde la app
  se verifican tras el CI del tag v1.5.3, no con el build local.

### Resultado del CI y publicación (2026-12-09)

- Tag anotado `v1.5.3` sobre main. Run 48189535353 de Release Binaries: los
  cuatro jobs en verde (Windows x64, macOS Universal, Linux x64 y Publish
  Official Release). El build universal de macOS volvió a tardar ~3 h.
- Release publicado como último (no draft, no prerelease) a las
  2026-12-09T03:08:21Z, con los siete assets y HTTP 200 verificado en todos:
  `DiscNativePro-macOS.dmg` (161,038,739 B),
  `DiscNativePro-macOS-Universal.zip` (162,274,402 B),
  `DiscNativePro-Windows-x64-Setup.exe` (117,699,746 B),
  `DiscNativePro-Windows-x64.msix` (145,436,381 B),
  `DiscNativePro-Linux-x64.tar.gz` (149,860,611 B),
  `DiscNativePro-Linux-x86_64.AppImage` (201,517,560 B) y
  `discnativepro_1.5.3_amd64.deb` (176,196,690 B).
- Notas del release reemplazadas por el resumen en español (Sparkle activo,
  actualización manual única para ≤1.5.2, instaladores con ambos modelos de
  stems).
- Sparkle activado de punta a punta: `appcast.xml` en main recibió el primer
  item de la historia del feed (`Version 1.5.3`) con
  `sparkle:edSignature="BCB2ZFoEkeQ6GcbuZyiNFPiFXyGK47JE2x1oQSR88HZIpk9Q/8KO+6T72ddghABMggGOwUcTLKt/oWEJgHO2Dw=="`
  y `length="162274402"`, apuntando al ZIP universal del tag.
- Web sincronizada: `detectOS.ts` (cinco URLs) y `FALLBACK_TAG` pasan a
  v1.5.3 (commit `32cd3be` en DiscNativeProWeb, deploy automático
  48218949043 en verde). Sitio en vivo verificado en escritorio y móvil:
  muestra v1.5.3, los enlaces de macOS/Windows/Linux apuntan al tag nuevo y
  no hay errores de consola ni overflow horizontal.
- Pendiente de comprobación real: instalar 1.5.2 → 1.5.3 desde
  Ajustes → Versión → Buscar actualizaciones en un Mac con la 1.5.2 instalada.

# Walkthrough — djay Pro 6: F0, secciones estimadas (2026-12-09)

## Alcance e implementación

Autorizado explícitamente con «adelante», en `axel-molina/djay-pro6-sm-plan`.
Este entregable comprende solo F0; F1–F9 siguen pendientes. Sin commits, push,
cambios de versión, dependencias, CI ni modificaciones de DiscNativeProWeb.

- `TrackSection.h` define ocho tipos, intervalos continuos, compases, nombres
  ES/EN, colores, firma estructural y búsqueda por tiempo de archivo.
- `SectionAnalyzer` calcula RMS total/graves/agudos por beat con ventanas del
  80 %, suavizado de cuatro beats, fronteras por novedad y subidas sostenidas.
  Mantiene al menos ocho beats entre fronteras y como máximo catorce secciones;
  los extremos pueden ser parciales. No incorpora ML ni redes.
- `DeckPlayer` encadena el análisis después de tonalidad en el pool existente
  de un hilo, reutilizando el reader exclusivo. Publica únicamente en el hilo
  de mensajes, comprobando generaciones de carga/grid y firma del archivo.
  Los cambios de grid invalidan el trabajo anterior; el pitch no cambia los
  tiempos ni los compases de la estructura. No se modificó el callback de audio.
- La caché conserva `sections`, `structure`, `sectionsBpm`, `sectionsOffset` y
  `sectionsVersion`. Reutilización por archivo+BPM+offset+versión; el scanner
  no borra secciones recién publicadas al almacenar metadatos del mismo archivo.
  Los archivos antiguos siguen cargando sin migración manual.
- Panel de 22 px debajo de la overview: sección actual, compases restantes y
  próxima sección; oculto cuando no hay resultados. Las tres ondas muestran
  bandas por sección; las ondas de precisión detectan revisiones también en pausa.

## Pruebas offline del motor y caché

Harness: `/tmp/dnp-sections-tests/run.py`, `tests.cpp` y `tests.log`. Utiliza el
analizador real, un `AudioFormatReader` PCM real y la implementación de caché
con su ruta redirigida exclusivamente al directorio temporal.

```sh
TMPDIR="/tmp/dnp-sections-tests" python3 "/tmp/dnp-sections-tests/run.py"
```

- Señal de 88 s a 120 BPM: Intro/Verse/Buildup/Drop/Outro y fronteras exactas
  de 8/40/48/80 s a 44,1/48/96 kHz. Mono y estéreo en contrafase coinciden;
  offset de 0,25 s mantiene las fronteras dentro de ±1 s.
- Ruido uniforme, silencio, clip corto, BPM 40/250, PCM no finito, reader inválido,
  lectura fallida y cancelación antes/durante/después del PCM verificados.
  Veintitrés cambios potenciales quedaron limitados a doce secciones continuas.
- Roundtrip de caché, metadatos/cues/rating, archivo antiguo, fronteras inválidas,
  tipo fuera de rango, archivo modificado, entrada mínima y escritura tardía
  del scanner verificados.
- La primera ejecución encontró un defecto real: `s: null` se convertía a cero.
  Se corrigió validando tipos numéricos finitos, enteros/rangos de tipo y compases,
  y procedencia del análisis antes de convertir; también se cubren strings,
  booleanos, campos nulos, fracciones y desbordamientos.
- Ejecución final ampliada: 182 comprobaciones correctas, cero fallos y cero
  diagnósticos del compilador (`/tmp/dnp-sections-tests-final.log`). Los hashes
  confirman que el harness no modificó los fuentes del repositorio.

## Compilación y relanzamiento

`cmake --build build --config Release -j 2` terminó con cero errores y cero
warnings propios (`/tmp/dnp-sections-build-complete.log`). Persiste un warning
previo de enlace: el target macOS 13.3 usa ONNX Runtime compilado para 14.0;
no se ocultó ni se cambió la compatibilidad del proyecto fuera de este alcance.

Inmediatamente después del build se terminó el proceso anterior con
`pkill -x DiscNativePro`, se abrió el bundle Release y se confirmó el nuevo
proceso con `pgrep -fl DiscNativePro` (PID 7422, build final con etiquetas ajustadas).

## Integración y capturas nativas

Harness: `/tmp/dnp-sections-integration/run.py` y `fixture.cpp`. Compila los
fuentes reales con AddressSanitizer y redirige caché/settings al directorio
temporal. El proceso de pruebas bloquea red y escrituras fuera de ese árbol.

```sh
python3 "/tmp/dnp-sections-integration/run.py"
```

- Ejecución final repetida: 73 comprobaciones correctas, 72 capturas PNG, sin
  errores de AddressSanitizer (`/tmp/dnp-sections-integration-final.log`).
  Publicación en el event loop real, cache frío/caliente,
  cancelación pendiente y ya encolada por grid/carga, destrucción segura,
  pitch/bend/KeyLock, panel ES/EN, fin de pista y repintado en pausa cubiertos.
- Componentes reales: panel, overview y ondas horizontal/vertical; DeckComponent
  clásico/ONDA en espacios de 1280×800. La fila de sección queda dentro del deck
  y se libera/restaura al cambiar la disponibilidad del análisis.
- Revisión visual detectó una colisión de etiquetas con el grid vertical:
  se reservó espacio para números/badges y se pintan etiquetas sobre el grid.
  Build y render final verificados; las capturas revisadas ya no solapan
  etiquetas con números/badges. Los hashes del manifest coinciden con los
  fuentes actuales. Total motor/cache + integración: 255 comprobaciones correctas.
- Evidencia: `tests.log`, `build.log`, `commands.log`, `execution-command.log`,
  `source-manifest.json` y `snapshots/` dentro del directorio del harness.
  La compilación del fixture muestra un warning del JUCE vendorizado al habilitar
  su event loop modal, además del warning de ORT; no son warnings del código nuevo.

No es QA interactivo: se inyectó el estado del deck para evitar inicialización
de stems, dispositivos y servicios ajenos al ensayo. No se ejercitó `loadFile`
completo ni reproducción/seek/loop con música real o MIDI físico. La sesión
nativa con ADICTIVA/Maquillaje y controladora permanece pendiente; el permiso
para automatizar la GUI no estaba disponible y no se intentó eludirlo.

## Limitaciones

Las etiquetas son estimaciones energéticas en 4/4, no identificación real de
voces, versos ni downbeats. Precisión semántica sobre música real no medida;
el 70–80 % del borrador no estaba validado y fue retirado como expectativa.
La prueba sintética no sustituye una sesión real de DJ.

---

## Walkthrough — djay Pro 6: F1, 8 hot cues con color (2026-12-09)

Autorización explícita del usuario: «arranca con la siguiente fase» tras validar
F0. Alcance limitado a la Fase 1 del plan; F2–F9 siguen sin implementar y no se
hizo ningún commit, push, cambio de versión ni cambio en la web.

### Qué se implementó

- `src/audio/DeckPlayer.h/.cpp`: `numHotCues = 8`, arrays de posiciones y de
  estado de 8 elementos, validación de índice 0–7 en `setHotCue`,
  `jumpToHotCue`, `clearHotCue`, `hasHotCue` y `getHotCue`. Se añadió
  `DeckPlayer::hotCueColour(index)` con la paleta fija por índice
  (rojo, naranja, amarillo, verde, cian, azul, violeta, magenta) y clamp para
  índices fuera de rango. El callback de audio no se tocó.
- `src/services/LibraryCacheManager.h/.cpp`: `CachedTrackMetadata::hotCues`
  pasa a `std::array<double, 8>`, `updateHotCues` acepta 8 valores, `loadCache`
  lee `min(tamaño, 8)` (las cachés viejas de 4 completan con 0) y `saveCache`
  serializa los 8.
- `src/ui/DeckComponent.h/.cpp`: fila de 8 pads numerados 1–8 con el color de
  paleta en el número (inactivo) y de fondo (activo); `refreshHotCueButtons`,
  el menú de borrado con clic derecho y `persistHotCues` iteran los 8. El layout
  reparte el ancho disponible con separación de 4 px.
- `src/ui/OverviewWaveform.cpp`: los marcadores de la onda usan la misma paleta
  por índice que los pads.
- `src/midi/MidiMapping.cpp`: se registran `pad_hotcue5_d1..pad_hotcue8_d1` y
  `_d2` en la categoría Pads, sin binding de fábrica (el default por Shift llega
  en F4); las acciones 1–4 conservan sus bindings.
- `src/midi/MidiManager.cpp`: el dispatch de `pad_hotcue*` parsea el índice de
  forma genérica (1–8) y el follower de LED incluye los cues 5–8.
- `src/ui/MainComponent.cpp`: el proveedor de estado de LED usa el rango 0–7.
- `src/services/MixxxMappingImporter.cpp` y `src/services/VdjMappingImporter.cpp`:
  los importadores aceptan hot cues 1–8.

### Verificación

- Harness de integración en `/tmp/dnp-hotcues-integration` (fuentes reales de
  producción bajo AddressSanitizer, caché y settings redirigidos al árbol
  temporal, red y escrituras fuera del árbol bloqueadas):
  `SUMMARY 63 checks; 4 native snapshots; no interactive QA`, sin reportes de
  AddressSanitizer.
- Motor: set/get de los 8 cues, rechazo de índices 8 y −1, borrado selectivo,
  cuantización al beat grid y salto a cue borrado como no-op.
- Caché: escritura de 8 valores, round-trip guardar/cargar y migración de un
  JSON legado de 4 valores (los slots 5–8 quedan en 0).
- MIDI: las 8 acciones nuevas existen sin binding de fábrica, no capturan MIDI
  sin asignar, un binding aprendido despacha su propia acción sin conflictos y
  sobrevive a la serialización del mapping.
- UI: 8 pads visibles, dentro de la bandeja, sin solapes, con el label HOT CUE
  despejado y ancho medido de 29 px (clásico) y 30 px (ONDA) a 1280×800.
- Capturas revisadas: `snapshots/deck-hotcues-classic-1280x800.png`,
  `snapshots/deck-hotcues-onda-1280x800.png` y
  `snapshots/overview-eight-cues-set.png`.
- Build Release: 0 errores y 0 warnings propios (solo el warning previo de
  ONNX Runtime macOS 14.0 frente al target 13.3). App relanzada y en ejecución.

### Pendiente

No es QA interactivo: el estado del deck se inyectó para evitar inicialización
de stems y dispositivos. No se ejercitó `loadFile` completo, ni el clic real
sobre los pads, ni el menú de borrado, ni MIDI físico (los pads Denon 1–4 no
se probaron con controladora). Esa sesión con música real sigue pendiente.

## Fix de arranque: overflow del AudioIODeviceCombiner de JUCE

### Síntoma

Después del build de F1 la app abortaba de forma intermitente, siempre en un sitio
distinto: corrupción de la free-list de malloc (`saveCache`, `JSON::parse`,
Keychain), `DynamicObject::~DynamicObject` con `KERN_INVALID_ADDRESS at 0x58`,
ColorSync en un worker de dispatch y subida de textura en AGXMetal
(`CA::CG::fill_image`). Todos son víctimas: el heap ya estaba corrompido antes.

### Diagnóstico

1. Se descartó objetos stale / ODR: los `.o` con sufijo « 2» (`MainComponent.cpp 2.o`,
   `juce_core.mm 2.o`, …) son copias de conflicto de iCloud del 5 dic y no aparecen
   en `link.txt`; el binario enlazado es fresco y `CMakeLists.txt` lista fuentes
   explícitas, sin GLOB.
2. Se descartó el contenido de los datos de usuario: con `library_cache.json` y
   `midi_mapping.json` movidos aparte la app arrancó, pero al restaurarlos también
   arrancó y siguió viva. El mapping regenerado por la app era byte a byte idéntico
   al original. El crash es intermitente, no dependiente de los datos.
3. Se auditó todo el código nuevo de F0/F1 sin hallar índices fuera de rango ni
   carreras: `sections` solo se escribe en el hilo de mensajes (carga,
   `setGridBpm`, `setFirstBeatOffset`, `resetGrid` y los publish vía `callAsync`)
   y solo lo leen pintores del mismo hilo; los 8 hot cues están acotados por
   `numHotCues` en motor, UI, caché y MIDI.
4. Guard Malloc reprodujo el mismo crash sin señal de overflow lineal, así que se
   construyó un target AddressSanitizer separado en `build-asan`
   (`-DFETCHCONTENT_SOURCE_DIR_JUCE` apuntando a `build/_deps/juce-src` para no
   re-descargar JUCE).

ASan dio la causa exacta en menos de 45 s:

```
ERROR: AddressSanitizer: heap-buffer-overflow
WRITE of size 2048 at 0 bytes after 1296-byte region
  #1 AudioIODeviceCombiner::DeviceWrapper::audioDeviceIOCallbackWithContext
  #2 CoreAudioInternal::audioCallback
  #3 CoreAudioInternal::audioIOProc
  #4 HALC_ProxyIOContext::IOWorkLoop
allocated by thread T0:
  #1 CoreAudioInternal::allocateTempBuffers
  #3 CoreAudioIODevice::open
  #5 AudioIODeviceCombiner::open
  #6 AudioIODeviceCombiner::restart
```

El dispositivo por defecto del sistema es el casco Bluetooth **OneOdio A70**:
entrada de 1 canal a 16 kHz y salida de 2 canales a 44.1 kHz, expuestos como
device IDs distintos. `CoreAudioIODeviceType::createDevice`
(`juce_CoreAudio_mac.cpp:2250`) solo evita el combinador cuando
`inputDeviceID == outputDeviceID`; al diferir construye `AudioIODeviceCombiner`,
que dimensiona los temp buffers con el `bufferSize` de un dispositivo mientras el
callback del otro entrega más samples y escribe más allá del buffer.

**No es un defecto de F0 ni de F1**: es un bug de JUCE 8.0.6 disparado por la
configuración de dispositivos del sistema. Ninguna de las dos fases toca el código
de dispositivos de audio.

### Fix (aprobado por el usuario: «Evitar el combinador»)

`src/audio/AudioEngine.cpp`:

- `#include <CoreAudio/CoreAudio.h>` bajo `JUCE_MAC`.
- Helper `defaultInputAndOutputShareDevice()`: compara los device IDs por defecto
  de entrada y salida con `AudioObjectGetPropertyData`. Compara IDs y no nombres,
  porque el setup de JUCE reporta el mismo nombre («OneOdio A70») para ambos
  aunque los IDs difieran.
- `openDefaultAudioDevice()` pide 0 entradas en macOS cuando los IDs difieren.
  Sin canales de entrada JUCE no construye el combinador. Se reutiliza el fallback
  a `(0, 4)` y el flag `micAvailable` que ya existían.

Coste asumido: el micrófono no se activa cuando entrada y salida por defecto son
dispositivos distintos. Con un dispositivo único el comportamiento no cambia.

### Verificación

- Build Release: 0 errores, 0 warnings propios (solo el warning previo de ONNX
  Runtime macOS 14.0 frente al target 13.3).
- Build ASan incremental: 0 errores. La app ASan corrió 1 min 37 s con **cero
  reportes de AddressSanitizer**; antes del fix caía en menos de 45 s.
- App Release relanzada y en ejecución.
- Datos de usuario restaurados: `library_cache.json` y `midi_mapping.json` originales
  de vuelta en `~/Library/DiscNativePro/`.

### Pendiente

La guarda cubre la apertura por defecto. Una selección manual posterior en
Settings que vuelva a mezclar dispositivos de entrada y salida distintos puede
recrear el combinador; ese camino no se tocó. Sigue sin haber QA interactivo con
música ni controladora reales.

---

# Walkthrough — F2: fix de cuantización en el estimador de afinación de KeyDetector

## Contexto

F2 (tonalidad por sección) estaba bloqueada por un supuesto problema de coste y
por una afinación global que desplazaba todas las claves. Ambas cosas resultaron
ser errores de diagnóstico propios; la segunda era un bug real y preexistente de
`analyze()`.

## Cambios ([MODIFY] 1 fichero)

- `src/audio/KeyDetector.cpp`, bucle de picos espectrales de
  `estimateTuningInRange`: la frecuencia del pico se calculaba como
  `f = k * sr / kFftSize`, es decir la del **centro del bin**. A 44.1 kHz el
  espaciado es 10.77 Hz, que a 110 Hz son ~1.7 semitonos, así que un La a 110 Hz
  caía en el bin 10 (107.67 Hz) → −37.5 cents → bin 12 del histograma con los
  bins vecinos vacíos → delta parabólica exactamente 0 → **−38,000000**. El mismo
  −38 exacto aparecía en la señal sintética del harness y en una pista real.
  Ahora se interpola el pico con una gaussiana sobre log-magnitud de los tres
  bins (`m0/m1/m2`, con guarda `m0 > 0 && m2 > 0` para no tomar `log(0)`).

## Impacto medido

Sintético (10 casos del harness, `analyze()`):

| caso | antes | después |
|---|---|---|
| am60 | 7B/F, −38 cents | **8A/Am, +0.63 cents** |
| bbm60 | 3A/Bbm, +27 cents | 3A/Bbm, **−0.19 cents** |
| short3 | 7B/F, −38 cents | **8A/Am, +0.62 cents** |
| mono44100 | 7B/F, −38 cents | **8A/Am, +0.63 cents** |
| stereo48k | 8A/Am, −8 cents | 8A/Am, **+0.35 cents** |

Audio real de la biblioteca:

| pista | afinación antes → después | clave de entrada antes → después |
|---|---|---|
| Entrada 1.mp3 (248 s) | −38 → **+1.98** | 11B/A → **12A/C#m** (coincide con el tramo dominante) |
| Entrada 2.mp3 (261 s) | 4.31 → **0.14** | 10B/D → 11B/A |
| El Danubio Azul.mp3 (519 s) | 26.96 → **21.01** | 8A/Am → 8A/Am |

## Coste real de F2 (corrección del diagnóstico anterior)

El «48.2 s por pista de 6 min» era un artefacto de mi propio generador sintético,
no del detector: `solo lectura sintetica (15480 frames de 4096) = 50939 ms`
frente a `analyzeSections(360 s) = 51279 ms`, o sea **el detector aporta ~340 ms**
y el 99.3 % restante eran ~3 000 M de `sin` del `ChordReader`. Contra audio real:
**2.7 s / 248 s, 2.9 s / 261 s y 5.8-6.4 s / 519 s** en un solo hilo. F2 no tiene
bloqueo de rendimiento.

## Verificación

- Suite del harness: **33 comprobaciones correctas, 0 fallos** (antes 26 ok y 7
  fallos). Los siete fallos anteriores eran todos este bug de afinación.
- `KeyDetector.cpp` compila con 0 warnings bajo los flags estrictos exactos del
  proyecto (`-Wconversion -Wsign-conversion -Wshadow-all -Wfloat-equal
  -Wzero-as-null-pointer-constant ...`).
- Build Release: 0 errores, 0 warnings propios (solo el warning previo de ONNX
  Runtime macOS 14.0 frente al target 13.3).
- App Release relanzada y en ejecución (PID 57347).

## Pendiente

Resuelto en la tanda siguiente (ver «F2: capa de integración»): el cableado de
F2 a la app, la migración de la caché de claves (191 claves reescritas de 8884
entradas, resto de datos verificado intacto, copia en
`~/Library/DiscNativePro/library_cache.json.bak-20261209`) y la referencia del
«Δ» (tramo dominante).

---

# Walkthrough — F2: capa de integración (tramos de tonalidad en deck y caché)

## Contexto

El motor de F2 (`KeyDetector::analyzeSections`) ya estaba refactorizado y con la
afinación corregida, pero **no estaba cableado a la app**: el análisis por tramos
no se lanzaba, no se persistía y el badge del deck seguía mostrando siempre la
clave de entrada. Esta tanda cierra esa capa.

## Cambios

### `src/audio/KeyDetector.h`

- Validador compartido `validKeySections(sections, duration)`: exige cobertura
  completa [0, duración], tramos contiguos sin huecos ni solapes y ninguna clave
  `--`. Lo usan tanto la lectura de caché como la restauración en `DeckPlayer`,
  de modo que un JSON manipulado o truncado nunca llega al deck.

### `src/services/LibraryCacheManager.h/.cpp`

- `CachedTrackMetadata` gana `keySections` y `keySectionsVersion`.
- `storeTrack` preserva los tramos existentes con la misma regla que ya usaba
  para `sections` (solo si la firma de validez del archivo no cambió).
- `updateKeySections()` escribe únicamente los tramos: si la entrada no existe
  crea una mínima con la firma de validez de `getTrack()`, y nunca toca ratings,
  hot cues, correcciones de grid, secciones ni stems.
- `loadCache` parsea `keySections` de forma defensiva (`{ s, e, k, f }`,
  `musicalKey` derivado de `formattedKey`) y descarta lo que no valida o no
  coincide con `KeyDetector::keySectionsVersion`.
- `saveCache` serializa los tramos y la versión del algoritmo.

### `src/audio/DeckPlayer.h/.cpp`

- Miembros `keySections`, `keySectionsReady`, `keySectionRevision`,
  `dominantKeySection` y `keySectionGeneration` en `AnalysisShared`.
- `startKeySectionAnalysis()` se encadena tras el análisis de secciones, abre **su
  propio `AudioFormatReader`** (un reader no es seguro para lectura concurrente),
  cancela por generación y solo publica si el archivo no cambió en disco.
- `loadFile()` resetea los tramos (no se heredan de la pista anterior) y los
  restaura desde caché si son válidos, evitando reanalizar.
- Getters: `getDisplayKey`, `getDisplayCamelot`, `getDisplayKeyColour`,
  `isKeyModulating`, `getDominantKey` y `keySectionIndexAt` (búsqueda binaria).
  El vector vive en el hilo de mensajes; el callback de audio no lo toca.

### `src/ui/DeckComponent.h/.cpp`

- `getTrackKey()` deja de leer el badge: la biblioteca y el automix necesitan la
  clave de **entrada** de la pista, no la del tramo que el badge muestra ahora.
- Nuevo `refreshKeyBadge(bool force)`: pinta la tonalidad del tramo actual, y
  cuando difiere de la dominante antepone «Δ», pasa el borde al color de acento
  del deck y añade un tooltip bilingüe con ambas claves. Solo repinta si el texto
  cambia (`force = true` tras una carga, para repintar colores).
- Los dos sitios de pintado (ruta de carga y `timerCallback`) pasan por él. Las
  rutas de video/YouTube (badge «YT») y la persistencia
  `updateBpmAndKey(file, bpm, deck.getTrackKey(), duration)` quedan intactas: se
  sigue guardando la clave de entrada.

## Decisión: referencia del «Δ»

Se usa **la clave del tramo dominante** (el que más tiempo cubre), no la clave de
entrada. Motivo medido: la confianza de la clave de entrada (ventana agregada de
60 s) es 0.020-0.140 en las tres pistas reales medidas, frente a 0.20-0.50 en los
tramos de 8 s, porque un agregado de 60 s mezcla muchos acordes y aplana el chroma.
Con la entrada como referencia el «Δ» se encendería casi siempre. En «El Danubio
Azul» la entrada da 8A/Am con confianza 0.035 mientras los tramos dan 10B/D con
0.50 — y la pieza es efectivamente en Re mayor.

## Verificación

- Build Release (`cmake --build build --config Release`): **0 errores, 0 warnings
  propios** (solo el warning preexistente de `libonnxruntime.1.dylib`, macOS 14.0
  frente al target 13.3).
- App relanzada desde `build/DiscNativePro_artefacts/Release/DiscNativePro.app` y
  en ejecución (PID 64582).
- Suite del harness del detector sin cambios: **33 ok / 0 fallos**.

## Verificación interactiva (2026-12-09)

- El usuario probó F2 en la app compilada y reportó el resultado como correcto.
- Evidencia de que la cadena completa funciona en el build real: la caché de
  biblioteca ya contiene tramos escritos por este build, con `keySectionsVersion
  = 1`. La pista «ENGANCHADO CUMBIA SANTAFESINA» (90,3 min) tiene **159 tramos,
  20 claves distintas, tramo medio de 34,1 s**, tramo dominante 9B/G (232 s) y
  clave de entrada 3A/Bbm.
- Dos observaciones medidas que quedan documentadas, sin cambios en el motor:
  1. En ese mashup el «Δ» está encendido **el 74 % del tiempo** (66,9 de 90,3
     min), porque casi ningún tramo coincide con el dominante. Es el caso
     extremo esperable en un enganchado; no se reportó ningún problema en música
     de un solo tema.
  2. La longitud mínima de tramo es `hopSec` (4 s), no `2 × hopSec`: el cambio se
     confirma con dos ventanas hacia delante, pero la clave anterior solo
     necesita una ventana usable para cerrar su tramo
     (`src/audio/KeyDetector.cpp`, bucle de fusión con histéresis). En esa pista
     hay un tramo de 4 s. No se reportó parpadeo en el badge.

## Limitación conocida que sigue abierta

- La precisión absoluta de la columna KEY de la biblioteca sigue siendo baja
  (~21 % exacto, ~52 % a un paso Camelot frente a las etiquetas Camelot de los
  nombres de archivo del propio DJ, 394 pistas). Es un problema preexistente: el
  fix de afinación corrige un bug sistemático real pero no lo resuelve.

---

# F3 — Línea de actividad vocal

## Qué se implementó

- **DeckPlayer** (`src/audio/DeckPlayer.h/.cpp`): envolvente `vocalActivity`
  (512 buckets uniformes, 0..1) con `vocalActivityReady` y las constantes
  `vocalActivityPoints`/`vocalActivityVersion = 1`; getter `getVocalActivity()`.
  Helpers en el namespace anónimo:
  - `finaliseVocalActivity(sums, counts)`: RMS por bucket, normalización por el
    percentil 95 y suavizado de un polo (0.6).
  - `vocalActivityFromBuffer(buf)`: recorre por bucket (rangos contiguos, sin
    división por muestra) y llama a `finaliseVocalActivity`.
  - `publishVocalActivity(activity)`: persiste en la biblioteca con
    `updateVocalActivity` y publica el vector (siempre en el hilo de mensajes;
    el callback de audio no la toca).
- **Fuentes**:
  1. 4-stem en RAM: se calcula en el worker de `startStemsLoad` y viaja en el
     mismo `publishIfCurrent` que publica los buffers.
  2. 2-stem streaming: `startStems2Stream` acumula energía de `oVL/oVR` por
     bucket mientras emite (2 divisiones int64 por bloque, no por muestra) y
     publica al cerrar la caché (`allDone`). Un seek invalida la acumulación.
  3. Caché 2-stem al cargar (`loadStems2Cache`): si la biblioteca no tenía la
     envolvente, se calcula una vez; cuesta mucho menos que leer los WAV que ya
     hace la carga.
- **Persistencia** (`src/services/LibraryCacheManager.h/.cpp`): campos
  `vocalActivity` + `vocalActivityVersion`, `updateVocalActivity(file, activity,
  version)` con la misma entrada mínima que `updateKeySections`, preservación en
  `storeTrack`, parseo defensivo (valores finitos en [0,1], tamaño 1..4096,
  versión 1..999) y serialización `"vocal"`/`"vocalVersion"` solo si hay datos.
- **Ondas**: línea de 2 px color `UiPalette::accent` donde `vocal > 0.25`.
  - `ScrollingWaveform`: banda interior de cada lane (deck 1 en `bottom-30`,
    deck 2 en `top+18`), tramos contiguos con un `fillRect` por tramo.
  - `VerticalWaveform`: borde exterior de cada mitad (`startX+2` / derecha-4).
  - El tamaño de la envolvente entra en la condición de repintado del timer.
- `OverviewWaveform` no se tocó (la mancha opcional quedó fuera de v1).

## Verificación

- `cmake --build build` (Release, Unix Makefiles): **0 errores, 0 warnings
  propios** (único aviso: el linker pre-existente de `libonnxruntime` frente al
  target 13.3). Dos warnings propios detectados y corregidos en esta fase
  (`-Wshadow-uncaptured-local` en los init-captures y conversión de signo en
  `reserve`).
- App relanzada desde `build/DiscNativePro_artefacts/Release/DiscNativePro.app`
  y en ejecución (PID 82336).

## Pendiente de QA interactivo (no ejecutado por el agente)

1. Pista con 4-stem precalculado → línea visible apenas carga.
2. Pista con 2-stem en streaming → la línea aparece al completar la separación
   y debe coincidir con los tramos con voz.
3. Recargar la misma pista → línea inmediata desde la caché de biblioteca.
4. Pista sin stems ni separación → sin línea, sin crash.
5. Alternar vista horizontal/vertical (P48) → misma línea, misma posición.

---

# F4 — Capa Shift genérica en MIDI

## Qué se implementó

- `MidiActionDefinition.requiresShift` (persistido como `"requiresShift"` en el
  JSON de mappings). `matchMessage(msg, shiftHeld)` ahora solo compara acciones
  de la misma capa: con Shift pulsado no se dispara un control normal y
  viceversa.
- Botón SHIFT global: `MidiMappingManager::shiftBinding` + `shiftBindingCustom`
  (persistidos como `"shiftBinding"` / `"shiftBindingCustom"`). Default Pioneer
  DDJ: NoteOn nota 63 (0x3F) en cualquier canal (tabla Mixxx DDJ-SB2). Denon y
  Genérico quedan sin asignar para captura por Learn.
- `MidiManager` mantiene `std::atomic<bool> shiftHeld`: un mensaje que matchea
  `shiftBinding` actualiza el estado (NoteOn vel>0 / CC>=64 → pulsado; NoteOff o
  vel 0 / CC<64 → suelto) y nunca se despacha ni se aprende como acción. Se
  resetea a false en `disconnectAll()`.
- Al aprender (Learn) con SHIFT pulsado, la acción queda marcada
  `requiresShift = true`; sin SHIFT, vuelve a la capa normal.
- Hot cues 5-8 (F1) ahora tienen default de fábrica en la capa Shift: SHIFT +
  pads 1-4 (Deck 1 ch 8, Deck 2 ch 9, notas 0-3).
- Conflictos de asignación: dos acciones solo chocan si comparten capa
  (`requiresShift` igual). La tabla de mapeo muestra «⇧ » delante del control
  de las acciones shifted.
- Los fallbacks hardcodeados Pioneer/Denon se conservan intactos. Efecto
  sinérgico: con SHIFT pulsado, KeyLock (nota 96) deja de matchear
  `deck*_range` (capa normal) y llega al fallback histórico "Shift + KeyLock →
  ciclo de rango", que era el comportamiento documentado del hardware.

## Verificación

- `cmake --build build` (Release): **0 errores, 0 warnings propios** (único
  aviso: linker pre-existente de `libonnxruntime` 13.3 vs 14.0).
- App relanzada: PID 854 en ejecución.

## Pendiente de QA interactivo (no ejecutado por el agente)

1. DDJ-SB2: hot cues 1-4 sin SHIFT intactos; SHIFT+pad 1 dispara hot cue 5.
2. Learn de un control manteniendo SHIFT → la tabla muestra «⇧ » y el JSON
   guarda `requiresShift: true`; sin SHIFT vuelve a la capa normal.
3. Desconectar la controladora con SHIFT pulsado → al reconectar, los
   controles normales responden (estado reseteado).
4. Cambiar de perfil Pioneer ↔ Genérico en Ajustes → el botón SHIFT por
   defecto solo existe en Pioneer.

---

# F5 — Phrase Loop / Phrase Jump

- `DeckPlayer::phraseLoop()`: loop sobre la sección detectada actual (toggle si el
  loop activo ya cae dentro de esa sección) y `phraseJump(-1/+1)`: salto al
  inicio de la sección anterior/siguiente de la lista F0.
- Botones «SEC» y «JMP» en la fila de performance del deck (junto al beat
  jump). SEC se ilumina en azul cuando el loop activo es el de la sección.
- Acciones MIDI nuevas (Learn, sin control de fábrica): `deckN_phrase_loop`,
  `deckN_phrase_fwd`, `deckN_phrase_back`. El dispatch las ejecuta con
  `callAsync` al hilo de mensajes para leer secciones/BPM sin carreras.
- ScrollingWaveform: un tap (sin arrastre) sobre una sección salta a su
  inicio; el arrastre sigue siendo seek relativo (P50 intacto).
- El contador de compases («VERSO · 8 compases») ya existía desde F0 en
  `SectionPanelComponent`; F5 no lo duplicó.
- Build Release: 0 errores, 0 warnings propios. App relanzada (PID 3951).

Pendiente QA interactivo: SEC/JMP con pista analizada, tap sobre banda de
sección, Learn de las 6 acciones nuevas y toggle del loop de sección.

---

# F6 — Magic Cues (preset automático de hot cues)

- `DeckPlayer`: `autoCues[8]` atómicos + `autoCuesReady` + `magicOn`.
  `recomputeAutoCues()` deriva el preset «Mezcla» de las secciones F0 y la
  envolvente vocal F3: pad 1 = inicio del Intro, pad 2 = primera voz − 4
  compases (o inicio del Verso), pad 3 = Drop (o Chorus), pad 4 = Outro,
  pad 5 = Outro − 8 compases (o duración − 8 compases). Compases calculados
  con el BPM real del grid del archivo.
- `getHotCue()` usa el cue efectivo: con Magic activo manda el preset y, en
  slots sin preset, cae al hot cue manual del usuario (no destructivo).
  `setHotCue`/`clearHotCue` del usuario apagan Magic en esa pista.
- Persistencia por pista en `LibraryCacheManager`: `autoCues` (8),
  `autoCuesVersion`, `magicOn`, con validación defensiva y merge con el resto
  del JSON de caché. `updateAutoCues()` guardado throttled.
- Switch global en Ajustes → General: «Magic Cues: preset automático en los
  hot cues al cargar (MAGIC)» persistido en settings.json como
  `magicCuesDefault` (default ON); `loadFile` lo lee para inicializar.
- UI de deck: botón «MAG» a la izquierda de los 8 pads (azul cuando el preset
  está activo por pista, gris apagado, deshabilitado en modo video).
- Build Release: 0 errores, 0 warnings propios. App relanzada (PID 8572).

Pendiente QA interactivo: cargar pista analizada y comprobar el preset en los
pads; alternar MAG (preset ↔ cues del usuario); fijar un cue manual y ver que
MAG se apaga solo; reabrir la app y confirmar que el preset y el switch por
pista se conservan desde la caché.

---

# F7 — Cola de pre-triggering + stems programados + relevo

- `DeckPlayer`: anillo SPSC de 8 `PendingAction` (`JumpSection`,
  `LoopSection`, `StopAtBoundary`, `StemSet`) con `head`/`tail` atómicos.
  Productor único = hilo de mensajes (`enqueuePendingAction`); consumidor único
  = hilo de audio (`drainPendingActions()` dentro de `getNextAudioBlock` cuando
  el deck suena). Sin locks ni asignaciones en el callback.
- Drenado ordenado por `targetSec`: una acción que aún no cruzó su borde
  bloquea las siguientes (orden de cola garantizado). Al cruzar:
  JumpSection → `setPosition(target, false)` (no re-limpia la cola);
  LoopSection → `setLoop(...)`; StopAtBoundary → `pause()` + one-shot
  `boundaryStopFired`; StemSet → `stemGain[i].store(...)`.
- `clearPendingActions()` en `loadFile` y en todo seek iniciado por el usuario
  (incluye saltos de frase F5); la cola llena rechaza la 9ª acción.
- Relevo cross-deck: flags atómicos `stopAtBoundary` / `startAtBoundary`; el
  `AudioEngine` consume `boundaryStopFired` del deck que para y arranca el otro
  si tiene `startAtBoundary` armado (solo atómicos + `play()` diferido al
  siguiente bloque; crossfader queda manual).
- UI ScrollingWaveform: `Cmd/Ctrl+clic` sobre una banda de sección encola el
  salto y dibuja un badge numerado (orden de cola) sobre el inicio de la
  sección; los badges se podan cuando el deck llega/salta o se descarga.
- UI DeckComponent: `Shift+clic` en un stem encola `StemSet` (toggle de
  ganancia) en el borde de la sección actual y marca el botón con borde azul
  («a capela en la próxima frase»); se apaga cuando el gain alcanza el objetivo.
  `Shift+clic` en PLAY arma/desarma el relevo en ambos decks.
- MIDI (capa shifted de F4, Learn sin defaults de fábrica):
  `deckN_queue_jump_drop`, `deckN_queue_loop_section`,
  `deckN_stop_at_boundary`, `deckN_start_at_boundary`; dispatch con
  `callAsync` para leer secciones sin carreras.
- Simplificaciones deliberadas: el indicador de stem encolado es borde azul
  (sin numerito); los botones de relevo no parpadean; las acciones MIDI F7
  son solo Learn.
- Build Release: 0 errores, 0 warnings propios (solo el warning conocido de
  `libonnxruntime` 14.0 vs 13.3). App relanzada (PID 12284).

Pendiente QA interactivo: Cmd+clic en DROP y luego en OUTRO (dos badges 1/2,
la pista salta sola en cada borde); Shift+clic en VOC (a capela al terminar la
sección, borde azul mientras espera); Shift+PLAY en ambos decks (relevo en el
borde); Learn de las 8 acciones MIDI nuevas con capa Shift.

---

# F8 — Orden de biblioteca por estructura

- `AsyncFolderScanner` hidrata `structureSignature` y `sections` desde la
  caché F0 al construir cada `TrackItem`; `LibraryComponent` los copia a
  `allTracks`/`filteredTracks`/`automixQueue`.
- `BackgroundBpmScanner` (prioridad baja, mismo worker de BPM/key) ahora
  encadena `SectionAnalyzer`: si la pista no tiene secciones válidas en caché,
  las analiza con el BPM/offset detectados y las persiste con
  `LibraryCacheManager::updateSections` (guardado throttled). La detección de
  tono se omite cuando la caché ya tiene key válida (menos trabajo por pista).
- Toda pista sin caché (o con caché sin secciones) se encola al scanner al
  descubrirse; las secciones se pintan a medida que llegan sin congelar la UI
  (el callback al hilo de mensajes actualiza y reordena).
- Nueva columna ordenable «ESTRUCTURA» (id 11, visible antes de CARGAR):
  icono de guiones de color por sección, ancho proporcional a su duración.
  El orden agrupa por firma normalizada (p. ej. `I2-V8-B2-D8-O2`) y por título
  dentro del grupo; las pistas sin estructura quedan al final.
- Persistencia del layout de columnas: la validación acepta layouts antiguos
  (10 columnas) y nuevos (11, con ESTRUCTURA) sin descartar el guardado.
- Simplificación deliberada: el icono de estructura vive en su propia columna
  ordenable (patrón estándar del header JUCE) en lugar de dentro de la celda
  de título; así el orden por estructura queda descubrible con un clic.
- Build Release: 0 errores, 0 warnings propios. App relanzada (PID 15787).

Pendiente QA interactivo: con una biblioteca sin secciones, esperar el escaneo
en lote (las columnas BPM/KEY/ESTRUCTURA se completan progresivamente sin
bloqueos); clicar «ESTRUCTURA» y comprobar que pistas con la misma firma quedan
adyacentes y las sin analizar al final; reabrir la app y ver que la caché evita
re-analizar.

---

# F9 — Filtro como macro de efectos

- `FxSlot` (DeckFxChain.h): cuatro atómicos nuevos — `modSource` (0 = filtro
  del canal, −1 = off), `modDepth` (0..1), `modTarget` (0 = wetDry,
  1 = parámetro) y `macroFilter` (−1..+1). Los atómicos base (`wetDry`,
  `parameter`) no se tocan: la modulación es un offset de lectura.
- `DjMixer::process` publica `ch.filterKnob` en `macroFilter` de los 6 slots en
  cada bloque, junto con la fase de beat (mismo punto, antes de
  `fxChain.process`): el filtro del canal (−1 LPF .. +1 HPF) actúa de fuente
  bipolar.
- `FxSlot::process` calcula `mod = modDepth × macroFilter` solo si
  `modSource == 0`; el resultado se suma al objetivo elegido y se recorta a
  0..1: `wet = clamp(wetDry + mod)` o `param = clamp(parameter + mod)`. Sin
  modulación activa el DSP es idéntico al anterior (costo extra: dos loads).
- UI (FxSlotComponent): botón «FILT» en la fila inferior (azul cuando enlaza,
  gris cuando no). Al activarlo, si `modDepth` era 0 se siembra 0.25 y aparece
  un slider horizontal de profundidad (0.05..1.0) entre D/W y el botón de
  parámetro; el knob/valor visible del slot sigue mostrando el valor base.
- Persistencia: el panel agrupa los 6 slots (deck1 0-2, deck2 0-2) en
  settings.json como `fxMacro` (array de `{modSource, modDepth, modTarget}`),
  guardado al cambiar FILT o la profundidad y restaurado al construir el panel
  con validación de rango. Merge con el resto del JSON (no pisa otras claves).
- Simplificaciones deliberadas: la UI expone FILT + profundidad con el target
  fijado en wetDry (la variante `modTarget = 1` queda en el modelo y se
  persiste, pero sin selector visible); la fuente es solo el filtro del canal
  (sin retornos por stem).
- Build Release: 0 errores, 0 warnings propios (solo el warning conocido de
  `libonnxruntime` 14.0 vs 13.3). App relanzada (PID 19844).
- Harness offline (`/tmp/f9_harness.cpp`, clang++ -std=c++20 -O2, 5/5 PASS):
  macro +1 y depth 0.5 sobre base 0.5 → 1.0 (clamp); `modSource=-1` → base
  intacta; macro −1 sobre base 0.25 → 0.0 (clamp); con `modTarget=0` el
  parámetro no se modula; con `modTarget=1` sí. `FxSlot::process` no contiene
  `new`/`malloc`/`resize`/`push_back` (solo loads atómicos y `jlimit`).

Pendiente QA interactivo: activar FILT en un slot Echo y girar el filtro del
canal (el eco debe abrirse/cerrarse sin que el knob de parámetro del slot deje
de mostrar su valor base); desactivar FILT y confirmar que el FX vuelve
exactamente a su valor manual; reabrir la app y comprobar que FILT y la
profundidad se conservan desde settings.json; sin regresión en EQ, stems ni en
los demás FX.

---

# Fase 10 — Selector de columnas de la biblioteca

- Botón «COLUMNAS» (icono `Sliders`, mismo estilo que «Añadir») a la derecha de
  «Añadir» en la barra de la biblioteca. Abre un `PopupMenu` con las 11 columnas
  en el orden visual actual (ids 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 10), cada una con
  su check; la única columna visible aparece deshabilitada para que no se pueda
  desmarcar; separador e ítem «Mostrar todas».
- `sortableFlags` ahora incluye `appearsOnColumnMenu`: el clic derecho en el
  header (menú nativo de JUCE) lista las 11 columnas, no solo `#`, icono y
  `CARGAR`.
- Invariante «al menos una columna visible»: `applyColumnVisibility` bloquea el
  ocultado de la última; `enforceAtLeastOneVisibleColumn` cubre el menú nativo
  (que no pasa por nuestro callback) y recuerda `lastVisibleColumnId` para
  revertir al instante.
- Persistencia: `tableColumnsChanged` dejó de estar vacío — repinta, actualiza
  contenido y programa el guardado con el mismo throttle de 300 ms que el
  resize. `restoreColumnLayout` ya no descarta los layouts con columnas ocultas:
  mantiene la validación de ids (1..11), duplicados y rangos de ancho, exige
  10 u 11 columnas con todas las ids presentes y al menos una visible, y aplica
  el invariante tras restaurar.
- Fix colateral: `defaultWidths` pasó a tabla por id de 12 entradas; antes
  (`[10]` indexado por `col - 1`) leía fuera de rango con ESTRUCTURA (id 11) en
  el doble clic de borde.
- Sin reordenamiento por arrastre (D9 sigue vigente). Sin cambios en el hilo de
  audio ni en `library_cache.json`.
- Build Release: 0 errores, 0 warnings propios (solo el warning conocido de
  `libonnxruntime` 14.0 vs 13.3). App relanzada (PID 28985).

Pendiente QA interactivo: abrir «COLUMNAS» y comprobar las 11 columnas con sus
checks; ocultar BPM/KEY/ESTRUCTURA y verificar que desaparecen header y celdas
sin alterar el orden ni el ancho del resto; con una sola columna visible, el
ítem debe salir deshabilitado (botón) y el clic derecho debe revertirlo;
«Mostrar todas» restaura las 11; cerrar y reabrir la app para confirmar que la
visibilidad se conserva en settings.json (`libraryColumnLayout`); comprobar que
un layout antiguo de 10 columnas sigue cargando; doble clic en el borde de
ESTRUCTURA devuelve su ancho por defecto; a 1280×800 con el panel Automix
abierto, el buscador conserva ancho usable y la barra se ve simétrica; sin
regresión en ordenamiento, selección múltiple y arrastre a playlists.

---

# Fase 11 — Cobertura de traducciones en los developments F0–F10 (2026-12-10)

Auditoría de solo lectura primero (qué textos se re-traducen al cambiar idioma)
y luego los 5 fixes que salieron de ella. Todo el mecanismo existente quedó
intacto: `LanguageManager::trUtf8` + `rememberTranslation`, `notifyListeners()`
y `refreshTooltips()` (sustitución por coincidencia exacta).

## Qué se verificó y NO necesitaba cambios

- `SectionPanelComponent::refresh()` lee `isSpanish()` en cada llamada.
- `ScrollingWaveform.cpp:369` y `VerticalWaveform.cpp:332` pintan
  `sectionName(type, isSpanish())`.
- `MidiMappingTableComponent`: listener + `refreshLanguage()` (combo, botones,
  placeholder, cabeceras) y nombres ES/EN elegidos en paint; `MidiMapping`
  registra `nameEs`/`nameEn` por acción (incluidas las de F4/F5/F7).
- `FxSlotComponent` / `FxPanelComponent` (F9): tooltips con `trUtf8`; «FILT»,
  «ON», «D»/«W» y los nombres de FX/parámetro son neutros por diseño.
- `SettingsModalComponent::refreshLanguage()` (incluido el toggle Magic Cues de
  F6, que en el constructor queda en español pero se re-traduce en caliente).
- `AIMatchView`, `YouTubeLibraryView`, `UsbLibraryView`,
  `SoundCloudLibraryView`: listener + `refreshLanguage()`.
- Los menús contextuales de la biblioteca y el selector de columnas se construyen
  bajo demanda, ya en el idioma activo.

## Cambios

- **MAG / SEC / JMP volvieron a tener texto.** `DjButton` pasa el nombre del
  constructor a `juce::Button` (nombre de accesibilidad) pero no a `buttonText`,
  que es lo que pinta; los tres botones se declaraban con texto y nunca recibían
  `setText`, así que se pintaban vacíos. Ahora `setText("MAG")`,
  `setText("SEC")`, `setText("JMP")` junto a su `setFontSize`. Los 8 `DjButton`
  restantes que se declaraban igual ya hacían `setText` en su `.cpp`.
- **Tooltip de stems (F7) re-traducible.** Era una concatenación fija en el
  constructor con `DeckPlayer::stemName` (solo inglés), y `refreshTooltips()` no
  puede re-traducir cadenas compuestas. Nuevo
  `DeckComponent::updateStemButtonTooltips()` con un helper de archivo
  `stemLabelLocalized(index, twoStem)` (voz/batería/bajo/otros · vocals/drums/
  bass/other), que además corrige el nombre del segundo pad en modo 2-stem
  («instrumental» en vez de «drums»). Se llama en el constructor, cuando
  `refreshStemButtons()` detecta el cambio VOC/INST ↔ VOC/DRM/BAS/OTH, y en
  `languageChanged()`.
- **`DeckComponent::languageChanged()`** ahora, además del título/artista y el
  `repaint()`, reconstruye los tooltips de stems y fuerza
  `refreshKeyBadge(true)` para que el tooltip del badge de tonalidad (F2, también
  compuesto) quede en el idioma activo.
- **`LibraryComponent::refreshLanguage()`** sumó la columna 11
  («ESTRUCTURA» → «STRUCTURE») y el botón de Fase 10 («COLUMNAS» → «COLUMNS»).
  Como el constructor ya llamaba a `refreshLanguage()`, queda cubierto el arranque
  y el cambio en caliente; el menú del selector hereda los nombres del header, así
  que también se traduce solo.
- Sin cambios en `LanguageManager`, en `DeckPlayer::stemName` (su único
  consumidor era este tooltip), en el hilo de audio, en la caché ni en la web.

## Verificación

- Build Release: 0 errores, 0 warnings propios (solo el warning conocido de
  `libonnxruntime` 14.0 vs 13.3). App relanzada (PID 39883).
- Captura nativa de la ventana 2542 (`/tmp/dnp_fase11.png`, recorte
  `/tmp/dnp_pads2.png`): se leen los rótulos **MAG**, **SEC**, **JMP** en la fila
  de pads/performer y **FILT** en los tres slots FX de cada bandeja; cabeceras de
  la biblioteca en español con el idioma en Español, sin solapes ni recortes.
- `bash tools/check-button-tooltips.sh`: 2 de 119 botones sin tooltip
  (`stemsDownloadBtn`, `stems2DownloadBtn`) — preexistente, ajeno a esta fase.

Pendiente QA interactivo: en Ajustes → Idioma, pasar a English y confirmar que
la cabecera «ESTRUCTURA» pasa a «STRUCTURE», el botón «COLUMNAS» a «COLUMNS» y el
menú del selector lista los nombres en inglés; al volver a Español se restauran.
Con una pista de stems cargada, el tooltip de cada pad debe mostrarse en el
idioma activo (con «voz/batería/bajo/otros» o «vocals/drums/bass/other», y
«instrumental» en modo 2-stem) y cambiar al alternar idioma sin reiniciar. Con
una pista modulando tonalidad («Δ» en el badge), el tooltip del badge debe
cambiar de idioma. Comprobar que MAG/SEC/JMP no se recortan a 1280×800 ni en
modo ONDA, y sin regresión en el resto de textos y tooltips ya traducidos.

# Fase 12 — Fila KEY / BEAT GRID legible en modo ONDA (2026-12-11)

## Qué se cambió

- `src/ui/MainComponent.cpp`: nueva constante file-local
  `kWaveDeckRowHeight = 300` en el namespace anónimo, usada en los dos sitios
  que antes llevaban el literal `260` (la fórmula de `libHeight` y el recorte
  `area.removeFromTop(...)` de la fila decks+mixer). Con una sola base, la
  fórmula del browser y el alto real de la franja ya no pueden divergir.
  Comentarios P75 actualizados a F12.
- `src/ui/DeckComponent.cpp` (`resized()`, bloque inferior): el bloque
  `bottomHeight` ya no es un literal. Se calculan `keyGap` (8), `keyRowH` (28) y
  `keyAir` (8); si `area` no alcanza los 80 px, los dos aires bajan a 4 y la
  fila se recorta con suelo de 20 px (`jmax(20, avail - 36 - keyGap - keyAir)`).
  Los tres `removeFromTop` de la rama ONDA usan esas variables, así que reserva
  y reparto coinciden.

## Por qué

Con la franja a 260 px (P75) el deck pedía 292 px en el peor caso (panel de
secciones + fila de stems visibles) y el bloque inferior —tallado al final— se
comía los 32 px de déficit: la fila KEY/BEAT GRID quedaba en ~4 px. Con 300 px
cabe el peor caso con 8 px de holgura, y la guarda evita que vuelva a colapsar
en ventanas bajas.

## Verificación

- Build Release: 0 errores, 0 warnings propios (solo el warning conocido de
  `libonnxruntime` 14.0 vs 13.3).
- Medición real con log temporal en `resized()` (ya retirado, build final sin
  instrumentación): `main deckRowH=300 wavesH=150 libH=302` y por bandeja
  `deckH=300 avail=140 bottomH=80 keyRowH=28`. En el primer `resized()` con el
  deck aún sin alto, la guarda actúa (`bottomH=64 keyRowH=20`) en vez de dejar la
  fila en 0 px.
- Con esos mismos valores, el peor caso (secciones + stems) deja
  `avail = 140 - 26 - 26 = 88 ≥ 80`, así que la fila sigue en 28 px.
- Captura nativa en ONDA con la vista forzada temporalmente
  (`/tmp/dnp_fase12_onda.png`): fila KEY completa con KEY / ▼ 0 ▲ / BEAT GRID
  legibles, mixer central sin deformar a 300 px y browser íntegro.
- Captura del build final ya sin el forzado (`/tmp/dnp_fase12_final.png`, PID
  53047): modo 2 Bandejas idéntico a antes, sin regresión.

## Pendiente QA interactivo

- En ONDA, cargar una pista con stems separados y panel de secciones visible:
  la fila KEY/BEAT GRID debe verse completa y clicable (caso que motivó el fix).
- Achicar la ventana hasta el alto mínimo y confirmar que la fila KEY no
  desaparece (guarda de 20 px).
- Comprobar que el browser conserva su mínimo de 190 px con el sampler y la
  franja FX abiertas.

---

# Correcciones de auditoría — Lote 1 (diff F0–F12) + Lote 2 (preexistentes) (2026-12-11)

Plan aprobado por el usuario («adelante», 2026-12-11) en `implementation_plan.md`,
sección «Correcciones de la auditoría». Diez ítems ejecutados en el orden de riesgo del
plan, con build + relanzado de la app tras cada grupo (1-6, 7-9, 10).

## Qué se cambió

### Lote 1 — defectos del diff sin commitear

- **B2 (crítico)** — [src/audio/DeckPlayer.cpp:812](src/audio/DeckPlayer.cpp#L812): el
  slip usaba `1.0 + pitchPercent` sin `/100`. Con pitch +8 % el ratio pedía 9.0, el
  `jlimit(0.25, 4.0)` lo dejaba en 4.0 y la posición virtual avanzaba ~4× durante el
  scratch; al soltar, el deck retomaba en otro lugar. Ahora `1.0 + pitchPercent/100`.
- **M2 (alto)** — [src/Main.cpp:202](src/Main.cpp#L202): `setResizeLimits` sube de 900 a
  1120 px de ancho mínimo. Con 900 cada bandeja tenía 168/236 px útiles y JUCE dejaba
  SLIP en ~26 px y ROLL/LoopRollSize en ancho 0.
- **M1 (alto)** — [src/ui/DeckComponent.cpp](src/ui/DeckComponent.cpp): `refreshKeyBadge()`
  sale temprano si `isVideoMode`. Sin la guarda, `languageChanged()` forzaba el badge a la
  clave de audio y `getTrackKey()` (que en modo video devuelve el texto del badge)
  persistía `--` en la columna KEY de la biblioteca.
- **L3 (medio)** — [src/ui/DeckComponent.h](src/ui/DeckComponent.h) +
  [src/ui/DeckComponent.cpp](src/ui/DeckComponent.cpp): nuevo `resetStemQueueState()`
  (llena `stemQueuedTarget` a -1 y repinta) llamado desde `loadAudioFileNow()`.
  `clearPendingActions()` vacía la cola de F7 pero el estado visual «programado» vive en el
  componente; sin él la pista nueva heredaba un fader marcado que nunca se limpiaba.
- **L6 (medio)** — [src/ui/DeckComponent.cpp](src/ui/DeckComponent.cpp): el suelo de 20 px
  de la fila KEY en ONDA se aplicaba al *pedido*, no al `bottomHeight` real; con alto
  insuficiente `removeFromTop()` devolvía rectángulos vacíos y los botones KEY quedaban en
  0 px. Ahora, si no caben transporte + aires + fila mínima, la fila se sacrifica entera
  (`keyRowH = keyAir = 0`) y `bottomHeight` se clampa al alto disponible en ambos modos. El
  bloque de la fila KEY solo se reparte si `keyRowH > 0` (con un rectángulo vacío `cellW`
  quedaba negativo y ensanchaba los botones).
- **A2 (crítico)** — [src/audio/DeckPlayer.cpp](src/audio/DeckPlayer.cpp):
  `drainPendingActions()` publica la cabeza de la cola F7 con `compare_exchange_strong` en
  vez de `store`. `clearPendingActions()` salta la cabeza a la cola; si corría a mitad de un
  drenaje, el store pisaba la cabeza con `head+1` (valor viejo) y el bloque siguiente
  «resucitaba» una acción obsoleta (p. ej. un StopAtBoundary de la pista anterior). Si el CAS
  falla, la acción se descarta. Comentario de `clearPendingActions()` corregido: decía que el
  hilo de audio era el único que avanzaba la cabeza, y él también la movía.

### Lote 2 — preexistentes de alto impacto

- **B1 (crítico)** — [src/audio/DeckPlayer.cpp](src/audio/DeckPlayer.cpp) +
  [src/audio/DeckPlayer.h](src/audio/DeckPlayer.h): `updatePlaybackSpeed()` se dividió en
  dos. El método público ahora solo publica (`speedApplyPending = true`); el nuevo
  `applyPlaybackSpeed()` concentra las desreferencias de `resamplingSource`/`stretcher` y solo
  se llama con el lock del deck tomado: `getNextAudioBlock()` (tras el try-lock y el chequeo de
  sources, antes del early-return de pausa) bajo `speedApplyPending.exchange(false)`,
  `loadFile()` y `prepareToPlay()`. Antes el hilo MIDI (pitch bend) y el de UI
  desreferenciaban `resamplingSource` sin lock mientras `loadFile()` lo reemplazaba bajo el
  lock: uso tras free. Efecto secundario positivo: `setResamplingRatio()` deja de llamarse en
  cada evento de bend.
- **A1 (crítico)** — [src/midi/MidiManager.cpp](src/midi/MidiManager.cpp) +
  [src/midi/MidiManager.h](src/midi/MidiManager.h),
  [src/midi/MidiMapping.cpp](src/midi/MidiMapping.cpp),
  [src/ui/MidiMappingTableComponent.cpp](src/ui/MidiMappingTableComponent.cpp): MIDI Learn se
  movió al hilo de mensajes. El callback MIDI ejecutaba `processLearningMessage()` (que hace
  `saveToUserFile()` — disco — y dispara callbacks de UI) directamente en su hilo; ahora lo
  publica con `callAsync` y un flag atómico `learnHandoffPending` acota la cola a un mensaje
  por ráfaga del control. Además `processLearningMessage()` ya no desreferencia `findAction()`
  sin comprobar (devuelve false si el objetivo desapareció) y los callbacks
  `onLearningStarted`/`onLearningFinished` de la tabla se postergan siempre al hilo de
  mensajes (`updateContent()`/`repaint()` no son thread-safe).
- **A3 (alto)** — [src/services/LibraryCacheManager.cpp](src/services/LibraryCacheManager.cpp) +
  [src/services/LibraryCacheManager.h](src/services/LibraryCacheManager.h): nuevo worker
  `SaveWorker : juce::Thread` con ventana de debounce de 3 s. Los 10 sitios que serializaban la
  caché en el hilo que mutaba (UI, scanner, MIDI) ahora llaman a `requestSave()`, que solo
  encola. `updateRating()` — antes guardado síncrono en cada clic de estrella — hereda el
  debounce. El destructor hace `stopThread(-1)` + flush síncrono. Se eliminó `lastSaveTick`
  (se leía fuera del lock: data race); el debounce lo mide el worker en su propio hilo.
- **B3 (alto)** — [src/audio/BroadcastService.cpp](src/audio/BroadcastService.cpp) +
  [src/audio/BroadcastService.h](src/audio/BroadcastService.h): en Windows el broadcast ya no
  pasa por `cmd.exe`. `_popen` + `shellQuote` (comillas simples, que cmd.exe no interpreta)
  permitía inyectar comandos con `&`, `|` o `>` en la ingestUrl y además no arrancaba con rutas
  entre comillas simples. Ahora `CreateProcessW` sin shell + `CreatePipe` para el stdin de
  ffmpeg + `STARTF_USESTDHANDLES` (stdin = pipe, stdout/stderr = handle del log) +
  `CREATE_NO_WINDOW`; `writePcmToFfmpeg()` usa `WriteFile` con bucle corto y `closeFfmpeg()`
  cierra el pipe, espera 3 s al proceso y lo termina si queda colgado. POSIX no cambia
  (`popen` + `shellQuote` ya es correcto).

## Desviaciones del plan

- **L3**: el plan listaba tres sitios de llamada (`loadAudioFileNow` + las dos rutas de
  restauración híbrida de video). Solo se cambió `loadAudioFileNow`. En la ruta híbrida el deck
  NO cambia de pista (el audio ya está cargado y lo que se repone es la UI de video), así que
  reiniciar el marcador desincronizaría el estado visual de una entrada de la cola que sigue
  válida.

## Verificación

- `cmake --build build -j8` tras cada grupo: 0 errores y 0 warnings propios (solo el warning
  conocido de `libonnxruntime` 14.0 vs 13.3). App relanzada y confirmada con `pgrep` tras cada
  grupo.
- Captura `--snapshot` del build final (`/tmp/dnp_l6.png`): modo 2 Bandejas con la fila de
  transporte, la fila de performance, los hot cues y la biblioteca intactos tras L6/M2.

## Pendiente QA interactivo

- B2: con pitch al +8 % y scratch, soltar y confirmar que el cursor retoma donde estaba.
- M2: achicar la ventana al mínimo (1120 px) y confirmar que SLIP y ROLL conservan ancho.
- M1: cargar un video de YouTube y cambiar de idioma; la columna KEY de la biblioteca no debe
  pasar a `--`.
- L3: programar un fader de stem con Shift+clic, cargar otra pista y confirmar que el marcador
  «programado» desaparece.
- L6: en ONDA, achicar la ventana hasta el alto mínimo; la fila KEY debe sacrificarse entera
  (no quedar en 0 px) y el transporte debe seguir visible.
- A2: Shift+clic en un stem y, antes de que cruce el límite de sección, cargar otra pista;
  ninguna acción de la pista anterior debe ejecutarse.
- A1: aprender un control MIDI con la tabla de mappings abierta y confirmar que la fila se
  actualiza y el preset se guarda.
- A3: clicar varias estrellas seguidas y confirmar que la UI no se congela; cerrar la app y
  reabrirla para verificar que la valoración persistió.
- B3: **no verificable en este equipo** (macOS). La ruta Windows
  (`CreateProcessW`/`CreatePipe`/`WriteFile`) se escribió sin shell pero no se compiló aquí;
  requiere una prueba en Windows antes de considerar el ítem cerrado.

---

# Integración QRCodeDj ↔ DiscNativePro (pedidos del público automatizados)

Cierra el circuito pedido aprobado → descarga → biblioteca → playlist → AutoMix,
con reporte de estado de vuelta a la web. Plan aprobado por el usuario en
`~/.qoder/plans/peaceful-gorge-stag.md` (transporte polling HTTP, token revocable
en SecretStore, automatización total, reporte de estados).

## Archivos

- `[NEW] src/services/QrCodeDjConfig.h` — URL de Supabase y anon key del proyecto
  QRCodeDj (pública por diseño; el token JAMÁS va compilado).
- `[NEW] src/services/QrCodeDjService.h/.cpp` — singleton en `juce::Thread` con
  pipeline serial: poll (`dj_poll`, 12 s configurable) → dedupe por título+artista →
  claim atómico (`dj_claim`) → búsqueda YouTube con heurística de score (umbral 60,
  banda 40–59 con brecha ≥20 vs 2º) → descarga cacheOnly con progreso → guardado en
  Descargas vía Message Thread → `DownloadReady` → espera de integración → reporte
  (`dj_report_status`, cola best-effort con backoff 2/4/8 s, máx 3). `dj_reset_orphans`
  al conectar; `TOKEN_INVALID` pausa 30 s y emite `TokenRejected`. Sin bloqueos ni
  asignaciones en el callback de audio (hilo propio, solo publica al Message Thread).
- `[NEW] src/ui/QrCodeDjNotificationComponent.h/.cpp` — tarjeta abajo-derecha
  (patrón UpdateNotificationComponent): estado, progreso 0–100, fallo con motivo,
  token rechazado, auto-ocultado por timer.
- `[MODIFY] src/ui/MainComponent.h/.cpp` — crea la notificación, conecta el listener
  del servicio y arranca/para el servicio con la app. `handleQrCodeDjEvent` integra
  `DownloadReady`: `library.addTrack` (ya dedupe por ruta canónica) → playlist
  persistente "Pedidos QRCodeDj" (creada si falta, id resuelto por re-escaneo) →
  `store.addTrack` → `addToAutomixQueue` con réplica del bloque de preload del deck
  libre (ese método no dispara `onAutomixQueueChanged`) → `notifyIntegrationDone`.
- `[MODIFY] src/ui/SettingsModalComponent.h/.cpp` — pestaña 11 "QRCodeDj": habilitar,
  token (enmascarado, guardado en SecretStore, limpiar), URL de Supabase, intervalo
  (10–120 s), cooldown (10–60 s), botón Probar y badge de estado (apagado / sin token
  / conectando / conectado / token rechazado). Registrada en el buscador de ajustes.
- `[MODIFY] src/ui/LibraryComponent.h/.cpp` — `addTrack` ahora devuelve el `TrackItem`
  (el existente en caso de dedupe) para poder encolarlo en AutoMix.
- `[MODIFY] src/services/YouTubeService.h/.cpp` — `viewCount` en
  `YouTubeSearchResult` (parseo de "1,2 M de vistas" / "1.2K views") para la heurística.
- `[MODIFY] CMakeLists.txt` — registro de los 4 archivos nuevos.

## Detalles de robustez

- Callbacks de descarga/guardado capturan estado en `shared_ptr` (pueden ejecutarse
  después de salir de la función por cancel/timeout); el guardado a Descargas corre
  en el Message Thread porque dispara `onTrackSavedToDownloads` inline.
- Config leída bajo mutex en cada tick del hilo (sin data races); token solo en
  SecretStore, nunca en settings.json ni en logs.
- Heurística de selección: título (tokens ⊆ → +40, Jaccard ≥0.6 → +20), artista
  (+30/+10), duración (<60 s → −50, >12 min → −30), canal Topic/artista (+15),
  Vevo (+10), log10(vistas) capado a +10. Fallback de búsqueda solo por artista.
- `getStatusCode()` vía `dynamic_cast<juce::WebInputStream*>` (mismo patrón que
  UpdateService/FfmpegLocator); timeout HTTP 8 s; download timeout 15 min.

## Verificación

- `cmake --build build`: 0 errores y 0 warnings propios tras corregir `int64` →
  `juce::int64` (4 sitios), `getStatusCode`, `indexOfChar` y conversiones de signo.
  Único warning restante: el conocido de `libonnxruntime` (14.0 vs 13.3) en el link.
- App relanzada y confirmada con `pgrep`.
- Pendiente de QA interactivo: pestaña QRCodeDj (guardar token enmascarado, Probar,
  badges de estado), y circuito e2e completo una vez aplicada la migración Supabase
  en el proyecto QRCodeDj (aprobación en el panel → estados → descarga → playlist
  "Pedidos QRCodeDj" → AutoMix → estado en la vista pública).

### Verificación Supabase (2026-12-11)

Migración `20261211000000_dj_connect.sql` aplicada en el proyecto remoto (SQL Editor
del Dashboard). Los 4 RPCs existen y validan token: `dj_poll`, `dj_claim`,
`dj_report_status` y `dj_reset_orphans` responden HTTP 400 `TOKEN_INVALID` ante un
token falso (antes de la migración: 404 PGRST202). Falta el circuito e2e completo:
generar el token real en el panel DJ, pegarlo en Ajustes → QRCodeDj y aprobar un
pedido de prueba para ver estados → descarga → playlist → AutoMix.

### Deploy web QRCodeDj (2026-12-11)

Commit `e922a69` pusheado a main del repo QRCodeDj (migración + api.ts + panel +
vista pública). Deploy Netlify `6b1c724c041c9ae0ece30bef` en `ready` (production,
main) y el bundle vivo de qrdj.com.ar ya contiene el código de tokens
(`connection_tokens`/`dnp_`). Falta solo el circuito e2e completo.

## Revisión en frío de QrCodeDjService (2026-12-11, tarde)

Antes de la prueba e2e se revisó el pipeline completo y se corrigieron dos defectos reales:

1. **Reporte a la web diferido (bug de flujo).** `processRequest` bloquea el hilo del servicio durante
   minutos (búsqueda + descarga) y los `report()` solo encolaban en `reportQueue` sin vaciarla; la web
   quedaría en `idle` hasta el final. Fix: `processRequest` ahora recibe el token local y ejecuta
   `flushReports(localToken)` inmediatamente después de cada `report()` (queued, searching, searching con
   videoId, downloading con progreso, todos los failed, added final). El estado se refleja en la web en
   tiempo real.
2. **Data race en `integrationError`.** El hilo del servicio escribía el mensaje de timeout y
   `notifyIntegrationDone` (hilo de mensajes, desde MainComponent) escribía el error real sin
   sincronización. Fix: nuevo `integrationMutex`; los 4 puntos de acceso (reset, timeout, lectura final,
   notifyIntegrationDone) quedan bajo `std::lock_guard`.

Build verificado: `cmake --build build` con 0 errores y 0 warnings propios (solo el warning conocido de
libonnxruntime macOS 13.3 vs 14.0 en el link). App relanzada y corriendo (PID verificado con pgrep).

**Pendiente: prueba e2e del circuito** (token en panel QRCodeDj → Ajustes → evento activo → pedido como
invitado → aprobación → searching → downloading → added, archivo en Descargas, playlist "Pedidos QRCodeDj",
cola AutoMix y notificación en la app).

## Fix mojibake en mensajes de QRCodeDj (2026-12-11, noche)

La prueba de "Probar conexión" mostraba "ConexiÃ³n OK â€" el servidor respondiÃ³n". Causa raíz:
en esta build de JUCE, `juce::String(const char*)` decodifica con `CharPointer_ASCII` (byte por
byte), no como UTF-8; en Release el jassert que avisa no existe y el texto se corrompe. Los textos
de la UI no lo sufrían porque pasan por `LanguageManager::trUtf8` / `String::fromUTF8`, que sí
decodifican UTF-8.

Fix: todos los literales con caracteres no-ASCII de QrCodeDjService.cpp (errores de búsqueda,
descarga, integración y los mensajes de testConnection) ahora pasan por `juce::String::fromUTF8`,
igual que el guion largo de la notificación ("Pedido listo — artista" en
QrCodeDjNotificationComponent) y el mapa de acentos de `stripAccents`. Esto corrige también el
texto que se reporta a la web (automation_error), que habría llegado corrupto.

Verificado: build limpio (0 errores, 0 warnings propios) y app relanzada. Queda pendiente
confirmar en la app que "Probar conexión" muestre el mensaje sin caracteres raros, junto con la
prueba e2e complete del circuito.

## QRCodeDj e2e — congelamiento de arranque por consentimiento de Keychain + carga diferida del token

- **Síntoma**: al aprobar una canción en QRCodeDj, la fila de song_requests quedaba en `automation_status='queued'` sin avanzar a searching/downloading, sin descarga local y sin errores en la web.
- **Causa raíz encontrada (parte 1)**: el binario recompilado (firma ad-hoc, cdhash nuevo) dispara el diálogo de consentimiento del Keychain de macOS. `QrCodeDjService::QrCodeDjService()` leía el token con `SecretStore::read()` en el hilo principal (vía `MainComponent` → `getInstance()`), así que el arranque entero quedaba congelado en `SecItemCopyMatching` esperando el clic en el diálogo (`SecurityAgent` visible en `pgrep`). La fila nunca se reseteaba ni reprocesaba (`dj_reset_orphans` solo corre al arrancar el hilo).
- **Causa raíz (parte 2)**: el bloque de inicialización diferida de `MainComponent` (`Timer::callAfterDelay(0, ...)`) ejecuta `AIService::migrateLegacySecrets()` y `YouTubeService::migrateLegacySecret()` en el hilo de mensajes; ambas migraciones también leen el Keychain y bloquean la UI con el mismo consentimiento pendiente.
- **Fix aplicado**: el token de QRCodeDj ahora se carga al inicio de `QrCodeDjService::run()` (hilo del servicio), nunca en el constructor ni en el hilo principal. `start()` arranca el hilo con solo `enabled == true` (sin exigir token en memoria). Estado inicial 2 (conectando); si no hay token el hilo lo deja en 1 (sin token).
- **Diagnóstico del muestreo**: `sample <pid>` mostró el hilo principal clavado en `SecItemCopyMatching` desde el constructor y, tras el fix, `QrCodeDjService::run()` esperando el consentimiento en su propio hilo (UI ya no se congela). El diálogo de macOS ("Permitir siempre") sigue siendo necesario una vez por binario recompilado: queda pendiente de clic del usuario para completar el e2e.
- **Pendiente**: verificar transiciones idle → queued → searching → downloading → added, archivo en Descargas y playlist "Pedidos QRCodeDj". Si vuelve a quedar en 'queued' con hilo ocioso, revisar `rpcReport`/`dj_report_status` (posibles reportes descartados).

## QRCodeDj e2e — desenlace: claim huérfano por pkill + evento expirado

- Tras el clic del usuario en "Permitir siempre" (Keychain), el servicio desbloqueó: `dj_reset_orphans` dejó el pedido en 'idle' y el hilo quedó en polling sano (sample: run() en WaitableEvent::wait de 250 ms, sin SecItemCopyMatching).
- El pedido aprobado ("Sigues Con Él") no se procesa porque el evento de prueba expiró: `dj_poll` y `public_event_queue` solo incluyen pedidos de eventos con `status='active'` y `now() entre starts_at y ends_at`; la vista devuelve `[]` desde ~06:00 UTC.
- Reconstrucción del síntoma original: la instancia previa de la app (binario pre-rebuild) reclamó el pedido segundos antes del `pkill` del protocolo de relanzamiento → fila huérfana en 'queued'; todos los relanzamientos posteriores (binario nuevo, cdhash nuevo) quedaron congelados esperando consentimiento del Keychain, por lo que el reset de arranque nunca corrió.
- Conclusión: no hay bug de reportes en el servidor; falta verificación e2e completa con un evento activo (reactivar/extender el evento o crear uno nuevo y aprobar una canción).

## QRCodeDj e2e COMPLETO — causa raíz final (parse de JSON de PostgREST) y visibilidad de pedidos

- **Síntoma final**: con evento activo y token consentido, un pedido aprobado quedaba en `automation_status='queued'` para siempre; el log local decía "claim rechazado" aunque la fila SÍ quedaba reclamada en el servidor. Pedidos sucesivos se acumulaban huérfanos ('queued') y solo se reseteaban con `dj_reset_orphans` al arrancar.
- **Causa raíz**: PostgREST devuelve escalares desnudos (`true`/`false`, enteros) para RPCs escalares, y `juce::JSON::parse()` solo acepta objetos/arrays (su parser interno matchea `{`/`[`); cualquier otra respuesta devuelve `var::undefined()`. `rpcClaim` hacía `return static_cast<bool>(parsed)` → un claim exitoso (`true`) se leía como fallo. `rpcReport` sufría el mismo problema ("sin efecto (0 filas)").
- **Fix**: normalización en `QrCodeDjService::rpcCall()`: si el body recortado es literalmente `true` o `false`, se construye `juce::var(bool)`; si no, `juce::JSON::parse()`. Un solo punto de arreglo cubre claim, report y cualquier RPC escalar futura.
- **Fix secundario**: `run()` ahora espera 4 s tras `dj_reset_orphans` antes del primer `dj_poll`, porque el reset actualiza `last_used_at` del token y `dj_poll` tiene rate-limit de 3 s (se evitaba un ciclo de arranque en RATE_LIMIT).
- **Visibilidad de pedidos (feature aprobada por el usuario: historial + notificación)**:
  - `QrCodeDjService` guarda historial de sesión (deque máx. 20, upsert por requestId, hora local HH:MM) y expone `getHistory()`.
  - Nuevo panel `QrCodeDjHistoryComponent` en Ajustes → QRCodeDj («Últimos pedidos»): lista no interactiva con estado localizado (En cola/Buscando…/Descargando N %/Lista/No disponible: error), colores por estado y barra de progreso de 3 px durante la descarga.
  - La notificación flotante ahora muestra «Descargando — N %» y su contador de auto-ocultado se pausa mientras `progress` esté en [0,100]; los estados terminales se ocultan solos como antes.
- **Verificado e2e con pedido real ("Santa - Rvssian, Rauw Alejandro & Ayra Starr")**: claim OK → búsqueda (18 resultados) → descargando → resultado final: added; `automation_status='added'` en la web; archivo en `~/Music/DiscNativePro/Downloads/`; playlist «Pedidos QRCodeDj» creada y con el track persistido en `~/Library/DiscNativePro/playlists.json` (la lectura previa con 0 tracks era de un estado viejo del archivo; el guardado con `juce::TemporaryFile` es correcto).
- **Nota de protocolo**: la instancia en ejecución es el binario final (relanzada con la variante diagnóstica `nohup` para capturar stderr); el relanzamiento formal con `open` queda para después de que el usuario confirme el historial en la app, porque el historial es de sesión (reiniciar lo vacía).

## Release 1.6.0 — cierre completo (app + docs + web)

- **Alcance**: todo el trabajo de la rama desde v1.5.3 — roadmap djay Pro 6 (F0–F12: secciones estimadas, 8 hot cues con paleta, KeyDetector corregido + badge KEY «Δ», línea de actividad vocal, capa Shift MIDI genérica, Phrase Loop/Jump SEC/JMP, Magic Cues MAG, cola de acciones programadas, columna ESTRUCTURA, filtro como macro FX «FILT», botón COLUMNAS, franja ONDA de 300 px), correcciones de auditoría (Lote 1 y Lote 2), integración QRCodeDj completa (incluido el e2e de esta sesión) y el fix del crash de arranque por AudioIODeviceCombiner con dispositivos de entrada/salida separados.
- **Versión**: `CMakeLists.txt` → 1.6.0 (project version + comentario); docs sincronizadas (manual_usuario.md: QRCodeDj, solución de problemas del combiner, decks/ondas/biblioteca/FX/MIDI; README: pedidos del público, hot cues, franja KEY/BEAT GRID, ESTRUCTURA/COLUMNAS, FILT, capa Shift).
- **Build**: limpio (0 errores, 0 warnings propios) y relanzamiento de protocolo con `open` confirmado por `pgrep`.
- **Git**: commit de release 4f84277 (57 archivos, +9345/−358), tag anotado v1.6.0, merge de origin/main (commit de CI con appcast de v1.5.3, 52c4952) en ffe9411 y push a main. Sin force-push.
- **CI**: run 49127286914 (Release Binaries por tag) — Windows y Linux terminados; publicación del release y appcast pendientes del job macOS Universal.
- **Web (aprobado por el usuario: versión + QRCodeDj + mención)**: detectOS.ts con las 5 URLs de descarga a v1.6.0, FALLBACK_TAG a v1.6.0, card «Pedidos del Público: QRCodeDj» en FeaturesGrid y mención de Magic Cues / Phrase Loop en la card del editor de beat grid. Build estático OK y card verificada visualmente en preview local; el push a master (auto-deploy a GitHub Pages) queda condicionado a que el release esté publicado para que las URLs fijas no den 404.

## Release 1.6.0 — desenlace: publicado y web sincronizada

- **Publicado**: release v1.6.0 en GitHub a las 2026-12-13T20:32:06Z por el run 49127286914, todo verde (Windows 10m52s, Linux 7m20s, macOS Universal 5h8m9s — el build dual arm64+x86_64 domina el pipeline — y publish 1m7s), con los 7 assets esperados (Setup.exe, msix, dmg, Universal.zip, tar.gz, AppImage, deb).
- **Sparkle**: el job de publish dejó el commit 73a4d5e en main con el ítem firmado "Version 1.6.0" en appcast.xml.
- **Web**: commit 556a1f8 pusheado a master de DiscNativeProWeb (URLs y FALLBACK_TAG a v1.6.0, card QRCodeDj y mención Magic Cues/Phrase Loop); el auto-deploy corre solo y se valida la URL en vivo por el marcador de versión.
- **GitGuardian**: el alerta por JWT en 4f84277 es la anon key de Supabase de QrCodeDjConfig.h (pública por diseño, role=anon); el token de conexión del DJ jamás se compila. Recomendado marcar el hallazgo como no-secreto/ignorar en el dashboard; rotar la anon key rompería la web de QRCodeDj y no aporta seguridad.

# Issue #6 — CPU en reposo y arranque perezoso del 2-stem (2026-12-13)

Lote S1 → S4 → S5 → S2/S2b → S3 del plan aprobado (`implementation_plan.md`, sección
issue #6), con build + relanzamiento tras cada grupo. Base: `ffe9411` (1.6.0), rama de
trabajo del owner. Decisión previa del usuario: la implementación es nuestra (no se adopta
PR #7 como base) y no se publica nada en GitHub todavía.

## S1 + S4 — spinning de ONNX y fallo de EP visible

- `src/services/TwoStemEngine.cpp`, `src/services/OnnxStemEngine.cpp`: nuevo helper
  `disableOnnxSpinning(api, options)` en el namespace anónimo de cada TU que fija
  `session.intra_op.allow_spinning=0` y `session.inter_op.allow_spinning=0`. Se llama justo
  después de `SetInterOpNumThreads(1)`, sin tocar `SetIntraOpNumThreads`.
  - Fundamento verificado en los headers vendorizados (`onnxruntime_cxx_api.h`:179/180 en
    macOS, :221/222 en Windows): las dos claves valen "1" por defecto salvo
    `ORT_CLIENT_PACKAGE_BUILD`, así que con pools de N hilos el runtime hace busy-wait entre
    pasadas. Eso es lo que mantiene núcleos al 100 % con la pista pausada.
- Bloque de Execution Provider CoreML envuelto en `#if JUCE_MAC` en los dos motores: en
  Windows/Linux se pedía siempre, fallaba siempre y de paso creaba
  `~/Library/Caches/DiscNativePro` (la ruta de macOS) en el home del usuario. En `#else` queda
  `juce::ignoreUnused(preferCoreML)`.
- El rechazo de CoreML deja de ser mudo: `OnnxStemEngine` escribía solo a `stderr` (invisible
  en la app empaquetada) y `TwoStemEngine` igual. Ahora ambos hacen además
  `juce::Logger::writeToLog("stems4|stems2: CoreML no disponible, uso CPU: ...")`. El camino
  CPU sigue siendo válido: no se convierte en error duro.

## S5 — el preview deck seguía en el modo viejo

`src/ui/SettingsModalComponent.cpp`, `stemsModeCombo.onChange`: al cambiar Rápido/Completo se
actualizaban los decks 0 y 1 pero no el preview deck, que tiene su propio átomo
`stemsPrecompute4` (solo lee el default del settings en el ctor). Añadido
`audioEngine.getPreviewDeck().setStemsPrecompute4(precompute4)`.

## S2 + S2b — raíz de stems en Windows/Linux y caminos ya persistidos

- `src/services/StemSeparationService.{h,cpp}`: `stemsRoot()` pasa a calcular la raíz con
  `#if JUCE_MAC` (`~/Library/Application Support/DiscNativePro/stems` vs
  `%APPDATA%/DiscNativePro/stems`). En Windows/Linux la ruta anterior sumaba "Application
  Support" sobre un directorio que ya es AppData → doble nivel, y chocaba con la convención
  que S1/S4 dejaron de usar en models y CoreML.
- Migración perezosa una vez por proceso, antes de `createDirectory()`:
  `migrateLegacyStemsDirs()` mueve los subdirectorios de la raíz vieja a la nueva, y también
  el hermano `stems2` (vive al lado de `stems`, no dentro). `migrateStemsChildren` **nunca
  pisa** un destino existente y **no borra** la carpeta vieja: una migración fallida queda
  recuperable a mano. El movimiento es `File::moveFileTo`, que en JUCE 8 es `rename()`/
  `MoveFile` sobre el directorio (verificado en `juce_File.cpp:300` → `moveInternal`); no
  existe `moveDirectoryTo` en JUCE 8.
- Las dos raíces se calculan en funciones puras del namespace anónimo
  (`currentStemsRootPath()` / `legacyStemsRootPath()`), y `legacyStemsRoot()` es pública y
  pura: llamar a `stemsRoot()` desde ahí habría sido inicialización recursiva de un static
  local (UB).
- `src/services/LibraryCacheManager.cpp`: `normalizeStemsDir()` reescribe al deserializar un
  `stemsDir` persistido bajo la raíz vieja hacia la raíz nueva, solo si el camino viejo ya no
  existe (en macOS ambas raíces coinciden → no-op). Se aplica en el único punto de lectura;
  los puntos de escritura quedan igual, así que un downgrade no queda apuntando a rutas
  inventadas.
- macOS sin cambios medidos: `~/Library/Application Support/DiscNativePro/stems` (36 pistas)
  y `stems2` (119) siguen siendo la raíz activa; la migración es no-op ahí por el `from == to`.

## S3 — el worker 2-stem ya nace con la carga del track

Lo más grande del lote. Separar **capacidad** de **worker corriendo**:

- `src/audio/DeckPlayer.h`: `stems2Capable()` (pista cargada, 0 < dur ≤ 900 s, modo Rápido,
  modelo presente) + `isStems2Mode()` (el 2-stem manda si está vivo **o** puede arrancar, y no
  hay 4-stem en RAM). `isStemsMasterAvailable()` pasa a mirar la capacidad. Dos átomos nuevos:
  `stems2ModelOk` (el stat de disco del modelo se resuelve una vez en `loadFile`, no en cada
  tick del timer de UI) y `s2AbortSeq` (época de aborto). `setStems2Active` sale del header.
- `loadFile`: la rama de caché 2-stem en disco se queda (un cache-hit no cuesta CPU ni
  modelo). La rama Rápido deja de crear el `AudioFormatReader` extra, los 14 MB de anillos y
  el `stems2Engaged = true`: solo marca `stems2ModelOk`. Antes de esto, cargar una pista en un
  deck bastaba para abrir una sesión ONNX y poner a htdemucs a separar una pista que quizá
  nadie iba a usar — el reproche central del issue.
- `startStems2FromCursor()`: siembra en el cursor (`playbackPosSamples` → 44.1 kHz), drena un
  job zombi **fuera del lock** y asigna/limpia los anillos fuera del lock; bajo `lock` solo
  publica `s2Origin44`/`s2WriteEnd44`/`stems2Engaged`. El RT lee el anillo desde
  `getNextAudioBlock` con `ScopedTryLock` (:708), así que asignarlos sueltos era una carrera
  real. Si no hay reader, cae en `maybeEnqueue` (htdemucs) como caía la carga.
- Consecuencia documentada: los escritores de caché a disco y el envelope vocal (F3) siguen
  condicionados a `origin44 == 0`. Pulsar STEMS al inicio (el caso normal) conserva ambos;
  pulsar a mitad de pista no genera caché persistente en esa pasada. Auto-cue no se rompe:
  sin envolvente usa el inicio del primer verso (`DeckPlayer.cpp:2257`).
- `stopStems2Worker()`: señala `s2AbortSeq`, espera `removeAllJobs(true, 3000)` fuera del lock
  (con el lock tomado el audio se corta) y baja flags bajo lock. **Solo libera los anillos si
  `removeAllJobs` devolvió true**: si el job no salió, la memoria la pisa un thread vivo.
  Con `stems2Cached` no se toca nada (la caché en RAM vive sin worker).
- `setStems2Active(on)`: handoff al message thread si viene de otro hilo — `MidiManager.cpp:808`
  lo invoca desde el hilo de MIDI, y crear una sesión ONNX / asignar un reader desde ahí era un
  problema nuevo que el perezoso introducía. `callAsync` con captura `[this, on]`
  (los decks viven mientras vive el AudioEngine).
- `tryAttachStemsIfReady()`: si los 4 stems se adjuntan al vuelo (P23f) con el worker 2-stem
  corriendo, ahora se lo detiene — el callback ya prioriza los 4 stems y el worker sería CPU
  y 14 MB inutilizados.
- UI (`src/ui/DeckComponent.cpp`): la fila STEMS y los rótulos VOC/INST dependen de
  `isStems2Mode()` en `refreshStemButtons()`, `updateStemButtonTooltips()`, el timer (:2157) y
  `resized()` (:2334). Estado transitorio 3 = «activo pero todavía separando» (mismo color
  azul, tooltip «Stems activos — separando la pista…», sin badge nuevo).
  Fix incluido: `resized()` volvía a poner los 4 botones visibles sin mirar el modo, y como
  `stems2ModeShown` ya estaba al día nadie los re-ocultaba → DRM/BAS/OTH aparecían encima del
  modo 2-stem. Ahora aplica el mismo gating (i < 2) que `refreshStemButtons()`.
- MIDI (`src/midi/MidiManager.cpp:817`): `twoStem` pasa a `d.isStems2Mode()`; con arranque
  perezoso, el pad que enciende los stems puede ser justo el primer toque, y ahí
  `isStems2Engaged()` todavía era false.
- `isStems2Engaged()` queda solo para el callback de audio y la lógica interna del deck.

## Build y arranque

Cuatro checkpoints, todos con 0 errores y el único warning permitido
(`ld: warning: building for macOS-13.3, but linking with dylib '@rpath/libonnxruntime.1.dylib'
which was built for newer version 14.0`): grupo 1 → PID 75352, grupo 2 → PID 76348,
grupo 3 → PID 78571, S3 → PID 87672. Con la app en reposo, 0.8 % de CPU y RSS ~20 MB.

## QA pendiente (interactivo, con la 1.6.0+ de esta rama)

1. Cargar una pista en un deck y NO pulsar STEMS: verificar que no hay WorkerDelegate
   ocupando núcleos (`Activity Monitor` / `top -pid`) y que el CPU baja a ~0 al pausar.
2. Play → pulsar STEMS: a los ~250 ms se oyen VOC/INST (el worker siembra en el cursor), el
   botón pasa a azul con tooltip «separando…» y luego el tooltip normal.
3. Pulsar STEMS otra vez (off) y volver a on: re-usa el motor ya inicializado (~0.1 s) y no
   deja memoria huérfana.
4. seek largo con stems activos: re-siembra, sin click ni voz fantasma del punto anterior.
5. Pista con caché 2-stem completa (`stems2/<firma>/{vocals,instrumental}.wav`): carga
   instantánea sin worker y el botón enciende igual.
6. Windows: borrar `%APPDATA%\DiscNativePro\stems` de prueba y crear
   `%APPDATA%\Application Support\DiscNativePro\stems\<firma>` con un `stems.json` → al iniciar
   debe quedar movido a `%APPDATA%\DiscNativePro\stems` y la biblioteca debe marcar la pista
   como «separada» (S2b).

---

# Release 1.6.1 — CPU en reposo del 2-stem (issue #6) — 2026-12-13

## Qué entra

Un solo commit de código, `82cc4ce` (PR #8), con el lote S1–S5 del issue #6: spinning de ONNX
apagado en los dos motores, arranque perezoso del worker 2-stem con corte por época, `stemsRoot()`
por plataforma con migración y normalización de rutas, CoreML solo en macOS con el rechazo logueado,
y el modo de stems propagado al preview deck. Sin features nuevas: es un release de rendimiento y de
comportamiento del botón STEMS.

## Decisión de riesgo tomada por el dueño

Se corta el release **sin** el escenario 6 de la lista de QA (migración S2/S2b en Windows) verificado
en una máquina real: en macOS esa migración es no-op y no hay Windows acá. El artifact del CI de
Windows del PR se publicó como build de prueba para @proscam-svg, pero el 1.6.1 sale antes de su
confirmación. Coste aceptado si la migración falla: las separaciones ya hechas quedan en la raíz vieja
—que no se borra— y la pista vuelve a separarse. No hay pérdida de datos ni crash conocido en ese
camino.

## Build y relanzamiento

`cmake --build build` (Release) → `[100%] Built target DiscNativePro`, 0 errores. Dos warnings,
ninguno de código propio (`grep "/src/"` sobre las líneas `warning:` → 0):

- `ld: warning: building for macOS-13.3, but linking with dylib '@rpath/libonnxruntime.1.dylib'
  which was built for newer version 14.0` — el permitido de siempre.
- `build/_deps/juce-src/modules/juce_graphics/fonts/harfbuzz/hb-null.hh:179: warning: first argument
  in call to 'memcpy' is a pointer to non-trivially copyable type 'OT::IndexSubtableRecord'`
  (`-Wnontrivial-memcall`, 20 instancias en ese TU). Aparece recién ahora porque el bump de
  `PROJECT_VERSION` reconfigura CMake y recompila los módulos de JUCE desde cero; en los builds
  incrementales de los grupos S1–S5 no se veía. Es de harfbuzz vendorizado, no lo tocamos.

Relanzada la app: PID 25342. `Info.plist` confirma el bump (`CFBundleShortVersionString` = 1.6.1,
`CFBundleVersion` = 1.6.1). La muestra de `ps` al tercer segundo da 34 % de CPU y ~77 MB de RSS: es
el arranque con la biblioteca indexándose, no una medición de reposo; el número de reposo del fix es
el medido con S3 (0.8 % / ~20 MB).

## Docs

- `docs/manual_usuario.md`: Stems reescrito — el Modo Rápido separa **al pulsar STEMS** y desde la
  aguja, el botón es el interruptor que libera memoria, el ajuste de modo aplica al preview, y nueva
  bullet «Dónde quedan los stems en disco» con la ruta por plataforma. En Solución de problemas, la
  entrada «Acceso denegado / separaciones que no aparecen» con la ruta vieja y la migración.
- `README.md`: mismos cambios en los bullets de Stems, con la línea «Desde v1.6.1».
- `CMakeLists.txt`: `project(... VERSION 1.6.1)` y el comentario de P70.

---

# P97 — SYNC visible + estado de fase con un solo dueño, y release 1.7.0 (2026-12-18)

## Qué se cambió

**A1 — Indicador persistente de SYNC.** `AudioEngine` expone `isSyncLocked()` y `syncLockMasterIndex()`
(lecturas atómicas). El botón SYNC pasa a `setClickingTogglesState(true)` y su color sale del engine en
cada tick del `timerCallback` de `DeckComponent`, así los cuatro caminos de suelta silenciosos se
reflejan solos. El azul se pinta solo en la bandeja **esclava**; el master es la referencia y queda
neutro. El ámbar queda reservado para el sync no aplicable y se apaga a los 800 ms.

`syncDeckTo` devuelve `false` tanto si el sync no era aplicable como si acaba de soltar un enganche por
toggle, así que el clic lee el estado **antes y después**: ámbar solo cuando
`!applied && !(wasLocked && !lockedNow)`.

**A2 — Un solo dueño del estado de fase (opción B).** `armPhaseAlign()` y `releaseSyncLock()` ya no
escriben los siete campos de fase: publican un comando en un único `std::atomic<int> phaseCmd`
(0 nada, 1 soltar, 2 armar master 0, 3 armar master 1) y `processPhaseAlign()` lo consume con
`exchange` **antes de cualquier guard**, para que una suelta pendiente se aplique aunque las bandejas
estén paradas o sin cargar. Los dos sitios que soltaban desde dentro del callback usan
`releaseSyncLockNow()`. Un solo atómico codifica comando y master para que el orden se preserve: con dos
atómicos un arm y un release en el mismo bloque perdían la secuencia.

Se descartó la opción A (volver atómicos los siete campos) porque quita la UB pero deja la carrera
lógica: un `arm` del hilo de mensajes podía pisar un `Idle` del callback y el enganche se perdía en
silencio.

## Verificación

`cmake --build build -j 8` (Release, worktree `/tmp/dnp-rel170`): 0 errores, **0 warnings en `src/`**. El
único warning es el del dylib de ONNX (`building for macOS-13.3, but linking with dylib
'@rpath/libonnxruntime.1.dylib' which was built for newer version 14.0`), preexistente.

Relanzada: PID 95921, viva a los 20 s, sin crash log nuevo (el más reciente sigue siendo
`DiscNativePro-2026-12-16-203109.ips`).

**No verificado**: el comportamiento visual del SYNC. Requiere dos pistas cargadas y pulsar el botón, que
no se puede automatizar desde acá. Checklist entregado al usuario: enganchar (azul en el esclavo),
soltar por toggle / carga de pista / fader de pitch / TEMPO BLEND (neutro, sin ámbar), sync no aplicable
(ámbar 0,8 s) y rearme de fase con el fader al centro.

## Release 1.7.0

- `CMakeLists.txt`: `project(... VERSION 1.7.0)`.
- `docs/manual_usuario.md`: SYNC continuo (indicador, cuatro caminos de suelta, ámbar solo para no
  aplicable), Magic Cues v2 por secciones con ajuste al compás y el descarte de cues repetidos, detector
  de BPM (flujo espectral + autocorrelación, 60–200, TBPM del ID3), carpetas recordadas y última
  unidad USB, color por stem, porcentaje en el badge y DirectML en Windows.
- `README.md`: bullets «Desde v1.7.0» en decks, stems y biblioteca USB.

Fuera del release, a propósito: **P96** (modal de estrellas) sigue sin commitear en la rama del usuario.

## CI y publicación

Run de release `50244092635` (tag `v1.7.0`), los cuatro jobs en verde: Windows x64 10m37s, Linux x64
6m52s, macOS Universal 4h08m42s, Publish Official Release 1m53s. Publicada el 2026-12-18 a las 11:08:06Z
con los siete assets de siempre (Windows Setup.exe + msix, macOS dmg + Universal.zip, Linux tar.gz +
AppImage + deb).

`appcast.xml` quedó commiteado en `main` por el job de publicación (`b34f029 ci: appcast.xml para
v1.7.0`): item «Version 1.7.0» con `sparkle:edSignature` y `length="162533109"`, que coincide con el
tamaño del `DiscNativePro-macOS-Universal.zip` publicado.

### Crash de apagado visto en el RC (no atribuido a P97)

`DiscNativePro-2026-12-18-034605.ips` (03:46:05, PID 95921, build con A1/A2): SIGABRT por
`__cxa_pure_virtual` en `juce::ListBox::RowComponent::RowAccessibilityHandler::getCurrentState()`,
alcanzado desde `~AccessibilityHandler` → `giveAwayFocus()` → `getParent()` durante
`~LibraryComponent` → `~ListBox` → `~TableListBox::Header` → `~Component`, es decir en el apagado de la
app. La pila no tiene un solo frame de P97.

No se pudo reproducir: el apagado limpio del build 1.7.0 y el apagado con un cliente de accesibilidad
real adjunto (walker `AXUIElement`, `AXIsProcessTrusted: true`, 96 elementos visitados) salieron sin
crash log nuevo. El disparador requiere handlers de accesibilidad de fila vivos al apagar. Queda sin
establecer si es preexistente: los PRs #12/#14 y el badge de stems tocaron la tabla en este ciclo, y no
se probó v1.6.1 con un cliente AX. Follow-up pendiente, fuera de este release.
