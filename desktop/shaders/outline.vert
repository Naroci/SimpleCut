#version 440
layout(location=0) in vec3 startPoint;
layout(location=1) in vec3 endPoint;
layout(location=2) in vec3 normalA;
layout(location=3) in vec3 normalB;
layout(std140,binding=0) uniform Scene {
    mat4 mvp; mat4 view; vec4 eye; vec4 rightSpan; vec4 upSpan; vec4 forwardOrtho;
    vec4 grid; vec4 appearance; vec4 fallback; vec4 normalization;
} s;
layout(location=0) out float across;
layout(location=1) flat out vec2 dashAxis;

void main() {
    // One instanced screen-space ribbon per physical edge.
    vec3 ray=s.forwardOrtho.w>0.5 ? -s.forwardOrtho.xyz : s.eye.xyz-startPoint;
    bool silhouette=dot(normalA,normalA)>0.0;
    vec4 a=s.mvp*vec4(startPoint,1), b=s.mvp*vec4(endPoint,1);
    gl_Position=vec4(2,2,2,1);
    across=0.0;
    dashAxis=vec2(1,0);
    if((silhouette && dot(ray,normalA)*dot(ray,normalB)>0.0) || max(a.w,b.w)<=0.00001) return;
    if(a.w<0.00001) a=mix(a,b,(0.00001-a.w)/(b.w-a.w));
    if(b.w<0.00001) b=mix(b,a,(0.00001-b.w)/(a.w-b.w));
    vec2 delta=(b.xy/b.w-a.xy/a.w)*s.appearance.xy;
    float len=length(delta);
    if(len<0.0001) return;
    vec2 dir=delta/len;
    // Follow the oriented contour so dashes travel around the part.
    vec2 rasterDir=vec2(dir.x,dir.y*s.fallback.z);
    if(silhouette && dot(ray,normalA)<0.0) rasterDir=-rasterDir;
    dashAxis=abs(dir.x)>abs(dir.y) ? vec2(sign(rasterDir.x),0) : vec2(0,sign(rasterDir.y));
    bool end=gl_VertexIndex==1 || gl_VertexIndex==2 || gl_VertexIndex==4;
    float side=gl_VertexIndex==2 || gl_VertexIndex==4 || gl_VertexIndex==5 ? 1.0 : -1.0;
    vec4 point=end ? b : a;
    float dpr=s.appearance.z;
    vec2 offset=vec2(-dir.y,dir.x)*side*2.1+dir*(end ? 0.65 : -0.65);
    point.xy+=offset*(2.0*dpr/s.appearance.xy)*point.w;
    // Small clip-space bias keeps surface-coincident sections continuous.
    point.z-=(s.forwardOrtho.w>0.5 ? 0.00000012 : 0.000002)*point.w;
    gl_Position=point;
    across=side;
}
