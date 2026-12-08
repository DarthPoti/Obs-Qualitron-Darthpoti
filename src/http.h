/* Qualitron by DarthPoti - peticiones https sencillas (Twitch)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

/* method: "GET", "POST", "PATCH". headers: lineas "Nombre: valor" separadas
 * por "\r\n" (puede ser NULL). body: puede ser NULL. Devuelve la respuesta
 * (liberar con bfree; "" si no hay cuerpo) o NULL si no hubo conexion.
 * *status recibe el codigo HTTP (0 sin conexion). */
char *ql_http(const char *method, const char *url, const char *headers, const char *body, long *status);
/* Igual, con un cuerpo binario de len bytes (subir imagenes). */
char *ql_http_bin(const char *method, const char *url, const char *headers, const void *body, size_t len,
		  long *status);

/* Codifica un texto para meterlo en una URL o un formulario (bfree). */
char *ql_url_encode(const char *s);
