#ifndef GDPI_PLAT_H
#define GDPI_PLAT_H

/*
 * The small Windows layer under the engine that Android and Windows share:
 * sockets, a monotonic clock and the local ports the engine keeps for itself.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "socks5.h"

/*
 * Every connection the engine opens itself starts from one of these local
 * ports, and WinDivert is told to leave them alone. Without that the engine
 * would catch its own traffic again and again. Windows gives apps ports from
 * 49152 up, so the two do not meet.
 */
#define OWN_PORT_FIRST 28000
#define OWN_PORT_LAST  33999

uint64_t plat_now_ms(void);
void plat_sleep_us(unsigned us);

/* Winsock needs a call before the first socket; safe to call more than once. */
bool plat_sockets_init(void);

bool sock_would_block(void);
/* A non-blocking socket that is not inherited, or -1. */
int sock_open(int family, int type);
/* The same, bound to a port of the engine's own range. */
int sock_open_own(int family, int type);
void sock_close(int fd);
/* Close with a reset, so the app sees a refused connection and not a clean end. */
void sock_abort(int fd);
void sock_nodelay(int fd);
void sock_keepalive(int fd);
/* 0 connected, 1 under way, -1 failed. */
int sock_connect(int fd, const union addr *to);
int sock_recv(int fd, void *buf, size_t len, int flags);
int sock_send(int fd, const void *buf, size_t len);
int sock_sendto(int fd, const void *buf, size_t len, const union addr *to);
int sock_recvfrom(int fd, void *buf, size_t len, union addr *from);

socklen_t addr_socklen(const union addr *a);
bool addr_equal(const union addr *a, const union addr *b);
uint16_t addr_port(const union addr *a);

/* A line for the engine's own log. Never a site, app or address of the user. */
void plat_log(const char *fmt, ...) __attribute__((format(gnu_printf, 1, 2)));
/* The last lines, oldest first, joined with \n. */
size_t plat_log_copy(char *out, size_t cap);

#endif /* GDPI_PLAT_H */
