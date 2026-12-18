# DiscNativePro

**DiscNativePro** es una aplicación de DJ nativa de alto rendimiento para **macOS**, **Windows** y **Linux**, construida en **C++20** y **JUCE 8**. Diseñada con una arquitectura de audio de latencia ultrabaja, interfaz oscura profesional inspirada en el estándar de la industria (estilo Pioneer Rekordbox / djay Pro) e integración nativa de streaming y mezcla de video de YouTube.

---

## Características Principales

- **Arquitectura de Doble Bandeja (Dual Deck)**:
  - Formas de onda duales de alto refresco: visualización en tiempo real desplazable (*scrolling waveform*) y vista general de pista (*overview waveform*).
  - Jog wheels interactivos con simulación de vinilo, scratch y pitch bend.
  - Detección precisa de BPM y beat grid en tiempo real.
  - Hot Cues, loops automáticos cuantizados y sincronización inteligente (Sync).
  - Desde **v1.7.0**: **SYNC continuo** —la bandeja enganchada sigue al master en tempo y fase aunque el master cambie de tempo, con indicador azul persistente en el esclavo y suelta por toggle, carga de pista, fader de pitch o TEMPO BLEND— y **Magic Cues v2** por secciones (intro, primera voz, buildup, drop, estribillo, puente, outro y dos puntos de salida), con cada cue ajustado al compás más cercano. El detector de BPM pasó a flujo espectral + autocorrelación (60–200 BPM, con el frame TBPM del ID3 cuando existe).
  - Desde **v1.6.0**: **8 hot cues con color por pista**, **Magic Cues** (preset automático de cues desde la estructura de la pista), **Phrase Loop/Jump** («SEC» / «JMP») sobre **secciones estimadas** (intro, verso, drop, outro…), badge KEY con la tonalidad del tramo («Δ» cuando difiere de la clave dominante) y cola de **acciones programadas**: Cmd/Ctrl+clic en una sección para saltar, Shift+clic en un stem para cambiarlo en el borde de sección y Shift+clic en PLAY para el relevo entre decks.
  - Región de loop marcada en la onda central y el overview; pitch bend momentáneo (+/−) mientras se mantiene apretado; rango de pitch por defecto ±10 %.
  - **Modo Ondas** (waves de precisión): dos formas de onda panorámicas conmutables desde la barra superior, con beat grid real por pista y numeración `compás.beat`, zoom compartido con la rueda, arrastre relativo que no salta la aguja y medidor de fase entre bandejas. Desde **v1.6.0** la franja del deck es más alta para que la fila **KEY / BEAT GRID** quede siempre legible.
  - **Sampler de 8 pads** con loop por pad **sincronizado al beat grid de su bandeja** (pads 1–4 → Deck 1, 5–8 → Deck 2) y repetición elegible cada 1/2, 1, 2 o 4 beats.

- **Motor de Audio de Grado Profesional**:
  - Ecualizador de 3 bandas (High, Mid, Low) con respuesta suave y curvas Kill.
  - Filtros dedicados bipolar (Low-Pass / High-Pass) por canal; desde **v1.6.0** el filtro puede enlazarse como **macro de efectos** en cada slot FX (botón «FILT» con profundidad).
  - Faders de volumen de canal y crossfader central con curvas configurables (Smooth / Scratch).
  - Monitoreo independiente de auriculares (*Cue/Phones*) con balance Master/Cue.
  - Grabación en vivo sin pérdidas (*Lossless Audio Recorder*).
  - Drivers de baja latencia nativos: **CoreAudio** en macOS y **WASAPI / ASIO** en Windows.

- **Stems (separación de pistas con IA local)**:
  - **Modo Rápido (2 stems)**: voz e instrumental separados al vuelo **desde que pulsás STEMS** (no al cargar la pista), arrancando en la posición de la aguja, con caché por archivo.
  - **Modo Completo (4 stems)**: VOC/DRM/BAS/OTH precalculados en background, con encolado de carpetas enteras y precálculo de biblioteca.
  - Botón ON/OFF por stem y uno general; estado visible en la biblioteca y en Ajustes.
  - Desde **v1.6.1**: apagar STEMS corta la separación y libera su memoria, y los dos motores de ONNX Runtime corren sin *spinning* de hilos — una pista cargada y en pausa deja de consumir medio núcleo y ~170 MB por bandeja. En Windows y Linux la caché de stems se reubicó a `%APPDATA%\DiscNativePro\` y `~/.config/DiscNativePro/`, con migración automática de lo ya separado.
  - Desde **v1.7.0**: el Modo Rápido usa **DirectML (GPU) en Windows**, con fallback a CPU y el estado anotado en un fichero junto al ejecutable; los botones de stem tienen **color por stem** y el badge de la tabla y de la cola Automix muestra el **porcentaje de separación** mientras procesa.
  - Desde **v1.5.0**, todos los instaladores y paquetes oficiales incluyen **ambos modelos**: 2-stem (33 MB) y 4-stem (171 MB). Los dos modos funcionan **sin internet**; el Completo requiere precalcular cada pista. Las descargas de **Ajustes → General → Stems** quedan como recuperación para instalaciones incompletas o builds propias.

- **Integración de Video DJ con YouTube**:
  - Buscador público de alta velocidad (0.2 ms) con miniaturas panorámicas 16:9 y soporte para YouTube API v3.
  - Carga directa de canciones y sets a las bandejas mediante drag & drop o botones dedicados.
  - Reproductores nativos embebidos acelerados por hardware (**WebKit** en macOS y **Microsoft Edge WebView2** en Windows) con sincronización de audio, fader de volumen y mezcla de video con el crossfader central.
  - **Modo video híbrido**: la imagen del navegador va muda y el audio entra por la bandeja, así que CUE, preescucha, faders, hotcues y loops siguen funcionando sobre el video; la imagen se re-sincroniza sola si se desfasa. Desde **v1.5.1** el traspaso video→mixer es de **una sola fuente**: el video se silencia antes de que suene la bandeja, sin audio duplicado ni eco al terminar la descarga.
  - Flujo **sin mouse**: al entrar a YouTube el buscador toma el foco y la perilla de la controladora busca, recorre los resultados y carga en la bandeja elegida.

- **Pedidos del público (QRCodeDj)**:
  - Desde **v1.6.0**, los invitados del evento piden canciones desde la web de QRCodeDj y la app las procesa sola: reclama el pedido, busca en YouTube, descarga el audio y lo deja en **Biblioteca → Descargas**, en la playlist **"Pedidos QRCodeDj"** y en la **cola de Automix**.
  - Notificación flotante con **"Descargando N %"** y panel **"Últimos pedidos"** con historial de la sesión; cada estado se reporta de vuelta a la web. Se configura en **Ajustes → QRCodeDj** con el token del evento (guardado en el llavero del sistema).

- **Biblioteca y Gestión de Archivos**:
  - Árbol jerárquico de carpetas con navegación de subdirectorios del sistema de archivos.
  - Soporte de metadatos, duración, BPM y tonalidad musical en notación Camelot.
  - Desde **v1.5.2**, al terminar el análisis de una bandeja, el BPM base se actualiza también en la biblioteca y en la cola Automix, sin guardar los cambios de pitch como BPM original.
  - Editor de BPM / beat grid por clic derecho, con audición por preview sin necesidad de cargar la pista a una bandeja.
  - Ordenamiento por cualquier columna (texto natural, BPM/duración numéricos, KEY en Camelot) y **valoración por estrellas** (0–5) guardada por archivo. Desde **v1.6.0**, columna **ESTRUCTURA** (firma de secciones con icono de color, análisis en segundo plano) y selector **«COLUMNAS»** para mostrar u ocultar columnas.
  - **Biblioteca USB**: árbol jerárquico de discos y carpetas, sidebar arrastrable y persistido, orden por columnas y navegación/carga completa desde la controladora. Desde **v1.7.0**, las carpetas importadas y la última unidad/carpeta de la vista USB se recuerdan entre arranques.
  - **Automix**: cola reordenable por arrastre con mezcla automática y **AutoMix IA**; panel redimensionable y ocultable, disponible también en la vista USB.
  - Menú contextual para **eliminar archivos del disco** y borrado de la caché temporal de YouTube (tope de 500 MB, se limpia al cerrar).
  - **Descargas de YouTube**: el botón Descargar distingue **Listo** (caché temporal) de **Guardado** (en disco) y desde **v1.5.1** la pista entra al instante en **Biblioteca → Descargas**, sin reiniciar. La carpeta por defecto es `~/Music/DiscNativePro/Downloads` y se cambia en **Ajustes → General**.
  - Generador procedural de carátulas para pistas sin arte de tapa.

- **Soporte MIDI y Rendimiento**:
  - Detección y mapeo MIDI plug-and-play con perfiles por controladora (Pioneer DDJ, Denon MC, genérica), autodetectados o manuales.
  - Detección de conflictos de mapeo con contador ⚠ y diálogo Reemplazar / Cancelar al aprender.
  - Importación de presets de la comunidad Mixxx y mappings de VirtualDJ.
  - Acciones para el sampler (alternar panel y 8 pads), navegación de biblioteca (local, YouTube y USB) y categoría **Stems** con los 10 ON/OFF aprendibles.
  - **Capa Shift genérica** (v1.6.0): cada acción vive en la capa normal o en la Shift (prefijo «⇧ »); los hot cues 5–8 vienen de fábrica en Shift y MIDI Learn distingue si SHIFT está apretado.
  - **Pioneer DDJ-SB2**: crossfader de 14 bits (CC31+CC63) sin saltos en la UI, CUE post-fader y scrub con el jog sin que la pista arranque. Desde **v1.5.2**, HEADPHONES MIX se interpreta como un solo control de 14 bits (CC5+CC37) para mezclar CUE/MASTER, sin alterar PHONES; LEVEL es volumen de hardware. Corregido el mensaje de apagado de los LEDs CUE y la restauración de mappings personalizados.
  - Medidor de uso de memoria RAM en tiempo real en la barra superior.
  - Selector de dispositivos de audio y configuración de frecuencias de muestreo / tamaño de búfer.

- **Interfaz y Usabilidad**:
  - Tipografía unificada embebida (Sora + JetBrains Mono), idéntica en macOS, Windows y Linux.
  - Tooltips bilingües (ES/EN) en los controles, con cambio de idioma en caliente sin reiniciar.
  - Buscador de Ajustes con salto a la pestaña y resaltado de la opción.
  - Marquesina para títulos y artistas largos en los decks.
  - Opcional: la salida de audio **sigue a la controladora conectada** (toma su placa al enchufarla y vuelve al dispositivo anterior al desconectarla).

- **Actualizaciones**:
  - Desde **v1.5.2**, aviso no bloqueante en la esquina inferior derecha solo si existe una versión superior a la ejecutada, en lugar del botón ACTUALIZAR de la barra. Permite **Descargar**, **Recordar más tarde** o cerrar; incluye progreso y reintento, en español e inglés.
  - La descarga rechaza operaciones simultáneas y comprueba HTTP, errores de transferencia/escritura y tamaño antes de usar el instalador; elimina archivos incompletos.
  - Windows (Setup.exe) prepara el instalador para el reinicio; Linux portable mantiene el auto-reemplazo con backup. En macOS, el aviso descarga/abre el paquete y, desde **v1.5.3**, **Ajustes → Versión → Buscar actualizaciones** valida el feed firmado de Sparkle (EdDSA) e instala la actualización desde la app. Las versiones 1.5.2 y anteriores no incluyen la clave pública: deben actualizarse una vez a mano.
  - Microsoft Store y .deb quedan fuera del aviso y del updater interno; se actualizan por su canal de distribución.

---

## Requisitos del Sistema

### macOS
- **Sistema Operativo**: macOS 13.3 (Ventura) o superior (optimizado nativamente para Apple Silicon M1/M2/M3/M4 e Intel x86_64). El motor de IA embebido (ONNX Runtime) exige 13.3 como mínimo.
- **Compilador**: Clang con soporte C++20 (Xcode Command Line Tools).
- **CMake**: Versión 3.22 o superior.

### Windows
- **Sistema Operativo**: Windows 10 u 11 (64-bit).
- **Compilador**: Visual Studio 2022 (MSVC v143+ con carga de trabajo *"Desarrollo para el escritorio con C++"*).
- **CMake**: Versión 3.22 o superior.
- **WebView2**: Microsoft Edge WebView2 Runtime (incluido por defecto en Windows 10 y 11).

### Linux
- **Sistema Operativo**: Ubuntu 22.04 / 24.04, Debian 12, Fedora o similar (x64).
- **Compilador**: GCC 11+ o Clang 14+ con soporte C++20.
- **CMake**: Versión 3.22 o superior.
- **Librerías de Audio & Gráficos**: ALSA (`libasound2-dev`), X11, WebKitGTK (`libwebkit2gtk-4.1-dev`), OpenGL.
- **Reproducción de vídeo de YouTube**: WebKitGTK **y** los plugins de GStreamer (`gstreamer1.0-gl`, `gstreamer1.0-plugins-good`, `gstreamer1.0-plugins-bad`, `gstreamer1.0-libav`). Sin ellos el audio de YouTube puede sonar pero la imagen queda en blanco.

---

## Compilación y Ejecución en macOS

```bash
# 1. Clonar el repositorio
git clone https://github.com/axel-molina/DiscNativePro.git
cd DiscNativePro

# 2. Configurar con CMake en modo Release (optimizado para Apple Silicon)
cmake -B build -DCMAKE_BUILD_TYPE=Release

# 3. Compilar la aplicación
cmake --build build --config Release -j

# 4. Instalar en /Applications (opcional) o ejecutar directamente:
open build/DiscNativePro_artefacts/Release/DiscNativePro.app
```

> **Primer inicio en macOS (Binario descargado de la web o GitHub Releases)**:  
> Al ser un proyecto de código abierto sin licencia corporativa anual de Apple, macOS Gatekeeper puede solicitar confirmación al abrir por primera vez:
> 1. Haz clic derecho sobre `DiscNativePro.app` > **Abrir** > Confirmar **Abrir**.
> 2. O en **Ajustes del Sistema** > **Privacidad y seguridad** > pulsa **"Abrir de todos modos"**.
> 3. O desde Terminal: `xattr -cr /Applications/DiscNativePro.app`

---

## Compilación y Generación del `.exe` en Windows

Tienes dos alternativas para obtener el binario de Windows:

### Opción A: Descarga Automática desde GitHub Actions (Recomendada)
No necesitas tener una computadora con Windows ni compilar manualmente:
1. Dirígete a la pestaña **[Actions](https://github.com/axel-molina/DiscNativePro/actions)** de este repositorio.
2. Selecciona la ejecución más reciente del flujo **Build Windows Release (x64)** (o haz clic en *"Run workflow"* para disparar una compilación a demanda).
3. En la sección inferior **Artifacts**, descarga el archivo comprimido **`DiscNativePro-Windows-x64.zip`**.
4. Descomprímelo en cualquier PC con Windows y ejecuta directamente **`DiscNativePro.exe`**.

> **El `.exe` debe conservar estos 4 archivos juntos.** Los releases oficiales desde v1.5.0 incluyen además la carpeta `models/`; los artefactos de desarrollo pueden omitirla. La app carga
> ONNX Runtime de forma estática al arrancar (`onnxruntime.lib`), así que el loader de
> Windows necesita estas dos DLL **en la misma carpeta** que el ejecutable:
> ```
> DiscNativePro.exe
> WebView2Loader.dll
> onnxruntime.dll
> onnxruntime_providers_shared.dll
> ```
> Si falta cualquiera de ellas, Windows muestra un error y la app no abre
> (`0xc000007b` / `0xc0000135`). Si movés el `.exe` a otra carpeta, mové también las
> dos DLL de ONNX Runtime y la carpeta `models/` completa (2-stem y 4-stem).

---

### Opción B: Compilación Manual en una PC con Windows

Si deseas compilar el código fuente directamente desde una máquina con Windows:

#### 1. Preparar las herramientas
Asegúrate de tener instalados:
- **Visual Studio 2022** (con la herramienta *MSVC C++ x64/x86 build tools* y *C++ CMake tools for Windows*).
- **NuGet CLI** (disponible instalándolo vía `winget install Microsoft.NuGet` o descargando `nuget.exe` al PATH).

#### 2. Clonar el repositorio
Abre una terminal de **PowerShell** o **Developer Command Prompt for VS 2022**:
```powershell
git clone https://github.com/axel-molina/DiscNativePro.git
cd DiscNativePro
```

#### 3. Descargar el SDK de WebView2
Instala el paquete oficial de Microsoft WebView2 para el reproductor de YouTube:
```powershell
nuget install Microsoft.Web.WebView2 -Version 1.0.2903.40 -OutputDirectory packages
```

#### 4. Configurar el proyecto con CMake
Genera los archivos de solución en modo Release vinculando el SDK de WebView2:
```powershell
cmake -B build -DCMAKE_BUILD_TYPE=Release -DJUCE_WEBVIEW2_PACKAGE_LOCATION="$PWD/packages"
```

#### 5. Compilar el ejecutable
Compila con MSVC en modo Release utilizando todos los núcleos del procesador:
```powershell
cmake --build build --config Release --parallel
```

#### 6. Ejecutar
El binario ejecutable optimizado estará disponible en:
```powershell
.\build\DiscNativePro_artefacts\Release\DiscNativePro.exe
```
En esa misma carpeta deben estar `onnxruntime.dll` y `onnxruntime_providers_shared.dll`
(CMake las copia automáticamente al compilar): la app las carga al arrancar y no abre
si faltan.

---

## Compilación y Ejecución en Linux

Tienes dos alternativas para obtener el binario ejecutable en Linux:

### Opción A: Descarga Automática desde GitHub Actions (Recomendada)
1. Dirígete a la pestaña **[Actions](https://github.com/axel-molina/DiscNativePro/actions)** de este repositorio.
2. Selecciona la ejecución más reciente del flujo **Build Linux Release (x64)** (o ejecútalo bajo demanda).
3. En la sección **Artifacts**, descarga el archivo comprimido **`DiscNativePro-Linux-x64.tar.gz`**.
4. Descomprímelo y ejecuta:
   ```bash
   tar -xzvf DiscNativePro-Linux-x64.tar.gz
   ./DiscNativePro
   ```

**Alternativa: AppImage** (`DiscNativePro-Linux-x86_64.AppImage`, también en el
release). Un solo archivo ejecutable, sin descomprimir:
```bash
chmod +x DiscNativePro-Linux-x86_64.AppImage
./DiscNativePro-Linux-x86_64.AppImage
```
> Limitaciones del AppImage: los binarios precompilados exigen **glibc 2.43**
> (Ubuntu 26.04) en v1.4.2 por un cambio de imagen del runner de CI; la
> corrección salió en **1.4.3** con el build pineado a Ubuntu 24.04
> (**glibc ≥ 2.39**: Ubuntu 24.04+, Debian 13+, Fedora 40+; no funciona en
> Debian 11 ni Ubuntu 20.04). **No** incluye
> WebKitGTK ni los plugins de GStreamer: para el vídeo de YouTube instalá los
> paquetes de sistema listados abajo. El audio de YouTube se descarga en AAC
> nativo con `yt-dlp` (descargado en tiempo de ejecución), sin necesitar `ffmpeg`.
> `ffmpeg` se usa para transmitir por RTMP/RTMPS; la exportación MP3 usa LAME
> incluido. **Ajustes → Transmitir → Instalar ffmpeg** incorpora en el código
> fuente actual la instalación para Linux x86_64 (~54 MiB, verificación SHA-256),
> todavía en QA nativa de Linux, sin confirmar su disponibilidad en paquetes
> publicados. Reutiliza un `ffmpeg` del sistema que funcione; requiere `tar`, `xz`
> y `sha256sum` (coreutils) para verificar y extraer la descarga. Consultá [instalación y alternativas](docs/manual_usuario.md#instalar-ffmpeg-para-transmitir).
> Desde v1.5.0 incluye **ambos modelos de stems** (2-stem y
> 4-stem, unos 205 MB sin comprimir) en `usr/share/DiscNativePro/models`; no requieren
> descarga ni conexión a internet.

> **Dependencias de runtime del binario ya compilado.** El `.tar.gz` no las incluye:
> ```bash
> sudo apt-get install -y libwebkit2gtk-4.1-0 libgtk-3-0 \
>   gstreamer1.0-gl gstreamer1.0-plugins-good gstreamer1.0-plugins-bad gstreamer1.0-libav
> ```
> `libwebkit2gtk-4.1-0` y `libgtk-3-0` son **obligatorias**: sin ellas la app arranca pero el reproductor de YouTube queda en blanco (y ahora muestra un aviso en su lugar). Los cuatro paquetes de GStreamer son los que decodifican y pintan el vídeo de YouTube; sin ellos suele pasar que **el audio suena y la imagen queda en blanco**.
>
> **Si el vídeo sale en blanco pero el audio suena**, comprueba primero los plugins:
> ```bash
> gst-inspect-1.0 vp9dec avdec_h264 glimagesink
> ```
> La app ya lanza WebKit en modo software (`WEBKIT_DISABLE_DMABUF_RENDERER=1` y `WEBKIT_DISABLE_COMPOSITING_MODE=1`) para evitar el fallo de compositing en NVIDIA/XWayland. Si tu GPU funciona bien y quieres aceleración, expórtalos a `0` antes de abrir la app:
> ```bash
> WEBKIT_DISABLE_DMABUF_RENDERER=0 WEBKIT_DISABLE_COMPOSITING_MODE=0 ./DiscNativePro
> ```

---

### Opción B: Compilación Manual en Linux (Ubuntu / Debian / Pop!_OS)

#### 1. Instalar dependencias del sistema
```bash
sudo apt-get update
sudo apt-get install -y \
  build-essential cmake ninja-build pkg-config \
  libasound2-dev libjack-jackd2-dev libfreetype6-dev \
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev \
  libxinerama-dev libxrandr-dev libxrender-dev \
  libglu1-mesa-dev mesa-common-dev \
  libwebkit2gtk-4.1-dev libgtk-3-dev libcurl4-openssl-dev \
  gstreamer1.0-gl gstreamer1.0-plugins-good gstreamer1.0-plugins-bad gstreamer1.0-libav
```

#### 2. Clonar y configurar con CMake
```bash
git clone https://github.com/axel-molina/DiscNativePro.git
cd DiscNativePro
cmake -B build -G "Ninja" -DCMAKE_BUILD_TYPE=Release
```

#### 3. Compilar y ejecutar
```bash
cmake --build build --config Release --parallel
./build/DiscNativePro_artefacts/Release/DiscNativePro
```

---

## Documentación de Uso

- [Manual de Usuario](docs/manual_usuario.md) — guía completa de uso
  (biblioteca local y USB, modo Ondas, decks, hotcues, sampler con loop
  sincronizado, Automix, stems, FX, MIDI y presets de Mixxx, video híbrido,
  transmitir).

## Licencia

Desarrollado para la suite **DiscPro**. Todos los derechos reservados.
