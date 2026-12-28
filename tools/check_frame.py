"""Validate raw framebuffer captures and save a lossless PNG for inspection."""
from math import sin
import sys
from PIL import Image, ImageChops, ImageStat

scene, source, dest = sys.argv[1:4]
im = Image.open(source)
assert im.mode == "RGB"
interiors = {"room", "apartment", "kitchen", "resident", "bedroom", "bath", "sitting", "sleeping"}
sizes = {"grid": (1920, 1080), "editor": (1440, 900), "empire": (1440, 900)}
assert im.size == ((1600, 1000) if scene in interiors else sizes.get(scene, (960, 540)))
if scene == "triangle":
    assert im.getpixel((5, 5)) == (10, 14, 25)
    r, g, b = im.getpixel((480, 125))
    assert r > 200 and b < 120 and g < 110
    assert im.getpixel((320, 415))[2] > 210
    assert im.getpixel((640, 415))[1] > 210
    count = im.width * im.height - max(im.getcolors(im.width * im.height))[0]
    assert 65000 < count < 67000
elif scene == "cube":
    # The floor is submitted last. Losing depth testing covers the blue cube.
    for xy in [(405, 255), (530, 250), (480, 320)]:
        r, g, b = im.getpixel(xy)
        assert r < 40 and b > 150 and g > r
    assert im.getpixel((310, 250))[0] > 160
    assert im.getpixel((670, 310))[1] > 130
    assert im.getpixel((405, 255))[2] > im.getpixel((530, 250))[2] + 20
    before = Image.open(sys.argv[4])
    # Radeon can round static channels one level apart between frames; dynamic shadows extend slightly past the spinning cube.
    bounds = ImageChops.difference(before, im).point(lambda d: max(0, d - 1)).getbbox()
    assert bounds and bounds[0] >= 260 and bounds[2] <= 660
    assert bounds[2] - bounds[0] > 250
elif scene == "sandbox":
    r, g, b = im.getpixel((475, 230))
    assert r > 230 and g > 180 and b < 65  # selected edge
    assert im.getpixel((470, 378))[1] > 140
    assert im.getpixel((685, 270))[0] > 200
    assert im.getpixel((480, 442))[0] < 150  # contact texture
elif scene == "grid":
    # Sample all projected centers. Four orange columns spin among the static rows.
    density = 1080 / (33 * .8)
    for row in range(25):
        for col in range(44):
            x = round(960 + (col - 21.5) * density)
            y = round(540 + (row - 12) * density * sin(1.48))
            r, g, b = im.getpixel((x, y))
            if col % 11 == 5:
                assert r > 210 and r > b + 100, (row, col)
            else:
                assert r < 115 and b > r + 50 and b > 80, (row, col)
elif scene == "apartment":
    assert im.getpixel((10, 10)) == (31, 41, 51)
    oak = ImageStat.Stat(im.crop((624, 381, 640, 397)))
    r, g, b = oak.mean
    assert r > g + 20 > b + 40 and r > 145 and oak.stddev[0] > 3  # parquet grain
    assert im.getpixel((854, 342))[1] > 200  # paper shade
    r, g, b = im.getpixel((900, 300))
    assert b > r + 20 and b > g + 20  # dusk skyline
    assert im.getpixel((1245, 479))[1] > 150  # bath
    assert im.getpixel((1090, 708))[1] > im.getpixel((1090, 708))[0]  # blanket
    r, g, b = im.getpixel((444, 538))
    assert g > r + 12 and b > r + 8  # book
elif scene == "room":
    # The GLB upholstery has high-frequency decoration and dark carved trim.
    leather = ImageStat.Stat(im.crop((310, 420, 840, 600)))
    assert leather.mean[0] > leather.mean[2] + 20 and leather.stddev[0] > 24
    marble = ImageStat.Stat(im.crop((1020, 620, 1250, 720)))
    assert marble.mean[2] > 150 and marble.stddev[0] > 12
    # No cutaway backdrop should show through the top of this interior view.
    assert im.getpixel((10, 10)) != (31, 41, 51)
    # A lit pair of panes straddles a dark vertical divider. The old flat
    # skyline also had high contrast, but lacked this foreground structure.
    def pane(x0, x1):
        return ImageStat.Stat(im.crop((x0, 162, x1, 192))).mean[0]

    lit = min(pane(772, 780), pane(785, 793))
    assert lit > max(pane(781, 784), pane(799, 810)) + 20, "missing near facade"
    far = ImageStat.Stat(im.crop((1100, 72, 1510, 293)))
    assert far.stddev[2] > 25
elif scene == "kitchen":
    oven = ImageStat.Stat(im.crop((442, 546, 615, 769)))
    sink = ImageStat.Stat(im.crop((1130, 506, 1304, 568)))
    assert oven.mean[0] < 100 and oven.stddev[0] > 50
    assert sink.stddev[0] > 18
elif scene == "resident":
    face = ImageStat.Stat(im.crop((725, 293, 805, 438)))
    shirt = ImageStat.Stat(im.crop((730, 660, 870, 820)))
    assert face.mean[0] > face.mean[2] + 50 and face.stddev[0] > 6
    assert shirt.mean[1] > shirt.mean[0] + 35
elif scene == "bedroom":
    duvet = ImageStat.Stat(im.crop((640, 470, 1100, 584)))
    throw = ImageStat.Stat(im.crop((677, 711, 1020, 800)))
    assert duvet.mean[0] > 190 and duvet.stddev[0] > 3
    assert throw.mean[1] > throw.mean[0] + 15
elif scene == "bath":
    water = ImageStat.Stat(im.crop((674, 332, 904, 478)))
    assert water.mean[2] > water.mean[0] + 12 and water.stddev[0] > 15
elif scene in ("sitting", "sleeping"):
    if scene == "sitting":
        torso, leg = (720, 375, 792, 487), (825, 683, 880, 752)
    else:
        torso, leg = (531, 475, 622, 530), (877, 646, 947, 690)
    shirt = ImageStat.Stat(im.crop(torso)).mean
    denim = ImageStat.Stat(im.crop(leg)).mean
    assert shirt[1] > shirt[0] + 35 and denim[2] > denim[0] + 10
elif scene == "normals":
    assert im.getpixel((100, 400))[1] == 255
    assert im.getpixel((405, 255))[2] > 230
    assert im.getpixel((530, 250))[0] > 230
elif scene == "editor":
    # Top toolbar, left hierarchy, right inspector, bottom asset browser, central apartment viewport.
    assert max(abs(a - b) for a, b in zip(im.getpixel((150, 20)), (26, 34, 44))) <= 2
    assert max(abs(a - b) for a, b in zip(im.getpixel((120, 450)), (19, 25, 32))) <= 2
    assert max(abs(a - b) for a, b in zip(im.getpixel((1320, 450)), (19, 25, 32))) <= 2
    assert max(abs(a - b) for a, b in zip(im.getpixel((700, 896)), (19, 25, 32))) <= 2
    # Active Play button teal accent on top right.
    r, g, b = im.getpixel((1360, 14))
    assert g > r and b > r and g > 120
    # Central 3D viewport shows warm apartment floor and selected gold coffee table + red/blue gizmo.
    vp = im.crop((300, 120, 1100, 740))
    colors = vp.getcolors(600000)
    assert any(r > 200 and g < 110 and b < 110 for _, (r, g, b) in colors), "missing red X gizmo"
    assert any(b > 200 and r < 120 for _, (r, g, b) in colors), "missing blue Z gizmo"
    assert any(r > 180 and g > 120 and b < 100 for _, (r, g, b) in colors), "missing warm oak apartment"
elif scene == "empire":
    # Top resource bar, left household card, bottom action dock, central 3D resident in apartment.
    assert max(abs(a - b) for a, b in zip(im.getpixel((750, 20)), (26, 34, 44))) <= 12
    # Active 1X speed button teal accent in top bar.
    r, g, b = im.getpixel((1150, 20))
    assert g > r and b > r and g > 120
    # Left resident card dark backdrop and teal energy bar.
    assert im.getpixel((200, 320))[0] < 45 and im.getpixel((200, 320))[2] < 65
    # Resident teal shirt visible in center viewport above warm oak planks.
    center = im.crop((600, 260, 840, 620)).getcolors(120000)
    assert any(g > r + 25 and b > r + 20 for _, (r, g, b) in center), "missing resident in apartment"
    assert any(r > 180 and g > 120 and b < 100 for _, (r, g, b) in center), "missing warm oak apartment"
else:
    raise ValueError(scene)
im.save(dest)
print("Verified", dest)
