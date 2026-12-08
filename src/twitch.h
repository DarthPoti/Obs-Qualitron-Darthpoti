/* Qualitron by DarthPoti - cuenta de Twitch e informacion del directo
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "ui-qt.h"

void ql_twitch_init(void);
void ql_twitch_shutdown(void);
void ql_twitch_connect(void);
void ql_twitch_cancel(void);
void ql_twitch_disconnect(void);
void ql_twitch_reload(void);
void ql_twitch_save(const struct ql_stream_info *info);
void ql_twitch_search(const char *query);
/* el directo ha empezado o acabado */
void ql_twitch_stream_changed(void);
/* opcion "borrar el directo guardado si dura menos de X minutos" (pide el
 * permiso channel:manage:videos la proxima vez que se conecte) */
void ql_twitch_short_vods(bool on);
/* el directo ha acabado en OBS: si duro menos de minutes, busca su video
 * guardado en Twitch y lo borra (solo ese, y nunca el de un directo en marcha) */
void ql_twitch_stream_ended(int64_t start, int64_t stop, int minutes);
/* canal de la cuenta conectada (para el semaforo) */
bool ql_twitch_login(char *out, size_t size);
