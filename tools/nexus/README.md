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
