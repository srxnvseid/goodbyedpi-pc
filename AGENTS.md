# Rules for AI agents and contributors

GoodbyeDPI PC is the Windows version of [GoodbyeDPI Android](https://github.com/srxnvseid/goodbyedpi-android). See [docs/BUILD.md](docs/BUILD.md).

## Never
- Leave the internet broken. When the app or the engine ends for any reason, all traffic must pass again.
- Stop another program's service without asking the person first.
- Log, keep or send sites, addresses or program names. If something new is kept or sent, say so in `app/goodbyedpi_pc/legal/` in all three languages and raise `TERMS` in `controller.py`.
- Publish PC files in the Android repository, or send a real message to test one.
- Add an AI as author or contributor.

## Code
- Settings, defaults, modes and texts follow Android. Change a text only where it is wrong on a PC.
- The engine: C11, no new libraries. Keep `tls.c`, `shape.c`, `quic.c`, `guard.c` and `dnsfb.c` close to Android's.
- The decoy never goes through `TransmitFile()`: Windows 10 and 11 run two at a time, Windows Server (and GitHub's test) has no limit. Run `tests/live_decoy.py` on Windows 10 or 11 after a change in `desync.c`.
- The app: Python 3.11+, standard library and PySide6. The window never waits: slow work goes through `Protection` or `_in_background`.

## Screens
- Follow Android's DESIGN.md. Colours only from `Theme.qml`. Texts in `texts.json`, in az, en and ru, in plain words.
- The window is 360 pixels wide. Check all three languages with `packaging/screenshots.py`; Russian is the longest.

## Release notes
- Start `docs/releases/v<version>.md` with one or two sentences in Azerbaijani. The update notification shows the first line, in every app language.
