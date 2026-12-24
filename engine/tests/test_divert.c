#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "divert.h"
#include "plat.h"

#include <windivert.h>

static bool matches(const char *filter, bool outbound, bool tcp, const char *src, int sport,
                    const char *dst, int dport) {
    union addr from;
    union addr to;
    memset(&from, 0, sizeof(from));
    memset(&to, 0, sizeof(to));
    if (strchr(src, ':')) {
        from.in6.sin6_family = to.in6.sin6_family = AF_INET6;
        assert(inet_pton(AF_INET6, src, &from.in6.sin6_addr) == 1);
        assert(inet_pton(AF_INET6, dst, &to.in6.sin6_addr) == 1);
        from.in6.sin6_port = htons((uint16_t)sport);
        to.in6.sin6_port = htons((uint16_t)dport);
    } else {
        from.in.sin_family = to.in.sin_family = AF_INET;
        assert(inet_pton(AF_INET, src, &from.in.sin_addr) == 1);
        assert(inet_pton(AF_INET, dst, &to.in.sin_addr) == 1);
        from.in.sin_port = htons((uint16_t)sport);
        to.in.sin_port = htons((uint16_t)dport);
    }
    uint8_t body[32] = {0};
    body[4] = 0x50; /* with the ports this makes a 20-byte TCP header */
    uint8_t pkt[256];
    size_t n = divert_build_udp(pkt, sizeof(pkt), &from, &to, body, sizeof(body));
    assert(n > 0);
    bool v6 = from.sa.sa_family == AF_INET6;
    if (tcp) {
        pkt[v6 ? 6 : 9] = IPPROTO_TCP;
        pkt[(v6 ? 40 : 20) + 12] = 0x50;
    }
    WINDIVERT_ADDRESS a;
    memset(&a, 0, sizeof(a));
    a.Outbound = outbound;
    a.IPv6 = v6;
    SetLastError(0);
    BOOL r = WinDivertHelperEvalFilter(filter, pkt, (UINT)n, &a);
    assert(r || GetLastError() == 0);
    return r;
}

static void filter_catches_only_what_it_should(void) {
    char f[2048];
    assert(divert_build_filter(f, sizeof(f), 50123, true));
    const char *err = NULL;
    UINT pos = 0;
    char object[8192];
    if (!WinDivertHelperCompileFilter(f, WINDIVERT_LAYER_NETWORK, object, sizeof(object), &err, &pos)) {
        printf("%s at %u: %s\n", err, pos, f + pos);
        assert(false);
    }
    const char *me = "192.168.1.5";
    assert(matches(f, true, true, me, 51000, "142.250.1.1", 443));
    assert(matches(f, true, true, me, 51000, "142.250.1.1", 80));
    assert(matches(f, true, true, me, 51000, "162.159.1.1", 2096));
    assert(matches(f, true, true, "2001:db8::1", 51000, "2606:4700::1", 443));
    assert(matches(f, true, true, me, 50123, "142.250.1.1", 51000)); /* engine -> program */
    assert(matches(f, false, true, "5.6.7.8", 40000, me, 50123));   /* a stranger */
    assert(matches(f, true, false, me, 51000, "142.250.1.1", 443));  /* QUIC */
    assert(matches(f, true, false, me, 51000, "192.168.1.1", 53));
    assert(matches(f, true, true, me, 51000, "192.168.1.1", 53));

    assert(!matches(f, true, true, me, 30000, "142.250.1.1", 443)); /* the engine's own */
    assert(!matches(f, true, false, me, 30000, "8.8.8.8", 53));
    assert(!matches(f, true, true, me, 51000, "192.168.1.1", 443)); /* router page */
    assert(!matches(f, true, true, me, 51000, "10.0.0.1", 80));
    assert(!matches(f, true, true, me, 51000, "172.20.0.1", 443));
    assert(!matches(f, true, true, "fe80::1", 51000, "fe80::2", 443));
    assert(!matches(f, true, true, me, 51000, "142.250.1.1", 22));
    assert(!matches(f, false, true, "142.250.1.1", 443, me, 51000)); /* downloads */
    assert(!matches(f, true, false, me, 51000, "5.5.5.5", 27015));   /* games */

    assert(divert_build_filter(f, sizeof(f), 50123, false));
    assert(!matches(f, true, true, me, 51000, "192.168.1.1", 53));
    assert(matches(f, true, false, me, 51000, "192.168.1.1", 53));
    char tiny[64];
    assert(divert_build_filter(tiny, sizeof(tiny), 50123, true) == 0);
}

static void strangers_are_refused(void) {
    union addr peer;
    union addr local;
    union addr target;
    memset(&peer, 0, sizeof(peer));
    memset(&local, 0, sizeof(local));
    peer.in.sin_family = local.in.sin_family = AF_INET;
    assert(!divert_tcp_target(&peer, &local, &target));
    divert_tcp_done(&peer, &local);
}

int main(void) {
    filter_catches_only_what_it_should();
    strangers_are_refused();
    puts("divert ok");
    return 0;
}
