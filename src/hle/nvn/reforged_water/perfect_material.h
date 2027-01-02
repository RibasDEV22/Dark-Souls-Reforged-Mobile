#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include "vesper_normal_data.h"
namespace dsr::reforged_water {
// Optional reviewed override for reflection binding only. Native registry identity
// remains required. The automatic path needs exactly one eligible color input.
struct Material {
    uint64_t vs=0,fs=0;
    uint32_t reflection=32;
    bool Valid() const {return vs&&fs&&reflection<32;}
};
inline std::vector<Material> LoadMaterials(const std::string& path,const std::string& build){
    std::vector<Material> out;
    if(build.size()!=64)return out;
    auto lower=[](std::string s){for(auto& c:s)if(c>='A'&&c<='F')c=char(c-'A'+'a');return s;};
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    if(!f||f.tellg()<0||f.tellg()>16384)return out;
    f.seekg(0);std::string line;
    while(out.size()<32&&std::getline(f,line)){
        std::istringstream s(line);std::string id,abi,extra;Material p;
        if(!(s>>id>>std::hex>>p.vs>>p.fs>>std::dec>>p.reflection>>abi)||(s>>extra))continue;
        if(lower(id)==lower(build)&&abi=="VESPER_PLANAR_V2"&&p.Valid())out.push_back(p);
    }
    return out;
}
// Remap two sampler bindings and the one newly emitted vertex varying.
inline bool Remap(std::vector<uint32_t>& words,const Material& p,uint32_t normal,uint32_t location,bool procedural=false,bool software_depth=false,bool analytic=false){
    if(words.size()<5||words[0]!=0x07230203||!p.vs||!p.fs||location>=32||(analytic?normal!=32:normal>=32))return false;
    if(procedural ? p.reflection!=32 : (!p.Valid()||normal==p.reflection))return false;
    if(software_depth&&(normal==31||p.reflection==31))return false;
    std::vector<uint32_t> inputs;
    for(size_t i=5;i<words.size();){
        const uint32_t n=words[i]>>16,op=words[i]&0xffff;
        if(!n||n>words.size()-i)return false;
        if(op==59&&n>=4&&words[i+3]==1)inputs.push_back(words[i+2]);
        i+=n;
    }
    uint32_t bindings=0,locations=0;
    for(size_t i=5;i<words.size();){
        const uint32_t n=words[i]>>16,op=words[i]&0xffff;
        if(op==71&&n==4){
            auto& value=words[i+3];
            if(words[i+2]==33&&(value==32||value==33)){
                if((procedural&&value==32)||(analytic&&value==33))return false;
                bindings|=1u<<(value-32);value=32+(value==32?p.reflection:normal);
            }
            else if(words[i+2]==33&&value==63){if(!software_depth)return false;bindings|=4u;}
            else if(words[i+2]==30&&value==0&&std::find(inputs.begin(),inputs.end(),words[i+1])!=inputs.end()){locations|=1;value=location;}
        }
        i+=n;
    }
    return bindings==((procedural?0u:1u)|(analytic?0u:2u)|(software_depth?4u:0u))&&locations==1;
}
// RG = marked surface normal XY; BA = smooth horizontal wave normal XY.
// Both are linear data. The source fields are periodically resampled once,
// then box-filtered at every mip so distant ripples converge to neutral.
inline constexpr unsigned kPackedNormalSize=256;
inline constexpr unsigned kPackedNormalLevels=9;
inline std::vector<uint8_t> PackedNormalPixels(unsigned n){
    if(!n||n>kPackedNormalSize||(n&(n-1)))return {};
    static const auto base=[]{
        std::vector<uint8_t> pixels(size_t(kPackedNormalSize)*kPackedNormalSize*4);
        constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        auto sample=[&](const char* field,int size,float u,float v,int component){
            const float x=u*size-.5f,y=v*size-.5f;
            const int ix=int(std::floor(x)),iy=int(std::floor(y));
            const float fx=x-ix,fy=y-iy;
            auto at=[&](int a,int b){
                const char c=field[((b+size)%size*size+(a+size)%size)*2+component];
                const auto* p=std::strchr(alphabet,c);
                return p?float(p-alphabet)*255.f/63.f:127.5f;
            };
            return (at(ix,iy)*(1-fx)+at(ix+1,iy)*fx)*(1-fy)+
                   (at(ix,iy+1)*(1-fx)+at(ix+1,iy+1)*fx)*fy;
        };
        // Preserve the supplied coarse fields and add a periodic, band-limited
        // micro-height gradient to RG only. BA remains the original wave field.
        constexpr float tau=6.28318530718f;
        for(unsigned y=0;y<kPackedNormalSize;++y)for(unsigned x=0;x<kPackedNormalSize;++x){
            const float u=(x+.5f)/kPackedNormalSize,v=(y+.5f)/kPackedNormalSize;
            const float a=std::cos(tau*(23*u+17*v)+.7f);
            const float b=std::cos(tau*(-31*u+19*v)+1.4f);
            const float micro[2]={4.2f*a-3.0f*b,3.1f*a+1.84f*b};
            for(int c=0;c<4;++c){
                const float value=c<2?sample(kDetailRG,48,u,v,c)+micro[c]:sample(kWaveRG,24,u,v,c-2);
                pixels[(y*kPackedNormalSize+x)*4+c]=uint8_t(std::lround(std::clamp(value,0.f,255.f)));
            }
        }
        return pixels;
    }();
    std::vector<uint8_t> out(size_t(n)*n*4);
    const unsigned step=kPackedNormalSize/n, count=step*step;
    for(unsigned y=0;y<n;++y)for(unsigned x=0;x<n;++x){
        unsigned sum[4]={};
        for(unsigned j=0;j<step;++j)for(unsigned i=0;i<step;++i)
            for(unsigned c=0;c<4;++c)sum[c]+=base[((y*step+j)*kPackedNormalSize+x*step+i)*4+c];
        for(unsigned c=0;c<4;++c)out[(y*n+x)*4+c]=uint8_t((sum[c]+count/2)/count);
    }
    return out;
}
// Same original periodic wave field as tools/gen_reforged_water_normal.py.
// Generates linear RGBA8 normal+foam locally; no game texture or filesystem I/O.
inline std::vector<uint8_t> NormalPixels(unsigned n){
    if(!n||n>128)return {};
    constexpr double tau=6.283185307179586;
    constexpr double waves[][4]={{3,2,.024,.4},{-2,5,.019,1.8},{7,-4,.010,2.7},{11,9,.005,.8},{-17,8,.003,4.3},{23,-19,.0015,2.2}};
    std::vector<uint8_t> out(size_t(n)*n*4);
    auto enc=[](double x){return uint8_t(std::lround(std::clamp(x,0.0,1.0)*255));};
    for(unsigned y=0;y<n;++y)for(unsigned x=0;x<n;++x){
        double dx=0,dy=0,h=0;
        for(const auto& w:waves){
            if(n<2*std::max(std::abs(w[0]),std::abs(w[1])))continue;
            const double q=tau*(w[0]*(x+.5)/n+w[1]*(y+.5)/n)+w[3],s=w[2]*tau*std::cos(q);
            dx+=s*w[0];dy+=s*w[1];h+=w[2]*std::sin(q);
        }
        const double l=std::sqrt(dx*dx+dy*dy+1);auto* d=out.data()+(size_t(y)*n+x)*4;
        d[0]=enc(.5-.5*dx/l);d[1]=enc(.5-.5*dy/l);d[2]=enc(.5+.5/l);d[3]=enc(.5+5*h);
    }
    return out;
}
}
