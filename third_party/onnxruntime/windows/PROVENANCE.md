# ONNX Runtime para Windows — procedencia

Runtime vendorizado en `third_party/onnxruntime/windows/lib` (y headers en
`third_party/onnxruntime/windows/include`) para el motor de stems.

- Paquete NuGet: `Microsoft.ML.OnnxRuntime.DirectML`
- Versión: **1.24.4** (última publicada con DirectML; el paquete CPU va por 1.32)
- URL: https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime.directml/1.24.4/microsoft.ml.onnxruntime.directml.1.24.4.nupkg
- Fecha de descarga: 2026-12-14
- Contenido tomado de `runtimes/win-x64/native` y `build/native/include`

## SHA-256

| Fichero | SHA-256 |
|---|---|
| `microsoft.ml.onnxruntime.directml.1.24.4.nupkg` | 57E9F11B73437BEF7A309496135D4C1F96B1A8E9DDBA60013FA27BFC1D788681 |
| `onnxruntime.dll` (17.328.152 B = 16,53 MiB) | E7EEDEC6A6F26DC39DC948276A75EF6D2BEE3FFF944D874CEED0BBD3B97BFF40 |
| `onnxruntime_providers_shared.dll` (22.040 B = 21,5 KiB) | 265C8DAF29637CB259CAC8BE9F08F2CD45F3883F0F0E4949CBFDDD5B4CBEC3B6 |
| `onnxruntime.lib` (2.834 B, import lib del paquete) | 281D55C95107AD75AC060569C005031BAF1BB7FE1011BDC07A6BEF1DEE8792B5 |
| `onnxruntime_providers_shared.lib` (2.314 B; viene del vendorizado anterior, no está en el nupkg 1.24.4 y nada lo enlaza) | 04E1EE653CBEFA7ED5DD342747484D20422463710577BDC597D2B323D332BCEE |

Los 7 headers de 1.31 que no trae este paquete (`onnxruntime_error_code.h`,
`onnxruntime_experimental_*`, `onnxruntime_training_*`, `onnxruntime_type_conversion.h`)
se borraron para dejar el directorio como snapshot fiel del nupkg.

## Nota de versiones

El header de este paquete es **API 24** (`ORT_API_VERSION 24`), mientras que el
header del repo era 31. El código solo usa miembros disponibles en la API 24 y
los imports que necesita `onnxruntime.lib` (`OrtGetApiBase` y
`OrtSessionOptionsAppendExecutionProvider_CPU`) están en 1.24.4. La build
DirectML de 1.31 no existe en NuGet.