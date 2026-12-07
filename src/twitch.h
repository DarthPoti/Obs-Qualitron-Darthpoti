/* Qualitron by DarthPoti - cuenta de Twitch e informacion del directo
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>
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
/* canal de la cuenta conectada (para el semaforo) */
bool ql_twitch_login(char *out, size_t size);
