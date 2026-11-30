# Informe de Auditoría de Seguridad — DiscNativePro

Integraciones externas (red y procesos) y gestión de credenciales.

- **Alcance**: `AIService`, `ThumbnailCache`, `YouTubeService`, `SoundCloudService`, `UpdateService`, `YouTubeAudioDownloader`, UI de configuración, `CMakeLists.txt`, `installer/`, `.github/workflows/`.
- **Método**: revisión estática de construcciones de comandos, interpolación de entradas, manejo de secretos, validación de URLs y parseo de respuestas.
- **Estado**: los hallazgos CRÍT/ALT/MED de esta ronda fueron **remediados** (ver `walkthrough.md`). El presente informe refleja el estado antes de la remediación y las verificaciones posteriores.

---

## CRÍT-01 — Inyección de comandos vía `system()` en AI Smart Match — REMEDIADO

- **Ubicación**: `src/services/AIService.cpp` (flujo `requestRecommendationsAsync`).
- **Causa raíz**: el endpoint, el modelo, la API key, la ruta del archivo temporal y los headers se concatenaban en una orden `curl` ejecutada con `system()`. Entradas controlables (modelo personalizado, API key) llegaban a la línea de comandos del shell.
- **Condición de explotación**: un `aiModel_*` o `aiApiKey_*` con metacaracteres de shell (`;`, `$(...)`, backticks, `&`) permite ejecución arbitraria de comandos con los privilegios del usuario.
- **Impacto**: ejecución de código local (RCE) bajo interacción del usuario.
- **Evidencia**: construcción de `curlCmd` por concatenación de `endpoint` + `authHeader` + `tempFile.getFullPathName()`; ejecución con `system(curlCmd.toRawUTF8())`.
- **Recomendación aplicada**: sustituir el shell por `juce::URL::createInputStream` con método POST, headers separados y cuerpo en memoria. Sin `system`, sin archivos temporales de payload.

## ALT-01 — Exposición de API keys (disco, argv y URL) — REMEDIADO

- **Ubicación**: `src/services/AIService.cpp`, `src/services/YouTubeService.cpp`, `src/ui/SettingsModalComponent.cpp`.
- **Causa raíz**: las claves se persistían en `settings.json` en claro; además viajaban como argumentos del proceso `curl` (visibles en `ps`) y la clave de Gemini se incluía en la URL (`?key=...`, sujeta a logs/proxies/historial de red).
- **Impacto**: fuga de credenciales con coste económico y acceso a la cuenta del proveedor.
- **Recomendación aplicada**:
  - Nuevo `SecretStore` con Keychain (macOS), Credential Manager (Windows) y fallback `secrets.json` con permisos `0600`.
  - Migración automática: `AIService::migrateLegacySecrets()` y `YouTubeService::migrateLegacySecret()` se ejecutan al arrancar y limpian **todos** los proveedores de una vez; cada clave se elimina de `settings.json` solo tras confirmar la escritura segura.
  - Gemini usa header `x-goog-api-key`; ninguna clave se pasa por `argv`.

## MED-01 — Inyección de comandos en `ThumbnailCache` (`system`) — REMEDIADO

- **Ubicación**: `src/services/ThumbnailCache.cpp`.
- **Causa raíz**: `system("curl ... '<url>'")` con `url` proveniente de resultados de búsqueda, y `system("sips ... '<ruta>'")` con rutas derivadas de `videoId`/URL.
- **Impacto**: RCE si una URL/`videoId` manipulada alcanza estos puntos; degradación a ejecución local.
- **Recomendación aplicada**: sustituir ambos `system()` por `juce::ChildProcess` con `StringArray` de argumentos (sin shell, sin quoting manual). El fallback `juce::URL` se conserva.

## MED-02 — Inyección de comandos en `YouTubeService` (`popen`) — REMEDIADO

- **Ubicación**: `src/services/YouTubeService.cpp` (`downloadYouTubePage`, `searchPublic`).
- **Causa raíz**: `popen("curl ... '<url consultada>'")` con la consulta/URL interpolada en el comando (con escape manual parcial e inconsistente).
- **Impacto**: RCE ante consultas o IDs maliciosos.
- **Recomendación aplicada**: `juce::ChildProcess` con argumentos separados; la consulta se construye con `juce::URL::addEscapeChars`. Fallback `juce::URL` intacto.

## INFO-01 — Fallback de secretos en `secrets.json` (riesgo residual)

- Cuando el almacén nativo no está disponible (Linux sin Secret Service), las claves se guardan en `secrets.json` con permisos `0600`. El archivo no está cifrado.
- **Recomendación**: integrar libsecret/Secret Service en Linux; mantener el aviso no sensible en la UI (ya implementado en el badge de estado de IA vía `SecretStore::isAvailable()`).

## INFO-02 — Procesos externos sin shell restantes

- `YouTubeAudioDownloader` usa `juce::ChildProcess` (argumentos separados) para `which`/`yt-dlp`. Es seguro frente a inyección; se recomienda verificar validación de URLs antes de pasarlas a `yt-dlp`.

## INFO-03 — Parseo de respuestas remotas

- El parseo de HTML (`ytInitialData`) y JSON usa búsquedas de delimitadores; tolerante a errores, sin evaluación de código. Sin acción requerida.

---

## Verificación posterior

| Comprobación | Resultado |
| --- | --- |
| `grep -rn "\bsystem(\|popen(\|_popen(" src/` | 0 resultados |
| Claves en `argv`/`ps`/URLs | Eliminado (headers/cuerpo) |
| Claves en `settings.json` tras migración | Eliminadas |
| Compilación `cmake --build build -j 2` | 0 errores, 0 warnings en archivos tocados |

**Limitaciones**: no se realizaron pruebas dinámicas con credenciales reales de todos los proveedores; la verificación de runtime de búsqueda YouTube/miniaturas tras el cambio a `ChildProcess` queda pendiente de comprobación visual.
