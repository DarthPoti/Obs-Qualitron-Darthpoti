/*
 * Qualitron by DarthPoti - semaforo de calidades de Twitch para OBS: al
 * empezar el directo comprueba si los espectadores pueden elegir calidad.
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <obs-module.h>
#include "version.h"
#include "updater.h"
#include "guide.h"
#include "qualitron.h"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("qualitron", "es-ES")
OBS_MODULE_AUTHOR("DarthPoti")

const char *obs_module_name(void)
{
	return "Qualitron";
}

const char *obs_module_description(void)
{
	return "Qualitron by DarthPoti: semáforo que avisa si tu directo de Twitch tiene calidades";
}

bool obs_module_load(void)
{
	blog(LOG_INFO, "[Qualitron] by DarthPoti, version %s cargado", QUALITRON_VERSION);
	return true;
}

void obs_module_post_load(void)
{
	qualitron_init();
	qualitron_guide_init();
	qualitron_updater_init();
}

void obs_module_unload(void)
{
	qualitron_guide_shutdown();
	qualitron_updater_shutdown();
	qualitron_shutdown();
}
