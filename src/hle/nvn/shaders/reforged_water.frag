#version 450
// Vesper Water 3.8 -- independent, premultiplied water surface.
// ABI: mesh-local position, packed linear RG/BA normals, optional planar
// reflection, 16-byte push constants. Optional copied depth for compatibility;
// no scene refraction or optical-depth input.
layout(location=0) in vec4 surfaceLocal;
layout(location=0) out vec4 outColor;
#ifndef VESPER_PROCEDURAL_REFLECTION
layout(set=1,binding=32) uniform sampler2D planarReflection;
#endif
layout(set=1,binding=33) uniform sampler2D ripples;
#ifdef VESPER_SOFTWARE_DEPTH
layout(set=1,binding=63) uniform sampler2D sceneDepth;
#endif
layout(push_constant) uniform WaterParams {float seconds;float quality;vec2 inverseExtent;} p;
const float TAU=6.28318530718;
const float PI=3.14159265359;
float sat(float x){return clamp(x,0.0,1.0);}
float pow5(float x){float a=x*x;return a*a*x;}
vec2 decode(vec2 n){return n*2.0-1.0;}
vec2 turn(vec2 v){return vec2(-v.y,v.x);}
vec2 finite2(vec2 v){return (any(isnan(v))||any(isinf(v)))?vec2(0.0):v;}
vec3 finite3(vec3 v,vec3 fallback){return (any(isnan(v))||any(isinf(v)))?fallback:v;}
vec2 unit2(vec2 v){v=finite2(v);float m=max(abs(v.x),abs(v.y));if(m<1e-8)return vec2(0.0);v/=m;return v*inversesqrt(max(dot(v,v),1e-8));}
vec3 analyticReflection(vec3 eye,vec3 n){
    vec3 r=reflect(-eye,n);
    float sky=smoothstep(-.18,.90,r.y);
    return mix(vec3(.043,.060,.055),vec3(.31,.39,.38),sky)+vec3(.11,.125,.106)*exp(-abs(r.y)*6.0);
}
vec2 swell(vec2 xz,vec2 d,float wavelength,float amp,float cycles,float clock){
    float k=TAU/wavelength;
    return amp*k*cos(dot(xz,d)*k+TAU*cycles*clock)*d;
}
float fresnelWater(float cosine){return .02037+.97963*pow5(1.0-sat(cosine));}
float ggx(float nh,float nv,float nl,float roughness){
    float a=roughness*roughness,a2=a*a;
    float denom=nh*nh*(a2-1.0)+1.0;
    float D=a2/max(PI*denom*denom,1e-6);
    float gv=nl*sqrt(max(nv*nv*(1.0-a2)+a2,1e-6));
    float gl=nv*sqrt(max(nl*nl*(1.0-a2)+a2,1e-6));
    return D*.5/max(gv+gl,1e-4);
}
#ifndef VESPER_PROCEDURAL_REFLECTION
vec3 reflectionTap(vec2 uv,vec2 edge){
    return max(textureLod(planarReflection,clamp(uv,edge,1.0-edge),0.0).rgb,vec3(0.0));
}
#endif
void main(){
    float q=mod(floor(p.quality),4.0);
#ifdef VESPER_SOFTWARE_DEPTH
    int func=int(floor(p.quality*.25));
    float stored=texelFetch(sceneDepth,ivec2(gl_FragCoord.xy),0).r;
    float zTest=gl_FragCoord.z;
    bool pass=func==8||(func==2&&zTest<stored)||(func==3&&zTest==stored)||
              (func==4&&zTest<=stored)||(func==5&&zTest>stored)||
              (func==6&&zTest!=stored)||(func==7&&zTest>=stored);
#endif
    vec2 xz=finite2(surfaceLocal.xz);
    // Integer scroll and phase cycles close at the host's 1000-second wrap.
    float clock=p.seconds*.001;
    vec2 broad=swell(xz,vec2(.96,.28),9.0,.13,-146.,clock)
              +swell(xz,vec2(-.55,.835),5.52,.075,202.,clock);
    if(q>=2.0) broad+=swell(xz,vec2(.41,-.912),6.57,.045,167.,clock);
    if(q>=3.0){
        broad+=swell(xz,vec2(-.882,-.471),10.84,.044,-211.,clock);
        broad+=swell(xz,vec2(.707,.707),3.8,.022,273.,clock);
    }

    // Derivative footprint prevents distant normal shimmer, not a depth map.
    vec2 px=finite2(dFdx(xz)),py=finite2(dFdy(xz));
    float footprint=max(length(clamp(px,vec2(-1e6),vec2(1e6))),length(clamp(py,vec2(-1e6),vec2(1e6))));
    float z=1.0/max(abs(gl_FragCoord.w),.0001);
    float visibility=1.0/(1.0+z*.008);
    float microFade=1.0/(1.0+footprint*5.0);
    vec2 waveUV=xz*vec2(.105,.19)+clock*vec2(-6.,14.);
    vec2 wave=decode(texture(ripples,waveUV).ba);
    vec2 uv1=xz*.20+clock*vec2(-25.,7.)+wave*.10;
    vec2 detail=decode(texture(ripples,uv1).rg);
    if(q>=1.0){
        vec2 uv2=turn(xz)*.366+clock*vec2(10.,-19.)-wave*.08;
        detail-=turn(decode(texture(ripples,uv2).rg))*.46;
        // Rotate the sampled vector back into mesh coordinates.
    }
    if(q>=2.0){
        vec2 uv3=xz*.49+clock*vec2(31.,-17.)+wave*.04;
        detail+=decode(texture(ripples,uv3).rg)*.32;
    }
    if(q>=3.0){
        // Separate slow broad swell and fast micro ripples, both periodic.
        vec2 uv4=vec2(xz.x*.18,xz.y*.33)+clock*vec2(9.,-11.);
        wave+=decode(texture(ripples,uv4).ba)*.43;
        vec2 uv5=turn(xz)*.79+clock*vec2(-41.,29.)+wave*.06;
        vec2 fifth=decode(texture(ripples,uv5).rg);
        detail-=turn(fifth)*.26;
    }
    float strength=mix(.58,.95,q/3.0);
    vec2 slope=clamp(finite2(broad+wave*mix(.48,.78,q/3.0)+detail*strength*microFade*visibility),vec2(-4.0),vec2(4.0));
    vec3 n=normalize(vec3(slope.x,1.0,slope.y));

    // Projected surface Jacobian: bounded grazing and direction approximation.
    // Keep it explicit until a true eye-position ABI is verified.
    // Scale both derivative columns together before products: their ratio is
    // unchanged, but large/near-degenerate projected triangles stay finite.
    vec2 dx=finite2(px/max(p.inverseExtent.x,1e-5)),dy=finite2(py/max(p.inverseExtent.y,1e-5));
    float jacScale=max(max(abs(dx.x),abs(dx.y)),max(abs(dy.x),abs(dy.y)));
    dx/=max(jacScale,1e-8);dy/=max(jacScale,1e-8);
    float a=dot(dx,dx),b=dot(dy,dy),c=dot(dx,dy);
    float major=.5*(a+b+sqrt(max(0.0,(a-b)*(a-b)+4.0*c*c)));
    float eyeY=major>1e-8?clamp(abs(dx.x*dy.y-dx.y*dy.x)/major,.045,.995):1.0;
    vec2 eyeXZ=unit2(dy);
    vec3 eye=normalize(vec3(eyeXZ.x*sqrt(1.0-eyeY*eyeY),eyeY,eyeXZ.y*sqrt(1.0-eyeY*eyeY)));
    float nv=sat(dot(n,eye));
    // A derivative-based eye estimate is not a verified camera vector.
    // Use geometric incidence for part of the Fresnel term so transient
    // back-facing micro normals cannot turn the entire body into a mirror.
    float F=mix(fresnelWater(eyeY),fresnelWater(nv),.60);
    float normalVariance=length(finite2(dFdx(slope)))+length(finite2(dFdy(slope)));
    float roughness=clamp(mix(.30,.13,q/3.0)+normalVariance*.32,.12,.60);

    // Reflection is not limited to the old 75% grazing ceiling.
    vec3 reflected;
#ifndef VESPER_PROCEDURAL_REFLECTION
    // The native reflection is a separate image, often downsampled.
    // Use its texel size, not the destination's, for filtering and edges.
    vec2 texel=1.0/vec2(max(textureSize(planarReflection,0),ivec2(1)));
    vec2 edge=texel*.5;
    vec2 uv=clamp(gl_FragCoord.xy*p.inverseExtent,vec2(0.0),vec2(1.0));
    // Project local XZ normal slopes onto the screen axes. Directly adding
    // XZ to screen UV rotates the apparent distortion as the camera turns.
    vec2 ux=unit2(px),uy=unit2(py);
    vec2 screenSlope=vec2(dot(slope,ux),dot(slope,uy));
    float jacobian=abs(ux.x*uy.y-ux.y*uy.x);
    float projectionFade=smoothstep(.025,.20,jacobian);
    // Bounded pixel displacement avoids shearing at grazing angles.
    vec2 distortion=screenSlope*mix(2.0,7.0,q/3.0)*p.inverseExtent*visibility*projectionFade;
    distortion=clamp(distortion,-vec2(.012),vec2(.012));
    vec2 margin=min(uv,1.0-uv);
    float valid=smoothstep(0.0,.035,min(margin.x,margin.y));
    vec2 refUV=uv+distortion*valid;
    reflected=reflectionTap(refUV,edge);
    if(q>=2.0){
        vec2 spread=texel*mix(.55,1.65,roughness)*valid;
        vec2 axis=vec2(spread.x,0.0);
        reflected=reflected*.56+.22*(reflectionTap(refUV+axis,edge)+reflectionTap(refUV-axis,edge));
        if(q>=3.0){
            vec2 other=vec2(0.0,spread.y);
            reflected=reflected*.78+.11*(reflectionTap(refUV+other,edge)+reflectionTap(refUV-other,edge));
        }
    }
    // Do not smear a cropped reflection indefinitely beyond reliable UVs.
    // Match the procedural material at the edges, preserving native RGB inside.
    vec3 environment=analyticReflection(eye,n);
    reflected=mix(environment,finite3(reflected,environment),smoothstep(0.0,.025,min(margin.x,margin.y)));
#else
    reflected=analyticReflection(eye,n);
#endif

    // Clear dark water with a longer optical path at grazing angles.
    // This is material absorption, not bathymetry; the existing destination
    // remains visible. No camera-distance-dependent "shore" or caustic overlay.
    float opticalPath=.45/max(eyeY,.20);
    vec3 transmission=exp(-vec3(1.15,.48,.39)*opticalPath);
    float bodyAlpha=clamp(1.0-dot(transmission,vec3(.2126,.7152,.0722)),.12,.68);
    vec3 tint=vec3(.052,.111,.094);
    if(q>=3.0){
        float flow=.5+.5*sin(dot(xz,vec2(.13,.19))+TAU*2.0*clock);
        tint*=mix(vec3(.91,.97,1.02),vec3(1.10,1.04,.95),flow);
    }

    // Light direction is a stable material approximation until native scene
    // lights are available; GGX, Smith visibility and dielectric Fresnel.
    vec3 L=normalize(vec3(.32,.89,.31));
    vec3 H=normalize(L+eye);
    float nl=sat(dot(n,L)),nh=sat(dot(n,H)),vh=sat(dot(eye,H));
    float spec=pow(nh,32.0)*.10*nl;
    if(q>=1.0)spec=min(ggx(nh,max(nv,.015),nl,roughness)*fresnelWater(vh)*nl,.85);
    if(q>=3.0){
        float secondRough=clamp(roughness*.54+normalVariance*.17,.075,.45);
        float second=min(ggx(nh,max(nv,.015),nl,secondRough)*fresnelWater(vh)*nl,1.25);
        spec=mix(spec,second,.22);
    }
    float ridge=smoothstep(.08,.48,length(broad+wave*.65));
    vec3 body=tint*(.66+.62*nl+.22*ridge);
    if(q>=2.0){
        // Gentle crest transmission instead of the impossible back-facing SSS term.
        float forward=sat(dot(normalize(vec3(-L.x,.18,-L.z)),eye));
        body+=vec3(.025,.070,.049)*pow(forward,3.0)*ridge*visibility;
    }
    float glint=0.0;
    if(q>=2.0){
        float sparkle=sat(dot(normalize(vec3(slope.x+detail.x*.22,1.0,slope.y+detail.y*.22)),H));
        float width=max(fwidth(sparkle)*2.0,.015);
        glint=smoothstep(.97-width,.99,sparkle)*nl*microFade*mix(.022,.065,q-2.0);
    }

    // Native pipeline uses ONE, ONE_MINUS_SRC_ALPHA. Fresnel and absorption
    // jointly determine coverage: do not add reflection over unattenuated scene.
    float alpha=F+(1.0-F)*bodyAlpha;
    vec3 rgb=reflected*F+body*(1.0-F)*bodyAlpha;
    rgb+=vec3(.87,.94,.90)*(spec+glint);
    if(q>=2.0){
        float crest=smoothstep(.30,.73,length(broad+wave*.85));
        float breakup=smoothstep(.15,.62,length(detail));
        float foam=crest*breakup*visibility*microFade*mix(.14,.30,q-2.0);
        vec3 foamColor=vec3(.58,.64,.57)*(.70+.30*nl);
        rgb=mix(rgb,foamColor,foam);
        alpha=mix(alpha,1.0,foam);
    }
#ifdef VESPER_SOFTWARE_DEPTH
    // Delay discard until after derivatives and texture filtering.
    if(!pass)discard;
#endif
    // A bad varying or texture value must never output NaN/Inf to the scene.
    if(isnan(alpha)||isinf(alpha))alpha=.35;
    outColor=vec4(max(finite3(rgb,vec3(.052,.111,.094)*alpha),vec3(0.0)),sat(alpha));
}
