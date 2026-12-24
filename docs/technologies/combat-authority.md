# PlayerMimic combat authority

Dark Souls: Reforged Mobile — public development architecture by RibasDEV22.

PlayerMimic distinguishes offline replay, host-side and client-side online combat, and blocked or unregistered contacts. This separates replica behavior from ordinary local PvE. The native faction system alone does not identify a network replica's multiplayer role, so the runtime adds role-aware contact checks.

## Damage and presentation

The native contact path distinguishes visual processing from health changes. Incoming replica contacts can preserve visual processing while suppressing native damage application where appropriate. Confirmed health changes and combat receipts are distinct from instructions to subtract health. Native paired actions may include ordinary damage callbacks, so accounting must avoid reporting the same loss twice.

## Character attributes

The combat synchronization layer includes validated character attributes and equipment durability. Invalid or stale records are discarded rather than treated as reliable combat inputs. Enemy health synchronization is a separate concern from player combat authority.

## Limitations

These are development mechanisms, not proof of complete PvP functionality. Correct damage, impact reactions, blocking, paired animations and network recovery require end-to-end validation. The architecture does not establish a dedicated authoritative world server or comprehensive anti-cheat protection.

[Technology index](README.md) · [PlayerMimic guide](../player-mimic.md)
