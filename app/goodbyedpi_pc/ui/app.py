"""Starts the window and the icon next to the clock."""

from __future__ import annotations

import logging
import sys
from logging.handlers import RotatingFileHandler

from PySide6.QtCore import Qt, QUrl, qInstallMessageHandler
from PySide6.QtGui import QIcon
from PySide6.QtQml import QQmlApplicationEngine
from PySide6.QtQuickControls2 import QQuickStyle
from PySide6.QtWidgets import QApplication

from ..files import app_home
from . import native
from .controller import Controller
from .native import QML
from .tray import Tray


def application() -> QApplication:
    # the installed app has no console, so Qt's messages would be lost
    qInstallMessageHandler(lambda kind, where, text: logging.getLogger("ui").warning("%s", text))
    native.set_app_id()
    app = QApplication.instance() or QApplication(sys.argv[:1])
    app.setApplicationName("GoodbyeDPI PC")
    app.setOrganizationName("GoodbyeDPI PC")
    app.setWindowIcon(QIcon(str(QML / "icons" / "app.svg")))
    app.styleHints().setColorScheme(Qt.ColorScheme.Dark)
    app.setQuitOnLastWindowClosed(False)
    return app


def load(controller: Controller) -> QQmlApplicationEngine:
    QQuickStyle.setStyle("Basic")
    engine = QQmlApplicationEngine()
    engine.setInitialProperties({"app": controller})
    engine.load(QUrl.fromLocalFile(str(QML / "Main.qml")))
    if not engine.rootObjects():
        raise RuntimeError("The window could not be created. The log has the details.")
    window = engine.rootObjects()[0]
    native.round_corners(window)
    window.visibleChanged.connect(controller.setShown)
    return engine


def leave() -> int:
    application()
    native.OneWindow().quit_running()
    return 0


def run(hidden: bool = False) -> int:
    app_home().mkdir(parents=True, exist_ok=True)
    logging.basicConfig(level=logging.WARNING, format="%(asctime)s %(levelname)s %(name)s: %(message)s", handlers=[
        RotatingFileHandler(app_home() / "app.log", maxBytes=300_000, backupCount=1, encoding="utf-8")])
    app = application()
    one = native.OneWindow()
    if not one.first():
        return 0
    controller = Controller()
    engine = load(controller)
    tray = Tray(app, controller, engine.rootObjects()[0])
    one.asked.connect(tray.show)
    one.leave.connect(app.quit)
    controller.quitting.connect(app.quit)
    if not hidden or not controller.termsAccepted:
        tray.show()
    controller.begin(hidden)
    code = app.exec()
    tray.icon.hide()
    controller.close()  # turns protection off and waits for it
    del engine
    return code
