#ifndef GDPI_CONFIG_H
#define GDPI_CONFIG_H

#include <stdbool.h>
#include <stdint.h>

/* The same defaults as the Android app. */
#define GDPI_SPLIT_POS    2
#define GDPI_DISORDER     true
#define GDPI_FAKE         true
#define GDPI_FAKE_TTL     8

#define GDPI_DNS4         "77.88.8.8"
#define GDPI_DNS6         "2a02:6b8::feed:0ff"
#define GDPI_DNS_PORT     1253

#define GDPI_DNS_ADDR_MAX 64

/* How the first packet of a connection is changed. */
struct engine_profile {
    int split_pos;
    bool fake_on;
    int fake_ttl;
    /* Send the first part with a short TTL so it arrives after the rest. */
    bool disorder;
    /* Split the TLS ClientHello into two TLS records inside the hostname. */
    bool tlsrec;
    /* Split TCP inside the hostname (TLS SNI / HTTP Host) instead of split_pos. */
    bool host_split;
    /* Different decoy and cut position on every connection. */
    bool vary;
};

/* Where lookups go. */
struct engine_dns {
    bool ipv6;
    /* The app's encrypted-DNS proxy on 127.0.0.1; 0 = off. When set it is asked
     * first and the servers below become the first fallback. */
    int enc_port;
    char dns4[GDPI_DNS_ADDR_MAX];
    int dns4_port;
    char dns6[GDPI_DNS_ADDR_MAX];
    int dns6_port;
};

#endif /* GDPI_CONFIG_H */
