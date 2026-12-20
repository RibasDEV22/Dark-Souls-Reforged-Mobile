#pragma once
#include "arch/x64/guest_abi.h"
namespace dsr::arch::x64 {
// Register hand-written AAPCS64 variadic adapters by import name after libc
// registration. A host va_list cannot represent the guest's register save areas.
void RegisterGuestPrintfBridges();
}
