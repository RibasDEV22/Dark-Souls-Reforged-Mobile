# Native Reaction Synchronization

**Status: proposed experimental architecture — not implemented or validated.**

## Objective

Native Reaction Synchronization is a proposed PlayerMimic development path for synchronizing hit reactions from the Mimic actor back to its corresponding local player. The central idea is that the Mimic should first receive the impact and allow the original game engine to select and execute its native reaction. The Mimic then observes that actual native reaction and reports its identity and playback evidence to the local player, which validates and applies the corresponding presentation.

The system is intended to avoid guessing a reaction from damage alone or maintaining a manually authored mapping for every possible hit reaction.

## Intended flow

```mermaid
flowchart TD
 A[Attack reaches the Mimic] --> B[Native game logic processes the impact]
 B --> C[Mimic executes its native reaction]
 C --> D[Reaction observer captures the actual playback]
 D --> E[Publish reaction evidence to the owning local player]
 E --> F[Local player receives the observation]
 F --> G[Validate actor, occurrence and playback state]
 G --> H[Apply matching native reaction presentation]
```

## Observation and synchronization data

The exact payload is not finalized. Candidate evidence includes:

- Native animation or resolved clip identity, when safely observable.
- Native slot or track identity.
- Playback time or phase and relevant state flags.
- A unique reaction occurrence token and monotonic event sequence.
- Actor identity and generation, plus session/map epoch where applicable.
- Lifecycle information sufficient to distinguish start, continued playback and completion/expiry.

An animation ID alone may be insufficient. The receiver must avoid replaying stale, duplicated or unrelated events and must account for differences in native track allocation and playback context.

## Architectural principles

1. **Mimic-observed, native-first:** the Mimic is the source of evidence for the reaction it actually executed. The observer must not manufacture a reaction merely because damage was reported.
2. **Bounded occurrence lifecycle:** each reaction is tied to an identified actor and occurrence, with freshness, deduplication and expiry rules.
3. **Validated receiver playback:** the local player validates the observation and uses a safe native playback path where the engine permits it.
4. **Combat authority remains separate:** visual synchronization must not grant the reaction message authority over HP, damage, stamina, hit validation, invulnerability or other gameplay outcomes.
5. **Preserve native paired-action ownership:** backstabs, ripostes, parries and other native paired interactions must not be overridden by an independent reaction writer.
6. **No protocol assumptions:** this proposal does not yet define a new wire message or commit to changing the existing network snapshot layout.

## Relationship to existing work

The design borrows the observation-and-publication philosophy used by paired-action alignment: observe a real native occurrence, capture bounded evidence, publish updates, and let the receiver follow the same occurrence with identity and freshness checks. It is not a claim that paired alignment can be reused unchanged for reactions.

Offline Mimic animation replay is a potential laboratory for testing native playback coverage. Broadening its animation selection policy is a separate experiment and must not remove resource, slot, actor-isolation, freshness, deduplication or native-ownership safeguards.

## Open questions and validation

- Can the native reaction be observed reliably after the Mimic receives an artificially applied hit?
- Which native track/slot and playback fields are stable enough to identify the actual reaction?
- Does replaying the observed clip on the local player reproduce the intended reaction, or does the engine require additional hit context or state?
- How should the system handle reactions that begin late, change tracks, blend, or are interrupted?
- How can the receiver avoid conflicting with its own native combat and paired-action controller?
- Can the path be validated across two devices, different frame rates and network jitter?

## Current status

This document records a design proposal only. No implementation, complete reaction coverage, protocol change, successful two-device test or gameplay parity is claimed. The next step is source-level investigation and a bounded offline/native playback experiment before connecting publication to multiplayer traffic.

See also: [PlayerMimic architecture](player-mimic.md) · [Multiplayer architecture](multiplayer.md).
