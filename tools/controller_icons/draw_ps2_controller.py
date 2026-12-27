#!/usr/bin/env python3
"""Draws ReTricky's own picture of the PS2 controller.

    python draw_ps2_controller.py <folder> <Edge or Chrome>

writes ps2/controller.png in the folder, such as assets/icons. The controller has
no logo or name on it. Its buttons are where kControllers in
game/main/controller_pictures.cpp says; draw_ps2_buttons.py draws them one by one.
"""
import sys

from picture_files import picture, save

SIZE = (1024, 504)  # As in kControllers.
SCALE = 1.5
MIRROR = f'matrix(-1 0 0 1 {SIZE[0]} 0)'

COLOURS = '''<defs>
<radialGradient id="disc" gradientUnits="userSpaceOnUse" cx="292" cy="196" r="300">
  <stop offset="0" stop-color="#3f403f"/><stop offset=".3" stop-color="#252626"/>
  <stop offset=".65" stop-color="#141515"/><stop offset="1" stop-color="#0c0c0c"/></radialGradient>
<linearGradient id="discEdge" gradientUnits="userSpaceOnUse" x1="60" y1="140" x2="330" y2="400">
  <stop offset="0" stop-color="#c4c4c4" stop-opacity=".9"/><stop offset=".3" stop-color="#6e6e6e" stop-opacity=".4"/>
  <stop offset=".55" stop-color="#b9b9b9" stop-opacity=".75"/><stop offset="1" stop-color="#5a5a5a" stop-opacity=".5"/></linearGradient>
<linearGradient id="lowEdge" gradientUnits="userSpaceOnUse" x1="80" y1="0" x2="300" y2="0">
  <stop offset="0" stop-color="#999" stop-opacity="0"/><stop offset=".55" stop-color="#999" stop-opacity=".55"/><stop offset="1" stop-color="#999" stop-opacity="0"/></linearGradient>
<linearGradient id="under" x1="0" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#1b1c1c"/><stop offset=".6" stop-color="#090909"/><stop offset="1" stop-color="#040404"/></linearGradient>
<linearGradient id="bar" x1="0" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#1c1c1c"/><stop offset=".3" stop-color="#3f3f3f"/><stop offset=".42" stop-color="#2a2a2a"/>
  <stop offset=".46" stop-color="#090909"/><stop offset="1" stop-color="#050505"/></linearGradient>
<radialGradient id="barShine"><stop offset="0" stop-color="#b4b4b4" stop-opacity=".6"/><stop offset="1" stop-color="#b4b4b4" stop-opacity="0"/></radialGradient>
<linearGradient id="plate" x1="0" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#191919"/><stop offset=".14" stop-color="#3a3a39"/>
  <stop offset=".6" stop-color="#454443"/><stop offset="1" stop-color="#4a3b3b"/></linearGradient>
<radialGradient id="plateShine"><stop offset="0" stop-color="#9a9a96" stop-opacity=".75"/><stop offset="1" stop-color="#9a9a96" stop-opacity="0"/></radialGradient>
<radialGradient id="redGlow"><stop offset="0" stop-color="#ff2222" stop-opacity=".85"/><stop offset=".3" stop-color="#c23434" stop-opacity=".5"/>
  <stop offset="1" stop-color="#a83c3c" stop-opacity="0"/></radialGradient>
<linearGradient id="tower" gradientUnits="userSpaceOnUse" x1="70" y1="0" x2="285" y2="0">
  <stop offset="0" stop-color="#050505"/><stop offset=".35" stop-color="#242525"/><stop offset=".72" stop-color="#151515"/>
  <stop offset=".88" stop-color="#3c3d3d"/><stop offset="1" stop-color="#181818"/></linearGradient>
<linearGradient id="l1" x1="0" y1="0" x2="1" y2=".25">
  <stop offset="0" stop-color="#5f6060"/><stop offset=".3" stop-color="#474848"/><stop offset=".75" stop-color="#1f2020"/><stop offset="1" stop-color="#101010"/></linearGradient>
<linearGradient id="l1Fade" x1="0" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#000" stop-opacity="0"/><stop offset=".55" stop-color="#000" stop-opacity=".1"/><stop offset="1" stop-color="#0c0c0c" stop-opacity=".85"/></linearGradient>
<linearGradient id="l2" x1="0" y1="0" x2="1" y2="0">
  <stop offset="0" stop-color="#1b1c1c"/><stop offset=".6" stop-color="#4b4c4c"/><stop offset="1" stop-color="#6d6e6e"/></linearGradient>
<linearGradient id="rear" x1="0" y1="0" x2="1" y2="1">
  <stop offset="0" stop-color="#3a3b3b"/><stop offset=".5" stop-color="#191919"/><stop offset="1" stop-color="#2b2b2b"/></linearGradient>
<linearGradient id="key" x1="0" y1="0" x2=".5" y2="1">
  <stop offset="0" stop-color="#5b5c5b"/><stop offset=".5" stop-color="#3f403f"/><stop offset="1" stop-color="#333433"/></linearGradient>
<linearGradient id="keyEdge" x1="0" y1="0" x2="1" y2="1">
  <stop offset="0" stop-color="#8a8b8a"/><stop offset=".45" stop-color="#3a3b3a"/><stop offset="1" stop-color="#a4a5a4"/></linearGradient>
<linearGradient id="button" x1=".2" y1="0" x2=".7" y2="1">
  <stop offset="0" stop-color="#3b3b39"/><stop offset="1" stop-color="#54534f"/></linearGradient>
<linearGradient id="buttonEdge" x1="1" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#0a0a0a"/><stop offset=".45" stop-color="#4a4a48"/><stop offset="1" stop-color="#f0f0ee"/></linearGradient>
<linearGradient id="hole" x1="0" y1="0" x2="1" y2="1">
  <stop offset="0" stop-color="#101010"/><stop offset=".6" stop-color="#4c4a49"/><stop offset="1" stop-color="#8a8685"/></linearGradient>
<radialGradient id="well" gradientUnits="userSpaceOnUse" cx="385" cy="340" r="150">
  <stop offset="0" stop-color="#4b4342"/><stop offset=".5" stop-color="#3b3231"/><stop offset=".8" stop-color="#2b2121"/><stop offset="1" stop-color="#171313"/></radialGradient>
<radialGradient id="wellRed" gradientUnits="userSpaceOnUse" cx="466" cy="392" r="85">
  <stop offset="0" stop-color="#b85a5a" stop-opacity=".7"/><stop offset="1" stop-color="#b85a5a" stop-opacity="0"/></radialGradient>
<linearGradient id="wellFade" gradientUnits="userSpaceOnUse" x1="296" y1="372" x2="338" y2="352">
  <stop offset="0" stop-color="#000"/><stop offset="1" stop-color="#fff"/></linearGradient>
<radialGradient id="ball" cx=".62" cy=".4" r=".72">
  <stop offset="0" stop-color="#554a49"/><stop offset=".3" stop-color="#332d2d"/><stop offset=".65" stop-color="#1b1919"/><stop offset="1" stop-color="#090909"/></radialGradient>
<radialGradient id="ballShine"><stop offset="0" stop-color="#a89a97" stop-opacity=".7"/><stop offset="1" stop-color="#c9b9b6" stop-opacity="0"/></radialGradient>
<filter id="thin" x="-10%" y="-10%" width="120%" height="120%"><feGaussianBlur stdDeviation=".8"/></filter>
<filter id="soft" x="-40%" y="-40%" width="180%" height="180%"><feGaussianBlur stdDeviation="2.2"/></filter>
<filter id="wide" x="-40%" y="-40%" width="180%" height="180%"><feGaussianBlur stdDeviation="8"/></filter>
</defs>'''

# ---- The left half; the right one is the same the other way round ----

DISC = ('M16 262C16 190 82 133 176 132C262 131 345 196 361 296C366 340 330 412 214 420'
        'C96 424 16 350 16 262Z')
UNDER = ('M146 26C112 62 92 88 78 108C42 156 16 196 14 250C12 300 34 330 54 372C74 424 120 456 184 456C230 456 262 438 280 410L330 300L240 80Z')
TOWER = ('M152 13C166 2 236 1 250 12C256 20 250 28 244 34L236 52C252 66 262 96 272 122C281 146 294 176 324 216'
         'L176 200L70 168C98 148 107 136 109 112L112 74L130 50Z')
L1 = 'M117 70H222C234 71 238 84 237 98L240 132C200 122 142 122 104 136C110 124 110 100 110 80C110 73 112 70 117 70Z'
REAR = 'M228 60C234 34 250 20 270 23C288 27 290 42 283 54C300 62 312 74 317 86L268 122C258 92 246 70 228 60Z'
WELL = (376, 391, 92, 86)  # Its middle, and how far it reaches to the side and down.
BALL = (366, 404, 65)


def tower():
    return (f'<path d="{REAR}" fill="url(#rear)"/>'
            '<path d="M232 56C238 36 252 25 270 26C284 29 286 40 280 52" fill="none" stroke="#8f9090" '
            'stroke-width="2" opacity=".6"/>'
            '<path d="M283 54C280 74 270 92 268 116" fill="none" stroke="#000" stroke-width="4" opacity=".6" filter="url(#soft)"/>'
            f'<path d="{TOWER}" fill="url(#tower)"/>'
            '<path d="M238 58C254 76 262 104 272 124" fill="none" stroke="#a9aaaa" stroke-width="3" opacity=".65" filter="url(#soft)"/>'

            # L2: two steps, with light on their ends.
            '<path d="M153 14C168 4 234 3 248 13C254 20 246 26 240 29C214 27 176 27 146 31Z" fill="url(#l2)"/>'
            '<path d="M160 11C180 5 232 5 246 13" fill="none" stroke="#a9aaaa" stroke-width="2" opacity=".55"/>'
            '<path d="M251 17C250 24 244 29 239 32" fill="none" stroke="#fff" stroke-width="3" stroke-linecap="round" opacity=".85" filter="url(#soft)"/>'
            '<path d="M142 35C176 31 212 31 239 34L230 50C196 46 160 47 131 51Z" fill="url(#l2)" opacity=".85"/>'
            '<path d="M237 38L229 51" fill="none" stroke="#fff" stroke-width="3" stroke-linecap="round" opacity=".8" filter="url(#soft)"/>'
            '<path d="M128 56C160 51 200 51 232 56L226 68H116Z" fill="#050505"/>'
            f'<path d="{L1}" fill="url(#l1)"/><path d="{L1}" fill="url(#l1Fade)"/>'
            '<path d="M111 112C111 98 110 90 111 80C112 73 114 71 119 71H220C230 72 235 80 236 94" fill="none" stroke="#d2d3d3" '
            'stroke-width="3" opacity=".6" filter="url(#thin)"/>')


def disc():
    return (f'<path d="{DISC}" fill="#000" opacity=".7" filter="url(#soft)" transform="translate(5 2)"/>'
            f'<path d="{DISC}" fill="url(#disc)"/>'
            '<path d="M17 268C17 190 88 135 176 134.500C262 134 343 200 359 296" fill="none" stroke="url(#discEdge)" stroke-width="4" filter="url(#thin)"/>'
            '<path d="M80 384C140 426 240 424 300 398" fill="none" stroke="url(#lowEdge)" stroke-width="3" filter="url(#thin)"/>')


def well():
    """What the stick stands in. The disc covers a part of it; `stick` draws it again
    on top, running into the disc."""
    x, y, across, down = WELL
    return (f'<ellipse cx="{x}" cy="{y}" rx="{across}" ry="{down}" fill="url(#well)"/>'
            f'<ellipse cx="{x}" cy="{y}" rx="{across - 1.5}" ry="{down - 1.5}" fill="none" stroke="#7d6f6d" '
            'stroke-width="2.5" opacity=".6"/>')


def stick():
    x, y, across, down = WELL
    ball_x, ball_y, ball = BALL
    return (f'<mask id="in"><rect width="1024" height="504" fill="url(#wellFade)"/></mask>'
            f'<ellipse cx="{x}" cy="{y}" rx="{across + 3}" ry="{down + 3}" fill="#000" opacity=".75" filter="url(#soft)" mask="url(#in)"/>'
            f'<g mask="url(#in)"><ellipse cx="{x}" cy="{y}" rx="{across}" ry="{down}" fill="url(#well)"/>'
            f'<ellipse cx="{x}" cy="{y}" rx="{across}" ry="{down}" fill="url(#wellRed)"/>'
            f'<ellipse cx="{x}" cy="{y}" rx="{across - 1.5}" ry="{down - 1.5}" fill="none" stroke="#a98f8d" stroke-width="2.5" opacity=".6"/></g>'
            f'<circle cx="{ball_x + 3}" cy="{ball_y + 4}" r="{ball + 2}" fill="#000" opacity=".7" filter="url(#wide)"/>'
            f'<ellipse cx="{ball_x}" cy="{ball_y}" rx="{ball}" ry="{ball - 2}" fill="url(#ball)"/>'
            f'<path d="M{ball_x - 56} {ball_y - 30}C{ball_x - 30} {ball_y - 76} {ball_x + 36} {ball_y - 74} {ball_x + 57} {ball_y - 26}'
            f'C{ball_x + 24} {ball_y - 54} {ball_x - 26} {ball_y - 54} {ball_x - 56} {ball_y - 30}Z" fill="#6a5b59" opacity=".45" filter="url(#soft)"/>'
            f'<ellipse cx="{ball_x + 22}" cy="{ball_y - 10}" rx="36" ry="27" fill="url(#ballShine)" opacity=".8" transform="rotate(35 {ball_x + 22} {ball_y - 10})"/>'
            f'<path d="M{ball_x - 62} {ball_y - 14}C{ball_x - 58} {ball_y - 38} {ball_x - 36} {ball_y - 60} {ball_x - 8} {ball_y - 64}" fill="none" '
            'stroke="#b9acaa" stroke-width="2.5" opacity=".55" filter="url(#soft)"/>')


# ---- Buttons ----

# Up on the D-pad, pointing at its middle, 0, 0.
ARROW = 'M-26 -78C-26 -82 -24 -84 -20 -84H20C24 -84 26 -82 26 -78V-46L3 -19Q0 -16 -3 -19L-26 -46Z'
INNER_ARROW = 'M-23.5 -77Q-23.5 -81.5 -19 -81.5H19Q23.5 -81.5 23.5 -77V-47L0 -19.500L-23.5 -47Z'


def dpad(x, y):
    result = ''
    for turn in (0, 90, 180, 270):
        result += (f'<g transform="translate({x + 2.5} {y + 3.5}) rotate({turn})"><path d="{ARROW}" fill="#000" opacity=".8" filter="url(#soft)"/></g>')
    # The gradients turn back, so that light always comes from above.
    for name, turn in (('Up', 0), ('Right', 90), ('Down', 180), ('Left', 270)):
        turned = f'gradientTransform="rotate({-turn} .5 .5)"'
        result += (f'<defs><linearGradient id="key{name}" href="#key" {turned}/>'
                   f'<linearGradient id="edge{name}" href="#keyEdge" {turned}/></defs>'
                   f'<g transform="translate({x} {y}) rotate({turn})"><path d="{ARROW}" fill="url(#key{name})"/>'
                   f'<path d="{INNER_ARROW}" fill="none" stroke="url(#edge{name})" stroke-width="2.5"/></g>')
    return result


MARKS = {
    'triangle': ('M0 -19L18 14H-18Z', '#67b98f'),
    'circle': ('M-19 0A19 19 0 1 1 19 0A19 19 0 1 1 -19 0Z', '#e5543c'),
    'cross': ('M-16 -16L16 16M16 -16L-16 16', '#7f9fe6'),
    'square': ('M-15 -15H15V15H-15Z', '#d3bcd8'),
}


def button(x, y, mark):
    shape, colour = MARKS[mark]
    return (f'<g transform="translate({x} {y})"><circle cx="2" cy="-2" r="36" fill="#000"/>'
            '<circle cx="-1" cy="1.5" r="34" fill="url(#buttonEdge)"/><circle cx=".5" cy="-.5" r="31.5" fill="url(#button)"/>'
            f'<path d="{shape}" transform="translate(1.5 1.5)" fill="none" stroke="#000" stroke-width="4" stroke-linejoin="round" stroke-linecap="round" opacity=".5"/>'
            f'<path d="{shape}" fill="none" stroke="{colour}" stroke-width="4" stroke-linejoin="round" stroke-linecap="round"/></g>')


def sunk(shape, light):
    """A key that lies in a hole of the plate."""
    return (f'<path d="{shape}" fill="url(#hole)"/><path d="{shape}" fill="none" stroke="#0d0d0d" stroke-width="2" opacity=".8"/>'
            f'<path d="{light}" fill="none" stroke="#d9d5d3" stroke-width="2" opacity=".75"/>')


# ---- The whole controller ----

def middle():
    return ('<path d="M288 82C276 84 268 96 268 112V160H756V112C756 96 748 84 736 82Z" fill="url(#bar)"/>'
            '<ellipse cx="512" cy="97" rx="190" ry="15" fill="url(#barShine)"/>'
            '<path d="M288 83.500H736" stroke="#777" stroke-width="2" opacity=".6"/>'
            '<path d="M274 146H750V300L690 394H334L274 300Z" fill="url(#plate)"/>'
            '<g clip-path="url(#onPlate)"><ellipse cx="560" cy="215" rx="215" ry="120" fill="url(#plateShine)"/>'
            '<ellipse cx="510" cy="384" rx="190" ry="150" fill="url(#redGlow)" opacity=".55"/>'
            '<ellipse cx="510" cy="384" rx="62" ry="42" fill="url(#redGlow)"/></g>'
            '<path d="M440 394H584" stroke="#d06a6a" stroke-width="2.5" opacity=".8"/>'
            + sunk('M387 249H437V279H387Z', 'M388 278H436V250')
            + sunk('M583 251L632 262Q636 264 632 267L583 278Z', 'M584 277L632 266')
            + sunk('M492 337H524C532 337 536 342 536 348C536 356 531 360 524 360H492Z', 'M493 337.500H524')
            + '<rect x="488" y="374" width="44" height="18" rx="6" fill="#ff1a1a" opacity=".6" filter="url(#soft)"/>'
            '<rect x="494" y="379" width="31" height="9" rx="1.5" fill="#ff1414"/>'
            '<rect x="497" y="380.5" width="25" height="3" rx="1.5" fill="#ff8a7a" opacity=".7"/>')


def both(drawing):
    return f'{drawing}<g transform="{MIRROR}">{drawing}</g>'


def controller():
    outline = f'<path d="{UNDER}"/><ellipse cx="{WELL[0]}" cy="{WELL[1]}" rx="{WELL[2]}" ry="{WELL[3]}"/>'
    parts = [
        f'<g transform="translate(4 9)" opacity=".6" filter="url(#wide)">{both(outline)}<path d="M280 90H744V394H280Z"/></g>',
        middle(),
        both(f'<path d="{UNDER}" fill="url(#under)"/>' + tower() + well() + disc() + stick()),
        dpad(187, 288),
        button(842, 220, 'triangle'), button(904, 294, 'circle'),
        button(820, 361, 'cross'), button(753, 294, 'square'),
    ]
    clip = '<defs><clipPath id="onPlate"><path d="M274 150H750V300L690 394H334L274 300Z"/></clipPath></defs>'
    return picture(round(SIZE[0] * SCALE), round(SIZE[1] * SCALE), COLOURS + clip + ''.join(parts), (0, 0) + SIZE)


if __name__ == '__main__':
    save(sys.argv[1], {'ps2/controller': controller()}, sys.argv[2])
