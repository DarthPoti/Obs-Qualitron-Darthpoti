/*
 * Qualitron by DarthPoti - base comun de las cuentas de Kick y YouTube
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <obs-module.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "plat.h"
#include "http.h"
#include "ui-loader.h"

#define LIVE_REFRESH_S 60
#define SEC 1000000000ULL

/* ---------- JSON ---------- */

obs_data_t *ql_json(const char *s)
{
	return s && *s == '{' ? obs_data_create_from_json(s) : NULL;
}

static void put_utf8(char *out, size_t *o, size_t size, unsigned c)
{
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
	for (size_t k = 0; k < n && *o + 1 < size; k++)
		out[(*o)++] = u[k];
}

void ql_json_string_list(const char *json, const char *key, char *out, size_t size)
{
	struct dstr pat = {0};
	dstr_printf(&pat, "\"%s\":", key);
	const char *p = json ? strstr(json, pat.array) : NULL;
	dstr_free(&pat);
	size_t o = 0;
	out[0] = 0;
	if (!p)
		return;
	p = strchr(p, ':') + 1;
	while (*p == ' ')
		p++;
	if (*p != '[')
		return;
	p++;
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
					p += 4;
					put_utf8(out, &o, size, (unsigned)strtoul(hex, NULL, 16));
					continue;
				}
				c = (unsigned char)(e == 'n' ? ' ' : e == 't' ? ' ' : e);
			}
			if (c != ',' && o + 1 < size)
				out[o++] = (char)c;
		}
		if (*p == '"')
			p++;
	}
	out[o] = 0;
}

void ql_json_escape(struct dstr *out, const char *s)
{
	for (const unsigned char *c = (const unsigned char *)(s ? s : ""); *c; c++) {
		if (*c == '"' || *c == '\\')
			dstr_catf(out, "\\%c", *c);
		else if (*c < 0x20)
			dstr_catf(out, "\\u%04x", *c);
		else {
			char b[2] = {(char)*c, 0};
			dstr_cat(out, b);
		}
	}
}

void ql_json_list_from_csv(struct dstr *out, const char *csv, int max)
{
	dstr_cat(out, "[");
	int n = 0;
	for (const char *p = csv ? csv : ""; *p && n < max;) {
		const char *e = strchr(p, ',');
		size_t len = e ? (size_t)(e - p) : strlen(p);
		while (len && *p == ' ') {
			p++;
			len--;
		}
		while (len && p[len - 1] == ' ')
			len--;
		if (len) {
			struct dstr one = {0};
			dstr_ncopy(&one, p, len);
			dstr_catf(out, "%s\"", n ? "," : "");
			ql_json_escape(out, one.array);
			dstr_cat(out, "\"");
			dstr_free(&one);
			n++;
		}
		if (!e)
			break;
		p = e + 1;
	}
	dstr_cat(out, "]");
}

void ql_unmix(const unsigned char *in, size_t len, char *out, size_t size)
{
	size_t i = 0;
	for (; i < len && i + 1 < size; i++)
		out[i] = (char)(in[i] ^ 0x5A ^ ((i * 7) & 0xff));
	out[i] = 0;
}

/* ---------- cuenta ---------- */

static void load_account(struct ql_plat *p)
{
	char *path = obs_module_config_path(p->file);
	obs_data_t *d = path ? obs_data_create_from_json_file_safe(path, "bak") : NULL;
	if (d) {
		snprintf(p->access, sizeof(p->access), "%s", obs_data_get_string(d, "access_token"));
		snprintf(p->refresh, sizeof(p->refresh), "%s", obs_data_get_string(d, "refresh_token"));
		snprintf(p->user_id, sizeof(p->user_id), "%s", obs_data_get_string(d, "user_id"));
		snprintf(p->login, sizeof(p->login), "%s", obs_data_get_string(d, "login"));
		obs_data_release(d);
	}
	bfree(path);
}

void ql_plat_save_account(struct ql_plat *p)
{
	char *dir = obs_module_config_path("");
	char *path = obs_module_config_path(p->file);
	if (dir && path) {
		os_mkdirs(dir);
		pthread_mutex_lock(&p->mtx);
		if (!p->access[0]) {
			os_unlink(path);
		} else {
			obs_data_t *d = obs_data_create();
			obs_data_set_string(d, "access_token", p->access);
			obs_data_set_string(d, "refresh_token", p->refresh);
			obs_data_set_string(d, "user_id", p->user_id);
			obs_data_set_string(d, "login", p->login);
			obs_data_save_json_safe(d, path, "tmp", "bak");
			obs_data_release(d);
		}
		pthread_mutex_unlock(&p->mtx);
	}
	bfree(dir);
	bfree(path);
}

void ql_plat_set_tokens(struct ql_plat *p, const char *access, const char *refresh)
{
	pthread_mutex_lock(&p->mtx);
	snprintf(p->access, sizeof(p->access), "%s", access ? access : "");
	if (refresh && *refresh)
		snprintf(p->refresh, sizeof(p->refresh), "%s", refresh);
	pthread_mutex_unlock(&p->mtx);
	ql_plat_save_account(p);
}

void ql_plat_forget(struct ql_plat *p)
{
	pthread_mutex_lock(&p->mtx);
	p->access[0] = p->refresh[0] = 0;
	pthread_mutex_unlock(&p->mtx);
	ql_plat_save_account(p);
}

/* ---------- panel ---------- */

const char *ql_plat_text(struct ql_plat *p, const char *key)
{
	char k[96];
	snprintf(k, sizeof(k), "%s%s", p->prefix, key);
	return obs_module_text(k);
}

void ql_plat_ui_account(struct ql_plat *p, int state, const char *code, const char *url, const char *msg)
{
	const struct ql_ui *ui = ql_ui_get();
	if (ui->dock_set_account)
		ui->dock_set_account(QL_UI_ABI, p->id, state, p->login, code, url, msg);
}

void ql_plat_ui_message(struct ql_plat *p, const char *msg, bool error)
{
	const struct ql_ui *ui = ql_ui_get();
	if (ui->dock_set_message)
		ui->dock_set_message(QL_UI_ABI, p->id, msg, error);
}

void ql_plat_ui_info(struct ql_plat *p, const struct ql_stream_info *in)
{
	p->last = *in;
	const struct ql_ui *ui = ql_ui_get();
	if (ui->dock_set_info)
		ui->dock_set_info(QL_UI_ABI, p->id, in);
}

void ql_plat_ui_categories(struct ql_plat *p, const char *query, const char *names, const char *ids)
{
	const struct ql_ui *ui = ql_ui_get();
	if (ui->dock_set_categories)
		ui->dock_set_categories(QL_UI_ABI, p->id, query, names, ids);
}

void ql_plat_error(struct ql_plat *p, long st, const char *why)
{
	struct dstr m = {0};
	if (st == 0)
		dstr_copy(&m, ql_plat_text(p, "SinConexion"));
	else
		dstr_printf(&m, "%s (%ld%s%s)", ql_plat_text(p, "Error"), st, why && *why ? ": " : "",
			    why ? why : "");
	ql_plat_ui_message(p, m.array, true);
	blog(LOG_WARNING, "[Qualitron] %s: %s", p->name, m.array);
	dstr_free(&m);
}

bool ql_plat_sleep_or_cancel(struct ql_plat *p, int secs)
{
	for (int i = 0; i < secs * 10; i++) {
		if (p->stop || p->cancel_connect)
			return false;
		os_sleep_ms(100);
	}
	return !(p->stop || p->cancel_connect);
}

char *ql_plat_api(struct ql_plat *p, const char *method, const char *url, const char *json, long *st)
{
	for (int attempt = 0; attempt < 2; attempt++) {
		struct dstr h = {0};
		pthread_mutex_lock(&p->mtx);
		dstr_printf(&h, "Authorization: Bearer %s\r\nAccept: application/json\r\n%s", p->access,
			    json ? "Content-Type: application/json\r\n" : "");
		pthread_mutex_unlock(&p->mtx);
		char *res = ql_http(method, url, h.array, json, st);
		dstr_free(&h);
		if (*st == 401 && attempt == 0) {
			bfree(res);
			if (!p->ops->refresh(p))
				return NULL;
			continue;
		}
		return res;
	}
	return NULL;
}

char *ql_plat_api_bin(struct ql_plat *p, const char *method, const char *url, const char *content_type,
		      const void *data, size_t len, long *st)
{
	for (int attempt = 0; attempt < 2; attempt++) {
		struct dstr h = {0};
		pthread_mutex_lock(&p->mtx);
		dstr_printf(&h, "Authorization: Bearer %s\r\nAccept: application/json\r\nContent-Type: %s\r\n",
			    p->access, content_type);
		pthread_mutex_unlock(&p->mtx);
		char *res = ql_http_bin(method, url, h.array, data, len, st);
		dstr_free(&h);
		if (*st == 401 && attempt == 0) {
			bfree(res);
			if (!p->ops->refresh(p))
				return NULL;
			continue;
		}
		return res;
	}
	return NULL;
}

/* ---------- hilo ---------- */

static void *worker(void *arg)
{
	struct ql_plat *p = arg;
	char tname[32];
	snprintf(tname, sizeof(tname), "qualitron-%s", p->name);
	os_set_thread_name(tname);
	while (!p->stop) {
		os_event_timedwait(p->wake, 1000);
		if (p->stop)
			break;
		pthread_mutex_lock(&p->mtx);
		int jobs = p->jobs;
		p->jobs = 0;
		struct ql_stream_info save = p->pending_save;
		char search[128];
		snprintf(search, sizeof(search), "%s", p->pending_search);
		char thumb[1024];
		snprintf(thumb, sizeof(thumb), "%s", p->pending_thumb);
		bool live = os_gettime_ns() >= p->next_live;
		if (live)
			p->next_live = p->live_periodic ? os_gettime_ns() + LIVE_REFRESH_S * SEC : UINT64_MAX;
		bool connected = p->access[0] != 0;
		char ra[2048] = "", rr[1024] = "";
		if (jobs & PJOB_REVOKE) {
			snprintf(ra, sizeof(ra), "%s", p->revoke_access);
			snprintf(rr, sizeof(rr), "%s", p->revoke_refresh);
			p->revoke_access[0] = p->revoke_refresh[0] = 0;
		}
		pthread_mutex_unlock(&p->mtx);

		if (ra[0] && p->ops->revoke)
			p->ops->revoke(p, ra, rr);

		if (jobs & PJOB_CONNECT)
			p->ops->connect(p);
		if (!p->access[0])
			continue;
		if (jobs & PJOB_SAVE)
			p->ops->save(p, &save);
		if (jobs & PJOB_SEARCH)
			p->ops->search(p, search);
		if ((jobs & PJOB_THUMB) && p->ops->thumbnail)
			p->ops->thumbnail(p, thumb);
		if (jobs & PJOB_RELOAD)
			p->ops->reload(p, false);
		else if (connected && (live || (jobs & PJOB_LIVE)) && p->ops->live)
			p->ops->live(p);
	}
	return NULL;
}

void ql_plat_add_job(struct ql_plat *p, int job)
{
	pthread_mutex_lock(&p->mtx);
	p->jobs |= job;
	pthread_mutex_unlock(&p->mtx);
	if (p->wake)
		os_event_signal(p->wake);
}

void ql_plat_start(struct ql_plat *p)
{
	pthread_mutex_init(&p->mtx, NULL);
	load_account(p);
	p->stop = false;
	p->next_live = p->live_periodic ? os_gettime_ns() + LIVE_REFRESH_S * SEC : UINT64_MAX;
	os_event_init(&p->wake, OS_EVENT_TYPE_AUTO);
	p->thread_ok = pthread_create(&p->thread, NULL, worker, p) == 0;
	if (p->access[0]) {
		ql_plat_ui_account(p, QL_ACCOUNT_ON, NULL, NULL, NULL);
		ql_plat_add_job(p, PJOB_RELOAD);
	} else {
		ql_plat_ui_account(p, QL_ACCOUNT_OFF, NULL, NULL, NULL);
	}
}

void ql_plat_stop(struct ql_plat *p)
{
	p->stop = true;
	p->cancel_connect = true;
	if (p->wake)
		os_event_signal(p->wake);
	if (p->thread_ok)
		pthread_join(p->thread, NULL);
	p->thread_ok = false;
	if (p->wake)
		os_event_destroy(p->wake);
	p->wake = NULL;
	pthread_mutex_destroy(&p->mtx);
}

void ql_plat_connect(struct ql_plat *p)
{
	if (!p->client_id[0] || !p->secret[0]) {
		ql_plat_ui_account(p, QL_ACCOUNT_OFF, NULL, NULL, ql_plat_text(p, "SinClave"));
		return;
	}
	p->cancel_connect = false;
	ql_plat_add_job(p, PJOB_CONNECT);
}

void ql_plat_cancel(struct ql_plat *p)
{
	p->cancel_connect = true;
}

void ql_plat_disconnect(struct ql_plat *p)
{
	/* se olvida ya; el permiso se retira en el hilo (sin frenar OBS) */
	pthread_mutex_lock(&p->mtx);
	snprintf(p->revoke_access, sizeof(p->revoke_access), "%s", p->access);
	snprintf(p->revoke_refresh, sizeof(p->revoke_refresh), "%s", p->refresh);
	p->access[0] = p->refresh[0] = p->user_id[0] = p->login[0] = 0;
	memset(&p->last, 0, sizeof(p->last));
	pthread_mutex_unlock(&p->mtx);
	ql_plat_save_account(p);
	ql_plat_add_job(p, PJOB_REVOKE);
	ql_plat_ui_account(p, QL_ACCOUNT_OFF, NULL, NULL, NULL);
}

void ql_plat_save(struct ql_plat *p, const struct ql_stream_info *info)
{
	pthread_mutex_lock(&p->mtx);
	p->pending_save = *info;
	pthread_mutex_unlock(&p->mtx);
	ql_plat_add_job(p, PJOB_SAVE);
}

void ql_plat_thumbnail(struct ql_plat *p, const char *path)
{
	pthread_mutex_lock(&p->mtx);
	snprintf(p->pending_thumb, sizeof(p->pending_thumb), "%s", path ? path : "");
	pthread_mutex_unlock(&p->mtx);
	ql_plat_add_job(p, PJOB_THUMB);
}

void ql_plat_search(struct ql_plat *p, const char *query)
{
	pthread_mutex_lock(&p->mtx);
	snprintf(p->pending_search, sizeof(p->pending_search), "%s", query ? query : "");
	pthread_mutex_unlock(&p->mtx);
	ql_plat_add_job(p, PJOB_SEARCH);
}

void ql_plat_stream_changed(struct ql_plat *p)
{
	pthread_mutex_lock(&p->mtx);
	p->next_live = os_gettime_ns() + (uint64_t)(p->live_delay_s > 0 ? p->live_delay_s : 8) * SEC;
	pthread_mutex_unlock(&p->mtx);
}
