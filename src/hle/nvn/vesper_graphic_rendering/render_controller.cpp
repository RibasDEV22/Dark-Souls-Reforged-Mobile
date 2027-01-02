#include "hle/nvn/vesper_graphic_rendering/render_controller.h"
namespace dsr::hle::nvn::vesper_graphic_rendering {
void RenderController::Configure(bool requested) noexcept {
 registry_.Reset(); backend_failed_.store(false,std::memory_order_release);
 backend_ready_.store(false,std::memory_order_release); requested_.store(requested,std::memory_order_release);
}
void RenderController::SetFilamentBackendReady(bool ready) noexcept {
 if(!requested_.load(std::memory_order_acquire))return;
 if(!ready)registry_.Reset();
 backend_failed_.store(false,std::memory_order_release); backend_ready_.store(ready,std::memory_order_release);
}
bool RenderController::SetDomainMigrated(RenderDomain domain,bool migrated) noexcept {
 if(!requested_.load(std::memory_order_acquire)||!backend_ready_.load(std::memory_order_acquire)||backend_failed_.load(std::memory_order_acquire))return false;
 return registry_.SetMigrated(domain,migrated);
}
void RenderController::MarkBackendFailed() noexcept {
 backend_failed_.store(true,std::memory_order_release); backend_ready_.store(false,std::memory_order_release); registry_.Reset();
}
RenderRoute RenderController::Resolve(RenderDomain domain) const noexcept {
 return ResolveRoute(requested_.load(std::memory_order_acquire),backend_ready_.load(std::memory_order_acquire),
                     backend_failed_.load(std::memory_order_acquire),registry_.IsMigrated(domain));
}
ControllerState RenderController::State() const noexcept {
 if(!requested_.load(std::memory_order_acquire))return ControllerState::Disabled;
 if(backend_failed_.load(std::memory_order_acquire))return ControllerState::Failed;
 if(!backend_ready_.load(std::memory_order_acquire))return ControllerState::AwaitingBackend;
 return registry_.MigratedCount()?ControllerState::Migrating:ControllerState::BackendReady;
}
const char* RenderController::StateName() const noexcept {
 switch(State()){
 case ControllerState::Disabled:return "disabled";
 case ControllerState::AwaitingBackend:return "awaiting-filament-backend";
 case ControllerState::BackendReady:return "filament-ready-no-migrated-domains";
 case ControllerState::Migrating:return "migrating";
 case ControllerState::Failed:return "failed-original-fallback";
 }
 return "unknown";
}
RenderController& Global(){static RenderController controller;return controller;}
} // namespace dsr::hle::nvn::vesper_graphic_rendering
