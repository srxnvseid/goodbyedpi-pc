# Building GoodbyeDPI PC

You need 64-bit Windows, Python 3.11 or newer, and CMake, Ninja and MinGW-w64 GCC in `PATH`
(for example `winget install BrechtSanders.WinLibs.POSIX.UCRT`, which has all three).

```powershell
git clone https://github.com/srxnvseid/goodbyedpi-pc
cd goodbyedpi-pc
python -m venv .venv
.venv\Scripts\pip install -e .[dev,build]
packaging\build.ps1
```

You get `dist\GoodbyeDPI-PC-Setup-<version>.exe` and `dist\SHA256SUMS.txt`. The script downloads Inno Setup from NuGet and stops
if the file is not the expected one. It also opens every part of the finished app once and stops if something is missing.

## How it is made

| Part | Where | What |
|---|---|---|
| Engine | `engine/` | C, a Windows service. WinDivert hands it new web connections, and it opens them itself in a way filters cannot read. The logic is the Android app's |
| App | `app/goodbyedpi_pc/` | Python and Qt. The window, the tray icon, encrypted DNS, choosing the mode, updates and messages. Runs without administrator rights |

They talk over a named pipe on the same computer. When the app ends or crashes, the engine notices within a second, lets all
traffic pass and stops.

## Tests

```powershell
cmake -S engine -B engine\build -G Ninja; cmake --build engine\build; ctest --test-dir engine\build -j 5
.venv\Scripts\python -m pytest
.venv\Scripts\python tests\live_engine.py       # real sites, without the driver
.venv\Scripts\python tests\live_installed.py    # the installed app's service with the driver; changes your connection for a minute
```

GitHub runs all of them for every push, on the installer it has just built.

Screenshots: `python packaging\screenshots.py <folder> <az|en|ru>` draws every screen with made-up data.

## Publishing a version

1. Raise the number in `app/goodbyedpi_pc/__init__.py` and add it to `CHANGELOG.md`.
2. Push, and wait until the build on GitHub has passed.
3. Push the tag `v<version>`. GitHub builds and tests again, and publishes the installer with `SHA256SUMS.txt`.

The app only offers versions that have both files. Do not replace the files of a published release or delete old ones, because
people go back to them. Never publish PC files in the Android repository: phones would see them as an update.

Messages to people come from the same file as on Android. See
[NOTIFICATIONS.md](https://github.com/srxnvseid/goodbyedpi-android/blob/main/docs/NOTIFICATIONS.md) there.
