#version 450
// Exact min/max depth reduction. R=farthest for reverse-Z, G=farthest for
// forward-Z. Invalid samples contribute [0,1], never an occlusion proof.
layout(set=0,binding=1) uniform highp sampler2D depthInput;
layout(push_constant) uniform Params { uint firstLevel; } pc;
layout(location=0) out highp vec2 outDepth;
void main() {
    ivec2 size=textureSize(depthInput,0);
    ivec2 origin=ivec2(gl_FragCoord.xy)*2;
    highp vec2 bounds=vec2(1.0,0.0);
    for(int y=0;y<2;++y) for(int x=0;x<2;++x) {
        ivec2 q=origin+ivec2(x,y);
        if(any(greaterThanEqual(q,size))) continue;
        highp vec2 z=texelFetch(depthInput,q,0).rg;
        if(pc.firstLevel!=0u) z.y=z.x;
        if(any(isnan(z))||any(isinf(z))||z.x<0.0||z.y>1.0||z.x>z.y)
            z=vec2(0.0,1.0);
        bounds=vec2(min(bounds.x,z.x),max(bounds.y,z.y));
    }
    outDepth=bounds.x<=bounds.y?bounds:vec2(0.0,1.0);
}
