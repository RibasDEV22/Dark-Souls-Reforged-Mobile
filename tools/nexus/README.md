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
