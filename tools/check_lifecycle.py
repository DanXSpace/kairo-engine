"""Black-box failure paths with no desktop connection."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

binary = Path(sys.argv[1]).resolve()


def check(code, cwd=".", **options):
    env = {k: v for k, v in os.environ.items() if not k.startswith("KAIRO_")}
    env.pop("DISPLAY", None)
    env.update({"KAIRO_" + k: str(v) for k, v in options.items()})
    result = subprocess.run([binary], cwd=cwd, env=env, timeout=30,
                            capture_output=True, text=True)
    assert result.returncode == code, (options, result.returncode, result.stderr)
    return result.stdout


check(2, WIDTH=-1)
check(3, DEMO=1)
check(2, HEADLESS=1, CAPTURE="invalid.ppm")
assert "10000 active" in check(0, HEADLESS=1, ENTITIES=10000, FRAMES=30)
with tempfile.TemporaryDirectory() as tmp:
    check(4, cwd=tmp, DEMO=1, OFFSCREEN=1)
    check(6, DEMO=1, OFFSCREEN=1, CAPTURE=tmp)
    target = Path(tmp, "tiny.ppm")
    check(0, OFFSCREEN=1, WIDTH=341, HEIGHT=239, CAPTURE=target)
    assert target.read_bytes().startswith(b"P6\n341 239\n255\n")
print("Verified option errors, display failure, headless simulation, missing shaders, capture failure and odd viewport")
