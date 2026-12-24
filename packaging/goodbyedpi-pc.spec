# PyInstaller recipe. A folder, not one big exe: a one-file exe unpacks itself on every start,
# which is slow and is what antivirus programs distrust most.
import sys
from pathlib import Path

root = Path(SPECPATH).parent
sys.path.insert(0, str(root / "app"))
build = root / "build"

a = Analysis(
    [str(root / "packaging" / "launch.py")],
    pathex=[str(root / "app")],
    datas=[(str(root / "app/goodbyedpi_pc/ui/qml"), "goodbyedpi_pc/ui/qml"),
           (str(root / "app/goodbyedpi_pc/legal"), "goodbyedpi_pc/legal"),
           (str(root / "app/goodbyedpi_pc/texts.json"), "goodbyedpi_pc")],
    excludes=["tkinter", "unittest", "pytest", "PIL", "numpy", "setuptools", "pip"],
)

# Qt modules that the app never uses
QT = ("quick3d", "webengine", "multimedia", "charts", "graphs", "datavis", "pdf", "virtualkeyboard", "sensors", "location",
      "positioning", "designer", "qmltooling", "texttospeech", "scxml", "remoteobjects", "websockets", "webchannel",
      "spatialaudio", "bluetooth", "nfc", "serialport", "sql", "test", "translations", "opengl32sw", "ffmpeg", "avcodec",
      "avformat", "avutil", "swscale", "swresample", "imagine", "material", "universal", "quickcontrols2ios", "quickcontrols2macos",
      "waylandcompositor", "particles", "timeline", "lottie", "vectorimage", "statemachine",
      "qopensslbackend")


def wanted(entry):
    name = entry[0].replace("\\", "/").lower()
    if name.startswith("api-ms-win-") or name == "ucrtbase.dll":
        return False  # part of Windows 10 and 11
    if name.startswith("pyside6/"):
        return not any(word in name for word in QT)
    return True


a.binaries = [e for e in a.binaries if wanted(e)]
a.datas = [e for e in a.datas if wanted(e)]

ours = (root, Path(sys.base_prefix))
strangers = [source for _, source, _ in a.binaries if not any(Path(source).resolve().is_relative_to(o) for o in ours)]
if strangers:
    raise SystemExit("Libraries from other programs would be included: " + ", ".join(strangers))

exe = EXE(PYZ(a.pure), a.scripts, exclude_binaries=True, name="GoodbyeDPI-PC", console=False, upx=False,
          icon=str(build / "app.ico"), version=str(build / "version.txt"))
COLLECT(exe, a.binaries, a.datas, name="GoodbyeDPI-PC", upx=False)
