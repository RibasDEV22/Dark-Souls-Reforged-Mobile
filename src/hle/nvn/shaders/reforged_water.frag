#version 450
// Vesper Water 4.3 -- adaptive, scene-responsive premultiplied water surface.
// ABI: mesh-local position, packed linear RG/BA normals, optional planar
// reflection, host push range (first 16 bytes plus adaptive material at byte 32). Optional copied depth for compatibility;
// no scene refraction or optical-depth input.
layout(location=0) in vec4 surfaceLocal;
layout(location=0) out vec4 outColor;
#ifndef VESPER_PROCEDURAL_REFLECTION
layout(set=1,binding=32) uniform sampler2D planarReflection;
#endif
#ifndef VESPER_ANALYTIC_NORMAL
layout(set=1,binding=33) uniform sampler2D ripples;
#endif
#ifdef VESPER_SOFTWARE_DEPTH
layout(set=1,binding=63) uniform sampler2D sceneDepth;
#endif
layout(push_constant) uniform WaterParams {float seconds;float quality;vec2 inverseExtent;vec4 vertexWaveBounds;vec4 materialTint;vec4 materialFresnel;} p;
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
// Fade frequencies before they reach the pixel Nyquist limit. The same
// footprint governs the optional texture reads; quality is a ceiling, not
// a promise to spend all taps on a subpixel wave.
float bandFade(float footprint,float frequency){
    return 1.0-smoothstep(.22,.65,footprint*frequency);
}
vec2 normalGrad(vec2 uv,vec2 dx,vec2 dy,bool broad){
#ifdef VESPER_ANALYTIC_NORMAL
    // Independent texture-free fallback: band-limit two intersecting wave trains.
    float footprint=max(length(dx),length(dy));
    float a=cos(TAU*dot(uv,vec2(2.0,1.0)))*bandFade(footprint,2.24);
    float b=cos(TAU*dot(uv,vec2(-1.0,3.0))+.7)*bandFade(footprint,3.16);
    return (vec2(.8,.4)*a+vec2(-.32,.94)*b)*(broad?.33:.45);
#else
    vec4 sampleValue=textureGrad(ripples,uv,dx,dy);
    return decode(broad?sampleValue.ba:sampleValue.rg);
#endif
}
float luminance(vec3 rgb){return dot(rgb,vec3(.2126,.7152,.0722));}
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
    // Half-bit flag from the existing GPU-budget hysteresis. Integer quality
    // and software-depth comparison remain untouched (also in the vertex stage).
    bool constrained=fract(p.quality)>=.5;
    float detailTier=max(q-(constrained?1.0:0.0),0.0);
#ifdef VESPER_SOFTWARE_DEPTH
    int func=int(floor(p.quality*.25));
    float stored=texelFetch(sceneDepth,ivec2(gl_FragCoord.xy),0).r;
    float zTest=gl_FragCoord.z;
    bool pass=func==8||(func==2&&zTest<stored)||(func==3&&zTest==stored)||
              (func==4&&zTest<=stored)||(func==5&&zTest>stored)||
              (func==6&&zTest!=stored)||(func==7&&zTest>=stored);
#endif
    // A two-component position uses XY; the old XZ basis collapsed its second axis.
    vec2 xz=finite2(p.vertexWaveBounds.w<0.0?surfaceLocal.xy:surfaceLocal.xz);
    // Evaluate screen derivatives outside any divergent quality/LOD branch.
    vec2 px=clamp(finite2(dFdx(xz)),vec2(-1e6),vec2(1e6));
    vec2 py=clamp(finite2(dFdy(xz)),vec2(-1e6),vec2(1e6));
    float footprint=max(length(px),length(py));
    float z=1.0/max(abs(gl_FragCoord.w),.0001);
    float visibility=1.0/(1.0+z*.008);
    float microFade=bandFade(footprint,.49);
    float extraFade=bandFade(footprint,.79)*smoothstep(.12,.48,visibility);
    float clock=p.seconds*.001;
    // Each wave keeps the native vertex-wave temporal phase and fades continuously
    // as its projected wavelength becomes subpixel.
    vec2 broad=swell(xz,vec2(.96,.28),9.0,.13,-146.,clock)*bandFade(footprint,1.0/9.0)
              +swell(xz,vec2(-.55,.835),5.52,.075,202.,clock)*bandFade(footprint,1.0/5.52);
    if(q>=2.0) broad+=swell(xz,vec2(.41,-.912),6.57,.045,167.,clock)*bandFade(footprint,1.0/6.57);
    if(q>=3.0 && extraFade>0.0){
        broad+=extraFade*(swell(xz,vec2(-.882,-.471),10.84,.044,-211.,clock)
                        +swell(xz,vec2(.707,.707),3.8,.022,273.,clock));
    }

    vec2 waveScale=vec2(.105,.19);
    vec2 waveUV=xz*waveScale+clock*vec2(-6.,14.);
    float waveFade=bandFade(footprint,.19);
    vec2 wave=vec2(0.0);
    if(waveFade>0.0)wave=normalGrad(waveUV,px*waveScale,py*waveScale,true)*waveFade;
    // Large-scale currents bend the smaller ripples rather than moving all
    // layers in lockstep. Explicit gradients keep mip selection valid even
    // when adjacent pixels take different adaptive texture branches.
    vec2 flowWarp=wave*.13+broad*.22;
    vec2 warpDx=clamp(finite2(dFdx(flowWarp)),vec2(-1.0),vec2(1.0));
    vec2 warpDy=clamp(finite2(dFdy(flowWarp)),vec2(-1.0),vec2(1.0));
    vec2 uv1=xz*.20+clock*vec2(-25.,7.)+flowWarp;
    float primaryFade=bandFade(footprint,.20)*smoothstep(.02,.16,visibility);
    vec2 detail=vec2(0.0);
    if(primaryFade>0.0)detail=normalGrad(uv1,px*.20+warpDx,py*.20+warpDy,false)*primaryFade;
    float mediumFade=bandFade(footprint,.366)*smoothstep(.08,.32,visibility);
    if(detailTier>=1.0 && mediumFade>0.0){
        vec2 uv2=turn(xz)*.366+clock*vec2(10.,-19.)-flowWarp*.55;
        detail-=turn(normalGrad(uv2,turn(px)*.366-warpDx*.55,turn(py)*.366-warpDy*.55,false))*.46*mediumFade;
    }
    float highFade=microFade*smoothstep(.10,.42,visibility);
    if(detailTier>=2.0 && highFade>0.0){
        vec2 uv3=xz*.49+clock*vec2(31.,-17.)+flowWarp*.30;
        detail+=normalGrad(uv3,px*.49+warpDx*.30,py*.49+warpDy*.30,false)*.32*highFade;
    }
    if(detailTier>=3.0 && extraFade>0.0){
        vec2 scale=vec2(.18,.33);
        vec2 uv4=xz*scale+clock*vec2(9.,-11.);
        wave+=normalGrad(uv4,px*scale,py*scale,true)*.43*extraFade;
        vec2 uv5=turn(xz)*.79+clock*vec2(-41.,29.)+flowWarp*.45;
        detail-=turn(normalGrad(uv5,turn(px)*.79+warpDx*.45,turn(py)*.79+warpDy*.45,false))*.26*extraFade;
    }
    float strength=mix(.82,1.38,q/3.0);
    vec2 slope=clamp(finite2(broad*1.35+wave*mix(.70,1.05,q/3.0)+detail*strength*visibility),vec2(-4.0),vec2(4.0));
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
    if(p.materialFresnel.w>0.0){
        float nativeF=sat(p.materialFresnel.y+p.materialFresnel.z*pow(1.0-sat(nv),p.materialFresnel.x));
        // Retain the Vesper dielectric curve, using the native curve only
        // as a bounded artistic influence rather than replacing reflection.
        F=mix(F,clamp(nativeF,.01,.98),p.materialFresnel.w);
    }
    // Artistic reflection floor: the derivative-based camera estimate can
    // otherwise erase almost all reflection on flat/top-down surfaces.
    F=mix(mix(.10,.18,q/3.0),1.0,F);
    float normalVariance=length(finite2(dFdx(slope)))+length(finite2(dFdy(slope)));
    // Roughness compensates for unresolved ripples, reducing specular aliasing.
    float roughness=clamp(sqrt(pow(mix(.27,.10,q/3.0),2.0)+min(normalVariance*.16,.25)+(1.0-microFade)*.035),.12,.62);

    // Reflection is not limited to the old 75% grazing ceiling.
    vec3 reflected;
    // No native scene light ABI: use a bounded ambient response inferred from
    // the verified reflection, never treat it as a true light probe.
    vec3 ambientColor=vec3(1.0);
    float ambientGain=1.0;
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
    vec2 distortion=screenSlope*mix(5.0,17.0,q/3.0)*p.inverseExtent*mix(.45,1.0,visibility)*projectionFade;
    distortion=clamp(distortion,-vec2(.022),vec2(.022));
    vec2 margin=min(uv,1.0-uv);
    float valid=smoothstep(0.0,.035,min(margin.x,margin.y));
    vec2 refUV=uv+distortion*valid;
    reflected=reflectionTap(refUV,edge);
    // Reuse the first native sample for ambient response; no extra texture tap.
    vec3 nativeAmbientSample=reflected;
    // Only spend extra taps where distortion/roughness and a valid image
    // warrant it. A symmetric filter follows the screen-space wave direction.
    float filterWeight=smoothstep(.14,.40,roughness)*valid;
    if(detailTier>=2.0 && filterWeight>.015){
        vec2 spread=texel*mix(.70,2.10,roughness);
        vec2 direction=unit2(screenSlope+vec2(.12,.05));
        vec2 axis=spread*direction;
        vec3 filtered=.5*reflected+.25*(reflectionTap(refUV+axis,edge)+reflectionTap(refUV-axis,edge));
        if(detailTier>=3.0 && extraFade>0.0){
            vec2 other=spread*turn(direction);
            vec3 cross=.5*reflected+.25*(reflectionTap(refUV+other,edge)+reflectionTap(refUV-other,edge));
            filtered=mix(filtered,cross,.5*extraFade);
        }
        reflected=mix(reflected,filtered,filterWeight);
    }
    // Do not smear a cropped reflection indefinitely beyond reliable UVs.
    // Match the procedural material at the edges, preserving native RGB inside.
    vec3 environment=analyticReflection(eye,n);
    float sceneWeight=smoothstep(0.0,.045,min(margin.x,margin.y));
    reflected=mix(environment,finite3(reflected,environment),sceneWeight);
    // Use the verified native reflection as environmental evidence only.
    // Do not treat the procedural edge blend as native material data.
    vec3 sceneColor=clamp(finite3(nativeAmbientSample,environment),vec3(0.0),vec3(4.0));
    float sceneLuma=luminance(sceneColor);
    float chromaConfidence=smoothstep(.015,.12,sceneLuma)*sceneWeight;
    ambientGain=mix(1.0,mix(.42,1.30,smoothstep(.015,.65,sceneLuma)),sceneWeight*.90);
    vec3 chroma=clamp((sceneColor+vec3(.06))/(sceneLuma+.06),vec3(.60),vec3(1.40));
    ambientColor=mix(vec3(1.0),chroma,chromaConfidence*.65);
    // The native reflection image remains environmental evidence only;
    // per-draw material adaptation is supplied separately by the host.
#else
    reflected=analyticReflection(eye,n);
#endif

    // Clear dark water with a longer optical path at grazing angles.
    // This is material absorption, not bathymetry; the existing destination
    // remains visible. No camera-distance-dependent "shore" or caustic overlay.
    float opticalPath=.58/max(eyeY,.20);
    vec3 transmission=exp(-vec3(1.15,.48,.39)*opticalPath);
    float bodyAlpha=clamp(1.0-dot(transmission,vec3(.2126,.7152,.0722)),.20,.74);
    vec3 baseTint=vec3(.045,.128,.113);
    if(p.materialTint.w>0.0){
        // Preserve the Vesper absorption/brightness; borrow native hue.
        vec3 c=clamp(p.materialTint.rgb,vec3(0.0),vec3(1.0));
        vec3 hue=clamp((c+vec3(.012))/(luminance(c)+.012),vec3(.38),vec3(2.0));
        baseTint=mix(baseTint,hue*luminance(baseTint),p.materialTint.w);
    }
    vec3 tint=baseTint*ambientColor*ambientGain;
    if(q>=3.0){
        float flow=.5+.5*sin(dot(xz,vec2(.13,.19))+TAU*2.0*clock);
        tint*=mix(vec3(.91,.97,1.02),vec3(1.10,1.04,.95),flow);
    }

    // Light direction is a stable material approximation until native scene
    // lights are available; GGX, Smith visibility and dielectric Fresnel.
    vec3 L=normalize(vec3(.32,.89,.31));
    vec3 H=normalize(L+eye);
    float nl=sat(dot(n,L)),nh=sat(dot(n,H)),vh=sat(dot(eye,H));
    float spec=pow(nh,24.0)*.22*nl;
    if(q>=1.0)spec=min(ggx(nh,max(nv,.015),nl,roughness)*fresnelWater(vh)*nl*1.55,.95);
    if(detailTier>=3.0){
        float secondRough=clamp(roughness*.54+normalVariance*.17,.075,.45);
        float second=min(ggx(nh,max(nv,.015),nl,secondRough)*fresnelWater(vh)*nl,1.25);
        spec=mix(spec,second,.22);
    }
    float ridge=smoothstep(.08,.48,length(broad+wave*.65));
    vec3 body=tint*(.48+.78*nl+.42*ridge);
    if(q>=2.0){
        // Gentle crest transmission instead of the impossible back-facing SSS term.
        float forward=sat(dot(normalize(vec3(-L.x,.18,-L.z)),eye));
        body+=vec3(.025,.070,.049)*pow(forward,3.0)*ridge*visibility;
    }
    float glint=0.0;
    if(q>=2.0){
        float sparkle=sat(dot(normalize(vec3(slope.x+detail.x*.22,1.0,slope.y+detail.y*.22)),H));
        float width=max(fwidth(sparkle)*2.0,.015);
        glint=smoothstep(.97-width,.99,sparkle)*nl*microFade*visibility*mix(.045,.12,q-2.0);
    }

    // Native pipeline uses ONE, ONE_MINUS_SRC_ALPHA. Fresnel and absorption
    // jointly determine coverage: do not add reflection over unattenuated scene.
    float alpha=F+(1.0-F)*bodyAlpha;
    vec3 rgb=reflected*F+body*(1.0-F)*bodyAlpha;
    // Specular remains dielectric; ambient response only modulates its
    // approximate light energy so cave water doesn't glow like daylight.
    rgb+=vec3(.87,.94,.90)*ambientColor*ambientGain*(spec+glint);
    if(q>=2.0){
        // Foam gathers along intersecting moving crests, then fragments into
        // streaks with the independent ripple fields. This is surface foam
        // only, deliberately not fake shoreline depth or player wakes.
        float crestEnergy=length(broad+wave*.85);
        float crest=smoothstep(.25,.59,crestEnergy);
        float interference=smoothstep(.08,.40,length(wave-broad*.65));
        float ridgePattern=length(detail)+.16*interference;
        float breakup=smoothstep(.17,.61,ridgePattern);
        float foam=crest*breakup*visibility*microFade*mix(.23,.42,q-2.0);
        vec3 foamColor=vec3(.58,.64,.57)*(.70+.30*nl)*ambientColor*ambientGain;
        rgb=mix(rgb,foamColor,foam);
        alpha=mix(alpha,1.0,foam);
    }
#ifdef VESPER_SOFTWARE_DEPTH
    // Delay discard until after derivatives and texture filtering.
    if(!pass)discard;
#endif
    // A bad varying or texture value must never output NaN/Inf to the scene.
    if(isnan(alpha)||isinf(alpha))alpha=.35;
    outColor=vec4(max(finite3(rgb,vec3(.052,.111,.094)*alpha),vec3(0.0)),sat(alpha))*0.45;
}
