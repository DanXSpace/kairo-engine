"""Exercise an isolated X11 window under xvfb-run using real XTest events."""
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
        assert app.poll() is None, f"App exited during {label}"
        result = predicate()
        if result:
            return result
        time.sleep(0.04)
    raise AssertionError(label)


def grab():
    return ImageGrab.grab(xdisplay=os.environ["DISPLAY"], bbox=(0, 0, 960, 540))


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
# Mesa must treat the native Xlib handle as X11 even on Wayland desktops.
env["EGL_PLATFORM"] = "wayland"
layout_dir = tempfile.TemporaryDirectory()
layout_file = Path(layout_dir.name, "apartment.json")
try:
    for demo in ("1", "0", "2", "3"):
        run_env = dict(env, KAIRO_DEMO=demo)
        if demo == "3":
            run_env["KAIRO_LAYOUT"] = str(layout_file)
        app = subprocess.Popen([binary], env=run_env)
        try:
            window = wait_for(find_window, "window map")
            xdo("windowfocus", "--sync", window)
            wait_for(lambda: max(hi for _, hi in grab().crop((460, 245, 500, 285)).getextrema()) > 80, "first frame")
            xdo("windowsize", "--sync", window, 401, 601)
            wait_for(lambda: max(hi for _, hi in grab().crop((180, 280, 220, 320)).getextrema()) > 80 and
                     grab().getpixel((800, 300)) == (0, 0, 0), "portrait resize")
            xdo("windowsize", "--sync", window, 960, 540)
            wait_for(lambda: grab().getpixel((800, 300))[2] > 0, "landscape resize")
            if demo == "2":
                xdo("key", "space")
                time.sleep(.2)
                paused = grab()
                time.sleep(.12)
                assert not changed(paused), "paused scene still moving"
                action("single step", "key", "period")
                action("selection", "mousemove", 480, 265, "click", 1)
                shot = grab()
                assert any(r > 240 and 190 < g < 230 and b < 60
                           for _, (r, g, b) in shot.crop((380, 170, 565, 310)).getcolors(30000))
                shot.save("build/window.png")
                action("place a copy", "mousemove", 810, 410, "key", "b")
                action("remove copy", "key", "Delete")
                action("normal mode", "key", "n")
                assert grab().getpixel((50, 440))[1] == 255
                xdo("key", "n")
                action("projection", "key", "o")
                action("orbit drag", "mousedown", 3, "mousemove", 540, 300, "mouseup", 3)
                action("wheel zoom", "click", 4)
                xdo("key", "r", "key", "Tab")
                time.sleep(.12)
                action("free camera", "keydown", "w", "sleep", "0.12", "keyup", "w")
            if demo == "3":
                # Pick the coffee table, place the group in the open kitchen aisle.
                before = grab()
                action("coffee table selection", "mousemove", 310, 295, "click", 1)
                action("move furniture group", "mousemove", 370, 226, "key", "b")
                xdo("mousemove", 30, 30, "click", 1)
                time.sleep(.12)
                moved = grab()
                diff = ImageChops.difference(before, moved)
                assert diff.crop((290, 286, 330, 312)).getbbox(), "old table position"
                assert diff.crop((350, 200, 390, 235)).getbbox(), "new table position"
                moved.save("build/moved.png")
                # Save layout, move table back to lounge, then reload saved layout with L.
                xdo("key", "k")
                wait_for(lambda: layout_file.exists(), "save layout file")
                saved_json = json.loads(layout_file.read_text())
                assert saved_json["version"] == 1 and len(saved_json["groups"]) == 12
                action("reselect moved table", "mousemove", 370, 226, "click", 1)
                action("move table back", "mousemove", 310, 295, "key", "b")
                xdo("mousemove", 30, 30, "click", 1)
                time.sleep(.12)
                assert ImageChops.difference(moved, grab()).crop((350, 200, 390, 235)).getbbox()
                action("reload saved layout", "key", "l")
                wait_for(lambda: not changed(moved), "reload restores saved furniture layout")
                action("reverse cutaway", "mousemove", 120, 260, "mousedown", 3, "mousemove", 748, 260, "mouseup", 3)
                time.sleep(.15)
                management = grab()
                management.save("build/reverse.png")
                action("enter walk mode", "key", "v")
                time.sleep(.18)
                grab().save("build/walker.png")
                action("walk right", "keydown", "d", "sleep", "0.20")
                grab().save("build/stride.png")
                xdo("keyup", "d")
                xdo("key", "v")
                wait_for(lambda: not changed(management), "restore management camera and furniture")
            xdo("key", "Escape")
            assert app.wait(timeout=5) == 0
            print("Verified window for demo", demo, flush=True)
        finally:
            if app.poll() is None:
                app.terminate()
                app.wait(timeout=5)
finally:
    layout_dir.cleanup()
