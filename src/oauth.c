/*
 * Qualitron by DarthPoti - piezas para iniciar sesion con el navegador (Kick)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Kick usa el flujo OAuth con PKCE: se abre su pagina en el navegador del
 * sistema y, al aceptar, Kick manda al navegador a http://localhost:51735/kick
 * con un codigo. Aqui se escucha SOLO en este equipo (127.0.0.1 y ::1) el
 * tiempo justo para recoger ese codigo.
 */
#include <obs-module.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include "oauth.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
typedef SOCKET sock_t;
#define BAD_SOCK INVALID_SOCKET
#define close_sock closesocket
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
typedef int sock_t;
#define BAD_SOCK (-1)
#define close_sock close
#endif

/* ---------- SHA-256 (FIPS 180-4) ---------- */

static const uint32_t K[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void block(uint32_t h[8], const uint8_t *b)
{
	uint32_t w[64];
	for (int i = 0; i < 16; i++)
		w[i] = (uint32_t)b[i * 4] << 24 | (uint32_t)b[i * 4 + 1] << 16 | (uint32_t)b[i * 4 + 2] << 8 |
		       b[i * 4 + 3];
	for (int i = 16; i < 64; i++) {
		uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
		uint32_t s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
		w[i] = w[i - 16] + s0 + w[i - 7] + s1;
	}
	uint32_t a = h[0], bb = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
	for (int i = 0; i < 64; i++) {
		uint32_t S1 = ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25);
		uint32_t ch = (e & f) ^ (~e & g);
		uint32_t t1 = hh + S1 + ch + K[i] + w[i];
		uint32_t S0 = ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22);
		uint32_t mj = (a & bb) ^ (a & c) ^ (bb & c);
		uint32_t t2 = S0 + mj;
		hh = g;
		g = f;
		f = e;
		e = d + t1;
		d = c;
		c = bb;
		bb = a;
		a = t1 + t2;
	}
	h[0] += a;
	h[1] += bb;
	h[2] += c;
	h[3] += d;
	h[4] += e;
	h[5] += f;
	h[6] += g;
	h[7] += hh;
}

void ql_sha256(const void *data, size_t len, uint8_t out[32])
{
	uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
			 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
	const uint8_t *p = data;
	size_t left = len;
	while (left >= 64) {
		block(h, p);
		p += 64;
		left -= 64;
	}
	uint8_t last[128] = {0};
	memcpy(last, p, left);
	last[left] = 0x80;
	size_t n = left < 56 ? 64 : 128;
	uint64_t bits = (uint64_t)len * 8;
	for (int i = 0; i < 8; i++)
		last[n - 1 - i] = (uint8_t)(bits >> (8 * i));
	block(h, last);
	if (n == 128)
		block(h, last + 64);
	for (int i = 0; i < 8; i++) {
		out[i * 4] = (uint8_t)(h[i] >> 24);
		out[i * 4 + 1] = (uint8_t)(h[i] >> 16);
		out[i * 4 + 2] = (uint8_t)(h[i] >> 8);
		out[i * 4 + 3] = (uint8_t)h[i];
	}
}

void ql_base64url(const uint8_t *in, size_t len, char *out, size_t size)
{
	static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
	size_t o = 0;
	for (size_t i = 0; i < len; i += 3) {
		uint32_t v = (uint32_t)in[i] << 16;
		if (i + 1 < len)
			v |= (uint32_t)in[i + 1] << 8;
		if (i + 2 < len)
			v |= in[i + 2];
		int chars = i + 2 < len ? 4 : i + 1 < len ? 3 : 2;
		for (int k = 0; k < chars && o + 1 < size; k++)
			out[o++] = T[(v >> (18 - 6 * k)) & 63];
	}
	out[o] = 0;
}

void ql_random_text(char *out, size_t len)
{
	static const char A[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~";
	uint8_t buf[128];
	if (len > sizeof(buf))
		len = sizeof(buf);
	bool ok = false;
#ifdef _WIN32
	ok = BCryptGenRandom(NULL, buf, (ULONG)len, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#else
	int fd = open("/dev/urandom", O_RDONLY);
	if (fd >= 0) {
		ok = read(fd, buf, len) == (ssize_t)len;
		close(fd);
	}
#endif
	if (!ok) {
		srand((unsigned)os_gettime_ns());
		for (size_t i = 0; i < len; i++)
			buf[i] = (uint8_t)rand();
	}
	for (size_t i = 0; i < len; i++)
		out[i] = A[buf[i] % 66];
	out[len] = 0;
}

/* ---------- esperar la vuelta del navegador ---------- */

static sock_t listen_on(int family, int port)
{
	sock_t s = socket(family, SOCK_STREAM, 0);
	if (s == BAD_SOCK)
		return BAD_SOCK;
	int one = 1;
#ifndef _WIN32
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof(one));
#endif
	int rc;
	if (family == AF_INET) {
		struct sockaddr_in a;
		memset(&a, 0, sizeof(a));
		a.sin_family = AF_INET;
		a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		a.sin_port = htons((unsigned short)port);
		rc = bind(s, (struct sockaddr *)&a, sizeof(a));
	} else {
		struct sockaddr_in6 a;
		memset(&a, 0, sizeof(a));
		a.sin6_family = AF_INET6;
		a.sin6_addr = in6addr_loopback;
		a.sin6_port = htons((unsigned short)port);
		setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, (const char *)&one, sizeof(one));
		rc = bind(s, (struct sockaddr *)&a, sizeof(a));
	}
	if (rc != 0 || listen(s, 4) != 0) {
		close_sock(s);
		return BAD_SOCK;
	}
	return s;
}

static void reply(sock_t c, const char *status, const char *html)
{
	struct dstr r = {0};
	dstr_printf(&r,
		    "HTTP/1.1 %s\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %lu\r\n"
		    "Cache-Control: no-store\r\nConnection: close\r\n\r\n%s",
		    status, (unsigned long)strlen(html), html);
	send(c, r.array, (int)r.len, 0);
	dstr_free(&r);
}

char *ql_oauth_wait_redirect(int port, const char *path, int timeout_s, volatile bool *cancel,
			     volatile bool *stop, const char *page_html, int *busy)
{
#ifdef _WIN32
	WSADATA wsa;
	WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
	*busy = 0;
	sock_t s4 = listen_on(AF_INET, port);
	sock_t s6 = listen_on(AF_INET6, port);
	if (s4 == BAD_SOCK && s6 == BAD_SOCK) {
		*busy = 1;
		return NULL;
	}
	char *result = NULL;
	uint64_t end = os_gettime_ns() + (uint64_t)timeout_s * 1000000000ULL;
	size_t plen = strlen(path);
	while (!result && os_gettime_ns() < end && !*cancel && !*stop) {
		fd_set set;
		FD_ZERO(&set);
		sock_t maxs = 0;
		if (s4 != BAD_SOCK) {
			FD_SET(s4, &set);
			maxs = s4;
		}
		if (s6 != BAD_SOCK) {
			FD_SET(s6, &set);
			if (s6 > maxs)
				maxs = s6;
		}
		struct timeval tv = {0, 500000};
		if (select((int)maxs + 1, &set, NULL, NULL, &tv) <= 0)
			continue;
		sock_t lst = (s4 != BAD_SOCK && FD_ISSET(s4, &set)) ? s4 : s6;
		sock_t c = accept(lst, NULL, NULL);
		if (c == BAD_SOCK)
			continue;
#ifdef _WIN32
		DWORD to = 3000;
		setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char *)&to, sizeof(to));
#else
		struct timeval to = {3, 0};
		setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &to, sizeof(to));
#endif
		char req[4096];
		int got = 0;
		while (got < (int)sizeof(req) - 1) {
			int n = recv(c, req + got, (int)sizeof(req) - 1 - got, 0);
			if (n <= 0)
				break;
			got += n;
			req[got] = 0;
			if (strstr(req, "\r\n\r\n"))
				break;
		}
		req[got] = 0;
		/* "GET /kick?code=...&state=... HTTP/1.1" */
		if (strncmp(req, "GET ", 4) == 0 && strncmp(req + 4, path, plen) == 0 &&
		    (req[4 + plen] == '?' || req[4 + plen] == ' ')) {
			const char *q = req + 4 + plen;
			const char *sp = strchr(q, ' ');
			struct dstr query = {0};
			if (*q == '?' && sp)
				dstr_ncopy(&query, q + 1, (size_t)(sp - q - 1));
			else
				dstr_copy(&query, "");
			reply(c, "200 OK", page_html);
			result = bstrdup(query.array);
			dstr_free(&query);
		} else {
			reply(c, "404 Not Found", "<!DOCTYPE html><meta charset=utf-8><title>Qualitron</title>");
		}
		close_sock(c);
	}
	if (s4 != BAD_SOCK)
		close_sock(s4);
	if (s6 != BAD_SOCK)
		close_sock(s6);
	return result;
}
