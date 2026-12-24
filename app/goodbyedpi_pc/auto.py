"""Auto mode: which preset opens the most sites on this network."""

from __future__ import annotations

import hashlib
from dataclasses import dataclass
from typing import Callable

from . import profiles

# Tried in this order; an earlier one wins a tie. Fast comes first because the
# others make every new connection wait for a resend.
CANDIDATES = (profiles.FAST, profiles.ALTERNATIVE, profiles.STANDARD, profiles.CLASSIC)
# Sites that networks often block, plus a few that everyone can open.
HOSTS = (
    "www.youtube.com", "discord.com", "www.instagram.com", "x.com", "www.facebook.com",
    "www.tiktok.com", "www.google.com", "www.wikipedia.org",
)
SEARCH_AGAIN_MS = 24 * 3600 * 1000
MAX_NETWORKS = 50


@dataclass(frozen=True)
class Result:
    mode: str
    score: int
    at_ms: int = 0

    def encode(self) -> str:
        return f"{self.mode}|{self.score}|{self.at_ms}"

    @staticmethod
    def decode(text) -> "Result | None":
        parts = text.split("|") if isinstance(text, str) else []
        if len(parts) != 3 or parts[0] not in CANDIDATES:
            return None
        try:
            return Result(parts[0], int(parts[1]), int(parts[2]))
        except ValueError:
            return None


def search(remembered: Result | None, total: int, now_ms: int,
           score: Callable[[str], int | None]) -> Result | None:
    """What worked last time is checked first and kept for a day while it is as good as
    it was; then the earlier modes get another chance. None: stopped, or no internet."""
    first = remembered.mode if remembered else CANDIDATES[0]
    first_score = score(first)
    if first_score is None:
        return None
    if (remembered and first_score > 0 and first_score >= remembered.score
            and 0 <= now_ms - remembered.at_ms < SEARCH_AGAIN_MS):
        return remembered
    best = None
    for mode in CANDIDATES:
        s = first_score if mode == first else score(mode)
        if s is None:
            return None
        if s > (best.score if best else 0):
            best = Result(mode, s, now_ms)
        if s >= total:
            break
    return best


def network_key(info: dict) -> str | None:
    """A name for the current network: a short hash of its router and DNS addresses.
    Two networks with the same addresses look alike; the check of the remembered
    mode notices."""
    if not info.get("online"):
        return None
    text = f"{info.get('gateway')}|{sorted(info.get('dns', '').split(','))}|{info.get('suffixes')}"
    return "lan:" + hashlib.sha256(text.encode()).hexdigest()[:12]


def remembered(memory, network: str | None) -> Result | None:
    return Result.decode(memory.get("networks", {}).get(network)) if network else None


def remember(memory, network: str, result: Result) -> None:
    known = {k: v for k, v in memory.get("networks", {}).items() if k != network and Result.decode(v)}
    newest = sorted(known, key=lambda k: Result.decode(known[k]).at_ms, reverse=True)[:MAX_NETWORKS - 1]
    memory.set(networks={k: known[k] for k in newest} | {network: result.encode()})
