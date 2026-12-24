import struct

from goodbyedpi_pc import auto, dns, profiles
from goodbyedpi_pc.files import Settings


def test_defaults_are_the_android_ones(settings):
    assert settings.get("bypass_mode") == "auto"
    assert settings.get("encrypted_dns") and settings.get("ipv6") and settings.get("announcements")
    assert settings.get("dns_server") == "yandex"
    assert not settings.get("include_prereleases")


def test_settings_survive_a_restart_and_a_damaged_file(settings, home):
    settings.set(bypass_mode="fast")
    assert Settings().get("bypass_mode") == "fast"
    (home / "settings.json").write_text('{"bypass_mode": 7, "ipv6": "x"}')
    assert Settings().get("bypass_mode") == "auto" and Settings().get("ipv6") is True
    (home / "settings.json").write_text("{")
    assert Settings().get("bypass_mode") == "auto"


def test_presets(settings):
    def steps(p):
        return p.fake_on, p.disorder, p.tlsrec, p.host_split, p.vary

    assert steps(profiles.preset("standard")) == (True,) * 5
    assert steps(profiles.preset("fast")) == (False, False, True, True, True)
    assert steps(profiles.preset("alternative")) == (False, True, True, True, True)
    assert steps(profiles.preset("classic")) == (True, True, False, False, False)
    assert profiles.preset("standard").trial() == 0x9F
    assert profiles.preset("classic").trial() == 0x83
    settings.set(bypass_mode="custom", split_pos=500, fake_ttl=0, tlsrec=True)
    p = profiles.chosen(settings)
    assert (p.split_pos, p.fake_ttl, p.tlsrec, p.vary) == (64, 1, True, True)


def test_auto_takes_the_first_best_and_stops_when_all_open():
    scores = {"fast": 5, "alternative": 8, "standard": 8, "classic": 8}
    asked = []

    def score(mode):
        asked.append(mode)
        return scores[mode]

    assert auto.search(None, 8, 100, score) == auto.Result("alternative", 8, 100)
    assert asked == ["fast", "alternative"]


def test_auto_keeps_what_worked_for_a_day():
    known = auto.Result("standard", 6, 1000)
    assert auto.search(known, 8, 2000, lambda m: 6) is known
    assert auto.search(known, 8, 1000 + auto.SEARCH_AGAIN_MS, lambda m: 6).mode == "fast"
    assert auto.search(known, 8, 2000, lambda m: 0) is None
    assert auto.search(known, 8, 2000, lambda m: None) is None


def test_auto_remembers_fifty_networks(memory):
    for i in range(60):
        auto.remember(memory, f"lan:{i}", auto.Result("fast", 8, i))
    assert len(memory.get("networks")) == 50
    assert auto.remembered(memory, "lan:59").mode == "fast" and not auto.remembered(memory, "lan:3")


def test_network_key():
    a = {"online": True, "gateway": "192.168.1.1", "dns": "1.1.1.1,8.8.8.8", "suffixes": ""}
    assert auto.network_key(a) == auto.network_key(a | {"dns": "8.8.8.8,1.1.1.1"})
    assert auto.network_key(a) != auto.network_key(a | {"gateway": "192.168.0.1"})
    assert auto.network_key(a | {"online": False}) is None


def answer(host, *ips):
    q = dns.build_query(host, 7)
    head = q[:2] + struct.pack(">HHHHH", 0x8180, 1, len(ips), 0, 0)
    return head + q[12:] + b"".join(b"\xc0\x0c" + struct.pack(">HHIH", 1, 1, 60, 4) + ip for ip in ips)


def test_dns_messages():
    m = answer("example.com", b"\1\2\3\4", b"\5\6\7\x08")
    assert dns.addresses(m) == ["1.2.3.4", "5.6.7.8"]
    assert dns.addresses(m[:-3]) == ["1.2.3.4"] and dns.addresses(b"") == []
    q = dns.build_query("example.com", 7)
    assert dns.udp_limit(q) == 512
    assert dns.udp_limit(q[:10] + b"\0\1" + q[12:] + b"\0" + struct.pack(">HHIH", 41, 1232, 0, 0)) == 1232
    short = dns.fit(m, 40)
    assert short[2] & 2 and short[6:12] == bytes(6) and dns.question_end(short) == len(short)
    assert dns.fit(m, 512) == m


def test_defaults_are_those_of_android():
    from goodbyedpi_pc.files import DEFAULTS

    android = dict(bypass_mode="auto", encrypted_dns=True, dns_server="yandex", ipv6=True, auto_update_check=True,
                   announcements=True, include_prereleases=False, host_split=True, tlsrec=True, disorder=True,
                   split_pos=2, fake_on=True, fake_ttl=8)
    assert {k: DEFAULTS[k] for k in android} == android
