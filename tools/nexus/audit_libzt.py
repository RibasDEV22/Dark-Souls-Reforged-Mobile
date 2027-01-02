#!/usr/bin/env python3
"""Inventory a locally checked-out libzt dependency tree before integration.

Usage: python3 tools/nexus/audit_libzt.py /path/to/libzt > libzt-audit.json
The checkout must be clean, including all recursively initialized submodules.
This records provenance and license text hashes; it does not certify compliance.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys


def git(root, *args):
    return subprocess.check_output(["git", "-C", str(root), *args])


def tracked(root):
    return [p.decode("utf-8", "surrogateescape")
            for p in git(root, "ls-files", "-z").split(b"\0") if p]


def license_candidate(path):
    name = Path(path).name.upper()
    return name.startswith(("LICENSE", "LICENCE", "COPYING", "COPYRIGHT", "NOTICE", "AUTHORS", "THIRD_PARTY", "THIRD-PARTY", "UNLICENSE"))


def inspect(root, prefix="."):
    if git(root, "status", "--porcelain", "--untracked-files=normal"):
        raise RuntimeError(f"Dirty dependency checkout: {prefix}")
    records = []
    for path in tracked(root):
        target = root / path
        if not license_candidate(path) or target.is_symlink() or not target.is_file():
            continue
        data = target.read_bytes()
        records.append({"path": path, "sha256": hashlib.sha256(data).hexdigest()})
    return {"path": prefix, "commit": git(root, "rev-parse", "HEAD").decode().strip(),
            "license_candidates": sorted(records, key=lambda x: x["path"])}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("checkout", type=Path)
    args = parser.parse_args()
    root = args.checkout.resolve(strict=True)
    if not (root / "include" / "ZeroTierSockets.h").is_file():
        raise RuntimeError("Expected a libzt source checkout")
    status = git(root, "submodule", "status", "--recursive").decode()
    if any(line and line[0] != " " for line in status.splitlines()):
        raise RuntimeError("Submodules are missing, conflicted or not at the recorded commit")
    modules = [inspect(root)]
    # Git reports registered submodule paths through a NUL-separated index.
    # Recurse on gitlinks, not on arbitrary nested directories.
    def recurse(parent, base):
        for entry in git(parent, "ls-files", "--stage", "-z").split(b"\0"):
            if not entry:
                continue
            meta, raw_path = entry.split(b"\t", 1)
            if meta.split()[0] != b"160000":
                continue
            child_path = raw_path.decode("utf-8", "surrogateescape")
            child = parent / child_path
            rel = (base / child_path).as_posix()
            modules.append(inspect(child, rel))
            recurse(child, base / child_path)
    recurse(root, Path("."))
    required = {"ext/ZeroTierOne", "ext/lwip", "ext/lwip-contrib"}
    if not required.issubset({m["path"] for m in modules}):
        raise RuntimeError("Expected ZeroTierOne, lwIP and lwIP-contrib submodules")
    print(json.dumps({"schema": 1, "review_status": "manual_review_required",
                      "modules": modules}, indent=2, ensure_ascii=True))


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        print(f"audit failed: {exc}", file=sys.stderr)
        sys.exit(1)
