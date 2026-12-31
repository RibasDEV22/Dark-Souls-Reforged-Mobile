#pragma once
// Strict UTF-8 decoding for the Windows guest-libc wide character adapters.
#include <cstdint>
#include <cstddef>
#include <string_view>
namespace dsr::desktop::guest_utf8 {
inline bool ValidCodepoint(uint32_t c){return c<=0x10ffff&&(c<0xd800||c>0xdfff);}
inline size_t SequenceBytes(uint8_t first){
    return first<0x80?1:first>=0xc2&&first<=0xdf?2:first>=0xe0&&first<=0xef?3:first>=0xf0&&first<=0xf4?4:0;
}
inline bool Next(std::string_view text,size_t& i,uint32_t& c){
    if(i>=text.size())return false;
    const uint8_t first=uint8_t(text[i++]);
    const size_t total=SequenceBytes(first);
    if(!total||total-1>text.size()-i)return false;
    if(total==1){c=first;return true;}
    const uint32_t min=total==2?0x80:total==3?0x800:0x10000;
    c=first&(total==2?31:total==3?15:7);
    for(size_t n=1;n<total;++n){
        const uint8_t b=uint8_t(text[i++]);
        if((b&0xc0)!=0x80)return false;
        c=(c<<6)|(b&63);
    }
    return c>=min&&ValidCodepoint(c);
}
}
