"""Entry point of GoodbyeDPI-PC.exe. The build runs `GoodbyeDPI-PC.exe --self-test <file>`
to prove that nothing was left out."""
import sys


def self_test(report: str) -> int:
    import os
    import tempfile
    import traceback
    from pathlib import Path

    os.environ["GOODBYEDPI_PC_HOME"] = tempfile.mkdtemp()

    def certificates():
        import ssl

        assert ssl.create_default_context().cert_store_stats()["x509_ca"] > 0

    def engine():
        import subprocess

        from goodbyedpi_pc import __version__

        folder = Path(sys.executable).parent / "engine"
        assert all((folder / name).exists() for name in ("WinDivert.dll", "WinDivert64.sys"))
        found = subprocess.run([folder / "goodbyedpi-engine.exe", "--version"], capture_output=True, text=True,
                               creationflags=subprocess.CREATE_NO_WINDOW).stdout.strip()
        assert found == __version__, found
        return found

    def screens():
        from PySide6.QtCore import QTimer

        from goodbyedpi_pc import texts
        from goodbyedpi_pc.ui import app as ui
        from goodbyedpi_pc.ui.controller import Controller
        from goodbyedpi_pc.ui.tray import Tray

        app = ui.application()
        controller = Controller()
        window = ui.load(controller)
        tray = Tray(app, controller, window.rootObjects()[0])
        assert all(len(controller.legal(d, x)) > 10 for d in ("terms", "privacy") for x in texts.LANGUAGES)
        tray.show()
        QTimer.singleShot(1500, app.quit)
        app.exec()
        tray.icon.hide()
        controller.close()

    lines, failed = [], 0
    for check in (certificates, engine, screens):
        try:
            lines.append(f"ok    {check.__name__} {check() or ''}".rstrip())
        except Exception:
            failed += 1
            lines.append(f"FAIL  {check.__name__}\n{traceback.format_exc()}")
    Path(report).write_text("\n".join(lines) + "\n", encoding="utf-8")
    return 1 if failed else 0


if len(sys.argv) == 3 and sys.argv[1] == "--self-test":
    sys.exit(self_test(sys.argv[2]))

from goodbyedpi_pc.__main__ import main  # noqa: E402

sys.exit(main())
