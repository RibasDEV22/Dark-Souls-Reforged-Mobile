#pragma once
#include "hle/nvn/vesper_graphic_rendering/fallback.h"
namespace dsr::hle::nvn::vesper_graphic_rendering {
constexpr RenderRoute ResolveRoute(bool requested,bool backend_ready,bool backend_failed,bool domain_migrated) noexcept {
 if(!requested)return {RenderOwner::OriginalVulkan,false};
 if(backend_failed||!backend_ready)return OriginalFallback();
 if(domain_migrated)return {RenderOwner::Filament,false};
 return {RenderOwner::OriginalVulkan,false};
}
} // namespace dsr::hle::nvn::vesper_graphic_rendering
