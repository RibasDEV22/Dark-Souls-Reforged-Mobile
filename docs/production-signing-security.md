# Production signing and Play Protect review

The existing development APKs use the same publicly available test keystore. Treat that certificate as compromised: it cannot prove that an APK came from this project. Debug builds are for controlled development, not public releases.

The current community Release APK is non-debuggable and uses the public test keystore. For publisher authentication, a production release needs a unique private keystore, held outside the repository with restricted access and a secure offline backup. Keep credentials in CI secrets and verify the resulting certificate fingerprint, APK SHA-256, dependencies and native libraries before distribution.

Changing the signing certificate can make updates to legacy installations incompatible. Plan and test a migration with save backups; do not uninstall or overwrite a user's existing data automatically. Do not change the application ID to work around security classifications.

The updater checks stable GitHub release metadata and opens the official release page. Android handles APK installation. Review broad storage permission, native code and bundled graphics drivers alongside the exact signed APK before a production rollout.

A successful CI build does not mean the APK has been classified safe by Google. If Play Protect blocks a build, stop distribution of that affected artifact while investigating. Keep device protections enabled. If review establishes that the classification is incorrect, use Google's official developer appeal: https://developers.google.com/android/play-protect/warning-dev-guidance . Do not use a different signature or packaging strategy merely to evade a warning.

Production signing has not yet been configured or validated on this repository; a private key and a reviewed release are required.
