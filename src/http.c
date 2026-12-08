/*
 * Qualitron by DarthPoti - peticiones https sencillas (Twitch)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Windows: WinHTTP (viene con el sistema). macOS y Linux: libcurl.
 */
#include <obs-module.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <string.h>
#include "http.h"

#define MAX_RESPONSE (4 * 1024 * 1024)

char *ql_url_encode(const char *s)
{
	struct dstr o = {0};
	dstr_reserve(&o, strlen(s ? s : "") * 3 + 1);
	dstr_copy(&o, "");
	for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
		if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') ||
		    *p == '-' || *p == '_' || *p == '.' || *p == '~') {
			char c[2] = {(char)*p, 0};
			dstr_cat(&o, c);
		} else {
			dstr_catf(&o, "%%%02X", *p);
		}
	}
	return o.array;
}

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>

char *ql_http_bin(const char *method, const char *url, const char *headers, const void *body, size_t body_len,
		  long *status)
{
	URL_COMPONENTS uc;
	wchar_t host[256], path[4096];
	wchar_t *wurl = NULL, *wmethod = NULL, *wheaders = NULL;
	HINTERNET ses = NULL, con = NULL, req = NULL;
	char *buf = NULL;
	size_t len = 0, cap = 0;
	DWORD st = 0, sz = sizeof(st);
	bool ok = false;

	*status = 0;
	os_utf8_to_wcs_ptr(url, 0, &wurl);
	os_utf8_to_wcs_ptr(method, 0, &wmethod);
	if (headers && *headers)
		os_utf8_to_wcs_ptr(headers, 0, &wheaders);
	memset(&uc, 0, sizeof(uc));
	uc.dwStructSize = sizeof(uc);
	uc.lpszHostName = host;
	uc.dwHostNameLength = 256;
	uc.lpszUrlPath = path;
	uc.dwUrlPathLength = 4096;
	uc.dwExtraInfoLength = (DWORD)-1;
	if (!wurl || !WinHttpCrackUrl(wurl, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS)
		goto fin;
	/* la consulta (?a=b) va pegada a la ruta */
	if (uc.lpszExtraInfo && uc.dwExtraInfoLength)
		wcsncat(path, uc.lpszExtraInfo, 4095 - wcslen(path));

	ses = WinHttpOpen(L"Qualitron", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
			  WINHTTP_NO_PROXY_BYPASS, 0);
	if (!ses)
		goto fin;
	WinHttpSetTimeouts(ses, 10000, 10000, body_len > 65536 ? 60000 : 15000, body_len > 65536 ? 60000 : 20000);
	con = WinHttpConnect(ses, host, uc.nPort, 0);
	if (!con)
		goto fin;
	req = WinHttpOpenRequest(con, wmethod, path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
				 WINHTTP_FLAG_SECURE);
	if (!req)
		goto fin;
	DWORD blen = body ? (DWORD)body_len : 0;
	if (!WinHttpSendRequest(req, wheaders ? wheaders : WINHTTP_NO_ADDITIONAL_HEADERS, wheaders ? (DWORD)-1 : 0,
				blen ? (LPVOID)body : WINHTTP_NO_REQUEST_DATA, blen, blen, 0) ||
	    !WinHttpReceiveResponse(req, NULL))
		goto fin;
	WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
			    &st, &sz, WINHTTP_NO_HEADER_INDEX);
	for (;;) {
		DWORD avail = 0, got = 0;
		if (!WinHttpQueryDataAvailable(req, &avail))
			goto fin;
		if (!avail)
			break;
		if (len + avail + 1 > cap) {
			cap = (len + avail + 1) * 2;
			if (cap > MAX_RESPONSE)
				goto fin;
			buf = brealloc(buf, cap);
		}
		if (!WinHttpReadData(req, buf + len, avail, &got))
			goto fin;
		len += got;
	}
	if (!buf)
		buf = bzalloc(1);
	buf[len] = 0;
	ok = true;
	*status = (long)st;
fin:
	if (req)
		WinHttpCloseHandle(req);
	if (con)
		WinHttpCloseHandle(con);
	if (ses)
		WinHttpCloseHandle(ses);
	bfree(wurl);
	bfree(wmethod);
	bfree(wheaders);
	if (!ok) {
		bfree(buf);
		return NULL;
	}
	return buf;
}

#else
#include <curl/curl.h>

struct membuf {
	char *data;
	size_t len;
};

static size_t on_data(void *ptr, size_t size, size_t n, void *user)
{
	struct membuf *m = user;
	size_t add = size * n;
	if (m->len + add > MAX_RESPONSE)
		return 0;
	m->data = brealloc(m->data, m->len + add + 1);
	memcpy(m->data + m->len, ptr, add);
	m->len += add;
	m->data[m->len] = 0;
	return add;
}

char *ql_http_bin(const char *method, const char *url, const char *headers, const void *body, size_t body_len,
		  long *status)
{
	struct membuf m = {0};
	struct curl_slist *hl = NULL;
	*status = 0;
	CURL *c = curl_easy_init();
	if (!c)
		return NULL;
	if (headers) {
		const char *p = headers;
		while (*p) {
			const char *e = strstr(p, "\r\n");
			size_t n = e ? (size_t)(e - p) : strlen(p);
			if (n) {
				char *line = bstrdup_n(p, n);
				hl = curl_slist_append(hl, line);
				bfree(line);
			}
			p = e ? e + 2 : p + n;
		}
	}
	curl_easy_setopt(c, CURLOPT_URL, url);
	curl_easy_setopt(c, CURLOPT_USERAGENT, "Qualitron");
	curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, method);
	curl_easy_setopt(c, CURLOPT_TIMEOUT, body_len > 65536 ? 60L : 20L);
	curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data);
	curl_easy_setopt(c, CURLOPT_WRITEDATA, &m);
	if (hl)
		curl_easy_setopt(c, CURLOPT_HTTPHEADER, hl);
	if (body) {
		curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)body_len);
		curl_easy_setopt(c, CURLOPT_POSTFIELDS, body);
	}
	CURLcode r = curl_easy_perform(c);
	curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, status);
	curl_easy_cleanup(c);
	curl_slist_free_all(hl);
	if (r != CURLE_OK) {
		*status = 0;
		bfree(m.data);
		return NULL;
	}
	if (!m.data)
		m.data = bzalloc(1);
	return m.data;
}
#endif

char *ql_http(const char *method, const char *url, const char *headers, const char *body, long *status)
{
	return ql_http_bin(method, url, headers, body, body ? strlen(body) : 0, status);
}
