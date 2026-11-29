#version 440
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 baseColor;
layout(std140,binding=0) uniform Scene {
    mat4 mvp; mat4 view; vec4 eye; vec4 rightSpan; vec4 upSpan; vec4 forwardOrtho; vec4 grid;
    vec4 appearance; vec4 fallback; vec4 normalization;
} s;
layout(location=0) out vec3 n;
layout(location=1) out vec4 material;
layout(location=2) out float height;
void main() {
    gl_Position = s.mvp * vec4(position,1.0);
    material=baseColor;
    height=(position.z-s.normalization.z)*s.normalization.w;
    n = mat3(s.view) * normal;
}
