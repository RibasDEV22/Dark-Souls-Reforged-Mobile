# Security and production signing

DSRM is an unofficial community project. Keep Google Play Protect enabled. Do not distribute a flagged build until its cause has been investigated. Report suspected vulnerabilities privately to the maintainer; never include keys, saves, credentials or other private user data in public issues.

## Build identity

GitHub Actions builds a non-debuggable community APK with `assembleRelease` and the legacy public test key. CI verifies the certificate, records the APK SHA-256, and assigns an increasing version code. It uploads a build artifact for review. Publishing an official GitHub release is a separate action.

Anyone with the public test key can sign an APK with the same identity. Compare the exact APK against the SHA-256 published through the project's official GitHub release. A privately controlled signing key is required for the Android signature to authenticate the maintainer.

## Updates

The launcher checks stable release metadata from the official GitHub repository and opens the release page on request. Players download the APK there and Android validates the package at installation. CI rejects APKs requesting package installation permissions.

A future switch to a privately controlled certificate can affect in-place updates. Test save and settings backup and restoration before migrating existing installations.

## Before publishing

Audit the exact signed artifact and its dependencies, native runtime, GPU drivers, storage permissions, microphone access and updater. The workflow summary lists the actual packaged permissions for review. Test clean installation and saved-game migration on supported Android devices. Keep warnings enabled and submit a genuine false-positive appeal to Google only after the security review, with the exact APK hash and truthful functionality details.
