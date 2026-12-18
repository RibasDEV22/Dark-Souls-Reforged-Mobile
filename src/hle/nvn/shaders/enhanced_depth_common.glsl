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
    // Without calibrated projection, do not guess physical proximity.
    if(!dofNative()) return 0.0;
    highp float sum=0.0;
    for(int i=0;i<16;i++) {
        highp vec2 p=vec2(0.14)+vec2(float(i%4),float(i/4))*0.24;
        highp float z=depthAt(p);
        if(sky(z)) continue;
        sum+=1.0-smoothstep(0.45,1.35,dofDistance(z));
    }
    return smoothstep(0.35,5.0,sum);
}
float signedCircleOfConfusion(highp float z, highp float proximity) {
    if(dofNative()) {
        highp float distance=dofDistance(z);
        highp float nativeFar=smoothstep(pc.farBegin,max(pc.farEnd,pc.farBegin+0.001),distance);
        highp float protect=smoothstep(3.0,9.0,distance);
        highp float strength=clamp(pc.farStrength,0.0,1.0);
        highp float base=0.40*nativeFar*strength;
        highp float boosted=max(base,0.78*smoothstep(7.0,30.0,distance)*strength);
        return float(mix(base,boosted,proximity)*protect);
    }
    highp float ratio=invDistance(z)/max(pc.focusQ,0.000001);
    return float(0.35*(1.0-smoothstep(0.15,0.70,ratio)));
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
