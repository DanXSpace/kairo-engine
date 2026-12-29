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
    # Launching outside the repository root resolves shaders/ and assets/ relative to the binary.
    check(0, cwd=tmp, DEMO=1, OFFSCREEN=1)
    check(0, cwd=tmp, DEMO=3, OFFSCREEN=1, FRAMES=1)
    # Explicit KAIRO_ROOT disables fallback so missing shaders still fail with exit 4.
    check(4, cwd=tmp, ROOT=tmp, DEMO=1, OFFSCREEN=1)
    check(6, DEMO=1, OFFSCREEN=1, CAPTURE=tmp)
    target = Path(tmp, "tiny.ppm")
    check(0, OFFSCREEN=1, WIDTH=341, HEIGHT=239, CAPTURE=target)
    assert target.read_bytes().startswith(b"P6\n341 239\n255\n")
    bad_layout = Path(tmp, "bad.json")
    bad_layout.write_text("{broken")
    check(2, DEMO=3, OFFSCREEN=1, LAYOUT=bad_layout)
    good_layout = Path(tmp, "good.json")
    good_layout.write_text('{"version":1,"groups":[{"id":"coffee_table","x":-2.5,"y":0.41,"z":-1.75}]}')
    check(0, DEMO=3, OFFSCREEN=1, LAYOUT=good_layout)
# The packaged room map must exist and hold data. An empty map is a failed asset.
with tempfile.TemporaryDirectory() as tmp:
    os.symlink(Path("shaders").resolve(), Path(tmp, "shaders"))
    assets = Path(tmp, "assets")
    assets.mkdir()
    for source in Path("assets").iterdir():
        os.symlink(source.resolve(), assets / source.name)
    check(0, cwd=tmp, DEMO=3, OFFSCREEN=1, FRAMES=1)
    (assets / "interior.ibl").unlink()
    check(4, cwd=tmp, DEMO=3, OFFSCREEN=1, FRAMES=1)
    (assets / "interior.ibl").touch()
    check(4, cwd=tmp, DEMO=3, OFFSCREEN=1, FRAMES=1)
print("Verified option errors, display failure, headless simulation, missing shaders, capture failure, layout reload, empty assets and odd viewport")
