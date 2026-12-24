"""Talk to the engine service over its named pipe. One request, one answer."""

import ctypes
import json
import threading
from ctypes import wintypes

PIPE = r"\\.\pipe\goodbyedpi-pc"
_ACCESS = 0x0012019B  # read and write, without the right to open a second pipe
_BUSY = 231

_k32 = ctypes.WinDLL("kernel32", use_last_error=True)
_k32.CreateFileW.restype = wintypes.HANDLE
_k32.CreateFileW.argtypes = [
    wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID,
    wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE,
]
_k32.TransactNamedPipe.argtypes = [
    wintypes.HANDLE, wintypes.LPCVOID, wintypes.DWORD, wintypes.LPVOID,
    wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), wintypes.LPVOID,
]
_k32.SetNamedPipeHandleState.argtypes = [
    wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD), wintypes.LPVOID, wintypes.LPVOID,
]
_k32.WaitNamedPipeW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD]
_k32.CloseHandle.argtypes = [wintypes.HANDLE]
_INVALID = wintypes.HANDLE(-1).value


class EngineError(OSError):
    """The engine is not there, or it refused; ``code`` is a Windows error."""

    def __init__(self, code: int):
        super().__init__(code, f"engine error {code}")
        self.code = code


class Engine:
    def __init__(self, pipe: str = PIPE):
        self._pipe = pipe
        self._lock = threading.Lock()

    def ask(self, line: str) -> str:
        with self._lock:
            return self._ask(line)

    def _ask(self, line: str) -> str:
        for _ in range(20):
            h = _k32.CreateFileW(self._pipe, _ACCESS, 0, None, 3, 0, None)
            if h != _INVALID:
                break
            code = ctypes.get_last_error()
            if code != _BUSY:
                raise EngineError(code)
            _k32.WaitNamedPipeW(self._pipe, 500)
        else:
            raise EngineError(_BUSY)
        try:
            mode = wintypes.DWORD(2)  # whole messages
            if not _k32.SetNamedPipeHandleState(h, ctypes.byref(mode), None, None):
                raise EngineError(ctypes.get_last_error())
            data = line.encode()
            buf = ctypes.create_string_buffer(16384)
            got = wintypes.DWORD()
            if not _k32.TransactNamedPipe(h, data, len(data), buf, len(buf), ctypes.byref(got), None):
                raise EngineError(ctypes.get_last_error())
            return buf.raw[: got.value].decode("utf-8", "replace")
        finally:
            _k32.CloseHandle(h)

    def tell(self, line: str) -> None:
        answer = self.ask(line)
        if answer != "ok":
            code = answer.removeprefix("error ")
            raise EngineError(int(code) if code.isdigit() else 31)

    def status(self) -> dict:
        return json.loads(self.ask("status"))

    def network(self) -> dict:
        return json.loads(self.ask("network"))

    def log(self) -> str:
        return self.ask("log")
