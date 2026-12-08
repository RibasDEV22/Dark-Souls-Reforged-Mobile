# Reforged Updater — release publishing

Once per startup and on demand under **Updates**, the launcher checks the newest 20 published GitHub releases for a stable update. It does not offer CI artifacts or drafts. Releases without valid metadata are ignored. It compares the numeric GitHub Actions run and attempt in the actual Android versionName, never the release tag or publication timestamp. Equal/older builds are not offered.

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

The APK asset must have a matching GitHub SHA-256 digest. The launcher checks the release metadata, pauses the game while showing the notes, and opens the official GitHub release page when requested. Players download the APK from that page and Android handles installation. Active multiplayer or pending personal-save restoration postpones the prompt. Deferring lasts for the current app session. Manual checking remains available under **Updates**.

The game executable version is distinct from the launcher build. The general Settings tab explains the Switch 1.0.0 validation baseline; both Multiplayer and Updates explain the identical-launcher-build rule.
