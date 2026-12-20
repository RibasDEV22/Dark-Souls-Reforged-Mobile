#pragma once
#include <cstddef>
#include <cstdint>

namespace dsr::loader {
enum class GuestThunkKind : uint8_t { Import, Dynamic };
struct GuestThunk {
    GuestThunkKind kind;
    uintptr_t target; // host function address, NOT a guest instruction address
    uint64_t data;    // x16 import index / unimplemented name / callback data
};

// Translation boundary for the existing AArch64 veneers. Resolve only at the
// exact guest PC where a thunk starts, before decoding its native ARM64 bytes.
// The execution backend must marshal the AAPCS64 register file to the host ABI;
// the registry deliberately does not call target or make x64 executable code.
void RegisterGuestThunk(uintptr_t pc, GuestThunk thunk);
bool FindGuestThunk(uintptr_t pc, GuestThunk* thunk);
void ForgetGuestThunks(uintptr_t base, size_t size);
} // namespace dsr::loader
