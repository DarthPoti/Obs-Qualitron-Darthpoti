/*
 * Qualitron by DarthPoti - lectura de la lista de calidades
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "qualities.h"
#include <string.h>
#include <stdio.h>
#include <ctype.h>

static int ieq_prefix(const char *s, size_t len, const char *word)
{
	size_t wl = strlen(word);
	if (len < wl)
		return 0;
	for (size_t i = 0; i < wl; i++)
		if (tolower((unsigned char)s[i]) != word[i])
			return 0;
	return 1;
}

int ql_count_qualities(const char *list, char *summary, size_t summary_size, const char *source_word)
{
	int count = 0;
	size_t used = 0;
	if (summary && summary_size)
		summary[0] = 0;
	for (const char *p = list; p && *p;) {
		const char *end = strchr(p, ';');
		size_t len = end ? (size_t)(end - p) : strlen(p);
		const char *bar = memchr(p, '|', len);
		size_t nlen = bar ? (size_t)(bar - p) : len;
		const char *origin = bar ? bar + 1 : "";
		size_t olen = bar ? len - nlen - 1 : 0;

		/* fuera: vacio, "auto" y "audio only" */
		while (nlen && isspace((unsigned char)p[nlen - 1]))
			nlen--;
		int skip = nlen == 0 || ieq_prefix(p, nlen, "auto") || ieq_prefix(p, nlen, "audio");
		if (!skip) {
			count++;
			if (summary && summary_size) {
				/* nombre sin el "(source)" que pone Twitch */
				size_t shown = nlen;
				const char *paren = memchr(p, '(', nlen);
				if (paren)
					shown = (size_t)(paren - p);
				while (shown && isspace((unsigned char)p[shown - 1]))
					shown--;
				int is_source = (olen == 6 && strncmp(origin, "source", 6) == 0) || paren != NULL;
				int n = snprintf(summary + used, summary_size - used, "%s%.*s%s%s%s",
						 used ? " · " : "", (int)shown, p, is_source ? " (" : "",
						 is_source ? source_word : "", is_source ? ")" : "");
				if (n > 0)
					used = used + (size_t)n < summary_size ? used + (size_t)n : summary_size - 1;
			}
		}
		p = end ? end + 1 : NULL;
	}
	return count;
}
