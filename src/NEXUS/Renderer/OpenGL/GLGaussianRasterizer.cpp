#include "GLGaussianRasterizer.h"
#include "../../Representations/Gaussian/GaussianMath.h"
#include <glad/glad.h>
#include <cmath>
#include <algorithm>
#include <atomic>
#include <fstream>
#include <sstream>
#include <iostream>

#if defined(__clang__) || defined(__GNUC__)
#define HELA_PREFETCH_READ(ptr) __builtin_prefetch((ptr), 0, 1)
#else
#define HELA_PREFETCH_READ(ptr) ((void)0)
#endif

namespace Hela::NEXUS {

namespace {

// RAII State Guard to guarantee zero OpenGL state leakage into editor or other passes
struct GLStateGuard {
    GLboolean depthTest = GL_FALSE;
    GLboolean depthMask = GL_TRUE;
    GLboolean blend = GL_FALSE;
    GLint blendSrcRGB = GL_ONE;
    GLint blendDstRGB = GL_ZERO;
    GLint blendSrcAlpha = GL_ONE;
    GLint blendDstAlpha = GL_ZERO;
    GLint program = 0;
    GLint vao = 0;
    GLint arrayBuffer = 0;

    GLStateGuard() {
        depthTest = glIsEnabled(GL_DEPTH_TEST);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
        blend = glIsEnabled(GL_BLEND);
        glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrcRGB);
        glGetIntegerv(GL_BLEND_DST_RGB, &blendDstRGB);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrcAlpha);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDstAlpha);
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &arrayBuffer);
    }

    ~GLStateGuard() {
        if (depthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
        glDepthMask(depthMask);
        if (blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
        glBlendFuncSeparate(blendSrcRGB, blendDstRGB, blendSrcAlpha, blendDstAlpha);
        glUseProgram(static_cast<GLuint>(program));
        glBindVertexArray(static_cast<GLuint>(vao));
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(arrayBuffer));
    }
};

static const char* s_FallbackQuadVertexShader = R"(#version 330 core
layout (location = 0) in vec2 aQuadCorner;
layout (location = 1) in vec4 aScreenPosRadius;
layout (location = 2) in vec4 aConic;
layout (location = 3) in vec4 aColorAlpha;

uniform vec2 uViewportSize;

out vec2 vOffsetPixels;
out vec4 vConic;
out vec4 vColorAlpha;
out vec2 vQuadCoord;

void main() {
    float radius = aScreenPosRadius.w;
    vec2 screenCenter = aScreenPosRadius.xy;
    float depthNDC = aScreenPosRadius.z;

    vec2 offset = aQuadCorner * radius;
    vec2 pixelPos = screenCenter + offset;

    vec2 ndcPos;
    ndcPos.x = (pixelPos.x / uViewportSize.x) * 2.0 - 1.0;
    ndcPos.y = 1.0 - (pixelPos.y / uViewportSize.y) * 2.0;

    gl_Position = vec4(ndcPos, depthNDC, 1.0);

    vOffsetPixels = offset;
    vConic = aConic;
    vColorAlpha = aColorAlpha;
    vQuadCoord = aQuadCorner;
}
)";

static const char* s_FallbackQuadFragmentShader = R"(#version 330 core
in vec2 vOffsetPixels;
in vec4 vConic;
in vec4 vColorAlpha;
in vec2 vQuadCoord;

out vec4 FragColor;

void main() {
    float power = -0.5 * (vConic.x * vOffsetPixels.x * vOffsetPixels.x +
                          2.0 * vConic.y * vOffsetPixels.x * vOffsetPixels.y +
                          vConic.z * vOffsetPixels.y * vOffsetPixels.y);

    if (power > 0.0 || power < -4.5) {
        discard;
    }

    float gaussianWeight = exp(power);
    float alpha = vColorAlpha.a * gaussianWeight;

    // Smooth boundary taper when Gaussian radius is clamped to prevent visible box clipping
    float clampFactor = vConic.w;
    if (clampFactor > 0.0 && clampFactor < 0.999) {
        float boxDist = max(abs(vQuadCoord.x), abs(vQuadCoord.y));
        if (boxDist > 0.7) {
            float edgeFade = 1.0 - smoothstep(0.7, 1.0, boxDist);
            alpha *= edgeFade;
        }
    }

    if (alpha < 0.01) {
        discard;
    }

    FragColor = vec4(vColorAlpha.rgb, alpha);
}
)";

static const char* s_PointVertexShader = R"(#version 330 core
layout (location = 0) in vec4 aScreenPosRadius;
layout (location = 1) in vec4 aConic;
layout (location = 2) in vec4 aColorAlpha;

uniform vec2 uViewportSize;

out vec4 vConic;
out vec4 vColorAlpha;
out float vRadius;

void main() {
    vec2 screenCenter = aScreenPosRadius.xy;
    float depthNDC = aScreenPosRadius.z;
    float radius = aScreenPosRadius.w;

    vec2 ndcPos;
    ndcPos.x = (screenCenter.x / uViewportSize.x) * 2.0 - 1.0;
    ndcPos.y = 1.0 - (screenCenter.y / uViewportSize.y) * 2.0;

    gl_Position = vec4(ndcPos, depthNDC, 1.0);
    gl_PointSize = max(1.0, radius * 2.0);

    vConic = aConic;
    vColorAlpha = aColorAlpha;
    vRadius = radius;
}
)";

static const char* s_PointFragmentShader = R"(#version 330 core
in vec4 vConic;
in vec4 vColorAlpha;
in float vRadius;

out vec4 FragColor;

void main() {
    vec2 offsetPixels = (gl_PointCoord - vec2(0.5)) * (vRadius * 2.0);
    float power = -0.5 * (vConic.x * offsetPixels.x * offsetPixels.x +
                          2.0 * vConic.y * offsetPixels.x * offsetPixels.y +
                          vConic.z * offsetPixels.y * offsetPixels.y);

    if (power > 0.0 || power < -4.5) {
        discard;
    }

    float gaussianWeight = exp(power);
    float alpha = vColorAlpha.a * gaussianWeight;

    // Smooth boundary taper when Gaussian radius is clamped to prevent visible box clipping
    float clampFactor = vConic.w;
    if (clampFactor > 0.0 && clampFactor < 0.999) {
        vec2 ptCoordNorm = abs(gl_PointCoord - vec2(0.5)) * 2.0;
        float boxDist = max(ptCoordNorm.x, ptCoordNorm.y);
        if (boxDist > 0.7) {
            float edgeFade = 1.0 - smoothstep(0.7, 1.0, boxDist);
            alpha *= edgeFade;
        }
    }

    if (alpha < 0.01) {
        discard;
    }

    FragColor = vec4(vColorAlpha.rgb, alpha);
}
)";

GLuint CompileShaderStage(GLenum type, const char* source) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint compiled = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (!compiled) {
        char infoLog[1024];
        glGetShaderInfoLog(shader, sizeof(infoLog), nullptr, infoLog);
        std::cerr << "[NEXUS GLGaussianRasterizer] Shader compilation failure:\n" << infoLog << "\n";
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint CreateProgramFromSources(const char* vsSrc, const char* fsSrc) {
    GLuint vs = CompileShaderStage(GL_VERTEX_SHADER, vsSrc);
    if (!vs) return 0;
    GLuint fs = CompileShaderStage(GL_FRAGMENT_SHADER, fsSrc);
    if (!fs) {
        glDeleteShader(vs);
        return 0;
    }

    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);

    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
        char infoLog[1024];
        glGetProgramInfoLog(program, sizeof(infoLog), nullptr, infoLog);
        std::cerr << "[NEXUS GLGaussianRasterizer] Program linking failure:\n" << infoLog << "\n";
        glDeleteProgram(program);
        return 0;
    }

    return program;
}

} // anonymous namespace

GLGaussianRasterizer::GLGaussianRasterizer() = default;

GLGaussianRasterizer::~GLGaussianRasterizer() {
    Shutdown();
}

GLGaussianRasterizer::GLGaussianRasterizer(GLGaussianRasterizer&& other) noexcept {
    *this = std::move(other);
}

GLGaussianRasterizer& GLGaussianRasterizer::operator=(GLGaussianRasterizer&& other) noexcept {
    if (this != &other) {
        Shutdown();

        m_Initialized = other.m_Initialized;
        m_PrimitiveMode = other.m_PrimitiveMode;
        m_QuadVAO = other.m_QuadVAO;
        m_QuadVBO = other.m_QuadVBO;
        m_InstanceVBO = other.m_InstanceVBO;
        m_QuadProgram = other.m_QuadProgram;
        m_LocQuadViewportSize = other.m_LocQuadViewportSize;
        m_PointVAO = other.m_PointVAO;
        m_PointProgram = other.m_PointProgram;
        m_LocPointViewportSize = other.m_LocPointViewportSize;
        m_AllocatedCapacity = other.m_AllocatedCapacity;
        m_InstanceData = std::move(other.m_InstanceData);
        m_SorterBackend = other.m_SorterBackend;
        m_ActiveSHDegree = other.m_ActiveSHDegree;
        m_RadixWorkerCount = other.m_RadixWorkerCount;
        m_ThreadPool = std::move(other.m_ThreadPool);
        m_RadixScratch = std::move(other.m_RadixScratch);
        m_RadixItems = std::move(other.m_RadixItems);
        m_UnsortedInstances = std::move(other.m_UnsortedInstances);
        m_VisibleIndices = std::move(other.m_VisibleIndices);
        m_CullingWorkers = std::move(other.m_CullingWorkers);
        m_WorkerOffsets = std::move(other.m_WorkerOffsets);
        m_GpuTimerQueries[0] = other.m_GpuTimerQueries[0];
        m_GpuTimerQueries[1] = other.m_GpuTimerQueries[1];
        m_CurrentQueryIndex = other.m_CurrentQueryIndex;
        m_QueryInFlight = other.m_QueryInFlight;
        m_Stats = other.m_Stats;

        other.m_Initialized = false;
        other.m_QuadVAO = 0;
        other.m_QuadVBO = 0;
        other.m_InstanceVBO = 0;
        other.m_QuadProgram = 0;
        other.m_PointVAO = 0;
        other.m_PointProgram = 0;
        other.m_AllocatedCapacity = 0;
        other.m_GpuTimerQueries[0] = 0;
        other.m_GpuTimerQueries[1] = 0;
        other.m_CurrentQueryIndex = 0;
        other.m_QueryInFlight = false;
    }
    return *this;
}

bool GLGaussianRasterizer::Initialize() {
    if (m_Initialized) return true;

    if (!CompileShaders()) {
        std::cerr << "[NEXUS GLGaussianRasterizer] Failed to compile rasterization shaders.\n";
        return false;
    }

    SetupBuffers();
    if (!m_ThreadPool) {
        m_ThreadPool = std::make_unique<NexusThreadPool>();
    }
    m_Initialized = true;
    return true;
}

void GLGaussianRasterizer::Shutdown() {
    if (m_ThreadPool) {
        m_ThreadPool->Shutdown();
        m_ThreadPool.reset();
    }
    m_RadixScratch.Clear();
    m_RadixItems.clear();
    m_UnsortedInstances.clear();
    m_VisibleIndices.clear();
    m_CullingWorkers.clear();
    m_WorkerOffsets.clear();
    m_InstanceData.clear();

    if (!m_Initialized) return;

    if (m_GpuTimerQueries[0] || m_GpuTimerQueries[1]) {
        glDeleteQueries(2, m_GpuTimerQueries);
        m_GpuTimerQueries[0] = 0;
        m_GpuTimerQueries[1] = 0;
        m_CurrentQueryIndex = 0;
        m_QueryInFlight = false;
    }

    if (m_QuadVAO) { glDeleteVertexArrays(1, &m_QuadVAO); m_QuadVAO = 0; }
    if (m_QuadVBO) { glDeleteBuffers(1, &m_QuadVBO); m_QuadVBO = 0; }
    if (m_PointVAO) { glDeleteVertexArrays(1, &m_PointVAO); m_PointVAO = 0; }
    if (m_InstanceVBO) { glDeleteBuffers(1, &m_InstanceVBO); m_InstanceVBO = 0; }
    if (m_QuadProgram) { glDeleteProgram(m_QuadProgram); m_QuadProgram = 0; }
    if (m_PointProgram) { glDeleteProgram(m_PointProgram); m_PointProgram = 0; }

    m_AllocatedCapacity = 0;
    m_Initialized = false;
}

bool GLGaussianRasterizer::CompileShaders() {
    auto readShaderFile = [](const std::string& path, const char* fallback) -> std::string {
        std::ifstream file(path);
        if (file.is_open()) {
            std::stringstream ss;
            ss << file.rdbuf();
            return ss.str();
        }
        return std::string(fallback);
    };

    std::string quadVs = readShaderFile("assets/shaders/gaussian_splat_vertex.glsl", s_FallbackQuadVertexShader);
    std::string quadFs = readShaderFile("assets/shaders/gaussian_splat_fragment.glsl", s_FallbackQuadFragmentShader);

    m_QuadProgram = CreateProgramFromSources(quadVs.c_str(), quadFs.c_str());
    if (!m_QuadProgram) {
        return false;
    }
    m_LocQuadViewportSize = glGetUniformLocation(m_QuadProgram, "uViewportSize");

    m_PointProgram = CreateProgramFromSources(s_PointVertexShader, s_PointFragmentShader);
    if (!m_PointProgram) {
        return false;
    }
    m_LocPointViewportSize = glGetUniformLocation(m_PointProgram, "uViewportSize");

    return true;
}

void GLGaussianRasterizer::SetupBuffers() {
    // 1. Instanced Quad Billboard Geometry
    static const float quadVertices[] = {
        -1.0f, -1.0f,
         1.0f, -1.0f,
        -1.0f,  1.0f,
        -1.0f,  1.0f,
         1.0f, -1.0f,
         1.0f,  1.0f
    };

    glGenVertexArrays(1, &m_QuadVAO);
    glBindVertexArray(m_QuadVAO);

    glGenBuffers(1, &m_QuadVBO);
    glBindBuffer(GL_ARRAY_BUFFER, m_QuadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);

    // Quad geometry: location 0 -> vec2
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), reinterpret_cast<void*>(0));

    // Initial allocation for 65,536 instances to avoid reallocation on startup
    m_AllocatedCapacity = 65536;
    glGenBuffers(1, &m_InstanceVBO);
    glBindBuffer(GL_ARRAY_BUFFER, m_InstanceVBO);
    glBufferData(GL_ARRAY_BUFFER, m_AllocatedCapacity * sizeof(GPUGaussianInstance), nullptr, GL_DYNAMIC_DRAW);

    // Per-instance attributes for InstancedQuad:
    // Location 1: ScreenPosRadius (vec4)
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(GPUGaussianInstance),
                          reinterpret_cast<void*>(offsetof(GPUGaussianInstance, ScreenPosRadius)));
    glVertexAttribDivisor(1, 1);

    // Location 2: Conic (vec4)
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(GPUGaussianInstance),
                          reinterpret_cast<void*>(offsetof(GPUGaussianInstance, Conic)));
    glVertexAttribDivisor(2, 1);

    // Location 3: ColorAlpha (vec4)
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(GPUGaussianInstance),
                          reinterpret_cast<void*>(offsetof(GPUGaussianInstance, ColorAlpha)));
    glVertexAttribDivisor(3, 1);

    glBindVertexArray(0);

    // 2. Setup PointSprite VAO reusing the exact same m_InstanceVBO
    glGenVertexArrays(1, &m_PointVAO);
    glBindVertexArray(m_PointVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_InstanceVBO);

    // Location 0: ScreenPosRadius (vec4)
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(GPUGaussianInstance),
                          reinterpret_cast<void*>(offsetof(GPUGaussianInstance, ScreenPosRadius)));

    // Location 1: Conic (vec4)
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(GPUGaussianInstance),
                          reinterpret_cast<void*>(offsetof(GPUGaussianInstance, Conic)));

    // Location 2: ColorAlpha (vec4)
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(GPUGaussianInstance),
                          reinterpret_cast<void*>(offsetof(GPUGaussianInstance, ColorAlpha)));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    // 3. Double-buffered GPU timer queries (OpenGL 3.3 Core GL_TIME_ELAPSED)
    glGenQueries(2, m_GpuTimerQueries);
    m_CurrentQueryIndex = 0;
    m_QueryInFlight = false;
}

void GLGaussianRasterizer::UpdateAndSort(const GaussianModel& model,
                                        const Mat4& worldTransform,
                                        const RasterizerCamera& camera) {
    if (!m_Initialized || model.IsEmpty() || camera.ViewportWidth <= 0 || camera.ViewportHeight <= 0) {
        m_Stats.TotalSplats = model.Count();
        m_Stats.VisibleSplats = 0;
        return;
    }

    UpdateAndSortCPU(model, worldTransform, camera);

    auto tUploadStart = std::chrono::high_resolution_clock::now();
    glBindBuffer(GL_ARRAY_BUFFER, m_InstanceVBO);
    if (m_InstanceData.size() > m_AllocatedCapacity) {
        // Expand buffer capacity geometrically to eliminate frequent reallocations
        size_t newCap = std::max(m_InstanceData.size() * 3 / 2, size_t(65536));
        glBufferData(GL_ARRAY_BUFFER, newCap * sizeof(GPUGaussianInstance), nullptr, GL_DYNAMIC_DRAW);
        m_AllocatedCapacity = newCap;
    }

    if (!m_InstanceData.empty()) {
        glBufferSubData(GL_ARRAY_BUFFER, 0, m_InstanceData.size() * sizeof(GPUGaussianInstance), m_InstanceData.data());
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    auto tUploadEnd = std::chrono::high_resolution_clock::now();
    m_Stats.UploadTimeMs += std::chrono::duration<double, std::milli>(tUploadEnd - tUploadStart).count();
}

void GLGaussianRasterizer::UpdateAndSortCPU(const GaussianModel& model,
                                            const Mat4& worldTransform,
                                            const RasterizerCamera& camera) {
    if (model.IsEmpty() || camera.ViewportWidth <= 0 || camera.ViewportHeight <= 0) {
        m_Stats.TotalSplats = model.Count();
        m_Stats.VisibleSplats = 0;
        m_InstanceData.clear();
        return;
    }

    if (!m_ThreadPool && m_SorterBackend == SorterBackend::ParallelRadix) {
        m_ThreadPool = std::make_unique<NexusThreadPool>();
    }

    auto tStart = std::chrono::high_resolution_clock::now();
    m_Stats.TotalSplats = model.Count();

    // Camera focal lengths in pixels from projection matrix
    const float fx = 0.5f * static_cast<float>(camera.ViewportWidth) * camera.ProjMatrix.m[0];
    const float fy = 0.5f * static_cast<float>(camera.ViewportHeight) * camera.ProjMatrix.m[5];

    // Upper 3x3 view matrix rows
    const float v00 = camera.ViewMatrix.m[0], v01 = camera.ViewMatrix.m[4], v02 = camera.ViewMatrix.m[8];
    const float v10 = camera.ViewMatrix.m[1], v11 = camera.ViewMatrix.m[5], v12 = camera.ViewMatrix.m[9];
    const float v20 = camera.ViewMatrix.m[2], v21 = camera.ViewMatrix.m[6], v22 = camera.ViewMatrix.m[10];

    // Precomputed model-view transform to eliminate redundant per-splat covariance transforms
    const bool isWorldIdentity = (worldTransform.m[0] == 1.0f && worldTransform.m[5] == 1.0f &&
                                  worldTransform.m[10] == 1.0f && worldTransform.m[15] == 1.0f &&
                                  worldTransform.m[12] == 0.0f && worldTransform.m[13] == 0.0f &&
                                  worldTransform.m[14] == 0.0f && worldTransform.m[1] == 0.0f &&
                                  worldTransform.m[2] == 0.0f && worldTransform.m[4] == 0.0f &&
                                  worldTransform.m[6] == 0.0f && worldTransform.m[8] == 0.0f &&
                                  worldTransform.m[9] == 0.0f);
    const Mat4 modelView = isWorldIdentity ? camera.ViewMatrix : (camera.ViewMatrix * worldTransform);

    // Validated camera parameters
    const float safeNear = GaussianMath::SanitizeNearPlane(camera.NearPlane);
    const float viewportMax = static_cast<float>(std::max(camera.ViewportWidth, camera.ViewportHeight));
    const float maxRadius = (camera.MaxSplatRadius > 0.0f && std::isfinite(camera.MaxSplatRadius))
        ? std::min(camera.MaxSplatRadius, 2048.0f)
        : std::min(viewportMax, 2048.0f);

    struct SortRecord {
        float Depth;
        GPUGaussianInstance Instance;
    };

    thread_local static std::vector<SortRecord> s_SortList;
    m_VisibleIndices.clear();
    m_Stats.ActiveSHDegree = m_ActiveSHDegree;
    m_Stats.TotalCoarseNodes = 0;
    m_Stats.TotalLeafClusters = 0;
    m_Stats.CoarseNodesRejected = 0;
    m_Stats.CoarseNodesPartial = 0;
    m_Stats.CoarseNodesAccepted = 0;
    m_Stats.LeafClustersRejected = 0;
    m_Stats.LeafClustersRejectedByCoarse = 0;
    m_Stats.LeafClustersRejectedByLeaf = 0;
    m_Stats.LeafClustersAccepted = 0;
    m_Stats.LeafClustersAcceptedByCoarse = 0;
    m_Stats.LeafClustersAcceptedByLeaf = 0;
    m_Stats.SplatsSkippedHierarchy = 0;
    m_Stats.SplatsAcceptedHierarchy = 0;
    m_Stats.OpacityRejectedPre = 0;
    m_Stats.SplatsCulledFloater = 0;
    m_Stats.InvalidProjRejected = 0;
    m_Stats.NearFadeRejected = 0;
    m_Stats.SplatsCulledLOD = 0;
    m_Stats.LodEvaluatedCount = 0;
    m_Stats.LodBelowCutoff = 0;
    m_Stats.LodInFadeInterval = 0;
    m_Stats.LodFadeBandRejected = 0;
    m_Stats.LodAboveFadeInterval = 0;
    m_Stats.ScreenBoundsClippedPostLOD = 0;
    m_Stats.LodOpacityModified = 0;
    m_Stats.LodMinOpacity = 1.0f;
    m_Stats.LodMaxOpacity = 0.0f;
    m_Stats.LodSumOpacity = 0.0;
    m_Stats.LodGeomBelowCutoff = 0;
    m_Stats.LodGeomInFadeInterval = 0;
    m_Stats.MinDilatedRadiusPx = 0.0f;
    m_Stats.MinGeomRadiusPx = 0.0f;
    m_Stats.HierarchyTraversalTimeMs = 0.0;
    m_Stats.FrustumExtractTimeMs = 0.0;
    m_Stats.WorkerProjTimeMs = 0.0;
    m_Stats.WorkerProjMinTimeMs = 0.0;
    m_Stats.WorkerProjMaxTimeMs = 0.0;
    m_Stats.MergeTimeMs = 0.0;

    const size_t poolThreads = m_ThreadPool ? m_ThreadPool->GetThreadCount() : size_t(1);
    const size_t workers = std::max<size_t>(1, (m_RadixWorkerCount > 0) ? std::min(m_RadixWorkerCount, poolThreads) : poolThreads);
    const size_t count = model.Count();
    const bool hasPrecomputedCov = (model.Covariances.size() == count);
    const bool needSHPass = (m_ActiveSHDegree > 0 && model.HasSH());

    const bool useSpatial = (camera.EnableSpatialCulling && m_SpatialHierarchy && !m_SpatialHierarchy->IsEmpty());

    struct alignas(64) LodWorkerDiag {
        size_t OpacityRejectedPre = 0;
        size_t SplatsCulledFloater = 0;
        size_t InvalidProjRejected = 0;
        size_t NearFadeRejected = 0;
        size_t FadeBandRejected = 0;
        size_t ScreenBoundsClipped = 0;
        size_t Evaluated = 0;
        size_t BelowCutoff = 0;
        size_t InFade = 0;
        size_t AboveFade = 0;
        size_t OpacityModified = 0;
        size_t GeomBelowCutoff = 0;
        size_t GeomInFade = 0;
        float MinOpacity = 1.0f;
        float MaxOpacity = 0.0f;
        double SumOpacity = 0.0;
        float MinDilatedRadius = 1e9f;
        float MinGeomRadius = 1e9f;
        double WorkerMs = 0.0;
    };
    static std::vector<LodWorkerDiag> s_WorkerDiags;
    if (s_WorkerDiags.size() < workers) {
        s_WorkerDiags.resize(workers);
    }
    for (size_t t = 0; t < workers; ++t) {
        s_WorkerDiags[t] = LodWorkerDiag{};
    }

    auto computeGeomRadius = [](float S00, float S01, float S11) -> float {
        float s00Raw = std::max(0.0f, S00 - 0.3f);
        float s11Raw = std::max(0.0f, S11 - 0.3f);
        float detRaw = s00Raw * s11Raw - S01 * S01;
        float midRaw = 0.5f * (s00Raw + s11Raw);
        float discRaw = std::max(0.0f, midRaw * midRaw - detRaw);
        float lambda1Raw = std::max(0.0f, midRaw + std::sqrt(discRaw));
        return 3.0f * std::sqrt(lambda1Raw);
    };

    auto evalLodDiag = [&](LodWorkerDiag& d, float radius, float S00, float S01, float S11, float& finalOpacity) -> bool {
        d.Evaluated++;
        d.MinDilatedRadius = std::min(d.MinDilatedRadius, radius);
        // Evaluate Adaptive LOD against the un-dilated geometric 3-sigma screen radius,
        // avoiding the +0.3f EWA anti-aliasing floor (3*sqrt(0.3) = 1.643 px) that otherwise masks sub-pixel splats.
        float rGeom = computeGeomRadius(S00, S01, S11);
        d.MinGeomRadius = std::min(d.MinGeomRadius, rGeom);
        if (rGeom < camera.LODMinRadiusPixels) d.GeomBelowCutoff++;
        else if (rGeom < camera.LODMinRadiusPixels + camera.LODFadeRangePixels) d.GeomInFade++;

        if (rGeom < camera.LODMinRadiusPixels) {
            d.BelowCutoff++;
            return false;
        }
        if (rGeom < camera.LODMinRadiusPixels + camera.LODFadeRangePixels) {
            d.InFade++;
            float t = (rGeom - camera.LODMinRadiusPixels) / std::max(camera.LODFadeRangePixels, 0.001f);
            float lodFade = t * t * (3.0f - 2.0f * t);
            float prevOp = finalOpacity;
            finalOpacity *= lodFade;
            if (finalOpacity != prevOp) d.OpacityModified++;
            if (finalOpacity < camera.AlphaCutoff) {
                d.FadeBandRejected++;
                return false;
            }
        } else {
            d.AboveFade++;
        }
        d.MinOpacity = std::min(d.MinOpacity, finalOpacity);
        d.MaxOpacity = std::max(d.MaxOpacity, finalOpacity);
        d.SumOpacity += finalOpacity;
        return true;
    };

    auto commitDiag = [&](size_t activeWorkers) {
        if (activeWorkers == 0) return;
        double minW = s_WorkerDiags[0].WorkerMs;
        double maxW = s_WorkerDiags[0].WorkerMs;
        float minDil = 1e9f;
        float minGeo = 1e9f;
        float minOp = 1.0f;
        float maxOp = 0.0f;
        bool hasDiag = false;
        for (size_t t = 0; t < activeWorkers; ++t) {
            const auto& d = s_WorkerDiags[t];
            minW = std::min(minW, d.WorkerMs);
            maxW = std::max(maxW, d.WorkerMs);
            m_Stats.OpacityRejectedPre += d.OpacityRejectedPre;
            m_Stats.SplatsCulledFloater += d.SplatsCulledFloater;
            m_Stats.InvalidProjRejected += d.InvalidProjRejected;
            m_Stats.NearFadeRejected += d.NearFadeRejected;
            m_Stats.LodFadeBandRejected += d.FadeBandRejected;
            m_Stats.ScreenBoundsClippedPostLOD += d.ScreenBoundsClipped;
            if (d.Evaluated > 0) {
                hasDiag = true;
                m_Stats.LodEvaluatedCount += d.Evaluated;
                m_Stats.LodBelowCutoff += d.BelowCutoff;
                m_Stats.LodInFadeInterval += d.InFade;
                m_Stats.LodAboveFadeInterval += d.AboveFade;
                m_Stats.LodOpacityModified += d.OpacityModified;
                m_Stats.LodGeomBelowCutoff += d.GeomBelowCutoff;
                m_Stats.LodGeomInFadeInterval += d.GeomInFade;
                m_Stats.LodSumOpacity += d.SumOpacity;
                minDil = std::min(minDil, d.MinDilatedRadius);
                minGeo = std::min(minGeo, d.MinGeomRadius);
                if (d.MinOpacity <= d.MaxOpacity) {
                    minOp = std::min(minOp, d.MinOpacity);
                    maxOp = std::max(maxOp, d.MaxOpacity);
                }
            }
        }
        m_Stats.WorkerProjMinTimeMs = minW;
        m_Stats.WorkerProjMaxTimeMs = maxW;
        if (hasDiag) {
            m_Stats.MinDilatedRadiusPx = minDil;
            m_Stats.MinGeomRadiusPx = minGeo;
            m_Stats.LodMinOpacity = (minOp <= maxOp) ? minOp : 0.0f;
            m_Stats.LodMaxOpacity = (minOp <= maxOp) ? maxOp : 0.0f;
        }
    };

    const bool useCrop = camera.EnableBoundingCrop;
    const float cropCx = camera.CropCenter.x, cropCy = camera.CropCenter.y, cropCz = camera.CropCenter.z;
    const float cropEx = std::max(0.05f, camera.CropHalfExtents.x);
    const float cropEy = std::max(0.05f, camera.CropHalfExtents.y);
    const float cropEz = std::max(0.05f, camera.CropHalfExtents.z);
    const bool useScaleFilter = (camera.MaxLocalSplatScale > 0.0f && std::isfinite(camera.MaxLocalSplatScale));
    const float maxLocalScale = camera.MaxLocalSplatScale;
    const float floaterMinOpacity = (camera.MinFloaterOpacity > camera.AlphaCutoff) ? camera.MinFloaterOpacity : 0.0f;

    auto projectSplat = [&](size_t idx,
                            LodWorkerDiag& diag,
                            GPUGaussianInstance& outInst,
                            float& outDepthDist,
                            size_t& culledLodCounter) -> bool {
        const auto& pt = model.Points[idx];
        if (pt.Opacity < camera.AlphaCutoff) { diag.OpacityRejectedPre++; return false; }

        // 3DGS Floater Cleaner & Local-Space Bounding Crop (rejects floating sky dots & void smears before transform)
        if (floaterMinOpacity > 0.0f && pt.Opacity < floaterMinOpacity) {
            diag.SplatsCulledFloater++;
            return false;
        }
        if (useScaleFilter && (pt.Scale.x > maxLocalScale || pt.Scale.y > maxLocalScale || pt.Scale.z > maxLocalScale)) {
            diag.SplatsCulledFloater++;
            return false;
        }
        if (useCrop &&
            (std::fabs(pt.Position.x - cropCx) > cropEx ||
             std::fabs(pt.Position.y - cropCy) > cropEy ||
             std::fabs(pt.Position.z - cropCz) > cropEz)) {
            diag.SplatsCulledFloater++;
            return false;
        }

        Vec3 pWorld = isWorldIdentity ? pt.Position : worldTransform.TransformPoint(pt.Position);
        float tx = v00 * pWorld.x + v01 * pWorld.y + v02 * pWorld.z + camera.ViewMatrix.m[12];
        float ty = v10 * pWorld.x + v11 * pWorld.y + v12 * pWorld.z + camera.ViewMatrix.m[13];
        float tz = v20 * pWorld.x + v21 * pWorld.y + v22 * pWorld.z + camera.ViewMatrix.m[14];

        float depthDist = -tz;
        if (!IsValidDepth(depthDist)) { diag.InvalidProjRejected++; return false; }

        Covariance3D localCov = hasPrecomputedCov ? model.Covariances[idx] : GaussianMath::ConstructCovariance3D(pt.Scale, pt.Rotation);
        Covariance3D viewCov = GaussianMath::TransformCovarianceToWorld(localCov, modelView, camera.SplatScale);

        float S00 = 0.0f, S01 = 0.0f, S11 = 0.0f;
        if (!GaussianMath::ProjectToScreenCovariance(viewCov, { tx, ty, tz }, fx, fy, S00, S01, S11, safeNear)) { diag.InvalidProjRejected++; return false; }

        Vec3 conic;
        float radius = 0.0f;
        float clampFactor = 1.0f;
        if (!GaussianMath::ComputeConicAndRadius(S00, S01, S11, conic, radius, maxRadius, &clampFactor)) { diag.InvalidProjRejected++; return false; }

        float nearFade = 1.0f;
        if (depthDist < safeNear + 0.30f) {
            float varZ = std::max(0.0f, viewCov.c22);
            float sigmaZ = std::sqrt(varZ);
            nearFade = GaussianMath::ComputeNearPlaneFade(depthDist, sigmaZ, safeNear);
        }
        float finalOpacity = pt.Opacity * nearFade;
        if (finalOpacity < camera.AlphaCutoff) { diag.NearFadeRejected++; return false; }

        if (camera.EnableLOD) {
            if (!evalLodDiag(diag, radius, S00, S01, S11, finalOpacity)) {
                culledLodCounter++;
                return false;
            }
        }

        float invZ = 1.0f / std::max(depthDist, safeNear);
        float screenX = 0.5f * static_cast<float>(camera.ViewportWidth) + (tx * invZ) * fx;
        float screenY = 0.5f * static_cast<float>(camera.ViewportHeight) - (ty * invZ) * fy;

        if (screenX + radius < 0.0f || screenX - radius > static_cast<float>(camera.ViewportWidth) ||
            screenY + radius < 0.0f || screenY - radius > static_cast<float>(camera.ViewportHeight)) { diag.ScreenBoundsClipped++; return false; }

        float clipZ = camera.ProjMatrix.m[10] * tz + camera.ProjMatrix.m[14];
        float clipW = std::max(safeNear, -tz);
        float ndcZ = clipZ / clipW;

        outInst.ScreenPosRadius = Vec4(screenX, screenY, ndcZ, radius);
        outInst.Conic = Vec4(conic.x, conic.y, conic.z, clampFactor);
        if (needSHPass) {
            outInst.ColorAlpha = Vec4(pWorld.x, pWorld.y, pWorld.z, finalOpacity);
        } else {
            outInst.ColorAlpha = Vec4(
                std::max(0.0f, pt.Color.x),
                std::max(0.0f, pt.Color.y),
                std::max(0.0f, pt.Color.z),
                finalOpacity
            );
        }
        outDepthDist = depthDist;
        return true;
    };

    if (m_SorterBackend == SorterBackend::StdSort) {
        auto tSeq0 = std::chrono::high_resolution_clock::now();
        s_SortList.clear();
        if (s_SortList.capacity() < std::min(count, size_t(131072))) {
            s_SortList.reserve(std::min(count, size_t(131072)));
        }
        if (m_VisibleIndices.capacity() < std::min(count, size_t(131072))) {
            m_VisibleIndices.reserve(std::min(count, size_t(131072)));
        }

        for (size_t i = 0; i < count; ++i) {
            GPUGaussianInstance inst;
            float depthDist = 0.0f;
            if (!projectSplat(i, s_WorkerDiags[0], inst, depthDist, m_Stats.SplatsCulledLOD)) continue;

            s_SortList.push_back(SortRecord{ depthDist, inst });
            m_VisibleIndices.push_back(static_cast<uint32_t>(i));
        }
        auto tSeq1 = std::chrono::high_resolution_clock::now();
        s_WorkerDiags[0].WorkerMs = std::chrono::duration<double, std::milli>(tSeq1 - tSeq0).count();
        m_Stats.WorkerProjTimeMs = s_WorkerDiags[0].WorkerMs;
        commitDiag(1);
    } else {
        bool useHierarchyClusters = false;
        size_t activeClusterCount = 0;
        if (useSpatial) {
            auto tFrustum0 = std::chrono::high_resolution_clock::now();
            Mat4 mvp = camera.ProjMatrix * modelView;
            CameraFrustum frustum;
            frustum.Extract(mvp, camera.ZeroToOneDepth);
            auto tHierStart = std::chrono::high_resolution_clock::now();
            m_Stats.FrustumExtractTimeMs = std::chrono::duration<double, std::milli>(tHierStart - tFrustum0).count();

            m_SpatialHierarchy->Traverse(frustum, m_ActiveClusters, m_Stats);
            auto tHierEnd = std::chrono::high_resolution_clock::now();
            m_Stats.HierarchyTraversalTimeMs = std::chrono::duration<double, std::milli>(tHierEnd - tHierStart).count();

            activeClusterCount = m_ActiveClusters.size();
            useHierarchyClusters = true;
            if (camera.AutoSpatialMinSkipFraction > 0.0f && count > 0) {
                const double skipFrac = static_cast<double>(m_Stats.SplatsSkippedHierarchy) / static_cast<double>(count);
                if (skipFrac < static_cast<double>(camera.AutoSpatialMinSkipFraction)) {
                    useHierarchyClusters = false;
                }
            }
        }

        const size_t totalWorkItems = useHierarchyClusters ? activeClusterCount : count;
        const size_t minParallelItems = useHierarchyClusters ? size_t(4) : size_t(2048);
        const bool useParallelProj = (m_ThreadPool && workers > 1 && totalWorkItems >= minParallelItems);

        if (useParallelProj) {
            constexpr size_t kParallelBuckets = 64;
            const size_t numBuckets = std::min<size_t>(totalWorkItems, kParallelBuckets);
            if (m_CullingWorkers.size() < numBuckets) {
                m_CullingWorkers.resize(numBuckets);
                m_WorkerOffsets.resize(numBuckets);
            }
            const size_t approxSplats = useHierarchyClusters ? std::min(count, activeClusterCount * size_t(128)) : count;
            const size_t expectedPerBucket = std::max((approxSplats / numBuckets) * 3 / 2, size_t(1024));
            for (size_t b = 0; b < numBuckets; ++b) {
                if (m_CullingWorkers[b].Instances.capacity() < expectedPerBucket) {
                    m_CullingWorkers[b].Instances.reserve(expectedPerBucket);
                    m_CullingWorkers[b].VisibleIndices.reserve(expectedPerBucket);
                    m_CullingWorkers[b].DepthKeys.reserve(expectedPerBucket);
                }
            }

            const bool isIdentityHierarchy = useHierarchyClusters && m_SpatialHierarchy->IsIdentityOrder();
            std::atomic<size_t> nextBucket{ 0 };
            auto tWorkers0 = std::chrono::high_resolution_clock::now();

            m_ThreadPool->Run(workers, [&](size_t threadIdx, size_t) {
                auto tW0 = std::chrono::high_resolution_clock::now();
                auto& diag = s_WorkerDiags[threadIdx];

                while (true) {
                    size_t b = nextBucket.fetch_add(1, std::memory_order_relaxed);
                    if (b >= numBuckets) break;

                    size_t bStart = (b * totalWorkItems) / numBuckets;
                    size_t bEnd   = ((b + 1) * totalWorkItems) / numBuckets;

                    auto& bucket = m_CullingWorkers[b];
                    bucket.Instances.clear();
                    bucket.VisibleIndices.clear();
                    bucket.DepthKeys.clear();
                    bucket.SplatsCulledLOD = 0;

                    auto pushIfVisible = [&](size_t idx) {
                        GPUGaussianInstance inst;
                        float depthDist = 0.0f;
                        if (projectSplat(idx, diag, inst, depthDist, bucket.SplatsCulledLOD)) {
                            bucket.Instances.push_back(inst);
                            bucket.VisibleIndices.push_back(static_cast<uint32_t>(idx));
                            bucket.DepthKeys.push_back(DepthToBackToFrontKey(depthDist));
                        }
                    };

                    if (useHierarchyClusters) {
                        for (size_t ac = bStart; ac < bEnd; ++ac) {
                            const auto& cluster = m_SpatialHierarchy->GetCluster(m_ActiveClusters[ac]);
                            if (isIdentityHierarchy) {
                                for (uint32_t k = 0; k < cluster.Count; ++k) {
                                    if (k + 8 < cluster.Count) {
                                        size_t pf = cluster.FirstIndex + k + 8;
                                        HELA_PREFETCH_READ(&model.Points[pf]);
                                        if (hasPrecomputedCov) HELA_PREFETCH_READ(&model.Covariances[pf]);
                                    }
                                    pushIfVisible(cluster.FirstIndex + k);
                                }
                            } else {
                                for (uint32_t k = 0; k < cluster.Count; ++k) {
                                    if (k + 8 < cluster.Count) {
                                        uint32_t pf = m_SpatialHierarchy->GetSortedIndex(cluster.FirstIndex + k + 8);
                                        HELA_PREFETCH_READ(&model.Points[pf]);
                                        if (hasPrecomputedCov) HELA_PREFETCH_READ(&model.Covariances[pf]);
                                    }
                                    pushIfVisible(m_SpatialHierarchy->GetSortedIndex(cluster.FirstIndex + k));
                                }
                            }
                        }
                    } else {
                        for (size_t i = bStart; i < bEnd; ++i) {
                            pushIfVisible(i);
                        }
                    }
                }

                auto tW1 = std::chrono::high_resolution_clock::now();
                diag.WorkerMs = std::chrono::duration<double, std::milli>(tW1 - tW0).count();
            });

            auto tMerge0 = std::chrono::high_resolution_clock::now();
            m_Stats.WorkerProjTimeMs = std::chrono::duration<double, std::milli>(tMerge0 - tWorkers0).count();
            commitDiag(workers);

            // Deterministic parallel merge preserving exact canonical bucket order (0 .. numBuckets-1)
            size_t totalVisible = 0;
            for (size_t b = 0; b < numBuckets; ++b) {
                m_WorkerOffsets[b] = totalVisible;
                totalVisible += m_CullingWorkers[b].Instances.size();
                m_Stats.SplatsCulledLOD += m_CullingWorkers[b].SplatsCulledLOD;
            }

            m_UnsortedInstances.resize(totalVisible);
            m_VisibleIndices.resize(totalVisible);
            m_RadixItems.resize(totalVisible);

            std::atomic<size_t> nextMergeBucket{ 0 };
            m_ThreadPool->Run(workers, [&](size_t, size_t) {
                while (true) {
                    size_t b = nextMergeBucket.fetch_add(1, std::memory_order_relaxed);
                    if (b >= numBuckets) break;

                    const auto& bucket = m_CullingWorkers[b];
                    size_t localCount = bucket.Instances.size();
                    if (localCount == 0) continue;

                    size_t dst = m_WorkerOffsets[b];
                    std::memcpy(&m_UnsortedInstances[dst], bucket.Instances.data(), localCount * sizeof(GPUGaussianInstance));
                    std::memcpy(&m_VisibleIndices[dst], bucket.VisibleIndices.data(), localCount * sizeof(uint32_t));

                    const auto& keys = bucket.DepthKeys;
                    for (size_t j = 0; j < localCount; ++j) {
                        m_RadixItems[dst + j].Key = keys[j];
                        m_RadixItems[dst + j].Index = static_cast<uint32_t>(dst + j);
                    }
                }
            });
            auto tMerge1 = std::chrono::high_resolution_clock::now();
            m_Stats.MergeTimeMs = std::chrono::duration<double, std::milli>(tMerge1 - tMerge0).count();
        } else {
            // Sequential single-threaded culling & projection (Hierarchy or Flat)
            auto tSeq0 = std::chrono::high_resolution_clock::now();
            m_UnsortedInstances.clear();
            m_RadixItems.clear();
            m_VisibleIndices.clear();
            const size_t seqReserve = std::min(count, size_t(131072));
            if (m_UnsortedInstances.capacity() < seqReserve) m_UnsortedInstances.reserve(seqReserve);
            if (m_RadixItems.capacity() < seqReserve) m_RadixItems.reserve(seqReserve);
            if (m_VisibleIndices.capacity() < seqReserve) m_VisibleIndices.reserve(seqReserve);

            auto pushSeqIfVisible = [&](size_t idx) {
                GPUGaussianInstance inst;
                float depthDist = 0.0f;
                if (projectSplat(idx, s_WorkerDiags[0], inst, depthDist, m_Stats.SplatsCulledLOD)) {
                    uint32_t instIdx = static_cast<uint32_t>(m_UnsortedInstances.size());
                    m_UnsortedInstances.push_back(inst);
                    m_VisibleIndices.push_back(static_cast<uint32_t>(idx));
                    m_RadixItems.push_back(RadixItem{ DepthToBackToFrontKey(depthDist), instIdx });
                }
            };

            if (useHierarchyClusters) {
                const bool isIdentityHierarchy = m_SpatialHierarchy->IsIdentityOrder();
                for (size_t ac = 0; ac < activeClusterCount; ++ac) {
                    const auto& cluster = m_SpatialHierarchy->GetCluster(m_ActiveClusters[ac]);
                    if (isIdentityHierarchy) {
                        for (uint32_t k = 0; k < cluster.Count; ++k) {
                            if (k + 8 < cluster.Count) {
                                size_t pf = cluster.FirstIndex + k + 8;
                                HELA_PREFETCH_READ(&model.Points[pf]);
                                if (hasPrecomputedCov) HELA_PREFETCH_READ(&model.Covariances[pf]);
                            }
                            pushSeqIfVisible(cluster.FirstIndex + k);
                        }
                    } else {
                        for (uint32_t k = 0; k < cluster.Count; ++k) {
                            if (k + 8 < cluster.Count) {
                                uint32_t pf = m_SpatialHierarchy->GetSortedIndex(cluster.FirstIndex + k + 8);
                                HELA_PREFETCH_READ(&model.Points[pf]);
                                if (hasPrecomputedCov) HELA_PREFETCH_READ(&model.Covariances[pf]);
                            }
                            pushSeqIfVisible(m_SpatialHierarchy->GetSortedIndex(cluster.FirstIndex + k));
                        }
                    }
                }
            } else {
                for (size_t i = 0; i < count; ++i) {
                    pushSeqIfVisible(i);
                }
            }

            auto tSeq1 = std::chrono::high_resolution_clock::now();
            s_WorkerDiags[0].WorkerMs = std::chrono::duration<double, std::milli>(tSeq1 - tSeq0).count();
            m_Stats.WorkerProjTimeMs = s_WorkerDiags[0].WorkerMs;
            commitDiag(1);
        }
    }

    auto tProjEnd = std::chrono::high_resolution_clock::now();
    m_Stats.ProjectionTimeMs = std::chrono::duration<double, std::milli>(tProjEnd - tStart).count();

    // 6. View-Dependent Spherical Harmonics Evaluation (Degrees 1..3) on Visible Splats
    // (When Degree 0 or model lacks SH, projectSplat already wrote clamped base color inline.)
    const size_t visibleCount = m_VisibleIndices.size();
    if (needSHPass && visibleCount > 0) {
        auto tShStart = std::chrono::high_resolution_clock::now();
        const bool isColmap = (model.Coordinates == CoordinateConvention::ColmapOpenCV);

        auto evalSingleColor = [&](size_t origIdx, const Vec3& pWorld) -> Vec3 {
            const auto& pt = model.Points[origIdx];
            uint8_t evalDegree = std::min(pt.SHDegree, m_ActiveSHDegree);
            if (evalDegree > 0) {
                Vec3 dir = pWorld - camera.CameraPos;
                if (isColmap) {
                    dir.y = -dir.y;
                    dir.z = -dir.z;
                }
                const float* coeffs = model.SHCoefficients.data() + pt.SHOffset;
                return GaussianMath::EvaluateSH(pt.Color, coeffs, evalDegree, dir);
            }
            return {
                std::max(0.0f, pt.Color.x),
                std::max(0.0f, pt.Color.y),
                std::max(0.0f, pt.Color.z)
            };
        };

        auto evalSplatsRange = [&](size_t start, size_t end) {
            for (size_t j = start; j < end; ++j) {
                if (j + 8 < end) {
                    uint32_t pfIdx = m_VisibleIndices[j + 8];
                    HELA_PREFETCH_READ(&model.Points[pfIdx]);
                    const float* pfCoeffs = model.SHCoefficients.data() + model.Points[pfIdx].SHOffset;
                    HELA_PREFETCH_READ(pfCoeffs);
                    HELA_PREFETCH_READ(pfCoeffs + 16);
                    HELA_PREFETCH_READ(pfCoeffs + 32);
                }
                uint32_t origIdx = m_VisibleIndices[j];
                Vec4& ca = m_UnsortedInstances[j].ColorAlpha;
                Vec3 pWorld = { ca.x, ca.y, ca.z };
                Vec3 finalColor = evalSingleColor(origIdx, pWorld);
                ca = Vec4(finalColor.x, finalColor.y, finalColor.z, ca.w);
            }
        };

        if (m_SorterBackend == SorterBackend::StdSort) {
            for (size_t j = 0; j < visibleCount; ++j) {
                uint32_t origIdx = m_VisibleIndices[j];
                Vec4& ca = s_SortList[j].Instance.ColorAlpha;
                Vec3 pWorld = { ca.x, ca.y, ca.z };
                Vec3 finalColor = evalSingleColor(origIdx, pWorld);
                ca = Vec4(finalColor.x, finalColor.y, finalColor.z, ca.w);
            }
        } else if (m_ThreadPool && workers > 1 && visibleCount >= 2048) {
            constexpr size_t kShBuckets = 64;
            std::atomic<size_t> nextShBucket{ 0 };
            m_ThreadPool->Run(workers, [&](size_t, size_t) {
                while (true) {
                    size_t b = nextShBucket.fetch_add(1, std::memory_order_relaxed);
                    if (b >= kShBuckets) break;
                    size_t start = (b * visibleCount) / kShBuckets;
                    size_t end   = ((b + 1) * visibleCount) / kShBuckets;
                    evalSplatsRange(start, end);
                }
            });
        } else {
            evalSplatsRange(0, visibleCount);
        }

        auto tShEnd = std::chrono::high_resolution_clock::now();
        m_Stats.ShEvaluationTimeMs = std::chrono::duration<double, std::milli>(tShEnd - tShStart).count();
    } else {
        m_Stats.ShEvaluationTimeMs = 0.0;
    }

    // 7. Sort back-to-front for correct alpha blending
    auto tSortStart = std::chrono::high_resolution_clock::now();

    if (m_SorterBackend == SorterBackend::StdSort) {
        std::sort(s_SortList.begin(), s_SortList.end(), [](const SortRecord& a, const SortRecord& b) noexcept {
            return a.Depth > b.Depth;
        });
        auto tSortEnd = std::chrono::high_resolution_clock::now();
        m_Stats.PureSortTimeMs = std::chrono::duration<double, std::milli>(tSortEnd - tSortStart).count();
        m_Stats.SortTimeMs = std::chrono::duration<double, std::milli>(tSortEnd - tStart).count();
        m_Stats.VisibleSplats = s_SortList.size();
    } else {
        m_RadixScratch.EnsureCapacity(visibleCount);

        if (m_SorterBackend == SorterBackend::SingleThreadedRadix) {
            RadixSortLSD(m_RadixItems.data(), m_RadixScratch.Data(), visibleCount);
        } else {
            if (!m_ThreadPool) {
                m_ThreadPool = std::make_unique<NexusThreadPool>();
            }
            ParallelRadixSortLSD(m_RadixItems.data(), m_RadixScratch.Data(), visibleCount,
                                 *m_ThreadPool, m_RadixWorkerCount);
        }
        auto tSortEnd = std::chrono::high_resolution_clock::now();
        m_Stats.PureSortTimeMs = std::chrono::duration<double, std::milli>(tSortEnd - tSortStart).count();
        m_Stats.SortTimeMs = std::chrono::duration<double, std::milli>(tSortEnd - tStart).count();
        m_Stats.VisibleSplats = visibleCount;
    }

    // 8. Stream instance data to GPU buffer reusing preallocated VBO memory
    auto tUploadStart = std::chrono::high_resolution_clock::now();

    m_InstanceData.resize(m_Stats.VisibleSplats);
    if (m_SorterBackend == SorterBackend::StdSort) {
        for (size_t i = 0; i < m_Stats.VisibleSplats; ++i) {
            m_InstanceData[i] = s_SortList[i].Instance;
        }
    } else {
        auto gatherRange = [&](size_t start, size_t end) {
            for (size_t i = start; i < end; ++i) {
                if (i + 8 < end) {
                    HELA_PREFETCH_READ(&m_UnsortedInstances[m_RadixItems[i + 8].Index]);
                }
                m_InstanceData[i] = m_UnsortedInstances[m_RadixItems[i].Index];
            }
        };

        if (m_ThreadPool && workers > 1 && m_Stats.VisibleSplats >= 2048) {
            constexpr size_t kGatherBuckets = 64;
            std::atomic<size_t> nextGatherBucket{ 0 };
            m_ThreadPool->Run(workers, [&](size_t, size_t) {
                while (true) {
                    size_t b = nextGatherBucket.fetch_add(1, std::memory_order_relaxed);
                    if (b >= kGatherBuckets) break;
                    size_t start = (b * m_Stats.VisibleSplats) / kGatherBuckets;
                    size_t end   = ((b + 1) * m_Stats.VisibleSplats) / kGatherBuckets;
                    gatherRange(start, end);
                }
            });
        } else {
            gatherRange(0, m_Stats.VisibleSplats);
        }
    }

    auto tUploadEnd = std::chrono::high_resolution_clock::now();
    m_Stats.UploadTimeMs = std::chrono::duration<double, std::milli>(tUploadEnd - tUploadStart).count();
}

void GLGaussianRasterizer::Render(const RasterizerCamera& camera) {
    if (!m_Initialized || m_Stats.VisibleSplats == 0 || camera.ViewportWidth <= 0 || camera.ViewportHeight <= 0) {
        m_Stats.RenderTimeMs = 0.0;
        m_Stats.GpuRenderTimeMs = 0.0;
        return;
    }

    auto tRenderStart = std::chrono::high_resolution_clock::now();

    // Check asynchronous GPU timer query from previous frame (non-blocking)
    if (m_GpuTimerQueries[0] != 0 && m_QueryInFlight) {
        uint32_t prevIndex = 1 - m_CurrentQueryIndex;
        GLint available = 0;
        glGetQueryObjectiv(m_GpuTimerQueries[prevIndex], GL_QUERY_RESULT_AVAILABLE, &available);
        if (available) {
            GLuint64 timeNs = 0;
            glGetQueryObjectui64v(m_GpuTimerQueries[prevIndex], GL_QUERY_RESULT, &timeNs);
            m_Stats.GpuRenderTimeMs = static_cast<double>(timeNs) * 1e-6;
        }
    }

    // RAII state guard saves incoming GL state and guarantees exact restoration on scope exit
    GLStateGuard stateGuard;

    // Depth test against existing geometry (UE5 Manny, environment meshes) without writing depth
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    // Calibrated alpha blending to prevent over-saturation / HDR blowout
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Begin GPU hardware timer query for current draw invocation
    if (m_GpuTimerQueries[0] != 0) {
        glBeginQuery(GL_TIME_ELAPSED, m_GpuTimerQueries[m_CurrentQueryIndex]);
    }

    if (m_PrimitiveMode == RasterizerPrimitive::InstancedQuad) {
        glUseProgram(m_QuadProgram);
        glUniform2f(m_LocQuadViewportSize, static_cast<float>(camera.ViewportWidth), static_cast<float>(camera.ViewportHeight));

        glBindVertexArray(m_QuadVAO);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(m_Stats.VisibleSplats));
        glBindVertexArray(0);
    } else {
        glEnable(GL_PROGRAM_POINT_SIZE);
        glUseProgram(m_PointProgram);
        glUniform2f(m_LocPointViewportSize, static_cast<float>(camera.ViewportWidth), static_cast<float>(camera.ViewportHeight));

        glBindVertexArray(m_PointVAO);
        glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(m_Stats.VisibleSplats));
        glBindVertexArray(0);
        glDisable(GL_PROGRAM_POINT_SIZE);
    }

    // End GPU hardware timer query
    if (m_GpuTimerQueries[0] != 0) {
        glEndQuery(GL_TIME_ELAPSED);
        m_QueryInFlight = true;
        m_CurrentQueryIndex = 1 - m_CurrentQueryIndex;
    }

    auto tRenderEnd = std::chrono::high_resolution_clock::now();
    m_Stats.RenderTimeMs = std::chrono::duration<double, std::milli>(tRenderEnd - tRenderStart).count();
    m_Stats.TotalCpuTimeMs = m_Stats.ProjectionTimeMs + m_Stats.ShEvaluationTimeMs + m_Stats.PureSortTimeMs + m_Stats.UploadTimeMs + m_Stats.RenderTimeMs;
    m_Stats.TotalFrameTimeMs = m_Stats.SortTimeMs + m_Stats.UploadTimeMs + m_Stats.RenderTimeMs;
}

} // namespace Hela::NEXUS
