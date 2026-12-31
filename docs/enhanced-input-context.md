# Enhanced Input Context

The native input consumer observes the exact Switch 1.0.0 menu table at most every 16 ms. Android reads an atomic context token; it no longer opens /proc/self/mem for gestures. A token expires after 250 ms without guest polling; unknown builds or invalid pointers leave the original controls available.

Fullscreen menus own free touches. Partial menus use a bounded, CPU-side 2D geometry sample and remove matching recent gameplay HUD rectangles. This is a heuristic, not a native per-widget hit test. If the native partial menu is known but no usable fresh bounds are available, free touches temporarily route to that menu. Buttons and the movement joystick retain their original priority. No screenshot, GPU readback, camera transform write, or new overlay is used.

Synthetic direction bits are passed separately to HID and revalidated against the current context token. Physical controller input remains available in gameplay and menus; virtual touchscreen Switch buttons are forwarded only while a positively identified native menu owns input. Unknown or stale contexts fail closed, preventing virtual ABXY/shoulder buttons from reaching player gameplay. The movement stick remains independent, and menu-owned touches cancel touch camera axes. Closing or changing menu invalidates old synthetic input. Developer-only logs report context and failure reason. Direct item selection and 1.0.3 offsets are not yet verified.

Device acceptance: gameplay camera; start tab; equipment/inventory; gestures; talk/yes-no; outside a partial panel; held swipe while entering/leaving; multi-touch with ordinary buttons; physical right stick; background/resume; invalid profile. Compare before/after frame times. No claim of device validation until these are exercised.

## Navigation dynamics

The context token includes a conservative navigation profile: horizontal start tabs, precise dialogues, two-axis equipment grid, and adaptive default. The first earned step is dispatched immediately, the adaptive cadence smooths speed rather than touch position, and an explicit release gap preserves native button edges. Reversal cancels queued old directions; the bounded release tail contains only already-earned steps. This is still native discrete selection, not continuous visual scrolling or direct item hit testing. No inertia is fabricated for unverified lists. The Java policy is covered by host-side CI tests.

## Scroll investigation and dynamics II

Switch 1.0.0: main+0x4cd9c8 binds the named scrollbar to FrpgMenuDlgObjScrollBar. main+0x4cda34 handles typed pagination messages (3000, 3001, 3003) and maintains page/selection-related values. It is not a verified generic scroll API. FrpgMenuDlgObjScrollMsg main+0x4d4844 measures text, clamps its float offsets (+0x38 and +0x3c) against the content viewport and adjusts the rendered rectangle; this is text scrolling, not proof of continuous item-list movement. The component requires a validated live instance and native update ownership before any integration. No guest offsets are written in this change.

Grid gestures can turn a corner using directional hysteresis, reverse travel is independent of forward distance, grid release tails are limited, stale bursts are trimmed when the finger stops, and Android historical motion samples are processed without advancing the pulse scheduler multiple times. Native discrete selection remains intact.
