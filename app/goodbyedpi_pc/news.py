"""Messages from the developer: one small file that every copy of the app reads, the same
one as on Android. Nothing about this PC or its user is sent."""

from __future__ import annotations

import json
import time
import urllib.error
from dataclasses import dataclass

from . import net

URL = "https://raw.githubusercontent.com/srxnvseid/goodbyedpi-android/announcements/announcement.json"
MAX_BYTES, MAX_TITLE, MAX_TEXT = 32 * 1024, 100, 1000


@dataclass(frozen=True)
class Message:
    id: int
    title: str
    text: str
    url: str
    expires_at: int

    def current(self, now: float) -> bool:
        return now < self.expires_at


def _number(value) -> int:
    try:
        return int(value)
    except (TypeError, ValueError, OverflowError):
        return 0


def parse(text: str, language: str) -> Message | None:
    """None when there is nothing to show: withdrawn or malformed. A missing language
    falls back to Azerbaijani."""
    try:
        o = json.loads(text)
    except ValueError:
        return None
    if not isinstance(o, dict):
        return None

    def pick(key: str, limit: int) -> str:
        texts = o.get(key)
        if not isinstance(texts, dict):
            return ""
        found = (str(texts.get(lang) or "").strip() for lang in (language, "az"))
        return next(filter(None, found), "")[:limit]

    id_, title, url = _number(o.get("id")), pick("title", MAX_TITLE), str(o.get("url") or "").strip()
    if id_ <= 0 or not title:
        return None
    return Message(id_, title, pick("text", MAX_TEXT), url if url.startswith("https://") else "",
                   _number(o.get("expires_at")))


class News:
    def __init__(self, settings, memory, url: str = URL):
        self.settings, self.memory, self._url = settings, memory, url

    def check(self) -> None:
        """Blocking. What was read stays readable without a connection."""
        if not self.settings.get("announcements"):
            return
        try:
            with net.open_url(self._url) as response:
                data = response.read(MAX_BYTES + 1)
            if len(data) > MAX_BYTES:
                return
            self.memory.set(news=data.decode("utf-8", "replace"))
        except urllib.error.HTTPError as exc:
            exc.close()
            if exc.code == 404:  # nothing was ever published
                self.memory.set(news="")
        except OSError:
            pass

    def message(self, language: str) -> Message | None:
        """The current message, seen or not."""
        if not self.settings.get("announcements"):
            return None
        message = parse(self.memory.get("news", ""), language)
        return message if message and message.current(time.time()) else None

    def unshown(self, language: str) -> Message | None:
        """Once per message; ids only grow."""
        message = self.message(language)
        return message if message and message.id > self.memory.get("news_shown", 0) else None

    def mark_shown(self, message: Message) -> None:
        self.memory.set(news_shown=message.id)
