#pragma once
namespace dsr::hle::nvn::vesper_graphic_rendering {
enum class RenderOwner { OriginalVulkan, Filament };
struct RenderRoute { RenderOwner owner=RenderOwner::OriginalVulkan; bool used_fallback=false; };
constexpr RenderRoute OriginalFallback() noexcept { return {RenderOwner::OriginalVulkan,true}; }
} // namespace dsr::hle::nvn::vesper_graphic_rendering
