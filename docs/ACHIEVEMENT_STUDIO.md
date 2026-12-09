# Reforged Achievement Studio

The developer-only Studio now discovers entries from the selected local game rather than built-in presets. It does not award achievements or modify saves.

- DS1 EMEVD 32-bit format: read the event and instruction tables and discover AwardAchievement (2003[28]) IDs. Deduplicate by ID and retain source path and event ID. Resolve simple same-file constant initialization arguments; report unresolved parameterized awards.
- Discover loose event files, common scripts, and archive paths matching the DS1 map naming convention using the existing RomFS BHD5 index.
- Read dedicated achievement/trophy FMGs from local language bundles, with English fallback. No item-text ID matching or hardcoded achievement list. Missing name/description is explicitly shown. Text-only IDs are not proof of an award trigger.
- The Switch edition does not provide a platform trophy service. Its retail data may omit award instructions or text; the detector cannot assert a complete catalog without validating the actual installed files.
- Background scanning, bounded resource reads, rescan control, in-memory cache keyed by game directory/language and archive timestamps. Select a row to populate the cinematic preview; visual settings remain configurable.
- No guest calls, hooks, network access, unlock persistence, or save changes. Original banner appearance and dimensions retained.

Format references: https://soulsmods.github.io/emedf/ds1-emedf.html and https://github.com/JKAnderson/SoulsFormats/tree/master/SoulsFormats/Formats/EMEVD.

Validate on the actual Switch 1.0.0 game data: scan, inspect file counts and unresolved awards, check language fallback and repeat with missing data. The synthetic parser tests do not establish retail completeness.
