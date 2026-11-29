// Shared by the GPU fragment shader and the preview sphere rasterizer.
// All directions are in camera space. A negative base marks an unassigned surface.
vec3 shadeSurface(int finish, int light, vec3 base, vec3 N, float height) {
    if (dot(base,vec3(1,0,0)) < 0.0) {
        base = vec3(0.73,0.72,0.70);
        if (finish == 2) base = vec3(0.06,0.47,0.89);
        if (finish == 3) base = vec3(0.77,0.79,0.82);
        if (finish == 4) base = vec3(0.95,0.91,0.83);
        if (finish == 5) base = vec3(0.20,0.21,0.22);
        if (finish == 6) base = vec3(0.02,0.86,0.98);
    }
    float facing = abs(dot(N,vec3(0,0,1)));
    if (finish == 6) {
        float bands = smoothstep(0.45,0.85,cos(height*85.0));
        return base * (0.12 + 0.72*bands + 0.86*pow(1.0-facing,1.7));
    }
    if (light == 0) return base;
    vec3 L = normalize(vec3(-0.48,0.72,0.65));
    vec3 key = vec3(1,1,1);
    vec3 fill = vec3(0.38,0.38,0.38);
    float intensity = 0.58;
    if (light == 2) {
        L = normalize(vec3(-0.12,0.72,0.78));
        fill = vec3(0.54,0.54,0.54);
        intensity = 0.39;
    } else if (light == 3) {
        L = normalize(vec3(-1.0,0.13,0.15));
        fill = vec3(0.12,0.13,0.15);
        intensity = 0.91;
    } else if (light == 4) {
        L = normalize(vec3(0.4,0.6,-0.75));
        fill = vec3(0.12,0.13,0.15);
        intensity = 0.95;
    } else if (light == 5) {
        L = normalize(vec3(-0.85,0.65,0.35));
        key = vec3(1.0,0.81,0.59);
        fill = vec3(0.29,0.38,0.52);
        intensity = 0.76;
    }
    float diffuse = max(dot(N,L),0.0);
    float fillLight = max(dot(N,normalize(vec3(0.8,0.2,-0.3))),0.0);
    vec3 ambient = fill + vec3(0.07,0.07,0.07)*fillLight;
    float rim = light == 4 ? pow(1.0-facing,3.0)*0.91 : 0.0;
    vec3 result = base * (ambient+key*(intensity*diffuse)) + key*rim;
    if (finish == 0) return result;
    float hardness = 26.0;
    float gloss = 0.085;
    if (finish == 2) { hardness = 50.0; gloss = 0.56; }
    if (finish == 3) { hardness = 85.0; gloss = 0.8; }
    if (finish == 4) { hardness = 65.0; gloss = 0.70; }
    if (finish == 5) { hardness = 8.0; gloss = 0.028; }
    float spec = pow(max(dot(N,normalize(L+vec3(0,0,1))),0.0),hardness);
    if (finish == 3) {
        vec3 reflected = reflect(vec3(0,0,-1),N);
        float sky = dot(reflected,normalize(L+vec3(0,0.45,0)));
        float panel = smoothstep(0.22,0.29,sky) - smoothstep(0.74,0.81,sky);
        result = base*(ambient*0.52 + key*(0.14+0.54*panel+0.23*diffuse));
    }
    return result + key*(gloss*spec);
}
