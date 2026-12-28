"""Exercise the editor's glTF re-upload after the stock room has occupied map IDs."""
import io
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
from PIL import Image

binary = Path(sys.argv[1]).resolve()
env = {k: v for k, v in os.environ.items() if not k.startswith("KAIRO_")}
env.update(KAIRO_WIDTH="1440", KAIRO_HEIGHT="900", KAIRO_OFFSCREEN="1", KAIRO_FIXED="1")
data = bytearray()
doc = dict(asset={"version": "2.0"}, bufferViews=[], accessors=[], images=[],
           textures=[], materials=[], meshes=[], nodes=[], scenes=[{"nodes": [0, 1]}])


def add_view(payload):
    data.extend(bytes(-len(data) % 4))
    doc["bufferViews"].append(dict(buffer=0, byteOffset=len(data), byteLength=len(payload)))
    data.extend(payload)
    return len(doc["bufferViews"]) - 1


def accessor(values, kind):
    view = add_view(struct.pack(f"<{len(values)}f", *values))
    doc["accessors"].append(dict(bufferView=view, componentType=5126, count=6, type=kind))


# Two adjacent upright panels. Each node owns one mesh and its own base color.
accessor([0,0,0, 1,0,0, 1,2,0, 0,0,0, 1,2,0, 0,2,0], "VEC3")
accessor([0,0, 1,0, 1,1, 0,0, 1,1, 0,1], "VEC2")
for i, (fmt, rgb) in enumerate([("PNG", (240, 5, 5)), ("JPEG", (5, 5, 240))]):
    buf = io.BytesIO()
    Image.new("RGB", (8, 8), rgb).save(buf, format=fmt)
    doc["images"].append(dict(bufferView=add_view(buf.getvalue()), mimeType="image/"+fmt.lower()))
    doc["textures"].append(dict(source=i))
    doc["materials"].append(dict(doubleSided=True, pbrMetallicRoughness=dict(
        metallicFactor=0, baseColorTexture={"index": i})))
    doc["meshes"].append(dict(primitives=[dict(attributes=dict(POSITION=0, TEXCOORD_0=1), material=i)]))
    doc["nodes"].append(dict(mesh=i, translation=[i, 0, 0]))

doc["buffers"] = [dict(byteLength=len(data))]
metadata = json.dumps(doc).encode()
metadata += b" " * (-len(metadata) % 4)
data.extend(bytes(-len(data) % 4))
glb = (struct.pack("<4sIII4s", b"glTF", 2, 28+len(metadata)+len(data), len(metadata), b"JSON")
       + metadata + struct.pack("<I4s", len(data), b"BIN\0") + data)
with tempfile.TemporaryDirectory(dir="build") as tmp:
    asset = Path(tmp, "two.glb")
    layout = Path(tmp, "layout.json")
    frame = Path(tmp, "frame.ppm")
    env.update(KAIRO_GLTF=str(asset), KAIRO_LAYOUT=str(layout), KAIRO_CAPTURE=str(frame))
    layout.write_text(json.dumps(dict(version=1, groups=[], spawned=[
        dict(kind="custom", id="panel", x=0, y=0.35, z=0)])))
    asset.write_bytes(glb)
    subprocess.run([binary], env=env, check=True, timeout=30)
    im = Image.open(frame)
    im.save("build/gltf.png")
    patch = im.crop((625, 390, 770, 520))
    pixels = list(patch.get_flattened_data() if hasattr(patch, "get_flattened_data") else patch.getdata())
    red = [i % patch.width for i, (r,g,b) in enumerate(pixels) if r > g+80 and r > b+80]
    blue = [i % patch.width for i, (r,g,b) in enumerate(pixels) if b > g+80 and b > r+80]
    assert len(red)>100 and len(blue)>100 and max(red)<=min(blue)+12, (len(red), len(blue))
    asset.write_bytes(glb.replace(b"\x89PNG", b"BAD!"))
    assert subprocess.run([binary], env=env, timeout=30).returncode == 4
    print("Verified independent PNG/JPEG materials and malformed image rejection")
