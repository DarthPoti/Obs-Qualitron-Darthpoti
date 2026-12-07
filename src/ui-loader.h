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
	ql_guide_qt_show_fn guide_show;
};

/* Devuelve las funciones disponibles (las que falten valen NULL). En
 * Windows carga qualitron-ui.dll la primera vez. */
const struct ql_ui *ql_ui_get(void);
