# Nexus handshake v1 — experimental progress

- Baseline Core main: 5fb8f8c0e7760dd14448cf37a5c3fb59479d0494; push Build passed.
- Server reference: RibasDEV22/DSRM-Server@b073c95ac51efe315e6c49d6454e08350448bc6e; Server tests passed.
- Core experimental libzt branch: 5baeaf4c04a4b8200ed84920fc4673305adbaa49; ARM64 probe CI passed.
- This change adds an isolated Java/JCA wire reference and a CI test with fixed synthetic Node.js HKDF-SHA256 and HMAC-SHA256 vectors. The vectors are test-only, not credentials. Android minSdk 29 supports the standard Base64 and JCA APIs used here.
- No gameplay call sites, lobby negotiation, developer authentication, native sockets, or WebRTC behavior changed. No experimental capability is advertised or enabled by this change.
- Validation gate: new Core CI must pass; Android runtime and device-to-device testing have not been performed. Next: design short-lived, single-use session grants bound to authorized identity, proof of possession, replay state and revocation before connecting the reference to network I/O. Prefer a reviewed established authenticated key exchange for production; the v1 reference alone has no forward secrecy and does not prove ZeroTier identity.
- No new environment variables or credentials required for these offline tests. Real private-network validation still needs an explicitly configured controller/network and approved test devices. Do not authorize unknown members.
- Key arrays are caller-owned; wipe on disposal. JCA/provider copies cannot be guaranteed erased. No key/proof logging.
