#pragma once
// Architecture glue between host (Android/bionic) code and guest (Switch) code.

#include <cstddef>
#include <cstdint>
#if defined(DSR_X64_GUEST_BACKEND)
#include "arch/x64/guest_abi.h"
#include "common/log.h"
#endif

extern "C" {
// Per-thread host x18 (shadow call stack pointer) captured on every host -> guest transition.
extern thread_local uint64_t dsr_host_x18;

// Assembly entry points (arm64). Not callable from C directly except dsr_guest_call.
void dsr_restore_host_x18();
void dsr_unimplemented_entry();
void dsr_unimplemented_named_entry();
uint64_t dsr_guest_call(const void* fn, ...);  // see GuestCall below for the real contract
// Separate integer/pointer-only eight-argument bridge. The ninth host
// argument (guest x7) is passed on the host stack by AAPCS64.
// The assembly preserves guest x0 on return; void callers may ignore it.
uint64_t dsr_guest_call8(const void* fn, uintptr_t a0, uintptr_t a1, uintptr_t a2,
                     uintptr_t a3, uintptr_t a4, uintptr_t a5, uintptr_t a6, uintptr_t a7);
int dsr_setjmp(void* buf);
void dsr_longjmp(void* buf, int val);

// Implemented in C++ (hle/unimplemented.cpp); called by dsr_unimplemented_entry.
uint64_t dsr_hle_unimplemented(uint64_t import_index);
uint64_t dsr_hle_unimplemented_named(const char* name);
}

namespace dsr::arch {

void* RestoreHostX18Entry();
void* UnimplementedEntry();
void* UnimplementedNamedEntry();
void FlushICache(void* start, size_t size);
bool CanExecuteGuest();  // complete game runtime availability, not just instruction translation

// Calls a guest function. The assembly shim shifts x1..x7 into x0..x6 and leaves v0-v7 alone, so any
// signature whose arguments all fit in registers (<= 7 integer/pointer args, <= 8 FP args) works.
// Arguments passed on the stack are NOT supported. Host x18 is saved and restored around the call.
template <typename R = void, typename... Args>
R GuestCall(const void* fn, Args... args) {
#if defined(DSR_X64_GUEST_BACKEND)
    x64::Frame frame;
    std::string error;
    if constexpr (!x64::ReturnScalar<R>() || !(x64::Scalar<Args> && ...)) {
        FATAL("arch.x64", "unsupported guest call signature");
    } else {
        if (!x64::PackCall<R>(frame, fn, args...) || !x64::Execute(frame, error))
            FATAL("arch.x64", "guest call failed: %s", error.empty() ? "unsupported signature" : error.c_str());
        if constexpr (!std::is_void_v<R>) {
            if constexpr (x64::Floating<R>) return x64::Decode<R>(frame.v[0][0]);
            else return x64::Decode<R>(frame.x[0]);
        }
    }
#else
    static_assert(sizeof...(Args) <= 7, "GuestCall supports at most 7 register arguments");
    using Shim = R (*)(const void*, Args...);
    return reinterpret_cast<Shim>(&dsr_guest_call)(fn, args...);
#endif
}

}  // namespace dsr::arch
