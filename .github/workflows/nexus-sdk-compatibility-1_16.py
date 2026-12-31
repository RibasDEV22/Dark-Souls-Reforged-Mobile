"""Apply two exact API-only adaptations to a temporary pinned libzt checkout.

Never mutate tracked DSRM sources or checkout an unpinned core. No cryptographic
algorithm alterations, no new roots, no binary distribution.
"""
from pathlib import Path
import subprocess
import sys

SDK = "a707ea6ae0910efdc1125d04758c411e2e9ea4f9"
CORE = "fc5c3ec22090b5b2a0f274e863651fe9ca489bf4"

def git(path, *cmd):
    return subprocess.check_output(["git", "-C", str(path), *cmd], text=True).strip()

def replace_exact(data, old, new, count):
    if data.count(old) != count:
        raise RuntimeError("Unexpected SDK API context")
    return data.replace(old,new)

def main(root):
    if git(root,"rev-parse","HEAD") != SDK or git(root/"ext/ZeroTierOne","rev-parse","HEAD") != CORE:
        raise RuntimeError("Unexpected SDK/core revision")
    sources = {
        "src/Utilities.cpp":"c0ca78cf9ec064836f48f3f3c6391bc28d0dc38a",
        "src/NodeService.cpp":"036f40603b831278ff0ceaf628bf41395cc5fd51",
    }
    for relative, blob in sources.items():
        if git(root,"hash-object",relative) != blob:
            raise RuntimeError("Unexpected SDK source blob: " + relative)
    utilities=root/"src/Utilities.cpp"
    data=utilities.read_text()
    data=replace_exact(data,"#include <node/C25519.hpp>",
        '#include <node/ECC.hpp>\nstatic_assert(ZT_ECC_PUBLIC_KEY_SET_LEN == 64 && ZT_ECC_PRIVATE_KEY_SET_LEN == 64 && ZT_ECC_SIGNATURE_LEN == 96, "Expected non-FIPS type-0 identity ABI");',1)
    data=replace_exact(data,"C25519::","ECC::",4)
    data=replace_exact(data,"ZT_C25519_PUBLIC_KEY_LEN","ZT_ECC_PUBLIC_KEY_SET_LEN",9)
    data=replace_exact(data,"ZT_C25519_PRIVATE_KEY_LEN","ZT_ECC_PRIVATE_KEY_SET_LEN",7)
    service=root/"src/NodeService.cpp"
    node=replace_exact(service.read_text(),"_node = new Node(this, (void*)0, &cb, OSUtils::now());",
        "ZT_Node_Config config{};\n            _node = new Node(this, (void*)0, &config, &cb, OSUtils::now());",1)
    utilities.write_text(data)
    service.write_text(node)
    # Only these wrapper translation units are edited. Both default config
    # fields are zero, matching the upstream service construction defaults.
    actual=set(git(root,"diff","--name-only").splitlines())
    if actual != {"ext/ZeroTierOne",*sources}:
        raise RuntimeError("Unexpected compatibility diff")

if __name__=="__main__":
    main(Path(sys.argv[1]).resolve(strict=True))
