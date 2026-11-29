#version 440
layout(location=0) in vec3 n;
layout(location=1) in vec4 material;
layout(location=2) in float height;
layout(location=0) out vec4 color;
layout(std140,binding=0) uniform Scene {
    mat4 mvp; mat4 view; vec4 eye; vec4 rightSpan; vec4 upSpan; vec4 forwardOrtho; vec4 grid;
    vec4 appearance; vec4 fallback; vec4 normalization;
} s;
@SIMPLECUT_SHADING@
void main() {
    if (s.appearance.w>0.5) {
        float light=0.67+0.33*abs(dot(normalize(n),normalize(vec3(-0.35,0.65,0.8))));
        vec3 tint=s.appearance.w>1.5 ? vec3(1.0,0.10,0.10) : vec3(1.0,0.78,0.12);
        if(s.appearance.w>2.5) tint=vec3(0.18,0.96,0.22);
        color=vec4(tint*light,1);
        return;
    }
    if (s.appearance.z>0.5) {
        color=vec4(0.78,0.81,0.84,1);
        return;
    }
    vec3 base=material.w>0.5 ? material.rgb : s.fallback.rgb;
    float opacity=1.0;
    if (int(s.appearance.x)==6) opacity=0.44+0.52*abs(cos(height*85.0));
    color=vec4(shadeSurface(int(s.appearance.x),int(s.appearance.y),base,normalize(n),height),opacity);
}
