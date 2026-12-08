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
};

static struct {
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
} tw = {.mtx = PTHREAD_MUTEX_INITIALIZER};

/* ---------- guardar la cuenta ---------- */

static void load_account(void)
{
	char *path = obs_module_config_path("cuenta.json");
	obs_data_t *d = path ? obs_data_create_from_json_file_safe(path, "bak") : NULL;
	if (d) {
		snprintf(tw.access, sizeof(tw.access), "%s", obs_data_get_string(d, "access_token"));
		snprintf(tw.refresh, sizeof(tw.refresh), "%s", obs_data_get_string(d, "refresh_token"));
		snprintf(tw.user_id, sizeof(tw.user_id), "%s", obs_data_get_string(d, "user_id"));
		snprintf(tw.login, sizeof(tw.login), "%s", obs_data_get_string(d, "login"));
		obs_data_release(d);
	}
	bfree(path);

	/* ID de la aplicacion de Twitch: el de Qualitron, o uno propio en ajustes.json */
	snprintf(tw.client_id, sizeof(tw.client_id), "%s", QUALITRON_TWITCH_CLIENT_ID);
	path = obs_module_config_path("ajustes.json");
	d = path ? obs_data_create_from_json_file(path) : NULL;
	if (d) {
		const char *own = obs_data_get_string(d, "twitch_client_id");
		if (*own)
			snprintf(tw.client_id, sizeof(tw.client_id), "%s", own);
		obs_data_release(d);
	}
	bfree(path);
}

static void save_account(void)
{
	char *dir = obs_module_config_path("");
	char *path = obs_module_config_path("cuenta.json");
	if (dir && path) {
		os_mkdirs(dir);
		if (!tw.access[0]) {
			os_unlink(path);
		} else {
			obs_data_t *d = obs_data_create();
			obs_data_set_string(d, "access_token", tw.access);
			obs_data_set_string(d, "refresh_token", tw.refresh);
			obs_data_set_string(d, "user_id", tw.user_id);
			obs_data_set_string(d, "login", tw.login);
			obs_data_save_json_safe(d, path, "tmp", "bak");
			obs_data_release(d);
		}
	}
	bfree(dir);
	bfree(path);
}

/* ---------- panel ---------- */

static void ui_account(int state, const char *code, const char *url, const char *msg)
{
	const struct ql_ui *ui = ql_ui_get();
	if (ui->dock_set_account)
		ui->dock_set_account(QL_UI_ABI, QL_PLAT_TWITCH, state, tw.login, code, url, msg);
}

static void ui_message(const char *msg, bool error)
{
	const struct ql_ui *ui = ql_ui_get();
	if (ui->dock_set_message)
		ui->dock_set_message(QL_UI_ABI, QL_PLAT_TWITCH, msg, error);
}

/* ---------- peticiones ---------- */

static obs_data_t *parse(const char *json)
{
	return json && *json == '{' ? obs_data_create_from_json(json) : NULL;
}

static void forget_tokens(void)
{
	pthread_mutex_lock(&tw.mtx);
	tw.access[0] = tw.refresh[0] = 0;
	pthread_mutex_unlock(&tw.mtx);
	save_account();
}

/* Pide un token nuevo con el de refresco. */
static bool refresh_token(void)
{
	if (!tw.refresh[0])
		return false;
	char *rt = ql_url_encode(tw.refresh);
	struct dstr body = {0};
	dstr_printf(&body, "client_id=%s&grant_type=refresh_token&refresh_token=%s", tw.client_id, rt);
	long st = 0;
	char *res = ql_http("POST", ID_URL "/token", "Content-Type: application/x-www-form-urlencoded\r\n", body.array,
			    &st);
	bfree(rt);
	dstr_free(&body);
	obs_data_t *d = st == 200 ? parse(res) : NULL;
	bool ok = false;
	if (d && *obs_data_get_string(d, "access_token")) {
		pthread_mutex_lock(&tw.mtx);
		snprintf(tw.access, sizeof(tw.access), "%s", obs_data_get_string(d, "access_token"));
		snprintf(tw.refresh, sizeof(tw.refresh), "%s", obs_data_get_string(d, "refresh_token"));
		pthread_mutex_unlock(&tw.mtx);
		save_account();
		ok = true;
	}
	obs_data_release(d);
	bfree(res);
	if (!ok && st >= 400 && st < 500) {
		/* el permiso ya no vale (caducado o retirado): hay que volver a conectar */
		blog(LOG_INFO, "[Qualitron] la conexion con Twitch ha caducado");
		forget_tokens();
		ui_account(QL_ACCOUNT_OFF, NULL, NULL, T_("Twitch.Caducado"));
	}
	return ok;
}

/* Llamada a la API con el token; si ha caducado, lo renueva y repite. */
static char *api(const char *method, const char *path, const char *json, long *st)
{
	for (int attempt = 0; attempt < 2; attempt++) {
		struct dstr url = {0}, h = {0};
		dstr_printf(&url, "%s%s", API_URL, path);
		dstr_printf(&h, "Client-Id: %s\r\nAuthorization: Bearer %s\r\n%s", tw.client_id, tw.access,
			    json ? "Content-Type: application/json\r\n" : "");
		char *res = ql_http(method, url.array, h.array, json, st);
		dstr_free(&url);
		dstr_free(&h);
		if (*st == 401 && attempt == 0) {
			bfree(res);
			if (!refresh_token())
				return NULL;
			continue;
		}
		return res;
	}
	return NULL;
}

static void error_message(long st, const char *res)
{
	struct dstr m = {0};
	obs_data_t *d = parse(res);
	const char *why = d ? obs_data_get_string(d, "message") : "";
	if (st == 0)
		dstr_copy(&m, T_("Twitch.SinConexion"));
	else
		dstr_printf(&m, "%s (%ld%s%s)", T_("Twitch.Error"), st, *why ? ": " : "", why);
	ui_message(m.array, true);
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


static bool fetch_user(void)
{
	long st = 0;
	char *res = api("GET", "/users", NULL, &st);
	obs_data_t *d = st == 200 ? parse(res) : NULL;
	obs_data_array_t *arr = d ? obs_data_get_array(d, "data") : NULL;
	obs_data_t *u = arr && obs_data_array_count(arr) ? obs_data_array_item(arr, 0) : NULL;
	bool ok = false;
	if (u) {
		pthread_mutex_lock(&tw.mtx);
		snprintf(tw.user_id, sizeof(tw.user_id), "%s", obs_data_get_string(u, "id"));
		snprintf(tw.login, sizeof(tw.login), "%s", obs_data_get_string(u, "login"));
		pthread_mutex_unlock(&tw.mtx);
		save_account();
		ok = tw.user_id[0] != 0;
	}
	obs_data_release(u);
	obs_data_array_release(arr);
	obs_data_release(d);
	bfree(res);
	return ok;
}

/* espera "secs" segundos o hasta que se cancele */
static bool sleep_or_cancel(int secs)
{
	for (int i = 0; i < secs * 10; i++) {
		if (tw.stop || tw.cancel_connect)
			return false;
		os_sleep_ms(100);
	}
	return !(tw.stop || tw.cancel_connect);
}

static void job_connect(void)
{
	tw.cancel_connect = false;
	ui_account(QL_ACCOUNT_BUSY, NULL, NULL, NULL);
	struct dstr body = {0};
	dstr_printf(&body, "client_id=%s&scopes=%s", tw.client_id, "channel%3Amanage%3Abroadcast");
	long st = 0;
	char *res = ql_http("POST", ID_URL "/device", "Content-Type: application/x-www-form-urlencoded\r\n",
			    body.array, &st);
	dstr_free(&body);
	obs_data_t *d = st == 200 ? parse(res) : NULL;
	bfree(res);
	if (!d) {
		ui_account(QL_ACCOUNT_OFF, NULL, NULL, T_(st ? "Twitch.ErrorConectar" : "Twitch.SinConexion"));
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
	ui_account(QL_ACCOUNT_WAITING, code, url, NULL);

	uint64_t end = os_gettime_ns() + (uint64_t)expires * 1000000000ULL;
	while (os_gettime_ns() < end) {
		if (!sleep_or_cancel(interval)) {
			ui_account(QL_ACCOUNT_OFF, NULL, NULL, NULL);
			return;
		}
		struct dstr b = {0};
		dstr_printf(&b,
			    "client_id=%s&scopes=%s&device_code=%s"
			    "&grant_type=urn%%3Aietf%%3Aparams%%3Aoauth%%3Agrant-type%%3Adevice_code",
			    tw.client_id, "channel%3Amanage%3Abroadcast", device);
		long s2 = 0;
		char *r2 = ql_http("POST", ID_URL "/token", "Content-Type: application/x-www-form-urlencoded\r\n",
				   b.array, &s2);
		dstr_free(&b);
		obs_data_t *t = parse(r2);
		bfree(r2);
		if (s2 == 200 && t && *obs_data_get_string(t, "access_token")) {
			pthread_mutex_lock(&tw.mtx);
			snprintf(tw.access, sizeof(tw.access), "%s", obs_data_get_string(t, "access_token"));
			snprintf(tw.refresh, sizeof(tw.refresh), "%s", obs_data_get_string(t, "refresh_token"));
			pthread_mutex_unlock(&tw.mtx);
			obs_data_release(t);
			if (fetch_user()) {
				blog(LOG_INFO, "[Qualitron] conectado a Twitch como %s", tw.login);
				ui_account(QL_ACCOUNT_ON, NULL, NULL, NULL);
				pthread_mutex_lock(&tw.mtx);
				tw.jobs |= JOB_RELOAD;
				pthread_mutex_unlock(&tw.mtx);
			} else {
				forget_tokens();
				ui_account(QL_ACCOUNT_OFF, NULL, NULL, T_("Twitch.ErrorConectar"));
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
			ui_account(QL_ACCOUNT_OFF, NULL, NULL, T_("Twitch.Denegado"));
			return;
		}
	}
	ui_account(QL_ACCOUNT_OFF, NULL, NULL, T_("Twitch.CodigoCaducado"));
}

static void fill_live(struct ql_stream_info *in)
{
	struct dstr p = {0};
	dstr_printf(&p, "/streams?user_id=%s", tw.user_id);
	long st = 0;
	char *res = api("GET", p.array, NULL, &st);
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

static struct ql_stream_info last_info;

static void job_reload(bool quiet)
{
	if (!tw.access[0] || !tw.user_id[0])
		return;
	struct dstr p = {0};
	dstr_printf(&p, "/channels?broadcaster_id=%s", tw.user_id);
	long st = 0;
	char *res = api("GET", p.array, NULL, &st);
	dstr_free(&p);
	obs_data_t *d = st == 200 ? parse(res) : NULL;
	obs_data_array_t *arr = d ? obs_data_get_array(d, "data") : NULL;
	obs_data_t *c = arr && obs_data_array_count(arr) ? obs_data_array_item(arr, 0) : NULL;
	if (!c) {
		if (!quiet && tw.access[0])
			error_message(st, res);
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
		fill_live(&in);
		last_info = in;
		const struct ql_ui *ui = ql_ui_get();
		if (ui->dock_set_info)
			ui->dock_set_info(QL_UI_ABI, QL_PLAT_TWITCH, &in);
	}
	obs_data_release(c);
	obs_data_array_release(arr);
	obs_data_release(d);
	bfree(res);
}

static void job_live(void)
{
	if (!tw.access[0] || !tw.user_id[0] || (!last_info.title[0] && !last_info.category[0] && !last_info.language[0]))
		return;
	struct ql_stream_info in = last_info;
	fill_live(&in);
	if (in.live != last_info.live || in.viewers != last_info.viewers) {
		last_info.live = in.live;
		last_info.viewers = in.viewers;
		snprintf(last_info.started_at, sizeof(last_info.started_at), "%s", in.started_at);
		const struct ql_ui *ui = ql_ui_get();
		if (ui->dock_set_info)
			ui->dock_set_info(QL_UI_ABI, QL_PLAT_TWITCH, &last_info);
	}
}

/* Busca el id de una categoria por su nombre exacto (sin distinguir mayusculas). */
static bool find_category(const char *name, char *id, size_t idsz)
{
	char *q = ql_url_encode(name);
	struct dstr p = {0};
	dstr_printf(&p, "/search/categories?first=20&query=%s", q);
	bfree(q);
	long st = 0;
	char *res = api("GET", p.array, NULL, &st);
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

static void job_save(struct ql_stream_info in)
{
	if (!tw.access[0] || !tw.user_id[0])
		return;
	if (in.category[0] && !in.category_id[0] && !find_category(in.category, in.category_id, sizeof(in.category_id))) {
		ui_message(T_("Twitch.CategoriaNoExiste"), true);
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
	dstr_printf(&p, "/channels?broadcaster_id=%s", tw.user_id);
	long st = 0;
	char *res = api("PATCH", p.array, json.array, &st);
	dstr_free(&p);
	dstr_free(&json);
	if (st == 204 || st == 200) {
		ui_message(T_("Twitch.Guardado"), false);
		blog(LOG_INFO, "[Qualitron] informacion del directo guardada en Twitch");
		bfree(res);
		job_reload(true);
		ui_message(T_("Twitch.Guardado"), false);
	} else {
		if (tw.access[0])
			error_message(st, res);
		bfree(res);
	}
}

static void job_search(const char *query)
{
	if (!tw.access[0])
		return;
	char *q = ql_url_encode(query);
	struct dstr p = {0};
	dstr_printf(&p, "/search/categories?first=15&query=%s", q);
	bfree(q);
	long st = 0;
	char *res = api("GET", p.array, NULL, &st);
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
		ui->dock_set_categories(QL_UI_ABI, QL_PLAT_TWITCH, query, names.array, ids.array);
	dstr_free(&names);
	dstr_free(&ids);
	obs_data_array_release(arr);
	obs_data_release(d);
	bfree(res);
}

static void *worker(void *arg)
{
	(void)arg;
	os_set_thread_name("qualitron-twitch");
	while (!tw.stop) {
		os_event_timedwait(tw.wake, 1000);
		if (tw.stop)
			break;
		pthread_mutex_lock(&tw.mtx);
		int jobs = tw.jobs;
		tw.jobs = 0;
		struct ql_stream_info save = tw.pending_save;
		char search[128];
		snprintf(search, sizeof(search), "%s", tw.pending_search);
		bool live = os_gettime_ns() >= tw.next_live;
		if (live)
			tw.next_live = os_gettime_ns() + LIVE_REFRESH_S * 1000000000ULL;
		char revoke[128] = "";
		if (jobs & JOB_REVOKE) {
			snprintf(revoke, sizeof(revoke), "%s", tw.revoke_token);
			tw.revoke_token[0] = 0;
		}
		pthread_mutex_unlock(&tw.mtx);

		if (revoke[0]) {
			struct dstr body = {0};
			dstr_printf(&body, "client_id=%s&token=%s", tw.client_id, revoke);
			long st = 0;
			char *res = ql_http("POST", ID_URL "/revoke", "Content-Type: application/x-www-form-urlencoded\r\n",
					    body.array, &st);
			bfree(res);
			dstr_free(&body);
		}

		if (jobs & JOB_CONNECT)
			job_connect();
		if (jobs & JOB_SAVE)
			job_save(save);
		if (jobs & JOB_SEARCH)
			job_search(search);
		if (jobs & JOB_RELOAD)
			job_reload(false);
		else if (live || (jobs & JOB_LIVE))
			job_live();
	}
	return NULL;
}

static void add_job(int job)
{
	pthread_mutex_lock(&tw.mtx);
	tw.jobs |= job;
	pthread_mutex_unlock(&tw.mtx);
	if (tw.wake)
		os_event_signal(tw.wake);
}

/* ---------- lo que usa el resto del plugin ---------- */

void ql_twitch_init(void)
{
	load_account();
	tw.stop = false;
	tw.next_live = os_gettime_ns() + LIVE_REFRESH_S * 1000000000ULL;
	os_event_init(&tw.wake, OS_EVENT_TYPE_AUTO);
	tw.thread_ok = pthread_create(&tw.thread, NULL, worker, NULL) == 0;
	if (tw.access[0]) {
		ui_account(QL_ACCOUNT_ON, NULL, NULL, NULL);
		add_job(JOB_RELOAD);
	} else {
		ui_account(QL_ACCOUNT_OFF, NULL, NULL, NULL);
	}
}

void ql_twitch_shutdown(void)
{
	tw.stop = true;
	tw.cancel_connect = true;
	if (tw.wake)
		os_event_signal(tw.wake);
	if (tw.thread_ok)
		pthread_join(tw.thread, NULL);
	tw.thread_ok = false;
	if (tw.wake)
		os_event_destroy(tw.wake);
	tw.wake = NULL;
}

void ql_twitch_connect(void)
{
	if (!tw.client_id[0]) {
		ui_account(QL_ACCOUNT_OFF, NULL, NULL, T_("Twitch.ErrorConectar"));
		return;
	}
	add_job(JOB_CONNECT);
}

void ql_twitch_cancel(void)
{
	tw.cancel_connect = true;
}

void ql_twitch_disconnect(void)
{
	/* se olvida ya; el permiso se retira en Twitch desde el hilo (sin frenar OBS) */
	pthread_mutex_lock(&tw.mtx);
	snprintf(tw.revoke_token, sizeof(tw.revoke_token), "%s", tw.access);
	tw.access[0] = tw.refresh[0] = tw.user_id[0] = tw.login[0] = 0;
	pthread_mutex_unlock(&tw.mtx);
	save_account();
	memset(&last_info, 0, sizeof(last_info));
	add_job(JOB_REVOKE);
	ui_account(QL_ACCOUNT_OFF, NULL, NULL, NULL);
}

void ql_twitch_reload(void)
{
	add_job(JOB_RELOAD);
}

void ql_twitch_save(const struct ql_stream_info *info)
{
	pthread_mutex_lock(&tw.mtx);
	tw.pending_save = *info;
	pthread_mutex_unlock(&tw.mtx);
	add_job(JOB_SAVE);
}

void ql_twitch_search(const char *query)
{
	pthread_mutex_lock(&tw.mtx);
	snprintf(tw.pending_search, sizeof(tw.pending_search), "%s", query ? query : "");
	pthread_mutex_unlock(&tw.mtx);
	add_job(JOB_SEARCH);
}

void ql_twitch_stream_changed(void)
{
	/* al empezar o acabar el directo, actualizar "en directo" en unos segundos */
	pthread_mutex_lock(&tw.mtx);
	tw.next_live = os_gettime_ns() + 8 * 1000000000ULL;
	pthread_mutex_unlock(&tw.mtx);
}

bool ql_twitch_login(char *out, size_t size)
{
	pthread_mutex_lock(&tw.mtx);
	bool ok = tw.access[0] && tw.login[0];
	if (ok)
		snprintf(out, size, "%s", tw.login);
	pthread_mutex_unlock(&tw.mtx);
	return ok;
}
