/*
 * Qualitron by DarthPoti - cuenta de Kick e informacion del directo
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Solo la API publica oficial de Kick (api.kick.com/public/v1):
 *  - Inicio de sesion OAuth 2.1 con PKCE en el navegador del sistema; Kick
 *    vuelve a http://localhost:51735/kick (solo este equipo).
 *    Permisos: user:read, channel:read, channel:write.
 *  - GET/PATCH /channels (titulo, categoria, etiquetas), GET /categories.
 */
#include <obs-module.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>
#include "kick.h"
#include "plat.h"
#include "oauth.h"
#include "http.h"
#include "server.h"
#include "version.h"
#if defined(__has_include)
#if __has_include("qualitron-secretos.h")
#include "qualitron-secretos.h"
#endif
#endif

#define T_(s) obs_module_text(s)
#define ID_URL "https://id.kick.com/oauth"
#define API_URL "https://api.kick.com/public/v1"
#define REDIRECT_PORT 51735
#define REDIRECT_PATH "/kick"
#define REDIRECT_URI "http://localhost:51735/kick"
#define SCOPES "user:read channel:read channel:write"
#define FORM "Content-Type: application/x-www-form-urlencoded\r\n"

static struct ql_plat kps[QL_MAX_ACCOUNTS];
static char kick_files[QL_MAX_ACCOUNTS][32];

/* ---------- utilidades ---------- */

static const char *api_message(obs_data_t *d)
{
	if (!d)
		return "";
	const char *m = obs_data_get_string(d, "message");
	return *m ? m : obs_data_get_string(d, "error");
}

static obs_data_t *first_item(obs_data_t *d)
{
	obs_data_array_t *arr = d ? obs_data_get_array(d, "data") : NULL;
	obs_data_t *it = arr && obs_data_array_count(arr) ? obs_data_array_item(arr, 0) : NULL;
	obs_data_array_release(arr);
	return it;
}

static bool take_tokens(struct ql_plat *p, const char *res)
{
	obs_data_t *t = ql_json(res);
	bool ok = t && *obs_data_get_string(t, "access_token");
	if (ok)
		ql_plat_set_tokens(p, obs_data_get_string(t, "access_token"), obs_data_get_string(t, "refresh_token"));
	obs_data_release(t);
	return ok;
}

/* ---------- conexion ---------- */

static bool kick_refresh(struct ql_plat *p)
{
	if (!p->refresh[0])
		return false;
	char *rt = ql_url_encode(p->refresh);
	char *sec = ql_url_encode(p->secret);
	struct dstr body = {0};
	dstr_printf(&body, "grant_type=refresh_token&client_id=%s&client_secret=%s&refresh_token=%s", p->client_id,
		    sec, rt);
	long st = 0;
	char *res = ql_http("POST", ID_URL "/token", FORM, body.array, &st);
	bfree(rt);
	bfree(sec);
	dstr_free(&body);
	bool ok = st == 200 && take_tokens(p, res);
	bfree(res);
	if (!ok && st >= 400 && st < 500) {
		blog(LOG_INFO, "[Qualitron] la conexion con Kick ha caducado");
		ql_plat_forget(p);
		ql_plat_ui_account(p, QL_ACCOUNT_OFF, NULL, NULL, ql_plat_text(p, "Caducado"));
	}
	return ok;
}

/* deja en el registro el motivo que da Kick (solo respuestas de error: no llevan claves) */
static void log_error(const char *what, long st, const char *res)
{
	char msg[300] = "";
	if (res)
		snprintf(msg, sizeof(msg), "%s", res);
	for (char *c = msg; *c; c++)
		if (*c == '\r' || *c == '\n')
			*c = ' ';
	blog(LOG_WARNING, "[Qualitron] Kick %s: %ld %s", what, st, msg);
}

static bool fetch_user(struct ql_plat *p)
{
	long st = 0;
	char *res = ql_plat_api(p, "GET", API_URL "/users", NULL, &st);
	obs_data_t *d = st == 200 ? ql_json(res) : NULL;
	obs_data_t *u = first_item(d);
	char id[64] = "", name[128] = "";
	if (u) {
		snprintf(id, sizeof(id), "%" PRId64, (int64_t)obs_data_get_int(u, "user_id"));
		snprintf(name, sizeof(name), "%s", obs_data_get_string(u, "name"));
	} else {
		log_error("/users", st, res);
	}
	obs_data_release(u);
	obs_data_release(d);
	bfree(res);

	/* si /users no responde (permiso user:read), el canal propio tambien dice quien eres */
	if (!name[0]) {
		res = ql_plat_api(p, "GET", API_URL "/channels", NULL, &st);
		d = st == 200 ? ql_json(res) : NULL;
		u = first_item(d);
		if (u) {
			snprintf(id, sizeof(id), "%" PRId64, (int64_t)obs_data_get_int(u, "broadcaster_user_id"));
			snprintf(name, sizeof(name), "%s", obs_data_get_string(u, "slug"));
		} else {
			log_error("/channels", st, res);
		}
		obs_data_release(u);
		obs_data_release(d);
		bfree(res);
	}
	if (!name[0])
		return false;
	pthread_mutex_lock(&p->mtx);
	snprintf(p->user_id, sizeof(p->user_id), "%s", id);
	snprintf(p->login, sizeof(p->login), "%s", name);
	pthread_mutex_unlock(&p->mtx);
	ql_plat_save_account(p);
	return true;
}

static void kick_connect(struct ql_plat *p)
{
	ql_plat_ui_account(p, QL_ACCOUNT_BUSY, NULL, NULL, NULL);
	char verifier[65], state[25], challenge[64];
	uint8_t hash[32];
	ql_random_text(verifier, 64);
	ql_random_text(state, 24);
	ql_sha256(verifier, strlen(verifier), hash);
	ql_base64url(hash, sizeof(hash), challenge, sizeof(challenge));

	char *scope = ql_url_encode(SCOPES);
	char *redirect = ql_url_encode(REDIRECT_URI);
	struct dstr url = {0};
	dstr_printf(&url,
		    ID_URL "/authorize?response_type=code&client_id=%s&redirect_uri=%s&scope=%s"
			   "&code_challenge=%s&code_challenge_method=S256&state=%s",
		    p->client_id, redirect, scope, challenge, state);
	bfree(scope);

	/* el panel abre el navegador con esta direccion (y la deja en un boton) */
	ql_plat_ui_account(p, QL_ACCOUNT_WAITING, NULL, url.array, NULL);
	dstr_free(&url);

	struct dstr page = {0};
	dstr_printf(&page,
		    "<!DOCTYPE html><html lang=\"es\"><meta charset=\"utf-8\"><title>Qualitron</title>"
		    "<body style=\"font-family:sans-serif;background:#0b0e11;color:#fff;text-align:center;padding-top:15vh\">"
		    "<h1 style=\"color:#53fc18\">Qualitron by DarthPoti</h1><p style=\"font-size:20px\">%s</p></body></html>",
		    T_("Kick.Pagina.Listo"));
	int busy = 0;
	char *query = ql_oauth_wait_redirect(REDIRECT_PORT, REDIRECT_PATH, 600, &p->cancel_connect, &p->stop,
					     page.array, &busy);
	dstr_free(&page);
	if (!query) {
		bfree(redirect);
		ql_plat_ui_account(p, QL_ACCOUNT_OFF, NULL, NULL,
				   busy ? T_("Kick.PuertoOcupado")
				   : (p->cancel_connect || p->stop) ? NULL
								    : T_("Kick.CodigoCaducado"));
		if (busy)
			blog(LOG_WARNING, "[Qualitron] Kick: el puerto %d esta ocupado", REDIRECT_PORT);
		return;
	}
	char code[512], got_state[64];
	ql_query_get(query, "code", code, sizeof(code));
	ql_query_get(query, "state", got_state, sizeof(got_state));
	bfree(query);
	if (!code[0] || strcmp(got_state, state) != 0) {
		bfree(redirect);
		ql_plat_ui_account(p, QL_ACCOUNT_OFF, NULL, NULL, T_("Kick.Denegado"));
		return;
	}

	char *c = ql_url_encode(code);
	char *sec = ql_url_encode(p->secret);
	struct dstr body = {0};
	dstr_printf(&body,
		    "grant_type=authorization_code&client_id=%s&client_secret=%s&redirect_uri=%s"
		    "&code_verifier=%s&code=%s",
		    p->client_id, sec, redirect, verifier, c);
	bfree(c);
	bfree(sec);
	bfree(redirect);
	long st = 0;
	char *res = ql_http("POST", ID_URL "/token", FORM, body.array, &st);
	dstr_free(&body);
	bool ok = st == 200 && take_tokens(p, res);
	if (!ok)
		log_error("/token", st, st == 200 ? "" : res);
	bfree(res);
	if (ok && fetch_user(p)) {
		blog(LOG_INFO, "[Qualitron] conectado a Kick como %s", p->login);
		ql_plat_ui_account(p, QL_ACCOUNT_ON, NULL, NULL, NULL);
		ql_plat_add_job(p, PJOB_RELOAD);
	} else {
		ql_plat_forget(p);
		ql_plat_ui_account(p, QL_ACCOUNT_OFF, NULL, NULL, T_("Kick.ErrorConectar"));
	}
}

static void kick_revoke(struct ql_plat *p, const char *access, const char *refresh)
{
	(void)p;
	(void)refresh;
	char *t = ql_url_encode(access);
	struct dstr url = {0};
	dstr_printf(&url, ID_URL "/revoke?token=%s&token_hint_type=access_token", t);
	long st = 0;
	char *res = ql_http("POST", url.array, FORM, "", &st);
	bfree(res);
	bfree(t);
	dstr_free(&url);
}

/* ---------- informacion del directo ---------- */

static bool read_channel(struct ql_plat *p, struct ql_stream_info *in, long *st_out, char **res_out)
{
	long st = 0;
	char *res = ql_plat_api(p, "GET", API_URL "/channels", NULL, &st);
	obs_data_t *d = st == 200 ? ql_json(res) : NULL;
	obs_data_t *c = first_item(d);
	bool ok = c != NULL;
	if (c) {
		memset(in, 0, sizeof(*in));
		snprintf(in->title, sizeof(in->title), "%s", obs_data_get_string(c, "stream_title"));
		obs_data_t *cat = obs_data_get_obj(c, "category");
		if (cat && obs_data_get_int(cat, "id") > 0) {
			snprintf(in->category, sizeof(in->category), "%s", obs_data_get_string(cat, "name"));
			snprintf(in->category_id, sizeof(in->category_id), "%" PRId64,
				 (int64_t)obs_data_get_int(cat, "id"));
		}
		obs_data_release(cat);
		obs_data_t *s = obs_data_get_obj(c, "stream");
		if (s) {
			in->live = obs_data_get_bool(s, "is_live");
			in->viewers = (int)obs_data_get_int(s, "viewer_count");
			if (in->live)
				snprintf(in->started_at, sizeof(in->started_at), "%s",
					 obs_data_get_string(s, "start_time"));
			snprintf(in->language, sizeof(in->language), "%s", obs_data_get_string(s, "language"));
		}
		obs_data_release(s);
		ql_json_string_list(res, "custom_tags", in->tags, sizeof(in->tags));
	}
	obs_data_release(c);
	obs_data_release(d);
	if (st_out)
		*st_out = st;
	if (res_out)
		*res_out = res;
	else
		bfree(res);
	return ok;
}

static void kick_reload(struct ql_plat *p, bool quiet)
{
	struct ql_stream_info in;
	long st = 0;
	char *res = NULL;
	if (read_channel(p, &in, &st, &res)) {
		blog(LOG_INFO, "[Qualitron] Kick: canal leido (titulo %d letras, categoria %s, etiquetas %s)",
		     (int)strlen(in.title), in.category[0] ? "si" : "no", in.tags[0] ? "si" : "no");
		ql_plat_ui_info(p, &in);
	} else if (!quiet && p->access[0]) {
		obs_data_t *d = ql_json(res);
		ql_plat_error(p, st, api_message(d));
		obs_data_release(d);
	}
	bfree(res);
}

static void kick_live(struct ql_plat *p)
{
	if (!p->last.title[0] && !p->last.category[0])
		return;
	struct ql_stream_info in;
	if (read_channel(p, &in, NULL, NULL) &&
	    (in.live != p->last.live || in.viewers != p->last.viewers)) {
		struct ql_stream_info keep = p->last;
		keep.live = in.live;
		keep.viewers = in.viewers;
		snprintf(keep.started_at, sizeof(keep.started_at), "%s", in.started_at);
		ql_plat_ui_info(p, &keep);
	}
}

/* busca categorias por texto: nombres e ids separados por '\n' */
static bool find_categories(struct ql_plat *p, const char *query, struct dstr *names, struct dstr *ids)
{
	char *q = ql_url_encode(query);
	struct dstr url = {0};
	dstr_printf(&url, API_URL "/categories?q=%s", q);
	bfree(q);
	long st = 0;
	char *res = ql_plat_api(p, "GET", url.array, NULL, &st);
	dstr_free(&url);
	obs_data_t *d = st == 200 ? ql_json(res) : NULL;
	obs_data_array_t *arr = d ? obs_data_get_array(d, "data") : NULL;
	dstr_copy(names, "");
	dstr_copy(ids, "");
	for (size_t i = 0; arr && i < obs_data_array_count(arr) && i < 20; i++) {
		obs_data_t *c = obs_data_array_item(arr, i);
		dstr_catf(names, "%s\n", obs_data_get_string(c, "name"));
		dstr_catf(ids, "%" PRId64 "\n", (int64_t)obs_data_get_int(c, "id"));
		obs_data_release(c);
	}
	bool ok = d != NULL;
	obs_data_array_release(arr);
	obs_data_release(d);
	bfree(res);
	return ok;
}

static bool find_category_id(struct ql_plat *p, const char *name, char *id, size_t idsz)
{
	struct dstr names = {0}, ids = {0};
	bool ok = false;
	if (find_categories(p, name, &names, &ids)) {
		char *n = names.array, *i = ids.array;
		while (n && i && *n && !ok) {
			char *ne = strchr(n, '\n'), *ie = strchr(i, '\n');
			if (!ne || !ie)
				break;
			*ne = *ie = 0;
			if (astrcmpi(n, name) == 0) {
				snprintf(id, idsz, "%s", i);
				ok = true;
			}
			n = ne + 1;
			i = ie + 1;
		}
	}
	dstr_free(&names);
	dstr_free(&ids);
	return ok;
}

static void kick_search(struct ql_plat *p, const char *query)
{
	struct dstr names = {0}, ids = {0};
	if (find_categories(p, query, &names, &ids))
		ql_plat_ui_categories(p, query, names.array, ids.array);
	dstr_free(&names);
	dstr_free(&ids);
}

static void kick_save(struct ql_plat *p, struct ql_stream_info *in)
{
	if (!in->title[0]) {
		ql_plat_ui_message(p, T_("Kick.SinTitulo"), true);
		return;
	}
	if (in->category[0] && !in->category_id[0] &&
	    !find_category_id(p, in->category, in->category_id, sizeof(in->category_id))) {
		ql_plat_ui_message(p, T_("Kick.CategoriaNoExiste"), true);
		return;
	}
	struct dstr json = {0};
	dstr_copy(&json, "{\"stream_title\":\"");
	ql_json_escape(&json, in->title);
	dstr_cat(&json, "\"");
	if (in->category[0] && in->category_id[0])
		dstr_catf(&json, ",\"category_id\":%lld", strtoll(in->category_id, NULL, 10));
	dstr_cat(&json, ",\"custom_tags\":");
	ql_json_list_from_csv(&json, in->tags, 10);
	dstr_cat(&json, "}");

	long st = 0;
	char *res = ql_plat_api(p, "PATCH", API_URL "/channels", json.array, &st);
	dstr_free(&json);
	if (st == 204 || st == 200) {
		blog(LOG_INFO, "[Qualitron] informacion del directo guardada en Kick");
		bfree(res);
		/* Kick tarda unos segundos en devolver el titulo nuevo en GET /channels:
		 * se muestra lo que se acaba de guardar y solo se toma de Kick si esta
		 * en directo y cuantos espectadores hay */
		struct ql_stream_info now, keep = *in;
		if (read_channel(p, &now, NULL, NULL)) {
			keep.live = now.live;
			keep.viewers = now.viewers;
			snprintf(keep.started_at, sizeof(keep.started_at), "%s", now.started_at);
			snprintf(keep.language, sizeof(keep.language), "%s", now.language);
		}
		ql_plat_ui_info(p, &keep);
		ql_plat_ui_message(p, T_("Kick.Guardado"), false);
	} else {
		if (p->access[0]) {
			obs_data_t *d = ql_json(res);
			ql_plat_error(p, st, api_message(d));
			obs_data_release(d);
		}
		bfree(res);
	}
}

static const struct ql_plat_ops kick_ops = {
	.connect = kick_connect,
	.refresh = kick_refresh,
	.reload = kick_reload,
	.save = kick_save,
	.search = kick_search,
	.live = kick_live,
	.revoke = kick_revoke,
};

/* ---------- lo que usa el resto del plugin ---------- */

void ql_kick_init(void)
{
	/* app de Kick propia (opcional) en ajustes.json */
	char own_id[160] = "", own_sec[160] = "";
	char *path = obs_module_config_path("ajustes.json");
	obs_data_t *d = path ? obs_data_create_from_json_file(path) : NULL;
	if (d) {
		const char *id = obs_data_get_string(d, "kick_client_id");
		const char *sec = obs_data_get_string(d, "kick_client_secret");
		if (*id && *sec) {
			snprintf(own_id, sizeof(own_id), "%s", id);
			snprintf(own_sec, sizeof(own_sec), "%s", sec);
		}
		obs_data_release(d);
	}
	bfree(path);
	for (int a = 0; a < QL_MAX_ACCOUNTS; a++) {
		struct ql_plat *kp = &kps[a];
		memset(kp, 0, sizeof(*kp));
		kp->id = QL_SLOT(QL_PLAT_KICK, a);
		kp->name = "Kick";
		kp->prefix = "Kick.";
		if (a == 0)
			snprintf(kick_files[a], sizeof(kick_files[a]), "cuenta-kick.json");
		else
			snprintf(kick_files[a], sizeof(kick_files[a]), "cuenta-kick-%d.json", a + 1);
		kp->file = kick_files[a];
		kp->ops = &kick_ops;
		kp->live_periodic = true;
		kp->live_delay_s = 10;
		snprintf(kp->client_id, sizeof(kp->client_id), "%s", QUALITRON_KICK_CLIENT_ID);
#ifdef QL_SECRET_KICK_LEN
		ql_unmix(QL_SECRET_KICK, QL_SECRET_KICK_LEN, kp->secret, sizeof(kp->secret));
#endif
		if (own_id[0]) {
			snprintf(kp->client_id, sizeof(kp->client_id), "%s", own_id);
			snprintf(kp->secret, sizeof(kp->secret), "%s", own_sec);
		}
		ql_plat_start(kp);
	}
	memset(own_sec, 0, sizeof(own_sec));
}

void ql_kick_shutdown(void)
{
	for (int a = 0; a < QL_MAX_ACCOUNTS; a++) {
		ql_plat_stop(&kps[a]);
		memset(kps[a].secret, 0, sizeof(kps[a].secret));
	}
}

struct ql_plat *ql_kick(int acc)
{
	return acc >= 0 && acc < QL_MAX_ACCOUNTS ? &kps[acc] : NULL;
}
