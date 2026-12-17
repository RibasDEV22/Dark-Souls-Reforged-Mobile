# Nexus private-network connectivity probe

This is a standalone Android ARM64 developer diagnostic, not a gameplay transport.
It is built against the pinned libzt in the experimental workflow; binaries are
not published or packaged into the game. Complete dependency/license review
before redistributing either binary.

## What is tested

- Initialize one libzt node per process with an existing private app-owned
  identity directory (0700); never print the private identity.
- Wait for the node to become online, join an explicitly chosen private
  network, then wait for transport readiness and an assigned IPv4 address.
- Bind a nonblocking UDP socket to that assigned address, connect to a
  manually selected peer endpoint, exchange a fixed eight-byte test payload,
  and release socket/node resources. No arbitrary data or gameplay is accepted.
- CI verifies cross-compilation and linking, not actual Android execution.

## Device validation requirements

Use two developer-owned Android ARM64 test devices, on an isolated private
ZeroTier test network, with membership authorized through an independently
secured controller. Assign known virtual IPv4 addresses to the two nodes.
The probe must be run from a trusted development environment with a private
identity directory and the matching SDK library available to the dynamic linker.
Use the same directory for subsequent launches on each device but never share
or copy the identity between devices. The argument format is:
`nexus-probe PRIVATE_DIR NETWORK_HEX LOCAL_PORT PEER_IPV4 PEER_PORT`.
Each endpoint must specify the other endpoint's virtual address and port.
The first launch may time out until a controller authorizes that node.

Test both devices on Wi-Fi, then separate networks, then mobile data.
Record node-online and network-ready times, UDP results, and separately
measure route type, RTT, loss, CPU, and memory. A passed probe means
bidirectional delivery of a fixed payload, not proof of a direct route,
cryptographic peer authentication, or security against malicious members.

## Production gates

Keep `NEXUS_ZEROTIER_NETWORK_ID` unset on the production Master for now.
Keep WebRTC available until the authenticated room/link-bound transport,
private network enrollment/revocation, lifecycle management and Android
integration have been implemented and validated. Never reuse the probe's
untrusted test payload for gameplay or application authentication.

## JNI lifecycle bridge (experimental)

Baseline experimental branch 5baeaf4c04a4b8200ed84920fc4673305adbaa49, ARM64 CI run 49570384215 passed. Core main 50cad0a732364e68e38c6137f2165bca7911ba64 packet codec CI 49628008536 was in progress; no main changes in this step. Server main e8637c61b61d164e9419749583e44d5407f224d8 CI passed.

NativeNode.java and nexus_jni.cpp are a standalone diagnostic bridge; CMake and CI cross-build it against the same pinned SDK, generate JNI signatures via javac -h, verify ARM64/16 KiB ELF alignment and exports, and upload only metadata. No SDK or JNI binaries are distributed. Call load explicitly, then start with an existing app-owned absolute private identity directory and explicitly selected private network. The caller must verify network configuration and approval externally; the bridge does not authorize members or prove identity. Run all calls on a dedicated worker; poll periodically (e.g. 100–250 ms) to drive the 45s online / 90s network readiness deadlines. Polling deadlines are not SDK-call timeouts. A lost ready network returns to JOINING without restarting the node. Shutdown is terminal; SDK free requires process restart. Do not call shutdown on each gameplay session in a future integration; separate socket/link lifetime from node lifetime. Do not use this bridge alongside another libzt node in the same process. No private identity is returned or logged; public ID and assigned IPv4 are diagnostic only. Shutdown errors are not reported individually yet; process exit is the final cleanup boundary.

New CI pending; no Android runtime tests. Dependency license approval, verified controller enrollment/revocation, authenticated transport integration, native socket ownership and real-device testing remain gates. No new credentials required for cross-compilation. Keep production network ID unset and WebRTC/authentication unchanged.


## Integrated encrypted datagram path (2026-12-15)

Reconciles main 50cad0a732364e68e38c6137f2165bca7911ba64 (CI 49628008536 passed)
and foundation 8cd2d422444ea009dbfd5b03dca182c75f127b56 (CI 49628337605 passed).
Server main e8637c61b61d164e9419749583e44d5407f224d8, CI 49626675542 passed.

The experimental Java link now uses the exact main handshake and AEAD classes,
and its native socket adapter binds a connected libzt UDP socket to the assigned
private IPv4. One socket per node for now; opaque handles reject stale sends and
closes. Loss of readiness and node shutdown close the socket before node teardown.
Oversized UDP reads are discarded (1181-byte sentinel for a 1180-byte maximum).
Worker polling drives encrypted role proof exchange, replay rejection and
bidirectional gameplay/voice/text packet delivery. Tick regularly even when idle.
The 60 packets/s, burst 8 token bucket drops rather than queues when saturated;
it is fixed pacing, NOT adaptive congestion control or reliable transport.
The experimental key lease lasts at most five minutes, and peer proof must arrive
within 15 seconds. Closing a link erases mutable key material best-effort.

Local JVM regression used two real connected localhost UDP sockets, fresh
ephemeral grants, three bidirectional packet kinds at maximum payload,
pre-proof send rejection, replay/oversized rejection, pacing, wrong grant and
socket cleanup. Passed six consecutive runs with local JDK 21. CI repeats it on
JDK 17 and cross-compiles the JNI bridge; new CI result pending at commit.
This is NOT a libzt runtime test or evidence of physical Android connectivity.
The native datagram adapter has not been executed on devices.
No production lobby, WebRTC or developer authentication changes.

Before live testing: review dependency licenses, package the bridge only in an
opt-in private diagnostic build, establish private controller and explicit
device approval, integrate server grant delivery + identity possession and
active revocation. Server settings (server environment only):
`NEXUS_ZEROTIER_NETWORK_ID` (private 16 hex network ID),
`NEXUS_ZEROTIER_CONTROLLER` (local or central-legacy),
`NEXUS_ZEROTIER_CONTROLLER_TOKEN` (controller read token; secret, never in APK).
Local controller provider expects 127.0.0.1:9993 on the server itself.
Leave production unset; no live network credential used. TCP, congestion control,
RNM binding, reliable text and real-device test remain unvalidated.

## Private Android diagnostic APK

The branch integration 12ded8128e225fc0db5f91f0b234ae5b8e1da2e5 passed all
ARM64 CI steps (run 49637955000), including the host JVM UDP test and JNI export
verification. This follow-up builds a separate debug-only application
`com.dsrnative.nexus.diagnostic`, not the game APK. It uses the exact same
NativeNode, NexusDatagramLink, NexusHandshake and NexusPacketCipher sources.
The private identity directory is under Android no-backup app storage (0700).
Manually supplied private network ID, controller-assigned peer IPv4 and UDP
ports are used; only synthetic gameplay/voice/text frame kinds are exchanged.
The input grant is runtime-only; the UI does not save its fields, accepts no
intent-supplied credentials, and never logs the secret. Two approved devices
must use opposite roles and matching fresh test grant context; no live server
grant endpoint or identity proof is implied. Enter separate device-local ports
and the other device's port; the same port on both devices is also valid.
The test waits for network readiness, exchanges encrypted proof and reports
received frame counts; it shuts down on stop, timeout or activity destruction.
Restart the process before another test with a fresh grant.

CI compiles the debug APK with Gradle 8.7 and validates package ID, exact ARM64
libraries and DEX. It uploads metadata only; no APK or SDK binary is uploaded
until the license audit is completed. Local compilation after review uses
`gradle -p tools/nexus/android :app:assembleDebug -PnexusNativeDir=/private/native-dir`
where that directory contains `arm64-v8a/libzt.so` and `arm64-v8a/libnexus_jni.so`
from the pinned cross-build. No release variant is enabled. New APK build CI
pending at this update; no device runtime test claimed. Production Core and
server retain their established multiplayer and developer auth paths.

## Verified cross-repository milestone and security gate

Diagnostic APK build commit 3b493dff201e3edef58f31eacca9d6be7f27b905,
experimental CI 49638644246 **passed** (including APK packaging checks).
Server main a67ec58d4862e4b0603b34b25c1d02f979403ce8, CI 49638321433 passed.
Core main was fast-forwarded to the validated integration commit
12ded8128e225fc0db5f91f0b234ae5b8e1da2e5; community release build
49638680314 was still running at the time of this progress entry.

The optional offline cross-repository regression uses the real
DSRM-Server `createNexusSessionStore` API, not hand-built fixture keys.
The test passes a fresh ephemeral grant via private child-process stdin,
runs the Core Java engine across real UDP loopback sockets, captures the
Java role proofs via private IPC, confirms them in the server store, and
verifies rejection of unrelated connections and consumed-grant replay.
No grant or proof is printed, persisted, or supplied as an argument.
Passed locally with Node 24.24.0 and JDK 21 using the Server sources from
e8637c61 (the session store and handshake are unchanged in a67ec58).
To rerun after checking out both repositories:

```sh
classes="$(mktemp -d)"
javac -d "$classes" tools/nexus/NativeNode.java tools/nexus/NexusDatagramLink*.java \
  tools/nexus/ServerGrantInteropTest.java \
  android/app/src/main/java/com/dsrnative/app/NexusHandshake.java \
  android/app/src/main/java/com/dsrnative/app/NexusPacketCipher.java
node tools/nexus/test-issued-grant.mjs /path/to/DSRM-Server "$classes"
rm -rf "$classes"
```

CI compiles the interop test and checks the Node script syntax; it cannot
run the cross-repository test without a Server checkout (no cross-repo
credential configured). The single-repo UDP test still runs on every
experimental workflow. The native adapter and APK were compiled, not run
on Android hardware.

Security audit: see [LICENSE_REVIEW.md](LICENSE_REVIEW.md). Pinned libzt
includes ZeroTierOne 1.12.0 (2023), whose series the upstream security
policy no longer lists as supported. It is a diagnostic baseline only.
Do not ship this SDK pin or open the overlay to players until an upgraded,
reviewed native dependency and full identity/revocation path are validated.

## Native identity diagnostic mode

See [SDK compatibility progress](../../docs/NEXUS_SDK_COMPATIBILITY.md).
The separate SDK candidate CI passed both 1.14.2 and adapted 1.16.2
(49641078203); only the experimental build selects 1.16.2. The normal
release APK remains SDK-free. The diagnostic can now enter a trusted
isolated WSS lobby URL and select **Test controller identity proof**.
It waits for the private node network, signs the server's challenge
inside the SDK using the existing node identity, and verifies a fresh
controller recheck. No manual grant or peer endpoint is needed for this
diagnostic mode. No private identity is exported and no link grant is
issued. The test deliberately closes its socket and node on completion.
Physical device and live-controller execution are still pending; no APK
or native binary is attached to CI artifacts. The UDP test mode remains
separate and requires a fresh synthetic grant on both devices.

### Automated two-device room diagnostic (API 33+)

On a reviewed private build and separately configured isolated WSS server
(see docs/NEXUS_SDK_COMPATIBILITY.md), both explicitly approved devices
enter the private network ID, trusted WSS lobby URL, same test-room
password and their own UDP listening port (1024–65535); select opposite
Host/Guest roles. Host starts "Test authenticated room + UDP" and shares
only its displayed test room ID through a trusted channel. Guest enters
that room ID and starts the same mode. The server checks the existing
two-player diagnostic room/link, verifies fresh controller-bound
identity and exchanges ephemeral X25519 public keys and controller IPv4
endpoints. The client derives the shared secret locally, with no manual
grant or peer IP entry. Existing identity-only and manual UDP diagnostics
remain separate. Both devices must report all three frame types received
and sent. The test lease is deliberately short and terminal, and the
native process must be restarted before retry. On Android below API 33 the
new mode fails closed. This is not a production multiplayer migration.

### Adaptive UDP v2

Room diagnostics now negotiate adaptive UDP when both clients advertise
version 2; mixed or old peers remain v1. For v2, the app reports ACK
count, timeout count and the smoothed round-trip estimate after sending
and receiving the three diagnostic frame kinds. The feedback itself
is authenticated, rate-limited, and never sent to the Server. Missing
ACKs reduce send pressure; three separate feedback-loss rounds stop
the link. No game traffic, media capture or production enablement.
See docs/NEXUS_SDK_COMPATIBILITY.md for the bound packet format, limits
and remaining validation. Tests run on the host JVM and CI, not on phones.

### Authenticated private TCP v1 (explicit opt-in)

Both devices use the same isolated room procedure above, but select
**Test authenticated room + TCP** and enter their respective local TCP
ports. Do not mix the UDP and TCP buttons: the master rejects mismatched
modes. The TCP listener is restricted to the negotiated private peer
endpoint; the stream uses independent directional AES-GCM keys and
mutual proof, bounded length-prefixed records, short lease and frame
timeouts, and a single pending record. TCP itself handles reliability
and congestion; the diagnostic does not resend or buffer game traffic.
Each device must independently report six received test records and
six records flushed to its TCP stack. No new server settings or default
enablement. Restart the application process before running another
test. Host JVM tests use real loopback TCP with forced partial I/O;
actual Android/ZeroTier runtime validation remains pending. See
[SDK compatibility progress](../../docs/NEXUS_SDK_COMPATIBILITY.md).

### TCP game-frame bridge (API 33+, explicit diagnostic)

Both devices choose **Test authenticated TCP game-frame bridge** in the
private room procedure. The isolated server must support
`gameFrameVersion: 1`; selecting a raw TCP or UDP test on one device
does not silently downgrade this mode. The bridge transports the
existing D7 envelope (8–8200 bytes) in authenticated, bounded pieces
through the TCP link. The synthetic test uses the same envelope builder
as the existing adaptive multiplayer path, in both directions:
maximum reliable body, packed-snapshot envelope, ACK, PING and PONG.
Byte-exact local validation does not execute actual RNM functions, send
chat messages or capture audio. The existing WebRTC game path remains
the default. Both devices must independently display success, including
the maximum-size frame, then close the test. No additional server
credentials; use only the explicitly approved isolated pair and the
same short lease. See [SDK compatibility progress](../../docs/NEXUS_SDK_COMPATIBILITY.md).

### Renewable TCP game-frame session (API 33+, isolated)

Both approved devices choose **Test renewable TCP game-frame session**
and use the same private room procedure. This requires a server that
supports explicit lease v1. The test keeps the original authenticated
TCP stream across three short mutual authorization renewals, each using
a new identity possession challenge and fresh controller confirmation.
It exchanges 20 exact synthetic D7 frames per device and closes. The
original key epoch cannot exceed 60s or the existing packet limit.
An expired authorization cannot be renewed. No real RNM handlers, audio
capture, chat, automatic fallback, or release activation. See
[SDK progress and remaining gates](../../docs/NEXUS_SDK_COMPATIBILITY.md).

### Native multi-peer foundation

The JNI TCP bridge now reserves up to four independent connection handles on distinct local ports. Closing or failing one handle does not close its siblings; losing the node's network closes all handles. UDP diagnostics remain exclusive. Game control advertises the versioned multi-peer capability, uses one identity proof for up to two pair leases, assigns distinct local ports, and routes pair responses by generation. Older servers stay on the single-peer path. The server currently allows two simultaneous pair grants globally; remaining peers use the existing transport. Physical multi-device validation is pending. The native host regression checks slot capacity, port conflicts, stale handles and isolated cleanup.

Epoch overlap is negotiated explicitly. A replacement is requested before the old key deadline with a distinct local port and fresh keys; the transport promotes it only after authenticated readiness. The old path drains for up to 1.5 seconds, with D7 sequence/ACK state preserved and per-epoch cancellation. Without overlap support or on failure the existing fallback remains available.

Device enrollment: the multiplayer diagnostic report displays the local public Node ID while the SDK waits for authorization or connectivity. Approve that node using the network controller's normal administrative flow. Joining no longer becomes terminal merely because authorization has not arrived; gameplay stays on the existing transport until the SDK is ready and proof succeeds. Initialization or SDK errors still fail closed.

Nexus fallback: links that negotiate both Nexus and adaptive relay keep the existing relay capability independently of Nexus. The adaptive worker requests a relay if Nexus and relay are unavailable, and renews any established relay. Initial eager relay assignment remains limited to non-Nexus links; direct WebRTC remains available. Explicit P2P-only links still do not request a relay. Device validation pending.

### Exclusive global gameplay validation

An APK built with `nexusNativeDir` now uses Nexus only for global gameplay: it never initializes a gameplay WebRTC peer, accepts gameplay SDP/ICE or relay assignment, or sends/receives legacy game frames. A failed or unavailable Nexus session remains disconnected; both devices need the SDK, compatible server, authorized network and supported peer count. The local diagnostic shows exclusive mode and the current measured route. LAN and the separate communication subsystem are unchanged. Ordinary public CI APKs still omit the SDK, so their legacy gameplay remains available until dependency distribution and deployment gates are cleared. A successful ordinary APK session does not validate Nexus.
