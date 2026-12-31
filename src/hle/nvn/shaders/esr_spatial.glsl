// ESR Spatial v4: source-lattice reconstruction, monotone cubic detail,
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
bool esrValidDepth(highp vec4 z) {
    return !any(isnan(z))&&!any(isinf(z))&&all(greaterThanEqual(z,vec4(0)))&&all(lessThanEqual(z,vec4(1)));
}
highp float esrDepthGap(highp float a,highp float b) {
    // Conventional guest depth, clear=1. Reciprocal proxy only, not metric
    // distance. The epsilon prevents division by zero for sky samples.
    highp float qa=max(1.0-a,0.0000005),qb=max(1.0-b,0.0000005);
    return abs(qa-qb)/max(qa,qb);
}
highp float esrLayerMismatch(highp float a,highp float b,highp float colorGap) {
    // Require both depth and photometric evidence. Avoid hard classification
    // of continuous sloped surfaces or already blurred/transparent color.
    return smoothstep(0.06,0.32,esrDepthGap(a,b))*smoothstep(0.035,0.18,colorGap);
}
highp vec4 esrLayerWeights(highp vec4 w,highp vec4 z,
                            vec3 a,vec3 b,vec3 c,vec3 d,highp vec4 y,
                            highp float strength) {
    // Symmetric pair affinities, no nearest-depth winner or foreground bias.
    // Each tap gains support from spatially nearby taps on the same layer.
    highp float ab=esrLayerMismatch(z.x,z.y,esrDistance(a,b,y.x,y.y));
    highp float ac=esrLayerMismatch(z.x,z.z,esrDistance(a,c,y.x,y.z));
    highp float ad=esrLayerMismatch(z.x,z.w,esrDistance(a,d,y.x,y.w));
    highp float bc=esrLayerMismatch(z.y,z.z,esrDistance(b,c,y.y,y.z));
    highp float bd=esrLayerMismatch(z.y,z.w,esrDistance(b,d,y.y,y.w));
    highp float cd=esrLayerMismatch(z.z,z.w,esrDistance(c,d,y.z,y.w));
    highp vec4 loss=vec4(dot(w.yzw,vec3(ab,ac,ad)),dot(w.xzw,vec3(ab,bc,bd)),
                        dot(w.xyw,vec3(ac,bc,cd)),dot(w.xyz,vec3(ad,bd,cd)));
    highp vec4 v=w*(1.0-strength*clamp(loss,0.0,1.0));
    return v/max(dot(v,vec4(1)),0.000001);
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
    // Geometry-aware resolve also applies along shared cell edges. It
    // remains continuous because zero spatial weights never gain mass.
    bool guide=pc.esrUseDepth!=0u&&q>=3u&&pc.esrDepthStrength>0.0;
    if(!guide&&(phaseX<=0.000001||phaseY<=0.000001))return center;
    vec3 a=esrFetch(i,size),b=esrFetch(i+ivec2(1,0),size);
    vec3 c=esrFetch(i+ivec2(0,1),size),d=esrFetch(i+ivec2(1,1),size);
    vec3 lo=min(min(a,b),min(c,d)),hi=max(max(a,b),max(c,d));
    highp vec3 span=hi-lo;
    highp float range=max(span.r,max(span.g,span.b));
    highp vec3 base=mix(mix(a,b,t.x),mix(c,d,t.x),t.y);
    if(range<(pc.linearColor!=0u?0.0004:0.003))return base;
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
    highp vec3 geometric=base;
    if(guide) {
        highp vec4 z=vec4(esrZ(i,size),esrZ(i+ivec2(1,0),size),
                          esrZ(i+ivec2(0,1),size),esrZ(i+ivec2(1,1),size));
        if(esrValidDepth(z)) {
            highp float zmin=min(min(z.x,z.y),min(z.z,z.w));
            highp float zmax=max(max(z.x,z.y),max(z.z,z.w));
            highp float gap=esrDepthGap(zmin,zmax);
            highp float amount=clamp(pc.esrDepthStrength,0.0,1.0);
            if(gap>0.06) {
                highp vec4 w=vec4((1.0-t.x)*(1.0-t.y),t.x*(1.0-t.y),
                                  (1.0-t.x)*t.y,t.x*t.y);
                // Cap correction to preserve a soft coverage transition at
                // thin geometry. No borrowed alpha; the caller retains it.
                highp vec4 v=esrLayerWeights(w,z,a,b,c,d,vec4(y0,y1,y2,y3),0.85*amount);
                geometric=a*v.x+b*v.y+c*v.z+d*v.w;
            }
            // Outer cubic taps have no verified depth in this four-read
            // budget. Suppress them near depth breaks, independent of AA.
            depthGate=1.0-amount*smoothstep(0.015,0.12,gap);
        }
    }
    if(depthGate<=0.0001||phaseX<=0.000001||phaseY<=0.000001)return clamp(geometric,lo,hi);
    highp vec3 result=geometric;
    if(coverage>0.0)result+=(esrTriangle(a,b,c,d,t,mainDiag)-base)*strength*coverage*depthGate;
    if(q==1u){
        highp float phase=phaseX*phaseY;
        highp vec3 mean=(a+b+c+d)*0.25;
        highp float lowDetailGain=0.26*clamp(pc.esrSharpness,0.0,1.0)*
            phase*(1.0-0.80*coverage)*depthGate;
        result+=(base-mean)*lowDetailGain;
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
    // Phase-aware local contrast recovery. It reuses the four central taps,
    // vanishes on source texel centers, and is attenuated around diagonal
    // edges/depth breaks to avoid bright or dark halos. The source envelope
    // below keeps the correction bounded without inventing new extrema.
    highp vec3 cellMean=(a+b+c+d)*0.25;
    highp float localDetailGain=0.32*sharp*phaseX*phaseY*
        (1.0-0.80*coverage)*depthGate;
    result+=(base-cellMean)*localDetailGain;
    // Native-grid samples remain exact; geometry correction agrees on shared edges.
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
