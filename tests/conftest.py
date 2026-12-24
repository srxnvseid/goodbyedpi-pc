import http.server
import threading

import pytest

from goodbyedpi_pc.files import Memory, Settings


@pytest.fixture(autouse=True)
def home(tmp_path, monkeypatch):
    monkeypatch.setenv("GOODBYEDPI_PC_HOME", str(tmp_path / "home"))
    return tmp_path / "home"


@pytest.fixture
def settings(home):
    return Settings()


@pytest.fixture
def memory(home):
    return Memory()


@pytest.fixture
def site():
    """A web server on this PC: pages[path] = (status, body). `drops` parts are cut half way,
    and `ranges` can be turned off."""
    pages, asked = {}, []

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            asked.append(self.path)
            status, body = pages.get(self.path, (404, b""))
            wanted, cut = self.headers.get("Range"), False
            if wanted and status == 200 and server.ranges:
                first, last = map(int, wanted.removeprefix("bytes=").split("-"))
                status, whole, body = 206, len(body), body[first:last + 1]
                server.parts.append((first, last))
                with lock:
                    cut = last > first and server.drops > 0
                    server.drops -= cut
            self.send_response(status)
            if status == 206:
                self.send_header("Content-Range", f"bytes {first}-{last}/{whole}")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body[:len(body) // 2] if cut else body)

        def log_message(self, *_):
            pass

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    server.pages, server.asked = pages, asked
    server.ranges, server.drops, server.parts, lock = True, 0, [], threading.Lock()
    server.url = f"http://127.0.0.1:{server.server_port}"
    yield server
    server.shutdown()
