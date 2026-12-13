/*
 * Qualitron by DarthPoti - cuenta de Twitch e informacion del directo
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Usa solo la API oficial de Twitch (Helix):
 *  - Conexion con codigo ("Device Code Flow", como en una tele): el
 *    streamer escribe un codigo en twitch.tv/activate. Sin contrasenas ni
 *    secretos dentro del plugin. Permiso pedido: channel:manage:broadcast.
 *  - GET/PATCH /helix/channels (titulo, categoria, etiquetas, idioma,
 *    contenido de marca, clasificacion), GET /helix/streams (en directo,
 *    espectadores) y GET /helix/search/categories (buscar categoria).
 * Todo va en un hilo propio para no frenar OBS.
 */
#include <obs-module.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <util/threading.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "twitch.h"
#include "http.h"
#include "ui-loader.h"
#include "version.h"

#define T_(s) obs_module_text(s)
#define ID_URL "https://id.twitch.tv/oauth2"
#define API_URL "https://api.twitch.tv/helix"
#define SCOPES "channel:manage:broadcast"
#define LIVE_REFRESH_S 60

enum {
	JOB_CONNECT = 1 << 0,
	JOB_RELOAD = 1 << 1,
	JOB_SAVE = 1 << 2,
	JOB_SEARCH = 1 << 3,
	JOB_LIVE = 1 << 4,
	JOB_REVOKE = 1 << 5,
	JOB_VOD_HINT = 1 << 6,
};

struct tw_acc {
	int idx;      /* 0 = cuenta principal (la del semaforo) */
	bool started; /* hilo en marcha */
	struct ql_stream_info last_info;
	pthread_mutex_t mtx;
	pthread_t thread;
	bool thread_ok;
	volatile bool stop;
	volatile bool cancel_connect;
	os_event_t *wake;
	int jobs;

	char client_id[64];
	char access[128], refresh[256], user_id[32], login[64];

	struct ql_stream_info pending_save;
	char pending_search[128];
	char revoke_token[128];
	uint64_t next_live;

	/* borrar el directo guardado (VOD) si ha durado poco */
	bool want_videos;  /* la opcion esta activada: pedir el permiso al conectar */
	bool videos_scope; /* la conexion actual tiene el permiso channel:manage:videos */
	struct {
		bool used;
		int64_t start, stop; /* cuando empezo y acabo el directo en OBS (hora unix) */
		int minutes;
		int tries;
		uint64_t next;
	} vods[8];
};

static struct tw_acc accs[QL_MAX_ACCOUNTS];

/* ---------- guardar la cuenta ---------- */

/* cuenta.json (principal), cuenta-2.json, cuenta-3.json... (bfree) */
static char *account_path(struct tw_acc *tw)
{
	if (tw->idx == 0)
		return obs_module_config_path("cuenta.json");
	char name[32];
	snprintf(name, sizeof(name), "cuenta-%d.json", tw->idx + 1);
	return obs_module_config_path(name);
}

static void load_account(struct tw_acc *tw)
{
	char *path = account_path(tw);
	obs_data_t *d = path ? obs_data_create_from_json_file_safe(path, "bak") : NULL;
	if (d) {
		snprintf(tw->access, sizeof(tw->access), "%s", obs_data_get_string(d, "access_token"));
		snprintf(tw->refresh, sizeof(tw->refresh), "%s", obs_data_get_string(d, "refresh_token"));
		snprintf(tw->user_id, sizeof(tw->user_id), "%s", obs_data_get_string(d, "user_id"));
		snprintf(tw->login, sizeof(tw->login), "%s", obs_data_get_string(d, "login"));
		tw->videos_scope = obs_data_get_bool(d, "permiso_videos");
		obs_data_release(d);
	}
	bfree(path);

	/* ID de la aplicacion de Twitch: el de Qualitron, o uno propio en ajustes.json */
	snprintf(tw->client_id, sizeof(tw->client_id), "%s", QUALITRON_TWITCH_CLIENT_ID);
	path = obs_module_config_path("ajustes.json");
	d = path ? obs_data_create_from_json_file(path) : NULL;
	if (d) {
		const char *own = obs_data_get_string(d, "twitch_client_id");
		if (*own)
			snprintf(tw->client_id, sizeof(tw->client_id), "%s", own);
		obs_data_release(d);
	}
	bfree(path);
}

static void save_account(struct tw_acc *tw)
{
	char *dir = obs_module_config_path("");
	char *path = account_path(tw);
	if (dir && path) {
		os_mkdirs(dir);
		if (!tw->access[0]) {
			os_unlink(path);
		} else {
			obs_data_t *d = obs_data_create();
			obs_data_set_string(d, "access_token", tw->access);
			obs_data_set_string(d, "refresh_token", tw->refresh);
			obs_data_set_string(d, "user_id", tw->user_id);
			obs_data_set_string(d, "login", tw->login);
			obs_data_set_bool(d, "permiso_videos", tw->videos_scope);
			obs_data_save_json_safe(d, path, "tmp", "bak");
			obs_data_release(d);
		}
	}
	bfree(dir);
	bfree(path);
}

/* ---------- panel ---------- */

static void ui_account(struct tw_acc *tw, int state, const char *code, const char *url, const char *msg)
{
	const struct ql_ui *ui = ql_ui_get();
	if (ui->dock_set_account)
		ui->dock_set_account(QL_UI_ABI, QL_SLOT(QL_PLAT_TWITCH, tw->idx), state, tw->login, code, url, msg);
}

static void ui_message(struct tw_acc *tw, const char *msg, bool error)
{
	const struct ql_ui *ui = ql_ui_get();
	if (ui->dock_set_message)
		ui->dock_set_message(QL_UI_ABI, QL_SLOT(QL_PLAT_TWITCH, tw->idx), msg, error);
}

/* ---------- peticiones ---------- */

static obs_data_t *parse(const char *json)
{
	return json && *json == '{' ? obs_data_create_from_json(json) : NULL;
}

static void forget_tokens(struct tw_acc *tw)
{
	pthread_mutex_lock(&tw->mtx);
	tw->access[0] = tw->refresh[0] = 0;
	pthread_mutex_unlock(&tw->mtx);
	save_account(tw);
}

/* Pide un token nuevo con el de refresco. */
static bool refresh_token(struct tw_acc *tw)
{
	if (!tw->refresh[0])
		return false;
	char *rt = ql_url_encode(tw->refresh);
	struct dstr body = {0};
	dstr_printf(&body, "client_id=%s&grant_type=refresh_token&refresh_token=%s", tw->client_id, rt);
	long st = 0;
	char *res = ql_http("POST", ID_URL "/token", "Content-Type: application/x-www-form-urlencoded\r\n", body.array,
			    &st);
	bfree(rt);
	dstr_free(&body);
	obs_data_t *d = st == 200 ? parse(res) : NULL;
	bool ok = false;
	if (d && *obs_data_get_string(d, "access_token")) {
		pthread_mutex_lock(&tw->mtx);
		snprintf(tw->access, sizeof(tw->access), "%s", obs_data_get_string(d, "access_token"));
		snprintf(tw->refresh, sizeof(tw->refresh), "%s", obs_data_get_string(d, "refresh_token"));
		pthread_mutex_unlock(&tw->mtx);
		save_account(tw);
		ok = true;
	}
	obs_data_release(d);
	bfree(res);
	if (!ok && st >= 400 && st < 500) {
		/* el permiso ya no vale (caducado o retirado): hay que volver a conectar */
		blog(LOG_INFO, "[Qualitron] la conexion con Twitch ha caducado");
		forget_tokens(tw);
		ui_account(tw, QL_ACCOUNT_OFF, NULL, NULL, T_("Twitch.Caducado"));
	}
	return ok;
}

/* Llamada a la API con el token; si ha caducado, lo renueva y repite. */
static char *api(struct tw_acc *tw, const char *method, const char *path, const char *json, long *st)
{
	for (int attempt = 0; attempt < 2; attempt++) {
		struct dstr url = {0}, h = {0};
		dstr_printf(&url, "%s%s", API_URL, path);
		dstr_printf(&h, "Client-Id: %s\r\nAuthorization: Bearer %s\r\n%s", tw->client_id, tw->access,
			    json ? "Content-Type: application/json\r\n" : "");
		char *res = ql_http(method, url.array, h.array, json, st);
		dstr_free(&url);
		dstr_free(&h);
		if (*st == 401 && attempt == 0) {
			bfree(res);
			if (!refresh_token(tw))
				return NULL;
			continue;
		}
		return res;
	}
	return NULL;
}

static void error_message(struct tw_acc *tw, long st, const char *res)
{
	struct dstr m = {0};
	obs_data_t *d = parse(res);
	const char *why = d ? obs_data_get_string(d, "message") : "";
	if (st == 0)
		dstr_copy(&m, T_("Twitch.SinConexion"));
	else
		dstr_printf(&m, "%s (%ld%s%s)", T_("Twitch.Error"), st, *why ? ": " : "", why);
	ui_message(tw, m.array, true);
	blog(LOG_WARNING, "[Qualitron] Twitch: %s", m.array);
	obs_data_release(d);
	dstr_free(&m);
}

/* ---------- trabajos ---------- */

/* Lee una lista de textos JSON ("clave":["a","b"]) del texto en bruto y la
 * deja separada por comas (obs_data no guarda listas de textos). */
static void json_string_list(const char *json, const char *key, char *out, size_t size)
{
	struct dstr pat = {0};
	dstr_printf(&pat, "\"%s\":[", key);
	const char *p = json ? strstr(json, pat.array) : NULL;
	dstr_free(&pat);
	size_t o = 0;
	out[0] = 0;
	if (!p)
		return;
	p = strchr(p, '[') + 1;
	while (*p && *p != ']') {
		if (*p != '"') {
			p++;
			continue;
		}
		p++;
		if (o && o + 1 < size)
			out[o++] = ',';
		while (*p && *p != '"') {
			unsigned c = (unsigned char)*p++;
			if (c == '\\' && *p) {
				char e = *p++;
				if (e == 'u' && strlen(p) >= 4) {
					char hex[5] = {p[0], p[1], p[2], p[3], 0};
					c = (unsigned)strtoul(hex, NULL, 16);
					p += 4;
					/* a UTF-8 (sin pares sustitutos: no hacen falta en etiquetas) */
					char u[4];
					size_t n = 0;
					if (c < 0x80) {
						u[n++] = (char)c;
					} else if (c < 0x800) {
						u[n++] = (char)(0xC0 | (c >> 6));
						u[n++] = (char)(0x80 | (c & 0x3F));
					} else {
						u[n++] = (char)(0xE0 | (c >> 12));
						u[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
						u[n++] = (char)(0x80 | (c & 0x3F));
					}
					for (size_t k = 0; k < n && o + 1 < size; k++)
						out[o++] = u[k];
					continue;
				}
				c = (unsigned char)(e == 'n' ? '\n' : e == 't' ? '\t' : e);
			}
			if (c != ',' && o + 1 < size)
				out[o++] = (char)c;
		}
		if (*p == '"')
			p++;
	}
	out[o] = 0;
}


static bool fetch_user(struct tw_acc *tw)
{
	long st = 0;
	char *res = api(tw, "GET", "/users", NULL, &st);
	obs_data_t *d = st == 200 ? parse(res) : NULL;
	obs_data_array_t *arr = d ? obs_data_get_array(d, "data") : NULL;
	obs_data_t *u = arr && obs_data_array_count(arr) ? obs_data_array_item(arr, 0) : NULL;
	bool ok = false;
	if (u) {
		pthread_mutex_lock(&tw->mtx);
		snprintf(tw->user_id, sizeof(tw->user_id), "%s", obs_data_get_string(u, "id"));
		snprintf(tw->login, sizeof(tw->login), "%s", obs_data_get_string(u, "login"));
		pthread_mutex_unlock(&tw->mtx);
		save_account(tw);
		ok = tw->user_id[0] != 0;
	}
	obs_data_release(u);
	obs_data_array_release(arr);
	obs_data_release(d);
	bfree(res);
	return ok;
}

/* espera "secs" segundos o hasta que se cancele */
static bool sleep_or_cancel(struct tw_acc *tw, int secs)
{
	for (int i = 0; i < secs * 10; i++) {
		if (tw->stop || tw->cancel_connect)
			return false;
		os_sleep_ms(100);
	}
	return !(tw->stop || tw->cancel_connect);
}

static void job_connect(struct tw_acc *tw)
{
	tw->cancel_connect = false;
	ui_account(tw, QL_ACCOUNT_BUSY, NULL, NULL, NULL);
	/* el permiso de borrar videos solo se pide si esa opcion esta activada */
	bool videos = tw->want_videos;
	const char *scopes = videos ? "channel%3Amanage%3Abroadcast+channel%3Amanage%3Avideos"
				    : "channel%3Amanage%3Abroadcast";
	struct dstr body = {0};
	dstr_printf(&body, "client_id=%s&scopes=%s", tw->client_id, scopes);
	long st = 0;
	char *res = ql_http("POST", ID_URL "/device", "Content-Type: application/x-www-form-urlencoded\r\n",
			    body.array, &st);
	dstr_free(&body);
	obs_data_t *d = st == 200 ? parse(res) : NULL;
	bfree(res);
	if (!d) {
		ui_account(tw, QL_ACCOUNT_OFF, NULL, NULL, T_(st ? "Twitch.ErrorConectar" : "Twitch.SinConexion"));
		blog(LOG_WARNING, "[Qualitron] Twitch /device: %ld", st);
		return;
	}
	char device[128], code[32], url[256];
	snprintf(device, sizeof(device), "%s", obs_data_get_string(d, "device_code"));
	snprintf(code, sizeof(code), "%s", obs_data_get_string(d, "user_code"));
	snprintf(url, sizeof(url), "%s", obs_data_get_string(d, "verification_uri"));
	int interval = (int)obs_data_get_int(d, "interval");
	int expires = (int)obs_data_get_int(d, "expires_in");
	obs_data_release(d);
	if (interval < 1)
		interval = 5;
	if (expires < 60)
		expires = 1800;
	ui_account(tw, QL_ACCOUNT_WAITING, code, url, NULL);

	uint64_t end = os_gettime_ns() + (uint64_t)expires * 1000000000ULL;
	while (os_gettime_ns() < end) {
		if (!sleep_or_cancel(tw, interval)) {
			ui_account(tw, QL_ACCOUNT_OFF, NULL, NULL, NULL);
			return;
		}
		struct dstr b = {0};
		dstr_printf(&b,
			    "client_id=%s&scopes=%s&device_code=%s"
			    "&grant_type=urn%%3Aietf%%3Aparams%%3Aoauth%%3Agrant-type%%3Adevice_code",
			    tw->client_id, scopes, device);
		long s2 = 0;
		char *r2 = ql_http("POST", ID_URL "/token", "Content-Type: application/x-www-form-urlencoded\r\n",
				   b.array, &s2);
		dstr_free(&b);
		obs_data_t *t = parse(r2);
		bfree(r2);
		if (s2 == 200 && t && *obs_data_get_string(t, "access_token")) {
			pthread_mutex_lock(&tw->mtx);
			snprintf(tw->access, sizeof(tw->access), "%s", obs_data_get_string(t, "access_token"));
			snprintf(tw->refresh, sizeof(tw->refresh), "%s", obs_data_get_string(t, "refresh_token"));
			tw->videos_scope = videos;
			pthread_mutex_unlock(&tw->mtx);
			obs_data_release(t);
			if (fetch_user(tw)) {
				blog(LOG_INFO, "[Qualitron] conectado a Twitch como %s", tw->login);
				ui_account(tw, QL_ACCOUNT_ON, NULL, NULL, NULL);
				pthread_mutex_lock(&tw->mtx);
				tw->jobs |= JOB_RELOAD;
				pthread_mutex_unlock(&tw->mtx);
			} else {
				forget_tokens(tw);
				ui_account(tw, QL_ACCOUNT_OFF, NULL, NULL, T_("Twitch.ErrorConectar"));
			}
			return;
		}
		const char *msg = t ? obs_data_get_string(t, "message") : "";
		bool pending = strstr(msg, "authorization_pending") != NULL;
		bool slow = strstr(msg, "slow_down") != NULL;
		obs_data_release(t);
		if (slow)
			interval++;
		if (!pending && !slow && s2 != 0) {
			/* denegado o codigo caducado */
			ui_account(tw, QL_ACCOUNT_OFF, NULL, NULL, T_("Twitch.Denegado"));
			return;
		}
	}
	ui_account(tw, QL_ACCOUNT_OFF, NULL, NULL, T_("Twitch.CodigoCaducado"));
}

static void fill_live(struct tw_acc *tw, struct ql_stream_info *in)
{
	struct dstr p = {0};
	dstr_printf(&p, "/streams?user_id=%s", tw->user_id);
	long st = 0;
	char *res = api(tw, "GET", p.array, NULL, &st);
	dstr_free(&p);
	obs_data_t *d = st == 200 ? parse(res) : NULL;
	obs_data_array_t *arr = d ? obs_data_get_array(d, "data") : NULL;
	obs_data_t *s = arr && obs_data_array_count(arr) ? obs_data_array_item(arr, 0) : NULL;
	in->live = s != NULL;
	in->viewers = s ? (int)obs_data_get_int(s, "viewer_count") : 0;
	snprintf(in->started_at, sizeof(in->started_at), "%s", s ? obs_data_get_string(s, "started_at") : "");
	obs_data_release(s);
	obs_data_array_release(arr);
	obs_data_release(d);
	bfree(res);
}


static void job_reload(struct tw_acc *tw, bool quiet)
{
	if (!tw->access[0] || !tw->user_id[0])
		return;
	struct dstr p = {0};
	dstr_printf(&p, "/channels?broadcaster_id=%s", tw->user_id);
	long st = 0;
	char *res = api(tw, "GET", p.array, NULL, &st);
	dstr_free(&p);
	obs_data_t *d = st == 200 ? parse(res) : NULL;
	obs_data_array_t *arr = d ? obs_data_get_array(d, "data") : NULL;
	obs_data_t *c = arr && obs_data_array_count(arr) ? obs_data_array_item(arr, 0) : NULL;
	if (!c) {
		if (!quiet && tw->access[0])
			error_message(tw, st, res);
	} else {
		struct ql_stream_info in;
		memset(&in, 0, sizeof(in));
		snprintf(in.title, sizeof(in.title), "%s", obs_data_get_string(c, "title"));
		snprintf(in.category, sizeof(in.category), "%s", obs_data_get_string(c, "game_name"));
		snprintf(in.category_id, sizeof(in.category_id), "%s", obs_data_get_string(c, "game_id"));
		snprintf(in.language, sizeof(in.language), "%s", obs_data_get_string(c, "broadcaster_language"));
		in.branded = obs_data_get_bool(c, "is_branded_content");
		json_string_list(res, "tags", in.tags, sizeof(in.tags));
		json_string_list(res, "content_classification_labels", in.labels, sizeof(in.labels));
		fill_live(tw, &in);
		tw->last_info = in;
		const struct ql_ui *ui = ql_ui_get();
		if (ui->dock_set_info)
			ui->dock_set_info(QL_UI_ABI, QL_SLOT(QL_PLAT_TWITCH, tw->idx), &in);
	}
	obs_data_release(c);
	obs_data_array_release(arr);
	obs_data_release(d);
	bfree(res);
}

static void job_live(struct tw_acc *tw)
{
	if (!tw->access[0] || !tw->user_id[0] || (!tw->last_info.title[0] && !tw->last_info.category[0] && !tw->last_info.language[0]))
		return;
	struct ql_stream_info in = tw->last_info;
	fill_live(tw, &in);
	if (in.live != tw->last_info.live || in.viewers != tw->last_info.viewers) {
		tw->last_info.live = in.live;
		tw->last_info.viewers = in.viewers;
		snprintf(tw->last_info.started_at, sizeof(tw->last_info.started_at), "%s", in.started_at);
		const struct ql_ui *ui = ql_ui_get();
		if (ui->dock_set_info)
			ui->dock_set_info(QL_UI_ABI, QL_SLOT(QL_PLAT_TWITCH, tw->idx), &tw->last_info);
	}
}

/* Busca el id de una categoria por su nombre exacto (sin distinguir mayusculas). */
static bool find_category(struct tw_acc *tw, const char *name, char *id, size_t idsz)
{
	char *q = ql_url_encode(name);
	struct dstr p = {0};
	dstr_printf(&p, "/search/categories?first=20&query=%s", q);
	bfree(q);
	long st = 0;
	char *res = api(tw, "GET", p.array, NULL, &st);
	dstr_free(&p);
	obs_data_t *d = st == 200 ? parse(res) : NULL;
	obs_data_array_t *arr = d ? obs_data_get_array(d, "data") : NULL;
	bool ok = false;
	for (size_t i = 0; arr && i < obs_data_array_count(arr) && !ok; i++) {
		obs_data_t *c = obs_data_array_item(arr, i);
		if (astrcmpi(obs_data_get_string(c, "name"), name) == 0) {
			snprintf(id, idsz, "%s", obs_data_get_string(c, "id"));
			ok = true;
		}
		obs_data_release(c);
	}
	obs_data_array_release(arr);
	obs_data_release(d);
	bfree(res);
	return ok;
}

static void job_save(struct tw_acc *tw, struct ql_stream_info in)
{
	if (!tw->access[0] || !tw->user_id[0])
		return;
	if (in.category[0] && !in.category_id[0] && !find_category(tw, in.category, in.category_id, sizeof(in.category_id))) {
		ui_message(tw, T_("Twitch.CategoriaNoExiste"), true);
		return;
	}
	obs_data_t *b = obs_data_create();
	obs_data_set_string(b, "title", in.title);
	/* "0" quita la categoria */
	obs_data_set_string(b, "game_id", in.category[0] ? in.category_id : "0");
	if (in.language[0])
		obs_data_set_string(b, "broadcaster_language", in.language);
	obs_data_set_bool(b, "is_branded_content", in.branded != 0);

	/* etiquetas: lista de textos -> se monta a mano */
	struct dstr tags = {0};
	dstr_copy(&tags, "[");
	int ntags = 0;
	for (char *p = in.tags; *p && ntags < 10;) {
		char *e = strchr(p, ',');
		size_t n = e ? (size_t)(e - p) : strlen(p);
		if (n) {
			struct dstr one = {0};
			dstr_ncopy(&one, p, n);
			dstr_replace(&one, "\\", "");
			dstr_replace(&one, "\"", "");
			dstr_catf(&tags, "%s\"%s\"", ntags ? "," : "", one.array);
			dstr_free(&one);
			ntags++;
		}
		p = e ? e + 1 : p + n;
	}
	dstr_cat(&tags, "]");

	static const char *const ids[] = {"DebatedSocialIssuesAndPolitics", "DrugsIntoxication", "SexualThemes",
					  "ViolentGraphic", "Gambling", "ProfanityVulgarity"};
	obs_data_array_t *ccl = obs_data_array_create();
	for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
		obs_data_t *it = obs_data_create();
		obs_data_set_string(it, "id", ids[i]);
		bool on = false;
		const char *f = strstr(in.labels, ids[i]);
		if (f && (f == in.labels || f[-1] == ',')) {
			char after = f[strlen(ids[i])];
			on = after == 0 || after == ',';
		}
		obs_data_set_bool(it, "is_enabled", on);
		obs_data_array_push_back(ccl, it);
		obs_data_release(it);
	}
	obs_data_set_array(b, "content_classification_labels", ccl);
	obs_data_array_release(ccl);

	/* obs_data no sabe escribir listas de textos: se anaden las etiquetas al final */
	const char *json0 = obs_data_get_json(b);
	struct dstr json = {0};
	dstr_copy(&json, json0);
	char *close = strrchr(json.array, '}');
	if (close) {
		dstr_resize(&json, (size_t)(close - json.array));
		dstr_catf(&json, ",\"tags\":%s}", tags.array);
	}
	obs_data_release(b);
	dstr_free(&tags);

	struct dstr p = {0};
	dstr_printf(&p, "/channels?broadcaster_id=%s", tw->user_id);
	long st = 0;
	char *res = api(tw, "PATCH", p.array, json.array, &st);
	dstr_free(&p);
	dstr_free(&json);
	if (st == 204 || st == 200) {
		ui_message(tw, T_("Twitch.Guardado"), false);
		blog(LOG_INFO, "[Qualitron] informacion del directo guardada en Twitch");
		bfree(res);
		job_reload(tw, true);
		ui_message(tw, T_("Twitch.Guardado"), false);
	} else {
		if (tw->access[0])
			error_message(tw, st, res);
		bfree(res);
	}
}

static void job_search(struct tw_acc *tw, const char *query)
{
	if (!tw->access[0])
		return;
	char *q = ql_url_encode(query);
	struct dstr p = {0};
	dstr_printf(&p, "/search/categories?first=15&query=%s", q);
	bfree(q);
	long st = 0;
	char *res = api(tw, "GET", p.array, NULL, &st);
	dstr_free(&p);
	obs_data_t *d = st == 200 ? parse(res) : NULL;
	obs_data_array_t *arr = d ? obs_data_get_array(d, "data") : NULL;
	struct dstr names = {0}, ids = {0};
	dstr_copy(&names, "");
	dstr_copy(&ids, "");
	for (size_t i = 0; arr && i < obs_data_array_count(arr); i++) {
		obs_data_t *c = obs_data_array_item(arr, i);
		dstr_catf(&names, "%s\n", obs_data_get_string(c, "name"));
		dstr_catf(&ids, "%s\n", obs_data_get_string(c, "id"));
		obs_data_release(c);
	}
	const struct ql_ui *ui = ql_ui_get();
	if (ui->dock_set_categories && d)
		ui->dock_set_categories(QL_UI_ABI, QL_SLOT(QL_PLAT_TWITCH, tw->idx), query, names.array, ids.array);
	dstr_free(&names);
	dstr_free(&ids);
	obs_data_array_release(arr);
	obs_data_release(d);
	bfree(res);
}

/* ---------- borrar el directo guardado si ha durado poco ---------- */

#define SEC_NS 1000000000ULL

/* "2026-12-08T14:00:00Z" -> hora unix (0 si no se entiende) */
static int64_t parse_time(const char *s)
{
	int y, mo, d, h, mi, se;
	if (!s || sscanf(s, "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &se) != 6)
		return 0;
	/* dias desde 1970 (algoritmo civil) */
	y -= mo <= 2;
	int64_t era = (y >= 0 ? y : y - 399) / 400;
	int64_t yoe = y - era * 400;
	int64_t doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	int64_t days = era * 146097 + doe - 719468;
	return days * 86400 + h * 3600 + mi * 60 + se;
}

/* "1h2m3s" -> segundos (-1 si no se entiende) */
static int parse_duration(const char *s)
{
	int total = 0, n = 0;
	bool any = false;
	if (!s || !*s)
		return -1;
	for (; *s; s++) {
		if (*s >= '0' && *s <= '9') {
			n = n * 10 + (*s - '0');
			any = true;
		} else if (*s == 'h') {
			total += n * 3600;
			n = 0;
		} else if (*s == 'm') {
			total += n * 60;
			n = 0;
		} else if (*s == 's') {
			total += n;
			n = 0;
		} else {
			return -1;
		}
	}
	return any ? total : -1;
}

/* 1: resuelto (borrado o no hay que borrarlo); 0: aun no se puede saber, mirar luego */
static int vod_check(struct tw_acc *tw, int64_t start, int64_t stop, int minutes)
{
	struct dstr path = {0};
	dstr_printf(&path, "/videos?user_id=%s&type=archive&first=10", tw->user_id);
	long st = 0;
	char *res = api(tw, "GET", path.array, NULL, &st);
	dstr_free(&path);
	obs_data_t *d = st == 200 ? parse(res) : NULL;
	bfree(res);
	if (!d)
		return 0;
	obs_data_array_t *arr = obs_data_get_array(d, "data");
	char id[32] = "", stream_id[32] = "";
	int dur = -1;
	size_t index = 0;
	for (size_t i = 0; arr && i < obs_data_array_count(arr) && !id[0]; i++) {
		obs_data_t *v = obs_data_array_item(arr, i);
		int64_t created = parse_time(obs_data_get_string(v, "created_at"));
		/* solo el video de ESTE directo: creado entre que empezo y acabo en OBS */
		if (created && created >= start - 120 && created <= stop + 30) {
			snprintf(id, sizeof(id), "%s", obs_data_get_string(v, "id"));
			snprintf(stream_id, sizeof(stream_id), "%s", obs_data_get_string(v, "stream_id"));
			dur = parse_duration(obs_data_get_string(v, "duration"));
			index = i;
		}
		obs_data_release(v);
	}
	obs_data_array_release(arr);
	obs_data_release(d);
	if (!id[0])
		return 0; /* Twitch aun no lo ha publicado (o el canal no guarda los directos) */
	if (dur < 0 || dur >= minutes * 60) {
		blog(LOG_INFO, "[Qualitron] el directo guardado dura %d s: no se borra", dur);
		return 1;
	}

	/* nunca borrar el video de un directo que sigue en marcha (Twitch a veces
	 * junta en el mismo video un directo que se corta y vuelve enseguida) */
	dstr_printf(&path, "/streams?user_id=%s", tw->user_id);
	res = api(tw, "GET", path.array, NULL, &st);
	dstr_free(&path);
	d = st == 200 ? parse(res) : NULL;
	bfree(res);
	if (!d)
		return 0;
	arr = obs_data_get_array(d, "data");
	bool live = arr && obs_data_array_count(arr) > 0;
	bool same = false;
	if (live) {
		obs_data_t *s = obs_data_array_item(arr, 0);
		same = strcmp(obs_data_get_string(s, "id"), stream_id) == 0;
		obs_data_release(s);
	}
	obs_data_array_release(arr);
	obs_data_release(d);
	if (same) {
		blog(LOG_INFO, "[Qualitron] ese directo guardado es del directo en marcha: no se borra");
		return 1;
	}
	if (live && index == 0)
		return 0; /* en directo y es el video mas nuevo: esperar a ver el del directo actual */

	dstr_printf(&path, "/videos?id=%s", id);
	res = api(tw, "DELETE", path.array, NULL, &st);
	dstr_free(&path);
	if (st == 200) {
		struct dstr m = {0};
		dstr_printf(&m, T_("Twitch.Vods.Borrado"), dur / 60, dur % 60);
		ui_message(tw, m.array, false);
		blog(LOG_INFO, "[Qualitron] directo guardado de %d s borrado de Twitch (menos de %d min)", dur,
		     minutes);
		dstr_free(&m);
	} else if (st == 401 || st == 403) {
		pthread_mutex_lock(&tw->mtx);
		tw->videos_scope = false;
		pthread_mutex_unlock(&tw->mtx);
		if (tw->access[0]) {
			save_account(tw);
			ui_message(tw, T_("Twitch.Vods.Reconectar"), true);
		}
		blog(LOG_WARNING, "[Qualitron] Twitch no deja borrar el directo guardado: %ld", st);
	} else {
		blog(LOG_WARNING, "[Qualitron] no se pudo borrar el directo guardado: %ld", st);
	}
	bfree(res);
	return 1;
}

static void job_vods(struct tw_acc *tw)
{
	static const int WAIT_S[] = {45, 120, 300};
	for (size_t i = 0; i < sizeof(tw->vods) / sizeof(tw->vods[0]); i++) {
		pthread_mutex_lock(&tw->mtx);
		bool due = tw->vods[i].used && os_gettime_ns() >= tw->vods[i].next;
		int64_t start = tw->vods[i].start, stop = tw->vods[i].stop;
		int minutes = tw->vods[i].minutes, tries = tw->vods[i].tries;
		pthread_mutex_unlock(&tw->mtx);
		if (!due)
			continue;
		bool done = !tw->access[0] || !tw->videos_scope || vod_check(tw, start, stop, minutes) || tries >= 2;
		pthread_mutex_lock(&tw->mtx);
		if (done) {
			tw->vods[i].used = false;
		} else {
			tw->vods[i].tries = tries + 1;
			tw->vods[i].next = os_gettime_ns() + (uint64_t)WAIT_S[tries + 1] * SEC_NS;
		}
		pthread_mutex_unlock(&tw->mtx);
	}
}

static void *worker(void *arg)
{
	struct tw_acc *tw = arg;
	os_set_thread_name("qualitron-twitch");
	while (!tw->stop) {
		os_event_timedwait(tw->wake, 1000);
		if (tw->stop)
			break;
		pthread_mutex_lock(&tw->mtx);
		int jobs = tw->jobs;
		tw->jobs = 0;
		struct ql_stream_info save = tw->pending_save;
		char search[128];
		snprintf(search, sizeof(search), "%s", tw->pending_search);
		bool live = os_gettime_ns() >= tw->next_live;
		if (live)
			tw->next_live = os_gettime_ns() + LIVE_REFRESH_S * 1000000000ULL;
		char revoke[128] = "";
		if (jobs & JOB_REVOKE) {
			snprintf(revoke, sizeof(revoke), "%s", tw->revoke_token);
			tw->revoke_token[0] = 0;
		}
		pthread_mutex_unlock(&tw->mtx);

		if (revoke[0]) {
			struct dstr body = {0};
			dstr_printf(&body, "client_id=%s&token=%s", tw->client_id, revoke);
			long st = 0;
			char *res = ql_http("POST", ID_URL "/revoke", "Content-Type: application/x-www-form-urlencoded\r\n",
					    body.array, &st);
			bfree(res);
			dstr_free(&body);
		}

		if (jobs & JOB_CONNECT)
			job_connect(tw);
		if (jobs & JOB_SAVE)
			job_save(tw, save);
		if (jobs & JOB_SEARCH)
			job_search(tw, search);
		if (jobs & JOB_RELOAD)
			job_reload(tw, false);
		else if (live || (jobs & JOB_LIVE))
			job_live(tw);
		if (jobs & JOB_VOD_HINT)
			ui_message(tw, T_("Twitch.Vods.Reconectar"), true);
		job_vods(tw);
	}
	return NULL;
}

static void add_job(struct tw_acc *tw, int job)
{
	pthread_mutex_lock(&tw->mtx);
	tw->jobs |= job;
	pthread_mutex_unlock(&tw->mtx);
	if (tw->wake)
		os_event_signal(tw->wake);
}

/* ---------- lo que usa el resto del plugin ---------- */

static struct tw_acc *acc(int a)
{
	return a >= 0 && a < QL_MAX_ACCOUNTS ? &accs[a] : NULL;
}

static void start(struct tw_acc *tw)
{
	if (tw->started)
		return;
	tw->stop = false;
	tw->next_live = os_gettime_ns() + LIVE_REFRESH_S * 1000000000ULL;
	os_event_init(&tw->wake, OS_EVENT_TYPE_AUTO);
	tw->thread_ok = pthread_create(&tw->thread, NULL, worker, tw) == 0;
	tw->started = true;
}

void ql_twitch_init(void)
{
	for (int a = 0; a < QL_MAX_ACCOUNTS; a++) {
		struct tw_acc *tw = &accs[a];
		memset(tw, 0, sizeof(*tw));
		tw->idx = a;
		pthread_mutex_init(&tw->mtx, NULL);
		load_account(tw);
		/* las cuentas extra solo se arrancan si estan conectadas */
		if (a == 0 || tw->access[0])
			start(tw);
		if (tw->access[0]) {
			ui_account(tw, QL_ACCOUNT_ON, NULL, NULL, NULL);
			add_job(tw, JOB_RELOAD);
		} else if (a == 0) {
			ui_account(tw, QL_ACCOUNT_OFF, NULL, NULL, NULL);
		}
	}
}

void ql_twitch_shutdown(void)
{
	for (int a = 0; a < QL_MAX_ACCOUNTS; a++) {
		struct tw_acc *tw = &accs[a];
		if (!tw->started)
			continue;
		tw->stop = true;
		tw->cancel_connect = true;
		if (tw->wake)
			os_event_signal(tw->wake);
		if (tw->thread_ok)
			pthread_join(tw->thread, NULL);
		tw->thread_ok = false;
		if (tw->wake)
			os_event_destroy(tw->wake);
		tw->wake = NULL;
		tw->started = false;
	}
}

void ql_twitch_connect(int a)
{
	struct tw_acc *tw = acc(a);
	if (!tw)
		return;
	if (!tw->client_id[0]) {
		ui_account(tw, QL_ACCOUNT_OFF, NULL, NULL, T_("Twitch.ErrorConectar"));
		return;
	}
	start(tw);
	add_job(tw, JOB_CONNECT);
}

void ql_twitch_cancel(int a)
{
	struct tw_acc *tw = acc(a);
	if (tw)
		tw->cancel_connect = true;
}

void ql_twitch_disconnect(int a)
{
	struct tw_acc *tw = acc(a);
	if (!tw)
		return;
	/* se olvida ya; el permiso se retira en Twitch desde el hilo (sin frenar OBS) */
	pthread_mutex_lock(&tw->mtx);
	memcpy(tw->revoke_token, tw->access, sizeof(tw->revoke_token)); /* mismo tamaño */
	tw->revoke_token[sizeof(tw->revoke_token) - 1] = 0;
	tw->access[0] = tw->refresh[0] = tw->user_id[0] = tw->login[0] = 0;
	tw->videos_scope = false;
	memset(&tw->last_info, 0, sizeof(tw->last_info));
	pthread_mutex_unlock(&tw->mtx);
	save_account(tw);
	add_job(tw, JOB_REVOKE);
	ui_account(tw, QL_ACCOUNT_OFF, NULL, NULL, NULL);
}

void ql_twitch_reload(int a)
{
	struct tw_acc *tw = acc(a);
	if (tw)
		add_job(tw, JOB_RELOAD);
}

void ql_twitch_save(int a, const struct ql_stream_info *info)
{
	struct tw_acc *tw = acc(a);
	if (!tw)
		return;
	pthread_mutex_lock(&tw->mtx);
	tw->pending_save = *info;
	pthread_mutex_unlock(&tw->mtx);
	add_job(tw, JOB_SAVE);
}

void ql_twitch_search(int a, const char *query)
{
	struct tw_acc *tw = acc(a);
	if (!tw)
		return;
	pthread_mutex_lock(&tw->mtx);
	snprintf(tw->pending_search, sizeof(tw->pending_search), "%s", query ? query : "");
	pthread_mutex_unlock(&tw->mtx);
	add_job(tw, JOB_SEARCH);
}

void ql_twitch_stream_changed(void)
{
	/* al empezar o acabar el directo, actualizar "en directo" en unos segundos */
	for (int a = 0; a < QL_MAX_ACCOUNTS; a++) {
		struct tw_acc *tw = &accs[a];
		pthread_mutex_lock(&tw->mtx);
		tw->next_live = os_gettime_ns() + 8 * 1000000000ULL;
		pthread_mutex_unlock(&tw->mtx);
	}
}

void ql_twitch_short_vods(bool on)
{
	for (int a = 0; a < QL_MAX_ACCOUNTS; a++) {
		struct tw_acc *tw = &accs[a];
		pthread_mutex_lock(&tw->mtx);
		bool hint = on && !tw->want_videos && tw->access[0] && !tw->videos_scope;
		tw->want_videos = on;
		pthread_mutex_unlock(&tw->mtx);
		/* activada con una conexion antigua: hay que volver a conectar para dar el permiso */
		if (hint && tw->started)
			add_job(tw, JOB_VOD_HINT);
	}
}

void ql_twitch_stream_ended(int64_t start_t, int64_t stop_t, int minutes)
{
	for (int a = 0; a < QL_MAX_ACCOUNTS; a++) {
		struct tw_acc *tw = &accs[a];
		pthread_mutex_lock(&tw->mtx);
		if (tw->started && tw->want_videos && tw->access[0] && start_t > 0 && stop_t >= start_t &&
		    stop_t - start_t < (int64_t)minutes * 60) {
			for (size_t i = 0; i < sizeof(tw->vods) / sizeof(tw->vods[0]); i++) {
				if (tw->vods[i].used)
					continue;
				tw->vods[i].used = true;
				tw->vods[i].start = start_t;
				tw->vods[i].stop = stop_t;
				tw->vods[i].minutes = minutes;
				tw->vods[i].tries = 0;
				tw->vods[i].next = os_gettime_ns() + 45 * SEC_NS;
				break;
			}
		}
		pthread_mutex_unlock(&tw->mtx);
	}
}

bool ql_twitch_login(char *out, size_t size)
{
	struct tw_acc *tw = &accs[0];
	pthread_mutex_lock(&tw->mtx);
	bool ok = tw->access[0] && tw->login[0];
	if (ok)
		snprintf(out, size, "%s", tw->login);
	pthread_mutex_unlock(&tw->mtx);
	return ok;
}
