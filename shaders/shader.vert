#version 450
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec3 inColor;

layout(location = 0) out vec3 fragPos;
layout(location = 1) out vec3 fragNormal;
layout(location = 2) out vec2 fragUV;
layout(location = 3) out vec3 fragColor;
layout(location = 4) flat out int outInstanceIndex; 
layout(location = 5) out vec4 fragLightPos; // Для теней

layout(binding = 0) uniform SceneUniforms {
    mat4 view_projection;
    mat4 light_view_projection;
    vec4 camera_position;
    vec4 dir_light_direction;
    vec4 dir_light_color;
    vec4 ambient_light;
} scene;

layout(binding = 1) uniform ModelUniforms {
    mat4 models[2];
    vec4 albedo;
    vec4 specular;
    float shininess;
} model;

void main() {
    outInstanceIndex = gl_InstanceIndex;
    vec4 worldPos = model.models[gl_InstanceIndex] * vec4(inPosition, 1.0);
    
    fragPos = worldPos.xyz;
    fragNormal = mat3(transpose(inverse(model.models[gl_InstanceIndex]))) * inNormal;
    fragUV = inUV;
    fragColor = inColor;
    fragLightPos = scene.light_view_projection * worldPos; // Проекция для теней
    
    gl_Position = scene.view_projection * worldPos;
}