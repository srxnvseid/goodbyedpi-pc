"""Turns protection on and off and fits it to the network, like the Android app's service."""

from __future__ import annotations

import os
import queue
import socket
import threading
import time
from concurrent.futures import ThreadPoolExecutor

from . import auto, dns, log, net, profiles, service
from .pipe import Engine, EngineError

OFF, STARTING, ON = "off", "starting", "on"
SELF_TEST_HOSTS = ("www.google.com", "www.cloudflare.com", "www.wikipedia.org")
DECOY_AUTO_OFF = 2
WATCH_S, SETTLE_S = 2.0, 1.5


class _Stale(Exception):
    """The network changed or protection was turned off while a check was running."""


def opens(socks: int, host: str, ips: list[str], trial: int, timeout: float = 4.0) -> bool:
    """A handshake with a valid certificate and the first byte of a page."""
    if not ips:
        return False
    try:
        with net.tls(net.engine(socks, ips[0], 443, timeout, trial), host) as conn:
            conn.sendall(f"HEAD / HTTP/1.1\r\nHost: {host}\r\nConnection: close\r\n\r\n".encode())
            return len(conn.recv(1)) == 1
    except OSError:
        return False


def in_parallel(work, items) -> list:
    with ThreadPoolExecutor(len(items)) as pool:
        return list(pool.map(work, items))


class Protection:
    """All changes of state run one after another on one thread, so on, off and a
    network change cannot get in each other's way."""

    def __init__(self, settings, memory, changed=lambda: None, problem=lambda what: None,
                 engine: Engine | None = None, services=service):
        self.settings, self.memory = settings, memory
        self._changed, self._problem = changed, problem
        self.engine, self._services = engine or Engine(), services
        self.state, self.since = OFF, 0.0
        self.profile: profiles.Profile | None = None
        self.compatibility = False
        self.blocked = False
        self.socks = 0
        self.doh: dns.DohClient | None = None
        self._proxy: dns.DnsProxy | None = None
        self._round = 0
        self._network: str | None = None
        self._jobs: queue.Queue = queue.Queue()
        self._thread = threading.Thread(target=self._work, name="protection", daemon=True)
        self._thread.start()

    # --- what the window calls ---

    def turn_on(self) -> None:
        if self.state == OFF:
            self._set(STARTING)
            self._jobs.put(self._start)

    def turn_off(self) -> None:
        self._round += 1  # a running check stops at its next step
        self._jobs.put(self._stop)

    def mode_changed(self) -> None:
        """Another mode was chosen: use it now, not only the next time."""
        self._round += 1
        self._jobs.put(self._retune)

    def close(self) -> None:
        """Off, and wait for it: the app is about to end."""
        self.turn_off()
        self._jobs.put(None)
        self._thread.join(20)

    # --- the thread ---

    def _work(self) -> None:
        while True:
            try:
                job = self._jobs.get(timeout=WATCH_S if self.state == ON else None)
            except queue.Empty:
                job = self._watch
            if job is None:
                return
            try:
                job()
            except _Stale:
                pass
            except Exception as exc:  # the thread must survive, and the network must work
                log.add(f"unexpected: {type(exc).__name__}: {exc}")
                self._fail("engine")

    def _set(self, state: str) -> None:
        self.state = state
        self._changed()

    def _fail(self, what: str) -> None:
        self._stop()
        self._problem(what)

    def _start(self) -> None:
        if self.state != STARTING:
            return
        round_ = self._round
        if what := self._services.clash():
            log.add(f"not started, another program is running: {what}")
            self._set(OFF)
            self._problem("clash:" + what)
            return
        try:
            self._services.start()
            network = self._ask_network()
            self._network = auto.network_key(network)
            start = self._start_profile()
            encrypted = self._open_proxy()
            self.engine.tell("exclude")
            for name in self.settings.get("excluded_apps"):
                self.engine.tell(f"exclude {name}")
            server = profiles.dns_server(self.settings)
            ipv6 = int(self.settings.get("ipv6") and bool(network.get("ipv6")))
            self.engine.tell(f"start {start.arguments()} ipv6={ipv6} enc={encrypted} "
                             f"{server.arguments()} owner={os.getpid()}")
            status = self.engine.status()
        except (EngineError, service.ServiceError) as exc:
            log.add(f"could not start: {exc}")
            self._fail({1060: "missing", 2: "missing", 5: "denied"}.get(exc.code, "engine"))
            return
        if self.doh:
            self.doh.socks_port = status["socks"]
        self.socks = status["socks"]
        self.profile, self.compatibility, self.blocked = start, False, False
        self.since = time.monotonic()
        log.add("protection on")
        self._set(ON)
        if round_ == self._round:  # not turned off meanwhile
            self._tune(first=True)

    def _retune(self) -> None:
        if self.state == ON:
            self._apply(self._start_profile())
            self._tune(first=True)

    def _ask_network(self) -> dict:
        for _ in range(50):  # the pipe opens a moment after the service
            try:
                return self.engine.network()
            except EngineError as exc:
                if exc.code != 2:
                    raise
                time.sleep(0.05)
        return self.engine.network()

    def _open_proxy(self) -> int:
        if not self.settings.get("encrypted_dns"):
            return 0
        client = dns.DohClient(self._dns_down)
        try:
            self._proxy = dns.DnsProxy(client)
        except OSError as exc:
            log.add(f"encrypted DNS could not start: {type(exc).__name__}")
            return 0
        self.doh = client
        self._proxy.start()
        return self._proxy.port

    def _dns_down(self) -> None:
        try:
            self.engine.tell("dns-down")
        except EngineError:
            pass

    def _stop(self) -> None:
        self._round += 1
        was = self.state
        try:
            self.engine.tell("stop")
        except EngineError:
            pass  # not running
        try:
            self._services.stop()
        except service.ServiceError as exc:
            log.add(f"could not stop the service: {exc}")
        if self.doh:
            self.doh.close()
        if self._proxy:
            self._proxy.close()
        self.doh = self._proxy = self.profile = None
        self.compatibility = self.blocked = False
        self._network = None
        if was == ON:
            log.add("protection off")
        self._set(OFF)

    def _watch(self) -> None:
        """Is the engine still there, and are we still on the same network?"""
        try:
            status, network = self.engine.status(), self.engine.network()
        except EngineError as exc:
            log.add(f"the engine does not answer: {exc}")
            self._fail("stopped")
            return
        if not status["alive"]:
            log.add("the engine has stopped")
            self._fail("stopped")
            return
        compatible = self.compatibility or status["decoy"] == DECOY_AUTO_OFF
        if (compatible, status["blocked"]) != (self.compatibility, self.blocked):
            self.compatibility, self.blocked = compatible, status["blocked"]
            self._changed()
        key = auto.network_key(network)
        if key and key != self._network:
            time.sleep(SETTLE_S)
            if auto.network_key(self.engine.network()) == key:
                self._network = key
                self._tune(first=False)

    # --- fitting the engine to the network ---

    def _start_profile(self) -> profiles.Profile:
        if self.settings.get("bypass_mode") == profiles.AUTO:
            if known := auto.remembered(self.memory, self._network):
                return profiles.preset(known.mode)
        return profiles.chosen(self.settings)

    def _apply(self, profile: profiles.Profile) -> None:
        self.engine.tell("profile " + profile.arguments())
        self.profile = profile

    def _tune(self, first: bool) -> None:
        """1. Does the DNS choice answer? If not, the backups are used at once.
        2. Auto: which preset opens the most sites?
        3. Other modes: does the decoy break handshakes here? A new network needs a
           new check, and there is no decoy until it has passed."""
        round_ = self._round

        def check() -> None:
            if round_ != self._round:
                raise _Stale

        automatic = self.settings.get("bypass_mode") == profiles.AUTO
        start, server = self._start_profile(), profiles.dns_server(self.settings)
        if not first:
            log.add("network changed, checking again")
            self._apply(start.without_decoy())
            if self.doh:
                self.doh.reset()
            self.engine.tell("dns-forget")
        answers = (self.doh.warm_up() if self.doh
                   else any(dns.ask_udp(server.ipv4, server.port, "www.google.com") for _ in range(2)))
        check()
        if not answers:
            log.add("first DNS choice did not answer")
            self._dns_down()

        hosts = auto.HOSTS if automatic else SELF_TEST_HOSTS
        sites = dict(zip(hosts, in_parallel(lambda h: self._resolve(h, server), hosts)))

        def score(profile: profiles.Profile) -> int:
            check()
            trial = profile.trial()

            def works(host: str) -> bool:
                return any(round_ == self._round and opens(self.socks, host, sites[host], trial)
                           for _ in range(2))

            n = sum(in_parallel(works, hosts))
            check()
            decoy = "" if profile.fake_on else " without decoy"
            log.add(f"test {profile.mode}{decoy}: {n} of {len(hosts)} sites")
            return n

        broken = False
        choice = start
        if automatic:
            known = auto.remembered(self.memory, self._network)
            found = auto.search(known, len(hosts), int(time.time() * 1000),
                                lambda mode: score(profiles.preset(mode)))
            check()
            if found:
                if self._network:
                    auto.remember(self.memory, self._network, found)
                choice = profiles.preset(found.mode)
        elif start.fake_on and score(start) == 0:
            # Nothing opens without it either: offline, so keep it and let the guard watch.
            broken = score(start.without_decoy()) > 0
            if broken:
                choice = start.without_decoy()
        if choice != self.profile:
            self._apply(choice)
        self.compatibility = broken
        time.sleep(0.4)  # the engine takes a new profile within 200 ms
        check()
        if self.doh:
            self.doh.retry_engine()
        log.add(f"using {choice.mode}")
        self._changed()

    def _resolve(self, host: str, server: profiles.DnsServer) -> list[str]:
        if self.doh and (found := self.doh.lookup(host)):
            return found
        if (reply := dns.ask_udp(server.ipv4, server.port, host)) and (found := dns.addresses(reply)):
            return found
        try:
            return [a[4][0] for a in socket.getaddrinfo(host, 443, socket.AF_INET, socket.SOCK_STREAM)]
        except OSError:
            return []
