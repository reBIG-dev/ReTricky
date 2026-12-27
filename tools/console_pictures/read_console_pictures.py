#!/usr/bin/env python3
"""Reads the controller pictures from your own PS2 and GameCube discs.

The PS2 and GameCube versions of SSX Tricky show their own controllers and
buttons. This takes those pictures from disc images you made yourself. ReTricky
has drawings of its own and does not need them (see assets/icons/README.md):

    python tools/console_pictures/read_console_pictures.py "ISO Files/your-disc.iso" ...

A PS2 disc image (.iso) and a GameCube one (.iso or .rvz) are told apart by
what is in them. The pictures are written to console-pictures/ps2 and
console-pictures/gamecubeOG. They are the game's own, so they are ignored by Git and
must never be committed or shared.

Reading an .rvz needs Python 3.14 or later, or `pip install zstandard`.
"""

import argparse
import struct
import sys
import zlib
from pathlib import Path

REPOSITORY_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_OUTPUT = REPOSITORY_ROOT / "console-pictures"

# Where each picture is in the GameCube's hudtrick.gsh, texture "hud1":
# x, y, width and height.
GAMECUBE_PLACES = {
    "controller": (0, 0, 236, 166),
    "A": (28, 166, 29, 30),
    "B": (4, 168, 19, 20),
    "X": (62, 167, 18, 29),
    "Y": (85, 167, 26, 19),
    "Z": (135, 167, 37, 19),
    "L": (153, 201, 34, 22),
    "R": (191, 201, 35, 22),
    "start": (117, 167, 13, 14),
    "stick": (220, 169, 31, 31),
    "c_stick": (180, 167, 32, 32),
    "dpad": (116, 191, 33, 32),
    "dpad_left": (5, 201, 12, 14),
    "dpad_right": (63, 201, 12, 14),
    "dpad_up": (25, 202, 13, 12),
    "dpad_down": (44, 202, 13, 12),
}

# The file names, after the button that is on the picture (see assets/icons/README.md).
GAMECUBE_ICONS = {
    "a": "A",
    "b": "B",
    "x": "X",
    "y": "Y",
    "left_trigger": "L",
    "right_trigger": "R",
    "right_shoulder": "Z",
    "start": "start",
    "left_stick": "stick",
    "c_stick": "c_stick",
    "dpad": "dpad",
    "dpad_up": "dpad_up",
    "dpad_down": "dpad_down",
    "dpad_left": "dpad_left",
    "dpad_right": "dpad_right",
    "controller": "controller",
}


# How visible the outside of the GameCube icons' shadows is, out of 255.
FAINT_SHADOW = 72


class DiscError(Exception):
    """The disc image is not one this can read."""


def decompress_zstd(data, size):
    try:
        from compression import zstd  # Python 3.14.
        return zstd.ZstdDecompressor().decompress(data, size)
    except ImportError:
        pass
    try:
        import zstandard
    except ImportError as error:
        raise DiscError("an .rvz needs Python 3.14, or: pip install zstandard") from error
    return zstandard.ZstdDecompressor().decompressobj().decompress(data)[:size]


class PlainImage:
    """A disc image that is the disc's contents as they are."""

    def __init__(self, path):
        self.file = open(path, "rb")

    def read(self, offset, size):
        self.file.seek(offset)
        return self.file.read(size)


class RvzImage:
    """Dolphin's compressed disc image (.rvz), for a GameCube disc.

    The disc is cut into chunks, each compressed on its own ("groups"). In a
    chunk, stretches of the filler between files are left out and only
    described; they read as zeros here, since no file is in them.
    """

    HEADER_SIZE = 0x48
    DISC_HEADER_SIZE = 0x80  # The first bytes of the disc, kept uncompressed.
    ZSTD = 5
    SECTOR = 0x8000

    def __init__(self, path):
        self.file = open(path, "rb")
        start = self.file.read(0x200)
        about = start[self.HEADER_SIZE:]
        compression, _, self.chunk_size = struct.unpack(">IiI", about[4:16])
        if compression != self.ZSTD:
            raise DiscError("only .rvz files compressed with zstd can be read")
        self.disc_header = about[16:16 + self.DISC_HEADER_SIZE]
        areas, areas_at, areas_size, groups, groups_at, groups_size = struct.unpack(
            ">IQIIQI", about[0xB4:0xD4])
        self.areas = self.read_table(areas_at, areas_size, areas, ">QQII")
        self.groups = self.read_table(groups_at, groups_size, groups, ">III")

    def read_table(self, offset, size, count, layout):
        self.file.seek(offset)
        entry = struct.calcsize(layout)
        table = decompress_zstd(self.file.read(size), count * entry)
        return list(struct.iter_unpack(layout, table))

    def read_group(self, number, size):
        offset, stored, packed_size = self.groups[number]
        length = stored & 0x7FFFFFFF
        if length == 0:
            return bytes(size)
        self.file.seek(offset * 4)
        data = self.file.read(length)
        if stored >> 31:
            data = decompress_zstd(data, packed_size or size)
        return self.unpack_filler(data) if packed_size else data

    @staticmethod
    def unpack_filler(data):
        filler_seed_size = 68
        parts = []
        at = 0
        while at < len(data):
            (length,) = struct.unpack_from(">I", data, at)
            at += 4
            if length >> 31:
                parts.append(bytes(length & 0x7FFFFFFF))
                at += filler_seed_size
            else:
                parts.append(data[at:at + length])
                at += length
        return b"".join(parts)

    def read(self, offset, size):
        result = b""
        while len(result) < size:
            at = offset + len(result)
            if at < len(self.disc_header):
                result += self.disc_header[at:at + size - len(result)]
                continue

            for start, length, first_group, _ in self.areas:
                area = start - start % self.SECTOR
                if area <= at < start + length:
                    break
            else:
                raise DiscError(f"nothing is stored for offset {at:#x}")
            number, inside = divmod(at - area, self.chunk_size)
            chunk = min(self.chunk_size, start + length - area - number * self.chunk_size)
            part = self.read_group(first_group + number, chunk)[inside:]
            if not part:
                raise DiscError(f"the image is damaged at {at:#x}")
            result += part[:size - len(result)]

        return result


def gamecube_files(image):
    """Every file on a GameCube disc: its path in lower case, place and size."""
    table_at, table_size = struct.unpack(">II", image.read(0x424, 8))
    table = image.read(table_at, table_size)
    entry_size = 12
    (count,) = struct.unpack_from(">I", table, 8)
    names_at = count * entry_size
    files = {}
    folders = [(count, "")]  # Where each open folder ends, and its path.
    for number in range(1, count):
        while number >= folders[-1][0]:
            folders.pop()
        name_at, place, size = struct.unpack_from(">III", table, number * entry_size)
        begin = names_at + (name_at & 0xFFFFFF)
        name = table[begin:table.index(b"\0", begin)].decode("latin-1").lower()
        path = folders[-1][1] + name
        if name_at >> 24:
            folders.append((size, path + "/"))
        else:
            files[path] = (place, size)

    return files


def ps2_files(image):
    """Every file on a PS2 disc: its path in lower case, place and size."""
    sector = 2048
    volume = image.read(16 * sector, sector)
    files = {}

    def read_folder(place, size, path):
        table = image.read(place, size)
        at = 0
        while at < size:
            length = table[at]
            if length == 0:  # The rest of this sector is empty.
                at = (at // sector + 1) * sector
                continue

            entry = table[at:at + length]
            at += length
            name = entry[33:33 + entry[32]].decode("latin-1").split(";")[0].lower()
            if name in ("\0", "\1"):  # The folder itself and the one above it.
                continue

            entry_place = struct.unpack_from("<I", entry, 2)[0] * sector
            entry_size = struct.unpack_from("<I", entry, 10)[0]
            if entry[25] & 2:
                read_folder(entry_place, entry_size, path + name + "/")
            else:
                files[path + name] = (entry_place, entry_size)

    root_place, = struct.unpack_from("<I", volume, 156 + 2)
    root_size, = struct.unpack_from("<I", volume, 156 + 10)
    read_folder(root_place * sector, root_size, "")
    return files


class Picture:
    """Pixels as rows of red, green, blue and alpha bytes."""

    def __init__(self, width, height):
        self.width = width
        self.height = height
        self.rows = [bytearray(4 * width) for _ in range(height)]

    def set(self, x, y, colour):
        if x < self.width and y < self.height:
            self.rows[y][4 * x:4 * x + 4] = bytes(colour)

    def cut(self, x, y, width, height):
        part = Picture(width, height)
        part.rows = [row[4 * x:4 * (x + width)] for row in self.rows[y:y + height]]
        return part

    def brightened(self, factor):
        table = bytes(min(255, round(value * factor)) for value in range(256))
        for row in self.rows:
            for channel in range(3):
                row[channel::4] = row[channel::4].translate(table)
        return self

    def without_shadow_edge(self, faintest):
        """Fades to nothing at the edges, where a shadow goes on on the sheet."""
        table = bytes(max(0, value - faintest) * 255 // (255 - faintest) for value in range(256))
        for row in self.rows:
            row[3::4] = row[3::4].translate(table)
        return self

    def save(self, path):
        def chunk(kind, data):
            return (struct.pack(">I", len(data)) + kind + data
                    + struct.pack(">I", zlib.crc32(kind + data)))

        header = struct.pack(">IIBBBBB", self.width, self.height, 8, 6, 0, 0, 0)
        pixels = b"".join(b"\0" + bytes(row) for row in self.rows)
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
                         + chunk(b"IDAT", zlib.compress(pixels, 9)) + chunk(b"IEND", b""))


def widened(value, bits):
    """A colour value of a few bits, as 0 to 255."""
    return value * 255 // ((1 << bits) - 1)


def find_texture(file, name, order):
    """The texture with this name: its kind, size, and where it starts."""
    (count,) = struct.unpack_from(order + "I", file, 8)
    for number in range(count):
        entry = 16 + 8 * number
        if file[entry:entry + 4] == name:
            (start,) = struct.unpack_from(order + "I", file, entry + 4)
            width, height = struct.unpack_from(order + "HH", file, start + 4)
            return file[start], width, height, start
    raise DiscError(f"there is no texture {name.decode()} in the file")


def gamecube_texture(file, name):
    """Decodes a texture of a .gsh file. Both kinds are stored in small tiles."""
    kind, width, height, start = find_texture(file, name, ">")
    data = memoryview(file)[start + 16:]
    picture = Picture(width, height)
    if kind == 0x15:  # 16 bits a pixel: 5 bits a colour, or 4 and 3 of alpha.
        values = struct.iter_unpack(">H", data[:2 * width * height])
        for tile_y in range(0, height, 4):
            for tile_x in range(0, width, 4):
                for pixel in range(16):
                    (value,) = next(values)
                    if value >> 15:
                        colour = [widened(value >> shift & 31, 5) for shift in (10, 5, 0)] + [255]
                    else:
                        colour = [widened(value >> shift & 15, 4) for shift in (8, 4, 0)]
                        colour.append(widened(value >> 12 & 7, 3))
                    picture.set(tile_x + pixel % 4, tile_y + pixel // 4, colour)
    elif kind == 0x1E:  # Blocks of 4 x 4 pixels with two colours, in fours.
        blocks = struct.iter_unpack(">HHI", data[:width * height // 2])
        for tile_y in range(0, height, 8):
            for tile_x in range(0, width, 8):
                for block in range(4):
                    first, second, choices = next(blocks)
                    colours = block_colours(first, second)
                    for pixel in range(16):
                        picture.set(tile_x + block % 2 * 4 + pixel % 4,
                                    tile_y + block // 2 * 4 + pixel // 4,
                                    colours[choices >> (30 - 2 * pixel) & 3])
    else:
        raise DiscError(f"texture kind {kind:#x} is not known")

    return picture


def block_colours(first, second):
    ends = [[widened(value >> 11, 5), widened(value >> 5 & 63, 6), widened(value & 31, 5)]
            for value in (first, second)]
    pairs = list(zip(*ends))
    if first > second:
        between = [[(2 * a + b) // 3 for a, b in pairs] + [255],
                   [(a + 2 * b) // 3 for a, b in pairs] + [255]]
    else:
        between = [[(a + b) // 2 for a, b in pairs] + [255], [0, 0, 0, 0]]
    return [ends[0] + [255], ends[1] + [255]] + between


def ps2_texture(file, name):
    """Decodes a texture of a .ssh file: a byte a pixel, and 256 colours."""
    kind, width, height, start = find_texture(file, name, "<")
    if kind != 0x02:
        raise DiscError(f"texture kind {kind:#x} is not known")
    colours_at = start + int.from_bytes(file[start + 1:start + 4], "little") + 16
    # The PS2 counts to 128 for a colour as it is.
    colours = [(red, green, blue, min(255, 2 * alpha)) for red, green, blue, alpha
               in struct.iter_unpack("4B", file[colours_at:colours_at + 4 * 256])]
    picture = Picture(width, height)
    for y in range(height):
        line = file[start + 16 + y * width:start + 16 + (y + 1) * width]
        picture.rows[y] = bytearray(b"".join(bytes(colours[value]) for value in line))
    return picture


def read_gamecube(image, output):
    files = gamecube_files(image)
    sheet = gamecube_texture(image.read(*files["data/textures/hudtrick.gsh"]), b"hud1")
    for icon, place in GAMECUBE_ICONS.items():
        picture = sheet.cut(*GAMECUBE_PLACES[place]).without_shadow_edge(FAINT_SHADOW)
        picture.save(output / "gamecubeOG" / f"{icon}.png")
    screen = gamecube_texture(image.read(*files["data/textures/splash.gsh"]), b"Back")
    screen.save(output / "gamecubeOG" / "basic_controls.png")


def read_ps2(image, output):
    # The PS2 draws its textures a little brighter than they are stored; this
    # brings the screen to the same brightness as the Xbox's.
    brighter = 1.25
    files = ps2_files(image)
    screen = ps2_texture(image.read(*files["data/textures/splash.ssh"]), b"cont")
    screen.brightened(brighter).save(output / "ps2" / "basic_controls.png")


def read_disc(path, output):
    with open(path, "rb") as file:
        start = file.read(0x20)
        file.seek(16 * 2048)
        volume = file.read(6)
    if start[:4] == b"RVZ\x01":
        read_gamecube(RvzImage(path), output)
        return "GameCube"
    if start[0x1C:0x20] == b"\xC2\x33\x9F\x3D":
        read_gamecube(PlainImage(path), output)
        return "GameCube"
    if volume[1:] == b"CD001":
        read_ps2(PlainImage(path), output)
        return "PS2"
    raise DiscError("not a PS2 or GameCube disc image")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("discs", nargs="+", type=Path, help="your disc images (.iso or .rvz)")
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT,
                        help="the folder to write to (default: console-pictures)")
    arguments = parser.parse_args()
    failed = False
    for path in arguments.discs:
        try:
            console = read_disc(path, arguments.output)
            print(f"{path.name}: read the {console}'s pictures")
        except (DiscError, OSError, KeyError, struct.error) as error:
            print(f"{path.name}: {error}", file=sys.stderr)
            failed = True
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
