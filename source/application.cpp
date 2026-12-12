#include "application.hpp"
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <iostream>
#include <cmath>

#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#endif

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include <imgui.h>

namespace application {

    namespace {
        VkBuffer        g_worldVertexBuffer = VK_NULL_HANDLE;
        VmaAllocation   g_worldVertexAllocation = VK_NULL_HANDLE;
        uint32_t        g_worldVertexCount = 0;

        VkBuffer        g_octVertexBuffer = VK_NULL_HANDLE;
        VmaAllocation   g_octVertexAllocation = VK_NULL_HANDLE;
        VkBuffer        g_octIndexBuffer = VK_NULL_HANDLE;
        VmaAllocation   g_octIndexAllocation = VK_NULL_HANDLE;
        uint32_t        g_octIndexCount = 0;

        VkBuffer        g_sceneUboBuffer = VK_NULL_HANDLE;
        VmaAllocation   g_sceneUboAllocation = VK_NULL_HANDLE;
        void* g_sceneUboMapped = nullptr;

        VkBuffer        g_modelUboBuffer = VK_NULL_HANDLE;
        VmaAllocation   g_modelUboAllocation = VK_NULL_HANDLE;
        void* g_modelUboMapped = nullptr;

        VkImage         g_textureImage = VK_NULL_HANDLE;
        VmaAllocation   g_textureAllocation = VK_NULL_HANDLE;
        VkImageView     g_textureImageView = VK_NULL_HANDLE;
        VkSampler       g_textureSampler = VK_NULL_HANDLE;

        // --- OFFSCREEN ИЗОБРАЖЕНИЯ ---
        VkImage         g_osColorImage = VK_NULL_HANDLE;
        VmaAllocation   g_osColorAllocation = VK_NULL_HANDLE;
        VkImageView     g_osColorImageView = VK_NULL_HANDLE;

        VkImage         g_osDepthImage = VK_NULL_HANDLE;
        VmaAllocation   g_osDepthAllocation = VK_NULL_HANDLE;
        VkImageView     g_osDepthImageView = VK_NULL_HANDLE;

        // --- ТЕНИ (SHADOW MAP) ---
        VkImage         g_shadowImage = VK_NULL_HANDLE;
        VmaAllocation   g_shadowAllocation = VK_NULL_HANDLE;
        VkImageView     g_shadowImageView = VK_NULL_HANDLE;
        VkSampler       g_shadowSampler = VK_NULL_HANDLE;
        const uint32_t  SHADOW_MAP_SIZE = 2048;

        VkExtent2D g_lastExtent = { 0, 0 };

        VkDescriptorSetLayout g_descriptorSetLayout = VK_NULL_HANDLE;
        VkDescriptorPool      g_descriptorPool = VK_NULL_HANDLE;
        VkDescriptorSet       g_descriptorSet = VK_NULL_HANDLE;

        VkDescriptorSetLayout g_postDescriptorSetLayout = VK_NULL_HANDLE;
        VkDescriptorSet       g_postDescriptorSet = VK_NULL_HANDLE;

        VkPipelineLayout g_pipelineLayout = VK_NULL_HANDLE;
        VkPipeline       g_pipeline = VK_NULL_HANDLE;

        VkPipelineLayout g_postPipelineLayout = VK_NULL_HANDLE;
        VkPipeline       g_postPipeline = VK_NULL_HANDLE;

        VkPipelineLayout g_shadowPipelineLayout = VK_NULL_HANDLE;
        VkPipeline       g_shadowPipeline = VK_NULL_HANDLE;

        struct Settings {
            glm::vec3 camPos = { 0.0f, 8.0f, 15.0f };
            float camYaw = -90.0f;
            float camPitch = -15.0f;
            float fov = 65.0f;
        };
        Settings g_settings;

        void createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer& outBuffer, VmaAllocation& outAlloc, VmaMemoryUsage memUsage, VmaAllocationCreateFlags flags = 0) {
            VkBufferCreateInfo bi{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
            bi.size = size; bi.usage = usage; bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
            VmaAllocationCreateInfo ai{}; ai.usage = memUsage; ai.flags = flags;
            vmaCreateBuffer(graphics::internal::context.allocator, &bi, &ai, &outBuffer, &outAlloc, nullptr);
        }

        std::vector<char> readFile(const std::string& path) {
            std::ifstream f(path, std::ios::ate | std::ios::binary);
            if (!f.is_open()) throw std::runtime_error("Не могу открыть файл: " + path);
            size_t size = static_cast<size_t>(f.tellg());
            std::vector<char> buf(size);
            f.seekg(0); f.read(buf.data(), static_cast<std::streamsize>(size));
            return buf;
        }

        VkShaderModule createShaderModule(const std::vector<char>& code) {
            VkShaderModuleCreateInfo info{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
            info.codeSize = code.size();
            info.pCode = reinterpret_cast<const uint32_t*>(code.data());
            VkShaderModule module = VK_NULL_HANDLE;
            vkCreateShaderModule(graphics::internal::context.device, &info, nullptr, &module);
            return module;
        }

        struct OneTimeCmd { VkCommandPool pool = VK_NULL_HANDLE; VkCommandBuffer cmd = VK_NULL_HANDLE; };
        OneTimeCmd beginSingleTimeCommands() {
            auto& ctx = graphics::internal::context; OneTimeCmd result{};
            VkCommandPoolCreateInfo poolInfo{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
            poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT; poolInfo.queueFamilyIndex = ctx.graphics_queue_index;
            vkCreateCommandPool(ctx.device, &poolInfo, nullptr, &result.pool);
            VkCommandBufferAllocateInfo allocInfo{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
            allocInfo.commandPool = result.pool; allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; allocInfo.commandBufferCount = 1;
            vkAllocateCommandBuffers(ctx.device, &allocInfo, &result.cmd);
            VkCommandBufferBeginInfo beginInfo{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
            beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT; vkBeginCommandBuffer(result.cmd, &beginInfo);
            return result;
        }
        void endSingleTimeCommands(OneTimeCmd& otc) {
            auto& ctx = graphics::internal::context; vkEndCommandBuffer(otc.cmd);
            VkSubmitInfo submitInfo{ VK_STRUCTURE_TYPE_SUBMIT_INFO }; submitInfo.commandBufferCount = 1; submitInfo.pCommandBuffers = &otc.cmd;
            vkQueueSubmit(ctx.graphics_queue, 1, &submitInfo, VK_NULL_HANDLE); vkQueueWaitIdle(ctx.graphics_queue);
            vkDestroyCommandPool(ctx.device, otc.pool, nullptr);
        }
        void transitionImageLayout(VkImage image, VkFormat, VkImageLayout oldLayout, VkImageLayout newLayout, VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT) {
            OneTimeCmd otc = beginSingleTimeCommands();
            VkImageMemoryBarrier barrier{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
            barrier.oldLayout = oldLayout; barrier.newLayout = newLayout;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = image; barrier.subresourceRange = { aspect, 0, 1, 0, 1 };
            VkPipelineStageFlags srcStage, dstStage;
            if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
                barrier.srcAccessMask = 0; barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT; dstStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
            }
            else {
                barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
                srcStage = VK_PIPELINE_STAGE_TRANSFER_BIT; dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
            }
            vkCmdPipelineBarrier(otc.cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
            endSingleTimeCommands(otc);
        }
        void copyBufferToImage(VkBuffer buffer, VkImage image, uint32_t width, uint32_t height) {
            OneTimeCmd otc = beginSingleTimeCommands();
            VkBufferImageCopy region{};
            region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            region.imageExtent = { width, height, 1 };
            vkCmdCopyBufferToImage(otc.cmd, buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
            endSingleTimeCommands(otc);
        }

        void createTextureImage() {
            auto& ctx = graphics::internal::context;
            int w, h, c;
            std::string path = std::string(ASSETS_DIR) + "texture.jpg";
            stbi_uc* pixels = stbi_load(path.c_str(), &w, &h, &c, STBI_rgb_alpha);
            if (!pixels) throw std::runtime_error("Нет текстуры: " + path);
            VkDeviceSize imageSize = w * h * 4;

            VkBuffer staging; VmaAllocation stagingAlloc;
            createBuffer(imageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, staging, stagingAlloc, VMA_MEMORY_USAGE_AUTO, VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
            void* data; vmaMapMemory(ctx.allocator, stagingAlloc, &data); memcpy(data, pixels, imageSize); vmaUnmapMemory(ctx.allocator, stagingAlloc);
            stbi_image_free(pixels);

            VkImageCreateInfo info{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
            info.imageType = VK_IMAGE_TYPE_2D; info.extent = { (uint32_t)w, (uint32_t)h, 1 };
            info.mipLevels = 1; info.arrayLayers = 1; info.format = VK_FORMAT_R8G8B8A8_SRGB;
            info.tiling = VK_IMAGE_TILING_OPTIMAL; info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            info.samples = VK_SAMPLE_COUNT_1_BIT; info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

            VmaAllocationCreateInfo allocInfo{}; allocInfo.usage = VMA_MEMORY_USAGE_AUTO;
            vmaCreateImage(ctx.allocator, &info, &allocInfo, &g_textureImage, &g_textureAllocation, nullptr);

            transitionImageLayout(g_textureImage, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            copyBufferToImage(staging, g_textureImage, (uint32_t)w, (uint32_t)h);
            transitionImageLayout(g_textureImage, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

            vmaDestroyBuffer(ctx.allocator, staging, stagingAlloc);
        }

        void createTextureImageView() {
            auto& ctx = graphics::internal::context;
            VkImageViewCreateInfo viewInfo{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
            viewInfo.image = g_textureImage; viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D; viewInfo.format = VK_FORMAT_R8G8B8A8_SRGB;
            viewInfo.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            vkCreateImageView(ctx.device, &viewInfo, nullptr, &g_textureImageView);
        }

        void createTextureSampler() {
            auto& ctx = graphics::internal::context;
            VkSamplerCreateInfo samplerInfo{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
            samplerInfo.magFilter = VK_FILTER_LINEAR; samplerInfo.minFilter = VK_FILTER_LINEAR;
            samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT; samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            vkCreateSampler(ctx.device, &samplerInfo, nullptr, &g_textureSampler);
        }

        void createShadowResources() {
            auto& ctx = graphics::internal::context;
            VkImageCreateInfo info{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
            info.imageType = VK_IMAGE_TYPE_2D;
            info.format = VK_FORMAT_D32_SFLOAT;
            info.extent = { SHADOW_MAP_SIZE, SHADOW_MAP_SIZE, 1 };
            info.mipLevels = 1; info.arrayLayers = 1; info.samples = VK_SAMPLE_COUNT_1_BIT;
            info.tiling = VK_IMAGE_TILING_OPTIMAL;
            info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;

            VmaAllocationCreateInfo allocInfo{}; allocInfo.usage = VMA_MEMORY_USAGE_AUTO;
            vmaCreateImage(ctx.allocator, &info, &allocInfo, &g_shadowImage, &g_shadowAllocation, nullptr);

            VkImageViewCreateInfo viewInfo{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
            viewInfo.image = g_shadowImage; viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D; viewInfo.format = VK_FORMAT_D32_SFLOAT;
            viewInfo.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
            vkCreateImageView(ctx.device, &viewInfo, nullptr, &g_shadowImageView);

            VkSamplerCreateInfo samplerInfo{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
            samplerInfo.magFilter = VK_FILTER_NEAREST; samplerInfo.minFilter = VK_FILTER_NEAREST;
            samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
            samplerInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
            vkCreateSampler(ctx.device, &samplerInfo, nullptr, &g_shadowSampler);
        }

        void createOffscreenImages() {
            auto& ctx = graphics::internal::context;
            VkExtent2D extent = ctx.swapchain_extent;

            VkImageCreateInfo colorInfo{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
            colorInfo.imageType = VK_IMAGE_TYPE_2D; colorInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
            colorInfo.extent = { extent.width, extent.height, 1 };
            colorInfo.mipLevels = 1; colorInfo.arrayLayers = 1; colorInfo.samples = VK_SAMPLE_COUNT_1_BIT;
            colorInfo.tiling = VK_IMAGE_TILING_OPTIMAL; colorInfo.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;

            VmaAllocationCreateInfo allocInfo{}; allocInfo.usage = VMA_MEMORY_USAGE_AUTO;
            vmaCreateImage(ctx.allocator, &colorInfo, &allocInfo, &g_osColorImage, &g_osColorAllocation, nullptr);

            VkImageViewCreateInfo colorView{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
            colorView.image = g_osColorImage; colorView.viewType = VK_IMAGE_VIEW_TYPE_2D; colorView.format = VK_FORMAT_R8G8B8A8_UNORM;
            colorView.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            vkCreateImageView(ctx.device, &colorView, nullptr, &g_osColorImageView);

            VkImageCreateInfo depthInfo = colorInfo;
            depthInfo.format = VK_FORMAT_D32_SFLOAT; depthInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
            vmaCreateImage(ctx.allocator, &depthInfo, &allocInfo, &g_osDepthImage, &g_osDepthAllocation, nullptr);

            VkImageViewCreateInfo depthView{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
            depthView.image = g_osDepthImage; depthView.viewType = VK_IMAGE_VIEW_TYPE_2D; depthView.format = VK_FORMAT_D32_SFLOAT;
            depthView.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
            vkCreateImageView(ctx.device, &depthView, nullptr, &g_osDepthImageView);

            g_lastExtent = extent;

            if (g_postDescriptorSet != VK_NULL_HANDLE) {
                VkDescriptorImageInfo osTexInfo{ g_textureSampler, g_osColorImageView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
                VkWriteDescriptorSet postWrite{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, g_postDescriptorSet, 0, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &osTexInfo, nullptr, nullptr };
                vkUpdateDescriptorSets(ctx.device, 1, &postWrite, 0, nullptr);
            }
        }

        void destroyOffscreenImages() {
            auto& ctx = graphics::internal::context;
            if (g_osDepthImageView) vkDestroyImageView(ctx.device, g_osDepthImageView, nullptr);
            if (g_osDepthImage) vmaDestroyImage(ctx.allocator, g_osDepthImage, g_osDepthAllocation);
            if (g_osColorImageView) vkDestroyImageView(ctx.device, g_osColorImageView, nullptr);
            if (g_osColorImage) vmaDestroyImage(ctx.allocator, g_osColorImage, g_osColorAllocation);
            g_osDepthImageView = VK_NULL_HANDLE; g_osDepthImage = VK_NULL_HANDLE;
            g_osColorImageView = VK_NULL_HANDLE; g_osColorImage = VK_NULL_HANDLE;
        }

        void generateDust2(std::vector<Vertex>& verts) {
            auto addBox = [&](glm::vec3 center, glm::vec3 size, glm::vec3 color) {
                glm::vec3 min = center - size * 0.5f;
                glm::vec3 max = center + size * 0.5f;
                glm::vec3 p[8] = {
                    {min.x, min.y, min.z}, {max.x, min.y, min.z}, {max.x, max.y, min.z}, {min.x, max.y, min.z},
                    {min.x, min.y, max.z}, {max.x, min.y, max.z}, {max.x, max.y, max.z}, {min.x, max.y, max.z}
                };
                auto addFace = [&](int i1, int i2, int i3, int i4, glm::vec3 normal) {
                    verts.push_back({ p[i1], normal, {0,0}, color }); verts.push_back({ p[i2], normal, {1,0}, color }); verts.push_back({ p[i3], normal, {1,1}, color });
                    verts.push_back({ p[i1], normal, {0,0}, color }); verts.push_back({ p[i3], normal, {1,1}, color }); verts.push_back({ p[i4], normal, {0,1}, color });
                    };
                addFace(0, 1, 2, 3, { 0, 0, -1 }); addFace(5, 4, 7, 6, { 0, 0, 1 });
                addFace(4, 0, 3, 7, { -1, 0, 0 }); addFace(1, 5, 6, 2, { 1, 0, 0 });
                addFace(3, 2, 6, 7, { 0, 1, 0 }); addFace(4, 5, 1, 0, { 0, -1, 0 });
                };

            glm::vec3 sand = { 0.76f, 0.70f, 0.50f };
            glm::vec3 wood = { 0.4f, 0.25f, 0.1f };

            // 1. Базовый пол
            addBox({ 0, -1.0f, 10 }, { 60, 2, 60 }, sand);

            // 2. Длинный и крутой спуск (Рампа) от Т-спавна (Z=25) до дверей (Z=-4)
            for (int i = 0; i < 30; ++i) {
                float z = 25.0f - (i * 1.0f);
                float y_top = 6.0f * (1.0f - ((float)i / 29.0f)); // Падает с высоты 6 до 0
                float blockBottom = -1.0f; // До пола
                float blockTop = y_top;
                float blockHeight = blockTop - blockBottom;
                float blockCenterY = (blockTop + blockBottom) / 2.0f;

                addBox({ 0, blockCenterY, z }, { 14, blockHeight, 1.05f }, sand);
            }

            // 3. Правая часть (Шорт)
            // Платформа шорта (песчаная, высота 6, как у начала рампы)
            addBox({ 16, 3, 5 }, { 18, 6, 30 }, sand);
            // Стена на шорте (ПАРАЛЛЕЛЬНО ДВЕРЯМ, стоит сзади)
            addBox({ 16, 6, -11 }, { 18, 12, 2 }, sand);
            // Дальняя правая стена
            addBox({ 25, 6, 5 }, { 2, 12, 30 }, sand);

            // 4. Каркас дверей (Z = -10)
            addBox({ -7, 4, -10 }, { 2, 8, 2 }, sand); // Левая колонна
            addBox({ 7, 4, -10 }, { 2, 8, 2 }, sand);  // Правая колонна
            addBox({ 0, 9, -10 }, { 16, 2, 2 }, sand); // Арка
            // Открытые створки дверей
            addBox({ -4, 4, -10 }, { 6, 8, 1 }, wood);
            addBox({ 4, 4, -10 }, { 6, 8, 1 }, wood);

            // 5. Xbox (Ящик у дверей и шорта)
            addBox({ 5.5f, 1.5f, -6 }, { 3, 3, 3 }, wood);

            // 6. Левая стена (соединена с дверью) и проход в "Андер"
            // Стена от Т-спавна до прохода (X = -9, чтобы встать вровень с дверью X = -8)
            addBox({ -9, 6, 12.5f }, { 2, 12, 25 }, sand);
            // Стена после прохода (со стороны СТ)
            addBox({ -9, 6, -15 }, { 2, 12, 10 }, sand);
            // Стена над проходом в Андер
            addBox({ -9, 9, -5 }, { 2, 6, 10 }, sand);

            // Сам туннель "Андер"
            addBox({ -17, 0, -5 }, { 16, 2, 10 }, sand);   // Пол туннеля
            addBox({ -17, 7, -5 }, { 16, 2, 10 }, sand);   // Потолок туннеля
            addBox({ -25, 4.5f, -5 }, { 2, 9, 10 }, sand); // Тупик туннеля
            addBox({ -17, 4.5f, 0 }, { 16, 9, 2 }, sand);  // Внутренняя стена (Т)
            addBox({ -17, 4.5f, -10 }, { 16, 9, 2 }, sand); // Внутренняя стена (СТ)
        }

        std::vector<Vertex> makeOctahedronVertices() {
            glm::vec3 top = { 0, 1, 0 }, bottom = { 0, -1, 0 }, right = { 1, 0, 0 }, left = { -1, 0, 0 }, front = { 0, 0, 1 }, back = { 0, 0, -1 };
            std::vector<Vertex> verts; verts.reserve(24);
            glm::vec3 white = { 1.0f, 1.0f, 1.0f };
            float shiftTop = -0.2f, shiftBottom = 0.2f;
            auto addFaceTop = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c) {
                glm::vec3 normal = glm::normalize(glm::cross(b - a, c - a));
                verts.push_back({ a, normal, glm::vec2(0.5f, 0.0f + shiftTop), white });
                verts.push_back({ b, normal, glm::vec2(0.0f, 1.0f + shiftTop), white });
                verts.push_back({ c, normal, glm::vec2(1.0f, 1.0f + shiftTop), white });
                };
            auto addFaceBottom = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c) {
                glm::vec3 normal = glm::normalize(glm::cross(b - a, c - a));
                verts.push_back({ a, normal, glm::vec2(0.5f, 1.0f + shiftBottom), white });
                verts.push_back({ b, normal, glm::vec2(0.0f, 0.0f + shiftBottom), white });
                verts.push_back({ c, normal, glm::vec2(1.0f, 0.0f + shiftBottom), white });
                };
            addFaceTop(top, front, right); addFaceTop(top, right, back); addFaceTop(top, back, left); addFaceTop(top, left, front);
            addFaceBottom(bottom, right, front); addFaceBottom(bottom, back, right); addFaceBottom(bottom, left, back); addFaceBottom(bottom, front, left);
            return verts;
        }
    } // namespace

    bool initialize() {
        auto& ctx = graphics::internal::context;
        try {
            createTextureImage(); createTextureImageView(); createTextureSampler();
            createShadowResources();
            createOffscreenImages();

            std::vector<Vertex> worldVerts;
            generateDust2(worldVerts);
            g_worldVertexCount = (uint32_t)worldVerts.size();
            createBuffer(sizeof(Vertex) * worldVerts.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, g_worldVertexBuffer, g_worldVertexAllocation, VMA_MEMORY_USAGE_AUTO, VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
            void* wMap; vmaMapMemory(ctx.allocator, g_worldVertexAllocation, &wMap); memcpy(wMap, worldVerts.data(), sizeof(Vertex) * worldVerts.size()); vmaUnmapMemory(ctx.allocator, g_worldVertexAllocation);

            auto octVerts = makeOctahedronVertices();
            std::vector<uint32_t> indices(36); for (uint32_t i = 0; i < 36; ++i) indices[i] = i;
            g_octIndexCount = 36;
            createBuffer(sizeof(Vertex) * octVerts.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, g_octVertexBuffer, g_octVertexAllocation, VMA_MEMORY_USAGE_AUTO, VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
            void* oMap; vmaMapMemory(ctx.allocator, g_octVertexAllocation, &oMap); memcpy(oMap, octVerts.data(), sizeof(Vertex) * octVerts.size()); vmaUnmapMemory(ctx.allocator, g_octVertexAllocation);
            createBuffer(sizeof(uint32_t) * indices.size(), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, g_octIndexBuffer, g_octIndexAllocation, VMA_MEMORY_USAGE_AUTO, VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
            void* iMap; vmaMapMemory(ctx.allocator, g_octIndexAllocation, &iMap); memcpy(iMap, indices.data(), sizeof(uint32_t) * indices.size()); vmaUnmapMemory(ctx.allocator, g_octIndexAllocation);

            createBuffer(sizeof(SceneUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, g_sceneUboBuffer, g_sceneUboAllocation, VMA_MEMORY_USAGE_AUTO, VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
            VmaAllocationInfo sceneInfo; vmaGetAllocationInfo(ctx.allocator, g_sceneUboAllocation, &sceneInfo); g_sceneUboMapped = sceneInfo.pMappedData;
            createBuffer(sizeof(ModelUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, g_modelUboBuffer, g_modelUboAllocation, VMA_MEMORY_USAGE_AUTO, VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
            VmaAllocationInfo modelInfo; vmaGetAllocationInfo(ctx.allocator, g_modelUboAllocation, &modelInfo); g_modelUboMapped = modelInfo.pMappedData;

            VkDescriptorSetLayoutBinding bindings[4]{};
            bindings[0] = { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT };
            bindings[1] = { 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT };
            bindings[2] = { 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT };
            bindings[3] = { 3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT };
            VkDescriptorSetLayoutCreateInfo dslInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
            dslInfo.bindingCount = 4; dslInfo.pBindings = bindings; vkCreateDescriptorSetLayout(ctx.device, &dslInfo, nullptr, &g_descriptorSetLayout);

            VkDescriptorPoolSize poolSizes[2] = { {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3} };
            VkDescriptorPoolCreateInfo poolInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
            poolInfo.poolSizeCount = 2; poolInfo.pPoolSizes = poolSizes; poolInfo.maxSets = 2; vkCreateDescriptorPool(ctx.device, &poolInfo, nullptr, &g_descriptorPool);

            VkDescriptorSetAllocateInfo allocInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
            allocInfo.descriptorPool = g_descriptorPool; allocInfo.descriptorSetCount = 1; allocInfo.pSetLayouts = &g_descriptorSetLayout;
            vkAllocateDescriptorSets(ctx.device, &allocInfo, &g_descriptorSet);

            VkDescriptorBufferInfo sceneBuf{ g_sceneUboBuffer, 0, sizeof(SceneUniforms) };
            VkDescriptorBufferInfo modelBuf{ g_modelUboBuffer, 0, sizeof(ModelUniforms) };
            VkDescriptorImageInfo texInfo{ g_textureSampler, g_textureImageView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            VkDescriptorImageInfo shadowInfo{ g_shadowSampler, g_shadowImageView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };

            VkWriteDescriptorSet writes[4]{};
            writes[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, g_descriptorSet, 0, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &sceneBuf, nullptr };
            writes[1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, g_descriptorSet, 1, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &modelBuf, nullptr };
            writes[2] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, g_descriptorSet, 2, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &texInfo, nullptr, nullptr };
            writes[3] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, g_descriptorSet, 3, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &shadowInfo, nullptr, nullptr };
            vkUpdateDescriptorSets(ctx.device, 4, writes, 0, nullptr);

            VkDescriptorSetLayoutBinding postBinding{ 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT };
            VkDescriptorSetLayoutCreateInfo postDslInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
            postDslInfo.bindingCount = 1; postDslInfo.pBindings = &postBinding; vkCreateDescriptorSetLayout(ctx.device, &postDslInfo, nullptr, &g_postDescriptorSetLayout);
            VkDescriptorSetAllocateInfo postAllocInfo = allocInfo; postAllocInfo.pSetLayouts = &g_postDescriptorSetLayout;
            vkAllocateDescriptorSets(ctx.device, &postAllocInfo, &g_postDescriptorSet);

            VkDescriptorImageInfo osTexInfo{ g_textureSampler, g_osColorImageView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            VkWriteDescriptorSet postWrite{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, g_postDescriptorSet, 0, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &osTexInfo, nullptr, nullptr };
            vkUpdateDescriptorSets(ctx.device, 1, &postWrite, 0, nullptr);

            // Загрузка шейдеров
            auto vertCode = readFile(std::string(SHADERS_DIR) + "shader.vert.spv");
            auto fragCode = readFile(std::string(SHADERS_DIR) + "shader.frag.spv");
            auto shadowVertCode = readFile(std::string(SHADERS_DIR) + "shadow.vert.spv");
            auto shadowFragCode = readFile(std::string(SHADERS_DIR) + "shadow.frag.spv");
            auto postVertCode = readFile(std::string(SHADERS_DIR) + "post.vert.spv");
            auto postFragCode = readFile(std::string(SHADERS_DIR) + "post.frag.spv");

            VkShaderModule vertMod = createShaderModule(vertCode);
            VkShaderModule fragMod = createShaderModule(fragCode);
            VkShaderModule shadowVertMod = createShaderModule(shadowVertCode);
            VkShaderModule shadowFragMod = createShaderModule(shadowFragCode);
            VkShaderModule postVertMod = createShaderModule(postVertCode);
            VkShaderModule postFragMod = createShaderModule(postFragCode);

            VkPipelineShaderStageCreateInfo stages[2] = {
                { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vertMod, "main", nullptr },
                { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fragMod, "main", nullptr }
            };
            VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
            auto bindingDesc = Vertex::getBindingDescription(); auto attrDesc = Vertex::getAttributeDescriptions();
            vi.vertexBindingDescriptionCount = 1; vi.pVertexBindingDescriptions = &bindingDesc; vi.vertexAttributeDescriptionCount = 4; vi.pVertexAttributeDescriptions = attrDesc.data();
            VkPipelineInputAssemblyStateCreateInfo ia{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO }; ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            VkPipelineViewportStateCreateInfo vp{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO }; vp.viewportCount = 1; vp.scissorCount = 1;
            VkDynamicState dynStates[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR }; VkPipelineDynamicStateCreateInfo dyn{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, 2, dynStates };
            VkPipelineRasterizationStateCreateInfo rast{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
            rast.polygonMode = VK_POLYGON_MODE_FILL; rast.cullMode = VK_CULL_MODE_NONE; rast.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; rast.lineWidth = 1.0f;
            VkPipelineMultisampleStateCreateInfo ms{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO }; ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
            VkPipelineColorBlendAttachmentState cba{}; cba.colorWriteMask = 0xF;
            VkPipelineColorBlendStateCreateInfo cb{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0, VK_FALSE, VK_LOGIC_OP_COPY, 1, &cba };
            VkPipelineDepthStencilStateCreateInfo ds{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO }; ds.depthTestEnable = VK_TRUE; ds.depthWriteEnable = VK_TRUE; ds.depthCompareOp = VK_COMPARE_OP_LESS;

            // Main Pipeline
            VkPipelineLayoutCreateInfo plInfo{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 1, &g_descriptorSetLayout }; vkCreatePipelineLayout(ctx.device, &plInfo, nullptr, &g_pipelineLayout);
            VkFormat osColorFormat = VK_FORMAT_R8G8B8A8_UNORM; VkFormat osDepthFormat = VK_FORMAT_D32_SFLOAT;
            VkPipelineRenderingCreateInfo offscreenFormat{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR }; offscreenFormat.colorAttachmentCount = 1; offscreenFormat.pColorAttachmentFormats = &osColorFormat; offscreenFormat.depthAttachmentFormat = osDepthFormat;
            VkGraphicsPipelineCreateInfo gp{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &offscreenFormat };
            gp.stageCount = 2; gp.pStages = stages; gp.pVertexInputState = &vi; gp.pInputAssemblyState = &ia; gp.pViewportState = &vp; gp.pRasterizationState = &rast; gp.pMultisampleState = &ms; gp.pColorBlendState = &cb; gp.pDepthStencilState = &ds; gp.pDynamicState = &dyn; gp.layout = g_pipelineLayout;
            vkCreateGraphicsPipelines(ctx.device, VK_NULL_HANDLE, 1, &gp, nullptr, &g_pipeline);

            // Shadow Pipeline
            VkPipelineShaderStageCreateInfo shadowStages[2] = {
                { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, shadowVertMod, "main", nullptr },
                { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, shadowFragMod, "main", nullptr }
            };
            VkPipelineLayoutCreateInfo shadowPlInfo = plInfo;
            vkCreatePipelineLayout(ctx.device, &shadowPlInfo, nullptr, &g_shadowPipelineLayout);
            VkPipelineRenderingCreateInfo shadowFormat{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR };
            shadowFormat.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
            VkGraphicsPipelineCreateInfo shadowGp = gp;
            shadowGp.pNext = &shadowFormat; shadowGp.stageCount = 2; shadowGp.pStages = shadowStages; shadowGp.layout = g_shadowPipelineLayout;
            shadowGp.pColorBlendState = &cb; // Нужен пустой, но не nullptr для некоторых драйверов
            vkCreateGraphicsPipelines(ctx.device, VK_NULL_HANDLE, 1, &shadowGp, nullptr, &g_shadowPipeline);

            // Post Pipeline
            VkPipelineShaderStageCreateInfo postStages[2] = {
                { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, postVertMod, "main", nullptr },
                { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, postFragMod, "main", nullptr }
            };
            VkPipelineVertexInputStateCreateInfo postVi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
            VkPipelineLayoutCreateInfo postPlInfo{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 1, &g_postDescriptorSetLayout }; vkCreatePipelineLayout(ctx.device, &postPlInfo, nullptr, &g_postPipelineLayout);
            VkPipelineRenderingCreateInfo postFormat{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR }; postFormat.colorAttachmentCount = 1; postFormat.pColorAttachmentFormats = &ctx.swapchain_format;
            VkGraphicsPipelineCreateInfo postGp = gp;
            postGp.pNext = &postFormat; postGp.pStages = postStages; postGp.pVertexInputState = &postVi; postGp.layout = g_postPipelineLayout; postGp.pDepthStencilState = nullptr;
            vkCreateGraphicsPipelines(ctx.device, VK_NULL_HANDLE, 1, &postGp, nullptr, &g_postPipeline);

            vkDestroyShaderModule(ctx.device, vertMod, nullptr); vkDestroyShaderModule(ctx.device, fragMod, nullptr);
            vkDestroyShaderModule(ctx.device, shadowVertMod, nullptr); vkDestroyShaderModule(ctx.device, shadowFragMod, nullptr);
            vkDestroyShaderModule(ctx.device, postVertMod, nullptr); vkDestroyShaderModule(ctx.device, postFragMod, nullptr);
        }
        catch (const std::exception& e) {
#ifdef _WIN32
            MessageBoxA(nullptr, e.what(), "Error", MB_OK | MB_ICONERROR);
#endif
            return false;
        }
        return true;
    }

    void shutdown() {
        auto& ctx = graphics::internal::context;
        vkDeviceWaitIdle(ctx.device);
        destroyOffscreenImages();
        if (g_shadowPipeline) vkDestroyPipeline(ctx.device, g_shadowPipeline, nullptr);
        if (g_shadowPipelineLayout) vkDestroyPipelineLayout(ctx.device, g_shadowPipelineLayout, nullptr);
        if (g_shadowImageView) vkDestroyImageView(ctx.device, g_shadowImageView, nullptr);
        if (g_shadowImage) vmaDestroyImage(ctx.allocator, g_shadowImage, g_shadowAllocation);
        if (g_shadowSampler) vkDestroySampler(ctx.device, g_shadowSampler, nullptr);
        if (g_postPipeline) vkDestroyPipeline(ctx.device, g_postPipeline, nullptr);
        if (g_postPipelineLayout) vkDestroyPipelineLayout(ctx.device, g_postPipelineLayout, nullptr);
        if (g_pipeline) vkDestroyPipeline(ctx.device, g_pipeline, nullptr);
        if (g_pipelineLayout) vkDestroyPipelineLayout(ctx.device, g_pipelineLayout, nullptr);
        if (g_descriptorPool) vkDestroyDescriptorPool(ctx.device, g_descriptorPool, nullptr);
        if (g_descriptorSetLayout) vkDestroyDescriptorSetLayout(ctx.device, g_descriptorSetLayout, nullptr);
        if (g_postDescriptorSetLayout) vkDestroyDescriptorSetLayout(ctx.device, g_postDescriptorSetLayout, nullptr);
        if (g_textureSampler) vkDestroySampler(ctx.device, g_textureSampler, nullptr);
        if (g_textureImageView) vkDestroyImageView(ctx.device, g_textureImageView, nullptr);
        if (g_textureImage) vmaDestroyImage(ctx.allocator, g_textureImage, g_textureAllocation);
        if (g_modelUboBuffer) vmaDestroyBuffer(ctx.allocator, g_modelUboBuffer, g_modelUboAllocation);
        if (g_sceneUboBuffer) vmaDestroyBuffer(ctx.allocator, g_sceneUboBuffer, g_sceneUboAllocation);
        if (g_octIndexBuffer) vmaDestroyBuffer(ctx.allocator, g_octIndexBuffer, g_octIndexAllocation);
        if (g_octVertexBuffer) vmaDestroyBuffer(ctx.allocator, g_octVertexBuffer, g_octVertexAllocation);
        if (g_worldVertexBuffer) vmaDestroyBuffer(ctx.allocator, g_worldVertexBuffer, g_worldVertexAllocation);
    }

    void update(double time) {
        ImGui::Begin("Lab 4: Shadows & Dust 2");
        ImGui::SliderFloat("Camera FOV", &g_settings.fov, 20.0f, 90.0f);
        ImGui::DragFloat3("Camera Pos", &g_settings.camPos.x, 0.5f);
        ImGui::End();

        float aspect = (float)graphics::internal::context.swapchain_extent.width / (float)graphics::internal::context.swapchain_extent.height;
        glm::vec3 front;
        front.x = cos(glm::radians(g_settings.camYaw)) * cos(glm::radians(g_settings.camPitch));
        front.y = sin(glm::radians(g_settings.camPitch));
        front.z = sin(glm::radians(g_settings.camYaw)) * cos(glm::radians(g_settings.camPitch));

        glm::mat4 view = glm::lookAt(g_settings.camPos, g_settings.camPos + glm::normalize(front), glm::vec3(0, 1, 0));
        glm::mat4 proj = glm::perspective(glm::radians(g_settings.fov), aspect, 0.1f, 200.0f);
        proj[1][1] *= -1.0f;

        glm::vec3 lightDir = glm::normalize(glm::vec3(-0.4f, -1.0f, -0.5f));
        glm::vec3 lightPos = -lightDir * 40.0f;
        glm::mat4 lightView = glm::lookAt(lightPos, glm::vec3(0.0f), glm::vec3(0, 1, 0));
        glm::mat4 lightProj = glm::ortho(-30.0f, 30.0f, -30.0f, 30.0f, 0.1f, 150.0f);
        lightProj[1][1] *= -1.0f;

        SceneUniforms scene{};
        scene.view_projection = proj * view;
        scene.light_view_projection = lightProj * lightView;
        scene.camera_position = glm::vec4(g_settings.camPos, 1.0f);
        scene.dir_light_direction = glm::vec4(lightDir, 1.0f);
        scene.dir_light_color = glm::vec4(1.0f, 0.95f, 0.8f, 1.0f);
        scene.ambient_light = glm::vec4(0.2f, 0.2f, 0.25f, 1.0f);
        memcpy(g_sceneUboMapped, &scene, sizeof(scene));

        ModelUniforms model{};
        model.models[0] = glm::mat4(1.0f);

        glm::mat4 m1 = glm::mat4(1.0f);
        m1 = glm::translate(m1, glm::vec3(12.0f, 8.0f, -2.0f + sin((float)time * 2.0f) * 6.0f));
        m1 = glm::rotate(m1, (float)time, glm::vec3(0, 1, 0));
        m1 = glm::scale(m1, glm::vec3(0.5f));
        model.models[1] = m1;

        glm::mat4 m2 = glm::mat4(1.0f);
        m2 = glm::translate(m2, glm::vec3(sin((float)time * 2.0f) * 4.0f, 5.0f, -10.0f));
        m2 = glm::rotate(m2, (float)time, glm::vec3(0, 1, 0));
        m2 = glm::scale(m2, glm::vec3(0.5f));
        model.models[2] = m2;

        glm::mat4 m3 = glm::mat4(1.0f);
        m3 = glm::translate(m3, glm::vec3(0.0f, 6.0f + sin((float)time * 3.0f) * 2.0f, 0.0f));
        m3 = glm::rotate(m3, (float)time, glm::vec3(0, 1, 0));
        m3 = glm::scale(m3, glm::vec3(0.5f));
        model.models[3] = m3;

        model.albedo = glm::vec4(1.0f);
        model.specular = glm::vec4(1.0f);
        model.shininess = 32.0f;
        memcpy(g_modelUboMapped, &model, sizeof(model));
    }

    void render(const graphics::internal::FrameData& fd) {
        auto& ctx = graphics::internal::context;

        if (ctx.swapchain_extent.width != g_lastExtent.width || ctx.swapchain_extent.height != g_lastExtent.height) {
            vkDeviceWaitIdle(ctx.device);
            destroyOffscreenImages();
            createOffscreenImages();
        }

        VkCommandBuffer cmd = fd.command_buffer;
        VkExtent2D extent = ctx.swapchain_extent;
        vkResetCommandBuffer(cmd, 0);

        VkCommandBufferBeginInfo beginInfo{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
        vkBeginCommandBuffer(cmd, &beginInfo);

        VkDeviceSize offset = 0;

        // ПАСС 0: SHADOW MAP
        VkImageMemoryBarrier shadowBarrier{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        shadowBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; shadowBarrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        shadowBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; shadowBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        shadowBarrier.image = g_shadowImage; shadowBarrier.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
        shadowBarrier.srcAccessMask = 0; shadowBarrier.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, 0, 0, nullptr, 0, nullptr, 1, &shadowBarrier);

        VkRenderingAttachmentInfo shadowAttachment{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        shadowAttachment.imageView = g_shadowImageView; shadowAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        shadowAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; shadowAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        shadowAttachment.clearValue.depthStencil = { 1.0f, 0 };

        VkRenderingInfo shadowRenderInfo{ VK_STRUCTURE_TYPE_RENDERING_INFO };
        shadowRenderInfo.renderArea = { {0, 0}, { SHADOW_MAP_SIZE, SHADOW_MAP_SIZE } };
        shadowRenderInfo.layerCount = 1; shadowRenderInfo.colorAttachmentCount = 0;
        shadowRenderInfo.pDepthAttachment = &shadowAttachment;

        vkCmdBeginRendering(cmd, &shadowRenderInfo);
        VkViewport shadowViewport{ 0, 0, (float)SHADOW_MAP_SIZE, (float)SHADOW_MAP_SIZE, 0, 1 }; vkCmdSetViewport(cmd, 0, 1, &shadowViewport);
        VkRect2D shadowScissor{ {0, 0}, { SHADOW_MAP_SIZE, SHADOW_MAP_SIZE } }; vkCmdSetScissor(cmd, 0, 1, &shadowScissor);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g_shadowPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g_shadowPipelineLayout, 0, 1, &g_descriptorSet, 0, nullptr);

        vkCmdBindVertexBuffers(cmd, 0, 1, &g_worldVertexBuffer, &offset);
        vkCmdDraw(cmd, g_worldVertexCount, 1, 0, 0);

        vkCmdBindVertexBuffers(cmd, 0, 1, &g_octVertexBuffer, &offset);
        vkCmdBindIndexBuffer(cmd, g_octIndexBuffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, g_octIndexCount, 1, 0, 0, 1);
        vkCmdDrawIndexed(cmd, g_octIndexCount, 1, 0, 0, 2);
        vkCmdDrawIndexed(cmd, g_octIndexCount, 1, 0, 0, 3);

        vkCmdEndRendering(cmd);

        shadowBarrier.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        shadowBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        shadowBarrier.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT; shadowBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &shadowBarrier);

        // ПАСС 1: MAIN OFFSCREEN
        VkImageMemoryBarrier barrier1{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        barrier1.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; barrier1.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        barrier1.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; barrier1.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier1.image = g_osColorImage; barrier1.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        barrier1.srcAccessMask = 0; barrier1.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier1);

        VkImageMemoryBarrier barrierDepth = barrier1;
        barrierDepth.image = g_osDepthImage; barrierDepth.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        barrierDepth.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT; barrierDepth.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrierDepth);

        VkRenderingAttachmentInfo colorAttachment{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        colorAttachment.imageView = g_osColorImageView; colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAttachment.clearValue.color = { {0.6f, 0.6f, 0.8f, 1.0f} };

        VkRenderingAttachmentInfo depthAttachment{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        depthAttachment.imageView = g_osDepthImageView; depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depthAttachment.clearValue.depthStencil = { 1.0f, 0 };

        VkRenderingInfo renderInfo{ VK_STRUCTURE_TYPE_RENDERING_INFO };
        renderInfo.renderArea = { {0, 0}, extent };
        renderInfo.layerCount = 1; renderInfo.colorAttachmentCount = 1;
        renderInfo.pColorAttachments = &colorAttachment; renderInfo.pDepthAttachment = &depthAttachment;

        vkCmdBeginRendering(cmd, &renderInfo);

        VkViewport viewport{ 0, 0, (float)extent.width, (float)extent.height, 0, 1 }; vkCmdSetViewport(cmd, 0, 1, &viewport);
        VkRect2D scissor{ {0, 0}, extent }; vkCmdSetScissor(cmd, 0, 1, &scissor);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g_pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g_pipelineLayout, 0, 1, &g_descriptorSet, 0, nullptr);

        vkCmdBindVertexBuffers(cmd, 0, 1, &g_worldVertexBuffer, &offset);
        vkCmdDraw(cmd, g_worldVertexCount, 1, 0, 0);

        vkCmdBindVertexBuffers(cmd, 0, 1, &g_octVertexBuffer, &offset);
        vkCmdBindIndexBuffer(cmd, g_octIndexBuffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, g_octIndexCount, 1, 0, 0, 1);
        vkCmdDrawIndexed(cmd, g_octIndexCount, 1, 0, 0, 2);
        vkCmdDrawIndexed(cmd, g_octIndexCount, 1, 0, 0, 3);

        vkCmdEndRendering(cmd);

        // ПАСС 2: ПОСТ-ОБРАБОТКА
        VkImageMemoryBarrier barrierRead = barrier1;
        barrierRead.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; barrierRead.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrierRead.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; barrierRead.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrierRead);

        VkImageMemoryBarrier barrierSwapchain = barrier1;
        barrierSwapchain.image = fd.swapchain_image;
        barrierSwapchain.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrierSwapchain);

        VkRenderingAttachmentInfo swapchainAttachment = colorAttachment;
        swapchainAttachment.imageView = fd.swapchain_image_view;

        VkRenderingInfo postRenderInfo = renderInfo;
        postRenderInfo.pColorAttachments = &swapchainAttachment; postRenderInfo.pDepthAttachment = nullptr;

        vkCmdBeginRendering(cmd, &postRenderInfo);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g_postPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g_postPipelineLayout, 0, 1, &g_postDescriptorSet, 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);

        vkEndCommandBuffer(cmd);
    }

} // namespace application