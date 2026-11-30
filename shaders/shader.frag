#version 450

layout(location = 0) in vec3 fragPos;
layout(location = 1) in vec3 fragNormal;
layout(location = 2) in vec2 fragUV;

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

layout(binding = 2) uniform sampler2D texSampler;

void main() {
    // Читаем цвет из картинки (текстуры) по координатам UV
    vec4 texColor = texture(texSampler, fragUV);

    vec3 N = normalize(fragNormal);
    vec3 V = normalize(scene.camera_position.xyz - fragPos);
    vec3 L = normalize(-scene.dir_light_direction.xyz);
    vec3 H = normalize(L + V);

    // Умножаем базовый цвет материала на цвет из текстуры
    vec3 albedo = model.albedo.rgb * texColor.rgb;

    vec3 ambient  = scene.ambient_light.rgb * albedo;
    float diff    = max(dot(N, L), 0.0);
    vec3 diffuse  = diff * scene.dir_light_color.rgb * albedo;
    float spec    = pow(max(dot(N, H), 0.0), model.shininess);
    vec3 specular = spec * scene.dir_light_color.rgb * model.specular.rgb;

    float intensity = scene.dir_light_direction.w;
    vec3 finalColor = ambient + (diffuse + specular) * intensity;

    outColor = vec4(finalColor, 1.0);
}