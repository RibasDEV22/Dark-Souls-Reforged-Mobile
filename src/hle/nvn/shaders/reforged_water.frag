#version 450
// Direct mobile Vulkan port of the uploaded Lite Core/Vesper Water forward pass.
// Keep the native geometry and planar reflection producer, replace water shading.
// New varying is original mesh-local position, not the guest material's UVs.
// Shoreline depth and exact eye vector require further ABI research.
layout(location=0) in vec4 surfaceLocal;
layout(location=0) out vec4 outColor;
#ifndef VESPER_PROCEDURAL_REFLECTION
layout(set=1,binding=32) uniform sampler2D planarReflection;
#endif
layout(set=1,binding=33) uniform sampler2D ripples;
layout(push_constant) uniform WaterParams {float seconds;float quality;vec2 inverseExtent;} p;
float sat(float x){return clamp(x,0.0,1.0);}
float pow5(float x){float a=x*x;return a*a*x;}
void main(){
    const vec2 d1=vec2(.96,.28),d2=vec2(-.55,.835);
    const float k=6.2831853/9.0;
    // Same two analytic slopes and 5m ripple tiling as VesperWater.
    // Time is supplied modulo 1000 s (slow discontinuity only at wrap).
    vec2 xz=surfaceLocal.xz;
    float t=p.seconds*.8;
    vec2 phase=vec2(dot(xz,d1),dot(xz,d2)*1.63)*k+t*vec2(-1.15,1.59);
    vec2 c=cos(phase);
    vec2 swell=.09*k*(c.x*d1+.6194*c.y*d2);
    vec2 uv=xz/5.0;
    vec4 a=texture(ripples,uv+t*vec2(-.031,.009));
    vec2 fine=a.rg*2.0-1.0;
    float foamNoise=a.a;
    if(p.quality>=1.0){
        vec4 b=texture(ripples,vec2(-uv.y,uv.x)*1.83+t*vec2(.012,-.024));
        fine+=(vec2(b.g,1.0-b.r)*2.0-1.0)*.54;
        foamNoise=.65*a.a+.35*b.a;
    }
    // Perspective depth is a bounded distance proxy, not a verified eye distance.
    float z=1.0/max(abs(gl_FragCoord.w),.0001);
    float fade=1.0/(1.0+z*.018);
    vec2 slope=swell+fine*(p.quality>=2.0?.46:.36)*fade;
    vec3 n=normalize(vec3(-slope.x,1.0,-slope.y));
    // Approximate grazing from projected mesh-local footprint; no camera ABI guess.
    vec2 dx=dFdx(xz),dy=dFdy(xz);
    float footprint=max(length(dx),length(dy))/max(z,.1);
    float grazing=sat(footprint*65.0+.14+n.x*.15);
    float fresnel=(.035+.965*pow5(grazing))*.72;
    vec2 screen=gl_FragCoord.xy*p.inverseExtent;
    vec2 edge=p.inverseExtent*.5;
    vec2 distort=slope*vec2(.025,.018)*fade;
#ifdef VESPER_PROCEDURAL_REFLECTION
    // No unverified scene attachment is sampled. A muted analytic environment
    // supplies an approximate sky/horizon response, not actual scene reflection.
    float horizon=sat(grazing+n.z*.18);
    vec3 reflection=mix(vec3(.20,.28,.31),vec3(.48,.53,.49),horizon);
#else
    vec3 reflection=texture(planarReflection,clamp(screen+distort,edge,1.0-edge)).rgb;
#endif
    // Vesper's body/opacity and premultiplied output. Native opaque scene
    // remains behind the transparent surface, no GrabPass or refraction copy.
    vec4 tint=vec4(.067,.24,.25,.68);
    vec3 illumination=vec3(.72,.78,.73);
    float opacity=mix(tint.a,1.0,fresnel);
    vec3 rgb=tint.rgb*illumination*tint.a*(1.0-fresnel)+reflection*fresnel;
    // Fine reflected highlights from the already-rendered environment, no
    // invented sun direction. High preset adds subdued crest foam.
    float glint=pow(sat(1.0-abs(slope.x)*3.0),16.0)*max(max(reflection.r,reflection.g),reflection.b)*.055;
    rgb+=glint*fresnel;
    if(p.quality>=2.0){
        float foam=smoothstep(.82,.98,foamNoise)*smoothstep(.28,.60,length(slope))*.20*fade;
        rgb=mix(rgb,vec3(.78,.88,.79)*illumination,foam);
        opacity=mix(opacity,1.0,foam);
    }
    outColor=vec4(max(rgb,vec3(0.0)),sat(opacity));
}
