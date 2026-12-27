#include "VulkanVma.h"

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnullability-completeness"
#pragma clang diagnostic ignored "-Wunused-variable"
#endif

#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 1
#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>

#ifdef __clang__
#pragma clang diagnostic pop
#endif

namespace Hela::RHI::Vulkan {

void* CreateVulkanVmaAllocator(VkInstance instance, VkPhysicalDevice physicalDevice, VkDevice device, uint32_t apiVersion) {
    if (!instance || !physicalDevice || !device) return nullptr;

    VmaVulkanFunctions funcs{};
    funcs.vkGetInstanceProcAddr = _vkGetInstanceProcAddr;
    funcs.vkGetDeviceProcAddr = vkGetDeviceProcAddr;

    VmaAllocatorCreateInfo info{};
    info.vulkanApiVersion = apiVersion ? apiVersion : VK_API_VERSION_1_2;
    info.instance = instance;
    info.physicalDevice = physicalDevice;
    info.device = device;
    info.pVulkanFunctions = &funcs;

    VmaAllocator allocator = VK_NULL_HANDLE;
    if (vmaCreateAllocator(&info, &allocator) != VK_SUCCESS) {
        return nullptr;
    }
    return allocator;
}

void DestroyVulkanVmaAllocator(void* allocator) {
    if (allocator) {
        vmaDestroyAllocator(static_cast<VmaAllocator>(allocator));
    }
}

bool VmaAllocBuffer(void* allocator,
                    VkDeviceSize size,
                    VkBufferUsageFlags usage,
                    VkMemoryPropertyFlags requiredProps,
                    bool mapPersistent,
                    VulkanVmaBufferResult& outResult) {
    outResult = {};
    if (!allocator || size == 0) return false;

    VkBufferCreateInfo bufInfo{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bufInfo.size = size;
    bufInfo.usage = usage;
    bufInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo allocInfo{};
    allocInfo.requiredFlags = requiredProps;
    if (requiredProps & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        allocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;
        if (mapPersistent) {
            allocInfo.flags |= VMA_ALLOCATION_CREATE_MAPPED_BIT;
        }
    } else {
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    }

    VmaAllocation allocation = VK_NULL_HANDLE;
    VmaAllocationInfo vmaInfo{};
    if (vmaCreateBuffer(static_cast<VmaAllocator>(allocator), &bufInfo, &allocInfo,
                        &outResult.Buffer, &allocation, &vmaInfo) != VK_SUCCESS) {
        return false;
    }
    outResult.Allocation = allocation;
    outResult.MappedData = vmaInfo.pMappedData;
    return true;
}

void VmaFreeBuffer(void* allocator, VkBuffer buffer, void* allocation) {
    if (allocator && buffer && allocation) {
        vmaDestroyBuffer(static_cast<VmaAllocator>(allocator), buffer, static_cast<VmaAllocation>(allocation));
    }
}

bool VmaAllocImage(void* allocator,
                   const VkImageCreateInfo& createInfo,
                   VulkanVmaImageResult& outResult) {
    outResult = {};
    if (!allocator) return false;

    VmaAllocationCreateInfo allocInfo{};
    allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    if (vmaCreateImage(static_cast<VmaAllocator>(allocator), &createInfo, &allocInfo,
                       &outResult.Image, &allocation, nullptr) != VK_SUCCESS) {
        return false;
    }
    outResult.Allocation = allocation;
    return true;
}

void VmaFreeImage(void* allocator, VkImage image, void* allocation) {
    if (allocator && image && allocation) {
        vmaDestroyImage(static_cast<VmaAllocator>(allocator), image, static_cast<VmaAllocation>(allocation));
    }
}

bool VmaMapAllocation(void* allocator, void* allocation, void** outMapped) {
    if (!allocator || !allocation || !outMapped) return false;
    return vmaMapMemory(static_cast<VmaAllocator>(allocator), static_cast<VmaAllocation>(allocation), outMapped) == VK_SUCCESS;
}

void VmaUnmapAllocation(void* allocator, void* allocation) {
    if (allocator && allocation) {
        vmaUnmapMemory(static_cast<VmaAllocator>(allocator), static_cast<VmaAllocation>(allocation));
    }
}

} // namespace Hela::RHI::Vulkan
