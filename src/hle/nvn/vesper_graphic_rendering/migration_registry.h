#pragma once
#include <atomic>
#include <cstdint>
namespace dsr::hle::nvn::vesper_graphic_rendering {
enum class RenderDomain : std::uint8_t { WorldGeometry=0, WorldMaterials, WorldLighting, WorldShadows, DynamicObjects, WorldEffects, GameUi, Count };
class MigrationRegistry final {
public:
 static constexpr std::uint32_t kDomainCount=static_cast<std::uint32_t>(RenderDomain::Count);
 void Reset() noexcept { migrated_.store(0,std::memory_order_release); }
 bool SetMigrated(RenderDomain domain,bool migrated) noexcept {
  const auto bit=Bit(domain); if(!bit)return false;
  if(migrated)migrated_.fetch_or(bit,std::memory_order_acq_rel); else migrated_.fetch_and(~bit,std::memory_order_acq_rel);
  return true;
 }
 bool IsMigrated(RenderDomain domain) const noexcept {
  const auto bit=Bit(domain); return bit&&(migrated_.load(std::memory_order_acquire)&bit)!=0;
 }
 std::uint32_t MigratedCount() const noexcept {
  auto bits=migrated_.load(std::memory_order_acquire); std::uint32_t count=0;
  while(bits){count+=bits&1u;bits>>=1u;} return count;
 }
private:
 static constexpr std::uint32_t Bit(RenderDomain d) noexcept {
  const auto i=static_cast<std::uint32_t>(d); return i<kDomainCount?(std::uint32_t{1}<<i):0u;
 }
 std::atomic<std::uint32_t> migrated_{0};
};
} // namespace dsr::hle::nvn::vesper_graphic_rendering
