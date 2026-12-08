/* Qualitron by DarthPoti - version (la compilacion puede fijarla con -D)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#ifndef QUALITRON_VERSION
#define QUALITRON_VERSION "2.0.0"
#endif
#define QUALITRON_REPO "DarthPoti/Obs-Qualitron-DarthPoti"
/* aplicacion de Twitch de Qualitron (cliente publico: no es un secreto) */
#ifndef QUALITRON_TWITCH_CLIENT_ID
#define QUALITRON_TWITCH_CLIENT_ID "dw3jccesqc8rd5jo4e417lvc4r4tzt"
#endif
/* aplicaciones de Kick y de Google (YouTube): el ID no es secreto. La clave
 * secreta NO esta en el codigo: la mete la compilacion (GitHub Secrets) en
 * build/.../gen/qualitron-secretos.h; se puede poner otra en ajustes.json. */
#ifndef QUALITRON_KICK_CLIENT_ID
#define QUALITRON_KICK_CLIENT_ID "01M99M7JADH0N7W6Q1RFY5C5SV"
#endif
#ifndef QUALITRON_YOUTUBE_CLIENT_ID
#define QUALITRON_YOUTUBE_CLIENT_ID "503725087607-r6nn5as3r45tr6uigki0sgho4ppp4p8h.apps.googleusercontent.com"
#endif
