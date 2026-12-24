#ifndef GDPI_DNS_H
#define GDPI_DNS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "socks5.h"

/*
 * Lookups of every program on the computer. WinDivert catches them on their way
 * to the usual DNS server and dns.c asks a better one, in the Android app's
 * order: encrypted DNS, the chosen server, public servers, the network's own.
 */

/* Who asked, and which server they think they asked. */
struct dns_client {
    union addr from;
    union addr to;
    uint32_t if_idx;
    uint32_t sub_if_idx;
};

typedef void (*dns_reply_fn)(const struct dns_client *to, const uint8_t *msg, size_t len);

void dns_set_reply(dns_reply_fn fn);
void dns_set_upstream(const struct engine_dns *d);
/* Comma separated name endings of the real network ("lan", "office.example.com"). */
void dns_set_local(const char *suffixes);
/* Names that only the network's own server can know. */
bool dns_is_local_name(const char *name);

/* From any thread: a caught lookup. The loop thread answers it. */
void dns_submit(const struct dns_client *who, const uint8_t *msg, size_t len);
/* Where a TCP lookup goes instead. */
void dns_tcp_target(const union addr *requested, union addr *out);

/* Loop thread only. */
void dns_drain(void);
void dns_tick(uint64_t now);
void dns_close_all(void);

/* Dotted lower-case name of the first question; returns its type or -1. */
int dns_question(const uint8_t *msg, size_t len, char *name, size_t cap, size_t *end);

#endif /* GDPI_DNS_H */
