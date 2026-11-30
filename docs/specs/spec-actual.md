# Spec: Valoración por estrellas por canción en la biblioteca local

- **Proyecto**: DiscNativePro (app de DJ nativa macOS, C++20 / JUCE 8)
- **Fecha**: 2026-11-29
- **Estado**: Especificación técnica cerrada — lista para Planner
- **Fuente del requerimiento**: "Quiero agregar una columna de valoracion por estrellas para cada cancion, que quede guardado en local"

---

## 1. Problema

La tabla de la biblioteca local (`LibraryComponent`, `juce::TableListBox`) muestra hoy 9 columnas: #, carátula, TÍTULO, ARTISTA, ÁLBUM, DURACIÓN, BPM, KEY y CARGAR. No existe forma de marcar ni recuperar una preferencia personal por canción: el DJ no puede distinguir sus temas fuertes de los de relleno, ni ordenar la biblioteca por esa preferencia. La metadata de audio del archivo (tags ID3) no es un lugar válido para esto: escribir tags modifica archivos del usuario y no todos los formatos lo soportan.

## 2. Alcance

### Incluye
1. Una **columna nueva VALORACIÓN / RATING** en la tabla de la biblioteca local, ubicada **entre KEY y CARGAR**.
2. **5 estrellas** por fila, valor entero **0–5**, donde **0 = sin valorar** (se dibujan 5 estrellas vacías).
3. **Clic en la estrella N** (1–5) asigna el valor N a esa canción.
4. **Clic en la estrella que ya representa el valor actual** vuelve a **0** (toggle para quitar la valoración). Regla explícita para que no queden valores imposibles de borrar.
5. **Vista previa al pasar el mouse**: al hacer hover sobre la estrella N se resaltan las estrellas 1..N sin guardar nada.
6. **Persistencia local** en el caché existente de la biblioteca (`library_cache.json` en el directorio de datos de la app, vía `LibraryCacheManager`), por **ruta completa canónica del archivo**. Sobrevive a reinicios y a reescaneos.
7. **Guardado inmediato** al hacer clic (no diferido), para que cerrar la app justo después no pierda el valor.
8. **Ordenamiento** por la columna: clic en el encabezado ordena ascendente/descendente por valor (0 primero en ascendente). Empates: orden estable (se conserva el orden previo).
9. **Bilingüe ES/EN** del encabezado vía `LanguageManager::trUtf8` ("VALORACIÓN" / "RATING"), integrado en `refreshLanguage()`.
10. La valoración es **única por canción**, compartida por todas las vistas que muestran esa canción (Todas las Pistas, carpeta, Descargas, playlist).

### Excluye
- Medias estrellas, decimales, escalas distintas de 0–5.
- Valoración por lote (selección múltiple) o desde el menú contextual.
- Escritura de la valoración en los tags ID3/MP4 del archivo.
- Filtro/búsqueda por valoración, listas "favoritos" o smart playlists por rating.
- Sincronización en la nube o exportación/importación del rating.
- Rating en las vistas USB, YouTube, SoundCloud y AI Match (tienen sus propios modelos y tablas).
- Migración de ratings desde otros softwares (Serato/Rekordbox/VirtualDJ).
- Rating en la cola de Automix o en la UI de los decks.

## 3. Decisiones cerradas (no re-decidir en implementación)

| # | Decisión | Motivo |
|---|---|---|
| D1 | Escala 0–5 entera, 0 = sin valorar | Estándar de bibliotecas de DJ; evita estado "nulo" separado. |
| D2 | Persistencia en `library_cache.json`, no en tags del archivo | No modifica archivos del usuario; reutiliza la capa ya existente. |
| D3 | Clave = `file.getFullPathName()` (igual que el resto del caché) | Consistencia con BPM/key/hotcues; cero migración. |
| D4 | El rating **no** se invalida por cambio de `modTime`/tamaño del archivo | Es dato del usuario, no metadata derivada; un retag del MP3 no debe borrar la valoración. |
| D5 | Clic en el valor actual → 0 | Permite deshacer sin menú contextual. |
| D6 | Columna nueva con id 9; CARGAR pasa a id 10 | La columna queda a la izquierda de CARGAR, que se mantiene como última. |
| D7 | Componente hijo por celda (`StarRatingComponent`), no dibujo + hit-test en `cellClicked` | Sigue el patrón ya usado por `LoadButtonsComponent`; evita calcular offsets de columna a mano. |
| D8 | El callback resuelve la fila **por ruta de archivo**, no por índice capturado | Evita escribir el rating en otra canción si la tabla se reordena o filtra entre la creación de la celda y el clic. |
| D9 | Guardado síncrono (`saveCache()`) en cada clic | Acción discreta y de baja frecuencia; el costo es despreciable. |

## 4. Arquitectura (C++ / JUCE 8)

Se tocan **una capa de datos y un componente de UI**. No hay hilos nuevos ni trabajo en el callback de audio.

```
LibraryCacheManager  [MODIFY]  ← rating por pista en el JSON local
  └─ CachedTrackMetadata.rating (int, 0–5)

LibraryComponent     [MODIFY]
  ├─ TrackItem.rating (int, 0–5)                      [NEW field]
  ├─ StarRatingComponent (clase interna, 5 estrellas) [NEW]
  ├─ columna 9 VALORACIÓN (CARGAR → 10)               [MODIFY]
  ├─ refreshComponentForCell()  → columna 9           [MODIFY]
  ├─ applySorting()             → case 9              [MODIFY]
  ├─ refreshLanguage()          → nombre de columna   [MODIFY]
  └─ addTrack()                 → leer rating del caché [MODIFY]
```

### Cambios por archivo

- `[MODIFY] src/services/LibraryCacheManager.h`
  - Campo nuevo en `CachedTrackMetadata`: `int rating { 0 };`
  - Métodos nuevos:
    - `int getRating(const juce::File& file);`
    - `void updateRating(const juce::File& file, int rating);`
- `[MODIFY] src/services/LibraryCacheManager.cpp`
  - `getRating()`: busca por `getFullPathName()` **sin** validar `modTime`/`size` (D4). Devuelve 0 si no hay entrada o si el valor guardado está fuera de 0–5 (saneamiento: `jlimit(0, 5, v)`).
  - `updateRating()`: sanea con `jlimit(0, 5, rating)`; si no existe entrada, crea una mínima con la misma firma de validez que `updateBpmAndKey()` (`title = getFileNameWithoutExtension()`, `modTime`, `size`); asigna `rating`; marca `isDirty`; llama `saveCache()` al salir del lock (D9).
  - `loadCache()`: leer `itemObj->getProperty("rating")` con default 0 y sanear.
  - `saveCache()`: escribir `itemObj->setProperty("rating", meta.rating)`.
  - `storeTrack()` no cambia; sigue copiando el struct completo, por lo que conserva `rating` si el llamador lo trae.
- `[MODIFY] src/ui/LibraryComponent.h`
  - `TrackItem`: `int rating { 0 };`
  - Declaración de la clase interna `class StarRatingComponent;` (definida en el .cpp, junto a `LoadButtonsComponent`).
- `[MODIFY] src/ui/LibraryComponent.cpp`
  - Definir `StarRatingComponent` (ver §6).
  - Columnas (constructor, ~línea 902): insertar
    `table.getHeader().addColumn("VALORACIÓN", 9, 104, 84, 130);` después de KEY y antes de CARGAR; **renumerar CARGAR a 10**.
  - `refreshComponentForCell()`: `if (columnId == 9)` crear/actualizar `StarRatingComponent` con la ruta de la fila y el valor actual; `if (columnId == 10)` mantener `LoadButtonsComponent` (solo cambia el número).
  - `refreshLanguage()`: `setColumnName(9, trUtf8("VALORACIÓN", "RATING"))` y `setColumnName(10, trUtf8("CARGAR", "LOAD"))`.
  - `applySorting()`: `case 9` compara `a.rating` vs `b.rating`.
  - `addTrack()`: en el camino de cache-hit, `item.rating = cachedMeta.rating;`. En el camino sin cache, `item.rating = LibraryCacheManager::getInstance().getRating(file);` (cubre archivos ya valorados cuyo `modTime` cambió, D4).
  - `paintCell()`: **no** dibuja nada para la columna 9 (la celda la cubre el componente hijo); `default:` ya lo cubre.
  - Callback de la celda: resuelve la fila por ruta y aplica el cambio (ver §5).

## 5. Modelo de datos

### En memoria (`TrackItem`)
| Campo | Tipo | Rango | Default |
|---|---|---|---|
| `rating` | `int` | 0–5 | 0 |

### Persistido (`CachedTrackMetadata` → `library_cache.json`)
| Clave JSON | Tipo | Rango | Default si falta |
|---|---|---|---|
| `rating` | número entero | 0–5 | 0 |

El objeto del JSON sigue siendo `{ "<ruta completa>": { ...campos..., "rating": N } }`. **Sin migración**: los archivos de caché existentes cargan con `rating = 0` por el default. Un `rating` inválido (negativo, >5, decimal truncado, string numérico) se sanea a `jlimit(0, 5, valor)`; un valor no numérico cae a 0.

## 6. UI / UX

### Columna
- **Posición**: entre KEY y CARGAR (id 9).
- **Ancho**: 104 px por defecto, mínimo 84, máximo 130 (cabe 5 estrellas de ~15 px + márgenes).
- **Encabezado**: "VALORACIÓN" (ES) / "RATING" (EN), ordenable.
- **Celda**: 5 estrellas alineadas a la izquierda con 4 px de margen; tamaño de estrella ~14 px; separación ~2 px.

### Estrellas
- **Llena** (1..rating): relleno dorado `#F5C518`.
- **Vacía** (rating+1..5): contorno `#3A4050`, sin relleno.
- **Hover** sobre la estrella N: las estrellas 1..N se dibujan con relleno `#F5C518` al 55 % de opacidad (preview), sin tocar el modelo.
- **Cursor**: mano (`PointingHandCursor`) sobre las estrellas.
- **Tooltip** (bilingüe, en el componente): ES "Valorar con N estrellas (clic de nuevo para quitar)" / EN "Rate N stars (click again to clear)". Se puede omitir si complica el layout, pero la regla de toggle (D5) debe quedar accesible por comportamiento.
- **Sin valoración**: 5 estrellas vacías; la fila no muestra ningún texto alternativo (no "—", no "0").

### Interacción
- **Clic izquierdo** en estrella N:
  1. `nuevo = (actual == N) ? 0 : N`
  2. Actualizar `rating` en **todas** las apariciones de esa ruta en `allTracks` y `filteredTracks`.
  3. `LibraryCacheManager::getInstance().updateRating(file, nuevo)` (guarda).
  4. Repintar la celda con el nuevo valor.
- **Clic derecho** en la celda: no cambia el rating; debe seguir abriendo el menú contextual de la fila (comportamiento actual de `cellClicked` con `isPopupMenu`).
- **Doble clic** en la celda: no debe cargar el deck (el doble clic de carga aplica a la fila; la celda de estrellas consume el evento).

## 7. Contratos internos

No hay API pública nueva ni cambios de protocolo. Contratos internos:

```cpp
// LibraryCacheManager (singleton existente)
int  getRating(const juce::File& file);          // 0 si no hay entrada; nunca lanza, nunca escribe
void updateRating(const juce::File& file, int rating); // sanea 0..5; persiste; thread-safe con cacheMutex
```

```cpp
// LibraryComponent::StarRatingComponent (clase interna, .cpp)
StarRatingComponent(juce::String trackPath,
                    int currentRating,
                    std::function<void(const juce::String& path, int newRating)> onRate);
void setRating(int newRating);   // refresca el dibujo sin callback
int  getRating() const;
```

Invariantes:
- `getRating()` nunca devuelve fuera de 0–5.
- `updateRating()` es idempotente para el mismo valor y persiste en el mismo llamado.
- `cacheMutex` se toma para leer/escribir el mapa; `saveCache()` se llama **fuera** del lock (evita el interbloqueo con el snapshot interno de `saveCache`).
- `StarRatingComponent` no guarda índices de fila: solo la ruta, así que un reordenamiento o filtro posterior no desvía la escritura (D8).

## 8. Casos borde

| # | Caso | Comportamiento requerido |
|---|---|---|
| B1 | Canción sin entrada en caché | 5 estrellas vacías, `rating = 0`; sin crash ni escritura. |
| B2 | Clic en estrella 3 con rating 0 | Queda en 3 y se guarda. |
| B3 | Clic en la estrella 3 con rating 3 | Vuelve a 0 y se guarda (D5). |
| B4 | Clic en estrella 5 con rating 2 | Sube a 5 (no acumula ni resta). |
| B5 | Hover sin clic | Solo preview visual; el JSON no cambia. |
| B6 | Cerrar la app inmediatamente después del clic | El valor está en disco (guardado síncrono, D9). |
| B7 | Reiniciar la app y reescanear la carpeta | La canción vuelve con su rating. |
| B8 | El archivo cambia (`modTime`/tamaño, p. ej. retag) | El rating **se conserva** (`getRating` ignora la validez de metadata, D4). |
| B9 | El archivo se mueve o renombra | La ruta nueva aparece sin valorar; el valor viejo queda huérfano en el JSON. Limitación aceptada (D3), fuera de alcance. |
| B10 | Filtro de búsqueda o cambio de carpeta activo al hacer clic | El rating se aplica a la canción clicada, no a la posición (D8). |
| B11 | Playlist que contiene la misma canción | Muestra y edita el mismo valor (clave por ruta, no por playlist). |
| B12 | Orden por VALORACIÓN con muchas filas en 0 | Orden estable: no se mezclan las filas entre sí más allá del criterio. |
| B13 | JSON de caché corrupto o ilegible | `loadCache()` ya aborta sin crash; la app arranca con ratings 0. No hay diálogo de error. |
| B14 | Disco lleno o JSON no escribible al guardar | `saveCache()` falla en silencio (patrón actual de `TemporaryFile`); la UI muestra el valor en memoria; no se pierde la sesión. |
| B15 | Clic derecho sobre las estrellas | No cambia el rating; abre el menú contextual de la fila. |
| B16 | Fila demo (`isDemo`) | Se puede valorar y persistir por su ruta como cualquier otra. |
| B17 | Cambio de idioma con la tabla abierta | El encabezado pasa a RATING/VALORACIÓN; los valores no cambian. |
| B18 | Ventana angosta | La columna respeta mínimo 84 px; el resto de columnas conserva sus anchos mínimos actuales. |
| B19 | Vistas USB / YouTube / SoundCloud / AI Match | Sin columna de valoración (fuera de alcance); sin errores. |
| B20 | Clic repetido rápido (doble clic en la misma estrella) | Cada clic aplica el toggle una vez; el estado final corresponde a un número par de clics = valor original. |

## 9. Criterios de aceptación (verificables)

1. **CA1** — La tabla de la biblioteca local muestra una columna "VALORACIÓN" entre KEY y CARGAR, con 5 estrellas vacías en canciones sin valorar.
2. **CA2** — Clic en la 4.ª estrella de una canción deja 4 estrellas llenas y persiste tras reiniciar la app.
3. **CA3** — Clic de nuevo en la 4.ª estrella devuelve la canción a 0 estrellas (todas vacías) y persiste tras reiniciar.
4. **CA4** — Clic en la 1.ª estrella con rating 5 baja a 1; clic en la 5.ª con rating 1 sube a 5.
5. **CA5** — El JSON `library_cache.json` contiene la clave `"rating"` con el valor entero esperado para la ruta de esa canción, y el resto de las claves de esa entrada no se pierden.
6. **CA6** — Ordenar por la columna VALORACIÓN agrupa las canciones por valor (ascendente: 0 primero; descendente: 5 primero) sin cambiar los valores.
7. **CA7** — Pasar el mouse por las estrellas resalta hasta la estrella apuntada y no modifica el valor guardado.
8. **CA8** — Clic derecho sobre la celda de estrellas no cambia el valor y abre el menú contextual de la fila.
9. **CA9** — La misma canción muestra el mismo rating en "Todas las Pistas", en su carpeta y en una playlist que la contiene; editarlo en una vista se refleja al volver a las otras.
10. **CA10** — Tras modificar el archivo de audio (cambiar `modTime` sin cambiar la ruta), el rating sigue visible al reiniciar y reescanear.
11. **CA11** — Cambiar el idioma de la app cambia el encabezado a "RATING"/"VALORACIÓN" y no altera los valores.
12. **CA12** — Las columnas previas siguen funcionando: CARGAR (1/2) carga el deck correcto, el orden por TÍTULO/ARTISTA/ÁLBUM/DURACIÓN/BPM/KEY es idéntico al de antes, y el menú contextual sigue operativo.
13. **CA13** — `cmake --build build` compila con **0 errores y 0 warnings**; luego se aplica la regla de relanzamiento del AGENTS.md del proyecto (`pkill -f DiscNativePro`, `open build/DiscNativePro_artefacts/Debug/DiscNativePro.app`, `pgrep -fl DiscNativePro`).

## 10. Plan de verificación

1. Compilar con `cmake --build build` (0 errores / 0 warnings) y relanzar la app según AGENTS.md.
2. Ejecutar CA1–CA12 en la UI con 3 pistas de prueba: una sin valorar, una valorada en 3 y una en 5.
3. Verificar el JSON con `python3 -m json.tool ~/Library/Application\ Support/DiscNativePro/library_cache.json` (o la ruta real de `getCacheFile()`): claves `rating` presentes y valores 0–5.
4. Repetir CA2/CA3 tras cerrar y reabrir la app.
5. Repetir CA10 tocando el archivo (`touch` sobre el MP3) y reescaneando la carpeta.
6. Verificar B7/B9 con una canción movida de carpeta (debe quedar sin valorar) y documentar la limitación en `walkthrough.md`.

## 11. Riesgos

- **R1 (bajo)**: la renumeración de CARGAR de 9 a 10 toca tres puntos (`addColumn`, `refreshComponentForCell`, `refreshLanguage`); si se olvida uno, los botones de carga desaparecen o el encabezado queda mal. Mitigación: CA12.
- **R2 (bajo)**: `saveCache()` dentro del lock produciría interbloqueo; el contrato exige llamarlo fuera (§7). Mitigación: revisión del Code Reviewer sobre ese punto.
- **R3 (bajo)**: componente por celda en tablas grandes — JUCE solo crea componentes para las filas visibles, igual que CARGAR hoy; sin impacto medible.
- **R4 (bajo)**: ratings huérfanos al mover/renombrar archivos; aceptado y documentado (B9). La limpieza de entradas huérfanas ya no existe en el caché actual y no se agrega en esta iteración.
- **R5 (medio)**: pérdida silenciosa si `saveCache()` falla por permisos; se acepta el comportamiento actual de la app (B14) para no abrir un diálogo en una acción de un clic.
