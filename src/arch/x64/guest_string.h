#pragma once
// Nintendo's guest imports use the 24-byte little-endian libc++ v1 string
// representation, not a Win64 std::string object. Allocate its character
// storage through the game's allocator so inline guest code can free it.
#include "runtime/runtime.h"
#include "common/log.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>

namespace dsr::arch::x64 {
class GuestString {
    union Storage {
        struct {uint64_t cap,size;char* ptr;} long_;
        struct {uint8_t count;char bytes[23];} small;
        uint8_t raw[24];
        Storage():raw{}{}
    } storage_;
    bool Long()const {return (storage_.raw[0]&1)!=0;}
    size_t Capacity()const {return Long()?(storage_.long_.cap&~uint64_t(1))-1:22;}
    char* Data(){return Long()?storage_.long_.ptr:storage_.small.bytes;}
    void Size(size_t n){if(Long())storage_.long_.size=n;else storage_.small.count=uint8_t(n<<1);Data()[n]='\0';}
    void Free(){if(Long())dsr::GuestFree(storage_.long_.ptr);}
    void Grow(size_t n){
        if(n<=Capacity())return;
        if(n>SIZE_MAX-32)FATAL("guest.string","string capacity overflow");
        size_t alloc=(n+16)&~size_t(15); // even allocation count; cap field stores count | 1
        if(alloc<=n)FATAL("guest.string","string capacity overflow");
        char* next=static_cast<char*>(dsr::GuestMalloc(alloc));
        if(!next)FATAL("guest.string","guest string allocation failed");
        const auto old=size();std::memcpy(next,Data(),old+1);Free();
        storage_.long_={uint64_t(alloc)|1,uint64_t(old),next};
    }
    void Assign(std::string_view text){
        // May alias this object, so preserve source through any reallocation.
        std::string copy(text);
        Grow(copy.size());std::memcpy(Data(),copy.data(),copy.size());Size(copy.size());
    }
public:
    GuestString()=default;
    GuestString(const char* s,size_t n){Assign({s,n});}
    GuestString(size_t n,char c){Grow(n);std::memset(Data(),c,n);Size(n);}
    explicit GuestString(const std::string& s){Assign(s);}
    GuestString(const GuestString& s){Assign({s.c_str(),s.size()});}
    GuestString(const GuestString& s,size_t pos,size_t n){
        if(pos>s.size())FATAL("guest.string","substring offset out of range");
        Assign({s.c_str()+pos,std::min(n,s.size()-pos)});
    }
    ~GuestString(){Free();}
    GuestString& operator=(const GuestString& s){if(this!=&s)Assign({s.c_str(),s.size()});return *this;}
    size_t size()const{return Long()?storage_.long_.size:storage_.small.count>>1;}
    const char* c_str()const{return Long()?storage_.long_.ptr:storage_.small.bytes;}
    void reserve(size_t n){Grow(n);}
    void resize(size_t n,char c){const size_t old=size();Grow(n);if(n>old)std::memset(Data()+old,c,n-old);Size(n);}
    void assign(const char* s){Assign(s);}
    void append(const char* s,size_t n){
        if(n>SIZE_MAX-size())FATAL("guest.string","append overflow");
        std::string copy(s,n);const auto old=size();Grow(old+n);std::memcpy(Data()+old,copy.data(),n);Size(old+n);
    }
    void append(const char* s){append(s,std::strlen(s));}
    void push_back(char c){append(&c,1);}
    int compare(const char* s)const{return std::string_view(c_str(),size()).compare(s);}
    int compare(size_t pos,size_t n,const char* s,size_t len)const{
        if(pos>size())FATAL("guest.string","compare offset out of range");
        return std::string_view(c_str()+pos,std::min(n,size()-pos)).compare(std::string_view(s,len));
    }
};
static_assert(sizeof(GuestString)==24);
}
