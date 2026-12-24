"""New versions of this app from its own GitHub releases, and going back to an older one."""

from __future__ import annotations

import ctypes
import hashlib
import json
import re
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.parse
from ctypes import wintypes
from dataclasses import dataclass
from http.client import HTTPException
from pathlib import Path

from . import __version__, net
from .files import app_home

REPO = "srxnvseid/goodbyedpi-pc"
PAGE = f"https://github.com/{REPO}/releases"
API = f"https://api.github.com/repos/{REPO}/releases?per_page=30"
FEED = f"{PAGE}.atom"
CHECKSUMS = "SHA256SUMS.txt"
MAX_SHOWN, MAX_SIZE = 20, 300_000_000
PARTS, TRIES, PAUSE = 8, 4, 1  # the pause is in seconds and grows with every try

BACKGROUND_S = 15 * 60  # without protection
PROTECTED_S = 5 * 60  # while protection is on
FULL_CHECK_S = 12 * 3600
FOREGROUND_S = 60
DOWNLOAD_AGAIN_S = 30 * 60  # after a download in the background that failed

_VERSION = re.compile(r"v?(\d+)\.(\d+)\.(\d+)(?:-([0-9A-Za-z.-]+))?")


class UpdateError(Exception):
    """.what is the name of a text for the person."""

    def __init__(self, what: str):
        super().__init__(what)
        self.what = what


class Cancelled(Exception):
    pass


def order(tag: str) -> tuple | None:
    """A key to compare versions with; a pre-release comes before its release."""
    m = _VERSION.fullmatch(tag)
    if not m:
        return None
    pre = tuple((0, int(p), "") if p.isdigit() else (1, 0, p) for p in m[4].split(".")) if m[4] else ()
    return int(m[1]), int(m[2]), int(m[3]), not m[4], pre


def is_newer(tag: str, than: str = __version__) -> bool:
    a, b = order(tag or ""), order(than)
    return bool(a and b and a > b)


@dataclass(frozen=True)
class Release:
    tag: str
    notes: str = ""
    date: str = ""
    prerelease: bool = False
    size: int = 0

    @property
    def file(self) -> str:
        return f"GoodbyeDPI-PC-Setup-{self.tag.removeprefix('v')}.exe"

    @property
    def page(self) -> str:
        return f"{PAGE}/tag/{self.tag}"

    def asset(self, name: str) -> str:
        return f"{PAGE}/download/{self.tag}/{name}"


def parse(text: str) -> list[Release]:
    """Published releases that have an installer."""
    out = []
    for item in json.loads(text):
        tag = item.get("tag_name") or ""
        if item.get("draft") or not order(tag):
            continue
        release = Release(tag, item.get("body") or "", (item.get("published_at") or "")[:10],
                          bool(item.get("prerelease")))
        for asset in item.get("assets") or []:
            if asset.get("name") == release.file:
                out.append(Release(tag, release.notes, release.date, release.prerelease, asset.get("size") or 0))
    return out


def feed_tags(xml: str) -> list[str]:
    found = (urllib.parse.unquote(t) for t in re.findall(r"/releases/tag/([^\"<>\s?#]+)", xml))
    return [t for t in dict.fromkeys(found) if order(t)]


def with_feed(known: list[Release], tags: list[str]) -> list[Release]:
    """GitHub limits its API per address, which many people can share, so an update
    must stay installable from the feed alone."""
    have = {r.tag for r in known}
    return [Release(t, prerelease="-" in t) for t in tags if t not in have] + known


def visible(releases: list[Release], prereleases: bool) -> list[Release]:
    shown = [r for r in releases if prereleases or not r.prerelease]
    return sorted(shown, key=lambda r: order(r.tag), reverse=True)[:MAX_SHOWN]


def plain_notes(body: str) -> str:
    lines = []
    for line in body.splitlines():
        if line.strip().startswith("<!--"):
            continue
        line = re.sub(r"^#{1,6}\s*", "", line.rstrip())
        line = re.sub(r"^\s*[-*+]\s+", "• ", line)
        line = re.sub(r"\*\*|__|`", "", line)
        lines.append(re.sub(r"\[([^\]]+)]\([^)]*\)", r"\1", line))
    return re.sub(r"\n{3,}", "\n\n", "\n".join(lines)).strip()


def first_line(body: str) -> str:
    kept = [x for x in body.splitlines() if x.strip() and not x.lstrip().startswith(("#", "```", "<!--"))]
    return plain_notes(kept[0]).lstrip("•> ").strip() if kept else ""


def checksums(text: str) -> dict[str, str]:
    out = {}
    for line in text.splitlines():
        if m := re.fullmatch(r"([0-9a-fA-F]{64})\s+\*?(.+)", line.strip()):
            out[m[2].strip().rpartition("/")[2]] = m[1].lower()
    return out


def is_due(now: float, last: float, interval: float) -> bool:
    return last <= 0 or now < last or now - last >= interval


def can_install() -> bool:
    """Only a copy made by the installer can replace itself."""
    return bool(getattr(sys, "frozen", False)) and (Path(sys.executable).parent / "unins000.exe").exists()


def _write(out, block: bytes) -> None:
    try:
        out.write(block)
    except OSError as exc:
        raise UpdateError("error_storage") from exc


def _fetch(url: str, path: Path, progress, cancelled: threading.Event) -> None:
    """GitHub can be slow for one connection, so the file comes in several parts at once."""
    with net.open_url(url, {"Range": "bytes=0-0"}, timeout=30) as response:
        whole = re.fullmatch(r"bytes 0-0/(\d+)", response.headers.get("Content-Range") or "")
        size = int(whole[1] if whole else response.headers.get("Content-Length") or 0)
        if size > MAX_SIZE:
            raise UpdateError("error_checksum")
        try:
            with open(path, "wb") as out:
                out.truncate(size)
        except OSError as exc:
            raise UpdateError("error_storage") from exc
        if not whole:  # the server only sends the file in one piece
            _read_whole(response, path, size, progress, cancelled)
            return

    stop, lock, done, problems = threading.Event(), threading.Lock(), 0, []
    step = -(-size // PARTS)

    def add(count: int) -> None:
        nonlocal done
        with lock:
            done += count
            progress(done, size)

    def run(first: int) -> None:
        try:
            _read_part(url, path, first, min(first + step, size) - 1, add, lambda: stop.is_set() or cancelled.is_set())
        except Exception as exc:
            problems.append(exc)
            stop.set()

    # daemon threads, so that quitting never waits for a download
    threads = [threading.Thread(target=run, args=(first,), daemon=True) for first in range(0, size, step or 1)]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()
    if cancelled.is_set():
        raise Cancelled
    if problems:
        raise problems[0]


def _read_whole(response, path: Path, total: int, progress, cancelled: threading.Event) -> None:
    size = 0
    with open(path, "wb") as out:
        while block := response.read1(1 << 18):
            if cancelled.is_set():
                raise Cancelled
            size += len(block)
            if size > MAX_SIZE:
                raise UpdateError("error_checksum")
            _write(out, block)
            progress(size, total)
    if total and size != total:
        raise UpdateError("error_network")


def _read_part(url: str, path: Path, first: int, last: int, add, stopped) -> None:
    """One piece of the file. After a dropped connection it goes on from the last byte."""
    at, tries = first, 0
    with open(path, "r+b") as out:
        out.seek(at)
        while at <= last:
            try:
                with net.open_url(url, {"Range": f"bytes={at}-{last}"}, timeout=15) as response:
                    if not (response.headers.get("Content-Range") or "").startswith(f"bytes {at}-"):
                        raise OSError("not the part that was asked for")
                    while at <= last:
                        if stopped():
                            return
                        block = response.read1(min(1 << 16, last - at + 1))
                        if not block:
                            raise OSError("the connection was closed early")
                        _write(out, block)
                        at, tries = at + len(block), 0
                        add(len(block))
            except (OSError, HTTPException):
                tries += 1
                if tries == TRIES:
                    raise
                end = time.monotonic() + tries * PAUSE
                while time.monotonic() < end:
                    if stopped():
                        return
                    time.sleep(0.05)


class Updates:
    """Blocking; the window calls it from other threads."""

    def __init__(self, settings, memory):
        self.settings, self.memory = settings, memory
        self._lock, self._file = threading.Lock(), threading.Lock()
        self.error = ""
        try:
            self._known = [Release(**r) for r in memory.get("releases", [])]
        except TypeError:
            self._known = []

    def releases(self) -> list[Release]:
        known = with_feed(self._known, self.memory.get("feed_tags", []))
        return visible(known, self.settings.get("include_prereleases"))

    def newest(self) -> Release | None:
        found = self.releases()
        return found[0] if found and is_newer(found[0].tag) else None

    def probe(self) -> None:
        """The small feed does not count against the API limit. The full list is only
        read when the feed shows something new, or twice a day."""
        with self._lock:
            now = time.time()
            headers = {"Accept": "application/atom+xml"}
            if self.memory.get("feed_tags") and (etag := self.memory.get("feed_etag", "")):
                headers["If-None-Match"] = etag
            try:
                with net.open_url(FEED, headers) as response:
                    xml = response.read(2 << 20).decode("utf-8", "replace")
                    self.memory.set(feed_tags=feed_tags(xml), feed_etag=response.headers.get("ETag") or "")
            except urllib.error.HTTPError as exc:
                exc.close()  # 304: nothing new
            except OSError:
                pass
            self.memory.set(probed_at=now)
            unread = {t for t in self.memory.get("feed_tags", []) if is_newer(t)} - {r.tag for r in self._known}
            if unread or is_due(now, self.memory.get("checked_at", 0.0), FULL_CHECK_S):
                self._check(now)

    def check(self) -> None:
        with self._lock:
            self._check(time.time())

    def _check(self, now: float) -> None:
        headers = {"Accept": "application/vnd.github+json"}
        if self._known and (etag := self.memory.get("api_etag", "")):
            headers["If-None-Match"] = etag
        try:
            with net.open_url(API, headers) as response:
                self._known = parse(response.read(8 << 20).decode("utf-8", "replace"))
                self.memory.set(releases=[vars(r) for r in self._known],
                                api_etag=response.headers.get("ETag") or "")
            self.error = ""
        except urllib.error.HTTPError as exc:
            exc.close()
            self.error = {304: "", 403: "updates_error_rate_limited", 429: "updates_error_rate_limited"}.get(
                exc.code, "updates_error_offline")
        except (OSError, ValueError):
            self.error = "updates_error_offline"
        if not self.error:
            self.memory.set(checked_at=now)

    def ready(self, release: Release) -> bool:
        """Downloaded earlier. The file is checked again before it runs."""
        return self.memory.get("ready_tag", "") == release.tag and (app_home() / "updates" / release.file).exists()

    def download_ahead(self, release: Release, progress, cancelled: threading.Event) -> None:
        self.download(release, progress, cancelled).close()
        self.memory.set(ready_tag=release.tag)

    def download(self, release: Release, progress, cancelled: threading.Event) -> "Installer":
        """One at a time: waits for a download in the background, and then uses its file."""
        while not self._file.acquire(timeout=0.1):
            if cancelled.is_set():
                raise Cancelled
        try:
            return self._download(release, progress, cancelled)
        finally:
            self._file.release()

    def _download(self, release: Release, progress, cancelled: threading.Event) -> "Installer":
        folder = app_home() / "updates"
        folder.mkdir(parents=True, exist_ok=True)
        target = folder / release.file
        try:
            with net.open_url(release.asset(CHECKSUMS), timeout=30) as response:
                expected = checksums(response.read(1 << 16).decode("utf-8", "replace")).get(release.file)
        except urllib.error.HTTPError as exc:
            exc.close()
            raise UpdateError("sha_missing") from exc
        except OSError as exc:
            raise UpdateError("error_network") from exc
        if not expected:
            raise UpdateError("sha_missing")
        if target.exists():
            try:
                return Installer(target, expected)
            except UpdateError:
                pass  # not the published file: download it again
        for old in folder.glob("GoodbyeDPI-PC-Setup-*"):
            old.unlink(missing_ok=True)
        try:
            _fetch(release.asset(release.file), target, progress, cancelled)
            return Installer(target, expected)
        except (OSError, HTTPException) as exc:
            target.unlink(missing_ok=True)
            raise UpdateError("error_network") from exc
        except (Cancelled, UpdateError):
            target.unlink(missing_ok=True)
            raise


class Installer:
    """The checked file. It stays open so that nobody can change it between the check
    and the moment Windows starts it."""

    def __init__(self, path: Path, sha256: str):
        k32 = ctypes.WinDLL("kernel32", use_last_error=True)
        k32.CreateFileW.restype = wintypes.HANDLE
        k32.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID,
                                    wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
        k32.CloseHandle.argtypes = [wintypes.HANDLE]
        self.path, self._k32 = path, k32
        self._handle = k32.CreateFileW(str(path), 0x80000000, 1, None, 3, 0, None)  # others may only read
        if self._handle == wintypes.HANDLE(-1).value:
            raise UpdateError("error_storage")
        with open(path, "rb") as f:
            if hashlib.file_digest(f, "sha256").hexdigest() != sha256:
                self.close()
                raise UpdateError("error_checksum")

    def close(self) -> None:
        self._k32.CloseHandle(self._handle)

    def run(self) -> bool:
        """Windows asks for permission. Then the installer closes this app, so we only
        get to return True when it had nothing to close, and False when the person said no.
        Not started as administrator by us: the installer must know who to start the new app for."""
        command = [str(self.path), "/SILENT", "/SUPPRESSMSGBOXES", "/NORESTART", "/RELAUNCH=1"]
        return subprocess.run(command, cwd=self.path.parent).returncode == 0
