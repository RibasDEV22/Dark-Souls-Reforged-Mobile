# Supported ZeroTier core compatibility experiment

2026-12-15 — Previous Core main integration 12ded8128e225fc0db5f91f0b234ae5b8e1da2e5
community CI 49638680314 passed; foundation ba386e63d30fa437eecd9d31ed88115e77317bba
CI 49639361788 passed; Server main a67ec58d4862e4b0603b34b25c1d02f979403ce8
CI 49638321433 passed.

The pinned public libzt HEAD is not itself a supported ZeroTierOne security
baseline. It contains ZeroTierOne 1.12.0. The new, independent experimental
workflow attempts the unchanged SDK wrapper against two exact alternative
core revisions:

- [1.14.2](https://github.com/zerotier/ZeroTierOne/tree/185a3a2c76e6bf1b1c0415871f43076638eb007c)
  — observed BSL parameters designate Apache-2.0 change license, 2026-01-01
  date. Source/file and transitive notices still require review.
- [1.16.2](https://github.com/zerotier/ZeroTierOne/tree/fc5c3ec22090b5b2a0f274e863651fe9ca489bf4)
  — root [LICENSE.txt](https://github.com/zerotier/ZeroTierOne/blob/fc5c3ec22090b5b2a0f274e863651fe9ca489bf4/LICENSE.txt)
  distinguishes MPL-2.0-covered files, ext/ third-party files and separate
  nonfree/ terms. Do not assume a uniform license; review the actual
  binary inputs, corresponding covered-source availability and notices.

The candidates are fetched in temporary CI checkouts only. No repo gitlink,
default SDK pin, game APK, server settings or production capability is changed.
Both attempts run independently and capture compiler failures as evidence,
alongside baseline license hashes, candidate revision and license hashes.
Successful builds additionally link the existing JNI bridge and verify ARM64
ELF and 16 KiB alignment. Only metadata/logs are uploaded. No candidate binary
is distributed or executed on devices. Even successful compatibility does
not imply support, vulnerability clearance, license compliance, or runtime
compatibility. The CI result is pending at publication.

The next step after compilation is to review failures or the actual compiled
source/header closure, select a supported candidate under reviewed terms,
and run private controller and Android two-device tests. Experimental
capabilities remain disabled. No paid infrastructure or credentials required.

## First candidate result (run 49640118933)

* ZeroTierOne **1.14.2 passed** the unchanged ARM64 libzt build, existing JNI
  link and ELF/alignment checks. This is a viable compatibility candidate;
  not an approval for distribution or live use.
* ZeroTierOne **1.16.2 failed** in two wrapper translation units:
  `src/Utilities.cpp` included the removed `node/C25519.hpp`, and
  `src/NodeService.cpp` invoked the old four-parameter Node constructor.
  The newer core uses ECC naming and requires ZT_Node_Config. The upstream
  service constructs the config with both flags disabled. The follow-up
  narrowly adapts the wrapper only in the temporary 1.16.2 CI checkout:
  rename the API and key-length symbols (compile-time assert type-0 sizes)
  and supply zero-initialized config. It validates the exact original SDK
  blob hashes and checks that no other source files were changed. No
  upstream core source is modified. 1.14.2 remains an unmodified comparator.

The adapted experiment must pass CI independently before further promotion.
No live controller, device execution, or new SDK binary distribution occurred.
