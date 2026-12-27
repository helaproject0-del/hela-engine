#include "VulkanDevice.h"
#include "VulkanShaders.h"
#include "VulkanVma.h"
#include "../../Renderer/Model.h"
#include "../../Renderer/Texture.h"
#include "../../Renderer/MeshOptimizer.h"
#include "../../Renderer/LightProbeVolume.h"

#include <iostream>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <array>
#include <unordered_map>

namespace Hela::RHI::Vulkan {

static uint32_t FindMemoryTypeLocal(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProps{};
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProps);
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        if ((typeFilter & (1u << i)) && (memProps.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    return 0;
}

bool VulkanDevice::CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties,
                                VkBuffer& outBuffer, VkDeviceMemory& outMemory, void** outVmaAlloc,
                                bool mapPersistent, void** outMapped) {
    if (!m_Device || size == 0) return false;
    outBuffer = VK_NULL_HANDLE;
    outMemory = VK_NULL_HANDLE;
    if (outVmaAlloc) *outVmaAlloc = nullptr;
    if (outMapped) *outMapped = nullptr;

    if (m_VmaAllocator && outVmaAlloc) {
        VulkanVmaBufferResult vmaRes{};
        if (VmaAllocBuffer(m_VmaAllocator, size, usage, properties, mapPersistent, vmaRes)) {
            outBuffer = vmaRes.Buffer;
            *outVmaAlloc = vmaRes.Allocation;
            if (outMapped) *outMapped = vmaRes.MappedData;
            return true;
        }
    }

    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateBuffer(m_Device, &bufferInfo, nullptr, &outBuffer) != VK_SUCCESS) {
        return false;
    }

    VkMemoryRequirements memReq{};
    vkGetBufferMemoryRequirements(m_Device, outBuffer, &memReq);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReq.size;
    allocInfo.memoryTypeIndex = FindMemoryTypeLocal(m_PhysicalDevice, memReq.memoryTypeBits, properties);

    if (vkAllocateMemory(m_Device, &allocInfo, nullptr, &outMemory) != VK_SUCCESS) {
        vkDestroyBuffer(m_Device, outBuffer, nullptr);
        outBuffer = VK_NULL_HANDLE;
        return false;
    }

    vkBindBufferMemory(m_Device, outBuffer, outMemory, 0);
    if (mapPersistent && outMapped) {
        vkMapMemory(m_Device, outMemory, 0, size, 0, outMapped);
    }
    return true;
}

bool VulkanDevice::UploadStaticBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage,
                                      VkBuffer& outBuffer, VkDeviceMemory& outMemory, void** outVmaAlloc) {
    if (!m_Device || !m_CommandPool || !m_GraphicsQueue || !data || size == 0) return false;

    VkBuffer stagingBuf = VK_NULL_HANDLE;
    VkDeviceMemory stagingMem = VK_NULL_HANDLE;
    void* stagingAlloc = nullptr;
    void* stagingMapped = nullptr;
    if (!CreateBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      stagingBuf, stagingMem, &stagingAlloc, true, &stagingMapped)) {
        return false;
    }

    if (stagingMapped) {
        std::memcpy(stagingMapped, data, static_cast<size_t>(size));
    } else if (stagingAlloc) {
        void* mapped = nullptr;
        if (VmaMapAllocation(m_VmaAllocator, stagingAlloc, &mapped) && mapped) {
            std::memcpy(mapped, data, static_cast<size_t>(size));
            VmaUnmapAllocation(m_VmaAllocator, stagingAlloc);
        }
    } else if (stagingMem) {
        void* mapped = nullptr;
        if (vkMapMemory(m_Device, stagingMem, 0, size, 0, &mapped) == VK_SUCCESS && mapped) {
            std::memcpy(mapped, data, static_cast<size_t>(size));
            vkUnmapMemory(m_Device, stagingMem);
        }
    }

    auto freeStaging = [&]() {
        if (stagingAlloc) {
            VmaFreeBuffer(m_VmaAllocator, stagingBuf, stagingAlloc);
        } else {
            if (stagingBuf) vkDestroyBuffer(m_Device, stagingBuf, nullptr);
            if (stagingMem) vkFreeMemory(m_Device, stagingMem, nullptr);
        }
    };

    if (!CreateBuffer(size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, outBuffer, outMemory, outVmaAlloc)) {
        freeStaging();
        return false;
    }

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandPool = m_CommandPool;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(m_Device, &allocInfo, &cmd);

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &beginInfo);

    VkBufferCopy copyRegion{};
    copyRegion.size = size;
    vkCmdCopyBuffer(cmd, stagingBuf, outBuffer, 1, &copyRegion);
    vkEndCommandBuffer(cmd);

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;
    vkQueueSubmit(m_GraphicsQueue, 1, &submitInfo, VK_NULL_HANDLE);
    vkQueueWaitIdle(m_GraphicsQueue);

    vkFreeCommandBuffers(m_Device, m_CommandPool, 1, &cmd);
    freeStaging();
    return true;
}

void VulkanDevice::DestroyMesh(VulkanGpuMesh& mesh) {
    if (!m_Device) return;
    auto freeBuf = [&](VkBuffer& buf, VkDeviceMemory& mem, void*& alloc) {
        if (alloc) {
            VmaFreeBuffer(m_VmaAllocator, buf, alloc);
            buf = VK_NULL_HANDLE;
            mem = VK_NULL_HANDLE;
            alloc = nullptr;
        } else {
            if (buf) { vkDestroyBuffer(m_Device, buf, nullptr); buf = VK_NULL_HANDLE; }
            if (mem) { vkFreeMemory(m_Device, mem, nullptr); mem = VK_NULL_HANDLE; }
        }
    };
    for (size_t l = 1; l < mesh.LodIndexBuffers.size(); ++l) {
        freeBuf(mesh.LodIndexBuffers[l], mesh.LodIndexMemories[l], mesh.LodIndexVmaAllocs[l]);
    }
    freeBuf(mesh.IndexBuffer, mesh.IndexMemory, mesh.IndexVmaAlloc);
    freeBuf(mesh.MeshletIndexBuffer, mesh.MeshletIndexMemory, mesh.MeshletIndexVmaAlloc);
    freeBuf(mesh.VertexBuffer, mesh.VertexMemory, mesh.VertexVmaAlloc);
    mesh.LodIndexBuffers.fill(VK_NULL_HANDLE);
    mesh.LodIndexMemories.fill(VK_NULL_HANDLE);
    mesh.LodIndexVmaAllocs.fill(nullptr);
    mesh.LodIndexCounts.fill(0);
    mesh.MaxLodLevel = 0;
    mesh.IndexCount = 0;
    mesh.VertexCount = 0;
    mesh.MeshletIndexCount = 0;
    mesh.MeshletClusterCount = 0;
    mesh.MeshletClusterOffset = 0;
    mesh.Meshlets.clear();
}

void VulkanDevice::QueueDeferredBufferDestroy(VkBuffer& buf, VkDeviceMemory& mem, void*& vmaAlloc) {
    if (!buf && !mem && !vmaAlloc) return;
    VulkanDeferredDelete item{};
    item.FramesLeft = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT + 1);
    item.Buffer = buf;
    item.Memory = mem;
    item.VmaAlloc = vmaAlloc;
    m_DeferredDeletes.push_back(item);
    buf = VK_NULL_HANDLE;
    mem = VK_NULL_HANDLE;
    vmaAlloc = nullptr;
}

void VulkanDevice::QueueDeferredMeshDestroy(VulkanGpuMesh& mesh) {
    for (size_t l = 1; l < mesh.LodIndexBuffers.size(); ++l) {
        QueueDeferredBufferDestroy(mesh.LodIndexBuffers[l], mesh.LodIndexMemories[l], mesh.LodIndexVmaAllocs[l]);
    }
    QueueDeferredBufferDestroy(mesh.IndexBuffer, mesh.IndexMemory, mesh.IndexVmaAlloc);
    QueueDeferredBufferDestroy(mesh.VertexBuffer, mesh.VertexMemory, mesh.VertexVmaAlloc);
    mesh.LodIndexBuffers.fill(VK_NULL_HANDLE);
    mesh.LodIndexMemories.fill(VK_NULL_HANDLE);
    mesh.LodIndexVmaAllocs.fill(nullptr);
    mesh.LodIndexCounts.fill(0);
    mesh.MaxLodLevel = 0;
    mesh.IndexCount = 0;
    mesh.VertexCount = 0;
}

void VulkanDevice::TickDeferredDeletes(bool flushAll) {
    if (!m_Device || m_DeferredDeletes.empty()) return;
    size_t writeIdx = 0;
    for (size_t i = 0; i < m_DeferredDeletes.size(); ++i) {
        auto& item = m_DeferredDeletes[i];
        if (!flushAll && item.FramesLeft > 1) {
            --item.FramesLeft;
            m_DeferredDeletes[writeIdx++] = item;
            continue;
        }
        if (item.VmaAlloc) {
            VmaFreeBuffer(m_VmaAllocator, item.Buffer, item.VmaAlloc);
        } else {
            if (item.Buffer) vkDestroyBuffer(m_Device, item.Buffer, nullptr);
            if (item.Memory) vkFreeMemory(m_Device, item.Memory, nullptr);
        }
    }
    m_DeferredDeletes.resize(writeIdx);
}

bool VulkanDevice::EnsureGaussianBufferCapacity(size_t frameIdx, VkDeviceSize requiredBytes) {
    if (!m_Device || frameIdx >= m_GaussianVBBuffers.size() || requiredBytes == 0) return false;
    if (m_GaussianVBBuffers[frameIdx] != VK_NULL_HANDLE &&
        m_GaussianVBMapped[frameIdx] != nullptr &&
        m_GaussianVBCapacity[frameIdx] >= requiredBytes) {
        return true;
    }

    const VkDeviceSize minBytes = VkDeviceSize(65536) * sizeof(VulkanGaussianInstance);
    const VkDeviceSize grownBytes = std::max(requiredBytes + (requiredBytes / 2), minBytes);

    VkBuffer newBuf = VK_NULL_HANDLE;
    VkDeviceMemory newMem = VK_NULL_HANDLE;
    void* newVmaAlloc = nullptr;
    void* newMapped = nullptr;
    if (!CreateBuffer(grownBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      newBuf, newMem, &newVmaAlloc, true, &newMapped) || !newMapped) {
        if (newVmaAlloc) {
            VmaFreeBuffer(m_VmaAllocator, newBuf, newVmaAlloc);
        } else {
            if (newBuf) vkDestroyBuffer(m_Device, newBuf, nullptr);
            if (newMem) vkFreeMemory(m_Device, newMem, nullptr);
        }
        return false;
    }

    // Queue old buffer for wait-free deferred deletion after in-flight frames complete
    if (m_GaussianVBBuffers[frameIdx] != VK_NULL_HANDLE) {
        if (!m_GaussianVBVmaAllocs[frameIdx] && m_GaussianVBMapped[frameIdx] && m_GaussianVBMemory[frameIdx]) {
            vkUnmapMemory(m_Device, m_GaussianVBMemory[frameIdx]);
        }
        QueueDeferredBufferDestroy(m_GaussianVBBuffers[frameIdx], m_GaussianVBMemory[frameIdx], m_GaussianVBVmaAllocs[frameIdx]);
    }

    m_GaussianVBBuffers[frameIdx] = newBuf;
    m_GaussianVBMemory[frameIdx] = newMem;
    m_GaussianVBVmaAllocs[frameIdx] = newVmaAlloc;
    m_GaussianVBMapped[frameIdx] = newMapped;
    m_GaussianVBCapacity[frameIdx] = grownBytes;
    return true;
}

bool VulkanDevice::CreateSolidTexture2D(uint8_t r, uint8_t g, uint8_t b, uint8_t a, bool sRGB,
                                        VkImage& outImg, VkDeviceMemory& outMem, VkImageView& outView) {
    if (!m_Device || !m_CommandPool || !m_GraphicsQueue) return false;
    const uint8_t pixel[4] = { r, g, b, a };
    const VkFormat format = sRGB ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;

    VkBuffer stagingBuf = VK_NULL_HANDLE;
    VkDeviceMemory stagingMem = VK_NULL_HANDLE;
    if (!CreateBuffer(4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      stagingBuf, stagingMem)) {
        return false;
    }
    void* mapped = nullptr;
    if (vkMapMemory(m_Device, stagingMem, 0, 4, 0, &mapped) == VK_SUCCESS) {
        std::memcpy(mapped, pixel, 4);
        vkUnmapMemory(m_Device, stagingMem);
    }

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent = { 1, 1, 1 };
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;

    if (vkCreateImage(m_Device, &imageInfo, nullptr, &outImg) != VK_SUCCESS) {
        vkDestroyBuffer(m_Device, stagingBuf, nullptr);
        vkFreeMemory(m_Device, stagingMem, nullptr);
        return false;
    }

    VkMemoryRequirements memReq{};
    vkGetImageMemoryRequirements(m_Device, outImg, &memReq);

    VkMemoryAllocateInfo memAlloc{};
    memAlloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    memAlloc.allocationSize = memReq.size;
    memAlloc.memoryTypeIndex = FindMemoryTypeLocal(m_PhysicalDevice, memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(m_Device, &memAlloc, nullptr, &outMem) != VK_SUCCESS) {
        vkDestroyImage(m_Device, outImg, nullptr);
        outImg = VK_NULL_HANDLE;
        vkDestroyBuffer(m_Device, stagingBuf, nullptr);
        vkFreeMemory(m_Device, stagingMem, nullptr);
        return false;
    }
    vkBindImageMemory(m_Device, outImg, outMem, 0);

    VkCommandBufferAllocateInfo cmdAlloc{};
    cmdAlloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmdAlloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmdAlloc.commandPool = m_CommandPool;
    cmdAlloc.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(m_Device, &cmdAlloc, &cmd);

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &beginInfo);

    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = outImg;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.layerCount = 1;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);

    VkBufferImageCopy region{};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent = { 1, 1, 1 };
    vkCmdCopyBufferToImage(cmd, stagingBuf, outImg, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    vkEndCommandBuffer(cmd);

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;
    vkQueueSubmit(m_GraphicsQueue, 1, &submitInfo, VK_NULL_HANDLE);
    vkQueueWaitIdle(m_GraphicsQueue);

    vkFreeCommandBuffers(m_Device, m_CommandPool, 1, &cmd);
    vkDestroyBuffer(m_Device, stagingBuf, nullptr);
    vkFreeMemory(m_Device, stagingMem, nullptr);

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = outImg;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.layerCount = 1;
    return vkCreateImageView(m_Device, &viewInfo, nullptr, &outView) == VK_SUCCESS;
}

VkShaderModule VulkanDevice::CreateShaderModule(const uint32_t* code, size_t sizeBytes) {
    if (!m_Device || !code || sizeBytes == 0) return VK_NULL_HANDLE;
    VkShaderModuleCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = sizeBytes;
    createInfo.pCode = code;
    VkShaderModule module = VK_NULL_HANDLE;
    if (vkCreateShaderModule(m_Device, &createInfo, nullptr, &module) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return module;
}

static void SubmitImageBarriersOneTime(VkDevice device, VkCommandPool pool, VkQueue queue,
                                       VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage,
                                       const std::vector<VkImageMemoryBarrier>& barriers) {
    if (barriers.empty()) return;
    VkCommandBufferAllocateInfo cai{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
    cai.commandPool = pool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (vkAllocateCommandBuffers(device, &cai, &cmd) != VK_SUCCESS) return;

    VkCommandBufferBeginInfo cbi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    cbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &cbi);
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr,
                         static_cast<uint32_t>(barriers.size()), barriers.data());
    vkEndCommandBuffer(cmd);

    VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE);
    vkQueueWaitIdle(queue);
    vkFreeCommandBuffers(device, pool, 1, &cmd);
}

bool VulkanDevice::CreateShadowResources() {
    auto createDepthImg = [&](uint32_t w, uint32_t h, uint32_t layers, VkImage& outImg, VkDeviceMemory& outMem) -> bool {
        VkImageCreateInfo imageInfo{};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.extent = { w, h, 1 };
        imageInfo.mipLevels = 1;
        imageInfo.arrayLayers = layers;
        imageInfo.format = m_DepthFormat;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        imageInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateImage(m_Device, &imageInfo, nullptr, &outImg) != VK_SUCCESS) return false;

        VkMemoryRequirements memReq{};
        vkGetImageMemoryRequirements(m_Device, outImg, &memReq);
        VkMemoryAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memReq.size;
        allocInfo.memoryTypeIndex = FindMemoryTypeLocal(m_PhysicalDevice, memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vkAllocateMemory(m_Device, &allocInfo, nullptr, &outMem) != VK_SUCCESS) return false;
        vkBindImageMemory(m_Device, outImg, outMem, 0);
        return true;
    };

    if (!createDepthImg(SHADOW_MAP_SIZE, SHADOW_MAP_SIZE, CSM_CASCADE_COUNT, m_CsmImage, m_CsmMemory) ||
        !createDepthImg(SPOT_SHADOW_SIZE, SPOT_SHADOW_SIZE, 1, m_SpotShadowImage, m_SpotShadowMemory) ||
        !createDepthImg(POINT_SHADOW_ATLAS_W, POINT_SHADOW_ATLAS_H, 1, m_PointShadowAtlasImage, m_PointShadowAtlasMemory)) {
        return false;
    }

    VkImageViewCreateInfo arrViewInfo{};
    arrViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    arrViewInfo.image = m_CsmImage;
    arrViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    arrViewInfo.format = m_DepthFormat;
    arrViewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    arrViewInfo.subresourceRange.levelCount = 1;
    arrViewInfo.subresourceRange.baseArrayLayer = 0;
    arrViewInfo.subresourceRange.layerCount = CSM_CASCADE_COUNT;
    if (vkCreateImageView(m_Device, &arrViewInfo, nullptr, &m_CsmArrayView) != VK_SUCCESS) {
        return false;
    }

    for (uint32_t c = 0; c < CSM_CASCADE_COUNT; ++c) {
        VkImageViewCreateInfo sliceInfo{};
        sliceInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        sliceInfo.image = m_CsmImage;
        sliceInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        sliceInfo.format = m_DepthFormat;
        sliceInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        sliceInfo.subresourceRange.levelCount = 1;
        sliceInfo.subresourceRange.baseArrayLayer = c;
        sliceInfo.subresourceRange.layerCount = 1;
        if (vkCreateImageView(m_Device, &sliceInfo, nullptr, &m_CsmSliceViews[c]) != VK_SUCCESS) {
            return false;
        }
    }

    VkImageViewCreateInfo spotViewInfo{};
    spotViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    spotViewInfo.image = m_SpotShadowImage;
    spotViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    spotViewInfo.format = m_DepthFormat;
    spotViewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    spotViewInfo.subresourceRange.levelCount = 1;
    spotViewInfo.subresourceRange.layerCount = 1;
    if (vkCreateImageView(m_Device, &spotViewInfo, nullptr, &m_SpotShadowView) != VK_SUCCESS) {
        return false;
    }

    VkImageViewCreateInfo atlasViewInfo = spotViewInfo;
    atlasViewInfo.image = m_PointShadowAtlasImage;
    if (vkCreateImageView(m_Device, &atlasViewInfo, nullptr, &m_PointShadowAtlasView) != VK_SUCCESS) {
        return false;
    }

    VkAttachmentDescription depthAttachment{};
    depthAttachment.format = m_DepthFormat;
    depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depthAttachment.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkAttachmentReference depthRef{};
    depthRef.attachment = 0;
    depthRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.pDepthStencilAttachment = &depthRef;

    std::array<VkSubpassDependency, 2> deps{};
    deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    deps[0].dstSubpass = 0;
    deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    deps[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    deps[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    deps[0].dependencyFlags = 0;

    deps[1].srcSubpass = 0;
    deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    deps[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    deps[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    deps[1].dependencyFlags = 0;

    VkRenderPassCreateInfo rpInfo{};
    rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpInfo.attachmentCount = 1;
    rpInfo.pAttachments = &depthAttachment;
    rpInfo.subpassCount = 1;
    rpInfo.pSubpasses = &subpass;
    rpInfo.dependencyCount = static_cast<uint32_t>(deps.size());
    rpInfo.pDependencies = deps.data();
    if (vkCreateRenderPass(m_Device, &rpInfo, nullptr, &m_ShadowRenderPass) != VK_SUCCESS) {
        return false;
    }

    for (uint32_t c = 0; c < CSM_CASCADE_COUNT; ++c) {
        VkFramebufferCreateInfo fbInfo{};
        fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass = m_ShadowRenderPass;
        fbInfo.attachmentCount = 1;
        fbInfo.pAttachments = &m_CsmSliceViews[c];
        fbInfo.width = SHADOW_MAP_SIZE;
        fbInfo.height = SHADOW_MAP_SIZE;
        fbInfo.layers = 1;
        if (vkCreateFramebuffer(m_Device, &fbInfo, nullptr, &m_CsmFramebuffers[c]) != VK_SUCCESS) {
            return false;
        }
    }

    {
        VkFramebufferCreateInfo fbInfo{};
        fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass = m_ShadowRenderPass;
        fbInfo.attachmentCount = 1;
        fbInfo.pAttachments = &m_SpotShadowView;
        fbInfo.width = SPOT_SHADOW_SIZE;
        fbInfo.height = SPOT_SHADOW_SIZE;
        fbInfo.layers = 1;
        if (vkCreateFramebuffer(m_Device, &fbInfo, nullptr, &m_SpotShadowFramebuffer) != VK_SUCCESS) {
            return false;
        }
    }

    {
        VkFramebufferCreateInfo fbInfo{};
        fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass = m_ShadowRenderPass;
        fbInfo.attachmentCount = 1;
        fbInfo.pAttachments = &m_PointShadowAtlasView;
        fbInfo.width = POINT_SHADOW_ATLAS_W;
        fbInfo.height = POINT_SHADOW_ATLAS_H;
        fbInfo.layers = 1;
        if (vkCreateFramebuffer(m_Device, &fbInfo, nullptr, &m_PointShadowAtlasFramebuffer) != VK_SUCCESS) {
            return false;
        }
    }

    // Put shadow images (CSM, Spot, Point Atlas) into SHADER_READ_ONLY_OPTIMAL before first read
    std::vector<VkImageMemoryBarrier> initBarriers(3);
    VkImage shadowImgs[3] = { m_CsmImage, m_SpotShadowImage, m_PointShadowAtlasImage };
    uint32_t shadowLayers[3] = { CSM_CASCADE_COUNT, 1u, 1u };
    for (int i = 0; i < 3; ++i) {
        initBarriers[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        initBarriers[i].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        initBarriers[i].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        initBarriers[i].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        initBarriers[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        initBarriers[i].image = shadowImgs[i];
        initBarriers[i].subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, shadowLayers[i] };
        initBarriers[i].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    }
    SubmitImageBarriersOneTime(m_Device, m_CommandPool, m_GraphicsQueue,
                               VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                               initBarriers);

    VkSamplerCreateInfo shadowSamplerInfo{};
    shadowSamplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    shadowSamplerInfo.magFilter = VK_FILTER_NEAREST;
    shadowSamplerInfo.minFilter = VK_FILTER_NEAREST;
    shadowSamplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    shadowSamplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    shadowSamplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    shadowSamplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    shadowSamplerInfo.maxLod = 1.0f;
    if (vkCreateSampler(m_Device, &shadowSamplerInfo, nullptr, &m_ShadowSampler) != VK_SUCCESS) {
        return false;
    }

    VkSamplerCreateInfo pbrSamplerInfo{};
    pbrSamplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    pbrSamplerInfo.magFilter = VK_FILTER_LINEAR;
    pbrSamplerInfo.minFilter = VK_FILTER_LINEAR;
    pbrSamplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    pbrSamplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    pbrSamplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    pbrSamplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    pbrSamplerInfo.anisotropyEnable = m_SamplerAnisotropySupported ? VK_TRUE : VK_FALSE;
    pbrSamplerInfo.maxAnisotropy = m_MaxAnisotropy;
    pbrSamplerInfo.maxLod = 12.0f;
    return vkCreateSampler(m_Device, &pbrSamplerInfo, nullptr, &m_PbrSampler) == VK_SUCCESS;
}

void VulkanDevice::BuildBuiltInPrimitive(BuiltInPrimitive prim,
                                         std::vector<VulkanVertex>& verts,
                                         std::vector<uint32_t>& indices) {
    verts.clear();
    indices.clear();

    auto computeSmoothNormals = [](std::vector<VulkanVertex>& vList, const std::vector<uint32_t>& iList) {
        if (vList.empty()) return;
        struct PosKey {
            int64_t x, y, z;
            bool operator==(const PosKey& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
        };
        struct PosKeyHash {
            size_t operator()(const PosKey& k) const noexcept {
                uint64_t h = static_cast<uint64_t>(k.x) * 73856093ull;
                h ^= static_cast<uint64_t>(k.y) * 19349663ull;
                h ^= static_cast<uint64_t>(k.z) * 83492791ull;
                return static_cast<size_t>(h);
            }
        };
        auto makeKey = [](const Vec3& p) -> PosKey {
            return {
                static_cast<int64_t>(std::llround(p.x * 10000.0)),
                static_cast<int64_t>(std::llround(p.y * 10000.0)),
                static_cast<int64_t>(std::llround(p.z * 10000.0))
            };
        };
        std::unordered_map<PosKey, Vec3, PosKeyHash> accum;
        accum.reserve(vList.size());
        for (size_t i = 0; i + 2 < iList.size(); i += 3) {
            const uint32_t i0 = iList[i];
            const uint32_t i1 = iList[i + 1];
            const uint32_t i2 = iList[i + 2];
            if (i0 >= vList.size() || i1 >= vList.size() || i2 >= vList.size()) continue;
            const Vec3& p0 = vList[i0].Position;
            const Vec3& p1 = vList[i1].Position;
            const Vec3& p2 = vList[i2].Position;
            const Vec3 e01 = p1 - p0;
            const Vec3 e02 = p2 - p0;
            const Vec3 e12 = p2 - p1;
            const float l01Sq = e01.LengthSquared();
            const float l02Sq = e02.LengthSquared();
            const float l12Sq = e12.LengthSquared();
            if (l01Sq <= 1e-16f || l02Sq <= 1e-16f || l12Sq <= 1e-16f) continue;
            const Vec3 areaN = Vec3::Cross(e01, e02);
            if (areaN.LengthSquared() <= 1e-16f) continue;
            const Vec3 unitN = areaN.Normalized();
            const Vec3 d01 = e01 / std::sqrt(l01Sq);
            const Vec3 d02 = e02 / std::sqrt(l02Sq);
            const Vec3 d12 = e12 / std::sqrt(l12Sq);
            const float a0 = std::acos(std::clamp(Vec3::Dot(d01, d02), -1.0f, 1.0f));
            const float a1 = std::acos(std::clamp(Vec3::Dot(-d01, d12), -1.0f, 1.0f));
            const float a2 = std::acos(std::clamp(Vec3::Dot(-d02, -d12), -1.0f, 1.0f));
            accum[makeKey(p0)] += unitN * a0;
            accum[makeKey(p1)] += unitN * a1;
            accum[makeKey(p2)] += unitN * a2;
        }
        for (auto& v : vList) {
            const auto it = accum.find(makeKey(v.Position));
            if (it != accum.end() && it->second.LengthSquared() > 1e-12f) {
                v.SmoothNormal = it->second.Normalized();
            } else if (v.Normal.LengthSquared() > 1e-8f) {
                v.SmoothNormal = v.Normal.Normalized();
            } else {
                v.SmoothNormal = Vec3(0.0f, 1.0f, 0.0f);
            }
        }
    };

    switch (prim) {
    case BuiltInPrimitive::Cube: {
        // 1. Unit Cube [-0.5, 0.5]^3 (CCW outward)
        auto addFace = [&](Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3, Vec3 n) {
            uint32_t base = static_cast<uint32_t>(verts.size());
            Vec4 white(1.0f, 1.0f, 1.0f, 1.0f);
            Vec3 t = p1 - p0;
            float tLen = t.Length();
            Vec4 tanVec = (tLen > 1e-5f) ? Vec4(t.x / tLen, t.y / tLen, t.z / tLen, 1.0f) : Vec4(1.0f, 0.0f, 0.0f, 1.0f);
            verts.push_back({p0, n, {0.0f, 0.0f}, white, tanVec});
            verts.push_back({p1, n, {1.0f, 0.0f}, white, tanVec});
            verts.push_back({p2, n, {1.0f, 1.0f}, white, tanVec});
            verts.push_back({p3, n, {0.0f, 1.0f}, white, tanVec});
            indices.push_back(base + 0); indices.push_back(base + 1); indices.push_back(base + 2);
            indices.push_back(base + 0); indices.push_back(base + 2); indices.push_back(base + 3);
        };
        addFace({-0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}, { 0, 0, 1});
        addFace({ 0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f}, { 0, 0,-1});
        addFace({ 0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f, 0.5f}, { 1, 0, 0});
        addFace({-0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f,-0.5f}, {-1, 0, 0});
        addFace({-0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f}, { 0, 1, 0});
        addFace({-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f}, {-0.5f,-0.5f, 0.5f}, { 0,-1, 0});
        break;
    }
    case BuiltInPrimitive::Sphere: {
        // 2. Unit Sphere (r = 0.5, CCW outward)
        constexpr int rings = 16;
        constexpr int sectors = 24;
        for (int r = 0; r <= rings; ++r) {
            float v = static_cast<float>(r) / rings;
            float phi = v * PI;
            for (int s = 0; s <= sectors; ++s) {
                float u = static_cast<float>(s) / sectors;
                float theta = u * 2.0f * PI;
                Vec3 n(std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta));
                Vec3 t(-std::sin(theta), 0.0f, std::cos(theta));
                verts.push_back({n * 0.5f, n, {u, v}, {1.0f, 1.0f, 1.0f, 1.0f}, Vec4(t.x, t.y, t.z, 1.0f)});
            }
        }
        for (int r = 0; r < rings; ++r) {
            for (int s = 0; s < sectors; ++s) {
                uint32_t i0 = static_cast<uint32_t>(r * (sectors + 1) + s);
                uint32_t i1 = i0 + sectors + 1;
                indices.push_back(i0); indices.push_back(i0 + 1); indices.push_back(i1);
                indices.push_back(i0 + 1); indices.push_back(i1 + 1); indices.push_back(i1);
            }
        }
        break;
    }
    case BuiltInPrimitive::Cylinder: {
        // 3. Unit Cylinder (r = 0.5, y in [-0.5, 0.5], CCW outward)
        constexpr int segs = 24;
        Vec4 white(1.0f, 1.0f, 1.0f, 1.0f);
        for (int s = 0; s <= segs; ++s) {
            float u = static_cast<float>(s) / segs;
            float ang = u * 2.0f * PI;
            float cx = std::cos(ang);
            float sz = std::sin(ang);
            Vec3 n(cx, 0.0f, sz);
            Vec4 tanVec(-sz, 0.0f, cx, 1.0f);
            verts.push_back({{cx * 0.5f, -0.5f, sz * 0.5f}, n, {u, 1.0f}, white, tanVec});
            verts.push_back({{cx * 0.5f,  0.5f, sz * 0.5f}, n, {u, 0.0f}, white, tanVec});
        }
        for (int s = 0; s < segs; ++s) {
            uint32_t i0 = static_cast<uint32_t>(s * 2);
            indices.push_back(i0); indices.push_back(i0 + 1); indices.push_back(i0 + 2);
            indices.push_back(i0 + 1); indices.push_back(i0 + 3); indices.push_back(i0 + 2);
        }
        uint32_t topCenter = static_cast<uint32_t>(verts.size());
        verts.push_back({{0.0f, 0.5f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.5f, 0.5f}, white});
        uint32_t topRingStart = static_cast<uint32_t>(verts.size());
        for (int s = 0; s <= segs; ++s) {
            float ang = (static_cast<float>(s) / segs) * 2.0f * PI;
            verts.push_back({{std::cos(ang) * 0.5f, 0.5f, std::sin(ang) * 0.5f}, {0,1,0}, {0.5f + std::cos(ang)*0.5f, 0.5f + std::sin(ang)*0.5f}, white});
        }
        for (int s = 0; s < segs; ++s) {
            indices.push_back(topCenter); indices.push_back(topRingStart + s + 1); indices.push_back(topRingStart + s);
        }
        uint32_t botCenter = static_cast<uint32_t>(verts.size());
        verts.push_back({{0.0f, -0.5f, 0.0f}, {0.0f, -1.0f, 0.0f}, {0.5f, 0.5f}, white});
        uint32_t botRingStart = static_cast<uint32_t>(verts.size());
        for (int s = 0; s <= segs; ++s) {
            float ang = (static_cast<float>(s) / segs) * 2.0f * PI;
            verts.push_back({{std::cos(ang) * 0.5f, -0.5f, std::sin(ang) * 0.5f}, {0,-1,0}, {0.5f + std::cos(ang)*0.5f, 0.5f + std::sin(ang)*0.5f}, white});
        }
        for (int s = 0; s < segs; ++s) {
            indices.push_back(botCenter); indices.push_back(botRingStart + s); indices.push_back(botRingStart + s + 1);
        }
        break;
    }
    case BuiltInPrimitive::Plane: {
        // 4. Unit Ground Plane (CCW outward +Y)
        verts = {
            {{-0.5f, 0.0f, -0.5f}, {0,1,0}, {0.0f, 0.0f}, {1,1,1,1}},
            {{ 0.5f, 0.0f, -0.5f}, {0,1,0}, {1.0f, 0.0f}, {1,1,1,1}},
            {{ 0.5f, 0.0f,  0.5f}, {0,1,0}, {1.0f, 1.0f}, {1,1,1,1}},
            {{-0.5f, 0.0f,  0.5f}, {0,1,0}, {0.0f, 1.0f}, {1,1,1,1}}
        };
        indices = {0, 2, 1, 0, 3, 2};
        break;
    }
    }

    computeSmoothNormals(verts, indices);
}

bool VulkanDevice::CreateBuiltInPrimitives() {
    // 1. Unit Cube [-0.5, 0.5]^3
    {
        std::vector<VulkanVertex> verts;
        std::vector<uint32_t> indices;
        BuildBuiltInPrimitive(BuiltInPrimitive::Cube, verts, indices);
        if (!UploadStaticBuffer(verts.data(), verts.size() * sizeof(VulkanVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, m_CubeMesh.VertexBuffer, m_CubeMesh.VertexMemory, &m_CubeMesh.VertexVmaAlloc) ||
            !UploadStaticBuffer(indices.data(), indices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, m_CubeMesh.IndexBuffer, m_CubeMesh.IndexMemory, &m_CubeMesh.IndexVmaAlloc)) {
            return false;
        }
        m_CubeMesh.VertexCount = static_cast<uint32_t>(verts.size());
        m_CubeMesh.IndexCount = static_cast<uint32_t>(indices.size());
        m_CubeMesh.LodIndexBuffers[0] = m_CubeMesh.IndexBuffer;
        m_CubeMesh.LodIndexCounts[0] = m_CubeMesh.IndexCount;
        m_CubeMesh.BoundsMin = { -0.5f, -0.5f, -0.5f };
        m_CubeMesh.BoundsMax = {  0.5f,  0.5f,  0.5f };
        m_CubeMesh.BoundingRadius = 0.87f;
    }

    // 2. Unit Sphere (r = 0.5)
    {
        std::vector<VulkanVertex> verts;
        std::vector<uint32_t> indices;
        BuildBuiltInPrimitive(BuiltInPrimitive::Sphere, verts, indices);
        if (!UploadStaticBuffer(verts.data(), verts.size() * sizeof(VulkanVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, m_SphereMesh.VertexBuffer, m_SphereMesh.VertexMemory, &m_SphereMesh.VertexVmaAlloc) ||
            !UploadStaticBuffer(indices.data(), indices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, m_SphereMesh.IndexBuffer, m_SphereMesh.IndexMemory, &m_SphereMesh.IndexVmaAlloc)) {
            return false;
        }
        m_SphereMesh.VertexCount = static_cast<uint32_t>(verts.size());
        m_SphereMesh.IndexCount = static_cast<uint32_t>(indices.size());
        m_SphereMesh.LodIndexBuffers[0] = m_SphereMesh.IndexBuffer;
        m_SphereMesh.LodIndexCounts[0] = m_SphereMesh.IndexCount;
        m_SphereMesh.BoundsMin = { -0.5f, -0.5f, -0.5f };
        m_SphereMesh.BoundsMax = {  0.5f,  0.5f,  0.5f };
        m_SphereMesh.BoundingRadius = 0.52f;
    }

    // 3. Unit Cylinder (r = 0.5, y in [-0.5, 0.5])
    {
        std::vector<VulkanVertex> verts;
        std::vector<uint32_t> indices;
        BuildBuiltInPrimitive(BuiltInPrimitive::Cylinder, verts, indices);
        if (!UploadStaticBuffer(verts.data(), verts.size() * sizeof(VulkanVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, m_CylinderMesh.VertexBuffer, m_CylinderMesh.VertexMemory, &m_CylinderMesh.VertexVmaAlloc) ||
            !UploadStaticBuffer(indices.data(), indices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, m_CylinderMesh.IndexBuffer, m_CylinderMesh.IndexMemory, &m_CylinderMesh.IndexVmaAlloc)) {
            return false;
        }
        m_CylinderMesh.VertexCount = static_cast<uint32_t>(verts.size());
        m_CylinderMesh.IndexCount = static_cast<uint32_t>(indices.size());
        m_CylinderMesh.LodIndexBuffers[0] = m_CylinderMesh.IndexBuffer;
        m_CylinderMesh.LodIndexCounts[0] = m_CylinderMesh.IndexCount;
        m_CylinderMesh.BoundsMin = { -0.5f, -0.5f, -0.5f };
        m_CylinderMesh.BoundsMax = {  0.5f,  0.5f,  0.5f };
        m_CylinderMesh.BoundingRadius = 0.72f;
    }

    // 4. Unit Ground Plane
    {
        std::vector<VulkanVertex> verts;
        std::vector<uint32_t> indices;
        BuildBuiltInPrimitive(BuiltInPrimitive::Plane, verts, indices);
        if (!UploadStaticBuffer(verts.data(), verts.size() * sizeof(VulkanVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, m_PlaneMesh.VertexBuffer, m_PlaneMesh.VertexMemory, &m_PlaneMesh.VertexVmaAlloc) ||
            !UploadStaticBuffer(indices.data(), indices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, m_PlaneMesh.IndexBuffer, m_PlaneMesh.IndexMemory, &m_PlaneMesh.IndexVmaAlloc)) {
            return false;
        }
        m_PlaneMesh.VertexCount = static_cast<uint32_t>(verts.size());
        m_PlaneMesh.IndexCount = static_cast<uint32_t>(indices.size());
        m_PlaneMesh.LodIndexBuffers[0] = m_PlaneMesh.IndexBuffer;
        m_PlaneMesh.LodIndexCounts[0] = m_PlaneMesh.IndexCount;
        m_PlaneMesh.BoundsMin = { -0.5f, -0.05f, -0.5f };
        m_PlaneMesh.BoundsMax = {  0.5f,  0.05f,  0.5f };
        m_PlaneMesh.BoundingRadius = 0.72f;
    }

    return true;
}

bool VulkanDevice::CreatePostProcessRenderPasses() {
    if (!m_Device) return false;

    // 0. Strict Depth Pre-Pass Render Pass (Clear D32 Depth -> DEPTH_STENCIL_ATTACHMENT_OPTIMAL for Main HDR Pass)
    {
        VkAttachmentDescription depthAtt{};
        depthAtt.format = VK_FORMAT_D32_SFLOAT;
        depthAtt.samples = VK_SAMPLE_COUNT_1_BIT;
        depthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depthAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        depthAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depthAtt.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        depthAtt.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

        VkAttachmentReference depthRef{ 0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.pDepthStencilAttachment = &depthRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        deps[0].dstSubpass = 0;
        deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        deps[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        deps[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        deps[0].dependencyFlags = 0;

        deps[1].srcSubpass = 0;
        deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        deps[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        deps[1].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        deps[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        deps[1].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        deps[1].dependencyFlags = 0;

        VkRenderPassCreateInfo rpInfo{ VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO };
        rpInfo.attachmentCount = 1;
        rpInfo.pAttachments = &depthAtt;
        rpInfo.subpassCount = 1;
        rpInfo.pSubpasses = &sub;
        rpInfo.dependencyCount = static_cast<uint32_t>(deps.size());
        rpInfo.pDependencies = deps.data();
        if (vkCreateRenderPass(m_Device, &rpInfo, nullptr, &m_DepthPrePassRenderPass) != VK_SUCCESS) {
            return false;
        }
    }

    // 1. HDR MRT Scene Render Pass (Color + WorldNormal/Roughness + MotionVectors RG16F + Pre-Passed D32 Depth)
    {
        std::array<VkAttachmentDescription, 4> atts{};
        // Attachment 0: HDR Linear Scene Color
        atts[0].format = VK_FORMAT_R16G16B16A16_SFLOAT;
        atts[0].samples = VK_SAMPLE_COUNT_1_BIT;
        atts[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        atts[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        atts[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        atts[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        atts[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        // Attachment 1: World Normal + EffRoughness
        atts[1].format = VK_FORMAT_R16G16B16A16_SFLOAT;
        atts[1].samples = VK_SAMPLE_COUNT_1_BIT;
        atts[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        atts[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        atts[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        atts[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        atts[1].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        // Attachment 2: Screen-Space Velocity Vectors (RG16F)
        atts[2].format = VK_FORMAT_R16G16_SFLOAT;
        atts[2].samples = VK_SAMPLE_COUNT_1_BIT;
        atts[2].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        atts[2].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        atts[2].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        atts[2].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[2].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        atts[2].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        // Attachment 3: Pre-Passed Sampled Scene Depth (LOAD from Depth Pre-Pass for 0% opaque overdraw)
        atts[3].format = VK_FORMAT_D32_SFLOAT;
        atts[3].samples = VK_SAMPLE_COUNT_1_BIT;
        atts[3].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        atts[3].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        atts[3].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        atts[3].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[3].initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        atts[3].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

        std::array<VkAttachmentReference, 3> colorRefs = {{
            { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL },
            { 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL },
            { 2, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL }
        }};
        VkAttachmentReference depthRef{ 3, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };

        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = static_cast<uint32_t>(colorRefs.size());
        sub.pColorAttachments = colorRefs.data();
        sub.pDepthStencilAttachment = &depthRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        deps[0].dstSubpass = 0;
        deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        deps[0].dependencyFlags = 0;

        deps[1].srcSubpass = 0;
        deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        deps[1].dependencyFlags = 0;

        VkRenderPassCreateInfo rpInfo{};
        rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpInfo.attachmentCount = static_cast<uint32_t>(atts.size());
        rpInfo.pAttachments = atts.data();
        rpInfo.subpassCount = 1;
        rpInfo.pSubpasses = &sub;
        rpInfo.dependencyCount = static_cast<uint32_t>(deps.size());
        rpInfo.pDependencies = deps.data();
        if (vkCreateRenderPass(m_Device, &rpInfo, nullptr, &m_HdrRenderPass) != VK_SUCCESS) {
            return false;
        }
    }

    // 2. Single-Color Offscreen Post Render Pass (SSAO, SSR, Blur, Bloom Down)
    auto createSingleColorPass = [&](VkAttachmentLoadOp loadOp, VkImageLayout initialLayout, VkRenderPass& outPass) -> bool {
        VkAttachmentDescription colorAtt{};
        colorAtt.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        colorAtt.samples = VK_SAMPLE_COUNT_1_BIT;
        colorAtt.loadOp = loadOp;
        colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        colorAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        colorAtt.initialLayout = initialLayout;
        colorAtt.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        VkAttachmentReference colorRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &colorRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        deps[0].dstSubpass = 0;
        deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        deps[0].dependencyFlags = 0;

        deps[1].srcSubpass = 0;
        deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        deps[1].dependencyFlags = 0;

        VkRenderPassCreateInfo rpInfo{};
        rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpInfo.attachmentCount = 1;
        rpInfo.pAttachments = &colorAtt;
        rpInfo.subpassCount = 1;
        rpInfo.pSubpasses = &sub;
        rpInfo.dependencyCount = static_cast<uint32_t>(deps.size());
        rpInfo.pDependencies = deps.data();
        return vkCreateRenderPass(m_Device, &rpInfo, nullptr, &outPass) == VK_SUCCESS;
    };

    if (!createSingleColorPass(VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, m_PostColorRenderPass) ||
        !createSingleColorPass(VK_ATTACHMENT_LOAD_OP_LOAD, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, m_BloomAddRenderPass)) {
        return false;
    }

    // 2B. Post-Opaque Water & Translucent Pass (LOAD HDR targets, READ_ONLY depth so Water_FS can sample m_HdrDepth)
    {
        std::array<VkAttachmentDescription, 4> atts{};
        for (size_t i = 0; i < 3; ++i) {
            atts[i].format = (i == 2) ? VK_FORMAT_R16G16_SFLOAT : VK_FORMAT_R16G16B16A16_SFLOAT;
            atts[i].samples = VK_SAMPLE_COUNT_1_BIT;
            atts[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            atts[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            atts[i].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            atts[i].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            atts[i].initialLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            atts[i].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
        atts[3].format = m_DepthFormat;
        atts[3].samples = VK_SAMPLE_COUNT_1_BIT;
        atts[3].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        atts[3].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        atts[3].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        atts[3].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[3].initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        atts[3].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

        std::array<VkAttachmentReference, 3> colorRefs = {{
            { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL },
            { 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL },
            { 2, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL }
        }};
        VkAttachmentReference depthRef{ 3, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };

        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = static_cast<uint32_t>(colorRefs.size());
        sub.pColorAttachments = colorRefs.data();
        sub.pDepthStencilAttachment = &depthRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        deps[0].dstSubpass = 0;
        deps[0].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        deps[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
        deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
        deps[0].dependencyFlags = 0;

        deps[1].srcSubpass = 0;
        deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        deps[1].dependencyFlags = 0;

        VkRenderPassCreateInfo rpInfo{ VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO };
        rpInfo.attachmentCount = static_cast<uint32_t>(atts.size());
        rpInfo.pAttachments = atts.data();
        rpInfo.subpassCount = 1;
        rpInfo.pSubpasses = &sub;
        rpInfo.dependencyCount = static_cast<uint32_t>(deps.size());
        rpInfo.pDependencies = deps.data();
        if (vkCreateRenderPass(m_Device, &rpInfo, nullptr, &m_WaterRenderPass) != VK_SUCCESS) {
            return false;
        }
    }

    // 3. Post Samplers (Linear & Nearest Clamp-to-Edge)
    VkSamplerCreateInfo sInfo{};
    sInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sInfo.magFilter = VK_FILTER_LINEAR;
    sInfo.minFilter = VK_FILTER_LINEAR;
    sInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sInfo.maxLod = 12.0f;
    if (vkCreateSampler(m_Device, &sInfo, nullptr, &m_PostLinearSampler) != VK_SUCCESS) {
        return false;
    }

    sInfo.magFilter = VK_FILTER_NEAREST;
    sInfo.minFilter = VK_FILTER_NEAREST;
    sInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    return vkCreateSampler(m_Device, &sInfo, nullptr, &m_PostNearestSampler) == VK_SUCCESS;
}

void VulkanDevice::DestroyPostImage(VulkanPostImage& img) {
    if (!m_Device) return;
    if (img.framebuffer) { vkDestroyFramebuffer(m_Device, img.framebuffer, nullptr); img.framebuffer = VK_NULL_HANDLE; }
    if (img.view)        { vkDestroyImageView(m_Device, img.view, nullptr); img.view = VK_NULL_HANDLE; }
    if (img.image)       { vkDestroyImage(m_Device, img.image, nullptr); img.image = VK_NULL_HANDLE; }
    if (img.memory)      { vkFreeMemory(m_Device, img.memory, nullptr); img.memory = VK_NULL_HANDLE; }
    img.width = 0;
    img.height = 0;
}

bool VulkanDevice::CreatePostImage(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage,
                                   VkImageAspectFlags aspect, VkRenderPass rpForFb, VulkanPostImage& outImg) {
    DestroyPostImage(outImg);
    w = std::max(1u, w);
    h = std::max(1u, h);

    VkImageCreateInfo imgInfo{};
    imgInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imgInfo.imageType = VK_IMAGE_TYPE_2D;
    imgInfo.extent = { w, h, 1 };
    imgInfo.mipLevels = 1;
    imgInfo.arrayLayers = 1;
    imgInfo.format = fmt;
    imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imgInfo.usage = usage;
    imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imgInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateImage(m_Device, &imgInfo, nullptr, &outImg.image) != VK_SUCCESS) {
        return false;
    }

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(m_Device, outImg.image, &req);
    VkMemoryAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = FindMemoryTypeLocal(m_PhysicalDevice, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(m_Device, &alloc, nullptr, &outImg.memory) != VK_SUCCESS) {
        DestroyPostImage(outImg);
        return false;
    }
    vkBindImageMemory(m_Device, outImg.image, outImg.memory, 0);

    VkImageViewCreateInfo iv{};
    iv.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    iv.image = outImg.image;
    iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
    iv.format = fmt;
    iv.subresourceRange.aspectMask = aspect;
    iv.subresourceRange.levelCount = 1;
    iv.subresourceRange.layerCount = 1;
    if (vkCreateImageView(m_Device, &iv, nullptr, &outImg.view) != VK_SUCCESS) {
        DestroyPostImage(outImg);
        return false;
    }

    outImg.width = w;
    outImg.height = h;

    if (rpForFb != VK_NULL_HANDLE) {
        VkFramebufferCreateInfo fb{};
        fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fb.renderPass = rpForFb;
        fb.attachmentCount = 1;
        fb.pAttachments = &outImg.view;
        fb.width = w;
        fb.height = h;
        fb.layers = 1;
        if (vkCreateFramebuffer(m_Device, &fb, nullptr, &outImg.framebuffer) != VK_SUCCESS) {
            DestroyPostImage(outImg);
            return false;
        }
    }
    return true;
}

bool VulkanDevice::CreateNoiseTexture4x4() {
    DestroyPostImage(m_NoiseTex4x4);
    uint8_t pixels[16 * 4]{};
    // Deterministic stratified 4x4 tangent rotation & dither vectors (mapped [-1,1] -> [0,255])
    const uint32_t perm[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
    for (uint32_t i = 0; i < 16; ++i) {
        const float ang = (static_cast<float>(perm[i]) + 0.5f) * (6.2831853f / 16.0f);
        const float nx = std::cos(ang);
        const float ny = std::sin(ang);
        const float dither = (static_cast<float>(perm[i]) + 0.5f) / 16.0f;
        pixels[i * 4 + 0] = static_cast<uint8_t>(std::clamp((nx * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
        pixels[i * 4 + 1] = static_cast<uint8_t>(std::clamp((ny * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
        pixels[i * 4 + 2] = static_cast<uint8_t>(std::clamp(dither * 255.0f, 0.0f, 255.0f));
        pixels[i * 4 + 3] = 255u;
    }

    VkBuffer stage = VK_NULL_HANDLE;
    VkDeviceMemory stageMem = VK_NULL_HANDLE;
    if (!CreateBuffer(sizeof(pixels), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      stage, stageMem)) {
        return false;
    }
    void* dst = nullptr;
    vkMapMemory(m_Device, stageMem, 0, sizeof(pixels), 0, &dst);
    std::memcpy(dst, pixels, sizeof(pixels));
    vkUnmapMemory(m_Device, stageMem);

    if (!CreatePostImage(4, 4, VK_FORMAT_R8G8B8A8_UNORM,
                         VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                         VK_IMAGE_ASPECT_COLOR_BIT, VK_NULL_HANDLE, m_NoiseTex4x4)) {
        vkDestroyBuffer(m_Device, stage, nullptr);
        vkFreeMemory(m_Device, stageMem, nullptr);
        return false;
    }

    VkCommandBufferAllocateInfo cai{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
    cai.commandPool = m_CommandPool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(m_Device, &cai, &cmd);
    VkCommandBufferBeginInfo cbi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    cbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &cbi);

    VkImageMemoryBarrier b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = m_NoiseTex4x4.image;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);

    VkBufferImageCopy cp{};
    cp.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    cp.imageExtent = { 4, 4, 1 };
    vkCmdCopyBufferToImage(cmd, stage, m_NoiseTex4x4.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);

    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    vkEndCommandBuffer(cmd);

    VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    vkQueueSubmit(m_GraphicsQueue, 1, &si, VK_NULL_HANDLE);
    vkQueueWaitIdle(m_GraphicsQueue);
    vkFreeCommandBuffers(m_Device, m_CommandPool, 1, &cmd);
    vkDestroyBuffer(m_Device, stage, nullptr);
    vkFreeMemory(m_Device, stageMem, nullptr);
    return true;
}

void VulkanDevice::DestroyHiZPyramidResources() {
    if (!m_Device) return;
    if (m_HiZFullView) { vkDestroyImageView(m_Device, m_HiZFullView, nullptr); m_HiZFullView = VK_NULL_HANDLE; }
    for (VkImageView& v : m_HiZMipViews) {
        if (v) { vkDestroyImageView(m_Device, v, nullptr); v = VK_NULL_HANDLE; }
    }
    m_HiZMipViews.clear();
    if (m_HiZImage)  { vkDestroyImage(m_Device, m_HiZImage, nullptr); m_HiZImage = VK_NULL_HANDLE; }
    if (m_HiZMemory) { vkFreeMemory(m_Device, m_HiZMemory, nullptr); m_HiZMemory = VK_NULL_HANDLE; }
    m_HiZWidth = 0;
    m_HiZHeight = 0;
    m_HiZMipCount = 0;
    m_HiZValid = false;
}

bool VulkanDevice::CreateHiZPyramidResources() {
    DestroyHiZPyramidResources();
    if (!m_Device || !m_PhysicalDevice || m_HdrRenderWidth == 0 || m_HdrRenderHeight == 0) return false;

    const uint32_t hiZW = std::max(1u, m_HdrRenderWidth >> 1u);
    const uint32_t hiZH = std::max(1u, m_HdrRenderHeight >> 1u);
    uint32_t mipCount = static_cast<uint32_t>(std::floor(std::log2(static_cast<double>(std::max(hiZW, hiZH))))) + 1u;
    mipCount = std::clamp(mipCount, 1u, MAX_HIZ_MIPS);

    VkImageCreateInfo imgInfo{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    imgInfo.imageType = VK_IMAGE_TYPE_2D;
    imgInfo.format = VK_FORMAT_R32_SFLOAT;
    imgInfo.extent = { hiZW, hiZH, 1u };
    imgInfo.mipLevels = mipCount;
    imgInfo.arrayLayers = 1u;
    imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imgInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(m_Device, &imgInfo, nullptr, &m_HiZImage) != VK_SUCCESS) {
        return false;
    }

    VkMemoryRequirements memReq{};
    vkGetImageMemoryRequirements(m_Device, m_HiZImage, &memReq);
    VkMemoryAllocateInfo alloc{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    alloc.allocationSize = memReq.size;
    alloc.memoryTypeIndex = FindMemoryTypeLocal(m_PhysicalDevice, memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(m_Device, &alloc, nullptr, &m_HiZMemory) != VK_SUCCESS) {
        DestroyHiZPyramidResources();
        return false;
    }
    vkBindImageMemory(m_Device, m_HiZImage, m_HiZMemory, 0);

    VkImageViewCreateInfo fullViewInfo{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    fullViewInfo.image = m_HiZImage;
    fullViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    fullViewInfo.format = VK_FORMAT_R32_SFLOAT;
    fullViewInfo.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, mipCount, 0, 1 };
    if (vkCreateImageView(m_Device, &fullViewInfo, nullptr, &m_HiZFullView) != VK_SUCCESS) {
        DestroyHiZPyramidResources();
        return false;
    }

    m_HiZMipViews.resize(mipCount, VK_NULL_HANDLE);
    for (uint32_t m = 0; m < mipCount; ++m) {
        VkImageViewCreateInfo mipViewInfo = fullViewInfo;
        mipViewInfo.subresourceRange.baseMipLevel = m;
        mipViewInfo.subresourceRange.levelCount = 1;
        if (vkCreateImageView(m_Device, &mipViewInfo, nullptr, &m_HiZMipViews[m]) != VK_SUCCESS) {
            DestroyHiZPyramidResources();
            return false;
        }
    }

    m_HiZWidth = hiZW;
    m_HiZHeight = hiZH;
    m_HiZMipCount = mipCount;
    m_HiZValid = false;

    // Initialize all Hi-Z mip levels to VK_IMAGE_LAYOUT_GENERAL for compute read/write
    std::vector<VkImageMemoryBarrier> hizBarriers(1);
    hizBarriers[0].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    hizBarriers[0].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    hizBarriers[0].newLayout = VK_IMAGE_LAYOUT_GENERAL;
    hizBarriers[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    hizBarriers[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    hizBarriers[0].image = m_HiZImage;
    hizBarriers[0].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, mipCount, 0, 1 };
    hizBarriers[0].dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    SubmitImageBarriersOneTime(m_Device, m_CommandPool, m_GraphicsQueue,
                               VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                               hizBarriers);

    RefreshHiZDescriptorSets();
    return true;
}

void VulkanDevice::RefreshHiZDescriptorSets() {
    if (!m_Device || !m_HiZDescriptorPool || !m_HdrDepth.view || !m_HiZFullView || m_HiZMipViews.empty()) return;
    VkSampler srcSamp = m_HiZSampler ? m_HiZSampler : m_PostNearestSampler;
    if (!srcSamp) return;

    std::vector<VkDescriptorImageInfo> imgInfos;
    imgInfos.reserve(MAX_HIZ_MIPS * 2 + MAX_FRAMES_IN_FLIGHT);
    std::vector<VkWriteDescriptorSet> writes;
    writes.reserve(MAX_HIZ_MIPS * 2 + MAX_FRAMES_IN_FLIGHT * 4);

    for (uint32_t m = 0; m < m_HiZMipCount && m < m_HiZGenSets.size(); ++m) {
        const VkImageView srcView = (m == 0) ? m_HdrDepth.view : m_HiZMipViews[m - 1];
        const VkImageLayout srcLayout = (m == 0) ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
        imgInfos.push_back({ srcSamp, srcView, srcLayout });
        const VkDescriptorImageInfo* pSrc = &imgInfos.back();
        imgInfos.push_back({ VK_NULL_HANDLE, m_HiZMipViews[m], VK_IMAGE_LAYOUT_GENERAL });
        const VkDescriptorImageInfo* pDst = &imgInfos.back();

        VkWriteDescriptorSet w0{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w0.dstSet = m_HiZGenSets[m];
        w0.dstBinding = 0;
        w0.descriptorCount = 1;
        w0.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w0.pImageInfo = pSrc;
        writes.push_back(w0);

        VkWriteDescriptorSet w1{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w1.dstSet = m_HiZGenSets[m];
        w1.dstBinding = 1;
        w1.descriptorCount = 1;
        w1.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        w1.pImageInfo = pDst;
        writes.push_back(w1);
    }

    imgInfos.push_back({ srcSamp, m_HiZFullView, VK_IMAGE_LAYOUT_GENERAL });
    const VkDescriptorImageInfo* pHiZTex = &imgInfos.back();
    std::vector<VkDescriptorBufferInfo> bufInfos;
    bufInfos.reserve(MAX_FRAMES_IN_FLIGHT * 4);

    for (size_t f = 0; f < m_HiZCullSets.size() && f < MAX_FRAMES_IN_FLIGHT; ++f) {
        if (!m_HiZCullInputBuffers[f] || !m_IndirectCmdBuffers[f] || !m_HiZStatsBuffers[f]) continue;

        bufInfos.push_back({ m_HiZCullInputBuffers[f], 0, sizeof(VulkanHiZCullSSBO) });
        const VkDescriptorBufferInfo* pIn = &bufInfos.back();
        bufInfos.push_back({ m_IndirectCmdBuffers[f], 0, VULKAN_MAX_INDIRECT_BATCHES * sizeof(VkDrawIndexedIndirectCommand) });
        const VkDescriptorBufferInfo* pOut = &bufInfos.back();
        bufInfos.push_back({ m_HiZStatsBuffers[f], 0, 8u });
        const VkDescriptorBufferInfo* pSt = &bufInfos.back();

        VkWriteDescriptorSet wIn{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        wIn.dstSet = m_HiZCullSets[f]; wIn.dstBinding = 0; wIn.descriptorCount = 1;
        wIn.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wIn.pBufferInfo = pIn;
        writes.push_back(wIn);

        VkWriteDescriptorSet wImg{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        wImg.dstSet = m_HiZCullSets[f]; wImg.dstBinding = 1; wImg.descriptorCount = 1;
        wImg.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; wImg.pImageInfo = pHiZTex;
        writes.push_back(wImg);

        VkWriteDescriptorSet wOut{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        wOut.dstSet = m_HiZCullSets[f]; wOut.dstBinding = 2; wOut.descriptorCount = 1;
        wOut.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wOut.pBufferInfo = pOut;
        writes.push_back(wOut);

        VkWriteDescriptorSet wSt{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        wSt.dstSet = m_HiZCullSets[f]; wSt.dstBinding = 3; wSt.descriptorCount = 1;
        wSt.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wSt.pBufferInfo = pSt;
        writes.push_back(wSt);

        if (f < m_VisibleInstanceIdsBuffers.size() && m_VisibleInstanceIdsBuffers[f] != VK_NULL_HANDLE) {
            bufInfos.push_back({ m_VisibleInstanceIdsBuffers[f], 0, VULKAN_MAX_GPU_CULL_ITEMS * sizeof(uint32_t) });
            const VkDescriptorBufferInfo* pVis = &bufInfos.back();
            VkWriteDescriptorSet wVis{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            wVis.dstSet = m_HiZCullSets[f]; wVis.dstBinding = 4; wVis.descriptorCount = 1;
            wVis.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wVis.pBufferInfo = pVis;
            writes.push_back(wVis);
        }
    }

    for (size_t f = 0; f < m_MeshletCullSets.size() && f < MAX_FRAMES_IN_FLIGHT; ++f) {
        if (!m_MeshletCullSets[f]) continue;
        VkWriteDescriptorSet wMeshHiZ{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        wMeshHiZ.dstSet = m_MeshletCullSets[f];
        wMeshHiZ.dstBinding = 3;
        wMeshHiZ.descriptorCount = 1;
        wMeshHiZ.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        wMeshHiZ.pImageInfo = pHiZTex;
        writes.push_back(wMeshHiZ);
    }

    if (!writes.empty()) {
        vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    }
}

void VulkanDevice::DestroyHiZComputePipelines() {
    if (!m_Device) return;
    if (m_HiZGenPipeline)        { vkDestroyPipeline(m_Device, m_HiZGenPipeline, nullptr); m_HiZGenPipeline = VK_NULL_HANDLE; }
    if (m_HiZCullPipeline)       { vkDestroyPipeline(m_Device, m_HiZCullPipeline, nullptr); m_HiZCullPipeline = VK_NULL_HANDLE; }
    if (m_HiZGenPipelineLayout)  { vkDestroyPipelineLayout(m_Device, m_HiZGenPipelineLayout, nullptr); m_HiZGenPipelineLayout = VK_NULL_HANDLE; }
    if (m_HiZCullPipelineLayout) { vkDestroyPipelineLayout(m_Device, m_HiZCullPipelineLayout, nullptr); m_HiZCullPipelineLayout = VK_NULL_HANDLE; }
    if (m_HiZGenSetLayout)       { vkDestroyDescriptorSetLayout(m_Device, m_HiZGenSetLayout, nullptr); m_HiZGenSetLayout = VK_NULL_HANDLE; }
    if (m_HiZCullSetLayout)      { vkDestroyDescriptorSetLayout(m_Device, m_HiZCullSetLayout, nullptr); m_HiZCullSetLayout = VK_NULL_HANDLE; }
    if (m_HiZDescriptorPool)     { vkDestroyDescriptorPool(m_Device, m_HiZDescriptorPool, nullptr); m_HiZDescriptorPool = VK_NULL_HANDLE; }
    if (m_HiZSampler)            { vkDestroySampler(m_Device, m_HiZSampler, nullptr); m_HiZSampler = VK_NULL_HANDLE; }
    m_HiZGenSets.clear();
    m_HiZCullSets.clear();

    for (size_t f = 0; f < m_HiZCullInputBuffers.size(); ++f) {
        if (m_HiZCullInputMapped[f] && m_HiZCullInputMemories[f]) vkUnmapMemory(m_Device, m_HiZCullInputMemories[f]);
        if (m_HiZCullInputBuffers[f])  vkDestroyBuffer(m_Device, m_HiZCullInputBuffers[f], nullptr);
        if (m_HiZCullInputMemories[f]) vkFreeMemory(m_Device, m_HiZCullInputMemories[f], nullptr);
        if (m_IndirectCmdBuffers[f])   vkDestroyBuffer(m_Device, m_IndirectCmdBuffers[f], nullptr);
        if (m_IndirectCmdMemories[f])  vkFreeMemory(m_Device, m_IndirectCmdMemories[f], nullptr);
        if (m_HiZStatsMapped[f] && m_HiZStatsMemories[f]) vkUnmapMemory(m_Device, m_HiZStatsMemories[f]);
        if (m_HiZStatsBuffers[f])      vkDestroyBuffer(m_Device, m_HiZStatsBuffers[f], nullptr);
        if (m_HiZStatsMemories[f])     vkFreeMemory(m_Device, m_HiZStatsMemories[f], nullptr);
    }
    m_HiZCullInputBuffers.clear(); m_HiZCullInputMemories.clear(); m_HiZCullInputMapped.clear();
    m_IndirectCmdBuffers.clear(); m_IndirectCmdMemories.clear();
    m_HiZStatsBuffers.clear(); m_HiZStatsMemories.clear(); m_HiZStatsMapped.clear();
    m_HiZSubmittedItemCounts.clear();
}

bool VulkanDevice::CreateHiZComputePipelines() {
    DestroyHiZComputePipelines();
    if (!m_Device) return false;

    VkSamplerCreateInfo sInfo{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    sInfo.magFilter = VK_FILTER_NEAREST;
    sInfo.minFilter = VK_FILTER_NEAREST;
    sInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sInfo.maxLod = 12.0f;
    if (vkCreateSampler(m_Device, &sInfo, nullptr, &m_HiZSampler) != VK_SUCCESS) {
        return false;
    }

    // 1. HiZGen layout (0: sampler2D, 1: r32f image2D) + 16-byte push constant
    {
        std::array<VkDescriptorSetLayoutBinding, 2> b{};
        b[0] = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[1] = { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        VkDescriptorSetLayoutCreateInfo dsl{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        dsl.bindingCount = 2; dsl.pBindings = b.data();
        if (vkCreateDescriptorSetLayout(m_Device, &dsl, nullptr, &m_HiZGenSetLayout) != VK_SUCCESS) {
            DestroyHiZComputePipelines(); return false;
        }
        VkPushConstantRange pr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 16 };
        VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        pl.setLayoutCount = 1; pl.pSetLayouts = &m_HiZGenSetLayout;
        pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &pr;
        if (vkCreatePipelineLayout(m_Device, &pl, nullptr, &m_HiZGenPipelineLayout) != VK_SUCCESS) {
            DestroyHiZComputePipelines(); return false;
        }
    }

    // 2. HiZCull layout (0: input SSBO, 1: sampler2D HiZ pyramid, 2: indirect cmd SSBO, 3: stats SSBO, 4: visible IDs SSBO)
    {
        std::array<VkDescriptorSetLayoutBinding, 5> b{};
        b[0] = { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[1] = { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[2] = { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[3] = { 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[4] = { 4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        VkDescriptorSetLayoutCreateInfo dsl{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        dsl.bindingCount = 5; dsl.pBindings = b.data();
        if (vkCreateDescriptorSetLayout(m_Device, &dsl, nullptr, &m_HiZCullSetLayout) != VK_SUCCESS) {
            DestroyHiZComputePipelines(); return false;
        }
        VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        pl.setLayoutCount = 1; pl.pSetLayouts = &m_HiZCullSetLayout;
        if (vkCreatePipelineLayout(m_Device, &pl, nullptr, &m_HiZCullPipelineLayout) != VK_SUCCESS) {
            DestroyHiZComputePipelines(); return false;
        }
    }

    // 3. Descriptor pool & sets
    {
        std::array<VkDescriptorPoolSize, 3> ps = {{
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MAX_HIZ_MIPS + static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT) },
            { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,          MAX_HIZ_MIPS },
            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT) * 6u }
        }};
        VkDescriptorPoolCreateInfo pi{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
        pi.maxSets = MAX_HIZ_MIPS + static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT);
        pi.poolSizeCount = static_cast<uint32_t>(ps.size());
        pi.pPoolSizes = ps.data();
        if (vkCreateDescriptorPool(m_Device, &pi, nullptr, &m_HiZDescriptorPool) != VK_SUCCESS) {
            DestroyHiZComputePipelines(); return false;
        }

        m_HiZGenSets.resize(MAX_HIZ_MIPS, VK_NULL_HANDLE);
        std::vector<VkDescriptorSetLayout> genLayouts(MAX_HIZ_MIPS, m_HiZGenSetLayout);
        VkDescriptorSetAllocateInfo ai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        ai.descriptorPool = m_HiZDescriptorPool;
        ai.descriptorSetCount = MAX_HIZ_MIPS;
        ai.pSetLayouts = genLayouts.data();
        if (vkAllocateDescriptorSets(m_Device, &ai, m_HiZGenSets.data()) != VK_SUCCESS) {
            DestroyHiZComputePipelines(); return false;
        }

        m_HiZCullSets.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
        std::vector<VkDescriptorSetLayout> cullLayouts(MAX_FRAMES_IN_FLIGHT, m_HiZCullSetLayout);
        ai.descriptorSetCount = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT);
        ai.pSetLayouts = cullLayouts.data();
        if (vkAllocateDescriptorSets(m_Device, &ai, m_HiZCullSets.data()) != VK_SUCCESS) {
            DestroyHiZComputePipelines(); return false;
        }
    }

    // 4. Per-frame compute buffers
    m_HiZCullInputBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_HiZCullInputMemories.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_HiZCullInputMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_IndirectCmdBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_IndirectCmdMemories.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_HiZStatsBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_HiZStatsMemories.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_HiZStatsMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_HiZSubmittedItemCounts.resize(MAX_FRAMES_IN_FLIGHT, 0u);

    for (size_t f = 0; f < MAX_FRAMES_IN_FLIGHT; ++f) {
        if (!CreateBuffer(sizeof(VulkanHiZCullSSBO), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_HiZCullInputBuffers[f], m_HiZCullInputMemories[f]) ||
            !CreateBuffer(VULKAN_MAX_INDIRECT_BATCHES * sizeof(VkDrawIndexedIndirectCommand),
                          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                          m_IndirectCmdBuffers[f], m_IndirectCmdMemories[f]) ||
            !CreateBuffer(16u, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_HiZStatsBuffers[f], m_HiZStatsMemories[f])) {
            DestroyHiZComputePipelines(); return false;
        }
        vkMapMemory(m_Device, m_HiZCullInputMemories[f], 0, sizeof(VulkanHiZCullSSBO), 0, &m_HiZCullInputMapped[f]);
        std::memset(m_HiZCullInputMapped[f], 0, sizeof(VulkanHiZCullSSBO));
        vkMapMemory(m_Device, m_HiZStatsMemories[f], 0, 16u, 0, &m_HiZStatsMapped[f]);
        std::memset(m_HiZStatsMapped[f], 0, 16u);
    }

    // 5. Compute Pipelines (HiZGen_CS & HiZCull_CS)
    auto buildComp = [&](const uint32_t* words, size_t bytes, VkPipelineLayout layout) -> VkPipeline {
        VkShaderModule mod = CreateShaderModule(words, bytes);
        if (!mod) return VK_NULL_HANDLE;
        VkComputePipelineCreateInfo cpi{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
        cpi.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cpi.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cpi.stage.module = mod;
        cpi.stage.pName = "main";
        cpi.layout = layout;
        VkPipeline outPipe = VK_NULL_HANDLE;
        if (vkCreateComputePipelines(m_Device, VK_NULL_HANDLE, 1, &cpi, nullptr, &outPipe) != VK_SUCCESS) {
            outPipe = VK_NULL_HANDLE;
        }
        vkDestroyShaderModule(m_Device, mod, nullptr);
        return outPipe;
    };

    m_HiZGenPipeline  = buildComp(Shaders::kShader_HiZGen_CS,  sizeof(Shaders::kShader_HiZGen_CS),  m_HiZGenPipelineLayout);
    m_HiZCullPipeline = buildComp(Shaders::kShader_HiZCull_CS, sizeof(Shaders::kShader_HiZCull_CS), m_HiZCullPipelineLayout);
    if (!m_HiZGenPipeline || !m_HiZCullPipeline) {
        DestroyHiZComputePipelines();
        return false;
    }

    RefreshHiZDescriptorSets();
    return true;
}

void VulkanDevice::DestroyPostProcessResources() {
    DestroyHiZPyramidResources();
    if (!m_Device) return;
    if (m_HdrDecalFramebuffer) {
        vkDestroyFramebuffer(m_Device, m_HdrDecalFramebuffer, nullptr);
        m_HdrDecalFramebuffer = VK_NULL_HANDLE;
    }
    if (m_WaterFramebuffer) {
        vkDestroyFramebuffer(m_Device, m_WaterFramebuffer, nullptr);
        m_WaterFramebuffer = VK_NULL_HANDLE;
    }
    if (m_HdrFramebuffer) {
        vkDestroyFramebuffer(m_Device, m_HdrFramebuffer, nullptr);
        m_HdrFramebuffer = VK_NULL_HANDLE;
    }
    if (m_DepthPrePassFramebuffer) {
        vkDestroyFramebuffer(m_Device, m_DepthPrePassFramebuffer, nullptr);
        m_DepthPrePassFramebuffer = VK_NULL_HANDLE;
    }
    for (uint32_t m = 0; m < BLOOM_MIP_COUNT; ++m) {
        if (m_BloomUpFramebuffers[m]) {
            vkDestroyFramebuffer(m_Device, m_BloomUpFramebuffers[m], nullptr);
            m_BloomUpFramebuffers[m] = VK_NULL_HANDLE;
        }
        DestroyPostImage(m_BloomMips[m]);
    }
    DestroyPostImage(m_TaaHistory[1]);
    DestroyPostImage(m_TaaHistory[0]);
    DestroyPostImage(m_SsgiHistory[1]);
    DestroyPostImage(m_SsgiHistory[0]);
    DestroyPostImage(m_SsgiRaw);
    DestroyPostImage(m_SsrHistory[1]);
    DestroyPostImage(m_SsrHistory[0]);
    DestroyPostImage(m_SsrRaw);
    DestroyPostImage(m_SsaoBlur);
    DestroyPostImage(m_SsaoRaw);
    DestroyPostImage(m_HdrDepth);
    DestroyPostImage(m_HdrVelocity);
    DestroyPostImage(m_HdrNormal);
    DestroyPostImage(m_HdrColor);
    m_TaaHistoryValid = false;
    m_SsrHistoryValid = false;
    m_SsgiHistoryValid = false;
    m_VolumetricHistoryValid = false;
    m_HasPrevCamera = false;
}

bool VulkanDevice::CreatePostProcessResources() {
    if (!m_Device || !m_DepthPrePassRenderPass || !m_HdrRenderPass || !m_WaterRenderPass || !m_PostColorRenderPass || !m_BloomAddRenderPass) return false;
    DestroyPostProcessResources();

    const uint32_t dispW = std::max(1u, m_SwapChainExtent.width);
    const uint32_t dispH = std::max(1u, m_SwapChainExtent.height);
    const float clampedScale = std::clamp(m_FsrRenderScale, 0.30f, 1.0f);
    const uint32_t w = std::max(1u, static_cast<uint32_t>(std::lround(static_cast<float>(dispW) * clampedScale)));
    const uint32_t h = std::max(1u, static_cast<uint32_t>(std::lround(static_cast<float>(dispH) * clampedScale)));
    m_HdrRenderWidth = w;
    m_HdrRenderHeight = h;
    const uint32_t halfW = std::max(1u, w / 2u);
    const uint32_t halfH = std::max(1u, h / 2u);

    const VkImageUsageFlags colorUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT;
    if (!CreatePostImage(w, h, VK_FORMAT_R16G16B16A16_SFLOAT, colorUsage, VK_IMAGE_ASPECT_COLOR_BIT, VK_NULL_HANDLE, m_HdrColor) ||
        !CreatePostImage(w, h, VK_FORMAT_R16G16B16A16_SFLOAT, colorUsage, VK_IMAGE_ASPECT_COLOR_BIT, VK_NULL_HANDLE, m_HdrNormal) ||
        !CreatePostImage(w, h, VK_FORMAT_R16G16_SFLOAT, colorUsage, VK_IMAGE_ASPECT_COLOR_BIT, VK_NULL_HANDLE, m_HdrVelocity) ||
        !CreatePostImage(w, h, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                         VK_IMAGE_ASPECT_DEPTH_BIT, VK_NULL_HANDLE, m_HdrDepth) ||
        !CreatePostImage(w, h, VK_FORMAT_R16G16B16A16_SFLOAT, colorUsage, VK_IMAGE_ASPECT_COLOR_BIT, m_PostColorRenderPass, m_TaaHistory[0]) ||
        !CreatePostImage(w, h, VK_FORMAT_R16G16B16A16_SFLOAT, colorUsage, VK_IMAGE_ASPECT_COLOR_BIT, m_PostColorRenderPass, m_TaaHistory[1])) {
        DestroyPostProcessResources();
        return false;
    }

    std::array<VkImageView, 4> hdrViews = { m_HdrColor.view, m_HdrNormal.view, m_HdrVelocity.view, m_HdrDepth.view };
    VkFramebufferCreateInfo hdrFb{ VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
    hdrFb.renderPass = m_HdrRenderPass;
    hdrFb.attachmentCount = static_cast<uint32_t>(hdrViews.size());
    hdrFb.pAttachments = hdrViews.data();
    hdrFb.width = w;
    hdrFb.height = h;
    hdrFb.layers = 1;
    if (vkCreateFramebuffer(m_Device, &hdrFb, nullptr, &m_HdrFramebuffer) != VK_SUCCESS) {
        DestroyPostProcessResources();
        return false;
    }

    {
        VkFramebufferCreateInfo preFb{ VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
        preFb.renderPass = m_DepthPrePassRenderPass;
        preFb.attachmentCount = 1;
        preFb.pAttachments = &m_HdrDepth.view;
        preFb.width = w;
        preFb.height = h;
        preFb.layers = 1;
        if (vkCreateFramebuffer(m_Device, &preFb, nullptr, &m_DepthPrePassFramebuffer) != VK_SUCCESS) {
            DestroyPostProcessResources();
            return false;
        }
    }

    {
        VkFramebufferCreateInfo waterFb = hdrFb;
        waterFb.renderPass = m_WaterRenderPass;
        if (vkCreateFramebuffer(m_Device, &waterFb, nullptr, &m_WaterFramebuffer) != VK_SUCCESS) {
            DestroyPostProcessResources();
            return false;
        }
    }

    {
        VkFramebufferCreateInfo decFb{ VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
        decFb.renderPass = m_BloomAddRenderPass;
        decFb.attachmentCount = 1;
        decFb.pAttachments = &m_HdrColor.view;
        decFb.width = w;
        decFb.height = h;
        decFb.layers = 1;
        if (vkCreateFramebuffer(m_Device, &decFb, nullptr, &m_HdrDecalFramebuffer) != VK_SUCCESS) {
            DestroyPostProcessResources();
            return false;
        }
    }
    RefreshDecalMaterialSets();
    RefreshWaterMaterialSets();

    const VkImageUsageFlags ssgiUsage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (!CreatePostImage(halfW, halfH, VK_FORMAT_R16G16B16A16_SFLOAT, colorUsage, VK_IMAGE_ASPECT_COLOR_BIT, m_PostColorRenderPass, m_SsaoRaw) ||
        !CreatePostImage(halfW, halfH, VK_FORMAT_R16G16B16A16_SFLOAT, colorUsage, VK_IMAGE_ASPECT_COLOR_BIT, m_PostColorRenderPass, m_SsaoBlur) ||
        !CreatePostImage(halfW, halfH, VK_FORMAT_R16G16B16A16_SFLOAT, colorUsage, VK_IMAGE_ASPECT_COLOR_BIT, m_PostColorRenderPass, m_SsrRaw) ||
        !CreatePostImage(halfW, halfH, VK_FORMAT_R16G16B16A16_SFLOAT, colorUsage, VK_IMAGE_ASPECT_COLOR_BIT, m_PostColorRenderPass, m_SsrHistory[0]) ||
        !CreatePostImage(halfW, halfH, VK_FORMAT_R16G16B16A16_SFLOAT, colorUsage, VK_IMAGE_ASPECT_COLOR_BIT, m_PostColorRenderPass, m_SsrHistory[1]) ||
        !CreatePostImage(halfW, halfH, VK_FORMAT_R16G16B16A16_SFLOAT, ssgiUsage,  VK_IMAGE_ASPECT_COLOR_BIT, VK_NULL_HANDLE, m_SsgiRaw) ||
        !CreatePostImage(halfW, halfH, VK_FORMAT_R16G16B16A16_SFLOAT, ssgiUsage,  VK_IMAGE_ASPECT_COLOR_BIT, VK_NULL_HANDLE, m_SsgiHistory[0]) ||
        !CreatePostImage(halfW, halfH, VK_FORMAT_R16G16B16A16_SFLOAT, ssgiUsage,  VK_IMAGE_ASPECT_COLOR_BIT, VK_NULL_HANDLE, m_SsgiHistory[1])) {
        DestroyPostProcessResources();
        return false;
    }

    for (uint32_t m = 0; m < BLOOM_MIP_COUNT; ++m) {
        const uint32_t bw = std::max(1u, halfW >> m);
        const uint32_t bh = std::max(1u, halfH >> m);
        if (!CreatePostImage(bw, bh, VK_FORMAT_R16G16B16A16_SFLOAT, colorUsage, VK_IMAGE_ASPECT_COLOR_BIT, m_PostColorRenderPass, m_BloomMips[m])) {
            DestroyPostProcessResources();
            return false;
        }
        VkFramebufferCreateInfo upFb{ VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
        upFb.renderPass = m_BloomAddRenderPass;
        upFb.attachmentCount = 1;
        upFb.pAttachments = &m_BloomMips[m].view;
        upFb.width = bw;
        upFb.height = bh;
        upFb.layers = 1;
        if (vkCreateFramebuffer(m_Device, &upFb, nullptr, &m_BloomUpFramebuffers[m]) != VK_SUCCESS) {
            DestroyPostProcessResources();
            return false;
        }
    }

    // Transition all offscreen images into a well-defined SHADER_READ_ONLY layout on creation
    std::vector<VkImageMemoryBarrier> barriers;
    auto pushBarrier = [&](VkImage img, VkImageAspectFlags aspect, VkImageLayout newLayout) {
        VkImageMemoryBarrier b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        b.newLayout = newLayout;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = img;
        b.subresourceRange = { aspect, 0, 1, 0, 1 };
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        barriers.push_back(b);
    };
    pushBarrier(m_HdrColor.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    pushBarrier(m_HdrNormal.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    pushBarrier(m_HdrVelocity.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    pushBarrier(m_HdrDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    pushBarrier(m_TaaHistory[0].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    pushBarrier(m_TaaHistory[1].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    pushBarrier(m_SsaoRaw.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    pushBarrier(m_SsaoBlur.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    pushBarrier(m_SsrRaw.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    pushBarrier(m_SsrHistory[0].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    pushBarrier(m_SsrHistory[1].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    pushBarrier(m_SsgiRaw.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    pushBarrier(m_SsgiHistory[0].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    pushBarrier(m_SsgiHistory[1].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    for (uint32_t m = 0; m < BLOOM_MIP_COUNT; ++m) {
        pushBarrier(m_BloomMips[m].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    SubmitImageBarriersOneTime(m_Device, m_CommandPool, m_GraphicsQueue,
                               VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                               barriers);
    if (!CreateHiZPyramidResources()) {
        DestroyPostProcessResources();
        return false;
    }
    return true;
}

bool VulkanDevice::CreateIblResources() {
    if (!m_Device || !m_PhysicalDevice) return false;
    DestroyIblResources();

    auto createCubeImage = [&](uint32_t size, uint32_t mips, VkImage& outImg, VkDeviceMemory& outMem) -> bool {
        VkImageCreateInfo info{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
        info.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        info.extent = { size, size, 1 };
        info.mipLevels = mips;
        info.arrayLayers = 6;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkCreateImage(m_Device, &info, nullptr, &outImg) != VK_SUCCESS) return false;

        VkMemoryRequirements memReq{};
        vkGetImageMemoryRequirements(m_Device, outImg, &memReq);
        VkMemoryAllocateInfo alloc{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        alloc.allocationSize = memReq.size;
        alloc.memoryTypeIndex = FindMemoryTypeLocal(m_PhysicalDevice, memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vkAllocateMemory(m_Device, &alloc, nullptr, &outMem) != VK_SUCCESS) return false;
        vkBindImageMemory(m_Device, outImg, outMem, 0);
        return true;
    };

    if (!createCubeImage(IBL_ENV_SIZE, IBL_MIP_COUNT, m_IblEnvImage, m_IblEnvMemory) ||
        !createCubeImage(LOCAL_PROBE_ENV_SIZE, IBL_MIP_COUNT, m_LocalProbeEnvImage, m_LocalProbeEnvMemory) ||
        !createCubeImage(1, 1, m_IblDummyCubeImage, m_IblDummyCubeMemory)) {
        DestroyIblResources();
        return false;
    }

    // 128x128 Depth Attachment for live 6-face Local Reflection Probe scene capture
    {
        VkImageCreateInfo dInfo{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
        dInfo.imageType = VK_IMAGE_TYPE_2D;
        dInfo.format = m_DepthFormat;
        dInfo.extent = { LOCAL_PROBE_ENV_SIZE, LOCAL_PROBE_ENV_SIZE, 1 };
        dInfo.mipLevels = 1;
        dInfo.arrayLayers = 1;
        dInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        dInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        dInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        dInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        dInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkCreateImage(m_Device, &dInfo, nullptr, &m_LocalProbeDepthImage) != VK_SUCCESS) {
            DestroyIblResources();
            return false;
        }
        VkMemoryRequirements memReq{};
        vkGetImageMemoryRequirements(m_Device, m_LocalProbeDepthImage, &memReq);
        VkMemoryAllocateInfo alloc{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        alloc.allocationSize = memReq.size;
        alloc.memoryTypeIndex = FindMemoryTypeLocal(m_PhysicalDevice, memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vkAllocateMemory(m_Device, &alloc, nullptr, &m_LocalProbeDepthMemory) != VK_SUCCESS) {
            DestroyIblResources();
            return false;
        }
        vkBindImageMemory(m_Device, m_LocalProbeDepthImage, m_LocalProbeDepthMemory, 0);

        VkImageViewCreateInfo dvi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        dvi.image = m_LocalProbeDepthImage;
        dvi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        dvi.format = m_DepthFormat;
        dvi.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
        if (vkCreateImageView(m_Device, &dvi, nullptr, &m_LocalProbeDepthView) != VK_SUCCESS) {
            DestroyIblResources();
            return false;
        }
    }

    auto createCubeView = [&](VkImage img, uint32_t baseMip, uint32_t mipCount, VkImageView& outView) -> bool {
        VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vi.image = img;
        vi.viewType = VK_IMAGE_VIEW_TYPE_CUBE;
        vi.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, baseMip, mipCount, 0, 6 };
        return vkCreateImageView(m_Device, &vi, nullptr, &outView) == VK_SUCCESS;
    };

    if (!createCubeView(m_IblEnvImage, 0, IBL_MIP_COUNT, m_IblFullCubeView) ||
        !createCubeView(m_IblEnvImage, 0, 1, m_IblBaseCubeView) ||
        !createCubeView(m_LocalProbeEnvImage, 0, IBL_MIP_COUNT, m_LocalProbeFullCubeView) ||
        !createCubeView(m_LocalProbeEnvImage, 0, 1, m_LocalProbeBaseCubeView) ||
        !createCubeView(m_IblDummyCubeImage, 0, 1, m_IblDummyCubeView)) {
        DestroyIblResources();
        return false;
    }

    // Offscreen 1-color IBL bake render pass (ends in SHADER_READ_ONLY_OPTIMAL per face)
    {
        VkAttachmentDescription colorAtt{};
        colorAtt.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        colorAtt.samples = VK_SAMPLE_COUNT_1_BIT;
        colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        colorAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        colorAtt.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        colorAtt.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        VkAttachmentReference colorRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &colorRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        deps[0].dstSubpass = 0;
        deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        deps[0].dependencyFlags = 0;

        deps[1].srcSubpass = 0;
        deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        deps[1].dependencyFlags = 0;

        VkRenderPassCreateInfo rpInfo{ VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO };
        rpInfo.attachmentCount = 1;
        rpInfo.pAttachments = &colorAtt;
        rpInfo.subpassCount = 1;
        rpInfo.pSubpasses = &sub;
        rpInfo.dependencyCount = static_cast<uint32_t>(deps.size());
        rpInfo.pDependencies = deps.data();
        if (vkCreateRenderPass(m_Device, &rpInfo, nullptr, &m_IblRenderPass) != VK_SUCCESS) {
            DestroyIblResources();
            return false;
        }
    }

    // Offscreen 1-color + 1-depth Render Pass for live 128x128 Local Reflection Probe face capture
    {
        std::array<VkAttachmentDescription, 2> atts{};
        atts[0].format = VK_FORMAT_R16G16B16A16_SFLOAT;
        atts[0].samples = VK_SAMPLE_COUNT_1_BIT;
        atts[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        atts[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        atts[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        atts[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        atts[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        atts[1].format = m_DepthFormat;
        atts[1].samples = VK_SAMPLE_COUNT_1_BIT;
        atts[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        atts[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        atts[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        atts[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

        VkAttachmentReference colorRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkAttachmentReference depthRef{ 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &colorRef;
        sub.pDepthStencilAttachment = &depthRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        deps[0].dstSubpass = 0;
        deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
        deps[0].dependencyFlags = 0;

        deps[1].srcSubpass = 0;
        deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
        deps[1].dependencyFlags = 0;

        VkRenderPassCreateInfo rpInfo{ VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO };
        rpInfo.attachmentCount = static_cast<uint32_t>(atts.size());
        rpInfo.pAttachments = atts.data();
        rpInfo.subpassCount = 1;
        rpInfo.pSubpasses = &sub;
        rpInfo.dependencyCount = static_cast<uint32_t>(deps.size());
        rpInfo.pDependencies = deps.data();
        if (vkCreateRenderPass(m_Device, &rpInfo, nullptr, &m_LocalProbeCaptureRenderPass) != VK_SUCCESS) {
            DestroyIblResources();
            return false;
        }
    }

    for (uint32_t mip = 0; mip < IBL_MIP_COUNT; ++mip) {
        const uint32_t dim = std::max(1u, IBL_ENV_SIZE >> mip);
        const uint32_t localDim = std::max(1u, LOCAL_PROBE_ENV_SIZE >> mip);
        for (uint32_t face = 0; face < 6; ++face) {
            VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
            vi.image = m_IblEnvImage;
            vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
            vi.format = VK_FORMAT_R16G16B16A16_SFLOAT;
            vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, mip, 1, face, 1 };
            if (vkCreateImageView(m_Device, &vi, nullptr, &m_IblFaceViews[mip][face]) != VK_SUCCESS) {
                DestroyIblResources();
                return false;
            }
            VkFramebufferCreateInfo fb{ VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
            fb.renderPass = m_IblRenderPass;
            fb.attachmentCount = 1;
            fb.pAttachments = &m_IblFaceViews[mip][face];
            fb.width = dim;
            fb.height = dim;
            fb.layers = 1;
            if (vkCreateFramebuffer(m_Device, &fb, nullptr, &m_IblFaceFramebuffers[mip][face]) != VK_SUCCESS) {
                DestroyIblResources();
                return false;
            }

            // Local Reflection Probe face views & framebuffers (mip 0 = 3D capture w/ depth; mips 1..4 = GGX prefilter)
            VkImageViewCreateInfo lvi = vi;
            lvi.image = m_LocalProbeEnvImage;
            if (vkCreateImageView(m_Device, &lvi, nullptr, &m_LocalProbeFaceViews[mip][face]) != VK_SUCCESS) {
                DestroyIblResources();
                return false;
            }
            if (mip == 0) {
                std::array<VkImageView, 2> capAtts = { m_LocalProbeFaceViews[0][face], m_LocalProbeDepthView };
                VkFramebufferCreateInfo capFb{ VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
                capFb.renderPass = m_LocalProbeCaptureRenderPass;
                capFb.attachmentCount = static_cast<uint32_t>(capAtts.size());
                capFb.pAttachments = capAtts.data();
                capFb.width = localDim;
                capFb.height = localDim;
                capFb.layers = 1;
                if (vkCreateFramebuffer(m_Device, &capFb, nullptr, &m_LocalProbeCaptureFramebuffers[face]) != VK_SUCCESS) {
                    DestroyIblResources();
                    return false;
                }
            } else {
                VkFramebufferCreateInfo pfFb{ VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
                pfFb.renderPass = m_IblRenderPass;
                pfFb.attachmentCount = 1;
                pfFb.pAttachments = &m_LocalProbeFaceViews[mip][face];
                pfFb.width = localDim;
                pfFb.height = localDim;
                pfFb.layers = 1;
                if (vkCreateFramebuffer(m_Device, &pfFb, nullptr, &m_LocalProbePrefilterFramebuffers[mip][face]) != VK_SUCCESS) {
                    DestroyIblResources();
                    return false;
                }
            }
        }
    }

    // IBL Descriptor Set Layout: 0 = SceneUBO, 1 = samplerCube u_BaseCube
    {
        std::array<VkDescriptorSetLayoutBinding, 2> bindings{};
        bindings[0].binding = 0;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        bindings[0].descriptorCount = 1;
        bindings[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

        bindings[1].binding = 1;
        bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[1].descriptorCount = 1;
        bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

        VkDescriptorSetLayoutCreateInfo info{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        info.bindingCount = static_cast<uint32_t>(bindings.size());
        info.pBindings = bindings.data();
        if (vkCreateDescriptorSetLayout(m_Device, &info, nullptr, &m_IblSetLayout) != VK_SUCCESS) {
            DestroyIblResources();
            return false;
        }

        VkPushConstantRange pushRange{};
        pushRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        pushRange.offset = 0;
        pushRange.size = sizeof(Vec4);

        VkPipelineLayoutCreateInfo plInfo{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        plInfo.setLayoutCount = 1;
        plInfo.pSetLayouts = &m_IblSetLayout;
        plInfo.pushConstantRangeCount = 1;
        plInfo.pPushConstantRanges = &pushRange;
        if (vkCreatePipelineLayout(m_Device, &plInfo, nullptr, &m_IblPipelineLayout) != VK_SUCCESS) {
            DestroyIblResources();
            return false;
        }

        const uint32_t totalIblSets = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT) * 3u;
        std::array<VkDescriptorPoolSize, 2> poolSizes = {{
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, totalIblSets },
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, totalIblSets }
        }};
        VkDescriptorPoolCreateInfo poolInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
        poolInfo.maxSets = totalIblSets;
        poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
        poolInfo.pPoolSizes = poolSizes.data();
        if (vkCreateDescriptorPool(m_Device, &poolInfo, nullptr, &m_IblDescriptorPool) != VK_SUCCESS) {
            DestroyIblResources();
            return false;
        }
    }

    // Clear & transition sky, local probe, and dummy cubemaps into deterministic SHADER_READ_ONLY_OPTIMAL state
    {
        VkCommandBufferAllocateInfo cai{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
        cai.commandPool = m_CommandPool;
        cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cai.commandBufferCount = 1;
        VkCommandBuffer initCmd = VK_NULL_HANDLE;
        if (vkAllocateCommandBuffers(m_Device, &cai, &initCmd) == VK_SUCCESS) {
            VkCommandBufferBeginInfo cbi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
            cbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            vkBeginCommandBuffer(initCmd, &cbi);

            std::array<VkImageMemoryBarrier, 3> toClear{};
            const VkImage cubeImgs[3] = { m_IblEnvImage, m_LocalProbeEnvImage, m_IblDummyCubeImage };
            const uint32_t cubeMips[3] = { IBL_MIP_COUNT, IBL_MIP_COUNT, 1u };
            for (int i = 0; i < 3; ++i) {
                toClear[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                toClear[i].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
                toClear[i].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                toClear[i].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                toClear[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                toClear[i].image = cubeImgs[i];
                toClear[i].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, cubeMips[i], 0, 6 };
                toClear[i].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            }
            vkCmdPipelineBarrier(initCmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 0, 0, nullptr, 0, nullptr, static_cast<uint32_t>(toClear.size()), toClear.data());

            VkClearColorValue clearZero = {{ 0.0f, 0.0f, 0.0f, 1.0f }};
            for (int i = 0; i < 3; ++i) {
                VkImageSubresourceRange rng = { VK_IMAGE_ASPECT_COLOR_BIT, 0, cubeMips[i], 0, 6 };
                vkCmdClearColorImage(initCmd, cubeImgs[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearZero, 1, &rng);
            }

            std::array<VkImageMemoryBarrier, 3> toRead = toClear;
            for (int i = 0; i < 3; ++i) {
                toRead[i].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                toRead[i].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                toRead[i].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                toRead[i].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            }
            vkCmdPipelineBarrier(initCmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                 0, 0, nullptr, 0, nullptr, static_cast<uint32_t>(toRead.size()), toRead.data());

            vkEndCommandBuffer(initCmd);
            VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
            si.commandBufferCount = 1;
            si.pCommandBuffers = &initCmd;
            vkQueueSubmit(m_GraphicsQueue, 1, &si, VK_NULL_HANDLE);
            vkQueueWaitIdle(m_GraphicsQueue);
            vkFreeCommandBuffers(m_Device, m_CommandPool, 1, &initCmd);
        }
    }
    m_IblDirty = true;
    m_LastIblTod = -999.0f;
    m_LastIblWetness = -1.0f;
    m_LocalProbeValid = false;
    m_LastLocalProbeTod = -999.0f;
    m_LastLocalProbeWetness = -1.0f;
    m_LastLocalProbeScenePtr = nullptr;
    m_LastLocalProbeItemCount = 0;
    m_LocalProbeCaptureCount = 0;
    return true;
}

void VulkanDevice::DestroyIblResources() {
    if (!m_Device) return;
    for (uint32_t face = 0; face < 6; ++face) {
        if (m_LocalProbeCaptureFramebuffers[face]) {
            vkDestroyFramebuffer(m_Device, m_LocalProbeCaptureFramebuffers[face], nullptr);
            m_LocalProbeCaptureFramebuffers[face] = VK_NULL_HANDLE;
        }
    }
    for (uint32_t mip = 0; mip < IBL_MIP_COUNT; ++mip) {
        for (uint32_t face = 0; face < 6; ++face) {
            if (m_IblFaceFramebuffers[mip][face]) {
                vkDestroyFramebuffer(m_Device, m_IblFaceFramebuffers[mip][face], nullptr);
                m_IblFaceFramebuffers[mip][face] = VK_NULL_HANDLE;
            }
            if (m_IblFaceViews[mip][face]) {
                vkDestroyImageView(m_Device, m_IblFaceViews[mip][face], nullptr);
                m_IblFaceViews[mip][face] = VK_NULL_HANDLE;
            }
            if (m_LocalProbePrefilterFramebuffers[mip][face]) {
                vkDestroyFramebuffer(m_Device, m_LocalProbePrefilterFramebuffers[mip][face], nullptr);
                m_LocalProbePrefilterFramebuffers[mip][face] = VK_NULL_HANDLE;
            }
            if (m_LocalProbeFaceViews[mip][face]) {
                vkDestroyImageView(m_Device, m_LocalProbeFaceViews[mip][face], nullptr);
                m_LocalProbeFaceViews[mip][face] = VK_NULL_HANDLE;
            }
        }
    }
    m_IblCaptureSets.clear();
    m_IblPrefilterSets.clear();
    m_LocalProbePrefilterSets.clear();
    if (m_IblDescriptorPool)           { vkDestroyDescriptorPool(m_Device, m_IblDescriptorPool, nullptr); m_IblDescriptorPool = VK_NULL_HANDLE; }
    if (m_IblPipelineLayout)           { vkDestroyPipelineLayout(m_Device, m_IblPipelineLayout, nullptr); m_IblPipelineLayout = VK_NULL_HANDLE; }
    if (m_IblSetLayout)                { vkDestroyDescriptorSetLayout(m_Device, m_IblSetLayout, nullptr); m_IblSetLayout = VK_NULL_HANDLE; }
    if (m_LocalProbeCaptureRenderPass) { vkDestroyRenderPass(m_Device, m_LocalProbeCaptureRenderPass, nullptr); m_LocalProbeCaptureRenderPass = VK_NULL_HANDLE; }
    if (m_IblRenderPass)               { vkDestroyRenderPass(m_Device, m_IblRenderPass, nullptr); m_IblRenderPass = VK_NULL_HANDLE; }
    if (m_LocalProbeDepthView)         { vkDestroyImageView(m_Device, m_LocalProbeDepthView, nullptr); m_LocalProbeDepthView = VK_NULL_HANDLE; }
    if (m_LocalProbeDepthImage)        { vkDestroyImage(m_Device, m_LocalProbeDepthImage, nullptr); m_LocalProbeDepthImage = VK_NULL_HANDLE; }
    if (m_LocalProbeDepthMemory)       { vkFreeMemory(m_Device, m_LocalProbeDepthMemory, nullptr); m_LocalProbeDepthMemory = VK_NULL_HANDLE; }
    if (m_LocalProbeFullCubeView)      { vkDestroyImageView(m_Device, m_LocalProbeFullCubeView, nullptr); m_LocalProbeFullCubeView = VK_NULL_HANDLE; }
    if (m_LocalProbeBaseCubeView)      { vkDestroyImageView(m_Device, m_LocalProbeBaseCubeView, nullptr); m_LocalProbeBaseCubeView = VK_NULL_HANDLE; }
    if (m_LocalProbeEnvImage)          { vkDestroyImage(m_Device, m_LocalProbeEnvImage, nullptr); m_LocalProbeEnvImage = VK_NULL_HANDLE; }
    if (m_LocalProbeEnvMemory)         { vkFreeMemory(m_Device, m_LocalProbeEnvMemory, nullptr); m_LocalProbeEnvMemory = VK_NULL_HANDLE; }
    if (m_IblFullCubeView)             { vkDestroyImageView(m_Device, m_IblFullCubeView, nullptr); m_IblFullCubeView = VK_NULL_HANDLE; }
    if (m_IblBaseCubeView)             { vkDestroyImageView(m_Device, m_IblBaseCubeView, nullptr); m_IblBaseCubeView = VK_NULL_HANDLE; }
    if (m_IblEnvImage)                 { vkDestroyImage(m_Device, m_IblEnvImage, nullptr); m_IblEnvImage = VK_NULL_HANDLE; }
    if (m_IblEnvMemory)                { vkFreeMemory(m_Device, m_IblEnvMemory, nullptr); m_IblEnvMemory = VK_NULL_HANDLE; }
    if (m_IblDummyCubeView)            { vkDestroyImageView(m_Device, m_IblDummyCubeView, nullptr); m_IblDummyCubeView = VK_NULL_HANDLE; }
    if (m_IblDummyCubeImage)           { vkDestroyImage(m_Device, m_IblDummyCubeImage, nullptr); m_IblDummyCubeImage = VK_NULL_HANDLE; }
    if (m_IblDummyCubeMemory)          { vkFreeMemory(m_Device, m_IblDummyCubeMemory, nullptr); m_IblDummyCubeMemory = VK_NULL_HANDLE; }
    m_LocalProbeValid = false;
    m_LastLocalProbeScenePtr = nullptr;
    m_LastLocalProbeWetness = -1.0f;
}

VkDescriptorSet VulkanDevice::UpdateTerrainDescriptorSet(uint32_t frameIdx, const std::array<VkImageView, 8>& views) {
    if (frameIdx >= m_TerrainDescriptorSets.size() || !m_PbrSampler) return VK_NULL_HANDLE;
    std::array<VkImageView, 8> resolved = views;
    for (uint32_t i = 0; i < 4; ++i) {
        if (!resolved[i])     resolved[i] = m_DefaultWhiteView;
        if (!resolved[i + 4]) resolved[i + 4] = m_DefaultNormalView;
    }
    if (m_LastTerrainViews[frameIdx] == resolved) {
        return m_TerrainDescriptorSets[frameIdx];
    }
    m_LastTerrainViews[frameIdx] = resolved;
    std::array<VkDescriptorImageInfo, 8> imgs{};
    std::array<VkWriteDescriptorSet, 8> writes{};
    for (uint32_t i = 0; i < 8; ++i) {
        imgs[i] = { m_PbrSampler, resolved[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = m_TerrainDescriptorSets[frameIdx];
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[i].pImageInfo = &imgs[i];
    }
    vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    return m_TerrainDescriptorSets[frameIdx];
}

bool VulkanDevice::CreateBindlessResources() {
    DestroyBindlessResources();
    if (!m_Device || !m_SupportsBindless || m_BindlessCapacity < 64u) {
        return false;
    }

    VkDescriptorBindingFlags bindFlags =
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT |
        VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT;

    VkDescriptorSetLayoutBindingFlagsCreateInfo flagsInfo{
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO
    };
    flagsInfo.bindingCount = 1;
    flagsInfo.pBindingFlags = &bindFlags;

    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = m_BindlessCapacity;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo dslInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    dslInfo.pNext = &flagsInfo;
    dslInfo.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    dslInfo.bindingCount = 1;
    dslInfo.pBindings = &binding;
    if (vkCreateDescriptorSetLayout(m_Device, &dslInfo, nullptr, &m_BindlessSetLayout) != VK_SUCCESS) {
        DestroyBindlessResources();
        return false;
    }

    VkDescriptorPoolSize poolSize{};
    poolSize.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSize.descriptorCount = m_BindlessCapacity;

    VkDescriptorPoolCreateInfo poolInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;
    if (vkCreateDescriptorPool(m_Device, &poolInfo, nullptr, &m_BindlessDescriptorPool) != VK_SUCCESS) {
        DestroyBindlessResources();
        return false;
    }

    VkDescriptorSetAllocateInfo allocInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    allocInfo.descriptorPool = m_BindlessDescriptorPool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &m_BindlessSetLayout;
    if (vkAllocateDescriptorSets(m_Device, &allocInfo, &m_BindlessDescriptorSet) != VK_SUCCESS) {
        DestroyBindlessResources();
        return false;
    }

    m_BindlessViewToSlot.clear();
    m_FreeBindlessSlots.clear();
    m_NextBindlessSlot = 0;

    // Reserve slots 0..3 for default PBR textures (White=0, Normal=1, Arm=2, Black=3)
    RegisterBindlessTexture(m_DefaultWhiteView, VK_NULL_HANDLE, 0u);
    RegisterBindlessTexture(m_DefaultNormalView, VK_NULL_HANDLE, 1u);
    RegisterBindlessTexture(m_DefaultArmView, VK_NULL_HANDLE, 2u);
    RegisterBindlessTexture(m_DefaultBlackView, VK_NULL_HANDLE, 3u);

    // Back-fill any UI/compressed textures created prior to CreateGraphicsResources()
    for (const auto& uiTex : m_UITextures) {
        if (uiTex.view != VK_NULL_HANDLE) {
            RegisterBindlessTexture(uiTex.view, VK_NULL_HANDLE, 0u);
        }
    }
    return true;
}

void VulkanDevice::DestroyBindlessResources() {
    if (!m_Device) return;
    m_BindlessViewToSlot.clear();
    m_FreeBindlessSlots.clear();
    m_NextBindlessSlot = 0;
    m_BindlessDescriptorSet = VK_NULL_HANDLE;
    if (m_BindlessDescriptorPool) {
        vkDestroyDescriptorPool(m_Device, m_BindlessDescriptorPool, nullptr);
        m_BindlessDescriptorPool = VK_NULL_HANDLE;
    }
    if (m_BindlessSetLayout) {
        vkDestroyDescriptorSetLayout(m_Device, m_BindlessSetLayout, nullptr);
        m_BindlessSetLayout = VK_NULL_HANDLE;
    }
}

uint32_t VulkanDevice::RegisterBindlessTexture(VkImageView view, VkSampler sampler, uint32_t fallbackSlot) {
    if (!m_Device || !m_SupportsBindless || !m_BindlessDescriptorSet || !view) {
        return fallbackSlot;
    }
    auto it = m_BindlessViewToSlot.find(view);
    if (it != m_BindlessViewToSlot.end()) {
        return it->second;
    }
    uint32_t slot = 0u;
    if (!m_FreeBindlessSlots.empty()) {
        slot = m_FreeBindlessSlots.back();
        m_FreeBindlessSlots.pop_back();
    } else if (m_NextBindlessSlot < m_BindlessCapacity) {
        slot = m_NextBindlessSlot++;
    } else {
        return fallbackSlot;
    }
    VkSampler useSamp = sampler ? sampler : (m_PbrSampler ? m_PbrSampler : m_DefaultUISampler);
    if (!useSamp) {
        m_FreeBindlessSlots.push_back(slot);
        return fallbackSlot;
    }

    VkDescriptorImageInfo imgInfo{ useSamp, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet write{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    write.dstSet = m_BindlessDescriptorSet;
    write.dstBinding = 0;
    write.dstArrayElement = slot;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &imgInfo;
    vkUpdateDescriptorSets(m_Device, 1, &write, 0, nullptr);
    m_BindlessViewToSlot[view] = slot;
    return slot;
}

void VulkanDevice::UnregisterBindlessTexture(VkImageView view) {
    if (!view) return;
    auto it = m_BindlessViewToSlot.find(view);
    if (it == m_BindlessViewToSlot.end()) return;
    const uint32_t slot = it->second;
    m_BindlessViewToSlot.erase(it);
    // Keep reserved default slots 0..3 intact; reclaim dynamic slots >= 4 safely
    if (slot >= 4u) {
        if (m_Device && m_BindlessDescriptorSet && m_DefaultWhiteView && (m_PbrSampler || m_DefaultUISampler)) {
            VkSampler fallbackSamp = m_PbrSampler ? m_PbrSampler : m_DefaultUISampler;
            VkDescriptorImageInfo safeInfo{ fallbackSamp, m_DefaultWhiteView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            VkWriteDescriptorSet write{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            write.dstSet = m_BindlessDescriptorSet;
            write.dstBinding = 0;
            write.dstArrayElement = slot;
            write.descriptorCount = 1;
            write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            write.pImageInfo = &safeInfo;
            vkUpdateDescriptorSets(m_Device, 1, &write, 0, nullptr);
        }
        m_FreeBindlessSlots.push_back(slot);
    }
}

bool VulkanDevice::CreateGraphicsResources() {
    if (m_PipelinesInitialized) return true;
    if (!m_Device || !m_RenderPass) return false;

    if (!CreateShadowResources()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create Vulkan shadow resources." << std::endl;
        return false;
    }

    if (!CreatePostProcessRenderPasses() || !CreateNoiseTexture4x4() || !CreatePostProcessResources()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create AAA HDR/post-processing render passes or targets." << std::endl;
        return false;
    }

    if (!CreateHiZComputePipelines()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create Vulkan Hi-Z compute occlusion pipelines." << std::endl;
        return false;
    }

    if (!CreateIblResources()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create real-time sky IBL cubemap resources." << std::endl;
        return false;
    }

    if (!CreateLightProbeVolumeResources()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create 3D SH LightProbe Volume resources." << std::endl;
        return false;
    }

    if (!CreateSolidTexture2D(255, 255, 255, 255, true, m_DefaultWhiteImg, m_DefaultWhiteMem, m_DefaultWhiteView) ||
        !CreateSolidTexture2D(128, 128, 255, 255, false, m_DefaultNormalImg, m_DefaultNormalMem, m_DefaultNormalView) ||
        !CreateSolidTexture2D(255, 140, 0, 255, false, m_DefaultArmImg, m_DefaultArmMem, m_DefaultArmView) ||
        !CreateSolidTexture2D(0, 0, 0, 255, false, m_DefaultBlackImg, m_DefaultBlackMem, m_DefaultBlackView)) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create Vulkan default PBR fallback textures." << std::endl;
        return false;
    }

    if (m_SupportsBindless) {
        if (!CreateBindlessResources()) {
            std::cerr << "[VULKAN RHI WARN] Bindless heap creation failed; using legacy Set 1 material descriptors." << std::endl;
            m_SupportsBindless = false;
        }
    }

    // Set 0: SceneUBO(0), CsmShadowMap(1), BonePalette(2), SpotShadowMap(3), EnvCubemap(4),
    //        PrevBonePalette(5), ObjectExtraSSBO(6), ClusterLightsSSBO(7), ClusterGridSSBO(8), LightProbeVolume(9),
    //        PointShadowAtlas(10), PointShadowUBO(11), LocalEnvCubemap(12), MaterialParamsSSBO(13),
    //        InstanceDataSSBO(14), VisibleInstanceIdsSSBO(15)
    {
        std::array<VkDescriptorSetLayoutBinding, 16> bindings{};
        bindings[0]  = { 0,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        bindings[1]  = { 1,  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
        bindings[2]  = { 2,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr };
        bindings[3]  = { 3,  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
        bindings[4]  = { 4,  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
        bindings[5]  = { 5,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr };
        bindings[6]  = { 6,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr };
        bindings[7]  = { 7,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        bindings[8]  = { 8,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        bindings[9]  = { 9,  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
        bindings[10] = { 10, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
        bindings[11] = { 11, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
        bindings[12] = { 12, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
        bindings[13] = { 13, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
        bindings[14] = { 14, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
        bindings[15] = { 15, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr };

        VkDescriptorSetLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        info.bindingCount = static_cast<uint32_t>(bindings.size());
        info.pBindings = bindings.data();
        if (vkCreateDescriptorSetLayout(m_Device, &info, nullptr, &m_GlobalSetLayout) != VK_SUCCESS) {
            return false;
        }
    }

    // Set 1: Material Textures (Albedo, Normal, ARM, Shade, Matcap)
    {
        std::array<VkDescriptorSetLayoutBinding, 5> bindings{};
        for (uint32_t i = 0; i < 5; ++i) {
            bindings[i].binding = i;
            bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        VkDescriptorSetLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        info.bindingCount = static_cast<uint32_t>(bindings.size());
        info.pBindings = bindings.data();
        if (vkCreateDescriptorSetLayout(m_Device, &info, nullptr, &m_MaterialSetLayout) != VK_SUCCESS) {
            return false;
        }
    }

    // Set 1 (Terrain): 4 Albedos (0..3) + 4 Normals (4..7)
    {
        std::array<VkDescriptorSetLayoutBinding, 8> bindings{};
        for (uint32_t i = 0; i < 8; ++i) {
            bindings[i].binding = i;
            bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        VkDescriptorSetLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        info.bindingCount = static_cast<uint32_t>(bindings.size());
        info.pBindings = bindings.data();
        if (vkCreateDescriptorSetLayout(m_Device, &info, nullptr, &m_TerrainSetLayout) != VK_SUCCESS) {
            return false;
        }
    }

    // Shared Pipeline Layouts (Set 0 + Set 1 Material OR Terrain + Optional Set 2 Bindless + 128B Push Constants)
    {
        std::array<VkDescriptorSetLayout, 2> setLayouts = { m_GlobalSetLayout, m_MaterialSetLayout };
        VkPushConstantRange pushRange{};
        pushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        pushRange.offset = 0;
        pushRange.size = sizeof(VulkanObjectPush);

        VkPipelineLayoutCreateInfo plInfo{};
        plInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plInfo.setLayoutCount = static_cast<uint32_t>(setLayouts.size());
        plInfo.pSetLayouts = setLayouts.data();
        plInfo.pushConstantRangeCount = 1;
        plInfo.pPushConstantRanges = &pushRange;
        if (vkCreatePipelineLayout(m_Device, &plInfo, nullptr, &m_GraphicsPipelineLayout) != VK_SUCCESS) {
            return false;
        }

        if (m_BindlessSetLayout != VK_NULL_HANDLE) {
            std::array<VkDescriptorSetLayout, 3> bindlessLayouts = { m_GlobalSetLayout, m_MaterialSetLayout, m_BindlessSetLayout };
            plInfo.setLayoutCount = static_cast<uint32_t>(bindlessLayouts.size());
            plInfo.pSetLayouts = bindlessLayouts.data();
            if (vkCreatePipelineLayout(m_Device, &plInfo, nullptr, &m_GraphicsBindlessPipelineLayout) != VK_SUCCESS) {
                return false;
            }
        }

        std::array<VkDescriptorSetLayout, 2> terrainLayouts = { m_GlobalSetLayout, m_TerrainSetLayout };
        plInfo.setLayoutCount = static_cast<uint32_t>(terrainLayouts.size());
        plInfo.pSetLayouts = terrainLayouts.data();
        if (vkCreatePipelineLayout(m_Device, &plInfo, nullptr, &m_TerrainPipelineLayout) != VK_SUCCESS) {
            return false;
        }

        VkPipelineLayoutCreateInfo clInfo{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        clInfo.setLayoutCount = 1;
        clInfo.pSetLayouts = &m_GlobalSetLayout;
        if (vkCreatePipelineLayout(m_Device, &clInfo, nullptr, &m_ClusterPipelineLayout) != VK_SUCCESS) {
            return false;
        }
    }

    // Scene Descriptor Pool
    {
        std::array<VkDescriptorPoolSize, 4> poolSizes = {{
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 128 },
            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 128 },
            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 512 },
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 24576 }
        }};
        VkDescriptorPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = 4096;
        poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
        poolInfo.pPoolSizes = poolSizes.data();
        if (vkCreateDescriptorPool(m_Device, &poolInfo, nullptr, &m_SceneDescriptorPool) != VK_SUCCESS) {
            return false;
        }
    }

    // Per-Frame UBOs, Bone/PrevBone SSBOs, ObjectExtra SSBOs, Dynamic Billboard VBs, and Descriptor Sets
    m_SceneUBOBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_SceneUBOMemory.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_SceneUBOMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_PointShadowUBOBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_PointShadowUBOMemory.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_PointShadowUBOMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_ProbeFaceUBOBuffers.assign(MAX_FRAMES_IN_FLIGHT, {});
    m_ProbeFaceUBOMemory.assign(MAX_FRAMES_IN_FLIGHT, {});
    m_ProbeFaceUBOMapped.assign(MAX_FRAMES_IN_FLIGHT, {});
    m_ProbeCaptureGlobalSets.assign(MAX_FRAMES_IN_FLIGHT, {});
    m_BoneSSBOBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_BoneSSBOMemory.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_BoneSSBOMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_PrevBoneSSBOBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_PrevBoneSSBOMemory.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_PrevBoneSSBOMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_ObjExtraSSBOBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_ObjExtraSSBOMemory.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_ObjExtraSSBOMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_MaterialSSBOBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_MaterialSSBOMemory.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_MaterialSSBOMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_InstanceDataBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_InstanceDataMemories.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_InstanceDataMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_VisibleInstanceIdsBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_VisibleInstanceIdsMemories.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_VisibleInstanceIdsMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_IndirectInitBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_IndirectInitMemories.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_IndirectInitMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_ClusterLightSSBOBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_ClusterLightSSBOMemory.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_ClusterLightSSBOMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_ClusterGridSSBOBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_ClusterGridSSBOMemory.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_ClusterGridVmaAllocs.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_GlobalDescriptorSets.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_TerrainDescriptorSets.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_LastTerrainViews.resize(MAX_FRAMES_IN_FLIGHT);
    m_IblCaptureSets.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_IblPrefilterSets.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_LocalProbePrefilterSets.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_BillboardVBBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_BillboardVBMemory.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_BillboardVBMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_BillboardVBCapacity.resize(MAX_FRAMES_IN_FLIGHT, 0);

    m_GaussianVBBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_GaussianVBMemory.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_GaussianVBVmaAllocs.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_GaussianVBMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_GaussianVBCapacity.resize(MAX_FRAMES_IN_FLIGHT, 0);

    for (size_t f = 0; f < MAX_FRAMES_IN_FLIGHT; ++f) {
        if (!CreateBuffer(sizeof(VulkanSceneUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_SceneUBOBuffers[f], m_SceneUBOMemory[f]) ||
            !CreateBuffer(sizeof(VulkanPointShadowUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_PointShadowUBOBuffers[f], m_PointShadowUBOMemory[f])) {
            return false;
        }
        vkMapMemory(m_Device, m_SceneUBOMemory[f], 0, sizeof(VulkanSceneUBO), 0, &m_SceneUBOMapped[f]);
        vkMapMemory(m_Device, m_PointShadowUBOMemory[f], 0, sizeof(VulkanPointShadowUBO), 0, &m_PointShadowUBOMapped[f]);
        std::memset(m_PointShadowUBOMapped[f], 0, sizeof(VulkanPointShadowUBO));

        for (uint32_t face = 0; face < 6; ++face) {
            if (!CreateBuffer(sizeof(VulkanSceneUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                              m_ProbeFaceUBOBuffers[f][face], m_ProbeFaceUBOMemory[f][face])) {
                return false;
            }
            vkMapMemory(m_Device, m_ProbeFaceUBOMemory[f][face], 0, sizeof(VulkanSceneUBO), 0, &m_ProbeFaceUBOMapped[f][face]);
            std::memset(m_ProbeFaceUBOMapped[f][face], 0, sizeof(VulkanSceneUBO));
        }

        const VkDeviceSize boneSize = static_cast<VkDeviceSize>(MAX_SKIN_PALETTES_PER_FRAME) * BONE_PALETTE_STRIDE;
        if (!CreateBuffer(boneSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_BoneSSBOBuffers[f], m_BoneSSBOMemory[f]) ||
            !CreateBuffer(boneSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_PrevBoneSSBOBuffers[f], m_PrevBoneSSBOMemory[f])) {
            return false;
        }
        vkMapMemory(m_Device, m_BoneSSBOMemory[f], 0, boneSize, 0, &m_BoneSSBOMapped[f]);
        vkMapMemory(m_Device, m_PrevBoneSSBOMemory[f], 0, boneSize, 0, &m_PrevBoneSSBOMapped[f]);
        Mat4 identityPalette[256];
        for (int i = 0; i < 256; ++i) identityPalette[i] = Mat4::Identity();
        std::memcpy(m_BoneSSBOMapped[f], identityPalette, sizeof(identityPalette));
        std::memcpy(m_PrevBoneSSBOMapped[f], identityPalette, sizeof(identityPalette));

        const VkDeviceSize extraSize = static_cast<VkDeviceSize>(MAX_OBJECT_EXTRA) * sizeof(Mat4);
        if (!CreateBuffer(extraSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_ObjExtraSSBOBuffers[f], m_ObjExtraSSBOMemory[f])) {
            return false;
        }
        vkMapMemory(m_Device, m_ObjExtraSSBOMemory[f], 0, extraSize, 0, &m_ObjExtraSSBOMapped[f]);
        Mat4* objExtraPtr = static_cast<Mat4*>(m_ObjExtraSSBOMapped[f]);
        for (uint32_t i = 0; i < MAX_OBJECT_EXTRA; ++i) objExtraPtr[i] = Mat4::Identity();

        const VkDeviceSize matSsboSize = static_cast<VkDeviceSize>(MAX_MATERIALS_PER_FRAME) * sizeof(VulkanMaterialGpu);
        if (!CreateBuffer(matSsboSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_MaterialSSBOBuffers[f], m_MaterialSSBOMemory[f])) {
            return false;
        }
        vkMapMemory(m_Device, m_MaterialSSBOMemory[f], 0, matSsboSize, 0, &m_MaterialSSBOMapped[f]);
        VulkanMaterialGpu* matPtr = static_cast<VulkanMaterialGpu*>(m_MaterialSSBOMapped[f]);
        matPtr[0] = VulkanMaterialGpu{};

        const VkDeviceSize instDataSize = static_cast<VkDeviceSize>(VULKAN_MAX_INSTANCES_PER_FRAME) * sizeof(VulkanGpuInstanceData);
        const VkDeviceSize visIdsSize   = static_cast<VkDeviceSize>(VULKAN_TOTAL_VIS_IDS) * sizeof(uint32_t);
        const VkDeviceSize indInitSize  = static_cast<VkDeviceSize>(VULKAN_MAX_INDIRECT_BATCHES) * sizeof(VkDrawIndexedIndirectCommand);
        if (!CreateBuffer(instDataSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_InstanceDataBuffers[f], m_InstanceDataMemories[f]) ||
            !CreateBuffer(visIdsSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_VisibleInstanceIdsBuffers[f], m_VisibleInstanceIdsMemories[f]) ||
            !CreateBuffer(indInitSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_IndirectInitBuffers[f], m_IndirectInitMemories[f])) {
            return false;
        }
        vkMapMemory(m_Device, m_InstanceDataMemories[f], 0, instDataSize, 0, &m_InstanceDataMapped[f]);
        vkMapMemory(m_Device, m_VisibleInstanceIdsMemories[f], 0, visIdsSize, 0, &m_VisibleInstanceIdsMapped[f]);
        vkMapMemory(m_Device, m_IndirectInitMemories[f], 0, indInitSize, 0, &m_IndirectInitMapped[f]);
        std::memset(m_InstanceDataMapped[f], 0, sizeof(VulkanGpuInstanceData));
        std::memset(m_VisibleInstanceIdsMapped[f], 0, sizeof(uint32_t) * 16u);
        std::memset(m_IndirectInitMapped[f], 0, sizeof(VkDrawIndexedIndirectCommand));

        const VkDeviceSize clusterLightsSize = sizeof(VulkanClusterLightsSSBO);
        if (!CreateBuffer(clusterLightsSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_ClusterLightSSBOBuffers[f], m_ClusterLightSSBOMemory[f])) {
            return false;
        }
        vkMapMemory(m_Device, m_ClusterLightSSBOMemory[f], 0, clusterLightsSize, 0, &m_ClusterLightSSBOMapped[f]);
        std::memset(m_ClusterLightSSBOMapped[f], 0, clusterLightsSize);

        const VkDeviceSize clusterGridSize =
            static_cast<VkDeviceSize>(VULKAN_CLUSTER_COUNT) * 8u +
            static_cast<VkDeviceSize>(VULKAN_CLUSTER_COUNT) * VULKAN_MAX_LIGHTS_PER_CLUSTER * sizeof(uint32_t);
        if (!CreateBuffer(clusterGridSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                          m_ClusterGridSSBOBuffers[f], m_ClusterGridSSBOMemory[f], &m_ClusterGridVmaAllocs[f])) {
            return false;
        }

        const VkDeviceSize bbInitialSize = 262144; // 256 KB (>7000 particles/sparks)
        if (!CreateBuffer(bbInitialSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_BillboardVBBuffers[f], m_BillboardVBMemory[f])) {
            return false;
        }
        vkMapMemory(m_Device, m_BillboardVBMemory[f], 0, bbInitialSize, 0, &m_BillboardVBMapped[f]);
        m_BillboardVBCapacity[f] = bbInitialSize;

        const VkDeviceSize gsInitialSize = VkDeviceSize(65536) * sizeof(VulkanGaussianInstance);
        if (!CreateBuffer(gsInitialSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_GaussianVBBuffers[f], m_GaussianVBMemory[f], &m_GaussianVBVmaAllocs[f],
                          true, &m_GaussianVBMapped[f])) {
            return false;
        }
        m_GaussianVBCapacity[f] = gsInitialSize;

        VkDescriptorSetAllocateInfo dsAlloc{};
        dsAlloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsAlloc.descriptorPool = m_SceneDescriptorPool;
        dsAlloc.descriptorSetCount = 1;
        dsAlloc.pSetLayouts = &m_GlobalSetLayout;
        if (vkAllocateDescriptorSets(m_Device, &dsAlloc, &m_GlobalDescriptorSets[f]) != VK_SUCCESS) {
            return false;
        }

        dsAlloc.pSetLayouts = &m_TerrainSetLayout;
        if (vkAllocateDescriptorSets(m_Device, &dsAlloc, &m_TerrainDescriptorSets[f]) != VK_SUCCESS) {
            return false;
        }

        VkDescriptorBufferInfo uboInfo{ m_SceneUBOBuffers[f], 0, sizeof(VulkanSceneUBO) };
        VkDescriptorImageInfo csmImgInfo{ m_ShadowSampler, m_CsmArrayView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorBufferInfo boneBufInfo{ m_BoneSSBOBuffers[f], 0, BONE_PALETTE_STRIDE };
        VkDescriptorImageInfo spotImgInfo{ m_ShadowSampler, m_SpotShadowView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo iblImgInfo{ m_PostLinearSampler, m_IblFullCubeView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorBufferInfo prevBoneBufInfo{ m_PrevBoneSSBOBuffers[f], 0, BONE_PALETTE_STRIDE };
        VkDescriptorBufferInfo objExtraInfo{ m_ObjExtraSSBOBuffers[f], 0, extraSize };
        VkDescriptorBufferInfo clusterLightsInfo{ m_ClusterLightSSBOBuffers[f], 0, clusterLightsSize };
        VkDescriptorBufferInfo clusterGridInfo{ m_ClusterGridSSBOBuffers[f], 0, clusterGridSize };
        VkDescriptorImageInfo lightProbeImgInfo{ m_LightProbeSampler, m_LightProbeView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo ptAtlasImgInfo{ m_ShadowSampler, m_PointShadowAtlasView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorBufferInfo ptShadowUboInfo{ m_PointShadowUBOBuffers[f], 0, sizeof(VulkanPointShadowUBO) };
        VkDescriptorImageInfo localEnvImgInfo{ m_PostLinearSampler, m_LocalProbeFullCubeView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo dummyCubeInfo{ m_PostLinearSampler, m_IblDummyCubeView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorBufferInfo matSsboInfo{ m_MaterialSSBOBuffers[f], 0, matSsboSize };
        VkDescriptorBufferInfo instDataInfo{ m_InstanceDataBuffers[f], 0, instDataSize };
        VkDescriptorBufferInfo visIdsInfo{ m_VisibleInstanceIdsBuffers[f], 0, visIdsSize };

        auto writeGlobalSet = [&](VkDescriptorSet dstSet, const VkDescriptorBufferInfo* sceneUboPtr, const VkDescriptorImageInfo* localCubePtr) {
            std::array<VkWriteDescriptorSet, 16> writes{};
            auto initWrite = [&](uint32_t idx, uint32_t binding, VkDescriptorType type) {
                writes[idx].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[idx].dstSet = dstSet;
                writes[idx].dstBinding = binding;
                writes[idx].descriptorCount = 1;
                writes[idx].descriptorType = type;
            };
            initWrite(0,  0,  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);         writes[0].pBufferInfo = sceneUboPtr;
            initWrite(1,  1,  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER); writes[1].pImageInfo = &csmImgInfo;
            initWrite(2,  2,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC); writes[2].pBufferInfo = &boneBufInfo;
            initWrite(3,  3,  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER); writes[3].pImageInfo = &spotImgInfo;
            initWrite(4,  4,  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER); writes[4].pImageInfo = &iblImgInfo;
            initWrite(5,  5,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC); writes[5].pBufferInfo = &prevBoneBufInfo;
            initWrite(6,  6,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);         writes[6].pBufferInfo = &objExtraInfo;
            initWrite(7,  7,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);         writes[7].pBufferInfo = &clusterLightsInfo;
            initWrite(8,  8,  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);         writes[8].pBufferInfo = &clusterGridInfo;
            initWrite(9,  9,  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER); writes[9].pImageInfo = &lightProbeImgInfo;
            initWrite(10, 10, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER); writes[10].pImageInfo = &ptAtlasImgInfo;
            initWrite(11, 11, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);         writes[11].pBufferInfo = &ptShadowUboInfo;
            initWrite(12, 12, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER); writes[12].pImageInfo = localCubePtr;
            initWrite(13, 13, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);         writes[13].pBufferInfo = &matSsboInfo;
            initWrite(14, 14, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);         writes[14].pBufferInfo = &instDataInfo;
            initWrite(15, 15, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);         writes[15].pBufferInfo = &visIdsInfo;
            vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
        };
        writeGlobalSet(m_GlobalDescriptorSets[f], &uboInfo, &localEnvImgInfo);

        // Allocate 6 per-face global descriptor sets for Local Reflection Probe capture (binding 12 = DummyCube -> zero feedback hazard!)
        std::array<VkDescriptorSetLayout, 6> probeFaceLayouts{};
        probeFaceLayouts.fill(m_GlobalSetLayout);
        VkDescriptorSetAllocateInfo pfAlloc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        pfAlloc.descriptorPool = m_SceneDescriptorPool;
        pfAlloc.descriptorSetCount = 6;
        pfAlloc.pSetLayouts = probeFaceLayouts.data();
        if (vkAllocateDescriptorSets(m_Device, &pfAlloc, m_ProbeCaptureGlobalSets[f].data()) != VK_SUCCESS) {
            return false;
        }
        for (uint32_t face = 0; face < 6; ++face) {
            VkDescriptorBufferInfo faceUboInfo{ m_ProbeFaceUBOBuffers[f][face], 0, sizeof(VulkanSceneUBO) };
            writeGlobalSet(m_ProbeCaptureGlobalSets[f][face], &faceUboInfo, &dummyCubeInfo);
        }

        // Initialize terrain descriptor set with default fallback maps
        m_LastTerrainViews[f].fill(VK_NULL_HANDLE);
        UpdateTerrainDescriptorSet(static_cast<uint32_t>(f), {
            m_DefaultWhiteView, m_DefaultWhiteView, m_DefaultWhiteView, m_DefaultWhiteView,
            m_DefaultNormalView, m_DefaultNormalView, m_DefaultNormalView, m_DefaultNormalView
        });

        // IBL Bake Descriptor Sets (Sky Capture, Sky Prefilter, Local Reflection Probe Prefilter)
        std::array<VkDescriptorSetLayout, 3> iblLayouts = { m_IblSetLayout, m_IblSetLayout, m_IblSetLayout };
        std::array<VkDescriptorSet, 3> iblSets{};
        VkDescriptorSetAllocateInfo iblAlloc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        iblAlloc.descriptorPool = m_IblDescriptorPool;
        iblAlloc.descriptorSetCount = 3;
        iblAlloc.pSetLayouts = iblLayouts.data();
        if (vkAllocateDescriptorSets(m_Device, &iblAlloc, iblSets.data()) != VK_SUCCESS) {
            return false;
        }
        m_IblCaptureSets[f] = iblSets[0];
        m_IblPrefilterSets[f] = iblSets[1];
        m_LocalProbePrefilterSets[f] = iblSets[2];

        VkDescriptorImageInfo baseCubeInfo{ m_PostLinearSampler, m_IblBaseCubeView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo localBaseCubeInfo{ m_PostLinearSampler, m_LocalProbeBaseCubeView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        std::array<VkWriteDescriptorSet, 6> iblWrites{};
        for (uint32_t i = 0; i < 6; ++i) {
            iblWrites[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            iblWrites[i].descriptorCount = 1;
        }
        iblWrites[0].dstSet = m_IblCaptureSets[f];          iblWrites[0].dstBinding = 0; iblWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;         iblWrites[0].pBufferInfo = &uboInfo;
        iblWrites[1].dstSet = m_IblCaptureSets[f];          iblWrites[1].dstBinding = 1; iblWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; iblWrites[1].pImageInfo = &dummyCubeInfo;
        iblWrites[2].dstSet = m_IblPrefilterSets[f];        iblWrites[2].dstBinding = 0; iblWrites[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;         iblWrites[2].pBufferInfo = &uboInfo;
        iblWrites[3].dstSet = m_IblPrefilterSets[f];        iblWrites[3].dstBinding = 1; iblWrites[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; iblWrites[3].pImageInfo = &baseCubeInfo;
        iblWrites[4].dstSet = m_LocalProbePrefilterSets[f]; iblWrites[4].dstBinding = 0; iblWrites[4].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;         iblWrites[4].pBufferInfo = &uboInfo;
        iblWrites[5].dstSet = m_LocalProbePrefilterSets[f]; iblWrites[5].dstBinding = 1; iblWrites[5].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; iblWrites[5].pImageInfo = &localBaseCubeInfo;
        vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(iblWrites.size()), iblWrites.data(), 0, nullptr);
    }

    // Bind m_VisibleInstanceIdsBuffers (binding 4) into HiZCull descriptor sets now that they exist
    RefreshHiZDescriptorSets();

    // AAA Post-Processing Set Layout, Pipeline Layout, Pool, Per-Frame UBO & Sets
    {
        std::array<VkDescriptorSetLayoutBinding, 12> bindings{};
        bindings[0].binding = 0;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        bindings[0].descriptorCount = 1;
        bindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        for (uint32_t b = 1; b < 8; ++b) {
            bindings[b].binding = b;
            bindings[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            bindings[b].descriptorCount = 1;
            bindings[b].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        bindings[8].binding = 8;
        bindings[8].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[8].descriptorCount = 1;
        bindings[8].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings[9].binding = 9;
        bindings[9].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[9].descriptorCount = 1;
        bindings[9].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings[10].binding = 10;
        bindings[10].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[10].descriptorCount = 1;
        bindings[10].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings[11].binding = 11;
        bindings[11].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[11].descriptorCount = 1;
        bindings[11].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        VkDescriptorSetLayoutCreateInfo info{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        info.bindingCount = static_cast<uint32_t>(bindings.size());
        info.pBindings = bindings.data();
        if (vkCreateDescriptorSetLayout(m_Device, &info, nullptr, &m_PostSetLayout) != VK_SUCCESS) {
            return false;
        }

        VkPushConstantRange pushRange{};
        pushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        pushRange.offset = 0;
        pushRange.size = sizeof(VulkanPostPush);

        VkPipelineLayoutCreateInfo plInfo{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        plInfo.setLayoutCount = 1;
        plInfo.pSetLayouts = &m_PostSetLayout;
        plInfo.pushConstantRangeCount = 1;
        plInfo.pPushConstantRanges = &pushRange;
        if (vkCreatePipelineLayout(m_Device, &plInfo, nullptr, &m_PostPipelineLayout) != VK_SUCCESS) {
            return false;
        }

        const uint32_t totalPostSets = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT) * POST_SETS_PER_FRAME;
        std::array<VkDescriptorPoolSize, 3> poolSizes = {{
            { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, totalPostSets },
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, totalPostSets * 9u },
            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, totalPostSets * 2u }
        }};
        VkDescriptorPoolCreateInfo poolInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
        poolInfo.maxSets = totalPostSets;
        poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
        poolInfo.pPoolSizes = poolSizes.data();
        if (vkCreateDescriptorPool(m_Device, &poolInfo, nullptr, &m_PostDescriptorPool) != VK_SUCCESS) {
            return false;
        }

        m_PostUBOBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
        m_PostUBOMemory.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
        m_PostUBOMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
        for (size_t f = 0; f < MAX_FRAMES_IN_FLIGHT; ++f) {
            if (!CreateBuffer(sizeof(VulkanPostUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                              m_PostUBOBuffers[f], m_PostUBOMemory[f])) {
                return false;
            }
            vkMapMemory(m_Device, m_PostUBOMemory[f], 0, sizeof(VulkanPostUBO), 0, &m_PostUBOMapped[f]);
        }

        std::vector<VkDescriptorSetLayout> setLayouts(totalPostSets, m_PostSetLayout);
        m_PostDescriptorSets.resize(totalPostSets, VK_NULL_HANDLE);
        VkDescriptorSetAllocateInfo dsAlloc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        dsAlloc.descriptorPool = m_PostDescriptorPool;
        dsAlloc.descriptorSetCount = totalPostSets;
        dsAlloc.pSetLayouts = setLayouts.data();
        if (vkAllocateDescriptorSets(m_Device, &dsAlloc, m_PostDescriptorSets.data()) != VK_SUCCESS) {
            return false;
        }
    }

    // Create SPIR-V Shader Modules & All Scene + AAA Post Pipelines
    struct VertexLayoutKind { enum Type { Static, Skinned, Fullscreen, Billboard, GaussianSplat, Impostor }; };
    enum class BlendMode { None, Alpha, Additive, BloomAdd };

    auto buildPipeline = [&](const uint32_t* vsWords, size_t vsSize,
                             const uint32_t* fsWords, size_t fsSize,
                             VertexLayoutKind::Type vKind, VkRenderPass pass,
                             VkPipelineLayout layout,
                             bool depthTest, bool depthWrite, VkCompareOp depthOp,
                             uint32_t colorAttCount, bool writeSecondColorAtt,
                             BlendMode blend, bool depthBias,
                             VkCullModeFlags cullMode = VK_CULL_MODE_NONE) -> VkPipeline {
        const bool hasFS = (fsWords != nullptr && fsSize > 0);
        VkShaderModule vsMod = CreateShaderModule(vsWords, vsSize);
        VkShaderModule fsMod = hasFS ? CreateShaderModule(fsWords, fsSize) : VK_NULL_HANDLE;
        if (!vsMod || (hasFS && !fsMod)) {
            if (vsMod) vkDestroyShaderModule(m_Device, vsMod, nullptr);
            if (fsMod) vkDestroyShaderModule(m_Device, fsMod, nullptr);
            return VK_NULL_HANDLE;
        }

        std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vsMod;
        stages[0].pName = "main";
        uint32_t stageCount = 1u;
        if (hasFS) {
            stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
            stages[1].module = fsMod;
            stages[1].pName = "main";
            stageCount = 2u;
        }

        VkVertexInputBindingDescription bindingDesc{};
        std::vector<VkVertexInputAttributeDescription> attrDescs;
        VkPipelineVertexInputStateCreateInfo vertexInput{};
        vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

        if (vKind == VertexLayoutKind::Static) {
            bindingDesc = { 0, sizeof(VulkanVertex), VK_VERTEX_INPUT_RATE_VERTEX };
            attrDescs = {
                {0, 0, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(VulkanVertex, Position)},
                {1, 0, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(VulkanVertex, Normal)},
                {2, 0, VK_FORMAT_R32G32_SFLOAT,       offsetof(VulkanVertex, TexCoord)},
                {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanVertex, Color)},
                {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanVertex, Tangent)},
                {5, 0, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(VulkanVertex, SmoothNormal)},
            };
        } else if (vKind == VertexLayoutKind::Skinned) {
            bindingDesc = { 0, sizeof(VulkanSkinnedVertex), VK_VERTEX_INPUT_RATE_VERTEX };
            attrDescs = {
                {0, 0, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(VulkanSkinnedVertex, Position)},
                {1, 0, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(VulkanSkinnedVertex, Normal)},
                {2, 0, VK_FORMAT_R32G32_SFLOAT,       offsetof(VulkanSkinnedVertex, TexCoord)},
                {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanSkinnedVertex, Color)},
                {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanSkinnedVertex, Tangent)},
                {5, 0, VK_FORMAT_R32G32B32A32_UINT,   offsetof(VulkanSkinnedVertex, JointIndices)},
                {6, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanSkinnedVertex, JointWeights)},
                {7, 0, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(VulkanSkinnedVertex, SmoothNormal)},
            };
        } else if (vKind == VertexLayoutKind::Billboard) {
            bindingDesc = { 0, sizeof(VulkanBillboardVertex), VK_VERTEX_INPUT_RATE_INSTANCE };
            attrDescs = {
                {0, 0, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(VulkanBillboardVertex, CenterPos)},
                {1, 0, VK_FORMAT_R32_SFLOAT,          offsetof(VulkanBillboardVertex, Size)},
                {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanBillboardVertex, Color)},
                {3, 0, VK_FORMAT_R32_SFLOAT,          offsetof(VulkanBillboardVertex, Rotation)},
            };
        } else if (vKind == VertexLayoutKind::GaussianSplat) {
            bindingDesc = { 0, sizeof(VulkanGaussianInstance), VK_VERTEX_INPUT_RATE_INSTANCE };
            attrDescs = {
                {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanGaussianInstance, ScreenPosRadius)},
                {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanGaussianInstance, Conic)},
                {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanGaussianInstance, ColorAlpha)},
            };
        } else if (vKind == VertexLayoutKind::Impostor) {
            bindingDesc = { 0, sizeof(VulkanImpostorInstance), VK_VERTEX_INPUT_RATE_INSTANCE };
            attrDescs = {
                {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanImpostorInstance, CenterRadius)},
                {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanImpostorInstance, RotSinCos_Dither)},
                {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanImpostorInstance, Tint_GridN)},
                {3, 0, VK_FORMAT_R32G32B32A32_UINT,   offsetof(VulkanImpostorInstance, TexSlots)},
            };
        }

        if (vKind != VertexLayoutKind::Fullscreen) {
            vertexInput.vertexBindingDescriptionCount = 1;
            vertexInput.pVertexBindingDescriptions = &bindingDesc;
            vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrDescs.size());
            vertexInput.pVertexAttributeDescriptions = attrDescs.data();
        }

        VkPipelineInputAssemblyStateCreateInfo ia{};
        ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo vp{};
        vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        vp.viewportCount = 1;
        vp.scissorCount = 1;

        VkPipelineRasterizationStateCreateInfo rast{};
        rast.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rast.polygonMode = VK_POLYGON_MODE_FILL;
        rast.cullMode = cullMode;
        rast.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rast.lineWidth = 1.0f;
        if (depthBias) {
            rast.depthBiasEnable = VK_TRUE;
            rast.depthBiasConstantFactor = 1.5f;
            rast.depthBiasSlopeFactor = 1.75f;
        }

        VkPipelineMultisampleStateCreateInfo ms{};
        ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineDepthStencilStateCreateInfo ds{};
        ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        ds.depthTestEnable = depthTest ? VK_TRUE : VK_FALSE;
        ds.depthWriteEnable = depthWrite ? VK_TRUE : VK_FALSE;
        ds.depthCompareOp = depthOp;

        std::array<VkPipelineColorBlendAttachmentState, 3> blendAtts{};
        blendAtts[0].colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        if (blend == BlendMode::Alpha) {
            blendAtts[0].blendEnable = VK_TRUE;
            blendAtts[0].srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            blendAtts[0].dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            blendAtts[0].colorBlendOp = VK_BLEND_OP_ADD;
            blendAtts[0].srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            blendAtts[0].dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            blendAtts[0].alphaBlendOp = VK_BLEND_OP_ADD;
        } else if (blend == BlendMode::Additive) {
            blendAtts[0].blendEnable = VK_TRUE;
            blendAtts[0].srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            blendAtts[0].dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
            blendAtts[0].colorBlendOp = VK_BLEND_OP_ADD;
            blendAtts[0].srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            blendAtts[0].dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            blendAtts[0].alphaBlendOp = VK_BLEND_OP_ADD;
        } else if (blend == BlendMode::BloomAdd) {
            blendAtts[0].blendEnable = VK_TRUE;
            blendAtts[0].srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
            blendAtts[0].dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
            blendAtts[0].colorBlendOp = VK_BLEND_OP_ADD;
            blendAtts[0].srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            blendAtts[0].dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            blendAtts[0].alphaBlendOp = VK_BLEND_OP_ADD;
        }
        blendAtts[1].colorWriteMask = writeSecondColorAtt
            ? (VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT)
            : 0u;
        blendAtts[2].colorWriteMask = writeSecondColorAtt
            ? (VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT)
            : 0u;

        VkPipelineColorBlendStateCreateInfo cb{};
        cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = colorAttCount;
        cb.pAttachments = colorAttCount > 0 ? blendAtts.data() : nullptr;

        std::array<VkDynamicState, 2> dynStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        VkPipelineDynamicStateCreateInfo dyn{};
        dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dyn.dynamicStateCount = static_cast<uint32_t>(dynStates.size());
        dyn.pDynamicStates = dynStates.data();

        VkGraphicsPipelineCreateInfo pci{};
        pci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        pci.stageCount = stageCount;
        pci.pStages = stages.data();
        pci.pVertexInputState = &vertexInput;
        pci.pInputAssemblyState = &ia;
        pci.pViewportState = &vp;
        pci.pRasterizationState = &rast;
        pci.pMultisampleState = &ms;
        pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &cb;
        pci.pDynamicState = &dyn;
        pci.layout = layout;
        pci.renderPass = pass;
        pci.subpass = 0;

        VkPipeline pipe = VK_NULL_HANDLE;
        VkResult r = vkCreateGraphicsPipelines(m_Device, VK_NULL_HANDLE, 1, &pci, nullptr, &pipe);
        vkDestroyShaderModule(m_Device, vsMod, nullptr);
        if (fsMod) vkDestroyShaderModule(m_Device, fsMod, nullptr);
        if (r != VK_SUCCESS) {
            std::cerr << "[VULKAN RHI ERROR] vkCreateGraphicsPipelines failed (" << r << ")" << std::endl;
            return VK_NULL_HANDLE;
        }
        return pipe;
    };

    using namespace Shaders;
    m_IblCapturePipeline = buildPipeline(kShader_Fullscreen_VS, sizeof(kShader_Fullscreen_VS),
                                         kShader_IblCapture_FS, sizeof(kShader_IblCapture_FS),
                                         VertexLayoutKind::Fullscreen, m_IblRenderPass, m_IblPipelineLayout,
                                         false, false, VK_COMPARE_OP_ALWAYS, 1, false, BlendMode::None, false);
    m_IblPrefilterPipeline = buildPipeline(kShader_Fullscreen_VS, sizeof(kShader_Fullscreen_VS),
                                           kShader_IblPrefilter_FS, sizeof(kShader_IblPrefilter_FS),
                                           VertexLayoutKind::Fullscreen, m_IblRenderPass, m_IblPipelineLayout,
                                           false, false, VK_COMPARE_OP_ALWAYS, 1, false, BlendMode::None, false);
    m_ProbeSkyboxPipeline = buildPipeline(kShader_Skybox_VS, sizeof(kShader_Skybox_VS),
                                          kShader_ProbeSkybox_FS, sizeof(kShader_ProbeSkybox_FS),
                                          VertexLayoutKind::Fullscreen, m_LocalProbeCaptureRenderPass, m_GraphicsPipelineLayout,
                                          true, false, VK_COMPARE_OP_LESS_OR_EQUAL, 1, false, BlendMode::None, false);
    m_ProbeStaticPipeline = buildPipeline(kShader_PbrStatic_VS, sizeof(kShader_PbrStatic_VS),
                                          kShader_ProbePbr_FS, sizeof(kShader_ProbePbr_FS),
                                          VertexLayoutKind::Static, m_LocalProbeCaptureRenderPass, m_GraphicsPipelineLayout,
                                          true, true, VK_COMPARE_OP_LESS, 1, false, BlendMode::None, false);
    m_ProbeTerrainPipeline = buildPipeline(kShader_Terrain_VS, sizeof(kShader_Terrain_VS),
                                           kShader_ProbeTerrain_FS, sizeof(kShader_ProbeTerrain_FS),
                                           VertexLayoutKind::Static, m_LocalProbeCaptureRenderPass, m_TerrainPipelineLayout,
                                           true, true, VK_COMPARE_OP_LESS, 1, false, BlendMode::None, false);

    m_ShadowStaticPipeline = buildPipeline(kShader_ShadowStatic_VS, sizeof(kShader_ShadowStatic_VS),
                                           kShader_Shadow_FS, sizeof(kShader_Shadow_FS),
                                           VertexLayoutKind::Static, m_ShadowRenderPass, m_GraphicsPipelineLayout,
                                           true, true, VK_COMPARE_OP_LESS_OR_EQUAL, 0, false, BlendMode::None, true);
    m_ShadowSkinnedPipeline = buildPipeline(kShader_ShadowSkinned_VS, sizeof(kShader_ShadowSkinned_VS),
                                            kShader_Shadow_FS, sizeof(kShader_Shadow_FS),
                                            VertexLayoutKind::Skinned, m_ShadowRenderPass, m_GraphicsPipelineLayout,
                                            true, true, VK_COMPARE_OP_LESS_OR_EQUAL, 0, false, BlendMode::None, true);
    m_ShadowInstancedOpaquePipeline = buildPipeline(kShader_ShadowInstanced_VS, sizeof(kShader_ShadowInstanced_VS),
                                                    nullptr, 0,
                                                    VertexLayoutKind::Static, m_ShadowRenderPass, m_GraphicsPipelineLayout,
                                                    true, true, VK_COMPARE_OP_LESS_OR_EQUAL, 0, false, BlendMode::None, true);
    m_ShadowInstancedMaskedPipeline = buildPipeline(kShader_ShadowInstanced_VS, sizeof(kShader_ShadowInstanced_VS),
                                                    kShader_ShadowInstanced_FS, sizeof(kShader_ShadowInstanced_FS),
                                                    VertexLayoutKind::Static, m_ShadowRenderPass, m_GraphicsPipelineLayout,
                                                    true, true, VK_COMPARE_OP_LESS_OR_EQUAL, 0, false, BlendMode::None, true);

    // Phase 1.3: Strict Depth Pre-Pass Pipelines (Zero Fragment Overdraw)
    m_DepthPrePassStaticPipeline = buildPipeline(kShader_DepthPrePassStatic_VS, sizeof(kShader_DepthPrePassStatic_VS),
                                                 nullptr, 0,
                                                 VertexLayoutKind::Static, m_DepthPrePassRenderPass, m_GraphicsPipelineLayout,
                                                 true, true, VK_COMPARE_OP_LESS, 0, false, BlendMode::None, false);
    m_DepthPrePassStaticMaskedPipeline = buildPipeline(kShader_DepthPrePassStatic_VS, sizeof(kShader_DepthPrePassStatic_VS),
                                                       kShader_DepthPrePassMasked_FS, sizeof(kShader_DepthPrePassMasked_FS),
                                                       VertexLayoutKind::Static, m_DepthPrePassRenderPass, m_GraphicsPipelineLayout,
                                                       true, true, VK_COMPARE_OP_LESS, 0, false, BlendMode::None, false);
    m_DepthPrePassSkinnedPipeline = buildPipeline(kShader_DepthPrePassSkinned_VS, sizeof(kShader_DepthPrePassSkinned_VS),
                                                  kShader_DepthPrePassMasked_FS, sizeof(kShader_DepthPrePassMasked_FS),
                                                  VertexLayoutKind::Skinned, m_DepthPrePassRenderPass, m_GraphicsPipelineLayout,
                                                  true, true, VK_COMPARE_OP_LESS, 0, false, BlendMode::None, false);
    m_DepthPrePassInstancedOpaquePipeline = buildPipeline(kShader_DepthPrePassInstanced_VS, sizeof(kShader_DepthPrePassInstanced_VS),
                                                          nullptr, 0,
                                                          VertexLayoutKind::Static, m_DepthPrePassRenderPass, m_GraphicsPipelineLayout,
                                                          true, true, VK_COMPARE_OP_LESS, 0, false, BlendMode::None, false);
    m_DepthPrePassInstancedMaskedPipeline = buildPipeline(kShader_DepthPrePassInstanced_VS, sizeof(kShader_DepthPrePassInstanced_VS),
                                                          kShader_DepthPrePassInstancedMasked_FS, sizeof(kShader_DepthPrePassInstancedMasked_FS),
                                                          VertexLayoutKind::Static, m_DepthPrePassRenderPass, m_GraphicsPipelineLayout,
                                                          true, true, VK_COMPARE_OP_LESS, 0, false, BlendMode::None, false);
    m_DepthPrePassTerrainPipeline = buildPipeline(kShader_DepthPrePassStatic_VS, sizeof(kShader_DepthPrePassStatic_VS),
                                                  nullptr, 0,
                                                  VertexLayoutKind::Static, m_DepthPrePassRenderPass, m_TerrainPipelineLayout,
                                                  true, true, VK_COMPARE_OP_LESS, 0, false, BlendMode::None, false);

    m_SkyboxPipeline = buildPipeline(kShader_Skybox_VS, sizeof(kShader_Skybox_VS),
                                     kShader_Skybox_FS, sizeof(kShader_Skybox_FS),
                                     VertexLayoutKind::Fullscreen, m_HdrRenderPass, m_GraphicsPipelineLayout,
                                     true, false, VK_COMPARE_OP_LESS_OR_EQUAL, 3, true, BlendMode::None, false);
    m_PbrStaticPipeline = buildPipeline(kShader_PbrStatic_VS, sizeof(kShader_PbrStatic_VS),
                                        kShader_Pbr_FS, sizeof(kShader_Pbr_FS),
                                        VertexLayoutKind::Static, m_HdrRenderPass, m_GraphicsPipelineLayout,
                                        true, true, VK_COMPARE_OP_LESS_OR_EQUAL, 3, true, BlendMode::None, false);
    m_PbrStaticOpaquePipeline = buildPipeline(kShader_PbrStatic_VS, sizeof(kShader_PbrStatic_VS),
                                              kShader_PbrOpaque_FS, sizeof(kShader_PbrOpaque_FS),
                                              VertexLayoutKind::Static, m_HdrRenderPass, m_GraphicsPipelineLayout,
                                              true, false, VK_COMPARE_OP_EQUAL, 3, true, BlendMode::None, false);
    m_PbrInstancedOpaquePipeline = buildPipeline(kShader_PbrInstanced_VS, sizeof(kShader_PbrInstanced_VS),
                                                 kShader_PbrInstancedOpaque_FS, sizeof(kShader_PbrInstancedOpaque_FS),
                                                 VertexLayoutKind::Static, m_HdrRenderPass, m_GraphicsPipelineLayout,
                                                 true, false, VK_COMPARE_OP_EQUAL, 3, true, BlendMode::None, false);
    m_PbrInstancedMaskedPipeline = buildPipeline(kShader_PbrInstanced_VS, sizeof(kShader_PbrInstanced_VS),
                                                 kShader_PbrInstancedMasked_FS, sizeof(kShader_PbrInstancedMasked_FS),
                                                 VertexLayoutKind::Static, m_HdrRenderPass, m_GraphicsPipelineLayout,
                                                 true, false, VK_COMPARE_OP_EQUAL, 3, true, BlendMode::None, false);
    if (m_GraphicsBindlessPipelineLayout != VK_NULL_HANDLE) {
        m_ShadowInstancedBindlessMaskedPipeline = buildPipeline(
            kShader_ShadowInstanced_VS, sizeof(kShader_ShadowInstanced_VS),
            kShader_ShadowInstancedBindless_FS, sizeof(kShader_ShadowInstancedBindless_FS),
            VertexLayoutKind::Static, m_ShadowRenderPass, m_GraphicsBindlessPipelineLayout,
            true, true, VK_COMPARE_OP_LESS_OR_EQUAL, 0, false, BlendMode::None, true);
        m_DepthPrePassInstancedBindlessMaskedPipeline = buildPipeline(
            kShader_DepthPrePassInstanced_VS, sizeof(kShader_DepthPrePassInstanced_VS),
            kShader_DepthPrePassInstancedBindlessMasked_FS, sizeof(kShader_DepthPrePassInstancedBindlessMasked_FS),
            VertexLayoutKind::Static, m_DepthPrePassRenderPass, m_GraphicsBindlessPipelineLayout,
            true, true, VK_COMPARE_OP_LESS, 0, false, BlendMode::None, false);
        m_PbrInstancedBindlessOpaquePipeline = buildPipeline(
            kShader_PbrInstanced_VS, sizeof(kShader_PbrInstanced_VS),
            kShader_PbrInstancedBindlessOpaque_FS, sizeof(kShader_PbrInstancedBindlessOpaque_FS),
            VertexLayoutKind::Static, m_HdrRenderPass, m_GraphicsBindlessPipelineLayout,
            true, false, VK_COMPARE_OP_EQUAL, 3, true, BlendMode::None, false);
        m_PbrInstancedBindlessMaskedPipeline = buildPipeline(
            kShader_PbrInstanced_VS, sizeof(kShader_PbrInstanced_VS),
            kShader_PbrInstancedBindlessMasked_FS, sizeof(kShader_PbrInstancedBindlessMasked_FS),
            VertexLayoutKind::Static, m_HdrRenderPass, m_GraphicsBindlessPipelineLayout,
            true, false, VK_COMPARE_OP_EQUAL, 3, true, BlendMode::None, false);
    }
    m_PbrSkinnedPipeline = buildPipeline(kShader_PbrSkinned_VS, sizeof(kShader_PbrSkinned_VS),
                                         kShader_Pbr_FS, sizeof(kShader_Pbr_FS),
                                         VertexLayoutKind::Skinned, m_HdrRenderPass, m_GraphicsPipelineLayout,
                                         true, false, VK_COMPARE_OP_EQUAL, 3, true, BlendMode::None, false);
    m_PbrStaticBlendPipeline = buildPipeline(kShader_PbrStatic_VS, sizeof(kShader_PbrStatic_VS),
                                             kShader_Pbr_FS, sizeof(kShader_Pbr_FS),
                                             VertexLayoutKind::Static, m_HdrRenderPass, m_GraphicsPipelineLayout,
                                             true, false, VK_COMPARE_OP_LESS_OR_EQUAL, 3, false, BlendMode::Alpha, false,
                                             VK_CULL_MODE_NONE);
    m_PbrSkinnedBlendPipeline = buildPipeline(kShader_PbrSkinned_VS, sizeof(kShader_PbrSkinned_VS),
                                              kShader_Pbr_FS, sizeof(kShader_Pbr_FS),
                                              VertexLayoutKind::Skinned, m_HdrRenderPass, m_GraphicsPipelineLayout,
                                              true, false, VK_COMPARE_OP_LESS_OR_EQUAL, 3, false, BlendMode::Alpha, false,
                                              VK_CULL_MODE_NONE);
    m_OutlineStaticPipeline = buildPipeline(kShader_OutlineStatic_VS, sizeof(kShader_OutlineStatic_VS),
                                            kShader_Outline_FS, sizeof(kShader_Outline_FS),
                                            VertexLayoutKind::Static, m_HdrRenderPass, m_GraphicsPipelineLayout,
                                            true, true, VK_COMPARE_OP_LESS, 3, true, BlendMode::None, false,
                                            VK_CULL_MODE_FRONT_BIT);
    m_OutlineSkinnedPipeline = buildPipeline(kShader_OutlineSkinned_VS, sizeof(kShader_OutlineSkinned_VS),
                                             kShader_Outline_FS, sizeof(kShader_Outline_FS),
                                             VertexLayoutKind::Skinned, m_HdrRenderPass, m_GraphicsPipelineLayout,
                                             true, true, VK_COMPARE_OP_LESS, 3, true, BlendMode::None, false,
                                             VK_CULL_MODE_FRONT_BIT);
    m_TerrainPipeline = buildPipeline(kShader_Terrain_VS, sizeof(kShader_Terrain_VS),
                                      kShader_Terrain_FS, sizeof(kShader_Terrain_FS),
                                      VertexLayoutKind::Static, m_HdrRenderPass, m_TerrainPipelineLayout,
                                      true, false, VK_COMPARE_OP_EQUAL, 3, true, BlendMode::None, false);
    m_FoliagePipeline = buildPipeline(kShader_Foliage_VS, sizeof(kShader_Foliage_VS),
                                      kShader_Foliage_FS, sizeof(kShader_Foliage_FS),
                                      VertexLayoutKind::Static, m_HdrRenderPass, m_GraphicsPipelineLayout,
                                      true, true, VK_COMPARE_OP_LESS, 3, true, BlendMode::None, false);
    m_WaterPipeline = buildPipeline(kShader_Water_VS, sizeof(kShader_Water_VS),
                                    kShader_Water_FS, sizeof(kShader_Water_FS),
                                    VertexLayoutKind::Static, m_WaterRenderPass, m_GraphicsPipelineLayout,
                                    true, false, VK_COMPARE_OP_LESS, 3, true, BlendMode::Alpha, false);
    m_DecalPipeline = buildPipeline(kShader_Decal_VS, sizeof(kShader_Decal_VS),
                                    kShader_Decal_FS, sizeof(kShader_Decal_FS),
                                    VertexLayoutKind::Static, m_BloomAddRenderPass, m_GraphicsPipelineLayout,
                                    false, false, VK_COMPARE_OP_ALWAYS, 1, false, BlendMode::Alpha, false,
                                    VK_CULL_MODE_FRONT_BIT);
    m_BillboardAlphaPipeline = buildPipeline(kShader_Billboard_VS, sizeof(kShader_Billboard_VS),
                                             kShader_Billboard_FS, sizeof(kShader_Billboard_FS),
                                             VertexLayoutKind::Billboard, m_WaterRenderPass, m_GraphicsPipelineLayout,
                                             true, false, VK_COMPARE_OP_LESS_OR_EQUAL, 3, false, BlendMode::Alpha, false);
    m_BillboardAdditivePipeline = buildPipeline(kShader_Billboard_VS, sizeof(kShader_Billboard_VS),
                                                kShader_Billboard_FS, sizeof(kShader_Billboard_FS),
                                                VertexLayoutKind::Billboard, m_WaterRenderPass, m_GraphicsPipelineLayout,
                                                true, false, VK_COMPARE_OP_LESS_OR_EQUAL, 3, false, BlendMode::Additive, false);
    m_GaussianSplatPipeline = buildPipeline(kShader_GaussianSplat_VS, sizeof(kShader_GaussianSplat_VS),
                                            kShader_GaussianSplat_FS, sizeof(kShader_GaussianSplat_FS),
                                            VertexLayoutKind::GaussianSplat, m_WaterRenderPass, m_GraphicsPipelineLayout,
                                            true, false, VK_COMPARE_OP_LESS_OR_EQUAL, 3, false, BlendMode::Alpha, false,
                                            VK_CULL_MODE_NONE);

    m_SsaoPipeline = buildPipeline(kShader_Fullscreen_VS, sizeof(kShader_Fullscreen_VS),
                                   kShader_Ssao_FS, sizeof(kShader_Ssao_FS),
                                   VertexLayoutKind::Fullscreen, m_PostColorRenderPass, m_PostPipelineLayout,
                                   false, false, VK_COMPARE_OP_ALWAYS, 1, false, BlendMode::None, false);
    m_SsaoBlurPipeline = buildPipeline(kShader_Fullscreen_VS, sizeof(kShader_Fullscreen_VS),
                                       kShader_SsaoBlur_FS, sizeof(kShader_SsaoBlur_FS),
                                       VertexLayoutKind::Fullscreen, m_PostColorRenderPass, m_PostPipelineLayout,
                                       false, false, VK_COMPARE_OP_ALWAYS, 1, false, BlendMode::None, false);
    m_SsrPipeline = buildPipeline(kShader_Fullscreen_VS, sizeof(kShader_Fullscreen_VS),
                                  kShader_Ssr_FS, sizeof(kShader_Ssr_FS),
                                  VertexLayoutKind::Fullscreen, m_PostColorRenderPass, m_PostPipelineLayout,
                                  false, false, VK_COMPARE_OP_ALWAYS, 1, false, BlendMode::None, false);
    m_SsrBlurPipeline = buildPipeline(kShader_Fullscreen_VS, sizeof(kShader_Fullscreen_VS),
                                      kShader_SsrBlur_FS, sizeof(kShader_SsrBlur_FS),
                                      VertexLayoutKind::Fullscreen, m_PostColorRenderPass, m_PostPipelineLayout,
                                      false, false, VK_COMPARE_OP_ALWAYS, 1, false, BlendMode::None, false);
    m_TaaResolvePipeline = buildPipeline(kShader_Fullscreen_VS, sizeof(kShader_Fullscreen_VS),
                                         kShader_TaaResolve_FS, sizeof(kShader_TaaResolve_FS),
                                         VertexLayoutKind::Fullscreen, m_PostColorRenderPass, m_PostPipelineLayout,
                                         false, false, VK_COMPARE_OP_ALWAYS, 1, false, BlendMode::None, false);
    m_BloomDownPipeline = buildPipeline(kShader_Fullscreen_VS, sizeof(kShader_Fullscreen_VS),
                                        kShader_BloomDown_FS, sizeof(kShader_BloomDown_FS),
                                        VertexLayoutKind::Fullscreen, m_PostColorRenderPass, m_PostPipelineLayout,
                                        false, false, VK_COMPARE_OP_ALWAYS, 1, false, BlendMode::None, false);
    m_BloomUpPipeline = buildPipeline(kShader_Fullscreen_VS, sizeof(kShader_Fullscreen_VS),
                                      kShader_BloomUp_FS, sizeof(kShader_BloomUp_FS),
                                      VertexLayoutKind::Fullscreen, m_BloomAddRenderPass, m_PostPipelineLayout,
                                      false, false, VK_COMPARE_OP_ALWAYS, 1, false, BlendMode::BloomAdd, false);
    m_AaaCompositePipeline = buildPipeline(kShader_Fullscreen_VS, sizeof(kShader_Fullscreen_VS),
                                           kShader_AaaComposite_FS, sizeof(kShader_AaaComposite_FS),
                                           VertexLayoutKind::Fullscreen, m_RenderPass, m_PostPipelineLayout,
                                           false, false, VK_COMPARE_OP_ALWAYS, 1, false, BlendMode::None, false);

    {
        VkShaderModule csMod = CreateShaderModule(kShader_ClusterCull_CS, sizeof(kShader_ClusterCull_CS));
        if (csMod && m_ClusterPipelineLayout) {
            VkPipelineShaderStageCreateInfo csStage{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO };
            csStage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            csStage.module = csMod;
            csStage.pName = "main";
            VkComputePipelineCreateInfo cpi{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
            cpi.stage = csStage;
            cpi.layout = m_ClusterPipelineLayout;
            if (vkCreateComputePipelines(m_Device, VK_NULL_HANDLE, 1, &cpi, nullptr, &m_ClusterCullPipeline) != VK_SUCCESS) {
                m_ClusterCullPipeline = VK_NULL_HANDLE;
            }
        }
        if (csMod) vkDestroyShaderModule(m_Device, csMod, nullptr);
    }

    if (!m_IblCapturePipeline || !m_IblPrefilterPipeline ||
        !m_ProbeSkyboxPipeline || !m_ProbeStaticPipeline || !m_ProbeTerrainPipeline ||
        !m_ShadowStaticPipeline || !m_ShadowSkinnedPipeline ||
        !m_ShadowInstancedOpaquePipeline || !m_ShadowInstancedMaskedPipeline ||
        !m_DepthPrePassStaticPipeline || !m_DepthPrePassStaticMaskedPipeline ||
        !m_DepthPrePassSkinnedPipeline || !m_DepthPrePassInstancedOpaquePipeline ||
        !m_DepthPrePassInstancedMaskedPipeline || !m_DepthPrePassTerrainPipeline ||
        !m_SkyboxPipeline || !m_PbrStaticPipeline || !m_PbrStaticOpaquePipeline ||
        !m_PbrInstancedOpaquePipeline || !m_PbrInstancedMaskedPipeline ||
        !m_PbrSkinnedPipeline ||
        !m_PbrStaticBlendPipeline || !m_PbrSkinnedBlendPipeline ||
        !m_OutlineStaticPipeline || !m_OutlineSkinnedPipeline || !m_TerrainPipeline ||
        !m_FoliagePipeline || !m_WaterPipeline || !m_DecalPipeline ||
        !m_BillboardAlphaPipeline || !m_BillboardAdditivePipeline || !m_ClusterCullPipeline ||
        !m_SsaoPipeline || !m_SsaoBlurPipeline || !m_SsrPipeline || !m_SsrBlurPipeline ||
        !m_TaaResolvePipeline || !m_BloomDownPipeline || !m_BloomUpPipeline || !m_AaaCompositePipeline) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create one or more Vulkan 3D/AAA post pipelines." << std::endl;
        return false;
    }

    if (!CreateBuiltInPrimitives()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to upload Vulkan primitive meshes." << std::endl;
        return false;
    }

    bool pRes = CreateGpuParticleResources();
    bool fRes = CreateVolumetricFogResources();
    bool mRes = CreateMeshletComputeResources();
    bool p3Res = CreatePhase3ComputeResources();
    bool impRes = CreateImpostorResources();
    if (!pRes || !fRes || !mRes || !p3Res || !impRes) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create Phase 6/Boost GPU resources: particles=" << pRes
                  << " fog=" << fRes << " meshlet=" << mRes << " phase3=" << p3Res
                  << " impostor=" << impRes << std::endl;
        return false;
    }

    GetOrCreateMaterialSet(m_DefaultWhiteView, m_DefaultNormalView, m_DefaultArmView);
    m_PipelinesInitialized = true;
    std::cout << "[VULKAN RHI] AAA Vulkan 1.3 (Auto-Instancing, Depth Pre-Pass, Bindless=" << (SupportsBindlessTextures() ? 1 : 0)
              << ", Oct-Impostors, 64-Slice Temporal Fog, 128px IBL, CSM, SSGI, Auto-Exposure, GTAO, Meshlet Cull, TAA/SSR/Bloom) initialized." << std::endl;
    return true;
}

void VulkanDevice::DestroyGraphicsResources() {
    if (!m_Device) return;

    DestroyImpostorResources();
    DestroyPhase3ComputeResources();
    DestroyGpuParticleResources();
    DestroyVolumetricFogResources();
    DestroyMeshletComputeResources();
    DestroyLightProbeVolumeResources();

    auto destroyPipe = [&](VkPipeline& p) {
        if (p) { vkDestroyPipeline(m_Device, p, nullptr); p = VK_NULL_HANDLE; }
    };
    destroyPipe(m_IblCapturePipeline);
    destroyPipe(m_IblPrefilterPipeline);
    destroyPipe(m_ProbeSkyboxPipeline);
    destroyPipe(m_ProbeStaticPipeline);
    destroyPipe(m_ProbeTerrainPipeline);
    destroyPipe(m_TaaResolvePipeline);
    destroyPipe(m_SsaoPipeline);
    destroyPipe(m_SsaoBlurPipeline);
    destroyPipe(m_SsrPipeline);
    destroyPipe(m_SsrBlurPipeline);
    destroyPipe(m_BloomDownPipeline);
    destroyPipe(m_BloomUpPipeline);
    destroyPipe(m_AaaCompositePipeline);
    destroyPipe(m_ShadowStaticPipeline);
    destroyPipe(m_ShadowSkinnedPipeline);
    destroyPipe(m_ShadowInstancedOpaquePipeline);
    destroyPipe(m_ShadowInstancedMaskedPipeline);
    destroyPipe(m_ShadowInstancedBindlessMaskedPipeline);
    destroyPipe(m_DepthPrePassStaticPipeline);
    destroyPipe(m_DepthPrePassStaticMaskedPipeline);
    destroyPipe(m_DepthPrePassSkinnedPipeline);
    destroyPipe(m_DepthPrePassInstancedOpaquePipeline);
    destroyPipe(m_DepthPrePassInstancedMaskedPipeline);
    destroyPipe(m_DepthPrePassInstancedBindlessMaskedPipeline);
    destroyPipe(m_DepthPrePassTerrainPipeline);
    destroyPipe(m_SkyboxPipeline);
    destroyPipe(m_PbrStaticPipeline);
    destroyPipe(m_PbrStaticOpaquePipeline);
    destroyPipe(m_PbrInstancedOpaquePipeline);
    destroyPipe(m_PbrInstancedMaskedPipeline);
    destroyPipe(m_PbrInstancedBindlessOpaquePipeline);
    destroyPipe(m_PbrInstancedBindlessMaskedPipeline);
    destroyPipe(m_PbrSkinnedPipeline);
    destroyPipe(m_PbrStaticBlendPipeline);
    destroyPipe(m_PbrSkinnedBlendPipeline);
    destroyPipe(m_OutlineStaticPipeline);
    destroyPipe(m_OutlineSkinnedPipeline);
    destroyPipe(m_TerrainPipeline);
    destroyPipe(m_FoliagePipeline);
    destroyPipe(m_WaterPipeline);
    destroyPipe(m_DecalPipeline);
    destroyPipe(m_BillboardAlphaPipeline);
    destroyPipe(m_BillboardAdditivePipeline);
    destroyPipe(m_GaussianSplatPipeline);
    destroyPipe(m_ClusterCullPipeline);

    DestroyHiZComputePipelines();
    DestroyPostProcessResources();
    DestroyIblResources();
    DestroyPostImage(m_NoiseTex4x4);

    for (size_t f = 0; f < m_PostUBOBuffers.size(); ++f) {
        if (m_PostUBOMapped[f] && m_PostUBOMemory[f]) {
            vkUnmapMemory(m_Device, m_PostUBOMemory[f]);
        }
        if (m_PostUBOBuffers[f]) vkDestroyBuffer(m_Device, m_PostUBOBuffers[f], nullptr);
        if (m_PostUBOMemory[f])  vkFreeMemory(m_Device, m_PostUBOMemory[f], nullptr);
    }
    m_PostUBOBuffers.clear(); m_PostUBOMemory.clear(); m_PostUBOMapped.clear();
    m_PostDescriptorSets.clear();
    if (m_PostDescriptorPool) { vkDestroyDescriptorPool(m_Device, m_PostDescriptorPool, nullptr); m_PostDescriptorPool = VK_NULL_HANDLE; }
    if (m_PostPipelineLayout) { vkDestroyPipelineLayout(m_Device, m_PostPipelineLayout, nullptr); m_PostPipelineLayout = VK_NULL_HANDLE; }
    if (m_PostSetLayout)      { vkDestroyDescriptorSetLayout(m_Device, m_PostSetLayout, nullptr); m_PostSetLayout = VK_NULL_HANDLE; }
    if (m_PostLinearSampler)  { vkDestroySampler(m_Device, m_PostLinearSampler, nullptr); m_PostLinearSampler = VK_NULL_HANDLE; }
    if (m_PostNearestSampler) { vkDestroySampler(m_Device, m_PostNearestSampler, nullptr); m_PostNearestSampler = VK_NULL_HANDLE; }
    if (m_BloomAddRenderPass)  { vkDestroyRenderPass(m_Device, m_BloomAddRenderPass, nullptr); m_BloomAddRenderPass = VK_NULL_HANDLE; }
    if (m_PostColorRenderPass) { vkDestroyRenderPass(m_Device, m_PostColorRenderPass, nullptr); m_PostColorRenderPass = VK_NULL_HANDLE; }
    if (m_WaterRenderPass)     { vkDestroyRenderPass(m_Device, m_WaterRenderPass, nullptr); m_WaterRenderPass = VK_NULL_HANDLE; }
    if (m_HdrRenderPass)       { vkDestroyRenderPass(m_Device, m_HdrRenderPass, nullptr); m_HdrRenderPass = VK_NULL_HANDLE; }
    if (m_DepthPrePassRenderPass) { vkDestroyRenderPass(m_Device, m_DepthPrePassRenderPass, nullptr); m_DepthPrePassRenderPass = VK_NULL_HANDLE; }

    for (auto& [ptr, entry] : m_ModelCache) {
        for (auto& sub : entry.Submeshes) {
            DestroyMesh(sub);
        }
    }
    m_ModelCache.clear();
    m_MaterialSetCache.clear();
    m_DecalMaterialSetCache.clear();
    m_WaterMaterialSetCache.clear();
    m_PrevModelMap.clear();
    m_PrevBoneMap.clear();

    DestroyMesh(m_CubeMesh);
    DestroyMesh(m_SphereMesh);
    DestroyMesh(m_CylinderMesh);
    DestroyMesh(m_PlaneMesh);
    DestroyMesh(m_TerrainMesh);
    DestroyMesh(m_FoliageMesh);
    DestroyMesh(m_WaterMesh);
    m_TerrainMeshRevision = 0xFFFFFFFFFFFFFFFFull;
    m_LastTerrainPtr = nullptr;
    m_FoliageMeshVersion = 0xFFFFFFFFFFFFFFFFull;
    m_LastFoliagePtr = nullptr;
    m_WaterMeshVersion = 0;
    m_LastWaterPtr = nullptr;
    m_WaterCachedVertexCount = 0;

    for (size_t f = 0; f < m_SceneUBOBuffers.size(); ++f) {
        if (m_SceneUBOMapped[f] && m_SceneUBOMemory[f]) {
            vkUnmapMemory(m_Device, m_SceneUBOMemory[f]);
        }
        if (m_SceneUBOBuffers[f]) vkDestroyBuffer(m_Device, m_SceneUBOBuffers[f], nullptr);
        if (m_SceneUBOMemory[f]) vkFreeMemory(m_Device, m_SceneUBOMemory[f], nullptr);

        if (f < m_PointShadowUBOMapped.size() && m_PointShadowUBOMapped[f] && m_PointShadowUBOMemory[f]) {
            vkUnmapMemory(m_Device, m_PointShadowUBOMemory[f]);
        }
        if (f < m_PointShadowUBOBuffers.size() && m_PointShadowUBOBuffers[f]) vkDestroyBuffer(m_Device, m_PointShadowUBOBuffers[f], nullptr);
        if (f < m_PointShadowUBOMemory.size() && m_PointShadowUBOMemory[f])  vkFreeMemory(m_Device, m_PointShadowUBOMemory[f], nullptr);

        if (f < m_ProbeFaceUBOBuffers.size()) {
            for (uint32_t face = 0; face < 6; ++face) {
                if (m_ProbeFaceUBOMapped[f][face] && m_ProbeFaceUBOMemory[f][face]) {
                    vkUnmapMemory(m_Device, m_ProbeFaceUBOMemory[f][face]);
                }
                if (m_ProbeFaceUBOBuffers[f][face]) vkDestroyBuffer(m_Device, m_ProbeFaceUBOBuffers[f][face], nullptr);
                if (m_ProbeFaceUBOMemory[f][face])  vkFreeMemory(m_Device, m_ProbeFaceUBOMemory[f][face], nullptr);
            }
        }

        if (m_BoneSSBOMapped[f] && m_BoneSSBOMemory[f]) {
            vkUnmapMemory(m_Device, m_BoneSSBOMemory[f]);
        }
        if (m_BoneSSBOBuffers[f]) vkDestroyBuffer(m_Device, m_BoneSSBOBuffers[f], nullptr);
        if (m_BoneSSBOMemory[f]) vkFreeMemory(m_Device, m_BoneSSBOMemory[f], nullptr);

        if (f < m_PrevBoneSSBOMapped.size() && m_PrevBoneSSBOMapped[f] && m_PrevBoneSSBOMemory[f]) {
            vkUnmapMemory(m_Device, m_PrevBoneSSBOMemory[f]);
        }
        if (f < m_PrevBoneSSBOBuffers.size() && m_PrevBoneSSBOBuffers[f]) vkDestroyBuffer(m_Device, m_PrevBoneSSBOBuffers[f], nullptr);
        if (f < m_PrevBoneSSBOMemory.size() && m_PrevBoneSSBOMemory[f])  vkFreeMemory(m_Device, m_PrevBoneSSBOMemory[f], nullptr);

        if (f < m_ObjExtraSSBOMapped.size() && m_ObjExtraSSBOMapped[f] && m_ObjExtraSSBOMemory[f]) {
            vkUnmapMemory(m_Device, m_ObjExtraSSBOMemory[f]);
        }
        if (f < m_ObjExtraSSBOBuffers.size() && m_ObjExtraSSBOBuffers[f]) vkDestroyBuffer(m_Device, m_ObjExtraSSBOBuffers[f], nullptr);
        if (f < m_ObjExtraSSBOMemory.size() && m_ObjExtraSSBOMemory[f])  vkFreeMemory(m_Device, m_ObjExtraSSBOMemory[f], nullptr);

        if (f < m_MaterialSSBOMapped.size() && m_MaterialSSBOMapped[f] && m_MaterialSSBOMemory[f]) {
            vkUnmapMemory(m_Device, m_MaterialSSBOMemory[f]);
        }
        if (f < m_MaterialSSBOBuffers.size() && m_MaterialSSBOBuffers[f]) vkDestroyBuffer(m_Device, m_MaterialSSBOBuffers[f], nullptr);
        if (f < m_MaterialSSBOMemory.size() && m_MaterialSSBOMemory[f])  vkFreeMemory(m_Device, m_MaterialSSBOMemory[f], nullptr);

        if (f < m_InstanceDataMapped.size() && m_InstanceDataMapped[f] && m_InstanceDataMemories[f]) {
            vkUnmapMemory(m_Device, m_InstanceDataMemories[f]);
        }
        if (f < m_InstanceDataBuffers.size() && m_InstanceDataBuffers[f]) vkDestroyBuffer(m_Device, m_InstanceDataBuffers[f], nullptr);
        if (f < m_InstanceDataMemories.size() && m_InstanceDataMemories[f]) vkFreeMemory(m_Device, m_InstanceDataMemories[f], nullptr);

        if (f < m_VisibleInstanceIdsMapped.size() && m_VisibleInstanceIdsMapped[f] && m_VisibleInstanceIdsMemories[f]) {
            vkUnmapMemory(m_Device, m_VisibleInstanceIdsMemories[f]);
        }
        if (f < m_VisibleInstanceIdsBuffers.size() && m_VisibleInstanceIdsBuffers[f]) vkDestroyBuffer(m_Device, m_VisibleInstanceIdsBuffers[f], nullptr);
        if (f < m_VisibleInstanceIdsMemories.size() && m_VisibleInstanceIdsMemories[f]) vkFreeMemory(m_Device, m_VisibleInstanceIdsMemories[f], nullptr);

        if (f < m_IndirectInitMapped.size() && m_IndirectInitMapped[f] && m_IndirectInitMemories[f]) {
            vkUnmapMemory(m_Device, m_IndirectInitMemories[f]);
        }
        if (f < m_IndirectInitBuffers.size() && m_IndirectInitBuffers[f]) vkDestroyBuffer(m_Device, m_IndirectInitBuffers[f], nullptr);
        if (f < m_IndirectInitMemories.size() && m_IndirectInitMemories[f]) vkFreeMemory(m_Device, m_IndirectInitMemories[f], nullptr);

        if (f < m_ClusterLightSSBOMapped.size() && m_ClusterLightSSBOMapped[f] && m_ClusterLightSSBOMemory[f]) {
            vkUnmapMemory(m_Device, m_ClusterLightSSBOMemory[f]);
        }
        if (f < m_ClusterLightSSBOBuffers.size() && m_ClusterLightSSBOBuffers[f]) vkDestroyBuffer(m_Device, m_ClusterLightSSBOBuffers[f], nullptr);
        if (f < m_ClusterLightSSBOMemory.size() && m_ClusterLightSSBOMemory[f])  vkFreeMemory(m_Device, m_ClusterLightSSBOMemory[f], nullptr);

        if (f < m_ClusterGridVmaAllocs.size() && m_ClusterGridVmaAllocs[f]) {
            VmaFreeBuffer(m_VmaAllocator, m_ClusterGridSSBOBuffers[f], m_ClusterGridVmaAllocs[f]);
        } else {
            if (f < m_ClusterGridSSBOBuffers.size() && m_ClusterGridSSBOBuffers[f]) vkDestroyBuffer(m_Device, m_ClusterGridSSBOBuffers[f], nullptr);
            if (f < m_ClusterGridSSBOMemory.size() && m_ClusterGridSSBOMemory[f])  vkFreeMemory(m_Device, m_ClusterGridSSBOMemory[f], nullptr);
        }

        if (m_BillboardVBMapped[f] && m_BillboardVBMemory[f]) {
            vkUnmapMemory(m_Device, m_BillboardVBMemory[f]);
        }
        if (m_BillboardVBBuffers[f]) vkDestroyBuffer(m_Device, m_BillboardVBBuffers[f], nullptr);
        if (m_BillboardVBMemory[f]) vkFreeMemory(m_Device, m_BillboardVBMemory[f], nullptr);

        if (f < m_GaussianVBVmaAllocs.size() && m_GaussianVBVmaAllocs[f]) {
            VmaFreeBuffer(m_VmaAllocator, m_GaussianVBBuffers[f], m_GaussianVBVmaAllocs[f]);
        } else {
            if (f < m_GaussianVBMapped.size() && m_GaussianVBMapped[f] && f < m_GaussianVBMemory.size() && m_GaussianVBMemory[f]) {
                vkUnmapMemory(m_Device, m_GaussianVBMemory[f]);
            }
            if (f < m_GaussianVBBuffers.size() && m_GaussianVBBuffers[f]) vkDestroyBuffer(m_Device, m_GaussianVBBuffers[f], nullptr);
            if (f < m_GaussianVBMemory.size() && m_GaussianVBMemory[f]) vkFreeMemory(m_Device, m_GaussianVBMemory[f], nullptr);
        }
    }
    m_SceneUBOBuffers.clear(); m_SceneUBOMemory.clear(); m_SceneUBOMapped.clear();
    m_PointShadowUBOBuffers.clear(); m_PointShadowUBOMemory.clear(); m_PointShadowUBOMapped.clear();
    m_ProbeFaceUBOBuffers.clear(); m_ProbeFaceUBOMemory.clear(); m_ProbeFaceUBOMapped.clear();
    m_ProbeCaptureGlobalSets.clear();
    m_LastPointShadowLightCount = 0;
    m_LastPointShadowEntityIDs.fill(0u);
    m_BoneSSBOBuffers.clear(); m_BoneSSBOMemory.clear(); m_BoneSSBOMapped.clear();
    m_PrevBoneSSBOBuffers.clear(); m_PrevBoneSSBOMemory.clear(); m_PrevBoneSSBOMapped.clear();
    m_ObjExtraSSBOBuffers.clear(); m_ObjExtraSSBOMemory.clear(); m_ObjExtraSSBOMapped.clear();
    m_MaterialSSBOBuffers.clear(); m_MaterialSSBOMemory.clear(); m_MaterialSSBOMapped.clear();
    m_InstanceDataBuffers.clear(); m_InstanceDataMemories.clear(); m_InstanceDataMapped.clear();
    m_VisibleInstanceIdsBuffers.clear(); m_VisibleInstanceIdsMemories.clear(); m_VisibleInstanceIdsMapped.clear();
    m_IndirectInitBuffers.clear(); m_IndirectInitMemories.clear(); m_IndirectInitMapped.clear();
    m_CascadeValid.fill(false);
    m_LastShadowScenePtr = nullptr;
    m_LastShadowEntitySig = 0;
    m_ClusterLightSSBOBuffers.clear(); m_ClusterLightSSBOMemory.clear(); m_ClusterLightSSBOMapped.clear();
    m_ClusterGridSSBOBuffers.clear(); m_ClusterGridSSBOMemory.clear(); m_ClusterGridVmaAllocs.clear();
    m_GlobalDescriptorSets.clear();
    m_TerrainDescriptorSets.clear();
    m_LastTerrainViews.clear();
    m_BillboardVBBuffers.clear(); m_BillboardVBMemory.clear(); m_BillboardVBMapped.clear(); m_BillboardVBCapacity.clear();
    m_GaussianVBBuffers.clear(); m_GaussianVBMemory.clear(); m_GaussianVBVmaAllocs.clear(); m_GaussianVBMapped.clear(); m_GaussianVBCapacity.clear();
    m_LastGaussianSplatCount = 0;

    auto destroyImg = [&](VkImage& img, VkDeviceMemory& mem, VkImageView& view) {
        if (view) { vkDestroyImageView(m_Device, view, nullptr); view = VK_NULL_HANDLE; }
        if (img)  { vkDestroyImage(m_Device, img, nullptr); img = VK_NULL_HANDLE; }
        if (mem)  { vkFreeMemory(m_Device, mem, nullptr); mem = VK_NULL_HANDLE; }
    };
    destroyImg(m_DefaultWhiteImg, m_DefaultWhiteMem, m_DefaultWhiteView);
    destroyImg(m_DefaultNormalImg, m_DefaultNormalMem, m_DefaultNormalView);
    destroyImg(m_DefaultArmImg, m_DefaultArmMem, m_DefaultArmView);
    destroyImg(m_DefaultBlackImg, m_DefaultBlackMem, m_DefaultBlackView);

    for (uint32_t c = 0; c < CSM_CASCADE_COUNT; ++c) {
        if (m_CsmFramebuffers[c]) { vkDestroyFramebuffer(m_Device, m_CsmFramebuffers[c], nullptr); m_CsmFramebuffers[c] = VK_NULL_HANDLE; }
        if (m_CsmSliceViews[c])   { vkDestroyImageView(m_Device, m_CsmSliceViews[c], nullptr); m_CsmSliceViews[c] = VK_NULL_HANDLE; }
    }
    destroyImg(m_CsmImage, m_CsmMemory, m_CsmArrayView);
    if (m_SpotShadowFramebuffer) { vkDestroyFramebuffer(m_Device, m_SpotShadowFramebuffer, nullptr); m_SpotShadowFramebuffer = VK_NULL_HANDLE; }
    destroyImg(m_SpotShadowImage, m_SpotShadowMemory, m_SpotShadowView);
    if (m_PointShadowAtlasFramebuffer) { vkDestroyFramebuffer(m_Device, m_PointShadowAtlasFramebuffer, nullptr); m_PointShadowAtlasFramebuffer = VK_NULL_HANDLE; }
    destroyImg(m_PointShadowAtlasImage, m_PointShadowAtlasMemory, m_PointShadowAtlasView);
    if (m_ShadowRenderPass)  { vkDestroyRenderPass(m_Device, m_ShadowRenderPass, nullptr); m_ShadowRenderPass = VK_NULL_HANDLE; }

    if (m_ShadowSampler) { vkDestroySampler(m_Device, m_ShadowSampler, nullptr); m_ShadowSampler = VK_NULL_HANDLE; }
    if (m_PbrSampler)    { vkDestroySampler(m_Device, m_PbrSampler, nullptr); m_PbrSampler = VK_NULL_HANDLE; }

    if (m_SceneDescriptorPool)    { vkDestroyDescriptorPool(m_Device, m_SceneDescriptorPool, nullptr); m_SceneDescriptorPool = VK_NULL_HANDLE; }
    if (m_ClusterPipelineLayout)  { vkDestroyPipelineLayout(m_Device, m_ClusterPipelineLayout, nullptr); m_ClusterPipelineLayout = VK_NULL_HANDLE; }
    if (m_TerrainPipelineLayout)  { vkDestroyPipelineLayout(m_Device, m_TerrainPipelineLayout, nullptr); m_TerrainPipelineLayout = VK_NULL_HANDLE; }
    if (m_GraphicsBindlessPipelineLayout) { vkDestroyPipelineLayout(m_Device, m_GraphicsBindlessPipelineLayout, nullptr); m_GraphicsBindlessPipelineLayout = VK_NULL_HANDLE; }
    if (m_GraphicsPipelineLayout) { vkDestroyPipelineLayout(m_Device, m_GraphicsPipelineLayout, nullptr); m_GraphicsPipelineLayout = VK_NULL_HANDLE; }
    if (m_TerrainSetLayout)       { vkDestroyDescriptorSetLayout(m_Device, m_TerrainSetLayout, nullptr); m_TerrainSetLayout = VK_NULL_HANDLE; }
    if (m_MaterialSetLayout)      { vkDestroyDescriptorSetLayout(m_Device, m_MaterialSetLayout, nullptr); m_MaterialSetLayout = VK_NULL_HANDLE; }
    if (m_GlobalSetLayout)        { vkDestroyDescriptorSetLayout(m_Device, m_GlobalSetLayout, nullptr); m_GlobalSetLayout = VK_NULL_HANDLE; }
    DestroyBindlessResources();

    m_PipelinesInitialized = false;
}

VkImageView VulkanDevice::ResolveTextureView(void* texture2DPtr, const std::string& path, bool isSRGB, VkImageView fallback) {
    Texture2D* tex = static_cast<Texture2D*>(texture2DPtr);
    std::shared_ptr<Texture2D> loaded;
    if (!tex && !path.empty()) {
        loaded = Texture2D::GetOrLoad(path, isSRGB);
        tex = loaded.get();
    }
    if (!tex) return fallback;

    const uintptr_t handle = tex->GetOrCreateVulkanHandle();
    if (handle == 0) return fallback;

    auto it = m_DescriptorViewMap.find(handle);
    return (it != m_DescriptorViewMap.end() && it->second != VK_NULL_HANDLE) ? it->second : fallback;
}

VkDescriptorSet VulkanDevice::GetOrCreateMaterialSet(VkImageView albedo, VkImageView normal, VkImageView arm,
                                                       VkImageView shade, VkImageView matcap) {
    if (!m_SceneDescriptorPool || !m_MaterialSetLayout) return VK_NULL_HANDLE;
    if (!albedo) albedo = m_DefaultWhiteView;
    if (!normal) normal = m_DefaultNormalView;
    if (!arm)    arm = m_DefaultArmView;
    if (!shade)  shade = m_DefaultWhiteView;
    if (!matcap) matcap = m_DefaultBlackView;

    VulkanMaterialKey key{
        reinterpret_cast<uintptr_t>(albedo),
        reinterpret_cast<uintptr_t>(normal),
        reinterpret_cast<uintptr_t>(arm),
        reinterpret_cast<uintptr_t>(shade),
        reinterpret_cast<uintptr_t>(matcap)
    };
    auto it = m_MaterialSetCache.find(key);
    if (it != m_MaterialSetCache.end()) return it->second;

    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = m_SceneDescriptorPool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &m_MaterialSetLayout;

    VkDescriptorSet set = VK_NULL_HANDLE;
    if (vkAllocateDescriptorSets(m_Device, &allocInfo, &set) != VK_SUCCESS) {
        auto fallbackIt = m_MaterialSetCache.find({
            reinterpret_cast<uintptr_t>(m_DefaultWhiteView),
            reinterpret_cast<uintptr_t>(m_DefaultNormalView),
            reinterpret_cast<uintptr_t>(m_DefaultArmView),
            reinterpret_cast<uintptr_t>(m_DefaultWhiteView),
            reinterpret_cast<uintptr_t>(m_DefaultBlackView)
        });
        return (fallbackIt != m_MaterialSetCache.end()) ? fallbackIt->second : VK_NULL_HANDLE;
    }

    std::array<VkDescriptorImageInfo, 5> imgs = {{
        { m_PbrSampler, albedo, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { m_PbrSampler, normal, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { m_PbrSampler, arm,    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { m_PbrSampler, shade,  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { m_PbrSampler, matcap, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }
    }};

    std::array<VkWriteDescriptorSet, 5> writes{};
    for (uint32_t i = 0; i < 5; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[i].pImageInfo = &imgs[i];
    }
    vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    m_MaterialSetCache[key] = set;
    return set;
}

VkDescriptorSet VulkanDevice::GetOrCreateDecalMaterialSet(VkImageView albedo) {
    if (!m_SceneDescriptorPool || !m_MaterialSetLayout || !m_HdrDepth.view) return VK_NULL_HANDLE;
    if (!albedo) albedo = m_DefaultWhiteView;

    const uintptr_t key = reinterpret_cast<uintptr_t>(albedo);
    auto it = m_DecalMaterialSetCache.find(key);
    if (it != m_DecalMaterialSetCache.end()) return it->second;

    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = m_SceneDescriptorPool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &m_MaterialSetLayout;

    VkDescriptorSet set = VK_NULL_HANDLE;
    if (vkAllocateDescriptorSets(m_Device, &allocInfo, &set) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }

    VkSampler depthSamp = m_PostNearestSampler ? m_PostNearestSampler : m_PbrSampler;
    std::array<VkDescriptorImageInfo, 5> imgs = {{
        { m_PbrSampler, albedo,              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { m_PbrSampler, m_DefaultNormalView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { depthSamp,    m_HdrDepth.view,     VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL },
        { m_PbrSampler, m_DefaultWhiteView,  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { m_PbrSampler, m_DefaultBlackView,  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }
    }};
    std::array<VkWriteDescriptorSet, 5> writes{};
    for (uint32_t i = 0; i < 5; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[i].pImageInfo = &imgs[i];
    }
    vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    m_DecalMaterialSetCache[key] = set;
    return set;
}

void VulkanDevice::RefreshDecalMaterialSets() {
    if (!m_Device || !m_HdrDepth.view || m_DecalMaterialSetCache.empty()) return;
    VkSampler depthSamp = m_PostNearestSampler ? m_PostNearestSampler : m_PbrSampler;
    VkDescriptorImageInfo depthInfo{ depthSamp, m_HdrDepth.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
    std::vector<VkWriteDescriptorSet> writes;
    writes.reserve(m_DecalMaterialSetCache.size());
    for (const auto& [key, set] : m_DecalMaterialSetCache) {
        if (!set) continue;
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = set;
        w.dstBinding = 2;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &depthInfo;
        writes.push_back(w);
    }
    if (!writes.empty()) {
        vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    }
}

VkDescriptorSet VulkanDevice::GetOrCreateWaterMaterialSet(VkImageView albedo, VkImageView waveNormal) {
    if (!m_SceneDescriptorPool || !m_MaterialSetLayout || !m_HdrDepth.view) return VK_NULL_HANDLE;
    if (!albedo) albedo = m_DefaultWhiteView;
    if (!waveNormal) waveNormal = m_DefaultNormalView;

    VulkanMaterialKey key{
        reinterpret_cast<uintptr_t>(albedo),
        reinterpret_cast<uintptr_t>(waveNormal),
        0,
        0,
        0
    };
    auto it = m_WaterMaterialSetCache.find(key);
    if (it != m_WaterMaterialSetCache.end()) return it->second;

    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = m_SceneDescriptorPool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &m_MaterialSetLayout;

    VkDescriptorSet set = VK_NULL_HANDLE;
    if (vkAllocateDescriptorSets(m_Device, &allocInfo, &set) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }

    VkSampler depthSamp = m_PostNearestSampler ? m_PostNearestSampler : m_PbrSampler;
    std::array<VkDescriptorImageInfo, 5> imgs = {{
        { m_PbrSampler, albedo,             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { m_PbrSampler, waveNormal,         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { depthSamp,    m_HdrDepth.view,    VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL },
        { m_PbrSampler, m_DefaultWhiteView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { m_PbrSampler, m_DefaultBlackView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }
    }};
    std::array<VkWriteDescriptorSet, 5> writes{};
    for (uint32_t i = 0; i < 5; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[i].pImageInfo = &imgs[i];
    }
    vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    m_WaterMaterialSetCache[key] = set;
    return set;
}

void VulkanDevice::RefreshWaterMaterialSets() {
    if (!m_Device || !m_HdrDepth.view || m_WaterMaterialSetCache.empty()) return;
    VkSampler depthSamp = m_PostNearestSampler ? m_PostNearestSampler : m_PbrSampler;
    VkDescriptorImageInfo depthInfo{ depthSamp, m_HdrDepth.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
    std::vector<VkWriteDescriptorSet> writes;
    writes.reserve(m_WaterMaterialSetCache.size());
    for (const auto& [key, set] : m_WaterMaterialSetCache) {
        if (!set) continue;
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = set;
        w.dstBinding = 2;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &depthInfo;
        writes.push_back(w);
    }
    if (!writes.empty()) {
        vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    }
}

static Vec4 MakeVulkanTangent(const Vec3& n, const Vec3& t, float sign) {
    const float handed = (sign < 0.0f) ? -1.0f : 1.0f;
    if (t.LengthSquared() > 1e-5f) {
        Vec3 tn = (t - n * Vec3::Dot(n, t)).Normalized();
        if (tn.LengthSquared() > 1e-5f) return Vec4(tn.x, tn.y, tn.z, handed);
    }
    Vec3 fallback = (std::abs(n.y) < 0.99f) ? Vec3(0.0f, 1.0f, 0.0f) : Vec3(1.0f, 0.0f, 0.0f);
    Vec3 ortho = Vec3::Cross(fallback, n).Normalized();
    return Vec4(ortho.x, ortho.y, ortho.z, 1.0f);
}

// Morph targets change CPU-side vertex positions in Model::UpdateMorphTargets. Rebuild the vertex buffer
// when a submesh's MorphVersion moves. Replace-and-defer: the new buffer is host-visible and persistently
// mapped, and the old one is freed after the frames in flight that may still read it have finished.
void VulkanDevice::RefreshMorphSubmeshes(const void* modelPtr, VulkanModelCacheEntry& entry) {
    const Model* model = static_cast<const Model*>(modelPtr);
    const auto& submeshes = model->GetSubmeshes();
    const size_t count = std::min(submeshes.size(), entry.Submeshes.size());
    for (size_t s = 0; s < count; ++s) {
        const Submesh& sub = submeshes[s];
        VulkanGpuMesh& gpuSub = entry.Submeshes[s];
        if (sub.MorphDeltas.empty() || gpuSub.MorphVersion == sub.MorphVersion) continue;
        if (sub.CPUBuffers_Vertices.size() != gpuSub.VertexCount || gpuSub.IsSkinned) continue;

        std::vector<VulkanVertex> verts(sub.CPUBuffers_Vertices.size());
        Vec3 bMin = sub.CPUBuffers_Vertices[0].Position;
        Vec3 bMax = bMin;
        for (size_t i = 0; i < sub.CPUBuffers_Vertices.size(); ++i) {
            const auto& sv = sub.CPUBuffers_Vertices[i];
            verts[i].Position = sv.Position;
            verts[i].Normal = sv.Normal;
            verts[i].TexCoord = sv.TexCoord;
            verts[i].Color = { sv.Color.x, sv.Color.y, sv.Color.z, 1.0f };
            verts[i].Tangent = MakeVulkanTangent(sv.Normal, sv.Tangent, sv.TangentSign);
            verts[i].SmoothNormal = (sv.SmoothNormal.LengthSquared() > 1e-6f) ? sv.SmoothNormal.Normalized() : sv.Normal;
            bMin.x = std::min(bMin.x, sv.Position.x);
            bMin.y = std::min(bMin.y, sv.Position.y);
            bMin.z = std::min(bMin.z, sv.Position.z);
            bMax.x = std::max(bMax.x, sv.Position.x);
            bMax.y = std::max(bMax.y, sv.Position.y);
            bMax.z = std::max(bMax.z, sv.Position.z);
        }

        const VkDeviceSize bytes = verts.size() * sizeof(VulkanVertex);
        VkBuffer newBuf = VK_NULL_HANDLE;
        VkDeviceMemory newMem = VK_NULL_HANDLE;
        void* newVma = nullptr;
        void* mapped = nullptr;
        const bool created = CreateBuffer(bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                          newBuf, newMem, &newVma, true, &mapped);
        if (!created || !mapped) {
            QueueDeferredBufferDestroy(newBuf, newMem, newVma);
            continue;
        }
        std::memcpy(mapped, verts.data(), bytes);

        QueueDeferredBufferDestroy(gpuSub.VertexBuffer, gpuSub.VertexMemory, gpuSub.VertexVmaAlloc);
        gpuSub.VertexBuffer = newBuf;
        gpuSub.VertexMemory = newMem;
        gpuSub.VertexVmaAlloc = newVma;
        gpuSub.MorphVersion = sub.MorphVersion;
        gpuSub.BoundsMin = bMin;
        gpuSub.BoundsMax = bMax;
        gpuSub.BoundingRadius = std::max(((bMax - bMin) * 0.5f).Length(), 0.1f);
    }
}

const VulkanModelCacheEntry* VulkanDevice::GetOrCreateModelSubmeshes(const void* modelPtr) {
    if (!modelPtr) return nullptr;
    const Model* model = static_cast<const Model*>(modelPtr);

    auto existing = m_ModelCache.find(modelPtr);
    if (existing != m_ModelCache.end()) {
        RefreshMorphSubmeshes(modelPtr, existing->second);
        return &existing->second;
    }

    VulkanModelCacheEntry entry;
    const auto& submeshes = model->GetSubmeshes();
    entry.Submeshes.reserve(submeshes.size());

    for (const auto& sub : submeshes) {
        VulkanGpuMesh gpuSub{};
        if (sub.CPUBuffers_Vertices.empty() || sub.CPUBuffers_Indices.empty()) {
            entry.Submeshes.push_back(gpuSub);
            continue;
        }

        const bool hasSkin = !sub.CPUBuffers_SkinInfluences.empty() &&
                             sub.CPUBuffers_SkinInfluences.size() == sub.CPUBuffers_Vertices.size() &&
                             sub.SkinClusterCount > 0;
        gpuSub.IsSkinned = hasSkin;
        gpuSub.HasAlphaCutout = sub.HasAlphaCutout;
        gpuSub.AlphaMode = static_cast<uint8_t>(sub.AlphaMode);
        gpuSub.AlphaCutoff = sub.AlphaCutoff;
        gpuSub.RenderQueueOffset = sub.RenderQueueOffset;
        gpuSub.DoubleSided = sub.DoubleSided;
        gpuSub.VertexCount = static_cast<uint32_t>(sub.CPUBuffers_Vertices.size());
        gpuSub.MorphVersion = sub.MorphVersion;
        gpuSub.IndexCount = static_cast<uint32_t>(sub.CPUBuffers_Indices.size());

        Vec3 bMin = sub.CPUBuffers_Vertices[0].Position;
        Vec3 bMax = bMin;
        for (const auto& sv : sub.CPUBuffers_Vertices) {
            bMin.x = std::min(bMin.x, sv.Position.x);
            bMin.y = std::min(bMin.y, sv.Position.y);
            bMin.z = std::min(bMin.z, sv.Position.z);
            bMax.x = std::max(bMax.x, sv.Position.x);
            bMax.y = std::max(bMax.y, sv.Position.y);
            bMax.z = std::max(bMax.z, sv.Position.z);
        }
        gpuSub.BoundsMin = bMin;
        gpuSub.BoundsMax = bMax;
        gpuSub.BoundingRadius = std::max(((bMax - bMin) * 0.5f).Length(), 0.1f);

        auto makeTan = MakeVulkanTangent;

        bool vbOk = false;
        if (hasSkin) {
            std::vector<VulkanSkinnedVertex> sVerts(sub.CPUBuffers_Vertices.size());
            for (size_t i = 0; i < sub.CPUBuffers_Vertices.size(); ++i) {
                const auto& sv = sub.CPUBuffers_Vertices[i];
                const auto& sk = sub.CPUBuffers_SkinInfluences[i];
                sVerts[i].Position = sv.Position;
                sVerts[i].Normal = sv.Normal;
                sVerts[i].TexCoord = sv.TexCoord;
                sVerts[i].Color = { sv.Color.x, sv.Color.y, sv.Color.z, 1.0f };
                sVerts[i].Tangent = makeTan(sv.Normal, sv.Tangent, sv.TangentSign);
                sVerts[i].SmoothNormal = (sv.SmoothNormal.LengthSquared() > 1e-6f) ? sv.SmoothNormal.Normalized() : sv.Normal;
                for (int k = 0; k < 4; ++k) {
                    sVerts[i].JointIndices[k] = sk.JointIndices[k];
                    sVerts[i].JointWeights[k] = sk.Weights[k];
                }
            }
            vbOk = UploadStaticBuffer(sVerts.data(), sVerts.size() * sizeof(VulkanSkinnedVertex),
                                      VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, gpuSub.VertexBuffer, gpuSub.VertexMemory, &gpuSub.VertexVmaAlloc);
        } else {
            std::vector<VulkanVertex> verts(sub.CPUBuffers_Vertices.size());
            for (size_t i = 0; i < sub.CPUBuffers_Vertices.size(); ++i) {
                const auto& sv = sub.CPUBuffers_Vertices[i];
                verts[i].Position = sv.Position;
                verts[i].Normal = sv.Normal;
                verts[i].TexCoord = sv.TexCoord;
                verts[i].Color = { sv.Color.x, sv.Color.y, sv.Color.z, 1.0f };
                verts[i].Tangent = makeTan(sv.Normal, sv.Tangent, sv.TangentSign);
                verts[i].SmoothNormal = (sv.SmoothNormal.LengthSquared() > 1e-6f) ? sv.SmoothNormal.Normalized() : sv.Normal;
            }
            vbOk = UploadStaticBuffer(verts.data(), verts.size() * sizeof(VulkanVertex),
                                      VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, gpuSub.VertexBuffer, gpuSub.VertexMemory, &gpuSub.VertexVmaAlloc);
        }

        std::vector<uint32_t> optimizedBaseIndices = sub.CPUBuffers_Indices;
        if (!hasSkin && !sub.HasAlphaCutout && optimizedBaseIndices.size() >= 12) {
            MeshOptimizer::OptimizeVertexCacheAndOverdraw(sub.CPUBuffers_Vertices, optimizedBaseIndices);
        }
        const bool ibOk = UploadStaticBuffer(optimizedBaseIndices.data(),
                                             optimizedBaseIndices.size() * sizeof(uint32_t),
                                             VK_BUFFER_USAGE_INDEX_BUFFER_BIT, gpuSub.IndexBuffer, gpuSub.IndexMemory, &gpuSub.IndexVmaAlloc);
        if (!vbOk || !ibOk) {
            DestroyMesh(gpuSub);
            entry.Submeshes.push_back(VulkanGpuMesh{});
            continue;
        }

        gpuSub.LodIndexBuffers[0] = gpuSub.IndexBuffer;
        gpuSub.LodIndexCounts[0] = gpuSub.IndexCount;
        gpuSub.MaxLodLevel = 0;
        for (uint32_t l = 1; l < 4u && l < static_cast<uint32_t>(sub.LODs.size()); ++l) {
            const auto& lodIndices = sub.LODs[l].Indices;
            if (lodIndices.empty() || lodIndices.size() >= sub.CPUBuffers_Indices.size()) continue;
            if (UploadStaticBuffer(lodIndices.data(),
                                   lodIndices.size() * sizeof(uint32_t),
                                   VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                   gpuSub.LodIndexBuffers[l],
                                   gpuSub.LodIndexMemories[l],
                                   &gpuSub.LodIndexVmaAllocs[l])) {
                gpuSub.LodIndexCounts[l] = static_cast<uint32_t>(lodIndices.size());
                gpuSub.MaxLodLevel = l;
            }
        }

        // Meshlet bounds and cones are baked from base positions, so morph submeshes skip them to stay culled correctly.
        if (!hasSkin && !sub.HasAlphaCutout && sub.MorphDeltas.empty() && optimizedBaseIndices.size() >= 6000) {
            // Coarse 255v/512t clusters cut indirect draw count & CPU cull work by 4x on non-mesh-shader GPUs (e.g. RX 580)
            const auto meshlets = MeshOptimizer::BuildMeshlets(sub.CPUBuffers_Vertices, optimizedBaseIndices, 255, 512);
            if (!meshlets.Clusters.empty()) {
                std::vector<uint32_t> clusterIndices;
                clusterIndices.reserve(meshlets.Clusters.size() * 512 * 3);
                std::vector<VulkanMeshletCpuMeta> cpuMeta;
                cpuMeta.reserve(meshlets.Clusters.size());
                for (const auto& cl : meshlets.Clusters) {
                    VulkanMeshletCpuMeta meta{};
                    meta.BoundsCenter = cl.BoundsCenter;
                    meta.BoundsRadius = cl.BoundsRadius;
                    meta.ConeAxis = cl.ConeAxis;
                    meta.ConeCutoff = cl.ConeCutoff;
                    meta.FirstIndex = static_cast<uint32_t>(clusterIndices.size());
                    meta.IndexCount = static_cast<uint32_t>(cl.TriangleCount * 3);
                    for (size_t ti = 0; ti < cl.TriangleCount; ++ti) {
                        const uint8_t i0 = meshlets.MeshletTriangles[cl.TriangleOffset + ti * 3 + 0];
                        const uint8_t i1 = meshlets.MeshletTriangles[cl.TriangleOffset + ti * 3 + 1];
                        const uint8_t i2 = meshlets.MeshletTriangles[cl.TriangleOffset + ti * 3 + 2];
                        clusterIndices.push_back(meshlets.MeshletVertices[cl.VertexOffset + i0]);
                        clusterIndices.push_back(meshlets.MeshletVertices[cl.VertexOffset + i1]);
                        clusterIndices.push_back(meshlets.MeshletVertices[cl.VertexOffset + i2]);
                    }
                    cpuMeta.push_back(meta);
                }
                if (UploadStaticBuffer(clusterIndices.data(), clusterIndices.size() * sizeof(uint32_t),
                                       VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                       gpuSub.MeshletIndexBuffer, gpuSub.MeshletIndexMemory, &gpuSub.MeshletIndexVmaAlloc)) {
                    gpuSub.MeshletIndexCount = static_cast<uint32_t>(clusterIndices.size());
                    gpuSub.MeshletClusterCount = static_cast<uint32_t>(meshlets.Clusters.size());
                    gpuSub.Meshlets = std::move(cpuMeta);
                }
            }
        }

        gpuSub.AlbedoView   = ResolveTextureView(sub.AlbedoMap.get(), "", true, m_DefaultWhiteView);
        gpuSub.NormalView   = ResolveTextureView(sub.NormalMap.get(), "", false, m_DefaultNormalView);
        gpuSub.ArmView      = ResolveTextureView(sub.ORMMap.get(), "", false, m_DefaultArmView);
        gpuSub.EmissiveView = ResolveTextureView(sub.EmissiveMap.get(), "", true, VK_NULL_HANDLE);
        gpuSub.ShadeView    = ResolveTextureView(sub.ShadeMap.get(), sub.CachedShadePath, true, m_DefaultWhiteView);
        gpuSub.MatcapView   = ResolveTextureView(sub.MatcapMap.get(), sub.CachedMatcapPath, true, m_DefaultBlackView);
        if (sub.AlphaMode != MaterialAlphaMode::Blend && sub.AlbedoMap && sub.AlbedoMap->HasAlphaCutout()) {
            gpuSub.HasAlphaCutout = true;
        }

        entry.Submeshes.push_back(gpuSub);
    }

    // Compute combined local-space bounding sphere across impostor-eligible static submeshes
    // so multi-submesh models (e.g., trunk + canopy) transition coherently to impostors.
    Vec3 combMin(1e9f, 1e9f, 1e9f);
    Vec3 combMax(-1e9f, -1e9f, -1e9f);
    bool anyStaticNonBlend = false;
    for (const auto& sub : entry.Submeshes) {
        if (sub.IsSkinned || sub.VertexBuffer == VK_NULL_HANDLE || sub.IndexBuffer == VK_NULL_HANDLE ||
            sub.IndexCount == 0 || sub.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Blend)) {
            continue;
        }
        combMin.x = std::min(combMin.x, sub.BoundsMin.x);
        combMin.y = std::min(combMin.y, sub.BoundsMin.y);
        combMin.z = std::min(combMin.z, sub.BoundsMin.z);
        combMax.x = std::max(combMax.x, sub.BoundsMax.x);
        combMax.y = std::max(combMax.y, sub.BoundsMax.y);
        combMax.z = std::max(combMax.z, sub.BoundsMax.z);
        anyStaticNonBlend = true;
    }
    if (anyStaticNonBlend) {
        entry.CombinedBoundsCenter = (combMin + combMax) * 0.5f;
        entry.CombinedBoundingRadius = std::max(((combMax - combMin) * 0.5f).Length(), 0.25f);
        entry.HasImpostorEligibleSubmeshes = true;
    }

    auto [it, inserted] = m_ModelCache.emplace(modelPtr, std::move(entry));
    return &it->second;
}

// =============================================================================
// Phase 6A: GPU Compute Particles (65,536 capacity, curl-noise sim & indirect draw)
// =============================================================================
bool VulkanDevice::CreateGpuParticleResources() {
    DestroyGpuParticleResources();
    if (!m_Device) return false;

    const VkDeviceSize particleBufferSize = static_cast<VkDeviceSize>(VULKAN_MAX_GPU_PARTICLES) * sizeof(VulkanGpuParticle);
    if (!CreateBuffer(particleBufferSize,
                      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                      m_GpuParticleBuffer, m_GpuParticleMemory, &m_GpuParticleVmaAlloc)) {
        DestroyGpuParticleResources();
        return false;
    }

    const VkDeviceSize indirectCmdSize = sizeof(VulkanParticleIndirectCmd);
    if (!CreateBuffer(indirectCmdSize,
                      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                      m_GpuParticleIndirectBuffer, m_GpuParticleIndirectMemory, &m_GpuParticleIndirectVmaAlloc)) {
        DestroyGpuParticleResources();
        return false;
    }

    const VkDeviceSize aliveBufferSize = static_cast<VkDeviceSize>(VULKAN_MAX_GPU_PARTICLES) * sizeof(uint32_t);
    if (!CreateBuffer(aliveBufferSize,
                      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                      m_GpuParticleAliveBuffer, m_GpuParticleAliveMemory, &m_GpuParticleAliveVmaAlloc)) {
        DestroyGpuParticleResources();
        return false;
    }

    {
        std::array<VkDescriptorSetLayoutBinding, 3> bindings{};
        bindings[0] = { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_VERTEX_BIT, nullptr };
        bindings[1] = { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        bindings[2] = { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_VERTEX_BIT, nullptr };

        VkDescriptorSetLayoutCreateInfo dslInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        dslInfo.bindingCount = static_cast<uint32_t>(bindings.size());
        dslInfo.pBindings = bindings.data();
        if (vkCreateDescriptorSetLayout(m_Device, &dslInfo, nullptr, &m_GpuParticleSetLayout) != VK_SUCCESS) {
            DestroyGpuParticleResources();
            return false;
        }

        VkPushConstantRange simPush{};
        simPush.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        simPush.offset = 0;
        simPush.size = sizeof(VulkanParticleEmitPush);

        VkPipelineLayoutCreateInfo plInfo{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        plInfo.setLayoutCount = 1;
        plInfo.pSetLayouts = &m_GpuParticleSetLayout;
        plInfo.pushConstantRangeCount = 1;
        plInfo.pPushConstantRanges = &simPush;
        if (vkCreatePipelineLayout(m_Device, &plInfo, nullptr, &m_GpuParticlePipelineLayout) != VK_SUCCESS) {
            DestroyGpuParticleResources();
            return false;
        }

        VkDescriptorPoolSize poolSize{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 3 };
        VkDescriptorPoolCreateInfo poolInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
        poolInfo.maxSets = 1;
        poolInfo.poolSizeCount = 1;
        poolInfo.pPoolSizes = &poolSize;
        if (vkCreateDescriptorPool(m_Device, &poolInfo, nullptr, &m_GpuParticleDescriptorPool) != VK_SUCCESS) {
            DestroyGpuParticleResources();
            return false;
        }

        VkDescriptorSetAllocateInfo allocInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        allocInfo.descriptorPool = m_GpuParticleDescriptorPool;
        allocInfo.descriptorSetCount = 1;
        allocInfo.pSetLayouts = &m_GpuParticleSetLayout;
        if (vkAllocateDescriptorSets(m_Device, &allocInfo, &m_GpuParticleDescriptorSet) != VK_SUCCESS) {
            DestroyGpuParticleResources();
            return false;
        }

        VkDescriptorBufferInfo bInfo0{ m_GpuParticleBuffer, 0, particleBufferSize };
        VkDescriptorBufferInfo bInfo1{ m_GpuParticleIndirectBuffer, 0, indirectCmdSize };
        VkDescriptorBufferInfo bInfo2{ m_GpuParticleAliveBuffer, 0, aliveBufferSize };

        std::array<VkWriteDescriptorSet, 3> writes{};
        writes[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_GpuParticleDescriptorSet, 0, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bInfo0, nullptr };
        writes[1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_GpuParticleDescriptorSet, 1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bInfo1, nullptr };
        writes[2] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_GpuParticleDescriptorSet, 2, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bInfo2, nullptr };
        vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    }

    auto buildComputePipe = [&](const uint32_t* spv, size_t spvSize, VkPipelineLayout layout) -> VkPipeline {
        VkShaderModule mod = CreateShaderModule(spv, spvSize);
        if (!mod) return VK_NULL_HANDLE;
        VkPipelineShaderStageCreateInfo stage{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO };
        stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; stage.module = mod; stage.pName = "main";
        VkComputePipelineCreateInfo cpi{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
        cpi.stage = stage; cpi.layout = layout;
        VkPipeline pipe = VK_NULL_HANDLE;
        vkCreateComputePipelines(m_Device, VK_NULL_HANDLE, 1, &cpi, nullptr, &pipe);
        vkDestroyShaderModule(m_Device, mod, nullptr);
        return pipe;
    };

    m_ParticleEmitPipeline = buildComputePipe(Shaders::kShader_ParticleEmit_CS, sizeof(Shaders::kShader_ParticleEmit_CS), m_GpuParticlePipelineLayout);
    m_ParticleSimPipeline  = buildComputePipe(Shaders::kShader_ParticleSim_CS, sizeof(Shaders::kShader_ParticleSim_CS), m_GpuParticlePipelineLayout);

    VkPushConstantRange partPush{ VK_SHADER_STAGE_VERTEX_BIT, 0, 96 };
    VkPipelineLayoutCreateInfo renderPlInfo{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    renderPlInfo.setLayoutCount = 1;
    renderPlInfo.pSetLayouts = &m_GpuParticleSetLayout;
    renderPlInfo.pushConstantRangeCount = 1;
    renderPlInfo.pPushConstantRanges = &partPush;
    if (vkCreatePipelineLayout(m_Device, &renderPlInfo, nullptr, &m_GpuParticleRenderLayout) == VK_SUCCESS) {
        VkShaderModule vs = CreateShaderModule(Shaders::kShader_GpuParticle_VS, sizeof(Shaders::kShader_GpuParticle_VS));
        VkShaderModule fs = CreateShaderModule(Shaders::kShader_GpuParticle_FS, sizeof(Shaders::kShader_GpuParticle_FS));
        if (vs && fs) {
            std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
            stages[0] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main", nullptr };
            stages[1] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main", nullptr };

            VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
            VkPipelineInputAssemblyStateCreateInfo ia{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
            ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

            VkPipelineViewportStateCreateInfo vp{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
            vp.viewportCount = 1; vp.scissorCount = 1;

            VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
            rs.polygonMode = VK_POLYGON_MODE_FILL;
            rs.cullMode = VK_CULL_MODE_NONE;
            rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
            rs.lineWidth = 1.0f;

            VkPipelineMultisampleStateCreateInfo ms{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
            ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

            VkPipelineDepthStencilStateCreateInfo ds{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
            ds.depthTestEnable = VK_TRUE;
            ds.depthWriteEnable = VK_FALSE;
            ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;

            VkPipelineColorBlendAttachmentState cbAttAlpha{};
            cbAttAlpha.blendEnable = VK_TRUE;
            cbAttAlpha.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            cbAttAlpha.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            cbAttAlpha.colorBlendOp = VK_BLEND_OP_ADD;
            cbAttAlpha.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            cbAttAlpha.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            cbAttAlpha.alphaBlendOp = VK_BLEND_OP_ADD;
            cbAttAlpha.colorWriteMask = 0xF;

            std::array<VkPipelineColorBlendAttachmentState, 3> cbAtts{};
            cbAtts[0] = cbAttAlpha;
            cbAtts[1].colorWriteMask = 0;
            cbAtts[2].colorWriteMask = 0;

            VkPipelineColorBlendStateCreateInfo cb{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
            cb.attachmentCount = static_cast<uint32_t>(cbAtts.size());
            cb.pAttachments = cbAtts.data();

            std::array<VkDynamicState, 2> dynStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
            VkPipelineDynamicStateCreateInfo dyn{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
            dyn.dynamicStateCount = 2;
            dyn.pDynamicStates = dynStates.data();

            VkGraphicsPipelineCreateInfo gpi{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
            gpi.stageCount = 2;
            gpi.pStages = stages.data();
            gpi.pVertexInputState = &vi;
            gpi.pInputAssemblyState = &ia;
            gpi.pViewportState = &vp;
            gpi.pRasterizationState = &rs;
            gpi.pMultisampleState = &ms;
            gpi.pDepthStencilState = &ds;
            gpi.pColorBlendState = &cb;
            gpi.pDynamicState = &dyn;
            gpi.layout = m_GpuParticleRenderLayout;
            gpi.renderPass = m_WaterRenderPass ? m_WaterRenderPass : m_HdrRenderPass;
            gpi.subpass = 0;

            vkCreateGraphicsPipelines(m_Device, VK_NULL_HANDLE, 1, &gpi, nullptr, &m_GpuParticleAlphaPipeline);

            cbAtts[0].srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            cbAtts[0].dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
            cbAtts[0].srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            cbAtts[0].dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            vkCreateGraphicsPipelines(m_Device, VK_NULL_HANDLE, 1, &gpi, nullptr, &m_GpuParticleAdditivePipeline);
        }
        if (vs) vkDestroyShaderModule(m_Device, vs, nullptr);
        if (fs) vkDestroyShaderModule(m_Device, fs, nullptr);
    }

    return (m_ParticleEmitPipeline && m_ParticleSimPipeline && m_GpuParticleAlphaPipeline);
}

void VulkanDevice::DestroyGpuParticleResources() {
    if (!m_Device) return;
    auto destroyPipe = [&](VkPipeline& p) { if (p) { vkDestroyPipeline(m_Device, p, nullptr); p = VK_NULL_HANDLE; } };
    destroyPipe(m_ParticleEmitPipeline);
    destroyPipe(m_ParticleSimPipeline);
    destroyPipe(m_GpuParticleAlphaPipeline);
    destroyPipe(m_GpuParticleAdditivePipeline);

    auto freeBuf = [&](VkBuffer& buf, VkDeviceMemory& mem, void*& alloc) {
        if (alloc) { VmaFreeBuffer(m_VmaAllocator, buf, alloc); buf = VK_NULL_HANDLE; mem = VK_NULL_HANDLE; alloc = nullptr; }
        else {
            if (buf) { vkDestroyBuffer(m_Device, buf, nullptr); buf = VK_NULL_HANDLE; }
            if (mem) { vkFreeMemory(m_Device, mem, nullptr); mem = VK_NULL_HANDLE; }
        }
    };
    freeBuf(m_GpuParticleBuffer, m_GpuParticleMemory, m_GpuParticleVmaAlloc);
    freeBuf(m_GpuParticleIndirectBuffer, m_GpuParticleIndirectMemory, m_GpuParticleIndirectVmaAlloc);
    freeBuf(m_GpuParticleAliveBuffer, m_GpuParticleAliveMemory, m_GpuParticleAliveVmaAlloc);

    if (m_GpuParticleDescriptorPool) { vkDestroyDescriptorPool(m_Device, m_GpuParticleDescriptorPool, nullptr); m_GpuParticleDescriptorPool = VK_NULL_HANDLE; }
    if (m_GpuParticleRenderLayout) { vkDestroyPipelineLayout(m_Device, m_GpuParticleRenderLayout, nullptr); m_GpuParticleRenderLayout = VK_NULL_HANDLE; }
    if (m_GpuParticlePipelineLayout) { vkDestroyPipelineLayout(m_Device, m_GpuParticlePipelineLayout, nullptr); m_GpuParticlePipelineLayout = VK_NULL_HANDLE; }
    if (m_GpuParticleSetLayout) { vkDestroyDescriptorSetLayout(m_Device, m_GpuParticleSetLayout, nullptr); m_GpuParticleSetLayout = VK_NULL_HANDLE; }
}

// =============================================================================
// Phase 6B + Boost 2.3: GTAO & 64-Slice Temporal Froxel Volumetric Fog (160 x 90 x 64)
// =============================================================================
bool VulkanDevice::CreateVolumetricFogResources() {
    DestroyVolumetricFogResources();
    if (!m_Device) return false;

    auto create3DImage = [&](VkImage& img, VkDeviceMemory& mem, VkImageView& view) -> bool {
        VkImageCreateInfo imgInfo{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
        imgInfo.imageType = VK_IMAGE_TYPE_3D;
        imgInfo.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        imgInfo.extent = { VOLUMETRIC_FROXEL_X, VOLUMETRIC_FROXEL_Y, VOLUMETRIC_FROXEL_Z };
        imgInfo.mipLevels = 1;
        imgInfo.arrayLayers = 1;
        imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imgInfo.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        imgInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkCreateImage(m_Device, &imgInfo, nullptr, &img) != VK_SUCCESS) return false;

        VkMemoryRequirements memReq;
        vkGetImageMemoryRequirements(m_Device, img, &memReq);
        VkMemoryAllocateInfo alloc{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        alloc.allocationSize = memReq.size;
        alloc.memoryTypeIndex = FindMemoryTypeLocal(m_PhysicalDevice, memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vkAllocateMemory(m_Device, &alloc, nullptr, &mem) != VK_SUCCESS) return false;
        vkBindImageMemory(m_Device, img, mem, 0);

        VkImageViewCreateInfo viewInfo{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        viewInfo.image = img;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_3D;
        viewInfo.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        viewInfo.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        return vkCreateImageView(m_Device, &viewInfo, nullptr, &view) == VK_SUCCESS;
    };

    if (!create3DImage(m_VolumetricInjectImgs[0], m_VolumetricInjectMems[0], m_VolumetricInjectViews[0]) ||
        !create3DImage(m_VolumetricInjectImgs[1], m_VolumetricInjectMems[1], m_VolumetricInjectViews[1]) ||
        !create3DImage(m_VolumetricAccumImg, m_VolumetricAccumMem, m_VolumetricAccumView)) {
        DestroyVolumetricFogResources();
        return false;
    }

    {
        std::vector<VkImageMemoryBarrier> fogBarriers(3);
        for (int i = 0; i < 3; ++i) {
            fogBarriers[i] = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
            fogBarriers[i].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            fogBarriers[i].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            fogBarriers[i].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            fogBarriers[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            fogBarriers[i].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            fogBarriers[i].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        }
        fogBarriers[0].image = m_VolumetricInjectImgs[0];
        fogBarriers[1].image = m_VolumetricInjectImgs[1];
        fogBarriers[2].image = m_VolumetricAccumImg;

        SubmitImageBarriersOneTime(m_Device, m_CommandPool, m_GraphicsQueue,
                                   VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                   fogBarriers);
    }
    m_VolumetricHistoryValid = false;
    m_VolumetricPingPong = 0;

    VkSamplerCreateInfo sInfo{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    sInfo.magFilter = VK_FILTER_LINEAR;
    sInfo.minFilter = VK_FILTER_LINEAR;
    sInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(m_Device, &sInfo, nullptr, &m_VolumetricLinearSampler) != VK_SUCCESS) {
        DestroyVolumetricFogResources();
        return false;
    }

    {
        std::array<VkDescriptorSetLayoutBinding, 5> b{};
        b[0] = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[1] = { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[2] = { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[3] = { 3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[4] = { 4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        VkDescriptorSetLayoutCreateInfo dsl{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        dsl.bindingCount = static_cast<uint32_t>(b.size()); dsl.pBindings = b.data();
        if (vkCreateDescriptorSetLayout(m_Device, &dsl, nullptr, &m_VolumetricInjectSetLayout) != VK_SUCCESS) {
            DestroyVolumetricFogResources(); return false;
        }

        VkPushConstantRange pr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 32 };
        VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        pl.setLayoutCount = 1; pl.pSetLayouts = &m_VolumetricInjectSetLayout;
        pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &pr;
        if (vkCreatePipelineLayout(m_Device, &pl, nullptr, &m_VolumetricInjectPipelineLayout) != VK_SUCCESS) {
            DestroyVolumetricFogResources(); return false;
        }
    }

    {
        std::array<VkDescriptorSetLayoutBinding, 2> b{};
        b[0] = { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[1] = { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        VkDescriptorSetLayoutCreateInfo dsl{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        dsl.bindingCount = 2; dsl.pBindings = b.data();
        if (vkCreateDescriptorSetLayout(m_Device, &dsl, nullptr, &m_VolumetricAccumSetLayout) != VK_SUCCESS) {
            DestroyVolumetricFogResources(); return false;
        }

        VkPushConstantRange pr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 32 };
        VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        pl.setLayoutCount = 1; pl.pSetLayouts = &m_VolumetricAccumSetLayout;
        pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &pr;
        if (vkCreatePipelineLayout(m_Device, &pl, nullptr, &m_VolumetricAccumPipelineLayout) != VK_SUCCESS) {
            DestroyVolumetricFogResources(); return false;
        }
    }

    {
        std::array<VkDescriptorSetLayoutBinding, 4> b{};
        b[0] = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[1] = { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[2] = { 2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[3] = { 3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        VkDescriptorSetLayoutCreateInfo dsl{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        dsl.bindingCount = static_cast<uint32_t>(b.size()); dsl.pBindings = b.data();
        if (vkCreateDescriptorSetLayout(m_Device, &dsl, nullptr, &m_GtaoSetLayout) != VK_SUCCESS) {
            DestroyVolumetricFogResources(); return false;
        }

        VkPushConstantRange pr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 16 };
        VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        pl.setLayoutCount = 1; pl.pSetLayouts = &m_GtaoSetLayout;
        pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &pr;
        if (vkCreatePipelineLayout(m_Device, &pl, nullptr, &m_GtaoPipelineLayout) != VK_SUCCESS) {
            DestroyVolumetricFogResources(); return false;
        }
    }

    const uint32_t framesInFlight = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT);
    std::array<VkDescriptorPoolSize, 4> ps = {{
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, framesInFlight * 6u + 4u },
        { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,          framesInFlight * 4u + 4u },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         framesInFlight * 2u + 2u },
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,         framesInFlight * 3u + 2u }
    }};
    VkDescriptorPoolCreateInfo poolInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    poolInfo.maxSets = framesInFlight * 3u + 4u; poolInfo.poolSizeCount = 4; poolInfo.pPoolSizes = ps.data();
    if (vkCreateDescriptorPool(m_Device, &poolInfo, nullptr, &m_VolumetricDescriptorPool) != VK_SUCCESS) {
        DestroyVolumetricFogResources(); return false;
    }

    m_VolumetricInjectSets.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_VolumetricAccumSets.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_GtaoDescriptorSets.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);

    std::vector<VkDescriptorSetLayout> injLayouts(MAX_FRAMES_IN_FLIGHT, m_VolumetricInjectSetLayout);
    std::vector<VkDescriptorSetLayout> accLayouts(MAX_FRAMES_IN_FLIGHT, m_VolumetricAccumSetLayout);
    std::vector<VkDescriptorSetLayout> gtaoLayouts(MAX_FRAMES_IN_FLIGHT, m_GtaoSetLayout);

    VkDescriptorSetAllocateInfo ai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    ai.descriptorPool = m_VolumetricDescriptorPool;
    ai.descriptorSetCount = framesInFlight;
    ai.pSetLayouts = injLayouts.data();
    if (vkAllocateDescriptorSets(m_Device, &ai, m_VolumetricInjectSets.data()) != VK_SUCCESS) {
        DestroyVolumetricFogResources(); return false;
    }
    ai.pSetLayouts = accLayouts.data();
    if (vkAllocateDescriptorSets(m_Device, &ai, m_VolumetricAccumSets.data()) != VK_SUCCESS) {
        DestroyVolumetricFogResources(); return false;
    }
    ai.pSetLayouts = gtaoLayouts.data();
    if (vkAllocateDescriptorSets(m_Device, &ai, m_GtaoDescriptorSets.data()) != VK_SUCCESS) {
        DestroyVolumetricFogResources(); return false;
    }

    auto buildCompute = [&](const uint32_t* spv, size_t spvSize, VkPipelineLayout layout) -> VkPipeline {
        VkShaderModule mod = CreateShaderModule(spv, spvSize);
        if (!mod) return VK_NULL_HANDLE;
        VkPipelineShaderStageCreateInfo stage{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO };
        stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; stage.module = mod; stage.pName = "main";
        VkComputePipelineCreateInfo cpi{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
        cpi.stage = stage; cpi.layout = layout;
        VkPipeline pipe = VK_NULL_HANDLE;
        vkCreateComputePipelines(m_Device, VK_NULL_HANDLE, 1, &cpi, nullptr, &pipe);
        vkDestroyShaderModule(m_Device, mod, nullptr);
        return pipe;
    };

    m_VolumetricInjectPipeline = buildCompute(Shaders::kShader_VolumetricInject_CS, sizeof(Shaders::kShader_VolumetricInject_CS), m_VolumetricInjectPipelineLayout);
    m_VolumetricAccumPipeline  = buildCompute(Shaders::kShader_VolumetricAccum_CS, sizeof(Shaders::kShader_VolumetricAccum_CS), m_VolumetricAccumPipelineLayout);
    m_GtaoPipeline             = buildCompute(Shaders::kShader_Gtao_CS, sizeof(Shaders::kShader_Gtao_CS), m_GtaoPipelineLayout);

    return (m_VolumetricInjectPipeline && m_VolumetricAccumPipeline && m_GtaoPipeline);
}

void VulkanDevice::DestroyVolumetricFogResources() {
    if (!m_Device) return;
    auto destroyPipe = [&](VkPipeline& p) { if (p) { vkDestroyPipeline(m_Device, p, nullptr); p = VK_NULL_HANDLE; } };
    destroyPipe(m_VolumetricInjectPipeline);
    destroyPipe(m_VolumetricAccumPipeline);
    destroyPipe(m_GtaoPipeline);

    auto destroyImg = [&](VkImage& img, VkDeviceMemory& mem, VkImageView& view) {
        if (view) { vkDestroyImageView(m_Device, view, nullptr); view = VK_NULL_HANDLE; }
        if (img)  { vkDestroyImage(m_Device, img, nullptr); img = VK_NULL_HANDLE; }
        if (mem)  { vkFreeMemory(m_Device, mem, nullptr); mem = VK_NULL_HANDLE; }
    };
    destroyImg(m_VolumetricInjectImgs[0], m_VolumetricInjectMems[0], m_VolumetricInjectViews[0]);
    destroyImg(m_VolumetricInjectImgs[1], m_VolumetricInjectMems[1], m_VolumetricInjectViews[1]);
    destroyImg(m_VolumetricAccumImg, m_VolumetricAccumMem, m_VolumetricAccumView);
    m_VolumetricHistoryValid = false;
    m_VolumetricPingPong = 0;

    if (m_VolumetricLinearSampler) { vkDestroySampler(m_Device, m_VolumetricLinearSampler, nullptr); m_VolumetricLinearSampler = VK_NULL_HANDLE; }
    if (m_VolumetricDescriptorPool) { vkDestroyDescriptorPool(m_Device, m_VolumetricDescriptorPool, nullptr); m_VolumetricDescriptorPool = VK_NULL_HANDLE; }
    if (m_VolumetricInjectPipelineLayout) { vkDestroyPipelineLayout(m_Device, m_VolumetricInjectPipelineLayout, nullptr); m_VolumetricInjectPipelineLayout = VK_NULL_HANDLE; }
    if (m_VolumetricInjectSetLayout) { vkDestroyDescriptorSetLayout(m_Device, m_VolumetricInjectSetLayout, nullptr); m_VolumetricInjectSetLayout = VK_NULL_HANDLE; }
    if (m_VolumetricAccumPipelineLayout) { vkDestroyPipelineLayout(m_Device, m_VolumetricAccumPipelineLayout, nullptr); m_VolumetricAccumPipelineLayout = VK_NULL_HANDLE; }
    if (m_VolumetricAccumSetLayout) { vkDestroyDescriptorSetLayout(m_Device, m_VolumetricAccumSetLayout, nullptr); m_VolumetricAccumSetLayout = VK_NULL_HANDLE; }
    if (m_GtaoPipelineLayout) { vkDestroyPipelineLayout(m_Device, m_GtaoPipelineLayout, nullptr); m_GtaoPipelineLayout = VK_NULL_HANDLE; }
    if (m_GtaoSetLayout) { vkDestroyDescriptorSetLayout(m_Device, m_GtaoSetLayout, nullptr); m_GtaoSetLayout = VK_NULL_HANDLE; }
    m_VolumetricInjectSets.clear();
    m_VolumetricAccumSets.clear();
    m_GtaoDescriptorSets.clear();
}

// =============================================================================
// Phase 6C: GPU Meshlet Compute Culling (Frustum + Cone Backface + Hi-Z)
// =============================================================================
bool VulkanDevice::CreateMeshletComputeResources() {
    DestroyMeshletComputeResources();
    if (!m_Device) return false;

    {
        std::array<VkDescriptorSetLayoutBinding, 4> b{};
        b[0] = { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[1] = { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[2] = { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[3] = { 3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };

        VkDescriptorSetLayoutCreateInfo dsl{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        dsl.bindingCount = 4; dsl.pBindings = b.data();
        if (vkCreateDescriptorSetLayout(m_Device, &dsl, nullptr, &m_MeshletCullSetLayout) != VK_SUCCESS) {
            DestroyMeshletComputeResources(); return false;
        }

        VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        pl.setLayoutCount = 1; pl.pSetLayouts = &m_MeshletCullSetLayout;
        pl.pushConstantRangeCount = 0; pl.pPushConstantRanges = nullptr;
        if (vkCreatePipelineLayout(m_Device, &pl, nullptr, &m_MeshletCullPipelineLayout) != VK_SUCCESS) {
            DestroyMeshletComputeResources(); return false;
        }
    }

    std::array<VkDescriptorPoolSize, 2> ps = {{
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT) * 3u },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT) }
    }};
    VkDescriptorPoolCreateInfo poolInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    poolInfo.maxSets = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT);
    poolInfo.poolSizeCount = 2; poolInfo.pPoolSizes = ps.data();
    if (vkCreateDescriptorPool(m_Device, &poolInfo, nullptr, &m_MeshletDescriptorPool) != VK_SUCCESS) {
        DestroyMeshletComputeResources(); return false;
    }

    m_MeshletCullSets.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    std::vector<VkDescriptorSetLayout> cullLayouts(MAX_FRAMES_IN_FLIGHT, m_MeshletCullSetLayout);
    VkDescriptorSetAllocateInfo ai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    ai.descriptorPool = m_MeshletDescriptorPool;
    ai.descriptorSetCount = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT);
    ai.pSetLayouts = cullLayouts.data();
    if (vkAllocateDescriptorSets(m_Device, &ai, m_MeshletCullSets.data()) != VK_SUCCESS) {
        DestroyMeshletComputeResources(); return false;
    }

    const VkDeviceSize inputSize = sizeof(VulkanMeshletCullHeader) +
        static_cast<VkDeviceSize>(VULKAN_MAX_MESHLET_CLUSTERS) * sizeof(VulkanMeshletClusterGpu);
    const VkDeviceSize cmdSize   = static_cast<VkDeviceSize>(VULKAN_MAX_MESHLET_CLUSTERS) * sizeof(VkDrawIndexedIndirectCommand);
    const VkDeviceSize statsSize = sizeof(VulkanMeshletStatsGpu);

    m_MeshletInputBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_MeshletInputMemories.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_MeshletInputMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_MeshletIndirectCmdBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_MeshletIndirectCmdMemories.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_MeshletStatsBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_MeshletStatsMemories.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_MeshletStatsMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    m_MeshletSubmittedCounts.assign(MAX_FRAMES_IN_FLIGHT, 0u);

    for (size_t f = 0; f < MAX_FRAMES_IN_FLIGHT; ++f) {
        if (!CreateBuffer(inputSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_MeshletInputBuffers[f], m_MeshletInputMemories[f]) ||
            !CreateBuffer(cmdSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                          m_MeshletIndirectCmdBuffers[f], m_MeshletIndirectCmdMemories[f]) ||
            !CreateBuffer(statsSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_MeshletStatsBuffers[f], m_MeshletStatsMemories[f])) {
            DestroyMeshletComputeResources(); return false;
        }
        vkMapMemory(m_Device, m_MeshletInputMemories[f], 0, inputSize, 0, &m_MeshletInputMapped[f]);
        vkMapMemory(m_Device, m_MeshletStatsMemories[f], 0, statsSize, 0, &m_MeshletStatsMapped[f]);
        std::memset(m_MeshletInputMapped[f], 0, inputSize);
        std::memset(m_MeshletStatsMapped[f], 0, statsSize);

        VkDescriptorBufferInfo bIn{ m_MeshletInputBuffers[f], 0, inputSize };
        VkDescriptorBufferInfo bCmd{ m_MeshletIndirectCmdBuffers[f], 0, cmdSize };
        VkDescriptorBufferInfo bStats{ m_MeshletStatsBuffers[f], 0, statsSize };
        VkDescriptorImageInfo  imgHiZ{ m_HiZSampler ? m_HiZSampler : m_PostNearestSampler,
                                       m_HiZFullView ? m_HiZFullView : m_DefaultNormalView,
                                       VK_IMAGE_LAYOUT_GENERAL };

        std::array<VkWriteDescriptorSet, 4> writes{};
        writes[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_MeshletCullSets[f], 0, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bIn, nullptr };
        writes[1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_MeshletCullSets[f], 1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bCmd, nullptr };
        writes[2] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_MeshletCullSets[f], 2, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bStats, nullptr };
        writes[3] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_MeshletCullSets[f], 3, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &imgHiZ, nullptr, nullptr };
        vkUpdateDescriptorSets(m_Device, 4, writes.data(), 0, nullptr);
    }

    VkShaderModule csMod = CreateShaderModule(Shaders::kShader_MeshletCull_CS, sizeof(Shaders::kShader_MeshletCull_CS));
    if (csMod) {
        VkPipelineShaderStageCreateInfo csStage{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO };
        csStage.stage = VK_SHADER_STAGE_COMPUTE_BIT; csStage.module = csMod; csStage.pName = "main";
        VkComputePipelineCreateInfo cpi{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
        cpi.stage = csStage; cpi.layout = m_MeshletCullPipelineLayout;
        vkCreateComputePipelines(m_Device, VK_NULL_HANDLE, 1, &cpi, nullptr, &m_MeshletCullPipeline);
        vkDestroyShaderModule(m_Device, csMod, nullptr);
    }

    return (m_MeshletCullPipeline != VK_NULL_HANDLE);
}

void VulkanDevice::DestroyMeshletComputeResources() {
    if (!m_Device) return;
    if (m_MeshletCullPipeline) { vkDestroyPipeline(m_Device, m_MeshletCullPipeline, nullptr); m_MeshletCullPipeline = VK_NULL_HANDLE; }
    if (m_MeshletCullPipelineLayout) { vkDestroyPipelineLayout(m_Device, m_MeshletCullPipelineLayout, nullptr); m_MeshletCullPipelineLayout = VK_NULL_HANDLE; }
    if (m_MeshletCullSetLayout) { vkDestroyDescriptorSetLayout(m_Device, m_MeshletCullSetLayout, nullptr); m_MeshletCullSetLayout = VK_NULL_HANDLE; }
    if (m_MeshletDescriptorPool) { vkDestroyDescriptorPool(m_Device, m_MeshletDescriptorPool, nullptr); m_MeshletDescriptorPool = VK_NULL_HANDLE; }

    for (size_t f = 0; f < m_MeshletInputBuffers.size(); ++f) {
        if (m_MeshletInputMapped[f] && m_MeshletInputMemories[f]) vkUnmapMemory(m_Device, m_MeshletInputMemories[f]);
        if (m_MeshletStatsMapped[f] && m_MeshletStatsMemories[f]) vkUnmapMemory(m_Device, m_MeshletStatsMemories[f]);
        if (m_MeshletInputBuffers[f]) vkDestroyBuffer(m_Device, m_MeshletInputBuffers[f], nullptr);
        if (m_MeshletInputMemories[f]) vkFreeMemory(m_Device, m_MeshletInputMemories[f], nullptr);
        if (m_MeshletIndirectCmdBuffers[f]) vkDestroyBuffer(m_Device, m_MeshletIndirectCmdBuffers[f], nullptr);
        if (m_MeshletIndirectCmdMemories[f]) vkFreeMemory(m_Device, m_MeshletIndirectCmdMemories[f], nullptr);
        if (m_MeshletStatsBuffers[f]) vkDestroyBuffer(m_Device, m_MeshletStatsBuffers[f], nullptr);
        if (m_MeshletStatsMemories[f]) vkFreeMemory(m_Device, m_MeshletStatsMemories[f], nullptr);
    }
    m_MeshletInputBuffers.clear(); m_MeshletInputMemories.clear(); m_MeshletInputMapped.clear();
    m_MeshletIndirectCmdBuffers.clear(); m_MeshletIndirectCmdMemories.clear();
    m_MeshletStatsBuffers.clear(); m_MeshletStatsMemories.clear(); m_MeshletStatsMapped.clear();
    m_MeshletCullSets.clear();
    m_MeshletSubmittedCounts.clear();
}

// =============================================================================
// Boost Phase 3: 3D SH LightProbe Volume (RGBA16F 3D Texture, set=0 binding=9)
// =============================================================================
static uint16_t FloatToHalfVK(float f) noexcept {
    if (!std::isfinite(f)) return 0;
    f = std::clamp(f, -65000.0f, 65000.0f);
    uint32_t bits = 0;
    std::memcpy(&bits, &f, sizeof(bits));
    const uint32_t sign = (bits >> 16) & 0x8000u;
    int exp = static_cast<int>((bits >> 23) & 0xFFu) - 127 + 15;
    uint32_t mant = bits & 0x007FFFFFu;
    if (exp <= 0) {
        if (exp < -10) return static_cast<uint16_t>(sign);
        mant |= 0x00800000u;
        uint32_t shift = static_cast<uint32_t>(14 - exp);
        return static_cast<uint16_t>(sign | (mant >> shift));
    }
    if (exp >= 31) {
        return static_cast<uint16_t>(sign | 0x7BFFu);
    }
    return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exp) << 10) | (mant >> 13));
}

bool VulkanDevice::CreateLightProbeVolumeResources() {
    DestroyLightProbeVolumeResources();
    if (!m_Device || !m_PhysicalDevice) return false;

    const auto& lpv = LightProbeVolume::Get();
    m_LightProbeResX = static_cast<uint32_t>(std::max(1, lpv.GetResX()));
    m_LightProbeResY = static_cast<uint32_t>(std::max(1, lpv.GetResY()));
    m_LightProbeResZ = static_cast<uint32_t>(std::max(1, lpv.GetResZ()));

    VkImageCreateInfo imgInfo{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    imgInfo.imageType = VK_IMAGE_TYPE_3D;
    imgInfo.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    imgInfo.extent = { m_LightProbeResX, m_LightProbeResY, m_LightProbeResZ };
    imgInfo.mipLevels = 1;
    imgInfo.arrayLayers = 1;
    imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imgInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(m_Device, &imgInfo, nullptr, &m_LightProbeImg) != VK_SUCCESS) {
        DestroyLightProbeVolumeResources();
        return false;
    }

    VkMemoryRequirements memReq{};
    vkGetImageMemoryRequirements(m_Device, m_LightProbeImg, &memReq);
    VkMemoryAllocateInfo alloc{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    alloc.allocationSize = memReq.size;
    alloc.memoryTypeIndex = FindMemoryTypeLocal(m_PhysicalDevice, memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(m_Device, &alloc, nullptr, &m_LightProbeMem) != VK_SUCCESS) {
        DestroyLightProbeVolumeResources();
        return false;
    }
    vkBindImageMemory(m_Device, m_LightProbeImg, m_LightProbeMem, 0);

    VkImageViewCreateInfo viewInfo{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    viewInfo.image = m_LightProbeImg;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_3D;
    viewInfo.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    viewInfo.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    if (vkCreateImageView(m_Device, &viewInfo, nullptr, &m_LightProbeView) != VK_SUCCESS) {
        DestroyLightProbeVolumeResources();
        return false;
    }

    VkSamplerCreateInfo sInfo{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    sInfo.magFilter = VK_FILTER_LINEAR;
    sInfo.minFilter = VK_FILTER_LINEAR;
    sInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(m_Device, &sInfo, nullptr, &m_LightProbeSampler) != VK_SUCCESS) {
        DestroyLightProbeVolumeResources();
        return false;
    }

    const size_t voxelCount = static_cast<size_t>(m_LightProbeResX) * m_LightProbeResY * m_LightProbeResZ;
    m_LightProbeStagingSize = static_cast<VkDeviceSize>(voxelCount * 4u * sizeof(uint16_t));
    m_LightProbeStagingBuffers.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_LightProbeStagingMemories.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_LightProbeStagingMapped.assign(MAX_FRAMES_IN_FLIGHT, nullptr);

    const uint16_t hNeutral = FloatToHalfVK(0.22f);
    const uint16_t hOne = FloatToHalfVK(1.0f);
    for (size_t f = 0; f < MAX_FRAMES_IN_FLIGHT; ++f) {
        if (!CreateBuffer(m_LightProbeStagingSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_LightProbeStagingBuffers[f], m_LightProbeStagingMemories[f])) {
            DestroyLightProbeVolumeResources();
            return false;
        }
        vkMapMemory(m_Device, m_LightProbeStagingMemories[f], 0, m_LightProbeStagingSize, 0, &m_LightProbeStagingMapped[f]);
        auto* dst = static_cast<uint16_t*>(m_LightProbeStagingMapped[f]);
        for (size_t i = 0; i < voxelCount; ++i) {
            dst[i * 4 + 0] = hNeutral;
            dst[i * 4 + 1] = hNeutral;
            dst[i * 4 + 2] = hNeutral;
            dst[i * 4 + 3] = hOne;
        }
    }

    // Initialize 3D texture with neutral pixels and transition to SHADER_READ_ONLY_OPTIMAL
    VkCommandBufferAllocateInfo cbAlloc{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
    cbAlloc.commandPool = m_CommandPool;
    cbAlloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbAlloc.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (vkAllocateCommandBuffers(m_Device, &cbAlloc, &cmd) == VK_SUCCESS) {
        VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &bi);

        VkImageMemoryBarrier toDst{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        toDst.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        toDst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toDst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toDst.image = m_LightProbeImg;
        toDst.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        toDst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &toDst);

        VkBufferImageCopy region{};
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = { m_LightProbeResX, m_LightProbeResY, m_LightProbeResZ };
        vkCmdCopyBufferToImage(cmd, m_LightProbeStagingBuffers[0], m_LightProbeImg,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

        VkImageMemoryBarrier toRead{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        toRead.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toRead.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        toRead.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toRead.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toRead.image = m_LightProbeImg;
        toRead.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        toRead.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toRead.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &toRead);

        vkEndCommandBuffer(cmd);
        VkSubmitInfo sub{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
        sub.commandBufferCount = 1;
        sub.pCommandBuffers = &cmd;
        vkQueueSubmit(m_GraphicsQueue, 1, &sub, VK_NULL_HANDLE);
        vkQueueWaitIdle(m_GraphicsQueue);
        vkFreeCommandBuffers(m_Device, m_CommandPool, 1, &cmd);
    }

    m_UploadedLightProbeBakeCount = 0;
    return true;
}

void VulkanDevice::DestroyLightProbeVolumeResources() {
    if (!m_Device) return;
    if (m_LightProbeSampler) { vkDestroySampler(m_Device, m_LightProbeSampler, nullptr); m_LightProbeSampler = VK_NULL_HANDLE; }
    if (m_LightProbeView)    { vkDestroyImageView(m_Device, m_LightProbeView, nullptr); m_LightProbeView = VK_NULL_HANDLE; }
    if (m_LightProbeImg)     { vkDestroyImage(m_Device, m_LightProbeImg, nullptr); m_LightProbeImg = VK_NULL_HANDLE; }
    if (m_LightProbeMem)     { vkFreeMemory(m_Device, m_LightProbeMem, nullptr); m_LightProbeMem = VK_NULL_HANDLE; }
    for (size_t f = 0; f < m_LightProbeStagingBuffers.size(); ++f) {
        if (m_LightProbeStagingMapped[f] && m_LightProbeStagingMemories[f]) {
            vkUnmapMemory(m_Device, m_LightProbeStagingMemories[f]);
        }
        if (m_LightProbeStagingBuffers[f]) vkDestroyBuffer(m_Device, m_LightProbeStagingBuffers[f], nullptr);
        if (m_LightProbeStagingMemories[f]) vkFreeMemory(m_Device, m_LightProbeStagingMemories[f], nullptr);
    }
    m_LightProbeStagingBuffers.clear();
    m_LightProbeStagingMemories.clear();
    m_LightProbeStagingMapped.clear();
    m_LightProbeStagingSize = 0;
    m_UploadedLightProbeBakeCount = 0;
    m_LastLightProbeSceneHash = 0;
}

void VulkanDevice::SyncLightProbeVolume(VkCommandBuffer cmd, const void* scenePtr, float tod, float sunIntensity) {
    if (!m_LightProbeImg || m_CurrentFrame >= m_LightProbeStagingBuffers.size() || !m_LightProbeStagingMapped[m_CurrentFrame]) {
        return;
    }
    auto& lpv = LightProbeVolume::Get();
    if (!lpv.IsEnabled()) return;

    const Scene* scene = static_cast<const Scene*>(scenePtr);
    if (scene) {
        size_t sHash = scene->GetEntities().size();
        sHash ^= std::hash<std::string>{}(scene->GetCurrentScenePath()) + 0x9e3779b9u + (sHash << 6) + (sHash >> 2);
        sHash ^= reinterpret_cast<uintptr_t>(scene) + 0x9e3779b9u + (sHash << 6) + (sHash >> 2);
        if (sHash != m_LastLightProbeSceneHash || lpv.GetBakeCount() == 0) {
            m_LastLightProbeSceneHash = sHash;
            Vec3 minB = {-42.0f, -1.0f, -42.0f};
            Vec3 maxB = { 42.0f, 15.0f,  42.0f};
            bool anyMesh = false;
            for (const auto& rec : scene->GetEntities()) {
                if (!rec.Tag.Active || !rec.HasMesh) continue;
                const Vec3 wp = scene->GetWorldPosition(rec.ID);
                if (!anyMesh) {
                    minB = wp;
                    maxB = wp;
                    anyMesh = true;
                } else {
                    minB.x = std::min(minB.x, wp.x); minB.y = std::min(minB.y, wp.y); minB.z = std::min(minB.z, wp.z);
                    maxB.x = std::max(maxB.x, wp.x); maxB.y = std::max(maxB.y, wp.y); maxB.z = std::max(maxB.z, wp.z);
                }
            }
            if (anyMesh) {
                minB = minB - Vec3(6.0f, 2.0f, 6.0f);
                maxB = maxB + Vec3(6.0f, 8.0f, 6.0f);
                minB.x = std::max(minB.x, -68.0f); maxB.x = std::min(maxB.x, 68.0f);
                minB.z = std::max(minB.z, -68.0f); maxB.z = std::min(maxB.z, 68.0f);
                minB.y = std::max(minB.y, -8.0f);  maxB.y = std::min(maxB.y, 26.0f);
                if (maxB.x - minB.x < 8.0f) { minB.x -= 4.0f; maxB.x += 4.0f; }
                if (maxB.y - minB.y < 6.0f) { minB.y -= 2.0f; maxB.y += 4.0f; }
                if (maxB.z - minB.z < 8.0f) { minB.z -= 4.0f; maxB.z += 4.0f; }
                lpv.SetBounds(minB, maxB);
            }
            lpv.BakeScene(scene, tod, sunIntensity);
        }
    }

    const uint32_t curBake = lpv.GetBakeCount();
    if (curBake == 0 || curBake == m_UploadedLightProbeBakeCount) {
        return;
    }

    if (static_cast<uint32_t>(lpv.GetResX()) != m_LightProbeResX ||
        static_cast<uint32_t>(lpv.GetResY()) != m_LightProbeResY ||
        static_cast<uint32_t>(lpv.GetResZ()) != m_LightProbeResZ) {
        return;
    }

    std::vector<float> rgbaFloats;
    lpv.BuildGPUVolumeRGBA(rgbaFloats);
    const size_t expectedFloats = static_cast<size_t>(m_LightProbeResX) * m_LightProbeResY * m_LightProbeResZ * 4u;
    if (rgbaFloats.size() != expectedFloats) return;

    auto* dst = static_cast<uint16_t*>(m_LightProbeStagingMapped[m_CurrentFrame]);
    for (size_t i = 0; i < expectedFloats; ++i) {
        dst[i] = FloatToHalfVK(rgbaFloats[i]);
    }

    VkImageMemoryBarrier toDst{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    toDst.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    toDst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    toDst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toDst.image = m_LightProbeImg;
    toDst.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    toDst.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    toDst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &toDst);

    VkBufferImageCopy region{};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { m_LightProbeResX, m_LightProbeResY, m_LightProbeResZ };
    vkCmdCopyBufferToImage(cmd, m_LightProbeStagingBuffers[m_CurrentFrame], m_LightProbeImg,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    VkImageMemoryBarrier toRead{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    toRead.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    toRead.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    toRead.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toRead.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toRead.image = m_LightProbeImg;
    toRead.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    toRead.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    toRead.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &toRead);

    m_UploadedLightProbeBakeCount = curBake;
}

// =============================================================================
// Boost Phase 3: Half-Res SSGI + Denoise & GPU 256-Bin Histogram Auto-Exposure
// =============================================================================
bool VulkanDevice::CreatePhase3ComputeResources() {
    DestroyPhase3ComputeResources();
    if (!m_Device) return false;

    const VkDeviceSize histSize = 256u * sizeof(uint32_t);
    const VkDeviceSize expSize = sizeof(VulkanAutoExposureGpu);
    if (!CreateBuffer(histSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                      m_LumHistogramBuffer, m_LumHistogramMemory) ||
        !CreateBuffer(expSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      m_AutoExposureBuffer, m_AutoExposureMemory)) {
        DestroyPhase3ComputeResources();
        return false;
    }
    vkMapMemory(m_Device, m_AutoExposureMemory, 0, expSize, 0, &m_AutoExposureMapped);
    VulkanAutoExposureGpu initExp{};
    initExp.AdaptedLuminance = 0.18f;
    initExp.AdaptedExposure = 1.0f;
    initExp.TargetExposure = 1.0f;
    initExp.Active = 0.0f;
    std::memcpy(m_AutoExposureMapped, &initExp, sizeof(initExp));
    m_LastAutoExposure = initExp;

    // 1. Ssgi_CS layout: 5 samplers (0..4), 1 storage image (5), 1 UBO (6), 16B push
    {
        std::array<VkDescriptorSetLayoutBinding, 7> b{};
        for (uint32_t i = 0; i < 5; ++i) {
            b[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        }
        b[5] = { 5, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[6] = { 6, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        VkDescriptorSetLayoutCreateInfo dsl{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        dsl.bindingCount = static_cast<uint32_t>(b.size()); dsl.pBindings = b.data();
        if (vkCreateDescriptorSetLayout(m_Device, &dsl, nullptr, &m_SsgiSetLayout) != VK_SUCCESS) {
            DestroyPhase3ComputeResources(); return false;
        }
        VkPushConstantRange pr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 16 };
        VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        pl.setLayoutCount = 1; pl.pSetLayouts = &m_SsgiSetLayout;
        pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &pr;
        if (vkCreatePipelineLayout(m_Device, &pl, nullptr, &m_SsgiPipelineLayout) != VK_SUCCESS) {
            DestroyPhase3ComputeResources(); return false;
        }
    }

    // 2. SsgiDenoise_CS layout: 3 samplers (0..2), 1 storage image (3), 1 UBO (4), 16B push
    {
        std::array<VkDescriptorSetLayoutBinding, 5> b{};
        b[0] = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[1] = { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[2] = { 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[3] = { 3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[4] = { 4, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        VkDescriptorSetLayoutCreateInfo dsl{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        dsl.bindingCount = static_cast<uint32_t>(b.size()); dsl.pBindings = b.data();
        if (vkCreateDescriptorSetLayout(m_Device, &dsl, nullptr, &m_SsgiDenoiseSetLayout) != VK_SUCCESS) {
            DestroyPhase3ComputeResources(); return false;
        }
        VkPushConstantRange pr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 16 };
        VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        pl.setLayoutCount = 1; pl.pSetLayouts = &m_SsgiDenoiseSetLayout;
        pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &pr;
        if (vkCreatePipelineLayout(m_Device, &pl, nullptr, &m_SsgiDenoisePipelineLayout) != VK_SUCCESS) {
            DestroyPhase3ComputeResources(); return false;
        }
    }

    // 3. LumHistogram_CS layout: 1 sampler (0), 1 SSBO (1), 32B push
    {
        std::array<VkDescriptorSetLayoutBinding, 2> b{};
        b[0] = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[1] = { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        VkDescriptorSetLayoutCreateInfo dsl{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        dsl.bindingCount = static_cast<uint32_t>(b.size()); dsl.pBindings = b.data();
        if (vkCreateDescriptorSetLayout(m_Device, &dsl, nullptr, &m_LumHistogramSetLayout) != VK_SUCCESS) {
            DestroyPhase3ComputeResources(); return false;
        }
        VkPushConstantRange pr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 32 };
        VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        pl.setLayoutCount = 1; pl.pSetLayouts = &m_LumHistogramSetLayout;
        pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &pr;
        if (vkCreatePipelineLayout(m_Device, &pl, nullptr, &m_LumHistogramPipelineLayout) != VK_SUCCESS) {
            DestroyPhase3ComputeResources(); return false;
        }
    }

    // 4. LumAdapt_CS layout: 2 SSBOs (0, 1), 32B push
    {
        std::array<VkDescriptorSetLayoutBinding, 2> b{};
        b[0] = { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[1] = { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        VkDescriptorSetLayoutCreateInfo dsl{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        dsl.bindingCount = static_cast<uint32_t>(b.size()); dsl.pBindings = b.data();
        if (vkCreateDescriptorSetLayout(m_Device, &dsl, nullptr, &m_LumAdaptSetLayout) != VK_SUCCESS) {
            DestroyPhase3ComputeResources(); return false;
        }
        VkPushConstantRange pr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 32 };
        VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        pl.setLayoutCount = 1; pl.pSetLayouts = &m_LumAdaptSetLayout;
        pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &pr;
        if (vkCreatePipelineLayout(m_Device, &pl, nullptr, &m_LumAdaptPipelineLayout) != VK_SUCCESS) {
            DestroyPhase3ComputeResources(); return false;
        }
    }

    const uint32_t frames = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT);
    std::array<VkDescriptorPoolSize, 4> ps = {{
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, frames * 9u + 4u },
        { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,          frames * 2u + 2u },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         frames * 3u + 2u },
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,         frames * 2u + 2u }
    }};
    VkDescriptorPoolCreateInfo poolInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    poolInfo.maxSets = frames * 4u + 4u;
    poolInfo.poolSizeCount = static_cast<uint32_t>(ps.size());
    poolInfo.pPoolSizes = ps.data();
    if (vkCreateDescriptorPool(m_Device, &poolInfo, nullptr, &m_Phase3ComputePool) != VK_SUCCESS) {
        DestroyPhase3ComputeResources(); return false;
    }

    m_SsgiSets.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_SsgiDenoiseSets.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_LumHistogramSets.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_LumAdaptSets.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);

    std::vector<VkDescriptorSetLayout> ssgiLayouts(MAX_FRAMES_IN_FLIGHT, m_SsgiSetLayout);
    std::vector<VkDescriptorSetLayout> denLayouts(MAX_FRAMES_IN_FLIGHT, m_SsgiDenoiseSetLayout);
    std::vector<VkDescriptorSetLayout> histLayouts(MAX_FRAMES_IN_FLIGHT, m_LumHistogramSetLayout);
    std::vector<VkDescriptorSetLayout> adaptLayouts(MAX_FRAMES_IN_FLIGHT, m_LumAdaptSetLayout);

    VkDescriptorSetAllocateInfo ai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    ai.descriptorPool = m_Phase3ComputePool;
    ai.descriptorSetCount = frames;
    ai.pSetLayouts = ssgiLayouts.data();
    if (vkAllocateDescriptorSets(m_Device, &ai, m_SsgiSets.data()) != VK_SUCCESS) { DestroyPhase3ComputeResources(); return false; }
    ai.pSetLayouts = denLayouts.data();
    if (vkAllocateDescriptorSets(m_Device, &ai, m_SsgiDenoiseSets.data()) != VK_SUCCESS) { DestroyPhase3ComputeResources(); return false; }
    ai.pSetLayouts = histLayouts.data();
    if (vkAllocateDescriptorSets(m_Device, &ai, m_LumHistogramSets.data()) != VK_SUCCESS) { DestroyPhase3ComputeResources(); return false; }
    ai.pSetLayouts = adaptLayouts.data();
    if (vkAllocateDescriptorSets(m_Device, &ai, m_LumAdaptSets.data()) != VK_SUCCESS) { DestroyPhase3ComputeResources(); return false; }

    // Pre-write LumAdapt descriptor sets (static buffer bindings)
    for (size_t f = 0; f < MAX_FRAMES_IN_FLIGHT; ++f) {
        VkDescriptorBufferInfo bHist{ m_LumHistogramBuffer, 0, histSize };
        VkDescriptorBufferInfo bExp{ m_AutoExposureBuffer, 0, expSize };
        std::array<VkWriteDescriptorSet, 2> w{};
        w[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_LumAdaptSets[f], 0, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bHist, nullptr };
        w[1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_LumAdaptSets[f], 1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &bExp, nullptr };
        vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(w.size()), w.data(), 0, nullptr);
    }

    auto buildCompute = [&](const uint32_t* spv, size_t spvSize, VkPipelineLayout layout) -> VkPipeline {
        VkShaderModule mod = CreateShaderModule(spv, spvSize);
        if (!mod) return VK_NULL_HANDLE;
        VkPipelineShaderStageCreateInfo stage{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO };
        stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; stage.module = mod; stage.pName = "main";
        VkComputePipelineCreateInfo cpi{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
        cpi.stage = stage; cpi.layout = layout;
        VkPipeline pipe = VK_NULL_HANDLE;
        vkCreateComputePipelines(m_Device, VK_NULL_HANDLE, 1, &cpi, nullptr, &pipe);
        vkDestroyShaderModule(m_Device, mod, nullptr);
        return pipe;
    };

    m_SsgiPipeline         = buildCompute(Shaders::kShader_Ssgi_CS, sizeof(Shaders::kShader_Ssgi_CS), m_SsgiPipelineLayout);
    m_SsgiDenoisePipeline  = buildCompute(Shaders::kShader_SsgiDenoise_CS, sizeof(Shaders::kShader_SsgiDenoise_CS), m_SsgiDenoisePipelineLayout);
    m_LumHistogramPipeline = buildCompute(Shaders::kShader_LumHistogram_CS, sizeof(Shaders::kShader_LumHistogram_CS), m_LumHistogramPipelineLayout);
    m_LumAdaptPipeline     = buildCompute(Shaders::kShader_LumAdapt_CS, sizeof(Shaders::kShader_LumAdapt_CS), m_LumAdaptPipelineLayout);

    return (m_SsgiPipeline && m_SsgiDenoisePipeline && m_LumHistogramPipeline && m_LumAdaptPipeline);
}

void VulkanDevice::DestroyPhase3ComputeResources() {
    if (!m_Device) return;
    auto destroyPipe = [&](VkPipeline& p) { if (p) { vkDestroyPipeline(m_Device, p, nullptr); p = VK_NULL_HANDLE; } };
    destroyPipe(m_SsgiPipeline);
    destroyPipe(m_SsgiDenoisePipeline);
    destroyPipe(m_LumHistogramPipeline);
    destroyPipe(m_LumAdaptPipeline);

    auto destroyPL = [&](VkPipelineLayout& l) { if (l) { vkDestroyPipelineLayout(m_Device, l, nullptr); l = VK_NULL_HANDLE; } };
    destroyPL(m_SsgiPipelineLayout);
    destroyPL(m_SsgiDenoisePipelineLayout);
    destroyPL(m_LumHistogramPipelineLayout);
    destroyPL(m_LumAdaptPipelineLayout);

    auto destroyDSL = [&](VkDescriptorSetLayout& d) { if (d) { vkDestroyDescriptorSetLayout(m_Device, d, nullptr); d = VK_NULL_HANDLE; } };
    destroyDSL(m_SsgiSetLayout);
    destroyDSL(m_SsgiDenoiseSetLayout);
    destroyDSL(m_LumHistogramSetLayout);
    destroyDSL(m_LumAdaptSetLayout);

    if (m_Phase3ComputePool) { vkDestroyDescriptorPool(m_Device, m_Phase3ComputePool, nullptr); m_Phase3ComputePool = VK_NULL_HANDLE; }
    m_SsgiSets.clear();
    m_SsgiDenoiseSets.clear();
    m_LumHistogramSets.clear();
    m_LumAdaptSets.clear();

    if (m_AutoExposureMapped && m_AutoExposureMemory) {
        vkUnmapMemory(m_Device, m_AutoExposureMemory);
        m_AutoExposureMapped = nullptr;
    }
    if (m_AutoExposureBuffer) { vkDestroyBuffer(m_Device, m_AutoExposureBuffer, nullptr); m_AutoExposureBuffer = VK_NULL_HANDLE; }
    if (m_AutoExposureMemory) { vkFreeMemory(m_Device, m_AutoExposureMemory, nullptr); m_AutoExposureMemory = VK_NULL_HANDLE; }
    if (m_LumHistogramBuffer) { vkDestroyBuffer(m_Device, m_LumHistogramBuffer, nullptr); m_LumHistogramBuffer = VK_NULL_HANDLE; }
    if (m_LumHistogramMemory) { vkFreeMemory(m_Device, m_LumHistogramMemory, nullptr); m_LumHistogramMemory = VK_NULL_HANDLE; }
}

// =============================================================================
// Phase 3.2: Hemi-Octahedral Tree / Prop Impostor Baking & Instanced Rendering
// =============================================================================
static Mat4 BuildOrthoImpostorVK(float left, float right, float bottom, float top, float zNear, float zFar) noexcept {
    Mat4 r = Mat4::Identity();
    r.m[0] = 2.0f / (right - left);
    r.m[5] = 2.0f / (top - bottom);
    r.m[10] = -1.0f / (zFar - zNear);
    r.m[12] = -(right + left) / (right - left);
    r.m[13] = -(top + bottom) / (top - bottom);
    r.m[14] = -zNear / (zFar - zNear);
    return r;
}

bool VulkanDevice::CreateImpostorResources() {
    DestroyImpostorResources();
    if (!m_Device || !m_PhysicalDevice || !m_HdrRenderPass || !m_DepthPrePassRenderPass ||
        !m_ShadowRenderPass || !m_GraphicsPipelineLayout) {
        return false;
    }

    // 1. Impostor Bake Render Pass: Attachment 0 = AlbedoAlpha (RGBA8), Attachment 1 = ObjNormalDepth (RGBA8), Attachment 2 = Depth (D32)
    {
        std::array<VkAttachmentDescription, 3> atts{};
        for (size_t i = 0; i < 2; ++i) {
            atts[i].format = VK_FORMAT_R8G8B8A8_UNORM;
            atts[i].samples = VK_SAMPLE_COUNT_1_BIT;
            atts[i].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            atts[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            atts[i].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            atts[i].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            atts[i].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            atts[i].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
        atts[2].format = VK_FORMAT_D32_SFLOAT;
        atts[2].samples = VK_SAMPLE_COUNT_1_BIT;
        atts[2].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        atts[2].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[2].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        atts[2].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[2].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        atts[2].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

        std::array<VkAttachmentReference, 2> colorRefs = {{
            { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL },
            { 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL }
        }};
        VkAttachmentReference depthRef{ 2, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };

        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = static_cast<uint32_t>(colorRefs.size());
        sub.pColorAttachments = colorRefs.data();
        sub.pDepthStencilAttachment = &depthRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        deps[0].dstSubpass = 0;
        deps[0].srcStageMask = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        deps[0].srcAccessMask = 0;
        deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

        deps[1].srcSubpass = 0;
        deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        VkRenderPassCreateInfo rpInfo{ VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO };
        rpInfo.attachmentCount = static_cast<uint32_t>(atts.size());
        rpInfo.pAttachments = atts.data();
        rpInfo.subpassCount = 1;
        rpInfo.pSubpasses = &sub;
        rpInfo.dependencyCount = static_cast<uint32_t>(deps.size());
        rpInfo.pDependencies = deps.data();
        if (vkCreateRenderPass(m_Device, &rpInfo, nullptr, &m_ImpostorBakeRenderPass) != VK_SUCCESS) {
            DestroyImpostorResources();
            return false;
        }
    }

    // 2. Shared 1024x1024 D32 Depth Buffer for Impostor Atlas Baking
    {
        VkImageCreateInfo dInfo{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
        dInfo.imageType = VK_IMAGE_TYPE_2D;
        dInfo.extent = { IMPOSTOR_ATLAS_SIZE, IMPOSTOR_ATLAS_SIZE, 1 };
        dInfo.mipLevels = 1;
        dInfo.arrayLayers = 1;
        dInfo.format = VK_FORMAT_D32_SFLOAT;
        dInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        dInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        dInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        dInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        dInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateImage(m_Device, &dInfo, nullptr, &m_ImpostorBakeDepthImg) != VK_SUCCESS) {
            DestroyImpostorResources();
            return false;
        }
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(m_Device, m_ImpostorBakeDepthImg, &req);
        VkMemoryAllocateInfo alloc{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = FindMemoryTypeLocal(m_PhysicalDevice, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vkAllocateMemory(m_Device, &alloc, nullptr, &m_ImpostorBakeDepthMem) != VK_SUCCESS) {
            DestroyImpostorResources();
            return false;
        }
        vkBindImageMemory(m_Device, m_ImpostorBakeDepthImg, m_ImpostorBakeDepthMem, 0);

        VkImageViewCreateInfo iv{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        iv.image = m_ImpostorBakeDepthImg;
        iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
        iv.format = VK_FORMAT_D32_SFLOAT;
        iv.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
        if (vkCreateImageView(m_Device, &iv, nullptr, &m_ImpostorBakeDepthView) != VK_SUCCESS) {
            DestroyImpostorResources();
            return false;
        }
    }

    // 3. Build Impostor Bake, DepthPrePass, Main HDR & Shadow Pipelines
    auto buildImpPipe = [&](const uint32_t* vsW, size_t vsSz, const uint32_t* fsW, size_t fsSz,
                            bool isStaticMeshInput, VkRenderPass rp, VkPipelineLayout layout,
                            bool depthWrite, VkCompareOp depthOp, uint32_t colorAttCount, bool depthBias) -> VkPipeline {
        VkShaderModule vsMod = CreateShaderModule(vsW, vsSz);
        VkShaderModule fsMod = CreateShaderModule(fsW, fsSz);
        if (!vsMod || !fsMod) {
            if (vsMod) vkDestroyShaderModule(m_Device, vsMod, nullptr);
            if (fsMod) vkDestroyShaderModule(m_Device, fsMod, nullptr);
            return VK_NULL_HANDLE;
        }
        std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
        stages[0] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vsMod, "main", nullptr };
        stages[1] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fsMod, "main", nullptr };

        VkVertexInputBindingDescription bindingDesc{};
        std::vector<VkVertexInputAttributeDescription> attrDescs;
        if (isStaticMeshInput) {
            bindingDesc = { 0, sizeof(VulkanVertex), VK_VERTEX_INPUT_RATE_VERTEX };
            attrDescs = {
                {0, 0, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(VulkanVertex, Position)},
                {1, 0, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(VulkanVertex, Normal)},
                {2, 0, VK_FORMAT_R32G32_SFLOAT,       offsetof(VulkanVertex, TexCoord)},
                {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanVertex, Color)},
                {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanVertex, Tangent)},
                {5, 0, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(VulkanVertex, SmoothNormal)},
            };
        } else {
            bindingDesc = { 0, sizeof(VulkanImpostorInstance), VK_VERTEX_INPUT_RATE_INSTANCE };
            attrDescs = {
                {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanImpostorInstance, CenterRadius)},
                {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanImpostorInstance, RotSinCos_Dither)},
                {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanImpostorInstance, Tint_GridN)},
                {3, 0, VK_FORMAT_R32G32B32A32_UINT,   offsetof(VulkanImpostorInstance, TexSlots)},
            };
        }

        VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &bindingDesc;
        vi.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrDescs.size());
        vi.pVertexAttributeDescriptions = attrDescs.data();

        VkPipelineInputAssemblyStateCreateInfo ia{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo vp{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
        vp.viewportCount = 1;
        vp.scissorCount = 1;

        VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.0f;
        if (depthBias) {
            rs.depthBiasEnable = VK_TRUE;
            rs.depthBiasConstantFactor = 1.5f;
            rs.depthBiasSlopeFactor = 1.75f;
        }

        VkPipelineMultisampleStateCreateInfo ms{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineDepthStencilStateCreateInfo ds{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
        ds.depthTestEnable = VK_TRUE;
        ds.depthWriteEnable = depthWrite ? VK_TRUE : VK_FALSE;
        ds.depthCompareOp = depthOp;

        std::array<VkPipelineColorBlendAttachmentState, 3> cbAtts{};
        for (uint32_t i = 0; i < colorAttCount && i < 3u; ++i) {
            cbAtts[i].colorWriteMask = (i == 2u)
                ? (VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT)
                : (VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT);
        }
        VkPipelineColorBlendStateCreateInfo cb{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
        cb.attachmentCount = colorAttCount;
        cb.pAttachments = colorAttCount > 0 ? cbAtts.data() : nullptr;

        std::array<VkDynamicState, 2> dynStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        VkPipelineDynamicStateCreateInfo dyn{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
        dyn.dynamicStateCount = static_cast<uint32_t>(dynStates.size());
        dyn.pDynamicStates = dynStates.data();

        VkGraphicsPipelineCreateInfo pci{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        pci.stageCount = static_cast<uint32_t>(stages.size());
        pci.pStages = stages.data();
        pci.pVertexInputState = &vi;
        pci.pInputAssemblyState = &ia;
        pci.pViewportState = &vp;
        pci.pRasterizationState = &rs;
        pci.pMultisampleState = &ms;
        pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &cb;
        pci.pDynamicState = &dyn;
        pci.layout = layout;
        pci.renderPass = rp;
        pci.subpass = 0;

        VkPipeline pipe = VK_NULL_HANDLE;
        vkCreateGraphicsPipelines(m_Device, VK_NULL_HANDLE, 1, &pci, nullptr, &pipe);
        vkDestroyShaderModule(m_Device, vsMod, nullptr);
        vkDestroyShaderModule(m_Device, fsMod, nullptr);
        return pipe;
    };

    using namespace Shaders;
    m_ImpostorBakePipeline = buildImpPipe(
        kShader_ImpostorBake_VS, sizeof(kShader_ImpostorBake_VS),
        kShader_ImpostorBake_FS, sizeof(kShader_ImpostorBake_FS),
        true, m_ImpostorBakeRenderPass, m_GraphicsPipelineLayout,
        true, VK_COMPARE_OP_LESS, 2, false);
    m_ImpostorPipeline = buildImpPipe(
        kShader_Impostor_VS, sizeof(kShader_Impostor_VS),
        kShader_Impostor_FS, sizeof(kShader_Impostor_FS),
        false, m_HdrRenderPass, m_GraphicsPipelineLayout,
        false, VK_COMPARE_OP_EQUAL, 3, false);
    m_ImpostorDepthPrePassPipeline = buildImpPipe(
        kShader_Impostor_VS, sizeof(kShader_Impostor_VS),
        kShader_ImpostorDepthPrePass_FS, sizeof(kShader_ImpostorDepthPrePass_FS),
        false, m_DepthPrePassRenderPass, m_GraphicsPipelineLayout,
        true, VK_COMPARE_OP_LESS, 0, false);
    m_ImpostorShadowPipeline = buildImpPipe(
        kShader_ImpostorShadow_VS, sizeof(kShader_ImpostorShadow_VS),
        kShader_ImpostorShadow_FS, sizeof(kShader_ImpostorShadow_FS),
        false, m_ShadowRenderPass, m_GraphicsPipelineLayout,
        true, VK_COMPARE_OP_LESS_OR_EQUAL, 0, true);

    if (m_GraphicsBindlessPipelineLayout != VK_NULL_HANDLE) {
        m_ImpostorBindlessPipeline = buildImpPipe(
            kShader_Impostor_VS, sizeof(kShader_Impostor_VS),
            kShader_ImpostorBindless_FS, sizeof(kShader_ImpostorBindless_FS),
            false, m_HdrRenderPass, m_GraphicsBindlessPipelineLayout,
            false, VK_COMPARE_OP_EQUAL, 3, false);
        m_ImpostorDepthPrePassBindlessPipeline = buildImpPipe(
            kShader_Impostor_VS, sizeof(kShader_Impostor_VS),
            kShader_ImpostorDepthPrePassBindless_FS, sizeof(kShader_ImpostorDepthPrePassBindless_FS),
            false, m_DepthPrePassRenderPass, m_GraphicsBindlessPipelineLayout,
            true, VK_COMPARE_OP_LESS, 0, false);
        m_ImpostorShadowBindlessPipeline = buildImpPipe(
            kShader_ImpostorShadow_VS, sizeof(kShader_ImpostorShadow_VS),
            kShader_ImpostorShadowBindless_FS, sizeof(kShader_ImpostorShadowBindless_FS),
            false, m_ShadowRenderPass, m_GraphicsBindlessPipelineLayout,
            true, VK_COMPARE_OP_LESS_OR_EQUAL, 0, true);
    }

    // 4. Per-Frame Impostor Instance Vertex Buffers (16,384 x 64B = 1 MB each)
    m_ImpostorInstanceBuffers.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_ImpostorInstanceMemories.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    m_ImpostorInstanceMapped.resize(MAX_FRAMES_IN_FLIGHT, nullptr);
    const VkDeviceSize impBufSize = static_cast<VkDeviceSize>(MAX_IMPOSTOR_INSTANCES_PER_FRAME) * sizeof(VulkanImpostorInstance);
    for (size_t f = 0; f < MAX_FRAMES_IN_FLIGHT; ++f) {
        if (!CreateBuffer(impBufSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          m_ImpostorInstanceBuffers[f], m_ImpostorInstanceMemories[f])) {
            DestroyImpostorResources();
            return false;
        }
        vkMapMemory(m_Device, m_ImpostorInstanceMemories[f], 0, impBufSize, 0, &m_ImpostorInstanceMapped[f]);
    }

    return m_ImpostorBakePipeline && m_ImpostorPipeline &&
           m_ImpostorDepthPrePassPipeline && m_ImpostorShadowPipeline;
}

void VulkanDevice::DestroyImpostorResources() {
    if (!m_Device) return;
    for (auto& [ptr, atlas] : m_ImpostorCache) {
        UnregisterBindlessTexture(atlas.AlbedoView);
        UnregisterBindlessTexture(atlas.NormalView);
        if (atlas.BakeFramebuffer) vkDestroyFramebuffer(m_Device, atlas.BakeFramebuffer, nullptr);
        if (atlas.AlbedoView) vkDestroyImageView(m_Device, atlas.AlbedoView, nullptr);
        if (atlas.AlbedoImage) vkDestroyImage(m_Device, atlas.AlbedoImage, nullptr);
        if (atlas.AlbedoMemory) vkFreeMemory(m_Device, atlas.AlbedoMemory, nullptr);
        if (atlas.NormalView) vkDestroyImageView(m_Device, atlas.NormalView, nullptr);
        if (atlas.NormalImage) vkDestroyImage(m_Device, atlas.NormalImage, nullptr);
        if (atlas.NormalMemory) vkFreeMemory(m_Device, atlas.NormalMemory, nullptr);
    }
    m_ImpostorCache.clear();

    for (size_t f = 0; f < m_ImpostorInstanceBuffers.size(); ++f) {
        if (f < m_ImpostorInstanceMapped.size() && m_ImpostorInstanceMapped[f] && m_ImpostorInstanceMemories[f]) {
            vkUnmapMemory(m_Device, m_ImpostorInstanceMemories[f]);
        }
        if (m_ImpostorInstanceBuffers[f]) vkDestroyBuffer(m_Device, m_ImpostorInstanceBuffers[f], nullptr);
        if (f < m_ImpostorInstanceMemories.size() && m_ImpostorInstanceMemories[f]) vkFreeMemory(m_Device, m_ImpostorInstanceMemories[f], nullptr);
    }
    m_ImpostorInstanceBuffers.clear();
    m_ImpostorInstanceMemories.clear();
    m_ImpostorInstanceMapped.clear();

    auto destroyPipe = [&](VkPipeline& p) { if (p) { vkDestroyPipeline(m_Device, p, nullptr); p = VK_NULL_HANDLE; } };
    destroyPipe(m_ImpostorBakePipeline);
    destroyPipe(m_ImpostorPipeline);
    destroyPipe(m_ImpostorBindlessPipeline);
    destroyPipe(m_ImpostorDepthPrePassPipeline);
    destroyPipe(m_ImpostorDepthPrePassBindlessPipeline);
    destroyPipe(m_ImpostorShadowPipeline);
    destroyPipe(m_ImpostorShadowBindlessPipeline);

    if (m_ImpostorBakeDepthView) { vkDestroyImageView(m_Device, m_ImpostorBakeDepthView, nullptr); m_ImpostorBakeDepthView = VK_NULL_HANDLE; }
    if (m_ImpostorBakeDepthImg)  { vkDestroyImage(m_Device, m_ImpostorBakeDepthImg, nullptr); m_ImpostorBakeDepthImg = VK_NULL_HANDLE; }
    if (m_ImpostorBakeDepthMem)  { vkFreeMemory(m_Device, m_ImpostorBakeDepthMem, nullptr); m_ImpostorBakeDepthMem = VK_NULL_HANDLE; }
    if (m_ImpostorBakeRenderPass){ vkDestroyRenderPass(m_Device, m_ImpostorBakeRenderPass, nullptr); m_ImpostorBakeRenderPass = VK_NULL_HANDLE; }
}

bool VulkanDevice::BakeModelImpostor(const void* modelPtr) {
    return GetOrBakeImpostorAtlas(modelPtr) != nullptr;
}

const VulkanDevice::VulkanImpostorAtlas* VulkanDevice::GetOrBakeImpostorAtlas(const void* modelPtr) {
    if (!modelPtr || !m_Device || !HasImpostorSystem() || !m_ImpostorBakeDepthView ||
        m_GlobalDescriptorSets.empty() || !m_CommandPool || !m_GraphicsQueue) {
        return nullptr;
    }

    auto existing = m_ImpostorCache.find(modelPtr);
    if (existing != m_ImpostorCache.end()) {
        return existing->second.Valid ? &existing->second : nullptr;
    }

    const Model* model = static_cast<const Model*>(modelPtr);
    const VulkanModelCacheEntry* gpuModel = GetOrCreateModelSubmeshes(modelPtr);
    if (!gpuModel || gpuModel->Submeshes.empty()) {
        m_ImpostorCache[modelPtr] = VulkanImpostorAtlas{};
        return nullptr;
    }

    // Compute combined local-space bounding sphere across static non-blend submeshes
    Vec3 bMin(1e9f, 1e9f, 1e9f);
    Vec3 bMax(-1e9f, -1e9f, -1e9f);
    bool anyStatic = false;
    for (const auto& sub : gpuModel->Submeshes) {
        if (sub.IsSkinned || sub.VertexBuffer == VK_NULL_HANDLE || sub.IndexBuffer == VK_NULL_HANDLE ||
            sub.IndexCount == 0 || sub.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Blend)) {
            continue;
        }
        bMin.x = std::min(bMin.x, sub.BoundsMin.x);
        bMin.y = std::min(bMin.y, sub.BoundsMin.y);
        bMin.z = std::min(bMin.z, sub.BoundsMin.z);
        bMax.x = std::max(bMax.x, sub.BoundsMax.x);
        bMax.y = std::max(bMax.y, sub.BoundsMax.y);
        bMax.z = std::max(bMax.z, sub.BoundsMax.z);
        anyStatic = true;
    }
    if (!anyStatic) {
        m_ImpostorCache[modelPtr] = VulkanImpostorAtlas{};
        return nullptr;
    }

    VulkanImpostorAtlas atlas{};
    atlas.BoundsCenter = (bMin + bMax) * 0.5f;
    atlas.BoundingRadius = std::max(((bMax - bMin) * 0.5f).Length() * 1.06f, 0.25f);

    auto createAtlasColor = [&](VkImage& img, VkDeviceMemory& mem, VkImageView& view) -> bool {
        VkImageCreateInfo ci{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
        ci.imageType = VK_IMAGE_TYPE_2D;
        ci.extent = { IMPOSTOR_ATLAS_SIZE, IMPOSTOR_ATLAS_SIZE, 1 };
        ci.mipLevels = 1;
        ci.arrayLayers = 1;
        ci.format = VK_FORMAT_R8G8B8A8_UNORM;
        ci.tiling = VK_IMAGE_TILING_OPTIMAL;
        ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        ci.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        ci.samples = VK_SAMPLE_COUNT_1_BIT;
        ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateImage(m_Device, &ci, nullptr, &img) != VK_SUCCESS) return false;
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(m_Device, img, &req);
        VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = FindMemoryTypeLocal(m_PhysicalDevice, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vkAllocateMemory(m_Device, &ai, nullptr, &mem) != VK_SUCCESS) return false;
        vkBindImageMemory(m_Device, img, mem, 0);
        VkImageViewCreateInfo iv{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        iv.image = img;
        iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
        iv.format = VK_FORMAT_R8G8B8A8_UNORM;
        iv.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        return vkCreateImageView(m_Device, &iv, nullptr, &view) == VK_SUCCESS;
    };

    if (!createAtlasColor(atlas.AlbedoImage, atlas.AlbedoMemory, atlas.AlbedoView) ||
        !createAtlasColor(atlas.NormalImage, atlas.NormalMemory, atlas.NormalView)) {
        if (atlas.AlbedoView) vkDestroyImageView(m_Device, atlas.AlbedoView, nullptr);
        if (atlas.AlbedoImage) vkDestroyImage(m_Device, atlas.AlbedoImage, nullptr);
        if (atlas.AlbedoMemory) vkFreeMemory(m_Device, atlas.AlbedoMemory, nullptr);
        if (atlas.NormalView) vkDestroyImageView(m_Device, atlas.NormalView, nullptr);
        if (atlas.NormalImage) vkDestroyImage(m_Device, atlas.NormalImage, nullptr);
        if (atlas.NormalMemory) vkFreeMemory(m_Device, atlas.NormalMemory, nullptr);
        m_ImpostorCache[modelPtr] = VulkanImpostorAtlas{};
        return nullptr;
    }

    std::array<VkImageView, 3> fbViews = { atlas.AlbedoView, atlas.NormalView, m_ImpostorBakeDepthView };
    VkFramebufferCreateInfo fbInfo{ VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
    fbInfo.renderPass = m_ImpostorBakeRenderPass;
    fbInfo.attachmentCount = static_cast<uint32_t>(fbViews.size());
    fbInfo.pAttachments = fbViews.data();
    fbInfo.width = IMPOSTOR_ATLAS_SIZE;
    fbInfo.height = IMPOSTOR_ATLAS_SIZE;
    fbInfo.layers = 1;
    if (vkCreateFramebuffer(m_Device, &fbInfo, nullptr, &atlas.BakeFramebuffer) != VK_SUCCESS) {
        vkDestroyImageView(m_Device, atlas.AlbedoView, nullptr);
        vkDestroyImage(m_Device, atlas.AlbedoImage, nullptr);
        vkFreeMemory(m_Device, atlas.AlbedoMemory, nullptr);
        vkDestroyImageView(m_Device, atlas.NormalView, nullptr);
        vkDestroyImage(m_Device, atlas.NormalImage, nullptr);
        vkFreeMemory(m_Device, atlas.NormalMemory, nullptr);
        m_ImpostorCache[modelPtr] = VulkanImpostorAtlas{};
        return nullptr;
    }

    // Record and submit one-time 8x8 Hemi-Octahedral orthographic bake pass
    VkCommandBufferAllocateInfo cbAlloc{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
    cbAlloc.commandPool = m_CommandPool;
    cbAlloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbAlloc.commandBufferCount = 1;
    VkCommandBuffer bakeCmd = VK_NULL_HANDLE;
    if (vkAllocateCommandBuffers(m_Device, &cbAlloc, &bakeCmd) == VK_SUCCESS) {
        VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(bakeCmd, &bi);

        VkRenderPassBeginInfo rpBi{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
        rpBi.renderPass = m_ImpostorBakeRenderPass;
        rpBi.framebuffer = atlas.BakeFramebuffer;
        rpBi.renderArea.offset = { 0, 0 };
        rpBi.renderArea.extent = { IMPOSTOR_ATLAS_SIZE, IMPOSTOR_ATLAS_SIZE };
        std::array<VkClearValue, 3> clears{};
        clears[0].color = {{ 0.0f, 0.0f, 0.0f, 0.0f }};
        clears[1].color = {{ 0.5f, 1.0f, 0.5f, 1.0f }};
        clears[2].depthStencil = { 1.0f, 0 };
        rpBi.clearValueCount = static_cast<uint32_t>(clears.size());
        rpBi.pClearValues = clears.data();
        vkCmdBeginRenderPass(bakeCmd, &rpBi, VK_SUBPASS_CONTENTS_INLINE);

        vkCmdBindPipeline(bakeCmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_ImpostorBakePipeline);
        const std::array<uint32_t, 2> zeroDyn = { 0u, 0u };
        const size_t safeGlobalIdx = std::min<size_t>(m_CurrentFrame, m_GlobalDescriptorSets.size() - 1u);
        vkCmdBindDescriptorSets(bakeCmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                0, 1, &m_GlobalDescriptorSets[safeGlobalIdx],
                                static_cast<uint32_t>(zeroDyn.size()), zeroDyn.data());

        const auto& cpuSubs = model->GetSubmeshes();
        const float radius = atlas.BoundingRadius;
        const Vec3 center = atlas.BoundsCenter;
        const Mat4 orthoProj = BuildOrthoImpostorVK(-radius, radius, -radius, radius, 0.05f, radius * 4.5f);
        const float maxCell = static_cast<float>(IMPOSTOR_GRID_SIZE - 1u);

        // Pre-resolve per-submesh descriptor sets once outside the 64-tile loop
        std::vector<VkDescriptorSet> subMatSets(gpuModel->Submeshes.size(), VK_NULL_HANDLE);
        for (size_t si = 0; si < gpuModel->Submeshes.size(); ++si) {
            const auto& sub = gpuModel->Submeshes[si];
            if (sub.IsSkinned || !sub.VertexBuffer || !sub.IndexBuffer || sub.IndexCount == 0) continue;
            subMatSets[si] = GetOrCreateMaterialSet(sub.AlbedoView, sub.NormalView, sub.ArmView, sub.ShadeView, sub.MatcapView);
        }

        for (uint32_t cy = 0; cy < IMPOSTOR_GRID_SIZE; ++cy) {
            for (uint32_t cx = 0; cx < IMPOSTOR_GRID_SIZE; ++cx) {
                const float octU = static_cast<float>(cx) / maxCell;
                const float octV = static_cast<float>(cy) / maxCell;
                const float ox = octU * 2.0f - 1.0f;
                const float oy = octV * 2.0f - 1.0f;
                const float dx = 0.5f * (ox + oy);
                const float dz = 0.5f * (ox - oy);
                const float dy = std::max(1.0f - std::fabs(dx) - std::fabs(dz), 0.001f);
                const Vec3 viewDir = Vec3(dx, dy, dz).Normalized();
                const Vec3 upRef = (std::fabs(viewDir.y) > 0.96f) ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(0.0f, 1.0f, 0.0f);
                const Mat4 tileView = Mat4::LookAt(center + viewDir * (radius * 2.0f), center, upRef);
                const Mat4 tileVP = orthoProj * tileView;

                const float tileX = static_cast<float>(cx * IMPOSTOR_CELL_SIZE);
                const float tileY = static_cast<float>(cy * IMPOSTOR_CELL_SIZE);
                const float cellF = static_cast<float>(IMPOSTOR_CELL_SIZE);
                VkViewport vp{ tileX, tileY + cellF, cellF, -cellF, 0.0f, 1.0f };
                VkRect2D sc{ { static_cast<int32_t>(cx * IMPOSTOR_CELL_SIZE), static_cast<int32_t>(cy * IMPOSTOR_CELL_SIZE) },
                             { IMPOSTOR_CELL_SIZE, IMPOSTOR_CELL_SIZE } };
                vkCmdSetViewport(bakeCmd, 0, 1, &vp);
                vkCmdSetScissor(bakeCmd, 0, 1, &sc);

                for (size_t si = 0; si < gpuModel->Submeshes.size(); ++si) {
                    const auto& sub = gpuModel->Submeshes[si];
                    if (sub.IsSkinned || !sub.VertexBuffer || !sub.IndexBuffer || sub.IndexCount == 0 ||
                        sub.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Blend)) {
                        continue;
                    }
                    if (subMatSets[si]) {
                        vkCmdBindDescriptorSets(bakeCmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                                1, 1, &subMatSets[si], 0, nullptr);
                    }
                    VulkanObjectPush push{};
                    push.Model = tileVP;
                    if (si < cpuSubs.size()) {
                        push.BaseColor_Emissive[0] = cpuSubs[si].BaseColorFactor.x;
                        push.BaseColor_Emissive[1] = cpuSubs[si].BaseColorFactor.y;
                        push.BaseColor_Emissive[2] = cpuSubs[si].BaseColorFactor.z;
                    } else {
                        push.BaseColor_Emissive[0] = 1.0f;
                        push.BaseColor_Emissive[1] = 1.0f;
                        push.BaseColor_Emissive[2] = 1.0f;
                    }
                    push.PbrParams[3] = 1.0f;
                    push.Flags[1] = (sub.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Mask) || sub.HasAlphaCutout)
                        ? std::clamp(sub.AlphaCutoff > 0.01f ? sub.AlphaCutoff : 0.45f, 0.01f, 0.99f)
                        : 0.0f;
                    push.Flags[2] = (sub.AlbedoView != VK_NULL_HANDLE && sub.AlbedoView != m_DefaultWhiteView) ? 1.0f : 0.0f;
                    vkCmdPushConstants(bakeCmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                       0, sizeof(push), &push);

                    VkDeviceSize vbOff = 0;
                    vkCmdBindVertexBuffers(bakeCmd, 0, 1, &sub.VertexBuffer, &vbOff);
                    const uint32_t bakeLod = std::min<uint32_t>(sub.MaxLodLevel, 1u);
                    VkBuffer ib = sub.LodIndexBuffers[bakeLod] ? sub.LodIndexBuffers[bakeLod] : sub.IndexBuffer;
                    const uint32_t idxCnt = sub.LodIndexCounts[bakeLod] > 0 ? sub.LodIndexCounts[bakeLod] : sub.IndexCount;
                    vkCmdBindIndexBuffer(bakeCmd, ib, 0, VK_INDEX_TYPE_UINT32);
                    vkCmdDrawIndexed(bakeCmd, idxCnt, 1, 0, 0, 0);
                }
            }
        }

        vkCmdEndRenderPass(bakeCmd);
        vkEndCommandBuffer(bakeCmd);

        VkSubmitInfo submit{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &bakeCmd;
        vkQueueSubmit(m_GraphicsQueue, 1, &submit, VK_NULL_HANDLE);
        vkQueueWaitIdle(m_GraphicsQueue);
        vkFreeCommandBuffers(m_Device, m_CommandPool, 1, &bakeCmd);

        atlas.BindlessAlbedoSlot = RegisterBindlessTexture(atlas.AlbedoView, m_PostLinearSampler, 0u);
        atlas.BindlessNormalSlot = RegisterBindlessTexture(atlas.NormalView, m_PostLinearSampler, 1u);
        // Build dedicated clamp-to-edge fallback Set 1 matching bindless m_PostLinearSampler (prevents 8x8 tile-border bleed!)
        if (m_SceneDescriptorPool && m_MaterialSetLayout) {
            VkDescriptorSetAllocateInfo fbAlloc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
            fbAlloc.descriptorPool = m_SceneDescriptorPool;
            fbAlloc.descriptorSetCount = 1;
            fbAlloc.pSetLayouts = &m_MaterialSetLayout;
            VkDescriptorSet impMatSet = VK_NULL_HANDLE;
            if (vkAllocateDescriptorSets(m_Device, &fbAlloc, &impMatSet) == VK_SUCCESS) {
                VkSampler impSamp = m_PostLinearSampler ? m_PostLinearSampler : m_PbrSampler;
                std::array<VkDescriptorImageInfo, 5> impImgs = {{
                    { impSamp,      atlas.AlbedoView,   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
                    { impSamp,      atlas.NormalView,   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
                    { m_PbrSampler, m_DefaultArmView,   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
                    { m_PbrSampler, m_DefaultWhiteView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
                    { m_PbrSampler, m_DefaultBlackView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }
                }};
                std::array<VkWriteDescriptorSet, 5> impWrites{};
                for (uint32_t i = 0; i < 5u; ++i) {
                    impWrites[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                    impWrites[i].dstSet = impMatSet;
                    impWrites[i].dstBinding = i;
                    impWrites[i].descriptorCount = 1;
                    impWrites[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                    impWrites[i].pImageInfo = &impImgs[i];
                }
                vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(impWrites.size()), impWrites.data(), 0, nullptr);
                atlas.FallbackMaterialSet = impMatSet;
            }
        }
        if (atlas.FallbackMaterialSet == VK_NULL_HANDLE) {
            atlas.FallbackMaterialSet = GetOrCreateMaterialSet(atlas.AlbedoView, atlas.NormalView, m_DefaultArmView);
        }
        atlas.Valid = true;
    }

    auto [it, inserted] = m_ImpostorCache.emplace(modelPtr, atlas);
    return it->second.Valid ? &it->second : nullptr;
}

} // namespace Hela::RHI::Vulkan
