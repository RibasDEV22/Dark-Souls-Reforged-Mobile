#include "arch/x64/guest_quad.h"
#include "arch/x64/guest_abi.h"
#include "hle/registry.h"
#include <boost/multiprecision/cpp_bin_float.hpp>
#include <bit>
#include <cstdint>

namespace dsr::arch::x64 {
namespace {
using Float=boost::multiprecision::number<boost::multiprecision::cpp_bin_float<
    256, boost::multiprecision::digit_base_2, void, int32_t, -40000, 40000>>;
using Words=std::array<uint64_t,2>; // little endian in AAPCS64 Q register
constexpr uint64_t kSign=1ULL<<63, kFraction=(1ULL<<48)-1;
constexpr uint64_t kExp=0x7fffULL<<48, kQuiet=1ULL<<47;
bool Negative(const Words& x){return (x[1]&kSign)!=0;}
bool Zero(const Words& x){return !(x[0]||(x[1]&~kSign));}
bool Nan(const Words& x){return (x[1]&kExp)==kExp&&(x[0]||(x[1]&kFraction));}
bool Infinity(const Words& x){return (x[1]&~kSign)==kExp&&!x[0];}
Words Inf(bool sign){return {0,kExp|(sign?kSign:0)};}
Words SignedZero(bool sign){return {0,sign?kSign:0};}
Words Quiet(Words x){x[1]|=kQuiet;return x;}
Words Invalid(){return {0,kExp|kQuiet};}
Float Finite(const Words& x){
    const unsigned exponent=unsigned((x[1]>>48)&0x7fff);
    Float fraction=ldexp(Float(x[1]&kFraction),64)+Float(x[0]);
    if(exponent)fraction+=ldexp(Float(1),112);
    Float value=ldexp(fraction,(exponent?int(exponent):1)-16383-112);
    return Negative(x)?-value:value;
}
constexpr int kMinNormal=-16382, kMaxNormal=16383;
// Round only at the binary128 boundary, using ties to even. 256 significand
// bits are enough for the exact product of two finite 113-bit operands and
// for addition where the smaller operand can influence the binary128 result.
Words Pack(Float value,bool zero_sign=false){
    if(value==0)return SignedZero(zero_sign);
    const bool sign=value<0;
    if(sign)value=-value;
    int exp=0;
    const Float mantissa=frexp(value,&exp);
    int unbiased=exp-1;
    if(unbiased>kMaxNormal)return Inf(sign);
    Float scaled=unbiased>=kMinNormal?ldexp(mantissa,113):ldexp(value,16494);
    Float integer=floor(scaled);
    const Float remainder=scaled-integer;
    const Float two64=ldexp(Float(1),64);
    Float upper=floor(integer/two64);
    const uint64_t tail=(integer-upper*two64).convert_to<uint64_t>();
    if(remainder>Float(0.5)||(remainder==Float(0.5)&&(tail&1)))integer+=1;
    if(integer==0)return SignedZero(sign);
    const Float hidden=ldexp(Float(1),112);
    unsigned exponent=0;
    if(unbiased>=kMinNormal){
        if(integer>=hidden*2){integer/=2;++unbiased;}
        if(unbiased>kMaxNormal)return Inf(sign);
        exponent=unsigned(unbiased+16383);
        integer-=hidden;
    }else if(integer>=hidden){
        // Rounding the greatest subnormal can yield the least normal.
        exponent=1;integer-=hidden;
    }
    upper=floor(integer/two64);
    const uint64_t lo=(integer-upper*two64).convert_to<uint64_t>();
    return {lo, (upper.convert_to<uint64_t>()&kFraction)|(uint64_t(exponent)<<48)|(sign?kSign:0)};
}
Words Add(const Words& a,const Words& b){
    if(Nan(a))return Quiet(a);if(Nan(b))return Quiet(b);
    if(Infinity(a)&&Infinity(b))return Negative(a)==Negative(b)?a:Invalid();
    if(Infinity(a))return a;if(Infinity(b))return b;
    if(Zero(a)&&Zero(b))return SignedZero(Negative(a)&&Negative(b));
    return Pack(Finite(a)+Finite(b));
}
Words Multiply(const Words& a,const Words& b){
    if(Nan(a))return Quiet(a);if(Nan(b))return Quiet(b);
    const bool sign=Negative(a)!=Negative(b);
    if((Infinity(a)&&Zero(b))||(Infinity(b)&&Zero(a)))return Invalid();
    if(Infinity(a)||Infinity(b))return Inf(sign);
    if(Zero(a)||Zero(b))return SignedZero(sign);
    return Pack(Finite(a)*Finite(b),sign);
}
int Compare(const Words& a,const Words& b){
    // Compiler-rt __lttf2 returns positive for unordered (NaN).
    if(Nan(a)||Nan(b))return 1;
    if(a==b||(Zero(a)&&Zero(b)))return 0;
    if(Negative(a)!=Negative(b))return Negative(a)?-1:1;
    const bool less=(a[1]&~kSign)<(b[1]&~kSign)||
        ((a[1]&~kSign)==(b[1]&~kSign)&&a[0]<b[0]);
    return less!=Negative(a)?-1:1;
}
bool AddBridge(uintptr_t,Frame& f,std::string&){f.v[0]=Add(f.v[0],f.v[1]);return true;}
bool MultiplyBridge(uintptr_t,Frame& f,std::string&){f.v[0]=Multiply(f.v[0],f.v[1]);return true;}
bool LessBridge(uintptr_t,Frame& f,std::string&){f.x[0]=Encode(Compare(f.v[0],f.v[1]));return true;}
bool FromIntBridge(uintptr_t,Frame& f,std::string&){f.v[0]=Pack(Float(std::bit_cast<int64_t>(f.x[0])));return true;}
void Register(const char* name,Bridge bridge){
    const auto target=reinterpret_cast<uintptr_t>(bridge);
    RegisterBridge(target,bridge);
    hle::Register(name,reinterpret_cast<void*>(target),false);
}
}
void RegisterGuestQuadBridges(){
    Register("__addtf3",AddBridge);
    Register("__multf3",MultiplyBridge);
    Register("__lttf2",LessBridge);
    Register("__floatditf",FromIntBridge);
}
}
