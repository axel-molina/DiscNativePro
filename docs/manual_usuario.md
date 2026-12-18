# Manual de Usuario — DiscNativePro

Guía de uso de la aplicación. Para compilar el proyecto, ver [README](../README.md).

## Primeros pasos

Al abrir la app verás la consola completa: dos decks con jog wheels, la
biblioteca a la izquierda, la mesa de mezclas a la derecha y la columna
central con transport, hotcues, loops y stems.

La primera vez se muestra un **mensaje de bienvenida** con un aviso sobre el
uso de la app. Podés marcar la casilla **"No mostrar de nuevo"** para que no
aparezca en los próximos inicios; si después querés volver a verlo, usá
**Ajustes → General → "Ver mensaje de bienvenida"**.

### Audio

- En **Ajustes → Dispositivos** elegís la salida de audio (CoreAudio en macOS,
  WASAPI/Media Foundation en Windows, ALSA/JACK en Linux) y el buffer.
- **Auriculares**: activá CUE/PFL en los canales que quieras preescuchar. En
  **Ajustes → Sonido**, el balance CUE/MASTER permite combinar esa señal con el
  master; el extremo MASTER no requiere activar CUE. Configurá salidas separadas
  para master y auriculares (en DDJ-SB2, 1/2 y 3/4 respectivamente).
- **DDJ-SB2**: desde **1.5.2**, la perilla **HEADPHONES MIX** controla el balance
  CUE/MASTER sin mover el volumen PHONES de la app. **HEADPHONES LEVEL** regula
  el volumen físico y no genera mensajes en el monitor MIDI; eso es normal.
- **Seguir la placa de la controladora**: el toggle **"Seguir la salida de audio
  de la controladora conectada"** (Ajustes → Dispositivos, apagado por defecto)
  hace que al enchufar la controladora la salida pase a su propia placa de audio
  (por ejemplo DDJ-SB2 → *DDJ-SB2 Audio*) y, al desconectarla o apagar el toggle,
  vuelva al dispositivo que estabas usando.

## Ajustes

- **Buscador**: el campo **"Buscar ajustes…"** de la barra superior del modal
  filtra las opciones con 2 o más caracteres (funciona en español e inglés);
  al elegir un resultado salta a la pestaña correspondiente y resalta la
  opción unos segundos.
- **Idioma**: español / inglés en **Ajustes → General**. El cambio se aplica
  en caliente a toda la interfaz, incluidos los tooltips y el aviso de
  actualización, sin reiniciar la app.

## Biblioteca

- **Importar**: botón de carpeta o arrastrar carpetas/archivos al árbol.
  Formatos soportados: WAV, MP3, FLAC, AIFF, M4A/AAC, OGG.
- **Carpetas recordadas**: desde **1.7.0** las carpetas que importaste y la
  última unidad y carpeta de la pestaña **Pendrive / USB** se guardan entre
  arranques, así que no hay que volver a abrirlas a mano.
- El árbol lateral organiza por carpetas y **su borde derecho se arrastra** para
  ensancharlo o achicarlo (160–420 px); el ancho queda guardado entre sesiones.
- La tabla muestra BPM, tonalidad, álbum, duración y estado de análisis. Cada
  columna —**TÍTULO, ARTISTA, ÁLBUM, DURACIÓN, BPM, KEY, VALORACIÓN**— se ordena
  haciendo clic en el header: los textos se comparan en forma natural, BPM y
  duración van por número y KEY en orden Camelot.
- Desde **1.5.2**, cuando termina el análisis de una bandeja, su BPM base se
  refleja también en la biblioteca y en la cola Automix. Los cambios de pitch
  no reemplazan el BPM original guardado; esta sincronización no modifica el
  detector ni garantiza que el tempo estimado sea musicalmente correcto.
- **Detección de BPM**: desde **1.7.0** el tempo se estima por flujo espectral y
  autocorrelación sobre los primeros 2 minutos de la pista, con refinamiento de
  la fase del primer golpe. El rango de búsqueda es **60–200 BPM**. Si el archivo
  trae el frame **TBPM** de ID3 y está dentro de ese rango, ese valor reemplaza
  al estimado.
- **Valoración**: columna de 5 estrellas. Clic sobre la estrella N puntúa la
  pista con N (0–5) y se guarda por archivo; el clic derecho no puntúa, abre el
  menú de la fila.
- **Eliminar del disco**: clic derecho sobre una pista → **"Eliminar archivo del
  disco"**. Borra el archivo y lo saca de la biblioteca y de las playlists sin
  pedir confirmación.
- **Editar BPM / beat grid**: clic derecho sobre una pista → **"Editar BPM /
  beat grid"**. No hace falta cargarla a una bandeja: el botón PLAY del
  editor audiciona la pista por el canal de preview. Si la pista ya está
  cargada en un deck, el editor trabaja sobre esa bandeja. Los cambios se
  guardan por archivo.
- **YouTube**: en la barra superior buscás videos; arrastrás un resultado a un
  deck y la app descarga el audio (m4a) mostrando el progreso. Los tracks
  guardados viven en la carpeta de Descargas configurada.
- **YouTube sin mouse**: al entrar a la pestaña, el buscador toma el foco. Con la
  perilla de la controladora: **push** ejecuta la búsqueda, **girar** recorre los
  resultados (el resaltado se descarga a la caché por si lo cargás) y
  **Load d1/d2** carga la pista resaltada en la bandeja y vuelve a enfocar el
  buscador.
- **Caché y descargas de YouTube**: las descargas automáticas que necesita el
  modo video van a una **caché temporal** con tope de 500 MB (la más vieja se
  poda) y se borra al cerrar la app. El botón **Descargar** guarda la pista en la
  carpeta de Descargas cuando **"Guardar canciones descargadas en disco local
  (persistente)"** está activo. Ambas opciones y **"Limpiar caché de YouTube"**
  están en Ajustes → **Descargas de YouTube y Archivos Locales**.
- **SoundCloud**: pestaña dedicada con buscador de tracks, remixes y sets;
  los resultados se cargan a la bandeja con sus botones de carga (MP3
  directo para mezclar).
- **Pendrive / USB**: pestaña dedicada para bibliotecas portátiles. El sidebar
  lista los discos conectados con un **árbol jerárquico de carpetas** (estilo
  Finder, sin repetir el nombre del disco); su borde se arrastra (140–420 px,
  persistido) y las etiquetas se reacomodan al ancho nuevo, con la ruta completa
  en el tooltip. La tabla ordena por columnas igual que la biblioteca local y el
  scroll vuelve arriba al cambiar de disco o carpeta. La controladora también
  navega acá: perilla para recorrer filas y entrar a carpetas, push para abrir,
  **Load d1/d2** y los botones **Cargar** de cada fila para llevar la pista a una
  bandeja.
- **Playlists**: sección en el árbol; arrastrar pistas para armarlas.
- **Estructura**: columna **ESTRUCTURA** con un icono de guiones de color por
  sección (ancho proporcional a su duración). Ordena por la firma estructural
  (Intro-Verso-Drop-Outro…); las pistas sin estructura van al final. El
  análisis corre en segundo plano y la columna se completa sola.
- **Columnas**: el botón **«COLUMNAS»** de la barra de la biblioteca muestra u
  oculta columnas (siempre queda al menos una visible); la elección se guarda
  entre sesiones.

## Decks

- **Play/Cue/Sync**: transporte estándar. Sync ajusta el tempo contra el otro
  deck (usando el BPM detectado) y además alinea la fase del beat.
- **SYNC continuo**: desde **1.7.0** el enganche no se pierde al tocar el pitch.
  Mientras el botón **SYNC** está en azul, esa bandeja sigue al master en tempo y
  en fase, aunque el master cambie de tempo con su propio fader. El azul es
  persistente y se pinta solo en la bandeja **esclava**: el master es la
  referencia y queda neutro. El enganche se suelta por cuatro caminos —pulsar
  SYNC de nuevo en la misma bandeja, cargar una pista en la bandeja enganchada,
  mover el fader de pitch del esclavo, o apagar **TEMPO BLEND**— y en todos el
  botón vuelve a neutro, sin destello. El ámbar queda reservado para cuando el
  sync no se puede aplicar (la otra bandeja está vacía o sin BPM válido) y dura
  menos de un segundo.
- **Pitch (fader)**: cambia el tempo. Con **KeyLock** activado el tono se
  mantiene; sin keylock el tono acompaña el tempo. El rango por defecto es
  **±10 %** (elegible en Ajustes), así SYNC llega a diferencias de tempo mayores
  sin clavarse en el tope.
- **Play al final de la pista**: si una pista terminó y el cursor quedó en el
  final, PLAY vuelve a sonar desde el inicio (desde el botón, las teclas o MIDI).
- **Key Shift**: ±6 semitonos independientes del tempo; el label vuelve a 0 al
  clicarlo, y los botones ▲/▼ suben/bajan de a 1.
- **Hotcues**: 8 pads por deck (1–8), cada uno con un color fijo de paleta
  (rojo, naranja, amarillo, verde, cian, azul, violeta, magenta) que también
  marca el hotcue sobre la onda.
  - Pad vacío + clic → marca el hotcue en la posición actual.
  - Pad activo + clic → salta a ese punto.
  - **Clic derecho sobre un pad activo → "Borrar Hot Cue"**.
  - Los hotcues se **guardan por pista** (sobreviven al reiniciar la app); el
    grid corregido (BPM manual) se persiste igual.
- **Jog wheel**: el anillo externo hace nudge (pitch bend); arrastrando el
  platter con slip/scratch activo hacés scratch.
- **Slip Mode**: el audio sigue por debajo mientras hacés el gesto.
- **Beat Jump**: salta N beats adelante/atrás (tamaño elegido con el selector
  de beats).
- **Loop Roll**: mantener apretado = loop del tamaño elegido; soltar = vuelve.
- **Pitch bend**: los botones **+ / −** junto al pitch suben/bajan el tempo
  un 4% mientras se mantienen apretados (estándar de industria); al soltar
  vuelven al tempo del fader.
- **Región de loop en la onda**: el loop activo se marca sobre la forma de
  onda central y el overview (color intenso cuando está activo, tenue cuando
  solo está definido).
- **Títulos largos**: el nombre y artista de la pista se desplazan en
  marquesina cuando no entran en el display del deck.
- **Secciones de la pista**: la app estima las secciones (intro, verso,
  build-up, drop, outro…) por energía, sin análisis de voces. Debajo del
  overview, un panel muestra la sección actual, los compases restantes y la
  próxima; las ondas pintan cada banda con su color. Son estimaciones en 4/4:
  pueden no coincidir con la estructura real de la pista.
- **Frases**: **SEC** hace loop sobre la sección detectada actual (se ilumina
  en azul mientras el loop activo es el de la sección) y **JMP** salta a la
  sección anterior o siguiente. En la onda central, un **tap sin arrastre
  sobre una banda de sección** salta a su inicio.
- **Acciones programadas (pre-trigger)**: **Cmd/Ctrl + clic** sobre una banda
  de sección encola el salto (un badge numerado aparece sobre la sección);
  **Shift + clic en un stem** encola el cambio de ese stem en el borde de la
  sección actual (borde azul en el botón); **Shift + clic en PLAY** arma el
  relevo entre decks: el deck se detiene en el borde de sección y el otro
  arranca si también estaba armado. Cargar otra pista o hacer seek limpia la
  cola.
- **Magic Cues**: con el preset activo, los hot cues se asignan solos a partir de
  las secciones detectadas y la actividad vocal, en este orden: intro, primera
  voz, buildup, drop, estribillo, puente, outro, y dos puntos de salida (16 y 8
  compases antes del final). Cada cue se ajusta al compás más cercano usando el
  BPM y el primer golpe detectados, así caen sobre el grid y no en el instante
  exacto del cambio de sección. Si dos cues caen en el mismo punto, el segundo se
  descarta y el pad queda vacío; lo mismo pasa con el pad de intro cuando la
  pista arranca en 0. El botón **«MAG»** junto a los pads (azul = activo en esa
  pista) lo enciende o apaga; fijar o borrar un cue manual desactiva Magic en esa
  pista. El comportamiento al cargar se elige en **Ajustes → General → Magic
  Cues**.
- **Tonalidad por tramos**: el badge KEY del deck muestra la clave del tramo
  actual; si difiere de la clave dominante de la pista antepone **«Δ»** y
  resalta el borde (el tooltip muestra ambas claves).

## Modo Ondas (waves de precisión)

El badge **"2 Bandejas"** de la barra superior es un selector con dos opciones:
**2 Bandejas** (la consola clásica con jog wheels) o **Modo Ondas**, un layout
pensado para hacer beatmatch a mano, estilo rekordbox / VirtualDJ.

- Dos **ondas panorámicas** ocupan el ancho de la ventana (Deck 1 arriba, Deck 2
  abajo), con los decks y la mesa completos debajo y la biblioteca achicada.
- **Beat grid real por pista**: una línea por beat, el downbeat con línea
  brillante y el número `compás.beat`; la parte ya reproducida va sombreada y el
  loop activo se ve marcado sobre la onda.
- **Rueda del mouse = zoom**, compartido entre las dos ondas (20–300 px por
  segundo; por defecto entran unos 8 segundos).
- **Clic no mueve la posición**: mantener apretado y arrastrar desplaza la onda de
  forma relativa desde donde estaba, como girar un disco sin que la aguja salte.
  El mismo gesto de clic sin seek aplica a las ondas centrales del modo clásico.
- **Indicador de fase** sobre la aguja: verde cuando la diferencia entre bandejas
  está dentro de ±0,06 beat, ámbar mientras seguís afuera.
- En este modo no hay jog wheels ni video de YouTube. Los faders de volumen van
  al centro con su VU al lado, el fader de pitch al costado exterior ocupando
  toda la altura del deck (sin tapar el título ni el overview), y debajo de
  PLAY/CUE/SYNC quedan las filas de loop y de **KEY LOCK + Key Shift + GRID**.
- La franja de cada deck es más alta que antes para que la fila **KEY / BEAT
  GRID** quede siempre legible y clicable, incluso con el panel de secciones y
  la fila de stems visibles; en ventanas muy bajas se recorta pero no
  desaparece.

## Automix

Panel **"Automix"** al costado de la biblioteca (también disponible en la vista
USB, no solo en Mis Archivos):

- **Comenzar Automix / Detener Automix** mezcla la cola de forma automática.
- **AutoMix IA** ordena la cola con IA y arranca la mezcla; mientras piensa el
  botón pasa a **"Consultando IA…"**.
- Arrastrá pistas al panel para cargar la cola (o usá las playlists); dentro del
  panel podés **reordenar arrastrando**, **borrar** una pista y **vaciar la cola**.
  La pista que está sonando queda marcada en la **COLA · N pistas**.
- El **borde izquierdo se arrastra** para ensancharlo (180–420 px). Si lo achicas
  más allá del mínimo, el panel **se oculta**; volvés a abrirlo arrastrando ese
  mismo borde. Ancho y visibilidad quedan guardados.
- Automix se apoya en **TEMPO BLEND** (botón en la columna central) para enganchar
  los tempos con el crossfader. Ese botón queda activado aunque detengas Automix:
  si no querés que el fader central mueva los dos pitch, apagalo a mano.

## Stems (separación de voces e instrumentos)

- **Modo Rápido (2 stems)**: desde **v1.6.1** la separación arranca **cuando
  pulsás STEMS**, no al cargar la pista, y lo hace desde donde está la aguja
  (tarda ~segundos). La primera vez de cada pista demora más, luego queda en
  caché. Mientras separa, el botón STEMS se ve en azul con el tooltip
  «separando la pista…».
- **Modo Completo (4 stems)**: VOC/DRM/BAS/OTH precalculados por pista
  (procesamiento en background). Podés encolar una carpeta entera con clic
  derecho en el árbol → "Separar 4 stems (carpeta)" o desde Ajustes → General
  → "Precalcular biblioteca".
- Cada stem tiene botón ON/OFF y el botón STEMS es el interruptor de todo: al
  apagarlo se corta la separación y se libera su memoria, así que tener una pista
  cargada y pausada no consume CPU ni RAM. Si la separación ya había terminado, lo
  que quedó en RAM se conserva a propósito para que volver a encender sea
  instantáneo. Desde **1.7.0** cada stem tiene además su propio color, que se
  apaga con más contraste cuando el stem está en OFF.
- Ajustes → General → modo de stems se aplica a **todos** los decks, incluido el
  preview que suena desde la biblioteca; antes hacía falta reiniciar la app para
  que el preview cambiara de modo.
- El estado de separación se ve en la biblioteca (badge) y en Ajustes. En la
  tabla y en la cola Automix el badge muestra **STEMS** cuando la pista ya está
  separada y **SEP N %** mientras se está procesando.
- **Aceleración por GPU en Windows**: desde **1.7.0** el Modo Rápido (2 stems)
  usa **DirectML** cuando hay una GPU compatible, y cae a CPU si no está
  disponible. El estado queda anotado en un fichero junto al ejecutable, porque
  el log de la app todavía no escribe a disco.
- Desde **v1.5.0**, todos los instaladores y paquetes oficiales incluyen **ambos
  modelos**: 2-stem (33 MB) y 4-stem (171 MB). Ambos modos funcionan **sin internet**;
  el Modo Completo necesita precalcular cada pista, pero no descargar el modelo.
- Solo para instalaciones incompletas o builds propias, **Ajustes → General →
  Stems (Separación de Pistas)** muestra el botón del modelo faltante: **"Descargar
  modelo 2-stem (33 MB)"** o **"Descargar modelo 4-stem (171 MB)"**. Si falta el
  4-stem, elegir Modo Completo también inicia su recuperación. Esta descarga sí
  requiere internet; al terminar, recargá la pista, sin reiniciar la app.
- **Dónde quedan los stems en disco**: `stems/` (los 4) y `stems2/` (voz +
  instrumental) son carpetas hermanas dentro de la carpeta de datos de la app:
  `~/Library/Application Support/DiscNativePro/` en macOS, `%APPDATA%\DiscNativePro\`
  en Windows y `~/.config/DiscNativePro/` en Linux. Desde **v1.6.1** Windows y Linux
  usan esas rutas; antes escribían un nivel de más
  (`%APPDATA%\Application Support\DiscNativePro\stems`). La app **migra sola** el
  contenido de la carpeta vieja la primera vez: nunca pisa un destino que ya existe y
  no borra la carpeta antigua, así que una migración queda recuperable a mano. En
  macOS no cambia nada.

## FX

- 3 slots por deck (Echo, Gate, etc.). En Echo/Gate, el botón PARAM elige la
  **división de beat** (1/4 … 2/1) — los efectos quedan sincronizados al BPM
  del deck.
- **FILT (macro de filtro)**: en cada slot, el botón **«FILT»** enlaza el
  filtro del canal como modulador del efecto (por ejemplo, abrir o cerrar el
  eco girando el filtro del canal). Al activarlo aparece un slider de
  **profundidad** (0.05–1.0); el knob del slot sigue mostrando su valor base.
  El enlace y la profundidad se guardan por slot.
- EQ de 3 bandas + filtro por canal en la mesa.

## Sampler

- Panel de **8 pads** one-shot: clic en un pad vacío (o arrastrar un archivo) lo
  carga; **STOP** detiene todos los samples a la vez.
- **Clic derecho sobre un pad cargado** abre el menú: *Disparar*, *Loop
  sincronizado*, *Repetir cada*, *Cargar otro…* y *Descargar sample*. El menú
  muestra además en qué bandeja se apoya (**Bandeja 1 / Bandeja 2**).
- **Loop por pad**: un pad en bucle se repite hasta que lo detenés; se pinta en
  esmeralda y el tooltip avisa que está en bucle. El fade de cola se aplica solo
  a los one-shot, así que un kick en loop no "bombea" en cada vuelta.
- **Loop sincronizado**: los pads 1–4 siguen el beat grid de **Deck 1** y los
  pads 5–8 el de **Deck 2**. El primer golpe entra cuantizado al beat y después se
  repite cada **1/2 beat, 1, 2 o 4 beats** (se elige por pad en *Repetir cada*).
  Como la medida está en beats de la bandeja, el pad sigue el tempo cuando movés
  el pitch, el bend o el key shift, y se mantiene dentro del loop de la pista.
  Si pausás la bandeja, el pad sigue tocando al último BPM conocido; si la
  bandeja todavía no tiene BPM, el tooltip dice **"ESPERANDO BPM"** y el pad se
  comporta como one-shot.
- **MIDI**: acciones para alternar el panel del sampler y 8 pads mapeables
  (cuatro por canal), que disparan aunque el panel esté oculto.

## MIDI

- La app detecta controladoras USB automáticamente (botón "Escanear" en el
  modal MIDI).
- **Perfiles de controladora**: el selector **PERFIL** del modal MIDI aplica
  la tabla de hardware y los mapeos por defecto de tu controladora (Pioneer
  DDJ, Denon MC, genérica). El badge indica **"Detectado: …"** cuando el
  perfil se eligió solo por el nombre del dispositivo, o **"Manual: …"** si
  lo elegiste vos.
- **Conflictos de mapeo**: la tabla muestra un contador ⚠ con los controles
  que comparten el mismo mensaje MIDI. Al aprender un control que ya está
  asignado, un diálogo ofrece **Reemplazar / Cancelar**.
- **Aprender (MIDI Learn)**: en la tabla de mapeo, seleccionás una acción,
  apretás "Learn" y movés el control físico de tu controladora.
- **Categorías de la tabla**: Transporte, Mixer, EQ, Pads, Browser y **Stems** —
  los 10 ON/OFF de stems se aprenden y filtran desde la categoría Stems.
- **Browser**: las acciones de navegar la biblioteca (rueda, push, cargar en
  Deck 1 / Deck 2) funcionan en la biblioteca local, en YouTube y en la vista
  USB, sin tocar el mouse.
- **Pioneer DDJ-SB2 y plates**: el crossfader se lee en 14 bits (CC31+CC63), así
  la UI no saltea; CUE es post-fader; tocar el plato con la pista sonando hace
  scratch y, **en pausa, el jog hace scrub sin reproducir** (girar mueve la
  posición y al soltar queda en pausa).
- **MIX y LEDs de la DDJ-SB2 (1.5.2)**: MIX usa CC5 + CC37 como un único
  control de 14 bits en el canal 7. MIDI Learn lo guarda como CC5 aunque el
  monitor muestre primero CC37. El perfil migra la antigua pareja LEVEL/MIX
  reconocida sin reiniciar todo el mapeo, y conserva asignaciones personalizadas.
  Los LEDs CUE reciben el mensaje de apagado correcto al desactivar la preescucha.
- **Importar preset de la comunidad Mixxx**: botón "Importar Mixxx" del modal
  MIDI. Si tu controladora conectada tiene preset oficial de Mixxx (Hercules,
  Pioneer DDJ, Numark, Reloop, Denon y más), la app lo descarga, lo traduce a
  las acciones de DiscNativePro y muestra un reporte con el crédito al autor.
  Los controles que dependen de scripts JavaScript de Mixxx se omiten y se
  listan. También podés importar cualquier archivo `.midi.xml` manualmente.
- Todos los mapeos se guardan en `~/…/DiscNativePro/midi_mapping.json` y
  podés exportarlos/importarlos como JSON.
- **Capa Shift**: cada acción puede vivir en la capa normal o en la capa Shift
  (prefijo **«⇧ »** en la tabla). Con SHIFT apretado solo responden las
  acciones shifted, y al hacer **Learn con SHIFT apretado** la acción queda en
  esa capa. Los hot cues 5–8 vienen de fábrica en la capa Shift (SHIFT + pads
  1–4). El botón SHIFT de la controladora se aprende como cualquier control
  (en el perfil Pioneer DDJ ya viene asignado).

## Transmitir / Grabar

- **Transmitir**: Ajustes → Transmitir, con servidor Icecast/Shoutcast o RTMP
  propio (URL + credenciales).
- **Grabación**: botón REC de la barra superior; exporta a WAV sin pérdidas
  (24 bits).

### Instalar ffmpeg para transmitir

Entrá a **Ajustes → Transmitir → Instalar ffmpeg** para preparar las transmisiones
RTMP/RTMPS. macOS mantiene su instalador existente. El soporte de Linux x86_64
que se describe acá corresponde al código fuente actual y sigue en QA nativa de
Linux; no confirma su disponibilidad en paquetes publicados.

- **Linux x86_64**: reutiliza un `ffmpeg` del sistema que funcione. Si necesita
  descargarlo, baja unos **54 MiB** y verifica **SHA-256** antes de instalar.
- **Requisitos de verificación y extracción**: necesitás `tar`, `xz` y
  `sha256sum`. En Debian/Ubuntu podés instalarlos desde una terminal con
  `sudo apt install tar xz-utils coreutils`.
- **Destino**: `userApplicationDataDirectory/DiscNativePro/bin`; en Linux JUCE
  suele usar `~/.config`, por lo que normalmente queda en
  `~/.config/DiscNativePro/bin`. La app **no ejecuta sudo**.
- **Alternativa manual**: en Debian/Ubuntu ejecutá `sudo apt install ffmpeg` en
  una terminal para usar el paquete del sistema.
- **Si falla la instalación**: se muestra el error y se permite reintentar; no
  se indica que está listo. Revisá la conexión y los requisitos, corregí el
  problema y reintentá.

Esto no reemplaza las dependencias de YouTube: el **audio** se descarga en AAC
nativo con `yt-dlp`, sin necesitar `ffmpeg`; el **video en Linux** usa WebKitGTK
y los plugins de GStreamer. La **exportación MP3** usa LAME incluido, no `ffmpeg`.

## YouTube / Video

- Cada deck puede reproducir el video del clip de YouTube embebido (modo
  video) o solo el audio (modo audio) — configurable en Ajustes.
- En modo video el deck muestra el reproductor; el BPM/key no se analizan.
- **Video híbrido**: la imagen del navegador va muda y el audio entra por la
  bandeja, así que responde a CUE, preescucha (PFL), fader de volumen y
  crossfader de la controladora; hotcues y loops funcionan sobre ese audio real.
  Mientras el audio está en descarga, el video suena por el sistema y pasa al
  mixer apenas queda listo. Si la imagen se desfasa más de ~1,5 s, se
  re-sincroniza sola.
- **Una sola fuente de audio**: el video se silencia antes de que la bandeja
  empiece a sonar, así que al terminar la descarga no se escucha el audio
  duplicado ni con eco (corregido en la **1.5.1**). Si el traspaso no se puede
  confirmar, el video queda como única fuente en vez de sonar dos veces.
- **Botón Descargar** en los resultados de búsqueda: **Descargar** → **Listo**
  (el audio está en la caché temporal, por ejemplo porque cargaste el video en
  una bandeja) → **Guardado** (ya está en la carpeta de Descargas). Desde la
  **1.5.1**, al pulsarlo la canción aparece al instante en
  **Biblioteca → Descargas**, sin reiniciar la app; si ya estaba guardada no se
  vuelve a bajar de YouTube.
- La carpeta de Descargas de la app es `~/Music/DiscNativePro/Downloads` en
  macOS — **no** la `~/Downloads` del sistema. Se cambia en
  **Ajustes → General → Carpeta de descargas de YouTube**, y el guardado se
  activa con **Guardar descargas en disco** (activado por defecto).
- En **Modo Ondas** el video no se muestra (solo el indicador del deck).

## QRCodeDj (pedidos del público)

Desde la **1.6.0**, los invitados de tu evento **QRCodeDj** pueden pedir
canciones desde la web y la app las deja listas para mezclar sin tocar el mouse:

- **Configuración** (Ajustes → QRCodeDj): activá el toggle **"Activar pedidos
  del público"**, pegá el **token** del evento (botones **Guardar** / **Limpiar**;
  queda guardado en el llavero del sistema, Keychain en macOS) y ajustá el
  **intervalo de sondeo** y el **tiempo entre pedidos**. **"Probar conexión"**
  valida el token contra el servidor.
- **Flujo automático**: cuando el DJ aprueba el pedido en la web, la app lo
  reclama, busca la canción en YouTube, la descarga y la deja en
  **Biblioteca → Descargas**, en la playlist **"Pedidos QRCodeDj"** y en la
  **cola de Automix**. Solo se procesan pedidos de eventos activos (dentro de
  su ventana de fecha y hora).
- **Visibilidad**: una notificación flotante avisa cada paso y muestra
  **"Descargando N %"** mientras baja el audio (no se oculta hasta terminar).
  El panel **"Últimos pedidos"** de la misma pestaña lista el historial de la
  sesión con su estado (En cola / Buscando / Descargando / Lista / No
  disponible), el error si lo hubo y una barra de progreso.
- **Reporte a la web**: cada cambio de estado se refleja en el panel del
  evento (en cola → buscando → descargando → lista / no disponible), así los
  invitados ven cómo avanza su pedido.

## Actualizaciones

Desde **1.5.2**, si al iniciar hay una versión superior a la que estás ejecutando,
se muestra un aviso no bloqueante en la esquina inferior derecha. Reemplaza al
botón ACTUALIZAR de la barra superior y no interrumpe la mezcla.

- **Descargar** inicia la descarga y muestra el progreso. Si falla, el aviso
  permite **Reintentar**; los archivos incompletos se eliminan.
- **Recordar más tarde**, la **X** o **Escape** con el aviso enfocado lo ocultan
  durante esa sesión. Al volver a abrir la app se comprueba de nuevo.
- Cerrar el aviso no cancela una descarga en curso. No se permiten dos descargas
  de actualización simultáneas, aunque se inicien desde controles distintos.
- El aviso cambia entre español e inglés junto con el idioma de la app. Si no
  hay una versión nueva o la consulta falla, no aparece.

La app detecta cómo fue instalada y gestiona las actualizaciones según el canal:

- **macOS (DMG / .app)**: el aviso descarga y abre el paquete nuevo para que
  reemplaces la app. **Ajustes → Versión → Buscar actualizaciones** valida el
  feed firmado de Sparkle (EdDSA) y, desde la versión **1.5.3**, instala la
  actualización desde la propia app. Las versiones 1.5.2 y anteriores no
  incluyen la clave pública de Sparkle: hay que actualizarlas una vez a mano
  desde la web.
- **Windows (Setup.exe)**: la descarga se completa en segundo plano y se instala
  automáticamente al reiniciar la app ("Se instalará cuando la aplicación se
  reinicie").
- **Windows (Microsoft Store)**: no hay updater interno; Ajustes → Versión indica
  que las actualizaciones las gestiona la Store.
- **Linux (.deb)**: se actualiza desde el repositorio apt (`sudo apt upgrade`).
- **Linux (portable .tar.gz)**: al cerrar la app se reemplaza a sí misma por la
  versión nueva (con backup y relanzamiento automático).
- **Linux (AppImage)**: descargá el AppImage nuevo del release de GitHub y
  reemplazá el archivo (`chmod +x` si hace falta). El updater interno está
  pensado para el portable .tar.gz; en un AppImage la instalación se detecta
  como portable, así que conviene actualizar a mano.

## Atajos y sugerencias

- Doble clic en un knob lo vuelve a su valor por defecto.
- **Tooltips**: al pasar el mouse por los botones aparece su descripción, en
  español o inglés según el idioma elegido en Ajustes (se actualizan en
  caliente, sin reiniciar).
- Arrastrar un track desde la biblioteca a un deck lo carga; el deck izquierdo
  es Deck 1, el derecho Deck 2.
- El monitor de señales del modal MIDI muestra en vivo qué mensajes llega tu
  controladora — útil para diagnosticar.

## Solución de problemas

- **La app crasheaba al arrancar (errores de memoria intermitentes)**: defecto
  de JUCE 8.0.6 que se dispara cuando el dispositivo de entrada y el de salida
  por defecto son distintos (por ejemplo, un casco Bluetooth cuyo micrófono y
  salida se exponen con IDs separados): el combinador de audio escribía fuera
  de sus buffers y corrompía el heap. Corregido en la **1.6.0**: en macOS la
  app pide 0 canales de entrada cuando los IDs difieren, evitando el
  combinador. Coste asumido: en ese caso el micrófono no se activa; con un
  dispositivo único nada cambia.
- **La carpeta de stems daba «Acceso denegado», o no aparecían separaciones que ya
  estaban hechas (Windows/Linux, hasta la 1.6.0)**: la app escribía en
  `%APPDATA%\Application Support\DiscNativePro\stems`, un nivel de más que JUCE no
  espera y que la virtualización del paquete de la Microsoft Store vuelve
  problemática; además la biblioteca guardaba esa ruta absoluta, así que mover la
  carpeta a mano dejaba de mostrar todo lo separados. Desde la **1.6.1** la ruta es
  `%APPDATA%\DiscNativePro\stems` (`~/.config/DiscNativePro/stems` en Linux), con
  migración automática de lo ya separado y normalización de las rutas guardadas al
  leer la biblioteca. Si te sigue fallando, avisá si instalaste con el Setup.exe o
  desde la Store.
- **"requires macOS 13.3 o superior"**: la app usa un motor de IA embebido y
  binarios vendorizados que exigen macOS 13.3 (Ventura) o superior.
- **La app no abre en macOS (versión 1.4.0)**: defecto de empaquetado corregido
  en la versión 1.4.1. Descargá el DMG nuevo desde el release 1.4.1 y
  reemplazá la app; no hace falta desinstalar.
- **La app no abre en Windows (`0xc000007b` / `0xc0000135`, versiones
  1.4.0/1.4.1)**: faltaban las DLL de ONNX Runtime junto al ejecutable.
  Corregido en la 1.4.2: los paquetes ya las incluyen. No muevas el `.exe`
  solo a otra carpeta; llevá también `onnxruntime.dll` y
  `onnxruntime_providers_shared.dll`.
- **Los binarios de Linux (v1.4.2) no abren en Ubuntu 24.04 / Debian 13**:
  la imagen de CI cambió a Ubuntu 26.04 y los precompilados (tarball, `.deb`
  y AppImage) exigen glibc 2.43. Workaround: compilar desde fuente o usar
  Ubuntu 26.04. La corrección salió en la 1.4.3, con el build pineado a
  Ubuntu 24.04 (glibc ≥ 2.39: Ubuntu 24.04+, Debian 13+, Fedora 40+).
- **La pista suena más rápido/lento de lo esperado**: corregido desde la
  versión 1.3.3 (archivos 44.1 kHz vs 48 kHz). En la 1.4.2 se corrigió además
  un detune del modo 2 stems con archivos que no son 44.1 kHz. Si persiste,
  avisá con el formato del archivo y la placa de audio.
- **Descarga de YouTube falla**: revisá conexión; el error ahora se muestra en
  el deck. Un video ya en descarga no se vuelve a pedir (se reutiliza).
- **El video de YouTube suena duplicado o con eco al terminar la descarga**:
  corregido en la **1.5.1**. El audio del video y el de la bandeja ya no suenan
  a la vez: actualizá y volvé a cargar el video.
- **Descargué una canción de YouTube y no la veo en Descargas**: desde la
  **1.5.1** aparece al instante en **Biblioteca → Descargas**. Fijate que el
  botón diga **Guardado** (no **Listo**, que es solo caché temporal) y que
  **Ajustes → General → Guardar descargas en disco** esté activado. El archivo
  queda en `~/Music/DiscNativePro/Downloads`, no en la `~/Downloads` de macOS;
  la carpeta se cambia en **Ajustes → General → Carpeta de descargas de YouTube**.
- **"No se pudo iniciar el extractor yt-dlp" (macOS Apple Silicon)**: defecto
  de lanzamiento del proceso corregido en la versión 1.4.2; actualizá y
  reintentá la descarga.
- **No veo la fila STEMS**: desde la 1.5.0 ambos modelos vienen incluidos. Entrá a
  **Ajustes → General → Stems** para comprobar su estado; si falta alguno, usá el
  botón de recuperación (**"Descargar modelo 2-stem (33 MB)"** o **"Descargar modelo
  4-stem (171 MB)"**) con internet y recargá la pista al terminar. En Modo Completo,
  esperá a que termine el precálculo de la pista.
- **El crossfader central mueve los dos pitch**: eso hace **TEMPO BLEND**, que
  engancha el tempo de ambas bandejas según la posición del fader. Si no lo querés,
  apagá el botón TEMPO BLEND de la columna central (ojo: Automix lo enciende y no
  lo apaga solo al detenerse).
- **La controladora no responde**: "Escanear" en el modal MIDI, y probá
  "Importar Mixxx" si el fabricante está en el catálogo.
