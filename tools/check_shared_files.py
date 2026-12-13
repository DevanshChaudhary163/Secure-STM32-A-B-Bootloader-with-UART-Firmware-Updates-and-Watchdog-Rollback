"""Checks that the shared metadata code is identical in all three projects.

The bootloader and both applications read and write the same metadata in
flash, so they must use exactly the same metadata_if.h / metadata_if.c.

Usage: python tools/check_shared_files.py   (exit code 1 if they differ)
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PROJECTS = ["Bootloader/Bootloader", "app/app_1", "app_2/app_2"]
FILES = ["Core/Inc/metadata_if.h", "Core/Src/metadata_if.c"]


def normalized(path):
    return path.read_bytes().replace(b"\r\n", b"\n")


def main():
    ok = True

    for rel in FILES:
        reference = normalized(ROOT / PROJECTS[0] / rel)

        for project in PROJECTS[1:]:
            if normalized(ROOT / project / rel) != reference:
                print(f"DIFFERS: {project}/{rel} (reference: {PROJECTS[0]}/{rel})")
                ok = False

    print("Shared metadata files are identical." if ok else "Copy the bootloader's version into the apps.")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
