# Enhanced Input Context

The native input consumer observes the exact Switch 1.0.0 menu table at most every 16 ms. Android reads an atomic context token; it no longer opens /proc/self/mem for gestures. A token expires after 250 ms without guest polling; unknown builds or invalid pointers leave the original controls available.

Fullscreen menus own free touches. Partial menus use a bounded, CPU-side 2D geometry sample and remove matching recent gameplay HUD rectangles. This is a heuristic, not a native per-widget hit test. If the native partial menu is known but no usable fresh bounds are available, free touches temporarily route to that menu. Buttons and the movement joystick retain their original priority. No screenshot, GPU readback, camera transform write, or new overlay is used.

Synthetic direction bits are passed separately to HID and revalidated against the current context token; the original physical and touchscreen controls are merged unchanged. A menu-owned touch cancels touch camera axes only. Closing or changing menu invalidates old synthetic input. Developer-only logs report context and failure reason. Direct item selection and 1.0.3 offsets are not yet verified.

Device acceptance: gameplay camera; start tab; equipment/inventory; gestures; talk/yes-no; outside a partial panel; held swipe while entering/leaving; multi-touch with ordinary buttons; physical right stick; background/resume; invalid profile. Compare before/after frame times. No claim of device validation until these are exercised.
