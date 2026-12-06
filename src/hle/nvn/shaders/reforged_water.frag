#version 450
// Vesper Water: independent mobile material, two packed normal fields.
// Native geometry/depth/stencil remain in charge of the water surface.
layout(location=0) in vec4 surfaceLocal;
layout(location=0) out vec4 outColor;
#ifndef VESPER_PROCEDURAL_REFLECTION
layout(set=1,binding=32) uniform sampler2D planarReflection;
#endif
layout(set=1,binding=33) uniform sampler2D ripples;
layout(push_constant) uniform WaterParams {float seconds;float quality;vec2 inverseExtent;} p;
float sat(float x){return clamp(x,0.0,1.0);}
float pow5(float x){float a=x*x;return a*a*x;}
vec2 decode(vec2 n){return n*2.0-1.0;}
void main(){
    vec2 xz=surfaceLocal.xz;
    // All scroll rates and analytic phase cycles close at the 1000s host wrap.
    float clock=p.seconds*.001;
    vec2 d1=vec2(.96,.28),d2=vec2(-.55,.835);
    float k=6.2831853/9.0;
    vec2 phase=vec2(dot(xz,d1),dot(xz,d2)*1.63)*k+
        clock*6.2831853*vec2(-146.0,202.0);
    vec2 swell=.09*k*(cos(phase.x)*d1+.6194*cos(phase.y)*d2);
    float z=1.0/max(abs(gl_FragCoord.w),.0001);
    float fade=1.0/(1.0+z*.018);

    // BA carries the smooth horizontal-wave normal, RG the marked surface
    // shape. Their scales, flow directions and strength are independent.
    vec2 waveUV=xz*vec2(.105,.19)+clock*vec2(-6.,14.);
    vec2 wave=decode(texture(ripples,waveUV).ba);
    vec2 uv=xz/5.0+clock*vec2(-25.,7.)+wave*.075;
    vec2 fine=decode(texture(ripples,uv).rg);
    if(p.quality>=2.0){
        vec2 second=decode(texture(ripples,vec2(-xz.y,xz.x)*.366+
            clock*vec2(10.,-19.)-wave*.045).rg);
        fine+=vec2(second.y,-second.x)*.48;
    }
    float strength=p.quality>=1.0?.78:.60;
    vec2 slope=swell+wave*.55+fine*strength*fade;
    vec3 n=normalize(vec3(slope.x,1.0,slope.y));

    // Projected-surface Jacobian supplies a bounded grazing proxy; it is
    // not an exact camera matrix. Include pixel aspect via inverse extent.
    vec2 dx=dFdx(xz)/max(p.inverseExtent.x,.00001);
    vec2 dy=dFdy(xz)/max(p.inverseExtent.y,.00001);
    float a=dot(dx,dx),b=dot(dy,dy),c=dot(dx,dy);
    float major=.5*(a+b+sqrt(max(0.0,(a-b)*(a-b)+4.0*c*c)));
    float ratio=sat(abs(dx.x*dy.y-dx.y*dy.x)/max(major,.00001));
    float eyeY=clamp(ratio,.10,.98);
    vec2 eyeXZ=dy/max(length(dy),.0001);
    vec3 eye=normalize(vec3(eyeXZ.x*sqrt(1.0-eyeY*eyeY),eyeY,eyeXZ.y*sqrt(1.0-eyeY*eyeY)));
    float ndv=sat(dot(n,eye));
    float fresnel=(.035+.965*pow5(1.0-ndv))*.75;
    vec2 screen=gl_FragCoord.xy*p.inverseExtent;
#ifndef VESPER_PROCEDURAL_REFLECTION
    vec2 edge=p.inverseExtent*.5;
    vec3 reflected=texture(planarReflection,clamp(screen+slope*vec2(.022,.018)*fade,edge,1.0-edge)).rgb;
#else
    // Muted environment approximation, never read an unverified attachment.
    float horizon=sat(.42+(1.0-ndv)*.40+slope.y*.55);
    vec3 reflected=mix(vec3(.075,.105,.10),vec3(.35,.40,.37),horizon);
#endif
    // Desaturated dark water. Transparency preserves the actual opaque scene
    // behind it. Distance fade is not shoreline depth or actual refraction.
    vec3 body=vec3(.048,.100,.087);
    vec3 light=normalize(vec3(.32,.89,.31));
    float ndl=sat(dot(n,light));
    float halfDot=sat(dot(n,normalize(light+eye)));
    float spec=pow(halfDot,p.quality>=1.0?56.0:32.0)*.20;
    float ridge=smoothstep(.10,.42,length(slope));
    float sparkle=smoothstep(.35,.70,abs(fine.x-fine.y))*.045*fade;
    float opacity=mix(.34,.88,fresnel);
    vec3 rgb=body*(.60+.55*ndl+ridge*.20)*opacity*(1.0-fresnel)+reflected*fresnel;
    rgb+=vec3(.68,.78,.71)*(spec+sparkle);
    if(p.quality>=2.0){
        // Sparse crest accents from the actual two normal fields; no fake
        // shore-depth calculation or use of normal Z as a foam texture.
        float crest=smoothstep(.40,.75,length(slope))*smoothstep(.12,.30,length(wave));
        float foam=crest*.13*fade;
        rgb=mix(rgb,vec3(.50,.58,.49),foam);
        opacity=mix(opacity,1.0,foam);
    }
    outColor=vec4(max(rgb,vec3(0.0)),sat(opacity));
}
