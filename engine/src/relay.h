#ifndef GDPI_RELAY_H
#define GDPI_RELAY_H

#include <stdint.h>

#include "config.h"
#include "socks5.h"

/* Switch the bypass method, also while running (used from the next connection
 * on). The decoy guard and the memory of picky servers start over. */
void relay_set_profile(const struct engine_profile *p);
void relay_set_ipv6(bool on);

/* Counters for the diagnostic report: numbers only, never addresses or names. */
enum relay_stat {
    RS_CONNECTED = 0,
    RS_CONNECT_FAILED,
    RS_HANDSHAKES,
    RS_REFUSED,
    RS_SILENT,
    RS_DNS,
    RS_DNS_FALLBACK,
    RS_COUNT
};
void relay_count(enum relay_stat s);
void relay_stats(int out[RS_COUNT]);
void relay_stats_reset(void);

/* A program on this computer that speaks SOCKS5: the app's own tests. */
void relay_accept_socks(int client_fd);
/* A connection WinDivert turned to us; divert.c knows where it was going. */
void relay_accept_redirected(int client_fd, const union addr *peer, const union addr *local);

void relay_sweep(uint64_t now_ms);
void relay_tick(void);
void relay_close_all(void);

#endif /* GDPI_RELAY_H */
