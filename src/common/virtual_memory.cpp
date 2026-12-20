#include "common/virtual_memory.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace dsr::vm {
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

void* MapReadWrite(size_t size) {
    if (!size) return nullptr;
#if defined(_WIN32)
    return VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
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
    VirtualFree(address, 0, MEM_RELEASE);
#else
    munmap(address, size);
#endif
}
} // namespace dsr::vm
