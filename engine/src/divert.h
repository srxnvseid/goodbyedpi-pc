#ifndef GDPI_DIVERT_H
#define GDPI_DIVERT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "dns.h"
#include "socks5.h"

/*
 * The Windows stand-in for Android's VPN interface. WinDivert catches the
 * packets that programs send and this file turns them to the engine:
 *
 *   program -> server:443   becomes   server -> engine   (an incoming connection)
 *   engine  -> server       becomes   server:443 -> program
 *
 * The program believes it talks to the server; the engine has a normal socket on
 * each side. Everything stays on this computer and no setting of Windows is
 * changed: when the engine ends, for any reason, the network is as it was.
 */

/* 0, or the Windows error that stopped WinDivert. */
unsigned long divert_start(void);
void divert_stop(void);
bool divert_running(void);
/* A firewall keeps redirected connections from the engine, so they go direct. */
bool divert_blocked(void);

/* Programs that connect directly, by file name ("game.exe"). */
void divert_exclude_clear(void);
bool divert_exclude_add(const wchar_t *exe);

/* Leave lookups over TCP alone (office networks that need their own server). */
void divert_keep_dns_tcp(bool keep);

/* The real target of a redirected connection. False when it is not ours. */
bool divert_tcp_target(const union addr *peer, const union addr *local, union addr *target);
void divert_tcp_done(const union addr *peer, const union addr *local);

void divert_dns_reply(const struct dns_client *to, const uint8_t *msg, size_t len);

/* Exposed for the tests. */
size_t divert_build_filter(char *out, size_t cap, int relay_port, bool dns_tcp);
size_t divert_build_udp(uint8_t *out, size_t cap, const union addr *from, const union addr *to,
                        const uint8_t *data, size_t len);

#endif /* GDPI_DIVERT_H */
