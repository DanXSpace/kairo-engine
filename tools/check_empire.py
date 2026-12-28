"""Exercise the standalone Kairo Empire neighborhood app under Xvfb with real XTest events."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from PIL import ImageChops, ImageGrab

binary = Path(sys.argv[1]).resolve()
W, H = 1280, 720
Path("build").mkdir(exist_ok=True)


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
    return ImageGrab.grab(xdisplay=os.environ["DISPLAY"], bbox=(0, 0, W, H))


def changed(old):
    return ImageChops.difference(grab(), old).getbbox() is not None


def action(label, *args):
    old = grab()
    xdo(*args)
    wait_for(lambda: changed(old), label)


def save_and_read(save_file, expected_lot):
    prev_mtime = save_file.stat().st_mtime_ns if save_file.exists() else 0
    xdo("key", "k")

    def updated():
        if not save_file.exists() or save_file.stat().st_mtime_ns <= prev_mtime:
            return None
        try:
            data = json.loads(save_file.read_text())
        except json.JSONDecodeError:
            return None
        if data.get("active_lot") == expected_lot:
            return data
        return None

    return wait_for(updated, f"save empire json ({expected_lot})")


def find_window():
    try:
        return xdo("search", "--onlyvisible", "--name", "^Kairo").splitlines()[0]
    except (subprocess.CalledProcessError, IndexError):
        return None


# Derive HUD button centers from W, H matching games/empire/hud.blood.
dock_y = H - 37
dock_btn_w = (W - 40 - 48) / 7
btn_work_x = int(20 + dock_btn_w * 0.5)
btn_slot2_x = int(20 + dock_btn_w * 1.5 + 8)
top_plus2h_x = int(W - 356 + 142 + 29)
nav_x = int(W - 210 + 99)
nav_cafe_y = 54 + 34 + 33 + 14
nav_labs_y = 54 + 34 + 66 + 14
nav_plaza_y = 54 + 34 + 99 + 14

env = {k: v for k, v in os.environ.items() if not k.startswith("KAIRO_") or k == "KAIRO_X11_READBACK"}
env["EGL_PLATFORM"] = "wayland"
save_dir = tempfile.TemporaryDirectory()
save_file = Path(save_dir.name, "empire.json")
env["KAIRO_EMPIRE_SAVE"] = str(save_file)
env["KAIRO_WIDTH"] = str(W)
env["KAIRO_HEIGHT"] = str(H)

app = subprocess.Popen([binary], env=env)
try:
    window = wait_for(find_window, "empire window map")
    xdo("windowfocus", "--sync", window)
    wait_for(lambda: grab().getpixel((W // 2, H // 2)) != (0, 0, 0), "empire first frame")

    # Walk slightly right inside the apartment.
    action("walk inside apartment", "keydown", "d", "sleep", "0.18")
    xdo("keyup", "d")

    # Click WORK 6H -> unloads visual resident and switches to overview!
    action("start work shift", "mousemove", btn_work_x, dock_y, "click", 1)
    time.sleep(0.15)
    grab().save("build/empire_away.png")

    # Click +2H three times to finish the 6h shift and return home!
    for step in range(3):
        action(f"fast-forward +2H ({step + 1})", "mousemove", top_plus2h_x, 21, "click", 1)
        time.sleep(0.08)
    time.sleep(0.15)
    grab().save("build/empire_live.png")

    saved = save_and_read(save_file, "HomeStudio")
    assert saved["version"] == 1
    assert saved["cash"] > 850, saved["cash"]
    assert saved["resident"]["activity"] == "Idle", saved["resident"]
    assert saved["total_earned"] > 100
    assert len(saved["npcs"]) == 5, len(saved["npcs"])
    cash_after_work = saved["cash"]

    # Travel to Roastery Cafe, buy a $6 coffee, and confirm cash dropped by $6 in saved JSON.
    action("travel to Roastery Cafe", "mousemove", nav_x, nav_cafe_y, "click", 1)
    time.sleep(0.18)
    grab().save("build/empire_cafe.png")
    action("buy espresso at Cafe", "mousemove", btn_slot2_x, dock_y, "click", 1)
    saved_cafe = save_and_read(save_file, "RoasteryCafe")
    assert saved_cafe["cash"] == cash_after_work - 6, (saved_cafe["cash"], cash_after_work)

    # Travel to Kuroda Labs via Neighborhood panel.
    action("travel to Kuroda Labs", "mousemove", nav_x, nav_labs_y, "click", 1)
    time.sleep(0.18)
    grab().save("build/empire_labs.png")
    saved_labs = save_and_read(save_file, "KurodaLabs")
    assert saved_labs["active_lot"] == "KurodaLabs"

    # Travel to Sakura Plaza via Neighborhood panel and persist.
    action("travel to Sakura Plaza", "mousemove", nav_x, nav_plaza_y, "click", 1)
    time.sleep(0.18)
    grab().save("build/empire_plaza.png")
    saved_plaza = save_and_read(save_file, "SakuraPlaza")
    assert saved_plaza["active_lot"] == "SakuraPlaza"

    xdo("key", "Escape")
    assert app.wait(timeout=5) == 0
    print("Verified standalone kairo-empire window", flush=True)
finally:
    if app.poll() is None:
        app.terminate()
        app.wait(timeout=5)
    save_dir.cleanup()
