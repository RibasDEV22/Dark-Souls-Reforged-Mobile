# Reforged Updater — release publishing

The launcher checks the newest 20 published GitHub releases (including pre-releases) once per startup and on demand under **Updates**. It does not offer CI artifacts or drafts. Releases without valid metadata are ignored. It compares the numeric GitHub Actions run and attempt in the actual Android versionName, never the release tag or publication timestamp. Equal/older builds are not offered.

## Publish an update

1. Use the verified `Dark-Souls-Reforged-Mobile.apk` from a successful **Build** workflow.
2. Upload that exact APK to the official GitHub release, under the same filename.
3. Copy the generated metadata footer from the Build job summary/log. Replace the placeholder changes with one to twelve short, plain-text entries (up to 240 characters each).
4. Place it at the **very end** of the release description. Do not put it inside a Markdown code fence or append content after it. Publish the release.

Example (illustrative only; replace both build and SHA with the actual generated values):

```
$[{
  "build": "0.1.583.1.0123456789ab",
  "sha256": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
  "changes": ["Improved multiplayer connectivity", "Fixed world synchronization"]
}]$
```

The APK asset must have a matching GitHub SHA-256 digest. Download is restricted to official HTTPS release assets, checked against size and digest, then package name, installed signer and exact versionName. No saves or settings are copied or deleted. The update screen pauses the game using its existing native hold. Active multiplayer or pending personal-save restoration blocks installation. Deferring is session-scoped; manual checking is always available. Android must approve the install and may require the player to reopen the app. This beta currently shares the repository's debug signing key; migrate to a privately controlled release key before treating APK signatures as a strong publisher authentication boundary. Do not publish private signing keys.

The game executable version is distinct from the launcher build. The general Settings tab explains the Switch 1.0.0 validation baseline; both Multiplayer and Updates explain the identical-launcher-build rule.
