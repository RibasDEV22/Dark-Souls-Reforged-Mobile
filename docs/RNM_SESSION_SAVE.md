# RNM session save foundations

Target: Switch DSR 1.0.0 only. Legacy room transport and ground item synchronization remain unchanged.

* Guest role is pinned at admission; the signaling roster and native snapshots cannot promote an invader to an ally.
* The pure admission policy distinguishes character/inventory/rewards from classified world completion. Historical snapshots, reconstruction, replay, unknown data, checkpoints and phantom state cannot become personal progress.
* INFE, CHR and OBJ validation helpers verify the known binary format. The live map/ordinal count must come from audited local tables. The helpers are not connected to untrusted network payloads or native write calls yet.
* Snapshot preparation no longer deletes previous private sessions. A failed isolated commit does not report success. No in-place rebind back to personal save.
* No raw SL2 transmission and no arbitrary copying of the player serialization section.

## Activation gates
The existing temporary-save switch and native world write gate remain disabled. This commit does not implement the native capture/import controller, authenticated event transport, durable journal or SL2 finalizer. Enable only after disposable-save testing proves correct EMEVD context, loader continuity, bidirectional restoration, character-only invader merge and atomic recovery. Do not publish a feature claim that these flows are operational yet.
