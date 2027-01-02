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
// Signed circle of confusion: negative values defocus foreground, positive
// values defocus background. The same function is used by prepare and composite.
float signedCircleOfConfusion(highp float z) {
    highp float q=invDistance(z);
    highp float ratio=q/max(pc.focusQ,0.000001);
    // Fixed close focus plane: this far CoC uses only the captured world
    // depth and the DSRM-owned focusQ. Native farBegin/farEnd/farStrength,
    // native clip distances and foreground proximity never move or weaken it.
    // Keep the playable scene sharp and move background defocus farther away.
    // The normalized ramp grows progressively (ease-in power curve), rather
    // than applying one narrow edge transition. Larger q is nearer.
    // Sky/clear-depth pixels are explicitly excluded.
    highp float farStart=0.18*pc.focusQ;
    highp float farEnd=0.90*pc.focusQ;
    highp float farProgress=clamp((farEnd-q)/max(farEnd-farStart,0.000001),0.0,1.0);
    highp float farFallback=sky(z)?0.0:pow(farProgress,1.65);
    highp float farCoc=0.0;
    highp float nearCoc=0.0;
    // q approaches 1.0 as geometry reaches the camera's near clip plane.
    // Keep a separate near-clip response: the previous fallback guard faded
    // near CoC to zero exactly for camera-blocking surfaces.
    highp float nearClipCoc=0.24*smoothstep(0.82,0.99,q);
    if(dofNative()) {
        highp float distance=dofDistance(z);
        // Fixed background CoC: deliberately independent from every native
        // far-focus distance/strength value and from foreground proximity.
        // Only the native near tuple below is consulted for foreground blur.
        farCoc=farFallback;

        // Preserve the guest near tuple when present. The bounded close-surface
        // ramp supplements it when the guest reports zero near strength, while
        // remaining subordinate to the game's DOF enable bit on the CPU.
        highp float nearNative=0.0;
        if(pc.nearEnd>pc.nearBegin && pc.nearStrength>0.0) {
            highp float nearRamp=1.0-smoothstep(pc.nearBegin,
                max(pc.nearEnd,pc.nearBegin+0.001),distance);
            nearNative=0.30*nearRamp*clamp(pc.nearStrength,0.0,1.0);
        }
        highp float clipScale=clamp(pc.clipNear/0.1,0.5,2.0);
        highp float nearStart=max(0.65*clipScale,pc.clipNear*2.5);
        highp float nearEnd=max(3.0*clipScale,nearStart+0.5*clipScale);
        highp float closeRamp=1.0-smoothstep(nearStart,nearEnd,distance);
        nearCoc=max(nearClipCoc,max(nearNative,0.24*closeRamp));
    } else {
        // Projection-independent fallback when native camera parameters cannot
        // be validated. Keep far focus separate and augment the near-clip response.
        farCoc=farFallback;
        highp float nearFallback=smoothstep(1.15,2.25,ratio)*
                                 (1.0-smoothstep(0.82,0.99,q));
        nearCoc=max(nearClipCoc,0.24*nearFallback);
    }
    farCoc=clamp(farCoc,0.0,1.0);
    nearCoc=clamp(nearCoc,0.0,0.72);
    // Never average opposite signs: that would create an artificial in-focus
    // band when foreground and background kernels meet.
    return nearCoc>farCoc?-nearCoc:farCoc;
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
