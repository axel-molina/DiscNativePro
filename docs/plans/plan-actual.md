# Plan de ejecución — Redimensionamiento interactivo de columnas por arrastre de divisoria

- **Spec**: `docs/specs/spec-actual.md` (2026-11-30, estado: cerrada)
- **Rama**: `axel-molina/p48-precision-waves` (verificada al planificar)
- **Proyecto**: DiscNativePro (JUCE 8, C++20)
- **Regla de oro**: solo encabezado de tabla (look + redimensionado) + persistencia en `settings.json`. No se tocan celdas (`StarRatingComponent`, `LoadButtonsComponent`), el modelo de datos, ni las vistas USB / YouTube / SoundCloud / AI (spec §2 Excluye).
- **Estado del árbol (verificado)**: limpio. La feature previa (columna VALORACIÓN id 9, CARGAR id 10) está commiteada en `f90349b`. Solo hay docs modificados y dirs no versionados (`.commandcode/`, `.gitnexus/`, `build-release/`) — el gate T0 no debe verse afectado por trabajo pendiente.

## Anclajes verificados contra el código real (no contra la spec)

- **Bloque de columnas**: `src/ui/LibraryComponent.cpp` líneas 1049–1058 (10 columnas). Máximos actuales: TÍTULO 350, ARTISTA 250, ÁLBUM 250, DURACIÓN 90, BPM 80, KEY 100, VALORACIÓN 130, CARGAR 85 — todos más angostos que los de la spec.
- **Colores del header ya fijados** (líneas 1059–1060): `backgroundColourId` = `#101218`, `textColourId` = `#8E95A5`. El draw nuevo debe resolverlos con `header.findColour(...)` para que esos `setColour` sigan valiendo (no hardcodear nada diferente).
- **El header de la tabla NO tiene LookAndFeel propio hoy**: `DjLookAndFeel` solo vive en decks/crossfader (membres en `CenterColumnComponent`, `ChannelStripComponent`, `DeckComponent`). Hay que asignarlo al header en T2 (riesgo R5).
- `refreshLanguage()` (línea 1235): **sin cambios** — ya tiene `setColumnName` 3–6, 9 y 10.
- `applySorting()` (línea 2166): **sin cambios** — ya trae `case 9` VALORACIÓN.
- `refreshComponentForCell()` (línea 1901): **sin cambios** — col 9 = VALORACIÓN (1903), CARGAR = 10 (1949).
- `AudioEngine::getSettingsFile()` (`src/audio/AudioEngine.h:72`, cpp:230) → `~/Library/Application Support/DiscNativePro/settings.json` (coincide con CA9). Patrón de merge existente que respeta el resto del JSON: `AudioEngine.cpp:59–65` — reutilizar el mismo estilo.
- `UiPalette::accentBright` = **#8FB3D9** (azul acero, no el cian #38BDF8 que cita la spec): usar la constante del proyecto — la spec dice "UiPalette::accentBright … o acento brillante", y esta constante es la que cumple.
- `UiPalette` **no tiene** `borderDark` (verificado por búsqueda): la divisoria usa el literal `juce::Colour::fromRGB(38, 43, 56)` de la spec.
- Fuente de UI del proyecto: **Sora** (`src/ui/AppFonts.cpp:22–23`) — la que usa el resto de la cabecera.
- `DjLookAndFeel` define hoy solo sliders y botones (ctor `DjLookAndFeel.cpp:4–9`); ninguna `drawTableHeader*` ni en `AppLookAndFeel` (`juce::LookAndFeel_V4`) → confirmado el gap que arranca la spec.

## Archivos (4 + walkthrough)

| Archivo | Tipo | Qué cambia |
|---|---|---|
| `src/ui/DjLookAndFeel.h` | MODIFY | declarar `drawTableHeaderBackground`, `drawTableHeaderColumn`, setter/estado de la frontera en hover |
| `src/ui/DjLookAndFeel.cpp` | MODIFY | implementar ambos draws (fondo, texto, flecha de orden, divisoria, highlight) |
| `src/ui/LibraryComponent.h` | MODIFY | heredar `juce::TableHeaderComponent::Listener` + `juce::MouseListener`; miembro con el LF del header; métodos de persistencia |
| `src/ui/LibraryComponent.cpp` | MODIFY | ctor: LF + anchos/rangos + flags D9 + listener/restore; `saveColumnLayout`/`restoreColumnLayout`; debounce; handlers de mouse |
| `walkthrough.md` | MODIFY | documentar cambios y verificaciones (requisito de `AGENTS.md` §2) |

**Sin migraciones**: la clave `"libraryColumnLayout"` es nueva en `settings.json`; archivos sin la clave arrancan con defaults (B7). No hay schema ni migración que preparar.

**Convención de gates**: cada tarea termina con `cmake --build build` → **0 errores, 0 warnings**. Auto-relaunch solo en T5 (regla de `AGENTS.md` §2).

---

## T0 — Baseline del árbol (no cambia código)

- [ ] `git branch --show-current` → debe ser `axel-molina/p48-precision-waves`
- [ ] `cmake --build build` → 0 errores / 0 warnings sobre el árbol actual
- **Criterio**: build limpia y rama correcta. Si falla, detenerse y reportar al Fixer (no es trabajo de esta spec).

## T1 — `DjLookAndFeel`: draw del encabezado (sin cambio visible aún)

- [ ] **1.1** `DjLookAndFeel.h` — declarar (firmas de spec §5.1):
  - `void drawTableHeaderBackground(juce::Graphics& g, juce::TableHeaderComponent& header) override;`
  - `void drawTableHeaderColumn(juce::Graphics& g, juce::TableHeaderComponent& header, const juce::String& columnName, int columnId, int width, int height, bool isMouseOver, bool isMouseDown, int columnFlags) override;`
  - `void setHoveredBoundaryColumn(int columnId);` + miembro `int hoveredBoundaryColumn { -1 };`
- [ ] **1.2** `drawTableHeaderBackground(g, header)`: relleno con `header.findColour(juce::TableHeaderComponent::backgroundColourId)` (devuelve `#101218` gracias al `setColour` del ctor) + línea inferior horizontal 1 px `juce::Colour::fromRGB(32, 36, 48)` en `y = header.getHeight() - 1` (spec §5).
- [ ] **1.3** `drawTableHeaderColumn(g, header, name, colId, w, h, isOver, isDown, flags)`:
  - **Base copiada de `LookAndFeel_V4::drawTableHeaderColumn`** (relleno, hover-fill, texto fuente Sora regular con padding izquierdo ~8 px, color `header.findColour(TableHeaderComponent::textColourId)`, **blanco si la columna está ordenada**, flecha de orden 6 px si `flags & (sortedForwards|sortedBackwards)`). No reinventar el estilo: copiar el trazo base y sumarle las dos líneas nuevas.
  - **Divisoria** (solo si no es la última columna visible): trazo vertical 1 px en `x = w - 1`, de `y = 3` a `y = h - 4` (márgenes D2), color `juce::Colour::fromRGB(38, 43, 56)`.
  - **Highlight**: si `colId == hoveredBoundaryColumn` **o** `isDown` (arrastre activo en esa columna) → mismo trazo en `UiPalette::accentBright` (#8FB3D9).
- **Gate**: compilación 0/0. (Aún no se ve nada: el header sigue con el LF por defecto hasta T2.)

## T2 — LF en el header + rangos amplios + D9 (riesgo R5)

- [ ] **2.1** `LibraryComponent.h` — miembro `juce::ReferenceCountedObjectPtr<DjLookAndFeel> headerLookAndFeel;` (basta declaración adelanta `class DjLookAndFeel;`; el include va en el `.cpp`). En el ctor de `LibraryComponent.cpp`, junto a `table.setModel(this);` (línea 1047): `headerLookAndFeel = new DjLookAndFeel(); table.getHeader().setLookAndFeel(headerLookAndFeel.get());` — **solo el header**. Jamsu no aplicar `table.setLookAndFeel(...)` sobre el table entero: los botones "1"/"2" de CARGAR y las estrellas tendrían el estilo de `drawButtonBackground` de DjLookAndFeel (regresión, CA7).
- [ ] **2.2** Reescribir el bloque 1049–1058 con los valores de spec §2.4 (ancho inicial, min, max) y flags **explícitos** en las 10 columnas (D9 desactiva `draggable` — hoy 1/2/10 pasan solo `notSortable` y 3–9 heredan el default de JUCE, que incluye reorder por drag):
  - Col 1 `#`: 38 / 28 / 55 — `notSortable | notDraggable`
  - Col 2 Carátula: 34 / 28 / 45 — `notSortable | notDraggable`
  - Col 3 TÍTULO: 200 / 100 / 900 — `visible | resizable | sortable | notDraggable`
  - Col 4 ARTISTA: 140 / 80 / 600 — ídem
  - Col 5 ÁLBUM: 130 / 70 / 500 — ídem
  - Col 6 DURACIÓN: 68 / 50 / 130 — ídem
  - Col 7 BPM: 62 / 48 / 120 — ídem
  - Col 8 KEY: 76 / 55 / 130 — ídem
  - Col 9 VALORACIÓN: 104 / 84 / 160 — ídem
  - Col 10 CARGAR: 74 / 68 / 110 — `notSortable | notDraggable`
  - Conservar las dos líneas `setColour` del header (1059–1060) tal cual.
- **Gate**: compilación 0/0 (verificación visual queda en T5.3 para no relanzar en cada tarea).

## T3 — Hover + doble clic: `MouseListener` sobre el header

- [ ] **3.1** `LibraryComponent.h` — heredar también `public juce::MouseListener`; declarar `void mouseDown / mouseMove / mouseExit (const juce::MouseEvent&) override;` + miembros `int hoveredBoundaryColumn { -1 };`, `juce::Time lastBoundaryClick;`, `juce::Point<int> lastBoundaryClickPos;`
- [ ] **3.2** Ctor, después de 2.1: `table.getHeader().addMouseListener(this, juce::MouseListener::receivesAllEvents);` — y en el dtor: `table.getHeader().removeMouseListener(this);`
- [ ] **3.3** Helper privado `int boundaryColumnFromX(int x) const`: recorre las columnas visibles acumulando x desde 0 con `header.getColumnCount()`, `header.getColumnIdentifier(i)` y `header.getColumnWidth(id)` (API pública de JUCE 8); devuelve el id de la columna cuyo **borde derecho** dista ≤ 3 px de x (el `draggableDistance` de la spec §1), o −1. ponytail: si algún getter resultara no público, mantener en T2 un array de bordes conocidos — decisión del Coder en el gate de compilación.
- [ ] **3.4** `mouseMove`/`mouseEnter`/`mouseDrag`: `auto col = boundaryColumnFromX(e.x);` si `col != hoveredBoundaryColumn` → asignar, `headerLookAndFeel->setHoveredBoundaryColumn(col)`, `table.getHeader().repaint()`. Cursor: `MouseCursor (col >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor).show();` (JUCE ya lo hace sobre la frontera; aquí se garantiza CA2 en toda la zona de grabación).
- [ ] **3.5** `mouseExit`: reset a −1 + `repaint()` del header.
- [ ] **3.6** `mouseDown`: si `boundaryColumnFromX(e.x) >= 0` y es **doble clic** (≤ 400 ms y ≤ 5 px del último `mouseDown` en la frontera) → `table.getHeader().setColumnWidth(col, anchoInicial[col]);` con el mapa de defaults de 2.2 (B11/CA — el `tableColumnsResized` de T4 persiste solo). Simple clic en la frontera: **no hacer nada** — el resize es del propio JUCE. Down en el cuerpo de la columna (fuera de ±3 px del borde): **no tocar nada** — el sort por clic de JUCE continúa intacto (B3/CA6).
- **Gate**: compilación 0/0.

## T4 — Persistencia: `TableHeaderComponent::Listener` + save/restore + debounce (riesgos R2, R3)

- [ ] **4.1** `LibraryComponent.h` — heredar `public juce::TableHeaderComponent::Listener`; declarar los 4 overrides (`tableColumnsResized` con efecto; los otros 3 no-op con comentario: D9 desactiva reorder y el sort no altera anchos), `void saveColumnLayout();`, `void restoreColumnLayout();` + miembros `bool suppressLayoutSave { false };` y `juce::Timer layoutSaveTimer;` (o flag en el `Timer` existente si resulta más corto — una sola vía, no ambas).
- [ ] **4.2** Ctor: orden estricto — bloque de columnas (T2) → `table.getHeader().addListener(this);` con `suppressLayoutSave = true` → `restoreColumnLayout()` → `suppressLayoutSave = false;` (todo antes de `refreshLanguage()`, ~línea 1163, para que los nombres de idioma se repintan sobre los restaurados). Dtor: `table.getHeader().removeListener(this);` + flush final `saveColumnLayout()` (cubre Cmd+Q dentro de los 300 ms del debounce — B6/CA8).
- [ ] **4.3** `saveColumnLayout()`: `auto layoutStr = table.getHeader().toString();` (D5) → escribir la clave `"libraryColumnLayout"` en `AudioEngine::getSettingsFile()` **respetando las demás claves** (mismo patrón de merge que `AudioEngine.cpp:59–65`). Si el JSON existente no parsea, no tocar el archivo y `logWarning` — nunca crash (B8).
- [ ] **4.4** `restoreColumnLayout()`: leer la clave; **validar ANTES** de llamar `restoreFromString` (D7/B8): string no vacío, contiene las 10 ids 1–10, y cada ancho dentro de [min, max] de T2.2. Si no valida → **no llamar** `restoreFromString` (internamente borra columnas con un string corrupto; quedarse con los defaults de `addColumn`). Si valida → `table.getHeader().restoreFromString(layoutStr);` (B7: clave ausente → defaults, sin advertencias).
- [ ] **4.5** `tableColumnsResized(header)`: si `!suppressLayoutSave` → re-arman `layoutSaveTimer` (**300 ms**, D6: una sola escritura al soltar el arrastre, sin I/O por píxel). El callback del timer ejecuta `saveColumnLayout()`. Las otras 3 notificaciones: no-op.
- **Gate**: compilación 0/0.

## T5 — Build final + auto-relaunch + verificación CA/B

- [ ] **5.1** `cmake --build build` → 0 errores / 0 warnings (CA13).
- [ ] **5.2** Auto-relaunch, regla de `AGENTS.md` §2: `pkill -f DiscNativePro || true` → esperar 1 s → `open "build/DiscNativePro_artefacts/Debug/DiscNativePro.app"` → `pgrep -fl DiscNativePro` (CA14).
- [ ] **5.3** Correr **CA1–CA12** y **B1–B15** de spec §10 en la app, en este orden práctico: divisores + hover (CA1, CA2) → arrastre TÍTULO hasta 500/900 y hasta el mínimo (CA3, CA4, B1, B2) → sort por clic (CA6/B3) + sin reorder (CA5) → estrellas y botones 1/2 intactos (CA7/B5) → doble clic en divisoria (B11) → cambio de idioma con anchos personalizados (CA11/B9) → cerrar + reabrir (CA8/B6) → inspeccionar `cat ~/Library/Application\ Support/DiscNativePro/settings.json` (CA9) → borrar la clave y reabrir (CA10) → resize de ventana con total sobrepasando el área (B10, scroll horizontal nativo de `TableListBox` — sin código) → resize durante reproducción (B13) y con filtro activo (B14) → cambio de vista USB/YouTube y vuelta a Local (B15).
- [ ] **5.4** Documentar cambios y verificaciones en `walkthrough.md` (requisito de `AGENTS.md` §2).
- **Criterio**: CA1–CA14 en verde; sin regresión en estrellas, orden ni vistas ajenas.

---

## Mapa de aceptación → tarea

| Criterio | Tarea | Caso borde | Tarea |
|---|---|---|---|
| CA1 (divisoria en cada header) | T1+T2 | B1 (min sin colapso) | T2 |
| CA2 (cursor + highlight en hover) | T1+T3 | B2 (max suave) | T2 |
| CA3 (TÍTULO hasta 900 px) | T2 | B3 (clic central = sort) | intacto, verif. T5 |
| CA4 (no bajar del min) | T2 | B4 (clic en divisoria = solo resize) | T3.3/T3.6 |
| CA5 (drag no ordena ni reordena) | T2 (D9) | B5 (celdas se reacomodan) | sin céd. T5 |
| CA6 (sort por clic intacto) | sin céd. T5 | B6 (reinicio conserva) | T4 |
| CA7 (estrellas + botones OK) | T2.1 (LF solo header) | B7 (settings inexistente) | T4.4 |
| CA8 (persiste tras Cmd+Q) | T4 | B8 (settings corrupto/viejo) | T4.4 |
| CA9 (clave en settings.json) | T4 | B9 (idioma preserva anchos) | T4.2 |
| CA10 (clave ausente → defaults) | T4 | B10 (ventana → scroll H) | T5 (nativo JUCE) |
| CA11 (idioma preserva + renombra) | sin céd. (T5) | B11 (doble clic = reset) | T3.6 |
| CA12 (# y Carátula compactos) | T2 | B12 (arrastre violento) | T2 + T5 |
| CA13 (build 0/0) | T5.1 | B13 (audio sin corte) | sin toca; T5 |
| CA14 (auto-relaunch) | T5.2 | B14 (con filtro activo) | sin toca; T5 |
| — | — | B15 (cambio de vista → vuelta) | T4 |

## Riesgos (spec §11 + hallados al planificar)

| Riesgo | Impacto | Mitigación |
|---|---|---|
| R1 el override pierde el texto/flecha de order actual | UX | T1.3: base copiada de `LookAndFeel_V4::drawTableHeaderColumn`; check visual T5.3 |
| R2 `restoreFromString` sobre string corrupto **borra las columnas** (llama `clear` internamente) | tabla rota al arrancar | T4.4: pre-validar ANTES de llamar; si no valida, no llamar |
| R3 escrituras a disco por píxel durante el drag (I/O thrashing) | latencia | T4.5: debounce 300 ms + flush en dtor (D6) |
| R4 doble clic en la frontera cae también en la zona de sort | reset + sort indeseado | T3.6: reset solo dentro de ±3 px del borde derecho (misma zona que el resize de JUCE) |
| R5 `setLookAndFeel` sobre el table entero re-estrella los botones "1"/"2" y las estrellas | regresión CA7 | T2.1: LF **solo** en `table.getHeader()` |