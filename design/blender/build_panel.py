"""
RKS-2000XXL - 3D model of the front panel, built procedurally in Blender.

Run with Blender (GUI or headless):
    blender --background --python design/blender/build_panel.py -- --out assets/ui --scale 2
or with the `bpy` Python module:
    python design/blender/build_panel.py --out assets/ui --scale 2

Everything is placed from design/layout.json (reference pixels, 1458 x 1111).
1 reference pixel = 1 mm in the Blender scene (scene unit 0.001 m).

Outputs (in --out):
    panel.png        whole panel, top-down orthographic render (no slider cap,
                     no knob pointers / wheel dimple: the app draws those so
                     they can move)
    slider_cap.png   the Note Variation slider cap on a transparent background
    panel.blend      the scene, if --save-blend is given
"""

import json
import math
import os
import sys

import bpy
import bmesh
from mathutils import Vector

# ---------------------------------------------------------------- arguments
argv = sys.argv
argv = argv[argv.index("--") + 1:] if "--" in argv else argv[1:]


def arg(name, default):
    if name in argv:
        return argv[argv.index(name) + 1]
    return default


HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.abspath(arg("--out", os.path.join(ROOT, "assets", "ui")))
SCALE = float(arg("--scale", "2"))
SAMPLES = int(arg("--samples", "64"))
SAVE_BLEND = "--save-blend" in argv

with open(os.path.join(ROOT, "design", "layout.json")) as f:
    L = json.load(f)

W, H = L["width"], L["height"]
U = 0.001  # metres per reference pixel


def P(x, y, z=0.0):
    """reference pixel -> world position"""
    return Vector((x * U, -y * U, z * U))


# ---------------------------------------------------------------- scene reset
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.scale_length = 1.0

# ---------------------------------------------------------------- materials
def mat(name, rgb, rough=0.5, spec=0.5, metal=0.0, coat=0.0, emit=None):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*rgb, 1.0)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if "Specular IOR Level" in b.inputs:
        b.inputs["Specular IOR Level"].default_value = spec
    if coat and "Coat Weight" in b.inputs:
        b.inputs["Coat Weight"].default_value = coat
    if emit:
        b.inputs["Emission Color"].default_value = (*emit[0], 1.0)
        b.inputs["Emission Strength"].default_value = emit[1]
    return m


def srgb(h):
    """'#rrggbb' -> linear rgb"""
    h = h.lstrip("#")
    c = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c)


M = {
    "body": mat("body", srgb("#cfccc3"), rough=0.55, spec=0.35),
    "bodyFront": mat("bodyFront", srgb("#c9c6be"), rough=0.6, spec=0.3),
    "panelGray": mat("panelGray", srgb("#7f858d"), rough=0.6, spec=0.3),
    "labelWhite": mat("labelWhite", srgb("#e9e8e3"), rough=0.6, spec=0.3),
    "bezel": mat("bezel", srgb("#141516"), rough=0.35, spec=0.6),
    "lcd": mat("lcd", srgb("#0a1238"), rough=0.15, spec=0.6,
               emit=(srgb("#0d1a52"), 0.35)),
    "cream": mat("cream", srgb("#e2d8bd"), rough=0.42, spec=0.45),
    "blue": mat("blue", srgb("#1d3a6b"), rough=0.38, spec=0.5),
    "red": mat("red", srgb("#9c1a14"), rough=0.4, spec=0.5),
    "orange": mat("orange", srgb("#f07a22"), rough=0.4, spec=0.5),
    "pad": mat("pad", srgb("#6a625e"), rough=0.85, spec=0.2),
    "knob": mat("knob", srgb("#2a2b2e"), rough=0.45, spec=0.5),
    "capOrange": mat("capOrange", srgb("#d9744f"), rough=0.35, spec=0.5),
    "capWhite": mat("capWhite", srgb("#eeeeee"), rough=0.35, spec=0.5),
    "wheel": mat("wheel", srgb("#16202b"), rough=0.4, spec=0.5),
    "wheelInner": mat("wheelInner", srgb("#1c2633"), rough=0.3, spec=0.6),
    "ink": mat("ink", srgb("#2e2e2e"), rough=0.7, spec=0.2),
    "inkWhite": mat("inkWhite", srgb("#f4f4f4"), rough=0.7, spec=0.2),
    "slot": mat("slot", srgb("#0b0b0b"), rough=0.8, spec=0.1),
    "sliderCap": mat("sliderCap", srgb("#d7d9dc"), rough=0.25, spec=0.7, metal=0.3),
    "ledOff": mat("ledOff", srgb("#5a2a22"), rough=0.2, spec=0.8),
    "fLabel": mat("fLabel", srgb("#9a9a9a"), rough=0.6, spec=0.2),
    "floor": mat("floor", srgb("#1b1c1e"), rough=0.8, spec=0.2),
}

# ---------------------------------------------------------------- primitives
COLL = bpy.data.collections.new("Panel")
scene.collection.children.link(COLL)


def link(obj):
    COLL.objects.link(obj)
    return obj


def rounded_box(name, x0, y0, x1, y1, z0, z1, r, material, seg=4, top_only=False):
    """Box spanning reference px rect, z in px, bevelled edges radius r px."""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co.x = (x0 if v.co.x < 0 else x1) * U
        v.co.y = -(y0 if v.co.y > 0 else y1) * U
        v.co.z = (z0 if v.co.z < 0 else z1) * U
    bm.to_mesh(me)
    bm.free()
    ob = link(bpy.data.objects.new(name, me))
    ob.data.materials.append(material)
    if r > 0:
        md = ob.modifiers.new("bevel", "BEVEL")
        md.width = r * U
        md.segments = seg
        md.limit_method = "ANGLE"
        md.harden_normals = True  # keeps big flat faces flat while edges look round
        for p in ob.data.polygons:
            p.use_smooth = True
    return ob


def cylinder(name, x, y, r, z0, z1, material, verts=96, bevel=0.0, seg=3):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=verts,
                          radius1=r * U, radius2=r * U, depth=(z1 - z0) * U)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = link(bpy.data.objects.new(name, me))
    ob.location = P(x, y, (z0 + z1) / 2)
    ob.data.materials.append(material)
    if bevel > 0:
        md = ob.modifiers.new("bevel", "BEVEL")
        md.width = bevel * U
        md.segments = seg
        md.limit_method = "ANGLE"
        md.harden_normals = True
    # smooth sides, flat caps
    for p in ob.data.polygons:
        p.use_smooth = abs(p.normal.z) < 0.5
    return ob


FONT_REG = bpy.data.fonts.load(os.path.join(ROOT, "design", "fonts", "LiberationSans-Regular.ttf"))
FONT_BOLD = bpy.data.fonts.load(os.path.join(ROOT, "design", "fonts", "LiberationSans-Bold.ttf"))


LABEL_SCALE = 1.45  # all printed labels, relative to the first version


def text(t, x, y, size, z, material=None, align="CENTER", valign="CENTER", bold=True):
    cu = bpy.data.curves.new("txt", "FONT")
    cu.font = FONT_BOLD if bold else FONT_REG
    cu.body = t
    cu.size = size * U * 1.25 * LABEL_SCALE
    cu.align_x = align
    cu.align_y = valign
    cu.space_line = 0.95
    ob = link(bpy.data.objects.new("txt_" + t[:10], cu))
    ob.location = P(x, y, max(z, TOP + 1.0) + 0.05)  # always above the printed panels
    ob.data.materials.append(material or M["ink"])
    return ob


# ---------------------------------------------------------------- body
TOP = 12.0  # panel surface height (px)
BOTTOM_Y = L["body"]["topPanelBottom"]

# main top plate (slightly larger than image so edges fall off-frame)
body = rounded_box("body", -10, -10, W + 10, BOTTOM_Y, -60, TOP, 6, M["body"], seg=6)

# front chamfer: from the top plate down towards the front, visible from above
me = bpy.data.meshes.new("front")
bm = bmesh.new()
coords = [(-10, BOTTOM_Y, TOP), (W + 10, BOTTOM_Y, TOP),
          (W + 10, BOTTOM_Y + 58, -40), (-10, BOTTOM_Y + 58, -40)]
vs = [bm.verts.new(P(*c)) for c in coords]
bm.faces.new(vs)
bm.to_mesh(me)
bm.free()
front = link(bpy.data.objects.new("front", me))
front.data.materials.append(M["bodyFront"])
sol = front.modifiers.new("solid", "SOLIDIFY")
sol.thickness = 4 * U

# a little shelf/floor under everything (dark table) visible below the front
floor = rounded_box("floor", -400, -400, W + 400, H + 400, -120, -100, 0, M["floor"])

# ---------------------------------------------------------------- printed panels
for i, p in enumerate(L["panels"]):
    x0, y0, x1, y1 = p["rect"]
    z = TOP + 0.1 + 0.15 * i  # stack so overlapping prints never z-fight
    rounded_box("panel_" + p["id"], x0, y0, x1, y1, z, z + 0.1, 0, M[p["color"]])

for fr in L["frames"]:
    x0, y0, x1, y1 = fr["rect"]
    t = 1.2
    for (a, b, c, d) in [(x0, y0, x1, y0 + t), (x0, y1 - t, x1, y1),
                         (x0, y0, x0 + t, y1), (x1 - t, y0, x1, y1)]:
        rounded_box("frame", a, b, c, d, TOP, TOP + 0.5, 0, M["ink"])

for (xa, ya, xb, yb) in L["lines"]:
    rounded_box("line", xa, ya - 0.6, xb, ya + 0.6, TOP, TOP + 0.5, 0, M["ink"])

# ---------------------------------------------------------------- LCD
bx0, by0, bx1, by1 = L["lcd"]["bezel"]
gx0, gy0, gx1, gy1 = L["lcd"]["glass"]
rounded_box("bezel_base", bx0, by0, bx1, by1, TOP, TOP + 9, 7, M["bezel"], seg=5)
# upper "visor" strip of the bezel (it is thicker above the glass)
rounded_box("bezel_visor", bx0 + 50, by0 + 6, bx1 - 50, by0 + 46, TOP + 9, TOP + 12, 4, M["bezel"], seg=3)
# recessed glass well
rounded_box("lcd_glass", gx0, gy0, gx1, gy1, TOP + 4.5, TOP + 9.5, 2, M["lcd"], seg=2)

# ---------------------------------------------------------------- buttons
BTN_H = 9.0
for b in L["buttons"]:
    x, y, w, h = b["x"], b["y"], b["w"], b["h"]
    col = M[b["color"]]
    if b.get("shape") == "cursor":
        r = 4
    else:
        r = min(w, h) * 0.18
    # dark recess ring around the key gives the "sunk in the panel" look
    rounded_box("well_" + b["id"], x - w / 2 - 3, y - h / 2 - 3, x + w / 2 + 3, y + h / 2 + 3,
                TOP - 2, TOP + 0.3, 3, M["slot"], seg=2)
    rounded_box("btn_" + b["id"], x - w / 2, y - h / 2, x + w / 2, y + h / 2,
                TOP - 1, TOP + BTN_H, r, col, seg=5)
    if b.get("led"):
        lx, ly = b["led"]
        cylinder("led_" + b["id"], lx, ly, 3.6, TOP, TOP + 2.2, M["ledOff"], verts=24, bevel=1.4)

    label = b.get("label", "")
    sub = b.get("sub", "")
    bid = b["id"]
    if bid.startswith("F") and len(bid) == 2:
        # grey F-label tag
        rounded_box("ftag_" + bid, x - 18, 306, x + 18, 324, TOP, TOP + 0.6, 1, M["fLabel"], seg=1)
        text(bid, x, 315, 7.5, TOP + 0.6, M["inkWhite"])
        continue
    if bid.startswith("NUM"):
        text(label, x, y - 23, 9, TOP)
        if sub:
            rounded_box("subtag_" + bid, x - 26, y + 11, x + 26, y + 23, TOP, TOP + 0.4, 1, M["fLabel"], seg=1)
            text(sub, x, y + 17, 6, TOP + 0.4, M["ink"])
        continue
    if bid.startswith("CURSOR"):
        arrow = {"CURSOR_UP": "^", "CURSOR_DOWN": "v", "CURSOR_LEFT": "<", "CURSOR_RIGHT": ">"}[bid]
        text(arrow, x, y, 14, TOP + BTN_H, M["ink"])
        continue
    if bid in ("STEP_LEFT", "STEP_RIGHT", "BAR_LEFT", "BAR_RIGHT"):
        text(label, x, y - 25, 14 if "STEP" in bid else 12, TOP)
        if sub:
            rounded_box("subtag_" + bid, x - 26, y + 16, x + 26, y + 30, TOP, TOP + 0.4, 1, M["bezel"], seg=1)
            text(sub, x, y + 23, 6.5, TOP + 0.4, M["inkWhite"])
        continue
    if bid in ("SHIFT", "ENTER"):
        text(label, x, y - 20, 8, TOP)
        if sub:
            rounded_box("subtag_" + bid, x - 22, y + 12, x + 22, y + 24, TOP, TOP + 0.4, 1, M["fLabel"], seg=1)
            text(sub, x, y + 18, 5.2, TOP + 0.4, M["ink"])
        continue
    if bid.startswith("BANK_"):
        text(label, x, y - 38, 9, TOP + 0.4)
        continue
    if bid == "AFTER":
        text(label, x, y - 38, 9, TOP)
        rounded_box("subtag_AFTER", x - 26, y + 15, x + 26, y + 27, TOP, TOP + 0.4, 1, M["fLabel"], seg=1)
        text(sub, x, y + 21, 5.2, TOP + 0.4)
        continue
    if bid in ("FULL_LEVEL", "16_LEVELS", "NEXT_SEQ", "TRACK_MUTE"):
        text(label, x, y - 40, 9, TOP + 0.4)
        if sub:
            text(sub, x, y + 22, 7, TOP + 0.4, M["ink"])
        continue
    if bid in ("REC", "OVERDUB", "PLAY"):
        lx = b["led"][0]
        lines = label.split("\n")
        text(label, x + 9, y - 44 if len(lines) > 1 else y - 40, 9, TOP)
        continue
    # generic: label above the key (and above its LED, if it has one)
    nlines = label.count("\n") + 1
    top = b["led"][1] - 6 if b.get("led") else y - h / 2 - 4
    text(label, x, top - 7 - (nlines - 1) * 8, 9, TOP)

# ---------------------------------------------------------------- pads
PW, PH = L["pads"]["size"]
pad_no = [[13, 14, 15, 16], [9, 10, 11, 12], [5, 6, 7, 8], [1, 2, 3, 4]]
for ri, y in enumerate(L["pads"]["rows"]):
    for ci, x in enumerate(L["pads"]["cols"]):
        n = pad_no[ri][ci]
        rounded_box("padwell_%d" % n, x - PW / 2 - 4, y - PH / 2 - 4, x + PW / 2 + 4, y + PH / 2 + 4,
                    TOP - 2, TOP + 0.6, 4, M["slot"], seg=2)
        rounded_box("pad_%d" % n, x - PW / 2, y - PH / 2, x + PW / 2, y + PH / 2,
                    TOP - 1, TOP + 11, 8, M["pad"], seg=6)
        text("PAD %d" % n, x - PW / 2 + 1, y - PH / 2 - 11, 8, TOP + 0.4, M["inkWhite"], align="LEFT")
        text(L["padLetters"][n - 1], x + PW / 2 - 1, y - PH / 2 - 11, 8, TOP + 0.4, M["inkWhite"], align="RIGHT")

# ---------------------------------------------------------------- knobs (no pointer: drawn by the app)
for k in L["knobs"]:
    x, y, r = k["x"], k["y"], k["r"]
    # scale dots
    for i in range(11):
        a = math.radians(-135 + 27 * i)
        dx, dy = math.sin(a) * (r + 7), -math.cos(a) * (r + 7)
        cylinder("tick", x + dx, y + dy, 1.4, TOP, TOP + 0.5, M["ink"], verts=12)
    cylinder("knob_skirt_" + k["id"], x, y, r, TOP, TOP + 14, M["knob"], verts=128, bevel=2)
    # knurling
    for i in range(36):
        a = 2 * math.pi * i / 36
        bx = x + math.cos(a) * (r - 0.5)
        by = y + math.sin(a) * (r - 0.5)
        rb = rounded_box("knurl", bx - 1.6, by - 1.6, bx + 1.6, by + 1.6, TOP + 1, TOP + 13, 1, M["knob"], seg=1)
    cap = M["capOrange"] if k["cap"] == "orange" else M["capWhite"]
    cylinder("knob_cap_" + k["id"], x, y, r * 0.62, TOP + 14, TOP + 19, cap, verts=96, bevel=1.5)
    text(k["label"], x, y - r - 20, 9, TOP + 0.4)

# ---------------------------------------------------------------- data wheel (no dimple: drawn by the app)
wh = L["wheel"]
cylinder("wheel_outer", wh["x"], wh["y"], wh["r"], TOP, TOP + 16, M["wheel"], verts=160, bevel=4, seg=5)
for i in range(24):
    a = 2 * math.pi * i / 24
    bx = wh["x"] + math.cos(a) * (wh["r"] - 9)
    by = wh["y"] + math.sin(a) * (wh["r"] - 9)
    rounded_box("wheelrib", bx - 2, by - 2, bx + 2, by + 2, TOP + 15, TOP + 17, 1, M["wheel"], seg=1)
cylinder("wheel_inner", wh["x"], wh["y"], wh["r"] * 0.72, TOP + 14, TOP + 17.5, M["wheelInner"], verts=128, bevel=2)

# ---------------------------------------------------------------- slider
sl = L["slider"]
rounded_box("slider_slot", sl["x"] - 3.5, sl["trackTop"], sl["x"] + 3.5, sl["trackBottom"],
            TOP - 3, TOP + 0.3, 1.5, M["slot"], seg=2)
for i in range(11):
    ty = sl["trackTop"] + 12 + i * ((sl["trackBottom"] - sl["trackTop"] - 24) / 10)
    for side in (-1, 1):
        rounded_box("sltick", sl["x"] + side * 14, ty - 0.6, sl["x"] + side * 40, ty + 0.6,
                    TOP, TOP + 0.5, 0, M["ink"])
cw, ch = sl["capW"], sl["capH"]
scap = rounded_box("slider_cap", sl["x"] - cw / 2, 0 - ch / 2, sl["x"] + cw / 2, ch / 2,
                   TOP + 2, TOP + 16, 4, M["sliderCap"], seg=4)
# a grip line on the cap
grip = rounded_box("slider_grip", sl["x"] - cw / 2 + 4, -1.2, sl["x"] + cw / 2 - 4, 1.2,
                   TOP + 16, TOP + 16.6, 0, M["ink"])

# ---------------------------------------------------------------- free texts
for t in L["texts"]:
    text(t["t"], t["x"], t["y"], t["s"], TOP + 0.4)

text(L["productName"], 1400, 1010, 12, TOP, M["ink"], align="RIGHT")
text("MIDI PRODUCTION CENTER EMULATOR", 1400, 1030, 5.5, TOP, M["ink"], align="RIGHT")

# ---------------------------------------------------------------- camera, light, render settings
cam_data = bpy.data.cameras.new("cam")
cam_data.type = "ORTHO"
cam_data.ortho_scale = W * U
cam_data.clip_start = 0.01
cam_data.clip_end = 10
cam = bpy.data.objects.new("cam", cam_data)
scene.collection.objects.link(cam)
cam.location = P(W / 2, H / 2, 2000)
scene.camera = cam

sun_data = bpy.data.lights.new("sun", "SUN")
sun_data.energy = 3.4
sun_data.angle = math.radians(3.0)
sun = bpy.data.objects.new("sun", sun_data)
scene.collection.objects.link(sun)
# light from the upper-left, fairly low so keys cast visible shadows down-right
sun.rotation_euler = (math.radians(50), 0, math.radians(-38))


world = bpy.data.worlds.new("world")
world.use_nodes = True
world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.55, 0.56, 0.6, 1)
world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.35
scene.world = world

scene.view_settings.exposure = 0.85
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = SAMPLES
scene.cycles.use_denoising = True
scene.cycles.max_bounces = 4
scene.render.resolution_x = int(round(W * SCALE))
scene.render.resolution_y = int(round(H * SCALE))
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = "PNG"
scene.render.image_settings.color_mode = "RGBA"
try:
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Punchy"
except TypeError:
    try:
        scene.view_settings.look = "Medium High Contrast"
    except TypeError:
        pass

os.makedirs(OUT, exist_ok=True)

if SAVE_BLEND:
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "panel.blend"))

only = arg("--only", "all")

# ---- pass 1: panel (slider cap hidden)
if only in ("all", "panel"):
    scap.hide_render = True
    grip.hide_render = True
    scene.render.film_transparent = False
    scene.render.filepath = os.path.join(OUT, "panel.png")
    bpy.ops.render.render(write_still=True)
    print("wrote", scene.render.filepath)

# ---- pass 2: slider cap alone, transparent, cropped by the app
if only in ("all", "slider"):
    for ob in COLL.objects:
        ob.hide_render = ob not in (scap, grip)
    scap.hide_render = False
    grip.hide_render = False
    floor.hide_render = True
    scene.render.film_transparent = True
    # render only a small window around the cap: move camera to the cap and shrink frame
    cam.location = P(sl["x"], 0, 2000)
    cam_data.ortho_scale = (cw + 40) * U
    scene.render.resolution_x = int(round((cw + 40) * SCALE))
    scene.render.resolution_y = int(round((ch + 40) * SCALE))
    scene.render.filepath = os.path.join(OUT, "slider_cap.png")
    bpy.ops.render.render(write_still=True)
    print("wrote", scene.render.filepath)
