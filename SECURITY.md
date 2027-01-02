# Security and production signing

DSRM is an unofficial community project. Keep Google Play Protect enabled. Do not distribute a flagged build until its cause has been investigated. Report suspected vulnerabilities privately to the maintainer; never include keys, saves, credentials or other private user data in public issues.

## Build identity

GitHub Actions builds a non-debuggable community APK with `assembleRelease`, signed with the project's original community release keystore. The keystore and its credentials are supplied through the protected Actions secrets `DSRM_RELEASE_KEYSTORE_BASE64`, `DSRM_RELEASE_STORE_PASSWORD`, `DSRM_RELEASE_KEY_ALIAS` and `DSRM_RELEASE_KEY_PASSWORD`. The registered `DSRM_RELEASE_CERT_SHA256` repository variable pins the expected certificate. CI rejects the Android debug certificate and verifies the final APK signer before uploading the APK as an Actions artifact. Publishing an official GitHub release is a separate action.

The community keystore must remain private and backed up securely. Never commit it or print its contents or passwords in logs. A build must fail closed when the original key or its registered fingerprint is unavailable; it must never silently fall back to a debug keystore or generate a replacement key.

## Updates

The launcher checks stable release metadata from the official GitHub repository and opens the release page on request. Players download the APK there and Android validates the package at installation. CI rejects APKs requesting package installation permissions.

The community release certificate is part of the app's update identity. Do not replace it casually: a different signer can make in-place updates incompatible. Keep a secure backup of the original keystore and test save/settings restoration before any planned migration.

## Before publishing

Audit the exact signed artifact and its dependencies, native runtime, GPU drivers, storage permissions, microphone access and updater. The workflow summary lists the actual packaged permissions for review. Test clean installation and saved-game migration on supported Android devices. Keep warnings enabled and submit a genuine false-positive appeal to Google only after the security review, with the exact APK hash and truthful functionality details.
