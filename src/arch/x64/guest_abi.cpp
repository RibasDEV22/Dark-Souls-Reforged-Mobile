#include "arch/x64/guest_abi.h"
#include <mutex>
#include <map>

namespace dsr::arch::x64 {
namespace {
struct Registry { std::mutex lock; std::map<uintptr_t, Bridge> bridges; };
Registry& Get() { static auto* r = new Registry; return *r; }
}
void RegisterBridge(uintptr_t target, Bridge bridge) {
    if (!target || !bridge) return;
    auto& r = Get();
    std::lock_guard guard(r.lock);
    r.bridges.insert_or_assign(target, bridge);
}
bool DispatchBridge(uintptr_t target, Frame& frame, std::string& error) {
    Bridge call = nullptr;
    {
        auto& r = Get();
        std::lock_guard guard(r.lock);
        auto it = r.bridges.find(target);
        if (it != r.bridges.end()) call = it->second;
    }
    if (!call) { error = "No typed Win64 HLE bridge for guest thunk"; return false; }
    // Do not hold the registry lock over a host call: HLE can reenter the guest
    // and register additional NVN entry points.
    return call(target, frame, error);
}
} // namespace dsr::arch::x64
