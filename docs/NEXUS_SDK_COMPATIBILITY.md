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

## Adapted candidate result and private diagnostic selection

Commit b976191d3347b697dc1158da66b539f2eb8f12bf, run 49641078203:
both 1.14.2 (unchanged wrapper) and 1.16.2 (two exact API adaptations)
passed the ARM64 shared-library, JNI link and 16 KiB ELF checks. This
removes the compile-compatibility blocker, not the legal/security/runtime
gates. 1.16.2 is now selected **only for the branch's private diagnostic
CI build** at its exact commit. The original upstream gitlink is still
recorded by the baseline audit; the workflow then records selected
submodules, wrapper diff and source hashes. No normal game APK ships
libzt. Candidate report and diagnostic artifact contain metadata only.

A private domain-bound SDK signing extension uses the existing native
node's upstream Identity::sign method directly. It validates the exact
network/node/domain transcript, requires a ready network, and returns only
the 96-byte type-0 signature. It does not call the secret-export API or
serialize the node identity. Original wrapper blob hashes are explicitly
checked before adapting files in a temporary checkout. No upstream core
source changes and no extra signing key are required.

Server main 300f516863a5ab811a8199192fed5df18d808d70, CI 49640682705
passed the actual opt-in WebSocket route with a mocked controller and
Node/OpenSSL signature validation. Core diagnostic app now includes the
corresponding real client path: connect to an explicitly entered trusted
WSS endpoint only after private network readiness, request fresh
challenge, sign it inside the SDK via JNI, send the proof and require
another fresh controller check. The short lease is intentionally closed
at diagnostic completion; no gameplay credentials are issued. Java and
Node transcript hashes match for the fixed nonsecret vector, and strict
encoding is checked. New ARM64/diagnostic APK CI pending.

Live test remains blocked by reviewed distribution and isolated controller
configuration. Existing public Server can remain unchanged; do not enable
diagnostics in production. In isolated server environment only:
`NEXUS_MODE=single`, `NEXUS_ZEROTIER_NETWORK_ID`,
`NEXUS_ZEROTIER_CONTROLLER`, `NEXUS_ZEROTIER_CONTROLLER_TOKEN` and
`NEXUS_IDENTITY_DIAGNOSTICS=1` (default 0). Token stays exclusively
server-side; the diagnostic app receives only the network ID and trusted
WSS URL. The private node identity stays in no-backup app storage.
No physical device execution, live controller proof or license clearance
has been performed. No new infrastructure or paid resources used.
