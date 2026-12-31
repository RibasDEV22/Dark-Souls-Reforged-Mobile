#pragma once
#include <algorithm>
#include <cmath>
namespace dsr::hle::nvn::esr {
// Scalar reference for the shader's monotone cubic and coverage equations.
inline double Slope(double a,double b) {
    return a*b>0?std::copysign(std::min(std::abs(a),std::abs(b)),a):0.0;
}
inline double Cubic(double a,double b,double c,double d,double t) {
    const double t2=t*t,t3=t2*t;
    return std::clamp(b+(3*t2-2*t3)*(c-b)+(t3-2*t2+t)*Slope(b-a,c-b)+
        (t3-t2)*Slope(c-b,d-c),std::min(b,c),std::max(b,c));
}
inline double Triangle(double a,double b,double c,double d,double x,double y,bool main) {
    if(main) return x>=y?a*(1-x)+b*(x-y)+d*y:a*(1-y)+c*(y-x)+d*x;
    return x+y<=1?a*(1-x-y)+b*x+c*y:d*(x+y-1)+b*(1-y)+c*(1-x);
}
inline double OrthogonalFade(double t){return 4*t*(1-t);}
inline double SourcePosition(double outputCenter,unsigned source,unsigned output){
    return std::clamp(outputCenter*source/output-0.5,0.0,double(source-1));
}
}
