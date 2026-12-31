# Pinned libzt distribution review — partial, not an approval

Review date: 2026-12-15. Sources inspected at the exact commits used by
the ARM64 workflow (no claim about newer ZeroTier releases).

| Component / pin | Source evidence | Preliminary finding |
|---|---|---|
| libzt `a707ea6ae0910efdc1125d04758c411e2e9ea4f9` | [LICENSE.txt](https://github.com/zerotier/libzt/blob/a707ea6ae0910efdc1125d04758c411e2e9ea4f9/LICENSE.txt) | BSL 1.1 parameters specify Apache-2.0 change license, 2026-01-01 change date. Date has passed. |
| ZeroTierOne `c53c6bd9c320ea839c525972d8afba448a58606e` | [LICENSE.txt](https://github.com/zerotier/ZeroTierOne/blob/c53c6bd9c320ea839c525972d8afba448a58606e/LICENSE.txt) | BSL 1.1 parameters specify Apache-2.0 change license, 2025-01-01 change date. Date has passed. |
| lwIP `32708c0a8b140efb545cc35101ee5fdeca6d6489` | [COPYING](https://github.com/zerotier/lwip/blob/32708c0a8b140efb545cc35101ee5fdeca6d6489/COPYING) | BSD-3-clause-style terms; individual source copyright notices also need inventory. |
| lwIP contrib `4fd612c9c72dfcd1db6618bd59c1a17d9f5b55f8` | [Unix sys_arch.c](https://github.com/zerotier/lwip-contrib/blob/4fd612c9c72dfcd1db6618bd59c1a17d9f5b55f8/ports/unix/port/sys_arch.c) | The Unix port source carries BSD-3-clause-style terms; review included headers. |
| libnatpmp (vendored in ZeroTierOne pin) | [LICENSE](https://github.com/zerotier/ZeroTierOne/blob/c53c6bd9c320ea839c525972d8afba448a58606e/ext/libnatpmp/LICENSE) | BSD-3-clause-style terms. Built into libzt even though runtime port mapping is disabled in our bridge. |
| MiniUPnPc (same pin) | [LICENSE](https://github.com/zerotier/ZeroTierOne/blob/c53c6bd9c320ea839c525972d8afba448a58606e/ext/miniupnpc/LICENSE) | BSD-3-clause-style terms; linked by pinned CMake. |
| concurrentqueue (vendored in libzt pin) | [LICENSE](https://github.com/zerotier/libzt/blob/a707ea6ae0910efdc1125d04758c411e2e9ea4f9/ext/concurrentqueue/LICENSE.md) | BSD-2-clause-style terms; header-only. |
| prometheus-cpp-lite (vendored in ZeroTierOne pin) | [LICENSE](https://github.com/zerotier/ZeroTierOne/blob/c53c6bd9c320ea839c525972d8afba448a58606e/ext/prometheus-cpp-lite-1.0/LICENSE) | MIT; included in CMake search paths, transitive header use still to confirm. |
| http-client-lite (inside prometheus tree) | [LICENSE](https://github.com/zerotier/ZeroTierOne/blob/c53c6bd9c320ea839c525972d8afba448a58606e/ext/prometheus-cpp-lite-1.0/3rdpatry/http-client-lite/LICENSE) | MIT; actual linkage/header usage not yet determined. |

The pinned [CMake file](https://github.com/zerotier/libzt/blob/a707ea6ae0910efdc1125d04758c411e2e9ea4f9/CMakeLists.txt)
explicitly links ZeroTier core, lwIP, libnatpmp and MiniUPnPc into the
shared library. Disabling discovery/port mapping at runtime does NOT
remove those licenses. The Central API is disabled in this configuration,
so its optional CURL linkage is not requested. The two old joseph-henry
lwIP repository paths redirect; corresponding pinned trees and source
files were verified under zerotier/lwip and zerotier/lwip-contrib.

Open gates before binary redistribution:

* Verify actual compiled translation units and header dependency closure from
  the pinned NDK build, including copyright notices in individual crypto,
  lwIP and platform files, generated JNI and statically linked C++ runtime.
* Confirm license-change applicability for these exact versions, applicable
  source-file exceptions, Apache-2.0 notices and all third-party obligations.
  This is a technical inventory, not a legal clearance.
* Review security maintenance/CVEs of the old pinned source versions separately
  from licensing, and record whether supported replacement versions are needed.
* Generate a reproducible notices bundle for the actual binary inputs, include
  corresponding notices in the diagnostic distribution, and independently
  validate the package. No binary artifact currently leaves CI.

## Security compatibility gate (separate from licenses)

The libzt repository default branch still resolves to the same pinned 2024-11-07
commit at review time. The ZeroTierOne submodule commit is from 2023-08-21;
its [version.h](https://github.com/zerotier/ZeroTierOne/blob/c53c6bd9c320ea839c525972d8afba448a58606e/version.h)
identifies it as 1.12.0. The upstream [SECURITY.md](https://github.com/zerotier/ZeroTierOne/security)
lists 1.12.x as unsupported for security updates (1.14.x and 1.16.x supported);
the separate [compatibility overview](https://docs.zerotier.com/compatibility/)
has a more permissive supported-version statement. In either case, the first
1.12 point release from 2023 is not an adequate production security baseline
without a reviewed backport/upgrade and vulnerability assessment. Updating the
libzt repository alone does not update this submodule. Do not replace the
submodule blindly: assess SDK API/ABI changes with a separately pinned supported
revision and rerun ARM64, identity, packet and two-device tests. Keep the
diagnostic path separate from release until this gate is resolved.

## Updated candidate status — 2026-12-15

The official 1.14.2 and 1.16.2 pinned candidates compiled and linked the
ARM64 JNI bridge after the narrowly scoped 1.16 wrapper adaptation (CI
49641078203). The 1.16.2 root license manifest distinguishes MPL-2.0 code,
third-party ext/ terms and nonfree/ terms; see
[LICENSE.txt](https://github.com/zerotier/ZeroTierOne/blob/fc5c3ec22090b5b2a0f274e863651fe9ca489bf4/LICENSE.txt).
This is not a distribution approval. The private diagnostic build now
targets that exact version, retaining the original SDK audit and recording
the selected core, new private signing wrapper source hashes, CMake source
list and Ninja dependency metadata. Compare the built source/header
closure against the candidate's notices, review MPL covered-source and
other obligations, and review vulnerability maintenance before any binary
is shared. The proof route uses the upstream node's Identity::sign without
exporting its identity secret. See docs/NEXUS_SDK_COMPATIBILITY.md.

## Actual 1.16.2 ARM64 dependency evidence — 2026-12-16

The metadata artifact from run 49930861218 records 296 distinct SDK source/header inputs in Ninja's dependency closure. No path under nonfree/ appears in that closure. The selected core inputs include node/, osdep/, MiniUPnPc, libnatpmp and prometheus-cpp-lite; the SDK also includes lwIP, lwIP-contrib and concurrentqueue. The libzt shared library in that run was 14,508,424 bytes. This is evidence of compiled inputs, not a legal determination. The workflow now records hashes of the actual selected inputs and scoped notice candidates, including MPL and NDK metadata, and assembles a full private Release APK without uploading the binary. The APK is not cleared for public distribution: source/notice obligations, individual headers and security maintenance remain open. The network ID used by CI is a dummy, not a deployed network.
