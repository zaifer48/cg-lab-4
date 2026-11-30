#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;

layout(location = 0) out vec3 fragPos;
layout(location = 1) out vec3 fragNormal;

layout(binding = 0) uniform SceneUniforms {
    mat4 view_projection;
    vec4 camera_position;
    vec4 dir_light_direction;
    vec4 dir_light_color;
    vec4 ambient_light;
} scene;

layout(binding = 1) uniform ModelUniforms {
    mat4 model;
    vec4 albedo;
    vec4 specular;
    float shininess;
} model;

void main() {
    vec4 worldPos = model.model * vec4(inPosition, 1.0);
    fragPos = worldPos.xyz;
    // Нормали трансформируем только матрицей модели (предполагаем, что масштаб равномерный)
    fragNormal = mat3(transpose(inverse(model.model))) * inNormal;
    
    gl_Position = scene.view_projection * worldPos;
}