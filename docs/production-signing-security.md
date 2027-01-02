# Community APK signing and Play Protect review

DSRM's community Release APK uses the original community release keystore, not the Android debug keystore. The CI workflow restores it from the protected Actions secret `DSRM_RELEASE_KEYSTORE_BASE64`, with `DSRM_RELEASE_STORE_PASSWORD`, `DSRM_RELEASE_KEY_ALIAS` and `DSRM_RELEASE_KEY_PASSWORD`. The `DSRM_RELEASE_CERT_SHA256` repository variable pins the certificate fingerprint. The workflow verifies both the keystore certificate before the build and the signer on the resulting APK.

The community keystore is private signing material. Keep it outside the repository, restrict access, and maintain an encrypted offline backup. Never print credentials or key contents in CI logs. If the key, password, alias, or pinned fingerprint is missing or incorrect, the build must fail rather than use the debug keystore or generate a replacement. A signing-certificate change can make updates to legacy installations incompatible.

The release APK remains non-debuggable. A successful CI build does not mean the APK has been classified safe by Google. If Play Protect blocks a build, stop distribution of that affected artifact while investigating. Keep device protections enabled. If review establishes that the classification is incorrect, use Google's official developer appeal: https://developers.google.com/android/play-protect/warning-dev-guidance . Do not use a different signature or packaging strategy merely to evade a warning.

Review the exact signed APK, its SHA-256, dependencies, native code and bundled graphics drivers before distribution. Back up game saves and settings before any migration; do not uninstall or overwrite a user's existing data automatically.
