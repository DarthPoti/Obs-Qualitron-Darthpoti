/* Qualitron by DarthPoti - entradas del menu Herramientas > CodePoti > Qualitron
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <obs-frontend-api.h>

/* Anade una entrada al submenu comun de los plugins de DarthPoti
 * (Herramientas > CodePoti > Qualitron). short_key: texto corto ("Menu.Corto.Guia");
 * long_key: texto con "Qualitron:" delante, para Herramientas si no se puede
 * crear el submenu. */
void ql_menu_item(const char *short_key, const char *long_key, obs_frontend_cb cb, void *data);

/* quita las entradas al cerrar OBS (OBS_FRONTEND_EVENT_EXIT) */
void ql_menu_cleanup(void);
