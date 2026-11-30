#include "application.hpp"

#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <cstdio>
#include <iostream>

#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#endif

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <imgui.h>

namespace application {

    namespace {

        VkBuffer        g_vertexBuffer = VK_NULL_HANDLE;
        VmaAllocation   g_vertexAllocation = VK_NULL_HANDLE;

        VkBuffer        g_indexBuffer = VK_NULL_HANDLE;
        VmaAllocation   g_indexAllocation = VK_NULL_HANDLE;
        uint32_t        g_indexCount = 0;

        VkBuffer        g_sceneUboBuffer = VK_NULL_HANDLE;
        VmaAllocation   g_sceneUboAllocation = VK_NULL_HANDLE;
        void* g_sceneUboMapped = nullptr;

        VkBuffer        g_modelUboBuffer = VK_NULL_HANDLE;
        VmaAllocation   g_modelUboAllocation = VK_NULL_HANDLE;
        void* g_modelUboMapped = nullptr;

        // ---- Текстура ----
        VkImage         g_textureImage = VK_NULL_HANDLE;
        VmaAllocation   g_textureAllocation = VK_NULL_HANDLE;
        VkImageView     g_textureImageView = VK_NULL_HANDLE;
        VkSampler       g_textureSampler = VK_NULL_HANDLE;

        VkDescriptorSetLayout g_descriptorSetLayout = VK_NULL_HANDLE;
        VkDescriptorPool      g_descriptorPool = VK_NULL_HANDLE;
        VkDescriptorSet       g_descriptorSet = VK_NULL_HANDLE;

        VkPipelineLayout g_pipelineLayout = VK_NULL_HANDLE;
        VkPipeline       g_pipeline = VK_NULL_HANDLE;

        struct Settings {
            // Камера
            glm::vec3 camPos = { 0.0f, 0.0f, 5.0f };
            float camYaw = 0.0f;
            float camPitch = 0.0f;
            float fov = 45.0f;

            // Свет
            glm::vec3 lightDir = { -1.0f, -1.0f, -1.0f };
            glm::vec3 lightColor = { 1.0f, 1.0f, 1.0f };
            float lightIntensity = 1.0f;
            glm::vec3 ambientLight = { 0.2f, 0.2f, 0.2f };

            // Материал — БЕЛЫЙ, чтобы не тонировать текстуру
            glm::vec3 albedo = { 1.0f, 1.0f, 1.0f };
            glm::vec3 specular = { 1.0f, 1.0f, 1.0f };
            float shininess = 32.0f;
        };

        Settings g_settings;

        // ---------------- Геометрия ----------------

        std::vector<Vertex> makeOctahedronVertices() {
            glm::vec3 top = { 0.0f,  1.0f,  0.0f };
            glm::vec3 bottom = { 0.0f, -1.0f,  0.0f };
            glm::vec3 right = { 1.0f,  0.0f,  0.0f };
            glm::vec3 left = { -1.0f,  0.0f,  0.0f };
            glm::vec3 front = { 0.0f,  0.0f,  1.0f };
            glm::vec3 back = { 0.0f,  0.0f, -1.0f };

            std::vector<Vertex> verts;
            verts.reserve(24);

            // НАСТРОЙКА СДВИГА ДЛЯ ВЕРХНЕЙ ПИРАМИДЫ (сдвигаем вниз)
            float shiftTop = -0.2f;

            // НАСТРОЙКА СДВИГА ДЛЯ НИЖНЕЙ ПИРАМИДЫ (сдвигаем наверх)
            float shiftBottom = 0.2f;

            // Верхние грани (используем shiftTop)
            auto addFaceTop = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c) {
                glm::vec3 normal = glm::normalize(glm::cross(b - a, c - a));
                verts.push_back({ a, normal, glm::vec2(0.5f, 0.0f + shiftTop) });
                verts.push_back({ b, normal, glm::vec2(0.0f, 1.0f + shiftTop) });
                verts.push_back({ c, normal, glm::vec2(1.0f, 1.0f + shiftTop) });
                };

            // Нижние грани (используем shiftBottom)
            auto addFaceBottom = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c) {
                glm::vec3 normal = glm::normalize(glm::cross(b - a, c - a));
                verts.push_back({ a, normal, glm::vec2(0.5f, 1.0f + shiftBottom) });
                verts.push_back({ b, normal, glm::vec2(0.0f, 0.0f + shiftBottom) });
                verts.push_back({ c, normal, glm::vec2(1.0f, 0.0f + shiftBottom) });
                };

            // Верхняя пирамида
            addFaceTop(top, front, right);
            addFaceTop(top, right, back);
            addFaceTop(top, back, left);
            addFaceTop(top, left, front);

            // Нижняя пирамида
            addFaceBottom(bottom, right, front);
            addFaceBottom(bottom, back, right);
            addFaceBottom(bottom, left, back);
            addFaceBottom(bottom, front, left);

            return verts;
        }

        std::vector<uint32_t> makeOctahedronIndices() {
            std::vector<uint32_t> indices(36);
            for (uint32_t i = 0; i < 36; ++i) indices[i] = i;
            return indices;
        }

        // ---------------- Хелперы ----------------

        std::vector<char> readFile(const std::string& path) {
            std::ifstream f(path, std::ios::ate | std::ios::binary);
            if (!f.is_open()) throw std::runtime_error("Не могу открыть файл: " + path);
            size_t size = static_cast<size_t>(f.tellg());
            std::vector<char> buf(size);
            f.seekg(0);
            f.read(buf.data(), static_cast<std::streamsize>(size));
            return buf;
        }

        VkShaderModule createShaderModule(const std::vector<char>& code) {
            VkShaderModuleCreateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
            info.codeSize = code.size();
            info.pCode = reinterpret_cast<const uint32_t*>(code.data());
            VkShaderModule module = VK_NULL_HANDLE;
            vkCreateShaderModule(graphics::internal::context.device, &info, nullptr, &module);
            return module;
        }

        void createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
            VkBuffer& outBuffer, VmaAllocation& outAlloc,
            VmaMemoryUsage memUsage, VmaAllocationCreateFlags flags = 0)
        {
            VkBufferCreateInfo bi{};
            bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
            bi.size = size;
            bi.usage = usage;
            bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

            VmaAllocationCreateInfo ai{};
            ai.usage = memUsage;
            ai.flags = flags;

            vmaCreateBuffer(graphics::internal::context.allocator, &bi, &ai, &outBuffer, &outAlloc, nullptr);
        }

        // ---------------- Текстура ----------------

        struct OneTimeCmd {
            VkCommandPool pool = VK_NULL_HANDLE;
            VkCommandBuffer cmd = VK_NULL_HANDLE;
        };

        OneTimeCmd beginSingleTimeCommands() {
            auto& ctx = graphics::internal::context;
            OneTimeCmd result{};

            VkCommandPoolCreateInfo poolInfo{};
            poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
            poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
            poolInfo.queueFamilyIndex = ctx.graphics_queue_index;
            vkCreateCommandPool(ctx.device, &poolInfo, nullptr, &result.pool);

            VkCommandBufferAllocateInfo allocInfo{};
            allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
            allocInfo.commandPool = result.pool;
            allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            allocInfo.commandBufferCount = 1;
            vkAllocateCommandBuffers(ctx.device, &allocInfo, &result.cmd);

            VkCommandBufferBeginInfo beginInfo{};
            beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            vkBeginCommandBuffer(result.cmd, &beginInfo);

            return result;
        }

        void endSingleTimeCommands(OneTimeCmd& otc) {
            auto& ctx = graphics::internal::context;
            vkEndCommandBuffer(otc.cmd);

            VkSubmitInfo submitInfo{};
            submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
            submitInfo.commandBufferCount = 1;
            submitInfo.pCommandBuffers = &otc.cmd;
            vkQueueSubmit(ctx.graphics_queue, 1, &submitInfo, VK_NULL_HANDLE);
            vkQueueWaitIdle(ctx.graphics_queue);

            vkDestroyCommandPool(ctx.device, otc.pool, nullptr);
        }

        void transitionImageLayout(VkImage image, VkFormat /*format*/,
            VkImageLayout oldLayout, VkImageLayout newLayout)
        {
            OneTimeCmd otc = beginSingleTimeCommands();

            VkImageMemoryBarrier barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barrier.oldLayout = oldLayout;
            barrier.newLayout = newLayout;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = image;
            barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            barrier.subresourceRange.baseMipLevel = 0;
            barrier.subresourceRange.levelCount = 1;
            barrier.subresourceRange.baseArrayLayer = 0;
            barrier.subresourceRange.layerCount = 1;

            VkPipelineStageFlags srcStage;
            VkPipelineStageFlags dstStage;

            if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED &&
                newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)
            {
                barrier.srcAccessMask = 0;
                barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
                dstStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
            }
            else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
                newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
            {
                barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
                srcStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
                dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
            }
            else {
                vkDestroyCommandPool(graphics::internal::context.device, otc.pool, nullptr);
                throw std::runtime_error("Unsupported layout transition");
            }

            vkCmdPipelineBarrier(otc.cmd, srcStage, dstStage, 0,
                0, nullptr, 0, nullptr, 1, &barrier);

            endSingleTimeCommands(otc);
        }

        void copyBufferToImage(VkBuffer buffer, VkImage image,
            uint32_t width, uint32_t height)
        {
            OneTimeCmd otc = beginSingleTimeCommands();

            VkBufferImageCopy region{};
            region.bufferOffset = 0;
            region.bufferRowLength = 0;
            region.bufferImageHeight = 0;
            region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            region.imageSubresource.mipLevel = 0;
            region.imageSubresource.baseArrayLayer = 0;
            region.imageSubresource.layerCount = 1;
            region.imageOffset = { 0, 0, 0 };
            region.imageExtent = { width, height, 1 };

            vkCmdCopyBufferToImage(otc.cmd, buffer, image,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

            endSingleTimeCommands(otc);
        }

        void createTextureImage() {
            auto& ctx = graphics::internal::context;

            int texWidth, texHeight, texChannels;
            std::string path = std::string(ASSETS_DIR) + "texture.jpg";
            stbi_uc* pixels = stbi_load(path.c_str(), &texWidth, &texHeight, &texChannels, STBI_rgb_alpha);

            if (!pixels) {
                std::string err = "Не удалось загрузить текстуру: " + path + "\n" + stbi_failure_reason();
#ifdef _WIN32
                MessageBoxA(nullptr, err.c_str(), "Ошибка текстуры", MB_OK | MB_ICONERROR);
#endif
                throw std::runtime_error(err);
            }

            VkDeviceSize imageSize = static_cast<VkDeviceSize>(texWidth) * texHeight * 4;

            // Staging buffer
            VkBuffer stagingBuffer;
            VmaAllocation stagingAllocation;
            createBuffer(imageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                stagingBuffer, stagingAllocation, VMA_MEMORY_USAGE_AUTO,
                VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT);

            void* data = nullptr;
            vmaMapMemory(ctx.allocator, stagingAllocation, &data);
            std::memcpy(data, pixels, static_cast<size_t>(imageSize));
            vmaUnmapMemory(ctx.allocator, stagingAllocation);
            stbi_image_free(pixels);

            // Создаём VkImage
            VkImageCreateInfo imageInfo{};
            imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
            imageInfo.imageType = VK_IMAGE_TYPE_2D;
            imageInfo.extent.width = static_cast<uint32_t>(texWidth);
            imageInfo.extent.height = static_cast<uint32_t>(texHeight);
            imageInfo.extent.depth = 1;
            imageInfo.mipLevels = 1;
            imageInfo.arrayLayers = 1;
            imageInfo.format = VK_FORMAT_R8G8B8A8_SRGB;
            imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
            imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
            imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

            VmaAllocationCreateInfo allocInfo{};
            allocInfo.usage = VMA_MEMORY_USAGE_AUTO;
            allocInfo.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

            if (vmaCreateImage(ctx.allocator, &imageInfo, &allocInfo,
                &g_textureImage, &g_textureAllocation, nullptr) != VK_SUCCESS) {
                vmaDestroyBuffer(ctx.allocator, stagingBuffer, stagingAllocation);
                throw std::runtime_error("Не удалось создать VkImage для текстуры");
            }

            transitionImageLayout(g_textureImage, VK_FORMAT_R8G8B8A8_SRGB,
                VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

            copyBufferToImage(stagingBuffer, g_textureImage,
                static_cast<uint32_t>(texWidth),
                static_cast<uint32_t>(texHeight));

            transitionImageLayout(g_textureImage, VK_FORMAT_R8G8B8A8_SRGB,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

            vmaDestroyBuffer(ctx.allocator, stagingBuffer, stagingAllocation);
        }

        void createTextureImageView() {
            auto& ctx = graphics::internal::context;
            VkImageViewCreateInfo viewInfo{};
            viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            viewInfo.image = g_textureImage;
            viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            viewInfo.format = VK_FORMAT_R8G8B8A8_SRGB;
            viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            viewInfo.subresourceRange.baseMipLevel = 0;
            viewInfo.subresourceRange.levelCount = 1;
            viewInfo.subresourceRange.baseArrayLayer = 0;
            viewInfo.subresourceRange.layerCount = 1;

            if (vkCreateImageView(ctx.device, &viewInfo, nullptr, &g_textureImageView) != VK_SUCCESS) {
                throw std::runtime_error("Не удалось создать VkImageView для текстуры");
            }
        }

        void createTextureSampler() {
            auto& ctx = graphics::internal::context;
            VkSamplerCreateInfo samplerInfo{};
            samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
            samplerInfo.magFilter = VK_FILTER_LINEAR;   // Билинейная (лекция, стр. 18)
            samplerInfo.minFilter = VK_FILTER_LINEAR;   // Билинейная
            samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            samplerInfo.anisotropyEnable = VK_FALSE;
            samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
            samplerInfo.unnormalizedCoordinates = VK_FALSE;
            samplerInfo.compareEnable = VK_FALSE;
            samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
            samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
            samplerInfo.mipLodBias = 0.0f;
            samplerInfo.minLod = 0.0f;
            samplerInfo.maxLod = 0.0f;

            if (vkCreateSampler(ctx.device, &samplerInfo, nullptr, &g_textureSampler) != VK_SUCCESS) {
                throw std::runtime_error("Не удалось создать VkSampler");
            }
        }

    } // namespace

    // ============================================================
    //  INITIALIZE
    // ============================================================
    bool initialize() {
        auto& ctx = graphics::internal::context;

        try {
            // ---- Текстура (сначала! нужна для дескрипторов) ----
            createTextureImage();
            createTextureImageView();
            createTextureSampler();

            // ---- Геометрия ----
            auto vertices = makeOctahedronVertices();
            auto indices = makeOctahedronIndices();
            g_indexCount = static_cast<uint32_t>(indices.size());

            createBuffer(sizeof(Vertex) * vertices.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                g_vertexBuffer, g_vertexAllocation, VMA_MEMORY_USAGE_AUTO,
                VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
            void* vbMapped = nullptr;
            vmaMapMemory(ctx.allocator, g_vertexAllocation, &vbMapped);
            std::memcpy(vbMapped, vertices.data(), sizeof(Vertex) * vertices.size());
            vmaUnmapMemory(ctx.allocator, g_vertexAllocation);

            createBuffer(sizeof(uint32_t) * indices.size(), VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                g_indexBuffer, g_indexAllocation, VMA_MEMORY_USAGE_AUTO,
                VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
            void* ibMapped = nullptr;
            vmaMapMemory(ctx.allocator, g_indexAllocation, &ibMapped);
            std::memcpy(ibMapped, indices.data(), sizeof(uint32_t) * indices.size());
            vmaUnmapMemory(ctx.allocator, g_indexAllocation);

            // ---- Scene UBO (binding 0) ----
            createBuffer(sizeof(SceneUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                g_sceneUboBuffer, g_sceneUboAllocation, VMA_MEMORY_USAGE_AUTO,
                VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
            VmaAllocationInfo sceneInfo{};
            vmaGetAllocationInfo(ctx.allocator, g_sceneUboAllocation, &sceneInfo);
            g_sceneUboMapped = sceneInfo.pMappedData;

            // ---- Model UBO (binding 1) ----
            createBuffer(sizeof(ModelUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                g_modelUboBuffer, g_modelUboAllocation, VMA_MEMORY_USAGE_AUTO,
                VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
            VmaAllocationInfo modelInfo{};
            vmaGetAllocationInfo(ctx.allocator, g_modelUboAllocation, &modelInfo);
            g_modelUboMapped = modelInfo.pMappedData;

            // ---- Descriptor Set Layout (3 биндинга) ----
            VkDescriptorSetLayoutBinding bindings[3]{};

            bindings[0].binding = 0;
            bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            bindings[0].descriptorCount = 1;
            bindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

            bindings[1].binding = 1;
            bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            bindings[1].descriptorCount = 1;
            bindings[1].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

            bindings[2].binding = 2;
            bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            bindings[2].descriptorCount = 1;
            bindings[2].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

            VkDescriptorSetLayoutCreateInfo dslInfo{};
            dslInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
            dslInfo.bindingCount = 3;
            dslInfo.pBindings = bindings;
            vkCreateDescriptorSetLayout(ctx.device, &dslInfo, nullptr, &g_descriptorSetLayout);

            // ---- Descriptor Pool ----
            VkDescriptorPoolSize poolSizes[2]{};
            poolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            poolSizes[0].descriptorCount = 2;
            poolSizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            poolSizes[1].descriptorCount = 1;

            VkDescriptorPoolCreateInfo poolInfo{};
            poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
            poolInfo.poolSizeCount = 2;
            poolInfo.pPoolSizes = poolSizes;
            poolInfo.maxSets = 1;
            vkCreateDescriptorPool(ctx.device, &poolInfo, nullptr, &g_descriptorPool);

            // ---- Allocate ----
            VkDescriptorSetAllocateInfo allocInfo{};
            allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            allocInfo.descriptorPool = g_descriptorPool;
            allocInfo.descriptorSetCount = 1;
            allocInfo.pSetLayouts = &g_descriptorSetLayout;
            vkAllocateDescriptorSets(ctx.device, &allocInfo, &g_descriptorSet);

            // ---- Update descriptor set (3 writes) ----
            VkDescriptorBufferInfo sceneBufInfo{ g_sceneUboBuffer, 0, sizeof(SceneUniforms) };
            VkDescriptorBufferInfo modelBufInfo{ g_modelUboBuffer, 0, sizeof(ModelUniforms) };
            VkDescriptorImageInfo  texInfo{};
            texInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            texInfo.imageView = g_textureImageView;
            texInfo.sampler = g_textureSampler;

            VkWriteDescriptorSet writes[3]{};

            writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[0].dstSet = g_descriptorSet;
            writes[0].dstBinding = 0;
            writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            writes[0].descriptorCount = 1;
            writes[0].pBufferInfo = &sceneBufInfo;

            writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[1].dstSet = g_descriptorSet;
            writes[1].dstBinding = 1;
            writes[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            writes[1].descriptorCount = 1;
            writes[1].pBufferInfo = &modelBufInfo;

            writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[2].dstSet = g_descriptorSet;
            writes[2].dstBinding = 2;
            writes[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[2].descriptorCount = 1;
            writes[2].pImageInfo = &texInfo;

            vkUpdateDescriptorSets(ctx.device, 3, writes, 0, nullptr);

            // ---- Shaders ----
            auto vertCode = readFile(std::string(SHADERS_DIR) + "shader.vert.spv");
            auto fragCode = readFile(std::string(SHADERS_DIR) + "shader.frag.spv");
            VkShaderModule vertModule = createShaderModule(vertCode);
            VkShaderModule fragModule = createShaderModule(fragCode);

            VkPipelineShaderStageCreateInfo stages[2]{};
            stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
            stages[0].module = vertModule;
            stages[0].pName = "main";
            stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
            stages[1].module = fragModule;
            stages[1].pName = "main";

            auto bindingDesc = Vertex::getBindingDescription();
            auto attrDescs = Vertex::getAttributeDescriptions();

            VkPipelineVertexInputStateCreateInfo vi{};
            vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
            vi.vertexBindingDescriptionCount = 1;
            vi.pVertexBindingDescriptions = &bindingDesc;
            vi.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrDescs.size());
            vi.pVertexAttributeDescriptions = attrDescs.data();

            VkPipelineInputAssemblyStateCreateInfo ia{};
            ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
            ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

            VkPipelineViewportStateCreateInfo vp{};
            vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
            vp.viewportCount = 1;
            vp.scissorCount = 1;

            VkDynamicState dynStates[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
            VkPipelineDynamicStateCreateInfo dyn{};
            dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
            dyn.dynamicStateCount = 2;
            dyn.pDynamicStates = dynStates;

            VkPipelineRasterizationStateCreateInfo rast{};
            rast.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
            rast.polygonMode = VK_POLYGON_MODE_FILL;
            rast.cullMode = VK_CULL_MODE_BACK_BIT;
            rast.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
            rast.lineWidth = 1.0f;

            VkPipelineMultisampleStateCreateInfo ms{};
            ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
            ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

            VkPipelineColorBlendAttachmentState cba{};
            cba.colorWriteMask = 0xF;
            cba.blendEnable = VK_FALSE;

            VkPipelineColorBlendStateCreateInfo cb{};
            cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
            cb.attachmentCount = 1;
            cb.pAttachments = &cba;

            VkPipelineDepthStencilStateCreateInfo ds{};
            ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
            ds.depthTestEnable = VK_TRUE;
            ds.depthWriteEnable = VK_TRUE;
            ds.depthCompareOp = VK_COMPARE_OP_LESS;
            ds.depthBoundsTestEnable = VK_FALSE;
            ds.stencilTestEnable = VK_FALSE;

            VkPipelineLayoutCreateInfo plInfo{};
            plInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
            plInfo.setLayoutCount = 1;
            plInfo.pSetLayouts = &g_descriptorSetLayout;
            vkCreatePipelineLayout(ctx.device, &plInfo, nullptr, &g_pipelineLayout);

            VkGraphicsPipelineCreateInfo gp{};
            gp.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
            gp.stageCount = 2;
            gp.pStages = stages;
            gp.pVertexInputState = &vi;
            gp.pInputAssemblyState = &ia;
            gp.pViewportState = &vp;
            gp.pRasterizationState = &rast;
            gp.pMultisampleState = &ms;
            gp.pColorBlendState = &cb;
            gp.pDepthStencilState = &ds;
            gp.pDynamicState = &dyn;
            gp.layout = g_pipelineLayout;
            gp.renderPass = ctx.render_pass;
            gp.subpass = 0;
            vkCreateGraphicsPipelines(ctx.device, VK_NULL_HANDLE, 1, &gp, nullptr, &g_pipeline);

            vkDestroyShaderModule(ctx.device, vertModule, nullptr);
            vkDestroyShaderModule(ctx.device, fragModule, nullptr);
        }
        catch (const std::exception& e) {
#ifdef _WIN32
            MessageBoxA(nullptr, e.what(), "Error", MB_OK | MB_ICONERROR);
#endif
            return false;
        }
        return true;
    }

    // ============================================================
    //  SHUTDOWN
    // ============================================================
    void shutdown() {
        auto& ctx = graphics::internal::context;
        vkDeviceWaitIdle(ctx.device);

        if (g_pipeline)          vkDestroyPipeline(ctx.device, g_pipeline, nullptr);
        if (g_pipelineLayout)    vkDestroyPipelineLayout(ctx.device, g_pipelineLayout, nullptr);
        if (g_descriptorPool)    vkDestroyDescriptorPool(ctx.device, g_descriptorPool, nullptr);
        if (g_descriptorSetLayout) vkDestroyDescriptorSetLayout(ctx.device, g_descriptorSetLayout, nullptr);

        // Текстура
        if (g_textureSampler)    vkDestroySampler(ctx.device, g_textureSampler, nullptr);
        if (g_textureImageView)  vkDestroyImageView(ctx.device, g_textureImageView, nullptr);
        if (g_textureImage)      vmaDestroyImage(ctx.allocator, g_textureImage, g_textureAllocation);

        if (g_modelUboBuffer) vmaDestroyBuffer(ctx.allocator, g_modelUboBuffer, g_modelUboAllocation);
        if (g_sceneUboBuffer) vmaDestroyBuffer(ctx.allocator, g_sceneUboBuffer, g_sceneUboAllocation);
        if (g_indexBuffer)    vmaDestroyBuffer(ctx.allocator, g_indexBuffer, g_indexAllocation);
        if (g_vertexBuffer)   vmaDestroyBuffer(ctx.allocator, g_vertexBuffer, g_vertexAllocation);
    }

    // ============================================================
    //  UPDATE
    // ============================================================
    void update(double time) {
        ImGui::Begin("Lab 3: Textures & Sampling");

        if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::DragFloat3("Position", &g_settings.camPos.x, 0.1f);
            ImGui::SliderFloat("Yaw", &g_settings.camYaw, -180.0f, 180.0f);
            ImGui::SliderFloat("Pitch", &g_settings.camPitch, -89.0f, 89.0f);
            ImGui::SliderFloat("FOV", &g_settings.fov, 20.0f, 90.0f);
        }

        if (ImGui::CollapsingHeader("Directional Light", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::DragFloat3("Direction", &g_settings.lightDir.x, 0.05f, -1.0f, 1.0f);
            ImGui::ColorEdit3("Light Color", &g_settings.lightColor.x);
            ImGui::SliderFloat("Intensity", &g_settings.lightIntensity, 0.0f, 3.0f);
            ImGui::ColorEdit3("Ambient Light", &g_settings.ambientLight.x);
        }

        if (ImGui::CollapsingHeader("Material", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::ColorEdit3("Albedo (tint)", &g_settings.albedo.x);
            ImGui::ColorEdit3("Specular", &g_settings.specular.x);
            ImGui::SliderFloat("Shininess", &g_settings.shininess, 1.0f, 256.0f);
        }

        ImGui::End();

        float aspect = static_cast<float>(graphics::internal::context.swapchain_extent.width) /
            static_cast<float>(graphics::internal::context.swapchain_extent.height);

        glm::vec3 front;
        front.x = cos(glm::radians(g_settings.camYaw)) * cos(glm::radians(g_settings.camPitch));
        front.y = sin(glm::radians(g_settings.camPitch));
        front.z = sin(glm::radians(g_settings.camYaw)) * cos(glm::radians(g_settings.camPitch));
        front = glm::normalize(front);

        glm::mat4 view = glm::lookAt(g_settings.camPos, g_settings.camPos + front, glm::vec3(0, 1, 0));
        glm::mat4 proj = glm::perspective(glm::radians(g_settings.fov), aspect, 0.1f, 100.0f);
        proj[1][1] *= -1.0f;

        glm::mat4 model = glm::mat4(1.0f);
        model = glm::rotate(model, static_cast<float>(time), glm::vec3(0, 1, 0));

        SceneUniforms sceneUbo{};
        sceneUbo.view_projection = proj * view;
        sceneUbo.camera_position = glm::vec4(g_settings.camPos, 1.0f);
        sceneUbo.dir_light_direction = glm::vec4(g_settings.lightDir, g_settings.lightIntensity);
        sceneUbo.dir_light_color = glm::vec4(g_settings.lightColor, 1.0f);
        sceneUbo.ambient_light = glm::vec4(g_settings.ambientLight, 1.0f);
        std::memcpy(g_sceneUboMapped, &sceneUbo, sizeof(sceneUbo));

        ModelUniforms modelUbo{};
        modelUbo.model = model;
        modelUbo.albedo = glm::vec4(g_settings.albedo, 1.0f);
        modelUbo.specular = glm::vec4(g_settings.specular, 1.0f);
        modelUbo.shininess = g_settings.shininess;
        std::memcpy(g_modelUboMapped, &modelUbo, sizeof(modelUbo));
    }

    // ============================================================
    //  RENDER
    // ============================================================
    void render(const graphics::internal::FrameData& fd) {
        VkCommandBuffer cmd = fd.command_buffer;
        VkExtent2D extent = graphics::internal::context.swapchain_extent;

        vkResetCommandBuffer(cmd, 0);

        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &beginInfo);

        VkClearValue clearValues[2]{};
        clearValues[0].color = { {0.05f, 0.05f, 0.08f, 1.0f} };
        clearValues[1].depthStencil = { 1.0f, 0 };

        VkRenderPassBeginInfo rp{};
        rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rp.renderPass = graphics::internal::context.render_pass;
        rp.framebuffer = fd.framebuffer;
        rp.renderArea.offset = { 0, 0 };
        rp.renderArea.extent = extent;
        rp.clearValueCount = 2;
        rp.pClearValues = clearValues;
        vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);

        VkViewport viewport{};
        viewport.width = (float)extent.width;
        viewport.height = (float)extent.height;
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(cmd, 0, 1, &viewport);

        VkRect2D scissor{};
        scissor.extent = extent;
        vkCmdSetScissor(cmd, 0, 1, &scissor);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g_pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g_pipelineLayout,
            0, 1, &g_descriptorSet, 0, nullptr);

        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &g_vertexBuffer, &offset);
        vkCmdBindIndexBuffer(cmd, g_indexBuffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, g_indexCount, 1, 0, 0, 0);

        vkCmdEndRenderPass(cmd);
        vkEndCommandBuffer(cmd);
    }

} // namespace application