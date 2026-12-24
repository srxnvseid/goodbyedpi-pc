"""Encrypted DNS against a server on this PC that closes or ignores the first connections."""

import socket
import threading
import time

import pytest

from goodbyedpi_pc import dns

ANSWER = bytes(range(20))
QUERY = dns.build_query("example.com", 0x0102)


@pytest.fixture
def server():
    class Server(dns.DohClient):
        bad, silent, asked = 0, False, 0

        def _open(self, endpoint, via_engine):
            return dns._Connection(socket.create_connection(listener.getsockname()), "localhost")

    client, lock, kept = Server(), threading.Lock(), []

    def serve(conn):
        with conn, conn.makefile("rb") as f:
            while f.readline():
                while f.readline() not in (b"\r\n", b""):
                    pass
                with lock:
                    client.asked += 1
                    bad = client.asked <= client.bad
                if bad:
                    if client.silent:
                        time.sleep(3)
                    return
                conn.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: 20\r\n\r\n" + ANSWER)

    def accept():
        while True:
            try:
                conn, _ = listener.accept()
            except OSError:
                return
            kept.append(conn)
            threading.Thread(target=serve, args=(conn,), daemon=True).start()

    with socket.create_server(("127.0.0.1", 0)) as listener:
        threading.Thread(target=accept, daemon=True).start()
        yield client
        client.close()


def test_a_failed_lookup_is_asked_again(server):
    server.bad = 1
    assert server.query(QUERY) == b"\1\2" + ANSWER[2:]
    assert (server.asked, server.failed) == (2, 0)


def test_a_silent_server_leaves_time_for_the_second_try(server):
    server.bad, server.silent = 1, True
    start = time.monotonic()
    assert server.query(QUERY)
    assert time.monotonic() - start < 2  # the engine turns to plain DNS after 2.5 seconds


def test_it_gives_up_after_the_second_try(server):
    server.bad = 2
    assert server.query(QUERY) is None
    assert (server.asked, server.failed) == (2, 1)
