/* Qualitron by DarthPoti - cuenta de YouTube
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

struct ql_plat;
void ql_youtube_init(void);
void ql_youtube_shutdown(void);
/* cuenta acc (0 = principal, hasta QL_MAX_ACCOUNTS-1) */
struct ql_plat *ql_youtube(int acc);
