/*
 * Qualitron by DarthPoti - semaforo de calidades de Twitch para OBS
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Cuando empieza el directo, Qualitron abre en segundo plano (en una fuente
 * de navegador privada que no sale en el directo) el reproductor OFICIAL de
 * Twitch para webs, en silencio, y le pregunta que calidades ofrece a los
 * espectadores. Si solo esta la original pone el semaforo en rojo y, si se
 * quiere, reinicia el directo hasta que Twitch ponga calidades.
 *
 * Twitch no tiene ninguna API publica para saber esto; el reproductor para
 * webs (https://dev.twitch.tv/docs/embed/) si lo dice con getQualities().
 */
#include <time.h>
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/config-file.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <util/threading.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include "qualitron.h"
#include "qualities.h"
#include "server.h"
#include "twitch.h"
#include "kick.h"
#include "youtube.h"
#include "plat.h"
#include "ui-loader.h"
#include "menu.h"
#include "version.h"

#define T_(s) obs_module_text(s)
#define SEC 1000000000ULL

#define WAIT_LIVE_S 90      /* lo que la pagina sigue esperando a que Twitch te vea en directo */
#define PAGE_WAIT_S 10      /* lo que puede tardar en abrirse la pagina del comprobador */
#define CHECK_LIMIT_S 60    /* lo maximo que se espera al reproductor (en algunos Mac tarda 25 s en arrancar) */
#define RECHECK_S 3          /* segunda mirada antes de dar el rojo (antes 15 s; pedido 2.1.2) */
#define RESTART_COUNTDOWN_S 1 /* reinicio automatico casi inmediato (pedido para la 2.0) */
#define RESTART_PAUSE_S 5    /* pausa entre parar y volver a empezar */

static struct {
	pthread_mutex_t mtx;
	struct ql_dock_settings cfg;
	int port;

	uint64_t check_at, timeout_at, stop_at, start_at;
	int check_id;
	bool checking;
	uint64_t check_started;
	bool page_ok;        /* la pagina del comprobador ha llegado a ejecutarse */
	uint64_t page_check_at; /* si para entonces no ha dado senales, algo la bloquea */
	int page_retries;
	int order_limit, order_wait; /* lo que se le pasa a la pagina con la orden */
	char browser_channel[64];    /* canal de la pagina abierta ("" = ninguna) */
	int browser_gen;             /* para descartar aperturas ya viejas */
	bool warm_pending;           /* abrir la pagina en cuanto se pueda */
	int rechecks, restarts_done;
	bool restarting; /* hemos parado el directo y toca volver a empezarlo */
	bool we_started; /* el proximo "directo iniciado" lo hemos pedido nosotros */
	bool streaming;
	int64_t stream_start; /* hora unix a la que empezo el directo en OBS */
	bool manual;     /* comprobacion pedida con el boton */
	bool final_stop; /* hemos parado el directo tras agotar los reinicios */

	int light;
	char title[256], detail[1024];
	bool can_restart, pending;

	pthread_t thread;
	bool thread_ok;
	volatile bool stop;
	os_event_t *wake;

	bool dock_added;
	bool eb_restart_needed; /* la hemos activado: se aplica al reiniciar OBS */
	int tip_kind;
	char tip_text[512];
	uint64_t tip_next; /* proxima revision del consejo */
} q = {.mtx = PTHREAD_MUTEX_INITIALIZER};

static obs_source_t *browser = NULL; /* solo desde el hilo de la interfaz */

/* El comprobador no sale en ninguna escena, pero se dibuja por dentro en una
 * textura aparte (nunca en el directo): en macOS el navegador de OBS no
 * termina de cargar el reproductor de Twitch si nadie lo dibuja. */
#define BROWSER_W 400
#define BROWSER_H 300
static pthread_mutex_t draw_mtx = PTHREAD_MUTEX_INITIALIZER;
static obs_weak_source_t *draw_src = NULL;
static gs_texrender_t *draw_tex = NULL;
static uint64_t draw_last = 0;

static void draw_browser(void *param, uint32_t cx, uint32_t cy)
{
	(void)param;
	(void)cx;
	(void)cy;
	pthread_mutex_lock(&draw_mtx);
	obs_source_t *src = draw_src ? obs_weak_source_get_source(draw_src) : NULL;
	pthread_mutex_unlock(&draw_mtx);
	if (!src)
		return;
	uint64_t now = os_gettime_ns();
	if (now - draw_last >= 100000000ULL) { /* 10 veces por segundo basta */
		draw_last = now;
		if (!draw_tex)
			draw_tex = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
		gs_texrender_reset(draw_tex);
		if (gs_texrender_begin(draw_tex, BROWSER_W, BROWSER_H)) {
			struct vec4 clear;
			vec4_zero(&clear);
			gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
			gs_ortho(0.0f, (float)BROWSER_W, 0.0f, (float)BROWSER_H, -100.0f, 100.0f);
			gs_blend_state_push();
			gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
			obs_source_video_render(src);
			gs_blend_state_pop();
			gs_texrender_end(draw_tex);
		}
	}
	obs_source_release(src);
}

static void set_draw_source(obs_source_t *src)
{
	pthread_mutex_lock(&draw_mtx);
	obs_weak_source_release(draw_src);
	draw_src = src ? obs_source_get_weak_source(src) : NULL;
	pthread_mutex_unlock(&draw_mtx);
}

/* ---------- ajustes ---------- */

static void load_settings(void)
{
	char *path = obs_module_config_path("ajustes.json");
	obs_data_t *d = path ? obs_data_create_from_json_file(path) : NULL;
	if (!d)
		d = obs_data_create();
	obs_data_set_default_bool(d, "reiniciar_auto", false);
	obs_data_set_default_int(d, "reinicios_max", 3);
	obs_data_set_default_int(d, "espera_segundos", 2);
	obs_data_set_default_bool(d, "borrar_directos_cortos", false);
	obs_data_set_default_int(d, "borrar_directos_minutos", 5);
	obs_data_set_default_bool(d, "ocultar_retransmision_mejorada", false);
	snprintf(q.cfg.channel, sizeof(q.cfg.channel), "%s", obs_data_get_string(d, "canal"));
	q.cfg.auto_restart = obs_data_get_bool(d, "reiniciar_auto");
	q.cfg.max_restarts = (int)obs_data_get_int(d, "reinicios_max");
	q.cfg.wait_seconds = (int)obs_data_get_int(d, "espera_segundos");
	if (q.cfg.max_restarts < 1 || q.cfg.max_restarts > 10)
		q.cfg.max_restarts = 3;
	if (q.cfg.wait_seconds < 0 || q.cfg.wait_seconds > 300)
		q.cfg.wait_seconds = 2;
	q.cfg.vod_delete = obs_data_get_bool(d, "borrar_directos_cortos");
	q.cfg.vod_minutes = (int)obs_data_get_int(d, "borrar_directos_minutos");
	q.cfg.hide_enhanced = obs_data_get_bool(d, "ocultar_retransmision_mejorada");
	if (q.cfg.vod_minutes < 1 || q.cfg.vod_minutes > 600)
		q.cfg.vod_minutes = 5;
	obs_data_release(d);
	bfree(path);
}

static void save_settings(void)
{
	char *dir = obs_module_config_path("");
	char *path = obs_module_config_path("ajustes.json");
	if (dir && path) {
		os_mkdirs(dir);
		obs_data_t *d = obs_data_create();
		obs_data_set_string(d, "canal", q.cfg.channel);
		obs_data_set_bool(d, "reiniciar_auto", q.cfg.auto_restart != 0);
		obs_data_set_int(d, "reinicios_max", q.cfg.max_restarts);
		obs_data_set_int(d, "espera_segundos", q.cfg.wait_seconds);
		obs_data_set_bool(d, "borrar_directos_cortos", q.cfg.vod_delete != 0);
		obs_data_set_int(d, "borrar_directos_minutos", q.cfg.vod_minutes);
		obs_data_set_bool(d, "ocultar_retransmision_mejorada", q.cfg.hide_enhanced != 0);
		obs_data_save_json_safe(d, path, "tmp", "bak");
		obs_data_release(d);
	}
	bfree(dir);
	bfree(path);
}

/* Canal a comprobar: el escrito en el panel o, si esta vacio, el de la
 * cuenta de Twitch conectada en OBS (Ajustes > Emision). */
static void get_channel(char *out, size_t size)
{
	snprintf(out, size, "%s", q.cfg.channel);
	if (!out[0])
		ql_twitch_login(out, size);
	if (!out[0]) {
		config_t *pc = obs_frontend_get_profile_config();
		const char *name = pc ? config_get_string(pc, "Twitch", "Name") : NULL;
		if (name)
			snprintf(out, size, "%s", name);
	}
	/* quitar "https://twitch.tv/" y espacios si los han pegado */
	char *s = strstr(out, "twitch.tv/");
	if (s)
		memmove(out, s + 10, strlen(s + 10) + 1);
	size_t o = 0;
	for (size_t i = 0; out[i]; i++) {
		unsigned char c = (unsigned char)out[i];
		if (isalnum(c) || c == '_')
			out[o++] = (char)tolower(c);
		else if (c == '/' || c == '?')
			break;
	}
	out[o] = 0;
}

static bool output_is_twitch(void)
{
	obs_service_t *svc = obs_frontend_get_streaming_service();
	if (!svc)
		return false;
	obs_data_t *s = obs_service_get_settings(svc);
	const char *name = obs_data_get_string(s, "service");
	const char *server = obs_data_get_string(s, "server");
	bool tw = strstr(name, "Twitch") || strstr(server, "twitch") || strstr(server, "live-video.net");
	obs_data_release(s);
	return tw;
}

/* ---------- Retransmision mejorada de Twitch (Enhanced Broadcasting) ----------
 * Con ella el propio equipo crea las calidades y las hay desde el primer
 * segundo. Es el ajuste "Stream1/EnableMultitrackVideo" del perfil de OBS
 * (30.2 o posterior); Twitch decide al empezar el directo si el equipo vale y,
 * si no, OBS ofrece emitir sin ella. OBS lo lee al preparar la salida, asi
 * que tras activarlo hay que reiniciar OBS. */

enum { EB_NA, EB_OFF, EB_ON };

static int enhanced_state(void)
{
	if (obs_get_version() < MAKE_SEMANTIC_VERSION(30, 2, 0) || !output_is_twitch())
		return EB_NA;
	obs_service_t *svc = obs_frontend_get_streaming_service();
	obs_data_t *s = svc ? obs_service_get_settings(svc) : NULL;
	bool available = s && obs_data_has_user_value(s, "multitrack_video_configuration_url");
	obs_data_release(s);
	if (!available)
		return EB_NA;
	config_t *c = obs_frontend_get_profile_config();
	return c && config_get_bool(c, "Stream1", "EnableMultitrackVideo") ? EB_ON : EB_OFF;
}

/* en el hilo de la interfaz (sin el candado) */
static void ui_update_tip(void *param)
{
	(void)param;
	if (q.stop)
		return;
	int st = enhanced_state();
	pthread_mutex_lock(&q.mtx);
	int kind = QL_TIP_NONE;
	const char *key = NULL;
	if (st == EB_ON && q.eb_restart_needed) {
		kind = QL_TIP_INFO;
		key = "Consejo.Reinicia";
	} else if (st == EB_OFF && !q.cfg.hide_enhanced) {
		kind = QL_TIP_OFFER;
		key = q.light == QL_LIGHT_RED ? "Consejo.Rojo" : "Consejo.Texto";
	}
	const char *text = key ? T_(key) : "";
	bool changed = kind != q.tip_kind || strcmp(text, q.tip_text) != 0;
	q.tip_kind = kind;
	snprintf(q.tip_text, sizeof(q.tip_text), "%s", text);
	pthread_mutex_unlock(&q.mtx);
	const struct ql_ui *ui = ql_ui_get();
	static int logged = -1;
	if (st != logged || changed)
		blog(LOG_INFO, "[Qualitron] Retransmision mejorada: %s",
		     st == EB_NA ? "no aplica" : st == EB_ON ? "activada" : kind ? "sin activar (consejo)" : "sin activar (oculto)");
	logged = st;
	if (changed && ui->dock_set_tip)
		ui->dock_set_tip(QL_UI_ABI, kind, text);
}

static void ui_enable_enhanced(void *param)
{
	(void)param;
	if (obs_frontend_streaming_active()) {
		const struct ql_ui *ui = ql_ui_get();
		if (ui->dock_set_tip)
			ui->dock_set_tip(QL_UI_ABI, QL_TIP_OFFER, T_("Consejo.EnDirecto"));
		pthread_mutex_lock(&q.mtx);
		q.tip_text[0] = 0; /* que la proxima revision vuelva a poner el texto normal */
		pthread_mutex_unlock(&q.mtx);
		return;
	}
	config_t *c = obs_frontend_get_profile_config();
	if (c) {
		config_set_bool(c, "Stream1", "EnableMultitrackVideo", true);
		config_save_safe(c, "tmp", NULL);
		blog(LOG_INFO, "[Qualitron] Retransmision mejorada activada (se aplica al reiniciar OBS)");
		pthread_mutex_lock(&q.mtx);
		q.eb_restart_needed = true;
		pthread_mutex_unlock(&q.mtx);
	}
	ui_update_tip(NULL);
}

static void cb_tip(void *data, int action)
{
	(void)data;
	if (action == QL_TIP_ACTIVATE) {
		ui_enable_enhanced(NULL); /* ya estamos en el hilo de la interfaz */
	} else if (action == QL_TIP_HIDE) {
		pthread_mutex_lock(&q.mtx);
		q.cfg.hide_enhanced = 1;
		save_settings();
		pthread_mutex_unlock(&q.mtx);
		ui_update_tip(NULL);
	}
}

/* ---------- estado y panel ---------- */

/* con el candado puesto */
static void set_status(int light, const char *title, const char *detail, bool can_restart, bool pending)
{
	q.light = light;
	snprintf(q.title, sizeof(q.title), "%s", title ? title : "");
	snprintf(q.detail, sizeof(q.detail), "%s", detail ? detail : "");
	q.can_restart = can_restart;
	q.pending = pending;
	blog(LOG_INFO, "[Qualitron] %s %s", q.title, q.detail);
	const struct ql_ui *ui = ql_ui_get();
	if (ui->dock_update && q.dock_added)
		ui->dock_update(QL_UI_ABI, light, q.title, q.detail, can_restart, pending);
}

static void kick(void)
{
	if (q.wake)
		os_event_signal(q.wake);
}

/* ---------- fuente de navegador (hilo de la interfaz) ---------- */

static void ui_destroy_browser(void *param)
{
	(void)param;
	if (browser) {
		set_draw_source(NULL);
		obs_source_dec_active(browser);
		obs_source_dec_showing(browser);
		obs_source_release(browser);
		browser = NULL;
	}
}

struct browser_req {
	int gen;
	char url[512];
};

static void ui_create_browser(void *param)
{
	struct browser_req *r = param;
	pthread_mutex_lock(&q.mtx);
	bool current = q.browser_gen == r->gen;
	pthread_mutex_unlock(&q.mtx);
	if (current) {
		ui_destroy_browser(NULL);
		obs_data_t *s = obs_data_create();
		obs_data_set_string(s, "url", r->url);
		obs_data_set_bool(s, "is_local_file", false);
		obs_data_set_int(s, "width", BROWSER_W);
		obs_data_set_int(s, "height", BROWSER_H);
		obs_data_set_bool(s, "fps_custom", true);
		obs_data_set_int(s, "fps", 10);
		obs_data_set_bool(s, "reroute_audio", true); /* nunca a los altavoces */
		obs_data_set_bool(s, "shutdown", false);
		obs_data_set_bool(s, "restart_when_active", false);
		obs_data_set_string(s, "css", "");
		browser = obs_source_create_private("browser_source", "Qualitron (comprobador)", s);
		obs_data_release(s);
		if (browser) {
			obs_source_set_muted(browser, true);
			obs_source_inc_showing(browser);
			obs_source_inc_active(browser);
			set_draw_source(browser);
		}
	}
	bfree(r);
}

/* con el candado puesto: abre (o vuelve a abrir) la pagina del comprobador
 * para un canal y la deja abierta, con el reproductor preparado */
static void open_browser(const char *channel)
{
	struct browser_req *r = bzalloc(sizeof(*r));
	r->gen = ++q.browser_gen;
	snprintf(q.browser_channel, sizeof(q.browser_channel), "%s", channel);
	snprintf(r->url, sizeof(r->url), "http://localhost:%d/comprobador.html?canal=%s", q.port, channel);
	blog(LOG_INFO, "[Qualitron] preparo el reproductor de Twitch del canal «%s» (oculto, sin reproducir)", channel);
	obs_queue_task(OBS_TASK_UI, ui_create_browser, r, false);
}

/* con el candado puesto */
static void close_browser(void)
{
	q.browser_gen++;
	q.browser_channel[0] = 0;
	obs_queue_task(OBS_TASK_UI, ui_destroy_browser, NULL, false);
}

static void ui_stop_stream(void *param)
{
	(void)param;
	if (obs_frontend_streaming_active())
		obs_frontend_streaming_stop();
}

static void ui_start_stream(void *param)
{
	(void)param;
	if (!obs_frontend_streaming_active())
		obs_frontend_streaming_start();
}

/* ---------- comprobacion ---------- */

/* con el candado puesto */
static void schedule_check(int seconds)
{
	q.check_at = os_gettime_ns() + (uint64_t)seconds * SEC;
	if (!q.check_at)
		q.check_at = 1;
	kick();
}

static void cancel_all(void)
{
	q.check_at = q.timeout_at = q.stop_at = q.start_at = 0;
	q.checking = false;
}

/* con el candado puesto */
static void begin_check(void)
{
	char channel[64];
	get_channel(channel, sizeof(channel));
	if (!channel[0]) {
		set_status(QL_LIGHT_OFF, T_("Estado.SinCanal"), T_("Estado.SinCanal.Detalle"), false, false);
		return;
	}
	if (!obs_source_get_display_name("browser_source")) {
		set_status(QL_LIGHT_OFF, T_("Estado.SinNavegador"), T_("Estado.SinNavegador.Detalle"), false, false);
		return;
	}
	if (!q.port) {
		set_status(QL_LIGHT_OFF, T_("Estado.Error"), T_("Estado.SinServidor"), false, false);
		return;
	}
	++q.check_id;
	/* en directo: la pagina sigue mirando cada segundo hasta que Twitch
	 * publique el directo (tarda unos segundos tras empezar) */
	int wait_live = q.streaming ? WAIT_LIVE_S : 0;
	int limit = wait_live + CHECK_LIMIT_S;
	q.order_limit = limit;
	q.order_wait = wait_live;
	/* normalmente la pagina ya esta abierta y preparada desde que se abrio
	 * OBS: solo recoge la orden. Si no (o es otro canal), se abre ahora. */
	if (strcmp(q.browser_channel, channel) != 0)
		open_browser(channel);
	q.checking = true;
	q.check_started = os_gettime_ns();
	q.page_ok = false;
	q.page_retries = 0;
	q.page_check_at = q.check_started + (uint64_t)PAGE_WAIT_S * SEC;
	q.timeout_at = q.check_started + (uint64_t)(limit + 10) * SEC;

	struct dstr t = {0};
	dstr_printf(&t, T_("Estado.Comprobando.Detalle"), channel);
	set_status(QL_LIGHT_CHECKING, T_("Estado.Comprobando"), t.array, false, false);
	dstr_free(&t);
}

/* con el candado puesto: solo la original */
static void handle_red(const char *summary)
{
	struct dstr d = {0};
	if (!q.manual && q.rechecks < 1) {
		q.rechecks++;
		dstr_printf(&d, T_("Estado.SoloOriginal.Repito"), RECHECK_S);
		set_status(QL_LIGHT_CHECKING, T_("Estado.SoloOriginal.Mirando"), d.array, q.streaming, false);
		schedule_check(RECHECK_S);
		dstr_free(&d);
		return;
	}
	if (q.cfg.auto_restart && q.streaming && q.restarts_done < q.cfg.max_restarts) {
		q.restarts_done++;
		q.stop_at = os_gettime_ns() + RESTART_COUNTDOWN_S * SEC;
		dstr_printf(&d, T_("Estado.Reinicio.Detalle"), q.restarts_done, q.cfg.max_restarts);
		set_status(QL_LIGHT_RESTART, T_("Estado.Reinicio"), d.array, false, true);
		kick();
	} else if (q.cfg.auto_restart && q.streaming) {
		/* reinicios agotados: no dejar el directo abierto sin calidades */
		dstr_printf(&d, T_("Estado.Agotado.Detalle"), q.restarts_done);
		set_status(QL_LIGHT_RED, T_("Estado.Agotado"), d.array, false, false);
		q.final_stop = true;
		obs_queue_task(OBS_TASK_UI, ui_stop_stream, NULL, false);
	} else {
		dstr_printf(&d, "%s\n%s", summary, T_(q.streaming ? "Estado.SoloOriginal.Detalle" : "Estado.Consejo"));
		set_status(QL_LIGHT_RED, T_("Estado.SoloOriginal"), d.array, q.streaming, false);
	}
	dstr_free(&d);
}

static char *on_result(const char *path, const char *query, void *data)
{
	(void)path;
	(void)data;
	char id[16], estado[32], *list = bzalloc(4096), summary[1024];
	ql_query_get(query, "id", id, sizeof(id));
	ql_query_get(query, "estado", estado, sizeof(estado));
	ql_query_get(query, "calidades", list, 4096);

	pthread_mutex_lock(&q.mtx);
	if (strcmp(path, "/comprobador.html") == 0) {
		blog(LOG_INFO, "[Qualitron] el navegador ha pedido la pagina del comprobador");
		pthread_mutex_unlock(&q.mtx);
		bfree(list);
		return NULL;
	}
	if (strcmp(path, "/orden") == 0) {
		/* la pagina pregunta cada 250 ms si hay que comprobar algo */
		char last[16], *order = NULL;
		ql_query_get(query, "ultimo", last, sizeof(last));
		if (q.checking && q.check_id > atoi(last)) {
			if (!q.page_ok)
				blog(LOG_INFO, "[Qualitron] la pagina recoge la comprobacion %d", q.check_id);
			q.page_ok = true;
			order = malloc(96);
			if (order)
				snprintf(order, 96, "id=%d&limite=%d&reintentar=%d", q.check_id, q.order_limit, q.order_wait);
		}
		pthread_mutex_unlock(&q.mtx);
		bfree(list);
		return order;
	}
	if (strcmp(path, "/aviso") == 0) {
		char paso[32], detalle[320], ms[16];
		ql_query_get(query, "paso", paso, sizeof(paso));
		ql_query_get(query, "detalle", detalle, sizeof(detalle));
		ql_query_get(query, "ms", ms, sizeof(ms));
		blog(LOG_INFO, "[Qualitron] comprobador (id %s, %s ms): %s %s", id, ms, paso, detalle);
		if (q.checking && atoi(id) == q.check_id) {
			q.page_ok = true;
			if (strcmp(paso, "lento") == 0 && q.light == QL_LIGHT_CHECKING) {
				char title[256];
				snprintf(title, sizeof(title), "%s", q.title);
				set_status(QL_LIGHT_CHECKING, title, T_("Estado.Lento.Detalle"), false, false);
			}
		}
		pthread_mutex_unlock(&q.mtx);
		bfree(list);
		return NULL;
	}
	if (!q.checking || atoi(id) != q.check_id) {
		pthread_mutex_unlock(&q.mtx);
		bfree(list);
		return NULL;
	}
	q.page_ok = true;
	if (strcmp(estado, "esperando") == 0) {
		/* aviso intermedio: Twitch aun no muestra el directo; la pagina sigue */
		set_status(QL_LIGHT_CHECKING, T_("Estado.Esperando"), T_("Estado.Esperando.Detalle"), false, false);
		pthread_mutex_unlock(&q.mtx);
		bfree(list);
		return NULL;
	}
	q.checking = false;
	q.timeout_at = 0;
	/* si algo ha fallado, la proxima vez se abre una pagina nueva */
	if (strcmp(estado, "error") == 0 || strcmp(estado, "sinpagina") == 0 || strcmp(estado, "timeout") == 0)
		close_browser();

	int n = ql_count_qualities(list, summary, sizeof(summary), T_("Original"));
	char ms[16];
	ql_query_get(query, "ms", ms, sizeof(ms));
	blog(LOG_INFO, "[Qualitron] reproductor: %s, %d calidades (%s); pagina %s ms, total %.1f s", estado, n, list,
	     ms[0] ? ms : "?", (double)(os_gettime_ns() - q.check_started) / 1e9);

	char motivo[32];
	ql_query_get(query, "motivo", motivo, sizeof(motivo));
	if (strcmp(estado, "sinpagina") == 0) {
		set_status(QL_LIGHT_OFF, T_("Estado.Error"), T_("Estado.SinPagina.Detalle"), false, false);
	} else if (strcmp(estado, "error") == 0) {
		blog(LOG_WARNING, "[Qualitron] fallo del comprobador: %s", motivo[0] ? motivo : "desconocido");
		set_status(QL_LIGHT_OFF, T_("Estado.Error"),
			   T_(strcmp(motivo, "reproductor") == 0 ? "Estado.SinReproductor.Detalle" : "Estado.Error.Detalle"),
			   false, false);
	} else if (n >= 2) {
		set_status(QL_LIGHT_GREEN, T_("Estado.Verde"), summary, false, false);
	} else if (n == 1) {
		handle_red(summary);
	} else {
		char channel[64];
		get_channel(channel, sizeof(channel));
		struct dstr d = {0};
		dstr_printf(&d, T_(q.streaming ? "Estado.NoTeVe.Detalle" : "Estado.Apagado.Detalle"), channel);
		set_status(QL_LIGHT_OFF, T_(q.streaming ? "Estado.NoTeVe" : "Estado.Apagado"), d.array, false, false);
		dstr_free(&d);
	}
	pthread_mutex_unlock(&q.mtx);
	bfree(list);
	return NULL;
}

static void *timer_thread(void *arg)
{
	(void)arg;
	os_set_thread_name("qualitron");
	while (!q.stop) {
		os_event_timedwait(q.wake, 250);
		if (q.stop)
			break;
		uint64_t now = os_gettime_ns();
		pthread_mutex_lock(&q.mtx);
		if (q.check_at && now >= q.check_at) {
			q.check_at = 0;
			begin_check();
		}
		if (q.warm_pending) {
			q.warm_pending = false;
			char channel[64];
			get_channel(channel, sizeof(channel));
			if (channel[0] && q.port && !q.browser_channel[0] && obs_source_get_display_name("browser_source"))
				open_browser(channel);
		}
		if (q.checking && !q.page_ok && q.page_check_at && now >= q.page_check_at) {
			/* la pagina no ha dado ninguna senal: se abre otra vez y, si sigue
			 * igual, se avisa en vez de quedarse en ambar */
			if (q.page_retries < 1) {
				q.page_retries++;
				q.page_check_at = now + (uint64_t)PAGE_WAIT_S * SEC;
				blog(LOG_WARNING, "[Qualitron] la pagina del comprobador no responde en %d s; la abro otra vez",
				     PAGE_WAIT_S);
				char channel[64];
				snprintf(channel, sizeof(channel), "%s", q.browser_channel);
				if (!channel[0])
					get_channel(channel, sizeof(channel));
				open_browser(channel);
			} else {
				q.page_check_at = 0;
				blog(LOG_WARNING, "[Qualitron] la pagina del comprobador no ha llegado a abrirse (puerto %d)", q.port);
				pthread_mutex_unlock(&q.mtx);
				char query[64];
				snprintf(query, sizeof(query), "id=%d&estado=sinpagina", q.check_id);
				on_result("/resultado", query, NULL);
				pthread_mutex_lock(&q.mtx);
			}
		}
		if (q.checking && q.timeout_at && now >= q.timeout_at) {
			/* el reproductor no ha contestado: se trata como "aun no te ve" */
			pthread_mutex_unlock(&q.mtx);
			char query[64];
			snprintf(query, sizeof(query), "id=%d&estado=timeout", q.check_id);
			on_result("/resultado", query, NULL);
			pthread_mutex_lock(&q.mtx);
		}
		if (q.stop_at && now >= q.stop_at) {
			q.stop_at = 0;
			q.restarting = true;
			set_status(QL_LIGHT_RESTART, T_("Estado.Parando"), "", false, true);
			obs_queue_task(OBS_TASK_UI, ui_stop_stream, NULL, false);
		}
		if (now >= q.tip_next) {
			q.tip_next = now + 10 * SEC;
			obs_queue_task(OBS_TASK_UI, ui_update_tip, NULL, false);
		}
		if (q.start_at && now >= q.start_at) {
			q.start_at = 0;
			q.we_started = true;
			set_status(QL_LIGHT_RESTART, T_("Estado.Arrancando"), "", false, false);
			obs_queue_task(OBS_TASK_UI, ui_start_stream, NULL, false);
		}
		pthread_mutex_unlock(&q.mtx);
	}
	return NULL;
}

/* ---------- panel: botones ---------- */

static void cb_check_now(void *data)
{
	(void)data;
	pthread_mutex_lock(&q.mtx);
	q.manual = true;
	schedule_check(0);
	pthread_mutex_unlock(&q.mtx);
}

static void cb_restart_now(void *data)
{
	(void)data;
	pthread_mutex_lock(&q.mtx);
	if (q.streaming && !q.restarting && !q.start_at) {
		q.stop_at = os_gettime_ns();
		kick();
	}
	pthread_mutex_unlock(&q.mtx);
}

static void cb_cancel(void *data)
{
	(void)data;
	pthread_mutex_lock(&q.mtx);
	if (q.stop_at) {
		q.stop_at = 0;
		set_status(QL_LIGHT_RED, T_("Estado.SoloOriginal"), T_("Estado.Cancelado"), q.streaming, false);
	} else if (q.start_at || q.restarting) {
		q.start_at = 0;
		q.restarting = false;
		set_status(QL_LIGHT_OFF, T_("Estado.Apagado"), T_("Estado.Cancelado.Parado"), false, false);
	}
	pthread_mutex_unlock(&q.mtx);
}

static void cb_settings(void *data, const struct ql_dock_settings *s)
{
	(void)data;
	pthread_mutex_lock(&q.mtx);
	int hide = q.cfg.hide_enhanced; /* el panel no lo manda: se guarda aparte */
	q.cfg = *s;
	q.cfg.hide_enhanced = hide;
	q.cfg.channel[sizeof(q.cfg.channel) - 1] = 0;
	if (q.cfg.vod_minutes < 1 || q.cfg.vod_minutes > 600)
		q.cfg.vod_minutes = 5;
	save_settings();
	bool vods = q.cfg.vod_delete != 0;
	pthread_mutex_unlock(&q.mtx);
	ql_twitch_short_vods(vods);
}

/* plat: hueco del panel (QL_SLOT): plataforma + cuenta */
static struct ql_plat *other(int slot)
{
	int plat = QL_SLOT_PLAT(slot), acc = QL_SLOT_ACC(slot);
	return plat == QL_PLAT_KICK ? ql_kick(acc) : plat == QL_PLAT_YOUTUBE ? ql_youtube(acc) : NULL;
}

static bool is_twitch(int slot)
{
	return QL_SLOT_PLAT(slot) == QL_PLAT_TWITCH;
}

static void cb_acc_connect(void *data, int slot)
{
	(void)data;
	if (is_twitch(slot))
		ql_twitch_connect(QL_SLOT_ACC(slot));
	else if (other(slot))
		ql_plat_connect(other(slot));
}

static void cb_acc_cancel(void *data, int slot)
{
	(void)data;
	if (is_twitch(slot))
		ql_twitch_cancel(QL_SLOT_ACC(slot));
	else if (other(slot))
		ql_plat_cancel(other(slot));
}

static void cb_acc_disconnect(void *data, int slot)
{
	(void)data;
	if (is_twitch(slot))
		ql_twitch_disconnect(QL_SLOT_ACC(slot));
	else if (other(slot))
		ql_plat_disconnect(other(slot));
}

static void cb_info_reload(void *data, int slot)
{
	(void)data;
	if (is_twitch(slot))
		ql_twitch_reload(QL_SLOT_ACC(slot));
	else if (other(slot))
		ql_plat_add_job(other(slot), PJOB_RELOAD);
}

static void cb_info_save(void *data, int slot, const struct ql_stream_info *info)
{
	(void)data;
	if (is_twitch(slot))
		ql_twitch_save(QL_SLOT_ACC(slot), info);
	else if (other(slot))
		ql_plat_save(other(slot), info);
}

static void cb_info_search(void *data, int slot, const char *query)
{
	(void)data;
	if (is_twitch(slot))
		ql_twitch_search(QL_SLOT_ACC(slot), query);
	else if (other(slot))
		ql_plat_search(other(slot), query);
}

static void cb_thumbnail(void *data, int slot, const char *path)
{
	(void)data;
	if (QL_SLOT_PLAT(slot) == QL_PLAT_YOUTUBE && other(slot))
		ql_plat_thumbnail(other(slot), path);
}

static void streams_changed(void)
{
	ql_twitch_stream_changed();
	for (int a = 0; a < QL_MAX_ACCOUNTS; a++) {
		ql_plat_stream_changed(ql_kick(a));
		ql_plat_stream_changed(ql_youtube(a));
	}
}

/* ---------- eventos de OBS ---------- */

static void on_event(enum obs_frontend_event ev, void *data)
{
	(void)data;
	pthread_mutex_lock(&q.mtx);
	switch (ev) {
	case OBS_FRONTEND_EVENT_STREAMING_STARTED: {
		q.streaming = true;
		q.stream_start = (int64_t)time(NULL);
		q.final_stop = false;
		streams_changed();
		q.manual = false;
		q.rechecks = 0;
		if (q.we_started)
			q.we_started = false; /* reinicio nuestro: se siguen contando */
		else
			q.restarts_done = 0;
		if (output_is_twitch()) {
			set_status(QL_LIGHT_CHECKING, T_("Estado.Iniciado"), T_("Estado.Iniciado.Detalle"), false, false);
			schedule_check(q.cfg.wait_seconds);
		} else {
			set_status(QL_LIGHT_OFF, T_("Estado.NoTwitch"), T_("Estado.NoTwitch.Detalle"), false, false);
		}
		break;
	}
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
		q.streaming = false;
		streams_changed();
		if (q.cfg.vod_delete && q.stream_start)
			ql_twitch_stream_ended(q.stream_start, (int64_t)time(NULL), q.cfg.vod_minutes);
		q.stream_start = 0;
		if (q.restarting) {
			q.restarting = false;
			q.start_at = os_gettime_ns() + RESTART_PAUSE_S * SEC;
			struct dstr d = {0};
			dstr_printf(&d, T_("Estado.Pausa.Detalle"), RESTART_PAUSE_S);
			set_status(QL_LIGHT_RESTART, T_("Estado.Pausa"), d.array, false, true);
			dstr_free(&d);
			kick();
		} else if (q.final_stop) {
			/* se deja a la vista el aviso de reinicios agotados */
			q.final_stop = false;
			cancel_all();
			q.we_started = false;
		} else {
			cancel_all();
			q.we_started = false;
			set_status(QL_LIGHT_OFF, T_("Estado.Apagado"), T_("Estado.Inicial.Detalle"), false, false);
		}
		break;
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		/* para las pruebas automaticas (CI): comprobar nada mas abrir OBS */
		/* QUALITRON_PRUEBA_COMPROBAR=segundos: comprobar al abrir OBS */
		/* QUALITRON_PRUEBA_RETRANSMISION=1: pulsar "Activar" del consejo */
		if (getenv("QUALITRON_PRUEBA_RETRANSMISION"))
			obs_queue_task(OBS_TASK_UI, ui_enable_enhanced, NULL, false);
		if (getenv("QUALITRON_PRUEBA_COMPROBAR")) {
			int secs = atoi(getenv("QUALITRON_PRUEBA_COMPROBAR"));
			schedule_check(secs > 0 ? secs : 1);
		}
		{
			/* preparar ya el reproductor (lo lento) para que al empezar el
			 * directo la comprobacion sea casi inmediata. Desde el hilo del
			 * temporizador: aqui (hilo de la interfaz) no se puede esperar. */
			q.warm_pending = true;
			kick();
		}
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		ql_menu_cleanup();
		cancel_all();
		close_browser();
		q.restarting = false;
		break;
	default:
		break;
	}
	pthread_mutex_unlock(&q.mtx);
}

/* ---------- arranque ---------- */

static void add_dock(void)
{
	const struct ql_ui *ui = ql_ui_get();
	if (!ui->dock_create || !ui->dock_update) {
		blog(LOG_WARNING, "[Qualitron] panel no disponible; el estado solo sale en el registro");
		return;
	}
	struct dstr footer = {0};
	dstr_printf(&footer, "Qualitron %s by DarthPoti", QUALITRON_VERSION);
	struct ql_dock_callbacks cb = {
		.text = obs_module_text,
		.check_now = cb_check_now,
		.restart_now = cb_restart_now,
		.cancel_restart = cb_cancel,
		.settings_changed = cb_settings,
		.account_connect = cb_acc_connect,
		.account_cancel = cb_acc_cancel,
		.account_disconnect = cb_acc_disconnect,
		.info_reload = cb_info_reload,
		.info_save = cb_info_save,
		.category_search = cb_info_search,
		.thumbnail_set = cb_thumbnail,
		.tip_action = cb_tip,
	};
	void *w = ui->dock_create(QL_UI_ABI, footer.array, &q.cfg, &cb);
	dstr_free(&footer);
	if (w && obs_frontend_add_dock_by_id("qualitron-semaforo", "Qualitron", w))
		q.dock_added = true;
	else
		blog(LOG_WARNING, "[Qualitron] no se pudo añadir el panel");
}

void qualitron_show_dock(void)
{
	const struct ql_ui *ui = ql_ui_get();
	if (q.dock_added && ui->dock_reveal)
		ui->dock_reveal(QL_UI_ABI);
}

void qualitron_init(void)
{
	load_settings();

	char *page_path = obs_module_file("comprobador.html");
	char *html = page_path ? os_quick_read_utf8_file(page_path) : NULL;
	if (html)
		q.port = ql_server_start(html, on_result, NULL);
	else
		blog(LOG_ERROR, "[Qualitron] falta comprobador.html en la carpeta del plugin");
	bfree(html);
	bfree(page_path);
	if (q.port)
		blog(LOG_INFO, "[Qualitron] comprobador en http://localhost:%d (solo este equipo)", q.port);

	add_dock();
	obs_add_main_render_callback(draw_browser, NULL);
	ql_twitch_init();
	ql_twitch_short_vods(q.cfg.vod_delete != 0);
	ql_kick_init();
	ql_youtube_init();
	q.stop = false;
	os_event_init(&q.wake, OS_EVENT_TYPE_AUTO);
	q.thread_ok = pthread_create(&q.thread, NULL, timer_thread, NULL) == 0;
	obs_frontend_add_event_callback(on_event, NULL);
}

void qualitron_shutdown(void)
{
	obs_frontend_remove_event_callback(on_event, NULL);
	q.stop = true;
	kick();
	if (q.thread_ok)
		pthread_join(q.thread, NULL);
	q.thread_ok = false;
	ql_server_stop();
	ql_twitch_shutdown();
	ql_kick_shutdown();
	ql_youtube_shutdown();
	obs_remove_main_render_callback(draw_browser, NULL);
	set_draw_source(NULL);
	if (draw_tex) {
		obs_enter_graphics();
		gs_texrender_destroy(draw_tex);
		obs_leave_graphics();
		draw_tex = NULL;
	}
	if (q.wake)
		os_event_destroy(q.wake);
	q.wake = NULL;
	/* la fuente se suelta en el hilo de la interfaz, si aun existe */
	if (browser) {
		obs_source_dec_active(browser);
		obs_source_dec_showing(browser);
		obs_source_release(browser);
		browser = NULL;
	}
}
