# Reforged Achievement Studio

The developer-only Studio combines authored Reforged labels for IDs #0–#40 with evidence discovered from the selected local game. It does not award achievements or modify saves.

- DS1 EMEVD 32-bit format: read the event and instruction tables and discover AwardAchievement (2003[28]) IDs. Deduplicate by ID and retain source path and event ID. Resolve simple same-file constant initialization arguments; report unresolved parameterized awards.
- Discover loose event files, common scripts, and archive paths matching the DS1 map naming convention using the existing RomFS BHD5 index.
- Read dedicated achievement/trophy FMGs from local language bundles, with English fallback. No item-text ID matching. Authored Reforged names and descriptions in `AchievementDefinitions` are presentation defaults for IDs #0–#40; local game text and award evidence remain separate. Text-only IDs are not proof of an award trigger.
- The Switch edition does not provide a platform trophy service. Its retail data may omit award instructions or text; the detector cannot assert a complete catalog without validating the actual installed files.
- Background scanning, bounded resource reads, rescan control, in-memory cache keyed by game directory/language and archive timestamps.
- The 41 original trophy slots are available in the Studio even when local discovery finds no name or trigger; missing evidence is labeled as such. Selecting an ID opens its own editor. Each ID has a stable default combination of effects, color, icon, seal and tier. Name, description, positioning, motion, timing and every existing visual control can be overridden independently.
- **Save achievement** stores the selected ID's profile in private Android preferences; **Preview in game** is temporary, and **Reset this achievement** removes only that ID's override. Profiles do not contain unlock status or game files. Authored names/descriptions are defaults for the 41 original IDs; discovered game text remains available as reference. Player edits take precedence. Custom artwork is not serialized by the editor.
- The live banner consumes only native trophy requests from the verified 1.0.0 dispatcher. A bounded native queue retains IDs while Android is paused, and suppresses repeated requests for the same ID during that running game. The original game call still executes. No synthetic award triggers, network access, unlock persistence, or save changes. The original banner appearance and dimensions remain.

Format references: https://soulsmods.github.io/emedf/ds1-emedf.html and https://github.com/JKAnderson/SoulsFormats/tree/master/SoulsFormats/Formats/EMEVD.

Validate on the actual Switch 1.0.0 game data: scan, inspect file counts and unresolved awards, check language fallback and repeat with missing data. Confirm the live hook log reports an installed forwarding-function hook, earn a fresh achievement in a private device session, and check that the game still records progress. The synthetic parser and queue tests do not establish retail runtime behavior.

## Native award research (Switch 1.0.0 Ghidra export)

- `main+0x6a799c`: initializes 0x29 trophy manager rows using `main+0x1696678` mapping. This establishes 41 slots, not 41 active gameplay conditions.
- `main+0x6a7510` forwards the game ID (second argument) to `main+0x6a7f68`, which queues a request, rejects duplicates in the pending queue, and checks platform/user state. C export lines 1159427–1159436, 1159925–1159982.
- C export lines 346119 and 272232 show event and dialogue-dispatch call paths. Inventory-related callers also appear at 404097, 405139, 405808 and 424209.
- `main+0x251f74`, `main+0x253828`, `main+0x2544a0`, `main+0x270864`: direct award fields read from weapon (+0xda), accessory (+0x28), goods (+0x34); signed 16-bit values, negative means no award. Native conditions still apply.
- `main+0x5f9130`: goods collection group at +0x32, returns group ID only once requirements are fulfilled. `main+0x5fecec`: weapon collection groups at +0xd8, returns ID 3 after group completion. C export lines 1037850–1037904 and 1043261–1043322.
- Scanner now reads these fields from local typed PARAM tables with bounds checks. A PARAM reference is not a live award or an unlocked achievement. The schema is supported by the analyzed 1.0.0 executable; other builds require independent validation.
- Live bridge: the user's 1.0.0 NSO has exactly four instructions at `main+0x6a7510`: `ldr x0,[x0,#8]`, `cbz x0,+8`, `b main+0x6a7f68`, `ret` (words `f9400400 b4000040 14000294 d65f03c0`). The previous BL search could never find a call because this is a tail branch. The replacement now validates all four words and the exact Build ID, preserves the null check and all eight register arguments, and calls the untouched target before queuing the ID. Any mismatch leaves the original function intact. Android displays the saved visual profile without developer mode.
- A request is not proof that the platform acknowledged an unlock. The default live banner says “CONQUISTA” rather than claiming a platform unlock. On 1.0.3 the live bridge remains disabled until its exact dispatcher call and signature have been validated against that build. Device validation must confirm all ID mappings and the game's behavior after the original call.

## Coverage and installation checks

The archive scan first reads short headers (512 bytes), expands candidate binder headers only, then reads validated script payloads. This avoids exhausting the read budget on unrelated textures before reaching later entries. Menu ESD files are included. The Studio reports references by source and missing original IDs separately; the 41-slot range is a diagnostic expectation, not a synthetic list of awards. Install error triage uses the Android package installer reason; verified CI signature and checksum do not guarantee an on-device update is accepted. Do not remove saves or bypass security warnings.
