#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
namespace dsr::reforged_water {
inline constexpr float kWaveTau=6.28318530718f;
// Mesh-relative wave field: 1-3 cycles across a verified surface, not
// metres or arbitrary local units. Use a tapered envelope at tile edges.
struct VertexWave {float x,z,frequency,amplitude,cycles;int min_quality;};
inline constexpr VertexWave kVertexWaves[]={
    {.96f,.28f,1.65f,.52f,-146.f,0},
    {-.55f,.835f,2.1f,.28f,202.f,0},
    {.41f,-.912f,2.6f,.12f,167.f,2},
    {-.882f,-.471f,1.3f,.055f,-211.f,3},
    {.707f,.707f,3.2f,.025f,273.f,3},
};
inline constexpr float kVertexAmplitude[]={.0015f,.003f,.005f,.008f};
inline constexpr float kVertexPixelLimit[]={1.25f,2.25f,3.5f,5.5f};
struct WavePoint {float x,z;};
struct WaveBounds {float min_x=0,min_z=0,inv_x=0,inv_z=0;bool Valid() const{return inv_x>0&&inv_z>0;}};
inline float HalfPosition(uint16_t h){
    const unsigned e=(h>>10)&31,m=h&1023;
    if(e==31)return NAN;
    const float v=e?std::ldexp(float(1024+m),int(e)-25):std::ldexp(float(m),-24);
    return (h&0x8000)?-v:v;
}
inline bool ReadWavePoint(const void* ptr,int format,WavePoint& p){
    if(format==29||format==41){uint16_t v[3];std::memcpy(v,ptr,sizeof(v));p={HalfPosition(v[0]),HalfPosition(v[2])};}
    else if(format==34||format==46){float v[3];std::memcpy(v,ptr,sizeof(v));p={v[0],v[2]};}
    else return false;
    return std::isfinite(p.x)&&std::isfinite(p.z);
}
inline WaveBounds MeasureWaveBounds(const WavePoint* points,unsigned count){
    if(count<9)return {};
    float xmin=points[0].x,xmax=xmin,zmin=points[0].z,zmax=zmin;
    for(unsigned i=0;i<count;++i){const auto p=points[i];if(!std::isfinite(p.x)||!std::isfinite(p.z))return {};
        xmin=std::min(xmin,p.x);xmax=std::max(xmax,p.x);zmin=std::min(zmin,p.z);zmax=std::max(zmax,p.z);}
    const float sx=xmax-xmin,sz=zmax-zmin;
    if(!std::isfinite(sx)||!std::isfinite(sz)||sx<=1e-5f||sz<=1e-5f)return {};
    // A quad / boundary-only mesh cannot form internal crests. Do not move it.
    unsigned interior=0;
    for(unsigned i=0;i<count;++i){float u=(points[i].x-xmin)/sx,v=(points[i].z-zmin)/sz;
        if(u>.08f&&u<.92f&&v>.08f&&v<.92f)++interior;}
    if(!interior)return {};
    return {xmin,zmin,1.f/sx,1.f/sz};
}
inline constexpr bool VertexWaveDepthCompatible(int func){return func==2||func==4||func==5||func==7||func==8;}
inline constexpr bool VertexWaveTopologyCompatible(int mode){return mode>=4&&mode<=9;}
inline float VertexWaveHeight(float x,float z,float seconds,int quality,WaveBounds bounds){
    if(!bounds.Valid())return 0;
    quality=std::clamp(quality,0,3);
    const float u=std::clamp((x-bounds.min_x)*bounds.inv_x,0.f,1.f);
    const float v=std::clamp((z-bounds.min_z)*bounds.inv_z,0.f,1.f);
    float h=0;
    for(const auto& w:kVertexWaves)if(quality>=w.min_quality)
        h+=w.amplitude*std::sin(kWaveTau*((u*w.x+v*w.z)*w.frequency+seconds*.001f*w.cycles));
    const float edge=std::max(0.f,std::sin(kWaveTau*.5f*u))*std::max(0.f,std::sin(kWaveTau*.5f*v));
    return h*edge*kVertexAmplitude[quality]*std::min(12.f,1.f/std::max(bounds.inv_x,bounds.inv_z));
}
}
