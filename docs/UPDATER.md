# Reforged Updater — release notifications

The launcher checks the official GitHub releases API on startup and every five minutes while in the foreground. It also checks on demand under Updates. Drafts and releases without an uploaded official APK asset and GitHub SHA-256 digest are ignored; stable and beta releases are eligible, and beta notices are labeled.

## Publishing
Upload the verified `Dark-Souls-Reforged-Mobile.apk` to a normal GitHub release or prerelease and publish it. Use ordinary release notes and any tag; no special description footer is required.

The updater reads JSON metadata only. It hashes the locally installed APK once on a worker thread to identify the same APK, and uses the embedded build time and GitHub asset upload time to avoid announcing older releases. These timestamps are not an exact version counter: uploading an old APK again as a new asset may trigger a notice. It never downloads or installs an update.

The nonmodal top-corner notice has no expiry and does not pause gameplay or multiplayer. Close dismisses that APK digest; a different update can display a new notice. Manual checks can redisplay it. Backgrounding temporarily hides the notice without dismissing it, and checks resume when the game returns to the foreground.

Players can obtain updates independently from the official releases page. Multiplayer still requires matching launcher builds.
