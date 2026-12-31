#pragma once
// Leave native ARM64 calls unchanged. Only Win64 translation builds capture
// the exact C++ signature for guest-to-host dispatch.
#if defined(DSR_X64_GUEST_BACKEND)
#include "arch/x64/guest_abi.h"
#define DSR_HLE_TARGET(fn) ::dsr::arch::x64::TypedTarget(&(fn))
#else
#define DSR_HLE_TARGET(fn) reinterpret_cast<void*>(&(fn))
#endif
