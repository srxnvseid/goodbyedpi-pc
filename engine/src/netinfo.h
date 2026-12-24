#ifndef GDPI_NETINFO_H
#define GDPI_NETINFO_H

#include <stdbool.h>

/* What the engine needs to know about the network the computer is on. */
struct netinfo {
    bool online;
    bool ipv6;          /* has a public IPv6 address and a way out */
    char type[16];      /* "wifi", "cable", "mobile", "vpn", "other" */
    char gateway[64];
    char dns[256];      /* the network's own DNS servers, comma separated */
    char suffixes[256]; /* its name endings, comma separated */
};

void netinfo_read(struct netinfo *out);
/* Read, and give the network's servers and names to the DNS code. */
void netinfo_apply(struct netinfo *out);

#endif /* GDPI_NETINFO_H */
