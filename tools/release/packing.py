"""What pack_release.py and mac_app.py both use: downloading, unpacking and copying."""

import fnmatch
import shutil
import sys
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "lifter"))
import lift  # noqa: E402


class PackError(Exception):
    """Packing stopped. The message says why."""


def download(url: str, sha256: str, folder: Path) -> Path:
    """Downloads a file, unless an earlier run already did, and checks its hash."""
    path = folder / url.rsplit("/", 1)[1]
    if not path.exists():
        print(f"Downloading {path.name}...", flush=True)
        folder.mkdir(parents=True, exist_ok=True)
        unfinished = path.with_name(path.name + ".part")
        with urllib.request.urlopen(url) as source, unfinished.open("wb") as target:
            shutil.copyfileobj(source, target)
        unfinished.replace(path)
    actual = lift.file_hash(path)
    if actual != sha256:
        raise PackError(f"{path} is not the pinned download (SHA-256 {actual}). "
                        "Delete it and run this again.")
    return path


def matches(name: str, patterns: list) -> bool:
    return any(fnmatch.fnmatchcase(name, pattern) for pattern in patterns)


def unpack(archive: Path, inside: str, target: Path, wanted) -> None:
    """Unpacks the wanted files of one folder of a zip. The names given to
    wanted() are relative to that folder."""
    with zipfile.ZipFile(archive) as source:
        for entry in source.infolist():
            name = entry.filename
            if entry.is_dir() or not name.startswith(inside) or not wanted(name[len(inside):]):
                continue
            path = target / name[len(inside):]
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(source.read(entry))


def copy(source: Path, target: Path) -> None:
    if not source.is_file():
        raise PackError(f"{source} is missing. Was everything built?")
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, target)


def copy_program(source: Path, target: Path) -> None:
    """Copies a file that Linux and macOS have to be allowed to start."""
    copy(source, target)
    target.chmod(0o755)


def add_capstone(wheel: Path, folder: Path, licences: Path) -> None:
    unpack(wheel, "", folder, lambda name: name.startswith("capstone"))
    copy(next(folder.glob("capstone-*.dist-info/**/LICENSE.TXT")), licences / "Capstone.txt")
