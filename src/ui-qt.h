/*
 * Qualitron by DarthPoti - panel del semaforo (Qt)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Interfaz en C del panel (dock) con el semaforo. En macOS y Linux se
 * compila dentro del plugin; en Windows va en qualitron-ui.dll (MSVC, como
 * el Qt de OBS) junto con la ventana de la guia.
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) && defined(QL_UI_DLL)
#define QL_UI_API __declspec(dllexport)
#else
#define QL_UI_API
#endif

#define QL_UI_ABI 1

/* luces del semaforo */
enum ql_light {
	QL_LIGHT_OFF = 0,     /* gris: sin directo / sin comprobar */
	QL_LIGHT_CHECKING = 1, /* ambar fijo: comprobando */
	QL_LIGHT_GREEN = 2,   /* verde: hay calidades */
	QL_LIGHT_RED = 3,     /* rojo: solo la calidad original */
	QL_LIGHT_RESTART = 4, /* ambar parpadeando: reiniciando el directo */
};

struct ql_dock_settings {
	char channel[64];  /* canal de Twitch (vacio = el de la cuenta conectada) */
	int auto_restart;  /* reiniciar el directo si no hay calidades */
	int max_restarts;  /* reinicios como maximo (1-10) */
	int wait_seconds;  /* segundos tras empezar el directo antes de mirar */
};

struct ql_dock_labels {
	const char *settings;      /* "Ajustes" */
	const char *channel;       /* "Canal de Twitch" */
	const char *channel_hint;  /* texto gris del campo vacio */
	const char *auto_restart;  /* "Reiniciar el directo..." */
	const char *max_restarts;  /* "Reinicios como maximo" */
	const char *wait_seconds;  /* "Mirar a los" */
	const char *seconds;       /* " s" */
	const char *check_now;     /* "Comprobar ahora" */
	const char *restart_now;   /* "Reiniciar directo" */
	const char *cancel;        /* "Cancelar reinicio" */
	const char *confirm_title; /* titulo de la pregunta de reinicio manual */
	const char *confirm_text;  /* texto de la pregunta de reinicio manual */
	const char *footer;        /* "Qualitron 1.0.0 by DarthPoti" */
	const char *title;         /* texto inicial */
	const char *detail;        /* detalle inicial */
};

struct ql_dock_callbacks {
	void (*check_now)(void *data);
	void (*restart_now)(void *data);
	void (*cancel_restart)(void *data);
	void (*settings_changed)(void *data, const struct ql_dock_settings *s);
	void *data;
};

/* Crea el panel (desde el hilo de la interfaz) y devuelve el QWidget* para
 * obs_frontend_add_dock_by_id. Copia textos y ajustes. */
QL_UI_API void *ql_dock_create(int abi, const struct ql_dock_labels *labels, const struct ql_dock_settings *initial,
			       const struct ql_dock_callbacks *cb);
typedef void *(*ql_dock_create_fn)(int abi, const struct ql_dock_labels *labels,
				   const struct ql_dock_settings *initial, const struct ql_dock_callbacks *cb);

/* Cambia el semaforo y los textos. Se puede llamar desde cualquier hilo.
 * can_restart: muestra el boton "Reiniciar directo"; restart_pending: muestra
 * el boton "Cancelar reinicio". */
QL_UI_API void ql_dock_update(int abi, int light, const char *title, const char *detail, int can_restart,
			      int restart_pending);
typedef void (*ql_dock_update_fn)(int abi, int light, const char *title, const char *detail, int can_restart,
				  int restart_pending);

/* Muestra el panel si esta oculto (primera instalacion). Hilo de la interfaz. */
QL_UI_API void ql_dock_reveal(int abi);
typedef void (*ql_dock_reveal_fn)(int abi);

#ifdef __cplusplus
}
#endif
