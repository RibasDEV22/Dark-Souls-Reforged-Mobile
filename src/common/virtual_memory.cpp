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
#include <vector>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace dsr::vm {
#if defined(_WIN32)
namespace {
// VM-owned ranges use a compact per-page permission table. The table and
// mapping lifetime share the same lock; no per-load VirtualQuery or kernel
// copy is needed for known, committed pages. Shared host objects stay on
// the conservative OS-validated path.
constexpr uint8_t kCommitted=8;
size_t HostPage(){static const size_t p=[](){SYSTEM_INFO i{};GetSystemInfo(&i);return size_t(i.dwPageSize);}();return p;}
struct Owned {
    size_t size;
    std::vector<uint8_t> pages;
    Owned(size_t n,uint8_t access):size(n),pages((n-1)/HostPage()+1,access){}
};
struct Regions {
    std::shared_mutex lock;
    std::map<uintptr_t, Owned> owned;
    std::map<uintptr_t,size_t> shared;
};
using OwnedMap=std::map<uintptr_t,Owned>;
template<class M> auto Owner(M& ranges,uint64_t address,size_t size){
    auto found=ranges.end();
    if(!size||address>UINT64_MAX-size)return found;
    auto it=ranges.upper_bound(uintptr_t(address));
    if(it==ranges.begin())return found;
    --it;const uint64_t offset=address-it->first;
    if(offset<=it->second.size&&size<=it->second.size-offset)return it;
    return found;
}
template<class It> bool PageAccess(It it,uint64_t addr,size_t n,uint8_t bits){
    size_t lo=(addr-it->first)/HostPage(),hi=(addr-it->first+n-1)/HostPage();
    for(size_t i=lo;i<=hi;++i)if((it->second.pages[i]&bits)!=bits)return false;
    return true;
}
void MarkPages(OwnedMap::iterator it,uint64_t addr,size_t n,uint8_t bits){
    size_t lo=(addr-it->first)/HostPage(),hi=(addr-it->first+n-1)/HostPage();
    std::fill(it->second.pages.begin()+lo,it->second.pages.begin()+hi+1,bits);
}
Regions& Memory() { static auto* r = new Regions; return *r; }
bool InRanges(const std::map<uintptr_t,size_t>& ranges, uint64_t address, size_t size) {
    if (!size || address > UINT64_MAX - size) return false;
    // Host data registrations may overlap (an exported field within a
    // larger object). Do not let the closest smaller entry hide its parent.
    auto it=ranges.upper_bound(uintptr_t(address));
    while(it!=ranges.begin()){--it;const uint64_t offset=address-it->first;
        if(offset<=it->second&&size<=it->second-offset)return true;
    }
    return false;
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
    auto& r=Memory();std::shared_lock lock(r.lock);
    if(!out||!size||address>UINT64_MAX-size)return false;
    auto it=Owner(r.owned,address,size);
    if(it!=r.owned.end()){
        uint8_t required=kCommitted|Read|(executable?Execute:0);
        if(!PageAccess(it,address,size,required))return false;
        // Geometry watch changes RW to RO only; reads remain valid. Other
        // protection changes are serialized with the registry lock.
        std::memcpy(out,reinterpret_cast<const void*>(address),size);
        return true;
    }
    if(executable||!InRanges(r.shared,address,size)||!VerifyPages(address,size,false,false))return false;
    SIZE_T read=0;
    return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(address),out,size,&read)&&read==size;
}
bool GuestWritable(uint64_t address,size_t size) {
    auto& r=Memory();std::shared_lock lock(r.lock);
    auto it=Owner(r.owned,address,size);
    if(it!=r.owned.end())return PageAccess(it,address,size,kCommitted|Write);
    return InRanges(r.shared,address,size)&&VerifyPages(address,size,true,false);
}
bool WriteGuest(uint64_t address, const void* in, size_t size) {
    auto& r=Memory();std::unique_lock lock(r.lock);
    if(!in)return false;
    auto it=Owner(r.owned,address,size);
    if(it!=r.owned.end()){
        if(!PageAccess(it,address,size,kCommitted|Write))return false;
        // Logical permissions are authoritative for VM-owned mappings.
        // A concurrent geometry arm may make a logically writable page RO;
        // the synchronized vectored handler releases it and retries the copy.
        // Unmap/commit/protect still take this same registry lock.
    }else if(!InRanges(r.shared,address,size)||!VerifyPages(address,size,true,false))return false;
    std::memcpy(reinterpret_cast<void*>(address),in,size);return true;
}
bool CompareWriteGuest(uint64_t address, const void* expected, const void* value, size_t size) {
    auto& r = Memory();
    std::unique_lock lock(r.lock);
    if (!expected || !value || (size != 1 && size != 2 && size != 4 && size != 8 && size != 16) || address % size) return false;
    auto it=Owner(r.owned,address,size);
    if(it!=r.owned.end()){
        if(!PageAccess(it,address,size,kCommitted|Write))return false;
    }else if(!InRanges(r.shared,address,size)||!VerifyPages(address,size,true,false))return false;
    auto* p = reinterpret_cast<void*>(address);
    // GNU-style Clang/GCC on Windows do not consistently expose every
    // MSVC Interlocked intrinsic through windows.h. Use compiler atomics
    // for the scalar sizes, preserving sequentially consistent ordering.
    const auto scalar=[&]<class T>(){
        static_assert(__atomic_always_lock_free(sizeof(T),nullptr));
        T a{},b{};std::memcpy(&a,expected,sizeof(T));std::memcpy(&b,value,sizeof(T));
        return __atomic_compare_exchange_n(static_cast<T*>(p),&a,b,false,
                                           __ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST);
    };
    switch(size){
    case 1:return scalar.template operator()<uint8_t>();
    case 2:return scalar.template operator()<uint16_t>();
    case 4:return scalar.template operator()<uint32_t>();
    case 8:return scalar.template operator()<uint64_t>();
    case 16:{
        // Windows x64 uses CMPXCHG16B for aligned 128-bit compare-and-swap.
        // Avoid unavailable SDK aliases and external libatomic calls; a
        // software lock would not be atomic against native host accesses.
        static const bool supported=IsProcessorFeaturePresent(PF_COMPARE_EXCHANGE128)!=FALSE;
        if(!supported)return false;
        struct alignas(16) Pair{uint64_t lo,hi;};
        static_assert(sizeof(Pair)==16);
        Pair before{},after{};
        std::memcpy(&before,expected,16);std::memcpy(&after,value,16);
        uint8_t matched;
        __asm__ volatile("lock cmpxchg16b %1\n\tsetz %0"
            : "=q"(matched),"+m"(*static_cast<Pair*>(p)),"+a"(before.lo),"+d"(before.hi)
            : "b"(after.lo),"c"(after.hi)
            : "cc","memory");
        return matched!=0;
    }
    default:return false;
    }
}
#endif
size_t PageSize() {
#if defined(_WIN32)
    return HostPage();
#else
    const long p = sysconf(_SC_PAGESIZE);
    return p > 0 ? static_cast<size_t>(p) : 4096;
#endif
}

void* Reserve(size_t size) {
    if (!size) return nullptr;
#if defined(_WIN32)
    void* p = VirtualAlloc(nullptr, size, MEM_RESERVE, PAGE_NOACCESS);
    if (p) { auto& r = Memory(); std::unique_lock lock(r.lock); r.owned.try_emplace(reinterpret_cast<uintptr_t>(p),size,0); }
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
    auto it=Owner(r.owned,uintptr_t(address),size);
    if(it==r.owned.end()||uintptr_t(address)%HostPage()||
       VirtualAlloc(address,size,MEM_COMMIT,PAGE_READWRITE)!=address)return false;
    MarkPages(it,uintptr_t(address),size,kCommitted|Read|Write);return true;
#else
    return mprotect(address, size, PROT_READ | PROT_WRITE) == 0;
#endif
}
bool DiscardReadWrite(void* address, size_t size) {
    if (!address || !size) return false;
#if defined(_WIN32)
    auto& r = Memory(); std::unique_lock lock(r.lock);
    auto it=Owner(r.owned,uintptr_t(address),size);
    if(it==r.owned.end()||uintptr_t(address)%HostPage()||size%HostPage())return false;
    // Record decommit even if subsequent recommit fails.
    if(!VirtualFree(address,size,MEM_DECOMMIT))return false;
    MarkPages(it,uintptr_t(address),size,0);
    if(VirtualAlloc(address,size,MEM_COMMIT,PAGE_READWRITE)!=address)return false;
    MarkPages(it,uintptr_t(address),size,kCommitted|Read|Write);return true;
#else
    return madvise(address, size, MADV_DONTNEED) == 0;
#endif
}

void* MapReadWrite(size_t size) {
    if (!size) return nullptr;
#if defined(_WIN32)
    void* p = VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (p) { auto& r = Memory(); std::unique_lock lock(r.lock); r.owned.try_emplace(reinterpret_cast<uintptr_t>(p),size,kCommitted|Read|Write); }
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
    auto it=Owner(r.owned,uintptr_t(address),size);
    if(!VirtualProtect(address,size,mode,&previous))return -1;
    if(it!=r.owned.end())MarkPages(it,uintptr_t(address),size,kCommitted|uint8_t(protection)|((protection&Write)?Read:0));
    return 0;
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
