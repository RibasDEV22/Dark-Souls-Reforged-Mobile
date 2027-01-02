#pragma once
#include <algorithm>
#include <array>
#include <cmath>
namespace dsr::hle::nvn::esr {
using Four=std::array<double,4>;
using Affinities=std::array<Four,4>;
inline bool ValidDepth(const Four& z){
    for(double x:z)if(!std::isfinite(x)||x<0||x>1)return false;
    return true;
}
inline double DepthGap(double a,double b){
    const double qa=std::max(1-a,0.0000005),qb=std::max(1-b,0.0000005);
    return std::abs(qa-qb)/std::max(qa,qb);
}
inline double Smooth(double lo,double hi,double x){
    const double t=std::clamp((x-lo)/(hi-lo),0.0,1.0);
    return t*t*(3-2*t);
}
inline double Mismatch(double a,double b,double colorGap){
    return Smooth(0.06,0.32,DepthGap(a,b))*Smooth(0.035,0.18,colorGap);
}
inline Four BilinearWeights(double x,double y){
    return {(1-x)*(1-y),x*(1-y),(1-x)*y,x*y};
}
inline Four LayerWeights(const Four& w,const Affinities& gap,double strength){
    Four v{};double sum=0;
    for(unsigned i=0;i<4;++i){
        double loss=0;
        for(unsigned j=0;j<4;++j)loss+=w[j]*gap[i][j];
        v[i]=w[i]*(1-std::clamp(strength,0.0,0.85)*std::clamp(loss,0.0,1.0));
        sum+=v[i];
    }
    for(double& x:v)x/=std::max(sum,0.000001);
    return v;
}
}
