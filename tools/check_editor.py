"""Exercise the standalone Kairo Editor under Xvfb with real XTest events."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from PIL import ImageChops, ImageGrab

binary = Path(sys.argv[1]).resolve()


def xdo(*args):
    return subprocess.check_output(["xdotool", *map(str, args)], text=True, timeout=4).strip()


def wait_for(predicate, label):
    end = time.monotonic() + 5
    while time.monotonic() < end:
        assert app.poll() is None, f"Editor exited during {label}"
        result = predicate()
        if result:
            return result
        time.sleep(0.04)
    raise AssertionError(label)


def grab():
    return ImageGrab.grab(xdisplay=os.environ["DISPLAY"], bbox=(0, 0, 1280, 720))


def changed(old):
    return ImageChops.difference(grab(), old).getbbox() is not None


def action(label, *args):
    old = grab()
    xdo(*args)
    wait_for(lambda: changed(old), label)


def find_window():
    try:
        return xdo("search", "--onlyvisible", "--name", "^Kairo").splitlines()[0]
    except (subprocess.CalledProcessError, IndexError):
        return None


env = {k: v for k, v in os.environ.items() if not k.startswith("KAIRO_") or k == "KAIRO_X11_READBACK"}
env["EGL_PLATFORM"] = "wayland"
layout_dir = tempfile.TemporaryDirectory()
layout_file = Path(layout_dir.name, "editor-layout.json")
env["KAIRO_LAYOUT"] = str(layout_file)
env["KAIRO_WIDTH"] = "1280"
env["KAIRO_HEIGHT"] = "720"

app = subprocess.Popen([binary], env=env)
try:
    window = wait_for(find_window, "editor window map")
    xdo("windowfocus", "--sync", window)
    wait_for(lambda: grab().getpixel((640, 360)) != (0, 0, 0), "editor first frame")

    # Select coffee_table (row 2 in Hierarchy: top=40, list_top=74, row_h=24 -> y=132).
    action("select coffee_table in hierarchy", "mousemove", 90, 132, "click", 1)
    # Click Inspector X '+' button (right_w=256 -> inspector x=1024; bx=1204; '+' at x=1255, y=144).
    action("nudge coffee_table X in inspector", "mousemove", 1255, 144, "click", 1)
    # Switch gizmo modes 2 (Rotate), 3 (Scale), 1 (Move).
    action("switch to rotate gizmo", "key", "2")
    action("switch to scale gizmo", "key", "3")
    action("switch back to move gizmo", "key", "1")
    # Select FLOOR LAMP card in Asset Browser (bottom_h=128 -> y=592; cards start at y=624) and click + SPAWN.
    action("arm floor lamp asset", "mousemove", 90, 660, "click", 1)
    action("spawn floor lamp asset", "mousemove", 1210, 605, "click", 1)
    time.sleep(0.15)
    edit_shot = grab()
    edit_shot.save("build/editor_live.png")

    # Save layout JSON via K and verify coffee_table shifted from -3.45 to -3.20.
    xdo("key", "k")
    wait_for(lambda: layout_file.exists(), "save editor layout")
    data = json.loads(layout_file.read_text())
    table = next(g for g in data["groups"] if g["id"] == "coffee_table")
    assert abs(table["x"] - (-3.20)) < 0.01, table

    # Enter Play Mode via the top-right '> PLAY' toolbar button (width=1280 -> play_x=1164..1268, y=6..34).
    action("enter play mode via toolbar button", "mousemove", 1215, 20, "click", 1)
    time.sleep(0.18)
    action("walk in play mode", "keydown", "d", "sleep", "0.22")
    xdo("keyup", "d")
    play_shot = grab()
    # Left hierarchy panel is hidden during Play Mode (3D viewport fills x=0..1280).
    assert max(abs(a - b) for a, b in zip(play_shot.getpixel((80, 400)), (19, 25, 32))) > 4, "hierarchy panel still visible in play mode"
    play_shot.save("build/editor_play.png")

    # Exit Play Mode via the 'STOP' toolbar button and verify immediate Edit panel restoration.
    action("exit play mode via toolbar button", "mousemove", 1215, 20, "click", 1)
    wait_for(lambda: max(abs(a - b) for a, b in zip(grab().getpixel((80, 400)), (19, 25, 32))) <= 2, "restore edit panels after play mode")

    xdo("key", "Escape")
    assert app.wait(timeout=5) == 0
    print("Verified standalone kairo-editor window", flush=True)
finally:
    if app.poll() is None:
        app.terminate()
        app.wait(timeout=5)
    layout_dir.cleanup()
