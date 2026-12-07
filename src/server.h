/*
 * Qualitron by DarthPoti - servidor web local (solo 127.0.0.1 / ::1)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Sirve la pagina del comprobador al navegador interno de OBS y recibe su
 * resultado. No depende de OBS (se prueba aparte en tests/).
 */
#pragma once
#include <stddef.h>

/* path: ruta pedida sin la consulta ("/resultado"); query: lo que va tras
 * '?' ya sin decodificar (puede ser ""). Para "/orden" puede devolver un
 * texto reservado con malloc que se manda como respuesta (NULL = nada). */
typedef char *(*ql_server_result_cb)(const char *path, const char *query, void *data);

/* Arranca el servidor en un puerto libre. html = pagina a servir en
 * /comprobador.html (se copia). Devuelve el puerto o 0 si falla. */
int ql_server_start(const char *html, ql_server_result_cb cb, void *data);
void ql_server_stop(void);

/* Saca el valor de "clave" de una consulta x-www-form-urlencoded, ya
 * decodificado. Devuelve 1 si existe. */
int ql_query_get(const char *query, const char *key, char *out, size_t outsz);
