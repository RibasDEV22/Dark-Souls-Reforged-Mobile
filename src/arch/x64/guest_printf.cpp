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
#include <cstdlib>
#include <cctype>
#include <string_view>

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
    for(size_t i=0;i<max;){
        char chunk[64];size_t n=std::min(sizeof(chunk),max-i);
        if(address>UINT64_MAX-i)return false;
        if(!vm::ReadGuest(address+i,chunk,n)){
            n=1;if(!vm::ReadGuest(address+i,chunk,n))return false;
        }
        const auto* end=static_cast<const char*>(std::memchr(chunk,0,n));
        out.append(chunk,end?size_t(end-chunk):n);
        if(end)return true;
        i+=n;
    }
    return max<kMaxString;
}
bool AppendUtf8(std::string& out,uint32_t c,size_t limit=kMaxString){
    char bytes[4];size_t n=0;
    if(c<=0x7f)bytes[n++]=char(c);
    else if(c<=0x7ff){bytes[n++]=char(0xc0|(c>>6));bytes[n++]=char(0x80|(c&63));}
    else if(c<=0xffff&&(c<0xd800||c>0xdfff)){
        bytes[n++]=char(0xe0|(c>>12));bytes[n++]=char(0x80|((c>>6)&63));bytes[n++]=char(0x80|(c&63));
    }else if(c>=0x10000&&c<=0x10ffff){
        bytes[n++]=char(0xf0|(c>>18));bytes[n++]=char(0x80|((c>>12)&63));bytes[n++]=char(0x80|((c>>6)&63));bytes[n++]=char(0x80|(c&63));
    }else return false;
    if(out.size()>limit||n>limit-out.size())return false;
    out.append(bytes,n);return true;
}
bool ReadWide(uint64_t address,std::string& out,size_t max=kMaxString){
    if(!address){out="(null)";if(out.size()>max)out.resize(max);return true;}
    out.clear();
    for(size_t i=0;i<kMaxString/4&&out.size()<max;++i){
        uint32_t c=0;
        if(address>UINT64_MAX-i*4||!vm::ReadGuest(address+i*4,&c,4))return false;
        if(!c)return true;
        auto old=out.size();if(!AppendUtf8(out,c,max)){
            if(max<kMaxString&&old+4>max)return true;
            return false;
        }
    }
    return max<kMaxString;
}
// Guest wchar_t is UTF-32, while Win64 wchar_t is UTF-16. Keep wide
// characters as uint32_t until the final guest write; never use host
// swprintf or reinterpret a guest character pointer as wchar_t*.
bool ValidCodepoint(uint32_t c){return c<=0x10ffff&&(c<0xd800||c>0xdfff);}
bool NextUtf8(std::string_view text,size_t& i,uint32_t& c){
    if(i>=text.size())return false;
    const uint8_t first=uint8_t(text[i++]);
    if(first<0x80){c=first;return true;}
    unsigned n=0;uint32_t min=0;
    if(first>=0xc2&&first<=0xdf){n=1;c=first&31;min=0x80;}
    else if(first>=0xe0&&first<=0xef){n=2;c=first&15;min=0x800;}
    else if(first>=0xf0&&first<=0xf4){n=3;c=first&7;min=0x10000;}
    else return false;
    if(n>text.size()-i)return false;
    while(n--){const uint8_t b=uint8_t(text[i++]);if((b&0xc0)!=0x80)return false;c=(c<<6)|(b&63);}
    return c>=min&&ValidCodepoint(c);
}
bool ReadWideChars(uint64_t address,std::string& out,size_t max,bool limited,size_t& count){
    count=0;out.clear();
    if(!address){out="(null)";if(limited&&out.size()>max)out.resize(max);count=out.size();return true;}
    for(;count<max;++count){
        uint32_t value=0;
        if(address>UINT64_MAX-count*4||!vm::ReadGuest(address+count*4,&value,4))return false;
        if(!value)return true;
        if(!AppendUtf8(out,value))return false;
    }
    return limited;
}
bool ReadNarrowChars(uint64_t address,std::string& out,size_t max,bool limited,size_t& count){
    count=0;out.clear();
    if(!address){out="(null)";if(limited&&out.size()>max)out.resize(max);count=out.size();return true;}
    size_t offset=0;
    for(;count<max;++count){
        char bytes[4]{};uint8_t first=0;
        if(offset>=kMaxString||address>UINT64_MAX-offset||!vm::ReadGuest(address+offset,&first,1))return false;
        if(!first)return true;
        const size_t n=first<0x80?1:first>=0xc2&&first<=0xdf?2:first>=0xe0&&first<=0xef?3:first>=0xf0&&first<=0xf4?4:0;
        if(!n||n>kMaxString-offset||address>UINT64_MAX-offset-(n-1))return false;
        bytes[0]=char(first);
        if(n>1&&!vm::ReadGuest(address+offset+1,bytes+1,n-1))return false;
        size_t i=0;uint32_t value=0;
        if(!NextUtf8(std::string_view(bytes,n),i,value))return false;
        if(n>kMaxString-out.size())return false;
        out.append(bytes,n);offset+=n;
    }
    return limited;
}
bool AppendWideField(std::string& out,const std::string& value,size_t count,int width,bool left){
    const size_t padding=width>0&&size_t(width)>count?size_t(width)-count:0;
    if(value.size()>kMaxString-out.size()||padding>kMaxString-out.size()-value.size())return false;
    if(!left)out.append(padding,' ');
    out.append(value);
    if(left)out.append(padding,' ');
    return true;
}
template<class T> bool Append(std::string& out,const std::string& spec,T value) {
    const int count=std::snprintf(nullptr,0,spec.c_str(),value);
    if(count<0 || size_t(count)>kMaxString-out.size())return false;
    std::vector<char> buf(size_t(count)+1);
    if(std::snprintf(buf.data(),buf.size(),spec.c_str(),value)!=count)return false;
    out.append(buf.data(),size_t(count));return true;
}
bool Format(Arguments& args,uint64_t address,std::string& out,std::string& error,bool wide_output=false) {
    std::string fmt;size_t format_count=0;
    if(!address||!(wide_output?ReadWideChars(address,fmt,kMaxString/4,false,format_count):ReadText(address,fmt))){
        error="Unreadable guest printf format";return false;
    }
    for(size_t i=0;i<fmt.size();) {
        char c=fmt[i++];
        if(c!='%') {if(out.size()==kMaxString)return false;out+=c;continue;}
        if(i<fmt.size()&&fmt[i]=='%'){++i;if(out.size()==kMaxString)return false;out+='%';continue;}
        std::string spec="%";
        bool left=false;
        while(i<fmt.size()&&strchr("-+ #0",fmt[i])){
            if(fmt[i]=='-')left=true;
            spec+=fmt[i++];
        }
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
        if(has_width){if(width<0){if(!left)spec+='-';left=true;width=-width;}spec+=std::to_string(width);}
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
        if(wide_output&&(c=='s'||c=='c')&&(length.empty()||length=="l")){
            std::string value;size_t count=0;
            if(c=='c'){
                const uint32_t cp=uint32_t(args.Next());
                // In the UTF-8 locale a narrow %c is a single multibyte
                // character; only ASCII (including NUL) fits one byte.
                if(length.empty()&&cp>0x7f)return false;
                if(!AppendUtf8(value,cp))return false;
                count=1;
            }else{
                const size_t limit=has_precision?size_t(precision):kMaxString/4;
                const uint64_t ptr=args.Next();
                if(!(length=="l"?ReadWideChars(ptr,value,limit,has_precision,count):
                    ReadNarrowChars(ptr,value,limit,has_precision,count)))return false;
            }
            ok=AppendWideField(out,value,count,width,left);
        }else if(strchr("diuoxX",c)&&length!="L"){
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
        else if(c=='c'&&length=="l"){
            std::string str;if(!AppendUtf8(str,uint32_t(args.Next())))return false;
            spec+='s';ok=Append(out,spec,str.c_str());
        }else if(c=='s'&&(length.empty()||length=="l")){
            std::string str;const auto addr=args.Next();const auto limit=has_precision?size_t(precision):kMaxString;
            if(!(length=="l"?ReadWide(addr,str,limit):ReadText(addr,str,limit)))return false;
            spec+='s';ok=Append(out,spec,str.c_str());
        }else if(c=='p'&&length.empty()){spec+=c;ok=Append(out,spec,reinterpret_cast<void*>(uintptr_t(args.Next())));}
        else {error="Unsupported guest printf conversion: "+length+c;return false;}
        if(!ok||!args.Good())return false;
    }return true;
}
enum class Output { Console, File, Buffer, SizedBuffer, Diagnostic };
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
    if constexpr(dest==Output::Console||dest==Output::Diagnostic) { if(!result.empty())LOGI("guest","%s",result.c_str()); }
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
// swprintf takes a capacity measured in guest wide characters, not
// bytes. On insufficient space return a negative value, keeping a valid
// terminated prefix; never write outside the requested capacity.
bool PrintWideBuffer(uintptr_t,Frame& f,std::string& error){
    Arguments args{f};
    const uint64_t output=args.Next(),capacity=args.Next(),format=args.Next();
    std::string utf8;
    if(!Format(args,format,utf8,error,true)||!args.Good()){
        if(error.empty())error="Invalid or unsupported guest swprintf format";return false;
    }
    std::vector<uint32_t> result;result.reserve(utf8.size()+1);
    for(size_t i=0;i<utf8.size();){
        uint32_t cp=0;
        if(!NextUtf8(utf8,i,cp)){error="Invalid UTF-8 from guest swprintf";return false;}
        result.push_back(cp);
    }
    const size_t count=result.size();
    const bool fits=capacity>count;
    if(capacity){
        if(!output){error="Invalid guest swprintf destination";return false;}
        result.resize(size_t(std::min<uint64_t>(count,capacity-1)));
        result.push_back(0);
        if(!WriteMemory(output,result.data(),result.size()*sizeof(uint32_t))){
            error="Invalid guest swprintf destination";return false;
        }
    }
    f.x[0]=fits?uint32_t(count):uint32_t(-1);
    return true;
}
// scanf is an AAPCS64 variadic call. Parse into host values and copy the
// correctly sized LP64 results to guest storage, not Win64 long* or wchar_t*.
bool Space(unsigned char c){return std::isspace(c)!=0;}
template<class T> bool Store(uint64_t at,T value){return WriteMemory(at,&value,sizeof(value));}
bool StoreInteger(uint64_t at,uint64_t value,const std::string& length){
    if(length=="hh")return Store(at,uint8_t(value));
    if(length=="h")return Store(at,uint16_t(value));
    if(length.empty())return Store(at,uint32_t(value));
    if(length=="l"||length=="ll"||length=="j"||length=="z"||length=="t")return Store(at,value);
    return false;
}
struct ScanSource {
    std::string text;size_t pos=0;FILE* file=nullptr;bool eof=false;int current=-2;
    fpos_t candidate{};bool candidate_valid=false;size_t candidate_pos=0;
    ~ScanSource(){if(file&&current>=0)std::ungetc(current,file);}
    int Peek(){
        if(file){if(current==-2){current=std::fgetc(file);if(current==EOF)eof=true;}return current;}
        if(pos>=text.size()){eof=true;return EOF;}return static_cast<unsigned char>(text[pos]);
    }
    int Get(){const int c=Peek();if(c!=EOF){++pos;if(file)current=-2;}return c;}
    void Skip(){while(Peek()!=EOF&&Space(static_cast<unsigned char>(Peek())))Get();}
    void BeginCandidate(){
        candidate_valid=false;candidate_pos=pos;
        if(file){
            if(current>=0&&std::ungetc(current,file)==EOF)return;
            current=-2;candidate_valid=std::fgetpos(file,&candidate)==0;
        }
    }
    bool PutBack(std::string_view remainder){
        if(!file){if(remainder.size()>pos)return false;pos-=remainder.size();eof=false;return true;}
        if(candidate_valid&&pos>=candidate_pos+remainder.size()){
            const auto consumed=pos-candidate_pos-remainder.size();
            if(std::fsetpos(file,&candidate)==0){
                current=-2;pos=candidate_pos;eof=false;
                for(size_t i=0;i<consumed;++i)if(Get()==EOF)return false;
                return true;
            }
        }
        if(current>=0){if(std::ungetc(current,file)==EOF)return false;current=-2;}
        for(auto it=remainder.rbegin();it!=remainder.rend();++it){
            if(std::ungetc(static_cast<unsigned char>(*it),file)==EOF)return false;
        }
        pos-=remainder.size();current=-2;eof=false;return true;
    }
};
template<bool file_input> bool Scan(uintptr_t,Frame& f,std::string& error){
    Arguments args{f};ScanSource src;
    const auto source=args.Next(),format=args.Next();
    std::string fmt;
    if(!source||!format||!ReadText(format,fmt)){error="Invalid scanf input";return false;}
    if constexpr(file_input)src.file=reinterpret_cast<FILE*>(uintptr_t(source));
    else if(!ReadText(source,src.text)){error="Unreadable scanf input";return false;}
    int assigned=0;bool converted=false;
    auto finish=[&](){f.x[0]=uint32_t(!assigned&&!converted&&src.eof?-1:assigned);return true;};
    for(size_t i=0;i<fmt.size();){
        char c=fmt[i++];
        if(Space(c)){while(i<fmt.size()&&Space(fmt[i]))++i;src.Skip();continue;}
        if(c!='%'){if(src.Peek()!=static_cast<unsigned char>(c))return finish();src.Get();continue;}
        if(i>=fmt.size())break;
        if(fmt[i]=='%'){++i;if(src.Peek()!='%')return finish();src.Get();continue;}
        bool suppress=fmt[i]=='*';if(suppress)++i;
        size_t width=0;while(i<fmt.size()&&fmt[i]>='0'&&fmt[i]<='9'){
            width=width*10+size_t(fmt[i++]-'0');if(width>kMaxString){error="scanf width too large";return false;}
        }
        std::string length;
        if(i<fmt.size()&&std::strchr("hljztL",fmt[i])){
            length+=fmt[i++];
            if(i<fmt.size()&&((length=="h"&&fmt[i]=='h')||(length=="l"&&fmt[i]=='l')))length+=fmt[i++];
        }
        if(i>=fmt.size()){error="Incomplete scanf conversion";return false;}
        c=fmt[i++];if(!width)width=c=='c'?1:kMaxString;
        if(c!='c'&&c!='['&&c!='n')src.Skip();
        uint64_t dst=suppress?0:args.Next();
        if(!args.Good()||(!suppress&&!dst)){error="Invalid scanf destination";return false;}
        if(c=='n'){
            if(!suppress&&!StoreInteger(dst,src.pos,length)){error="Invalid scanf count";return false;}
            continue;
        }
        std::string token;
        if(c=='s'||c=='c'||c=='['){
            if(!length.empty()){error="Unsupported wide scanf conversion";return false;}
            std::array<bool,256> allowed{};
            if(c=='['){
                bool negate=i<fmt.size()&&fmt[i]=='^';if(negate)++i;
                if(i<fmt.size()&&fmt[i]==']')allowed[uint8_t(fmt[i++])]=true;
                bool closed=false;
                while(i<fmt.size()){
                    if(fmt[i]==']'){++i;closed=true;break;}
                    unsigned lo=uint8_t(fmt[i++]),hi=lo;
                    if(i+1<fmt.size()&&fmt[i]=='-'&&fmt[i+1]!=']'){
                        ++i;hi=uint8_t(fmt[i++]);if(hi<lo){error="Invalid scanf range";return false;}
                    }
                    for(unsigned k=lo;k<=hi;++k)allowed[k]=true;
                }
                if(!closed){error="Unclosed scanf scanset";return false;}
                if(negate)for(auto& b:allowed)b=!b;
            }
            while(token.size()<width){
                int v=src.Peek();if(v==EOF||(c=='s'&&Space(uint8_t(v)))||(c=='['&&!allowed[uint8_t(v)]))break;
                token+=char(src.Get());
            }
            if(token.empty()||(c=='c'&&token.size()!=width))return finish();
            if(!suppress){
                if(c!='c')token.push_back(0);
                if(!WriteMemory(dst,token.data(),token.size())){error="Invalid scanf string destination";return false;}
                ++assigned;
            }
            converted=true;continue;
        }
        const bool integer=std::strchr("diuoxXp",c)!=nullptr,floating=std::strchr("aAeEfFgG",c)!=nullptr;
        if(!integer&&!floating){error="Unsupported guest scanf conversion";return false;}
        // Read a bounded candidate, return trailing chars not consumed by
        // strto* (so adjacent literal/conversion remains visible).
        src.BeginCandidate();
        while(token.size()<width){
            int v=src.Peek();if(v==EOF||!(std::isalnum(uint8_t(v))||v=='+'||v=='-'||v=='.'||v=='('||v==')'||v=='_'))break;
            token+=char(src.Get());
        }
        if(token.empty())return finish();
        char* end=nullptr;uint64_t u=0;double number=0;
        if(integer){
            int base=c=='i'?0:c=='o'?8:(c=='x'||c=='X'||c=='p')?16:10;
            if(c=='d'||c=='i')u=uint64_t(std::strtoll(token.c_str(),&end,base));
            else u=std::strtoull(token.c_str(),&end,base);
        }else number=std::strtod(token.c_str(),&end);
        const size_t consumed=size_t(end-token.c_str());
        if(consumed<token.size()&&!src.PutBack(std::string_view(token).substr(consumed))){error="Cannot restore scanf lookahead";return false;}
        if(!consumed)return finish();
        if(!suppress){
            bool ok=false;
            if(integer)ok=c=='p'?Store(dst,u):StoreInteger(dst,u,length);
            else if(length.empty())ok=Store(dst,float(number));
            else if(length=="l")ok=Store(dst,number);
            if(!ok){error="Unsupported or invalid scanf output";return false;}
            ++assigned;
        }
        converted=true;
    }
    return finish();
}
bool AbortDiagnostic(uintptr_t,Frame& f,std::string& error){
    Arguments args{f};const auto cond=args.Next(),func=args.Next(),file=args.Next(),line=args.Next(),result=args.Next(),fmt=args.Next();
    std::string c,fn,path,msg;
    uint32_t code=0;if(result&&!vm::ReadGuest(result,&code,4)){error="Invalid diagnostic result";return false;}
    if(!ReadText(cond,c)||!ReadText(func,fn)||!ReadText(file,path)||(fmt&&!Format(args,fmt,msg,error)))return false;
    error="Guest diagnostic abort: "+c+" in "+fn+" ("+path+":"+std::to_string(int32_t(line))+") result="+std::to_string(code)+" "+msg;
    return false;
}
template<Output dest,bool indirect> void Bind(const char* name){
    if(void* fn=hle::FindFunction(name))RegisterBridge(uintptr_t(fn),&Print<dest,indirect>);
}
}
void RegisterGuestPrintfBridges(){
    Bind<Output::Console,false>("printf"); Bind<Output::File,false>("fprintf");
    Bind<Output::Buffer,false>("sprintf"); Bind<Output::SizedBuffer,false>("snprintf");
    Bind<Output::Buffer,true>("vsprintf"); Bind<Output::SizedBuffer,true>("vsnprintf");
    if(void* fn=hle::FindFunction("swprintf"))RegisterBridge(uintptr_t(fn),&PrintWideBuffer);
    Bind<Output::SizedBuffer,false>("_ZN2nn4util8SNPrintfEPcmPKcz");
    Bind<Output::SizedBuffer,true>("_ZN2nn4util9VSNPrintfEPcmPKcSt9__va_list");
    Bind<Output::Diagnostic,false>("_ZN2nn4diag6detail7LogImplERKNS0_11LogMetaDataEPKcz");
    if(void* fn=hle::FindFunction("_ZN2nn4diag6detail9AbortImplEPKcS3_S3_iPKNS_6ResultES3_z"))
        RegisterBridge(uintptr_t(fn),&AbortDiagnostic);
    if(void* fn=hle::FindFunction("sscanf"))RegisterBridge(uintptr_t(fn),&Scan<false>);
    if(void* fn=hle::FindFunction("fscanf"))RegisterBridge(uintptr_t(fn),&Scan<true>);
}
}
