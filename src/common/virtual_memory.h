#pragma once
// Host address-space operations used by the shared NSO loader. Guest addresses
// remain 64-bit host addresses; the platform does not translate guest code.
#include <cstddef>
#include <cstdint>

namespace dsr::vm {
enum Protection : int { None = 0, Read = 1, Write = 2, Execute = 4 };
size_t PageSize();
void* Reserve(size_t size); // address space only, inaccessible until committed
bool CommitReadWrite(void* address, size_t size);
bool DiscardReadWrite(void* address, size_t size); // replace freed pages with zeroed pages
void* MapReadWrite(size_t size); // nullptr on failure
int Protect(void* address, size_t size, int protection); // zero on success
void Unmap(void* address, size_t size);
#if defined(_WIN32)
// Expose an exact, lifetime-stable host data object, never a whole host heap.
bool ExposeShared(void* address, size_t size);
void ForgetShared(void* address);
// Guest-visible VM allocations only: never grant access to arbitrary Win32 host
// pointers just because a guest supplied one.
bool ReadGuest(uint64_t address, void* out, size_t size, bool executable = false);
bool GuestWritable(uint64_t address,size_t size);
bool WriteGuest(uint64_t address, const void* in, size_t size);
bool CompareWriteGuest(uint64_t address, const void* expected, const void* value, size_t size);
#endif
} // namespace dsr::vm
