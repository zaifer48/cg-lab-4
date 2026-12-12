#version 450
layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;
layout(binding = 0) uniform sampler2D offscreenSampler;

void main() {
    vec3 color = texture(offscreenSampler, inUV).rgb;
    float dist = distance(inUV, vec2(0.5));
    float vignette = smoothstep(0.8, 0.3, dist);
    color *= vignette;
    
    vec2 center = inUV - 0.5;
    if (abs(center.x) < 0.002 && abs(center.y) < 0.02) color = vec3(0.0, 1.0, 0.0);
    if (abs(center.y) < 0.002 && abs(center.x) < 0.02) color = vec3(0.0, 1.0, 0.0);
    
    outColor = vec4(color, 1.0);
}