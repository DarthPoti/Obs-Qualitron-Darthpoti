/*
 * Qualitron by DarthPoti - cuenta de YouTube e informacion del directo
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Solo la API oficial (YouTube Data API v3):
 *  - Conexion con codigo (flujo de Google para teles y dispositivos):
 *    el streamer escribe un codigo en google.com/device. Permiso:
 *    https://www.googleapis.com/auth/youtube.
 *  - liveBroadcasts.list (directo activo o el proximo programado),
 *    videos.list / videos.update (titulo, categoria, "hecho para ninos")
 *    y videoCategories.list.
 * Google da un cupo diario compartido por todos los usuarios de Qualitron:
 * cambiar el titulo gasta 50 unidades, leer 1. Por eso no se mira cada
 * minuto como en Twitch y Kick: solo al abrir, al recargar, al guardar y
 * al empezar o acabar el directo.
 */
#include <obs-module.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "youtube.h"
#include "plat.h"
#include "http.h"
#include "version.h"
#if defined(__has_include)
#if __has_include("qualitron-secretos.h")
#include "qualitron-secretos.h"
#endif
#endif

#define T_(s) obs_module_text(s)
#define OAUTH_URL "https://oauth2.googleapis.com"
#define API_URL "https://www.googleapis.com/youtube/v3"
#define SCOPE "https%3A%2F%2Fwww.googleapis.com%2Fauth%2Fyoutube"
#define FORM "Content-Type: application/x-www-form-urlencoded\r\n"

static struct ql_plat yps[QL_MAX_ACCOUNTS];
static char yt_files[QL_MAX_ACCOUNTS][32];
static char yt_videos[QL_MAX_ACCOUNTS][32]; /* directo que se esta editando en cada cuenta */
#define VIDEO_ID(p) ((char *)(p)->extra)

/* categorias que se pueden elegir (iguales para todas las cuentas) */
static struct {
	struct dstr names, ids;
	char cats_lang[16];
} yt;

/* ---------- errores ---------- */

/* mensaje del error de Google ("error":{"message":..,"errors":[{"reason":..}]}) */
static void google_error(long st, const char *res, char *why, size_t size)
{
	why[0] = 0;
	obs_data_t *d = ql_json(res);
	obs_data_t *e = d ? obs_data_get_obj(d, "error") : NULL;
	if (e)
		snprintf(why, size, "%s", obs_data_get_string(e, "message"));
	else if (d)
		snprintf(why, size, "%s", obs_data_get_string(d, "error_description"));
	obs_data_release(e);
	obs_data_release(d);
	(void)st;
}

static void show_error(struct ql_plat *p, long st, const char *res)
{
	if (res && strstr(res, "quotaExceeded")) {
		ql_plat_ui_message(p, T_("YouTube.Cupo"), true);
		blog(LOG_WARNING, "[Qualitron] YouTube: cupo diario agotado");
		return;
	}
	if (res && (strstr(res, "liveStreamingNotEnabled") || strstr(res, "insufficientLivePermissions"))) {
		ql_plat_ui_message(p, T_("YouTube.SinDirectos"), true);
		return;
	}
	char why[300];
	google_error(st, res, why, sizeof(why));
	ql_plat_error(p, st, why);
}

/* ---------- conexion ---------- */

static bool take_tokens(struct ql_plat *p, const char *res)
{
	obs_data_t *t = ql_json(res);
	bool ok = t && *obs_data_get_string(t, "access_token");
	if (ok)
		ql_plat_set_tokens(p, obs_data_get_string(t, "access_token"), obs_data_get_string(t, "refresh_token"));
	obs_data_release(t);
	return ok;
}

static bool yt_refresh(struct ql_plat *p)
{
	if (!p->refresh[0])
		return false;
	char *rt = ql_url_encode(p->refresh);
	char *sec = ql_url_encode(p->secret);
	char *cid = ql_url_encode(p->client_id);
	struct dstr body = {0};
	dstr_printf(&body, "grant_type=refresh_token&client_id=%s&client_secret=%s&refresh_token=%s", cid, sec, rt);
	long st = 0;
	char *res = ql_http("POST", OAUTH_URL "/token", FORM, body.array, &st);
	bfree(rt);
	bfree(sec);
	bfree(cid);
	dstr_free(&body);
	bool ok = st == 200 && take_tokens(p, res);
	bfree(res);
	if (!ok && st >= 400 && st < 500) {
		/* en modo de prueba de Google el permiso dura 7 dias */
		blog(LOG_INFO, "[Qualitron] la conexion con YouTube ha caducado");
		ql_plat_forget(p);
		ql_plat_ui_account(p, QL_ACCOUNT_OFF, NULL, NULL, T_("YouTube.Caducado"));
	}
	return ok;
}

static bool fetch_user(struct ql_plat *p)
{
	long st = 0;
	char *res = ql_plat_api(p, "GET", API_URL "/channels?part=snippet&mine=true", NULL, &st);
	obs_data_t *d = st == 200 ? ql_json(res) : NULL;
	obs_data_array_t *arr = d ? obs_data_get_array(d, "items") : NULL;
	obs_data_t *c = arr && obs_data_array_count(arr) ? obs_data_array_item(arr, 0) : NULL;
	bool ok = false;
	if (c) {
		obs_data_t *sn = obs_data_get_obj(c, "snippet");
		pthread_mutex_lock(&p->mtx);
		snprintf(p->user_id, sizeof(p->user_id), "%s", obs_data_get_string(c, "id"));
		snprintf(p->login, sizeof(p->login), "%s", sn ? obs_data_get_string(sn, "title") : "");
		pthread_mutex_unlock(&p->mtx);
		obs_data_release(sn);
		ql_plat_save_account(p);
		ok = true;
	} else {
		blog(LOG_WARNING, "[Qualitron] YouTube channels: %ld", st);
	}
	obs_data_release(c);
	obs_data_array_release(arr);
	obs_data_release(d);
	bfree(res);
	return ok;
}

static void yt_connect(struct ql_plat *p)
{
	ql_plat_ui_account(p, QL_ACCOUNT_BUSY, NULL, NULL, NULL);
	char *cid = ql_url_encode(p->client_id);
	struct dstr body = {0};
	dstr_printf(&body, "client_id=%s&scope=%s", cid, SCOPE);
	long st = 0;
	char *res = ql_http("POST", OAUTH_URL "/device/code", FORM, body.array, &st);
	dstr_free(&body);
	obs_data_t *d = st == 200 ? ql_json(res) : NULL;
	if (!d) {
		blog(LOG_WARNING, "[Qualitron] YouTube /device/code: %ld %s", st, res ? res : "");
		bfree(res);
		bfree(cid);
		ql_plat_ui_account(p, QL_ACCOUNT_OFF, NULL, NULL,
				   T_(st ? "YouTube.ErrorConectar" : "YouTube.SinConexion"));
		return;
	}
	bfree(res);
	char device[256], code[32], url[256];
	snprintf(device, sizeof(device), "%s", obs_data_get_string(d, "device_code"));
	snprintf(code, sizeof(code), "%s", obs_data_get_string(d, "user_code"));
	snprintf(url, sizeof(url), "%s", obs_data_get_string(d, "verification_url"));
	if (!url[0])
		snprintf(url, sizeof(url), "%s", "https://www.google.com/device");
	int interval = (int)obs_data_get_int(d, "interval");
	int expires = (int)obs_data_get_int(d, "expires_in");
	obs_data_release(d);
	if (interval < 1)
		interval = 5;
	if (expires < 60)
		expires = 1800;
	ql_plat_ui_account(p, QL_ACCOUNT_WAITING, code, url, NULL);

	char *sec = ql_url_encode(p->secret);
	char *dev = ql_url_encode(device);
	uint64_t end = os_gettime_ns() + (uint64_t)expires * 1000000000ULL;
	const char *fail = "YouTube.CodigoCaducado";
	bool done = false;
	while (!done && os_gettime_ns() < end) {
		if (!ql_plat_sleep_or_cancel(p, interval)) {
			fail = NULL;
			break;
		}
		struct dstr b = {0};
		dstr_printf(&b,
			    "client_id=%s&client_secret=%s&device_code=%s"
			    "&grant_type=urn%%3Aietf%%3Aparams%%3Aoauth%%3Agrant-type%%3Adevice_code",
			    cid, sec, dev);
		long s2 = 0;
		char *r2 = ql_http("POST", OAUTH_URL "/token", FORM, b.array, &s2);
		dstr_free(&b);
		if (s2 == 200 && take_tokens(p, r2)) {
			bfree(r2);
			done = true;
			break;
		}
		obs_data_t *t = ql_json(r2);
		const char *err = t ? obs_data_get_string(t, "error") : "";
		bool pending = strcmp(err, "authorization_pending") == 0;
		bool slow = strcmp(err, "slow_down") == 0;
		if (!pending && !slow && s2 != 0) {
			blog(LOG_WARNING, "[Qualitron] YouTube /token: %ld %s", s2, err);
			fail = strcmp(err, "expired_token") == 0 ? "YouTube.CodigoCaducado" : "YouTube.Denegado";
			obs_data_release(t);
			bfree(r2);
			break;
		}
		if (slow)
			interval += 5;
		obs_data_release(t);
		bfree(r2);
	}
	bfree(sec);
	bfree(dev);
	bfree(cid);
	if (!done) {
		ql_plat_ui_account(p, QL_ACCOUNT_OFF, NULL, NULL, fail ? T_(fail) : NULL);
		return;
	}
	if (fetch_user(p)) {
		blog(LOG_INFO, "[Qualitron] conectado a YouTube como %s", p->login);
		ql_plat_ui_account(p, QL_ACCOUNT_ON, NULL, NULL, NULL);
		ql_plat_add_job(p, PJOB_RELOAD);
	} else {
		ql_plat_forget(p);
		ql_plat_ui_account(p, QL_ACCOUNT_OFF, NULL, NULL, T_("YouTube.SinCanal"));
	}
}

static void yt_revoke(struct ql_plat *p, const char *access, const char *refresh)
{
	(void)p;
	char *t = ql_url_encode(refresh && *refresh ? refresh : access);
	struct dstr body = {0};
	dstr_printf(&body, "token=%s", t);
	long st = 0;
	char *res = ql_http("POST", OAUTH_URL "/revoke", FORM, body.array, &st);
	bfree(res);
	bfree(t);
	dstr_free(&body);
}

/* ---------- categorias ---------- */

/* idioma y pais de OBS ("es-ES" -> hl=es_ES, regionCode=ES) */
static void locale_parts(char *hl, size_t hlsz, char *region, size_t rsz)
{
	const char *loc = obs_get_locale();
	snprintf(hl, hlsz, "%s", loc && *loc ? loc : "es-ES");
	for (char *c = hl; *c; c++)
		if (*c == '-')
			*c = '_';
	const char *dash = loc ? strchr(loc, '-') : NULL;
	snprintf(region, rsz, "%s", dash && strlen(dash + 1) == 2 ? dash + 1 : "US");
}

static void load_categories(struct ql_plat *p)
{
	char hl[16], region[8];
	locale_parts(hl, sizeof(hl), region, sizeof(region));
	if (yt.names.len && strcmp(yt.cats_lang, hl) == 0)
		return;
	struct dstr url = {0};
	dstr_printf(&url, API_URL "/videoCategories?part=snippet&regionCode=%s&hl=%s", region, hl);
	long st = 0;
	char *res = ql_plat_api(p, "GET", url.array, NULL, &st);
	dstr_free(&url);
	obs_data_t *d = st == 200 ? ql_json(res) : NULL;
	obs_data_array_t *arr = d ? obs_data_get_array(d, "items") : NULL;
	if (arr) {
		dstr_copy(&yt.names, "");
		dstr_copy(&yt.ids, "");
		for (size_t i = 0; i < obs_data_array_count(arr); i++) {
			obs_data_t *c = obs_data_array_item(arr, i);
			obs_data_t *sn = obs_data_get_obj(c, "snippet");
			if (sn && obs_data_get_bool(sn, "assignable")) {
				dstr_catf(&yt.names, "%s\n", obs_data_get_string(sn, "title"));
				dstr_catf(&yt.ids, "%s\n", obs_data_get_string(c, "id"));
			}
			obs_data_release(sn);
			obs_data_release(c);
		}
		snprintf(yt.cats_lang, sizeof(yt.cats_lang), "%s", hl);
	}
	obs_data_array_release(arr);
	obs_data_release(d);
	bfree(res);
}

static void category_name(const char *id, char *out, size_t size)
{
	out[0] = 0;
	const char *n = yt.names.array, *i = yt.ids.array;
	size_t idlen = strlen(id);
	while (n && i && *n && *i) {
		const char *ne = strchr(n, '\n'), *ie = strchr(i, '\n');
		if (!ne || !ie)
			break;
		if ((size_t)(ie - i) == idlen && strncmp(i, id, idlen) == 0) {
			snprintf(out, size, "%.*s", (int)(ne - n), n);
			return;
		}
		n = ne + 1;
		i = ie + 1;
	}
	snprintf(out, size, "%s", id);
}

static void send_categories(struct ql_plat *p)
{
	if (yt.names.len)
		ql_plat_ui_categories(p, "", yt.names.array, yt.ids.array);
}

/* ---------- directo ---------- */

/* busca el directo activo o, si no hay, el proximo programado */
static bool find_broadcast(struct ql_plat *p, char *id, size_t size, bool *live, long *st_out, char **err_res)
{
	static const char *const kinds[] = {"active", "upcoming"};
	id[0] = 0;
	for (int k = 0; k < 2 && !id[0]; k++) {
		struct dstr url = {0};
		dstr_printf(&url, API_URL "/liveBroadcasts?part=id,status&broadcastStatus=%s&broadcastType=all&maxResults=5",
			    kinds[k]);
		long st = 0;
		char *res = ql_plat_api(p, "GET", url.array, NULL, &st);
		dstr_free(&url);
		if (st != 200) {
			*st_out = st;
			*err_res = res;
			return false;
		}
		obs_data_t *d = ql_json(res);
		obs_data_array_t *arr = d ? obs_data_get_array(d, "items") : NULL;
		for (size_t i = 0; arr && i < obs_data_array_count(arr) && !id[0]; i++) {
			obs_data_t *b = obs_data_array_item(arr, i);
			obs_data_t *s = obs_data_get_obj(b, "status");
			const char *life = s ? obs_data_get_string(s, "lifeCycleStatus") : "";
			if (strcmp(life, "complete") != 0 && strcmp(life, "revoked") != 0) {
				snprintf(id, size, "%s", obs_data_get_string(b, "id"));
				*live = strcmp(life, "live") == 0 || strcmp(life, "liveStarting") == 0;
			}
			obs_data_release(s);
			obs_data_release(b);
		}
		obs_data_array_release(arr);
		obs_data_release(d);
		bfree(res);
	}
	*st_out = 200;
	return true;
}

/* lee el video del directo (bfree del resultado) */
static char *read_video(struct ql_plat *p, const char *id, long *st)
{
	struct dstr url = {0};
	dstr_printf(&url, API_URL "/videos?part=snippet,status,liveStreamingDetails&id=%s", id);
	char *res = ql_plat_api(p, "GET", url.array, NULL, st);
	dstr_free(&url);
	return res;
}

static obs_data_t *video_item(const char *res)
{
	obs_data_t *d = ql_json(res);
	obs_data_array_t *arr = d ? obs_data_get_array(d, "items") : NULL;
	obs_data_t *v = arr && obs_data_array_count(arr) ? obs_data_array_item(arr, 0) : NULL;
	obs_data_array_release(arr);
	obs_data_release(d);
	return v;
}

static void yt_reload(struct ql_plat *p, bool quiet)
{
	load_categories(p);
	send_categories(p);
	char id[32];
	bool live = false;
	long st = 0;
	char *err = NULL;
	if (!find_broadcast(p, id, sizeof(id), &live, &st, &err)) {
		if (!quiet && p->access[0])
			show_error(p, st, err);
		bfree(err);
		return;
	}
	struct ql_stream_info in;
	memset(&in, 0, sizeof(in));
	if (!id[0]) {
		VIDEO_ID(p)[0] = 0;
		in.no_target = 1;
		ql_plat_ui_info(p, &in);
		return;
	}
	char *res = read_video(p, id, &st);
	obs_data_t *v = st == 200 ? video_item(res) : NULL;
	if (!v) {
		if (!quiet)
			show_error(p, st, res);
		bfree(res);
		return;
	}
	snprintf(VIDEO_ID(p), sizeof(yt_videos[0]), "%s", id);
	obs_data_t *sn = obs_data_get_obj(v, "snippet");
	obs_data_t *stt = obs_data_get_obj(v, "status");
	obs_data_t *lsd = obs_data_get_obj(v, "liveStreamingDetails");
	snprintf(in.title, sizeof(in.title), "%s", sn ? obs_data_get_string(sn, "title") : "");
	snprintf(in.category_id, sizeof(in.category_id), "%s", sn ? obs_data_get_string(sn, "categoryId") : "");
	category_name(in.category_id, in.category, sizeof(in.category));
	in.kids = stt && (obs_data_get_bool(stt, "selfDeclaredMadeForKids") || obs_data_get_bool(stt, "madeForKids"));
	in.live = live;
	if (lsd && live) {
		in.viewers = atoi(obs_data_get_string(lsd, "concurrentViewers"));
		snprintf(in.started_at, sizeof(in.started_at), "%s", obs_data_get_string(lsd, "actualStartTime"));
	}
	obs_data_release(lsd);
	obs_data_release(stt);
	obs_data_release(sn);
	obs_data_release(v);
	bfree(res);
	ql_plat_ui_info(p, &in);
}

static void yt_live(struct ql_plat *p)
{
	/* tras empezar o acabar el directo: recargar todo (pocas unidades) */
	yt_reload(p, true);
}

static void yt_search(struct ql_plat *p, const char *query)
{
	(void)query;
	load_categories(p);
	send_categories(p);
}

/* copia un texto del objeto al JSON ("clave":"valor",) si existe */
static void copy_str(struct dstr *json, obs_data_t *o, const char *key)
{
	if (o && obs_data_has_user_value(o, key)) {
		dstr_catf(json, ",\"%s\":\"", key);
		ql_json_escape(json, obs_data_get_string(o, key));
		dstr_cat(json, "\"");
	}
}

static void copy_bool(struct dstr *json, obs_data_t *o, const char *key)
{
	if (o && obs_data_has_user_value(o, key))
		dstr_catf(json, ",\"%s\":%s", key, obs_data_get_bool(o, key) ? "true" : "false");
}

/* busca el texto de "tags" dentro del bloque snippet del JSON en bruto */
static void raw_tags(const char *res, struct dstr *out)
{
	char tags[4096];
	const char *sn = res ? strstr(res, "\"snippet\"") : NULL;
	ql_json_string_list(sn, "tags", tags, sizeof(tags));
	dstr_copy(out, "");
	if (tags[0])
		ql_json_list_from_csv(out, tags, 500);
}

static void yt_save(struct ql_plat *p, struct ql_stream_info *in)
{
	if (!VIDEO_ID(p)[0]) {
		ql_plat_ui_message(p, T_("YouTube.SinDirecto"), true);
		return;
	}
	if (!in->title[0]) {
		ql_plat_ui_message(p, T_("YouTube.SinTitulo"), true);
		return;
	}
	/* categoria elegida por nombre -> id */
	if (in->category[0] && !in->category_id[0]) {
		const char *n = yt.names.array, *i = yt.ids.array;
		while (n && i && *n && *i && !in->category_id[0]) {
			const char *ne = strchr(n, '\n'), *ie = strchr(i, '\n');
			if (!ne || !ie)
				break;
			if ((size_t)(ne - n) == strlen(in->category) && strncmp(n, in->category, (size_t)(ne - n)) == 0)
				snprintf(in->category_id, sizeof(in->category_id), "%.*s", (int)(ie - i), i);
			n = ne + 1;
			i = ie + 1;
		}
	}

	/* volver a leer el video: videos.update borra lo que no se manda
	 * (descripcion, etiquetas, privacidad...), asi que se copia todo */
	long st = 0;
	char *res = read_video(p, VIDEO_ID(p), &st);
	obs_data_t *v = st == 200 ? video_item(res) : NULL;
	if (!v) {
		show_error(p, st, res);
		bfree(res);
		return;
	}
	obs_data_t *sn = obs_data_get_obj(v, "snippet");
	obs_data_t *stt = obs_data_get_obj(v, "status");
	struct dstr tags = {0};
	raw_tags(res, &tags);

	struct dstr json = {0};
	dstr_printf(&json, "{\"id\":\"%s\",\"snippet\":{\"title\":\"", VIDEO_ID(p));
	ql_json_escape(&json, in->title);
	dstr_catf(&json, "\",\"categoryId\":\"%s\"",
		  in->category_id[0] ? in->category_id : (sn ? obs_data_get_string(sn, "categoryId") : "20"));
	copy_str(&json, sn, "description");
	copy_str(&json, sn, "defaultLanguage");
	copy_str(&json, sn, "defaultAudioLanguage");
	if (tags.len)
		dstr_catf(&json, ",\"tags\":%s", tags.array);
	dstr_cat(&json, "},\"status\":{");
	dstr_catf(&json, "\"selfDeclaredMadeForKids\":%s", in->kids ? "true" : "false");
	copy_str(&json, stt, "privacyStatus");
	copy_str(&json, stt, "license");
	copy_str(&json, stt, "publishAt");
	copy_bool(&json, stt, "embeddable");
	copy_bool(&json, stt, "publicStatsViewable");
	copy_bool(&json, stt, "containsSyntheticMedia");
	dstr_cat(&json, "}}");
	obs_data_release(stt);
	obs_data_release(sn);
	obs_data_release(v);
	dstr_free(&tags);
	bfree(res);

	res = ql_plat_api(p, "PUT", API_URL "/videos?part=snippet,status", json.array, &st);
	dstr_free(&json);
	if (st == 200) {
		blog(LOG_INFO, "[Qualitron] informacion del directo guardada en YouTube");
		bfree(res);
		yt_reload(p, true);
		ql_plat_ui_message(p, T_("YouTube.Guardado"), false);
	} else {
		if (p->access[0])
			show_error(p, st, res);
		bfree(res);
	}
}

/* ---------- miniatura ---------- */

#define THUMB_MAX (2 * 1024 * 1024) /* limite de YouTube: 2 MB */

/* lee el archivo entero (sin os_fopen: con MinGW mezclaria CRT con OBS) */
static void *read_file(const char *path, size_t *len)
{
	FILE *f = NULL;
#ifdef _WIN32
	wchar_t *w = NULL;
	if (os_utf8_to_wcs_ptr(path, 0, &w))
		f = _wfopen(w, L"rb");
	bfree(w);
#else
	f = fopen(path, "rb");
#endif
	if (!f)
		return NULL;
	char *buf = bmalloc(THUMB_MAX + 1);
	size_t n = fread(buf, 1, THUMB_MAX + 1, f);
	fclose(f);
	*len = n;
	return buf;
}

static void yt_thumbnail(struct ql_plat *p, const char *path)
{
	if (!VIDEO_ID(p)[0]) {
		ql_plat_ui_message(p, T_("YouTube.SinDirecto"), true);
		return;
	}
	size_t len = 0;
	unsigned char *img = path && *path ? read_file(path, &len) : NULL;
	if (!img || len < 8) {
		bfree(img);
		ql_plat_ui_message(p, T_("YouTube.Miniatura.NoAbre"), true);
		return;
	}
	if (len > THUMB_MAX) {
		bfree(img);
		ql_plat_ui_message(p, T_("YouTube.Miniatura.Grande"), true);
		return;
	}
	const char *type = NULL;
	if (img[0] == 0xFF && img[1] == 0xD8)
		type = "image/jpeg";
	else if (memcmp(img, "\x89PNG", 4) == 0)
		type = "image/png";
	if (!type) {
		bfree(img);
		ql_plat_ui_message(p, T_("YouTube.Miniatura.Formato"), true);
		return;
	}
	ql_plat_ui_message(p, T_("YouTube.Miniatura.Subiendo"), false);
	struct dstr url = {0};
	dstr_printf(&url, "https://www.googleapis.com/upload/youtube/v3/thumbnails/set?videoId=%s&uploadType=media",
		    VIDEO_ID(p));
	long st = 0;
	char *res = ql_plat_api_bin(p, "POST", url.array, type, img, len, &st);
	dstr_free(&url);
	bfree(img);
	if (st == 200) {
		blog(LOG_INFO, "[Qualitron] miniatura cambiada en YouTube");
		ql_plat_ui_message(p, T_("YouTube.Miniatura.Hecho"), false);
	} else if (st == 403 && res && !strstr(res, "quotaExceeded")) {
		blog(LOG_WARNING, "[Qualitron] YouTube miniatura: 403");
		ql_plat_ui_message(p, T_("YouTube.Miniatura.SinPermiso"), true);
	} else if (p->access[0]) {
		show_error(p, st, res);
	}
	bfree(res);
}

static const struct ql_plat_ops yt_ops = {
	.connect = yt_connect,
	.refresh = yt_refresh,
	.reload = yt_reload,
	.save = yt_save,
	.search = yt_search,
	.live = yt_live,
	.revoke = yt_revoke,
	.thumbnail = yt_thumbnail,
};

/* ---------- lo que usa el resto del plugin ---------- */

void ql_youtube_init(void)
{
	memset(&yt, 0, sizeof(yt));
	char own_id[160] = "", own_sec[160] = "";
	char *path = obs_module_config_path("ajustes.json");
	obs_data_t *d = path ? obs_data_create_from_json_file(path) : NULL;
	if (d) {
		const char *id = obs_data_get_string(d, "youtube_client_id");
		const char *sec = obs_data_get_string(d, "youtube_client_secret");
		if (*id && *sec) {
			snprintf(own_id, sizeof(own_id), "%s", id);
			snprintf(own_sec, sizeof(own_sec), "%s", sec);
		}
		obs_data_release(d);
	}
	bfree(path);
	for (int a = 0; a < QL_MAX_ACCOUNTS; a++) {
		struct ql_plat *yp = &yps[a];
		memset(yp, 0, sizeof(*yp));
		yt_videos[a][0] = 0;
		yp->id = QL_SLOT(QL_PLAT_YOUTUBE, a);
		yp->name = "YouTube";
		yp->prefix = "YouTube.";
		if (a == 0)
			snprintf(yt_files[a], sizeof(yt_files[a]), "cuenta-youtube.json");
		else
			snprintf(yt_files[a], sizeof(yt_files[a]), "cuenta-youtube-%d.json", a + 1);
		yp->file = yt_files[a];
		yp->ops = &yt_ops;
		yp->extra = yt_videos[a];
		yp->live_periodic = false;
		yp->live_delay_s = 25; /* YouTube tarda en pasar el directo a "en vivo" */
		snprintf(yp->client_id, sizeof(yp->client_id), "%s", QUALITRON_YOUTUBE_CLIENT_ID);
#ifdef QL_SECRET_YOUTUBE_LEN
		ql_unmix(QL_SECRET_YOUTUBE, QL_SECRET_YOUTUBE_LEN, yp->secret, sizeof(yp->secret));
#endif
		if (own_id[0]) {
			snprintf(yp->client_id, sizeof(yp->client_id), "%s", own_id);
			snprintf(yp->secret, sizeof(yp->secret), "%s", own_sec);
		}
		ql_plat_start(yp);
	}
	memset(own_sec, 0, sizeof(own_sec));
}

void ql_youtube_shutdown(void)
{
	for (int a = 0; a < QL_MAX_ACCOUNTS; a++) {
		ql_plat_stop(&yps[a]);
		memset(yps[a].secret, 0, sizeof(yps[a].secret));
	}
	dstr_free(&yt.names);
	dstr_free(&yt.ids);
}

struct ql_plat *ql_youtube(int acc)
{
	return acc >= 0 && acc < QL_MAX_ACCOUNTS ? &yps[acc] : NULL;
}
