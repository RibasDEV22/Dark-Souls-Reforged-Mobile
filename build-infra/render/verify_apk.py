#!/usr/bin/env python3
"""Validate APK packaging boundaries and ARM64/16 KiB ELF requirements."""
from __future__ import annotations

import argparse
import hashlib
import struct
from collections import Counter
from pathlib import Path
from zipfile import BadZipFile, ZipFile


def fail(message: str) -> None:
    raise SystemExit(message)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--apk", required=True, type=Path)
    parser.add_argument("--source", required=True, type=Path)
    args = parser.parse_args()

    if not args.apk.is_file() or args.apk.stat().st_size == 0:
        fail("APK is missing or empty.")

    docs = args.source / "docs"
    site_files = []
    for name in ("index.html", "style.css", "app.js", ".nojekyll"):
        candidate = docs / name
        if candidate.is_file():
            site_files.append(candidate)
    assets = docs / "assets"
    if assets.is_dir():
        site_files.extend(path for path in assets.rglob("*") if path.is_file())

    site_hashes = {
        hashlib.sha256(path.read_bytes()).digest(): str(path.relative_to(args.source))
        for path in site_files if path.stat().st_size
    }
    site_paths = {str(path.relative_to(docs)).replace("\\", "/") for path in site_files}

    try:
        with ZipFile(args.apk) as apk:
            entries = apk.infolist()
            names = [entry.filename for entry in entries]
            duplicates = [name for name, count in Counter(names).items() if count > 1]
            if duplicates:
                fail(f"Duplicate APK entries: {duplicates}")

            for path in ("AndroidManifest.xml", "classes.dex", "resources.arsc"):
                try:
                    entry = apk.getinfo(path)
                except KeyError:
                    fail(f"Missing APK entry: {path}")
                if entry.file_size == 0:
                    fail(f"Empty APK entry: {path}")

            for item in entries:
                if item.is_dir():
                    continue
                name = item.filename
                if name.startswith(("docs/", "assets/docs/", "assets/website/")):
                    fail(f"Website path found in APK: {name}")
                if name in site_paths or (name.startswith("assets/") and name[7:] in site_paths):
                    fail(f"Website source path found in APK: {name}")
                if "build-infra/" in name or name.startswith("build-infra/"):
                    fail(f"Builder infrastructure leaked into APK: {name}")
                digest = hashlib.sha256(apk.read(name)).digest()
                if digest in site_hashes:
                    fail(f"Website content found in APK: {name} ({site_hashes[digest]})")

            libraries = sorted(
                name for name in names if name.startswith("lib/") and name.endswith(".so")
            )
            if "lib/arm64-v8a/libdsr.so" not in libraries:
                fail("Missing ARM64 runtime: lib/arm64-v8a/libdsr.so")

            for name in libraries:
                data = apk.read(name)
                if not name.startswith("lib/arm64-v8a/") or data[:6] != b"\x7fELF\x02\x01":
                    fail(f"Unexpected native library or ABI: {name}")
                if len(data) < 64:
                    fail(f"Truncated ELF header: {name}")
                header = struct.unpack_from("<16sHHIQQQIHHHHHH", data)
                if header[2] != 183:
                    fail(f"ELF library is not AArch64: {name}")
                phoff, phentsize, phnum = header[5], header[9], header[10]
                if phentsize < 56 or phoff + phentsize * phnum > len(data):
                    fail(f"Invalid ELF program header table: {name}")
                segments = [
                    struct.unpack_from("<IIQQQQQQ", data, phoff + index * phentsize)
                    for index in range(phnum)
                ]
                loads = [segment for segment in segments if segment[0] == 1]
                if not loads or any(
                    segment[-1] < 16384 or (segment[2] - segment[3]) % 16384
                    for segment in loads
                ):
                    fail(f"16 KiB ELF alignment missing: {name}")
                print(f"ARM64 / 16 KiB ELF alignment: {name}")

    except BadZipFile as exc:
        fail(f"Invalid APK ZIP: {exc}")

    print("Website and builder infrastructure excluded from APK.")
    print("APK structure and ARM64 compatibility checks passed.")


if __name__ == "__main__":
    main()
