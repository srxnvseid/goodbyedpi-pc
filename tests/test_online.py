"""Updates and messages, against a web server on this PC. Never the real ones."""

import hashlib
import json
import threading
import time

import pytest

from goodbyedpi_pc import news, updates


def release(tag, body="", **more):
    name = f"GoodbyeDPI-PC-Setup-{tag[1:]}.exe"
    return {"tag_name": tag, "body": body, "published_at": "2026-12-24T10:00:00Z",
            "assets": [{"name": name, "size": 5}]} | more


@pytest.fixture
def github(site, monkeypatch):
    monkeypatch.setattr(updates, "PAGE", site.url + "/releases")
    monkeypatch.setattr(updates, "FEED", site.url + "/feed")
    monkeypatch.setattr(updates, "API", site.url + "/api")
    monkeypatch.setattr(updates, "__version__", "0.1.0")
    return site


def feed(*tags):
    return 200, "".join(f'<link href="https://github.com/x/y/releases/tag/{t}"/>' for t in tags).encode()


def test_order():
    tags = ["v0.1.0", "v0.10.0", "v0.2.0-rc.2", "v0.2.0", "v0.2.0-rc.10"]
    assert sorted(tags, key=updates.order) == ["v0.1.0", "v0.2.0-rc.2", "v0.2.0-rc.10", "v0.2.0", "v0.10.0"]
    assert updates.order("latest") is None and not updates.is_newer("latest")


def test_new_version_is_found(github, settings, memory):
    github.pages["/feed"] = feed("v0.1.0", "v0.3.0-rc.1", "v0.2.0")
    github.pages["/api"] = 200, json.dumps([
        release("v0.3.0-rc.1", prerelease=True), release("v0.2.0", "## New\n- **Faster**"),
        release("v0.1.0"), release("v9.9.9", draft=True), release("v8.0.0", assets=[])]).encode()
    u = updates.Updates(settings, memory)
    u.probe()
    assert u.newest().tag == "v0.2.0" and updates.first_line(u.newest().notes) == "Faster"
    settings.set(include_prereleases=True)
    assert u.newest().tag == "v0.3.0-rc.1"
    github.asked.clear()
    u.probe()
    assert github.asked == ["/feed"]  # nothing new: the limited API is left alone
    assert updates.Updates(settings, memory).newest().tag == "v0.3.0-rc.1"  # after a restart


def test_update_without_the_api(github, settings, memory):
    github.pages["/feed"] = feed("v0.2.0")
    github.pages["/api"] = 403, b""
    u = updates.Updates(settings, memory)
    u.probe()
    assert u.newest().tag == "v0.2.0" and u.error == "updates_error_rate_limited"


def test_download_is_checked(github, settings, memory):
    r, u = updates.Release("v0.2.0"), updates.Updates(settings, memory)
    base, data = "/releases/download/v0.2.0/", b"setup" * 1000
    github.pages[base + r.file] = 200, data

    def get(cancel=threading.Event()):
        return u.download(r, lambda *_: None, cancel)

    with pytest.raises(updates.UpdateError, match="sha_missing"):
        get()
    github.pages[base + "SHA256SUMS.txt"] = 200, f"{'0' * 64}  {r.file}\n".encode()
    with pytest.raises(updates.UpdateError, match="error_checksum"):
        get()
    github.pages[base + "SHA256SUMS.txt"] = 200, f"{hashlib.sha256(data).hexdigest()} *{r.file}\n".encode()
    installer = get()
    assert installer.path.read_bytes() == data
    with pytest.raises(OSError):
        installer.path.write_bytes(b"other")  # locked until it runs
    installer.close()
    github.asked.clear()
    get().close()
    assert github.asked == [base + "SHA256SUMS.txt"]  # the finished file is used again
    installer.path.write_bytes(b"other")
    get().close()
    assert installer.path.read_bytes() == data
    installer.path.unlink()
    stop = threading.Event()
    stop.set()
    with pytest.raises(updates.Cancelled):
        get(stop)
    assert not installer.path.exists()


@pytest.fixture
def big(github, monkeypatch):
    """A release in parts, on the web server of this PC."""
    monkeypatch.setattr(updates, "PAUSE", 0)
    r, base = updates.Release("v0.2.0"), "/releases/download/v0.2.0/"
    github.data = bytes(range(251)) * 4001
    github.pages[base + r.file] = 200, github.data
    github.pages[base + "SHA256SUMS.txt"] = 200, f"{hashlib.sha256(github.data).hexdigest()}  {r.file}\n".encode()

    def get(progress=lambda *_: None, cancel=None):
        installer = updates.Updates(None, FakeMemory()).download(r, progress, cancel or threading.Event())
        installer.close()
        return installer.path.read_bytes()

    github.get = get
    return github


class FakeMemory:
    def get(self, _, default=None):
        return default


def test_a_download_ahead_is_waited_for(big, settings, memory):
    r, u, begun, go = updates.Release("v0.2.0"), updates.Updates(settings, memory), threading.Event(), threading.Event()

    def progress(*_):
        begun.set()
        go.wait(5)

    assert not u.ready(r)
    ahead = threading.Thread(target=u.download_ahead, args=(r, progress, threading.Event()))
    ahead.start()
    assert begun.wait(5)
    stop = threading.Event()
    stop.set()
    with pytest.raises(updates.Cancelled):  # the person can stop waiting
        u.download(r, lambda *_: None, stop)
    go.set()
    installer = u.download(r, lambda *_: None, threading.Event())
    ahead.join(5)
    assert installer.path.read_bytes() == big.data and len(big.parts) == updates.PARTS + 1
    installer.close()
    assert u.ready(r) and not u.ready(updates.Release("v0.3.0"))


def test_parts_are_joined(big):
    seen = []
    assert big.get(lambda *a: seen.append(a)) == big.data
    assert len(big.parts) == updates.PARTS + 1  # one more to learn the size
    assert seen[-1] == (len(big.data), len(big.data)) and seen == sorted(seen)


def test_a_dropped_part_goes_on(big):
    big.drops = 5
    assert big.get() == big.data
    assert len(big.parts) == updates.PARTS + 1 + 5


def test_a_server_without_parts(big):
    big.ranges = False
    assert big.get() == big.data and not big.parts


def test_a_lost_download(big, home):
    big.drops = 10_000
    path = next(p for p in big.pages if p.endswith(".exe"))

    def gone(size, _):
        big.pages[path] = 503, b""

    with pytest.raises(updates.UpdateError, match="error_network"):
        big.get(gone)
    assert not list((home / "updates").glob("*.exe"))


def test_cancel_in_the_middle(big, home):
    stop = threading.Event()
    with pytest.raises(updates.Cancelled):
        big.get(lambda *_: stop.set(), stop)
    assert not list((home / "updates").glob("*.exe"))


def message(**more):
    return json.dumps({"id": 5, "title": {"az": "Salam", "en": "Hello"}, "text": {"az": "Mətn"},
                       "url": "https://example.com", "expires_at": int(time.time()) + 100} | more)


def test_message_rules():
    m = news.parse(message(), "en")
    assert (m.title, m.text, m.url) == ("Hello", "Mətn", "https://example.com")
    assert news.parse(message(), "ru").title == "Salam"
    assert news.parse(message(url="http://example.com"), "az").url == ""
    assert len(news.parse(message(title={"az": "x" * 500}), "az").title) == 100
    for nothing in ("{}", "", "[]", "null", message(id=0), message(title={}), message(title="x")):
        assert news.parse(nothing, "az") is None


def test_message_is_shown_once_and_can_be_withdrawn(site, settings, memory):
    n = news.News(settings, memory, site.url + "/a.json")
    n.check()
    assert n.message("az") is None
    site.pages["/a.json"] = 200, message().encode()
    n.check()
    m = n.unshown("az")
    n.mark_shown(m)
    assert n.unshown("az") is None and n.message("az") == m
    site.pages["/a.json"] = 200, message(id=6, expires_at=1).encode()
    n.check()
    assert n.message("az") is None
    site.pages["/a.json"] = 200, message(id=7).encode()
    n.check()
    assert n.unshown("az").id == 7
    site.pages["/a.json"] = 200, b"{}"
    n.check()
    assert n.message("az") is None
    site.pages["/a.json"] = 200, message(id=8, text={"az": "x" * 40000}).encode()
    n.check()
    assert n.message("az") is None  # too large
    settings.set(announcements=False)
    site.asked.clear()
    n.check()
    assert site.asked == []
