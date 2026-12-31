#pragma once
#include <cstddef>
#include <cstdint>
#include <array>

namespace dsr::native_world_snapshot {
constexpr size_t kInfeBytes=0x330;
constexpr size_t kMaxBitmapBytes=64*1024;
constexpr size_t kMaxRegions=64;
enum class BitmapKind { Character, Object };
inline uint16_t U16(const uint8_t* p){return uint16_t(p[0])|uint16_t(p[1])<<8;}
inline uint32_t U32(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
// Require the exact known 1.0.0 layout, exact map index and real local
// descriptor counts supplied by an audited live manager before import.
inline bool ValidateInfe(const uint8_t* data,size_t size,uint16_t index,uint32_t category1Count,uint32_t category6Count){
    if(!data||size!=kInfeBytes||!index||index>=category1Count||index>=category6Count)return false;
    if(U32(data)!=0x45464e49||U16(data+4)!=1||U16(data+6)!=3||U32(data+8)!=12)return false;
    constexpr std::array<uint32_t,3> sizes{0x140,0x140,0x80}, offsets{0x30,0x170,0x2b0};
    constexpr std::array<uint16_t,3> categories{0,1,6};
    for(size_t i=0;i<3;++i){
        const auto* row=data+12+i*12;
        if(U32(row)!=sizes[i]||U16(row+4)!=index||U16(row+6)!=categories[i]||U32(row+8)!=offsets[i])return false;
    }
    return true;
}
// A validated local map/count lookup is required: native bitmaps use
// ordinal entity indices rather than portable entity IDs.
template<class Lookup> bool ValidateBitmap(const uint8_t* data,size_t size,BitmapKind kind,Lookup lookup){
    if(!data||size<20||size>kMaxBitmapBytes)return false;
    const bool chr=kind==BitmapKind::Character;
    if(U32(data)!=(chr?0x43485220u:0x4f424a20u)||U32(data+4)!=(chr?0x10080300u:0x10051200u))return false;
    std::array<uint32_t,kMaxRegions> seen{};size_t count=0,at=8;
    while(size-at>=12){
        const auto* p=data+at;
        const uint32_t map=U32(p),length=U32(p+4),entities=U32(p+8);
        if(map==0xffffffffu)return length==0&&entities==0&&size-at==12;
        if(!map||!entities||entities>65536||count>=seen.size())return false;
        if(length!=12+(entities+7)/8||length>size-at||lookup(map)!=entities)return false;
        for(size_t i=0;i<count;++i)if(seen[i]==map)return false;
        seen[count++]=map;
        if(entities%8&&(p[length-1]>>(entities%8)))return false;
        at+=length;
    }
    return false;
}
}
