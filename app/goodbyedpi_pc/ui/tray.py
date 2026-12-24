"""The icon next to the clock."""

from __future__ import annotations

import time

from PySide6.QtCore import QObject, QPoint
from PySide6.QtGui import QAction, QGuiApplication, QIcon
from PySide6.QtWidgets import QMenu, QSystemTrayIcon

from .. import protect
from .native import QML

GAP = 12  # to the edges of the screen, as Windows 11's own panels


class Tray(QObject):
    def __init__(self, app, controller, window):
        super().__init__(app)
        self.controller, self.window = controller, window
        self._left_at, self._placed, self._click = 0.0, False, ""
        self._icons = {True: QIcon(str(QML / "icons" / "app.svg")), False: QIcon(str(QML / "icons" / "off.svg"))}
        self.icon, self.menu = QSystemTrayIcon(self._icons[False], self), QMenu()
        self.open, self.switch, self.quit = (QAction(self.menu) for _ in range(3))
        for item, action in ((self.open, self.show), (self.switch, controller.toggle), (self.quit, app.quit)):
            item.triggered.connect(action)
            self.menu.addAction(item)
        self.menu.insertSeparator(self.quit)
        self.icon.setContextMenu(self.menu)
        self.icon.activated.connect(self._on_activated)
        self.icon.messageClicked.connect(self._on_message)
        window.activeChanged.connect(self._on_active)
        window.hiddenToTray.connect(self._on_hidden)
        controller.changed.connect(self.follow)
        controller.notify.connect(self.say)
        self.follow()
        self.icon.show()

    def follow(self) -> None:
        c = self.controller
        self.open.setText(c.text("open_app"))
        self.switch.setText(c.text("power_desc" if c.state == protect.OFF else "power_desc_on"))
        self.switch.setEnabled(c.termsAccepted)
        self.quit.setText(c.text("quit"))
        self.icon.setIcon(self._icons[c.state == protect.ON])
        self.icon.setToolTip(f"GoodbyeDPI PC\n{c.text('status_' + c.state)}")

    def say(self, title: str, text: str, click: str) -> None:
        self._click = click
        self.icon.showMessage(title, text, self._icons[True])

    def _on_message(self) -> None:
        if self._click.startswith("https://"):
            self.controller.openUrl(self._click)
            return
        self.show()
        if self._click:
            self.window.openPage(self._click)

    def _on_active(self) -> None:
        if not self.window.isActive():
            self._left_at = time.monotonic()

    def _on_hidden(self) -> None:
        if not self.controller.memory.get("tray_hint", False):
            self.controller.memory.set(tray_hint=True)
            self.say("GoodbyeDPI PC", self.controller.text("tray_hint"), "")

    def _on_activated(self, why) -> None:
        if why != QSystemTrayIcon.ActivationReason.Trigger:
            return
        # a click on the icon takes the focus away first; then it means "hide"
        if self.window.isVisible() and (self.window.isActive() or time.monotonic() - self._left_at < 0.3):
            self.window.hide()
        else:
            self.show()

    def show(self) -> None:
        if not self._placed:
            self._placed = True
            place(self.window)
        self.window.showNormal()
        self.window.raise_()
        self.window.requestActivate()


def place(window) -> None:
    """Bottom right, above the taskbar."""
    free = QGuiApplication.primaryScreen().availableGeometry()
    window.setHeight(min(window.height(), free.height() - 2 * GAP))
    window.setPosition(QPoint(free.right() + 1 - window.width() - GAP, free.bottom() + 1 - window.height() - GAP))
