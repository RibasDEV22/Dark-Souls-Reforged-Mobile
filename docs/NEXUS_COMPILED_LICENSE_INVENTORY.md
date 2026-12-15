# Actual ARM64 SDK input inventory (technical audit; not redistribution approval)

2026-12-15. Evidence retrieved from the metadata-only
[run 49646706210](https://github.com/RibasDEV22/DSRM-Core/actions/runs/49646706210)
on fc6c67e1468d0b318a6455d9260a5adae7384e9e, artifact
16930757337 (nexus-libzt-report). The artifact contains no binary. This
is the prior successfully built diagnostic, not a new physical test or
a claim about arbitrary ZeroTier releases.

Pinned libzt a707ea6ae0910efdc1125d04758c411e2e9ea4f9; selected embedded
ZeroTierOne fc5c3ec22090b5b2a0f274e863651fe9ca489bf4 (1.16.2); lwIP
32708c0a8b140efb545cc35101ee5fdeca6d6489 and contrib
4fd612c9c72dfcd1db6618bd59c1a17d9f5b55f8. NDK 26.1.10909125.

Extracted the actual compiler dependency closure from Ninja's
`compiled-dependencies.txt` rather than assuming every vendored
dependency is linked. Normalized SDK paths once, sorted, preserving
relative path and newline format in
[NEXUS_COMPILED_INPUTS.txt](NEXUS_COMPILED_INPUTS.txt).
112 distinct planned translation units exactly match the 112 distinct
observed C/C++/assembly source paths. There are 296 unique SDK source
and header paths total and 848 unique external NDK include paths.
Ninja dependency appearance indicates compile input, not proof of every
symbol surviving the final link.

| Component in actual SDK inputs | Paths | Source/license evidence |
|---|---:|---|
| libzt src/include | 17 | [Pinned wrapper license](https://github.com/zerotier/libzt/blob/a707ea6ae0910efdc1125d04758c411e2e9ea4f9/LICENSE.txt); prior BSL change parameters review in tools/nexus/LICENSE_REVIEW.md; adapted wrapper source hashes in artifact |
| ZeroTierOne core (node/osdep/include/version) | 90 | [1.16.2 license manifest](https://github.com/zerotier/ZeroTierOne/blob/fc5c3ec22090b5b2a0f274e863651fe9ca489bf4/LICENSE.txt) points to MPL-2.0 outside ext/nonfree; individual notices still matter |
| MiniUPnPc | 29 | [Pinned BSD-style license](https://github.com/zerotier/ZeroTierOne/blob/fc5c3ec22090b5b2a0f274e863651fe9ca489bf4/ext/miniupnpc/LICENSE) |
| libnatpmp | 4 | [Pinned BSD-style license](https://github.com/zerotier/ZeroTierOne/blob/fc5c3ec22090b5b2a0f274e863651fe9ca489bf4/ext/libnatpmp/LICENSE) |
| prometheus-cpp-lite | 16 | [Pinned MIT license](https://github.com/zerotier/ZeroTierOne/blob/fc5c3ec22090b5b2a0f274e863651fe9ca489bf4/ext/prometheus-cpp-lite-1.0/LICENSE); actual core and simpleapi headers |
| lwIP | 136 | [Pinned COPYING](https://github.com/zerotier/lwip/blob/32708c0a8b140efb545cc35101ee5fdeca6d6489/COPYING); review file-specific notices |
| lwIP contrib Unix port | 3 | [Pinned sys_arch.c](https://github.com/zerotier/lwip-contrib/blob/4fd612c9c72dfcd1db6618bd59c1a17d9f5b55f8/ports/unix/port/sys_arch.c); two arch headers |
| concurrentqueue | 1 | [Pinned license](https://github.com/zerotier/libzt/blob/a707ea6ae0910efdc1125d04758c411e2e9ea4f9/ext/concurrentqueue/LICENSE.md) |

The selected ZeroTierOne manifest and three actual ext license files were
re-read at the selected revision. No nonfree directory path appears in
the observed compiler inputs, nor the Prometheus nested HTTP client
headers. This does NOT certify absence of nonfree code/terms elsewhere
or cover generated, static linker, Java dependencies, or other files.
For example, the observed Poly1305.cpp carries a public-domain source
notice and AES_armcrypto.cpp carries an MPL-2.0 source notice; review
individual crypto and all other source/header notices rather than
assuming the root covers every case.

ELF DT_NEEDED in the artifact: libandroid.so, liblog.so, libm.so,
libdl.so, libc.so. The build sets c++_static, so DT_NEEDED alone does
not inventory the statically linked runtime. The diagnostic APK is
an ARM64 debug-only package, 4,505,978 bytes; libzt.so was
14,508,424 bytes before APK compression/packaging. No binary was
distributed by this audit.

Integrity anchors (SHA-256):
- metadata ZIP: 53457ee62cc3e6842d87d42263432a19d5c7ba09e1fe0eb68e28134cdba97679
- compiled-dependencies.txt: b5aa0a2170392edf5891aebc0aca79aa1b3c956a5ee912e462c275457a2308bf
- normalized SDK inputs: b135a97a739645c23b7f164a6640d9e2e6c305f93fd503f453ce8c0fbf7383bf

Remaining gates: collect per-file notices and corresponding MPL source/
modification availability, audit static runtime/NDK and Java package
dependencies (including OkHttp), verify exact final linked inputs,
review security issues/backports, assemble and validate the notices
bundle and have distribution terms independently reviewed. No external
controller, credentials, known-device approvals or infrastructure
changes were made. No device run or license clearance is claimed.
