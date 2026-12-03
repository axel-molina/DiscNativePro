# Spec: Redimensionamiento interactivo de columnas por arrastre de línea divisoria con persistencia local

- **Proyecto**: DiscNativePro (aplicación de DJ nativa para macOS, C++20 / JUCE 8)
- **Fecha**: 2026-11-30
- **Rama git**: `axel-molina/p48-precision-waves`
- **Estado**: Especificación técnica cerrada — lista para Planner y Coder
- **Fuente del requerimiento**: "Me gustaría que las columnas se pudieran cambiar de tamaño arrastrando la línea que las limita"

---

## 1. Problema y Diagnóstico Técnico

En la tabla principal de canciones de la biblioteca (`LibraryComponent`, basada en `juce::TableListBox`), los encabezados de columna (`juce::TableHeaderComponent`) presentan tres limitaciones críticas de usabilidad:

1. **Línea divisoria invisible**: El LookAndFeel actual (`AppLookAndFeel` y `DjLookAndFeel`) no implementa el método `drawTableHeaderColumn`. Por ello, JUCE utiliza su renderizado básico por defecto (`LookAndFeel_V2::drawTableHeaderColumn`), el cual rellena una superficie plana continua sin dibujar líneas verticales de separación entre columnas. El usuario no percibe visualmente "la línea que las limita".
2. **Hit target y affordance táctil deficiente**: Sin un separador visible, el usuario desconoce dónde posicionar el cursor para cambiar el tamaño. Aunque JUCE internamente detecta la frontera a ±3 píxeles (`draggableDistance = 3`), al no haber guía visual ni highlight al pasar el puntero, resulta casi imposible acertar al área de arrastre sin frustración.
3. **Límites máximos (`maxWidth`) excesivamente angostos**: En `LibraryComponent.cpp`, columnas clave tienen topes artificiales muy bajos (TÍTULO a 350 px, ARTISTA a 250 px, ÁLBUM a 250 px). En pantallas medianas y grandes (retina, 2K, 4K), los nombres largos se truncan con puntos suspensivos aun cuando el usuario intenta expandir la columna.
4. **Cero persistencia local**: Actualmente los anchos de columna son estáticos y efímeros; están codificados en duro en el constructor de `LibraryComponent`. Si el usuario redimensiona una columna, la configuración se pierde al reiniciar la aplicación o recrear el componente.

---

## 2. Alcance

### Incluye
1. **Líneas divisorias visibles en encabezados**:
   - Dibujo explícito de una línea divisoria vertical al extremo derecho de cada columna del encabezado (`x = width - 1`).
   - Altura estética con márgenes superior e inferior de 3 píxeles (no toca los bordes superior/inferior para un acabado visual limpio y moderno tipo DJ console).
   - Color base discreto acorde a la paleta nocturna (`juce::Colour::fromRGB(38, 43, 56)` o `UiPalette::borderDark`).
2. **Feedback visual interactivo (Hover & Drag Highlight)**:
   - Al posicionar el mouse en la zona de la línea divisoria o mientras se arrastra, la línea se resalta con un brillo nítido (`UiPalette::accentBright` / cian `#38BDF8` o acento brillante).
   - El cursor del mouse cambia inequívocamente a `juce::MouseCursor::LeftRightResizeCursor`.
3. **Redimensionamiento fluido en tiempo real**:
   - Arrastrar la línea divisoria hacia la izquierda o derecha recalcula el ancho de la columna en tiempo real, respetando los límites mínimos (`minWidth`) y máximos (`maxWidth`).
   - Las filas de la tabla y los componentes internos (`StarRatingComponent`, `LoadButtonsComponent`, thumbnails de carátula) se reacomodan inmediatamente sin saltos ni glitches gráficos.
4. **Ampliación de límites mínimos y máximos**:
   - `#` (id 1): Ancho inicial 38 px | Mínimo 28 px | Máximo 55 px (columna fija / número de pista).
   - Carátula (id 2): Ancho inicial 34 px | Mínimo 28 px | Máximo 45 px (miniatura fija).
   - TÍTULO (id 3): Ancho inicial 200 px | Mínimo 100 px | Máximo 900 px (permite títulos largos).
   - ARTISTA (id 4): Ancho inicial 140 px | Mínimo 80 px | Máximo 600 px.
   - ÁLBUM (id 5): Ancho inicial 130 px | Mínimo 70 px | Máximo 500 px.
   - DURACIÓN (id 6): Ancho inicial 68 px | Mínimo 50 px | Máximo 130 px.
   - BPM (id 7): Ancho inicial 62 px | Mínimo 48 px | Máximo 120 px.
   - KEY (id 8): Ancho inicial 76 px | Mínimo 55 px | Máximo 130 px.
   - VALORACIÓN (id 9): Ancho inicial 104 px | Mínimo 84 px | Máximo 160 px (alberga las 5 estrellas completas sin truncamiento).
   - CARGAR (id 10): Ancho inicial 74 px | Mínimo 68 px | Máximo 110 px (alberga botones 1 y 2).
5. **Persistencia local automática en `settings.json`**:
   - `LibraryComponent` implementa `juce::TableHeaderComponent::Listener` y escucha el evento `tableColumnsResized`.
   - El diseño de columnas se guarda en el archivo de configuración global `settings.json` (obtenido vía `AudioEngine::getSettingsFile()`), bajo la propiedad `"libraryColumnLayout"` serializada mediante `table.getHeader().toString()`.
   - Al inicializar `LibraryComponent`, se restaura la disposición guardada mediante `table.getHeader().restoreFromString(...)`.
   - Si la cadena guardada está corrupta o no coincide en columnas, se descarta de forma segura y se restauran los anchos predeterminados.
6. **Doble clic en la línea divisoria**:
   - Doble clic sobre la línea separadora restablece la columna a su ancho predeterminado de fábrica (reset ergonómico).
7. **Estabilidad del orden de columnas**:
   - Desactivación de reordenamiento de columnas por arrastre (`draggable`), asegurando que las columnas permanezcan fijas en su orden lógico (#, Carátula, Título, Artista, Álbum, Duración, BPM, Key, Valoración, Cargar) para evitar colisiones entre el arrastre de cabecera y el arrastre de línea divisoria.
8. **Bilingüismo y compatibilidad íntegra**:
   - Los títulos siguen respondiendo a `LanguageManager::trUtf8` sin que el cambio de idioma altere los anchos guardados por el usuario.

### Excluye
- Menú emergente de activación/desactivación de visibilidad de columnas (ocultar columnas).
- Reordenamiento arbitrario del orden de columnas (arrastrar para mover la columna Artista antes que Título).
- Persistencia separada para las tablas de YouTube, SoundCloud o USB (estas conservan su comportamiento modular independiente).
- Auto-ajuste automático por scanning síncrono del ancho de texto de toda la base de datos (impacto en rendimiento).

---

## 3. Decisiones Técnicas Cerradas (D1–D10)

| # | Decisión | Justificación Técnica |
|---|---|---|
| **D1** | Implementar `drawTableHeaderColumn` en `DjLookAndFeel` | Centraliza el estilo visual DJ en el LookAndFeel del proyecto. Dibuja el fondo del encabezado, el texto estilizado, la flecha de ordenamiento y la línea divisoria vertical explícita en `width - 1`. |
| **D2** | Separador vertical con margen superior/inferior de 3 px | Una línea que va desde `y = 3` hasta `y = height - 4` evita que el separador toque los bordes de la barra, logrando una estética moderna y profesional idéntica a software DJ líder (Serato / Traktor). |
| **D3** | Highlight reactivo en hover y arrastre de la línea | Brinda feedback inmediato al usuario de que la línea es interactiva y está siendo manipulada. |
| **D4** | Ancho de columna persistido en `settings.json` (clave `"libraryColumnLayout"`) | Reutiliza la infraestructura de settings existente (`AudioEngine::getSettingsFile()`); no contamina la metadata de canciones (`library_cache.json`). |
| **D5** | Serialización nativa con `TableHeaderComponent::toString()` y `restoreFromString()` | Formato probado y estándar de JUCE que almacena IDs, anchos y estados de forma compacta y libre de errores manuales de parsing. |
| **D6** | Guardado disparado en `tableColumnsResized` con debounce o diferido al finalizar el drag | Evita escrituras excesivas a disco en cada píxel de arrastre; persiste al soltar el mouse o con debounce de temporizador. |
| **D7** | Sanity check al restaurar `restoreFromString` | Si el string almacenado no contiene todas las columnas requeridas (por ejemplo, configuración vieja anterior a la columna de VALORACIÓN), se ignoran los datos obsoletos y se aplican los anchos estándar limpios. |
| **D8** | Columnas `#` y Carátula marcadas como `notResizableOrSortable` o límites rígidos | Los números de fila y las carátulas son elementos compactos de dimensiones estandarizadas que no deben desbordarse ni encogerse indebidamente. |
| **D9** | Desactivar flag `draggable` en `addColumn` | Evita que un intento de arrastrar la línea divisoria mueva la posición de la columna completa en la tabla, previniendo confusión. |
| **D10** | Conservación del ordenamiento por clic en encabezado | Las columnas con `sortable` siguen respondiendo al clic simple para ordenar ascendente/descendente; el redimensionamiento solo se activa cuando el puntero interactúa con la línea limítrofe. |

---

## 4. Arquitectura y Componentes (C++20 / JUCE 8)

```
┌─────────────────────────────────────────────────────────────┐
│                      DjLookAndFeel                          │
│  - drawTableHeaderBackground(g, header)                    │
│  - drawTableHeaderColumn(g, header, name, colId, w, h, ...) │
│    └─ Traza línea divisoria en x = w - 1                    │
│    └─ Traza highlight si isMouseOver / resizing             │
└──────────────────────────────┬──────────────────────────────┘
                               │
                               ▼
┌─────────────────────────────────────────────────────────────┐
│                    LibraryComponent                         │
│  implements juce::TableHeaderComponent::Listener            │
│  - tableColumnsResized(TableHeaderComponent*) override       │
│  - saveColumnLayoutToSettings()                             │
│  - loadColumnLayoutFromSettings()                           │
│  - table.getHeader().addListener(this)                      │
│                                                             │
│  TableListBox table                                         │
│  ├─ Col 1:  #           (w: 38,  min: 28, max: 55)          │
│  ├─ Col 2:  Carátula    (w: 34,  min: 28, max: 45)          │
│  ├─ Col 3:  TÍTULO      (w: 200, min: 100, max: 900)       │
│  ├─ Col 4:  ARTISTA     (w: 140, min: 80,  max: 600)       │
│  ├─ Col 5:  ÁLBUM       (w: 130, min: 70,  max: 500)       │
│  ├─ Col 6:  DURACIÓN    (w: 68,  min: 50,  max: 130)       │
│  ├─ Col 7:  BPM         (w: 62,  min: 48,  max: 120)       │
│  ├─ Col 8:  KEY         (w: 76,  min: 55,  max: 130)       │
│  ├─ Col 9:  VALORACIÓN  (w: 104, min: 84,  max: 160)       │
│  └─ Col 10: CARGAR      (w: 74,  min: 68,  max: 110)       │
└──────────────────────────────┬──────────────────────────────┘
                               │
                               ▼
┌─────────────────────────────────────────────────────────────┐
│                  AudioEngine::getSettingsFile()             │
│  settings.json -> "libraryColumnLayout": "<juce_header_str>"│
└─────────────────────────────────────────────────────────────┘
```

---

## 5. Modificaciones Detalladas por Archivo

### 1. `[MODIFY] src/ui/DjLookAndFeel.h`
- Agregar la declaración de los métodos virtuales de encabezado de tabla:
  ```cpp
  void drawTableHeaderBackground(juce::Graphics& g, juce::TableHeaderComponent& header) override;
  void drawTableHeaderColumn(juce::Graphics& g, juce::TableHeaderComponent& header,
                             const juce::String& columnName, int columnId,
                             int width, int height,
                             bool isMouseOver, bool isMouseDown, int columnFlags) override;
  ```

### 2. `[MODIFY] src/ui/DjLookAndFeel.cpp`
- Implementar `drawTableHeaderBackground`:
  - Relleno con fondo oscuro consistente (`juce::Colour::fromRGB(16, 18, 24)`).
  - Línea inferior horizontal sutil en `y = header.getHeight() - 1` con `juce::Colour::fromRGB(32, 36, 48)`.
- Implementar `drawTableHeaderColumn`:
  - Relleno de fondo de columna normal / mouse over.
  - Dibujo de texto de columna centrado a la izquierda con fuente Sora / tipografía UI oficial y color atenuado `juce::Colour::fromRGB(142, 149, 165)` (o blanco si está ordenada).
  - Dibujo del indicador de ordenación (flecha arriba/abajo) si `columnFlags & (sortedForwards | sortedBackwards)`.
  - **Línea Divisoria Vertical**:
    - Si la columna no es la última visible:
      - Dibujar un trazo vertical de 1 px de grosor en `x = width - 1`, desde `y = 3` hasta `y = height - 4`.
      - Color estándar: `juce::Colour::fromRGB(38, 43, 56)`.
      - Si el mouse está sobre la frontera o la columna está en redimensionamiento: resaltar en `UiPalette::accentBright` o `juce::Colour::fromRGB(56, 189, 248)`.

### 3. `[MODIFY] src/ui/LibraryComponent.h`
- Heredar de `public juce::TableHeaderComponent::Listener`:
  ```cpp
  class LibraryComponent : public juce::Component,
                           public juce::TableListBoxModel,
                           public juce::TableHeaderComponent::Listener,
                           public juce::DragAndDropTarget,
                           public juce::Timer,
                           public LanguageManager::Listener
  ```
- Declarar los métodos del listener:
  ```cpp
  void tableColumnsResized(juce::TableHeaderComponent* tableHeader) override;
  void tableColumnsChanged(juce::TableHeaderComponent* tableHeader) override;
  void tableSortOrderChanged(juce::TableHeaderComponent* tableHeader) override;
  void tableColumnDraggingChanged(juce::TableHeaderComponent* tableHeader, int columnIdNowBeingDragged) override;
  ```
- Declarar métodos auxiliares de persistencia:
  ```cpp
  void saveColumnLayout();
  void restoreColumnLayout();
  ```
- Declarar flag o contador para evitar escrituras redundantes durante la inicialización.

### 4. `[MODIFY] src/ui/LibraryComponent.cpp`
- En el constructor de `LibraryComponent`:
  - Asignar el LookAndFeel si aplica o asegurar que `table.getHeader()` utilice la instancia estilizada.
  - Suscribir el listener: `table.getHeader().addListener(this);`.
  - Configurar las columnas con las propiedades y rangos ampliados:
    - Col 1 (`#`): `table.getHeader().addColumn("#", 1, 38, 28, 55, juce::TableHeaderComponent::notSortable);`
    - Col 2 (Cover): `table.getHeader().addColumn("", 2, 34, 28, 45, juce::TableHeaderComponent::notSortable);`
    - Col 3 (Título): `table.getHeader().addColumn(LanguageManager::trUtf8("TÍTULO", "TITLE"), 3, 200, 100, 900, juce::TableHeaderComponent::visible | juce::TableHeaderComponent::resizable | juce::TableHeaderComponent::sortable);`
    - Col 4 (Artista): `table.getHeader().addColumn(LanguageManager::trUtf8("ARTISTA", "ARTIST"), 4, 140, 80, 600, juce::TableHeaderComponent::visible | juce::TableHeaderComponent::resizable | juce::TableHeaderComponent::sortable);`
    - Col 5 (Álbum): `table.getHeader().addColumn(LanguageManager::trUtf8("ÁLBUM", "ALBUM"), 5, 130, 70, 500, juce::TableHeaderComponent::visible | juce::TableHeaderComponent::resizable | juce::TableHeaderComponent::sortable);`
    - Col 6 (Duración): `table.getHeader().addColumn(LanguageManager::trUtf8("DURACIÓN", "DURATION"), 6, 68, 50, 130, juce::TableHeaderComponent::visible | juce::TableHeaderComponent::resizable | juce::TableHeaderComponent::sortable);`
    - Col 7 (BPM): `table.getHeader().addColumn("BPM", 7, 62, 48, 120, juce::TableHeaderComponent::visible | juce::TableHeaderComponent::resizable | juce::TableHeaderComponent::sortable);`
    - Col 8 (Key): `table.getHeader().addColumn("KEY", 8, 76, 55, 130, juce::TableHeaderComponent::visible | juce::TableHeaderComponent::resizable | juce::TableHeaderComponent::sortable);`
    - Col 9 (Valoración): `table.getHeader().addColumn(LanguageManager::trUtf8("VALORACIÓN", "RATING"), 9, 104, 84, 160, juce::TableHeaderComponent::visible | juce::TableHeaderComponent::resizable | juce::TableHeaderComponent::sortable);`
    - Col 10 (Cargar): `table.getHeader().addColumn(LanguageManager::trUtf8("CARGAR", "LOAD"), 10, 74, 68, 110, juce::TableHeaderComponent::notSortable);`
  - Llamar a `restoreColumnLayout()` para cargar la configuración guardada previa.
- En el destructor de `LibraryComponent`:
  - `table.getHeader().removeListener(this);`
- Implementar `saveColumnLayout()`:
  - Obtener `auto file = AudioEngine::getSettingsFile();`.
  - Serializar con `auto layoutStr = table.getHeader().toString();`.
  - Escribir en el JSON la clave `"libraryColumnLayout": layoutStr` de forma atómica y segura.
- Implementar `restoreColumnLayout()`:
  - Leer `"libraryColumnLayout"` de `settings.json`.
  - Validar que sea un string no vacío.
  - Llamar `table.getHeader().restoreFromString(layoutStr);`.
  - Validar que las columnas 1 a 10 sigan presentes y con nombres actualizados según el idioma actual.
- En `tableColumnsResized`:
  - Invocar `saveColumnLayout()`.

---

## 6. Persistencia y Formato de Datos

El archivo `settings.json` persistirá la disposición de columnas bajo la clave `"libraryColumnLayout"`:

```json
{
  "language": "es",
  "recordingDirectory": "/Users/user/Music/DiscPro_Recordings",
  "libraryColumnLayout": "1 38 2 34 3 240 4 160 5 140 6 68 7 62 8 76 9 104 10 74"
}
```

- Si el archivo no existe o la clave no está presente, se emplean los anchos por defecto.
- Al restaurar con `restoreFromString`, si ocurre alguna anomalía, JUCE ignora valores inválidos y `LibraryComponent` asegura que los anchos respeten los límites mínimos.

---

## 7. Contratos Internos y APIs

```cpp
// Persistencia en LibraryComponent
void saveColumnLayout();    // Guarda el estado de la cabecera en settings.json
void restoreColumnLayout(); // Recupera el estado guardado al iniciar la tabla

// Callbacks de TableHeaderComponent::Listener
void tableColumnsResized (juce::TableHeaderComponent* tableHeader) override;
void tableColumnsChanged (juce::TableHeaderComponent* tableHeader) override;
void tableSortOrderChanged (juce::TableHeaderComponent* tableHeader) override;
void tableColumnDraggingChanged (juce::TableHeaderComponent* tableHeader, int columnIdNowBeingDragged) override;
```

---

## 8. Casos Borde

| # | Caso | Comportamiento Requerido |
|---|---|---|
| **B1** | Arrastrar columna a un ancho menor al mínimo permitido (`minWidth`) | La columna se detiene exactamente en `minWidth` sin colapsar ni desaparecer. |
| **B2** | Arrastrar columna a un ancho mayor al máximo permitido (`maxWidth`) | La columna se detiene en `maxWidth` de forma suave y controlada. |
| **B3** | Clic simple en el área central del encabezado | Ejecuta el ordenamiento normal por esa columna (`sortOrderChanged`), sin alterar el ancho. |
| **B4** | Clic y arrastre exactamente en la línea divisoria vertical | Activa exclusivamente el redimensionamiento de la columna (`LeftRightResizeCursor`), sin disparar ordenamiento por error. |
| **B5** | Redimensionamiento con celdas personalizadas visibles (`StarRatingComponent`, `LoadButtonsComponent`) | Las celdas se reposicionan y redimensionan de inmediato sin parpadeos ni solapamientos. |
| **B6** | Reiniciar la aplicación tras redimensionar columnas | Las columnas reaparecen exactamente con los anchos personalizados por el usuario. |
| **B7** | Archivo `settings.json` inexistente o vacío en el primer inicio | Se inicializan y muestran los anchos predeterminados de fábrica sin advertencias ni crash. |
| **B8** | `settings.json` corrupto o con versión anterior sin columna de valoración | `restoreFromString` detecta la discrepancia o se sanean las columnas faltantes asignando los defaults seguros. |
| **B9** | Cambio de idioma en tiempo de ejecución (Español ⇄ Inglés) | Se actualizan los títulos en `refreshLanguage()` manteniendo intactos los anchos configurados. |
| **B10** | Redimensionar la ventana principal de la aplicación | La tabla se ajusta respetando los anchos definidos por el usuario; si el total excede el área visible, se habilita el scroll horizontal nativo. |
| **B11** | Doble clic rápido en la línea divisoria | Restablece el ancho de la columna a su valor inicial predeterminado. |
| **B12** | Arrastre rápido y violento del ratón fuera de los límites de la ventana | JUCE acota el ancho con `jlimit` y no se producen valores negativos ni crashes. |
| **B13** | Redimensionamiento durante la reproducción activa de pistas | Cero afectación al hilo de audio en tiempo real; el audio continúa sin interrupciones. |
| **B14** | Redimensionamiento con filtro de búsqueda activo | Las pistas filtradas se mantienen alineadas correctamente con los nuevos anchos de columna. |
| **B15** | Desconexión o recreación de la vista de biblioteca (cambio entre USB/YouTube y Local) | Al volver a la biblioteca Local, los anchos persisten tal como los dejó el usuario. |

---

## 9. Criterios de Aceptación Verificables (CA1–CA14)

1. **CA1** — En la tabla de canciones de la biblioteca local, cada encabezado de columna muestra una línea divisoria vertical visible y nítida en su extremo derecho (`width - 1`).
2. **CA2** — Al posicionar el mouse sobre la línea divisoria de cualquier columna redimensionable, el cursor cambia a `LeftRightResizeCursor` y la línea muestra feedback visual de resaltado.
3. **CA3** — Al hacer clic y arrastrar la línea divisoria de la columna TÍTULO hacia la derecha, su ancho se incrementa de forma continua y suave en tiempo real, permitiendo superar los 350 px hasta un máximo de 900 px.
4. **CA4** — Al arrastrar la línea divisoria hacia la izquierda, la columna no se reduce por debajo de su `minWidth` especificado.
5. **CA5** — El arrastre de la línea divisoria no dispara el ordenamiento de la columna ni reordena el índice de las columnas.
6. **CA6** — Hacer clic en el texto o cuerpo del encabezado sigue ordenando la biblioteca por esa columna de forma ascendente/descendente como antes.
7. **CA7** — La columna VALORACIÓN (estrellas) y la columna CARGAR (botones 1 y 2) mantienen sus componentes interactivos completamente funcionales y visibles al alterar los anchos de cualquier columna.
8. **CA8** — Tras cambiar el ancho de dos o más columnas, al cerrar la aplicación (`Cmd+Q`) y volver a iniciarla, las columnas conservan con exactitud los anchos personalizados.
9. **CA9** — El archivo `settings.json` en `~/Library/Application Support/DiscNativePro/` contiene la propiedad `"libraryColumnLayout"` con la cadena de configuración persistida.
10. **CA10** — Si se elimina la clave `"libraryColumnLayout"` de `settings.json`, la app arranca sin fallas aplicando los anchos predeterminados de fábrica.
11. **CA11** — Cambiar el idioma de la aplicación (Español a Inglés o viceversa) preserva los anchos de columna personalizados y actualiza los nombres ("TITLE", "ARTIST", "RATING", etc.).
12. **CA12** — Las columnas fijas `#` y Carátula mantienen su ergonomía compacta y predecible.
13. **CA13** — La compilación con `cmake --build build` finaliza con **0 errores y 0 warnings**.
14. **CA14** — Tras compilar con éxito, se ejecuta el protocolo de relanzamiento de la app especificado en `AGENTS.md` (`pkill -f DiscNativePro || true`, `open build/DiscNativePro_artefacts/Debug/DiscNativePro.app`, `pgrep -fl DiscNativePro`).

---

## 10. Plan de Verificación

1. **Compilación**: Ejecutar `cmake --build build` en macOS y verificar que no existan errores ni advertencias en C++20.
2. **Relanzamiento**: Verificar que el proceso previo se detenga y la nueva aplicación se inicie automáticamente.
3. **Inspección Visual**:
   - Observar las líneas divisorias en el encabezado de la biblioteca local.
   - Pasar el cursor sobre las fronteras entre TÍTULO, ARTISTA, ÁLBUM, etc., comprobando el cursor `LeftRightResizeCursor` y el highlight.
4. **Prueba de Arrastre**:
   - Ensanchar la columna TÍTULO hasta ~500 px para comprobar que títulos largos se visualizan sin truncamiento prematuro.
   - Reducir una columna hasta su mínimo para verificar que no colapse.
5. **Prueba de Persistencia**:
   - Ajustar los anchos de forma característica (ej. Título muy ancho, BPM angosto).
   - Cerrar la app completamente.
   - Reabrir y confirmar que los anchos configurados se restauran idénticos.
   - Inspeccionar con `cat ~/Library/Application\ Support/DiscNativePro/settings.json` la clave `"libraryColumnLayout"`.
6. **Prueba de Regresión**:
   - Probar que el clic para ordenar (BPM, Artista, Valoración) funcione correctamente.
   - Probar que las 5 estrellas de valoración y los botones de carga 1 y 2 sigan respondiendo a clics sin desfase.

---

## 11. Matriz de Riesgos y Mitigaciones

| Riesgo | Probabilidad | Impacto | Mitigación |
|---|---|---|---|
| **Conflicto entre arrastre de columna y ordenamiento por clic** | Media | Media | D9 desactiva `draggable` general; el hit-test de resize se restringe estrictamente a la línea divisoria. |
| **Corrupción de `settings.json` o formato desactualizado** | Baja | Baja | D7 valida el contenido con fallback automático a los valores predeterminados sin lanzar excepciones. |
| **Desalineación visual entre cabecera y celdas** | Baja | Alta | JUCE `TableListBox` sincroniza automáticamente los anchos de las celdas con el encabezado mediante `tableColumnsResized`. |
| **Escrituras excesivas a disco al arrastrar (I/O thrashing)** | Media | Media | D6 asegura que el guardado se realice al soltar el botón del mouse o con comprobación de estado modificado. |
