"""Looks in a packed Mac zip for five pictures: by name, by their bytes, and by their pixels."""
import hashlib, io, subprocess, sys, zipfile

from PIL import Image

FOLDER = "4e537c7:assets/icons/buttons/custom_menu/ps_dpad_"
wanted = {}
for name in ("full", "left", "right", "up", "down"):
    wanted[name] = subprocess.run(["git", "show", FOLDER + name + ".png"],
                                  check=True, capture_output=True).stdout

def pixels(data):
    picture = Image.open(io.BytesIO(data)).convert("RGBA")
    return picture.size, hashlib.sha256(picture.tobytes()).hexdigest()

def middle(data):  # Bytes from the middle of the picture's data.
    return data[len(data) // 2:len(data) // 2 + 64]

looks = {pixels(data): name for name, data in wanted.items()}
print("looking for", {name: len(data) for name, data in wanted.items()})
found, files, pictures, archives = [], 0, 0, []

def look(path, data):
    global files, pictures
    files += 1
    if "ps_dpad" in path.lower() or "custom_menu" in path.lower():
        found.append(("name", path))
    for name, picture in wanted.items():
        if middle(picture) in data:
            found.append(("bytes of " + name, path))
    if data[:8] == b"\x89PNG\r\n\x1a\n":
        pictures += 1
        if "dpad" in path.lower():
            print("a d-pad picture:", path)
        if pixels(data) in looks:
            found.append(("pixels of " + looks[pixels(data)], path))
    if data[:4] == b"PK\x03\x04":
        archives.append(path)
        with zipfile.ZipFile(io.BytesIO(data)) as inner:
            for entry in inner.infolist():
                if not entry.is_dir():
                    look(path + "/" + entry.filename, inner.read(entry))
    elif data[:2] == b"\x1f\x8b" or data[:6] == b"\xfd7zXZ\x00" or data[:4] == b"\x28\xb5\x2f\xfd":
        archives.append("NOT OPENED " + path)

# The search itself must find one of them.
look("test/ps_dpad_up.png", wanted["up"])
assert len(found) == 3, found
found.clear()
data = open(sys.argv[1], "rb").read()
look("artifact", data)
with zipfile.ZipFile(io.BytesIO(data)) as outer:
    for entry in outer.infolist():
        inner = outer.read(entry)
        print(entry.filename, len(inner), hashlib.sha256(inner).hexdigest())
print(files, "files,", pictures, "pictures, archives:", archives)
print("FOUND:", found or "nothing")
sys.exit(1 if found else 0)
