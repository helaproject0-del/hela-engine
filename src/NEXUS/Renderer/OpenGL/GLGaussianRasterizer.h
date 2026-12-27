#pragma once

#include <vector>
#include <string>
#include <memory>
#include <chrono>
#include "../NexusRasterizerCommon.h"
#include "../RadixSort.h"
#include "../../Representations/Gaussian/GaussianData.h"
#include "../../Representations/Spatial/NexusSpatialHierarchy.h"

namespace Hela::NEXUS {

class GLGaussianRasterizer {
public:
    GLGaussianRasterizer();
    ~GLGaussianRasterizer();

    GLGaussianRasterizer(const GLGaussianRasterizer&) = delete;
    GLGaussianRasterizer& operator=(const GLGaussianRasterizer&) = delete;
    GLGaussianRasterizer(GLGaussianRasterizer&&) noexcept;
    GLGaussianRasterizer& operator=(GLGaussianRasterizer&&) noexcept;

    // Initializes OpenGL buffers, VAOs, and compiles shaders
    bool Initialize();

    // Releases all allocated OpenGL objects
    void Shutdown();

    [[nodiscard]] bool IsInitialized() const noexcept { return m_Initialized; }

    // Sets rendering primitive mode (InstancedQuad or PointSprite)
    void SetPrimitiveMode(RasterizerPrimitive mode) noexcept { m_PrimitiveMode = mode; }
    [[nodiscard]] RasterizerPrimitive GetPrimitiveMode() const noexcept { return m_PrimitiveMode; }

    // Sorter backend selection (StdSort, SingleThreadedRadix, ParallelRadix)
    void SetSorterBackend(SorterBackend backend) noexcept { m_SorterBackend = backend; }
    [[nodiscard]] SorterBackend GetSorterBackend() const noexcept { return m_SorterBackend; }

    // Radix sort worker thread configuration (0 = auto / all CPU threads)
    void SetRadixWorkerCount(size_t workers) { m_RadixWorkerCount = workers; }
    [[nodiscard]] size_t GetRadixWorkerCount() const noexcept { return m_RadixWorkerCount; }
    [[nodiscard]] NexusThreadPool* GetThreadPool() noexcept { return m_ThreadPool.get(); }

    // Active SH Degree configuration (0..3, defaults to 3 = evaluate up to model's maximum)
    void SetActiveSHDegree(uint8_t degree) noexcept { m_ActiveSHDegree = std::min(degree, uint8_t(3)); }
    [[nodiscard]] uint8_t GetActiveSHDegree() const noexcept { return m_ActiveSHDegree; }

    // Spatial Hierarchy integration (Phase 2C.2)
    void SetSpatialHierarchy(const NexusSpatialHierarchy* hierarchy) noexcept { m_SpatialHierarchy = hierarchy; }
    [[nodiscard]] const NexusSpatialHierarchy* GetSpatialHierarchy() const noexcept { return m_SpatialHierarchy; }

    // Evaluates camera visibility, projects covariances to screen space, sorts back-to-front,
    // and streams instance data to OpenGL GPU buffers.
    void UpdateAndSort(const GaussianModel& model,
                       const Mat4& worldTransform,
                       const RasterizerCamera& camera);

    // Backend-agnostic CPU stage: Morton BVH culling, multi-threaded EWA covariance projection,
    // SH Degree 0..3 radiance evaluation, and Parallel LSD Radix Sort into GetSortedInstances().
    // Does not require an active OpenGL context (used directly by Vulkan/D3D12 3DGS pipelines).
    void UpdateAndSortCPU(const GaussianModel& model,
                          const Mat4& worldTransform,
                          const RasterizerCamera& camera);

    // Draws all visible sorted Gaussians with strict OpenGL state preservation
    void Render(const RasterizerCamera& camera);

    [[nodiscard]] const RasterizerStats& GetStats() const noexcept { return m_Stats; }
    [[nodiscard]] size_t GetAllocatedCapacity() const noexcept { return m_AllocatedCapacity; }
    [[nodiscard]] const std::vector<RadixItem>& GetRadixItems() const noexcept { return m_RadixItems; }
    [[nodiscard]] const std::vector<uint32_t>& GetVisibleIndices() const noexcept { return m_VisibleIndices; }
    [[nodiscard]] const std::vector<GPUGaussianInstance>& GetUnsortedInstances() const noexcept { return m_UnsortedInstances; }
    [[nodiscard]] const std::vector<GPUGaussianInstance>& GetSortedInstances() const noexcept { return m_InstanceData; }

private:
    bool CompileShaders();
    void SetupBuffers();

private:
    bool m_Initialized = false;
    RasterizerPrimitive m_PrimitiveMode = RasterizerPrimitive::InstancedQuad;

    // Instanced Quad OpenGL objects
    uint32_t m_QuadVAO = 0;
    uint32_t m_QuadVBO = 0;
    uint32_t m_InstanceVBO = 0;
    uint32_t m_QuadProgram = 0;
    int32_t m_LocQuadViewportSize = -1;

    // Point Sprite OpenGL objects
    uint32_t m_PointVAO = 0;
    uint32_t m_PointProgram = 0;
    int32_t m_LocPointViewportSize = -1;

    // Buffer management and reuse
    size_t m_AllocatedCapacity = 0;
    std::vector<GPUGaussianInstance> m_InstanceData;

    // Sorting algorithm and scratch buffers
    SorterBackend m_SorterBackend = SorterBackend::ParallelRadix;
    uint8_t m_ActiveSHDegree = 3;
    size_t m_RadixWorkerCount = 0;
    std::unique_ptr<NexusThreadPool> m_ThreadPool;
    RadixSortScratch m_RadixScratch;
    std::vector<RadixItem> m_RadixItems;
    std::vector<GPUGaussianInstance> m_UnsortedInstances;
    std::vector<uint32_t> m_VisibleIndices;

    // Multi-threaded culling worker scratch buffers (Phase 2C.1 & 2C.2)
    struct CullingWorkerState {
        std::vector<GPUGaussianInstance> Instances;
        std::vector<uint32_t> VisibleIndices;
        std::vector<uint32_t> DepthKeys;
        size_t SplatsCulledLOD = 0;
    };
    std::vector<CullingWorkerState> m_CullingWorkers;
    std::vector<size_t> m_WorkerOffsets;

    // Spatial Hierarchy state (Phase 2C.2)
    const NexusSpatialHierarchy* m_SpatialHierarchy = nullptr;
    std::vector<uint32_t> m_ActiveClusters;

    // Asynchronous double-buffered GPU timer queries (GL_TIME_ELAPSED)
    uint32_t m_GpuTimerQueries[2] = { 0, 0 };
    uint32_t m_CurrentQueryIndex = 0;
    bool m_QueryInFlight = false;

    // Statistics and profiling
    RasterizerStats m_Stats;
};

} // namespace Hela::NEXUS
