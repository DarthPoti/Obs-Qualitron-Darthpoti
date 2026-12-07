/* Qualitron by DarthPoti - pruebas de la lectura de calidades y del servidor
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "../src/qualities.h"
#include "../src/server.h"
#include "../src/updater.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>

static int fails = 0;
#define CHECK(c)                                                         \
	do {                                                             \
		if (!(c)) {                                              \
			printf("FALLO %s:%d: %s\n", __FILE__, __LINE__, #c); \
			fails++;                                         \
		}                                                        \
	} while (0)

int main(void)
{
	char s[256];
	/* listas reales vistas en canales de Twitch (diciembre 2026) */
	CHECK(ql_count_qualities("720p (source)|source;720p|transcode;480p|transcode;360p|transcode;160p|transcode", s,
				 sizeof(s), "original") == 5);
	CHECK(strcmp(s, "720p (original) · 720p · 480p · 360p · 160p") == 0);
	CHECK(ql_count_qualities("1080p60|transcode;720p60|transcode;480p30|transcode", s, sizeof(s), "original") == 3);
	/* solo la original: rojo */
	CHECK(ql_count_qualities("1080p60 (source)|source", s, sizeof(s), "original") == 1);
	CHECK(strcmp(s, "1080p60 (original)") == 0);
	CHECK(ql_count_qualities("1080p60 (source)|source;audio_only|audio", s, sizeof(s), "original") == 1);
	CHECK(ql_count_qualities("auto|;1080p60 (source)|source", s, sizeof(s), "original") == 1);
	CHECK(ql_count_qualities("", s, sizeof(s), "original") == 0);
	CHECK(ql_count_qualities(NULL, s, sizeof(s), "original") == 0);
	/* resumen corto: no se sale del buffer */
	char t[8];
	CHECK(ql_count_qualities("1080p60|transcode;720p60|transcode", t, sizeof(t), "original") == 2);
	CHECK(strlen(t) < sizeof(t));

	char v[64];
	CHECK(ql_query_get("id=3&estado=online&calidades=720p%20(source)%7Csource%3B480p%7Ctranscode", "calidades", v,
			   sizeof(v)));
	CHECK(strcmp(v, "720p (source)|source;480p|transcode") == 0);
	CHECK(ql_query_get("id=3&estado=online", "estado", v, sizeof(v)) && strcmp(v, "online") == 0);
	CHECK(!ql_query_get("id=3&estado=online", "esta", v, sizeof(v)));
	CHECK(ql_query_get("a=1+2%2", "a", v, sizeof(v)) && strcmp(v, "1 2%2") == 0);

	CHECK(qualitron_version_compare("v1.0.0", "1.0.0") == 0);
	CHECK(qualitron_version_compare("1.0.1", "1.0.0") > 0);
	CHECK(qualitron_version_compare("1.0.0", "1.0.0-beta.2") > 0);

	if (fails) {
		printf("%d fallos\n", fails);
		return 1;
	}
	printf("Pruebas de Qualitron: todo bien\n");
	return 0;
}
