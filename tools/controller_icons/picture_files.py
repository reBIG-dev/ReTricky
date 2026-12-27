"""What the scripts that draw ReTricky's controller pictures share: letters, and
turning drawings into PNG files."""
import base64
import json
import pathlib
import re
import subprocess
import tempfile

# The outlines of the letters, 100 units high, and how wide each one is.
# From Liberation Sans Bold (SIL Open Font License).
GLYPHS = {
    'A': (72.2, 'M55.3 0 49.2 -17.6H23L16.9 0H2.5L27.6 -68.8H44.6L69.6 0ZM36.1 -58.2 35.8 -57.1Q35.3 -55.4 34.6 -53.1Q33.9 -50.9 26.2 -28.4H46L39.2 -48.2L37.1 -54.8Z'),
    'B': (72.2, 'M67.7 -19.6Q67.7 -10.3 60.6 -5.1Q53.6 0 41.1 0H6.7V-68.8H38.2Q50.8 -68.8 57.3 -64.4Q63.7 -60.1 63.7 -51.5Q63.7 -45.7 60.5 -41.6Q57.2 -37.6 50.6 -36.2Q58.9 -35.2 63.3 -30.9Q67.7 -26.7 67.7 -19.6ZM49.2 -49.6Q49.2 -54.2 46.3 -56.2Q43.3 -58.1 37.5 -58.1H21.1V-41.1H37.6Q43.7 -41.1 46.5 -43.2Q49.2 -45.3 49.2 -49.6ZM53.2 -20.8Q53.2 -30.4 39.4 -30.4H21.1V-10.7H39.9Q46.8 -10.7 50 -13.2Q53.2 -15.7 53.2 -20.8Z'),
    'C': (72.2, 'M38.8 -10.4Q51.9 -10.4 56.9 -23.4L69.5 -18.7Q65.4 -8.7 57.6 -3.9Q49.8 1 38.8 1Q22.2 1 13.2 -8.4Q4.1 -17.8 4.1 -34.7Q4.1 -51.7 12.8 -60.7Q21.6 -69.8 38.2 -69.8Q50.3 -69.8 57.9 -65Q65.5 -60.1 68.6 -50.7L55.9 -47.2Q54.3 -52.4 49.6 -55.4Q44.9 -58.5 38.5 -58.5Q28.7 -58.5 23.7 -52.4Q18.6 -46.4 18.6 -34.7Q18.6 -22.9 23.8 -16.6Q29 -10.4 38.8 -10.4Z'),
    'L': (61.1, 'M6.7 0V-68.8H21.1V-11.1H58V0Z'),
    'R': (72.2, 'M54 0 38 -26.1H21.1V0H6.7V-68.8H41.1Q53.4 -68.8 60.1 -63.5Q66.7 -58.2 66.7 -48.3Q66.7 -41.1 62.6 -35.8Q58.5 -30.6 51.6 -28.9L70.2 0ZM52.2 -47.7Q52.2 -57.6 39.6 -57.6H21.1V-37.3H39.9Q46 -37.3 49.1 -40Q52.2 -42.8 52.2 -47.7Z'),
    'X': (66.7, 'M50.7 0 33.4 -27.4 16.1 0H0.9L24.7 -36.2L2.9 -68.8H18.1L33.4 -44.5L48.7 -68.8H63.8L42.9 -36.2L65.8 0Z'),
    'Y': (66.7, 'M40.6 -28.2V0H26.2V-28.2L1.7 -68.8H16.8L33.3 -39.7L50 -68.8H65.1Z'),
    'Z': (61.1, 'M58.2 0H3V-10.2L40.2 -57.5H6.7V-68.8H56.2V-58.8L19 -11.3H58.2Z'),
    'S': (66.7, 'M62.8 -19.8Q62.8 -9.7 55.3 -4.4Q47.8 1 33.3 1Q20.1 1 12.5 -3.7Q5 -8.4 2.9 -17.9L16.8 -20.2Q18.2 -14.7 22.3 -12.3Q26.4 -9.8 33.7 -9.8Q48.8 -9.8 48.8 -19Q48.8 -21.9 47 -23.8Q45.3 -25.7 42.2 -27Q39 -28.3 30.1 -30.1Q22.4 -31.9 19.3 -33Q16.3 -34.1 13.9 -35.6Q11.4 -37.1 9.7 -39.2Q8 -41.3 7.1 -44.1Q6.1 -46.9 6.1 -50.6Q6.1 -59.9 13.1 -64.9Q20.1 -69.8 33.5 -69.8Q46.3 -69.8 52.7 -65.8Q59.1 -61.8 61 -52.6L47 -50.7Q45.9 -55.1 42.7 -57.4Q39.4 -59.6 33.2 -59.6Q20.1 -59.6 20.1 -51.4Q20.1 -48.7 21.5 -47Q22.9 -45.3 25.6 -44.1Q28.4 -42.9 36.7 -41.1Q46.6 -39 50.9 -37.2Q55.2 -35.4 57.7 -33.1Q60.2 -30.7 61.5 -27.4Q62.8 -24.1 62.8 -19.8Z'),
    'T': (61.1, 'M37.7 -57.7V0H23.3V-57.7H1.1V-68.8H60V-57.7Z'),
    'P': (66.7, 'M63.3 -47Q63.3 -40.4 60.3 -35.2Q57.2 -29.9 51.6 -27.1Q45.9 -24.2 38.2 -24.2H21.1V0H6.7V-68.8H37.6Q50 -68.8 56.6 -63.1Q63.3 -57.4 63.3 -47ZM48.8 -46.8Q48.8 -57.6 36 -57.6H21.1V-35.3H36.4Q42.3 -35.3 45.6 -38.3Q48.8 -41.2 48.8 -46.8Z'),
    'U': (72.2, 'M35.3 1Q21.1 1 13.5 -6Q6 -12.9 6 -25.8V-68.8H20.4V-26.9Q20.4 -18.8 24.3 -14.5Q28.2 -10.3 35.7 -10.3Q43.4 -10.3 47.6 -14.7Q51.7 -19.1 51.7 -27.4V-68.8H66.1V-26.5Q66.1 -13.4 58 -6.2Q50 1 35.3 1Z'),
    'E': (66.7, 'M6.7 0V-68.8H60.8V-57.7H21.1V-40.4H57.8V-29.2H21.1V-11.1H62.8V0Z'),
    '/': (27.8, 'M1 2 15.2 -72.5H26.8L12.8 2Z'),
}


def letters(x, y, size, text, narrow=1, turn=0, spacing=0):
    """Text as shapes, with its middle at x and y. `narrow` below 1 makes it
    narrower, `turn` is in degrees."""
    scale = size / 100
    width = sum(GLYPHS[letter][0] for letter in text) + spacing * (len(text) - 1)
    left = -width / 2
    shapes = ''
    for letter in text:
        shapes += f'<path transform="translate({left:.1f} 34.4)" d="{GLYPHS[letter][1]}"/>'
        left += GLYPHS[letter][0] + spacing
    return (f'<g transform="translate({x} {y}) rotate({turn}) '
            f'scale({scale * narrow:.4f} {scale:.4f})">{shapes}</g>')


def picture(width, height, body, view=None):
    """A drawing as an SVG file. `view` is the part of it to show."""
    view = view or (0, 0, width, height)
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
            f'viewBox="{" ".join(str(number) for number in view)}">\n{body}\n</svg>\n')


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
    document.getElementById('out').textContent +=
        '[' + name + ' ' + canvas.toDataURL('image/png').split(',')[1] + ']\\n';
  }
})();
</script>'''


def save(folder, pictures, browser):
    """Writes the drawings, by file name without its ending, as PNG files. The
    browser (Edge or Chrome) turns them into pixels."""
    folder = pathlib.Path(folder)
    folder.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as temporary:
        page = pathlib.Path(temporary) / 'page.html'
        page.write_text(PAGE % json.dumps(pictures), encoding='utf-8')
        shown = subprocess.run(
            [browser, '--headless', '--no-sandbox', '--disable-gpu',
             f'--user-data-dir={pathlib.Path(temporary) / "profile"}',
             '--virtual-time-budget=60000', '--dump-dom', page.as_uri()],
            capture_output=True, check=True).stdout.decode('utf-8', 'replace')

    found = re.findall(r'\[([\w/]+) ([A-Za-z0-9+/=]{100,})\]', shown)
    for name, data in found:
        file = folder / f'{name}.png'
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_bytes(base64.b64decode(data))

    if len(found) != len(pictures):
        raise SystemExit(f'Only {len(found)} of {len(pictures)} pictures were made')
    print(len(found), 'pictures written to', folder)
