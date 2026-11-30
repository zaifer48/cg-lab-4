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
        glm::vec3 normal; // НОВОЕ: нормаль вершины

        static VkVertexInputBindingDescription getBindingDescription() {
            VkVertexInputBindingDescription b{};
            b.binding = 0;
            b.stride = sizeof(Vertex);
            b.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
            return b;
        }

        static std::array<VkVertexInputAttributeDescription, 2> getAttributeDescriptions() {
            std::array<VkVertexInputAttributeDescription, 2> a{};
            // Позиция
            a[0].binding = 0;
            a[0].location = 0;
            a[0].format = VK_FORMAT_R32G32B32_SFLOAT;
            a[0].offset = offsetof(Vertex, pos);
            // Нормаль
            a[1].binding = 0;
            a[1].location = 1;
            a[1].format = VK_FORMAT_R32G32B32_SFLOAT;
            a[1].offset = offsetof(Vertex, normal);
            return a;
        }
    };

    // Данные всей сцены (камера, свет)
    struct SceneUniforms {
        glm::mat4 view_projection;
        glm::vec4 camera_position;
        glm::vec4 dir_light_direction; // xyz = направление, w = интенсивность
        glm::vec4 dir_light_color;     // rgb = цвет света
        glm::vec4 ambient_light;       // rgb = рассеянный свет
    };

    // Данные конкретного объекта (матрица, материал)
    struct ModelUniforms {
        glm::mat4 model;
        glm::vec4 albedo;       // базовый цвет
        glm::vec4 specular;     // цвет блика
        float shininess;        // коэффициент блеска
        float _pad[3];          // выравнивание
    };

    bool initialize();
    void shutdown();
    void update(double time);
    void render(const graphics::internal::FrameData& fd);

} // namespace application