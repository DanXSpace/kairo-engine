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

    # Exercise glTF emissiveFactor (pure green glow on black albedo) and alphaMode BLEND:
    # place two translucent panes in deliberately reversed primitive order (near blue before far red)
    # to verify per-part clip-space back-to-front sorting (near blue 0.70 over far red 0.70 -> blue > red).
    eb_data = bytearray()
    eb_doc = dict(asset={"version": "2.0"}, bufferViews=[], accessors=[],
                  materials=[], meshes=[], nodes=[], scenes=[{"nodes": [0, 1, 2]}])
    verts = [0,0,0, 1,0,0, 1,2,0, 0,0,0, 1,2,0, 0,2,0]
    eb_view = len(eb_doc["bufferViews"])
    eb_payload = struct.pack(f"<{len(verts)}f", *verts)
    eb_doc["bufferViews"].append(dict(buffer=0, byteOffset=0, byteLength=len(eb_payload)))
    eb_data.extend(eb_payload)
    eb_doc["accessors"].append(dict(bufferView=eb_view, componentType=5126, count=6, type="VEC3"))
    eb_doc["materials"] = [
        dict(doubleSided=True, emissiveFactor=[0.0, 1.0, 0.0],
             pbrMetallicRoughness=dict(baseColorFactor=[0.0, 0.0, 0.0, 1.0], metallicFactor=0.0, roughnessFactor=1.0)),
        dict(doubleSided=True, alphaMode="BLEND",
             pbrMetallicRoughness=dict(baseColorFactor=[0.0, 0.0, 1.0, 0.70], metallicFactor=0.0, roughnessFactor=0.2)),
        dict(doubleSided=True, alphaMode="BLEND",
             pbrMetallicRoughness=dict(baseColorFactor=[1.0, 0.0, 0.0, 0.70], metallicFactor=0.0, roughnessFactor=0.8)),
    ]
    for i, tr in enumerate([[0, 0, 0], [1, 0, 0.45], [1, 0, -0.45]]):
        eb_doc["meshes"].append(dict(primitives=[dict(attributes=dict(POSITION=0), material=i)]))
        eb_doc["nodes"].append(dict(mesh=i, translation=tr))
    eb_doc["buffers"] = [dict(byteLength=len(eb_data))]
    eb_meta = json.dumps(eb_doc).encode()
    eb_meta += b" " * (-len(eb_meta) % 4)
    eb_data.extend(bytes(-len(eb_data) % 4))
    eb_glb = (struct.pack("<4sIII4s", b"glTF", 2, 28+len(eb_meta)+len(eb_data), len(eb_meta), b"JSON")
              + eb_meta + struct.pack("<I4s", len(eb_data), b"BIN\0") + eb_data)
    eb_asset = Path(tmp, "emissive_blend.glb")
    eb_frame = Path(tmp, "emissive_blend.ppm")
    eb_asset.write_bytes(eb_glb)
    env.update(KAIRO_GLTF=str(eb_asset), KAIRO_CAPTURE=str(eb_frame))
    subprocess.run([binary], env=env, check=True, timeout=30)
    im2 = Image.open(eb_frame)
    im2.save("build/gltf_blend.png")
    patch2 = im2.crop((625, 390, 770, 520))
    px2 = list(patch2.get_flattened_data() if hasattr(patch2, "get_flattened_data") else patch2.getdata())
    # Emissive green panel: strong green over red and blue.
    green = [i for i, (r, g, b) in enumerate(px2) if g > 150 and g > r + 70 and g > b + 70]
    # Back-to-front sorted overlap: near blue (alpha 0.7) drawn AFTER far red (alpha 0.7) -> blue dominates while red still bleeds through.
    blue_over_red = [i for i, (r, g, b) in enumerate(px2) if b > 140 and b > r + 25 and r > g + 15]
    assert len(green) > 100 and len(blue_over_red) > 30, (len(green), len(blue_over_red))
    print("Verified independent PNG/JPEG materials, emissiveFactor, back-to-front BLEND sorting, and malformed image rejection")
