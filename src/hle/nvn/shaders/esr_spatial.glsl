// ESR Spatial v3: source-lattice reconstruction, monotone cubic detail,
// diagonal coverage AA and conservative color/depth envelope.
// Original DSRM implementation; no third-party shader code imported.
// Source coordinates, slopes, phase and normalized depth use high precision.
vec3 esrFetch(highp ivec2 p,highp ivec2 size) {
    return texelFetch(scene,clamp(p,ivec2(0),size-1),0).rgb;
}
highp float esrY(vec3 c) {
    highp float y=dot(max(c,vec3(0.0)),LUMA);
    return pc.linearColor!=0u?sqrt(y):y;
}
// Reuse each of the four perceptual luminances instead of recalculating
// the same transfer function for each of six sample pairs.
highp float esrDistance(vec3 a,vec3 b,highp float ya,highp float yb) {
    highp vec3 d=abs(a-b);
    return max(abs(ya-yb),0.55*max(d.r,max(d.g,d.b)));
}
highp float esrZ(highp ivec2 p,highp ivec2 size) {
    return texelFetch(esrDepth,clamp(p,ivec2(0),size-1),0).r;
}
highp float esrDepthWeight(highp float a,highp float b) {
    if(isnan(a)||isinf(a)||isnan(b)||isinf(b))return 0.0;
    highp float qa=max(1.0-a,0.0000005),qb=max(1.0-b,0.0000005);
    return 1.0-smoothstep(0.015,0.12,abs(qa-qb)/max(qa,qb));
}
// Minmod slopes preserve monotonicity per channel even at isolated texels.
// Cubic Hermite correction vanishes at both cell endpoints, avoiding seams.
highp vec3 esrSlope(highp vec3 a,highp vec3 b) {
    return sign(a)*max(vec3(0),min(abs(a),b*sign(a)));
}
highp vec3 esrCubic(highp vec3 a,highp vec3 b,highp vec3 c,highp vec3 d,highp float t) {
    highp vec3 delta=c-b;
    highp vec3 m0=esrSlope(b-a,delta),m1=esrSlope(delta,d-c);
    highp float t2=t*t,t3=t2*t;
    highp vec3 v=b+(3.0*t2-2.0*t3)*delta+(t3-2.0*t2+t)*m0+(t3-t2)*m1;
    return clamp(v,min(b,c),max(b,c));
}
highp vec3 esrTriangle(highp vec3 a,highp vec3 b,highp vec3 c,highp vec3 d,
                       highp vec2 t,bool mainDiag) {
    // Both triangulations reproduce the shared edge exactly and sum to one.
    if(mainDiag) {
        if(t.x>=t.y)return a*(1.0-t.x)+b*(t.x-t.y)+d*t.y;
        return a*(1.0-t.y)+c*(t.y-t.x)+d*t.x;
    }
    if(t.x+t.y<=1.0)return a*(1.0-t.x-t.y)+b*t.x+c*t.y;
    return d*(t.x+t.y-1.0)+b*(1.0-t.y)+c*(1.0-t.x);
}
vec3 esrSpatial(highp vec2 uv,vec3 center) {
    // At native scale v2 reconstructed the exact original grid. Avoid the
    // entire kernel in that case (post effects and original alpha still run).
    if(all(equal(pc.invOutput,pc.invSource)))return center;
    highp ivec2 size=textureSize(scene,0);
    // gl_FragCoord already includes +0.5; align with source texel centers.
    // Clamp before floor: no artificial border phase or out-of-range fetch.
    highp vec2 p=clamp(uv*vec2(size)-0.5,vec2(0),vec2(size-1));
    highp ivec2 i=ivec2(floor(p));
    highp vec2 t=fract(p);
    uint q=esrFixedQuality!=0u?esrFixedQuality:clamp(pc.esrQuality,1u,4u);
    highp float phaseX=4.0*t.x*(1.0-t.x),phaseY=4.0*t.y*(1.0-t.y);
    // On a cell boundary all corrections in v2 vanish. The hardware
    // bilinear result already has the correct phase and border clamp.
    if(phaseX<=0.000001||phaseY<=0.000001)return center;
    vec3 a=esrFetch(i,size),b=esrFetch(i+ivec2(1,0),size);
    vec3 c=esrFetch(i+ivec2(0,1),size),d=esrFetch(i+ivec2(1,1),size);
    vec3 lo=min(min(a,b),min(c,d)),hi=max(max(a,b),max(c,d));
    highp vec3 span=hi-lo;
    highp float range=max(span.r,max(span.g,span.b));
    highp vec3 base=mix(mix(a,b,t.x),mix(c,d,t.x),t.y);
    if(range<0.003)return base;
    highp float y0=esrY(a),y1=esrY(b),y2=esrY(c),y3=esrY(d);
    highp float ymin=min(min(y0,y1),min(y2,y3)),ymax=max(max(y0,y1),max(y2,y3));
    highp float yr=ymax-ymin;
    highp float dx=0.5*(esrDistance(a,b,y0,y1)+esrDistance(c,d,y2,y3));
    highp float dy=0.5*(esrDistance(a,c,y0,y2)+esrDistance(b,d,y1,y3));
    highp float aa=clamp(pc.esrAA,0.0,1.0);
    highp float coverage=0.0;bool mainDiag=true;
    if(aa>0.0){
        highp float da=esrDistance(a,d,y0,y3),db=esrDistance(b,c,y1,y2);
        highp float diagonal=abs(da-db)/max(max(da,db),0.0001);
        highp float crossEnergy=abs(y0+y3-y1-y2);
        highp float saddle=1.0-smoothstep(0.65,1.6,crossEnergy/max(yr,0.001));
        coverage=aa*smoothstep(0.12,0.65,diagonal)*smoothstep(0.008,0.09,max(dx,dy))*saddle;
        mainDiag=da<=db;
    }
    highp float strength=q==1u?0.38:q==2u?0.55:q==3u?0.72:0.85;
    highp float depthGate=1.0;
    if(pc.esrUseDepth!=0u&&q>=3u) {
        highp float za=esrZ(i,size),zb=esrZ(i+ivec2(1,0),size);
        highp float zc=esrZ(i+ivec2(0,1),size),zd=esrZ(i+ivec2(1,1),size);
        // No hard nearest-depth switch: limit correction continuously
        // on a depth discontinuity while preserving bilinear coverage.
        depthGate=min(min(esrDepthWeight(za,zb),esrDepthWeight(za,zc)),
                      min(esrDepthWeight(zd,zb),esrDepthWeight(zd,zc)));
    }
    // If depth completely rejects the correction, skip the eight outer
    // reads as well. No difference from the original zero-weight result.
    if(depthGate<=0.0)return base;
    highp vec3 result=base;
    if(coverage>0.0)result=mix(base,esrTriangle(a,b,c,d,t,mainDiag),strength*coverage*depthGate);
    if(q==1u){
        highp float phase=phaseX*phaseY;
        highp vec3 mean=(a+b+c+d)*0.25;
        result+=(base-mean)*phase*clamp(pc.esrSharpness,0.0,1.0)*0.20*(1.0-coverage);
        return clamp(result,lo,hi);
    }
    // Source-space monotone cubic along each active axis. Medium chooses
    // only the axis with greater contrast; High/Ultra use the 12-tap cross.
    highp vec3 xCorrection=vec3(0),yCorrection=vec3(0);
    if(q>=3u||dx>=dy) {
        vec3 l0=esrFetch(i+ivec2(-1,0),size),r0=esrFetch(i+ivec2(2,0),size);
        vec3 l1=esrFetch(i+ivec2(-1,1),size),r1=esrFetch(i+ivec2(2,1),size);
        xCorrection=mix(esrCubic(l0,a,b,r0,t.x)-mix(a,b,t.x),
                        esrCubic(l1,c,d,r1,t.x)-mix(c,d,t.x),t.y);
    }
    if(q>=3u||dy>dx) {
        vec3 u0=esrFetch(i+ivec2(0,-1),size),v0=esrFetch(i+ivec2(0,2),size);
        vec3 u1=esrFetch(i+ivec2(1,-1),size),v1=esrFetch(i+ivec2(1,2),size);
        yCorrection=mix(esrCubic(u0,a,c,v0,t.y)-mix(a,c,t.y),
                        esrCubic(u1,b,d,v1,t.y)-mix(b,d,t.y),t.x);
    }
    xCorrection*=phaseY;
    yCorrection*=phaseX;
    highp float sharp=clamp(pc.esrSharpness,0.0,1.0);
    // Cubic corrects subpixel phase; adjustable detail is bounded and
    // cannot create a new extremum. Reduce sharpening near uncertain edges.
    highp float coherence=1.0-coverage*0.65;
    highp float detailGain=(0.55+0.45*sharp)*coherence*depthGate;
    if(q>=3u){
        highp float xWeight=mix(0.5,dx/max(dx+dy,0.0001),q==4u?0.65:0.30);
        result+=detailGain*mix(yCorrection,xCorrection,xWeight);
    } else result+=detailGain*(xCorrection+yCorrection);
    // Native-grid samples and cell edges remain exact when phase is zero.
    // Alpha comes from the caller's original bilinear sample.
    return clamp(result,lo,hi);
}
vec3 esrLegacyGrade(vec3 c){
    if(pc.esrLegacyGrade==0u)return c;
    highp float y=dot(c,LUMA);
    highp float sat=pc.esrLegacyGrade==1u?1.15:(pc.esrLegacyGrade==2u?0.80:0.92);
    highp float contrast=pc.esrLegacyGrade==1u?1.04:(pc.esrLegacyGrade==2u?1.0:1.08);
    return clamp((mix(vec3(y),c,sat)-0.5)*contrast+0.5,0.0,1.0);
}
