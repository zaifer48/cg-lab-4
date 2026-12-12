#pragma once

#include "graphics_internal.hpp"
#include <array>
#include <cstddef>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vector>

namespace application {

    struct Vertex {
        glm::vec3 pos;
        glm::vec3 normal;
        glm::vec2 uv;
        glm::vec3 color;

        static VkVertexInputBindingDescription getBindingDescription() {
            VkVertexInputBindingDescription b{};
            b.binding = 0; b.stride = sizeof(Vertex); b.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
            return b;
        }

        static std::array<VkVertexInputAttributeDescription, 4> getAttributeDescriptions() {
            std::array<VkVertexInputAttributeDescription, 4> a{};
            a[0] = { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, pos) };
            a[1] = { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal) };
            a[2] = { 2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv) };
            a[3] = { 3, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, color) };
            return a;
        }
    };

    struct SceneUniforms {
        glm::mat4 view_projection;
        glm::mat4 light_view_projection; // НОВОЕ: матрица для теней
        glm::vec4 camera_position;
        glm::vec4 dir_light_direction;
        glm::vec4 dir_light_color;
        glm::vec4 ambient_light;
    };

    struct ModelUniforms {
        glm::mat4 models[4]; // [0] = карта, [1], [2], [3] = октаэдры
        glm::vec4 albedo;
        glm::vec4 specular;
        float shininess;
        float _pad[3];
    };

    bool initialize();
    void shutdown();
    void update(double time);
    void render(const graphics::internal::FrameData& fd);

}