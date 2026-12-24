"""Protection against the real internet but without the driver, so nothing on this PC
is redirected and no administrator is needed: python tests/live_engine.py [mode ...]"""

import os
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).parent.parent
sys.path.insert(0, str(ROOT / "app"))


class Console:
    """Stands in for the Windows service."""

    def __init__(self, pipe):
        self.pipe, self.process = pipe, None

    def clash(self):
        return ""

    def start(self):
        self.process = subprocess.Popen(
            [ROOT / "engine/build/goodbyedpi-engine.exe", "--console", self.pipe, "--no-divert"])

    def stop(self):
        if self.process:
            self.process.kill()
            self.process.wait()


def main(mode: str) -> int:
    from goodbyedpi_pc import auto, dns, log, profiles, protect, report
    from goodbyedpi_pc.files import Memory, Settings
    from goodbyedpi_pc.pipe import Engine

    pipe, problems = rf"\\.\pipe\gdpi-live-{os.getpid()}", []
    settings, memory = Settings(), Memory()
    settings.set(bypass_mode=mode)
    p = protect.Protection(settings, memory, problem=problems.append, engine=Engine(pipe), services=Console(pipe))
    began = time.monotonic()
    p.turn_on()
    while not any(x.split(" ", 1)[1].startswith("using") for x in log.lines()) and time.monotonic() < began + 50:
        time.sleep(0.05)
    tuned, looked_up = time.monotonic() - began, dns.ask_udp("127.0.0.1", p._proxy.port, "example.com", 4)
    text = report.build(settings, p)
    lost = {}
    if mode == "auto":
        from reach import arrives

        ips = {h: p.doh.lookup(h) for h in auto.HOSTS}
        for m in auto.CANDIDATES:
            profile = profiles.preset(m)
            opened = protect.in_parallel(lambda h: protect.opens(p.socks, h, ips[h], profile.trial()), auto.HOSTS)
            missing = [h for h, good in zip(auto.HOSTS, opened) if not good]
            # A site that the decoy reaches refuses it. That is so by nature, not a fault.
            near = [h for h in missing if profile.fake_on and ips[h] and arrives(ips[h][0], h, profile.fake_ttl)]
            lost[m] = {h: (ips[h][:1], "within the decoy's reach" if h in near else "LOST") for h in missing}
    p.close()
    enough = all(sum(why == "LOST" for _, why in m.values()) <= 1 for m in lost.values()) and " 0 of" not in text
    good = enough and p.state == "off" and not problems and looked_up and f"using {'' if mode == 'auto' else mode}" in text
    print(f"=== {mode}: {'ok' if good else 'FAILED'}, ready after {tuned:.1f} s, "
          f"threads left {threading.active_count()}, problems {problems}, not opened {lost}\n{text if not good or mode == 'auto' else ''}")
    return not good


if __name__ == "__main__":
    os.environ["GOODBYEDPI_PC_HOME"] = tempfile.mkdtemp()
    sys.stdout.reconfigure(encoding="utf-8")
    if len(sys.argv) == 2:
        sys.exit(main(sys.argv[1]))
    # every mode in its own process, two at a time so the sites are not flooded
    modes = sys.argv[1:] or ["auto", "standard", "fast", "alternative", "classic", "custom"]
    failed = 0
    for i in range(0, len(modes), 2):
        running = [subprocess.Popen([sys.executable, __file__, m]) for m in modes[i:i + 2]]
        failed += sum(bool(r.wait()) for r in running)
    sys.exit(failed)
