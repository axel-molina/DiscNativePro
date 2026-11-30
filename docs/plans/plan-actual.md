# Plan de ejecución — Columna VALORACIÓN (5 estrellas 0–5)

- **Spec**: `docs/specs/spec-actual.md` (2026-11-29, estado: cerrada)
- **Rama**: `axel-molina/p48-precision-waves`
- **Proyecto**: DiscNativePro (JUCE 8, C++20)
- **Regla de oro**: solo UI local + caché. No se tocan tags del archivo, `MidiMappingManager`, ni las vistas USB / YouTube / SoundCloud / AI Match.
- **Nota de estado del árbol**: hay cambios *no commiteados* de la feature anterior (buscador Midi Mapping: `src/midi/MidiMapping.cpp`, `src/ui/MidiMappingTableComponent.*`, `src/ui/SettingsModalComponent.cpp`). El gate T0 compila el árbol tal como está; si la baseline falla por ese trabajo previo, detenerse y avisar antes de tocar T1.

## Archivos (solo 4)

| Archivo | Tipo | Qué cambia |
|---|---|---|
| `src/services/LibraryCacheManager.h` | MODIFY | Campo `rating` en `CachedTrackMetadata`; declarar `getRating` / `updateRating` |
| `src/services/LibraryCacheManager.cpp` | MODIFY | Implementar `getRating` / `updateRating`; leer/escribir `rating` en `loadCache` / `saveCache` |
| `src/ui/LibraryComponent.h` | MODIFY | Campo `rating` en `TrackItem` |
| `src/ui/LibraryComponent.cpp` | MODIFY | `StarRatingComponent`, columna 9, CARGAR → 10, celda, callback, idioma, orden |

**Sin migraciones**: la clave `"rating"` es nueva en `library_cache.json`; los archivos existentes cargan con default 0 (spec §5). No hay schema SQL ni migración a preparar.

**Convención de gates**: cada tarea termina con `cmake --build build` → **0 errores, 0 warnings** (gate compilación), salvo donde se indique otro. Relanzamiento con auto-relaunch solo en T6.

---

## T0 — Baseline del árbol (no cambia código)

- [ ] `git branch --show-current` → debe ser `axel-molina/p48-precision-waves`
- [ ] `cmake --build build` → 0 errores / 0 warnings sobre el árbol actual (incluye los cambios pendientes de Midi Mapping)
- **Criterio**: build limpia y rama correcta. Si falla por trabajo previo, no avanzar; reportar al Fixer.

## T1 — Capa de datos: `LibraryCacheManager`

- [ ] **1.1** `LibraryCacheManager.h` — en `CachedTrackMetadata` (líneas 9–27) agregar `int rating { 0 };` (tras `key`, línea 16).
- [ ] **1.2** `LibraryCacheManager.h` — declarar junto a `updateHotCues` (línea 38):
  - `int getRating(const juce::File& file);`
  - `void updateRating(const juce::File& file, int rating);`
- [ ] **1.3** `LibraryCacheManager.cpp` — `getRating()`: lock `cacheMutex`; buscar por `file.getFullPathName()`; sin entrada → 0; devolver `jlimit(0, 5, static_cast<int>(v))`. **No** valida `modTime`/`size` (decisión D4: rating sobrevive a retags). Nunca lanza, nunca escribe.
- [ ] **1.4** `LibraryCacheManager.cpp` — `updateRating()`: mismo esqueleto de `updateHotCues()` (líneas 175–206): lock; si no existe entrada, crear la mínima (`title = getFileNameWithoutExtension()`, `modTime`, `size` — misma firma de validez); asignar `it->second.rating = jlimit(0, 5, rating)`; `isDirty = true`; **fuera del lock** llamar `saveCache()` de inmediato — guardado síncrono (D9), sin el throttle de 3 s que usan los demás updates.
- [ ] **1.5** `LibraryCacheManager.cpp` — `loadCache()` (línea ~307, tras `stemsDir`): `meta.rating = jlimit(0, 5, static_cast<int>(itemObj->getProperty("rating")));` — var no numérico cae a 0 por conversión de JUCE (spec §5).
- [ ] **1.6** `LibraryCacheManager.cpp` — `saveCache()` (línea ~347, tras `stemsDir`): `itemObj->setProperty("rating", meta.rating);`.
- **Gate**: compilación 0/0. (Round-trip JSON se verifica en T6/CA5.)

## T2 — Modelo en memoria + ingesta: `TrackItem`

- [ ] **2.1** `LibraryComponent.h` — en `TrackItem` (líneas 13–26) agregar `int rating { 0 };` (tras `isDemo`).
- [ ] **2.2** `LibraryComponent.cpp` — `addTrack()`, rama cache-hit (líneas 1219–1227): antes de `allTracks.push_back(item)` agregar `item.rating = cachedMeta.rating;`.
- [ ] **2.3** `LibraryComponent.cpp` — `addTrack()`, rama sin-cache: justo antes de `allTracks.push_back(item)` (línea 1350) agregar `item.rating = LibraryCacheManager::getInstance().getRating(file);` — cubre archivos cuyo `modTime` cambió y `getTrack` re-analizó (B8/CA10) y demos (B16).
- **Gate**: compilación 0/0.

## T3 — Columna 9 + renumeración CARGAR (riesgo R1)

> La renumeración toca **tres** puntos: `addColumn` (T3), `refreshComponentForCell` (T4), `refreshLanguage` (T5). Olvidar uno = CARGAR desaparece o mal posicionado (R1 → CA12).

- [ ] **3.1** Constructor, bloques de columnas (líneas 902–910). Después de KEY (línea 909) insertar:
  `table.getHeader().addColumn(juce::String::fromUTF8("VALORACIÓN"), 9, 104, 84, 130);`
  y renumerar la línea 910: `CARGAR` de id 9 → **id 10** (conserva `notSortable`).
- [ ] **3.2** `paintCell()`: **no** agregar case para columna 9 — `default:` (líneas 1744–1745) ya cubre: la celda la pinta el componente hijo.
- **Gate**: compilación 0/0 + visuales: CARGAR sigue siendo la última columna con sus botones 1/2, y el encabezado nuevo queda entre KEY y CARGAR (CA1, CA12, CA18).

## T4 — `StarRatingComponent` + celda

- [ ] **4.1** `LibraryComponent.cpp` — en el namespace anónimo, después de `LoadButtonsComponent` (líneas 36–68), definir:
  ```cpp
  class StarRatingComponent : public juce::Component
  {
  public:
      StarRatingComponent(juce::String trackPath, int currentRating,
                          std::function<void(const juce::String& path, int newRating)> onRate);
      void setRating(int newRating);
      int  getRating() const;
  private:
      void paint(juce::Graphics&) override;
      void mouseEnter/Move(const juce::MouseEvent&) override;
      void mouseExit(const juce::MouseEvent&) override;
      void mouseUp(const juce::MouseEvent&) override;

      juce::String trackPath;
      int rating { 0 };
      int preview { 0 };
      std::function<void(const juce::String&, int)> onRate;
  };
  ```
  Invariantes del contrato (spec §7): **no guarda índice de fila**, solo la ruta (D8); `getRating()` nunca devuelve fuera de 0–5; `setRating` refresca el dibujo sin disparar callback.
- [ ] **4.2** Dibujo (spec §6): 5 estrellas de ~14 px, margen izquierdo 4 px, separación ~2 px (star path con radio exterior ~7, interior ~3.2). Relleno 1..`rating` → `#F5C518`; vacías → contorno `#3A4050`. Hover (`preview = N`): 1..N con relleno `#F5C518` al 55 % de alfa, resto contorno; **no toca el modelo** (CA7/B5). `rating == 0 && preview == 0` → 5 contorno, sin texto alternativo.
- [ ] **4.3** Hover: `preview = juce::jlimit(1, 5, ceil((x - margen) / pasoDeEstrella))`; fuera del área → 0. Solo `repaint()`.
- [ ] **4.4** Clic izquierdo en `mouseUp` (`e.mods.isLeftButtonDown()`): `N` = estrella bajo el cursor; si `N > 0`: `onRate(trackPath, rating == N ? 0 : N)` (toggle D5). **Nada especial para doble clic**: cada `mouseUp` aplica el toggle → par de clics = valor original (B20).
- [ ] **4.5** Clic derecho en `mouseUp`: `forwardEventToParent(e)` → TableListBox abre el menú contextual de la fila (CA8/B15).
- [ ] **4.6** `setMouseCursor(juce::MouseCursor::PointingHandCursor)` en el constructor.
- [ ] **4.7** Tooltip: **omitir** (spec lo habilita; D5 queda accesible por comportamiento — clic en la misma estrella la vacía).
- [ ] **4.8** `refreshComponentForCell()` (líneas 1749–1767):
  - Rama `columnId == 9`: validación de rango de fila; `comp = static_cast<StarRatingComponent*>(existingComponentToUpdate)`; si es nullptr → `new StarRatingComponent(filteredTracks[row].file.getFullPathName(), filteredTracks[row].rating, [this](const juce::String& path, int newRating) { /* wiring T5 */ });` si ya existe → `comp->setRating(filteredTracks[row].rating)`; devolver `comp`.
  - Rama CARGAR: renumerar `columnId == 9` → **`columnId == 10`** (código interno idéntico, solo el número).
- **Gate**: compilación 0/0.

## T5 — Wiring del callback + bilingüe + orden

- [ ] **5.1** Callback `onRate` del paso 4.8:
  1. Recorrer `allTracks`: en todos los items con `file.getFullPathName() == path` → `item.rating = newRating`.
  2. Lo mismo en `filteredTracks`.
  3. `LibraryCacheManager::getInstance().updateRating(juce::File(path), newRating)` (persiste, D9).
  4. `table.updateContent(); table.repaint();` — re-sincroniza los `StarRatingComponent` visibles vía `setRating`.
  Resolución por ruta, nunca por índice (D8): B10/B11 — edición en una vista se refleja en todas (CA9).
- [ ] **5.2** `refreshLanguage()` (líneas 1087–1093): agregar `table.getHeader().setColumnName(9, LanguageManager::trUtf8("VALORACIÓN", "RATING"));` y renumerar la línea 1093 → `setColumnName(10, LanguageManager::trUtf8("CARGAR", "LOAD"));` (CA11/B17).
- [ ] **5.3** `applySorting()` (líneas 1968–2008): agregar antes del `default:`:
  ```cpp
  case 9: // VALORACIÓN
      if (a.rating < b.rating) res = -1;
      else if (a.rating > b.rating) res = 1;
      break;
  ```
  El `std::stable_sort` ya está en el lugar (línea 1973) → orden estable en empates (B12/CA6).
- **Gate**: compilación 0/0.

## T6 — Validación final

- [ ] **6.1** `cmake --build build` → 0 errores / 0 warnings.
- [ ] **6.2** Auto-relaunch según AGENTS.md del proyecto: `pkill -f DiscNativePro && open build/DiscNativePro_artefacts/Debug/DiscNativePro.app && pgrep -fl DiscNativePro`.
- [ ] **6.3** Correr CA1–CA12 en UI con 3 pistas de prueba (una sin valorar, una en 3, una en 5), siguiendo `spec.md` §10 — incluida la verificación del JSON con `python3 -m json.tool` sobre `getCacheFile()` (CA5) y CA10 con `touch` sobre el MP3 + reescaneo.
- [ ] **6.4** CA13 queda cubierta por 6.1 + 6.2.
- **Criterio**: los 13 CA en verde; ningún CA de la feature anterior roto (CA12).

---

## Mapa de aceptación → tarea

| Criterio | Tarea | Caso borde | Tarea |
|---|---|---|---|
| CA1 (columna entre KEY y CARGAR, 5 vacías) | T3+T4 | B1 (sin entrada en caché) | T1+T2 |
| CA2 (clic 4ª estrella persiste) | T4+T5 | B2 (0→3) | T5 |
| CA3 (toggle a 0) | T5 | B3 (3→0, D5) | T5 |
| CA4 (subir/bajar) | T5 | B4 (2→5) | T5 |
| CA5 (clavage JSON `rating`, resto intacto) | T1 | B5 (hover no escribe) | T4 |
| CA6 (orden estable por valor) | T5 | B6 (cierre inmediato, D9) | T1 |
| CA7 (hover sin mutar) | T4 | B7 (reinicio + reescaneo) | T1+T2 |
| CA8 (clic derecho → menú) | T4 | B8 (retag conserva rating, D4) | T1+T2 |
| CA9 (mismo valor en todas las vistas) | T5 | B9 (archivo movido → huérfano, aceptado) | T2 |
| CA10 (modTime ≠ pierde rating) | T1+T2 | B10 (clic con filtro activo) | T5 |
| CA11 (bilingüe) | T5 | B11 (playlist comparte valor) | T5 |
| CA12 (CARGAR y otros órdenes intactos) | T3+T5 | B12 (estable en 0) | T5 |
| CA13 (build 0/0 + relaunch) | T6 | B13/B14 (JSON corrupto / disco lleno, patrón actual) | T1 |
| — | — | B15 (clic derecho en estrellas) | T4 |
| — | — | B16 (demo valorable) | T2 |
| — | — | B17 (idioma con tabla abierta) | T5 |
| — | — | B18 (mínimo 84 px) | T3 |
| — | — | B19 (USB/YouTube/SC/AI sin columna) | T4 (nada que hacer: solo se toca la tabla local) |
| — | — | B20 (clics repetidos) | T4 |

## Riesgos (spec §11, mitigaciones asignadas)

| Riesgo | Impacto | Mitigación |
|---|---|---|
| R1 renumeración CARGAR 9→10 | CARGAR desaparece / mal header | Tres puntos nombrados (T3/T4/T5) + CA12 |
| R2 `saveCache()` dentro del lock | Interbloqueo | T1.4 lo exige fuera del lock; revisión Code Reviewer |
| R3 componente por celda en tablas grandes | Ninguno medible | JUCE solo crea celdas visibles (igual que CARGAR hoy) |
| R4 ratings huérfanos al mover archivos | Aceptado (B9) | Documentar en `walkthrough.md` en T6 |
| R5 silencio si `saveCache()` falla | Valor persiste solo en memoria esa sesión | Aceptado (B14); sin diálogo |