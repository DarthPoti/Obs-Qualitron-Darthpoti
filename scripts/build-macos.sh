#!/usr/bin/env bash
# Qualitron by DarthPoti - compila el plugin para macOS (Apple Silicon e Intel)
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Ejecutar en macOS con Xcode Command Line Tools.
# Uso: OBS_SRC=/ruta/obs-studio [VERSION=2.0.0] scripts/build-macos.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
: "${OBS_SRC:?Indica OBS_SRC (codigo de OBS Studio)}"
VERSION=${VERSION:-2.0.0}
OUT="$ROOT/build/macos"
NAME="Qualitron-$VERSION-macos"
BUNDLE="$OUT/$NAME/qualitron.plugin"
rm -rf "$OUT"; mkdir -p "$OUT/shim" "$BUNDLE/Contents/MacOS" "$BUNDLE/Contents/Resources"

cat > "$OUT/shim/obsconfig.h" <<'H'
#pragma once
#define OBS_RELEASE_CANDIDATE 0
#define OBS_BETA 0
H

ARCH="-arch arm64 -arch x86_64 -mmacosx-version-min=11.0"
mkdir -p "$OUT/obj"
QTDEF=""
if [ -n "${QT_DIR:-}" ] && [ -d "$QT_DIR/lib/QtWidgets.framework" ]; then
  # ventana de la guia: cabeceras del Qt de obs-deps; los simbolos de Qt los
  # pone OBS al cargar el plugin (dynamic_lookup)
  QF="$QT_DIR/lib"
  for f in "$ROOT"/src/*.cpp; do
    clang++ $ARCH -O2 -std=c++17 -fPIC -Wall -DQT_NO_DEBUG \
      -F"$QF" -I"$QF/QtCore.framework/Headers" -I"$QF/QtGui.framework/Headers" -I"$QF/QtWidgets.framework/Headers" \
      -c "$f" -o "$OUT/obj/$(basename "${f%.cpp}").o"
  done
else
  echo "AVISO: sin QT_DIR; no habra panel y la guia usara las ventanas del sistema"
  QTDEF="-DQL_NO_QT"
fi
"$ROOT/scripts/gen-secretos.sh" "$OUT/gen"
for f in "$ROOT"/src/*.c; do
  clang $ARCH -O2 -std=gnu11 -Wall -Wno-unused-parameter -Wno-missing-braces $QTDEF \
    -DQUALITRON_VERSION="\"$VERSION\"" -DQUALITRON_UPDATER_POSIX \
    -I"$OUT/shim" -I"$OUT/gen" -I"$OBS_SRC/libobs" -I"$OBS_SRC/UI/obs-frontend-api" \
    -c "$f" -o "$OUT/obj/$(basename "${f%.c}").o"
done
clang++ $ARCH "$OUT"/obj/*.o -bundle -undefined dynamic_lookup -lcurl \
  -o "$BUNDLE/Contents/MacOS/qualitron"

cp -r "$ROOT/data/." "$BUNDLE/Contents/Resources/"
cat > "$BUNDLE/Contents/Info.plist" <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>qualitron</string>
  <key>CFBundleIdentifier</key><string>com.darthpoti.qualitron</string>
  <key>CFBundleExecutable</key><string>qualitron</string>
  <key>CFBundlePackageType</key><string>BNDL</string>
  <key>CFBundleShortVersionString</key><string>$VERSION</string>
  <key>CFBundleVersion</key><string>$VERSION</string>
  <key>NSHumanReadableCopyright</key><string>Copyright (C) 2026 DarthPoti - GPL-3.0-or-later</string>
  <key>LSMinimumSystemVersion</key><string>11.0</string>
</dict></plist>
PL
# firma local (sin cuenta de Apple Developer): necesaria para cargar en Apple Silicon
codesign --force --deep --sign - "$BUNDLE"

cp "$ROOT/LICENSE" "$ROOT/README.md" "$ROOT/GUIA-INSTALACION.md" "$OUT/$NAME/"
cat > "$OUT/$NAME/instalar.command" <<'SH'
#!/bin/bash
# Qualitron by DarthPoti - instala el plugin para tu usuario (doble clic)
set -e
cd "$(dirname "$0")"
DEST="$HOME/Library/Application Support/obs-studio/plugins"
mkdir -p "$DEST"
rm -rf "$DEST/qualitron.plugin"
cp -R qualitron.plugin "$DEST/"
xattr -r -d com.apple.quarantine "$DEST/qualitron.plugin" 2>/dev/null || true
echo "Qualitron instalado. Abre OBS: verás el panel del semáforo (Paneles > Qualitron)."
SH
chmod +x "$OUT/$NAME/instalar.command"
cat > "$OUT/$NAME/LEEME-PRIMERO.txt" <<'TXT'
Qualitron by DarthPoti - instalación en Mac

1. Doble clic en "instalar.command".

¿macOS dice que no puede abrirlo o te ofrece "Trasladar a la papelera"?
Es normal: el plugin no está firmado con una cuenta de pago de Apple.
NO lo mandes a la papelera. Pulsa "Hecho" y haz UNA de estas dos cosas:

  A) Ajustes del Sistema > Privacidad y seguridad > baja hasta "Seguridad"
     > pulsa "Abrir igualmente" junto al aviso de instalar.command
     > confirma con tu contraseña y vuelve a hacer doble clic en instalar.command.
     (macOS 14 o anterior: clic derecho en instalar.command > Abrir > Abrir.)

  B) Abre Terminal, escribe:  xattr -dr com.apple.quarantine
     (con un espacio al final), arrastra esta carpeta a la ventana de
     Terminal, pulsa Intro y vuelve a hacer doble clic en instalar.command.

Guía completa: https://github.com/DarthPoti/Obs-Qualitron-DarthPoti/blob/main/GUIA-INSTALACION.md

---

Qualitron by DarthPoti - installing on Mac

1. Double-click "instalar.command".

If macOS says it can't open it or offers "Move to Trash": don't trash it.
Click "Done" and either:
  A) System Settings > Privacy & Security > Security > "Open Anyway", then
     double-click instalar.command again (macOS 14 or older: right-click > Open).
  B) In Terminal type:  xattr -dr com.apple.quarantine   (plus a space), drag
     this folder into the window, press Enter, then double-click instalar.command.
TXT
(cd "$OUT" && ditto -c -k --keepParent "$NAME" "$NAME.zip")
echo "Listo: $OUT/$NAME.zip"
