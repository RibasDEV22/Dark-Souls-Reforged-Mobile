// Conventional perspective depth (clear=1). Until the game projection is
// decoded, reciprocal depth is only a distance proxy, not a world-space unit.
highp float depthAt(highp vec2 uv) {
    highp ivec2 size=textureSize(depthImage,0);
    highp ivec2 p=clamp(ivec2(floor(uv*vec2(size))),ivec2(0),size-1);
    highp float z = texelFetch(depthImage,p,0).r;
    return (isnan(z) || isinf(z)) ? 1.0 : clamp(z,0.0,1.0);
}
highp float invDistance(highp float z) { return max(1.0-z,0.0000005); }
bool sky(highp float z) { return z>=0.9999995; }
highp float depthDifference(highp float a,highp float b) {
    highp float x=invDistance(a),y=invDistance(b);
    return abs(x-y)/max(x,y);
}
// Shared foreground-driven optical response. Fixed screen probes avoid
// per-pixel random noise and give both passes identical proximity estimates.
highp float dofDistance(highp float z) {
    return pc.clipNear*pc.clipFar/max(pc.clipNear+(pc.clipFar-pc.clipNear)*(1.0-z),0.000001);
}
bool dofNative() {
    return (pc.nativeValid&2u)!=0u && pc.clipNear>0.0 && pc.clipFar>pc.clipNear;
}
highp float dofProximity() {
    // Require substantial contiguous near-plane coverage, not a lone probe.
    highp float coverage=0.0;
    highp float adjacent=0.0;
    highp float previousRow[4];
    for(int i=0;i<4;i++) previousRow[i]=0.0;
    for(int y=0;y<4;y++) {
        highp float left=0.0;
        for(int x=0;x<4;x++) {
            highp vec2 p=vec2(0.125)+vec2(float(x),float(y))*0.25;
            highp float z=depthAt(p);
            highp float q=invDistance(z);
            highp float nearAmount=sky(z)?0.0:smoothstep(0.16,0.38,q);
            if(dofNative()&&!sky(z))
                nearAmount=max(nearAmount,1.0-smoothstep(0.25,0.75,dofDistance(z)));
            coverage+=nearAmount;
            adjacent+=min(left,nearAmount)+min(previousRow[x],nearAmount);
            previousRow[x]=nearAmount;
            left=nearAmount;
        }
    }
    return smoothstep(3.5,7.0,coverage)*smoothstep(2.0,7.0,adjacent);
}
float signedCircleOfConfusion(highp float z, highp float proximity) {
    highp float q=invDistance(z);
    highp float ratio=q/max(pc.focusQ,0.000001);
    highp float farMask=(1.0-smoothstep(0.35,1.25,ratio))*
                        (1.0-smoothstep(0.025,0.075,q));
    highp float base=0.12*farMask;
    highp float boosted=0.85*farMask;
    if(dofNative()) {
        highp float distance=dofDistance(z);
        highp float nativeFar=smoothstep(pc.farBegin,max(pc.farEnd,pc.farBegin+0.001),distance);
        highp float protect=smoothstep(3.0,9.0,distance);
        base=max(base,0.30*nativeFar*clamp(pc.farStrength,0.0,1.0)*protect*farMask);
    }
    // Proximity enhancement is independent of native far strength; the
    // caller still honors the actual DOF enable bit.
    return float(mix(base,max(base,boosted),proximity));
}
// Reject cross-layer color bleeding: foreground cannot borrow distant color,
// and background cannot borrow foreground silhouettes. Preserve same-side blur.
float dofSampleWeight(highp float centerQ,highp float otherQ,float centerCoC) {
    highp float ratio=centerCoC<0.0?centerQ/max(otherQ,0.0000005):otherQ/max(centerQ,0.0000005);
    return 1.0-smoothstep(1.25,2.75,ratio);
}
// Larger projected footprint nearby, progressively fade distant occlusion.
highp float aoDistanceWeight(highp float q) {
    return smoothstep(0.0012,0.009,q);
}
