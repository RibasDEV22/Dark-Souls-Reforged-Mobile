# Security and production signing

DSRM is an unofficial community project. Keep Google Play Protect enabled. Do not distribute a flagged build until its cause has been investigated. Report suspected vulnerabilities privately to the maintainer; never include keys, saves, credentials or other private user data in public issues.

## Build identities

- Pull requests, issue-triggered builds, other refs and untrusted actors generate **development-only** APKs using the legacy public test key. They must never be distributed as production releases. Automatic updates are disabled in these builds.
- Owner pushes to **main** build privately signed production candidates with `assembleRelease`. The owner can also use **Build → Run workflow** on **main**, with **production** checked by default. No release is automatically published. If production credentials are absent, the release build fails closed.
- Set repository Actions secrets `DSRM_RELEASE_KEYSTORE_BASE64`, `DSRM_RELEASE_STORE_PASSWORD`, `DSRM_RELEASE_KEY_ALIAS`, `DSRM_RELEASE_KEY_PASSWORD`. Set the repository Actions variable `DSRM_RELEASE_CERT_SHA256` to the independently verified SHA-256 fingerprint of the production signing certificate (hex with or without colons). Never commit signing material. Keep an encrypted offline backup.
- Obtain the public fingerprint locally using `keytool -list -v -keystore DSRM-Release.jks -alias dsrm-release`; copy the SHA256 certificate fingerprint, not the file checksum. Do not share passwords or the private keystore.
- CI checks that the key's certificate and final APK match the registered fingerprint, rejects the legacy certificate, verifies the APK signature and records the file hash. Missing credentials stop the production build; they never cause a debug fallback.
- Production version codes increase with the Build workflow run number and attempt. Local production builds require a deliberately chosen higher version code and must not be published ahead of the CI sequence.

## Migration and updates

Android will normally reject an in-place upgrade from the legacy test certificate to the new production certificate. Back up all game saves and settings before removing the old application; verify backup and restore on a test device first. Do not disable Android protections or attempt to bypass its signature checks.

The updater accepts non-prerelease GitHub releases only, validates the official asset URL, SHA-256, package, build ordering, strictly increasing Android version code and installed signing certificate, and rejects debuggable candidates. The Android system installer still requires user consent. Private signing is not a security certification or a guarantee against a Play Protect warning.

## Before publishing

Audit the exact signed artifact and its dependencies, native runtime, GPU drivers, storage permissions, microphone access and updater. The workflow summary lists the actual packaged permissions for review. Test clean installation and saved-game migration on supported Android devices. Keep warnings enabled and submit a genuine false-positive appeal to Google only after the security review, with the exact APK hash and truthful functionality details.
