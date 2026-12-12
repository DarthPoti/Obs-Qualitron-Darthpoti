/*
 * Qualitron by DarthPoti - acceso a la parte Qt (panel y guia)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * En Windows el panel y la guia van en qualitron-ui.dll (compilada con
 * MSVC como el Qt de OBS); el plugin se compila con MinGW y solo la llama
 * en C. En macOS y Linux van dentro del propio plugin.
 */
#include <obs-module.h>
#include <util/platform.h>
#include "ui-loader.h"

static struct ql_ui ui;
static bool tried = false;

#ifdef _WIN32
#include <windows.h>
static void load(void)
{
	char *rel = obs_module_file("qualitron-ui.dll");
	/* obs_module_file puede dar una ruta relativa con '/': LoadLibraryExW
	 * con LOAD_WITH_ALTERED_SEARCH_PATH necesita la ruta absoluta con '\\' */
	char *path = rel ? os_get_abs_path_ptr(rel) : NULL;
	if (path) {
		for (char *c = path; *c; c++)
			if (*c == '/')
				*c = '\\';
		wchar_t *w = NULL;
		os_utf8_to_wcs_ptr(path, 0, &w);
		HMODULE h = w ? LoadLibraryExW(w, NULL, LOAD_WITH_ALTERED_SEARCH_PATH) : NULL;
		bfree(w);
		if (h) {
			ui.dock_create = (ql_dock_create_fn)(void *)GetProcAddress(h, "ql_dock_create");
			ui.dock_update = (ql_dock_update_fn)(void *)GetProcAddress(h, "ql_dock_update");
			ui.dock_reveal = (ql_dock_reveal_fn)(void *)GetProcAddress(h, "ql_dock_reveal");
			ui.dock_set_account = (ql_dock_set_account_fn)(void *)GetProcAddress(h, "ql_dock_set_account");
			ui.dock_set_info = (ql_dock_set_info_fn)(void *)GetProcAddress(h, "ql_dock_set_info");
			ui.dock_set_categories =
				(ql_dock_set_categories_fn)(void *)GetProcAddress(h, "ql_dock_set_categories");
			ui.dock_set_message = (ql_dock_set_message_fn)(void *)GetProcAddress(h, "ql_dock_set_message");
			ui.dock_set_tip = (ql_dock_set_tip_fn)(void *)GetProcAddress(h, "ql_dock_set_tip");
			ui.guide_show = (ql_guide_qt_show_fn)(void *)GetProcAddress(h, "ql_guide_qt_show");
			ui.menu_add = (ql_menu_add_fn)(void *)GetProcAddress(h, "ql_menu_add");
			ui.menu_remove_all = (ql_menu_remove_all_fn)(void *)GetProcAddress(h, "ql_menu_remove_all");
		} else {
			blog(LOG_WARNING, "[Qualitron] no se pudo cargar %s (error %lu)", path,
			     (unsigned long)GetLastError());
		}
	}
	bfree(path);
	bfree(rel);
}
#elif defined(QL_NO_QT)
static void load(void) {}
#else
static void load(void)
{
	ui.dock_create = ql_dock_create;
	ui.dock_update = ql_dock_update;
	ui.dock_reveal = ql_dock_reveal;
	ui.dock_set_account = ql_dock_set_account;
	ui.dock_set_info = ql_dock_set_info;
	ui.dock_set_categories = ql_dock_set_categories;
	ui.dock_set_message = ql_dock_set_message;
	ui.dock_set_tip = ql_dock_set_tip;
	ui.guide_show = ql_guide_qt_show;
	ui.menu_add = ql_menu_add;
	ui.menu_remove_all = ql_menu_remove_all;
}
#endif

const struct ql_ui *ql_ui_get(void)
{
	if (!tried) {
		tried = true;
		load();
	}
	return &ui;
}
