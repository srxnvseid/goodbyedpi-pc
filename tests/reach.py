"""How far away a site is, measured without the engine."""

import socket
import ssl
from concurrent.futures import ThreadPoolExecutor


def _hello(host: str) -> bytes:
    out = ssl.MemoryBIO()
    tls = ssl.create_default_context().wrap_bio(ssl.MemoryBIO(), out, server_hostname=host)
    try:
        tls.do_handshake()
    except ssl.SSLWantReadError:
        pass
    return out.read()


def arrives(address: str, host: str, hops: int) -> bool:
    """Does the site answer a TLS hello that may travel only this many hops? Asked on an open
    connection, like the decoy: some networks count the hops of the opening packet only. Each
    connection can take its own path, some shorter, so one that arrives is enough."""
    def once(_) -> bool:
        try:
            with socket.create_connection((address, 443), 4) as s:
                s.setsockopt(socket.IPPROTO_IP, socket.IP_TTL, hops)
                s.settimeout(2)
                s.sendall(_hello(host))
                return bool(s.recv(1))
        except OSError:
            return False

    with ThreadPoolExecutor(8) as pool:
        return any(pool.map(once, range(8)))
