/* Qualitron by DarthPoti - cuenta de Kick
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

struct ql_plat;
void ql_kick_init(void);
void ql_kick_shutdown(void);
/* cuenta acc (0 = principal, hasta QL_MAX_ACCOUNTS-1) */
struct ql_plat *ql_kick(int acc);
