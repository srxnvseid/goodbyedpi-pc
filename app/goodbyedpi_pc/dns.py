"""Encrypted DNS: a small DNS server on this PC that asks Cloudflare or Google over HTTPS."""

from __future__ import annotations

import base64
import queue
import socket
import struct
import threading
import time
from collections import deque
from concurrent.futures import ThreadPoolExecutor

from . import log, net

ENDPOINTS = (
    ("104.16.248.249", "cloudflare-dns.com"),
    ("104.16.249.249", "cloudflare-dns.com"),
    ("162.159.61.4", "chrome.cloudflare-dns.com"),
    ("172.64.41.4", "chrome.cloudflare-dns.com"),
    ("1.1.1.1", "one.one.one.one"),
    ("8.8.8.8", "dns.google"),
    ("8.8.4.4", "dns.google"),
)
CONNECT_S, FIRST_S, REUSED_S, IDLE_S, RETRY_S = 3.0, 1.0, 0.7, 60, 30
MAX_LOOKUPS = 32


def build_query(host: str, id_: int) -> bytes:
    name = b"".join(bytes((len(p),)) + p.encode("ascii") for p in host.rstrip(".").split("."))
    return struct.pack(">HHHHHH", id_, 0x0100, 1, 0, 0, 0) + name + b"\0\0\1\0\1"


def question_end(m: bytes) -> int:
    """End of the first question, or -1 when the message is malformed."""
    p = 12
    while p < len(m):
        n = m[p]
        if n == 0:
            return p + 5 if p + 5 <= len(m) else -1
        if n > 63:
            return -1
        p += n + 1
    return -1


def udp_limit(query: bytes) -> int:
    """Largest UDP answer the asker accepts (EDNS size, otherwise 512)."""
    p = question_end(query)
    if p < 0 or p + 5 > len(query) or query[p] != 0:
        return 512
    kind, size = struct.unpack_from(">HH", query, p + 1)
    return max(size, 512) if kind == 41 else 512


def fit(reply: bytes, limit: int) -> bytes:
    """The reply, or an empty "ask over TCP" one when it is too big."""
    end = question_end(reply)
    if len(reply) <= limit or end < 0:
        return reply
    return reply[:2] + bytes((reply[2] | 2,)) + reply[3:6] + bytes(6) + reply[12:end]


def addresses(m: bytes) -> list[str]:
    """IPv4 addresses in the answers."""
    out: list[str] = []
    p = question_end(m)
    if p < 0:
        return out
    try:
        for _ in range(struct.unpack_from(">H", m, 6)[0]):
            while m[p]:
                if m[p] >= 0xC0:
                    p += 1
                    break
                p += m[p] + 1
            p += 1
            kind, _cls, _ttl, size = struct.unpack_from(">HHIH", m, p)
            if kind == 1 and size == 4:
                out.append(socket.inet_ntoa(m[p + 10:p + 14]))
            p += 10 + size
    except (IndexError, struct.error, OSError):
        pass
    return out


def ask_udp(server: str, port: int, host: str, timeout: float = 1.5) -> bytes | None:
    """Ask a plain DNS server without the engine in between."""
    id_ = time.perf_counter_ns() & 0xFFFF
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.connect((server, port))
            sock.send(build_query(host, id_))
            end = time.monotonic() + timeout
            while (left := end - time.monotonic()) > 0:
                sock.settimeout(left)
                reply = sock.recv(4096)
                if len(reply) >= 12 and reply[2] & 0x80 and reply[:2] == struct.pack(">H", id_):
                    return reply
    except OSError:
        pass
    return None


class _Connection:
    def __init__(self, sock, host: str):
        self.sock, self.host, self.file, self.idle_since = sock, host, sock.makefile("rb"), 0.0

    def close(self) -> None:
        try:
            self.file.close()
            self.sock.close()
        except OSError:
            pass

    def ask(self, wire: bytes, timeout: float) -> bytes:
        self.sock.settimeout(timeout)
        text = base64.urlsafe_b64encode(wire).rstrip(b"=").decode()
        self.sock.sendall(
            f"GET /dns-query?dns={text} HTTP/1.1\r\nHost: {self.host}\r\n"
            "Accept: application/dns-message\r\n\r\n".encode()
        )
        status, size, chunked = self._line().split(" ")[1:2], -1, False
        while line := self._line():
            name, _, value = line.partition(":")
            if name.lower() == "content-length":
                size = int(value)
            elif name.lower() == "transfer-encoding":
                chunked = "chunked" in value.lower()
        if chunked:
            body = b""
            while True:
                n = int(self._line().partition(";")[0], 16)
                body += self._take(n)
                self._line()
                if n == 0:
                    break
                if len(body) > 65535:
                    raise OSError("too long")
        else:
            body = self._take(size)
        if status != ["200"]:
            raise OSError("no answer")
        if len(body) < 12:
            raise OSError("short reply")
        return body

    def _line(self) -> str:
        line = self.file.readline(8193)
        if not line.endswith(b"\n"):
            raise OSError("closed")
        return line.rstrip(b"\r\n").decode("latin-1")

    def _take(self, n: int) -> bytes:
        if not 0 <= n <= 65535:
            raise OSError("bad length")
        data = self.file.read(n)
        if len(data) != n:
            raise OSError("closed")
        return data


class DohClient:
    """Keeps connections open. The usual addresses are blocked on some networks while
    others work, so all are tried at once and the first good one is used. They go
    through the engine, which hides the service's name like any other site's."""

    def __init__(self, on_unreachable=lambda: None):
        self.socks_port = 0
        self._on_unreachable = on_unreachable
        self._idle: deque[_Connection] = deque()
        self._connecting = threading.Lock()
        self._preferred: tuple[tuple[str, str], bool] | None = None
        self._down_until = 0.0
        self._closed = False
        self.answered = self.failed = 0

    @property
    def server(self) -> str:
        preferred = self._preferred
        return f"{preferred[0][1]} ({preferred[0][0]})" if preferred else ""

    def query(self, q: bytes) -> bytes | None:
        if len(q) < 12:
            return None
        wire = b"\0\0" + q[2:]  # RFC 8484: id 0 on the wire
        # A failed lookup would go to plain DNS, where blocked names get a wrong
        # address, so it gets a second new connection first.
        new_tries = 0
        while new_tries < 2:
            reused = self._take_idle() if new_tries == 0 else None
            conn = reused or self._connect()
            if not conn:
                break
            try:
                # a kept connection may be dead without a word; do not wait long for it
                reply = conn.ask(wire, REUSED_S if reused else CONNECT_S if new_tries else FIRST_S)
                conn.idle_since = time.monotonic()
                if self._closed:
                    conn.close()
                else:
                    self._idle.appendleft(conn)
                self.answered += 1
                return q[:2] + reply[2:]
            except (OSError, ValueError):
                conn.close()
                if not reused:
                    self._preferred = None
                    new_tries += 1
        self.failed += 1
        return None

    def warm_up(self) -> bool:
        return self.query(build_query("www.google.com", 1)) is not None

    def lookup(self, host: str) -> list[str]:
        reply = self.query(build_query(host, 1))
        return addresses(reply) if reply else []

    def reset(self) -> None:
        """The network changed: old connections and the last verdict mean nothing."""
        self._preferred, self._down_until = None, 0.0
        while True:
            try:
                self._idle.pop().close()
            except IndexError:
                return

    def retry_engine(self) -> None:
        """The mode changed: if only a direct connection worked, try the engine again."""
        if self._preferred and not self._preferred[1]:
            self.reset()

    def close(self) -> None:
        self._closed = True
        self.reset()

    def _take_idle(self) -> _Connection | None:
        while True:
            try:
                conn = self._idle.popleft()
            except IndexError:
                return None
            if time.monotonic() - conn.idle_since < IDLE_S:
                return conn
            conn.close()

    def _open(self, endpoint: tuple[str, str], via_engine: bool) -> _Connection:
        ip, host = endpoint
        raw = net.engine(self.socks_port, ip, 443, CONNECT_S) if via_engine else net.direct(ip, 443, CONNECT_S)
        return _Connection(net.tls(raw, host), host)

    def _connect(self) -> _Connection | None:
        if conn := self._connect_preferred():
            return conn
        with self._connecting:
            # someone else may have finished the search while we waited
            if conn := self._connect_preferred():
                return conn
            if self._closed or time.monotonic() < self._down_until:
                return None
            for via_engine in (True, False):
                if found := self._race(via_engine):
                    endpoint, conn = found
                    self._preferred = (endpoint, via_engine)
                    log.add(f"encrypted DNS: {endpoint[1]} {endpoint[0]}" + ("" if via_engine else " (direct)"))
                    return conn
            self._down_until = time.monotonic() + RETRY_S
        if not self._closed:
            log.add("encrypted DNS: no server reachable, using plain DNS")
            self._on_unreachable()
        return None

    def _connect_preferred(self) -> _Connection | None:
        preferred = self._preferred
        if not preferred:
            return None
        try:
            return self._open(*preferred)
        except OSError:
            self._preferred = None
            return None

    def _race(self, via_engine: bool):
        done: queue.Queue = queue.Queue()
        lock, state = threading.Lock(), {"over": False}

        def attempt(endpoint) -> None:
            try:
                conn = self._open(endpoint, via_engine)
            except OSError:
                done.put(None)
                return
            with lock:
                won, state["over"] = not state["over"], True
            if won:
                done.put((endpoint, conn))
            else:
                conn.close()
                done.put(None)

        for endpoint in ENDPOINTS:
            threading.Thread(target=attempt, args=(endpoint,), daemon=True).start()
        deadline = time.monotonic() + CONNECT_S
        for _ in ENDPOINTS:
            try:
                found = done.get(timeout=max(0.0, deadline - time.monotonic()))
            except queue.Empty:
                with lock:
                    late, state["over"] = state["over"], True
                # one that has just won is on its way into the queue
                while late:
                    if found := done.get():
                        return found
                return None
            if found:
                return found
        return None


class DnsProxy:
    """Plain DNS on 127.0.0.1 (UDP and TCP) for the engine, answered by the client."""

    def __init__(self, client: DohClient):
        self._client = client
        self._udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self._udp.bind(("127.0.0.1", 0))
        self.port = self._udp.getsockname()[1]
        self._tcp: socket.socket | None = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        try:
            self._tcp.bind(("127.0.0.1", self.port))
            self._tcp.listen(16)
        except OSError:
            self._tcp.close()
            self._tcp = None  # that TCP port is taken; UDP still works
        self._pool = ThreadPoolExecutor(MAX_LOOKUPS, "dns")
        self._free = threading.Semaphore(MAX_LOOKUPS)
        self._closed = False

    def start(self) -> None:
        threading.Thread(target=self._serve_udp, name="dns-udp", daemon=True).start()
        if self._tcp:
            threading.Thread(target=self._serve_tcp, name="dns-tcp", daemon=True).start()

    def close(self) -> None:
        self._closed = True
        self._udp.close()
        if self._tcp:
            self._tcp.close()
        self._pool.shutdown(wait=False, cancel_futures=True)

    def _run(self, job, *args) -> bool:
        """Over the limit a lookup is dropped and the engine asks a fallback server."""
        if not self._free.acquire(blocking=False):
            return False

        def work() -> None:
            try:
                job(*args)
            except OSError:
                pass
            finally:
                self._free.release()

        try:
            self._pool.submit(work)
            return True
        except RuntimeError:  # closed
            self._free.release()
            return False

    def _serve_udp(self) -> None:
        while not self._closed:
            try:
                query, sender = self._udp.recvfrom(4096)
            except OSError:
                if self._closed:
                    return
                continue  # Windows reports a closed asker here
            self._run(self._answer_udp, query, sender)

    def _answer_udp(self, query: bytes, sender) -> None:
        reply = self._client.query(query)
        if reply:
            self._udp.sendto(fit(reply, udp_limit(query)), sender)

    def _serve_tcp(self) -> None:
        while not self._closed:
            try:
                conn, _ = self._tcp.accept()
            except OSError:
                return
            conn.settimeout(10)
            if not self._run(self._answer_tcp, conn):
                conn.close()

    def _answer_tcp(self, conn: socket.socket) -> None:
        with conn, conn.makefile("rb") as f:
            while len(size := f.read(2)) == 2:
                query = f.read(int.from_bytes(size, "big"))
                reply = self._client.query(query)
                if not reply:
                    return
                conn.sendall(len(reply).to_bytes(2, "big") + reply)
