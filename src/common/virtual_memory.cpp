#include "common/virtual_memory.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <map>
#include <algorithm>
#include <mutex>
#include <shared_mutex>
#include <cstring>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace dsr::vm {
#if defined(_WIN32)
namespace {
struct Regions {
    std::shared_mutex lock;
    std::map<uintptr_t, size_t> owned, shared;
};
Regions& Memory() { static auto* r = new Regions; return *r; }
bool InRanges(const std::map<uintptr_t,size_t>& ranges, uint64_t address, size_t size) {
    if (!size || address > UINT64_MAX - size) return false;
    auto it = ranges.upper_bound(uintptr_t(address));
    if (it == ranges.begin()) return false;
    --it;
    const uint64_t offset = address - it->first;
    return offset <= it->second && size <= it->second - offset;
}
bool Contains(const Regions& r, uint64_t address, size_t size) {
    return InRanges(r.owned,address,size) || InRanges(r.shared,address,size);
}
bool VerifyPages(uint64_t address, size_t size, bool write, bool executable) {
    uint64_t end = address + size;
    while (address < end) {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<void*>(address), &info, sizeof(info)) ||
            info.State != MEM_COMMIT || (info.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
        DWORD p = info.Protect & 0xff;
        bool rx = p == PAGE_EXECUTE_READ || p == PAGE_EXECUTE_READWRITE || p == PAGE_EXECUTE_WRITECOPY;
        bool rw = p == PAGE_READWRITE || p == PAGE_WRITECOPY || p == PAGE_EXECUTE_READWRITE || p == PAGE_EXECUTE_WRITECOPY;
        bool readable = p == PAGE_READONLY || rw || rx;
        if ((executable && !rx) || (write && !rw) || !readable) return false;
        uint64_t next = reinterpret_cast<uintptr_t>(info.BaseAddress) + info.RegionSize;
        if (next <= address) return false;
        address = next;
    }
    return true;
}
}
bool ExposeShared(void* address, size_t size) {
    if (!address || !size || uintptr_t(address)>UINT64_MAX-size) return false;
    auto& r=Memory(); std::unique_lock lock(r.lock);
    if (!VerifyPages(uintptr_t(address),size,false,false)) return false;
    auto& n=r.shared[uintptr_t(address)]; n=std::max(n,size);
    return true;
}
void ForgetShared(void* address) {
    auto& r=Memory(); std::unique_lock lock(r.lock); r.shared.erase(uintptr_t(address));
}
bool ReadGuest(uint64_t address, void* out, size_t size, bool executable) {
    auto& r = Memory();
    std::shared_lock lock(r.lock);
    if (!out || !(executable ? InRanges(r.owned,address,size) : Contains(r,address,size)) || !VerifyPages(address, size, false, executable)) return false;
    // OS validates the actual access too; no unsafe dereference of guest PCs.
    SIZE_T read = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), out, size, &read) && read == size;
}
bool GuestWritable(uint64_t address,size_t size) {
    auto& r=Memory();std::shared_lock lock(r.lock);
    return Contains(r,address,size)&&VerifyPages(address,size,true,false);
}
bool WriteGuest(uint64_t address, const void* in, size_t size) {
    auto& r = Memory();
    std::unique_lock lock(r.lock);
    if (!in || !Contains(r, address, size) || !VerifyPages(address, size, true, false)) return false;
    std::memcpy(reinterpret_cast<void*>(address), in, size);
    return true;
}
bool CompareWriteGuest(uint64_t address, const void* expected, const void* value, size_t size) {
    auto& r = Memory();
    std::unique_lock lock(r.lock);
    if (!expected || !value || !Contains(r, address, size) || !VerifyPages(address, size, true, false) ||
        (size != 1 && size != 2 && size != 4 && size != 8 && size != 16) || address % size) return false;
    auto* p = reinterpret_cast<void*>(address);
    // Interlocked CAS shares ordering with native host code for aligned scalar
    // atomics; 128-bit pairs use the x64 compare-exchange primitive.
    switch (size) {
    case 1: { char a,b; std::memcpy(&a,expected,1); std::memcpy(&b,value,1);
        return InterlockedCompareExchange8(static_cast<volatile char*>(p), b, a) == a; }
    case 2: { short a,b; std::memcpy(&a,expected,2); std::memcpy(&b,value,2);
        return InterlockedCompareExchange16(static_cast<volatile short*>(p), b, a) == a; }
    case 4: { long a,b; std::memcpy(&a,expected,4); std::memcpy(&b,value,4);
        return InterlockedCompareExchange(static_cast<volatile long*>(p), b, a) == a; }
    case 8: { long long a,b; std::memcpy(&a,expected,8); std::memcpy(&b,value,8);
        return InterlockedCompareExchange64(static_cast<volatile long long*>(p), b, a) == a; }
    case 16: { alignas(16) long long a[2],b[2]; std::memcpy(a,expected,16); std::memcpy(b,value,16);
        return InterlockedCompareExchange128(static_cast<volatile long long*>(p), b[1], b[0], a) != 0; }
    default: return false;
    }
}
#endif
size_t PageSize() {
#if defined(_WIN32)
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    return info.dwPageSize;
#else
    const long p = sysconf(_SC_PAGESIZE);
    return p > 0 ? static_cast<size_t>(p) : 4096;
#endif
}

void* Reserve(size_t size) {
    if (!size) return nullptr;
#if defined(_WIN32)
    void* p = VirtualAlloc(nullptr, size, MEM_RESERVE, PAGE_NOACCESS);
    if (p) { auto& r = Memory(); std::unique_lock lock(r.lock); r.owned.emplace(reinterpret_cast<uintptr_t>(p), size); }
    return p;
#else
    auto* p = mmap(nullptr, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    return p == MAP_FAILED ? nullptr : p;
#endif
}
bool CommitReadWrite(void* address, size_t size) {
    if (!address || !size) return false;
#if defined(_WIN32)
    auto& r = Memory(); std::unique_lock lock(r.lock);
    return InRanges(r.owned, reinterpret_cast<uintptr_t>(address), size) &&
           VirtualAlloc(address, size, MEM_COMMIT, PAGE_READWRITE) == address;
#else
    return mprotect(address, size, PROT_READ | PROT_WRITE) == 0;
#endif
}
bool DiscardReadWrite(void* address, size_t size) {
    if (!address || !size) return false;
#if defined(_WIN32)
    auto& r = Memory(); std::unique_lock lock(r.lock);
    if (!InRanges(r.owned, reinterpret_cast<uintptr_t>(address), size)) return false;
    // Unlike MEM_RESET, decommit+commit guarantees zero contents on reuse.
    return VirtualFree(address, size, MEM_DECOMMIT) &&
           VirtualAlloc(address, size, MEM_COMMIT, PAGE_READWRITE) == address;
#else
    return madvise(address, size, MADV_DONTNEED) == 0;
#endif
}

void* MapReadWrite(size_t size) {
    if (!size) return nullptr;
#if defined(_WIN32)
    void* p = VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (p) { auto& r = Memory(); std::unique_lock lock(r.lock); r.owned.emplace(reinterpret_cast<uintptr_t>(p), size); }
    return p;
#else
    void* p = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? nullptr : p;
#endif
}

int Protect(void* address, size_t size, int protection) {
    if (!address || !size || (protection & ~(Read | Write | Execute))) return -1;
#if defined(_WIN32)
    DWORD mode = PAGE_NOACCESS;
    if (protection & Execute)
        mode = protection & Write ? PAGE_EXECUTE_READWRITE :
               protection & Read ? PAGE_EXECUTE_READ : PAGE_EXECUTE;
    else if (protection & Write) mode = PAGE_READWRITE;
    else if (protection & Read) mode = PAGE_READONLY;
    auto& r = Memory(); std::unique_lock lock(r.lock);
    DWORD previous = 0;
    return VirtualProtect(address, size, mode, &previous) ? 0 : -1;
#else
    int mode = PROT_NONE;
    if (protection & Read) mode |= PROT_READ;
    if (protection & Write) mode |= PROT_WRITE;
    if (protection & Execute) mode |= PROT_EXEC;
    return mprotect(address, size, mode);
#endif
}

void Unmap(void* address, size_t size) {
    if (!address) return;
#if defined(_WIN32)
    (void)size;
    auto& r = Memory(); std::unique_lock lock(r.lock);
    if (VirtualFree(address, 0, MEM_RELEASE)) r.owned.erase(reinterpret_cast<uintptr_t>(address));
#else
    munmap(address, size);
#endif
}
} // namespace dsr::vm
