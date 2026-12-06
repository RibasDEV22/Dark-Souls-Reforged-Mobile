#version 450
// PerfectWater_ParticleFix_v4 adapted for DSRM. Independent fragment program.
// Original water normal/color/shading are NOT sampled. Only the already rendered
// planar reflection, opaque scene and linear eye-depth buffers are reused.
// All three varyings and buffer conventions must be confirmed for each material.
layout(location=0) in vec4 waterUV;
layout(location=1) in vec4 reflectionProjection;
layout(location=2) in vec4 viewInfo; // x=water eye depth (m), y=cos(view, surface normal)
layout(location=0) out vec4 outColor;
layout(set=1,binding=32) uniform sampler2D planarReflection;
layout(set=1,binding=33) uniform sampler2D opaqueScene;
layout(set=1,binding=34) uniform sampler2D linearSceneDepth;
layout(set=1,binding=35) uniform sampler2D waterNormal;
layout(push_constant) uniform WaterParams {float seconds;float quality;vec2 inverseExtent;} p;
float sat(float x){return clamp(x,0.0,1.0);}
float pow5(float x){float a=x*x;return a*a*x;}
vec2 safeUV(vec2 x){return clamp(x,p.inverseExtent*0.5,1.0-p.inverseExtent*0.5);}
void main(){
    // PerfectWater v4: counter-scrolling normal maps, flow, depth absorption,
    // stable refraction, shore intersection and foam. Mobile simplification:
    // one RGBA atlas supplies both normals and foam, no GrabPass.
    vec2 uv=waterUV.xy;
    vec4 a=texture(waterNormal,uv+vec2(.10,.08)*p.seconds);
    vec2 n=a.rg*2.0-1.0;
    float foamNoise=a.a;
    if(p.quality>=1.0){
        vec4 b=texture(waterNormal,uv*1.2+vec2(-.08,-.10)*p.seconds);
        n=(n+b.rg*2.0-1.0)*.58;
        foamNoise=a.a*b.a*2.0;
    }
    n*=p.quality>=2.0?1.15:.85;
    n*=inversesqrt(max(dot(n,n),1.0));
    vec2 screen=safeUV(gl_FragCoord.xy*p.inverseExtent);
    float waterDepth=max(viewInfo.x,0.0);
    float sceneDepth=texture(linearSceneDepth,screen).r;
    float thickness=max(sceneDepth-waterDepth,0.0);
    float shore=sat(1.0-thickness/.40);
    float depthFade=sat(thickness*4.0);
    vec2 refr=safeUV(screen+n*.012*depthFade);
    if(texture(linearSceneDepth,refr).r<waterDepth)refr=screen;
    vec3 background=texture(opaqueScene,refr).rgb;
    float absorption=1.0/(1.0+min(thickness,60.0)*.65);
    vec3 tint=mix(vec3(.035,.15,.16),vec3(.012,.045,.048),1.0-absorption);
    vec3 transmission=background*absorption+tint*(1.0-absorption);
    vec2 reflectUV=reflectionProjection.xy/max(abs(reflectionProjection.w),.0001);
    vec3 reflection=texture(planarReflection,safeUV(reflectUV+n*.016)).rgb;
    float cosine=sat(viewInfo.y+n.y*.22);
    float fresnel=.025+.975*pow5(1.0-cosine);
    float foam=shore*shore*smoothstep(.32,.72,foamNoise)*.52;
    if(p.quality>=2.0)foam=max(foam,smoothstep(.82,.98,foamNoise)*.13);
    vec3 sss=vec3(.012,.04,.037)*depthFade*(1.0-fresnel);
    vec3 color=mix(transmission,reflection,fresnel)+sss;
    color=mix(color,vec3(.48,.55,.51),foam);
    outColor=vec4(max(color,vec3(0.0)),1.0);
}
