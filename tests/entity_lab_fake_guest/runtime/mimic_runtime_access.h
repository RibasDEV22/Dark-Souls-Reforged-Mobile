// Host-only test stand-in for the guest address space and native calls.
// Never included in the Android/runtime target.
#pragma once
#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <tuple>
#include <type_traits>
#include <vector>
namespace dsr {
namespace test_guest {
inline std::vector<uint8_t> mainMemory(0x2600000),heapMemory(0x400000);
inline size_t nextAlloc=0;
inline uintptr_t Alloc(size_t n){
    size_t offset=nextAlloc;nextAlloc=(nextAlloc+n+15)&~size_t(15);
    assert(nextAlloc<=heapMemory.size());
    auto p=reinterpret_cast<uintptr_t>(heapMemory.data()+offset);
    std::memset(reinterpret_cast<void*>(p),0,n);return p;
}
template<class T> void Write(uintptr_t p,T v){std::memcpy(reinterpret_cast<void*>(p),&v,sizeof(v));}
template<class T> T Read(uintptr_t p){T v{};std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof(v));return v;}
inline unsigned destroyed=0;
inline uintptr_t Lookup(uintptr_t manager,uint32_t key){
    auto group=Read<uintptr_t>(manager+0x430+size_t((key>>14)&63)*8);
    auto slot=key&0x3fff;
    if(!group||slot>=Read<uint32_t>(group))return 0;
    return Read<uintptr_t>(Read<uintptr_t>(group+8)+size_t(slot)*0x38);
}
inline void Pass(uintptr_t manager){
    // Model the verified original transition 2 -> 3 -> 0 and loading 1 -> 0.
    auto n=Read<int32_t>(manager+0x170);
    for(int g=0;g<n;++g){
        auto group=Read<uintptr_t>(manager+0x178+size_t(g)*0x18);
        auto table=Read<uintptr_t>(group+8);
        for(int i=0;i<Read<int32_t>(group);++i){
            auto p=table+size_t(i)*0x38;
            if(!Read<uintptr_t>(p))continue;
            int actual=Read<int32_t>(p+0x10),desired=Read<int32_t>(p+0x14);
            if(!desired&&actual==2)Write(p+0x10,int32_t(3));
            else if(!desired&&(actual==3||actual==1))Write(p+0x10,int32_t(0));
        }
    }
}
}
namespace player_reader {
inline bool InRange(uintptr_t base,size_t size,uintptr_t p,size_t n){
    return p>=base&&n<=size&&p-base<=size-n;
}
}
struct Runtime {
    struct Main {
        uintptr_t Addr(uint64_t offset)const{return reinterpret_cast<uintptr_t>(test_guest::mainMemory.data())+offset;}
        bool HookCall(uint64_t,uint32_t,const void*,std::string*){return true;}
    } main;
    struct Segment {uint64_t mem_offset,size;};
    struct NSO {
        Segment text{0,0x1000000},rodata{0x1000000,0x1000000},data{0x2000000,0x600000};
        uint64_t bss_size=0;
    } main_nso;
};
inline Runtime& GetRuntime(){static Runtime r;return r;}
namespace arch {
template<class R=void,class... A> R GuestCall(const void*,A...){
    if constexpr(!std::is_void_v<R>)return R{};
}
}
namespace player_mimic::runtime_access {
using Clock=std::chrono::steady_clock;
inline std::atomic<bool> netEnabled{false};
using test_guest::Write;
struct Heap {
    bool Contains(uintptr_t p,size_t n,size_t alignment=8)const{
        return p%alignment==0&&player_reader::InRange(reinterpret_cast<uintptr_t>(test_guest::heapMemory.data()),test_guest::heapMemory.size(),p,n);
    }
    template<class T>T Read(uintptr_t p)const{return Contains(p,sizeof(T),alignof(T))?test_guest::Read<T>(p):T{};}
};
inline bool TextTarget(const Runtime& rt,uintptr_t addr){
    return player_reader::InRange(rt.main.Addr(rt.main_nso.text.mem_offset),rt.main_nso.text.size,addr,4)&&addr%4==0;
}
template<class R=void,class... A> R Call(const Runtime&,uint64_t off,A... args){
    if constexpr(sizeof...(A)==2){
        auto t=std::tuple<A...>{args...};
        using First=std::tuple_element_t<0,decltype(t)>;
        using Second=std::tuple_element_t<1,decltype(t)>;
        if constexpr(std::is_integral_v<First>&&std::is_integral_v<Second>&&std::is_same_v<R,uintptr_t>){
            if(off==0x323b58)return test_guest::Lookup(uintptr_t(std::get<0>(t)),uint32_t(std::get<1>(t)));
        }
        if constexpr(std::is_floating_point_v<First>&&std::is_integral_v<Second>){
            if(off==0x322c60)test_guest::Pass(uintptr_t(std::get<1>(t)));
        }
    }
    if constexpr(!std::is_void_v<R>)return R{};
}
}
inline uintptr_t dsr_guest_call8(const void* fn,uintptr_t group,uintptr_t slot,uintptr_t,uintptr_t,
                                uintptr_t,uintptr_t,uintptr_t,uintptr_t){
    if(reinterpret_cast<uintptr_t>(fn)==GetRuntime().main.Addr(0x2ec528)){
        auto p=test_guest::Read<uintptr_t>(group+8)+slot*0x38;
        assert(test_guest::Read<uintptr_t>(p)&&!test_guest::Read<uintptr_t>(p+8));
        assert(!test_guest::Read<int32_t>(p+0x10)&&!test_guest::Read<int32_t>(p+0x14));
        std::memset(reinterpret_cast<void*>(p),0,0x38);++test_guest::destroyed;
    }
    return 0;
}
}
