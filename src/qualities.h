/*
 * Qualitron by DarthPoti - lectura de la lista de calidades
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stddef.h>

/* La pagina manda la lista como "nombre|origen;nombre|origen;..." (origen:
 * source = la original, transcode = calidad hecha por Twitch, multitrack =
 * calidad enviada por OBS con Enhanced Broadcasting). Devuelve cuantas
 * calidades de video hay (sin "auto" ni "solo audio") y escribe en
 * summary un resumen legible ("1080p60 (original) · 720p60 · 480p"). */
int ql_count_qualities(const char *list, char *summary, size_t summary_size, const char *source_word);
