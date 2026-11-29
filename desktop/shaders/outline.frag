#version 440
layout(location=0) in float across;
layout(location=1) flat in vec2 dashAxis;
layout(location=0) out vec4 color;
layout(std140,binding=0) uniform Scene {
    mat4 mvp; mat4 view; vec4 eye; vec4 rightSpan; vec4 upSpan; vec4 forwardOrtho;
    vec4 grid; vec4 appearance; vec4 fallback; vec4 normalization;
} s;
void main() {
    if(s.appearance.w>0.5 && fract(dot(gl_FragCoord.xy,dashAxis)/(9.0*s.appearance.z)-s.fallback.y)>0.60) discard;
    vec3 ink=s.fallback.x>0.5 ? vec3(1) : vec3(0,0.94,1);
    if(s.fallback.x>1.5) ink=vec3(0.38,0.79,1.0);
    color=vec4(mix(vec3(0.015,0.08,0.10),ink,1.0-smoothstep(0.58,0.83,abs(across))),1);
}
