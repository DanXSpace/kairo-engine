"""Exercise the standalone Kairo Empire prototype under Xvfb with real XTest events."""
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
        assert app.poll() is None, f"Empire exited during {label}"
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
save_dir = tempfile.TemporaryDirectory()
save_file = Path(save_dir.name, "empire.json")
env["KAIRO_EMPIRE_SAVE"] = str(save_file)
env["KAIRO_WIDTH"] = "1280"
env["KAIRO_HEIGHT"] = "720"

app = subprocess.Popen([binary], env=env)
try:
    window = wait_for(find_window, "empire window map")
    xdo("windowfocus", "--sync", window)
    wait_for(lambda: grab().getpixel((640, 360)) != (0, 0, 0), "empire first frame")

    # Walk slightly right inside the apartment.
    action("walk inside apartment", "keydown", "d", "sleep", "0.18")
    xdo("keyup", "d")

    # Click WORK 6H (first button in bottom dock: x=20..190, y=667..699) -> unloads visual resident and switches to overview!
    action("start work shift", "mousemove", 100, 682, "click", 1)
    time.sleep(0.15)
    away_shot = grab()
    away_shot.save("build/empire_away.png")

    # Click +2H three times (top bar right: width=1280 -> rx=924, +2H at x=1095, y=21) to finish the 6h shift and return home!
    for step in range(3):
        action(f"fast-forward +2H ({step + 1})", "mousemove", 1095, 21, "click", 1)
        time.sleep(0.08)
    time.sleep(0.15)
    home_shot = grab()
    home_shot.save("build/empire_live.png")

    # Save persistent Empire state via K and verify earned wages & returned home status in JSON.
    xdo("key", "k")
    wait_for(lambda: save_file.exists(), "save empire json")
    saved = json.loads(save_file.read_text())
    assert saved["version"] == 1
    assert saved["cash"] > 850, saved["cash"]
    assert saved["resident"]["activity"] == "Idle", saved["resident"]
    assert saved["total_earned"] > 100

    xdo("key", "Escape")
    assert app.wait(timeout=5) == 0
    print("Verified standalone kairo-empire window", flush=True)
finally:
    if app.poll() is None:
        app.terminate()
        app.wait(timeout=5)
    save_dir.cleanup()
