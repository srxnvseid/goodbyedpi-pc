"""Bypass modes and DNS servers, with the same values as the Android app."""

from __future__ import annotations

from dataclasses import dataclass, replace

AUTO, STANDARD, FAST, ALTERNATIVE, CLASSIC, CUSTOM = (
    "auto", "standard", "fast", "alternative", "classic", "custom"
)
MODES = (AUTO, STANDARD, FAST, ALTERNATIVE, CLASSIC, CUSTOM)


@dataclass(frozen=True)
class Profile:
    mode: str
    split_pos: int = 2
    fake_on: bool = False
    fake_ttl: int = 8
    disorder: bool = False
    tlsrec: bool = False
    host_split: bool = False
    vary: bool = False

    def without_decoy(self) -> "Profile":
        return replace(self, fake_on=False)

    def arguments(self) -> str:
        return (
            f"split={self.split_pos} fake={int(self.fake_on)} ttl={self.fake_ttl} "
            f"disorder={int(self.disorder)} tlsrec={int(self.tlsrec)} "
            f"host={int(self.host_split)} vary={int(self.vary)}"
        )

    def trial(self) -> int:
        """The SOCKS method that makes the engine use only this profile's steps."""
        return (
            0x80 | self.fake_on | self.disorder << 1 | self.tlsrec << 2
            | self.host_split << 3 | self.vary << 4
        )


_PRESETS = {
    STANDARD: Profile(STANDARD, fake_on=True, disorder=True, tlsrec=True, host_split=True, vary=True),
    FAST: Profile(FAST, tlsrec=True, host_split=True, vary=True),
    ALTERNATIVE: Profile(ALTERNATIVE, disorder=True, tlsrec=True, host_split=True, vary=True),
    CLASSIC: Profile(CLASSIC, fake_on=True, disorder=True),
}


def preset(mode: str) -> Profile:
    return _PRESETS.get(mode, _PRESETS[STANDARD])


def chosen(settings) -> Profile:
    """The profile for the mode in the settings (for Auto: before anything was tested)."""
    mode = settings.get("bypass_mode")
    if mode == AUTO:
        return preset(FAST)
    if mode != CUSTOM:
        return preset(mode)
    return Profile(
        CUSTOM,
        split_pos=min(max(settings.get("split_pos"), 1), 64),
        fake_on=settings.get("fake_on"),
        fake_ttl=min(max(settings.get("fake_ttl"), 1), 64),
        disorder=settings.get("disorder"),
        tlsrec=settings.get("tlsrec"),
        host_split=settings.get("host_split"),
        vary=True,
    )


@dataclass(frozen=True)
class DnsServer:
    id: str
    ipv4: str
    ipv6: str
    port: int

    @property
    def label(self) -> str:
        return f"{self.ipv4}:{self.port}"

    def arguments(self) -> str:
        return f"dns4={self.ipv4} dns4port={self.port} dns6={self.ipv6} dns6port={self.port}"


DNS_SERVERS = {
    s.id: s
    for s in (
        DnsServer("yandex", "77.88.8.8", "2a02:6b8::feed:0ff", 1253),
        DnsServer("quad9", "9.9.9.9", "2620:fe::fe", 9953),
        DnsServer("opendns", "208.67.222.222", "2620:119:35::35", 5353),
    )
}


def dns_server(settings) -> DnsServer:
    return DNS_SERVERS.get(settings.get("dns_server"), DNS_SERVERS["yandex"])
