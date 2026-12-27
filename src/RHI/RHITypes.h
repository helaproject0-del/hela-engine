#pragma once

#include <cstdint>
#include <string>

namespace Hela::RHI {

enum class GraphicsAPI : uint8_t {
    OpenGL = 0,
    DirectX12 = 1,
    Vulkan = 2
};

[[nodiscard]] inline const char* GraphicsAPIToString(GraphicsAPI api) noexcept {
    switch (api) {
        case GraphicsAPI::DirectX12: return "DirectX 12";
        case GraphicsAPI::Vulkan:    return "Vulkan";
        case GraphicsAPI::OpenGL:    return "OpenGL";
        default:                     return "Unknown";
    }
}

enum class RHIFormat : uint8_t {
    Unknown = 0,
    R8_UNORM,
    R16_FLOAT,
    R32_FLOAT,
    RG8_UNORM,
    RG16_FLOAT,
    RGBA8_UNORM,
    RGBA8_SRGB,
    RGBA16_FLOAT,
    RGBA32_FLOAT,
    D24_UNORM_S8_UINT,
    D32_FLOAT
};

enum class RHIBufferUsage : uint8_t {
    Vertex = 1 << 0,
    Index = 1 << 1,
    Constant = 1 << 2,
    Storage = 1 << 3
};

enum class RHIResourceState : uint16_t {
    Common = 0,
    VertexBuffer = 1 << 0,
    IndexBuffer = 1 << 1,
    ConstantBuffer = 1 << 2,
    RenderTarget = 1 << 3,
    DepthWrite = 1 << 4,
    DepthRead = 1 << 5,
    ShaderResource = 1 << 6,
    CopyDest = 1 << 7,
    CopySource = 1 << 8,
    Present = 1 << 9
};

enum class RHIPrimitiveTopology : uint8_t {
    TriangleList = 0,
    TriangleStrip,
    LineList,
    PointList
};

enum class RHICullMode : uint8_t {
    None = 0,
    Front,
    Back
};

enum class RHIBlendMode : uint8_t {
    Opaque = 0,
    AlphaBlend,
    Additive
};

enum class RHIShaderStage : uint8_t {
    Vertex = 1 << 0,
    Pixel = 1 << 1,
    Compute = 1 << 2
};

struct RHIDeviceCaps {
    std::string DeviceName = "Unknown GPU";
    std::string VendorName = "Unknown";
    uint64_t DedicatedVideoMemory = 0; // Bytes
    uint64_t DedicatedSystemMemory = 0;
    uint64_t SharedSystemMemory = 0;
    bool SupportsRaytracing = false;
    bool SupportsMeshShaders = false;
    bool SupportsVariableRateShading = false;
    std::string FeatureLevelStr = "";
};

enum class RHICompressedFormat : uint8_t {
    None = 0,
    BC7_UNORM,
    BC7_SRGB,
    BC4_UNORM
};

struct RHICompressedMip {
    uint32_t Width = 0;
    uint32_t Height = 0;
    const uint8_t* Data = nullptr;
    size_t SizeBytes = 0;
};

} // namespace Hela::RHI
