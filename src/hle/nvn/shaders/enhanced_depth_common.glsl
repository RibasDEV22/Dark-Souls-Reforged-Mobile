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
    highp float sum=0.0;
    for(int i=0;i<9;i++) {
        highp vec2 p=vec2(0.2)+vec2(float(i%3),float(i/3))*0.3;
        highp float z=depthAt(p);
        if(sky(z)) continue;
        highp float nearAmount=dofNative()
            ? 1.0-smoothstep(2.0,8.0,dofDistance(z))
            : smoothstep(1.5,4.5,invDistance(z)/max(pc.focusQ,0.000001));
        sum+=nearAmount;
    }
    return smoothstep(0.0,3.0,sum);
}
// Foreground is always sharp. Proximity pulls the far ramp inward and
// increases its strength without overriding the native enable mask.
float signedCircleOfConfusion(highp float z, highp float proximity) {
    if(dofNative()) {
        highp float distance=dofDistance(z);
        highp float focusScale=clamp(0.018/max(pc.focusQ,0.000001),0.65,2.0);
        highp float nativeFar=smoothstep(pc.farBegin,max(pc.farEnd,pc.farBegin+0.001),distance);
        highp float protect=smoothstep(mix(8.0,4.0,proximity),mix(15.0,10.0,proximity),distance);
        highp float background=smoothstep(mix(12.0*focusScale,6.0,proximity),mix(42.0*focusScale,19.0,proximity),distance);
        return float(clamp(max(nativeFar,background*mix(0.65,1.0,proximity))*max(pc.farStrength,0.0)*mix(1.25,4.0,proximity),0.0,1.0)*protect);
    }
    highp float ratio=invDistance(z)/max(pc.focusQ,0.000001);
    highp float protect=1.0-smoothstep(0.60,0.95,ratio);
    return float(clamp((1.0-smoothstep(0.15,mix(0.72,0.90,proximity),ratio))*mix(1.1,3.5,proximity),0.0,1.0)*protect);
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
