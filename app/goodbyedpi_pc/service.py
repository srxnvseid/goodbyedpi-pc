"""Starts and stops the engine's Windows service, and finds programs that clash with it."""

from __future__ import annotations

import ctypes
import os
import time
from ctypes import wintypes

NAME = "GoodbyeDPI-PC"
OLD_NAME = "GoodbyeDPI"  # what the original program's own scripts call their service
CLASHING = ("goodbyedpi.exe", "winws.exe", "winws2.exe")

_STOPPED, _RUNNING = 1, 4
_QUERY, _START, _STOP = 0x0004, 0x0010, 0x0020
_NOT_ACTIVE, _ALREADY_RUNNING = 1062, 1056

_adv = ctypes.WinDLL("advapi32", use_last_error=True)
_k32 = ctypes.WinDLL("kernel32", use_last_error=True)
_shell = ctypes.WinDLL("shell32", use_last_error=True)


class _Status(ctypes.Structure):
    _fields_ = [(n, wintypes.DWORD) for n in ("type", "state", "accepts", "exit", "specific", "checkpoint", "wait")]


class _Process(ctypes.Structure):
    _fields_ = [
        ("size", wintypes.DWORD), ("usage", wintypes.DWORD), ("pid", wintypes.DWORD),
        ("heap", ctypes.c_size_t), ("module", wintypes.DWORD), ("threads", wintypes.DWORD),
        ("parent", wintypes.DWORD), ("priority", wintypes.LONG), ("flags", wintypes.DWORD),
        ("name", wintypes.WCHAR * 260),
    ]


class _Execute(ctypes.Structure):
    _fields_ = [
        ("size", wintypes.DWORD), ("mask", wintypes.ULONG), ("window", wintypes.HWND),
        ("verb", wintypes.LPCWSTR), ("file", wintypes.LPCWSTR), ("parameters", wintypes.LPCWSTR),
        ("directory", wintypes.LPCWSTR), ("show", ctypes.c_int), ("instance", wintypes.HINSTANCE),
        ("id_list", ctypes.c_void_p), ("class_name", wintypes.LPCWSTR), ("key", wintypes.HKEY),
        ("hotkey", wintypes.DWORD), ("icon", wintypes.HANDLE), ("process", wintypes.HANDLE),
    ]


for _f, _args, _res in (
    (_adv.OpenSCManagerW, (wintypes.LPCWSTR, wintypes.LPCWSTR, wintypes.DWORD), wintypes.HANDLE),
    (_adv.OpenServiceW, (wintypes.HANDLE, wintypes.LPCWSTR, wintypes.DWORD), wintypes.HANDLE),
    (_adv.CloseServiceHandle, (wintypes.HANDLE,), wintypes.BOOL),
    (_adv.QueryServiceStatus, (wintypes.HANDLE, ctypes.POINTER(_Status)), wintypes.BOOL),
    (_adv.StartServiceW, (wintypes.HANDLE, wintypes.DWORD, ctypes.c_void_p), wintypes.BOOL),
    (_adv.ControlService, (wintypes.HANDLE, wintypes.DWORD, ctypes.POINTER(_Status)), wintypes.BOOL),
    (_k32.CreateToolhelp32Snapshot, (wintypes.DWORD, wintypes.DWORD), wintypes.HANDLE),
    (_k32.Process32FirstW, (wintypes.HANDLE, ctypes.POINTER(_Process)), wintypes.BOOL),
    (_k32.Process32NextW, (wintypes.HANDLE, ctypes.POINTER(_Process)), wintypes.BOOL),
    (_k32.CloseHandle, (wintypes.HANDLE,), wintypes.BOOL),
    (_k32.WaitForSingleObject, (wintypes.HANDLE, wintypes.DWORD), wintypes.DWORD),
    (_shell.ShellExecuteExW, (ctypes.POINTER(_Execute),), wintypes.BOOL),
):
    _f.argtypes, _f.restype = _args, _res


class ServiceError(OSError):
    def __init__(self, code: int):
        super().__init__(code, f"service error {code}")
        self.code = code


class _Service:
    def __init__(self, name: str, access: int):
        self._manager = _adv.OpenSCManagerW(None, None, 1)
        self.handle = _adv.OpenServiceW(self._manager, name, access) if self._manager else None
        self._error = ctypes.get_last_error()

    def __enter__(self) -> "_Service":
        if not self.handle:
            self.__exit__()
            raise ServiceError(self._error)
        return self

    def __exit__(self, *_) -> None:
        for handle in (self.handle, self._manager):
            if handle:
                _adv.CloseServiceHandle(handle)

    def state(self) -> int:
        status = _Status()
        if not _adv.QueryServiceStatus(self.handle, ctypes.byref(status)):
            raise ServiceError(ctypes.get_last_error())
        return status.state

    def wait(self, state: int, seconds: float) -> bool:
        end = time.monotonic() + seconds
        while (now := self.state()) != state:
            # a service that ends while it should start has failed
            if time.monotonic() > end or (state == _RUNNING and now == _STOPPED):
                return False
            time.sleep(0.05)
        return True


def start() -> None:
    with _Service(NAME, _QUERY | _START) as service:
        if service.state() == 3:  # still stopping
            service.wait(_STOPPED, 5)
        if not _adv.StartServiceW(service.handle, 0, None):
            code = ctypes.get_last_error()
            if code != _ALREADY_RUNNING:
                raise ServiceError(code)
        if not service.wait(_RUNNING, 10):
            raise ServiceError(1053)


def stop() -> None:
    try:
        with _Service(NAME, _QUERY | _STOP) as service:
            if not _adv.ControlService(service.handle, 1, ctypes.byref(_Status())):
                code = ctypes.get_last_error()
                if code != _NOT_ACTIVE:
                    raise ServiceError(code)
            service.wait(_STOPPED, 10)
    except ServiceError as exc:
        if exc.code != 1060:  # not installed: nothing to stop
            raise


def running(name: str) -> bool:
    try:
        with _Service(name, _QUERY) as service:
            return service.state() != _STOPPED
    except ServiceError:
        return False


def processes() -> list[tuple[int, str]]:
    snapshot = _k32.CreateToolhelp32Snapshot(2, 0)
    entry, out = _Process(), []
    entry.size = ctypes.sizeof(entry)
    more = _k32.Process32FirstW(snapshot, ctypes.byref(entry))
    while more:
        out.append((entry.pid, entry.name))
        more = _k32.Process32NextW(snapshot, ctypes.byref(entry))
    _k32.CloseHandle(snapshot)
    return out


def clash() -> str:
    """ "service": the original GoodbyeDPI runs as a service, which we can offer to stop.
    Otherwise the name of a program that does the same job, or nothing."""
    if running(OLD_NAME):
        return "service"
    return next((name for _, name in processes() if name.lower() in CLASHING), "")


def run_elevated(file: str, parameters: str, wait_s: float = 0, show: int = 0) -> bool:
    """Windows asks the person first. False when they say no."""
    info = _Execute(verb="runas", file=file, parameters=parameters, show=show, mask=0x40 | 0x100)
    info.size = ctypes.sizeof(info)
    if not _shell.ShellExecuteExW(ctypes.byref(info)):
        code = ctypes.get_last_error()
        if code == 1223:
            return False
        raise ServiceError(code)
    if info.process:
        if wait_s:
            _k32.WaitForSingleObject(info.process, int(wait_s * 1000))
        _k32.CloseHandle(info.process)
    return True


def stop_old() -> bool:
    """Only after the person agreed in the app; Windows then asks once more. The old
    program stays installed, it just no longer starts by itself."""
    system = os.path.join(os.environ.get("SystemRoot", r"C:\Windows"), "System32")
    sc = os.path.join(system, "sc.exe")
    if not run_elevated(os.path.join(system, "cmd.exe"),
                        f'/d /c "{sc} config {OLD_NAME} start= demand & {sc} stop {OLD_NAME}"', 15):
        return False
    end = time.monotonic() + 10
    while running(OLD_NAME) and time.monotonic() < end:
        time.sleep(0.1)
    return not running(OLD_NAME)
