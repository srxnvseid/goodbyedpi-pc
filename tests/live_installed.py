"""The installed service with the real driver, against the real internet:
python tests/live_installed.py

Redirects this computer's web connections for about a minute. Afterwards it proves that
the internet works again after off, after a crash of the app and after a crash of the engine."""

import os
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).parent.parent
sys.path.insert(0, str(ROOT / "app"))
os.environ.setdefault("GOODBYEDPI_PC_HOME", tempfile.mkdtemp())

from goodbyedpi_pc import log, protect, service  # noqa: E402
from goodbyedpi_pc.files import Memory, Settings  # noqa: E402
from goodbyedpi_pc.net import tls  # noqa: E402
from goodbyedpi_pc.pipe import Engine, EngineError  # noqa: E402

SITES = ("www.google.com", "www.wikipedia.org", "github.com", "www.cloudflare.com")
failed = 0


def check(name: str, good, detail="") -> None:
    global failed
    failed += not good
    print(f"{'ok    ' if good else 'FAILED'} {name} {detail}".rstrip(), flush=True)


def page(host: str) -> bool:
    """Like any other program: Windows looks the name up and opens the connection."""
    try:
        with tls(socket.create_connection((host, 443), 8), host) as conn:
            conn.sendall(f"HEAD / HTTP/1.1\r\nHost: {host}\r\nConnection: close\r\n\r\n".encode())
            return conn.recv(5) == b"HTTP/"
    except OSError as exc:
        print("      ", host, type(exc).__name__, exc)
        return False


def pages() -> int:
    subprocess.run(["ipconfig", "/flushdns"], capture_output=True)
    return sum(protect.in_parallel(page, SITES))


def until(what, seconds: float) -> float | None:
    began = time.monotonic()
    while time.monotonic() - began < seconds:
        if what():
            return time.monotonic() - began
        time.sleep(0.05)
    return None


def on(**settings):
    chosen = Settings()
    chosen.set(**settings)
    problems = []
    p = protect.Protection(chosen, Memory(), problem=problems.append)
    log._lines.clear()
    p.turn_on()
    ready = until(lambda: problems or (p.state == protect.ON and any("using" in x for x in log.lines())), 50)
    return p, problems, ready


def handled() -> int:
    """Connections the engine has opened. Other programs on this PC count too."""
    return Engine().status()["stats"][0]


def crash_child() -> None:
    p, problems, _ = on(bypass_mode="fast")
    print("on" if p.state == protect.ON else problems, flush=True)
    time.sleep(60)


def main() -> int:
    if what := service.clash():
        print(f"Another program of this kind is running ({what}). Not tested.")
        return 2
    check("internet before", pages() == len(SITES))

    for mode in ("auto", "standard", "fast", "alternative", "classic", "custom"):
        p, problems, ready = on(bypass_mode=mode)
        check(f"{mode}: on", p.state == protect.ON and ready is not None and not problems,
              f"after {ready or 0:.1f} s {problems or ''}")
        if p.state == protect.ON:
            before, opened = handled(), pages()
            if opened < len(SITES) and p.profile and p.profile.fake_on:
                # The decoy has to die on the way (8 hops). A site nearer than that gets it, and
                # refuses. If that is the reason, everything opens when it dies after 2.
                print(f"       {mode}: is a site too near for the decoy? Again with 2 hops")
                p.close()
                p, problems, _ = on(bypass_mode="custom", fake_ttl=2)
                before, opened = handled(), pages()
                Settings().set(fake_ttl=8)
            check(f"{mode}: sites open through the engine", opened == len(SITES) and handled() - before >= len(SITES),
                  f"{opened} of {len(SITES)}, counters {Engine().status()['stats']}")
            check(f"{mode}: nothing blocks it", not Engine().status()["blocked"])
        p.close()
        check(f"{mode}: off", p.state == protect.OFF and not service.running(service.NAME) and pages() == len(SITES))

    p, problems, _ = on(bypass_mode="fast", excluded_apps=[Path(sys.executable).name, "python.exe"])
    before = handled()
    opened = sum(pages() for _ in range(4))
    check("a program without protection connects directly", opened == 4 * len(SITES) > handled() - before,
          f"{opened} pages, {handled() - before} connections by the engine")
    p.close()

    child = subprocess.Popen([sys.executable, __file__, "--crash"], stdout=subprocess.PIPE, text=True)
    check("second app: on", child.stdout.readline().strip() == "on")
    child.kill()
    took = until(lambda: not service.running(service.NAME), 10)
    check("the app crashes: the engine stops by itself", took is not None, f"after {took or 0:.1f} s")
    check("the app crashes: internet works", pages() == len(SITES))

    p, problems, _ = on(bypass_mode="fast")
    pid = next(pid for pid, name in service.processes() if name.lower() == "goodbyedpi-engine.exe")
    killed = subprocess.run(["taskkill", "/f", "/pid", str(pid)], capture_output=True).returncode == 0
    if killed:
        check("the engine crashes: internet works", pages() == len(SITES))
        check("the engine crashes: the app says so", until(lambda: "stopped" in problems, 10) is not None, str(problems))
        check("the engine crashes: it can start again", (again := on(bypass_mode="fast")[0]).state == protect.ON)
        again.close()
    else:
        print("skipped the engine crashes: needs an administrator")
    p.close()
    check("internet after", pages() == len(SITES))
    if failed:
        print("\n".join(log.lines()))
        try:
            print(Engine().log())
        except EngineError:
            pass
    return failed


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    if "--crash" in sys.argv:
        crash_child()
    sys.exit(main())
