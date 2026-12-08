#!/usr/bin/env bash
# Qualitron by DarthPoti - compila el plugin para Linux x86_64
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Requiere: gcc, g++, libobs-dev (cabeceras y libobs), libcurl-dev, qt6-base-dev (guia)
# Uso: [VERSION=2.0.0] scripts/build-linux.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION=${VERSION:-2.0.0}
OBS_INC=${OBS_INC:-/usr/include/obs}
OUT="$ROOT/build/linux"
NAME="Qualitron-$VERSION-linux-x86_64"
PKG="$OUT/$NAME"
rm -rf "$OUT"; mkdir -p "$PKG/qualitron/bin/64bit" "$PKG/qualitron/data"

mkdir -p "$OUT/obj"
QTDEF=""; QTLIBS=""
if pkg-config --exists Qt6Widgets; then
  # panel del semaforo y ventana de la guia (Qt6, el mismo que usa OBS en Linux)
  for f in "$ROOT"/src/*.cpp; do
    g++ -fPIC -O2 -std=c++17 -Wall -DQT_NO_DEBUG $(pkg-config --cflags Qt6Widgets) \
      -c "$f" -o "$OUT/obj/$(basename "${f%.cpp}").o"
  done
  QTLIBS="$(pkg-config --libs Qt6Widgets)"
else
  echo "AVISO: sin Qt6 (qt6-base-dev); no habra panel y la guia usara las ventanas del sistema"
  QTDEF="-DQL_NO_QT"
fi
"$ROOT/scripts/gen-secretos.sh" "$OUT/gen"
for f in "$ROOT"/src/*.c; do
  gcc -fPIC -O2 -std=gnu11 -Wall -Wno-unused-parameter $QTDEF \
    -DQUALITRON_VERSION="\"$VERSION\"" -DQUALITRON_UPDATER_POSIX \
    -I"$OBS_INC" -I"$OUT/gen" -c "$f" -o "$OUT/obj/$(basename "${f%.c}").o"
done
g++ -shared "$OUT"/obj/*.o -o "$PKG/qualitron/bin/64bit/qualitron.so" \
  -lobs -lobs-frontend-api $QTLIBS -lcurl -lm -lpthread
cp -r "$ROOT/data/." "$PKG/qualitron/data/"
cp "$ROOT/LICENSE" "$ROOT/README.md" "$ROOT/GUIA-INSTALACION.md" "$PKG/"
cat > "$PKG/instalar.sh" <<'SH'
#!/usr/bin/env bash
# Qualitron by DarthPoti - instala el plugin para tu usuario
set -e
DEST="${XDG_CONFIG_HOME:-$HOME/.config}/obs-studio/plugins"
mkdir -p "$DEST"
rm -rf "$DEST/qualitron"
cp -r "$(dirname "$0")/qualitron" "$DEST/"
echo "Qualitron instalado en $DEST/qualitron. Abre OBS: verás el panel del semáforo (Paneles > Qualitron)."
SH
chmod +x "$PKG/instalar.sh"
(cd "$OUT" && tar czf "$NAME.tar.gz" "$NAME")
echo "Listo: $OUT/$NAME.tar.gz"
