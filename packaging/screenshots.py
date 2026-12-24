"""Draws every screen with made-up data, without the engine and without the internet:
python packaging/screenshots.py <folder> [language]"""

from __future__ import annotations

import json
import os
import sys
import tempfile
import time
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).parent.parent / "app"))
os.environ["GOODBYEDPI_PC_HOME"] = tempfile.mkdtemp()

from PySide6.QtCore import QObject, Qt  # noqa: E402

from goodbyedpi_pc import profiles, updates  # noqa: E402
from goodbyedpi_pc.pipe import EngineError  # noqa: E402
from goodbyedpi_pc.ui import app as ui  # noqa: E402
from goodbyedpi_pc.ui.controller import Controller  # noqa: E402


class NoEngine:
    def network(self):
        raise EngineError(2)


def main(folder: Path, language: str) -> int:
    folder.mkdir(parents=True, exist_ok=True)
    qt = ui.application()
    warnings: list[str] = []
    ui.qInstallMessageHandler(lambda kind, where, text: warnings.append(text))
    fake = SimpleNamespace(state="off", since=0.0, profile=None, compatibility=False, blocked=False, doh=None,
                           engine=NoEngine(), mode_changed=lambda: None)
    c = Controller(protection=fake)
    c._go_online = lambda foreground: None
    c.checkNow = lambda: None
    c.setLanguage(language)
    engine = ui.load(c)
    window = engine.rootObjects()[0]
    window.setFlag(Qt.WindowType.WindowDoesNotAcceptFocus)
    window.setPosition(-3000, 100)
    window.show()

    def wait(seconds: float) -> None:
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            qt.processEvents()
            time.sleep(0.005)

    def shot(name: str) -> None:
        wait(0.4)
        window.grabWindow().save(str(folder / f"{name}-{language}.png"))

    def page(*trail: str) -> None:
        window.setProperty("trail", list(trail))
        wait(0.1)

    def scroll(share: float) -> None:
        for item in window.findChildren(QObject):
            if item.property("contentY") is not None and item.property("contentHeight") > 700:
                item.setProperty("contentY", share * max(0, item.property("contentHeight") - item.property("height")))

    shot("terms")
    c.acceptTerms()
    shot("home-off")
    fake.state = "starting"
    c._refresh()
    shot("home-starting")
    fake.state, fake.since, fake.profile = "on", time.monotonic() - 754, profiles.preset("fast")
    c._refresh()
    shot("home-on")
    c.memory.set(checked_at=time.time() - 3600, news=json.dumps({
        "id": 3, "title": {"az": "Yeni il mübarək", "en": "Happy new year", "ru": "С Новым годом"},
        "text": {"az": "Yanvarda yeni versiya gəlir.", "en": "A new version comes in January.",
                 "ru": "В январе выйдет новая версия."}, "url": "https://example.com", "expires_at": 4e9}))
    notes = "## v9.1.0\n- **Faster** start\n- Fixes for Wi-Fi changes\n- Smaller download\n- And more\n- Thanks"
    c._updates._known = [updates.Release("v9.1.0", notes, "2026-12-24", False, 34_000_000),
                         updates.Release("v0.1.0", "- First version", "2026-12-20", False, 33_000_000)]
    c._refresh()
    shot("home-update")
    page("updates")
    shot("updates")
    c._set_download("v9.1.0", 12_000_000, 34_000_000)
    shot("updates-download")
    c._end_download("error_checksum")
    page("notices")
    shot("notices")
    c.settings.set(excluded_apps=["game.exe"])
    page("settings")
    shot("settings-1")
    scroll(.5)
    shot("settings-2")
    c.settings.set(bypass_mode="custom")
    c._refresh()
    wait(.1)
    scroll(.72)
    shot("settings-3")
    scroll(1)
    shot("settings-4")
    c.openPrograms = lambda: ["Discord.exe", "chrome.exe"]
    page("settings", "apps")
    shot("apps")
    page("settings", "legal")
    shot("legal")
    page()
    c._on_problem("clash:service")
    shot("question")
    text = c.report()
    print(language, "warnings:", warnings or "none", "| report:", len(text.splitlines()), "lines")
    return bool(warnings)


if __name__ == "__main__":
    sys.exit(main(Path(sys.argv[1]), sys.argv[2] if len(sys.argv) > 2 else "az"))
