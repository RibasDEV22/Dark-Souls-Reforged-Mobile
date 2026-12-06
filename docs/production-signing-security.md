# Production signing and Play Protect review

The existing development APKs use the same publicly available test keystore. Treat that certificate as compromised: it cannot prove that an APK came from this project. Debug builds are for controlled development, not public releases.

A production release must use a unique private keystore, held outside this repository, with restricted access and a secure offline backup. The Gradle release build accepts the following environment variables (never commit their values or paste them into issue comments): DSRM_RELEASE_KEYSTORE, DSRM_RELEASE_STORE_PASSWORD, DSRM_RELEASE_KEY_ALIAS, DSRM_RELEASE_KEY_PASSWORD. Release signing fails without a private keystore instead of falling back to the legacy key. A trusted maintainer must verify the resulting certificate fingerprint, APK SHA-256, dependencies and native libraries before any distribution.

Changing the signing certificate can make updates to legacy installations incompatible. Plan and test a migration with save backups; do not uninstall or overwrite a user's existing data automatically. Do not change the application ID to work around security classifications.

The updater currently validates the official GitHub release digest, package name, build ordering and matching installed signing certificates. The legacy certificate is not a sufficient trust anchor. Existing development builds must not be represented as production releases. Review the updater, broad storage permission, package installation permission, native code and bundled graphics drivers before a production rollout.

A successful CI build does not mean the APK has been classified safe by Google. If Play Protect blocks a build, stop distribution of that affected artifact while investigating. Keep device protections enabled. If review establishes that the classification is incorrect, use Google's official developer appeal: https://developers.google.com/android/play-protect/warning-dev-guidance . Do not use a different signature or packaging strategy merely to evade a warning.

Production signing has not yet been configured or validated on this repository; a private key and a reviewed release are required.
