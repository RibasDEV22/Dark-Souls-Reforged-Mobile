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
