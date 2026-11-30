#version 450

layout(location = 0) in vec3 fragPos;
layout(location = 1) in vec3 fragNormal;

layout(location = 0) out vec4 outColor;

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
    vec3 N = normalize(fragNormal);
    vec3 V = normalize(scene.camera_position.xyz - fragPos);
    vec3 L = normalize(-scene.dir_light_direction.xyz);
    vec3 H = normalize(L + V);

    // Рассеянный свет (Ambient)
    vec3 ambient = scene.ambient_light.rgb * model.albedo.rgb;

    // Диффузный свет (Diffuse)
    float diff = max(dot(N, L), 0.0);
    vec3 diffuse = diff * scene.dir_light_color.rgb * model.albedo.rgb;

    // Блики (Specular)
    float spec = pow(max(dot(N, H), 0.0), model.shininess);
    vec3 specular = spec * scene.dir_light_color.rgb * model.specular.rgb;

    // Итоговый цвет с учетом интенсивности источника (w-компонента)
    float intensity = scene.dir_light_direction.w;
    vec3 finalColor = ambient + (diffuse + specular) * intensity;

    outColor = vec4(finalColor, 1.0);
}