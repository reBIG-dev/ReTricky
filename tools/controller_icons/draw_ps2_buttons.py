#!/usr/bin/env python3
"""Draws ReTricky's own pictures of the PS2 controller's buttons.

    python draw_ps2_buttons.py <folder>

writes one SVG file for each button and make_pngs.html. That page, opened in a
browser, turns them into PNG files whose longest side is 128 pixels and shows
them as text, ready for save_pngs in this file:

    msedge --headless --virtual-time-budget=20000 --dump-dom make_pngs.html > pngs.txt
    python draw_ps2_buttons.py <folder> pngs.txt
"""
import base64
import json
import pathlib
import re
import sys

OUT = pathlib.Path(sys.argv[1])
OUT.mkdir(parents=True, exist_ok=True)
LONGEST_SIDE = 128
pictures = {}

# The outlines of the letters, 100 units high, and how wide each one is.
# From Liberation Sans Bold (SIL Open Font License).
GLYPHS = {
    'L': (61.1, 'M6.7 0V-68.8H21.1V-11.1H58V0Z'),
    'R': (72.2, 'M54 0 38 -26.1H21.1V0H6.7V-68.8H41.1Q53.4 -68.8 60.1 -63.5Q66.7 -58.2 66.7 -48.3Q66.7 -41.1 62.6 -35.8Q58.5 -30.6 51.6 -28.9L70.2 0ZM52.2 -47.7Q52.2 -57.6 39.6 -57.6H21.1V-37.3H39.9Q46 -37.3 49.1 -40Q52.2 -42.8 52.2 -47.7Z'),
    '1': (55.6, 'M6.3 0V-10.2H23.3V-57.1L6.8 -46.8V-57.6L24.1 -68.8H37.1V-10.2H52.8V0Z'),
    '2': (55.6, 'M3.5 0V-9.5Q6.2 -15.4 11.1 -21Q16.1 -26.7 23.6 -32.8Q30.8 -38.6 33.7 -42.4Q36.6 -46.2 36.6 -49.9Q36.6 -58.9 27.6 -58.9Q23.2 -58.9 20.9 -56.5Q18.6 -54.2 17.9 -49.4L4.1 -50.2Q5.2 -59.8 11.2 -64.8Q17.2 -69.8 27.5 -69.8Q38.6 -69.8 44.6 -64.7Q50.5 -59.7 50.5 -50.5Q50.5 -45.7 48.6 -41.7Q46.7 -37.8 43.8 -34.5Q40.8 -31.2 37.1 -28.4Q33.5 -25.5 30.1 -22.8Q26.7 -20 23.9 -17.2Q21 -14.5 19.7 -11.3H51.6V0Z'),
    '3': (55.6, 'M52 -19.1Q52 -9.4 45.7 -4.2Q39.3 1.1 27.6 1.1Q16.5 1.1 10 -4Q3.4 -9.1 2.3 -18.7L16.3 -19.9Q17.6 -10 27.5 -10Q32.5 -10 35.2 -12.5Q37.9 -14.9 37.9 -19.9Q37.9 -24.5 34.6 -27Q31.3 -29.4 24.8 -29.4H20V-40.5H24.5Q30.4 -40.5 33.3 -42.9Q36.3 -45.3 36.3 -49.8Q36.3 -54.1 34 -56.5Q31.6 -58.9 27.1 -58.9Q22.8 -58.9 20.2 -56.5Q17.6 -54.2 17.2 -49.9L3.5 -50.9Q4.5 -59.8 10.8 -64.8Q17.1 -69.8 27.3 -69.8Q38.1 -69.8 44.2 -65Q50.2 -60.1 50.2 -51.5Q50.2 -45.1 46.5 -40.9Q42.7 -36.8 35.5 -35.4V-35.2Q43.5 -34.3 47.7 -30Q52 -25.7 52 -19.1Z'),
}

def save(name, w, h, body, defs=''):
    scale = LONGEST_SIDE / max(w, h)
    svg = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{round(w * scale)}" height="{round(h * scale)}" '
           f'viewBox="0 0 {w} {h}" preserveAspectRatio="none">\n<defs>{defs}</defs>\n{body}\n</svg>\n')
    OUT.joinpath(name + '.svg').write_text(svg, encoding='utf-8')
    pictures[name] = svg

# Round, glossy teal face buttons.
FACE_DEFS = '''
<linearGradient id="rim" x1="0" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#1c6f66"/><stop offset=".3" stop-color="#0d4a42"/>
  <stop offset=".7" stop-color="#062a25"/><stop offset="1" stop-color="#020807"/></linearGradient>
<linearGradient id="dome" x1="0" y1=".45" x2="1" y2=".5">
  <stop offset="0" stop-color="#3f7f72"/><stop offset=".3" stop-color="#3b6f65"/>
  <stop offset=".52" stop-color="#1b594f"/><stop offset="1" stop-color="#04463c"/></linearGradient>
<radialGradient id="shine" cx=".5" cy=".5" r=".5">
  <stop offset="0" stop-color="#a39c98" stop-opacity=".85"/><stop offset=".55" stop-color="#8b8c86" stop-opacity=".42"/>
  <stop offset="1" stop-color="#7a8c84" stop-opacity="0"/></radialGradient>
<linearGradient id="top" x1="0" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#1f9182" stop-opacity=".85"/><stop offset=".45" stop-color="#1f9182" stop-opacity=".28"/><stop offset="1" stop-color="#1f9182" stop-opacity="0"/></linearGradient>
<linearGradient id="low" x1="0" y1="0" x2="0" y2="1">
  <stop offset=".72" stop-color="#021512" stop-opacity="0"/><stop offset="1" stop-color="#021512" stop-opacity=".8"/></linearGradient>
<clipPath id="in"><circle cx="50" cy="48.5" r="44.5"/></clipPath>
<filter id="soft" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="1.3"/></filter>'''
def face(name, mark, light, dark):
    save(name, 100, 100, f'''
<circle cx="50" cy="50" r="49.5" fill="url(#rim)"/>
<g clip-path="url(#in)">
<circle cx="50" cy="48.5" r="44.5" fill="url(#dome)"/>
<ellipse cx="22" cy="60" rx="25" ry="42" fill="url(#shine)" transform="rotate(-22 22 60)"/>
<rect x="0" y="4" width="100" height="34" fill="url(#top)"/>
<rect x="0" y="4" width="100" height="89" fill="url(#low)"/>
</g>
<g fill="none" stroke="#01201b" stroke-opacity=".65" stroke-width="6.8" stroke-linejoin="miter" transform="translate(1.2 1.6)" filter="url(#soft)">{mark}</g>
<g fill="none" stroke="url(#ink)" stroke-width="5.8" stroke-linejoin="miter">{mark}</g>''',
    FACE_DEFS + f'<linearGradient id="ink" gradientUnits="userSpaceOnUse" x1="20" y1="15" x2="80" y2="85"><stop offset="0" stop-color="{light}"/><stop offset="1" stop-color="{dark}"/></linearGradient>')
face('circle', '<circle cx="50" cy="48.5" r="33.5"/>', '#e67a92', '#d0607c')
face('cross', '<path d="M22.5 22 77.5 75M77.5 22 22.5 75"/>', '#74a6de', '#5a86c4')
face('square', '<path d="M23.5 22.5H76.5V75.5H23.5Z"/>', '#d3a6dc', '#b98cc8')
face('triangle', '<path d="M50 16.5 79 68H21Z"/>', '#3fd9b0', '#2cbf98')

# Shoulder buttons: dark at the upper left, light at the lower right.
SHOULDER = '''<linearGradient id="g" gradientUnits="userSpaceOnUse" x1="%s" y1="0" x2="%s" y2="%s">
<stop offset="0" stop-color="#0d1210"/><stop offset=".3" stop-color="#1d2321"/><stop offset=".62" stop-color="#4c4e4b"/><stop offset="1" stop-color="#787875"/></linearGradient>'''
def letters(x, y, size, text):
    scale = size / 100
    left = x - sum(GLYPHS[c][0] for c in text) * scale / 2
    paths = ''
    for c in text:
        paths += f'<path transform="translate({left:.2f} 0) scale({scale})" d="{GLYPHS[c][1]}"/>'
        left += GLYPHS[c][0] * scale

    top = -72 * scale
    ink = (f'<linearGradient id="t" gradientUnits="userSpaceOnUse" x1="0" y1="{top:.1f}" x2="0" y2="0">'
           '<stop offset="0" stop-color="%s"/><stop offset="1" stop-color="%s"/></linearGradient>')
    ink %= ('#e4e4e4', '#ffffff') if text[1] == '3' else ('#cfcfcf', '#e6e6e6')

    # One group for the shadow, one for the letters themselves.
    return (f'<defs>{ink}</defs><g transform="translate(.8 {y + 1})" fill="#000" fill-opacity=".45">{paths}</g>'
            f'<g transform="translate(0 {y})" fill="url(#t)">{paths}</g>')
for s in 'LR':
    save(s+'1', 112, 60, '<rect width="112" height="60" fill="url(#g)"/>'
         + letters(56, 44.5, 41, s+'1'), SHOULDER % (28, 66, 66))

    shape = 'M0 0H112V110Q111 114 104 119 95 127 84 128H28Q17 127 8 119 1 114 0 110Z'
    save(s+'2', 112, 128, f'<path d="{shape}" fill="url(#g)"/>' + letters(56, 80, 52, s+'2'), SHOULDER % (14, 84, 118))

# Direction pad pieces, Select and Start: grey-green keys with a dark edge.
KEY = '''<linearGradient id="k" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#56716c"/>
<stop offset=".25" stop-color="#486260"/><stop offset="1" stop-color="#40605a"/></linearGradient>
<linearGradient id="e" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#26352f"/><stop offset="1" stop-color="#0a100e"/></linearGradient>'''
def key(outer, inner):
    return (f'<path d="{outer}" fill="url(#e)" stroke="url(#e)" stroke-width="2" stroke-linejoin="round"/>'
            f'<path d="{inner}" fill="url(#k)" stroke="#6b8781" stroke-opacity=".55" stroke-width=".9" stroke-linejoin="round"/>')

# Each piece points at the middle of the pad.
P = {
 'up':    (48,56, 'M1 1H47V36L27 55H21L1 36Z', 'M5 5H43V34L25.5 50.5H22.5L5 34Z'),
 'down':  (48,60, 'M1 59H47V21L27 1H21L1 21Z', 'M5 52H43V23L25.5 5.5H22.5L5 23Z'),
 'left':  (56,52, 'M1 1H36L55 23V29L36 51H1Z', 'M5 5H34L50.5 24V27L34 45H5Z'),
 'right': (56,52, 'M55 1H20L1 23V29L20 51H55Z', 'M51 5H22L5.5 24V27L22 45H51Z'),
}
for n,(w,h,o,i) in P.items(): save('dpad_'+n, w, h, key(o,i), KEY)
place = {'up':(48,0), 'down':(48,88), 'left':(0,46), 'right':(88,46)}
save('dpad', 144, 148, ''.join(f'<g transform="translate{place[n]}">{key(P[n][2],P[n][3])}</g>' for n in P), KEY)
save('select', 60, 40, key('M1 1H59V39H1Z','M4.5 4.5H55.5V29H4.5Z'), KEY)
save('start', 68, 48, key('M1 1 65 18.5Q67 24 65 29.5L1 47Z','M4.5 6 61.5 21.5V25.5L4.5 40Z'), KEY)

STICK = '''<radialGradient id="b" cx=".46" cy=".36" r=".68"><stop offset="0" stop-color="#4a6a64"/>
<stop offset=".5" stop-color="#38554f"/><stop offset=".8" stop-color="#263b37"/><stop offset="1" stop-color="#0b1210"/></radialGradient>
<filter id="grain" x="0" y="0" width="1" height="1"><feTurbulence type="fractalNoise" baseFrequency=".55" numOctaves="2" seed="4"/>
<feColorMatrix values="0 0 0 0 .75  0 0 0 0 .85  0 0 0 0 .82  .9 0 0 0 -.36"/><feComposite in2="SourceGraphic" operator="in"/></filter>'''
def stick(name):
    save(name, 136, 140, '<ellipse cx="68" cy="70" rx="67.5" ry="69.5" fill="#070c0b"/><ellipse cx="68" cy="67.5" rx="66" ry="66" fill="url(#b)"/>'
      '<ellipse cx="68" cy="66" rx="60" ry="60" fill="#fff" filter="url(#grain)" opacity=".35"/>', STICK)
stick('left_stick'); stick('right_stick')
# Pressing a stick in: a round dark grey button.
PRESS = '''<linearGradient id="p" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#5c5d60"/><stop offset=".55" stop-color="#2b2c2e"/><stop offset="1" stop-color="#050505"/></linearGradient>
<linearGradient id="q" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#4a4b4e"/><stop offset="1" stop-color="#1b1c1d"/></linearGradient>'''
for s in 'LR': save(s+'3', 100, 100, '<circle cx="50" cy="50" r="49.5" fill="url(#p)"/><circle cx="50" cy="50" r="41" fill="url(#q)"/>' + letters(50, 66, 45, s+'3'), PRESS)

PAGE = '''<!DOCTYPE html><meta charset="utf-8"><pre id="out"></pre><script>
const pictures = %s;
(async () => {
  for (const [name, svg] of Object.entries(pictures)) {
    const image = new Image();
    image.src = 'data:image/svg+xml;charset=utf-8,' + encodeURIComponent(svg);
    await image.decode();
    const canvas = document.createElement('canvas');
    canvas.width = image.width;
    canvas.height = image.height;
    canvas.getContext('2d').drawImage(image, 0, 0);
    document.getElementById('out').textContent += '[' + name + ' ' + canvas.toDataURL('image/png').split(',')[1] + ']\\n';
  }
})();
</script>'''


def save_pngs(page):
    found = re.findall(r'\[(\w+) ([A-Za-z0-9+/=]{100,})\]', page)
    for name, data in found:
        OUT.joinpath(name + '.png').write_bytes(base64.b64decode(data))
    print(len(found), 'of', len(pictures), 'PNG files written')


if len(sys.argv) > 2:
    raw = pathlib.Path(sys.argv[2]).read_bytes()
    save_pngs(raw.decode('utf-16' if raw[:2] == b'\xff\xfe' else 'utf-8'))
else:
    OUT.joinpath('make_pngs.html').write_text(PAGE % json.dumps(pictures), encoding='utf-8')
