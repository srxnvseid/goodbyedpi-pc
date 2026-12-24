"""The diagnostic report. Plain text, in English so that whoever helps can read it."""

from __future__ import annotations

import platform
import sys

from . import __version__, log, profiles
from .pipe import EngineError

STATS = (
    "connections", "connections failed", "TLS handshakes", "TLS refused by server",
    "TLS without answer", "DNS lookups", "DNS lookups sent to backup servers",
    "decoy handshakes ok", "decoy handshakes failed",
)
DECOY = {0: "on", 1: "switched off, it broke connections", 2: "switched off, it broke connections",
         3: "not used by this mode"}


def _yes(value) -> str:
    return "yes" if value else "no"


def build(settings, protection) -> str:
    try:
        network = protection.engine.network()["type"]
        status, engine_log = protection.engine.status(), protection.engine.log().split("\n")
    except (EngineError, ValueError, KeyError):
        network, status, engine_log = "not known while protection is off", {}, []
    v = sys.getwindowsversion()
    out = [
        f"GoodbyeDPI PC {__version__} diagnostic report",
        "No sites, apps, accounts or addresses are included.",
        "",
        f"Windows: {platform.release()} (build {v.build}), {platform.machine()}",
        f"Network: {network}",
        "",
        f"Protection: {protection.state}",
        f"Mode: {settings.get('bypass_mode')}",
    ]
    p = protection.profile
    if p:
        out += [
            f"In use: {p.mode} (decoy {_yes(p.fake_on)}, TTL {p.fake_ttl}, out of order {_yes(p.disorder)}, "
            f"TLS split {_yes(p.tlsrec)}, name split {_yes(p.host_split)}, varied {_yes(p.vary)})",
            f"Decoy: {DECOY.get(status.get('decoy'), 'unknown')}",
        ]
    doh = protection.doh
    if not settings.get("encrypted_dns"):
        encrypted = "off"
    elif not doh:
        encrypted = "on"
    else:
        encrypted = f"{doh.server or 'no server reachable'}, answered {doh.answered}, failed {doh.failed}"
    out += [
        f"Encrypted DNS: {encrypted}",
        f"Plain DNS: {profiles.dns_server(settings).id}",
        f"IPv6 allowed: {_yes(settings.get('ipv6'))}",
        f"Apps without protection: {len(settings.get('excluded_apps'))}",
    ]
    if status.get("on"):
        out += [f"Backup DNS in use: {_yes(status['dns_backup'])}",
                f"Connections kept away by another program: {_yes(status['blocked'])}", ""]
        out += [f"{name}: {n}" for name, n in zip(STATS, status["stats"])]
    out += ["", "Events:"] + (log.lines() or ["none since the app started"])
    if engine_log and any(engine_log):
        out += ["", "Engine:"] + [line for line in engine_log if line]
    return "\n".join(out)
