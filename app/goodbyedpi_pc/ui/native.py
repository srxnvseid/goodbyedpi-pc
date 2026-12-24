"""Small Windows touches that Qt does not offer itself."""

from __future__ import annotations

import ctypes
import os
import sys
import winreg
from ctypes import wintypes
from pathlib import Path

from PySide6.QtCore import QObject, Signal
from PySide6.QtNetwork import QLocalServer, QLocalSocket

QML = Path(__file__).parent / "qml"
APP_ID = "srxnvseid.GoodbyeDPI-PC"
_RUN = r"Software\Microsoft\Windows\CurrentVersion\Run"
_APPROVED = r"Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run"
_NAME = "GoodbyeDPI PC"


def set_app_id() -> None:
    """Gives the taskbar button its own icon and group."""
    ctypes.windll.shell32.SetCurrentProcessExplicitAppUserModelID(APP_ID)


def round_corners(window) -> None:
    """Windows 11 gives round corners and a shadow to windows without a title bar only when asked."""
    if sys.getwindowsversion().build >= 22000:
        value = ctypes.c_int(2)
        ctypes.windll.dwmapi.DwmSetWindowAttribute(
            ctypes.c_void_p(int(window.winId())), 33, ctypes.byref(value), ctypes.sizeof(value))


def _read(path: str, name: str):
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, path) as key:
            return winreg.QueryValueEx(key, name)[0]
    except OSError:
        return None


def notifications_allowed() -> bool:
    """False when the person switched notifications off, for all apps or for this one."""
    base = r"Software\Microsoft\Windows\CurrentVersion"
    return (_read(base + r"\PushNotifications", "ToastEnabled") != 0
            and _read(base + rf"\Notifications\Settings\{APP_ID}", "Enabled") != 0)


def can_autostart() -> bool:
    return bool(getattr(sys, "frozen", False))


def autostart() -> bool:
    """Also off when it was switched off in Task Manager."""
    approved = _read(_APPROVED, _NAME)
    return _read(_RUN, _NAME) is not None and not (approved and approved[0] & 1)


def set_autostart(on: bool) -> None:
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER, _RUN) as key:
        if on:
            winreg.SetValueEx(key, _NAME, 0, winreg.REG_SZ, f'"{sys.executable}" --hidden')
        else:
            try:
                winreg.DeleteValue(key, _NAME)
            except FileNotFoundError:
                pass
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, _APPROVED, 0, winreg.KEY_SET_VALUE) as key:
            winreg.DeleteValue(key, _NAME)
    except OSError:
        pass


def open_programs() -> list[str]:
    """File names of programs that have a window now, without our own and Windows' own."""
    from ..service import processes

    user32 = ctypes.windll.user32
    found: set[int] = set()

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def each(window, _):
        if user32.IsWindowVisible(window) and user32.GetWindowTextLengthW(window):
            pid = wintypes.DWORD()
            user32.GetWindowThreadProcessId(window, ctypes.byref(pid))
            found.add(pid.value)
        return True

    user32.EnumWindows(each, 0)
    found.discard(os.getpid())
    skip = {"explorer.exe", "applicationframehost.exe", "textinputhost.exe", "systemsettings.exe",
            "shellexperiencehost.exe", "searchhost.exe", "startmenuexperiencehost.exe"}
    names = {name.lower(): name for pid, name in processes() if pid in found}
    return sorted((n for low, n in names.items() if low not in skip), key=str.lower)


class OneWindow(QObject):
    """Starting the app a second time shows the window that is already there."""

    asked = Signal()
    leave = Signal()

    def __init__(self) -> None:
        super().__init__()
        self._name = f"goodbyedpi-pc-{os.environ.get('USERNAME', 'user')}"
        self._server = QLocalServer(self)
        self._server.setSocketOptions(QLocalServer.SocketOption.UserAccessOption)
        self._server.newConnection.connect(self._on_connection)

    def _on_connection(self) -> None:
        other = self._server.nextPendingConnection()
        if other.waitForReadyRead(200) and bytes(other.readAll().data()) == b"quit":
            self._asking = other  # stays open until we have ended
            self.leave.emit()
            return
        other.close()
        self.asked.emit()

    def quit_running(self) -> None:
        """Ends the running app and waits for it. Used by the installer."""
        socket = QLocalSocket()
        socket.connectToServer(self._name)
        if socket.waitForConnected(500):
            socket.write(b"quit")
            socket.waitForBytesWritten(500)
            socket.waitForDisconnected(20_000)

    def first(self) -> bool:
        # Windows lets only the program the person just opened come to the front; pass that on
        ctypes.windll.user32.AllowSetForegroundWindow(-1)
        socket = QLocalSocket()
        socket.connectToServer(self._name)
        if socket.waitForConnected(500):
            return False
        QLocalServer.removeServer(self._name)
        self._server.listen(self._name)
        return True
