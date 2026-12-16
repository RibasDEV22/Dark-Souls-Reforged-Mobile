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

## Room-bound ephemeral diagnostic — 2026-12-15

Prior Core main/foundation a97d6eccf44088f1ff04fff74a3d4a988f3a4caa
passed normal Build 49642761713 plus experimental 49642110734 and
candidate 49642110661. Server main 3184befb480a025d94733bad12c5ca2ed127f5eb
passed CI 49646161493 (actual loopback WebSocket room/identity/ephemeral
exchange, mocked controller and legacy signal regression).

The private diagnostic app now has a third mode: create/join a two-device
diagnostic lobby room, wait for a current host/ally generation, complete
native identity proof, independently generate an ephemeral X25519 key
with JCA, exchange only public keys through the trusted TLS master, check
the server-echoed room/link/role/identity/IP/key/nonce fields, and feed the
shared secret into the existing HKDF/HMAC + AEAD UDP diagnostic link.
The server does not receive the traffic key. Trust is placed in the
master's authenticated WSS key distribution, not protection against a
compromised master. Android API 33+ is required for this mode (platform
XDH support: https://developer.android.com/reference/javax/crypto/KeyAgreement
and https://developer.android.com/reference/java/security/KeyPairGenerator).
No new cryptographic dependency or game APK change; existing diagnostics
remain available on their previous API level. JCA private-key destruction
is best-effort; no private-key export. Test uses a short local deadline
anchored to offer send (not ready arrival), bounded by the server lease.
Room generation/state changes, revoke, WSS failure, native state loss,
stop or expiry stop UDP; a silent control outage is bounded by the
conservative lease, not guaranteed immediate detection. No automatic
migration, renewal or gameplay grants. Both devices must independently
report test success. Test ports and generated keys are not logged.

Local JVM: X25519 shared secret -> authenticated actual loopback UDP in
both directions for all three frame kinds; invalid/self/reused keys
rejected. Node/OpenSSL ↔ Java/JCA ephemeral key and HKDF/HMAC proof
interop passed. Prior identity, UDP and server-issued reference grant
regression also passed. CI compiles the private Android app and runs
these JVM and Node/Java tests. Physical Android/ZeroTier execution not
performed; no binary redistribution, legal clearance or production
enablement. No changes to current WebRTC/developer auth or infrastructure.

For the isolated server ONLY, opt in with `NEXUS_ROOM_DIAGNOSTICS=1`
(default absent/0) along with `NEXUS_IDENTITY_DIAGNOSTICS=1`,
`NEXUS_MODE=single`, `NEXUS_ZEROTIER_NETWORK_ID`,
`NEXUS_ZEROTIER_CONTROLLER` and `NEXUS_ZEROTIER_CONTROLLER_TOKEN`.
Read token remains server-side. Explicitly approve only the two known
test devices; never expose this diagnostic setting on the public master.
New Core ARM64 and APK CI pending. Full gameplay integration, TCP,
congestion control and real RNM/voice/text still require validation.

## Negotiated adaptive UDP feedback — 2026-12-15

Baseline Core main/foundation fc6c67e1468d0b318a6455d9260a5adae7384e9e:
CI 49647261369 and 49646706210 passed. Server main
b1ab37e61b59c39bdc2f9dc3fd3ecb08a92a9dc6, CI 49654782101: 66 tests
passed, no failures, including real lobby WebSocket version negotiation,
all old/new version combinations and malformed version rejection.

`nexus_pair_offer.udpVersion=2` is advertised by the new private room
diagnostic; the trusted master selects 2 only if both offers opt in.
Absent/1 remains old v1; unknown values fail. The selected v2 binds a
separate HKDF/proof context by appending ASCII `:udp2` to the fresh context
link ID; a mismatched v1/v2 handshake fails rather than silently accepting
traffic. No server grant, key or packet traffic is introduced. WebRTC,
manual UDP v1, directory and developer auth unchanged.

V2 keeps the existing encrypted packet header and AEAD/replay rules.
After mutual proof, a CONTROL payload of exactly 17 bytes (0xA2,
big-endian largest application-frame sequence u64, then u64 bitmap with
bit 0 representing largest) reports successful authenticated data
receipts. Never ACK proof/feedback frames; reject malformed/future,
duplicate, stale and non-ledger ACKs. 64-bit receiver window, fixed
16-slot sent ledger, no payload resend or queue. ACKs coalesced to at
most 20/s and both directions have independent congestion state.
Aggregate token bucket still 60 packets/s, v2 burst 2; data paced
at least 28ms apart (~35.7/s), initially 1 unacknowledged data packet,
up to 16 in flight. Additive increase on newly acknowledged packets
only; smoothed RTT and variance set pacing/timeout (initial 1s,
adaptive base 250ms–4s). Timeout halves the window once per flight,
doubles timeout up to 4s, and pauses new sends. Native local
backpressure reduces the window and adds retry delay. Three distinct
unacknowledged loss rounds stop data and close link on poll; no
retransmission with old nonces. The room's short WSS/controller lease
still provides an independent hard deadline. All packets are at most
1180 bytes at this codec layer, excluding overlay/underlay overhead.

This is a conservative low-volume experimental feedback algorithm, not
QUIC, standardized transport congestion control, a fairness claim or
a measured mobile performance result. Design reference: RFC 8085
https://www.rfc-editor.org/rfc/rfc8085.html (loss feedback and pacing).
CI runs actual host localhost UDP and deterministic in-memory
delay/reordering/loss using the real encrypted codec. Local JDK21 tests
passed 3 consecutive times (v2 including selective ACK, stale/malformed
ACK, no-feedback circuit breaker, recovery, real bidirectional UDP,
asymmetric mode failure). Existing v1 UDP, identity transcript and
Node/Java X25519 tests also passed. First impairment test caught multiple
reductions of one flight; corrected epoch accounting before commit.
The room diagnostic only reports v2 success if it receives authenticated
feedback and all three test-frame kinds. Core ad1b1a7bdf738afdfcad19d56a9a83e7ff732611
CI 49655349159 passed host JVM tests, ARM64/JNI and diagnostic APK.
No real phones/controller, public binary distribution or game migration.
No new configuration, credentials or authorization changes. Still
required: physical-device validation, TCP, real gameplay/voice/text
and RNM integration, further WAN fairness/latency and license review.

Recovered the prior successful build metadata and recorded the actual
[compiled SDK input inventory](NEXUS_COMPILED_LICENSE_INVENTORY.md) and
296-path manifest. This narrows the remaining notices/security gates
without claiming clearance or distributing binaries.

## Authenticated TCP diagnostic — 2026-12-15

Baseline Core main/foundation ccdbaaac61bed73f9dbd9407398e3ae6d9228e79:
main build 49655951769 and prior native diagnostic 49655349159 succeeded.
Server main 86a4e70e29d0ff2cdef8e4f14e3f273f44324c6c:
[CI 49656784937](https://github.com/RibasDEV22/DSRM-Server/actions/runs/49656784937)
passed all 69 tests, including the real lobby WebSocket negotiation,
mixed-transport rejection and existing UDP/WebRTC regressions.

The isolated diagnostic now has a separate **Test authenticated room + TCP**
button (API 33+). Both endpoints must select it, advertising
`transport: "tcp", tcpVersion: 1`; missing transport still means UDP,
and a mismatch revokes the pending pair rather than falling back.
TCP uses the same controller-verified endpoint and ephemeral X25519
exchange but appends `:tcp1` to the context link before deriving
directional AEAD/proof keys, separating it from UDP v1/v2. The host binds
its assigned private IPv4 and agreed port, accepts only the negotiated
peer IP and port, and closes its listener after accepting. The guest
binds its own assigned endpoint and connects nonblockingly. A process
holds at most one diagnostic transport at a time; node loss and shutdown
close both listener and stream. Guest retries are limited to the
pre-connection period; never reopen or retry encrypted records with the
same keys.

TCP framing is a two-byte big-endian ciphertext record length (28–1180
bytes) followed by the existing encrypted packet. Require contiguous
sequences and the first record to be the correct directional proof;
only accept application records after both proofs. One fixed pending
outgoing record, one bounded incoming record, partial nonblocking
reads/writes, no unbounded queue and no application retransmission:
TCP supplies reliability/congestion behavior. A 20ms minimum application
send interval additionally limits offered load. Connect/proof timeouts
are 3s each inside the original maximum 8s lease; incomplete records
time out after 2s. EOF, invalid length, tag, sequence, or control,
session/roster loss and expiry close the diagnostic. A successful
local result requires two received records of each of the three kinds
and all six outgoing records written to the TCP stack; this is not a
remote application delivery acknowledgment. Confirm both devices
independently.

Local host JVM regression: actual bidirectional loopback TCP connects
using SocketChannel with deliberately fragmented reads/writes and
would-block, real AES-GCM/max-sized records, fixed backpressure,
malformed frame, bad proof/tag, replay, sequence gap, unexpected
control, EOF and timeout/lease rejection passed. The native adapter is
included in the ARM64/JNI and separate APK build with required symbol
checks; verify the new commit's CI before promotion. No physical
Android/libzt stream runtime test performed. The local environment
does not contain JNI development headers; native build relies on CI.
No production transport selection, game traffic, capture, or deployment
changes. No new credentials: the same isolated server configuration
listed above applies, including the opt-in `NEXUS_ROOM_DIAGNOSTICS=1`
and read-only controller token stored exclusively on the isolated
server. No unknown device approved. Remaining gates: live private
controller and two-device TCP/UDP testing, reviewed dependency licenses,
actual RNM/voice/text transport and incremental directory integration,
long-lived lease renewal/revocation and gameplay regression before
any default enablement.

## Bounded legacy gameplay-frame bridge — 2026-12-15

Previous Core main/foundation 7cabbfbfb3882f7210d8a9f849e6a62f7b673289:
experimental native CI 49657651159 and main build 49700724467 passed.
Server main 8c985f17181a0b144ea8462645af71ff64cfe6a0:
[CI 49701318640](https://github.com/RibasDEV22/DSRM-Server/actions/runs/49701318640)
passed 71 tests, no failures, including actual lobby WebSocket TCP
game-frame negotiation, identity proof, authorization/revocation and
legacy WebRTC routing.

The existing adaptive multiplayer wire accepts 8192 bytes of body plus
an 8-byte D7 envelope. Its control/data serialization and constants
now use the standalone `AdaptiveFrameWire` helper (unchanged format,
flags, compression, routing, retries and receiver). This permits an
isolated Nexus bridge to carry the exact same bytes without rewriting
RNM messages or invoking game handlers. The new **Test authenticated
TCP game-frame bridge** mode requires API 33+, TCP v1 and explicit
mutual `gameFrameVersion: 1`; absent fields leave legacy modes intact,
mixed modes revoke rather than downgrade. Key/proof context appends
`:gf1` after `:tcp1`. No new settings/credentials or production
transport selection.

Each reassembled frame is 8–8200 bytes and must have the existing D7
envelope, valid kind, flags and positive sequence. A separate 10-byte
big-endian fragment header: magic 0x4e (u8), version 1 (u8), strictly
increasing logical message ID (u32, 1..1048576), total length (u16),
zero-based fragment index (u8), fragment count (u8). Each fragment has
exactly min(1142, remaining) bytes; all are authenticated by the TCP
link's directional AEAD. At most eight fragments, one complete pending
send and one partial receive (each <=8200 bytes); no interleaving,
unbounded queue, or partial delivery. Duplicate, gap, wrong kind,
invalid header/length/count and incomplete message after 2s close the
stream. The scope remains one peer/short lease (at most 8s); TCP provides
ordering and retransmission, not an application-level RNM ACK. This
bridge is NOT used over UDP, and does not turn replaceable snapshots
into production reliable traffic. Existing WebRTC paths remain selected.

The isolated app exchanges five synthetic byte-exact D7 frames each
direction: maximum-size reliable payload, packed-snapshot-envelope
fixture, ACK, PING, PONG. The payloads are synthetic, not real RNM
state/pose data. Neither real game handlers nor audio/text channels are
invoked; existing communication channel-specific authorization must
be preserved for their future integrations. Confirm independent test
results on both known approved physical devices.

Local host test uses actual bidirectional SocketChannel TCP with short
reads/writes and simulated would-block, the real platform X25519 exchange, HKDF context
and AEAD link (fresh test secrets never logged), golden legacy
envelope vectors, distinct context keys, eight bounded fragments,
single-message backpressure, duplicate/gap/invalid metadata/changed
length/wrong kind/invalid D7 and transmit/receive timeout rejection.
Passed three consecutive executions using JDK21 compiler module with
Java 17 source/target; local environment lacks the javac launcher and
Java 17 API stubs, so CI compiles with actual JDK17. Existing UDP v1/v2,
TCP, identity and Node/Java X25519 regression passed locally. New
ARM64/JNI, diagnostic APK and production APK CI must be checked for the
new commit; no physical Android/libzt stream execution performed.

Remaining: reviewed dependency/redistribution gates, real private
controller and two-device tests; session renewal/rekey/revocation for
long-lived gameplay, selective reliable vs replaceable delivery,
multi-peer lifecycle, connect the bridge to the established RNM
worker/receiver only behind explicit opt-in and verified leases;
separate voice/text authorization and media engine, incremental
directory client regression. Server flags from prior sections still
apply; no unknown devices authorized and no infrastructure deployed.

## Renewable authorization for one bounded TCP key epoch — 2026-12-15

Baseline Core main/foundation 6724581fd69cbda0a465e78fd7f8757b171825da:
experimental CI 49701743121 and production build 49702265667 passed.
Server main 06a45e6ce62ccd96be3c8c3546dec26972d01cb3:
[CI 49703956919](https://github.com/RibasDEV22/DSRM-Server/actions/runs/49703956919)
passed all 77 tests, including actual lobby WebSocket refresh proof,
mutual pair renewal and subsequent controller revocation. The read-only
controller is mocked in CI, not a live ZeroTier controller.

New explicit **Test renewable TCP game-frame session** mode, API 33+
and only the isolated approved pair. Both peers must offer TCP v1,
game-frame v1 and numeric lease v1; mismatch fails closed. The short
authorization TTL remains <=8s. The renewable key epoch has a hard
maximum of 60s, anchored at the initial offer, and the original AEAD
packet-count limit is unchanged. Append `:rl1` to the already distinct
TCP game-frame proof/key context. No key replacement or nonce reset
occurs during lease renewal. A new crypto epoch/rekey is still required
before this hard cutoff; neither permanent gameplay nor automatic
fallback is enabled.

The client uses a worker-owned lease and nonblocking WSS state machine
while continuing to poll TCP. After >=2.1s from receiving the grant
and with <=4.5s remaining, request a fresh controller-bound identity
challenge, sign with existing native identity, then send a bilateral
renewal vote. The old deadline never changes during challenge/proof/vote.
Only accept a matching current pair ID, lobby generation, exact next
sequence, fresh request nonce and integral TTL. Anchor to local request
send time, clamp to the original hard deadline, require real extension,
and refuse expired, duplicate, stale, unexpected or malformed responses.
Controller/WSS/roster loss, failed or missing proof, expired deadline
and hard limit close the stream. A single peer cannot renew the pair.
The control server still checks both members every ~3s (plus lookup
and sweep latency) and rechecks both again on renewal.

The renewable app diagnostic exchanges four distinguishable rounds of
five byte-exact synthetic D7 frames (including 8200-byte payload frames),
in the initial lease and after each of three confirmations. It never
calls real RNM handlers or captures voice/text, and each device must
report local success independently. Host JVM tests use actual encrypted
loopback TCP and X25519, advancing a deterministic authorization clock
and simulating WSS confirmations across three renewals, with data after
the original expiry and forced revocation closing the native-independent
socket. Reject incorrect pair/generation/nonce/sequence/TTL, replay,
missing vote, expiry, no extension and hard deadline. Four runs passed
locally (JDK21 compiler module, Java17 source/target); existing D7, TCP,
UDP, identity and Node/Java interop tests passed. New Android ARM64/JNI
and APK CI must be checked before promotion. No live-controller or
physical Android tests performed.

Still blocked for production: live private controller + two known
devices and legal SDK review; multi-peer native sockets, fresh key
epoch handover and a full current-room authorization path for ordinary
clients, routing reliable/replaceable RNM frames without delaying poses,
separate communication membership/voice/text and incremental directory
client regression. Current production WebRTC and developer auth remain
unchanged. No new config, secrets or device authorization. Configure only
the existing isolated server environment documented above; no public
master deployment or release APK inclusion until validation.

## Actual incremental directory client regression

The server already publishes revisioned snapshots and smaller deltas
to clients negotiating `directoryDelta:1` (legacy snapshots unchanged).
The actual MultiplayerClient receiver now delegates snapshot/delta
state to pure Java `RoomDirectoryState`, with atomic commit only after
the whole revision, removal/upsert, size and ordering checks succeed.
Require numeric integral JavaScript-safe revisions, exact base, strictly
new delta revision, <=600 rows/IDs, bounded nonempty IDs, no duplicate
or overlapping removals/upserts, no unknown removal/order IDs, and a
complete order on membership changes. A rejected update leaves the
previous directory intact and uses the existing rate-limited resync
request; a reconnect resets the revision baseline. Full snapshot resync
with the same revision remains valid. Existing legacy/LAN snapshots,
WebRTC routing, room admission, presence and developer auth are unchanged.
No new subscriptions or server configuration is introduced here.

The host JVM regression ran against the same reducer the real
MultiplayerClient calls: full snapshot, value-only update, skipped
revisions, add/remove/reorder, malformed and oversized deltas retaining
the old state, defensive copies, resync and fresh-process reconnect
passed. Add a small experimental-branch CI check and the same test in
the normal APK workflow. Server uses the established directory publisher;
its real lobby delta/resync regression remains in the 77-test passing CI.
This is client reducer validation, not Android UI or real device runtime
validation.
