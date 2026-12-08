/*
 * Qualitron by DarthPoti - entradas del menu Herramientas > CodePoti > Qualitron
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Todos los plugins de DarthPoti comparten el submenu "CodePoti" de
 * Herramientas (objectName "CodePotiMenu") y dentro cada uno tiene el suyo
 * ("CodePoti.Qualitron"). Si no se puede (sin Qt), van sueltas en Herramientas.
 */
#include <obs-module.h>
#include <obs-frontend-api.h>
#include "menu.h"
#include "ui-loader.h"

void ql_menu_item(const char *short_key, const char *long_key, obs_frontend_cb cb, void *data)
{
	const struct ql_ui *ui = ql_ui_get();
	void *main = obs_frontend_get_main_window();
	if (ui->menu_add && main &&
	    ui->menu_add(QL_UI_ABI, main, "Qualitron", obs_module_text(short_key), cb, data))
		return;
	obs_frontend_add_tools_menu_item(obs_module_text(long_key), cb, data);
}

void ql_menu_cleanup(void)
{
	const struct ql_ui *ui = ql_ui_get();
	if (ui->menu_remove_all)
		ui->menu_remove_all(QL_UI_ABI);
}
