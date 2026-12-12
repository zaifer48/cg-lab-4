#version 450
layout(location = 0) in vec3 fragPos;
layout(location = 1) in vec3 fragNormal;
layout(location = 2) in vec2 fragUV;
layout(location = 3) in vec3 fragColor;
layout(location = 4) flat in int outInstanceIndex; 
layout(location = 5) in vec4 fragLightPos;

layout(location = 0) out vec4 outColor;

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

layout(binding = 2) uniform sampler2D texSampler;
layout(binding = 3) uniform sampler2D shadowMap; 

void main() {
    vec3 baseColor;
    // Если это октаэдр (индексы 1, 2, 3), накладываем текстуру. Если карта (0) - только цвет.
    if (outInstanceIndex > 0) {
        baseColor = texture(texSampler, fragUV).rgb * fragColor; 
    } else {
        baseColor = fragColor;
    }

    vec3 N = normalize(fragNormal);
    vec3 V = normalize(scene.camera_position.xyz - fragPos);
    vec3 L = normalize(-scene.dir_light_direction.xyz);
    vec3 H = normalize(L + V);

    // РАСЧЕТ ТЕНЕЙ
    vec3 projCoords = fragLightPos.xyz / fragLightPos.w;
    projCoords.x = projCoords.x * 0.5 + 0.5;
    projCoords.y = projCoords.y * 0.5 + 0.5;
    
    float shadow = 0.0;
    if (projCoords.x >= 0.0 && projCoords.x <= 1.0 && 
        projCoords.y >= 0.0 && projCoords.y <= 1.0 && 
        projCoords.z <= 1.0) {
        
        float closestDepth = texture(shadowMap, projCoords.xy).r;
        float currentDepth = projCoords.z;
        
        // УМЕНЬШЕННЫЙ BIAS (теперь тени будут видны!)
        float bias = 0.0015; 
        
        if (currentDepth - bias > closestDepth) {
            shadow = 0.8; // Сила тени (чем ближе к 1, тем темнее)
        }
    }

    vec3 ambient  = scene.ambient_light.rgb * baseColor;
    float diff    = max(dot(N, L), 0.0);
    vec3 diffuse  = diff * scene.dir_light_color.rgb * baseColor;
    float spec    = pow(max(dot(N, H), 0.0), model.shininess);
    vec3 specular = spec * scene.dir_light_color.rgb * vec3(0.5);

    vec3 finalColor = ambient + (1.0 - shadow) * (diffuse + specular) * scene.dir_light_direction.w;
    outColor = vec4(finalColor, 1.0);
}