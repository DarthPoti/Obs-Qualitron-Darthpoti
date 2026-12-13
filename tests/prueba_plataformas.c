/* Qualitron by DarthPoti - prueba de Kick y YouTube sin OBS ni panel
 * Arranca las dos cuentas, pide conectar e imprime lo que llegaria al panel.
 *  - YouTube: pide un codigo real a Google (sin clave valida, al esperar
 *    la respuesta Google dice "invalid_client" y debe salir Denegado).
 *  - Kick: imprime la direccion de inicio de sesion; la prueba hace de
 *    navegador volviendo a localhost:51735/kick con un "state" falso
 *    (Denegado) y luego con el bueno (el canje falla sin clave valida).
 * Uso: prueba_plataformas  (compilar con -DQL_PRUEBA y libobs)
 * Copyright (C) 2026 DarthPoti. SPDX-License-Identifier: GPL-3.0-or-later */
#include <obs-module.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/plat.h"
#include "../src/kick.h"
#include "../src/youtube.h"
#include "../src/ui-loader.h"
#include "../src/server.h"

/* --- lo que normalmente pone OBS --- */
obs_module_t *obs_current_module(void)
{
	return NULL;
}
char *obs_module_get_config_path(obs_module_t *m, const char *file)
{
	(void)m;
	struct dstr d = {0};
	dstr_printf(&d, "/tmp/qlprueba/%s", file);
	return d.array;
}
const char *obs_module_text(const char *k)
{
	return k;
}

/* --- panel falso --- */
static const char *pname(int slot)
{
	int p = QL_SLOT_PLAT(slot);
	if (QL_SLOT_ACC(slot) > 0)
		return p == QL_PLAT_KICK ? "kick-extra" : p == QL_PLAT_YOUTUBE ? "youtube-extra" : "twitch-extra";
	return p == QL_PLAT_KICK ? "kick" : p == QL_PLAT_YOUTUBE ? "youtube" : "twitch";
}
static char last_url[2048];
static int last_state[QL_SLOT_COUNT];
static void f_account(int abi, int plat, int state, const char *login, const char *code, const char *url, const char *msg)
{
	(void)abi;
	printf("CUENTA %s estado=%d login=%s codigo=%s url=%.60s... msg=%s\n", pname(plat), state, login ? login : "",
	       code ? code : "", url ? url : "", msg ? msg : "");
	if (url && plat == QL_PLAT_KICK)
		snprintf(last_url, sizeof(last_url), "%s", url);
	if (plat >= 0 && plat < QL_SLOT_COUNT)
		last_state[plat] = state;
	fflush(stdout);
}
static void f_message(int abi, int plat, const char *m, int e)
{
	(void)abi;
	printf("MENSAJE %s %s%s\n", pname(plat), e ? "[error] " : "", m);
	fflush(stdout);
}
static void f_info(int abi, int plat, const struct ql_stream_info *in)
{
	(void)abi;
	printf("INFO %s titulo=%s\n", pname(plat), in->title);
}
static void f_cats(int abi, int plat, const char *q, const char *n, const char *i)
{
	(void)abi;
	(void)n;
	(void)i;
	printf("CATEGORIAS %s %s\n", pname(plat), q);
}
static struct ql_ui fake = {.dock_set_account = f_account,
			    .dock_set_message = f_message,
			    .dock_set_info = f_info,
			    .dock_set_categories = f_cats};
const struct ql_ui *ql_ui_get(void)
{
	return &fake;
}

static void wait_state(int plat, int state, int secs)
{
	for (int i = 0; i < secs * 10 && last_state[plat] != state; i++)
		os_sleep_ms(100);
}

static int http_get(const char *path)
{
	struct dstr cmd = {0};
	dstr_printf(&cmd, "curl -s -o /dev/null -w '%%{http_code}' 'http://localhost:51735%s'", path);
	FILE *f = popen(cmd.array, "r");
	char out[16] = {0};
	if (f) {
		if (!fgets(out, sizeof(out), f))
			out[0] = 0;
		pclose(f);
	}
	dstr_free(&cmd);
	return atoi(out);
}

int main(void)
{
	os_mkdirs("/tmp/qlprueba");
	FILE *a = fopen("/tmp/qlprueba/ajustes.json", "w");
	fprintf(a, "{\"kick_client_id\":\"01M99M7JADH0N7W6Q1RFY5C5SV\",\"kick_client_secret\":\"falsa\","
		   "\"youtube_client_id\":\"503725087607-r6nn5as3r45tr6uigki0sgho4ppp4p8h.apps.googleusercontent.com\","
		   "\"youtube_client_secret\":\"falsa\"}");
	fclose(a);
	ql_kick_init();
	ql_youtube_init();
	int fails = 0;

	/* YouTube: codigo real y luego rechazo por la clave falsa */
	ql_plat_connect(ql_youtube(0));
	wait_state(QL_PLAT_YOUTUBE, QL_ACCOUNT_WAITING, 15);
	if (last_state[QL_PLAT_YOUTUBE] != QL_ACCOUNT_WAITING) {
		printf("FALLO: YouTube no ha dado codigo\n");
		fails++;
	}
	wait_state(QL_PLAT_YOUTUBE, QL_ACCOUNT_OFF, 20);
	if (last_state[QL_PLAT_YOUTUBE] != QL_ACCOUNT_OFF) {
		printf("FALLO: YouTube sigue esperando con clave falsa\n");
		fails++;
		ql_plat_cancel(ql_youtube(0));
	}

	/* Kick: direccion de inicio de sesion y vuelta del navegador */
	ql_plat_connect(ql_kick(0));
	wait_state(QL_PLAT_KICK, QL_ACCOUNT_WAITING, 10);
	const char *st = strstr(last_url, "state=");
	if (!strstr(last_url, "code_challenge_method=S256") || !st) {
		printf("FALLO: direccion de Kick mal formada\n");
		fails++;
	}
	os_sleep_ms(300);
	int code = http_get("/favicon.ico");
	printf("favicon -> %d\n", code);
	code = http_get("/kick?code=abc&state=MALO");
	printf("state falso -> %d\n", code);
	wait_state(QL_PLAT_KICK, QL_ACCOUNT_OFF, 5);
	if (last_state[QL_PLAT_KICK] != QL_ACCOUNT_OFF) {
		printf("FALLO: Kick acepto un state falso\n");
		fails++;
	}
	ql_plat_connect(ql_kick(0));
	wait_state(QL_PLAT_KICK, QL_ACCOUNT_WAITING, 10);
	os_sleep_ms(300);
	st = strstr(last_url, "state=");
	char good[128] = {0};
	if (st)
		snprintf(good, sizeof(good), "/kick?code=abc&%.30s", st);
	code = http_get(good);
	printf("state bueno -> %d\n", code);
	wait_state(QL_PLAT_KICK, QL_ACCOUNT_OFF, 15);
	if (last_state[QL_PLAT_KICK] != QL_ACCOUNT_OFF) {
		printf("FALLO: Kick no ha terminado tras volver\n");
		fails++;
	}

	/* cancelar mientras espera */
	ql_plat_connect(ql_kick(0));
	wait_state(QL_PLAT_KICK, QL_ACCOUNT_WAITING, 10);
	ql_plat_cancel(ql_kick(0));
	wait_state(QL_PLAT_KICK, QL_ACCOUNT_OFF, 5);
	if (last_state[QL_PLAT_KICK] != QL_ACCOUNT_OFF) {
		printf("FALLO: cancelar Kick no funciona\n");
		fails++;
	}

	ql_kick_shutdown();
	ql_youtube_shutdown();
	printf(fails ? "\nHAY %d FALLOS\n" : "\nTODO BIEN\n", fails);
	return fails ? 1 : 0;
}
