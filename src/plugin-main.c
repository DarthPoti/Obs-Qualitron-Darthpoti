/*
 * Qualitron by DarthPoti - semaforo de calidades de Twitch para OBS: al
 * empezar el directo comprueba si los espectadores pueden elegir calidad.
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef _WIN32
#define _GNU_SOURCE /* dladdr, RTLD_NODELETE */
#endif
#include <obs-module.h>
#include "version.h"
#include "updater.h"
#include "guide.h"
#include "qualitron.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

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

/* Fijar el plugin en memoria: si OBS lo descargara antes de que acaben sus
 * hilos o el menu, OBS se cerraria de golpe. */
static void pin_module(void)
{
#ifdef _WIN32
	HMODULE h = NULL;
	if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
				(LPCWSTR)(void *)pin_module, &h))
		blog(LOG_WARNING, "[Qualitron] no se pudo fijar el modulo en memoria");
#else
	Dl_info info;
	if (dladdr((void *)pin_module, &info) && info.dli_fname) {
		if (!dlopen(info.dli_fname, RTLD_NOW | RTLD_NODELETE))
			blog(LOG_WARNING, "[Qualitron] no se pudo fijar el modulo en memoria");
	}
#endif
}

bool obs_module_load(void)
{
	pin_module();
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
