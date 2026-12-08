/* Qualitron by DarthPoti - base comun de las cuentas de Kick y YouTube
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Cada plataforma tiene su hilo, su archivo de cuenta (cuenta-kick.json,
 * cuenta-youtube.json) y una tabla de funciones con lo que es propio suyo.
 * Las peticiones se hacen siempre en ese hilo para no frenar OBS. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <obs-module.h>
#include <util/threading.h>
#include <util/dstr.h>
#include "ui-qt.h"

enum {
	PJOB_CONNECT = 1 << 0,
	PJOB_RELOAD = 1 << 1,
	PJOB_SAVE = 1 << 2,
	PJOB_SEARCH = 1 << 3,
	PJOB_LIVE = 1 << 4,
	PJOB_REVOKE = 1 << 5,
	PJOB_THUMB = 1 << 6,
};

struct ql_plat;

struct ql_plat_ops {
	/* conexion completa (en el hilo); al acabar deja la cuenta guardada */
	void (*connect)(struct ql_plat *p);
	/* pide un token nuevo con el de refresco */
	bool (*refresh)(struct ql_plat *p);
	/* lee la informacion y la manda al panel (quiet: sin errores a la vista) */
	void (*reload)(struct ql_plat *p, bool quiet);
	void (*save)(struct ql_plat *p, struct ql_stream_info *in);
	void (*search)(struct ql_plat *p, const char *query);
	/* solo "en directo" y espectadores (cada minuto) */
	void (*live)(struct ql_plat *p);
	/* retirar el permiso en la plataforma al desconectar */
	void (*revoke)(struct ql_plat *p, const char *access, const char *refresh);
	/* cambiar la miniatura con la imagen de ese archivo (puede ser NULL) */
	void (*thumbnail)(struct ql_plat *p, const char *path);
};

struct ql_plat {
	int id;               /* QL_PLAT_KICK, QL_PLAT_YOUTUBE */
	const char *name;     /* "Kick", "YouTube" (registro) */
	const char *prefix;   /* "Kick." / "YouTube." (textos) */
	const char *file;     /* "cuenta-kick.json" */
	const struct ql_plat_ops *ops;

	pthread_mutex_t mtx;
	pthread_t thread;
	bool thread_ok;
	volatile bool stop;
	volatile bool cancel_connect;
	os_event_t *wake;
	int jobs;

	char client_id[160];
	char secret[160];
	char access[2048], refresh[1024], user_id[64], login[128];

	struct ql_stream_info pending_save;
	char pending_search[128];
	char pending_thumb[1024];
	char revoke_access[2048], revoke_refresh[1024]; /* al desconectar (en el hilo) */
	uint64_t next_live;
	bool live_periodic; /* false: "en directo" solo tras empezar/acabar el directo */
	int live_delay_s;   /* espera tras empezar/acabar el directo */
	struct ql_stream_info last;
	void *extra; /* datos propios de la plataforma */
};

void ql_plat_start(struct ql_plat *p);
void ql_plat_stop(struct ql_plat *p);
void ql_plat_add_job(struct ql_plat *p, int job);
void ql_plat_connect(struct ql_plat *p);
void ql_plat_cancel(struct ql_plat *p);
void ql_plat_disconnect(struct ql_plat *p);
void ql_plat_save(struct ql_plat *p, const struct ql_stream_info *info);
void ql_plat_search(struct ql_plat *p, const char *query);
void ql_plat_thumbnail(struct ql_plat *p, const char *path);
void ql_plat_stream_changed(struct ql_plat *p);

/* para las plataformas */
void ql_plat_save_account(struct ql_plat *p);
void ql_plat_forget(struct ql_plat *p);
void ql_plat_set_tokens(struct ql_plat *p, const char *access, const char *refresh);
const char *ql_plat_text(struct ql_plat *p, const char *key); /* "Guardado" -> "Kick.Guardado" */
void ql_plat_ui_account(struct ql_plat *p, int state, const char *code, const char *url, const char *msg);
void ql_plat_ui_message(struct ql_plat *p, const char *msg, bool error);
void ql_plat_ui_info(struct ql_plat *p, const struct ql_stream_info *in);
void ql_plat_ui_categories(struct ql_plat *p, const char *query, const char *names, const char *ids);
bool ql_plat_sleep_or_cancel(struct ql_plat *p, int secs);
/* GET/POST/PATCH/PUT con "Authorization: Bearer"; si da 401 renueva el
 * token y repite. */
char *ql_plat_api(struct ql_plat *p, const char *method, const char *url, const char *json, long *st);
/* lo mismo con un cuerpo binario (content_type: "image/png"...) */
char *ql_plat_api_bin(struct ql_plat *p, const char *method, const char *url, const char *content_type,
		      const void *data, size_t len, long *st);
/* error de la API -> mensaje en el panel y en el registro */
void ql_plat_error(struct ql_plat *p, long st, const char *why);

/* utilidades JSON */
obs_data_t *ql_json(const char *s);
/* lista de textos ("clave":["a","b"]) separada por comas (sin comas dentro) */
void ql_json_string_list(const char *json, const char *key, char *out, size_t size);
/* lista separada por comas -> ["a","b"] (max elementos) */
void ql_json_list_from_csv(struct dstr *out, const char *csv, int max);
/* escapa un texto para JSON (sin comillas alrededor) */
void ql_json_escape(struct dstr *out, const char *s);
/* clave desmezclada (ver scripts/gen-secretos.sh) */
void ql_unmix(const unsigned char *in, size_t len, char *out, size_t size);
