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


class NodeKit:
    """small helpers for building shader node trees"""

    def __init__(self, m):
        self.nt = m.node_tree
        self.n = self.nt.nodes
        self.ln = self.nt.links

    def node(self, kind, **inputs):
        nd = self.n.new(kind)
        for k, v in inputs.items():
            nd.inputs[k].default_value = v
        return nd

    def link(self, a, b):
        self.ln.new(a, b)

    def math(self, op, a, b=None, clamp=False):
        nd = self.n.new("ShaderNodeMath")
        nd.operation = op
        nd.use_clamp = clamp
        for i, v in enumerate((a, b)):
            if v is None:
                continue
            if isinstance(v, (int, float)):
                nd.inputs[i].default_value = v
            else:
                self.ln.new(v, nd.inputs[i])
        return nd.outputs[0]

    def ramp(self, fac, stops):
        """stops: [(position, value 0..1)] -> greyscale ramp output"""
        r = self.n.new("ShaderNodeValToRGB")
        els = r.color_ramp.elements
        while len(els) < len(stops):
            els.new(0.5)
        for e, (pos, v) in zip(els, stops):
            e.position = pos
            e.color = (v, v, v, 1)
        self.ln.new(fac, r.inputs["Fac"])
        return r.outputs["Color"]

    def noise(self, vec, scale, detail=2.0, rough=0.5, loc=(0, 0, 0), rot=(0, 0, 0), stretch=(1, 1, 1)):
        mp = self.n.new("ShaderNodeMapping")
        mp.inputs["Location"].default_value = loc
        mp.inputs["Rotation"].default_value = rot
        mp.inputs["Scale"].default_value = stretch
        self.ln.new(vec, mp.inputs["Vector"])
        nz = self.n.new("ShaderNodeTexNoise")
        nz.inputs["Scale"].default_value = scale
        nz.inputs["Detail"].default_value = detail
        nz.inputs["Roughness"].default_value = rough
        self.ln.new(mp.outputs["Vector"], nz.inputs["Vector"])
        return nz.outputs["Fac"]


def worn_metal_paint(name, rgb, rough=0.34, metal=0.55, coat=0.6, edge_box=None, edge_px=0.0,
                     scratches=1.0, chips=1.0):
    """Blue metallic paint over brushed aluminium, scratched and worn.

    edge_box (x0, y0, x1, y1 reference px, the object's own extent): the paint is worn
    through to the metal within about edge_px of that box's edges (irregular, chipped).
    """
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    k = NodeKit(m)
    paint = k.n["Principled BSDF"]
    out = k.n["Material Output"]
    paint.inputs["Roughness"].default_value = rough
    paint.inputs["Metallic"].default_value = metal
    if "Coat Weight" in paint.inputs:
        paint.inputs["Coat Weight"].default_value = coat
        paint.inputs["Coat Roughness"].default_value = 0.14
    bare = k.node("ShaderNodeBsdfPrincipled")
    bare.inputs["Metallic"].default_value = 1.0
    bare.inputs["Roughness"].default_value = 0.42
    bare_col = k.n.new("ShaderNodeMix")
    bare_col.data_type = "RGBA"
    bare_col.inputs[6].default_value = (*srgb("#b4b8c0"), 1.0)
    bare_col.inputs[7].default_value = (*srgb("#5d6068"), 1.0)
    k.ln.new(bare_col.outputs[2], bare.inputs["Base Color"])

    obj = k.n.new("ShaderNodeTexCoord").outputs["Object"]  # metres; 1 px = 1 mm

    # brushed: very fine streaks along x (stretched noise), in colour and in the surface
    brushed = k.noise(obj, 1.0, detail=3.0, rough=0.6, stretch=(45.0, 2600.0, 45.0))
    brushed2 = k.noise(obj, 1.0, detail=2.0, rough=0.5, stretch=(90.0, 6000.0, 90.0), loc=(3.1, 0.7, 0))
    streak = k.math("MULTIPLY_ADD", brushed, 0.6)
    k.ln.new(brushed2, streak.node.inputs[2])
    mixc = k.n.new("ShaderNodeMix")
    mixc.data_type = "RGBA"
    k.ln.new(k.ramp(streak, [(0.25, 0.0), (1.1, 1.0)]), mixc.inputs[0])
    mixc.inputs[6].default_value = (*[c * 0.9 for c in rgb], 1.0)
    mixc.inputs[7].default_value = (*[min(1.0, c * 1.12 + 0.004) for c in rgb], 1.0)

    # grime: a soft cloudy darkening
    grime = k.noise(obj, 9.0, detail=6.0, rough=0.6, loc=(7.3, 1.1, 0))
    grime_m = k.ramp(grime, [(0.45, 0.0), (0.75, 1.0)])
    bare_dirt = k.ramp(k.noise(obj, 40.0, detail=8.0, rough=0.7, loc=(2.2, 4.4, 0)), [(0.4, 0.0), (0.8, 0.85)])
    k.ln.new(k.math("MAXIMUM", bare_dirt, k.math("MULTIPLY", streak, 0.35)), bare_col.inputs[0])
    k.ln.new(k.math("ADD", 0.48, k.math("MULTIPLY", bare_dirt, 0.3)), bare.inputs["Roughness"])
    dirty = k.n.new("ShaderNodeMix")
    dirty.data_type = "RGBA"
    dirty.blend_type = "MULTIPLY"
    k.ln.new(k.math("MULTIPLY", grime_m, 0.35), dirty.inputs[0])
    k.ln.new(mixc.outputs[2], dirty.inputs[6])
    dirty.inputs[7].default_value = (0.35, 0.36, 0.42, 1.0)
    k.ln.new(dirty.outputs[2], paint.inputs["Base Color"])
    # grime and streaks also change the gloss
    k.ln.new(k.math("ADD", k.math("MULTIPLY", grime_m, 0.25), rough), paint.inputs["Roughness"])

    # scratches: contour lines of stretched noise (long thin wiggly lines), only in places
    wear = None
    if scratches > 0:
        for i, (ang, sc) in enumerate(((0.35, 40.0), (-0.6, 52.0), (1.25, 36.0))):
            nz = k.noise(obj, 1.0, detail=1.5, rough=0.4, rot=(0, 0, ang), stretch=(2.0, sc, 2.0),
                         loc=(i * 1.7, i * 2.3, 0))
            line = k.ramp(k.math("ABSOLUTE", k.math("SUBTRACT", nz, 0.5)), [(0.0, 1.0), (0.009, 0.0)])
            where = k.ramp(k.noise(obj, 3.0 + i, detail=2.0, loc=(i * 4.1, 0.3, 0)), [(0.58, 0.0), (0.7, 1.0)])
            sc_m = k.math("MULTIPLY", line, where)
            wear = sc_m if wear is None else k.math("MAXIMUM", wear, sc_m)
        wear = k.math("MULTIPLY", wear, 0.7 * scratches)

    # chips: small worn spots here and there
    if chips > 0:
        ch = k.ramp(k.noise(obj, 55.0, detail=8.0, rough=0.65, loc=(11.0, 5.0, 0)), [(0.70, 0.0), (0.74, 1.0)])
        dens = k.ramp(k.noise(obj, 2.5, detail=1.0, loc=(2.0, 9.0, 0)), [(0.5, 0.0), (0.7, 1.0)])
        ch = k.math("MULTIPLY", k.math("MULTIPLY", ch, dens), chips)
        wear = ch if wear is None else k.math("MAXIMUM", wear, ch)

    # worn edges: the paint is rubbed off near the outline, irregularly
    if edge_box is not None:
        x0, y0, x1, y1 = edge_box
        sep = k.n.new("ShaderNodeSeparateXYZ")
        k.ln.new(obj, sep.inputs[0])
        px = k.math("MULTIPLY", sep.outputs["X"], 1000.0)
        py = k.math("MULTIPLY", sep.outputs["Y"], -1000.0)
        dx = k.math("MINIMUM", k.math("SUBTRACT", px, x0), k.math("SUBTRACT", x1, px))
        dy = k.math("MINIMUM", k.math("SUBTRACT", py, y0), k.math("SUBTRACT", y1, py))
        d = k.math("MINIMUM", dx, dy)
        rag = k.noise(obj, 22.0, detail=8.0, rough=0.7, loc=(5.0, 3.0, 0))
        rag2 = k.noise(obj, 4.0, detail=3.0, loc=(1.0, 8.0, 0))
        # distance pushed in and out by the noise: ragged, uneven wear
        dd = k.math("SUBTRACT", d, k.math("ADD", k.math("MULTIPLY", rag, edge_px * 0.9),
                                            k.math("MULTIPLY", rag2, edge_px * 1.2)))
        dn = k.math("DIVIDE", dd, edge_px * 4.0)
        edge = k.ramp(dn, [(0.0, 1.0), (0.05, 0.0)])
        wear = edge if wear is None else k.math("MAXIMUM", wear, edge)
        # a dark dirty band just inside the worn edge
        band = k.ramp(dn, [(0.03, 1.0), (0.22, 0.0)])
        k.ln.new(k.math("ADD", k.math("MULTIPLY", band, 0.35), k.math("MULTIPLY", grime_m, 0.35)), dirty.inputs[0])

    # surface: brushed streaks + a step at the edge of the paint
    bump = k.node("ShaderNodeBump", Strength=0.12, Distance=0.00004)
    k.ln.new(streak, bump.inputs["Height"])
    if wear is not None:
        bump2 = k.node("ShaderNodeBump", Strength=0.35, Distance=0.0002)
        k.ln.new(k.math("MULTIPLY", wear, -1.0), bump2.inputs["Height"])
        k.ln.new(bump.outputs["Normal"], bump2.inputs["Normal"])
        k.ln.new(bump2.outputs["Normal"], paint.inputs["Normal"])
        k.ln.new(bump.outputs["Normal"], bare.inputs["Normal"])
        mix = k.n.new("ShaderNodeMixShader")
        k.ln.new(k.math("MINIMUM", wear, 1.0), mix.inputs[0])
        k.ln.new(paint.outputs[0], mix.inputs[1])
        k.ln.new(bare.outputs[0], mix.inputs[2])
        k.ln.new(mix.outputs[0], out.inputs["Surface"])
    else:
        k.ln.new(bump.outputs["Normal"], paint.inputs["Normal"])
    return m


def worn_rubber(name, rgb):
    """pads: light grey rubber, polished where the fingers hit, dirty towards the edges"""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    k = NodeKit(m)
    b = k.n["Principled BSDF"]
    gen = k.n.new("ShaderNodeTexCoord").outputs["Generated"]
    obj = k.n.new("ShaderNodeTexCoord").outputs["Object"]
    rnd = k.n.new("ShaderNodeObjectInfo").outputs["Random"]
    sep = k.n.new("ShaderNodeSeparateXYZ")
    k.ln.new(gen, sep.inputs[0])
    cx = k.math("SUBTRACT", sep.outputs["X"], k.math("ADD", 0.47, k.math("MULTIPLY", rnd, 0.08)))
    cy = k.math("SUBTRACT", sep.outputs["Y"], k.math("ADD", 0.45, k.math("MULTIPLY", rnd, 0.1)))
    r = k.math("SQRT", k.math("ADD", k.math("MULTIPLY", cx, cx), k.math("MULTIPLY", cy, cy)))
    blot = k.noise(obj, 30.0, detail=5.0, rough=0.6)
    r2 = k.math("ADD", r, k.math("MULTIPLY", blot, 0.18))
    polish = k.ramp(r2, [(0.15, 1.0), (0.45, 0.0)])         # 1 in the hit area
    edge = k.ramp(r2, [(0.36, 0.0), (0.66, 1.0)])           # 1 near the edges (dirt)
    speck = k.ramp(k.noise(obj, 260.0, detail=3.0), [(0.58, 0.0), (0.68, 1.0)])
    smudge = k.ramp(k.noise(obj, 45.0, detail=6.0, rough=0.7, loc=(3.0, 1.0, 0)), [(0.5, 0.0), (0.75, 1.0)])
    col = k.n.new("ShaderNodeMix")
    col.data_type = "RGBA"
    k.ln.new(k.math("MULTIPLY", polish, k.math("ADD", 0.5, k.math("MULTIPLY", rnd, 0.5))), col.inputs[0])
    col.inputs[6].default_value = (*rgb, 1.0)
    col.inputs[7].default_value = (*[min(1.0, c * 1.18) for c in rgb], 1.0)
    dirt = k.n.new("ShaderNodeMix")
    dirt.data_type = "RGBA"
    k.ln.new(k.math("MINIMUM", k.math("ADD", k.math("ADD", k.math("MULTIPLY", edge, 0.8),
                                                        k.math("MULTIPLY", speck, 0.28)),
                                             k.math("MULTIPLY", smudge, 0.35)), 1.0),
             dirt.inputs[0])
    k.ln.new(col.outputs[2], dirt.inputs[6])
    dirt.inputs[7].default_value = (rgb[0] * 0.48, rgb[1] * 0.45, rgb[2] * 0.40, 1.0)  # old, slightly yellowed grime
    k.ln.new(dirt.outputs[2], b.inputs["Base Color"])
    # rubber is matte; the polished centre is a bit glossier
    k.ln.new(k.math("SUBTRACT", 0.8, k.math("MULTIPLY", polish, 0.38)), b.inputs["Roughness"])
    bump = k.node("ShaderNodeBump", Strength=0.25, Distance=0.0003)
    k.ln.new(k.noise(obj, 180.0, detail=4.0), bump.inputs["Height"])
    k.ln.new(bump.outputs["Normal"], b.inputs["Normal"])
    return m


BLUE_BODY = srgb("#2e3f96")
M = {
    # the body: deep blue metallic paint, like the real machine
    "body": worn_metal_paint("body", BLUE_BODY, edge_box=(0, 0, W, L["body"]["topPanelBottom"] + 6),
                             edge_px=24.0),
    "bodyFront": mat("bodyFront", srgb("#1e1f23"), rough=0.5, spec=0.35),
    # the pad and knob areas: a slightly darker blue plate with a light rim
    "panelGray": worn_metal_paint("panelNavy", srgb("#25348a"), rough=0.38, metal=0.5, coat=0.5, chips=0.6),
    "labelWhite": worn_metal_paint("panelLight", srgb("#3149a8"), rough=0.36, metal=0.5, coat=0.5, chips=0.4),
    "rim": mat("rim", srgb("#6f86d6"), rough=0.35, spec=0.5, metal=0.3),
    "bezel": mat("bezel", srgb("#121316"), rough=0.55, spec=0.35),
    "bezelLip": mat("bezelLip", srgb("#2a2c31"), rough=0.6, spec=0.3),
    # yellow-green backlit glass (the app draws the dark dots on it)
    "lcd": mat("lcd", srgb("#7f9a12"), rough=0.5, spec=0.2,
               emit=(srgb("#a9c62a"), 0.9)),
    "cream": mat("key", srgb("#e7e8ea"), rough=0.3, spec=0.5, coat=0.35),
    "shiftKey": mat("shiftKey", srgb("#efe6a2"), rough=0.3, spec=0.5, coat=0.35),
    "blue": mat("blueKey", srgb("#2c62dc"), rough=0.22, spec=0.6, coat=0.6),
    "red": mat("redKey", srgb("#de2f57"), rough=0.26, spec=0.55, coat=0.5),
    "orange": mat("orangeKey", srgb("#f28a26"), rough=0.26, spec=0.55, coat=0.5),
    "pad": worn_rubber("pad", srgb("#c4c5c8")),
    "knob": mat("knob", srgb("#1d1e21"), rough=0.4, spec=0.5),
    "capOrange": mat("capMagenta", srgb("#d2386f"), rough=0.28, spec=0.55, coat=0.5),
    "capWhite": mat("capWhite", srgb("#e9eaec"), rough=0.28, spec=0.55, coat=0.5),
    "wheel": mat("wheel", srgb("#151618"), rough=0.4, spec=0.5),
    "wheelInner": mat("wheelInner", srgb("#1f2024"), rough=0.3, spec=0.6),
    # printing: white on the blue body, dark blue on the light tags, green accents
    "ink": mat("ink", srgb("#f1f3f8"), rough=0.6, spec=0.2),
    "inkDark": mat("inkDark", srgb("#1d2766"), rough=0.6, spec=0.2),
    "inkWhite": mat("inkWhite", srgb("#f4f4f4"), rough=0.6, spec=0.2),
    "inkGreen": mat("inkGreen", srgb("#74d67e"), rough=0.6, spec=0.2),
    "inkYellow": mat("inkYellow", srgb("#d9e04a"), rough=0.5, spec=0.3),
    "slot": mat("slot", srgb("#0c0d12"), rough=0.8, spec=0.1),
    "sliderCap": mat("sliderCap", srgb("#eceef0"), rough=0.25, spec=0.6, coat=0.4),
    "ledOff": mat("ledOff", srgb("#3c1812"), rough=0.2, spec=0.8),
    "ledOffGreen": mat("ledOffGreen", srgb("#1d3a1a"), rough=0.2, spec=0.8),
    "fLabel": mat("fLabel", srgb("#dfe3ee"), rough=0.6, spec=0.2),
    "floor": mat("floor", srgb("#141416"), rough=0.8, spec=0.2),
    "drive": mat("drive", srgb("#34353a"), rough=0.5, spec=0.4),
    "frontLip": mat("frontLip", srgb("#55575d"), rough=0.5, spec=0.35),
    "disk": mat("disk", srgb("#3c3e44"), rough=0.45, spec=0.4),
    "labelPaper": mat("labelPaper", srgb("#e9e6dc"), rough=0.8, spec=0.15),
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


LABEL_SCALE = 1.65  # all printed labels, relative to the first version


def text(t, x, y, size, z, material=None, align="CENTER", valign="CENTER", bold=True):
    cu = bpy.data.curves.new("txt", "FONT")
    cu.font = FONT_BOLD if bold else FONT_REG
    cu.body = t
    cu.size = size * U * 1.25 * LABEL_SCALE
    cu.align_x = align
    cu.align_y = valign
    cu.space_line = 0.95
    ob = link(bpy.data.objects.new("txt_" + t[:10], cu))
    ob.location = P(x, y, max(z, TOP + 0.9) + 0.05)  # just above the printed panels
    ob.visible_shadow = False  # printing: no shadow of its own
    ob.data.materials.append(material or M["ink"])
    return ob


# ---------------------------------------------------------------- body
TOP = 12.0  # panel surface height (px)
BOTTOM_Y = L["body"]["topPanelBottom"]

CV = L.get("canvas", {"left": 0, "top": 0, "right": 0, "bottom": 0})


def prism(name, x0, x1, profile, material, bevel=0.0, seg=6):
    """a solid made by extruding a (y, z) outline (reference px) from x0 to x1"""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    left = [bm.verts.new(P(x0, y, z)) for (y, z) in profile]
    right = [bm.verts.new(P(x1, y, z)) for (y, z) in profile]
    n = len(profile)
    bm.faces.new(left[::-1])
    bm.faces.new(right)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((left[i], left[j], right[j], right[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    ob = link(bpy.data.objects.new(name, me))
    ob.data.materials.append(material)
    if bevel > 0:
        md = ob.modifiers.new("bevel", "BEVEL")
        md.width = bevel * U
        md.segments = seg
        md.limit_method = "ANGLE"
        md.angle_limit = math.radians(25)
        md.harden_normals = True
        for f in ob.data.polygons:
            f.use_smooth = True
    return ob


# main top plate: its outline is visible now (rounded corners, worn edges)
body = rounded_box("body", 0, 0, W, BOTTOM_Y + 6, -60, TOP, 12, M["body"], seg=8)

# rear: the lower, dark back of the case behind the panel, with the jacks along it
rear = rounded_box("rear", 4, -CV["top"] + 14, W - 4, 20, -70, TOP - 14, 10, M["bodyFront"], seg=6)
for i in range(7):
    jx = 1150 + i * 42
    cylinder("jack_nut_%d" % i, jx, -26, 12, TOP - 14, TOP - 8, M["sliderCap"], verts=6, bevel=1.0)
    cylinder("jack_ring_%d" % i, jx, -26, 8.5, TOP - 8, TOP - 6, M["knob"], verts=48, bevel=1.0)
    cylinder("jack_hole_%d" % i, jx, -26, 4.5, TOP - 6, TOP - 5.8, M["slot"], verts=32)
for i, jx in enumerate((930, 975, 1020)):
    cylinder("rear_knob_%d" % i, jx, -28, 13, TOP - 14, TOP - 2, M["knob"], verts=64, bevel=2.0)

# front: the dark front of the case, bent down from the panel and rounded round the sides,
# then a lighter lip underneath
FB = BOTTOM_Y
front = prism("front", 2, W - 2, [(FB - 40, -60), (FB - 40, TOP - 1), (FB + 4, TOP - 1),
                                  (FB + 96, -46), (FB + 104, -70), (FB - 40, -70)],
              M["bodyFront"], bevel=26, seg=10)
lip = prism("front_lip", 12, W - 12, [(FB + 60, -100), (FB + 60, -60), (FB + 101, -62),
                                      (FB + 122, -92), (FB + 122, -100)],
            M["frontLip"], bevel=14, seg=6)

# the floppy disk drive in the front, with a disk in it
DX0, DX1 = 96, 420
drive = prism("drive_bezel", DX0, DX1, [(FB + 28, -30), (FB + 28, -2), (FB + 34, -6),
                                       (FB + 84, -42), (FB + 92, -54), (FB + 92, -60), (FB + 28, -60)],
              M["drive"], bevel=4, seg=3)
prism("drive_slot", DX0 + 22, DX1 - 70, [(FB + 70, -36), (FB + 71, -29), (FB + 79, -36), (FB + 78, -43)],
      M["slot"])
prism("drive_eject", DX1 - 52, DX1 - 18, [(FB + 64, -26), (FB + 66, -24), (FB + 76, -31), (FB + 74, -34)],
      M["bezelLip"], bevel=1.5, seg=2)
cylinder("drive_led", DX1 - 35, FB + 52, 3.0, -19, -15, M["ledOffGreen"], verts=16, bevel=1.0)
# the disk sticks out of the slot and down past the front edge
disk = prism("disk", DX0 + 34, DX1 - 84, [(FB + 74, -36), (FB + 76, -31), (FB + 196, -112),
                                         (FB + 192, -118)], M["disk"], bevel=2.5, seg=3)
# its label (generic: our own)
DISK_SLOPE = 81.0 / 120.0


def disk_z(y):
    """height of the disk's top face at reference y"""
    return -31.0 - (y - (FB + 76)) * DISK_SLOPE


prism("disk_label", DX0 + 46, DX1 - 96, [(FB + 116, disk_z(FB + 116) - 0.5), (FB + 186, disk_z(FB + 186) - 0.5),
                                        (FB + 186, disk_z(FB + 186) + 0.4), (FB + 116, disk_z(FB + 116) + 0.4)],
      M["labelPaper"])

# the table under it all
floor = rounded_box("floor", -400, -400, W + 400, H + 400, -160, -140, 0, M["floor"])

# ---------------------------------------------------------------- printed panels
for i, p in enumerate(L["panels"]):
    if p["id"] == "shiftBox":
        continue
    x0, y0, x1, y1 = p["rect"]
    z = TOP + 0.05 + 0.12 * i  # stack so overlapping plates never z-fight (all under the printing)
    rounded_box("rim_" + p["id"], x0 - 2, y0 - 2, x1 + 2, y1 + 2, TOP - 0.5, z + 0.05, 1.5, M["rim"], seg=2)
    rounded_box("panel_" + p["id"], x0, y0, x1, y1, TOP - 0.5, z + 0.1, 1, M[p["color"]], seg=2)

for fr in L["frames"]:
    x0, y0, x1, y1 = fr["rect"]
    t = 1.2
    for (a, b, c, d) in [(x0, y0, x1, y0 + t), (x0, y1 - t, x1, y1),
                         (x0, y0, x0 + t, y1), (x1 - t, y0, x1, y1)]:
        rounded_box("frame", a, b, c, d, TOP, TOP + 0.5, 0, M["ink"]).visible_shadow = False

for (xa, ya, xb, yb) in L["lines"]:
    rounded_box("line", xa, ya - 0.6, xb, ya + 0.6, TOP, TOP + 0.5, 0, M["ink"]).visible_shadow = False

# ---------------------------------------------------------------- LCD
bx0, by0, bx1, by1 = L["lcd"]["bezel"]
gx0, gy0, gx1, gy1 = L["lcd"]["glass"]
rounded_box("bezel_base", bx0, by0 - 56, bx1, by1, TOP - 14, TOP + 9, 8, M["bezel"], seg=6)
# upper "visor" strip of the bezel (it is thicker above the glass)
rounded_box("bezel_visor", bx0 + 10, by0 - 50, bx1 - 10, by0 + 46, TOP + 9, TOP + 13, 6, M["bezel"], seg=4)
# recessed glass well
rounded_box("lcd_glass", gx0, gy0, gx1, gy1, TOP + 4.5, TOP + 9.5, 2, M["lcd"], seg=2)
# printed strip above the glass
rounded_box("visor_strip", gx0, by0 + 30, gx1, by0 + 44, TOP + 13, TOP + 13.3, 1, M["bezelLip"], seg=1)

# ---------------------------------------------------------------- buttons
BTN_H = 13.0
for b in L["buttons"]:
    x, y, w, h = b["x"], b["y"], b["w"], b["h"]
    col = M["shiftKey"] if b["id"] == "SHIFT" else M[b["color"]]
    if b.get("shape") == "cursor":
        r = 5
    else:
        r = min(w, h) * 0.26
    # dark recess ring around the key gives the "sunk in the panel" look
    rounded_box("well_" + b["id"], x - w / 2 - 3, y - h / 2 - 3, x + w / 2 + 3, y + h / 2 + 3,
                TOP - 2, TOP + 0.3, 4, M["slot"], seg=3)
    rounded_box("btn_" + b["id"], x - w / 2, y - h / 2, x + w / 2, y + h / 2,
                TOP - 1, TOP + BTN_H, r, col, seg=8)
    if b.get("led"):
        lx, ly = b["led"]
        led = M["ledOffGreen"] if b["id"].startswith("BANK_") else M["ledOff"]
        cylinder("ledring_" + b["id"], lx, ly, 4.6, TOP, TOP + 0.8, M["slot"], verts=24)
        cylinder("led_" + b["id"], lx, ly, 3.4, TOP, TOP + 2.4, led, verts=24, bevel=1.4)

    label = b.get("label", "")
    sub = b.get("sub", "")
    bid = b["id"]
    if bid.startswith("F") and len(bid) == 2:
        # grey F-label tag
        text(bid, x, 315, 7.5, TOP + 0.4, M["ink"])
        text(bid, x, 266, 6.5, TOP + 9.2, M["inkWhite"], bold=False)  # also printed under the glass
        continue
    if bid.startswith("NUM"):
        text(label, x, y - 23, 9, TOP)
        if sub:
            rounded_box("subtag_" + bid, x - 26, y + 11, x + 26, y + 23, TOP, TOP + 0.4, 1, M["fLabel"], seg=1).visible_shadow = False
            text(sub, x, y + 17, 6, TOP + 0.4, M["inkDark"])
        continue
    if bid.startswith("CURSOR"):
        arrow = {"CURSOR_UP": "^", "CURSOR_DOWN": "v", "CURSOR_LEFT": "<", "CURSOR_RIGHT": ">"}[bid]
        text(arrow, x, y, 14, TOP + BTN_H, M["inkDark"])
        continue
    if bid in ("STEP_LEFT", "STEP_RIGHT", "BAR_LEFT", "BAR_RIGHT"):
        text(label, x, y - 25, 14 if "STEP" in bid else 12, TOP)
        if sub:
            rounded_box("subtag_" + bid, x - 26, y + 16, x + 26, y + 30, TOP, TOP + 0.4, 1, M["bezel"], seg=1).visible_shadow = False
            text(sub, x, y + 23, 6.5, TOP + 0.4, M["inkWhite"])
        continue
    if bid in ("SHIFT", "ENTER"):
        text(label, x, y - 20, 8, TOP)
        if sub:
            rounded_box("subtag_" + bid, x - 22, y + 12, x + 22, y + 24, TOP, TOP + 0.4, 1, M["fLabel"], seg=1).visible_shadow = False
            text(sub, x, y + 18, 5.2, TOP + 0.4, M["inkDark"])
        continue
    if bid.startswith("BANK_"):
        text(label, x, y - 38, 9, TOP + 0.4)
        continue
    if bid == "AFTER":
        text(label, x, y - 38, 9, TOP)
        rounded_box("subtag_AFTER", x - 26, y + 15, x + 26, y + 27, TOP, TOP + 0.4, 1, M["fLabel"], seg=1).visible_shadow = False
        text(sub, x, y + 21, 5.2, TOP + 0.4, M["inkDark"])
        continue
    if bid in ("FULL_LEVEL", "16_LEVELS", "NEXT_SEQ", "TRACK_MUTE"):
        text(label, x, y - 40, 9, TOP + 0.4)
        if sub:
            text(sub, x, y + 22, 7, TOP + 0.4, M["inkGreen"])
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
                    TOP - 2, TOP + 3.6, 5, M["slot"], seg=3)
        rounded_box("pad_%d" % n, x - PW / 2, y - PH / 2, x + PW / 2, y + PH / 2,
                    TOP - 1, TOP + 13, 9, M["pad"], seg=8)
        text("PAD %d" % n, x - PW / 2 + 1, y - PH / 2 - 11, 8, TOP + 0.4, M["inkWhite"], align="LEFT")
        text(L["padLetters"][n - 1], x + PW / 2 - 1, y - PH / 2 - 11, 8, TOP + 0.4, M["inkGreen"], align="RIGHT")

# ---------------------------------------------------------------- knobs (no pointer: drawn by the app)
for k in L["knobs"]:
    x, y, r = k["x"], k["y"], k["r"]
    # scale dots
    for i in range(11):
        a = math.radians(-135 + 27 * i)
        dx, dy = math.sin(a) * (r + 7), -math.cos(a) * (r + 7)
        cylinder("tick", x + dx, y + dy, 1.4, TOP, TOP + 0.5, M["ink"], verts=12).visible_shadow = False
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
                    TOP, TOP + 0.5, 0, M["ink"]).visible_shadow = False
cw, ch = sl["capW"], sl["capH"]
scap = rounded_box("slider_cap", sl["x"] - cw / 2, 0 - ch / 2, sl["x"] + cw / 2, ch / 2,
                   TOP + 2, TOP + 16, 4, M["sliderCap"], seg=4)
# a grip line on the cap
grip = rounded_box("slider_grip", sl["x"] - cw / 2 + 4, -1.2, sl["x"] + cw / 2 - 4, 1.2,
                   TOP + 16, TOP + 16.6, 0, M["ink"])

# ---------------------------------------------------------------- free texts
for t in L["texts"]:
    text(t["t"], t["x"], t["y"], t["s"], TOP + 0.4)

# brand block, top right
text(L["productName"], 1432, 78, 34, TOP + 0.4, M["ink"], align="RIGHT")
rounded_box("brand_bar", 1010, 108, 1432, 111, TOP, TOP + 0.4, 0, M["inkYellow"]).visible_shadow = False
text("SAMPLER  /  MIDI SEQUENCER", 1432, 126, 9, TOP + 0.4, M["inkYellow"], align="RIGHT")
# small print on the visor strip above the glass
text(L["productName"] + "   16-BIT SAMPLER  /  MIDI SEQUENCER", gx0 + 8, by0 + 37, 5.5, TOP + 13.4,
     M["inkWhite"], align="LEFT", bold=False)

# writing on the disk label (sloped like the disk: a few lines of own text)
for i, (t, sz) in enumerate((("RKS DISK  01", 9), ("DRUM KITS / SEQ", 6.5))):
    ty = FB + 140 + i * 18
    ob = text(t, (DX0 + DX1 - 14) / 2 - 20, ty, sz, 0, M["inkDark"], bold=(i == 0))
    ob.location.z = (disk_z(ty) + 0.9) * U
    ob.rotation_euler = (math.atan(DISK_SLOPE), 0, 0)

# ---------------------------------------------------------------- camera, light, render settings
cam_data = bpy.data.cameras.new("cam")
cam_data.type = "ORTHO"
CW = W + CV["left"] + CV["right"]
CH = H + CV["top"] + CV["bottom"]
cam_data.ortho_scale = max(CW, CH) * U
cam_data.clip_start = 0.01
cam_data.clip_end = 10
cam = bpy.data.objects.new("cam", cam_data)
scene.collection.objects.link(cam)
cam.location = P(-CV["left"] + CW / 2, -CV["top"] + CH / 2, 2000)
scene.camera = cam

sun_data = bpy.data.lights.new("sun", "SUN")
sun_data.energy = 2.9
sun_data.angle = math.radians(7.0)  # softer shadow edges
sun = bpy.data.objects.new("sun", sun_data)
scene.collection.objects.link(sun)
# light from the lower left, low and a little raised: shadows fall up and to the right
sun.rotation_euler = (math.radians(62), 0, math.radians(-40))

# a big soft light low on the lower left: the broad sheen across the metallic paint
area_data = bpy.data.lights.new("sheen", "AREA")
area_data.shape = "RECTANGLE"
area_data.size = W * U * 0.9
area_data.size_y = H * U * 0.7
area_data.energy = 22.0
area = bpy.data.objects.new("sheen", area_data)
scene.collection.objects.link(area)
area.location = P(-W * 0.25, H * 1.25, 700)
area.rotation_euler = (P(W / 2, H / 2, 0) - area.location).to_track_quat("-Z", "Y").to_euler()

world = bpy.data.worlds.new("world")
world.use_nodes = True
wn = world.node_tree.nodes
bg = wn["Background"]
# sky: brighter straight above (what the metal reflects to the camera), darker towards the horizon
grad = wn.new("ShaderNodeTexGradient")
grad.gradient_type = "SPHERICAL"
tc = wn.new("ShaderNodeTexCoord")
ramp = wn.new("ShaderNodeValToRGB")
ramp.color_ramp.elements[0].color = (0.10, 0.11, 0.14, 1)
ramp.color_ramp.elements[1].color = (0.85, 0.87, 0.92, 1)
world.node_tree.links.new(tc.outputs["Generated"], grad.inputs["Vector"])
world.node_tree.links.new(grad.outputs["Fac"], ramp.inputs["Fac"])
world.node_tree.links.new(ramp.outputs["Color"], bg.inputs["Color"])
bg.inputs["Strength"].default_value = 0.16
scene.world = world

scene.view_settings.exposure = 0.85
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = SAMPLES
scene.cycles.use_denoising = True
scene.cycles.max_bounces = 4
scene.render.resolution_x = int(round(CW * SCALE))
scene.render.resolution_y = int(round(CH * SCALE))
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

# --border x0,y0,x1,y1 (fractions of the panel, from the top left): render just that part
if arg("--border", ""):
    bx0, by0, bx1, by1 = [float(v) for v in arg("--border", "").split(",")]
    scene.render.use_border = True
    scene.render.use_crop_to_border = True
    scene.render.border_min_x, scene.render.border_max_x = bx0, bx1
    scene.render.border_min_y, scene.render.border_max_y = 1.0 - by1, 1.0 - by0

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
