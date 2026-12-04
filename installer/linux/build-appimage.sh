#!/usr/bin/env bash
# P33: empaqueta DiscNativePro como AppImage (AppDir + linuxdeploy + plugin gtk).
#
# Uso: ejecutar desde la raíz del repo con build/ ya compilado en Release.
#   cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build
#   installer/linux/build-appimage.sh
#
# Alcance (A): el AppImage es autocontenido para audio + GUI. El runtime ONNX
# va junto al binario (rpath $ORIGIN) y las librerías del sistema se empaquetan
# con linuxdeploy. El video de YouTube depende de WebKitGTK: se empaqueta lo que
# linuxdeploy detecte, pero sus procesos auxiliares (WebKitWebProcess,
# WebKitNetworkProcess) y los plugins de GStreamer NO se empaquetan, por lo que
# el video puede no funcionar dentro del AppImage.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

APP_NAME="DiscNativePro"
APPDIR="$ROOT/AppDir"
OUTPUT="$ROOT/${APP_NAME}-Linux-x86_64.AppImage"
LINUXDEPLOY="linuxdeploy-x86_64.AppImage"
# El plugin gtk dejó de publicarse como AppImage: el release "continuous"
# ya no existe (404). La fuente oficial es este script .sh del repositorio.
GTK_PLUGIN="linuxdeploy-plugin-gtk.sh"
REQUIRE_STEM_MODELS="${DISCNATIVEPRO_REQUIRE_STEM_MODELS:-OFF}"
case "$REQUIRE_STEM_MODELS" in
  ON|OFF) ;;
  *) echo "ERROR: DISCNATIVEPRO_REQUIRE_STEM_MODELS debe ser ON u OFF." >&2; exit 1 ;;
esac

echo "==> Armando AppDir"
rm -rf "$APPDIR"
# Se borra el AppImage previo: el find final usa un patrón que también lo matchea.
rm -f "$OUTPUT"
mkdir -p "$APPDIR/usr/bin" \
         "$APPDIR/usr/share/applications" \
         "$APPDIR/usr/share/icons/hicolor/256x256/apps"

EXE_DIR="$ROOT/build/DiscNativePro_artefacts/Release"
EXE="$EXE_DIR/$APP_NAME"
if [ ! -x "$EXE" ]; then
  echo "ERROR: no se encontró el binario '$APP_NAME' en build/." >&2
  echo "       Compilá primero: cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build" >&2
  exit 1
fi
cp "$EXE" "$APPDIR/usr/bin/$APP_NAME"
chmod +x "$APPDIR/usr/bin/$APP_NAME"

# Runtime ONNX: el loader resuelve el SONAME 'libonnxruntime.so.1', no el nombre
# versionado del archivo. Se copia el .so real y se crea el enlace con ese
# nombre; sin él la app no arranca (DT_NEEDED no resoluble).
ORT_REAL="$(find build -type f -name 'libonnxruntime.so.*.*' | head -1)"
if [ -n "$ORT_REAL" ]; then
  cp "$ORT_REAL" "$APPDIR/usr/bin/"
  ln -sf "$(basename "$ORT_REAL")" "$APPDIR/usr/bin/libonnxruntime.so.1"
  echo "    ONNX runtime: $(basename "$ORT_REAL") (+ enlace libonnxruntime.so.1)"
else
  echo "WARNING: no se encontró libonnxruntime.so.* en build/; la app no arrancará" >&2
  echo "         (DT_NEEDED 'libonnxruntime.so.1' sin resolver) y los stems degradarán." >&2
  exit 1
fi

ORT_PROVIDERS="$(find build -type f -name 'libonnxruntime_providers_shared.so' | head -1)"
if [ -n "$ORT_PROVIDERS" ]; then
  cp "$ORT_PROVIDERS" "$APPDIR/usr/bin/"
fi

# Los paquetes oficiales exigen ambos modelos íntegros; desarrollo permite omitirlos.
while read -r model size sha; do
  MODEL="$EXE_DIR/models/$model"
  if [ ! -f "$MODEL" ]; then
    if [ "$REQUIRE_STEM_MODELS" = ON ]; then
      echo "ERROR: falta el modelo obligatorio $MODEL" >&2
      exit 1
    fi
    echo "WARNING: AppImage de desarrollo sin $model" >&2
    continue
  fi
  if [ "$REQUIRE_STEM_MODELS" = ON ]; then
    if [ "$(wc -c < "$MODEL")" -ne "$size" ]; then
      echo "ERROR: tamaño inválido para $model" >&2
      exit 1
    fi
    printf '%s  %s\n' "$sha" "$MODEL" | sha256sum -c -
  fi
  mkdir -p "$APPDIR/usr/share/DiscNativePro/models"
  cp "$MODEL" "$APPDIR/usr/share/DiscNativePro/models/$model"
  cmp "$MODEL" "$APPDIR/usr/share/DiscNativePro/models/$model"
  echo "    Modelo: $model"
done <<'MODELS'
uvr_mdxnet_voc_ft_fp16.onnx 33400054 ba78609ca94d5f8aabfd5b95e07840c99d91fb51a217d9599c5da815d90492c2
htdemucs_fp32.onnx 171373582 afaab4c0171c65f2d15f45db5dd528402862c8daeaf3ccec4a8c48f56a65328a
MODELS

cp install/linux/discnativepro.desktop "$APPDIR/usr/share/applications/discnativepro.desktop"
# linuxdeploy exige resoluciones de icono estándar (la fuente es 1024x1024).
cp assets/icon-256.png "$APPDIR/usr/share/icons/hicolor/256x256/apps/discnativepro.png"

echo "==> Descargando linuxdeploy y el plugin gtk"
curl -fsSL -o "$LINUXDEPLOY" \
  "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/${LINUXDEPLOY}"
curl -fsSL -o "$GTK_PLUGIN" \
  "https://raw.githubusercontent.com/linuxdeploy/linuxdeploy-plugin-gtk/master/linuxdeploy-plugin-gtk.sh"
chmod +x "$LINUXDEPLOY" "$GTK_PLUGIN"

# Los runners de GitHub no tienen FUSE: el AppImage se ejecuta desempaquetado.
export APPIMAGE_EXTRACT_AND_RUN=1
export ARCH=x86_64
# JUCE carga GTK en runtime (no lo declara como DT_NEEDED), así que el plugin
# no puede autodetectar la versión desde ldd. La app usa GTK 3.
export DEPLOY_GTK_VERSION="${DEPLOY_GTK_VERSION:-3}"

echo "==> Generando AppImage"
"./${LINUXDEPLOY}" \
  --appdir "$APPDIR" \
  --plugin gtk \
  --output appimage \
  --desktop-file install/linux/discnativepro.desktop \
  --icon-file assets/icon-256.png

GENERATED="$(find . -maxdepth 1 -type f -name "${APP_NAME}*-x86_64.AppImage" | head -1)"
if [ -z "$GENERATED" ]; then
  echo "ERROR: linuxdeploy no generó ningún AppImage." >&2
  exit 1
fi
mv "$GENERATED" "$OUTPUT"

if [ "$REQUIRE_STEM_MODELS" = ON ]; then
  VERIFY_DIR="$(mktemp -d)"
  trap 'rm -rf "$VERIFY_DIR"' EXIT
  (cd "$VERIFY_DIR" && env -u APPIMAGE_EXTRACT_AND_RUN "$OUTPUT" --appimage-extract >/dev/null)
  for model in uvr_mdxnet_voc_ft_fp16.onnx htdemucs_fp32.onnx; do
    cmp "$EXE_DIR/models/$model" "$VERIFY_DIR/squashfs-root/usr/share/DiscNativePro/models/$model"
  done
  rm -rf "$VERIFY_DIR"
  trap - EXIT
fi

# El AppImage es autocontenido: se limpian los artefactos intermedios.
rm -rf "$APPDIR" "$LINUXDEPLOY" "$GTK_PLUGIN"

echo "==> AppImage listo: $OUTPUT ($(du -h "$OUTPUT" | cut -f1))"
echo "    yt-dlp/ffmpeg se descargan en runtime."
