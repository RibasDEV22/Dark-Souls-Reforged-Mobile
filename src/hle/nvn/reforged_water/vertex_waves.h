#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace dsr::reforged_water {
// Same local XZ phases as Vesper Water's analytic fragment normals.
// Negative sine height yields the positive cosine normal slope used there.
inline constexpr float kWaveTau=6.28318530718f;
struct VertexWave {float x,z,wavelength,amplitude,cycles;int min_quality;};
inline constexpr VertexWave kVertexWaves[]={
    {.96f,.28f,9.f,.13f,-146.f,0},
    {-.55f,.835f,5.52f,.075f,202.f,0},
    {.41f,-.912f,6.57f,.045f,167.f,2},
    {-.882f,-.471f,10.84f,.044f,-211.f,3},
    {.707f,.707f,3.8f,.022f,273.f,3},
};
inline constexpr float kVertexAmplitude[]={.22f,.40f,.70f,1.f};
// Strict depth equality / inequality cannot tolerate a changed vertex position.
inline constexpr bool VertexWaveDepthCompatible(int func){return func==2||func==4||func==5||func==7||func==8;}
inline constexpr bool VertexWaveTopologyCompatible(int mode){return mode>=4&&mode<=9;}
inline float VertexWaveHeight(float x,float z,float seconds,int quality){
    quality=std::clamp(quality,0,3);
    float height=0;
    for(const auto& w:kVertexWaves)if(quality>=w.min_quality)
        height-=w.amplitude*std::sin((x*w.x+z*w.z)*(kWaveTau/w.wavelength)+seconds*.001f*kWaveTau*w.cycles);
    return height*kVertexAmplitude[quality];
}
}
