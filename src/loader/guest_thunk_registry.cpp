#include "loader/guest_thunk_registry.h"

#include <map>
#include <mutex>

namespace dsr::loader {
namespace {
struct Registry {
    std::mutex mutex;
    std::map<uintptr_t, GuestThunk> entries;
};
Registry& Thunks() {
    // Thunks are referenced by static runtime objects and survive until process
    // exit; do not depend on static destructor order.
    static auto* registry = new Registry;
    return *registry;
}
}

void RegisterGuestThunk(uintptr_t pc, GuestThunk thunk) {
    auto& r = Thunks();
    std::lock_guard lock(r.mutex);
    r.entries.insert_or_assign(pc, thunk);
}

bool FindGuestThunk(uintptr_t pc, GuestThunk* thunk) {
    if (!thunk) return false;
    auto& r = Thunks();
    std::lock_guard lock(r.mutex);
    const auto it = r.entries.find(pc);
    if (it == r.entries.end()) return false;
    *thunk = it->second;
    return true;
}

void ForgetGuestThunks(uintptr_t base, size_t size) {
    auto& r = Thunks();
    std::lock_guard lock(r.mutex);
    auto it = r.entries.lower_bound(base);
    while (it != r.entries.end() && it->first - base < size)
        it = r.entries.erase(it);
}
} // namespace dsr::loader
