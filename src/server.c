/*
 * Qualitron by DarthPoti - servidor web local (solo 127.0.0.1 / ::1)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Un hilo que escucha solo en la propia maquina (nunca en la red) y entiende
 * dos peticiones:
 *   GET /comprobador.html  -> la pagina con el reproductor oficial de Twitch
 *   GET /resultado?...     -> lo que ha visto el reproductor
 */
#include "server.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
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
#include <errno.h>
typedef int sock_t;
#define BAD_SOCK (-1)
#define close_sock close
#endif

static sock_t srv4 = BAD_SOCK, srv6 = BAD_SOCK;
static pthread_t srv_thread;
static volatile int srv_running = 0;
static char *srv_html = NULL;
static ql_server_result_cb srv_cb = NULL;
static void *srv_data = NULL;

static int hexval(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

int ql_query_get(const char *query, const char *key, char *out, size_t outsz)
{
	size_t klen = strlen(key);
	const char *p = query;
	if (!outsz)
		return 0;
	out[0] = 0;
	while (p && *p) {
		const char *end = strchr(p, '&');
		size_t len = end ? (size_t)(end - p) : strlen(p);
		if (len > klen && strncmp(p, key, klen) == 0 && p[klen] == '=') {
			size_t o = 0;
			for (size_t i = klen + 1; i < len && o + 1 < outsz; i++) {
				char c = p[i];
				if (c == '+') {
					c = ' ';
				} else if (c == '%' && i + 2 < len && hexval(p[i + 1]) >= 0 &&
					   hexval(p[i + 2]) >= 0) {
					c = (char)(hexval(p[i + 1]) * 16 + hexval(p[i + 2]));
					i += 2;
				}
				out[o++] = c;
			}
			out[o] = 0;
			return 1;
		}
		p = end ? end + 1 : NULL;
	}
	return 0;
}

static void send_all(sock_t s, const char *buf, size_t len)
{
	while (len > 0) {
#ifdef MSG_NOSIGNAL
		int n = send(s, buf, (int)len, MSG_NOSIGNAL);
#else
		int n = send(s, buf, (int)len, 0);
#endif
		if (n <= 0)
			return;
		buf += n;
		len -= (size_t)n;
	}
}

static void reply(sock_t s, const char *status, const char *type, const char *body)
{
	char head[512];
	size_t blen = body ? strlen(body) : 0;
	int n = snprintf(head, sizeof(head),
			 "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
			 "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
			 status, type, blen);
	send_all(s, head, (size_t)n);
	if (blen)
		send_all(s, body, blen);
}

static void handle(sock_t c)
{
	char req[8192];
	size_t got = 0;
	/* se lee la peticion ENTERA (hasta la linea en blanco): si se cierra con
	 * datos sin leer, algunos sistemas (macOS) cortan la conexion con un RST
	 * y el navegador pierde la respuesta */
	while (got < sizeof(req) - 1) {
		int n = recv(c, req + got, (int)(sizeof(req) - 1 - got), 0);
		if (n <= 0)
			break;
		got += (size_t)n;
		req[got] = 0;
		if (strstr(req, "\r\n\r\n"))
			break;
	}
	req[got] = 0;
	char *eol = strstr(req, "\r\n");
	if (!eol || strncmp(req, "GET ", 4) != 0) {
		reply(c, "400 Bad Request", "text/plain", "");
		return;
	}
	*eol = 0;
	char *target = req + 4;
	char *sp = strchr(target, ' ');
	if (sp)
		*sp = 0;
	char *q = strchr(target, '?');
	if (q)
		*q++ = 0;
	else
		q = target + strlen(target);

	if (strcmp(target, "/comprobador.html") == 0 && srv_html) {
		reply(c, "200 OK", "text/html; charset=utf-8", srv_html);
		if (srv_cb)
			free(srv_cb(target, q, srv_data));
	} else if (strcmp(target, "/orden") == 0) {
		/* la pagina pregunta si hay que comprobar algo */
		char *body = srv_cb ? srv_cb(target, q, srv_data) : NULL;
		if (body)
			reply(c, "200 OK", "text/plain; charset=utf-8", body);
		else
			reply(c, "204 No Content", "text/plain", "");
		free(body);
	} else if (strcmp(target, "/resultado") == 0 || strcmp(target, "/aviso") == 0) {
		reply(c, "204 No Content", "text/plain", "");
		if (srv_cb)
			free(srv_cb(target, q, srv_data));
	} else {
		reply(c, "404 Not Found", "text/plain", "");
	}
}

static void *server_loop(void *arg)
{
	(void)arg;
	while (srv_running) {
		fd_set rd;
		FD_ZERO(&rd);
		int maxfd = 0;
		if (srv4 != BAD_SOCK) {
			FD_SET(srv4, &rd);
			maxfd = (int)srv4;
		}
		if (srv6 != BAD_SOCK) {
			FD_SET(srv6, &rd);
			if ((int)srv6 > maxfd)
				maxfd = (int)srv6;
		}
		struct timeval tv = {0, 250000};
		int r = select(maxfd + 1, &rd, NULL, NULL, &tv);
		if (r <= 0)
			continue;
		sock_t ls[2] = {srv4, srv6};
		for (int i = 0; i < 2; i++) {
			if (ls[i] == BAD_SOCK || !FD_ISSET(ls[i], &rd))
				continue;
			sock_t c = accept(ls[i], NULL, NULL);
			if (c == BAD_SOCK)
				continue;
#ifdef _WIN32
			DWORD to = 3000;
			setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char *)&to, sizeof(to));
#else
			struct timeval cto = {3, 0};
			setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &cto, sizeof(cto));
#ifdef SO_NOSIGPIPE
			int one = 1; /* macOS: que un navegador que cuelga antes no tumbe OBS */
			setsockopt(c, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
#endif
			handle(c);
			/* cierre ordenado: avisar del fin y vaciar lo que quede */
#ifdef _WIN32
			shutdown(c, SD_SEND);
#else
			shutdown(c, SHUT_WR);
#endif
#ifdef _WIN32
			DWORD dto = 200;
			setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char *)&dto, sizeof(dto));
#else
			struct timeval dto = {0, 200000};
			setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &dto, sizeof(dto));
#endif
			char drain[512];
			for (int k = 0; k < 8 && recv(c, drain, (int)sizeof(drain), 0) > 0; k++)
				;
			close_sock(c);
		}
	}
	return NULL;
}

int ql_server_start(const char *html, ql_server_result_cb cb, void *data)
{
	if (srv_running)
		ql_server_stop();
#ifdef _WIN32
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
		return 0;
#endif
	srv4 = socket(AF_INET, SOCK_STREAM, 0);
	if (srv4 == BAD_SOCK)
		return 0;
	struct sockaddr_in a4;
	memset(&a4, 0, sizeof(a4));
	a4.sin_family = AF_INET;
	a4.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	a4.sin_port = 0;
	if (bind(srv4, (struct sockaddr *)&a4, sizeof(a4)) != 0 || listen(srv4, 8) != 0) {
		close_sock(srv4);
		srv4 = BAD_SOCK;
		return 0;
	}
	socklen_t alen = sizeof(a4);
	getsockname(srv4, (struct sockaddr *)&a4, &alen);
	int port = ntohs(a4.sin_port);

	/* "localhost" puede ir por IPv6: escuchar tambien en ::1 si se puede */
	srv6 = socket(AF_INET6, SOCK_STREAM, 0);
	if (srv6 != BAD_SOCK) {
		struct sockaddr_in6 a6;
		memset(&a6, 0, sizeof(a6));
		a6.sin6_family = AF_INET6;
		a6.sin6_addr = in6addr_loopback;
		a6.sin6_port = htons((unsigned short)port);
		int one = 1;
		setsockopt(srv6, IPPROTO_IPV6, IPV6_V6ONLY, (const char *)&one, sizeof(one));
		if (bind(srv6, (struct sockaddr *)&a6, sizeof(a6)) != 0 || listen(srv6, 8) != 0) {
			close_sock(srv6);
			srv6 = BAD_SOCK;
		}
	}

	free(srv_html);
	srv_html = html ? strdup(html) : NULL;
	srv_cb = cb;
	srv_data = data;
	srv_running = 1;
	if (pthread_create(&srv_thread, NULL, server_loop, NULL) != 0) {
		srv_running = 0;
		ql_server_stop();
		return 0;
	}
	return port;
}

void ql_server_stop(void)
{
	if (srv_running) {
		srv_running = 0;
		pthread_join(srv_thread, NULL);
	}
	if (srv4 != BAD_SOCK)
		close_sock(srv4);
	if (srv6 != BAD_SOCK)
		close_sock(srv6);
	srv4 = srv6 = BAD_SOCK;
	free(srv_html);
	srv_html = NULL;
	srv_cb = NULL;
}
