"""GenLoss's PEDAL / HIDDEN page as a stomp3d scene (0.4.0): the artwork, the hardware, in the flat page's own positions.
The powder-blue tape machine and its slate hidden-options panel lie side by side on the desk. make_skin.py --scene exports
it, tools/stomp3d/bake.py bakes it into tools/chassis/. MIT, (c) 2026 GreasyCratez.
"""
import math
import os
import random
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import gc_mark  # noqa: E402
import skin  # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
K = stomp3d.K

FACE = (10, 6, 612, 616)
HID = (658, 6, 612, 616)
STRIP = 204
K1Y, K2Y = 69, 234
KNOB, HKNOB, EXP_KNOB = 82, 78, 66
NAME_DY, WIN_DY = 51, 79                 # printed name / value window centres below a knob's centre
WIN_W, WIN_H = 110, 27
CAP_Y, TOG_Y = 350, 385                  # printed caption over a toggle, the toggle
LEG_Y = 428                              # legends under the toggles
WORD_Y = 472
TAG_Y, LED_Y, FS_Y, FS = 500, 523, 574, 72
REEL_R = 66
PRE_Y = 566
RS_Y = 496                               # EXPRESSION knob
KEY_Y = 560

BLUE, BLUE_LO = (170, 190, 210), (112, 136, 163)
NAVY = (24, 38, 58)
FRAME = (44, 64, 90)
WHITE = (248, 251, 253)
PACK = (44, 60, 82)                      # the wound tape on the reels
HID_C, HID_LO = (46, 60, 82), (26, 36, 54)
HTEXT = (234, 242, 250)
HLINE = (172, 197, 224)


def cx(panel, col):
    return panel[0] + STRIP // 2 + STRIP * col


def row(words, size=17.5, track=.4, pad=6, gap=1):
    """Printed choices side by side, each pill as wide as its word: [(flat offset of its centre, pill width)]."""
    ws = [int(round(stomp3d.text_width(SEMI, size, t, track) + 2 * pad)) for t in words]
    x, out = -(sum(ws) + gap * (len(ws) - 1)) / 2, []
    for w in ws:
        out.append((int(round((x + w / 2) / .94)), w))
        x += w + gap
    return out


def canvas():
    return Image.new("L", (stomp3d.W * K, stomp3d.HT * K), 0)


def scaled(box):
    return [v * K for v in box]


def tracking(pr, clip, holes):
    """VHS tracking lines: hair lines at the top, broad torn bands at the bottom edge, broken and slipped, a few with a
    red / cyan ghost. holes = an "L" canvas, black where the lines fade away (reels, words)."""
    rnd = random.Random(11)
    top, bottom = 398, 616
    runs = []
    y = bottom
    while y > top:
        t = (y - top) / (bottom - top)
        th = .7 + 2.7 * t * t
        x = FACE[0] - 10
        while x < FACE[0] + FACE[2]:
            seg = rnd.uniform(22, 210) * (1.25 - .5 * t)
            if rnd.random() < .84:
                runs.append((x, y + rnd.choice((0, 0, 0, .9, -.9, 1.8)), min(seg, FACE[0] + FACE[2] - x), th * rnd.choice((1, 1, .8, .55)), t))
            x += seg + rnd.uniform(3, 20)
        y -= 5.0 + 5.0 * (1 - t)
    mask = ImageChops.multiply(clip, holes)
    with pr.layer(opacity=.55, mask=mask) as d:                          # the colour ghosts, under the white
        for x, yy, w, th, t in runs:
            if t > .35 and rnd.random() < .30:
                d.rectangle([x - 4, yy - th / 2, x + min(w, 26), yy + th / 2], fill=(84, 214, 240, 255))
                d.rectangle([x + w - min(w, 26), yy - th / 2, x + w + 4, yy + th / 2], fill=(236, 96, 106, 255))
    with pr.layer(mask=mask) as d:
        for x, yy, w, th, t in runs:
            a = int(70 + 165 * t ** 1.4)
            d.rounded_rectangle([x, yy - th / 2, x + w, yy + th / 2], radius=th / 2, fill=WHITE + (a,))
            if t > .5:                                                   # torn ends: the line breaks into specks
                for k in range(3):
                    s = x + w + 2.5 + k * 3.2
                    d.rectangle([s, yy - th / 4, s + 1.5 - .3 * k, yy + th / 4], fill=WHITE + (int(a * (.8 - .2 * k)),))


def reel(pr, x, y, r, clip, rot):
    """A tape reel seen from above: white flange, the wound tape in fine turns, six spokes, the hub round the footswitch."""
    disc = canvas()
    ImageDraw.Draw(disc).ellipse(scaled((x - r, y - r, x + r, y + r)), fill=255)
    m = ImageChops.multiply(disc, clip)
    with pr.layer(opacity=.42, blur=2.4, mask=clip) as d:                # it lies on the face, with a soft shadow
        d.ellipse([x - r - 1, y - r + 2, x + r + 5, y + r + 6], fill=(18, 30, 48, 255))
    with pr.layer(mask=m) as d:
        d.ellipse([x - r, y - r, x + r, y + r], fill=PACK + (255,))
        for k in range(16):                                              # turns of tape
            rr = 40.5 + k * 1.25
            c = (70, 90, 116) if k % 3 else (98, 121, 150)
            d.ellipse([x - rr, y - rr, x + rr, y + rr], outline=c + (255,), width=.5)
    sheen = canvas()
    sd = ImageDraw.Draw(sheen)
    for a in (-128, 52):                                                 # the light fans over the turns like on a record
        sd.pieslice(scaled((x - r, y - r, x + r, y + r)), a - 15, a + 15, fill=150)
    sheen = sheen.filter(ImageFilter.GaussianBlur(5 * K))
    with pr.layer(opacity=.5, mask=ImageChops.multiply(sheen, m)) as d:
        for k in range(17):
            rr = 40 + k * 1.25
            d.ellipse([x - rr, y - rr, x + rr, y + rr], outline=(196, 216, 238, 255), width=.75)
    with pr.layer(mask=m) as d:
        d.ellipse([x - r, y - r, x + r, y + r], outline=WHITE + (255,), width=3.2)
        d.ellipse([x - r + 4.8, y - r + 4.8, x + r - 4.8, y + r - 4.8], outline=(200, 216, 232, 255), width=.8)
        for k in range(6):
            a = math.radians(rot + 60 * k)
            if abs(math.sin(a) + 1) < .1:                                # the LED sits here
                continue
            u, v = math.cos(a), math.sin(a)
            p, q = -v, u
            d.polygon([(x + u * 38 + p * 4.2, y + v * 38 + q * 4.2), (x + u * (r - 2) + p * 2.2, y + v * (r - 2) + q * 2.2),
                       (x + u * (r - 2) - p * 2.2, y + v * (r - 2) - q * 2.2), (x + u * 38 - p * 4.2, y + v * 38 - q * 4.2)], fill=WHITE + (255,))
        d.ellipse([x - 41, y - 41, x + 41, y + 41], fill=WHITE + (255,))
        d.ellipse([x - 38.6, y - 38.6, x + 38.6, y + 38.6], fill=(122, 144, 170, 255))
    rim = canvas()
    rd = ImageDraw.Draw(rim)
    rd.ellipse(scaled((x - r, y - r, x + r, y + r)), fill=255)
    rd.ellipse(scaled((x - r + 3.2, y - r + 3.2, x + r - 3.2, y + r - 3.2)), fill=0)
    pr.raise_mask(ImageChops.multiply(rim, clip), 60)


def wordmark(pr, x, y, clip):
    """GENLOSS as a bad VHS copy: red / cyan colour split, and one tracking error where a slice of the letters slipped."""
    size, track = 57, 14
    f = ImageFont.truetype(SEMI, size * K)
    ws = [f.getlength(c) / K for c in "GENLOSS"]
    tw = sum(ws) + track * 6
    cap = f.getbbox("H")
    ch = (cap[3] - cap[1]) / K

    def word(dx):
        m = canvas()
        d = ImageDraw.Draw(m)
        u = x - tw / 2 + dx
        for c, w in zip("GENLOSS", ws):
            d.text((u * K, (y - ch / 2) * K - cap[1]), c, font=f, fill=255)
            u += w + track
        return m

    s0, s1, slip = y + 5.5, y + 11.5, 9

    def slipped(m):
        a, b = int(s0 * K), int(s1 * K)
        band = m.crop((0, a, m.width, b))
        m.paste(0, (0, a, m.width, b))
        m.paste(band, (slip * K, a))
        return m

    white = slipped(word(0))
    shade = ImageChops.offset(white, int(1.5 * K), int(3 * K)).filter(ImageFilter.GaussianBlur(3 * K))
    band = canvas()                                                      # a dark tracking band rolls through behind the name
    ImageDraw.Draw(band).rounded_rectangle(scaled((x - tw / 2 - 12, y - ch / 2 - 1, x + tw / 2 + 16, y + ch / 2 + 2)), radius=9 * K, fill=255)
    near = white.filter(ImageFilter.MaxFilter(4 * K + 1)).filter(ImageFilter.GaussianBlur(5 * K))
    for m, op in ((band.filter(ImageFilter.GaussianBlur(6 * K)), .62), (near, .62)):
        with pr.layer(opacity=op, mask=ImageChops.multiply(m, clip)) as d:
            d.rectangle([0, 0, stomp3d.W, stomp3d.HT], fill=(22, 38, 60, 255))
    with pr.layer(opacity=.8, mask=shade) as d:
        d.rectangle([0, 0, stomp3d.W, stomp3d.HT], fill=(20, 34, 54, 255))
    for dx, col, op in ((-3.2, (62, 206, 236), .95), (3.2, (232, 84, 96), .95)):
        with pr.layer(opacity=op, mask=slipped(word(dx))) as d:
            d.rectangle([0, 0, stomp3d.W, stomp3d.HT], fill=col + (255,))
    with pr.layer(mask=white) as d:
        d.rectangle([0, 0, stomp3d.W, stomp3d.HT], fill=WHITE + (255,))
    with pr.layer(opacity=.20, mask=white) as d:                         # scan lines run through the letters
        yy = y - ch / 2 + 1
        while yy < y + ch / 2:
            if not s0 - 1 < yy < s1 + 1:
                d.rectangle([x - tw / 2 - 8, yy, x + tw / 2 + 16, yy + 1.0], fill=(70, 100, 136, 255))
            yy += 3.4
    with pr.layer(mask=clip) as d:                                       # the tear runs on past the word, both ways
        for k, (u, w, dy) in enumerate(((-26, 15, 0), (-46, 13, 2.6), (-60, 8, .6))):
            for side in (0, 1):
                a = x - tw / 2 + u if not side else x + tw / 2 + slip - u - w + 3
                yy = s0 + 1.4 + dy
                d.rectangle([a - 1.8, yy, a + w - 1.8, yy + 1.5], fill=(62, 206, 236, 150))
                d.rectangle([a + 1.8, yy, a + w + 1.8, yy + 1.5], fill=(232, 84, 96, 150))
                d.rectangle([a, yy, a + w, yy + 1.5], fill=WHITE + (225 - 40 * k,))
    pr.raise_mask(white, 46)
    u = x - tw / 2                                                        # letter by letter: a Q-Link frame may pass between two
    for c, w in zip("GENLOSS", ws):
        pr.note(c, (u + 1, y - ch / 2, u + w + 2, y + ch / 2), size, WHITE)
        u += w + track
    return tw


def badge(pr, x, y, w, t):
    pr.d.rounded_rectangle([x - w / 2, y - 11, x + w / 2, y + 11], radius=9, outline=NAVY, width=1.8)
    pr.text((x, y), t, SEMI, 18, NAVY, track=.4)


def face(pr):
    clip = canvas()
    ImageDraw.Draw(clip).rounded_rectangle(scaled((FACE[0] + 9, FACE[1] + 9, FACE[0] + FACE[2] - 9, FACE[1] + FACE[3] - 9)), radius=24 * K, fill=255)
    mid = cx(FACE, 1)
    # where the tracking lines give way: the reels, the wordmark, the preset words
    holes = Image.new("L", clip.size, 255)
    hd = ImageDraw.Draw(holes)
    for b in ((150, 445, 482, 499), (mid - 40, 508, mid + 40, 542), (mid - 76, 550, mid + 76, 582), (mid - 124, 566, mid + 56, 640)):
        hd.rounded_rectangle(scaled(b), radius=12 * K, fill=0)
    hd.rectangle(scaled((0, 390, 640, 446)), fill=70)
    holes = holes.filter(ImageFilter.GaussianBlur(5 * K))
    shade = canvas()                                                     # a deeper blue under the white words
    sd = ImageDraw.Draw(shade)
    sd.rounded_rectangle(scaled((mid - 122, 512, mid + 108, 650)), radius=30 * K, fill=255)
    with pr.layer(opacity=.60, mask=ImageChops.multiply(shade.filter(ImageFilter.GaussianBlur(14 * K)), clip)) as d:
        d.rectangle([0, 0, 640, 628], fill=(40, 62, 92, 255))
    tracking(pr, clip, holes)
    # the tape, from reel to reel
    lx, rx = cx(FACE, 0), cx(FACE, 2)
    ty = FS_Y - REEL_R
    with pr.layer(mask=clip) as d:
        d.rectangle([lx, ty - .2, rx, ty + 4.6], fill=PACK + (255,))
        d.rectangle([lx, ty - .2, rx, ty + 1.8], fill=WHITE + (255,))
        d.rectangle([lx, ty + 3.8, rx, ty + 4.6], fill=(150, 172, 196, 255))
    for x, rot in ((lx, 30), (rx, 30)):
        reel(pr, x, FS_Y, REEL_R, clip, rot)
    wordmark(pr, mid, WORD_Y, clip)
    # the cassette label: a paler field round the six knobs
    fr = (FACE[0] + 17, 15, FACE[0] + FACE[2] - 17, 334)
    with pr.layer(opacity=.16) as d:
        d.rounded_rectangle(fr, radius=22, fill=(255, 255, 255, 255))
    d = pr.d
    d.rounded_rectangle(fr, radius=22, outline=FRAME, width=2.2)
    d.rounded_rectangle([fr[0] + 4.5, fr[1] + 4.5, fr[2] - 4.5, fr[3] - 4.5], radius=18, outline=(92, 114, 142), width=.8)
    names = ((("WOW", None), ("FLUTTER", None)), (("VOLUME (RAMP)", None), ("SATURATE", "GEN")), (("MODEL", "LP"), ("FAILURE", "HP")))
    for col, rows in enumerate(names):
        for (name, alias), ky in zip(rows, (K1Y, K2Y)):
            x, y = cx(FACE, col) - (14 if alias else 0), ky + NAME_DY
            w = pr.text((x, y), name, SEMI, 23, NAVY, track=1.8)
            if alias:                                                    # the CLASSIC function, beside the name as on the pedal
                bw = 38 if alias == "GEN" else 30
                badge(pr, x + w / 2 + 6 + bw / 2, y, bw, alias)
        pr.text((cx(FACE, col), CAP_Y), ("AUX", "DRY", "NOISE")[col], SEMI, 19, NAVY, track=2.6)
    for col, t in ((0, "AUX"), (2, "BYPASS")):                           # name plates on the tape, over the reels
        x = cx(FACE, col)
        w = stomp3d.text_width(SEMI, 18, t, 2) / 2 + 11
        with pr.layer(opacity=.35, blur=1.6) as e:
            e.rounded_rectangle([x - w + 1, TAG_Y - 9, x + w + 2, TAG_Y + 14], radius=11, fill=(18, 30, 48, 255))
        d.rounded_rectangle([x - w, TAG_Y - 11.5, x + w, TAG_Y + 11.5], radius=11.5, fill=WHITE, outline=FRAME, width=1.2)
        pr.text((x, TAG_Y), t, SEMI, 18, NAVY, track=2)
    pr.text((mid, 604), "PRESET", SEMI, 18, WHITE, track=2)
    pr.mark(gc_mark, mid - 73, 591, 58, WHITE)


def cassette(pr, x, y, w, h):
    """A cassette, blind-embossed into the slate."""
    m = canvas()
    d = ImageDraw.Draw(m)
    lw = int(1.6 * K)

    def rr(a, b, c, e, r):
        d.rounded_rectangle(scaled((x + a * w, y + b * h, x + c * w, y + e * h)), radius=int(r * K), outline=255, width=lw)
    rr(-.5, -.5, .5, .5, 6)
    rr(-.41, -.38, .41, .20, 4)
    rr(-.24, -.17, .24, .08, 7)
    for s in (-1, 1):
        c = (x + s * w * .155, y - h * .045)
        r = h * .085
        d.ellipse(scaled((c[0] - r, c[1] - r, c[0] + r, c[1] + r)), outline=255, width=lw)
        for k in range(6):
            a = math.tau * k / 6
            d.line(scaled((c[0] + math.cos(a) * r * .4, c[1] + math.sin(a) * r * .4, c[0] + math.cos(a) * r, c[1] + math.sin(a) * r)), fill=255, width=int(1.0 * K))
        e = 1.7
        for v in (-.43, .43):
            d.ellipse(scaled((x + s * w * .455 - e, y + v * h - e, x + s * w * .455 + e, y + v * h + e)), fill=255)
    d.line([(x + a * w) * K if i % 2 == 0 else (y + a * h) * K for i, a in enumerate((-.31, .5, -.26, .29, .26, .29, .31, .5))], fill=255, width=lw, joint="curve")
    with pr.layer(opacity=.62, mask=m) as e:
        e.rectangle([640, 0, 1280, 628], fill=(112, 137, 168, 255))
    pr.raise_mask(m, 70)


def hidden(pr):
    d = pr.d
    d.rounded_rectangle([HID[0] + 9, HID[1] + 9, HID[0] + HID[2] - 9, HID[1] + HID[3] - 9], radius=17, outline=HLINE, width=1.2)
    for c in (1, 2):
        for y in range(28, 600, 9):
            d.ellipse([HID[0] + STRIP * c - 1.1, y, HID[0] + STRIP * c + 1.1, y + 2.2], fill=(108, 130, 158))
    pr.text((HID[0] + 26, 520), "HIDDEN OPTIONS", SEMI, 17.5, HLINE, track=3.4, angle=90)
    names = (("AUX ONSET", "HISS LEVEL"), ("RAMP SPEED", "MECH NOISE"), ("BYPASS TYPE", "CRINKLE / POP"))
    under = (("WOW", "FLUTTER"), ("VOLUME", "SATURATE"), ("MODEL", "FAILURE"))
    c0, c1, c2 = (cx(HID, c) for c in range(3))
    for col, x in enumerate((c0, c1, c2)):
        for ky, n, u in zip((K1Y, K2Y), names[col], under[col]):
            pr.text((x, ky + NAME_DY), n, SEMI, 20, HTEXT, track=1.4)
            pr.text((x - (86 if col == 0 else 95 if u == "SATURATE" else 91), ky - (40 if ky == K1Y else 45)), u, SEMI, 17.5, HLINE, track=.1, anchor="lm")      # the pedal control it hides under
    for x, ky, a, b in ((c0, K1Y, "FAST", "SLOW"), (c1, K2Y, "VCR", "HUM"), (c2, K1Y, "TRUE", "DSP")):
        pr.text((x - 64, ky + 31), a, SEMI, 17.5, HLINE, track=.7)
        pr.text((x + 64, ky + 31), b, SEMI, 17.5, HLINE, track=.7)
    pr.text((c1, K2Y - 62), "OFF", SEMI, 17.5, HLINE, track=.7)
    for k in range(7):                                                   # hiss: more of it to the right
        x, h = c0 + 52 + k * 4.6, 2.2 + k * 1.75
        d.line([(x, K2Y - 26 - h), (x, K2Y - 26 + h)], fill=HLINE, width=2)
    pr.note("hiss icon", (c0 + 51, K2Y - 39, c0 + 81, K2Y - 13))
    ix, iy = c2 + 67, K2Y - 26                                           # crinkle: a pop flying apart
    for k in range(8):
        a = math.tau * (k + .5) / 8
        r0, r1 = 5.5, (13.5 if k % 2 else 10)
        d.line([(ix + math.cos(a) * r0, iy + math.sin(a) * r0), (ix + math.cos(a) * r1, iy + math.sin(a) * r1)], fill=HLINE, width=2)
    d.ellipse([ix - 2.3, iy - 2.3, ix + 2.3, iy + 2.3], fill=HLINE)
    pr.note("crinkle icon", (ix - 13, iy - 13, ix + 13, iy + 13))
    pr.text((c1, CAP_Y), "INPUT GAIN", SEMI, 19, HTEXT, track=1.6)
    pr.text((c2, CAP_Y), "NOISE GATE", SEMI, 19, HTEXT, track=1.6)
    for k, t in enumerate(("AUX STOP:", "ONSET = STOP TIME", "TAP AUX TO LATCH")):
        pr.text((c0, CAP_Y + 4 + k * 21), t, SEMI, 17.5, HLINE if k else HTEXT, track=.8)
    cassette(pr, c0, 446, 84, 54)
    for k, t in enumerate(("ON: SILENT WHEN IDLE", "TRUE CUTS \u00b7 DSP FADES")):
        pr.text((c2 - 3, 456 + k * 19), t, SEMI, 17.5, HLINE, track=.1)
    pr.text((c0, KEY_Y - 61), "RAMPING", SEMI, 19, HTEXT, track=1.6)
    pr.text((c2, KEY_Y - 61), "EXPRESSION", SEMI, 19, HTEXT, track=1.6)
    pr.text((c1, RS_Y + 48), "EXPRESSION", SEMI, 20, HTEXT, track=1.4)


def build(widgets):
    """widgets = make_skin.face_widgets(): every live control in flat positions."""
    sc = stomp3d.Scene(
        slabs=[dict(id="face", rect=list(FACE), height=.95, radius=30, color=BLUE, color2=BLUE_LO, finish="powder",
                    jacks=[[-1, 330], [-1, 440], [1, 330], [1, 440]], dips=[[206, 312], [324, 430]]),
               dict(id="hidden", rect=list(HID), height=.42, radius=24, color=HID_C, color2=HID_LO, finish="satin", bevel=.07)],
        styles={"white": dict(shape="dome", height=.30, skirt=(188, 197, 209), cap_color=(216, 220, 226), cap=.76)})
    pr = sc.print
    face(pr)
    hidden(pr)
    on_face = lambda w: w["cx"] < 640  # noqa: E731
    skin.scene(sc, widgets, SEMI, window=lambda w: (32, 46, 68) if on_face(w) else (13, 19, 30),
               rim=lambda w: (96, 116, 142) if on_face(w) else (84, 104, 132), key=(34, 48, 70))
    return sc
