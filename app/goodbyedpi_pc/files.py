"""The folder the app writes to, its settings and what it remembers."""

from __future__ import annotations

import json
import os
import threading
from pathlib import Path
from typing import Any

DEFAULTS: dict[str, Any] = {
    "language": "",
    "terms": 0,
    # the same names and values as in the Android app
    "bypass_mode": "auto",
    "encrypted_dns": True,
    "dns_server": "yandex",
    "excluded_apps": [],
    "ipv6": True,
    "auto_update_check": True,
    "auto_download": True,
    "announcements": True,
    "include_prereleases": False,
    "host_split": True,
    "tlsrec": True,
    "disorder": True,
    "split_pos": 2,
    "fake_on": True,
    "fake_ttl": 8,
}


def app_home() -> Path:
    """GOODBYEDPI_PC_HOME overrides it (used by the tests)."""
    override = os.environ.get("GOODBYEDPI_PC_HOME")
    if override:
        return Path(override)
    return Path(os.environ.get("LOCALAPPDATA", Path.home() / "AppData" / "Local")) / "GoodbyeDPI-PC"


class Store:
    """A small JSON file. Every change is written at once, whole or not at all."""

    def __init__(self, name: str, defaults: dict[str, Any] | None = None):
        self._path = app_home() / name
        self._defaults = defaults or {}
        self._lock = threading.RLock()
        try:
            read = json.loads(self._path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            read = {}
        self._values = read if isinstance(read, dict) else {}

    def get(self, key: str, fallback: Any = None) -> Any:
        default = self._defaults.get(key, fallback)
        with self._lock:
            value = self._values.get(key, default)
        # A damaged or hand-edited file must not stop the app.
        return value if default is None or type(value) is type(default) else default

    def set(self, **changes: Any) -> None:
        with self._lock:
            self._values |= changes
            self._path.parent.mkdir(parents=True, exist_ok=True)
            part = self._path.with_suffix(".tmp")
            part.write_text(json.dumps(self._values, indent=2, ensure_ascii=False), encoding="utf-8")
            os.replace(part, self._path)


class Settings(Store):
    def __init__(self) -> None:
        super().__init__("settings.json", DEFAULTS)

    def auto_once(self) -> None:
        """0.1.3 puts everyone on Auto, once. A mode chosen after that stays."""
        if not self.get("auto_once", False):
            self.set(bypass_mode="auto", auto_once=True)


class Memory(Store):
    """Not settings: what was found per network, shown, checked and put away."""

    def __init__(self) -> None:
        super().__init__("state.json")
