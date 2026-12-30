# Vesper Graphic Rendering (VGR)

## Phase 1 — control plane and ownership contract

**Status:** foundation added; Filament is not linked or rendering the game yet.

The Android Graphics menu exposes the persistent `vesper_graphic_rendering` option. It is experimental, disabled by default and requires a restart. When enabled in this phase, the runtime records the request but deliberately keeps every draw on the existing Vulkan backend.

### Ownership model

Render domains are world geometry, materials, lighting, shadows, dynamic objects, world effects and game UI. Each domain has one owner. The `RenderController` is the control plane; `MigrationRegistry` records validated domains; `ResolveRoute` selects Filament only when the option is enabled, the Filament backend is ready and the domain is registered. Otherwise Vulkan retains ownership. Backend failure revokes all migrated domains and restores Vulkan.

No domain is registered in Phase 1. Game UI remains outside the world-renderer migration.

### Why Filament is not initialized yet

The current Vulkan backend owns its instance, logical device, graphics queue, command pool, swapchain and image resources. HLE records NVN draws with guest vertex/index ranges, textures, uniform buffers and pipeline state; it does not provide a ready-made scene.

The next phase must settle Filament's external-Vulkan-context contract against a pinned revision and the DSRM device/queue lifecycle. It must define resource sharing, layout transitions, semaphores/fences, device-loss handling and Android surface recreation. A second independent Vulkan device or competing swapchain is not an acceptable shortcut.

### Phase 1 validation

The host regression test covers disabled mode, requested mode without Filament (fallback), gating domain migration on backend readiness, keeping unmigrated domains on Vulkan, and revoking migration on backend failure.

### Next phase

Integrate a pinned Filament Android/ARM64 build using an explicit external Vulkan context strategy, initially rendering a controlled offscreen test target. Do not route game-world draws until resource interoperability and synchronization are proven.
