#version 440
layout(location=0) in vec2 screenPos;
layout(location=0) out vec4 color;
layout(std140,binding=0) uniform Scene {
    mat4 mvp; mat4 view; vec4 eye; vec4 rightSpan; vec4 upSpan; vec4 forwardOrtho; vec4 grid;
} s;
void main() {
    vec3 offset = s.rightSpan.xyz * screenPos.x * s.rightSpan.w
                + s.upSpan.xyz * screenPos.y * s.upSpan.w;
    vec3 origin = s.eye.xyz;
    vec3 ray = s.forwardOrtho.xyz;
    bool ortho = s.forwardOrtho.w > 0.5;
    vec2 uv;
    float fade = 1.0;
    if (ortho) {
        origin += offset;
        uv = vec2(dot(origin,s.rightSpan.xyz),dot(origin,s.upSpan.xyz));
    } else {
        ray += offset;
        float t = (s.grid.x-origin.z)/(abs(ray.z)<0.00001 ? 0.00001 : ray.z);
        uv = (origin+t*ray).xy;
        fade = t>0.0 ? exp(-0.19*t)*smoothstep(0.09,0.34,abs(ray.z)) : 0.0;
    }
    vec2 cells = uv/s.grid.y;
    vec2 width = max(fwidth(cells),vec2(0.00001));
    vec2 dist = abs(fract(cells+0.5)-0.5)/width;
    float line = (1.0-smoothstep(0.15,1.25,min(dist.x,dist.y))) * fade;
    float base = 0.165 + (ortho ? 0.0 : 0.032*(1.0-screenPos.y));
    color = vec4(vec3(base,base+0.003,base+0.012)+line*(ortho?0.057:0.17),1);
}
