// ESR Spatial v1 — original DSRM implementation.
// Positive edge-oriented reconstruction, inspired by spatial SR design
// principles (GSR/EASU); no external source copied in this module.
// All sample coordinates, gradients and depth math remain highp.
vec3 esrRead(highp vec2 uv){return textureLod(scene,uv,0.0).rgb;}
highp float esrY(vec3 c){
    highp float y=dot(max(c,vec3(0.0)),LUMA);
    return pc.linearColor!=0u?sqrt(y):y;
}
highp float esrZ(highp vec2 uv) {
    highp ivec2 size=textureSize(esrDepth,0);
    highp ivec2 p=clamp(ivec2(floor(uv*vec2(size))),ivec2(0),size-1);
    return texelFetch(esrDepth,p,0).r;
}
float esrDepthWeight(highp float a,highp float b){
    if(isnan(a)||isinf(a)||isnan(b)||isinf(b))return 0.0;
    // Relative difference of reciprocal-depth proxy, not metric distance.
    highp float qa=max(1.0-a,0.0000005),qb=max(1.0-b,0.0000005);
    return 1.0-smoothstep(0.015,0.12,abs(qa-qb)/max(qa,qb));
}
vec3 esrSpatial(highp vec2 uv,vec3 center){
    highp vec2 t=pc.invSource;
    uint q=clamp(pc.esrQuality,1u,4u);
    vec3 n=esrRead(uv-vec2(0,t.y)),s=esrRead(uv+vec2(0,t.y));
    vec3 w=esrRead(uv-vec2(t.x,0)),e=esrRead(uv+vec2(t.x,0));
    highp float m=esrY(center),yn=esrY(n),ys=esrY(s),yw=esrY(w),ye=esrY(e);
    highp float lo=min(m,min(min(yn,ys),min(yw,ye)));
    highp float hi=max(m,max(max(yn,ys),max(yw,ye)));
    highp float contrast=hi-lo;
    vec3 rgbLo=min(center,min(min(n,s),min(w,e)));
    vec3 rgbHi=max(center,max(max(n,s),max(w,e)));
    // Preserve chromatic edges even when their luminance is identical.
    vec3 span=rgbHi-rgbLo;
    if(max(contrast,max(span.r,max(span.g,span.b)))<0.012)return center;
    highp vec2 grad=vec2(ye-yw,ys-yn);
    if(q>=3u){
        highp float nw=esrY(esrRead(uv-t));
        highp float ne=esrY(esrRead(uv+vec2(t.x,-t.y)));
        highp float sw=esrY(esrRead(uv+vec2(-t.x,t.y)));
        highp float se=esrY(esrRead(uv+t));
        grad=grad*2.0+vec2(ne+se-nw-sw,sw+se-nw-ne);
        grad*=0.25;
    }
    highp float mag=max(abs(grad.x),abs(grad.y));
    highp float edge=clamp(mag/max(contrast,0.0001),0.0,1.0);
    // Low mode uses the already available cardinal neighborhood only.
    vec3 result=center;
    if(q==1u){
        float along=abs(grad.x)/max(abs(grad.x)+abs(grad.y),0.0001);
        vec3 parallel=mix((w+e)*0.5,(n+s)*0.5,along);
        result=mix(center,parallel,0.20*edge);
    } else if(mag>0.001){
        highp vec2 tangent=vec2(-grad.y,grad.x)*t/mag;
        highp vec2 a=uv-tangent*0.55,b=uv+tangent*0.55;
        float wa=1.0,wb=1.0;
        bool guide=pc.esrUseDepth!=0u&&q>=3u;
        highp float z=guide?esrZ(uv):0.0;
        if(guide){wa=esrDepthWeight(z,esrZ(a));wb=esrDepthWeight(z,esrZ(b));}
        vec3 pair=esrRead(a)*wa+esrRead(b)*wb;
        // Center retains nonzero weight even when both neighbors disocclude.
        result=(center+pair*0.35)/(1.0+0.35*(wa+wb));
        if(q==4u){
            a=uv-tangent*1.1;b=uv+tangent*1.1;
            wa=1.0;wb=1.0;
            if(guide){wa=esrDepthWeight(z,esrZ(a));wb=esrDepthWeight(z,esrZ(b));}
            result=(result+(esrRead(a)*wa+esrRead(b)*wb)*0.12)/(1.0+0.12*(wa+wb));
        }
        result=mix(center,result,edge);
    }
    // Bounded unsharp residual from the already sampled neighborhood.
    // Suppress at hard edges and cap to the RGB envelope to avoid ringing.
    highp float mean=(yn+ys+yw+ye)*0.25;
    highp float residual=m-mean;
    highp float gain=clamp(pc.esrSharpness,0.0,1.0)*0.55*(1.0-0.75*edge);
    highp float detail=clamp(residual*gain,-0.025,0.025);
    if(pc.linearColor!=0u)detail*=max(0.1,2.0*m);
    return clamp(result+vec3(detail),rgbLo,rgbHi);
}
vec3 esrLegacyGrade(vec3 c){
    if(pc.esrLegacyGrade==0u)return c;
    highp float y=dot(c,LUMA);
    highp float sat=pc.esrLegacyGrade==1u?1.15:(pc.esrLegacyGrade==2u?0.80:0.92);
    highp float contrast=pc.esrLegacyGrade==1u?1.04:(pc.esrLegacyGrade==2u?1.0:1.08);
    return clamp((mix(vec3(y),c,sat)-0.5)*contrast+0.5,0.0,1.0);
}
