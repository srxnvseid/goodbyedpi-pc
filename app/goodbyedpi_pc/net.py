"""Connections of the app itself: through the engine, or past it."""

from __future__ import annotations

import functools
import http.client
import random
import socket
import ssl
import struct
import urllib.request

from . import __version__

# WinDivert leaves connections from these local ports alone (engine/src/plat.h).
OWN_PORTS = range(28000, 34000)
USER_AGENT = f"GoodbyeDPI-PC/{__version__}"
_TLS = ssl.create_default_context()


def _bind_own(sock: socket.socket) -> None:
    for port in random.sample(OWN_PORTS, 20):
        try:
            sock.bind(("", port))
            return
        except OSError:
            continue
    raise OSError("no free local port")


def direct(ip: str, port: int, timeout: float) -> socket.socket:
    """A connection the engine never touches."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    try:
        sock.settimeout(timeout)
        _bind_own(sock)
        sock.connect((ip, port))
        return sock
    except BaseException:
        sock.close()
        raise


def _exactly(sock: socket.socket, n: int) -> bytes:
    out = b""
    while len(out) < n:
        part = sock.recv(n - len(out))
        if not part:
            raise OSError("engine closed the connection")
        out += part
    return out


def engine(socks_port: int, ip: str, port: int, timeout: float, trial: int = 0) -> socket.socket:
    """A connection through the engine; `trial` (Profile.trial) uses one profile's steps."""
    sock = socket.create_connection(("127.0.0.1", socks_port), timeout)
    try:
        sock.sendall(bytes((5, 2, 0, trial)) if trial else b"\x05\x01\x00")
        if _exactly(sock, 2) != b"\x05\x00":
            raise OSError("engine refused")
        sock.sendall(b"\x05\x01\x00\x01" + socket.inet_aton(ip) + struct.pack(">H", port))
        if _exactly(sock, 10)[1] != 0:
            raise OSError("engine could not connect")
        return sock
    except BaseException:
        sock.close()
        raise


def tls(sock: socket.socket, host: str) -> ssl.SSLSocket:
    """Handshake with a valid certificate for `host`, or an error."""
    try:
        return _TLS.wrap_socket(sock, server_hostname=host)
    except BaseException:
        sock.close()
        raise


class _OwnConnection(http.client.HTTPSConnection):
    def connect(self) -> None:
        error: OSError = OSError("no address")
        for *_, address in socket.getaddrinfo(self.host, self.port, socket.AF_INET, socket.SOCK_STREAM):
            try:
                self.sock = tls(direct(address[0], self.port, self.timeout), self.host)
                return
            except OSError as exc:
                error = exc
        raise error


class _OwnHandler(urllib.request.HTTPSHandler):
    def https_open(self, req):
        return self.do_open(functools.partial(_OwnConnection), req)


class _HttpsOnly(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        if not newurl.startswith("https://"):
            raise OSError("redirect to an unsafe address")
        return super().redirect_request(req, fp, code, msg, headers, newurl)


_NORMAL = urllib.request.build_opener(_HttpsOnly)
_DIRECT = urllib.request.build_opener(_OwnHandler, _HttpsOnly)


def open_url(url: str, headers: dict[str, str] | None = None, timeout: float = 15):
    """While protection is on, connections go through the engine by themselves. If
    that fails for a reason other than the server's answer, try once without it."""
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT} | (headers or {}))
    try:
        return _NORMAL.open(request, timeout=timeout)
    except urllib.request.HTTPError:
        raise
    except OSError:
        return _DIRECT.open(request, timeout=timeout)
