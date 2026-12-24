"""What the window shows and what its buttons do."""

from __future__ import annotations

import threading
import time
from pathlib import Path

from PySide6.QtCore import Property, QDate, QLocale, QObject, QTimer, QUrl, Signal, Slot
from PySide6.QtGui import QDesktopServices, QGuiApplication

from .. import __version__, log, news, profiles, protect, report, service, texts, updates
from ..files import Memory, Settings
from . import native

TERMS = 2  # raise it when a legal text changes in a way people must agree to again
LEGAL = Path(__file__).parent.parent / "legal"
LINKS = {
    "github": "https://github.com/srxnvseid",
    "linkedin": "https://www.linkedin.com/in/srxnvseid",
    "source": "https://github.com/srxnvseid/goodbyedpi-pc",
    "credits": "https://github.com/srxnvseid/goodbyedpi-pc#credits",
    "releases": updates.PAGE,
    "issues": "https://github.com/srxnvseid/goodbyedpi-pc/issues",
}
SWITCHES = ("encrypted_dns", "ipv6", "auto_update_check", "auto_download", "announcements", "include_prereleases",
            "host_split", "tlsrec", "disorder", "fake_on")
CUSTOM_VALUES = ("host_split", "tlsrec", "disorder", "fake_on", "split_pos", "fake_ttl")
IN_APP_REPEAT_S = 24 * 3600


class Controller(QObject):
    changed = Signal()
    ticked = Signal()
    said = Signal(str)  # one short line at the bottom of the window
    notify = Signal(str, str, str)  # title, text, what a click opens
    quitting = Signal()
    _later = Signal(object)  # run on the window's thread

    def __init__(self, settings=None, memory=None, protection=None):
        super().__init__()
        self.settings, self.memory = settings or Settings(), memory or Memory()
        self.settings.auto_once()
        self._later.connect(self._run)
        self.protection = protection or protect.Protection(
            self.settings, self.memory,
            changed=lambda: self._later.emit(self._refresh),
            problem=lambda what: self._later.emit(lambda: self._on_problem(what)))
        self._updates = updates.Updates(self.settings, self.memory)
        self._news = news.News(self.settings, self.memory)
        self._language = self.settings.get("language") or texts.for_windows(QLocale.system().name())
        self._t = texts.of(self._language)
        self._shown = False
        self._dialog: dict = {}
        self._online_busy = self._loading = False
        self._last_online = 0.0
        self._download: dict = {}
        self._cancel = threading.Event()
        self._ahead = ""  # the version on its way in the background
        self._cancel_ahead = threading.Event()
        self._hint = ""
        self._clock = QTimer(self, interval=1000)
        self._clock.timeout.connect(self.ticked)
        self._half_minute = QTimer(self, interval=30_000)
        self._half_minute.timeout.connect(self._on_timer)

    @Slot(object)
    def _run(self, job) -> None:
        job()

    def begin(self, hidden: bool) -> None:
        """After the window exists."""
        self._half_minute.start()
        if not self.termsAccepted:
            return
        if hidden:
            self.memory.set(resume=True)
        self._resume()
        self._tell_updated()
        self._go_online(foreground=not hidden)

    def _resume(self) -> None:
        if self.memory.get("resume", False):
            self.memory.set(resume=False)
            self.protection.turn_on()

    def close(self) -> None:
        self._half_minute.stop()
        self._cancel.set()
        self._cancel_ahead.set()
        self.protection.close()

    def _refresh(self) -> None:
        if self.protection.state == protect.ON and self._shown:
            self._clock.start()
        else:
            self._clock.stop()
        self.changed.emit()
        self.ticked.emit()

    def text(self, key: str, *values) -> str:
        return self._t[key].format(*values) if values else self._t[key]

    # --- texts ---

    @Property("QVariantMap", notify=changed)
    def t(self):
        return self._t

    @Property(str, notify=changed)
    def language(self):
        return self._language

    @Property("QVariantList", constant=True)
    def languages(self):
        return [{"value": k, "text": v} for k, v in texts.LANGUAGES.items()]

    @Slot(str)
    def setLanguage(self, code: str) -> None:
        if code in texts.LANGUAGES:
            self._language, self._t = code, texts.of(code)
            self.settings.set(language=code)
            self._refresh()

    # --- terms ---

    @Property(bool, notify=changed)
    def termsAccepted(self):
        return self.settings.get("terms") >= TERMS

    @Slot()
    def acceptTerms(self) -> None:
        self.settings.set(terms=TERMS, language=self._language)
        self._resume()
        self._refresh()
        self._go_online(foreground=True)

    @Slot(str, str, result="QVariantList")
    def legal(self, which: str, language: str):
        """One entry per heading, paragraph or list."""
        name = "terms" if which == "terms" else "privacy"
        code = language if language in texts.LANGUAGES else "az"
        text = (LEGAL / f"{name}.{code}.md").read_text(encoding="utf-8")
        return [part.strip() for part in text.split("\n\n") if part.strip()]

    # --- protection ---

    @Property(str, notify=changed)
    def state(self):
        return self.protection.state

    @Property(bool, notify=changed)
    def blocked(self):
        return self.protection.blocked

    @Property(str, notify=ticked)
    def detail(self):
        state = self.protection.state
        if state != protect.ON:
            return self.text("subtitle_starting" if state == protect.STARTING else "subtitle_off")
        total = int(time.monotonic() - self.protection.since)
        h, m, s = total // 3600, total % 3600 // 60, total % 60
        key = "subtitle_on_compat_format" if self.protection.compatibility else "subtitle_on_format"
        return self.text(key, f"{h}:{m:02}:{s:02}" if h else f"{m:02}:{s:02}")

    @Slot()
    def toggle(self) -> None:
        if self.protection.state == protect.OFF:
            self.protection.turn_on()
        else:
            self.protection.turn_off()

    def _on_problem(self, what: str) -> None:
        kind, _, name = what.partition(":")
        if kind == "clash" and name == "service":
            self._ask("clash", self.text("clash_title"), self.text("clash_service"),
                      self.text("clash_stop"), self.text("not_now"))
        elif kind == "clash":
            self._ask("info", self.text("clash_program_title"), self.text("clash_program", name), "",
                      self.text("close"))
        else:
            title = "problem_stopped_title" if kind == "stopped" else "problem_title"
            self._ask("info", self.text(title), self.text("problem_" + kind), "", self.text("close"))
        if not self._shown:
            self.notify.emit(self._dialog["title"], self._dialog["text"], "")

    # --- questions ---

    @Property("QVariantMap", notify=changed)
    def dialog(self):
        return self._dialog

    def _ask(self, kind: str, title: str, text: str, yes: str, no: str, **more) -> None:
        self._dialog = {"kind": kind, "title": title, "text": text, "yes": yes, "no": no} | more
        self._refresh()

    @Slot(bool)
    def answer(self, yes: bool) -> None:
        asked, self._dialog = self._dialog, {}
        self._refresh()
        if not asked or not yes:
            return
        if asked["kind"] == "clash":
            self._in_background(self._stop_old)
        elif asked["kind"] == "install":
            self._start_download(asked["tag"])
        elif asked["kind"] == "news":
            self.openUrl(asked["url"])

    def _stop_old(self) -> None:
        try:
            stopped = service.stop_old()
        except OSError as exc:
            log.add(f"the old service: {exc}")
            stopped = False
        log.add("the old service was stopped" if stopped else "the old service was left running")
        self._later.emit(self.protection.turn_on if stopped else lambda: self._on_problem("old_still"))

    # --- settings ---

    @Property("QVariantMap", notify=changed)
    def values(self):
        keys = (*SWITCHES, "bypass_mode", "dns_server", "split_pos", "fake_ttl", "excluded_apps")
        return {k: self.settings.get(k) for k in keys}

    @Property("QVariantList", notify=changed)
    def modes(self):
        return [{"value": m, "text": self._t["bypass_" + m], "detail": self._t[f"bypass_{m}_desc"]}
                for m in profiles.MODES]

    @Property("QVariantList", notify=changed)
    def dnsServers(self):
        return [{"value": s.id, "text": self._t["dns_" + s.id], "detail": s.label}
                for s in profiles.DNS_SERVERS.values()]

    @Property(str, notify=changed)
    def setup(self):
        """One line with the current technical setup."""
        t = self._t
        p = self.protection.profile or profiles.chosen(self.settings)
        parts = []
        if self.settings.get("bypass_mode") == profiles.AUTO:
            parts.append(f"{t['bypass_auto']}: {t['bypass_' + p.mode]}")
        parts.append(t["engine_host_split"] if p.host_split else self.text("engine_split_format", p.split_pos))
        if p.tlsrec:
            parts.append(t["engine_tlsrec"])
        if p.disorder:
            parts.append(t["engine_disorder"])
        parts.append(self.text("engine_fake_ttl_format", p.fake_ttl) if p.fake_on else t["engine_fake_off"])
        if p.vary:
            parts.append(t["engine_vary"])
        if self.settings.get("encrypted_dns"):
            parts.append(t["pref_encrypted_dns"])
        return " · ".join([*parts, "DNS " + profiles.dns_server(self.settings).label, t["engine_quic"]])

    @Slot(str, "QVariant")
    def setValue(self, key: str, value) -> None:
        if key in SWITCHES:
            value = bool(value)
        elif key in ("split_pos", "fake_ttl"):
            value = min(max(int(value), 1), 64)
        elif not (key == "bypass_mode" and value in profiles.MODES
                  or key == "dns_server" and value in profiles.DNS_SERVERS):
            return
        if value == self.settings.get(key):
            return
        self.settings.set(**{key: value})
        if self.protection.state == protect.ON and (key == "bypass_mode" or key in CUSTOM_VALUES):
            self.protection.mode_changed()
        if key == "auto_download" and not value:
            self._cancel_ahead.set()
        if key in ("auto_update_check", "auto_download", "announcements", "include_prereleases"):
            self._last_online = 0.0
            self._go_online(foreground=True)
        self._refresh()

    @Property(bool, constant=True)
    def canAutostart(self):
        return native.can_autostart()

    @Property(bool, notify=changed)
    def autostart(self):
        return native.autostart()

    @Slot(bool)
    def setAutostart(self, on: bool) -> None:
        native.set_autostart(on)
        self._refresh()

    @Slot(result="QVariantList")
    def openPrograms(self):
        chosen = {n.lower() for n in self.settings.get("excluded_apps")}
        return [n for n in native.open_programs() if n.lower() not in chosen]

    @Slot(str)
    def excludeProgram(self, name: str) -> None:
        """A file name, or the address of a file that was picked."""
        name = Path(QUrl(name).toLocalFile() or name).name
        have = self.settings.get("excluded_apps")
        if name.lower().endswith(".exe") and name.lower() not in {n.lower() for n in have}:
            self.settings.set(excluded_apps=sorted([*have, name], key=str.lower))
            self._refresh()

    @Slot(str)
    def includeProgram(self, name: str) -> None:
        self.settings.set(excluded_apps=[n for n in self.settings.get("excluded_apps") if n != name])
        self._refresh()

    @Slot(result=str)
    def report(self) -> str:
        return report.build(self.settings, self.protection)

    @Slot(str)
    def copy(self, text: str) -> None:
        QGuiApplication.clipboard().setText(text)
        self.said.emit(self._t["copied"])

    @Slot()
    def share(self) -> None:
        QGuiApplication.clipboard().setText(self.text("share_text", updates.PAGE + "/latest"))
        self.said.emit(self._t["share_copied"])

    @Slot(str)
    def openLink(self, which: str) -> None:
        self.openUrl(LINKS[which])

    @Slot(str)
    def openUrl(self, url: str) -> None:
        if url.startswith("https://"):
            QDesktopServices.openUrl(QUrl(url))

    # --- updates ---

    @Property(str, constant=True)
    def version(self):
        return __version__

    @Property("QVariantMap", notify=changed)
    def update(self):
        """The update that is ready, for the banner and the footer."""
        newest = self._updates.newest()
        if not newest:
            return {"tag": "", "banner": False, "text": "", "ready": False, "title": "", "action": ""}
        ready = self._updates.ready(newest)
        return {"tag": newest.tag, "banner": newest.tag != self.memory.get("dismissed_tag", ""), "ready": ready,
                "title": self.text("update_downloaded_format" if ready else "update_ready_format", newest.tag),
                "action": self._t["install_ok" if ready else "update_action_update"],
                "text": updates.first_line(newest.notes) or self._t["update_notif_body_default"]}

    @Slot()
    def dismissUpdate(self) -> None:
        self.memory.set(dismissed_tag=self.update["tag"])
        self._refresh()

    @Property("QVariantMap", notify=changed)
    def versions(self):
        """The Updates & versions page."""
        t, newest, error = self._t, self._updates.newest(), self._updates.error
        if self._loading:
            status, level = t["status_checking"], "plain"
        elif newest:
            status, level = t["status_update_available"], "good"
        elif error:
            status, level = t["status_offline"], "warn"
        else:
            status, level = t["status_up_to_date"], "good"
        shown = self._updates.releases()
        stable = next((r.tag for r in shown if not r.prerelease), "")
        return {"status": status, "level": level, "loading": self._loading,
                "empty": t["updates_loading"] if self._loading else t[error] if error else t["updates_empty"],
                "checked": self.text("updates_device_meta", self._when(self.memory.get("checked_at", 0.0))),
                "list": [self._release(r, stable) for r in shown],
                "download": self._download, "hint": self._hint}

    def _when(self, at: float) -> str:
        if not at:
            return self._t["updates_never_checked"]
        if time.time() - at < 60:
            return self._t["just_now"]
        return time.strftime("%d.%m.%Y %H:%M", time.localtime(at))

    def _size(self, n: int) -> str:
        return self.text("size_mb", f"{n / (1 << 20):.1f}")

    def _release(self, r: updates.Release, stable: str) -> dict:
        t, current = self._t, "v" + __version__
        newer = updates.is_newer(r.tag)
        if r.tag == current:
            label, level = t["chip_current"], "good"
        elif r.prerelease:
            label, level = t["chip_prerelease"], "warn"
        elif r.tag == stable:
            label, level = t["chip_latest"], "good"
        else:
            label, level = t["chip_newer"] if newer else "", "plain"
        if not updates.can_install():
            action = t["view_on_github"]
        elif newer:
            action = t["update_action_update"]
        else:
            action = t["reinstall"] if r.tag == current else self.text("switch_to_format", r.tag)
        date = QLocale(self._language).toString(QDate.fromString(r.date, "yyyy-MM-dd"), "d MMMM yyyy") if r.date else ""
        notes = updates.plain_notes(r.notes)
        lines = [x for x in notes.split("\n") if x.strip()]
        if len(lines) > 1 and lines[0].strip().endswith(r.tag):
            lines = lines[1:]
        return {"tag": r.tag, "label": label, "level": level, "newer": newer, "action": action,
                "meta": " · ".join(x for x in (date, self._size(r.size) if r.size else "") if x),
                "notes": notes, "preview": "\n".join(lines)}

    @Slot()
    def checkNow(self) -> None:
        if self._loading:
            return
        self._loading = True
        self._refresh()

        def done() -> None:
            self._loading = False
            self._refresh()

        def work() -> None:
            try:
                self._updates.check()
            finally:
                self._later.emit(done)

        self._in_background(work)

    @Slot(str)
    def install(self, tag: str) -> None:
        if self._download:
            return
        if not updates.can_install():
            self.openUrl(f"{updates.PAGE}/tag/{tag}")
        else:
            ready = tag == self.update["tag"] and self.update["ready"]
            self._ask("install", self.text("install_title", tag),
                      self._t["install_message_ready" if ready else "install_message"],
                      self._t["install_ok"], self._t["cancel"], tag=tag)

    @Slot()
    def cancelDownload(self) -> None:
        self._cancel.set()

    def _start_download(self, tag: str) -> None:
        release = next((r for r in self._updates.releases() if r.tag == tag), None)
        if not release or self._download:
            return
        if not updates.can_install():
            self.openUrl(release.page)
            return
        if self._ahead and self._ahead != tag:
            self._cancel_ahead.set()  # another version was chosen
        self._cancel.clear()
        self._hint = ""

        def work() -> None:
            hint, installer = "", None
            try:
                installer = self._updates.download(release, self._progress(tag), self._cancel)
                self.memory.set(resume=self.protection.state == protect.ON)
                if installer.run():
                    self._later.emit(self.quitting.emit)
                    return  # the file stays locked until this program has ended
                hint = "install_permission_denied"
            except updates.Cancelled:
                pass
            except updates.UpdateError as exc:
                hint = exc.what
            except OSError as exc:
                log.add(f"the installer did not start: {exc}")
                hint = "install_permission_denied"
            if installer:
                installer.close()
            self.memory.set(resume=False)
            self._later.emit(lambda: self._end_download(hint))

        self._set_download(tag, 0, release.size)
        self._in_background(work)

    def _progress(self, tag: str):
        """Shown while the person waits for this version, also when it had started in the background."""
        last = [0.0]

        def show(size: int, total: int) -> None:
            if self._download.get("tag") == tag:
                self._set_download(tag, size, total)

        def progress(size: int, total: int) -> None:
            now = time.monotonic()
            if now - last[0] > 0.1:
                last[0] = now
                self._later.emit(lambda: show(size, total))

        return progress

    def _download_ahead(self) -> None:
        """Fetch a new version before telling about it, so that only the installation is left."""
        newest, now = self._updates.newest(), time.time()
        if (not newest or self._ahead or self._download or not updates.can_install() or self._updates.ready(newest)
                or not (self.settings.get("auto_update_check") and self.settings.get("auto_download"))):
            return
        if (newest.tag == self.memory.get("ahead_tag", "")
                and not updates.is_due(now, self.memory.get("ahead_at", 0.0), updates.DOWNLOAD_AGAIN_S)):
            return
        self.memory.set(ahead_tag=newest.tag, ahead_at=now)
        self._ahead = newest.tag
        self._cancel_ahead = cancelled = threading.Event()

        def done() -> None:
            self._ahead = ""
            self._tell()

        def work() -> None:
            try:
                self._updates.download_ahead(newest, self._progress(newest.tag), cancelled)
                log.add("an update was downloaded")
            except updates.Cancelled:
                pass
            except (updates.UpdateError, OSError) as exc:
                log.add(f"an update was not downloaded: {getattr(exc, 'what', type(exc).__name__)}")
            finally:
                self._later.emit(done)

        self._in_background(work)

    def _set_download(self, tag: str, size: int, total: int) -> None:
        share = size / total if total else 0
        self._download = {
            "tag": tag, "title": self.text("downloading_format", tag), "share": share,
            "text": self.text("download_progress_format", int(share * 100), self._size(size), self._size(total))}
        self._refresh()

    def _end_download(self, hint: str) -> None:
        self._download, self._hint = {}, self._t[hint] if hint else ""
        self._refresh()

    # --- notifications ---

    @Property("QVariantList", notify=changed)
    def notices(self):
        """What is current now, so nothing old piles up."""
        out = []
        if tag := self.update["tag"]:
            out.append({"kind": "update", "title": self.update["title"],
                        "text": self.update["text"], "action": self.update["action"], "url": ""})
        if m := self._news.message(self._language):
            out.append({"kind": "news", "title": m.title, "text": m.text,
                        "action": self._t["news_open"] if m.url else "", "url": m.url})
        return out

    @Property(bool, notify=changed)
    def unread(self):
        m, tag = self._news.message(self._language), self.update["tag"]
        return bool(m and m.id > self.memory.get("news_read", 0) or tag and tag != self.memory.get("update_read", ""))

    @Slot()
    def markRead(self) -> None:
        if m := self._news.message(self._language):
            self._news.mark_shown(m)
            self.memory.set(news_read=m.id)
        self.memory.set(update_read=self.update["tag"])
        self._refresh()

    @Slot(bool)
    def setShown(self, shown: bool) -> None:
        self._shown = shown
        self._refresh()
        if shown and self.termsAccepted:
            self._go_online(foreground=True)
            self._show_in_app()

    def _on_timer(self) -> None:
        if self.termsAccepted:
            self._go_online(foreground=False)

    def _go_online(self, foreground: bool) -> None:
        """Every 5 minutes with protection on, 15 without, and when the window opens."""
        if foreground:
            wait = updates.FOREGROUND_S
        else:
            wait = updates.PROTECTED_S if self.protection.state == protect.ON else updates.BACKGROUND_S
        versions = self.settings.get("auto_update_check")
        if (self._online_busy or not (versions or self.settings.get("announcements"))
                or not updates.is_due(time.time(), self._last_online, wait)):
            return
        self._online_busy, self._last_online = True, time.time()

        def work() -> None:
            try:
                if versions:
                    self._updates.probe()
                self._news.check()
            finally:
                self._later.emit(self._after_online)

        self._in_background(work)

    def _after_online(self) -> None:
        self._online_busy = False
        self._download_ahead()
        self._tell()

    def _tell_updated(self) -> None:
        before = self.memory.get("seen_version", "")
        if before != __version__:
            self.memory.set(seen_version=__version__)
            if before and updates.is_newer(__version__, before):
                self.notify.emit(self.text("updated_format", f"GoodbyeDPI PC v{__version__}"),
                                 self._t["updated_text"], "updates")

    def _tell(self) -> None:
        self._refresh()
        self._show_in_app()
        if not native.notifications_allowed():
            return
        tag = self.update["tag"]
        if tag and not self._ahead and not self._shown and tag != self.memory.get("notified_tag", ""):
            self.memory.set(notified_tag=tag)
            title = "update_downloaded_format" if self.update["ready"] else "update_ready_format"
            self.notify.emit(self.text(title, f"GoodbyeDPI PC {tag}"), self.update["text"], "updates")
        if m := self._news.unshown(self._language):
            self._news.mark_shown(m)
            self.notify.emit(m.title, m.text, m.url)

    def _show_in_app(self) -> None:
        """When Windows would not show a notification, the window does."""
        if not self._shown or self._dialog or native.notifications_allowed():
            return
        if m := self._news.unshown(self._language):
            self._news.mark_shown(m)
            self._ask("news", m.title, m.text, self._t["news_open"] if m.url else "", self._t["close"], url=m.url)
            return
        tag, now = self.update["tag"], time.time()
        if tag and not self._ahead and (tag != self.memory.get("in_app_tag", "")
                    or updates.is_due(now, self.memory.get("in_app_at", 0.0), IN_APP_REPEAT_S)):
            self.memory.set(in_app_tag=tag, in_app_at=now)
            self._ask("install", self.update["title"], self.update["text"],
                      self.update["action"], self._t["update_later"], tag=tag)

    @staticmethod
    def _in_background(work) -> None:
        threading.Thread(target=work, daemon=True).start()
