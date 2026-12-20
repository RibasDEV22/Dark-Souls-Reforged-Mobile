#pragma once
// Host address-space operations used by the shared NSO loader. Guest addresses
// remain 64-bit host addresses; the platform does not translate guest code.
#include <cstddef>

namespace dsr::vm {
enum Protection : int { None = 0, Read = 1, Write = 2, Execute = 4 };
size_t PageSize();
void* MapReadWrite(size_t size); // nullptr on failure
int Protect(void* address, size_t size, int protection); // zero on success
void Unmap(void* address, size_t size);
} // namespace dsr::vm
