#include "arch/arch.h"

#include <cstdlib>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "common/log.h"

extern "C" {
thread_local uint64_t dsr_host_x18 = 0;
}

#if !defined(__aarch64__)
// Raw ARM64 assembly entry points are never invoked as Win64 host functions.
// The x64 translator handles typed calls and guest setjmp/longjmp separately.
extern "C" {
void dsr_restore_host_x18() { FATAL("arch", "guest execution is not possible on this host"); }
void dsr_unimplemented_entry() { FATAL("arch", "guest execution is not possible on this host"); }
void dsr_unimplemented_named_entry() { FATAL("arch", "guest execution is not possible on this host"); }
uint64_t dsr_guest_call(const void*, ...) { FATAL("arch", "guest execution is not possible on this host"); }
uint64_t dsr_guest_call8(const void* fn, uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3,
                     uintptr_t a4, uintptr_t a5, uintptr_t a6, uintptr_t a7) {
#if defined(DSR_X64_GUEST_BACKEND)
    return dsr::arch::GuestCall<uint64_t>(fn,a0,a1,a2,a3,a4,a5,a6,a7);
#else
    FATAL("arch", "guest execution is not possible on this host");
#endif
}
int dsr_setjmp(void*) { FATAL("arch", "guest execution is not possible on this host"); }
void dsr_longjmp(void*, int) { FATAL("arch", "guest execution is not possible on this host"); }
}
#endif

namespace dsr::arch {

void* RestoreHostX18Entry() { return reinterpret_cast<void*>(&dsr_restore_host_x18); }
void* UnimplementedEntry() { return reinterpret_cast<void*>(&dsr_unimplemented_entry); }
void* UnimplementedNamedEntry() { return reinterpret_cast<void*>(&dsr_unimplemented_named_entry); }

void FlushICache(void* start, size_t size) {
#if defined(_WIN32)
    FlushInstructionCache(GetCurrentProcess(), start, size);
#if defined(DSR_X64_GUEST_BACKEND)
    dsr::arch::x64::NotifyCodeChanged();
#endif
#else
    char* s = static_cast<char*>(start);
    __builtin___clear_cache(s, s + size);
#endif
}

bool CanExecuteGuest() {
#if defined(__aarch64__) || defined(DSR_X64_GAME_RUNTIME)
    return true;
#else
    return false;
#endif
}

}  // namespace dsr::arch
