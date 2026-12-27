#!/usr/bin/env python3
"""Draws ReTricky's own pictures of the GameCube controller and its buttons.

    python draw_gamecube_pictures.py <folder> <Edge or Chrome>

for example

    python draw_gamecube_pictures.py assets/icons "C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe"

writes the buttons to gamecubeOG and the whole controller to gamecubeOG and
gamecubeALT. The controller has no logo. Its buttons are where kControllers in
game/main/controller_pictures.cpp says.
"""
import sys

from picture_files import letters, picture, save

SIZE = (944, 664)  # As in kControllers.
SCALE = 1.5
LONGEST_BUTTON_SIDE = 128
NARROW = 0.72

COLOURS = '''<defs>
<linearGradient id="shell" gradientUnits="userSpaceOnUse" x1="300" y1="0" x2="420" y2="600">
  <stop offset="0" stop-color="#5557ae"/><stop offset=".35" stop-color="#48489c"/>
  <stop offset="1" stop-color="#3c4092"/></linearGradient>
<linearGradient id="bridge" gradientUnits="userSpaceOnUse" x1="0" y1="0" x2="0" y2="320">
  <stop offset="0" stop-color="#34348c"/><stop offset=".12" stop-color="#4a4aa2"/>
  <stop offset=".5" stop-color="#464599"/><stop offset="1" stop-color="#3e3f8f"/></linearGradient>
<linearGradient id="grip" gradientUnits="userSpaceOnUse" x1="15" y1="0" x2="180" y2="0">
  <stop offset="0" stop-color="#5a74c4"/><stop offset=".18" stop-color="#4659ac"/>
  <stop offset=".6" stop-color="#3f4a9e"/><stop offset="1" stop-color="#343a86"/></linearGradient>
<linearGradient id="gripEnd" gradientUnits="userSpaceOnUse" x1="0" y1="380" x2="0" y2="640">
  <stop offset="0" stop-color="#23266a" stop-opacity=".55"/><stop offset=".35" stop-color="#23266a" stop-opacity="0"/>
  <stop offset=".8" stop-color="#6f8ad6" stop-opacity="0"/><stop offset="1" stop-color="#6f8ad6" stop-opacity=".5"/></linearGradient>
<linearGradient id="dish" x1=".62" y1="0" x2=".4" y2="1">
  <stop offset="0" stop-color="#8f9ade"/><stop offset=".25" stop-color="#6870c0"/>
  <stop offset=".6" stop-color="#47489c"/><stop offset="1" stop-color="#363885"/></linearGradient>
<linearGradient id="island" x1="0" y1="0" x2="1" y2="1">
  <stop offset="0" stop-color="#3a3a94"/><stop offset="1" stop-color="#5a62b8"/></linearGradient>
<linearGradient id="grey" x1="0" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#cfcfe4"/><stop offset=".5" stop-color="#b4b4d0"/>
  <stop offset="1" stop-color="#9a9bbe"/></linearGradient>
<linearGradient id="stickSide" x1="1" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#f2f2fa"/><stop offset=".45" stop-color="#b4b4d0"/>
  <stop offset="1" stop-color="#77779c"/></linearGradient>
<linearGradient id="ring" x1="0" y1="0" x2="1" y2="1">
  <stop offset="0" stop-color="#6c6c96"/><stop offset="1" stop-color="#e2e2f1"/></linearGradient>
<linearGradient id="ringBack" x1="0" y1="0" x2="1" y2="1">
  <stop offset="0" stop-color="#e0e0ef"/><stop offset="1" stop-color="#8080a8"/></linearGradient>
<linearGradient id="green" x1="0" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#0aa283"/><stop offset=".72" stop-color="#058a6e"/>
  <stop offset="1" stop-color="#067a63"/></linearGradient>
<linearGradient id="red" x1="0" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#c41d49"/><stop offset=".6" stop-color="#d42c56"/>
  <stop offset="1" stop-color="#e8557a"/></linearGradient>
<linearGradient id="yellowSide" x1=".7" y1="0" x2=".2" y2="1">
  <stop offset="0" stop-color="#ffd84a"/><stop offset=".45" stop-color="#efa81a"/>
  <stop offset="1" stop-color="#a8651a"/></linearGradient>
<linearGradient id="yellowTop" x1=".8" y1="0" x2=".2" y2="1">
  <stop offset="0" stop-color="#ffe773"/><stop offset=".5" stop-color="#ffd23c"/>
  <stop offset="1" stop-color="#f2b425"/></linearGradient>
<linearGradient id="pad" x1="0" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#b3b9dc"/><stop offset="1" stop-color="#8f96c2"/></linearGradient>
<linearGradient id="shoulder" x1="0" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#b9bbdf"/><stop offset="1" stop-color="#8789bb"/></linearGradient>
<linearGradient id="z" x1="0" y1="0" x2=".3" y2="1">
  <stop offset="0" stop-color="#5a6bd0"/><stop offset=".4" stop-color="#3a44ac"/>
  <stop offset="1" stop-color="#262c80"/></linearGradient>
<radialGradient id="shine"><stop offset="0" stop-color="#fff" stop-opacity=".9"/>
  <stop offset="1" stop-color="#fff" stop-opacity="0"/></radialGradient>
<filter id="soft" x="-40%" y="-40%" width="180%" height="180%"><feGaussianBlur stdDeviation="3"/></filter>
<filter id="wide" x="-40%" y="-40%" width="180%" height="180%"><feGaussianBlur stdDeviation="9"/></filter>
</defs>'''


def shadow(shape, right=3, down=5, strength=0.55):
    return (f'<g transform="translate({right} {down})" opacity="{strength}" filter="url(#soft)" '
            f'fill="#0b0b22">{shape}</g>')


def eight_sided(x, y, radius, fill):
    """The hole that a stick moves in."""
    near = radius * 0.7071
    corners = [(0, -radius), (near, -near), (radius, 0), (near, near),
               (0, radius), (-near, near), (-radius, 0), (-near, -near)]
    points = ' '.join(f'{x + right:.1f},{y + down:.1f}' for right, down in corners)
    return f'<polygon points="{points}" fill="{fill}" stroke="{fill}" stroke-width="6" stroke-linejoin="round"/>'


# ---- The buttons, each around 0, 0 and in the size it has on the controller ----

INK = '#50506c'


def a_button():
    return (shadow('<circle r="56"/>') + '<circle r="56" fill="url(#green)"/>'
            '<path d="M-52.5 19A56 56 0 0 0 52.5 19Q0 33 -52.5 19Z" fill="#5fc0a4" opacity=".55"/>'
            '<circle r="54" fill="none" stroke="#7fe0c6" stroke-width="3" opacity=".45"/>'
            '<path d="M-38 -34A51 51 0 0 1 38 -34" fill="none" stroke="#a5f0dc" stroke-width="5" '
            'stroke-linecap="round" opacity=".5"/>'
            f'<g fill="#07463c">{letters(0, 2, 54, "A", NARROW)}</g>')


def b_button():
    return (shadow('<circle r="35"/>') + '<circle r="35" fill="url(#red)"/>'
            '<circle r="33.5" fill="none" stroke="#ff9db4" stroke-width="2.5" opacity=".5"/>'
            '<path d="M-22 -22A31 31 0 0 1 22 -22" fill="none" stroke="#ffc3d0" stroke-width="4" '
            'stroke-linecap="round" opacity=".55"/>'
            f'<g fill="#5f0a22">{letters(0, 1, 42, "B", NARROW)}</g>')


# X and Y are the same bean, Y lying down and X upright.
BEAN = ('M-51 13C-51 -14 -20 -34 14 -34C38 -34 51 -24 51 -9C51 6 41 14 26 13'
        'C10 12 0 15 -10 25C-18 33 -28 35 -36 34C-46 32 -51 24 -51 13Z')


def bean(letter, x, y, turn):
    shape = f'<path d="{BEAN}" transform="{turn}"/>'
    return (shadow(shape) + f'<path d="{BEAN}" transform="{turn}" fill="url(#grey)"/>'
            f'<path d="{BEAN}" transform="{turn} scale(.95 .93)" fill="none" stroke="#f3f3fb" '
            'stroke-width="3.5" opacity=".75"/>'
            f'<g fill="{INK}">{letters(x, y, 42, letter, NARROW)}</g>')


def y_button():
    return bean('Y', 2, -5, '')


def x_button():
    return bean('X', 6, 0, 'rotate(86)')


def start_button():
    return (shadow('<circle r="22"/>', 2, 4) + '<circle r="22" fill="url(#grey)"/>'
            '<circle r="20.5" fill="none" stroke="#f3f3fb" stroke-width="2.5" opacity=".7"/>')


def left_stick():
    rings = ''.join(
        f'<circle r="{radius}" fill="none" stroke="url(#ring)" stroke-width="6"/>'
        f'<circle r="{radius - 5}" fill="none" stroke="url(#ringBack)" stroke-width="5"/>'
        for radius in (43, 31, 19))
    return (shadow('<circle r="64"/>', 3, 6) + '<circle r="64" fill="url(#stickSide)"/>'
            '<circle r="62.5" fill="none" stroke="#fff" stroke-width="2.5" opacity=".4"/>'
            f'<g transform="translate(-1 4)"><circle r="49" fill="#b9b9d4"/>{rings}'
            '<circle r="9" fill="url(#stickSide)"/></g>')


def c_stick():
    return (shadow('<circle r="67"/>', 3, 6) + '<circle r="67" fill="url(#yellowSide)"/>'
            '<circle r="65.5" fill="none" stroke="#fff0a8" stroke-width="2.5" opacity=".45"/>'
            '<ellipse cx="17" cy="-49" rx="24" ry="11" fill="url(#shine)" transform="rotate(14 17 -49)"/>'
            '<circle cx="2" cy="7" r="44" fill="#8a4f10" opacity=".35" filter="url(#soft)"/>'
            '<circle cx="3" cy="3" r="42" fill="url(#yellowTop)"/>'
            '<circle cx="3" cy="3" r="40.5" fill="none" stroke="#fff3ae" stroke-width="2.5" opacity=".6"/>'
            f'<g fill="#a86a12">{letters(3, 5, 46, "C", NARROW)}</g>')


ARM = 20  # Half as wide as an arm of the D-pad.
REACH = 61
CROSS = (f'M{-ARM} {-REACH + 5}Q{-ARM} {-REACH} {-ARM + 5} {-REACH}H{ARM - 5}Q{ARM} {-REACH} {ARM} {-REACH + 5}'
         f'V{-ARM}H{REACH - 5}Q{REACH} {-ARM} {REACH} {-ARM + 5}V{ARM - 5}Q{REACH} {ARM} {REACH - 5} {ARM}'
         f'H{ARM}V{REACH - 5}Q{ARM} {REACH} {ARM - 5} {REACH}H{-ARM + 5}Q{-ARM} {REACH} {-ARM} {REACH - 5}'
         f'V{ARM}H{-REACH + 5}Q{-REACH} {ARM} {-REACH} {ARM - 5}V{-ARM + 5}Q{-REACH} {-ARM} {-REACH + 5} {-ARM}H{-ARM}Z')
TURNS = {'up': 0, 'right': 90, 'down': 180, 'left': 270}


def dpad(pressed=None):
    """The D-pad, with one arm light if it is `pressed`."""
    lit = ''
    if pressed:
        lit = (f'<path transform="rotate({TURNS[pressed]})" fill="#d9def5" '
               f'd="M{-ARM} {-ARM}V{-REACH + 5}Q{-ARM} {-REACH} {-ARM + 5} {-REACH}H{ARM - 5}'
               f'Q{ARM} {-REACH} {ARM} {-REACH + 5}V{-ARM}Z"/>')
    arrows = ''.join(
        f'<path transform="rotate({turn})" d="M0 -51 11 -31H-11Z" '
        f'fill="{"#8f94c0" if pressed and pressed != way else "#7076a8"}"/>'
        for way, turn in TURNS.items())
    return (shadow(f'<path d="{CROSS}"/>', 3, 5, 0.7) + f'<path d="{CROSS}" fill="url(#pad)"/>{lit}'
            f'<path d="{CROSS}" transform="scale(.965)" fill="none" stroke="#e8eafa" stroke-width="2.5" opacity=".7"/>'
            f'{arrows}<circle r="11" fill="#7f84b2"/><circle cy="1.5" r="8.5" fill="#989dc6"/>')


# The part of L that can be seen over the edge of the controller. R is the same
# the other way round.
SHOULDER = 'M-78 47C-74 8 -34 -28 14 -34C40 -37 64 -33 82 -22Q20 -2 -78 47Z'


def shoulder(letter, size=36, right=-22, down=-8):
    side = 1 if letter == 'L' else -1
    return (shadow(f'<path d="{SHOULDER}" transform="scale({side} 1)"/>', 2, 4)
            + f'<g transform="scale({side} 1)"><path d="{SHOULDER}" fill="url(#shoulder)"/>'
            '<path d="M-73 38C-67 6 -30 -23 15 -29C38 -32 58 -29 73 -23" fill="none" stroke="#e4e5f7" '
            'stroke-width="4" opacity=".75" stroke-linecap="round"/></g>'
            f'<g fill="#4d4f7e">{letters(right * side, down, size, letter, NARROW)}</g>')


Z_SHAPE = 'M-85 -34C-60 -40 -10 -28 30 -6C58 9 80 26 86 38C88 44 82 46 76 43C30 20 -40 -6 -82 -24C-89 -27 -90 -32 -85 -34Z'


def z_button():
    return (shadow(f'<path d="{Z_SHAPE}"/>', 2, 5) + f'<path d="{Z_SHAPE}" fill="url(#z)"/>'
            '<path d="M-74 -31C-44 -32 -2 -18 34 2C52 12 66 22 74 31" fill="none" stroke="#a9b6f5" '
            'stroke-width="4.5" stroke-linecap="round" opacity=".7"/>')


# ---- The controller ----

GRIP = 'M18 270C12 370 8 470 14 545C20 612 46 640 82 640C124 638 141 596 150 540C158 494 168 462 190 436L240 330Z'
# The left half of the shell in front of the grips: round the stick, then the D-pad.
LOBE = ('M95 104C126 92 162 92 196 98C268 110 330 168 350 246C358 284 350 316 366 340C392 368 433 412 433 466'
        'C433 528 384 574 322 574C268 574 232 546 214 508C202 482 198 462 176 446C80 408 20 352 18 262'
        'C18 190 50 128 95 104Z')
BRIDGE = ('M88 112C190 50 330 3 470 3C610 3 750 50 854 112L760 330L574 332C566 312 520 308 470 308'
          'C420 308 376 312 368 332L180 330Z')
MIRROR = f'matrix(-1 0 0 1 {SIZE[0] - 3} 0)'


def at(x, y, drawing, turn=0):
    return f'<g transform="translate({x} {y}) rotate({turn})">{drawing}</g>'


def half():
    return (f'<path d="{GRIP}" fill="url(#grip)"/><path d="{GRIP}" fill="url(#gripEnd)"/>'
            '<path d="M22 420C17 500 20 560 34 598" fill="none" stroke="#9db2ee" stroke-width="5" '
            'stroke-linecap="round" opacity=".45" filter="url(#soft)"/>')


def lobe():
    # The light along the edge is blurred and kept inside.
    return (f'<path d="{LOBE}" fill="#14144a" opacity=".55" filter="url(#wide)" transform="translate(5 8)"/>'
            f'<path d="{LOBE}" fill="url(#shell)"/><g clip-path="url(#inLobe)">'
            '<path d="M20 330C60 410 150 430 190 446C214 470 214 560 322 572C390 566 430 520 433 466" '
            'fill="none" stroke="#24246c" stroke-width="20" opacity=".6" filter="url(#wide)"/>'
            '<path d="M95 106C126 95 162 95 196 101C268 113 327 170 347 248C355 286 347 318 363 342C389 370 430 414 430 466" '
            'fill="none" stroke="#9ea6e8" stroke-width="7" opacity=".85" filter="url(#soft)"/></g>'
            '<path d="M190 100C262 112 326 168 347 246C355 284 347 316 363 340C389 370 429 412 430 462" '
            'fill="none" stroke="#c3c9f6" stroke-width="2.5" opacity=".6"/>')


def controller():
    left_dish = ('<circle cx="180" cy="270" r="112" fill="url(#dish)"/>'
                 '<circle cx="180" cy="270" r="110" fill="none" stroke="#8d95dc" stroke-width="3" opacity=".25"/>')

    right_island = '<circle cx="758" cy="266" r="106" fill="url(#island)" opacity=".8"/>'
    parts = [
        '<g transform="translate(6 9)" fill="#000" opacity=".5" filter="url(#wide)">'
        f'<path d="{GRIP}{LOBE}"/><path d="{GRIP}{LOBE}" transform="{MIRROR}"/><path d="{BRIDGE}"/></g>',
        at(171, 60, shoulder('L')), at(771, 60, shoulder('R')),
        at(790, 78, z_button()),
        '<ellipse cx="470" cy="8" rx="52" ry="7" fill="#20205e"/>',
        half(), f'<g transform="{MIRROR}">{half()}</g>',
        f'<path d="{BRIDGE}" fill="url(#bridge)"/>',
        '<path d="M150 92C240 45 350 17 470 17C590 17 700 45 790 92" fill="none" stroke="#a8aeea" '
        'stroke-width="8" opacity=".7" filter="url(#soft)"/>',
        '<path d="M376 318C390 306 430 303 470 303C510 303 552 306 566 318" fill="none" stroke="#23236a" '
        'stroke-width="9" opacity=".7" filter="url(#soft)"/>',
        lobe(), f'<g transform="{MIRROR}">{lobe()}</g>',
        left_dish, right_island,
        eight_sided(180, 270, 75, '#0f0f1e'), at(180, 277, left_stick()),
        '<circle cx="319" cy="467" r="77" fill="#373788"/>'
        '<path d="M246 442A77 77 0 0 1 392 442" fill="none" stroke="#22225f" stroke-width="5" opacity=".7"/>'
        '<path d="M254 508A77 77 0 0 0 384 508" fill="none" stroke="#7d85d2" stroke-width="3" opacity=".6"/>',
        at(319, 467, dpad()),
        eight_sided(626, 467, 76, '#16100c'), at(626, 465, c_stick()),
        at(762, 266, a_button()), at(655, 319, b_button()),
        at(736, 166, y_button()), at(867, 242, x_button()),
        f'<g fill="#1f1f58">{letters(470, 212, 23, "START/PAUSE", 0.68, spacing=6)}</g>',
        at(472, 258, start_button()),
    ]
    clip = f'<defs><clipPath id="inLobe"><path d="{LOBE}"/></clipPath></defs>'
    return picture(round(SIZE[0] * SCALE), round(SIZE[1] * SCALE), COLOURS + clip + ''.join(parts),
                   (0, 0) + SIZE)


# ---- All of them ----

def button(left, top, right, bottom, drawing):
    """A button by itself, with this much of the space around its middle."""
    width, height = right - left, bottom - top
    scale = LONGEST_BUTTON_SIDE / max(width, height)
    return picture(round(width * scale), round(height * scale), COLOURS + drawing,
                   (left, top, width, height))


BUTTONS = {
    'a': button(-58, -58, 62, 66, a_button()),
    'b': button(-37, -37, 41, 44, b_button()),
    'x': button(-37, -53, 43, 60, x_button()),
    'y': button(-53, -36, 58, 44, y_button()),
    'start': button(-24, -24, 27, 30, start_button()),
    'left_stick': button(-66, -66, 71, 74, left_stick()),
    'c_stick': button(-69, -69, 74, 77, c_stick()),
    'left_trigger': button(-80, -38, 87, 54, shoulder('L', 50, -12, -7)),
    'right_trigger': button(-84, -38, 83, 54, shoulder('R', 50, -12, -7)),
    'right_shoulder': button(-92, -40, 92, 54, z_button()),
    'dpad': button(-63, -63, 69, 70, dpad()),
    **{f'dpad_{way}': button(-63, -63, 69, 70, dpad(way)) for way in TURNS},
}

if __name__ == '__main__':
    pictures = {f'gamecubeOG/{name}': drawing for name, drawing in BUTTONS.items()}
    pictures['gamecubeOG/controller'] = pictures['gamecubeALT/controller'] = controller()
    save(sys.argv[1], pictures, sys.argv[2])
