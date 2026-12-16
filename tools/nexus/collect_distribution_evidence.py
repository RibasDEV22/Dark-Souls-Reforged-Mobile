#!/usr/bin/env python3
"""Record actual SDK build inputs and draft notice evidence; no approval."""
import hashlib
import json
import pathlib
import re
import sys

root=pathlib.Path(sys.argv[1]).resolve(strict=True)
report=pathlib.Path(sys.argv[2]).resolve(strict=True)
ndk=pathlib.Path(sys.argv[3]).resolve(strict=True)

def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

def sdk_path(path):
    p=pathlib.Path(path).resolve(strict=True)
    if not p.is_relative_to(root) or not p.is_file():
        raise ValueError(f"SDK input outside pinned checkout: {path}")
    return p.relative_to(root).as_posix()

planned=json.loads((report/"planned-translation-units.json").read_text())
actual=set()
ndk_inputs=set()
for line in (report/"compiled-dependencies.txt").read_text().splitlines():
    if not line.startswith("    "): continue
    path=pathlib.Path(line.strip())
    if not path.is_absolute(): continue
    if path.is_relative_to(root):
        actual.add(sdk_path(path))
    elif path.is_relative_to(ndk):
        ndk_inputs.add(path.resolve(strict=True).relative_to(ndk).as_posix())
if not actual or not set(planned).issubset(actual):
    raise SystemExit("Incomplete actual Ninja SDK dependency inventory")
if any("nonfree" in pathlib.PurePosixPath(p).parts for p in actual):
    raise SystemExit("Nonfree SDK input detected; distribution review blocked")

components={
    "libzt": ("LICENSE.txt",),
    "ZeroTierOne": ("ext/ZeroTierOne/LICENSE.txt","ext/ZeroTierOne/LICENSE-MPL.txt"),
    "lwIP": ("ext/lwip/COPYING",),
    "lwIP-contrib": ("ext/lwip-contrib/ports/unix/port/sys_arch.c",),
    "libnatpmp": ("ext/ZeroTierOne/ext/libnatpmp/LICENSE",),
    "miniupnpc": ("ext/ZeroTierOne/ext/miniupnpc/LICENSE",),
    "concurrentqueue": ("ext/concurrentqueue/LICENSE.md",),
    "prometheus": ("ext/ZeroTierOne/ext/prometheus-cpp-lite-1.0/LICENSE",),
}
# Include optional vendored subcomponent notices if used.
prefix="ext/ZeroTierOne/ext/prometheus-cpp-lite-1.0/3rdpatry/http-client-lite/"
if any(p.startswith(prefix) for p in actual):
    components["http-client-lite"]=(prefix+"LICENSE",)
notices=[]
notice_text=["DRAFT: review required; not a license clearance."]
for component,paths in components.items():
    for rel in paths:
        path=root/rel
        if not path.is_file():raise SystemExit(f"Required notice candidate missing: {rel}")
        notices.append({"component":component,"path":rel,"sha256":digest(path)})
        body=path.read_text(errors="replace")
        if path.suffix==".c":
            match=re.search(r"/\*.*?\*/",body,re.S)
            body=match.group() if match else "Source header requires manual review."
        notice_text.extend([f"\n--- {component}: {rel} ---\n",body])
# NDK notices vary by revision. Record top-level legal notices including the runtime.
runtime=[]
for path in sorted(ndk.glob("*")):
    if path.is_file() and re.match(r"(?i)(NOTICE|LICENSE|COPYING)",path.name):
        runtime.append({"path":path.name,"sha256":digest(path)})
        notice_text.extend([f"\n--- Android NDK: {path.name} ---\n",path.read_text(errors="replace")])
inventory={
    "status":"manual_review_required",
    "compiled_sdk_files":[{"path":p,"sha256":digest(root/p)} for p in sorted(actual)],
    "ndk_header_paths":sorted(ndk_inputs),
    "notice_candidates":notices,
    "ndk_notice_candidates":runtime,
    "nonfree_paths_detected":False,
}
(report/"distribution-inventory.json").write_text(json.dumps(inventory,indent=2)+"\n")
(report/"draft-notices.txt").write_text("\n".join(notice_text)+"\n")
print(f"Recorded {len(actual)} SDK files, {len(ndk_inputs)} NDK headers and {len(notices)} notice candidates.")
