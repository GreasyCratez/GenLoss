"""bent_spec.py - GenLoss's BENT page: what goes on the black board (drawn by tools/bent_board.py).

The board is the tape deck's transport: the capstan motor M1 and its servo U1, the record/play head, the VCR
head-switch chip U3 on its NTSC crystal Y1, and the cassette hidden in the copper. The bends:
  CAPSTAN   a pot hot-glued in series with the motor        -> pitch pot: true varispeed, +-1 octave, rubbery
  PINCH     two brass body contacts by the tape path         -> a finger on the tape: drags that sag and darken
  AZIMUTH   the head's azimuth screw, cranked                -> L/R skew, dull highs, comb in mono
  DEMAG     a demagnetiser coil on an alligator lead         -> hum swells, highs erased
  WHACK     a circle round the motor: hit it here            -> shocks: wow/flutter scramble, drop-outs, thump
  HEAD SW   a bodge wire off the head-switch chip            -> 59.94 Hz buzz, tracking bursts, micro drop-outs
  BATT      three batteries taped above the switch (9V / 6V / 3V) -> a starved motor: sag, stalls at 3V
  BEND      the toggle that switches all of it in (down = the stock machine)
"""

import math

from PIL import Image, ImageDraw

import bent_board as bb

M1 = (232, 262)       # capstan motor
POT = (96, 236)       # the CAPSTAN pot
U1 = (520, 300)       # motor servo
HEAD = (812, 236)     # record / play head
AZ = (900, 236)       # azimuth screw
L1 = (1062, 226)      # demag coil
U3 = (482, 404)       # head-switch chip
Y1 = (600, 410)       # NTSC crystal


def toroid(d, x, y, r=22):
    """A wound ferrite toroid: the demag coil."""
    d.ellipse([bb.P(x - r), bb.P(y - r), bb.P(x + r), bb.P(y + r)], fill=(60, 58, 64), outline=(20, 20, 24), width=bb.PW(1))
    d.ellipse([bb.P(x - r * 0.42), bb.P(y - r * 0.42), bb.P(x + r * 0.42), bb.P(y + r * 0.42)], fill=(14, 14, 16))
    for k in range(22):
        a = math.radians(k * 360 / 22)
        c, s = math.cos(a), math.sin(a)
        d.line(bb.pts([(x + c * r * 0.4, y + s * r * 0.4), (x + c * (r + 1.5), y + s * (r + 1.5))]), fill=(196, 112, 52),
               width=bb.PW(2.2))
    d.arc([bb.P(x - r + 3), bb.P(y - r + 3), bb.P(x + r - 3), bb.P(y + r - 3)], 200, 280, fill=(236, 160, 96), width=bb.PW(1.5))
    for k in (-1, 1):
        bb.leads(d, (x + k * 8, y + r), (x + k * 8, y + r + 12), 2.2)
        bb.solder_joint(d, x + k * 8, y + r + 12, 4)


def parts(d, lyr):
    # M1: the capstan motor, its servo and the CAPSTAN pot hot-glued in series
    bb.motor(d, M1[0], M1[1], 40, "")
    bb.silk_text(d, (M1[0] - 84, M1[1] - 78), "M1  6V DC", 13)
    bb.pot(d, POT[0], POT[1], 24, "CAPSTAN")
    bb.dip(d, U1[0], U1[1], 16, 150, 52, ["MS-6V", "MOTOR SERVO"], print_size=14)
    bb.silk_text(d, (U1[0] - 92, U1[1] + 40), "U1", 14)
    bb.electrolytic(d, 368, 352, 14, "C3 47u")
    bb.resistor(d, 330, 400, 196)
    bb.silk_text(d, (352, 172), "R4", 13)
    # PINCH: two brass body contacts by the tape path
    bb.body_contact(d, 450, 210)
    bb.body_contact(d, 514, 210)
    # the head, tilted (the azimuth bend), and its azimuth screw
    tmp = Image.new("RGBA", (bb.P(110), bb.P(90)), (0, 0, 0, 0))
    bb.tape_head(ImageDraw.Draw(tmp), 55, 40, 74, 42)
    bb.rotated_paste(lyr, tmp, HEAD, -11)
    bb.silk_text(d, (HEAD[0] - 78, HEAD[1] - 44), "HD1  R/P", 13)
    bb.trimpot(d, AZ[0], AZ[1], 26, 70)
    bb.silk_text(d, (AZ[0] - 10, AZ[1] + 20), "AZ", 13)
    bb.film_box(d, 700, 216, 44, 20, "100n")
    # DEMAG: the coil on its lead
    toroid(d, L1[0], L1[1])
    bb.silk_text(d, (L1[0] - 12, L1[1] + 44), "L1", 13)
    # HEAD SW: the VCR head-switch chip on its NTSC crystal
    bb.dip(d, U3[0], U3[1], 14, 120, 40, ["HEAD SW", "59.94Hz"], print_size=13)
    bb.silk_text(d, (U3[0] - 92, U3[1] - 4), "U3", 14)
    bb.crystal(d, Y1[0], Y1[1], "3.579")
    bb.silk_text(d, (Y1[0] - 10, Y1[1] - 32), "Y1", 13)
    bb.ceramic(d, Y1[0] + 50, Y1[1] - 6, 9, "22p")


def on_tape(d, lyr):
    _ = lyr
    # BATT: three cells taped above the switch, each a little flatter than the last
    f = bb.sys_font("ariblk.ttf", 13)
    for k, (x, label, charge) in enumerate(((717, "9V", 1.0), (801, "6V", 0.55), (885, "3V", 0.18))):
        x0, x1, y0, y1 = x - 28, x + 22, 434, 458
        d.rounded_rectangle([bb.P(x0), bb.P(y0), bb.P(x1), bb.P(y1)], radius=bb.P(5), fill=(28, 28, 30),
                            outline=(90, 90, 94), width=bb.PW(1))
        d.rectangle([bb.P(x1), bb.P(y0 + 7), bb.P(x1 + 5), bb.P(y1 - 7)], fill=(196, 196, 192))
        d.rectangle([bb.P(x0 + 1), bb.P(y0 + 1), bb.P(x0 + 9), bb.P(y1 - 1)], fill=bb.RED)
        col = (90, 200, 90) if charge > 0.7 else ((230, 190, 50) if charge > 0.3 else (226, 60, 50))
        d.rectangle([bb.P(x0 + 12), bb.P(y1 - 5), bb.P(x0 + 12 + (x1 - x0 - 16) * charge), bb.P(y1 - 3)], fill=col)
        d.text((bb.P(x0 + 30), bb.P(y0 + 10)), label, font=f, fill=(238, 236, 230), anchor="mm")
        _ = k


PRODUCT = "GenLoss"
TABS = ["PEDAL", "HIDDEN", "DIPS", "MIDI", "BENT"]
ACTIVE = 4
DEMO = {"Capstan": (0.37, "-3.8 st"), "Pinch": (0.45, "45 %"), "Azimuth": (0.3, "30 %"), "Demag": (0.0, "Off"),
        "Whack": (0.25, "25 %"), "Head Sw": (0.6, "60 %"), "Batt": (1, ""), "Bend": (1, "")}

SPEC = dict(
    mask="black",
    title="GENLOSS",
    rev="REV GC-4",
    mascot=("cassette", 1022, 300, 0.58),
    seed=4,
    top=[
        dict(kind="knob", param="Capstan", name="Capstan", to=(POT[0], 202), pad_dx=POT[0] - 23),
        dict(kind="knob", param="Pinch", name="Pinch", to=(450, 196), pad_dx=450 - 343),
        dict(kind="knob", param="Azimuth", name="Azimuth", to=(AZ[0], 222), pad_dx=AZ[0] - 663),
        dict(kind="knob", param="Demag", name="Demag", to=(L1[0], 202), pad_dx=L1[0] - 983),
    ],
    bottom=[
        dict(kind="knob", param="Whack", name="Whack", to=(M1[0], 304), pad_dx=M1[0] - 23),
        dict(kind="knob", param="Head Sw", name="Head Sw", to=(U3[0], 436), pad_dx=U3[0] - 343),
        dict(kind="seg", param="Batt", name="Batt", options=["9V", "6V", "3V"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(M1[0] + 40, M1[1]), (330, 262), (360, 292), (430, 292)],                     # M1 <-> servo
        [(M1[0] + 34, M1[1] + 20), (300, 300), (330, 330), (354, 352)],                 # supply cap
        [(610, 288), (680, 288), (700, 268), (HEAD[0] - 44, 268)],                      # servo -> head amp
        [(610, 304), (690, 304), (712, 282), (HEAD[0] - 40, 282)],
        [(542, 410), (Y1[0] - 30, 410)],                                                # U3 <-> Y1
        [(470, 338), (470, 362), (452, 380), (452, 384)],                                # servo -> head-switch chip
        [(HEAD[0] + 14, 262), (HEAD[0] + 14, 290), (HEAD[0] + 60, 290), (AZ[0] - 8, 250)],   # head -> azimuth screw
    ],
    parts=parts,
    tape=[(801, 446, 262, 42, 0.8, 41)],
    on_tape=on_tape,
    wires=[
        ((POT[0] + 10, POT[1] + 38), (130, 330), (180, 330), (M1[0] - 26, M1[1] + 28), (240, 200, 40)),   # pot in series with M1
        ((462, 210), (470, 240), (440, 300), (U1[0] - 76, U1[1] + 8), (236, 236, 236)),                   # pinch contact -> servo
        ((514, 222), (530, 250), (600, 230), (HEAD[0] - 36, HEAD[1] - 6), (236, 236, 236)),               # pinch contact -> head
        ((U3[0] + 60, U3[1] - 10), (590, 330), (650, 262), (HEAD[0] - 20, HEAD[1] + 26), (60, 160, 236)),  # head-switch tap
    ],
    leads=[((L1[0] - 22, L1[1] + 4), (HEAD[0] + 30, HEAD[1] - 10), 180, 0, (220, 40, 40), 50)],
    glue=[(POT[0], POT[1] + 4, 30, 24)],
    kapton=[(560, 222, 40, 16, -12, 23)],
    sticker=(1206, 318),
    notes=[
        (122, 146, "pitch pot", 20, -3),
        (526, 152, "pinch it", 20, 3),
        (914, 182, "tilt the head", 19, -2),
        (1100, 160, "wave the", 19, 4),
        (1112, 182, "wand", 19, 4),
        (80, 400, "hit it", 22, -6),
        (360, 448, "tracking...", 19, -3),
        (660, 400, "dying motor", 19, -4, bb.PAINT_RED),
        (1120, 448, "flip it", 20, -5),
    ],
    arrows=[[(120, 398), (150, 370), (190, 310)]],
    circles=[(M1[0], M1[1] + 10, 68, 66)],
    skulls=[(1222, 172, 10)],
    stars=[(40, 186), (1244, 446)],
    tag=(980, 430),
    legend=(604, 330),
)
