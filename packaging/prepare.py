"""Collects what the build needs in build/: the icon and the version details."""
from __future__ import annotations

import os
import shutil
import stat
import struct
import sys
from pathlib import Path

from PySide6.QtCore import QBuffer, QIODevice, Qt
from PySide6.QtGui import QGuiApplication, QIcon

ROOT = Path(__file__).parent.parent
sys.path.insert(0, str(ROOT / "app"))

from goodbyedpi_pc import __version__  # noqa: E402

BUILD = ROOT / "build"
SIZES = (16, 20, 24, 32, 40, 48, 64, 128, 256)


def icon() -> None:
    app = QGuiApplication([])  # noqa: F841  needed to draw
    drawing, images = QIcon(str(ROOT / "app/goodbyedpi_pc/ui/qml/icons/app.svg")), []
    for size in SIZES:
        buffer = QBuffer()
        buffer.open(QIODevice.OpenModeFlag.WriteOnly)
        picture = drawing.pixmap(size, size).toImage().scaled(size, size, mode=Qt.TransformationMode.SmoothTransformation)
        picture.setDevicePixelRatio(1)
        picture.save(buffer, "PNG")
        images.append(bytes(buffer.data()))
    offset, table = 6 + 16 * len(SIZES), b""
    for size, png in zip(SIZES, images):
        table += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(png), offset)
        offset += len(png)
    (BUILD / "app.ico").write_bytes(struct.pack("<HHH", 0, 1, len(SIZES)) + table + b"".join(images))


def version() -> None:
    numbers = tuple(int(n) for n in __version__.split(".")) + (0,)
    texts = {"CompanyName": "Said Sarukhanov", "FileDescription": "GoodbyeDPI PC", "FileVersion": __version__,
             "InternalName": "GoodbyeDPI-PC", "LegalCopyright": "Copyright (c) 2026 Said Sarukhanov. MIT licence.",
             "OriginalFilename": "GoodbyeDPI-PC.exe", "ProductName": "GoodbyeDPI PC", "ProductVersion": __version__}
    strings = ", ".join(f"StringStruct({k!r}, {v!r})" for k, v in texts.items())
    (BUILD / "version.txt").write_text(
        f"VSVersionInfo(ffi=FixedFileInfo(filevers={numbers}, prodvers={numbers}), kids=["
        f"StringFileInfo([StringTable('040904B0', [{strings}])]), VarFileInfo([VarStruct('Translation', [1033, 1200])])])",
        encoding="utf-8")


if __name__ == "__main__":
    BUILD.mkdir(exist_ok=True)
    if (ROOT / "dist" / "GoodbyeDPI-PC").exists():
        # Windows sometimes marks an old folder read-only, and then it cannot be deleted
        shutil.rmtree(ROOT / "dist" / "GoodbyeDPI-PC", onexc=lambda delete, path, _: (os.chmod(path, stat.S_IWRITE), delete(path)))
    icon()
    version()
