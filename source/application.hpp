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
        glm::vec2 uv;     // НОВОЕ: текстурные координаты (u, v)

        static VkVertexInputBindingDescription getBindingDescription() {
            VkVertexInputBindingDescription b{};
            b.binding = 0;
            b.stride = sizeof(Vertex);
            b.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
            return b;
        }

        // ВАЖНО: размер массива изменен с 2 на 3
        static std::array<VkVertexInputAttributeDescription, 3> getAttributeDescriptions() {
            std::array<VkVertexInputAttributeDescription, 3> a{};

            // Атрибут 0: Позиция
            a[0].binding = 0;
            a[0].location = 0;
            a[0].format = VK_FORMAT_R32G32B32_SFLOAT;
            a[0].offset = offsetof(Vertex, pos);

            // Атрибут 1: Нормаль
            a[1].binding = 0;
            a[1].location = 1;
            a[1].format = VK_FORMAT_R32G32B32_SFLOAT;
            a[1].offset = offsetof(Vertex, normal);

            // Атрибут 2: Текстурные координаты (UV)
            a[2].binding = 0;
            a[2].location = 2;
            a[2].format = VK_FORMAT_R32G32_SFLOAT; // Двумерный вектор (float, float)
            a[2].offset = offsetof(Vertex, uv);

            return a;
        }
    };

    // Данные всей сцены (камера, свет) - остаются без изменений
    struct SceneUniforms {
        glm::mat4 view_projection;
        glm::vec4 camera_position;
        glm::vec4 dir_light_direction; // xyz = направление, w = интенсивность
        glm::vec4 dir_light_color;     // rgb = цвет света
        glm::vec4 ambient_light;       // rgb = рассеянный свет
    };

    // Данные конкретного объекта (матрица, материал) - остаются без изменений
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