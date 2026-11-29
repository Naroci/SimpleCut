#version 440
layout(location=0) in vec2 pos;
layout(location=0) out vec2 screenPos;
layout(std140,binding=0) uniform Scene {
    mat4 mvp; mat4 view; vec4 eye; vec4 rightSpan; vec4 upSpan; vec4 forwardOrtho; vec4 grid;
} s;
void main() {
    screenPos = pos;
    gl_Position = vec4(pos.x,pos.y*s.grid.w,0,1);
}
