/* Qualitron by DarthPoti - acceso a la parte Qt (panel y guia)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "ui-qt.h"
#include "guide-qt.h"

struct ql_ui {
	ql_dock_create_fn dock_create;
	ql_dock_update_fn dock_update;
	ql_dock_reveal_fn dock_reveal;
	ql_dock_set_account_fn dock_set_account;
	ql_dock_set_info_fn dock_set_info;
	ql_dock_set_categories_fn dock_set_categories;
	ql_dock_set_message_fn dock_set_message;
	ql_dock_set_tip_fn dock_set_tip;
	ql_guide_qt_show_fn guide_show;
	ql_menu_add_fn menu_add;
	ql_menu_remove_all_fn menu_remove_all;
};

/* Devuelve las funciones disponibles (las que falten valen NULL). En
 * Windows carga qualitron-ui.dll la primera vez. */
const struct ql_ui *ql_ui_get(void);
