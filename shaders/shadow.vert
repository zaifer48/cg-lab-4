#version 450
layout(location = 0) in vec3 inPosition;
// Объявляем остальные входы, так как конвейер их ожидает
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec3 inColor;

layout(binding = 0) uniform SceneUniforms {
    mat4 view_projection;
    mat4 light_view_projection;
    vec4 camera_position;
    vec4 dir_light_direction;
    vec4 dir_light_color;
    vec4 ambient_light;
} scene;

layout(binding = 1) uniform ModelUniforms {
    mat4 models[4];
    vec4 albedo;
    vec4 specular;
    float shininess;
} model;

void main() {
    vec4 worldPos = model.models[gl_InstanceIndex] * vec4(inPosition, 1.0);
    // ВАЖНО: Используем матрицу света!
    gl_Position = scene.light_view_projection * worldPos;
}