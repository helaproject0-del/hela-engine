#include "VulkanDevice.h"
#include "VulkanVma.h"
#include <iostream>
#include <vector>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <vulkan/vulkan_win32.h>

#define IMGUI_IMPL_VULKAN_NO_PROTOTYPES
#include <backends/imgui_impl_vulkan.h>
#include <imgui.h>

namespace Hela::RHI::Vulkan {

namespace {

uint32_t FindMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);
    for (uint32_t i = 0; i < memProperties.memoryTypeCount; ++i) {
        if ((typeFilter & (1 << i)) && (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    return 0;
}

} // anonymous namespace

VulkanDevice::VulkanDevice() = default;

VulkanDevice::~VulkanDevice() {
    Shutdown();
}

bool VulkanDevice::Initialize(void* windowHandle, uint32_t width, uint32_t height) {
    if (m_Initialized) return true;

    m_WindowHandle = windowHandle;
    m_Width = width > 0 ? width : 1280;
    m_Height = height > 0 ? height : 720;

    std::cout << "[VULKAN RHI] Initializing Vulkan 1.3 Hardware Backend via The Forge / Volk..." << std::endl;

    if (volkInitialize() != VK_SUCCESS) {
        std::cerr << "[VULKAN RHI ERROR] Failed to initialize Volk meta-loader; Vulkan driver not found!" << std::endl;
        return false;
    }

    if (!CreateInstance()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create Vulkan instance." << std::endl;
        return false;
    }

    if (!CreateSurface(m_WindowHandle)) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create Win32 Vulkan surface." << std::endl;
        Shutdown();
        return false;
    }

    if (!PickPhysicalDevice()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to find a suitable Vulkan physical device (GPU)." << std::endl;
        Shutdown();
        return false;
    }

    if (!CreateLogicalDevice()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create logical Vulkan device and queues." << std::endl;
        Shutdown();
        return false;
    }

    if (!CreateSwapChain(m_Width, m_Height)) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create Vulkan swap chain." << std::endl;
        Shutdown();
        return false;
    }

    if (!CreateRenderPass()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create Vulkan main render pass." << std::endl;
        Shutdown();
        return false;
    }

    if (!CreateDepthResources()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create Vulkan depth resources." << std::endl;
        Shutdown();
        return false;
    }

    if (!CreateFramebuffers()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create Vulkan framebuffers." << std::endl;
        Shutdown();
        return false;
    }

    if (!CreateCommandPoolAndBuffers()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create Vulkan command pool and buffers." << std::endl;
        Shutdown();
        return false;
    }

    if (!CreateSyncObjects()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create Vulkan synchronization primitives." << std::endl;
        Shutdown();
        return false;
    }

    if (!CreateGraphicsResources()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create Vulkan 3D PBR graphics pipelines." << std::endl;
        Shutdown();
        return false;
    }

    m_Initialized = true;
    std::cout << "[VULKAN RHI SUCCESS] Vulkan 1.3 device pipeline active (" << m_Width << "x" << m_Height << ")" << std::endl;
    return true;
}

bool VulkanDevice::CreateInstance() {
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "Hela Engine";
    appInfo.applicationVersion = VK_MAKE_VERSION(0, 4, 0);
    appInfo.pEngineName = "Hela RHI";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_2;

    const char* extensions[] = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_KHR_WIN32_SURFACE_EXTENSION_NAME
    };

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = static_cast<uint32_t>(sizeof(extensions) / sizeof(extensions[0]));
    createInfo.ppEnabledExtensionNames = extensions;

    VkResult res = vkCreateInstance(&createInfo, nullptr, &m_Instance);
    if (res != VK_SUCCESS) {
        return false;
    }

    volkLoadInstance(m_Instance);
    return true;
}

bool VulkanDevice::CreateSurface(void* windowHandle) {
    if (!windowHandle) return false;

    VkWin32SurfaceCreateInfoKHR createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
    createInfo.hwnd = static_cast<HWND>(windowHandle);
    createInfo.hinstance = GetModuleHandle(nullptr);

    VkResult res = vkCreateWin32SurfaceKHR(m_Instance, &createInfo, nullptr, &m_Surface);
    return res == VK_SUCCESS;
}

bool VulkanDevice::PickPhysicalDevice() {
    uint32_t deviceCount = 0;
    vkEnumeratePhysicalDevices(m_Instance, &deviceCount, nullptr);
    if (deviceCount == 0) return false;

    std::vector<VkPhysicalDevice> devices(deviceCount);
    vkEnumeratePhysicalDevices(m_Instance, &deviceCount, devices.data());

    VkPhysicalDevice bestDevice = VK_NULL_HANDLE;
    VulkanQueueFamilyIndices bestIndices{};
    uint64_t bestScore = 0;
    uint64_t bestVramBytes = 0;
    VkPhysicalDeviceProperties bestProps{};
    VkPhysicalDeviceFeatures bestFeats{};

    for (const auto& dev : devices) {
        uint32_t queueFamilyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(dev, &queueFamilyCount, nullptr);
        std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(dev, &queueFamilyCount, queueFamilies.data());

        VulkanQueueFamilyIndices indices;
        for (int i = 0; i < static_cast<int>(queueFamilyCount); ++i) {
            if (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                indices.GraphicsFamily = i;
            }

            VkBool32 presentSupport = false;
            vkGetPhysicalDeviceSurfaceSupportKHR(dev, i, m_Surface, &presentSupport);
            if (presentSupport) {
                indices.PresentFamily = i;
            }

            if (indices.IsComplete()) break;
        }

        if (!indices.IsComplete()) continue;

        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(dev, &props);
        VkPhysicalDeviceFeatures feats{};
        vkGetPhysicalDeviceFeatures(dev, &feats);
        VkPhysicalDeviceMemoryProperties memProps{};
        vkGetPhysicalDeviceMemoryProperties(dev, &memProps);

        uint64_t vramBytes = 0;
        for (uint32_t mi = 0; mi < memProps.memoryHeapCount; ++mi) {
            if (memProps.memoryHeaps[mi].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
                vramBytes += memProps.memoryHeaps[mi].size;
            }
        }

        uint64_t score = 1;
        if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
            score += 10000;
        } else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
            score += 1000;
        } else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU) {
            score += 100;
        }
        score += (vramBytes >> 30) * 10;

        if (score > bestScore) {
            bestScore = score;
            bestDevice = dev;
            bestIndices = indices;
            bestVramBytes = vramBytes;
            bestProps = props;
            bestFeats = feats;
        }
    }

    if (bestDevice == VK_NULL_HANDLE) return false;

    m_PhysicalDevice = bestDevice;
    m_QueueIndices = bestIndices;
    m_Caps.DeviceName = bestProps.deviceName;
    m_Caps.VendorName = (bestProps.vendorID == 0x10DE) ? "NVIDIA" : (bestProps.vendorID == 0x1002 ? "AMD" : (bestProps.vendorID == 0x8086 ? "Intel" : "Vulkan"));
    m_Caps.FeatureLevelStr = "Vulkan 1.3";
    m_Caps.DedicatedVideoMemory = bestVramBytes;

    m_MaxPushConstantsSize = bestProps.limits.maxPushConstantsSize;
    m_SamplerAnisotropySupported = (bestFeats.samplerAnisotropy == VK_TRUE);
    m_MaxAnisotropy = m_SamplerAnisotropySupported
        ? std::clamp(16.0f, 1.0f, bestProps.limits.maxSamplerAnisotropy)
        : 1.0f;

    std::cout << "[VULKAN RHI] Selected GPU: " << bestProps.deviceName << " (Vulkan Driver "
              << VK_VERSION_MAJOR(bestProps.driverVersion) << "."
              << VK_VERSION_MINOR(bestProps.driverVersion) << ", maxPushConstants="
              << m_MaxPushConstantsSize << "B, maxAniso=" << m_MaxAnisotropy << ")" << std::endl;
    return true;
}

bool VulkanDevice::CreateLogicalDevice() {
    std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
    std::vector<int> uniqueQueueFamilies = {m_QueueIndices.GraphicsFamily};
    if (m_QueueIndices.PresentFamily != m_QueueIndices.GraphicsFamily) {
        uniqueQueueFamilies.push_back(m_QueueIndices.PresentFamily);
    }

    float queuePriority = 1.0f;
    for (int queueFamily : uniqueQueueFamilies) {
        VkDeviceQueueCreateInfo qci{};
        qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        qci.queueFamilyIndex = static_cast<uint32_t>(queueFamily);
        qci.queueCount = 1;
        qci.pQueuePriorities = &queuePriority;
        queueCreateInfos.push_back(qci);
    }

    VkPhysicalDeviceProperties physProps{};
    vkGetPhysicalDeviceProperties(m_PhysicalDevice, &physProps);

    VkPhysicalDeviceFeatures supportedFeatures{};
    vkGetPhysicalDeviceFeatures(m_PhysicalDevice, &supportedFeatures);

    const char* envNoBindless = std::getenv("HELA_VK_DISABLE_BINDLESS");
    const char* envNoFirstInst = std::getenv("HELA_VK_DISABLE_INDIRECT_FIRST_INSTANCE");
    const bool envDisableBindless = (envNoBindless && envNoBindless[0] == '1');
    const bool envDisableFirstInst = (envNoFirstInst && envNoFirstInst[0] == '1');

    VkPhysicalDeviceFeatures deviceFeatures{};
    deviceFeatures.samplerAnisotropy = supportedFeatures.samplerAnisotropy;
    deviceFeatures.multiDrawIndirect = supportedFeatures.multiDrawIndirect;
    deviceFeatures.drawIndirectFirstInstance = (!envDisableFirstInst && supportedFeatures.drawIndirectFirstInstance == VK_TRUE) ? VK_TRUE : VK_FALSE;
    m_SupportsMultiDrawIndirect = (supportedFeatures.multiDrawIndirect == VK_TRUE);
    m_SupportsDrawIndirectFirstInstance = (deviceFeatures.drawIndirectFirstInstance == VK_TRUE);
    m_SupportsBindless = false;
    m_ForceDisableBindless = envDisableBindless;
    m_ForceDisableDrawIndirectFirstInstance = envDisableFirstInst;
    m_BindlessCapacity = 0;

    std::vector<const char*> deviceExtensions = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME
    };

    VkPhysicalDeviceVulkan12Features enabled12Features{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
    VkPhysicalDeviceDescriptorIndexingFeatures enabledExtIndexing{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES };
    void* deviceCreatePNext = nullptr;

    if (!envDisableBindless && vkGetPhysicalDeviceFeatures2 && vkGetPhysicalDeviceProperties2) {
        if (physProps.apiVersion >= VK_API_VERSION_1_2) {
            VkPhysicalDeviceVulkan12Features sup12{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
            VkPhysicalDeviceFeatures2 f2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
            f2.pNext = &sup12;
            vkGetPhysicalDeviceFeatures2(m_PhysicalDevice, &f2);

            VkPhysicalDeviceVulkan12Properties p12{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES };
            VkPhysicalDeviceProperties2 pr2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 };
            pr2.pNext = &p12;
            vkGetPhysicalDeviceProperties2(m_PhysicalDevice, &pr2);

            const uint32_t maxImgs = std::min(p12.maxDescriptorSetUpdateAfterBindSampledImages,
                                              p12.maxPerStageDescriptorUpdateAfterBindSampledImages);
            if (sup12.shaderSampledImageArrayNonUniformIndexing == VK_TRUE &&
                sup12.descriptorBindingSampledImageUpdateAfterBind == VK_TRUE &&
                sup12.descriptorBindingPartiallyBound == VK_TRUE &&
                sup12.runtimeDescriptorArray == VK_TRUE &&
                maxImgs >= 256u) {
                enabled12Features.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
                enabled12Features.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;
                enabled12Features.descriptorBindingPartiallyBound = VK_TRUE;
                enabled12Features.runtimeDescriptorArray = VK_TRUE;
                deviceCreatePNext = &enabled12Features;
                m_SupportsBindless = true;
                m_BindlessCapacity = std::min<uint32_t>(4096u, maxImgs > 64u ? (maxImgs - 64u) : maxImgs);
            }
        } else {
            uint32_t extCount = 0;
            vkEnumerateDeviceExtensionProperties(m_PhysicalDevice, nullptr, &extCount, nullptr);
            std::vector<VkExtensionProperties> exts(extCount);
            if (extCount > 0) {
                vkEnumerateDeviceExtensionProperties(m_PhysicalDevice, nullptr, &extCount, exts.data());
            }
            bool hasExtIndexing = false;
            for (const auto& ep : exts) {
                if (std::strcmp(ep.extensionName, VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME) == 0) {
                    hasExtIndexing = true;
                    break;
                }
            }
            if (hasExtIndexing) {
                VkPhysicalDeviceDescriptorIndexingFeatures supIdx{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES };
                VkPhysicalDeviceFeatures2 f2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
                f2.pNext = &supIdx;
                vkGetPhysicalDeviceFeatures2(m_PhysicalDevice, &f2);

                VkPhysicalDeviceDescriptorIndexingProperties pIdx{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_PROPERTIES };
                VkPhysicalDeviceProperties2 pr2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 };
                pr2.pNext = &pIdx;
                vkGetPhysicalDeviceProperties2(m_PhysicalDevice, &pr2);

                const uint32_t maxImgs = std::min(pIdx.maxDescriptorSetUpdateAfterBindSampledImages,
                                                  pIdx.maxPerStageDescriptorUpdateAfterBindSampledImages);
                if (supIdx.shaderSampledImageArrayNonUniformIndexing == VK_TRUE &&
                    supIdx.descriptorBindingSampledImageUpdateAfterBind == VK_TRUE &&
                    supIdx.descriptorBindingPartiallyBound == VK_TRUE &&
                    supIdx.runtimeDescriptorArray == VK_TRUE &&
                    maxImgs >= 256u) {
                    enabledExtIndexing.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
                    enabledExtIndexing.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;
                    enabledExtIndexing.descriptorBindingPartiallyBound = VK_TRUE;
                    enabledExtIndexing.runtimeDescriptorArray = VK_TRUE;
                    deviceExtensions.push_back(VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME);
                    deviceCreatePNext = &enabledExtIndexing;
                    m_SupportsBindless = true;
                    m_BindlessCapacity = std::min<uint32_t>(4096u, maxImgs > 64u ? (maxImgs - 64u) : maxImgs);
                }
            }
        }
    }

    VkDeviceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.pNext = deviceCreatePNext;
    createInfo.queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size());
    createInfo.pQueueCreateInfos = queueCreateInfos.data();
    createInfo.pEnabledFeatures = &deviceFeatures;
    createInfo.enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size());
    createInfo.ppEnabledExtensionNames = deviceExtensions.data();

    if (vkCreateDevice(m_PhysicalDevice, &createInfo, nullptr, &m_Device) != VK_SUCCESS) {
        // Safe fallback without descriptor indexing if driver rejected pNext
        if (deviceCreatePNext != nullptr) {
            m_SupportsBindless = false;
            m_BindlessCapacity = 0;
            deviceExtensions.resize(1);
            createInfo.pNext = nullptr;
            createInfo.enabledExtensionCount = 1;
            createInfo.ppEnabledExtensionNames = deviceExtensions.data();
            if (vkCreateDevice(m_PhysicalDevice, &createInfo, nullptr, &m_Device) != VK_SUCCESS) {
                return false;
            }
        } else {
            return false;
        }
    }

    if (m_SupportsBindless) {
        std::cout << "[VULKAN RHI] Bindless Descriptor Indexing ENABLED (capacity=" << m_BindlessCapacity
                  << " sampled images, drawIndirectFirstInstance=" << (m_SupportsDrawIndirectFirstInstance ? 1 : 0) << ")" << std::endl;
    }

    volkLoadDevice(m_Device);

    vkGetDeviceQueue(m_Device, m_QueueIndices.GraphicsFamily, 0, &m_GraphicsQueue);
    vkGetDeviceQueue(m_Device, m_QueueIndices.PresentFamily, 0, &m_PresentQueue);

    m_VmaAllocator = CreateVulkanVmaAllocator(m_Instance, m_PhysicalDevice, m_Device, VK_API_VERSION_1_2);
    if (!m_VmaAllocator) {
        std::cerr << "[VULKAN RHI WARN] VMA initialization returned null; using raw Vulkan allocator fallback." << std::endl;
    }
    return true;
}

bool VulkanDevice::CreateSwapChain(uint32_t width, uint32_t height) {
    VkSurfaceCapabilitiesKHR capabilities{};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_PhysicalDevice, m_Surface, &capabilities);

    uint32_t formatCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(m_PhysicalDevice, m_Surface, &formatCount, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    if (formatCount > 0) {
        vkGetPhysicalDeviceSurfaceFormatsKHR(m_PhysicalDevice, m_Surface, &formatCount, formats.data());
    }

    VkSurfaceFormatKHR chosenFormat = {VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    if (!formats.empty()) {
        for (const auto& f : formats) {
            if (f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) {
                chosenFormat = f;
                break;
            }
        }
    }
    m_SwapChainImageFormat = chosenFormat.format;

    // When VSync is disabled, prefer uncapped IMMEDIATE presentation (falling back to MAILBOX/FIFO).
    // When VSync is enabled, prefer tear-free triple-buffered MAILBOX so heavy megascenes never
    // cliff-drop from 55 FPS to 30 FPS under FIFO double-buffer VSync.
    VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR;
    {
        uint32_t presentModeCount = 0;
        vkGetPhysicalDeviceSurfacePresentModesKHR(m_PhysicalDevice, m_Surface, &presentModeCount, nullptr);
        std::vector<VkPresentModeKHR> presentModes(presentModeCount);
        if (presentModeCount > 0) {
            vkGetPhysicalDeviceSurfacePresentModesKHR(m_PhysicalDevice, m_Surface, &presentModeCount, presentModes.data());
            auto hasMode = [&](VkPresentModeKHR m) {
                for (const auto& pm : presentModes) if (pm == m) return true;
                return false;
            };
            if (!m_VSync) {
                if (hasMode(VK_PRESENT_MODE_IMMEDIATE_KHR)) presentMode = VK_PRESENT_MODE_IMMEDIATE_KHR;
                else if (hasMode(VK_PRESENT_MODE_MAILBOX_KHR)) presentMode = VK_PRESENT_MODE_MAILBOX_KHR;
            } else {
                if (hasMode(VK_PRESENT_MODE_MAILBOX_KHR)) presentMode = VK_PRESENT_MODE_MAILBOX_KHR;
            }
        }
    }

    VkExtent2D extent = {width, height};
    if (capabilities.currentExtent.width != UINT32_MAX) {
        extent = capabilities.currentExtent;
    } else {
        extent.width = std::clamp(width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
        extent.height = std::clamp(height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height);
    }
    m_SwapChainExtent = extent;

    uint32_t imageCount = std::max(3u, capabilities.minImageCount + 1u);
    if (capabilities.maxImageCount > 0 && imageCount > capabilities.maxImageCount) {
        imageCount = capabilities.maxImageCount;
    }

    VkSwapchainCreateInfoKHR sci{};
    sci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    sci.surface = m_Surface;
    sci.minImageCount = imageCount;
    sci.imageFormat = chosenFormat.format;
    sci.imageColorSpace = chosenFormat.colorSpace;
    sci.imageExtent = m_SwapChainExtent;
    sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    m_SwapChainSupportsTransferSrc = (capabilities.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
    if (m_SwapChainSupportsTransferSrc) {
        sci.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    }

    uint32_t qfIndices[] = {static_cast<uint32_t>(m_QueueIndices.GraphicsFamily), static_cast<uint32_t>(m_QueueIndices.PresentFamily)};
    if (m_QueueIndices.GraphicsFamily != m_QueueIndices.PresentFamily) {
        sci.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
        sci.queueFamilyIndexCount = 2;
        sci.pQueueFamilyIndices = qfIndices;
    } else {
        sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }

    sci.preTransform = capabilities.currentTransform;
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    sci.presentMode = presentMode;
    m_ActivePresentMode = static_cast<uint32_t>(presentMode);
    if (const char* profPath = std::getenv("HELA_PROFILE_VK")) {
        std::ofstream pf(profPath, std::ios::app);
        if (pf.is_open()) {
            pf << "[SWAPCHAIN] vsync=" << (m_VSync ? 1 : 0) << " chosenPresentMode=" << static_cast<int>(presentMode)
               << " images=" << imageCount << " extent=" << m_SwapChainExtent.width << "x" << m_SwapChainExtent.height << "\n";
        }
    }
    sci.clipped = VK_TRUE;
    sci.oldSwapchain = VK_NULL_HANDLE;

    if (vkCreateSwapchainKHR(m_Device, &sci, nullptr, &m_SwapChain) != VK_SUCCESS) {
        return false;
    }

    vkGetSwapchainImagesKHR(m_Device, m_SwapChain, &imageCount, nullptr);
    m_SwapChainImages.resize(imageCount);
    vkGetSwapchainImagesKHR(m_Device, m_SwapChain, &imageCount, m_SwapChainImages.data());

    m_SwapChainImageViews.resize(imageCount);
    for (size_t i = 0; i < imageCount; ++i) {
        VkImageViewCreateInfo ivci{};
        ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        ivci.image = m_SwapChainImages[i];
        ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        ivci.format = m_SwapChainImageFormat;
        ivci.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
        ivci.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
        ivci.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
        ivci.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
        ivci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        ivci.subresourceRange.baseMipLevel = 0;
        ivci.subresourceRange.levelCount = 1;
        ivci.subresourceRange.baseArrayLayer = 0;
        ivci.subresourceRange.layerCount = 1;

        if (vkCreateImageView(m_Device, &ivci, nullptr, &m_SwapChainImageViews[i]) != VK_SUCCESS) {
            return false;
        }
    }

    return true;
}

bool VulkanDevice::CreateRenderPass() {
    VkAttachmentDescription colorAttachment{};
    colorAttachment.format = m_SwapChainImageFormat;
    colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAttachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference colorAttachmentRef{};
    colorAttachmentRef.attachment = 0;
    colorAttachmentRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkAttachmentDescription depthAttachment{};
    depthAttachment.format = m_DepthFormat;
    depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentReference depthAttachmentRef{};
    depthAttachmentRef.attachment = 1;
    depthAttachmentRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorAttachmentRef;
    subpass.pDepthStencilAttachment = &depthAttachmentRef;

    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependency.srcAccessMask = 0;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    std::array<VkAttachmentDescription, 2> attachments = {colorAttachment, depthAttachment};
    VkRenderPassCreateInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.attachmentCount = static_cast<uint32_t>(attachments.size());
    renderPassInfo.pAttachments = attachments.data();
    renderPassInfo.subpassCount = 1;
    renderPassInfo.pSubpasses = &subpass;
    renderPassInfo.dependencyCount = 1;
    renderPassInfo.pDependencies = &dependency;

    return vkCreateRenderPass(m_Device, &renderPassInfo, nullptr, &m_RenderPass) == VK_SUCCESS;
}

bool VulkanDevice::CreateDepthResources() {
    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = m_SwapChainExtent.width;
    imageInfo.extent.height = m_SwapChainExtent.height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = m_DepthFormat;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateImage(m_Device, &imageInfo, nullptr, &m_DepthImage) != VK_SUCCESS) {
        return false;
    }

    VkMemoryRequirements memReq;
    vkGetImageMemoryRequirements(m_Device, m_DepthImage, &memReq);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReq.size;
    allocInfo.memoryTypeIndex = FindMemoryType(m_PhysicalDevice, memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    if (vkAllocateMemory(m_Device, &allocInfo, nullptr, &m_DepthImageMemory) != VK_SUCCESS) {
        return false;
    }
    vkBindImageMemory(m_Device, m_DepthImage, m_DepthImageMemory, 0);

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = m_DepthImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = m_DepthFormat;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    return vkCreateImageView(m_Device, &viewInfo, nullptr, &m_DepthImageView) == VK_SUCCESS;
}

bool VulkanDevice::CreateFramebuffers() {
    m_SwapChainFramebuffers.resize(m_SwapChainImageViews.size());
    for (size_t i = 0; i < m_SwapChainImageViews.size(); ++i) {
        std::array<VkImageView, 2> attachments = {
            m_SwapChainImageViews[i],
            m_DepthImageView
        };

        VkFramebufferCreateInfo fbInfo{};
        fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass = m_RenderPass;
        fbInfo.attachmentCount = static_cast<uint32_t>(attachments.size());
        fbInfo.pAttachments = attachments.data();
        fbInfo.width = m_SwapChainExtent.width;
        fbInfo.height = m_SwapChainExtent.height;
        fbInfo.layers = 1;

        if (vkCreateFramebuffer(m_Device, &fbInfo, nullptr, &m_SwapChainFramebuffers[i]) != VK_SUCCESS) {
            return false;
        }
    }
    return true;
}

bool VulkanDevice::CreateCommandPoolAndBuffers() {
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = static_cast<uint32_t>(m_QueueIndices.GraphicsFamily);

    if (vkCreateCommandPool(m_Device, &poolInfo, nullptr, &m_CommandPool) != VK_SUCCESS) {
        return false;
    }

    m_CommandBuffers.resize(MAX_FRAMES_IN_FLIGHT);
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = m_CommandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = static_cast<uint32_t>(m_CommandBuffers.size());

    return vkAllocateCommandBuffers(m_Device, &allocInfo, m_CommandBuffers.data()) == VK_SUCCESS;
}

bool VulkanDevice::CreateSyncObjects() {
    m_ImageAvailableSemaphores.resize(MAX_FRAMES_IN_FLIGHT);
    m_RenderFinishedSemaphores.resize(MAX_FRAMES_IN_FLIGHT);
    m_InFlightFences.resize(MAX_FRAMES_IN_FLIGHT);

    VkSemaphoreCreateInfo semInfo{};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        if (vkCreateSemaphore(m_Device, &semInfo, nullptr, &m_ImageAvailableSemaphores[i]) != VK_SUCCESS ||
            vkCreateSemaphore(m_Device, &semInfo, nullptr, &m_RenderFinishedSemaphores[i]) != VK_SUCCESS ||
            vkCreateFence(m_Device, &fenceInfo, nullptr, &m_InFlightFences[i]) != VK_SUCCESS) {
            return false;
        }
    }
    return true;
}

bool VulkanDevice::InitImGuiBackend() {
    if (m_ImGuiBackendInitialized) return true;
    if (!m_Device || !m_RenderPass) return false;

    // Create ImGui Descriptor Pool
    VkDescriptorPoolSize poolSizes[] = {
        { VK_DESCRIPTOR_TYPE_SAMPLER, 1000 },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1000 },
        { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1000 },
        { VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1000 },
        { VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, 1000 }
    };

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets = 1000 * IM_ARRAYSIZE(poolSizes);
    poolInfo.poolSizeCount = static_cast<uint32_t>(IM_ARRAYSIZE(poolSizes));
    poolInfo.pPoolSizes = poolSizes;

    if (vkCreateDescriptorPool(m_Device, &poolInfo, nullptr, &m_ImGuiDescriptorPool) != VK_SUCCESS) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create ImGui descriptor pool." << std::endl;
        return false;
    }

    ImGui_ImplVulkan_LoadFunctions([](const char* function_name, void* user_data) -> PFN_vkVoidFunction {
        auto* dev = static_cast<VulkanDevice*>(user_data);
        PFN_vkVoidFunction fn = nullptr;
        if (dev && dev->GetVkDevice()) {
            fn = vkGetDeviceProcAddr(dev->GetVkDevice(), function_name);
        }
        if (!fn && dev && dev->GetVkInstance()) {
            fn = _vkGetInstanceProcAddr(dev->GetVkInstance(), function_name);
        }
        return fn;
    }, this);

    ImGui_ImplVulkan_InitInfo initInfo{};
    initInfo.Instance = m_Instance;
    initInfo.PhysicalDevice = m_PhysicalDevice;
    initInfo.Device = m_Device;
    initInfo.QueueFamily = static_cast<uint32_t>(m_QueueIndices.GraphicsFamily);
    initInfo.Queue = m_GraphicsQueue;
    initInfo.PipelineCache = VK_NULL_HANDLE;
    initInfo.DescriptorPool = m_ImGuiDescriptorPool;
    initInfo.RenderPass = m_RenderPass;
    initInfo.Subpass = 0;
    initInfo.MinImageCount = 2;
    initInfo.ImageCount = static_cast<uint32_t>(m_SwapChainImages.size());
    initInfo.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    initInfo.Allocator = nullptr;
    initInfo.CheckVkResultFn = [](VkResult err) {
        if (err == VK_SUCCESS) return;
        std::cerr << "[VULKAN RHI ERROR] ImGui Vulkan check_vk_result: " << err << std::endl;
    };

    if (!ImGui_ImplVulkan_Init(&initInfo)) {
        std::cerr << "[VULKAN RHI ERROR] Failed to initialize ImGui Vulkan backend!" << std::endl;
        return false;
    }

    // Upload fonts to GPU
    if (!ImGui_ImplVulkan_CreateFontsTexture()) {
        std::cerr << "[VULKAN RHI ERROR] Failed to create ImGui fonts texture!" << std::endl;
        return false;
    }

    m_ImGuiBackendInitialized = true;
    std::cout << "[VULKAN RHI] ImGui Vulkan backend initialized successfully." << std::endl;
    return true;
}

void VulkanDevice::BeginFrame() {
    if (!m_Initialized || m_FrameInProgress || m_SwapChain == VK_NULL_HANDLE) return;

    if (m_ResizePending) {
        m_ResizePending = false;
        if (m_PendingWidth > 0 && m_PendingHeight > 0) {
            m_Width = m_PendingWidth;
            m_Height = m_PendingHeight;
            m_PendingWidth = 0;
            m_PendingHeight = 0;
        }
        RecreateSwapChain();
        if (m_SwapChain == VK_NULL_HANDLE) return;
    }

    const auto t0 = std::chrono::steady_clock::now();
    vkWaitForFences(m_Device, 1, &m_InFlightFences[m_CurrentFrame], VK_TRUE, UINT64_MAX);
    const auto t1 = std::chrono::steady_clock::now();
    m_ProfWaitFenceMs = std::chrono::duration<float, std::milli>(t1 - t0).count();
    TickDeferredDeletes(false);

    const auto t2 = std::chrono::steady_clock::now();
    VkResult result = vkAcquireNextImageKHR(m_Device, m_SwapChain, UINT64_MAX,
                                            m_ImageAvailableSemaphores[m_CurrentFrame],
                                            VK_NULL_HANDLE, &m_CurrentImageIndex);
    const auto t3 = std::chrono::steady_clock::now();
    m_ProfAcquireMs = std::chrono::duration<float, std::milli>(t3 - t2).count();
    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        RecreateSwapChain();
        return;
    } else if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        return;
    }

    vkResetFences(m_Device, 1, &m_InFlightFences[m_CurrentFrame]);

    VkCommandBuffer cmd = m_CommandBuffers[m_CurrentFrame];
    vkResetCommandBuffer(cmd, 0);

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    vkBeginCommandBuffer(cmd, &beginInfo);

    m_FrameInProgress = true;
    m_MainRenderPassActive = false;
}

void VulkanDevice::BeginMainRenderPass() {
    if (!m_FrameInProgress || m_MainRenderPassActive) return;
    VkCommandBuffer cmd = m_CommandBuffers[m_CurrentFrame];

    VkRenderPassBeginInfo rpInfo{};
    rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rpInfo.renderPass = m_RenderPass;
    rpInfo.framebuffer = m_SwapChainFramebuffers[m_CurrentImageIndex];
    rpInfo.renderArea.offset = {0, 0};
    rpInfo.renderArea.extent = m_SwapChainExtent;

    std::array<VkClearValue, 2> clearValues{};
    Vec3 skyClear(0.18f, 0.44f, 0.78f);
    float tod = m_TimeOfDay;
    if (tod >= 8.5f && tod < 16.5f) {
        skyClear = Vec3(0.22f, 0.50f, 0.85f);
    } else if (tod >= 16.5f && tod < 19.5f) {
        float t = (tod - 16.5f) / 3.0f;
        skyClear = Vec3(0.22f, 0.50f, 0.85f) * (1.0f - t) + Vec3(0.85f, 0.40f, 0.20f) * t;
    } else if (tod >= 5.5f && tod < 8.5f) {
        float t = (tod - 5.5f) / 3.0f;
        skyClear = Vec3(0.06f, 0.08f, 0.16f) * (1.0f - t) + Vec3(0.78f, 0.45f, 0.28f) * t;
    } else {
        skyClear = Vec3(0.04f, 0.06f, 0.12f);
    }
    clearValues[0].color = {{skyClear.x, skyClear.y, skyClear.z, 1.0f}};
    clearValues[1].depthStencil = {1.0f, 0};
    rpInfo.clearValueCount = static_cast<uint32_t>(clearValues.size());
    rpInfo.pClearValues = clearValues.data();

    vkCmdBeginRenderPass(cmd, &rpInfo, VK_SUBPASS_CONTENTS_INLINE);
    m_MainRenderPassActive = true;
}

void VulkanDevice::SetViewport(float x, float y, float w, float h) {
    m_VpX = x;
    m_VpY = y;
    m_VpW = w > 0 ? w : static_cast<float>(m_SwapChainExtent.width);
    m_VpH = h > 0 ? h : static_cast<float>(m_SwapChainExtent.height);
}

void VulkanDevice::RenderUI() {
    if (!m_FrameInProgress) return;
    if (!m_MainRenderPassActive) {
        BeginMainRenderPass();
    }
    if (m_ImGuiBackendInitialized && ImGui::GetCurrentContext()) {
        ImDrawData* drawData = ImGui::GetDrawData();
        if (drawData && drawData->CmdListsCount > 0 && drawData->TotalVtxCount > 0) {
            ImGui_ImplVulkan_RenderDrawData(drawData, m_CommandBuffers[m_CurrentFrame]);
        }
    }
}

void VulkanDevice::EndFrame() {
    if (!m_FrameInProgress) return;

    if (!m_MainRenderPassActive) {
        BeginMainRenderPass();
    }

    VkCommandBuffer cmd = m_CommandBuffers[m_CurrentFrame];
    vkCmdEndRenderPass(cmd);
    m_MainRenderPassActive = false;

    const bool doInlineCapture = m_CaptureRequested && m_SwapChainSupportsTransferSrc &&
                                 m_CurrentImageIndex < m_SwapChainImages.size() &&
                                 m_SwapChainExtent.width > 0 && m_SwapChainExtent.height > 0 &&
                                 EnsureCaptureStagingBuffer(static_cast<VkDeviceSize>(m_SwapChainExtent.width) *
                                                            static_cast<VkDeviceSize>(m_SwapChainExtent.height) * 4u);
    if (doInlineCapture) {
        VkImage swapImg = m_SwapChainImages[m_CurrentImageIndex];
        VkImageMemoryBarrier toSrc{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        toSrc.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toSrc.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        toSrc.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toSrc.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toSrc.image = swapImg;
        toSrc.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        toSrc.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        toSrc.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &toSrc);

        VkBufferImageCopy copyRegion{};
        copyRegion.bufferOffset = 0;
        copyRegion.bufferRowLength = 0;
        copyRegion.bufferImageHeight = 0;
        copyRegion.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        copyRegion.imageOffset = { 0, 0, 0 };
        copyRegion.imageExtent = { m_SwapChainExtent.width, m_SwapChainExtent.height, 1 };
        vkCmdCopyImageToBuffer(cmd, swapImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               m_CaptureStagingBuffer, 1, &copyRegion);

        VkImageMemoryBarrier toPresent{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        toPresent.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        toPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toPresent.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toPresent.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toPresent.image = swapImg;
        toPresent.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        toPresent.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        toPresent.dstAccessMask = 0;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &toPresent);
    }

    vkEndCommandBuffer(cmd);

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;

    VkSemaphore waitSemaphores[] = {m_ImageAvailableSemaphores[m_CurrentFrame]};
    VkPipelineStageFlags waitStages[] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = waitSemaphores;
    submitInfo.pWaitDstStageMask = waitStages;

    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;

    VkSemaphore signalSemaphores[] = {m_RenderFinishedSemaphores[m_CurrentFrame]};
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = signalSemaphores;

    const size_t submittedFrame = m_CurrentFrame;
    vkQueueSubmit(m_GraphicsQueue, 1, &submitInfo, m_InFlightFences[submittedFrame]);

    VkPresentInfoKHR presentInfo{};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = signalSemaphores;

    VkSwapchainKHR swapChains[] = {m_SwapChain};
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = swapChains;
    presentInfo.pImageIndices = &m_CurrentImageIndex;

    const auto tPres0 = std::chrono::steady_clock::now();
    VkResult result = vkQueuePresentKHR(m_PresentQueue, &presentInfo);
    const auto tPres1 = std::chrono::steady_clock::now();
    m_ProfPresentMs = std::chrono::duration<float, std::milli>(tPres1 - tPres0).count();
    ++m_ProfFrameCounter;
    static const char* s_ProfPath = std::getenv("HELA_PROFILE_VK");
    if (s_ProfPath && *s_ProfPath && (m_ProfFrameCounter % 30u) == 0u) {
        std::ofstream pf(s_ProfPath, std::ios::app);
        if (pf.is_open()) {
            pf << "[FRAME " << m_ProfFrameCounter << "] pm=" << m_ActivePresentMode
               << " vsync=" << (m_VSync ? 1 : 0)
               << " hdr=" << m_HdrRenderWidth << "x" << m_HdrRenderHeight
               << " vp=" << static_cast<int>(m_VpW) << "x" << static_cast<int>(m_VpH)
               << " waitFence=" << m_ProfWaitFenceMs << "ms"
               << " acquire=" << m_ProfAcquireMs << "ms"
               << " cpuRec=" << m_ProfRenderCpuMs << "ms"
               << " present=" << m_ProfPresentMs << "ms"
               << " static=" << m_ProfTotalStatic
               << " vis=" << m_ProfVisibleMain
               << " meshlets=" << m_ProfMeshletClusters
               << " shadowDraws=" << m_ProfShadowDraws << "\n";
        }
    }
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
        m_ResizePending = true;
    }

    m_LastPresentedImageIndex = m_CurrentImageIndex;
    if (doInlineCapture) {
        vkWaitForFences(m_Device, 1, &m_InFlightFences[submittedFrame], VK_TRUE, UINT64_MAX);
        void* mapped = nullptr;
        const VkDeviceSize byteSize = static_cast<VkDeviceSize>(m_SwapChainExtent.width) *
                                      static_cast<VkDeviceSize>(m_SwapChainExtent.height) * 4u;
        if (vkMapMemory(m_Device, m_CaptureStagingMemory, 0, byteSize, 0, &mapped) == VK_SUCCESS && mapped) {
            ConvertSwapchainPixelsToRGBA(static_cast<const uint8_t*>(mapped),
                                         m_SwapChainExtent.width, m_SwapChainExtent.height,
                                         m_LastCaptureRGBA);
            m_LastCaptureW = m_SwapChainExtent.width;
            m_LastCaptureH = m_SwapChainExtent.height;
            vkUnmapMemory(m_Device, m_CaptureStagingMemory);
        }
        m_CaptureRequested = false;
    }

    m_CurrentFrame = (m_CurrentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
    m_FrameInProgress = false;

    if (m_ResizePending) {
        m_ResizePending = false;
        if (m_PendingWidth > 0 && m_PendingHeight > 0) {
            m_Width = m_PendingWidth;
            m_Height = m_PendingHeight;
            m_PendingWidth = 0;
            m_PendingHeight = 0;
        }
        RecreateSwapChain();
    }
}

void VulkanDevice::SetVSync(bool enabled) {
    if (m_VSync != enabled) {
        m_VSync = enabled;
        if (m_FrameInProgress) {
            m_ResizePending = true;
        } else {
            RecreateSwapChain();
        }
    }
}

void VulkanDevice::Resize(uint32_t width, uint32_t height) {
    if (width == 0 || height == 0) return;
    if (m_Width == width && m_Height == height && !m_ResizePending) return;

    if (m_FrameInProgress) {
        m_PendingWidth = width;
        m_PendingHeight = height;
        m_ResizePending = true;
        return;
    }

    m_Width = width;
    m_Height = height;
    m_ResizePending = false;
    RecreateSwapChain();
}

void VulkanDevice::RecreateSwapChain() {
    if (!m_Device || !m_Surface) return;

    VkSurfaceCapabilitiesKHR capabilities{};
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_PhysicalDevice, m_Surface, &capabilities) != VK_SUCCESS) {
        return;
    }

    if (capabilities.currentExtent.width == 0 || capabilities.currentExtent.height == 0) {
        return; // Window is minimized
    }

    vkDeviceWaitIdle(m_Device);
    TickDeferredDeletes(true);

    CleanupSwapChain();

    CreateSwapChain(m_Width, m_Height);
    CreateDepthResources();
    CreateFramebuffers();
    if (m_PipelinesInitialized) {
        CreatePostProcessResources();
    }

    if (m_ImGuiBackendInitialized && !m_SwapChainImages.empty()) {
        ImGui_ImplVulkan_SetMinImageCount(static_cast<uint32_t>(m_SwapChainImages.size()));
    }
}

void VulkanDevice::CleanupSwapChain() {
    DestroyCaptureStagingBuffer();
    m_LastPresentedImageIndex = UINT32_MAX;
    m_LastCaptureRGBA.clear();
    m_LastCaptureW = 0;
    m_LastCaptureH = 0;
    DestroyPostProcessResources();
    if (m_DepthImageView) {
        vkDestroyImageView(m_Device, m_DepthImageView, nullptr);
        m_DepthImageView = VK_NULL_HANDLE;
    }
    if (m_DepthImage) {
        vkDestroyImage(m_Device, m_DepthImage, nullptr);
        m_DepthImage = VK_NULL_HANDLE;
    }
    if (m_DepthImageMemory) {
        vkFreeMemory(m_Device, m_DepthImageMemory, nullptr);
        m_DepthImageMemory = VK_NULL_HANDLE;
    }

    for (auto fb : m_SwapChainFramebuffers) {
        vkDestroyFramebuffer(m_Device, fb, nullptr);
    }
    m_SwapChainFramebuffers.clear();

    for (auto iv : m_SwapChainImageViews) {
        vkDestroyImageView(m_Device, iv, nullptr);
    }
    m_SwapChainImageViews.clear();

    if (m_SwapChain) {
        vkDestroySwapchainKHR(m_Device, m_SwapChain, nullptr);
        m_SwapChain = VK_NULL_HANDLE;
    }
}

void VulkanDevice::Shutdown() {
    if (m_Device) {
        vkDeviceWaitIdle(m_Device);
    TickDeferredDeletes(true);
    }

    DestroyGraphicsResources();
    TickDeferredDeletes(true);
    m_RenderScratch.reset();
    m_DescriptorViewMap.clear();

    // 1. Release UI texture descriptor sets and views while descriptor pool and ImGui context are still active
    for (auto& tex : m_UITextures) {
        if (tex.descriptorSet) {
            if (ImGui::GetCurrentContext() != nullptr && m_ImGuiBackendInitialized) {
                ImGui_ImplVulkan_RemoveTexture(tex.descriptorSet);
            }
            tex.descriptorSet = VK_NULL_HANDLE;
        }
        if (tex.view) {
            vkDestroyImageView(m_Device, tex.view, nullptr);
            tex.view = VK_NULL_HANDLE;
        }
        if (tex.image) {
            vkDestroyImage(m_Device, tex.image, nullptr);
            tex.image = VK_NULL_HANDLE;
        }
        if (tex.memory) {
            vkFreeMemory(m_Device, tex.memory, nullptr);
            tex.memory = VK_NULL_HANDLE;
        }
    }
    m_UITextures.clear();

    // 2. Shut down ImGui Vulkan backend if active and context is alive
    if (m_ImGuiBackendInitialized) {
        if (ImGui::GetCurrentContext() != nullptr && ImGui::GetIO().BackendRendererUserData != nullptr) {
            ImGui_ImplVulkan_Shutdown();
        }
        m_ImGuiBackendInitialized = false;
    }

    if (m_ImGuiDescriptorPool) {
        vkDestroyDescriptorPool(m_Device, m_ImGuiDescriptorPool, nullptr);
        m_ImGuiDescriptorPool = VK_NULL_HANDLE;
    }

    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
        if (i < m_ImageAvailableSemaphores.size() && m_ImageAvailableSemaphores[i]) {
            vkDestroySemaphore(m_Device, m_ImageAvailableSemaphores[i], nullptr);
        }
        if (i < m_RenderFinishedSemaphores.size() && m_RenderFinishedSemaphores[i]) {
            vkDestroySemaphore(m_Device, m_RenderFinishedSemaphores[i], nullptr);
        }
        if (i < m_InFlightFences.size() && m_InFlightFences[i]) {
            vkDestroyFence(m_Device, m_InFlightFences[i], nullptr);
        }
    }
    m_ImageAvailableSemaphores.clear();
    m_RenderFinishedSemaphores.clear();
    m_InFlightFences.clear();

    if (m_DefaultUISampler) {
        vkDestroySampler(m_Device, m_DefaultUISampler, nullptr);
        m_DefaultUISampler = VK_NULL_HANDLE;
    }

    if (m_CommandPool) {
        vkDestroyCommandPool(m_Device, m_CommandPool, nullptr);
        m_CommandPool = VK_NULL_HANDLE;
    }

    CleanupSwapChain();

    if (m_RenderPass) {
        vkDestroyRenderPass(m_Device, m_RenderPass, nullptr);
        m_RenderPass = VK_NULL_HANDLE;
    }

    if (m_VmaAllocator) {
        DestroyVulkanVmaAllocator(m_VmaAllocator);
        m_VmaAllocator = nullptr;
    }

    if (m_Device) {
        vkDestroyDevice(m_Device, nullptr);
        m_Device = VK_NULL_HANDLE;
    }

    if (m_Surface) {
        vkDestroySurfaceKHR(m_Instance, m_Surface, nullptr);
        m_Surface = VK_NULL_HANDLE;
    }

    if (m_Instance) {
        vkDestroyInstance(m_Instance, nullptr);
        m_Instance = VK_NULL_HANDLE;
    }

    m_Initialized = false;
    std::cout << "[VULKAN RHI] Vulkan Device shutdown complete." << std::endl;
}

uintptr_t VulkanDevice::CreateUITexture(int width, int height, const uint8_t* rgbaPixels, bool sRGB) {
    if (!m_Device || !m_GraphicsQueue || !m_CommandPool || !rgbaPixels || width <= 0 || height <= 0 || !m_ImGuiBackendInitialized) {
        return 0;
    }

    if (m_DefaultUISampler == VK_NULL_HANDLE) {
        VkSamplerCreateInfo samplerInfo{};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = VK_FILTER_LINEAR;
        samplerInfo.minFilter = VK_FILTER_LINEAR;
        samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.anisotropyEnable = m_SamplerAnisotropySupported ? VK_TRUE : VK_FALSE;
        samplerInfo.maxAnisotropy = m_MaxAnisotropy;
        samplerInfo.minLod = 0.0f;
        samplerInfo.maxLod = 12.0f;
        if (vkCreateSampler(m_Device, &samplerInfo, nullptr, &m_DefaultUISampler) != VK_SUCCESS) {
            return 0;
        }
    }

    VkDeviceSize imageSize = static_cast<VkDeviceSize>(width) * height * 4;
    VkBuffer stagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory stagingBufferMemory = VK_NULL_HANDLE;

    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = imageSize;
    bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(m_Device, &bufferInfo, nullptr, &stagingBuffer) != VK_SUCCESS) {
        return 0;
    }

    VkMemoryRequirements memReq;
    vkGetBufferMemoryRequirements(m_Device, stagingBuffer, &memReq);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReq.size;
    allocInfo.memoryTypeIndex = FindMemoryType(m_PhysicalDevice, memReq.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (vkAllocateMemory(m_Device, &allocInfo, nullptr, &stagingBufferMemory) != VK_SUCCESS) {
        vkDestroyBuffer(m_Device, stagingBuffer, nullptr);
        return 0;
    }
    vkBindBufferMemory(m_Device, stagingBuffer, stagingBufferMemory, 0);

    void* data = nullptr;
    if (vkMapMemory(m_Device, stagingBufferMemory, 0, imageSize, 0, &data) == VK_SUCCESS) {
        memcpy(data, rgbaPixels, static_cast<size_t>(imageSize));
        vkUnmapMemory(m_Device, stagingBufferMemory);
    } else {
        vkFreeMemory(m_Device, stagingBufferMemory, nullptr);
        vkDestroyBuffer(m_Device, stagingBuffer, nullptr);
        return 0;
    }

    VkFormat format = sRGB ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
    VkFormatProperties formatProps{};
    vkGetPhysicalDeviceFormatProperties(m_PhysicalDevice, format, &formatProps);
    const VkFormatFeatureFlags requiredMipFeatures =
        VK_FORMAT_FEATURE_BLIT_SRC_BIT |
        VK_FORMAT_FEATURE_BLIT_DST_BIT |
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    const bool supportsHardwareMips =
        ((formatProps.optimalTilingFeatures & requiredMipFeatures) == requiredMipFeatures) &&
        (width > 1 || height > 1);
    const uint32_t mipLevels = supportsHardwareMips
        ? (static_cast<uint32_t>(std::floor(std::log2(static_cast<double>((std::max)(width, height))))) + 1u)
        : 1u;

    VkImage textureImage = VK_NULL_HANDLE;
    VkDeviceMemory textureImageMemory = VK_NULL_HANDLE;

    VkImageCreateInfo imgInfo{};
    imgInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imgInfo.imageType = VK_IMAGE_TYPE_2D;
    imgInfo.extent.width = static_cast<uint32_t>(width);
    imgInfo.extent.height = static_cast<uint32_t>(height);
    imgInfo.extent.depth = 1;
    imgInfo.mipLevels = mipLevels;
    imgInfo.arrayLayers = 1;
    imgInfo.format = format;
    imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imgInfo.usage = (mipLevels > 1 ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0u) |
                    VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                    VK_IMAGE_USAGE_SAMPLED_BIT;
    imgInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;

    if (vkCreateImage(m_Device, &imgInfo, nullptr, &textureImage) != VK_SUCCESS) {
        vkFreeMemory(m_Device, stagingBufferMemory, nullptr);
        vkDestroyBuffer(m_Device, stagingBuffer, nullptr);
        return 0;
    }

    vkGetImageMemoryRequirements(m_Device, textureImage, &memReq);
    allocInfo.allocationSize = memReq.size;
    allocInfo.memoryTypeIndex = FindMemoryType(m_PhysicalDevice, memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(m_Device, &allocInfo, nullptr, &textureImageMemory) != VK_SUCCESS) {
        vkDestroyImage(m_Device, textureImage, nullptr);
        vkFreeMemory(m_Device, stagingBufferMemory, nullptr);
        vkDestroyBuffer(m_Device, stagingBuffer, nullptr);
        return 0;
    }
    vkBindImageMemory(m_Device, textureImage, textureImageMemory, 0);

    VkCommandBufferAllocateInfo cmdAllocInfo{};
    cmdAllocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmdAllocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmdAllocInfo.commandPool = m_CommandPool;
    cmdAllocInfo.commandBufferCount = 1;

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (vkAllocateCommandBuffers(m_Device, &cmdAllocInfo, &cmd) != VK_SUCCESS) {
        vkDestroyImage(m_Device, textureImage, nullptr);
        vkFreeMemory(m_Device, textureImageMemory, nullptr);
        vkFreeMemory(m_Device, stagingBufferMemory, nullptr);
        vkDestroyBuffer(m_Device, stagingBuffer, nullptr);
        return 0;
    }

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
    barrier.image = textureImage;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = mipLevels;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);

    VkBufferImageCopy region{};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;
    region.bufferImageHeight = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {0, 0, 0};
    region.imageExtent = { static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1 };

    vkCmdCopyBufferToImage(cmd, stagingBuffer, textureImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    barrier.subresourceRange.levelCount = 1;
    if (mipLevels > 1) {
        int32_t mipW = width;
        int32_t mipH = height;
        for (uint32_t i = 1; i < mipLevels; ++i) {
            barrier.subresourceRange.baseMipLevel = i - 1;
            barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 0, 0, nullptr, 0, nullptr, 1, &barrier);

            const int32_t nextW = mipW > 1 ? mipW / 2 : 1;
            const int32_t nextH = mipH > 1 ? mipH / 2 : 1;

            VkImageBlit blit{};
            blit.srcOffsets[0] = {0, 0, 0};
            blit.srcOffsets[1] = {mipW, mipH, 1};
            blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            blit.srcSubresource.mipLevel = i - 1;
            blit.srcSubresource.baseArrayLayer = 0;
            blit.srcSubresource.layerCount = 1;
            blit.dstOffsets[0] = {0, 0, 0};
            blit.dstOffsets[1] = {nextW, nextH, 1};
            blit.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            blit.dstSubresource.mipLevel = i;
            blit.dstSubresource.baseArrayLayer = 0;
            blit.dstSubresource.layerCount = 1;

            vkCmdBlitImage(cmd,
                           textureImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           textureImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           1, &blit, VK_FILTER_LINEAR);

            barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                 0, 0, nullptr, 0, nullptr, 1, &barrier);

            mipW = nextW;
            mipH = nextH;
        }

        barrier.subresourceRange.baseMipLevel = mipLevels - 1;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
    } else {
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
    }

    vkEndCommandBuffer(cmd);

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;

    vkQueueSubmit(m_GraphicsQueue, 1, &submitInfo, VK_NULL_HANDLE);
    vkQueueWaitIdle(m_GraphicsQueue);

    vkFreeCommandBuffers(m_Device, m_CommandPool, 1, &cmd);
    vkDestroyBuffer(m_Device, stagingBuffer, nullptr);
    vkFreeMemory(m_Device, stagingBufferMemory, nullptr);

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = textureImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = mipLevels;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    VkImageView textureView = VK_NULL_HANDLE;
    if (vkCreateImageView(m_Device, &viewInfo, nullptr, &textureView) != VK_SUCCESS) {
        vkDestroyImage(m_Device, textureImage, nullptr);
        vkFreeMemory(m_Device, textureImageMemory, nullptr);
        return 0;
    }

    VkDescriptorSet descSet = ImGui_ImplVulkan_AddTexture(m_DefaultUISampler, textureView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if (!descSet) {
        vkDestroyImageView(m_Device, textureView, nullptr);
        vkDestroyImage(m_Device, textureImage, nullptr);
        vkFreeMemory(m_Device, textureImageMemory, nullptr);
        return 0;
    }

    VulkanUITexture item{};
    item.image = textureImage;
    item.memory = textureImageMemory;
    item.view = textureView;
    item.sampler = m_DefaultUISampler;
    item.descriptorSet = descSet;
    m_UITextures.push_back(item);
    m_DescriptorViewMap[reinterpret_cast<uintptr_t>(descSet)] = textureView;
    RegisterBindlessTexture(textureView);

    return reinterpret_cast<uintptr_t>(descSet);
}

uintptr_t VulkanDevice::CreateCompressedTexture(RHICompressedFormat fmt, const RHICompressedMip* mips, uint32_t mipCount) {
    if (!m_Device || !m_GraphicsQueue || !m_CommandPool || !mips || mipCount == 0) {
        return 0;
    }
    if (mips[0].Width == 0 || mips[0].Height == 0 || !mips[0].Data || mips[0].SizeBytes == 0) {
        return 0;
    }

    VkFormat vkFmt = VK_FORMAT_UNDEFINED;
    switch (fmt) {
        case RHICompressedFormat::BC7_SRGB:  vkFmt = VK_FORMAT_BC7_SRGB_BLOCK; break;
        case RHICompressedFormat::BC7_UNORM: vkFmt = VK_FORMAT_BC7_UNORM_BLOCK; break;
        case RHICompressedFormat::BC4_UNORM: vkFmt = VK_FORMAT_BC4_UNORM_BLOCK; break;
        default: return 0;
    }

    VkFormatProperties fmtProps{};
    vkGetPhysicalDeviceFormatProperties(m_PhysicalDevice, vkFmt, &fmtProps);
    if ((fmtProps.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) == 0) {
        return 0;
    }

    if (m_DefaultUISampler == VK_NULL_HANDLE) {
        VkSamplerCreateInfo samplerInfo{};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = VK_FILTER_LINEAR;
        samplerInfo.minFilter = VK_FILTER_LINEAR;
        samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.anisotropyEnable = m_SamplerAnisotropySupported ? VK_TRUE : VK_FALSE;
        samplerInfo.maxAnisotropy = m_MaxAnisotropy;
        samplerInfo.minLod = 0.0f;
        samplerInfo.maxLod = 12.0f;
        if (vkCreateSampler(m_Device, &samplerInfo, nullptr, &m_DefaultUISampler) != VK_SUCCESS) {
            return 0;
        }
    }

    VkDeviceSize totalStagingBytes = 0;
    std::vector<VkDeviceSize> mipOffsets(mipCount, 0);
    for (uint32_t i = 0; i < mipCount; ++i) {
        if (!mips[i].Data || mips[i].SizeBytes == 0) return 0;
        totalStagingBytes = (totalStagingBytes + 15ull) & ~15ull; // 16-byte BC block alignment
        mipOffsets[i] = totalStagingBytes;
        totalStagingBytes += mips[i].SizeBytes;
    }

    VkBuffer stagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
    VkBufferCreateInfo bufInfo{};
    bufInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufInfo.size = totalStagingBytes;
    bufInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bufInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(m_Device, &bufInfo, nullptr, &stagingBuffer) != VK_SUCCESS) {
        return 0;
    }

    VkMemoryRequirements memReq{};
    vkGetBufferMemoryRequirements(m_Device, stagingBuffer, &memReq);
    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReq.size;
    allocInfo.memoryTypeIndex = FindMemoryType(
        m_PhysicalDevice, memReq.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (vkAllocateMemory(m_Device, &allocInfo, nullptr, &stagingMemory) != VK_SUCCESS) {
        vkDestroyBuffer(m_Device, stagingBuffer, nullptr);
        return 0;
    }
    vkBindBufferMemory(m_Device, stagingBuffer, stagingMemory, 0);

    void* mapped = nullptr;
    if (vkMapMemory(m_Device, stagingMemory, 0, totalStagingBytes, 0, &mapped) != VK_SUCCESS) {
        vkFreeMemory(m_Device, stagingMemory, nullptr);
        vkDestroyBuffer(m_Device, stagingBuffer, nullptr);
        return 0;
    }
    for (uint32_t i = 0; i < mipCount; ++i) {
        std::memcpy(static_cast<uint8_t*>(mapped) + mipOffsets[i], mips[i].Data, mips[i].SizeBytes);
    }
    vkUnmapMemory(m_Device, stagingMemory);

    VkImage textureImage = VK_NULL_HANDLE;
    VkDeviceMemory textureImageMemory = VK_NULL_HANDLE;
    VkImageCreateInfo imgInfo{};
    imgInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imgInfo.imageType = VK_IMAGE_TYPE_2D;
    imgInfo.extent = { mips[0].Width, mips[0].Height, 1u };
    imgInfo.mipLevels = mipCount;
    imgInfo.arrayLayers = 1;
    imgInfo.format = vkFmt;
    imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imgInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imgInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;

    if (vkCreateImage(m_Device, &imgInfo, nullptr, &textureImage) != VK_SUCCESS) {
        vkFreeMemory(m_Device, stagingMemory, nullptr);
        vkDestroyBuffer(m_Device, stagingBuffer, nullptr);
        return 0;
    }

    vkGetImageMemoryRequirements(m_Device, textureImage, &memReq);
    allocInfo.allocationSize = memReq.size;
    allocInfo.memoryTypeIndex = FindMemoryType(m_PhysicalDevice, memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(m_Device, &allocInfo, nullptr, &textureImageMemory) != VK_SUCCESS) {
        vkDestroyImage(m_Device, textureImage, nullptr);
        vkFreeMemory(m_Device, stagingMemory, nullptr);
        vkDestroyBuffer(m_Device, stagingBuffer, nullptr);
        return 0;
    }
    vkBindImageMemory(m_Device, textureImage, textureImageMemory, 0);

    VkCommandBufferAllocateInfo cmdAllocInfo{};
    cmdAllocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmdAllocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmdAllocInfo.commandPool = m_CommandPool;
    cmdAllocInfo.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (vkAllocateCommandBuffers(m_Device, &cmdAllocInfo, &cmd) != VK_SUCCESS) {
        vkDestroyImage(m_Device, textureImage, nullptr);
        vkFreeMemory(m_Device, textureImageMemory, nullptr);
        vkFreeMemory(m_Device, stagingMemory, nullptr);
        vkDestroyBuffer(m_Device, stagingBuffer, nullptr);
        return 0;
    }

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
    barrier.image = textureImage;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = mipCount;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);

    std::vector<VkBufferImageCopy> regions(mipCount);
    for (uint32_t i = 0; i < mipCount; ++i) {
        regions[i].bufferOffset = mipOffsets[i];
        regions[i].bufferRowLength = 0;
        regions[i].bufferImageHeight = 0;
        regions[i].imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        regions[i].imageSubresource.mipLevel = i;
        regions[i].imageSubresource.baseArrayLayer = 0;
        regions[i].imageSubresource.layerCount = 1;
        regions[i].imageOffset = {0, 0, 0};
        regions[i].imageExtent = { std::max(1u, mips[i].Width), std::max(1u, mips[i].Height), 1u };
    }
    vkCmdCopyBufferToImage(cmd, stagingBuffer, textureImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, mipCount, regions.data());

    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);

    vkEndCommandBuffer(cmd);
    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;
    vkQueueSubmit(m_GraphicsQueue, 1, &submitInfo, VK_NULL_HANDLE);
    vkQueueWaitIdle(m_GraphicsQueue);

    vkFreeCommandBuffers(m_Device, m_CommandPool, 1, &cmd);
    vkDestroyBuffer(m_Device, stagingBuffer, nullptr);
    vkFreeMemory(m_Device, stagingMemory, nullptr);

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = textureImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = vkFmt;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = mipCount;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;
    VkImageView textureView = VK_NULL_HANDLE;
    if (vkCreateImageView(m_Device, &viewInfo, nullptr, &textureView) != VK_SUCCESS) {
        vkDestroyImage(m_Device, textureImage, nullptr);
        vkFreeMemory(m_Device, textureImageMemory, nullptr);
        return 0;
    }

    VkDescriptorSet descSet = m_ImGuiBackendInitialized
        ? ImGui_ImplVulkan_AddTexture(m_DefaultUISampler, textureView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        : VK_NULL_HANDLE;
    const uintptr_t handle = descSet
        ? reinterpret_cast<uintptr_t>(descSet)
        : reinterpret_cast<uintptr_t>(textureView);

    VulkanUITexture item{};
    item.image = textureImage;
    item.memory = textureImageMemory;
    item.view = textureView;
    item.sampler = m_DefaultUISampler;
    item.descriptorSet = descSet;
    m_UITextures.push_back(item);
    m_DescriptorViewMap[handle] = textureView;
    RegisterBindlessTexture(textureView);
    return handle;
}

void VulkanDevice::SpawnHitSparks(const Vec3& pos, const Vec3& normal, const Vec4& color, int count) {
    Vec3 n = normal.LengthSquared() > 0.001f ? normal.Normalized() : Vec3(0.0f, 1.0f, 0.0f);
    for (int i = 0; i < count; ++i) {
        float angle = static_cast<float>(i) * 2.39996f;
        float spread = 1.6f + static_cast<float>(i % 5) * 0.55f;
        Vec3 tang(std::cos(angle), 0.35f + static_cast<float>(i % 4) * 0.25f, std::sin(angle));
        VulkanHitSpark spark;
        spark.Position = pos;
        spark.Velocity = (n * 2.4f + tang * spread);
        spark.Color = color;
        spark.MaxLife = 0.28f + static_cast<float>(i % 3) * 0.09f;
        spark.Life = spark.MaxLife;
        spark.Size = 0.12f + static_cast<float>(i % 3) * 0.04f;
        m_Sparks.push_back(spark);
    }
}

void VulkanDevice::DestroyCaptureStagingBuffer() {
    if (!m_Device) return;
    if (m_CaptureStagingBuffer) {
        vkDestroyBuffer(m_Device, m_CaptureStagingBuffer, nullptr);
        m_CaptureStagingBuffer = VK_NULL_HANDLE;
    }
    if (m_CaptureStagingMemory) {
        vkFreeMemory(m_Device, m_CaptureStagingMemory, nullptr);
        m_CaptureStagingMemory = VK_NULL_HANDLE;
    }
    m_CaptureStagingCapacity = 0;
}

bool VulkanDevice::EnsureCaptureStagingBuffer(VkDeviceSize requiredBytes) {
    if (!m_Device || requiredBytes == 0) return false;
    if (m_CaptureStagingBuffer != VK_NULL_HANDLE && m_CaptureStagingCapacity >= requiredBytes) {
        return true;
    }
    DestroyCaptureStagingBuffer();

    VkBufferCreateInfo bufInfo{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bufInfo.size = requiredBytes;
    bufInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bufInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(m_Device, &bufInfo, nullptr, &m_CaptureStagingBuffer) != VK_SUCCESS) {
        return false;
    }

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(m_Device, m_CaptureStagingBuffer, &req);
    VkMemoryAllocateInfo alloc{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = FindMemoryType(m_PhysicalDevice, req.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (vkAllocateMemory(m_Device, &alloc, nullptr, &m_CaptureStagingMemory) != VK_SUCCESS) {
        DestroyCaptureStagingBuffer();
        return false;
    }
    vkBindBufferMemory(m_Device, m_CaptureStagingBuffer, m_CaptureStagingMemory, 0);
    m_CaptureStagingCapacity = requiredBytes;
    return true;
}

void VulkanDevice::ConvertSwapchainPixelsToRGBA(const uint8_t* src, uint32_t w, uint32_t h,
                                                std::vector<uint8_t>& dst) const {
    const size_t pixelCount = static_cast<size_t>(w) * static_cast<size_t>(h);
    dst.resize(pixelCount * 4u);
    const bool isBGRA = (m_SwapChainImageFormat == VK_FORMAT_B8G8R8A8_UNORM ||
                         m_SwapChainImageFormat == VK_FORMAT_B8G8R8A8_SRGB);
    if (isBGRA) {
        for (size_t i = 0; i < pixelCount; ++i) {
            const size_t o = i * 4u;
            dst[o + 0] = src[o + 2];
            dst[o + 1] = src[o + 1];
            dst[o + 2] = src[o + 0];
            dst[o + 3] = 255u;
        }
    } else {
        std::memcpy(dst.data(), src, pixelCount * 4u);
        for (size_t i = 0; i < pixelCount; ++i) {
            dst[i * 4u + 3] = 255u;
        }
    }
}

bool VulkanDevice::CaptureViewportRGBA(int x, int y, int width, int height,
                                       std::vector<uint8_t>& outRGBA, bool flipY) {
    if (!m_Initialized || !m_Device) return false;

    // Fallback: if caller didn't pre-request readback before EndFrame(), copy the last presented swapchain image synchronously
    if ((m_LastCaptureRGBA.empty() || m_LastCaptureW == 0 || m_LastCaptureH == 0) &&
        !m_FrameInProgress && m_SwapChainSupportsTransferSrc &&
        m_LastPresentedImageIndex < m_SwapChainImages.size() &&
        m_SwapChainExtent.width > 0 && m_SwapChainExtent.height > 0) {
        const VkDeviceSize byteSize = static_cast<VkDeviceSize>(m_SwapChainExtent.width) *
                                      static_cast<VkDeviceSize>(m_SwapChainExtent.height) * 4u;
        if (EnsureCaptureStagingBuffer(byteSize)) {
            vkDeviceWaitIdle(m_Device);
            VkCommandBufferAllocateInfo allocInfo{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
            allocInfo.commandPool = m_CommandPool;
            allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            allocInfo.commandBufferCount = 1;
            VkCommandBuffer cmd = VK_NULL_HANDLE;
            if (vkAllocateCommandBuffers(m_Device, &allocInfo, &cmd) == VK_SUCCESS) {
                VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
                bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
                vkBeginCommandBuffer(cmd, &bi);

                VkImage swapImg = m_SwapChainImages[m_LastPresentedImageIndex];
                VkImageMemoryBarrier toSrc{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
                toSrc.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
                toSrc.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
                toSrc.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                toSrc.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                toSrc.image = swapImg;
                toSrc.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
                toSrc.srcAccessMask = 0;
                toSrc.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
                vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                     0, 0, nullptr, 0, nullptr, 1, &toSrc);

                VkBufferImageCopy copyRegion{};
                copyRegion.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
                copyRegion.imageExtent = { m_SwapChainExtent.width, m_SwapChainExtent.height, 1 };
                vkCmdCopyImageToBuffer(cmd, swapImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                       m_CaptureStagingBuffer, 1, &copyRegion);

                VkImageMemoryBarrier toPresent{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
                toPresent.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
                toPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
                toPresent.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                toPresent.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                toPresent.image = swapImg;
                toPresent.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
                toPresent.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
                toPresent.dstAccessMask = 0;
                vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                                     0, 0, nullptr, 0, nullptr, 1, &toPresent);

                vkEndCommandBuffer(cmd);
                VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
                si.commandBufferCount = 1;
                si.pCommandBuffers = &cmd;
                vkQueueSubmit(m_GraphicsQueue, 1, &si, VK_NULL_HANDLE);
                vkQueueWaitIdle(m_GraphicsQueue);
                vkFreeCommandBuffers(m_Device, m_CommandPool, 1, &cmd);

                void* mapped = nullptr;
                if (vkMapMemory(m_Device, m_CaptureStagingMemory, 0, byteSize, 0, &mapped) == VK_SUCCESS && mapped) {
                    ConvertSwapchainPixelsToRGBA(static_cast<const uint8_t*>(mapped),
                                                 m_SwapChainExtent.width, m_SwapChainExtent.height,
                                                 m_LastCaptureRGBA);
                    m_LastCaptureW = m_SwapChainExtent.width;
                    m_LastCaptureH = m_SwapChainExtent.height;
                    vkUnmapMemory(m_Device, m_CaptureStagingMemory);
                }
            }
        }
    }

    if (m_LastCaptureRGBA.empty() || m_LastCaptureW == 0 || m_LastCaptureH == 0) {
        return false;
    }

    const int fullW = static_cast<int>(m_LastCaptureW);
    const int fullH = static_cast<int>(m_LastCaptureH);
    const int rx = std::clamp(x, 0, fullW - 1);
    const int ry = std::clamp(y, 0, fullH - 1);
    const int rw = std::clamp((width > 0) ? width : (fullW - rx), 1, fullW - rx);
    const int rh = std::clamp((height > 0) ? height : (fullH - ry), 1, fullH - ry);

    outRGBA.resize(static_cast<size_t>(rw) * static_cast<size_t>(rh) * 4u);
    const size_t rowBytes = static_cast<size_t>(rw) * 4u;
    for (int row = 0; row < rh; ++row) {
        const int srcRow = ry + (flipY ? (rh - 1 - row) : row);
        const size_t srcOffset = (static_cast<size_t>(srcRow) * static_cast<size_t>(fullW) + static_cast<size_t>(rx)) * 4u;
        const size_t dstOffset = static_cast<size_t>(row) * rowBytes;
        std::memcpy(outRGBA.data() + dstOffset, m_LastCaptureRGBA.data() + srcOffset, rowBytes);
    }
    return true;
}

} // namespace Hela::RHI::Vulkan
