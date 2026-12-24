"""Does the decoy ever reach a site it must not reach? python tests/live_decoy.py

A site is within reach when a plain connection with the same hop limit gets an answer; there
the decoy arrives by nature. Everywhere else every page has to open, or the engine let a
decoy out with the wrong hop limit. With 64 hops the decoy has to arrive and be refused, which
proves that there is one. Without the driver, so nothing on this PC is redirected."""

import collections
import os
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).parent.parent
sys.path.insert(0, str(ROOT / "app"))
sys.path.insert(0, str(ROOT / "tests"))

HOSTS = ("github.com", "www.google.com", "www.wikipedia.org", "www.cloudflare.com", "discord.com",
         "x.com", "www.microsoft.com", "www.facebook.com")
TRIES = 12


def within(ip: str, hops: int) -> bool:
    with socket.socket() as s:
        s.setsockopt(socket.IPPROTO_IP, socket.IP_TTL, hops)
        s.settimeout(1.5)
        return s.connect_ex((ip, 443)) == 0


def main(hops: int, mode: str) -> int:
    from goodbyedpi_pc import log, net, profiles, protect
    from goodbyedpi_pc.files import Memory, Settings
    from goodbyedpi_pc.pipe import Engine
    from live_engine import Console

    pipe = rf"\\.\pipe\gdpi-decoy-{os.getpid()}"
    settings, trial = Settings(), profiles.preset(mode).trial()
    settings.set(bypass_mode="custom", fake_on=False, fake_ttl=hops)  # the trials ask for the decoy
    p = protect.Protection(settings, Memory(), engine=Engine(pipe), services=Console(pipe))
    p.turn_on()
    end = time.monotonic() + 15
    while not any("using" in x for x in log.lines()) and time.monotonic() < end:
        time.sleep(0.05)
    # The same addresses as in real use
    ips = {h: found[0] for h, found in zip(HOSTS, protect.in_parallel(p.doh.lookup, HOSTS)) if found}
    near = {h: within(ip, hops) for h, ip in ips.items()}
    print(f"{hops} hops: {len(ips)} of {len(HOSTS)} addresses", flush=True)

    def once(host: str) -> str:
        try:
            with net.tls(net.engine(p.socks, ips[host], 443, 3, trial), host) as conn:
                conn.sendall(f"HEAD / HTTP/1.1\r\nHost: {host}\r\nConnection: close\r\n\r\n".encode())
                return "opened" if conn.recv(1) else "closed"
        except OSError as exc:
            return getattr(exc, "reason", None) or type(exc).__name__

    # One site after another on its own thread, so a slow one does not hold up the others
    if not ips:
        print("\n".join(log.lines()))
        p.close()
        return 1
    results = protect.in_parallel(lambda h: collections.Counter(once(h) for _ in range(TRIES)), ips)
    p.close()
    failed = 0
    for h, result in zip(ips, results):
        # With 64 hops nearly all are refused: the server got the decoy. Now and then the real
        # bytes win. Otherwise one lost connection is no fault.
        good = result["opened"] <= TRIES // 3 if hops == 64 else near[h] or result["opened"] >= TRIES - 1
        failed += not good
        print(f"{'ok    ' if good else 'FAILED'} {mode}, {hops} hops, {h} {ips[h]}"
              f"{' (within reach)' if near[h] else ''}: {dict(result)}", flush=True)
    return failed


if __name__ == "__main__":
    os.environ["GOODBYEDPI_PC_HOME"] = tempfile.mkdtemp()
    if len(sys.argv) == 3:
        sys.exit(main(int(sys.argv[1]), sys.argv[2]))
    running = [subprocess.Popen([sys.executable, __file__, hops, mode])
               for hops in ("2", "8", "64") for mode in ("standard", "classic")]
    sys.exit(sum(bool(r.wait()) for r in running))
