"""The app's own last events for the diagnostic report. Never add a site, app or
address the person opened: only our settings, test results and errors."""

import threading
import time
from collections import deque

_lines: deque[str] = deque(maxlen=60)
_lock = threading.Lock()


def add(event: str) -> None:
    with _lock:
        _lines.append(time.strftime("%H:%M:%S ") + event)


def lines() -> list[str]:
    with _lock:
        return list(_lines)
