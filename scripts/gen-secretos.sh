#!/usr/bin/env bash
# Qualitron by DarthPoti - genera la cabecera con las claves de Kick y YouTube
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Lee KICK_CLIENT_SECRET y YOUTUBE_CLIENT_SECRET del entorno (en GitHub
# Actions vienen de los Secrets del repositorio) y escribe <carpeta>/qualitron-secretos.h
# con los bytes mezclados (no se ven a simple vista en el binario). Nunca
# imprime las claves. Sin claves, la cabecera queda vacia y Kick/YouTube
# avisan de que esta copia no las trae.
# Uso: scripts/gen-secretos.sh <carpeta>
set -eu
set +x
DIR="$1"
mkdir -p "$DIR"
H="$DIR/qualitron-secretos.h"
emit() { # nombre valor
  local name="$1" val="$2" key=0x5A i b out=""
  val="$(printf '%s' "$val" | tr -d ' \t\r\n')"   # sin espacios ni saltos pegados por error
  if [ -z "$val" ]; then return; fi
  for ((i = 0; i < ${#val}; i++)); do
    b=$(printf '%d' "'${val:i:1}")
    out+=$(printf '0x%02x,' $(( (b ^ key ^ (i * 7 & 0xff)) & 0xff )))
  done
  printf '#define %s_LEN %d\nstatic const unsigned char %s[] = {%s0};\n' "$name" "${#val}" "$name" "$out" >> "$H"
}
printf '/* generado por scripts/gen-secretos.sh: no subir al repositorio */\n#pragma once\n' > "$H"
emit QL_SECRET_KICK "${KICK_CLIENT_SECRET:-}"
emit QL_SECRET_YOUTUBE "${YOUTUBE_CLIENT_SECRET:-}"
echo "Claves: Kick $([ -n "${KICK_CLIENT_SECRET:-}" ] && echo si || echo no), YouTube $([ -n "${YOUTUBE_CLIENT_SECRET:-}" ] && echo si || echo no)"
