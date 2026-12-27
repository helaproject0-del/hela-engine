#pragma once

#include <volk.h>
#include <cstddef>
#include <cstdint>

namespace Hela::RHI::Vulkan {

struct VulkanVmaBufferResult {
    VkBuffer Buffer = VK_NULL_HANDLE;
    void* Allocation = nullptr;
    void* MappedData = nullptr;
};

struct VulkanVmaImageResult {
    VkImage Image = VK_NULL_HANDLE;
    void* Allocation = nullptr;
};

void* CreateVulkanVmaAllocator(VkInstance instance, VkPhysicalDevice physicalDevice, VkDevice device, uint32_t apiVersion);
void DestroyVulkanVmaAllocator(void* allocator);

bool VmaAllocBuffer(void* allocator,
                    VkDeviceSize size,
                    VkBufferUsageFlags usage,
                    VkMemoryPropertyFlags requiredProps,
                    bool mapPersistent,
                    VulkanVmaBufferResult& outResult);

void VmaFreeBuffer(void* allocator, VkBuffer buffer, void* allocation);

bool VmaAllocImage(void* allocator,
                   const VkImageCreateInfo& createInfo,
                   VulkanVmaImageResult& outResult);

void VmaFreeImage(void* allocator, VkImage image, void* allocation);

bool VmaMapAllocation(void* allocator, void* allocation, void** outMapped);
void VmaUnmapAllocation(void* allocator, void* allocation);

} // namespace Hela::RHI::Vulkan
