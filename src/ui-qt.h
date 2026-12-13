/*
 * Qualitron by DarthPoti - panel de Qualitron (Qt)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Interfaz en C del panel (dock): semaforo de calidades arriba e
 * informacion del directo de Twitch, Kick y YouTube (pestanas) debajo.
 * En macOS y Linux se compila dentro del plugin; en Windows va en
 * qualitron-ui.dll (MSVC, como el Qt de OBS) junto con la ventana de la guia.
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

#define QL_UI_ABI 6

/* luces del semaforo */
enum ql_light {
	QL_LIGHT_OFF = 0,      /* gris: sin directo / sin comprobar */
	QL_LIGHT_CHECKING = 1, /* ambar fijo: comprobando */
	QL_LIGHT_GREEN = 2,    /* verde: hay calidades */
	QL_LIGHT_RED = 3,      /* rojo: solo la calidad original */
	QL_LIGHT_RESTART = 4,  /* ambar parpadeando: reiniciando el directo */
};

/* plataformas del panel de informacion del directo */
enum ql_platform {
	QL_PLAT_TWITCH = 0,
	QL_PLAT_KICK = 1,
	QL_PLAT_YOUTUBE = 2,
	QL_PLAT_COUNT = 3,
};

/* Varias cuentas por plataforma: cada una es un "hueco" (slot) del panel.
 * slot = plataforma + QL_PLAT_COUNT * cuenta (cuenta 0 = la principal).
 * Las funciones y avisos de abajo que llevan "plat" reciben el slot. */
#define QL_MAX_ACCOUNTS 4
#define QL_SLOT(plat, acc) ((plat) + QL_PLAT_COUNT * (acc))
#define QL_SLOT_PLAT(slot) ((slot) % QL_PLAT_COUNT)
#define QL_SLOT_ACC(slot) ((slot) / QL_PLAT_COUNT)
#define QL_SLOT_COUNT (QL_PLAT_COUNT * QL_MAX_ACCOUNTS)

/* cuenta de cada plataforma */
enum ql_account {
	QL_ACCOUNT_OFF = 0,     /* sin conectar */
	QL_ACCOUNT_WAITING = 1, /* esperando el codigo (Twitch, YouTube) o el navegador (Kick) */
	QL_ACCOUNT_ON = 2,      /* conectada */
	QL_ACCOUNT_BUSY = 3,    /* conectando / comprobando */
};

/* consejo bajo el semaforo (Retransmision mejorada de Twitch) */
enum ql_tip {
	QL_TIP_NONE = 0,    /* no se muestra */
	QL_TIP_OFFER = 1,   /* texto + botones "Activar" y "No mostrar mas" */
	QL_TIP_INFO = 2,    /* solo texto (p. ej. "reinicia OBS para aplicarlo") */
	QL_TIP_ACTIVATE = 1,
	QL_TIP_HIDE = 2,
};

struct ql_dock_settings {
	char channel[64]; /* canal de Twitch (vacio = el de la cuenta conectada) */
	int auto_restart; /* reiniciar el directo si no hay calidades */
	int max_restarts; /* reinicios como maximo (1-10) */
	int wait_seconds; /* segundos tras empezar el directo antes de mirar */
	int vod_delete;   /* borrar el directo guardado en Twitch si ha durado poco */
	int vod_minutes;  /* ...menos de estos minutos (1-600) */
	int hide_enhanced; /* no ofrecer la Retransmision mejorada */
};

/* informacion del directo, como la da y la recibe cada plataforma */
struct ql_stream_info {
	char title[512];
	char category[256];
	char category_id[32];
	char tags[640];     /* separadas por comas */
	char language[16];  /* "es", "en", "other"... */
	int branded;        /* contenido de marca */
	char labels[256];   /* clasificacion del contenido activada: ids separados por comas */
	int live;           /* en directo ahora */
	int viewers;        /* espectadores (si live) */
	char started_at[32]; /* hora de inicio ISO 8601 (si live) */
	int kids;           /* YouTube: hecho para ninos */
	int no_target;      /* YouTube: no hay directo activo ni programado */
};

struct ql_dock_callbacks {
	/* textos traducidos ("Panel.Titulo" -> "Título") */
	const char *(*text)(const char *key);
	/* semaforo */
	void (*check_now)(void *data);
	void (*restart_now)(void *data);
	void (*cancel_restart)(void *data);
	void (*settings_changed)(void *data, const struct ql_dock_settings *s);
	/* cuenta e informacion del directo (plat: enum ql_platform) */
	void (*account_connect)(void *data, int plat);
	void (*account_cancel)(void *data, int plat);
	void (*account_disconnect)(void *data, int plat);
	void (*info_reload)(void *data, int plat);
	void (*info_save)(void *data, int plat, const struct ql_stream_info *info);
	void (*category_search)(void *data, int plat, const char *query);
	/* miniatura del directo (solo YouTube): ruta de la imagen en UTF-8 */
	void (*thumbnail_set)(void *data, int plat, const char *path);
	/* consejo de la Retransmision mejorada: QL_TIP_ACTIVATE / QL_TIP_HIDE */
	void (*tip_action)(void *data, int action);
	void *data;
};

/* Crea el panel (desde el hilo de la interfaz) y devuelve el QWidget* para
 * obs_frontend_add_dock_by_id. footer: "Qualitron 1.0.0 by DarthPoti". */
QL_UI_API void *ql_dock_create(int abi, const char *footer, const struct ql_dock_settings *initial,
			       const struct ql_dock_callbacks *cb);
typedef void *(*ql_dock_create_fn)(int abi, const char *footer, const struct ql_dock_settings *initial,
				   const struct ql_dock_callbacks *cb);

/* Las siguientes se pueden llamar desde cualquier hilo (copian los datos). */

/* Semaforo. can_restart: boton "Reiniciar directo"; restart_pending: boton
 * "Cancelar reinicio". */
QL_UI_API void ql_dock_update(int abi, int light, const char *title, const char *detail, int can_restart,
			      int restart_pending);
typedef void (*ql_dock_update_fn)(int abi, int light, const char *title, const char *detail, int can_restart,
				  int restart_pending);

/* Cuenta. code/url solo con QL_ACCOUNT_WAITING; message: texto de ayuda o
 * error (puede ser NULL). */
QL_UI_API void ql_dock_set_account(int abi, int plat, int state, const char *login, const char *code, const char *url,
				   const char *message);
typedef void (*ql_dock_set_account_fn)(int abi, int plat, int state, const char *login, const char *code, const char *url,
				       const char *message);

/* Rellena el formulario con lo que hay en la plataforma. */
QL_UI_API void ql_dock_set_info(int abi, int plat, const struct ql_stream_info *info);
typedef void (*ql_dock_set_info_fn)(int abi, int plat, const struct ql_stream_info *info);

/* Resultado de buscar categorias: nombres e ids separados por '\n'. */
QL_UI_API void ql_dock_set_categories(int abi, int plat, const char *query, const char *names, const char *ids);
typedef void (*ql_dock_set_categories_fn)(int abi, int plat, const char *query, const char *names, const char *ids);

/* Mensaje bajo el formulario ("Guardado", errores...). error: en rojo. */
QL_UI_API void ql_dock_set_message(int abi, int plat, const char *message, int error);
typedef void (*ql_dock_set_message_fn)(int abi, int plat, const char *message, int error);

/* Muestra el panel si esta oculto (primera instalacion). Hilo de la interfaz. */
QL_UI_API void ql_dock_set_tip(int abi, int kind, const char *text);
typedef void (*ql_dock_set_tip_fn)(int abi, int kind, const char *text);

QL_UI_API void ql_dock_reveal(int abi);
typedef void (*ql_dock_reveal_fn)(int abi);

/* Anade una entrada a Herramientas > CodePoti > <plugin> (submenu comun de
 * los plugins de DarthPoti: QMenu "CodePotiMenu" dentro de "menuTools"). main_window: el de
 * obs_frontend_get_main_window(). Hilo de la interfaz. Devuelve 0 si no
 * se ha podido (entonces se usa obs_frontend_add_tools_menu_item).
 * Submenu "CodePoti.<plugin>", como en Movetron y Clipatron. */
QL_UI_API int ql_menu_add(int abi, void *main_window, const char *plugin, const char *label, void (*cb)(void *),
			  void *data);
typedef int (*ql_menu_add_fn)(int abi, void *main_window, const char *plugin, const char *label, void (*cb)(void *),
			      void *data);

/* Quita las entradas de Qualitron (y CodePoti si queda vacio). Al cerrar OBS. */
QL_UI_API void ql_menu_remove_all(int abi);
typedef void (*ql_menu_remove_all_fn)(int abi);

#ifdef __cplusplus
}
#endif
