"""Every text in Azerbaijani (default), Russian and English. Most are the Android app's."""

import json
from pathlib import Path

LANGUAGES = {"az": "Azərbaycan", "en": "English", "ru": "Русский"}
_ALL = json.loads((Path(__file__).parent / "texts.json").read_text(encoding="utf-8"))


def of(language: str) -> dict[str, str]:
    return {key: words.get(language) or words["az"] for key, words in _ALL.items()}


def for_windows(locale: str) -> str:
    """The language Windows uses, or Azerbaijani when we do not speak it."""
    code = locale[:2].lower()
    return code if code in LANGUAGES else "az"
