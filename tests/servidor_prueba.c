/* Qualitron by DarthPoti - arranca el servidor con la pagina real y espera
 * un resultado (para probar con un navegador de verdad).
 * Uso: servidor_prueba data/comprobador.html  -> escribe el puerto y luego
 * el resultado. Copyright (C) 2026 DarthPoti. SPDX-License-Identifier: GPL-3.0-or-later */
#include "../src/server.h"
#include "../src/qualities.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile int done = 0;
static void on_result(const char *path, const char *query, void *data)
{
	char estado[32], cal[2048], resumen[512];
	if (strcmp(path, "/aviso") == 0) {
		char paso[32], det[320];
		ql_query_get(query, "paso", paso, sizeof(paso));
		ql_query_get(query, "detalle", det, sizeof(det));
		printf("PASO %s %.80s\n", paso, det);
		fflush(stdout);
		return;
	}
	if (strcmp(path, "/resultado") != 0)
		return;
	ql_query_get(query, "estado", estado, sizeof(estado));
	ql_query_get(query, "calidades", cal, sizeof(cal));
	if (strcmp(estado, "esperando") == 0) {
		printf("AVISO esperando\n");
		fflush(stdout);
		return;
	}
	int n = ql_count_qualities(cal, resumen, sizeof(resumen), "original");
	char ms[16]; ql_query_get(query, "ms", ms, sizeof(ms)); printf("RESULTADO ms=%s estado=%s calidades=%d resumen=%s\n", ms, estado, n, resumen);
	fflush(stdout);
	done = 1;
}

int main(int argc, char **argv)
{
	FILE *f = fopen(argv[1], "rb");
	if (!f)
		return 1;
	static char html[65536];
	size_t n = fread(html, 1, sizeof(html) - 1, f);
	html[n] = 0;
	fclose(f);
	int port = ql_server_start(html, on_result, NULL);
	printf("PUERTO %d\n", port);
	fflush(stdout);
	for (int i = 0; i < 1200 && !done; i++)
		usleep(100000);
	ql_server_stop();
	return done ? 0 : 2;
}
