# Nexus handshake v1 — experimental progress

- Baseline Core main: 5fb8f8c0e7760dd14448cf37a5c3fb59479d0494; push Build passed.
- Server reference: RibasDEV22/DSRM-Server@b073c95ac51efe315e6c49d6454e08350448bc6e; Server tests passed.
- Core experimental libzt branch: 5baeaf4c04a4b8200ed84920fc4673305adbaa49; ARM64 probe CI passed.
- This change adds an isolated Java/JCA wire reference and a CI test with fixed synthetic Node.js HKDF-SHA256 and HMAC-SHA256 vectors. The vectors are test-only, not credentials. Android minSdk 29 supports the standard Base64 and JCA APIs used here.
- No gameplay call sites, lobby negotiation, developer authentication, native sockets, or WebRTC behavior changed. No experimental capability is advertised or enabled by this change.
- Validation gate: new Core CI must pass; Android runtime and device-to-device testing have not been performed. Next: design short-lived, single-use session grants bound to authorized identity, proof of possession, replay state and revocation before connecting the reference to network I/O. Prefer a reviewed established authenticated key exchange for production; the v1 reference alone has no forward secrecy and does not prove ZeroTier identity.
- No new environment variables or credentials required for these offline tests. Real private-network validation still needs an explicitly configured controller/network and approved test devices. Do not authorize unknown members.
- Key arrays are caller-owned; wipe on disposal. JCA/provider copies cannot be guaranteed erased. No key/proof logging.

## Packet codec foundation

Core 11c7662d6a7ac3252611778f14106b31ac9e30fc CI run 49614500271 passed, including the Java interoperability step. Server main e8637c61b61d164e9419749583e44d5407f224d8 CI run 49626675542 passed with dormant expiring single-use handshake grants.

New isolated NexusPacketCipher uses JCA AES-256-GCM with 128-bit tag and distinct directional keys. Wire: version u8=1, kind u8 (1 gameplay, 2 voice, 3 text, 4 control), sequence u64 big endian, plaintext size u16 big endian, ciphertext, 16-byte tag. The 12-byte header is AAD; nonce is four zero bytes followed by the sequence u64. Payload <=1152 bytes, wire <=1180 bytes. Exactly one codec instance for each fresh directional key pair; never reset counters or reuse keys across reconnect, role change, or transport switch. Stop at 2^20 packets per direction and require fresh session keys; a retransmission must reuse the already sealed bytes, never reseal with the same nonce. This cap is not a time-based key rotation policy. Replay window is 64 packets; state commits only after successful authentication; late older packets are dropped. It is synchronized and wipes owned key arrays on close (provider copies cannot be guaranteed erased).

Regression test includes an independent synthetic AES-GCM vector computed with Python cryptography, tamper/replay/reordering, direction, maximum size, nonce exhaustion and close. New CI pending at publication. No Android device test. No live routing, capability flag, WebRTC, developer authentication, controller configuration or credentials changed. Next gates: identity proof, reviewed authenticated key exchange, grant delivery and lifecycle, loss/congestion/backpressure and reliable channel semantics, libzt/JNI, RNM/voice/text and device testing. A packet codec alone is not a transport; do not activate it yet.
