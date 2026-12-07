/* Qualitron by DarthPoti - actualizador integrado
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
/* Compara versiones "1.2.3" (acepta "v" delante). <0, 0, >0 */
int qualitron_version_compare(const char *a, const char *b);
bool qualitron_is_prerelease(const char *v);
void qualitron_updater_init(void);
void qualitron_updater_shutdown(void);
