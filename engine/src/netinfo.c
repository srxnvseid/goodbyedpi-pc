#include "netinfo.h"
#include "dns.h"
#include "dnsfb.h"
#include "socks5.h"

#include <iphlpapi.h>
#include <ipifcons.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static void append(char *list, size_t cap, const char *item) {
    size_t n = strlen(list);
    size_t k = strlen(item);
    if (k == 0 || n + k + 2 > cap) {
        return;
    }
    for (const char *p = list; *p;) { /* once each */
        size_t w = strcspn(p, ",");
        if (w == k && memcmp(p, item, k) == 0) {
            return;
        }
        p += w + (p[w] ? 1 : 0);
    }
    if (n) {
        list[n++] = ',';
    }
    memcpy(list + n, item, k + 1);
}

static bool ip_text(const SOCKET_ADDRESS *a, char *out, size_t cap) {
    const union addr *u = (const union addr *)a->lpSockaddr;
    if (u->sa.sa_family == AF_INET) {
        return inet_ntop(AF_INET, &u->in.sin_addr, out, cap) != NULL;
    }
    return u->sa.sa_family == AF_INET6 && inet_ntop(AF_INET6, &u->in6.sin6_addr, out, cap) != NULL;
}

static void append_wide(char *list, size_t cap, const wchar_t *name) {
    char s[256];
    if (name && name[0] &&
        WideCharToMultiByte(CP_UTF8, 0, name, -1, s, sizeof(s), NULL, NULL) > 0 &&
        !strpbrk(s, ", ")) {
        append(list, cap, s);
    }
}

static const char *type_name(DWORD t) {
    switch (t) {
    case IF_TYPE_IEEE80211:
        return "wifi";
    case IF_TYPE_ETHERNET_CSMACD:
        return "cable";
    case IF_TYPE_WWANPP:
    case IF_TYPE_WWANPP2:
        return "mobile";
    case IF_TYPE_PPP:
    case IF_TYPE_TUNNEL:
    case 53: /* IF_TYPE_PROP_VIRTUAL */
        return "vpn";
    default:
        return "other";
    }
}

void netinfo_read(struct netinfo *out) {
    memset(out, 0, sizeof(*out));
    strcpy(out->type, "none");

    ULONG cap = 32768;
    IP_ADAPTER_ADDRESSES *all = NULL;
    ULONG rc = ERROR_BUFFER_OVERFLOW;
    for (int i = 0; i < 3 && rc == ERROR_BUFFER_OVERFLOW; i++) {
        free(all);
        all = malloc(cap);
        if (!all) {
            return;
        }
        rc = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST |
                                  GAA_FLAG_SKIP_MULTICAST, NULL, all, &cap);
    }
    if (rc != NO_ERROR) {
        free(all);
        return;
    }

    union addr far_away;
    memset(&far_away, 0, sizeof(far_away));
    far_away.in.sin_family = AF_INET;
    inet_pton(AF_INET, "1.1.1.1", &far_away.in.sin_addr);
    DWORD best = 0;
    if (GetBestInterfaceEx(&far_away.sa, &best) != NO_ERROR) {
        best = 0;
    }

    /* The main network first, then others that have a way out (a VPN, say). */
    for (int round = 0; round < 2; round++) {
        for (const IP_ADAPTER_ADDRESSES *a = all; a; a = a->Next) {
            bool main_one = best != 0 && a->IfIndex == best;
            if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK ||
                main_one != (round == 0) || (!main_one && !a->FirstGatewayAddress)) {
                continue;
            }
            char ip[64];
            if (main_one) {
                out->online = true;
                strcpy(out->type, type_name(a->IfType));
                bool v6_way = false;
                for (const IP_ADAPTER_GATEWAY_ADDRESS_LH *g = a->FirstGatewayAddress; g; g = g->Next) {
                    if (g->Address.lpSockaddr->sa_family == AF_INET6) {
                        v6_way = true;
                    } else if (!out->gateway[0]) {
                        ip_text(&g->Address, out->gateway, sizeof(out->gateway));
                    }
                }
                for (const IP_ADAPTER_UNICAST_ADDRESS *u = a->FirstUnicastAddress; u && v6_way; u = u->Next) {
                    const union addr *x = (const union addr *)u->Address.lpSockaddr;
                    if (x->sa.sa_family == AF_INET6 && (x->in6.sin6_addr.s6_addr[0] & 0xe0) == 0x20) {
                        out->ipv6 = true; /* 2000::/3, a public address */
                    }
                }
            }
            for (const IP_ADAPTER_DNS_SERVER_ADDRESS *d = a->FirstDnsServerAddress; d; d = d->Next) {
                const union addr *x = (const union addr *)d->Address.lpSockaddr;
                if (x->sa.sa_family == AF_INET6 && x->in6.sin6_addr.s6_addr[0] == 0xfe) {
                    continue; /* fec0::, a leftover Windows lists when there is none */
                }
                if (ip_text(&d->Address, ip, sizeof(ip))) {
                    append(out->dns, sizeof(out->dns), ip);
                }
            }
            append_wide(out->suffixes, sizeof(out->suffixes), a->DnsSuffix);
        }
    }
    free(all);

    wchar_t domain[256];
    DWORD n = 256;
    if (GetComputerNameExW(ComputerNameDnsDomain, domain, &n)) {
        append_wide(out->suffixes, sizeof(out->suffixes), domain);
    }
}

void netinfo_apply(struct netinfo *out) {
    netinfo_read(out);
    dnsfb_set_system(out->dns);
    dns_set_local(out->suffixes);
}
