"""Generate the custom TALK and SHAPE pictogram artwork into deck/assets/custom/.

One 400x300 mode-1 PNG per card ID, white background, black ink. Everything is
drawn with Pillow into a 4x supersampled grayscale canvas and thresholded to
mode '1', so edges are smooth but output is strictly black/white.

Layout follows the deck pipeline: the bottom 48 px are the caption strip and
the top 12 px are hop headroom, so artwork is centered in the picture area
y in [HOP_HEADROOM, HEIGHT - CAPTION_HEIGHT), center (WIDTH / 2, 132).

Usage:
    uv run --with pillow==13.0.0 python deck/build_custom_art.py           # regenerate the 42 PNGs
    uv run --with pillow==13.0.0 python deck/build_custom_art.py --check   # validate them in place

Requires only Python and Pillow; no other deck tooling. Existing deck scripts
are untouched; the frames pack to exactly WIDTH*HEIGHT//8 bytes each.
"""

import argparse
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageOps

sys.path.insert(0, str(Path(__file__).resolve().parent))
try:
    from validate import WIDTH, HEIGHT, CAPTION_HEIGHT, FRAME_BYTES
except ImportError:  # keep the artwork standalone if the deck module moves
    WIDTH, HEIGHT, CAPTION_HEIGHT, FRAME_BYTES = 400, 300, 48, 15000
HOP_HEADROOM = 12  # mirror captions.py; the hop lifts the picture by this many pixels

DECK = Path(__file__).resolve().parent
OUT = DECK / 'assets' / 'custom'

S = 4                                 # supersample factor
CW, CH = WIDTH * S, HEIGHT * S        # supersampled canvas
CX = WIDTH / 2.0                      # 200
CY = HOP_HEADROOM + (HEIGHT - CAPTION_HEIGHT - HOP_HEADROOM) / 2.0   # 132, picture center


def spts(pts):
    return [(x * S, y * S) for x, y in pts]


def rot(px, py, cx, cy, deg):
    a = math.radians(deg)
    return (cx + (px - cx) * math.cos(a) - (py - cy) * math.sin(a),
            cy + (px - cx) * math.sin(a) + (py - cy) * math.cos(a))


# ---------------------------------------------------------------------------
# drawing surface: supersampled grayscale, thresholded to mode 1 on finalize
# ---------------------------------------------------------------------------

class Art:
    def __init__(self):
        self.img = Image.new('L', (CW, CH), 255)
        self.d = ImageDraw.Draw(self.img)

    def line(self, x0, y0, x1, y1, w, ink=0, round_ends=True):
        self.d.line([(x0 * S, y0 * S), (x1 * S, y1 * S)], fill=ink, width=int(w * S))
        if round_ends:
            for x, y in ((x0, y0), (x1, y1)):
                self.disc(x, y, w / 2.0, ink)

    def path(self, pts, w, ink=0, round_ends=True, joints=True):
        self.d.line(spts(pts), fill=ink, width=int(w * S), joint='curve')
        if joints:
            for x, y in pts[1:-1]:
                self.disc(x, y, w / 2.0, ink)
        if round_ends:
            for x, y in (pts[0], pts[-1]):
                self.disc(x, y, w / 2.0, ink)

    def disc(self, cx, cy, r, ink=0):
        self.d.ellipse([(cx - r) * S, (cy - r) * S, (cx + r) * S, (cy + r) * S], fill=ink)

    def ellipse(self, cx, cy, rx, ry, ink=0):
        self.d.ellipse([(cx - rx) * S, (cy - ry) * S, (cx + rx) * S, (cy + ry) * S], fill=ink)

    def ring(self, cx, cy, r, w, ink=0):
        self.d.ellipse([(cx - r) * S, (cy - r) * S, (cx + r) * S, (cy + r) * S],
                       outline=ink, width=int(w * S))

    def ering(self, cx, cy, rx, ry, w, ink=0):
        self.d.ellipse([(cx - rx) * S, (cy - ry) * S, (cx + rx) * S, (cy + ry) * S],
                       outline=ink, width=int(w * S))

    def arc(self, cx, cy, rx, ry, a0, a1, w, ink=0, round_ends=True, caps=(True, True)):
        """Arc segment, angles in degrees, 0 = east, positive = clockwise in screen coords."""
        box = [(cx - rx) * S, (cy - ry) * S, (cx + rx) * S, (cy + ry) * S]
        self.d.arc(box, a0, a1, fill=ink, width=int(w * S))
        if round_ends:
            for a, cap in ((a0, caps[0]), (a1, caps[1])):
                if cap:
                    t = math.radians(a)
                    self.disc(cx + rx * math.cos(t), cy + ry * math.sin(t), w / 2.0, ink)

    def poly(self, pts, ink=0):
        self.d.polygon(spts(pts), fill=ink)

    def rrect(self, x0, y0, x1, y1, r, ink=0):
        self.d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], radius=r * S, fill=ink)

    def wipe_disc(self, cx, cy, r):
        self.disc(cx, cy, r, ink=255)

    def heart(self, cx, cy, size, ink=0, angle=0.0):
        """Classic parametric heart curve; size = overall height, centered at (cx, cy)."""
        raw = []
        for i in range(160):
            t = 2 * math.pi * i / 160
            x = 16 * math.sin(t) ** 3
            y = 13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)
            raw.append((x, -y))  # flip y into screen coordinates
        xs = [p[0] for p in raw]
        ys = [p[1] for p in raw]
        scale = size / (max(ys) - min(ys))
        mx, my = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
        a = math.radians(angle)
        pts = []
        for x, y in raw:
            px, py = (x - mx) * scale, (y - my) * scale
            pts.append((cx + px * math.cos(a) - py * math.sin(a),
                        cy + px * math.sin(a) + py * math.cos(a)))
        self.poly(pts, ink)

    def finalize(self):
        small = self.img.resize((WIDTH, HEIGHT), Image.Resampling.LANCZOS)
        return small.point(lambda pixel: 255 if pixel >= 160 else 0, mode='1')

    def save(self, path):
        self.finalize().save(path)


# ---------------------------------------------------------------------------
# composite pictogram pieces: hands, faces, people
# ---------------------------------------------------------------------------

def open_hand(art, cx, cy, size, angle=0.0, spread=1.0, cuff=True, ink=0):
    """Open palm facing the viewer, fingers up at angle 0.

    (cx, cy) is the palm center; size is roughly fingertip-to-wrist. Right hand
    at spread=+1, mirror with spread=-1 for a left hand; rotation about the palm center.
    """
    m = spread  # mirror factor for x offsets
    su = size / 100.0  # unit scale; the canonical hand is 100 tall

    def P(x, y):
        return rot(cx + x * su * m, cy + y * su, cx, cy, angle)

    # canonical palm spans x -26..26, y -22..24 around its center
    pw, ph = 26, 22
    if cuff:
        art.poly([P(-16, 22), P(16, 22), P(14, 44), P(-14, 44)], ink)
    art.poly([P(-pw, -ph + 6), P(pw, -ph + 6), P(pw, ph), P(-pw, ph)], ink)
    # round the bottom of the palm
    b = P(0, ph - 2)
    art.disc(b[0], b[1], pw * su, ink)
    # four fingers fanning upward, middle two longest
    for xoff, flen in zip((-19.5, -6.5, 6.5, 19.5), (34, 40, 40, 33)):
        lean = (xoff / 26.0) * 7.0
        x0, y0 = P(xoff, -ph + 10)
        x1, y1 = P(xoff + lean, -ph + 10 - flen)
        art.line(x0, y0, x1, y1, 13.0 * su, ink)
    # thumb on the local negative-x side
    t0 = P(-pw + 4, 2)
    t1 = P(-pw - 22, -20)
    art.line(t0[0], t0[1], t1[0], t1[1], 13.5 * su, ink)
    # white separation cuts between fingers
    for xoff in (-13, 0, 13):
        top = P(xoff + (xoff / 26.0) * 5.5, -ph - 24)
        base = P(xoff, -ph + 4)
        art.line(top[0], top[1], base[0], base[1], max(1.6, 2.0 * su), ink=255)


def thumbs_up(art, cx, cy, size, ink=0):
    """Side-view thumbs-up hand; (cx, cy) is the fist center."""
    su = size / 100.0

    def X(v):
        return cx + v * su

    def Y(v):
        return cy + v * su

    art.rrect(X(-64), Y(-20), X(-38), Y(24), 6 * su, ink)          # cuff
    art.rrect(X(-40), Y(-26), X(24), Y(24), 14 * su, ink)          # fist
    art.line(X(-26), Y(-8), X(-34), Y(-52), 17 * su, ink)          # thumb base
    art.line(X(-14), Y(-18), X(-34), Y(-52), 17 * su, ink)         # thumb
    art.disc(X(-34), Y(-52), 8.5 * su, ink)                        # thumb tip
    for yy in (-8, 4, 15):                                         # finger separations
        art.line(X(-38), Y(yy), X(20), Y(yy), max(1.6, 2.2 * su), ink=255)
    art.line(X(-22), Y(-24), X(-30), Y(-40), max(1.6, 2.2 * su), ink=255)


def cupped_hand(art, cx, cy, size, ink=0):
    """Upturned open hand seen edge-on, palm-up, fingers pointing right."""
    su = size / 100.0

    def X(v):
        return cx + v * su

    def Y(v):
        return cy + v * su

    art.rrect(X(-62), Y(2), X(-38), Y(26), 6 * su, ink)            # cuff
    art.line(X(-38), Y(14), X(28), Y(14), 22 * su, ink)            # wrist and palm base
    art.line(X(20), Y(10), X(48), Y(-2), 16 * su, ink)             # fingers curving up
    art.line(X(28), Y(10), X(50), Y(-4), 16 * su, ink)
    art.line(X(30), Y(2), X(44), Y(-3), max(1.6, 2 * su), ink=255)   # ridge separations
    art.line(X(18), Y(4), X(30), Y(0), max(1.6, 2 * su), ink=255)
    art.line(X(-30), Y(6), X(-12), Y(-4), 10 * su, ink)            # thumb along the near edge


def pinch_hand(art, cx, cy, size, angle, mirror, ink=0):
    """Hand edge-on pointing toward +x locally (MORE sign): plump palm with a
    visible thumb on top, fingers bunched forward. (cx, cy) is the palm center."""
    su = size / 100.0
    m = mirror

    def L(vx, vy):
        return rot(cx + vx * su * m, cy + vy * su, cx, cy, angle)

    art.poly([L(-66, -15), L(-66, 15), L(-42, 19), L(-42, -19)], ink)   # cuff
    p = L(-16, 0)
    art.disc(p[0], p[1], 23 * su, ink)                                  # palm
    p2 = L(-4, 2)
    art.disc(p2[0], p2[1], 21 * su, ink)
    t0, t1 = L(-26, -12), L(-6, -30)
    art.line(t0[0], t0[1], t1[0], t1[1], 12 * su, ink)                  # thumb on top
    for a_, b_, w_ in ((L(2, -14), L(34, -4), 13), (L(4, 0), L(36, 2), 13), (L(2, 13), L(32, 8), 12)):
        art.line(a_[0], a_[1], b_[0], b_[1], w_ * su, ink)              # bunched fingers
    for a_, b_ in ((L(12, -8), L(30, -3)), (L(12, 6), L(28, 5))):
        art.line(a_[0], a_[1], b_[0], b_[1], max(1.6, 2.2 * su), ink=255)   # separations


def face(art, cx, cy, r, eye_r=None):
    """White face disc with a black outline, dot eyes, small smile."""
    art.disc(cx, cy, r, ink=0)
    art.disc(cx, cy, r - 6.0, ink=255)
    er = eye_r or r * 0.10
    for sgn in (-1, 1):
        art.disc(cx + sgn * r * 0.34, cy - r * 0.16, er, ink=0)
    art.arc(cx, cy + r * 0.12, r * 0.5, r * 0.62, 25, 155, r * 0.09)


def face_black(art, cx, cy, r):
    """Solid black head with white features, for silhouetted figures."""
    art.disc(cx, cy, r, ink=0)
    for sgn in (-1, 1):
        art.disc(cx + sgn * r * 0.34, cy - r * 0.16, r * 0.11, ink=255)
    art.arc(cx, cy + r * 0.1, r * 0.5, r * 0.62, 25, 155, r * 0.1, ink=255)


def oval_face(art, cx, cy, rx, ry):
    """White face oval with a black outline and simple features."""
    art.ellipse(cx, cy, rx, ry, 0)
    art.ellipse(cx, cy, rx - 5, ry - 5, 255)
    er = max(3.5, rx * 0.09)
    for sgn in (-1, 1):
        art.disc(cx + sgn * rx * 0.36, cy - ry * 0.12, er, 0)
    art.arc(cx, cy + ry * 0.16, rx * 0.5, ry * 0.55, 25, 155, rx * 0.09)


def bust_shoulders(art, cx, top_y, width, bottom_y=252, neck_w=0.5, ink=0):
    """Shoulders/torso trapezoid; plain sloped shoulders read cleanly at this scale."""
    half = width / 2
    nh = half * neck_w
    art.poly([(cx - nh, top_y + 14), (cx + nh, top_y + 14),
              (cx + half, bottom_y), (cx - half, bottom_y)], ink=ink)


def outlined_path(art, pts, w, ink=0, ow=3.0):
    """Black stroke with a thin white halo underneath, so it stays readable
    where it crosses other black silhouette."""
    art.path(pts, w + ow * 2, ink=255)
    art.path(pts, w, ink=ink)


def motion_arcs(art, cx, cy, r0, a0, a1, count, w=5.0, gap=13.0):
    """Concentric motion arcs, e.g. beside a waving hand."""
    for i in range(count):
        r = r0 + i * (w + gap)
        art.arc(cx, cy, r, r, a0, a1, w)


def kid(art, cx, head_y, hr, body_bot=240):
    """Simple child silhouette: black head with white features, rounded torso, legs."""
    torso_w = hr * 2.3
    neck = head_y + hr - 2
    hip_y = body_bot - 42
    leg_w = hr * 0.52
    art.line(cx - torso_w * 0.18, hip_y, cx - torso_w * 0.24, body_bot, leg_w)
    art.line(cx + torso_w * 0.18, hip_y, cx + torso_w * 0.24, body_bot, leg_w)
    half = torso_w / 2
    art.d.rounded_rectangle([(cx - half) * S, (neck - 4) * S, (cx + half) * S, (hip_y + 16) * S],
                            radius=half * 0.55 * S, fill=0)
    face_black(art, cx, head_y, hr)


# ---------------------------------------------------------------------------
# TALK cards: core toddler words and signs
# ---------------------------------------------------------------------------

# TALK001-012 and TALK017-026 are now composed from OpenMoji artwork by
# deck/build_talk_openmoji.py; the draw functions below remain as documentation of
# the original designs and are still used for the four family faces.
TALK_LABELS = {
    'TALK001': 'hello', 'TALK002': 'bye-bye', 'TALK003': 'yes', 'TALK004': 'no',
    'TALK005': 'thank you', 'TALK006': 'please', 'TALK007': 'more', 'TALK008': 'all done',
    'TALK009': 'help', 'TALK010': 'mine', 'TALK011': 'again', 'TALK012': 'pick me up',
    'TALK013': 'mommy', 'TALK014': 'daddy', 'TALK015': 'grandma', 'TALK016': 'grandpa',
    'TALK017': 'baby', 'TALK018': 'love', 'TALK019': 'wave', 'TALK020': 'clap',
    'TALK021': 'kiss', 'TALK022': 'hug', 'TALK023': 'stop', 'TALK024': 'wait',
    'TALK025': 'come here', 'TALK026': 'go',
}


def talk001(a):
    """Hello: simple face with a hand waving beside it."""
    bust_shoulders(a, 142, 184, 116, bottom_y=246)
    face(a, 142, 124, 52)
    open_hand(a, 288, 150, 100, angle=12, cuff=True)
    motion_arcs(a, 300, 94, 26, -95, -20, 2, w=5, gap=11)


def talk002(a):
    """Bye-bye: small figure walking away, looking back, hand raised waving."""
    cx = 178
    a.line(cx + 4, 158, cx + 40, 230, 13)     # forward stride
    a.line(cx + 40, 230, cx + 54, 230, 9)     # foot
    a.line(cx + 4, 158, cx - 22, 226, 13)     # trailing leg
    a.line(cx - 22, 226, cx - 8, 230, 9)      # foot
    a.poly([(cx - 14, 96), (cx + 24, 92), (cx + 30, 168), (cx - 4, 172)], 0)   # torso
    a.disc(cx + 10, 72, 24, 0)                # head turned away
    a.line(cx + 2, 104, cx - 20, 148, 11)     # near arm swinging down
    a.line(cx + 20, 102, cx + 54, 64, 11)     # far arm raised waving
    open_hand(a, cx + 70, 52, 52, angle=20, cuff=False)
    motion_arcs(a, cx + 84, 46, 14, -125, -15, 2, w=4.5, gap=9)


def talk003(a):
    """Yes: big thumbs up."""
    thumbs_up(a, 202, 134, 132)


def talk004(a):
    """No: palm-out hand wagging side to side."""
    open_hand(a, 200, 138, 118, angle=0)
    a.arc(200, 122, 92, 92, 152, 208, 5.5)
    a.arc(200, 122, 92, 92, -28, 28, 5.5)


def talk005(a):
    """Thank you: two hands pressed together, fingertips up (pray glyph)."""
    cx, cy = 200, 138
    a.rrect(cx - 34, cy + 48, cx - 4, cy + 72, 6, 0)      # cuffs angled outward
    a.rrect(cx + 4, cy + 48, cx + 34, cy + 72, 6, 0)
    a.rrect(cx - 26, cy - 8, cx + 26, cy + 52, 12, 0)     # narrow palm block
    for fx in (-21.5, -11, 11, 21.5):                     # parallel fingers, four per hand
        a.line(cx + fx, cy + 2, cx + fx, cy - 42, 10, 0)
    a.line(cx - 4.5, cy + 2, cx - 4.5, cy - 48, 10, 0)    # middle pair straddling the seam
    a.line(cx + 4.5, cy + 2, cx + 4.5, cy - 48, 10, 0)
    a.line(cx - 24, cy + 18, cx - 38, cy - 2, 11, 0)      # thumbs folded in at the sides
    a.line(cx + 24, cy + 18, cx + 38, cy - 2, 11, 0)
    a.line(cx, cy - 44, cx, cy + 40, 3, ink=255)          # seam between the pressed palms


def talk006(a):
    """Please: open upturned hand."""
    cupped_hand(a, 200, 136, 150)


def talk007(a):
    """More: two hands with bunched fingertips meeting at the center."""
    pinch_hand(a, 142, 132, 100, angle=3, mirror=1)
    pinch_hand(a, 258, 132, 100, angle=-3, mirror=-1)


def talk008(a):
    """All done: two open hands flipped outward."""
    open_hand(a, 132, 148, 88, angle=38, spread=-1)
    open_hand(a, 268, 148, 88, angle=-38, spread=1)
    motion_arcs(a, 88, 106, 22, -165, -85, 1, w=4.5)
    motion_arcs(a, 312, 106, 22, -95, -15, 1, w=4.5)


def talk009(a):
    """Help: child raising one arm high."""
    cx = 198
    kid(a, cx, 108, 28)
    a.line(cx - 17, 132, cx - 36, 172, 12)
    a.line(cx + 17, 130, cx + 44, 66, 12)
    open_hand(a, cx + 54, 52, 42, angle=10, cuff=False)
    motion_arcs(a, cx + 66, 34, 18, -125, -25, 1, w=4)


def talk010(a):
    """Mine: small hand pressed back on the child's own chest, arm bent in."""
    cx = 200
    kid(a, cx, 98, 28)
    a.line(cx - 17, 126, cx - 35, 164, 12)                # relaxed arm
    a.line(cx + 17, 126, cx + 44, 152, 12)                # upper arm out
    outlined_path(a, [(cx + 44, 152), (cx + 12, 149)], 9, ow=1.6)   # forearm back to chest
    # the hand as a white handprint on the chest: index pointing inward
    hx, hy = cx - 2, 148
    a.disc(hx, hy, 10, 255)
    a.line(hx + 2, hy - 5, hx + 1, hy - 17, 5.5, ink=255)
    a.line(hx + 8, hy - 3, hx + 10, hy - 13, 5, ink=255)
    a.line(hx - 4, hy - 5, hx - 6, hy - 14, 4.5, ink=255)
    a.line(hx - 9, hy + 3, hx - 16, hy - 2, 5, ink=255)   # thumb


def talk011(a):
    """Again: circular arrow around a small ball."""
    a.disc(200, 138, 21, 0)
    r = 54
    end_a = 352
    a.arc(200, 138, r, r, 38, end_a, 10, caps=(True, False))
    ang = math.radians(end_a)
    ex, ey = 200 + r * math.cos(ang), 138 + r * math.sin(ang)
    t = math.radians(end_a + 90)  # clockwise tangent
    tx, ty = math.cos(t), math.sin(t)
    nx, ny = -ty, tx
    bx, by = ex - tx * 10, ey - ty * 10
    tipx, tipy = ex + tx * 14, ey + ty * 14
    a.poly([(bx + nx * 11, by + ny * 11), (bx - nx * 11, by - ny * 11), (tipx, tipy)], 0)


def talk012(a):
    """Pick me up: child with both arms raised."""
    cx = 200
    kid(a, cx, 112, 27)
    a.line(cx - 16, 132, cx - 46, 70, 12)
    a.line(cx + 16, 132, cx + 46, 70, 12)
    a.disc(cx - 48, 64, 8.5, 0)
    a.disc(cx + 48, 64, 8.5, 0)


def talk013(a):
    """Mommy: female bust, long hair framing an oval face."""
    cx, cy = 200, 100
    a.disc(cx, cy - 8, 54, 0)    # rounded hair top
    a.d.rounded_rectangle([(cx - 54) * S, (cy - 8) * S, (cx + 54) * S, (cy + 98) * S],
                          radius=14 * S, fill=0)   # long straight sides to the shoulders
    bust_shoulders(a, cx, 180, 150, bottom_y=246)
    a.rrect(cx - 9, cy + 40, cx + 9, cy + 78, 5, 0)   # neck
    oval_face(a, cx, cy + 2, 33, 42)


def talk014(a):
    """Daddy: male bust, short neat hair, wide shoulders."""
    cx, cy, r = 200, 102, 45
    bust_shoulders(a, cx, 176, 168, bottom_y=246)
    a.rrect(cx - 10, cy + r - 8, cx + 10, cy + r + 34, 5, 0)  # neck
    a.disc(cx, cy + r - 6, 11, 0)                             # throat/chin join
    # head: black mass; white face inset low leaves a deep short-hair cap
    a.disc(cx, cy - 2, r + 2, 0)
    a.wipe_disc(cx, cy + 10, r - 6)
    for sgn in (-1, 1):
        a.disc(cx + sgn * r * 0.34, cy - r * 0.08, r * 0.10, 0)
    a.arc(cx, cy + r * 0.18, r * 0.5, r * 0.56, 25, 155, r * 0.09)


def talk015(a):
    """Grandma: hair in a bun, glasses, gentle smile."""
    cx, cy, r = 200, 108, 44
    a.disc(cx, cy - 4, r + 4, 0)          # hair mass close to the head
    a.disc(cx, cy - r - 12, 15, 0)        # bun
    bust_shoulders(a, cx, 180, 146, bottom_y=246)
    a.rrect(cx - 9, cy + r - 8, cx + 9, cy + r + 32, 5, 0)   # neck
    face(a, cx, cy, r)
    a.arc(cx, cy - r - 12, 8, 8, -30, 200, 2.5, ink=255)     # bun swirl
    for sgn in (-1, 1):                                       # glasses
        ex = cx + sgn * r * 0.34
        ey = cy - r * 0.16
        a.ering(ex, ey, 11.5, 11.5, 3)
    a.line(cx - r * 0.34 + 11, cy - r * 0.16, cx + r * 0.34 - 11, cy - r * 0.16, 3)


def talk016(a):
    """Grandpa: bald head with white side hair, gentle mustache."""
    cx, cy, r = 200, 106, 45
    bust_shoulders(a, cx, 176, 160, bottom_y=246)
    a.rrect(cx - 10, cy + r - 8, cx + 10, cy + r + 32, 5, 0)  # neck
    face(a, cx, cy, r)
    a.ellipse(cx - r + 6, cy - r * 0.2, 7, 12, 255)           # white side-hair puffs
    a.ellipse(cx + r - 6, cy - r * 0.2, 7, 12, 255)
    a.ellipse(cx, cy + r * 0.24, r * 0.3, r * 0.055, 0)       # thin mustache
    a.arc(cx, cy + r * 0.22, r * 0.46, r * 0.52, 25, 155, r * 0.09)   # smile below it


def talk017(a):
    """Baby: small swaddled baby with one hair curl."""
    cx, cy, r = 200, 102, 33
    a.d.rounded_rectangle([(cx - 36) * S, (cy + 16) * S, (cx + 36) * S, 224 * S],
                          radius=32 * S, fill=0)   # swaddle blanket
    face(a, cx, cy, r, eye_r=4.5)
    a.arc(cx + 2, cy - r + 5, 9, 9, -80, 170, 3.5)   # single curl on top


def talk018(a):
    """Love: big and small faces cheek to cheek, one clear heart above."""
    face(a, 158, 118, 54)     # adult face left
    face(a, 250, 152, 36)     # child face right, lower, overlapping the adult's cheek
    a.heart(206, 37, 44)


def talk019(a):
    """Wave: big close-up waving hand with motion arcs both sides."""
    open_hand(a, 200, 156, 148, angle=0)
    a.arc(200, 124, 92, 92, -150, -102, 6)
    a.arc(200, 124, 92, 92, -78, -30, 6)
    a.arc(200, 134, 118, 118, -146, -106, 6)
    a.arc(200, 134, 118, 118, -74, -34, 6)


def talk020(a):
    """Clap: two hands meeting with motion lines."""
    open_hand(a, 148, 144, 88, angle=55, spread=-1)
    open_hand(a, 252, 144, 88, angle=-55, spread=1)
    motion_arcs(a, 200, 74, 20, -140, -40, 2, w=4.5, gap=9)


def talk021(a):
    """Kiss: lips with a small heart."""
    cx, cy = 190, 146
    a.ellipse(cx - 14, cy - 9, 17, 11, 0)   # upper lip: two lobes, cupid's bow
    a.ellipse(cx + 14, cy - 9, 17, 11, 0)
    a.ellipse(cx, cy + 9, 30, 14, 0)        # full lower lip
    a.line(cx - 30, cy + 1, cx + 30, cy + 1, 4, ink=255)   # mouth line
    a.heart(272, 74, 32, angle=-12)


def talk022(a):
    """Hug: two figures facing each other, arms wrapped."""
    a.line(140, 176, 138, 240, 13)                       # left figure
    a.line(158, 176, 162, 240, 13)
    a.poly([(128, 100), (166, 100), (172, 182), (124, 182)], 0)
    a.disc(150, 76, 22, 0)
    a.line(242, 176, 238, 240, 13)                       # right figure
    a.line(260, 176, 262, 240, 13)
    a.poly([(234, 100), (272, 100), (276, 182), (230, 182)], 0)
    a.disc(250, 76, 22, 0)
    # arms wrap at staggered heights, white halo keeps them readable on black
    outlined_path(a, [(164, 112), (200, 102), (238, 106), (268, 122)], 10, ow=2)
    a.disc(273, 126, 8, 0)
    outlined_path(a, [(236, 138), (200, 148), (164, 150), (134, 138)], 10, ow=2)
    a.disc(129, 136, 8, 0)


def talk023(a):
    """Stop: large bold centered palm."""
    open_hand(a, 200, 132, 178, angle=0)


def talk024(a):
    """Wait: raised index finger plus small clock."""
    cx, cy = 148, 170
    a.rrect(cx - 32, cy + 22, cx + 24, cy + 48, 8, 0)   # cuff
    a.rrect(cx - 28, cy - 14, cx + 28, cy + 26, 15, 0)  # fist
    a.line(cx - 16, cy - 10, cx - 16, cy + 4, 11, 0)    # curled fingers
    a.line(cx - 3, cy - 10, cx - 3, cy + 4, 11, 0)
    a.line(cx - 24, cy + 4, cx + 4, cy + 12, 10, 0)     # thumb across the front
    a.line(cx + 19, cy - 4, cx + 19, cy - 64, 13, 0)    # index finger up
    a.line(cx - 9, cy - 12, cx - 9, cy + 2, 2, ink=255)
    a.line(cx + 9, cy - 8, cx + 9, cy + 4, 2, ink=255)
    kx, ky, kr = 284, 88, 34                            # small clock upper right
    a.ring(kx, ky, kr, 7)
    a.line(kx, ky, kx, ky - kr + 12, 5)
    a.line(kx, ky, kx + kr * 0.55, ky + 7, 5)
    a.disc(kx, ky, 4, 0)


def talk025(a):
    """Come here: hand with the index finger curling inward."""
    cx, cy = 196, 154
    a.rrect(cx - 26, cy + 34, cx + 26, cy + 58, 7, 0)   # cuff
    a.rrect(cx - 28, cy - 2, cx + 28, cy + 36, 13, 0)   # palm
    for fx in (-16, -3):                                # curled fingers
        a.line(cx + fx, cy + 2, cx + fx - 1, cy - 18, 12, 0)
    a.line(cx - 22, cy + 14, cx - 34, cy + 4, 10, 0)    # thumb hint
    a.line(cx + 17, cy - 2, cx + 17, cy - 58, 15, 0)    # index finger up
    a.arc(cx + 17, cy - 58, 17, 17, -95, 20, 14)        # hooked inward, beckoning
    a.arc(cx + 17, cy - 58, 33, 33, -70, -5, 4.5)       # motion arc following the curl


def talk026(a):
    """Go: walking figure striding right."""
    cx = 192
    a.line(cx - 2, 154, cx + 40, 198, 13)    # front leg stepping
    a.line(cx + 40, 198, cx + 46, 236, 12)
    a.line(cx + 46, 236, cx + 62, 236, 9)
    a.line(cx - 2, 154, cx - 36, 194, 13)    # trailing leg
    a.line(cx - 36, 194, cx - 50, 234, 12)
    a.line(cx - 50, 234, cx - 34, 238, 9)
    a.line(cx + 6, 92, cx - 2, 158, 27)      # torso leaning forward
    a.disc(cx + 14, 68, 22, 0)               # head looking forward
    a.disc(cx + 23, 64, 3, 255)
    a.line(cx + 4, 100, cx - 32, 128, 11)    # arms swinging
    a.line(cx + 8, 100, cx + 42, 124, 11)
    a.line(cx - 92, 122, cx - 68, 122, 5)    # motion lines behind
    a.line(cx - 100, 150, cx - 70, 150, 5)
    a.line(cx - 92, 178, cx - 68, 178, 5)


TALK = {
    'TALK001': talk001, 'TALK002': talk002, 'TALK003': talk003, 'TALK004': talk004,
    'TALK005': talk005, 'TALK006': talk006, 'TALK007': talk007, 'TALK008': talk008,
    'TALK009': talk009, 'TALK010': talk010, 'TALK011': talk011, 'TALK012': talk012,
    'TALK013': talk013, 'TALK014': talk014, 'TALK015': talk015, 'TALK016': talk016,
    'TALK017': talk017, 'TALK018': talk018, 'TALK019': talk019, 'TALK020': talk020,
    'TALK021': talk021, 'TALK022': talk022, 'TALK023': talk023, 'TALK024': talk024,
    'TALK025': talk025, 'TALK026': talk026,
}


# ---------------------------------------------------------------------------
# SHAPE cards: large centered silhouettes and thick outlines
# ---------------------------------------------------------------------------

SHAPE_LABELS = {
    'SHAPE001': 'circle', 'SHAPE002': 'square', 'SHAPE003': 'triangle', 'SHAPE004': 'heart',
    'SHAPE005': 'rectangle', 'SHAPE006': 'star', 'SHAPE007': 'diamond', 'SHAPE008': 'oval',
    'SHAPE009': 'line', 'SHAPE010': 'cross', 'SHAPE011': 'arrow', 'SHAPE012': 'dot',
    'SHAPE013': 'zigzag', 'SHAPE014': 'spiral', 'SHAPE015': 'crescent', 'SHAPE016': 'oval vertical',
}


def shape_circle(a):
    a.ring(CX, CY, 78, 20)


def shape_square(a):
    half = 72
    a.d.rectangle([(CX - half) * S, (CY - half) * S, (CX + half) * S, (CY + half) * S],
                  outline=0, width=20 * S)


def shape_triangle(a):
    up = 84
    half = 92
    pts = [(CX, CY - up), (CX - half, CY + up * 0.72), (CX + half, CY + up * 0.72)]
    a.path([pts[0], pts[1], pts[2], pts[0]], 20)


def shape_heart(a):
    a.heart(CX, CY - 6, 150)


def shape_rectangle(a):
    # clearly wider than tall
    w, h = 120, 62
    a.d.rectangle([(CX - w) * S, (CY - h) * S, (CX + w) * S, (CY + h) * S],
                  outline=0, width=20 * S)


def shape_star(a):
    r_out, r_in = 92, 38
    pts = []
    for i in range(10):
        r = r_out if i % 2 == 0 else r_in
        ang = math.radians(-90 + i * 36)
        pts.append((CX + r * math.cos(ang), CY + r * math.sin(ang)))
    a.poly(pts)


def shape_diamond(a):
    hw, hh = 68, 90
    pts = [(CX, CY - hh), (CX - hw, CY), (CX, CY + hh), (CX + hw, CY)]
    a.path([pts[0], pts[1], pts[2], pts[3], pts[0]], 20)


def shape_oval(a):
    a.ering(CX, CY, 100, 60, 20)


def shape_line(a):
    a.line(CX - 100, CY, CX + 100, CY, 32)


def shape_cross(a):
    arm, w = 88, 34
    a.line(CX - arm, CY, CX + arm, CY, w)
    a.line(CX, CY - arm, CX, CY + arm, w)


def shape_arrow(a):
    x0, x1 = CX - 92, CX + 60
    a.line(x0, CY, x1, CY, 30)
    a.poly([(x1 - 6, CY - 44), (x1 - 6, CY + 44), (x1 + 46, CY)], ink=0)


def shape_dot(a):
    a.disc(CX, CY, 26)


def shape_zigzag(a):
    pts = [(CX - 105, CY + 44), (CX - 52, CY - 44), (CX, CY + 44), (CX + 52, CY - 44), (CX + 105, CY + 44)]
    a.path(pts, 18)


def shape_spiral(a):
    pts = []
    steps = 240
    for i in range(steps + 1):
        t = i / steps
        ang = t * 2.6 * 2 * math.pi
        r = 10 + (88 - 10) * t
        pts.append((CX + r * math.cos(ang), CY + r * math.sin(ang)))
    a.path(pts, 15, joints=False)


def shape_crescent(a):
    cx = CX - 8
    a.disc(cx, CY, 88, ink=0)
    a.wipe_disc(cx + 44, CY - 26, 88 * 0.86)   # bite out with a shifted white disc


def shape_oval_vertical(a):
    a.ering(CX, CY, 60, 96, 20)


SHAPES = {
    'SHAPE001': shape_circle, 'SHAPE002': shape_square, 'SHAPE003': shape_triangle,
    'SHAPE004': shape_heart, 'SHAPE005': shape_rectangle, 'SHAPE006': shape_star,
    'SHAPE007': shape_diamond, 'SHAPE008': shape_oval, 'SHAPE009': shape_line,
    'SHAPE010': shape_cross, 'SHAPE011': shape_arrow, 'SHAPE012': shape_dot,
    'SHAPE013': shape_zigzag, 'SHAPE014': shape_spiral, 'SHAPE015': shape_crescent,
    'SHAPE016': shape_oval_vertical,
}

# Gesture and word cards moved to OpenMoji line art (deck/build_talk_openmoji.py);
# only the family faces keep the hand-drawn silhouette style so they stay
# visually consistent as a set.
OPENMOJI_IDS = set(TALK) - {'TALK013', 'TALK014', 'TALK015', 'TALK016'}
TALK_DRAWN = {card_id: draw for card_id, draw in TALK.items() if card_id not in OPENMOJI_IDS}
CARDS = dict(sorted({**SHAPES, **TALK_DRAWN}.items()))


# ---------------------------------------------------------------------------
# generation and validation
# ---------------------------------------------------------------------------

def render_all(outdir):
    outdir.mkdir(parents=True, exist_ok=True)
    for card_id, draw in CARDS.items():
        art = Art()
        draw(art)
        art.save(outdir / f'{card_id}.png')
    return len(CARDS)


def check(outdir):
    """Validate every card PNG against the NOTE4 artwork requirements."""
    failures, warnings, rows = [], [], []
    for card_id in sorted(CARDS):
        path = outdir / f'{card_id}.png'
        if not path.exists():
            failures.append(f'{card_id}: missing')
            continue
        im = Image.open(path)
        if im.size != (WIDTH, HEIGHT):
            failures.append(f'{card_id}: size {im.size} != {(WIDTH, HEIGHT)}')
            continue
        if im.mode != '1':
            failures.append(f'{card_id}: mode {im.mode} != 1')
            continue
        if len(im.tobytes()) != FRAME_BYTES:
            failures.append(f'{card_id}: packs to {len(im.tobytes())} bytes, expected {FRAME_BYTES}')
        gray = im.convert('L')
        values = set(gray.getdata())
        if values - {0, 255}:
            failures.append(f'{card_id}: non-binary pixel values {sorted(values - {0, 255})[:4]}')
        inv = ImageOps.invert(gray)
        bbox = inv.getbbox()
        if bbox is None:
            failures.append(f'{card_id}: blank image')
            continue
        left, top, right, bottom = bbox
        ink = sum(1 for p in values if p == 0)
        ratio = sum(1 for p in gray.getdata() if p == 0) / (WIDTH * HEIGHT)
        rows.append(f'{card_id}: bbox x[{left},{right}) y[{top},{bottom}) '
                    f'{right - left}x{bottom - top} ink {ratio * 100:.1f}%')
        if left <= 1 or right >= WIDTH - 1:
            failures.append(f'{card_id}: ink touches the side edges x[{left},{right})')
        if top <= HOP_HEADROOM:
            failures.append(f'{card_id}: ink in the hop headroom (top {top} <= {HOP_HEADROOM})')
        if bottom > HEIGHT - CAPTION_HEIGHT - 1:
            failures.append(f'{card_id}: ink reaches the caption strip (bottom {bottom})')
        if right - left < 30 or bottom - top < 30:
            failures.append(f'{card_id}: artwork too small ({right - left}x{bottom - top})')
        if left < 8 or right > WIDTH - 8:
            warnings.append(f'{card_id}: ink close to the side edges x[{left},{right})')
        ccx, ccy = (left + right) / 2, (top + bottom) / 2
        if abs(ccx - CX) > 60 or abs(ccy - CY) > 45:
            warnings.append(f'{card_id}: ink center ({ccx:.0f},{ccy:.0f}) far from picture center')
        if not 0.03 <= ratio <= 0.65:
            warnings.append(f'{card_id}: unusual ink ratio {ratio * 100:.1f}%')
    print('\n'.join(rows))
    if warnings:
        print('\nwarnings:')
        print('\n'.join(f'  {w}' for w in warnings))
    if failures:
        print('\nFAILURES:')
        print('\n'.join(f'  {f}' for f in failures))
        return 1
    print(f'\nall {len(CARDS)} custom cards pass ({len(warnings)} warnings)')
    return 0


def main():
    parser = argparse.ArgumentParser(description='Generate the custom TALK/SHAPE pictogram PNGs.')
    parser.add_argument('--check', action='store_true',
                        help='Validate the PNGs in the output directory instead of regenerating.')
    parser.add_argument('--out', type=Path, default=OUT,
                        help='Output directory (default: deck/assets/custom).')
    args = parser.parse_args()
    if args.check:
        sys.exit(check(args.out))
    count = render_all(args.out)
    print(f'Rendered {count} custom cards into {args.out}')
    sys.exit(check(args.out))


if __name__ == '__main__':
    main()
