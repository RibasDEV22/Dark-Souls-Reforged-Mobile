# Native item resolver (pickup notices)

> **Crash hotfix / status:** The native name transport and live FMG experiments documented below were reverted after a reported gameplay crash. The five runtime/Android pickup files were restored byte-for-byte to commit 12632dfece442111d677faa023d4c79b28d179d2. Earlier icon resolution and archive fallback remain. The crash cause is not confirmed without a log. Do not re-enable native name experiments without isolated on-device validation.

The existing Switch 1.0.0 pickup hook emits local item code, confirmed quantity and an experimental icon ID candidate. The candidate reads desktop DS1 parameter-layout offsets (Goods 0x2c, Weapon 0xba, Protector 0xa2/0xa4, Accessory 0x22) via the existing native lookup routines; offsets and texture resolver still need Switch validation. Gender-dependent armor candidates are rejected when the two IDs differ. No guest writes are added.

The Android resolver accepts local exported artwork from a user's own game, not bundled copyrighted textures. In the DSRNative data folder create item_resources/:

- icons/40000000_500.png (category in eight-digit hexadecimal, raw item ID in decimal)
- items.tsv (optional UTF-8, full packed ID hexadecimal, English name, Portuguese name, verified icon ID; tab-separated)
- by_icon/123.png (optional decimal icon ID, requires a matching catalog row; a mismatched runtime candidate is rejected)

Names without a catalog entry use existing fallbacks. Exact item PNGs work without a candidate. An unknown icon uses a generated fallback glyph. PNG files and names load on a single worker, with a 128-entry cache; dominant color comes from alpha-weighted RGB buckets, and drives the background, border and readable text tint. No artwork is extracted automatically yet. Native texture/DRB and FMG lookup still require investigation and real-game verification.

## Localized FMG support and fallback diagnostics

Optional: place unpacked DS1R version-1 name tables in `item_resources/fmg/<game-language>/goods.fmg`, `weapon.fmg`, `protector.fmg`, or `accessory.fmg`. These are read by ID on the background resolver; invalid or unsupported tables are ignored. The game language, rather than device language, selects names. This reader is experimental and does not unpack the original dvdbnd archives. `ItemResolver` log lines show the packed item ID, icon candidate and whether local resources were resolved. Goods 380 is confirmed by an in-game screenshot as Entulho/Rubbish; its fallback is a distinct rubble glyph, not original artwork.

## Automatic game resource lookup

GameItemArchive reads the active game directory, indexes Switch little-endian BHD5/BDT entries, loads only requested assets and supports DFLT DCX, the documented Switch BND3 variants, DRB sprite regions, PC-sized Virtuos TPF headers and DDS BC1/2/3 icon regions. It decodes only the requested rectangle. Original icon resolution is attempted automatically before exported PNG fallback. Unsupported variants fail closed; actual archive layouts, name paths, native icon candidates and texture encodings still require on-device validation. No game resources are included in the APK. References: https://nx-native.com/games/dark-souls-remastered ; https://github.com/JKAnderson/DRB-Icon-Appender ; https://github.com/soulsmods/SoulsFormatsNEXT .

### Icon parser compatibility pass

Icon lookup now accepts either validated TEXI record stride (8 or 16 bytes), permits padded sprite records, normalizes texture names, searches numbered TPF paths present in the archive index, and supports uncompressed RGB(A) DDS in addition to BC1/2/3. Logs distinguish missing icon ID, missing DRB region, unavailable atlas, and matched-but-unsupported texture. The name resolver was not changed. Actual Switch atlas bytes and native icon IDs still need gameplay validation.

## Switch executable investigation: native getter and resource names

The Ghidra decompilation of Switch main (image base 0x7100000000) shows that the native item popup at main+0x510f28 calls main+0x511248 with the packed ID, and passes the result to the icon component. The getter returns the item icon ID, including armor selection from GameDataMan; failure returns 0xffffffff. The resolver now calls that getter on the pickup thread with the exact build guard and an armor data check. At main+0x58668c the game formats menutexture:/%s.tpf using 17 resource names at main+0x1b28548, stride 0x28. The bridge reads the relocated, bounded UTF-16 strings and exports them through JNI. Android probes archive paths for these actual resource basenames before legacy numbered guesses. The actual mapping of the virtual menutexture mount into BHD paths and original pixel extraction still require on-device validation; no native renderer calls or writes were added. The FMG name resolver is unchanged, and the notice uses a fixed dark palette instead of dominant-color extraction.

## Original localized pickup text (native name transport v2)

Rechecked against the original Switch `main.c` Ghidra export (image base 0x7100000000). `FrpgMenuDlgItemGet` at main+0x510f28 sets `text_name` using main+0x511118 on the packed ID at +0x3a0, `text_num` from +0x3a4, and the existing icon getter at +0x511248. The name getter performs category-specific parameter validation and routes to the original localized tables; the generic dispatcher at +0x5e7274 and the dedicated lookups corroborate the categories:

| Category | Name lookup | Localized / base message-manager slot |
| --- | --- | --- |
| Weapon (0) | 0x5e72d4 | 0x3a0 / 0x60 |
| Protector (1) | 0x5e7464 | 0x3b0 / 0x68 |
| Accessory (2) | 0x5e75f4 | 0x390 / 0x70 |
| Goods (4, including keys) | 0x5e7784 | 0x380 / 0x58 |

The getter is called on the same guest execution path as the existing icon getter, guarded by exact build ID, mapped text, live message and parameter managers and table pointers. Names are copied immediately as bounded UTF-16 (max 256 code units); null, unsupported categories, invalid memory and native missing-name markers fall back without retaining guest pointers. Packed IDs and quantities are unchanged. No new writes to game memory.

The existing JNI int array now carries a magic 0x52504632 followed by event-local [packed ID, quantity, icon ID, name length, UTF-16 units...] records. The Java reader also accepts the old triple format, bounds-checks lengths, keeps the native name authoritative across merged events and asynchronous icon updates, and avoids FMG lookup when the native name is present. The catalog/FMG path remains available on a guarded native miss. Empty FMG tables are no longer cached permanently.

On-device verification remains required: compare names to original acquisition UI for weapons (including upgrades), shields, armor, rings, keys and goods in Portuguese and English, including several items collected together and unsupported build behavior. Check ItemResolver log for nativeNameUnits greater than zero. A zero length indicates fallback, not proof of a native name. No claim of runtime verification is made from decompilation alone.

## Live FMG read-only refinement

Rechecked main+0x511118, +0x5fd588 and +0x5fac00. Equipment parameter lookups round down to a multiple of 100 to locate the base parameter row, while the name wrappers (+0x5fdd8c and +0x5fb250) pass the **original full ID** to the name table. Never normalize the ID for name lookup or invent a reinforcement suffix.

The name transport now reads the same live FMG tables used by +0x5e7274 and the category functions directly, instead of executing the parameter-dependent name getter. The decompiled name functions search 12-byte groups at table+0x1c and use the mapping index at +0x14 to select the string-offset array at main+0x22d63d8. The parallel mapping-owner array at +0x22e63d8 is checked against the FMG address. The two arrays are 0x10000 bytes apart, so the mapping index is bounded to 0x2000 entries. The implementation also checks file size, group/offset ranges, string count, exact ID, UTF-16 length and termination; on any invalid or missing data it tries the base table or returns an empty name for the Java fallback. This is a conservative read-only implementation; heap coverage and actual live table layout still require device validation.

The archive fallback now probes the original executable's item.msgbnd path without .dcx as well as the documented compressed variant. Name filename aliases recognize separators and category synonyms, but never descriptions. Java caches an item only when both name and icon are genuinely resolved, so an icon-only result no longer freezes an ID placeholder. Game-directory changes reset the archive/table state, including removal of the directory. Native names remain authoritative.

References: https://github.com/JKAnderson/SoulsFormats/blob/master/SoulsFormats/Formats/FMG.cs and https://soulsmodding.com/doku.php?id=format:fmg . No original game assets are bundled. Build and gameplay validation are separate; inspect nativeNameUnits and resolvedName on actual pickups, including reinforced equipment, keys and accessories.

## Android-only name recovery after rollback

No native files, hooks, JNI payloads, or guest memory access were changed. The standalone ItemNameTable decodes bounded on-disk FMG v1 files with exact IDs, category-separated aliases and both byte orders. The archive resolver probes item.msgbnd and item.msgbnd.dcx, retains one language bundle, and skips invalid candidate tables. Exported FMGs fill missing entries rather than replacing valid archive entries. Names remain independent of icon failures; incomplete results are not permanently cached. No language substitution or guessed reinforcement suffix is used. References: https://github.com/JKAnderson/SoulsFormats/blob/master/SoulsFormats/Formats/FMG.cs and https://www.soulsmodding.com/doku.php?id=common-refmat:fmg_names .

Host JDK regression test: 25 assertions and 1000 randomized malformed inputs passed against the exact ItemNameTable.java blob d412763141b4a552f0ad8c06a83eea605a2da73b. Run from repository root:

```sh
mkdir -p /tmp/dsrm-fmg-test
javac -encoding UTF-8 -d /tmp/dsrm-fmg-test android/app/src/main/java/com/dsrnative/app/ItemNameTable.java tests/java/ItemNameTableTest.java
java -cp /tmp/dsrm-fmg-test com.dsrnative.app.ItemNameTableTest
```

Synthetic tests validate the decoder, not the actual installed Switch archive, Android integration or gameplay stability. Obtain logcat ItemArchive/ItemResolver messages and crash traces before changing native code again.
