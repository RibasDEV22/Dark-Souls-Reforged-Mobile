#pragma once
#include <atomic>
#include <cstdint>
#include "hle/nvn/vesper_graphic_rendering/migration_registry.h"
#include "hle/nvn/vesper_graphic_rendering/render_router.h"
namespace dsr::hle::nvn::vesper_graphic_rendering {
enum class ControllerState { Disabled, AwaitingBackend, BackendReady, Migrating, Failed };
class RenderController final {
public:
 void Configure(bool requested) noexcept;
 void SetFilamentBackendReady(bool ready) noexcept;
 bool SetDomainMigrated(RenderDomain domain,bool migrated) noexcept;
 void MarkBackendFailed() noexcept;
 RenderRoute Resolve(RenderDomain domain) const noexcept;
 ControllerState State() const noexcept;
 const char* StateName() const noexcept;
 bool Requested() const noexcept{return requested_.load(std::memory_order_acquire);}
 std::uint32_t MigratedCount() const noexcept{return registry_.MigratedCount();}
private:
 std::atomic<bool> requested_{false},backend_ready_{false},backend_failed_{false};
 MigrationRegistry registry_;
};
RenderController& Global();
} // namespace dsr::hle::nvn::vesper_graphic_rendering
