/* Qualitron by DarthPoti - piezas para iniciar sesion con el navegador (Kick)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

void ql_sha256(const void *data, size_t len, uint8_t out[32]);
/* base64 para URL sin '=' */
void ql_base64url(const uint8_t *in, size_t len, char *out, size_t size);
/* texto aleatorio seguro de "len" letras [A-Za-z0-9-._~] */
void ql_random_text(char *out, size_t len);

/* Espera a que el navegador vuelva a http://localhost:<port><path>?... y
 * devuelve la consulta (bfree) o NULL si se cancela, caduca o no se puede
 * escuchar en el puerto (*busy = 1). page_html: lo que ve el usuario al
 * volver. cancel: se mira cada medio segundo. */
char *ql_oauth_wait_redirect(int port, const char *path, int timeout_s, volatile bool *cancel,
			     volatile bool *stop, const char *page_html, int *busy);
