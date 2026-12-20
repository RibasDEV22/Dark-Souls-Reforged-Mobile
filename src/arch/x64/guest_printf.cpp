#include "arch/x64/guest_printf.h"
#include "common/virtual_memory.h"
#include "common/log.h"
#include "hle/registry.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace dsr::arch::x64 {
namespace {
constexpr size_t kMaxString=1024*1024;
struct GuestVaList { uint64_t stack, gr_top, vr_top; int32_t gr_off,vr_off; };
static_assert(sizeof(GuestVaList)==32);
struct Arguments {
    Frame& frame; Cursor cursor; GuestVaList va{}; bool indirect=false,good=true;
    uint64_t Next(bool fp=false) {
        if(!indirect) return fp ? Encode(cursor.Read<double>(frame)) : cursor.Read<uint64_t>(frame);
        uint64_t address=0;
        int32_t& off=fp?va.vr_off:va.gr_off;
        uint64_t top=fp?va.vr_top:va.gr_top;
        const int stride=fp?16:8;
        if(off<0) {
            if(off < -(fp?128:64) || off%stride || top < uint64_t(-int64_t(off))) {good=false;return 0;}
            address=top-uint64_t(-int64_t(off)); off+=stride;
        } else {
            address=va.stack;
            if(address>UINT64_MAX-8) {good=false;return 0;}
            va.stack+=8;
        }
        uint64_t value=0;
        if(!vm::ReadGuest(address,&value,8))good=false;
        return value;
    }
    bool Good() const { return good && cursor.valid; }
};
bool ReadText(uint64_t address,std::string& out,size_t max=kMaxString) {
    if(!address) {out="(null)";return true;}
    out.clear();
    for(size_t i=0;i<max;i++){
        char c=0;
        if(address>UINT64_MAX-i || !vm::ReadGuest(address+i,&c,1))return false;
        if(!c)return true;
        out.push_back(c);
    }
    return max<kMaxString;
}
template<class T> bool Append(std::string& out,const std::string& spec,T value) {
    const int count=std::snprintf(nullptr,0,spec.c_str(),value);
    if(count<0 || size_t(count)>kMaxString-out.size())return false;
    std::vector<char> buf(size_t(count)+1);
    if(std::snprintf(buf.data(),buf.size(),spec.c_str(),value)!=count)return false;
    out.append(buf.data(),size_t(count));return true;
}
bool Format(Arguments& args,uint64_t address,std::string& out,std::string& error) {
    std::string fmt;
    if(!address||!ReadText(address,fmt)){error="Unreadable guest printf format";return false;}
    for(size_t i=0;i<fmt.size();) {
        char c=fmt[i++];
        if(c!='%') {if(out.size()==kMaxString)return false;out+=c;continue;}
        if(i<fmt.size()&&fmt[i]=='%'){++i;if(out.size()==kMaxString)return false;out+='%';continue;}
        std::string spec="%";
        while(i<fmt.size()&&strchr("-+ #0",fmt[i]))spec+=fmt[i++];
        auto number=[&](int& n,bool& present)->bool{
            n=0;present=false;
            if(i<fmt.size()&&fmt[i]=='*'){++i;n=int32_t(args.Next());present=true;return n>=-int(kMaxString)&&n<=int(kMaxString);}
            while(i<fmt.size()&&fmt[i]>='0'&&fmt[i]<='9'){
                if(n>int(kMaxString)/10)return false;
                n=n*10+fmt[i++]-'0';present=true;
                if(n>int(kMaxString))return false;
            }return true;
        };
        int width=0,precision=0;bool has_width=false,has_precision=false;
        if(!number(width,has_width))return false;
        if(has_width){if(width<0){spec+='-';width=-width;}spec+=std::to_string(width);}
        if(i<fmt.size()&&fmt[i]=='.') {
            ++i;if(!number(precision,has_precision))return false;
            has_precision=precision>=0; if(has_precision){spec+='.';spec+=std::to_string(precision);}
        }
        std::string length;
        if(i<fmt.size()&&strchr("hljztL",fmt[i])){
            length+=fmt[i++];
            if(i<fmt.size()&&((length=="h"&&fmt[i]=='h')||(length=="l"&&fmt[i]=='l')))length+=fmt[i++];
        }
        if(i>=fmt.size())return false; c=fmt[i++];
        bool ok=false;
        if(strchr("diuoxX",c)&&length!="L"){
            const uint64_t raw=args.Next();
            const bool wide=length=="l"||length=="ll"||length=="j"||length=="z"||length=="t";
            spec+="ll";spec+=c;
            if(c=='d'||c=='i'){
                int64_t value=wide?int64_t(raw):length=="hh"?int8_t(raw):length=="h"?int16_t(raw):int32_t(raw);
                ok=Append(out,spec,static_cast<long long>(value));
            }else{
                uint64_t value=wide?raw:length=="hh"?uint8_t(raw):length=="h"?uint16_t(raw):uint32_t(raw);
                ok=Append(out,spec,static_cast<unsigned long long>(value));
            }
        }else if(strchr("aAeEfFgG",c)&&length!="L"){
            spec+=c;ok=Append(out,spec,Decode<double>(args.Next(true)));
        }else if(c=='c'&&length.empty()){spec+=c;ok=Append(out,spec,int(args.Next()));}
        else if(c=='s'&&length.empty()){
            std::string str;
            if(!ReadText(args.Next(),str,has_precision?size_t(precision):kMaxString))return false;
            spec+=c;ok=Append(out,spec,str.c_str());
        }else if(c=='p'&&length.empty()){spec+=c;ok=Append(out,spec,reinterpret_cast<void*>(uintptr_t(args.Next())));}
        else {error="Unsupported guest printf conversion: "+length+c;return false;}
        if(!ok||!args.Good())return false;
    }return true;
}
enum class Output { Console, File, Buffer, SizedBuffer };
template<Output dest,bool indirect>
bool Print(uintptr_t,Frame& f,std::string& error) {
    Arguments args{f};
    uint64_t output=0,capacity=0;
    if constexpr(dest!=Output::Console) output=args.Next();
    if constexpr(dest==Output::SizedBuffer) capacity=args.Next();
    const auto format=args.Next();
    if constexpr(indirect) {
        const auto list=args.Next();
        if(!vm::ReadGuest(list,&args.va,sizeof(args.va))) {error="Invalid guest va_list";return false;}
        args.indirect=true;
    }
    std::string result;
    if(!Format(args,format,result,error)) {if(error.empty())error="Invalid or oversized guest printf";return false;}
    const size_t formatted_size=result.size();
    if constexpr(dest==Output::Console) { if(!result.empty())LOGI("guest","%s",result.c_str()); }
    else if constexpr(dest==Output::File) {
        auto* file=reinterpret_cast<FILE*>(uintptr_t(output));
        if(!file){f.x[0]=uint32_t(-1);return true;}
        if(file==stdout||file==stderr) {if(!result.empty())LOGI("guest","%s",result.c_str());}
        else if(std::fwrite(result.data(),1,result.size(),file)!=result.size()){f.x[0]=uint32_t(-1);return true;}
    }else {
        const size_t total=dest==Output::Buffer?result.size()+1:size_t(std::min<uint64_t>(capacity,result.size()+1));
        if(total){
            result.resize(total-1);
            // Recompute the printf return separately; snprintf reports the untruncated length.
            if(!WriteMemory(output,result.c_str(),total)){error="Invalid guest printf destination";return false;}
        }
    }
    f.x[0]=uint32_t(formatted_size); return true;
}
template<Output dest,bool indirect> void Bind(const char* name){
    if(void* fn=hle::FindFunction(name))RegisterBridge(uintptr_t(fn),&Print<dest,indirect>);
}
}
void RegisterGuestPrintfBridges(){
    Bind<Output::Console,false>("printf"); Bind<Output::File,false>("fprintf");
    Bind<Output::Buffer,false>("sprintf"); Bind<Output::SizedBuffer,false>("snprintf");
    Bind<Output::Buffer,true>("vsprintf"); Bind<Output::SizedBuffer,true>("vsnprintf");
}
}
