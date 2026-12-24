# Native paired actions and defensive animation

Dark Souls: Reforged Mobile — public development architecture by RibasDEV22.

Reforged investigates native paired character actions, including critical attacks, while retaining the original game's animation behavior wherever possible.

## Pair observation

The runtime distinguishes ordinary critical animation observations from explicit paired-action evidence. A paired action requires complementary participant states and consistent partner identity; a single animation observation is insufficient. Participant orientation is reversed when comparing sender and receiver observations. Native character handles are local to each game instance and are not portable network identities.

## Animation continuity

Critical motion observations can temporarily preserve the corresponding animation state. Evidence of a critical action does not by itself authorize invoking an unverified native animation interface. This distinction reduces the risk of treating ordinary animation observations as complete paired interactions.

## Offline defense replay

The offline mimic includes a session-local catalogue for guard and parry actions learned from explicitly labelled native observations. It matches both the animation request and its track rather than guessing animation identifiers.

## Status

The code contains these mechanisms, but successful synchronized paired playback, recovery from unknown animations and correct defensive reactions across devices remain validation targets.

[Technology index](README.md) · [PlayerMimic guide](../player-mimic.md)
