"""Verify the asset inventory and optionally package a Windows Release build."""

import argparse
import csv
import hashlib
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

from palette import palette

ROOT = Path(__file__).resolve().parents[1]
WORKER = ("stahl_plan", "stahl_plan-LICENSE.txt", "stahl_plan-NOTICE.txt")  # from rattle/build.sh
SHADERS = (
    "raygen.rgen",
    "closesthit.rchit",
    "miss.rmiss",
    "shadow.rmiss",
    "bvh.comp",
    "water.comp",
    "light.comp",
    "glow.comp",
    "display.comp",
)
NOTICES = {
    "NOTICES.txt",
    "LibreQuake-CREDITS.txt",
    "LibreQuake-COPYING.txt",
    "Blasphemer-CREDITS.txt",
    "Freedoom-CREDITS.txt",
}


def verify_assets(directory, inventory):
    files = {f.relative_to(directory).as_posix() for f in directory.rglob("*") if f.is_file()}
    if files != inventory.keys():
        raise SystemExit(f"Unexpected or missing assets in {directory}: {sorted(files ^ inventory.keys())}")
    for name, digest in inventory.items():
        path = directory / name
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise SystemExit(f"Asset differs from approved inventory: {path}")
    if (directory / "palette.lmp").read_bytes() != palette():
        raise SystemExit("Palette is out of sync with tools/palette.py")
    print(f"Verified {len(files)} files in {directory}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--build", type=Path, help="directory containing Stahlhoelle.exe and stahl_plan")
    group.add_argument("--assets", type=Path, help="also check a deployed asset directory")
    parser.add_argument("--zip", type=Path, help="create a new Windows archive from --build")
    args = parser.parse_args()
    if args.zip and not args.build:
        parser.error("--zip requires --build")
    with (ROOT / "docs/asset-sources.csv").open(encoding="utf-8", newline="") as stream:
        rows = list(csv.DictReader(stream))
    inventory = {row["File"]: row["SHA256"] for row in rows}
    if len(inventory) != len(rows) or not NOTICES.issubset(inventory):
        raise SystemExit("Duplicate entries or missing license files in inventory")
    verify_assets(ROOT / "assets", inventory)
    if args.assets:
        verify_assets(args.assets, inventory)
    if not args.build:
        return
    verify_assets(args.build / "assets", inventory)
    files = [
        "Stahlhoelle.exe",
        *WORKER,
        *(f"shaders/{name}.spv" for name in SHADERS),
        *(f"assets/{name}" for name in sorted(inventory)),
    ]
    for name in files:
        path = args.build / name
        if not path.is_file() or not path.stat().st_size:
            raise SystemExit(f"Missing or empty file: {path}")
    if args.zip:
        with ZipFile(args.zip, "x", ZIP_DEFLATED) as archive:
            for name in files:
                archive.write(args.build / name, name)
        with ZipFile(args.zip) as archive:
            if archive.testzip() is not None or archive.namelist() != files:
                raise SystemExit("ZIP integrity check failed")
        print(f"Packed {len(files)} files in {args.zip}")


if __name__ == "__main__":
    main()
