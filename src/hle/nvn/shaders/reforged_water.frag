#version 450
// Reforged Water V1: independent material prototype, NOT a drop-in NVN interface.
// Inputs and descriptors must be supplied by a verified water-only pipeline.
// Positive linear eye depth in metres. All lighting/color inputs are linear.
layout(constant_id=0) const int QUALITY=1; // 0 low, 1 balanced, 2 high
layout(location=0) in vec3 worldPos;
layout(location=1) in vec3 worldNormal;
layout(location=2) in vec2 waterUV;
layout(location=3) in float waterEyeDepth;
layout(location=0) out vec4 outColor;
layout(set=0,binding=0) uniform sampler2D waterNormal; // linear RGBA, repeat + mips
layout(set=0,binding=1) uniform sampler2D opaqueScene; // pre-water, read-only
layout(set=0,binding=2) uniform sampler2D linearSceneDepth; // pre-water positive linear metres
layout(set=0,binding=3) uniform samplerCube environmentMap;
layout(push_constant) uniform WaterParams {
    vec4 cameraTime;      // camera world xyz, wrapped seconds
    vec4 lightDirection;  // world direction toward light xyz, strength w
    vec4 lightColor;      // linear RGB
    vec4 shallowColor;    // linear RGB, absorption scale w
    vec4 deepColor;       // linear RGB, roughness w
    vec4 surface;         // normal strength, UV scale, distortion in pixels, foam strength
    vec4 viewport;        // inverse size xy, depth epsilon z, environment strength w
} p;
float sat(float x){return clamp(x,0.0,1.0);}
vec3 safeUnit(vec3 v){return v*inversesqrt(max(dot(v,v),1e-8));}
float pow5(float x){float x2=x*x;return x2*x2*x;}
vec3 decodeNormal(vec2 rg){
    vec2 n=rg*2.0-1.0;
    return vec3(n,sqrt(max(1.0-dot(n,n),0.001)));
}
void main(){
    vec2 uv=waterUV*max(p.surface.y,0.001);
    float t=p.cameraTime.w;
    // Integer-period speeds with a 100-second wrapped clock avoid UV jumps.
    vec4 a=texture(waterNormal,uv+vec2(0.03,0.02)*t);
    vec3 n=decodeNormal(a.rg);
    float foamNoise=a.a;
    if(QUALITY>0){
        vec4 b=texture(waterNormal,uv*1.37+vec2(-0.02,0.04)*t);
        n=safeUnit(vec3(n.xy+decodeNormal(b.rg).xy,n.z*decodeNormal(b.rg).z));
        foamNoise=0.5*(foamNoise+b.a);
    }
    vec3 N0=safeUnit(worldNormal);
    vec3 axis=abs(N0.y)>0.98?vec3(1,0,0):vec3(0,1,0);
    vec3 T=safeUnit(axis-N0*dot(axis,N0));
    vec3 B=cross(N0,T);
    vec3 N=safeUnit(N0*n.z+(T*n.x+B*n.y)*clamp(p.surface.x,0.0,2.0));
    vec3 V=safeUnit(p.cameraTime.xyz-worldPos);
    if(dot(N,V)<0.0) N=-N;
    float fresnel=0.0204+0.9796*pow5(1.0-sat(dot(N,V)));
    vec2 edge=p.viewport.xy*0.5;
    vec2 screen=clamp(gl_FragCoord.xy*p.viewport.xy,edge,1.0-edge);
    float d=texture(linearSceneDepth,screen).r;
    float eps=max(p.viewport.z,0.001);
    float thickness=max(d-waterEyeDepth,0.0);
    vec2 displaced=clamp(screen+n.xy*p.surface.z*p.viewport.xy*sat(thickness*3.0),edge,1.0-edge);
    // Reject sampling a foreground object through refracted UVs.
    float displacedDepth=texture(linearSceneDepth,displaced).r;
    if(displacedDepth<waterEyeDepth+eps || d<=waterEyeDepth) displaced=screen;
    vec3 scene=texture(opaqueScene,displaced).rgb;
    // Bounded rational absorption; avoids exp per channel on mobile.
    float absorb=max(p.shallowColor.w,0.0)*min(thickness,100.0);
    vec3 transmission=1.0/(1.0+absorb*vec3(1.5,0.85,0.50));
    vec3 tint=mix(p.shallowColor.rgb,p.deepColor.rgb,sat(absorb*0.5));
    vec3 refracted=scene*transmission+tint*(1.0-transmission);
    float rough=clamp(p.deepColor.w,0.08,0.8);
    vec3 reflected=textureLod(environmentMap,reflect(-V,N),rough*4.0).rgb*max(p.viewport.w,0.0);
    vec3 L=safeUnit(p.lightDirection.xyz);
    vec3 H=safeUnit(L+V);
    float nh=sat(dot(N,H));
    float h2=nh*nh,h4=h2*h2,h8=h4*h4,h16=h8*h8;
    float spec=mix(h16*h16,h8,rough)*sat(dot(N,L))*max(p.lightDirection.w,0.0);
    float shore=sat(1.0-thickness/0.35);
    float foam=shore*shore*smoothstep(0.40,0.72,foamNoise)*sat(p.surface.w);
    if(QUALITY==2) foam=max(foam,0.12*sat(p.surface.w)*smoothstep(0.80,0.96,foamNoise));
    vec3 color=mix(refracted,reflected,fresnel)+p.lightColor.rgb*spec*fresnel;
    color=mix(color,vec3(0.64,0.70,0.66),foam);
    // Full composition of pre-water color; pipeline must use appropriate opaque
    // compositing and preserve original depth/stencil semantics. Not alpha blend.
    outColor=vec4(max(color,vec3(0.0)),1.0);
}
