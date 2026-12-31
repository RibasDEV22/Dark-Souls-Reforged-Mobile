#pragma once
namespace dsr::arch::x64 {
// ARM64 compiler-rt soft-float helpers use IEEE binary128 in v0/v1.
// Win64 long double is not that format.
void RegisterGuestQuadBridges();
}
