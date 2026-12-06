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
namespace dsr::reforged_water {
struct Material {
    uint64_t vs=0,fs=0;
    uint32_t reflection=32,scene=32,depth=32,uv=32,projected=32,view=32;
    bool Valid() const {
        return vs&&fs&&reflection<32&&scene<32&&depth<32&&uv<32&&projected<32&&view<32&&
            reflection!=scene&&reflection!=depth&&scene!=depth&&uv!=projected&&uv!=view&&projected!=view;
    }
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
        if(!(s>>id>>std::hex>>p.vs>>p.fs>>std::dec>>p.reflection>>p.scene>>p.depth>>p.uv>>p.projected>>p.view>>abi)||(s>>extra))continue;
        if(lower(id)==lower(build)&&abi=="PERFECT_WATER_PLANAR_V1"&&p.Valid())out.push_back(p);
    }
    return out;
}
// GLSL template has set 1 bindings 32..35 and input locations 0..2.
// Remap only input variables and sampler bindings; never change output location.
inline bool Remap(std::vector<uint32_t>& words,const Material& p,uint32_t normal){
    if(words.size()<5||words[0]!=0x07230203||!p.Valid()||normal>=32||
        normal==p.reflection||normal==p.scene||normal==p.depth)return false;
    std::vector<uint32_t> inputs;
    for(size_t i=5;i<words.size();){
        const uint32_t n=words[i]>>16,op=words[i]&0xffff;
        if(!n||n>words.size()-i)return false;
        if(op==59&&n>=4&&words[i+3]==1)inputs.push_back(words[i+2]); // OpVariable, Input
        i+=n;
    }
    const uint32_t slots[]={p.reflection,p.scene,p.depth,normal};
    const uint32_t locs[]={p.uv,p.projected,p.view};
    uint32_t bindings=0,locations=0;
    for(size_t i=5;i<words.size();){
        const uint32_t n=words[i]>>16,op=words[i]&0xffff;
        if(op==71&&n==4){ // OpDecorate
            auto& value=words[i+3];
            if(words[i+2]==33&&value>=32&&value<=35){bindings|=1u<<(value-32);value=32+slots[value-32];}
            else if(words[i+2]==30&&value<3&&std::find(inputs.begin(),inputs.end(),words[i+1])!=inputs.end()){
                locations|=1u<<value;value=locs[value];
            }
        }
        i+=n;
    }
    return bindings==15&&locations==7;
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
