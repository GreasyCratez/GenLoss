#!/usr/bin/env python3
"""GenLoss skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

Built the MoodRing way (same geometry, same widgets, same four tabs), in the Generation Loss MKII's grey-blue and
white with a GreasyCratez twist: tape reels around the footswitches, VHS tracking-glitch lines where the pedal has its
pine trees, and the GENLOSS lettering.

Five tabs (function keys):
  PEDAL   the pedal face as three vertical strips, like the real enclosure: left (WOW, FLUTTER, AUX toggle, AUX
          footswitch), centre (VOLUME, SATURATE, DRY toggle, preset toggle), right (MODEL, FAILURE, NOISE toggle,
          BYPASS footswitch). Each strip is one Q-Link bank (a column of four).
          To its right the HIDDEN OPTIONS panel, each option where it lives on the pedal.
  HIDDEN  the same screen; the Q-Links now drive the three hidden columns (one bank each). 0.3.0: NOISE GATE, a
          two-way bat toggle under the NOISE toggle (right column), completes that column's bank of four.
  DIPS    the two red dip switch banks (CONTROL, CUSTOMIZE), laid out like the pedal's top edge: touch switches,
          and four Q-Link banks of four adjacent switches.
  MIDI    expression, ramp speed, MIDI channel (one Q-Link row), ramping, expression source, preset save, CC chart.
  BENT    (0.2.0) the circuit-bent tape transport board (tools/bent_board.py, shared by the family; tools/bent_spec.py):
          Capstan, Pinch, Azimuth, Demag on top; Whack, Head Sw, Batt 9V/6V/3V and the BEND toggle below.

One layout table drives both the TUI.json and the preview renders, so the previews show exactly the geometry the MPC
gets (text is approximate: the MPC draws labels in Titillium Web).

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--marker-font <path, mock-ups only>]
"""
import argparse
import json
import math
import os
import random
import shutil
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, action, knob_filmstrip_data,  # noqa: E402
                    button_data, knob_overlay_data, menu_overlay_data, overlay_component)
import bent_board  # noqa: E402  the BENT page (0.2.0), shared look across the GreasyCratez family
import bent_spec   # noqa: E402

FONT_SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
FONT_MED = os.path.join(HERE, "fonts", "BarlowSemiCondensed-Medium.ttf")

# ------------------------------------------------------------------------------------------------------------------
# Parameters: a mirror of src/gen_params.h (checked against build/params.json)
# ------------------------------------------------------------------------------------------------------------------
PARAMS = ["Wow", "Flutter", "Aux Mode", "Aux", "Volume", "Saturate", "Dry", "Preset", "Model", "Failure", "Noise", "Engage",
          "Aux Onset", "Hiss Level", "Ramp Speed", "Mech Noise", "Input Gain", "Bypass Type", "Crinkle",
          "Ramp Wow", "Ramp Flutter", "Ramp Sat Gen", "Ramp Fail HP", "Ramp Model LP", "Bounce", "Random", "Sweep",
          "Polarity", "Classic", "Miso", "Spread", "Dry Type", "Drop Byp", "Snag Byp", "Hum Byp",
          "Ramping", "Expression", "Exp Active", "MIDI Ch", "Save Left", "Save Right",
          "Capstan", "Pinch", "Azimuth", "Demag", "Whack", "Head Sw", "Batt", "Bend",
          "Noise Gate"]
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES = {"Aux Mode": ["Stop", "Filter", "Fail"], "Dry": ["None", "Small", "Unity"], "Preset": ["Left", "Live", "Right"],
           "Noise": ["None", "Mild", "Heavy"], "Input Gain": ["Line", "Inst", "High"], "Sweep": ["Bottom", "Top"],
           "Polarity": ["Fwd", "Rev"], "Ramping": ["Stop", "Run"], "Batt": ["9V", "6V", "3V"]}
BOOLS = ["Aux", "Engage", "Ramp Wow", "Ramp Flutter", "Ramp Sat Gen", "Ramp Fail HP", "Ramp Model LP", "Bounce", "Random",
         "Classic", "Miso", "Spread", "Dry Type", "Drop Byp", "Snag Byp", "Hum Byp", "Exp Active", "Save Left", "Save Right",
         "Bend", "Noise Gate"]


def H(name):
    return "Parameter %d" % P[name]


# ------------------------------------------------------------------------------------------------------------------
# Palette: the pedal's grey-blue and white
# ------------------------------------------------------------------------------------------------------------------
BODY_HI = (170, 189, 208)     # grey-blue enclosure, light at the top
BODY_LO = (118, 141, 166)     # deeper towards the footswitches
PRINT = (28, 42, 62)          # navy print
PRINT_SOFT = (52, 72, 98)
CAP = (234, 237, 241)         # white knob caps
CAP_HI = (255, 255, 255)
CAP_LO = (168, 178, 192)
POINTER = (34, 46, 64)
ART = (246, 249, 252)         # white artwork
HID_BG_TOP, HID_BG_BOT = (46, 61, 84), (26, 36, 54)
HID_LINE = (158, 184, 212)
HID_TEXT = (226, 236, 247)
HID_HI = (88, 116, 150)
DIP_RED = (204, 52, 46)
DIP_RED_HI = (226, 82, 72)
DIP_RED_LO = (150, 30, 30)
SIDE = (112, 134, 160)        # enclosure side (DIP tab)
RED_LED = (255, 70, 60)
BG_TOP, BG_BOT = (24, 31, 44), (10, 14, 22)
W, HT = 1280, 628
SS = 4

# Geometry: two enclosures side by side, three 204 px strips each (MoodRing's)
FACE_X, HID_X, PANEL_W, STRIP = 10, 658, 612, 204
K1Y, K2Y = 68, 226            # knob centres
KNOB = 92
TOG_Y = 376
LET_Y = 470                   # GENLOSS lettering centre
LED_Y = 524
FS_Y = 578
FS = 80
REEL_R = 66
HID_BTN_Y = 560               # bottom row of the hidden panel
RS_Y = 494                    # EXPRESSION knob (hidden, bottom centre)
NAME_DY, PILL_DY = 10, 22     # printed name centre / value pill top, below the knob's bottom edge
VAL_H = 22


def cx_of(panel_x, col):
    return panel_x + STRIP // 2 + STRIP * col


def font(path, size):
    return ImageFont.truetype(path, size)


def rgba(rgb, a=255):
    return tuple(rgb) + (a,)


def argb(rgb, a=255):
    return "%02x%02x%02x%02x" % (a, rgb[0], rgb[1], rgb[2])


def mix(c1, c2, t):
    return tuple(int(round(c1[i] + (c2[i] - c1[i]) * t)) for i in range(3))


def tracked(d, xy, text, fnt, fill, track=1.5, anchor="mm"):
    """Text with letter spacing. anchor 'mm' = centred on xy."""
    widths = [d.textlength(ch, font=fnt) for ch in text]
    total = sum(widths) + track * (len(text) - 1)
    x = xy[0] - total / 2 if anchor[0] == "m" else (xy[0] - total if anchor[0] == "r" else xy[0])
    asc, desc = fnt.getmetrics()
    y = xy[1] - (asc + desc) / 2 + desc * 0.35 if anchor[1] == "m" else xy[1]
    for ch, w_ in zip(text, widths):
        d.text((x, y), ch, font=fnt, fill=fill)
        x += w_ + track
    return total


def text_width(text, fnt, track):
    tmp = ImageDraw.Draw(Image.new("RGBA", (4, 4)))
    return sum(tmp.textlength(ch, font=fnt) for ch in text) + track * (len(text) - 1)


def rotated_text(text, fnt, fill, track=1.5, pad=4):
    """Text rotated 90 degrees counter-clockwise (reads bottom to top), as an RGBA image."""
    tmp = ImageDraw.Draw(Image.new("RGBA", (4, 4)))
    widths = [tmp.textlength(ch, font=fnt) for ch in text]
    total = int(sum(widths) + track * (len(text) - 1)) + 2 * pad
    asc, desc = fnt.getmetrics()
    im = Image.new("RGBA", (total, asc + desc + 2 * pad), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    tracked(d, (pad, pad), text, fnt, fill, track, anchor="lt")
    return im.rotate(90, expand=True, resample=Image.BICUBIC)


def downsample(im, w, h):
    return im.resize((w, h), Image.LANCZOS)


def radial(size, inner, outer, centre=(0.5, 0.5), power=1.0):
    im = Image.new("RGB", (size, size))
    px = im.load()
    cx, cy = centre[0] * size, centre[1] * size
    r = size / 2
    for y in range(size):
        for x in range(size):
            t = min(1.0, math.hypot(x - cx, y - cy) / r) ** power
            px[x, y] = mix(inner, outer, t)
    return im


def linear(w, h, c1, c2, angle_deg=90):
    """Linear gradient; angle 90 = top to bottom, 0 = left to right."""
    im = Image.new("RGB", (w, h))
    px = im.load()
    a = math.radians(angle_deg)
    dx, dy = math.cos(a), math.sin(a)
    proj = [x * dx + y * dy for x, y in ((0, 0), (w, 0), (0, h), (w, h))]
    lo, hi = min(proj), max(proj)
    for y in range(h):
        for x in range(w):
            px[x, y] = mix(c1, c2, (x * dx + y * dy - lo) / (hi - lo))
    return im


def circle_mask(size, r, cx=None, cy=None):
    m = Image.new("L", (size, size), 0)
    cx = size / 2 if cx is None else cx
    cy = size / 2 if cy is None else cy
    ImageDraw.Draw(m).ellipse([cx - r, cy - r, cx + r, cy + r], fill=255)
    return m


# ------------------------------------------------------------------------------------------------------------------
# Hardware pieces
# ------------------------------------------------------------------------------------------------------------------
def knob_strip(size, frames=127, sweep=300.0, dark=False):
    """The pedal's knob: a white cap, knurled skirt and a navy pointer line, fixed top-left lighting."""
    big = size * SS
    base = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    sh = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse([big * 0.06, big * 0.10, big * 0.96, big * 1.0], fill=(8, 16, 30, 120 if not dark else 180))
    base = Image.alpha_composite(base, sh.filter(ImageFilter.GaussianBlur(big * 0.035)))
    rim_r = big * 0.46
    c, cy = big / 2, big * 0.48
    rim = linear(big, big, mix(CAP_HI, CAP, 0.3), CAP_LO, 55)
    base.paste(rim, (0, 0), circle_mask(big, rim_r, c, cy))
    d = ImageDraw.Draw(base)
    d.ellipse([c - rim_r, cy - rim_r, c + rim_r, cy + rim_r], outline=rgba(mix(CAP_LO, PRINT, 0.45), 220), width=int(SS * 1.2))
    for k in range(48):
        a = 2 * math.pi * k / 48
        r0, r1 = rim_r * 0.86, rim_r * 0.985
        col = (255, 255, 255, 60) if math.cos(a + 0.8) > 0 else (30, 44, 66, 50)
        d.line([(c + math.cos(a) * r0, cy + math.sin(a) * r0), (c + math.cos(a) * r1, cy + math.sin(a) * r1)], fill=col, width=SS)
    top_r = big * 0.355
    top = radial(big, CAP_HI, CAP, centre=(0.40, 0.36), power=0.9)
    base.paste(top, (0, 0), circle_mask(big, top_r, c, cy))
    d = ImageDraw.Draw(base)
    d.ellipse([c - top_r, cy - top_r, c + top_r, cy + top_r], outline=rgba(CAP_LO, 170), width=int(SS * 1.0))
    d.arc([c - top_r - SS * 2, cy - top_r - SS * 2, c + top_r + SS * 2, cy + top_r + SS * 2], 200, 340, fill=(255, 255, 255, 140), width=SS * 2)
    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))
    for fi in range(frames):
        v = fi / (frames - 1)
        ang = math.radians(-90 - sweep / 2 + sweep * v)
        im = base.copy()
        dd = ImageDraw.Draw(im)
        p0 = (c + math.cos(ang) * top_r * 0.18, cy + math.sin(ang) * top_r * 0.18)
        p1 = (c + math.cos(ang) * top_r * 0.95, cy + math.sin(ang) * top_r * 0.95)
        w_ = int(big * 0.046)
        dd.line([p0, p1], fill=rgba(POINTER), width=w_)
        for p in (p0, p1):
            dd.ellipse([p[0] - w_ / 2, p[1] - w_ / 2, p[0] + w_ / 2, p[1] + w_ / 2], fill=rgba(POINTER))
        strip.paste(downsample(im, size, size), (0, fi * size))
    return strip


def chrome(big, r, cx, cy, light=(245, 245, 248), dark=(120, 118, 124)):
    layer = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    g = linear(big, big, light, dark, 60)
    layer.paste(g, (0, 0), circle_mask(big, r, cx, cy))
    return layer


def hex_points(cx, cy, r, rot=0.0):
    return [(cx + r * math.cos(math.radians(60 * k + rot)), cy + r * math.sin(math.radians(60 * k + rot))) for k in range(6)]


def toggle_strip(size, positions):
    """Mini bat toggle seen from above. positions: list of lever directions per frame: -1 left, 0 centre, 1 right."""
    big = size * SS
    c = big / 2
    base = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    sh = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    ImageDraw.Draw(sh).polygon(hex_points(c + SS * 2, c + SS * 4, big * 0.34, 30), fill=(8, 16, 30, 110))
    base = Image.alpha_composite(base, sh.filter(ImageFilter.GaussianBlur(SS * 3)))
    nut = linear(big, big, (232, 232, 236), (122, 120, 128), 50)
    m = Image.new("L", (big, big), 0)
    ImageDraw.Draw(m).polygon(hex_points(c, c, big * 0.34, 30), fill=255)
    base.paste(nut, (0, 0), m)
    d = ImageDraw.Draw(base)
    d.polygon(hex_points(c, c, big * 0.34, 30), outline=(90, 88, 96, 255), width=SS)
    base = Image.alpha_composite(base, chrome(big, big * 0.21, c, c, (210, 210, 216), (90, 88, 96)))
    d = ImageDraw.Draw(base)
    d.ellipse([c - big * 0.13, c - big * 0.13, c + big * 0.13, c + big * 0.13], fill=(40, 36, 44, 255))
    strip = Image.new("RGBA", (size, size * len(positions)), (0, 0, 0, 0))
    for fi, pos in enumerate(positions):
        im = base.copy()
        dd = ImageDraw.Draw(im)
        tip = (c + pos * big * 0.30, c)
        if pos:
            for k in range(14, 0, -1):
                t = k / 14
                w_ = big * (0.075 + 0.04 * (1 - t))
                px_ = c + (tip[0] - c) * t
                col = mix((250, 250, 252), (130, 128, 136), 0.25 + 0.5 * (1 - t))
                dd.ellipse([px_ - w_, c - w_, px_ + w_, c + w_], fill=rgba(col))
            dd.ellipse([tip[0] - big * 0.10, tip[1] - big * 0.10, tip[0] + big * 0.10, tip[1] + big * 0.10], fill=(236, 236, 240, 255),
                       outline=(110, 108, 116, 255), width=SS)
            dd.ellipse([tip[0] - big * 0.05, tip[1] - big * 0.07, tip[0] + big * 0.02, tip[1] - big * 0.01], fill=(255, 255, 255, 200))
        else:
            im = Image.alpha_composite(im, chrome(big, big * 0.12, c, c, (255, 255, 255), (130, 128, 136)))
            dd = ImageDraw.Draw(im)
            dd.ellipse([c - big * 0.12, c - big * 0.12, c + big * 0.12, c + big * 0.12], outline=(100, 98, 106, 255), width=SS)
            dd.ellipse([c - big * 0.06, c - big * 0.08, c + big * 0.01, c - big * 0.02], fill=(255, 255, 255, 220))
        strip.paste(downsample(im, size, size), (0, fi * size))
    return strip


def stomp(size, pressed=False):
    """3PDT footswitch from above: dark hex nut, chrome ring, domed chrome cap."""
    big = size * SS
    c = big / 2
    im = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    sh = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse([big * 0.04, big * 0.08, big * 0.98, big * 1.0], fill=(8, 16, 30, 140))
    im = Image.alpha_composite(im, sh.filter(ImageFilter.GaussianBlur(big * 0.03)))
    d = ImageDraw.Draw(im)
    d.ellipse([big * 0.03, big * 0.03, big * 0.97, big * 0.97], fill=(28, 26, 30, 255))
    im = Image.alpha_composite(im, chrome(big, big * 0.40, c, c, (238, 238, 242), (96, 94, 102)))
    d = ImageDraw.Draw(im)
    d.ellipse([c - big * 0.40, c - big * 0.40, c + big * 0.40, c + big * 0.40], outline=(70, 68, 76, 255), width=SS)
    capr = big * (0.27 if not pressed else 0.255)
    im = Image.alpha_composite(im, chrome(big, capr, c, c + (SS * 2 if pressed else 0), (252, 252, 254), (140, 138, 146)))
    d = ImageDraw.Draw(im)
    for k, a in enumerate((0.22, 0.16)):
        d.ellipse([c - big * a, c - big * a, c + big * a, c + big * a], outline=(150, 148, 156, 160 - 40 * k), width=SS)
    d.ellipse([c - big * 0.15, c - big * 0.20, c - big * 0.02, c - big * 0.10], fill=(255, 255, 255, 170))
    return downsample(im, size, size)


def led_strip(size, colours):
    """LED: chrome bezel and a lens per frame (None = dark)."""
    big = size * SS
    c = big / 2
    strip = Image.new("RGBA", (size, size * len(colours)), (0, 0, 0, 0))
    for fi, col in enumerate(colours):
        im = Image.new("RGBA", (big, big), (0, 0, 0, 0))
        if col:
            glow = Image.new("RGBA", (big, big), (0, 0, 0, 0))
            ImageDraw.Draw(glow).ellipse([c - big * 0.48, c - big * 0.48, c + big * 0.48, c + big * 0.48], fill=rgba(col, 150))
            im = Image.alpha_composite(im, glow.filter(ImageFilter.GaussianBlur(big * 0.10)))
        im = Image.alpha_composite(im, chrome(big, big * 0.27, c, c, (240, 240, 244), (100, 98, 106)))
        d = ImageDraw.Draw(im)
        lens = col if col else (60, 44, 50)
        d.ellipse([c - big * 0.17, c - big * 0.17, c + big * 0.17, c + big * 0.17], fill=rgba(lens))
        if col:
            d.ellipse([c - big * 0.09, c - big * 0.09, c + big * 0.09, c + big * 0.09], fill=rgba(mix(col, (255, 255, 255), 0.6)))
        d.ellipse([c - big * 0.10, c - big * 0.13, c - big * 0.01, c - big * 0.06], fill=(255, 255, 255, 150))
        strip.paste(downsample(im, size, size), (0, fi * size))
    return strip


def label_button(text, on, w, h, colours, size=15):
    """A printed legend that lights up when its position is selected (touch to select)."""
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    fg, hi_bg = colours
    fnt = font(FONT_SEMI, size)
    d = ImageDraw.Draw(im)
    if on:
        d.rounded_rectangle([1, 1, w - 2, h - 2], radius=min(w, h) // 2 - 1, fill=rgba(hi_bg, 235))
        col = (255, 255, 255, 255)
    else:
        col = rgba(fg, 255)
    tracked(d, (w / 2, h / 2), text, fnt, col, track=1.2)
    return im


def round_button(size, label, on, colour, ring=HID_LINE, off_fill=(22, 32, 48), off_text=None):
    """Hidden-panel buttons (RAMP, EXP)."""
    big = size * SS
    c = big / 2
    im = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    if on:
        glow = Image.new("RGBA", (big, big), (0, 0, 0, 0))
        ImageDraw.Draw(glow).ellipse([big * 0.02, big * 0.02, big * 0.98, big * 0.98], fill=rgba(colour, 150))
        im = Image.alpha_composite(im, glow.filter(ImageFilter.GaussianBlur(big * 0.06)))
    d = ImageDraw.Draw(im)
    d.ellipse([big * 0.08, big * 0.08, big * 0.92, big * 0.92], fill=rgba(colour) if on else rgba(off_fill),
              outline=rgba(ring), width=int(SS * 2.5))
    fnt = font(FONT_SEMI, int(big * 0.19))
    tracked(d, (c, c), label, fnt, (14, 24, 40, 255) if on else rgba(off_text or ring), track=SS)
    return downsample(im, size, size)


def pill_button(text, on, w, h, colour):
    big = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    d.rounded_rectangle([SS, SS, w * SS - SS, h * SS - SS], radius=h * SS / 2 - SS,
                        fill=rgba(colour) if on else (255, 255, 255, 70), outline=rgba(colour), width=int(SS * 2))
    tracked(d, (w * SS / 2, h * SS / 2), text, font(FONT_SEMI, int(h * SS * 0.46)),
            (255, 255, 255, 255) if on else rgba(colour), track=SS * 1.2)
    return downsample(big, w, h)


def dip_switch(on, w, h):
    """One slot of a red dip switch bank: a dark recess with a white slider (ON = slider down, as MoodRing draws it)."""
    big = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    bw, bh = w * SS, h * SS
    d.rounded_rectangle([0, 0, bw - 1, bh - 1], radius=SS * 4, fill=rgba(DIP_RED_LO))
    d.rounded_rectangle([SS * 2, SS * 2, bw - SS * 2, bh - SS * 2], radius=SS * 3, fill=(110, 18, 20, 255))
    sh = int(bh * 0.46)
    y0 = bh - SS * 3 - sh if on else SS * 3
    d.rounded_rectangle([SS * 4, y0 + SS * 2, bw - SS * 4, y0 + sh + SS * 2], radius=SS * 3, fill=(60, 8, 10, 160))
    d.rounded_rectangle([SS * 4, y0, bw - SS * 4, y0 + sh], radius=SS * 3, fill=(248, 246, 244, 255))
    for k in range(3):
        yy = y0 + sh * (0.35 + 0.15 * k)
        d.line([(SS * 8, yy), (bw - SS * 8, yy)], fill=(200, 196, 196, 255), width=SS)
    return downsample(big, w, h)


# ------------------------------------------------------------------------------------------------------------------
# Small vector icons
# ------------------------------------------------------------------------------------------------------------------
def draw_reel(d, cx, cy, r, fill, width=3, hub=0.3, spokes=3, rot=0.0):
    """A tape reel: rim, hub and spokes."""
    d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=fill, width=width)
    hr = r * hub
    d.ellipse([cx - hr, cy - hr, cx + hr, cy + hr], outline=fill, width=width)
    for k in range(spokes):
        a = math.radians(rot + 360.0 * k / spokes)
        d.line([(cx + math.cos(a) * hr, cy + math.sin(a) * hr), (cx + math.cos(a) * r * 0.86, cy + math.sin(a) * r * 0.86)],
               fill=fill, width=width)


def draw_cassette(d, cx, cy, w, h, fill, width=2):
    """A small cassette outline (hidden panel)."""
    d.rounded_rectangle([cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2], radius=h * 0.12, outline=fill, width=width)
    d.rounded_rectangle([cx - w * 0.36, cy - h * 0.30, cx + w * 0.36, cy + h * 0.08], radius=h * 0.08, outline=fill, width=width)
    for dx in (-0.2, 0.2):
        draw_reel(d, cx + w * dx, cy - h * 0.11, h * 0.13, fill, width, hub=0.45, spokes=6)
    d.polygon([(cx - w * 0.3, cy + h / 2), (cx - w * 0.24, cy + h * 0.24), (cx + w * 0.24, cy + h * 0.24), (cx + w * 0.3, cy + h / 2)],
              outline=fill)


# ------------------------------------------------------------------------------------------------------------------
# Backgrounds
# ------------------------------------------------------------------------------------------------------------------
def enclosure(im, x0, y0, w, h, top, bot, outline, radius=30):
    """Rounded enclosure with a soft drop shadow and an edge highlight."""
    sh = Image.new("RGBA", im.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle([x0 + 3, y0 + 6, x0 + w + 3, y0 + h + 6], radius=radius, fill=(0, 0, 0, 130))
    im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(7)))
    body = linear(w, h, top, bot, 90).convert("RGBA")
    m = Image.new("L", (w, h), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, w - 1, h - 1], radius=radius, fill=255)
    im.paste(body, (x0, y0), m)
    d = ImageDraw.Draw(im, "RGBA")
    d.rounded_rectangle([x0, y0, x0 + w - 1, y0 + h - 1], radius=radius, outline=rgba(outline, 200), width=2)
    d.rounded_rectangle([x0 + 3, y0 + 3, x0 + w - 4, y0 + h - 4], radius=radius - 3, outline=(255, 255, 255, 50), width=1)
    return m


def face_art(w, h):
    """The lower half of the face (RGBA, w x h, face-local coordinates): VHS tracking-glitch lines rising from the
    bottom edge, two tape reels around the footswitches joined by the tape, and the GENLOSS lettering."""
    S2 = 2
    big = Image.new("RGBA", (w * S2, h * S2), (0, 0, 0, 0))
    # tracking lines: white, denser and brighter towards the bottom, some broken and shifted (the glitch)
    lines = Image.new("RGBA", big.size, (0, 0, 0, 0))
    ld = ImageDraw.Draw(lines)
    rnd = random.Random(11)
    y = 600 * S2
    top_band = 400 * S2
    while y > top_band:
        t = (y - top_band) / (600 * S2 - top_band)            # 0 at the top of the band, 1 at the bottom
        th = max(1, int(S2 * (1 + 4 * t * t)))
        alpha = int(30 + 170 * t ** 1.6)
        x = -20
        while x < w * S2:
            seg = rnd.randint(60, 420) * S2 // 2
            if rnd.random() < 0.82:
                shift = rnd.choice((0, 0, 0, 6, -6, 14)) * S2
                ld.line([(x, y + shift // 7), (x + seg, y + shift // 7)], fill=rgba(ART, alpha), width=th)
            x += seg + rnd.randint(4, 40) * S2 // 2
        y -= int(S2 * (4 + 9 * (1 - t)))
    big = Image.alpha_composite(big, lines)
    d = ImageDraw.Draw(big)
    # tape reels around the two footswitches, and the tape running between them (over the top, like a cassette)
    lx, rx = (STRIP // 2) * S2, (STRIP // 2 + 2 * STRIP) * S2
    ry = (FS_Y - 6) * S2
    for k, x in enumerate((lx, rx)):
        # knock the lines out behind each reel so it reads as a solid disc of body colour
        d.ellipse([x - REEL_R * S2, ry - REEL_R * S2, x + REEL_R * S2, ry + REEL_R * S2], fill=(0, 0, 0, 0))
    hole = Image.new("L", big.size, 255)
    hd = ImageDraw.Draw(hole)
    for x in (lx, rx):
        hd.ellipse([x - REEL_R * S2, ry - REEL_R * S2, x + REEL_R * S2, ry + REEL_R * S2], fill=0)
    big.putalpha(ImageChops.multiply(big.getchannel("A"), hole))
    d = ImageDraw.Draw(big)
    for k, x in enumerate((lx, rx)):
        draw_reel(d, x, ry, REEL_R * S2, rgba(ART, 235), width=3 * S2, hub=0.66, spokes=6, rot=15 + 20 * k)
    tape_y = ry - REEL_R * S2
    d.line([(lx, tape_y), (rx, tape_y)], fill=rgba(ART, 235), width=3 * S2)
    # GENLOSS
    fnt = font(FONT_SEMI, 56 * S2)
    tw = text_width("GENLOSS", fnt, 14 * S2)
    pad = 16 * S2
    cy = LET_Y * S2
    d.rectangle([w * S2 / 2 - tw / 2 - pad, cy - 34 * S2, w * S2 / 2 + tw / 2 + pad, cy + 34 * S2], fill=(0, 0, 0, 0))
    knock = Image.new("L", big.size, 255)
    ImageDraw.Draw(knock).rectangle([w * S2 / 2 - tw / 2 - pad, cy - 36 * S2, w * S2 / 2 + tw / 2 + pad, cy + 34 * S2], fill=0)
    big.putalpha(ImageChops.multiply(big.getchannel("A"), knock))
    # GENLOSS (0.2.1 reskin): a bad VHS copy of the name - a red / cyan colour split under the white lettering and one
    # tracking error where a slice of the letters has slipped sideways
    txt = Image.new("RGBA", big.size, (0, 0, 0, 0))
    td = ImageDraw.Draw(txt)
    for dx, col in ((3 * S2, (255, 70, 80)), (-3 * S2, (70, 220, 255))):
        tracked(td, (w * S2 / 2 + dx, cy), "GENLOSS", fnt, rgba(col, 150), track=14 * S2)
    tracked(td, (w * S2 / 2, cy), "GENLOSS", fnt, rgba(ART), track=14 * S2)
    sy0, sy1 = cy + 11 * S2, cy + 17 * S2
    band = txt.crop((0, sy0, txt.width, sy1))
    ImageDraw.Draw(txt).rectangle([0, sy0, txt.width, sy1 - 1], fill=(0, 0, 0, 0))
    txt.alpha_composite(band, (9 * S2, sy0))
    big = Image.alpha_composite(big, txt)
    return downsample(big, w, h)


def draw_face(im):
    x0, y0, w, h = FACE_X, 6, PANEL_W, HT - 12
    m = enclosure(im, x0, y0, w, h, BODY_HI, BODY_LO, PRINT_SOFT)
    art = face_art(w, h)
    # face_art works in face-local x but screen y: shift it by the enclosure origin
    layer = Image.new("RGBA", im.size, (0, 0, 0, 0))
    layer.paste(art, (x0, 0))
    full_m = Image.new("L", im.size, 0)
    full_m.paste(m, (x0, y0))
    layer.putalpha(ImageChops.multiply(layer.getchannel("A"), full_m))
    im.alpha_composite(layer)
    d = ImageDraw.Draw(im, "RGBA")
    # the red dip switch banks peeking over the top edge
    for xx in (x0 + 200, x0 + 312):
        d.rounded_rectangle([xx, y0 - 4, xx + 100, y0 + 4], radius=3, fill=rgba(DIP_RED))
    # the knob field: a thin "cassette label" frame around the six knobs
    d.rounded_rectangle([x0 + 18, 14, x0 + w - 18, 326], radius=22, outline=rgba(PRINT_SOFT, 150), width=2)
    for yy in (18, 322):
        d.line([(x0 + 60, yy), (x0 + w - 60, yy)], fill=rgba(PRINT_SOFT, 40), width=1)
    lab = font(FONT_SEMI, 22)
    small = font(FONT_SEMI, 14)
    ny1 = K1Y + KNOB // 2 + NAME_DY
    ny2 = K2Y + KNOB // 2 + NAME_DY
    names = ((("WOW", None), ("FLUTTER", None)), (("VOLUME (RAMP)", None), ("SATURATE", "GEN")), (("MODEL", "LP"), ("FAILURE", "HP")))
    for col, rows in enumerate(names):
        cx = cx_of(FACE_X, col)
        for (name, alias), ny in zip(rows, (ny1, ny2)):
            tw = tracked(d, (cx, ny), name, lab, rgba(PRINT), track=2)
            if alias:   # the CLASSIC function, printed small beside the name as on the pedal
                d.rounded_rectangle([cx + tw / 2 + 5, ny - 9, cx + tw / 2 + 33, ny + 9], radius=8, outline=rgba(PRINT, 200), width=2)
                tracked(d, (cx + tw / 2 + 19, ny), alias, small, rgba(PRINT), track=0.5)
    # toggle captions
    cap = font(FONT_SEMI, 15)
    for col, txt in enumerate(("AUX", "DRY", "NOISE")):
        tracked(d, (cx_of(FACE_X, col), TOG_Y - 44), txt, cap, rgba(PRINT), track=3)
    # footswitch captions and the preset caption
    tiny = font(FONT_SEMI, 13)
    tag_y = FS_Y - 6 - REEL_R - 2          # on the tape, above each reel
    for col, txt in ((0, "AUX"), (2, "BYPASS")):
        cx = cx_of(FACE_X, col)
        tw = text_width(txt, tiny, 2.5)
        d.rounded_rectangle([cx - tw / 2 - 9, tag_y - 10, cx + tw / 2 + 9, tag_y + 10], radius=10, fill=rgba(ART), outline=rgba(PRINT_SOFT), width=1)
        tracked(d, (cx, tag_y), txt, tiny, rgba(PRINT), track=2.5)
    tracked(d, (cx_of(FACE_X, 1), HT - 22), "PRESET", tiny, rgba(ART), track=2.5)


def draw_hidden(im, active):
    x0, y0, w, h = HID_X, 6, PANEL_W, HT - 12
    enclosure(im, x0, y0, w, h, HID_BG_TOP, HID_BG_BOT, HID_LINE)
    title = rotated_text("HIDDEN OPTIONS", font(FONT_SEMI, 19), rgba(HID_TEXT if active else HID_LINE), track=4)
    im.alpha_composite(title, ((FACE_X + PANEL_W + HID_X) // 2 - title.width // 2, HT // 2 - title.height // 2))
    d = ImageDraw.Draw(im, "RGBA")
    for col in (1, 2):
        xx = HID_X + STRIP * col
        for yy in range(24, HT - 20, 9):
            d.ellipse([xx - 1, yy, xx + 1, yy + 2], fill=rgba(HID_LINE, 70))
    lab = font(FONT_SEMI, 19)
    names = (("AUX ONSET", "HISS LEVEL"), ("RAMP SPEED", "MECH NOISE"), ("BYPASS TYPE", "CRINKLE / POP"))
    under = (("WOW", "FLUTTER"), ("VOLUME", "SATURATE"), ("MODEL", "FAILURE"))
    ny1 = K1Y + KNOB // 2 + NAME_DY
    ny2 = K2Y + KNOB // 2 + NAME_DY
    tiny = font(FONT_MED, 12)
    for col in range(3):
        cx = cx_of(HID_X, col)
        tracked(d, (cx, ny1), names[col][0], lab, rgba(HID_TEXT), track=1.5)
        tracked(d, (cx, ny2), names[col][1], lab, rgba(HID_TEXT), track=1.5)
        # which pedal control it hides under, top-left of each knob
        for ky, u in zip((K1Y, K2Y), under[col]):
            tracked(d, (cx - 92, ky - 40), u, tiny, rgba(HID_LINE, 150), track=1.2, anchor="lm")
    # aux onset: fast .. slow
    c0, c1, c2 = cx_of(HID_X, 0), cx_of(HID_X, 1), cx_of(HID_X, 2)
    tracked(d, (c0 - 60, K1Y + 40), "FAST", tiny, rgba(HID_LINE), track=1)
    tracked(d, (c0 + 60, K1Y + 40), "SLOW", tiny, rgba(HID_LINE), track=1)
    # hiss: more to the right
    for k in range(7):
        xx = c0 + 50 + k * 3
        hh = 2 + k * 1.6
        d.line([(xx, K2Y - 30 - hh), (xx, K2Y - 30 + hh)], fill=rgba(HID_LINE, 120 + 18 * k), width=1)
    # mechanical noise: VCR <- off -> HUM
    tracked(d, (c1, K2Y - 56), "OFF", tiny, rgba(HID_LINE), track=1.5)
    tracked(d, (c1 - 62, K2Y + 40), "VCR", tiny, rgba(HID_LINE), track=1.5)
    tracked(d, (c1 + 62, K2Y + 40), "HUM", tiny, rgba(HID_LINE), track=1.5)
    # bypass type
    tracked(d, (c2 - 60, K1Y + 40), "TRUE", tiny, rgba(HID_LINE), track=1.5)
    tracked(d, (c2 + 60, K1Y + 40), "DSP", tiny, rgba(HID_LINE), track=1.5)
    # crinkle: little pops
    rnd = random.Random(5)
    for k in range(9):
        a = rnd.uniform(0, 2 * math.pi)
        s = rnd.uniform(1.0, 2.6)
        px_, py_ = c2 + 62 + math.cos(a) * 8, K2Y - 30 + math.sin(a) * 8
        d.ellipse([px_ - s, py_ - s, px_ + s, py_ + s], fill=rgba(HID_LINE, 170))
    # toggle row: INPUT GAIN under the DRY toggle, NOISE GATE (0.3.0) under the NOISE toggle; a note under AUX
    tracked(d, (c1, TOG_Y - 44), "INPUT GAIN", font(FONT_SEMI, 16), rgba(HID_LINE), track=2)
    tracked(d, (c2, TOG_Y - 44), "NOISE GATE", font(FONT_SEMI, 16), rgba(HID_LINE), track=2)
    notes = {0: ("AUX STOP:", "ONSET = STOP TIME", "TAP AUX TO LATCH")}
    for col, lines in notes.items():
        for k, t in enumerate(lines):
            tracked(d, (cx_of(HID_X, col), TOG_Y - 26 + k * 18), t, tiny, rgba(HID_LINE, 150 if k else 200), track=1.2)
    # under the gate's legends: what it does, then the bypass-type note that used to sit here
    # (same size and style as the AUX note; each line well inside the 204 px column)
    for k, t in enumerate(("ON: SILENT WHEN IDLE", "TRUE CUTS · DSP FADES")):
        tracked(d, (c2, TOG_Y + 78 + k * 18), t, tiny, rgba(HID_LINE, 200 if k == 0 else 150), track=1.2)
    # bottom row: ramping and expression switches, the expression knob, and a cassette
    for col, txt in ((0, "RAMPING"), (2, "EXPRESSION")):
        tracked(d, (cx_of(HID_X, col), HID_BTN_Y - 56), txt, tiny, rgba(HID_LINE, 190), track=2)
    tracked(d, (c1, RS_Y + 38 + NAME_DY), "EXPRESSION", font(FONT_SEMI, 17), rgba(HID_TEXT), track=1.5)


def draw_pedal_tab(active_hidden):
    im = Image.new("RGBA", (W, HT), BG_BOT + (255,))
    im.alpha_composite(linear(W, HT, BG_TOP, BG_BOT, 90).convert("RGBA"))
    draw_face(im)
    draw_hidden(im, active_hidden)
    return im


# --- DIPS ---------------------------------------------------------------------------------------------------------
DIP_W, DIP_H, DIP_PITCH = 50, 104, 60
DIP_Y = 250
# the pedal's top edge, left to right: CONTROL (CC 61-68), then CUSTOMIZE (CC 71-78)
DIP_BANKS = [
    ("CONTROL", ["Ramp Wow", "Ramp Flutter", "Ramp Sat Gen", "Ramp Fail HP", "Ramp Model LP", "Bounce", "Random", "Sweep"],
     ["WOW", "FLUTTER", "SAT GEN", "FAILURE HP", "MODEL LP", "BOUNCE", "RANDOM", "SWEEP"]),
    ("CUSTOMIZE", ["Polarity", "Classic", "Miso", "Spread", "Dry Type", "Drop Byp", "Snag Byp", "Hum Byp"],
     ["POLARITY", "CLASSIC", "MISO", "SPREAD", "DRY TYPE", "DROP BYP", "SNAG BYP", "HUM BYP"]),
]
BLOCK_W = 8 * DIP_PITCH + 22
BLOCK_X = [(W - 2 * BLOCK_W - 56) // 2, (W - 2 * BLOCK_W - 56) // 2 + BLOCK_W + 56]


def dip_x(bank, k):
    return BLOCK_X[bank] + 11 + k * DIP_PITCH + (DIP_PITCH - DIP_W) // 2


DIP_NOTES = [
    ("WOW ... MODEL LP", "Knobs that ramp / follow expression (VOLUME becomes RAMP SPEED)"),
    ("BOUNCE", "On: continuous motion. Off: one ramp when the pedal is engaged"),
    ("RANDOM", "Bounce jumps to random levels instead of a triangle sweep"),
    ("SWEEP", "B: knob sets the top of the range.  T: knob sets the bottom"),
    ("POLARITY", "Ramp / expression direction (F forward, R reverse)"),
    ("CLASSIC", "The original pedal: MODEL = LP, SATURATE = GEN, FAILURE = HP"),
    ("MISO", "Mono in, stereo out"),
    ("SPREAD", "Failures differ left / right (CLASSIC: pans with the wow)"),
    ("DRY TYPE", "Dry also gets saturation, the model and the drops"),
    ("DROP BYP", "No drops (volume dips) from FAILURE"),
    ("SNAG BYP", "No snags (pitch catches) from FAILURE"),
    ("HUM BYP", "No mechanical noise, hiss only.  CLASSIC + AUX FAIL + DROP + SNAG BYP = FREEZE"),
]


def draw_dips_tab():
    im = Image.new("RGBA", (W, HT), (0, 0, 0, 255))
    im.alpha_composite(linear(W, HT, mix(SIDE, (0, 0, 0), 0.05), mix(SIDE, (0, 0, 0), 0.45), 90).convert("RGBA"))
    d = ImageDraw.Draw(im, "RGBA")
    tracked(d, (W / 2, 28), "DIP SWITCHES", font(FONT_SEMI, 24), (240, 246, 255, 255), track=4)
    tracked(d, (W / 2, 52), "THE PEDAL'S TOP EDGE  -  SAVED WITH EACH PRESET", font(FONT_MED, 14), (230, 240, 255, 190), track=2)
    lab = font(FONT_SEMI, 17)
    for b, (bank, _, legends) in enumerate(DIP_BANKS):
        bx = BLOCK_X[b]
        sh = Image.new("RGBA", im.size, (0, 0, 0, 0))
        ImageDraw.Draw(sh).rounded_rectangle([bx + 4, DIP_Y - 18 + 8, bx + BLOCK_W + 4, DIP_Y + DIP_H + 40 + 8], radius=8, fill=(0, 0, 20, 140))
        im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(6)))
        body = linear(BLOCK_W, DIP_H + 58, DIP_RED_HI, DIP_RED, 90).convert("RGBA")
        m = Image.new("L", body.size, 0)
        ImageDraw.Draw(m).rounded_rectangle([0, 0, body.size[0] - 1, body.size[1] - 1], radius=8, fill=255)
        im.paste(body, (bx, DIP_Y - 18), m)
        d = ImageDraw.Draw(im, "RGBA")
        d.rounded_rectangle([bx, DIP_Y - 18, bx + BLOCK_W - 1, DIP_Y + DIP_H + 39], radius=8, outline=rgba(DIP_RED_LO), width=2)
        for k in range(8):
            x = dip_x(b, k)
            tracked(d, (x + DIP_W / 2, DIP_Y - 8), str(k + 1), font(FONT_SEMI, 14), (255, 225, 220, 230), track=0)
            col = (255, 214, 120) if legends[k] == "CLASSIC" else (246, 250, 255)
            t = rotated_text(legends[k], lab, rgba(col), track=1.4)
            im.alpha_composite(t, (int(x + DIP_W / 2 - t.width / 2), DIP_Y - 26 - t.height))
        tracked(d, (bx + BLOCK_W / 2, DIP_Y + DIP_H + 22), "ON", font(FONT_SEMI, 13), (255, 225, 220, 220), track=3)
        d.text((bx - 40, DIP_Y + 4), "OFF", font=font(FONT_SEMI, 15), fill=(240, 246, 255, 255))
        d.text((bx - 34, DIP_Y + DIP_H - 22), "ON", font=font(FONT_SEMI, 15), fill=(240, 246, 255, 255))
        yy = DIP_Y + DIP_H + 58
        d.line([(bx + 10, yy), (bx + BLOCK_W - 10, yy)], fill=(240, 246, 255, 200), width=2)
        tracked(d, (bx + BLOCK_W / 2, yy + 18), bank, font(FONT_SEMI, 18), (240, 246, 255, 255), track=4)
        marks = {"CONTROL": ((7, "B / T"),), "CUSTOMIZE": ((0, "F / R"),)}[bank]
        for k, txt in marks:
            tracked(d, (dip_x(b, k) + DIP_W / 2, DIP_Y + DIP_H + 44), txt, font(FONT_SEMI, 12), (255, 225, 220, 255), track=1)
    nf, bf = font(FONT_MED, 15), font(FONT_SEMI, 15)
    y0 = DIP_Y + DIP_H + 104
    for i, (k, txt) in enumerate(DIP_NOTES):
        col, row = i // 6, i % 6
        x = 30 + col * 624
        y = y0 + row * 21
        d.text((x, y), k, font=bf, fill=(240, 246, 255, 255))
        d.text((x + 126, y), txt, font=nf, fill=(232, 240, 252, 220))
    return im


# --- MIDI ---------------------------------------------------------------------------------------------------------
MIDI_ROW_Y = 150
MIDI_X = [150, 380, 610]
MIDI_KNOB = 84


def draw_midi_tab():
    im = Image.new("RGBA", (W, HT), (0, 0, 0, 255))
    im.alpha_composite(linear(W, HT, BG_TOP, BG_BOT, 90).convert("RGBA"))
    enclosure(im, 10, 6, 740, HT - 12, BODY_HI, BODY_LO, PRINT_SOFT)
    enclosure(im, 768, 6, 502, HT - 12, HID_BG_TOP, HID_BG_BOT, HID_LINE)
    d = ImageDraw.Draw(im, "RGBA")
    tracked(d, (380, 30), "MIDI  &  RAMP", font(FONT_SEMI, 22), rgba(PRINT), track=4)
    lab = font(FONT_SEMI, 18)
    for x, n in zip(MIDI_X, ("EXPRESSION", "RAMP SPEED", "MIDI CH")):
        tracked(d, (x, MIDI_ROW_Y + 54), n, lab, rgba(PRINT), track=1.5)
    d.rounded_rectangle([24, 92, 736, 264], radius=22, outline=rgba(PRINT_SOFT, 200), width=2)
    cap = font(FONT_SEMI, 16)
    for (x, y, t) in ((150, 300, "RAMPING"), (150, 400, "EXPRESSION SOURCE"), (520, 300, "SAVE PRESET SLOT")):
        tracked(d, (x, y), t, cap, rgba(PRINT), track=2)
    # a cassette, for the corner
    draw_cassette(d, 610, 412, 150, 64, rgba(PRINT_SOFT, 200), 2)
    tiny = font(FONT_MED, 13)
    notes = ["Ramping runs whenever a CONTROL dip picks a knob; Stop freezes the ramp where it is.",
             "Exp On: EXPRESSION moves the CONTROL-dip knobs (no dips on: it is a volume pedal).",
             "Save stores the current settings in the preset toggle's L or R slot (the toggle recalls them)."]
    for i, t in enumerate(notes):
        d.text((26, 556 + i * 19), t, font=tiny, fill=rgba(PRINT))
    tracked(d, (1019, 30), "GEN LOSS MKII  CC MAP", font(FONT_SEMI, 20), rgba(HID_TEXT), track=3)
    tracked(d, (1019, 50), "MIDI CH 2 BY DEFAULT  -  VALUE = PLUGIN VALUE", font(FONT_MED, 12), rgba(HID_LINE, 200), track=1.5)
    rows = [("14", "WOW"), ("15", "VOLUME"), ("16", "MODEL / LP"), ("17", "FLUTTER"), ("18", "SATURATE / GEN"),
            ("19", "FAILURE / HP"), ("20", "RAMP SPEED"), ("21", "AUX 1/2/3"), ("22", "DRY 1/2/3"), ("23", "NOISE 1/2/3"),
            ("24", "AUX ONSET"), ("26", "BYPASS TYPE"), ("27", "HISS LEVEL"), ("28", "MECH NOISE"),
            ("29", "CRINKLE / POP"), ("32", "INPUT GAIN 1/2/3"), ("52", "RAMPING"), ("61-68", "CONTROL dips"),
            ("71-78", "CUSTOMIZE dips"), ("100", "EXPRESSION"), ("102", "BYPASS footswitch"), ("103", "AUX footswitch"),
            ("PC", "1 = R, 2 = L slot")]
    cf, nf = font(FONT_SEMI, 15), font(FONT_MED, 15)
    for i, (c, n) in enumerate(rows):
        col, row = i // 12, i % 12
        x = 786 + col * 244
        y = 76 + row * 42
        d.rounded_rectangle([x, y, x + 50, y + 26], radius=6, fill=rgba(HID_LINE, 40))
        tracked(d, (x + 25, y + 13), c, cf, rgba(HID_TEXT), track=0.5)
        d.text((x + 58, y + 4), n, font=nf, fill=rgba(HID_TEXT, 230))
    return im


# ------------------------------------------------------------------------------------------------------------------
# Layout table: every live control, shared by TUI.json and the previews
# ------------------------------------------------------------------------------------------------------------------
TOG = 66
LEG_W, LEG_H = 62, 24


def face_widgets():
    """PEDAL / HIDDEN tabs (same screen)."""
    wg = []
    face_knobs = (("Wow", "Flutter"), ("Volume", "Saturate"), ("Model", "Failure"))
    hid_knobs = (("Aux Onset", "Hiss Level"), ("Ramp Speed", "Mech Noise"), ("Bypass Type", "Crinkle"))
    for col in range(3):
        for r, ky in enumerate((K1Y, K2Y)):
            p = face_knobs[col][r]
            wg.append(dict(kind="knob", param=p, cx=cx_of(FACE_X, col), cy=ky, size=KNOB, strip="knob_face.png",
                           pill=PILL_DY, pw=116 if p in ("Model", "Saturate", "Failure") else 96, vcol=PRINT))
            wg.append(dict(kind="knob", param=hid_knobs[col][r], cx=cx_of(HID_X, col), cy=ky, size=KNOB, strip="knob_face.png",
                           pill=PILL_DY, pw=96, vcol=HID_TEXT))
    # the three toggles, each with its printed legends below (touch a legend to select it; drag the lever too)
    for col, (p, legends) in enumerate((("Aux Mode", ("STOP", "FILTER", "FAIL")), ("Dry", ("NONE", "SMALL", "UNITY")),
                                         ("Noise", ("NONE", "MILD", "HEAVY")))):
        cx = cx_of(FACE_X, col)
        wg.append(dict(kind="lever", param=p, cx=cx, cy=TOG_Y, strip="tog3_lcr.png", frames=3))
        for k, t in enumerate(legends):
            wg.append(dict(kind="legend", param=p, idx=k, n=3, x=cx - LEG_W * 3 // 2 + k * LEG_W, y=TOG_Y + 38, w=LEG_W, h=LEG_H,
                           img="lg_f%d_%d" % (col, k), text=t, fg=PRINT, hi=PRINT, size=13))
    # preset toggle (small) with L / LIVE / R
    mid_cx = cx_of(FACE_X, 1)
    wg.append(dict(kind="lever", param="Preset", cx=mid_cx, cy=FS_Y - 8, strip="tog3_small.png", frames=3, size=52))
    for k, t in enumerate(("L", "LIVE", "R")):
        wg.append(dict(kind="legend", param="Preset", idx=k, n=3, x=mid_cx - 28 + (k - 1) * 66, y=FS_Y - 8 - (12 if k != 1 else 56),
                       w=56, h=24, img="lg_preset_%d" % k, text=t, fg=ART, hi=PRINT, size=14))
    # footswitches + LEDs (the skin draws the LEDs straight from the footswitch parameters)
    for col, p in ((0, "Aux"), (2, "Engage")):
        cx = cx_of(FACE_X, col)
        wg.append(dict(kind="led", param=p, cx=cx, cy=LED_Y, size=34, strip="led_red.png", frames=2))
        wg.append(dict(kind="stomp", param=p, cx=cx, cy=FS_Y, size=FS))
    # hidden: INPUT GAIN toggle under DRY
    c1 = cx_of(HID_X, 1)
    wg.append(dict(kind="lever", param="Input Gain", cx=c1, cy=TOG_Y, strip="tog3_lcr.png", frames=3))
    for k, t in enumerate(("LINE", "INST", "HIGH")):
        wg.append(dict(kind="legend", param="Input Gain", idx=k, n=3, x=c1 - LEG_W * 3 // 2 + k * LEG_W, y=TOG_Y + 38, w=LEG_W,
                       h=LEG_H, img="lg_ig_%d" % k, text=t, fg=HID_LINE, hi=HID_HI, size=13))
    # hidden: NOISE GATE (0.3.0) under the NOISE toggle: the same bat toggle, two positions, OFF / ON legends on the
    # INPUT GAIN legend row, pulled 16 px in so ON stays clear of the panel's right edge
    c2 = cx_of(HID_X, 2)
    wg.append(dict(kind="lever", param="Noise Gate", cx=c2, cy=TOG_Y, strip="tog2_lr.png", frames=2))
    for k, t in enumerate(("OFF", "ON")):
        wg.append(dict(kind="legend", param="Noise Gate", idx=k, n=2, x=c2 - LEG_W // 2 + (2 * k - 1) * (LEG_W - 16), y=TOG_Y + 38, w=LEG_W,
                       h=LEG_H, img="lg_ng_%d" % k, text=t, fg=HID_LINE, hi=HID_HI, size=13))
    # hidden bottom row
    wg.append(dict(kind="button", param="Ramping", cx=cx_of(HID_X, 0), cy=HID_BTN_Y, size=86, on="btn_ramp_on.png", off="btn_ramp_off.png"))
    wg.append(dict(kind="button", param="Exp Active", cx=cx_of(HID_X, 2), cy=HID_BTN_Y, size=86, on="btn_exp_on.png", off="btn_exp_off.png"))
    wg.append(dict(kind="knob", param="Expression", cx=c1, cy=RS_Y, size=76, strip="knob_small.png", pill=38, pw=96, vcol=HID_TEXT))
    return wg


def dips_widgets():
    wg = []
    for b, (_, params, _) in enumerate(DIP_BANKS):
        for k, p in enumerate(params):
            wg.append(dict(kind="dip", param=p, x=dip_x(b, k), y=DIP_Y, w=DIP_W, h=DIP_H))
    return wg


def midi_widgets():
    wg = []
    for x, p in zip(MIDI_X, ("Expression", "Ramp Speed", "MIDI Ch")):
        wg.append(dict(kind="knob", param=p, cx=x, cy=MIDI_ROW_Y, size=MIDI_KNOB, strip="knob_mid.png", pill=PILL_DY + 14, pw=96,
                       vcol=PRINT))
    for k, t in enumerate(("STOP", "RUN")):
        wg.append(dict(kind="pill", param="Ramping", idx=k, n=2, x=40 + k * 112, y=322, w=104, h=40, img="pill_ramping_%d" % k, text=t))
    wg.append(dict(kind="pill", param="Exp Active", idx=1, n=1, x=96, y=422, w=104, h=40, img="pill_exp", text="EXP ON"))
    wg.append(dict(kind="pill", param="Save Left", idx=1, n=1, x=420, y=322, w=96, h=44, img="pill_savel", text="SAVE L"))
    wg.append(dict(kind="pill", param="Save Right", idx=1, n=1, x=526, y=322, w=96, h=44, img="pill_saver", text="SAVE R"))
    return wg


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
FONT_NAME = "Titillium Web"


def label(kind, colour, height, just="horizontallyCentred verticallyCentred", style="SemiBold", text=None, handle="Data"):
    pairs = [("version", 1),
             ("textStyle", obj(("version", 1),
                               ("font", obj(("version", 1), ("name", FONT_NAME), ("style", style), ("height", float(height)))),
                               ("colour", colour), ("justification", just), ("case", "Original"))),
             ("type", kind), ("handleName", handle)]
    if text is not None:
        pairs.append(("text", text))
    return Obj(pairs)


def focus_child(w, h, accent=(255, 255, 255)):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "18ffffff"), ("outlineColour", argb(accent)),
                                       ("backgroundInset", 2.0), ("outlineThickness", 1.0)),
                 "0 0 %d %d" % (w, h), "No", "Show", "WhenFocussed")


def acts(overlay, qlink=True, double_click=True):
    a = []
    if qlink:
        a.append(action("Mouse Down", "Q-Link", "Data", ""))
    if double_click:
        a.append(action("Double Click", "Show Overlay", "Data", overlay))
    a.append(action("Enter Pressed", "Show Overlay", "Data", overlay))
    return a


def knob_cell_def(strip, size, vcol, pill_dy, pw):
    """Knob + value readout. The cell is the knob plus a strip below it (the printed name is in the background)."""
    w = max(size + 40, 150)
    h = size + pill_dy + VAL_H
    kx = (w - size) // 2
    children = [focus_child(w, h),
                entry("knob", "Knob", knob_filmstrip_data(strip, 127), "%d 0 %d %d" % (kx, size, size), "No", "Show", "Always"),
                entry("value", "Label", label("Value", argb(vcol), 21.0), "%d %d %d %d" % ((w - pw) // 2, size + pill_dy - 1, pw, VAL_H),
                      "No", "Show", "Always")]
    return component_definition(acts("knob overlay"), children, "00000000"), w, h


def lever_def(strip, size, frames):
    children = [focus_child(size, size),
                entry("lever", "Knob", knob_filmstrip_data(strip, frames, drag="Horizontal"), "0 0 %d %d" % (size, size),
                      "No", "Show", "Always")]
    return component_definition(acts("menu overlay"), children, "00000000")


cell_defs_size = {}


def cell_name(wd):
    return "knob_%s_%d_%d_%d" % (wd["strip"].split(".")[0], wd["size"], wd["pill"], wd["pw"]) + ("_dark" if wd["vcol"] == HID_TEXT else "")


def build_tui(widgets_by_tab, cell_defs):
    defs = list(cell_defs.items())
    bgc = "ff141c2a"
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), bgc)))
    defs.append(("menu overlay", overlay_component("MenuOverlay", menu_overlay_data(), bgc)))

    def children_for(widgets):
        ch = []
        for wd in widgets:
            p = wd["param"]
            remap = [("Data", H(p))]
            k = wd["kind"]
            if k == "knob":
                name = cell_name(wd)
                cw, chh = cell_defs_size[name]
                ch.append(entry(p, name, obj(("version", 1), ("handleName", "Data")),
                                "%d %d %d %d" % (wd["cx"] - cw // 2, wd["cy"] - wd["size"] // 2, cw, chh), "Yes", "Hide", "Always", remap=remap))
            elif k == "lever":
                size = wd.get("size", TOG)
                name = "lever_%s" % wd["strip"].split(".")[0]
                ch.append(entry(p + " lever", name, obj(("version", 1), ("handleName", "Data")),
                                "%d %d %d %d" % (wd["cx"] - size // 2, wd["cy"] - size // 2, size, size), "Yes", "Hide", "Always", remap=remap))
            elif k in ("legend", "pill"):
                bid, n = (wd["idx"], wd["n"]) if wd["n"] > 1 else (1, 1)
                ch.append(entry("%s %d" % (p, wd["idx"]), "Button", button_data(wd["img"] + "_on.png", wd["img"] + "_off.png", bid, n),
                                "%d %d %d %d" % (wd["x"], wd["y"], wd["w"], wd["h"]), "No", "Hide", "Always", remap=remap))
            elif k in ("stomp", "button"):
                s = wd["size"]
                on, off = (("stomp_on.png", "stomp_off.png") if k == "stomp" else (wd["on"], wd["off"]))
                ch.append(entry(p, "Button", button_data(on, off, 1, 1),
                                "%d %d %d %d" % (wd["cx"] - s // 2, wd["cy"] - s // 2, s, s), "No", "Hide", "Always", remap=remap))
            elif k == "led":
                s = wd["size"]
                strip = obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", wd["strip"]),
                            ("numFrames", wd["frames"]), ("handleName", "Data"))
                ch.append(entry(p + " led", "Image", strip, "%d %d %d %d" % (wd["cx"] - s // 2, wd["cy"] - s // 2, s, s), "No", "Hide", "Always",
                                remap=remap))
            elif k == "dip":
                ch.append(entry(p, "Button", button_data("dip_on.png", "dip_off.png", 1, 1),
                                "%d %d %d %d" % (wd["x"], wd["y"], wd["w"], wd["h"]), "No", "Hide", "Always", remap=remap))
        return ch

    tabs = []
    specs = [("PEDAL", 0, "bg_pedal.png", widgets_by_tab["face"], [face_qrect(FACE_X, c) for c in range(3)]),
             ("HIDDEN", 1, "bg_hidden.png", widgets_by_tab["face"], [hidden_qrect(c) for c in range(3)]),
             ("DIPS", 2, "bg_dips.png", widgets_by_tab["dips"], [dip_qrect(g) for g in range(4)]),
             ("MIDI", 3, "bg_midi.png", widgets_by_tab["midi"], [midi_qrect()])]
    for name, fk, bg, widgets, rects in specs:
        tabs.append(obj(("version", 1), ("tabName", name), ("fnKeyIndex", fk), ("fnKeySubIndex", 0),
                        ("componentDefinition", component_definition([], children_for(widgets), "ff141c2a", bg_image=bg)),
                        ("qlinkBoundsData", rects)))
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 4), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, "ff141c2a", bg_image="bg_bent.png")),
                    ("qlinkBoundsData", brects)))
    replacements = []
    for n, ch in CHOICES.items():
        replacements.append(obj(("key", H(n)), ("value", list(ch))))
    for n in BOOLS:
        replacements.append(obj(("key", H(n)), ("value", ["Off", "On"])))
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements),
               ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("tabs", tabs))
    return obj(("pageData", page))


def face_qrect(panel_x, col):
    cx = cx_of(panel_x, col)
    return "%d %d %d %d" % (cx - 98, 10, 196, HT - 20)


def widget_box(wd):
    k = wd["kind"]
    if k == "knob":
        cw = max(wd["size"] + 40, 150)
        return wd["cx"] - cw // 2, wd["cy"] - wd["size"] // 2, cw, wd["size"] + wd["pill"] + VAL_H
    if k in ("lever", "stomp", "button", "led"):
        s = wd.get("size", TOG)
        return wd["cx"] - s // 2, wd["cy"] - s // 2, s, s
    return wd["x"], wd["y"], wd["w"], wd["h"]


def hidden_qrect(col):
    """The hidden column's controls, with the same 10 px gap on every side."""
    x0, x1 = HID_X + STRIP * col, HID_X + STRIP * (col + 1)
    boxes = [widget_box(wd) for wd in face_widgets() if x0 <= (wd.get("cx", wd.get("x", 0) + wd.get("w", 0) // 2)) < x1]
    l = min(b[0] for b in boxes) - 10
    t = min(b[1] for b in boxes) - 10
    r = max(b[0] + b[2] for b in boxes) + 10
    btm = max(b[1] + b[3] for b in boxes) + 10
    return "%d %d %d %d" % (l, t, r - l, btm - t)


def dip_qrect(g):
    b, k0 = g // 2, (g % 2) * 4
    x0 = dip_x(b, k0) - 6
    x1 = dip_x(b, k0 + 3) + DIP_W + 6
    return "%d %d %d %d" % (x0, DIP_Y - 6, x1 - x0, DIP_H + 12)


def midi_qrect():
    return "%d %d %d %d" % (MIDI_X[0] - 100, MIDI_ROW_Y - 52, MIDI_X[2] - MIDI_X[0] + 200, 160)


def build_qlinks():
    def qmap(groups):
        m = {}
        for c, params in enumerate(groups):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    face = [["Wow", "Flutter", "Aux Mode", "Aux"], ["Volume", "Saturate", "Dry", "Preset"], ["Model", "Failure", "Noise", "Engage"]]
    hidden = [["Aux Onset", "Hiss Level", "Ramping"], ["Ramp Speed", "Mech Noise", "Input Gain", "Expression"],
              ["Bypass Type", "Crinkle", "Noise Gate", "Exp Active"]]
    dips = [DIP_BANKS[0][1][0:4], DIP_BANKS[0][1][4:8], DIP_BANKS[1][1][0:4], DIP_BANKS[1][1][4:8]]

    def qmap_rows(rows):
        m = {}
        for r, params in enumerate(rows):
            for c, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    entries = [obj(("Tab", 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(face))),
               obj(("Tab", 2), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(hidden))),
               obj(("Tab", 3), ("SubTab", 1), ("Bank Direction", "RowTopDown"), ("Q-Links", qmap_rows(dips))),
               obj(("Tab", 4), ("SubTab", 1), ("Bank Direction", "RowTopDown"),
                   ("Q-Links", qmap_rows([["Expression", "Ramp Speed", "MIDI Ch", "Ramping"]]))),
               obj(("Tab", 5), ("SubTab", 1), ("Bank Direction", "RowTopDown"),
                   ("Q-Links", qmap_rows(bent_board.qlink_rows(bent_spec.SPEC))))]
    prog = qmap_rows([["Wow", "Flutter", "Saturate", "Failure"], ["Model", "Volume", "Aux Onset", "Hiss Level"],
                      ["Mech Noise", "Crinkle", "Ramp Speed", "Expression"], ["Aux Mode", "Dry", "Noise", "Aux"]])
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))),
               ("Program Mode Q-Links", prog))


# ------------------------------------------------------------------------------------------------------------------
# Previews
# ------------------------------------------------------------------------------------------------------------------
DEMO = {"Wow": 38, "Flutter": 28, "Aux Mode": 0, "Aux": 0, "Volume": 64, "Saturate": 50, "Dry": 0, "Preset": 1,
        "Model": 15, "Failure": 20, "Noise": 1, "Engage": 1, "Aux Onset": 40, "Hiss Level": 64, "Ramp Speed": 64,
        "Mech Noise": 50, "Input Gain": 0, "Bypass Type": 32, "Crinkle": 64, "Ramp Model LP": 1, "Bounce": 1, "Random": 1,
        "Spread": 1, "Ramping": 1, "Expression": 0, "Exp Active": 0, "MIDI Ch": 2, "Noise Gate": 1}
KNOB_RANGE = {"MIDI Ch": (1, 16)}
DEMO_TEXT = {"Wow": "38", "Flutter": "28", "Volume": "+0.0 dB", "Saturate": "50", "Model": "VHS G1", "Failure": "20",
             "Aux Onset": "520 ms", "Hiss Level": "64", "Ramp Speed": "1.4 s", "Mech Noise": "VCR 22", "Bypass Type": "True",
             "Crinkle": "64", "Expression": "0", "MIDI Ch": "2"}


def norm_of(p):
    v = DEMO.get(p, 0)
    if p in CHOICES:
        return v / max(1, len(CHOICES[p]) - 1)
    if p in BOOLS:
        return float(v)
    lo, hi = KNOB_RANGE.get(p, (0, 127))
    return (v - lo) / (hi - lo)


def frame(img, k, frames):
    hh = img.height // frames
    return img.crop((0, k * hh, img.width, (k + 1) * hh))


def render_preview(bg, widgets, assets, qrect=None):
    im = bg.copy()
    d = ImageDraw.Draw(im, "RGBA")
    vf = font(FONT_SEMI, 17)
    for wd in widgets:
        p, k = wd["param"], wd["kind"]
        if k == "knob":
            s = wd["size"]
            fi = int(round(norm_of(p) * 126))
            im.alpha_composite(frame(assets[wd["strip"]], fi, 127), (wd["cx"] - s // 2, wd["cy"] - s // 2))
            py_ = wd["cy"] - s // 2 + s + wd["pill"]
            tracked(d, (wd["cx"], py_ + VAL_H / 2), DEMO_TEXT.get(p, str(DEMO.get(p, ""))), vf, rgba(wd["vcol"]), track=0.5)
        elif k == "lever":
            s = wd.get("size", TOG)
            n = wd["frames"]
            fi = int(round(norm_of(p) * (n - 1)))
            im.alpha_composite(frame(assets[wd["strip"]], fi, n), (wd["cx"] - s // 2, wd["cy"] - s // 2))
        elif k in ("legend", "pill"):
            if wd["n"] > 1:
                on = int(round(norm_of(p) * (wd["n"] - 1))) == wd["idx"]
            else:
                on = norm_of(p) >= 0.5
            im.alpha_composite(assets[wd["img"] + ("_on.png" if on else "_off.png")], (wd["x"], wd["y"]))
        elif k in ("stomp", "button"):
            s = wd["size"]
            on = norm_of(p) >= 0.5
            img = assets["stomp_on.png" if on else "stomp_off.png"] if k == "stomp" else assets[wd["on"] if on else wd["off"]]
            im.alpha_composite(img, (wd["cx"] - s // 2, wd["cy"] - s // 2))
        elif k == "led":
            s = wd["size"]
            im.alpha_composite(frame(assets[wd["strip"]], int(DEMO.get(p, 0)), wd["frames"]), (wd["cx"] - s // 2, wd["cy"] - s // 2))
        elif k == "dip":
            im.alpha_composite(assets["dip_on.png" if DEMO.get(p, 0) else "dip_off.png"], (wd["x"], wd["y"]))
    if qrect:
        x, y, w, h = map(int, qrect.split())
        d.rounded_rectangle([x, y, x + w, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


# ------------------------------------------------------------------------------------------------------------------
def check_params(params_json):
    with open(params_json, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    if names != PARAMS:
        for i, (a, b) in enumerate(zip(names, PARAMS)):
            if a != b:
                sys.exit('make_skin: parameter %d is "%s", the skin expects "%s"' % (i, a, b))
        sys.exit("make_skin: the plugin has %d parameters, the skin expects %d" % (len(names), len(PARAMS)))
    for p in params:
        if p["name"] in CHOICES and p.get("choices") and p["choices"] != CHOICES[p["name"]]:
            sys.exit("make_skin: choices of %s differ: %s" % (p["name"], p["choices"]))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--screenshot", help="catalog screenshot: the PEDAL page with no Q-Link outline, 1280 x 640")
    ap.add_argument("--marker-font", default="sedgwick", help="sedgwick (ships) or a path to a font for mock-ups only")
    a = ap.parse_args()
    if a.marker_font != "sedgwick":
        bent_board.set_marker_font("slopdogz", a.marker_font)
    check_params(a.params)
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    save("knob_face.png", knob_strip(KNOB))
    save("knob_small.png", knob_strip(76))
    save("knob_mid.png", knob_strip(MIDI_KNOB))
    save("tog3_lcr.png", toggle_strip(TOG, [-1, 0, 1]))
    save("tog3_small.png", toggle_strip(52, [-1, 0, 1]))
    save("tog2_lr.png", toggle_strip(TOG, [-1, 1]))
    save("stomp_off.png", stomp(FS))
    save("stomp_on.png", stomp(FS, pressed=True))
    save("led_red.png", led_strip(34, [None, RED_LED]))
    for wd in face_widgets():
        if wd["kind"] == "legend":
            for on in (0, 1):
                save(wd["img"] + ("_on.png" if on else "_off.png"),
                     label_button(wd["text"], on, wd["w"], wd["h"], (wd["fg"], wd["hi"]), wd.get("size", 15)))
    save("btn_ramp_on.png", round_button(86, "RUN", True, (150, 200, 255)))
    save("btn_ramp_off.png", round_button(86, "STOP", False, (150, 200, 255)))
    save("btn_exp_on.png", round_button(86, "EXP ON", True, (255, 196, 110)))
    save("btn_exp_off.png", round_button(86, "EXP", False, (255, 196, 110)))
    for wd in midi_widgets():
        if wd["kind"] == "pill":
            momentary = wd["param"] in ("Save Left", "Save Right")
            save(wd["img"] + "_on.png", pill_button(wd["text"], not momentary, wd["w"], wd["h"], PRINT))
            save(wd["img"] + "_off.png", pill_button(wd["text"], False, wd["w"], wd["h"], PRINT))
    save("dip_on.png", dip_switch(True, DIP_W, DIP_H))
    save("dip_off.png", dip_switch(False, DIP_W, DIP_H))

    def pill_img(pw, rgba_):
        big = Image.new("RGBA", (pw * SS, VAL_H * SS), (0, 0, 0, 0))
        ImageDraw.Draw(big).rounded_rectangle([0, 0, pw * SS - 1, VAL_H * SS - 1], radius=VAL_H * SS // 2, fill=rgba_)
        return downsample(big, pw, VAL_H)

    bg_pedal, bg_hidden = draw_pedal_tab(False), draw_pedal_tab(True)
    bg_dips, bg_midi = draw_dips_tab(), draw_midi_tab()
    # Value pills are printed into the backgrounds (an Image widget under the value label was not drawn on the MPC)
    for bg, widgets in ((bg_pedal, face_widgets()), (bg_hidden, face_widgets()), (bg_midi, midi_widgets())):
        for wd in widgets:
            if wd["kind"] == "knob":
                dark = wd["vcol"] == HID_TEXT
                pill = pill_img(wd["pw"], (255, 255, 255, 26) if dark else (255, 255, 255, 110))
                bg.alpha_composite(pill, (wd["cx"] - wd["pw"] // 2, wd["cy"] - wd["size"] // 2 + wd["size"] + wd["pill"]))
    for n, im in (("bg_pedal.png", bg_pedal), ("bg_hidden.png", bg_hidden), ("bg_dips.png", bg_dips), ("bg_midi.png", bg_midi)):
        im.convert("RGB").save(os.path.join(a.out, n), optimize=True)

    # BENT page: the circuit-bent board (tools/bent_board.py + tools/bent_spec.py)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    cell_defs = {}
    for wd in face_widgets() + midi_widgets():
        if wd["kind"] == "knob":
            name = cell_name(wd)
            if name not in cell_defs:
                cd, cw, chh = knob_cell_def(wd["strip"], wd["size"], wd["vcol"], wd["pill"], wd["pw"])
                cell_defs[name] = cd
                cell_defs_size[name] = (cw, chh)
        if wd["kind"] == "lever":
            name = "lever_%s" % wd["strip"].split(".")[0]
            cell_defs[name] = lever_def(wd["strip"], wd.get("size", TOG), wd["frames"])
    tui = build_tui({"face": face_widgets(), "dips": dips_widgets(), "midi": midi_widgets()}, cell_defs)
    with open(os.path.join(a.out, "TUI.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(tui) + "\n")
    with open(os.path.join(a.out, "Q-Links.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_qlinks()) + "\n")

    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        for name, bg, wg, qr in (("PEDAL", bg_pedal, face_widgets(), face_qrect(FACE_X, 0)),
                                 ("HIDDEN", bg_hidden, face_widgets(), hidden_qrect(1)),
                                 ("DIPS", bg_dips, dips_widgets(), dip_qrect(0)),
                                 ("MIDI", bg_midi, midi_widgets(), midi_qrect())):
            render_preview(bg, wg, assets, qr).convert("RGB").save(os.path.join(a.preview, "GenLoss - %s.png" % name))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(
            os.path.join(a.preview, "GenLoss - BENT.png"))
    if a.screenshot:
        # The 1280 x 628 page centred on 1280 x 640; the bands repeat the page's own edge rows (no new colour).
        page = render_preview(bg_pedal, face_widgets(), assets).convert("RGB")
        shot = Image.new("RGB", (1280, 640))
        top = (shot.height - page.height) // 2
        bottom = shot.height - page.height - top
        shot.paste(page, ((shot.width - page.width) // 2, top))
        if top:
            shot.paste(page.crop((0, 0, page.width, 1)).resize((page.width, top)), (0, 0))
        if bottom:
            shot.paste(page.crop((0, page.height - 1, page.width, page.height)).resize((page.width, bottom)),
                       (0, top + page.height))
        os.makedirs(os.path.dirname(os.path.abspath(a.screenshot)), exist_ok=True)
        shot.save(a.screenshot, optimize=True)
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
