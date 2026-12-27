#include "GaussianSplatting.h"
#include "../Core/Log.h"
#include "../Physics/PhysicsEngine.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace Hela {

// Embedded GLSL fallback shaders to guarantee standalone execution
static const char* s_FallbackVertexShader = R"(#version 330 core
layout (location = 0) in vec2 aQuadCorner;
layout (location = 1) in vec4 aScreenPosRadius;
layout (location = 2) in vec4 aConic;
layout (location = 3) in vec4 aColorAlpha;

uniform vec2 uViewportSize;

out vec2 vOffsetPixels;
out vec3 vConic;
out vec4 vColorAlpha;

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
    vConic = aConic.xyz;
    vColorAlpha = aColorAlpha;
}
)";

static const char* s_FallbackFragmentShader = R"(#version 330 core
in vec2 vOffsetPixels;
in vec3 vConic;
in vec4 vColorAlpha;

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

    if (alpha < 0.01) {
        discard;
    }

    FragColor = vec4(vColorAlpha.rgb, alpha);
}
)";

// =============================================================================
// GaussianSplatModel Implementation
// =============================================================================

void GaussianSplatModel::ComputeCovariances() {
    Covariances.resize(Gaussians.size());
    BoundingBoxMin = { 1e9f,  1e9f,  1e9f};
    BoundingBoxMax = {-1e9f, -1e9f, -1e9f};

    float minY = 1e9f;

    for (size_t i = 0; i < Gaussians.size(); ++i) {
        const auto& g = Gaussians[i];

        // Update bounds
        BoundingBoxMin.x = std::min(BoundingBoxMin.x, g.Position.x);
        BoundingBoxMin.y = std::min(BoundingBoxMin.y, g.Position.y);
        BoundingBoxMin.z = std::min(BoundingBoxMin.z, g.Position.z);

        BoundingBoxMax.x = std::max(BoundingBoxMax.x, g.Position.x);
        BoundingBoxMax.y = std::max(BoundingBoxMax.y, g.Position.y);
        BoundingBoxMax.z = std::max(BoundingBoxMax.z, g.Position.z);

        minY = std::min(minY, g.Position.y);

        // Convert normalized quaternion into 3x3 rotation matrix R
        Quat q = g.Rotation.Normalized();
        float r00 = 1.0f - 2.0f * (q.y * q.y + q.z * q.z);
        float r01 = 2.0f * (q.x * q.y - q.w * q.z);
        float r02 = 2.0f * (q.x * q.z + q.w * q.y);

        float r10 = 2.0f * (q.x * q.y + q.w * q.z);
        float r11 = 1.0f - 2.0f * (q.x * q.x + q.z * q.z);
        float r12 = 2.0f * (q.y * q.z - q.w * q.x);

        float r20 = 2.0f * (q.x * q.z - q.w * q.y);
        float r21 = 2.0f * (q.y * q.z + q.w * q.x);
        float r22 = 1.0f - 2.0f * (q.x * q.x + q.y * q.y);

        // M = R * S (where S is diagonal scale)
        float m00 = r00 * g.Scale.x, m01 = r01 * g.Scale.y, m02 = r02 * g.Scale.z;
        float m10 = r10 * g.Scale.x, m11 = r11 * g.Scale.y, m12 = r12 * g.Scale.z;
        float m20 = r20 * g.Scale.x, m21 = r21 * g.Scale.y, m22 = r22 * g.Scale.z;

        // Sigma = M * M^T (symmetric 3x3 covariance)
        Covariance3D cov;
        cov.c00 = m00 * m00 + m01 * m01 + m02 * m02;
        cov.c01 = m00 * m10 + m01 * m11 + m02 * m12;
        cov.c02 = m00 * m20 + m01 * m21 + m02 * m22;
        cov.c11 = m10 * m10 + m11 * m11 + m12 * m12;
        cov.c12 = m10 * m20 + m11 * m21 + m12 * m22;
        cov.c22 = m20 * m20 + m21 * m21 + m22 * m22;

        Covariances[i] = cov;
    }

    GroundHeight = (minY < 1e8f) ? minY : 0.0f;
}

void GaussianSplatModel::GenerateProceduralDemoScene(size_t count) {
    Gaussians.clear();
    Gaussians.reserve(count + 200);

    // 1. Procedural Photorealistic Plaza Floor (cobblestone splats)
    int floorGrid = 30;
    float spacing = 0.28f;
    float startOffset = -(floorGrid * spacing) * 0.5f;

    for (int z = 0; z < floorGrid; ++z) {
        for (int x = 0; x < floorGrid; ++x) {
            RawGaussian g;
            float px = startOffset + x * spacing + (((x ^ z) % 5) - 2) * 0.02f;
            float pz = startOffset + z * spacing + (((x * 7 + z) % 5) - 2) * 0.02f;
            float py = 0.0f;

            g.Position = { px, py, pz };
            g.Scale = { 0.13f, 0.02f, 0.13f }; // Crisp cobblestone splats
            g.Rotation = Quat::FromAxisAngle({0.0f, 1.0f, 0.0f}, static_cast<float>((x * 37 + z * 13) % 360) * (PI / 180.0f));
            g.Opacity = 0.88f;

            // Varied natural stone palette (slate gray to warm cobblestone)
            float stoneVar = static_cast<float>((x * 17 + z * 31) % 100) / 100.0f;
            g.Color = Vec3(0.38f + 0.12f * stoneVar, 0.36f + 0.10f * stoneVar, 0.33f + 0.08f * stoneVar);

            Gaussians.push_back(g);
        }
    }

    // 2. Classical Columns / Pillars around the perimeter
    float pillarRadius = (floorGrid * spacing) * 0.42f;
    const int numPillars = 8;
    for (int p = 0; p < numPillars; ++p) {
        float angle = (static_cast<float>(p) / numPillars) * 2.0f * PI;
        float cx = std::cos(angle) * pillarRadius;
        float cz = std::sin(angle) * pillarRadius;

        for (int h = 0; h < 20; ++h) {
            RawGaussian g;
            float py = 0.1f + h * 0.18f;
            g.Position = { cx, py, cz };
            g.Scale = { 0.10f, 0.08f, 0.10f };
            g.Rotation = Quat::Identity();
            g.Opacity = 0.85f;
            g.Color = Vec3(0.66f, 0.64f, 0.60f); // Classical aged marble
            Gaussians.push_back(g);
        }
    }

    // 3. Central Relic / Antique Bronze Altar
    for (int a = 0; a < 32; ++a) {
        float theta = (static_cast<float>(a) / 32.0f) * 2.0f * PI;
        float rad = 1.0f + 0.2f * std::sin(theta * 3.0f);
        RawGaussian g;
        g.Position = { std::cos(theta) * rad, 0.25f + (a % 4) * 0.15f, std::sin(theta) * rad };
        g.Scale = { 0.08f, 0.08f, 0.08f };
        g.Rotation = Quat::Identity();
        g.Opacity = 0.85f;
        g.Color = Vec3(0.72f, 0.52f, 0.18f); // Antique bronze / gold
        Gaussians.push_back(g);
    }

    // 4. Perimeter Garden Foliage
    for (int f = 0; f < 48; ++f) {
        float angle = (static_cast<float>(f) / 48.0f) * 2.0f * PI;
        float frad = pillarRadius + 0.8f + (f % 3) * 0.2f;
        RawGaussian g;
        g.Position = { std::cos(angle) * frad, 0.15f + (f % 5) * 0.06f, std::sin(angle) * frad };
        g.Scale = { 0.12f, 0.10f, 0.12f };
        g.Rotation = Quat::Identity();
        g.Opacity = 0.85f;
        g.Color = Vec3(0.18f, 0.42f, 0.15f); // Garden green
        Gaussians.push_back(g);
    }

    ComputeCovariances();
    Logger::Log(LogLevel::Success, "[3DGS] Procedural demo splat scene generated with " + std::to_string(Gaussians.size()) + " splats.");
}

bool GaussianSplatModel::LoadFromPLY(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        Logger::Log(LogLevel::Warning, "[3DGS] Could not open PLY file: " + path);
        return false;
    }

    std::string line;
    std::getline(file, line);
    if (line.rfind("ply", 0) != 0) {
        Logger::Log(LogLevel::Error, "[3DGS] Invalid PLY file header: " + path);
        return false;
    }

    size_t vertexCount = 0;
    bool isBinaryLittleEndian = false;

    struct Property {
        std::string name;
        std::string type;
        size_t size = 4;
        size_t offset = 0;
    };

    std::vector<Property> properties;
    size_t currentStride = 0;

    int posXOffset = -1, posYOffset = -1, posZOffset = -1;
    int scaleXOffset = -1, scaleYOffset = -1, scaleZOffset = -1;
    int rotWOffset = -1, rotXOffset = -1, rotYOffset = -1, rotZOffset = -1;
    int opacityOffset = -1;
    int shDc0Offset = -1, shDc1Offset = -1, shDc2Offset = -1;
    int redOffset = -1, greenOffset = -1, blueOffset = -1;

    while (std::getline(file, line)) {
        // Strip carriage returns if present
        if (!line.empty() && line.back() == '\r') line.pop_back();

        if (line.rfind("format binary_little_endian", 0) == 0) {
            isBinaryLittleEndian = true;
        } else if (line.rfind("element vertex", 0) == 0) {
            std::istringstream ss(line);
            std::string dummy1, dummy2;
            ss >> dummy1 >> dummy2 >> vertexCount;
        } else if (line.rfind("property", 0) == 0) {
            std::istringstream ss(line);
            std::string dummy, type, name;
            ss >> dummy >> type >> name;

            size_t size = 4;
            if (type == "float" || type == "int") size = 4;
            else if (type == "double") size = 8;
            else if (type == "uchar" || type == "uint8" || type == "char") size = 1;
            else if (type == "short" || type == "ushort") size = 2;

            Property prop{ name, type, size, currentStride };
            if (name == "x") posXOffset = static_cast<int>(currentStride);
            else if (name == "y") posYOffset = static_cast<int>(currentStride);
            else if (name == "z") posZOffset = static_cast<int>(currentStride);
            else if (name == "scale_0") scaleXOffset = static_cast<int>(currentStride);
            else if (name == "scale_1") scaleYOffset = static_cast<int>(currentStride);
            else if (name == "scale_2") scaleZOffset = static_cast<int>(currentStride);
            else if (name == "rot_0") rotWOffset = static_cast<int>(currentStride);
            else if (name == "rot_1") rotXOffset = static_cast<int>(currentStride);
            else if (name == "rot_2") rotYOffset = static_cast<int>(currentStride);
            else if (name == "rot_3") rotZOffset = static_cast<int>(currentStride);
            else if (name == "opacity") opacityOffset = static_cast<int>(currentStride);
            else if (name == "f_dc_0") shDc0Offset = static_cast<int>(currentStride);
            else if (name == "f_dc_1") shDc1Offset = static_cast<int>(currentStride);
            else if (name == "f_dc_2") shDc2Offset = static_cast<int>(currentStride);
            else if (name == "red") redOffset = static_cast<int>(currentStride);
            else if (name == "green") greenOffset = static_cast<int>(currentStride);
            else if (name == "blue") blueOffset = static_cast<int>(currentStride);

            properties.push_back(prop);
            currentStride += size;
        } else if (line == "end_header") {
            break;
        }
    }

    if (!isBinaryLittleEndian || vertexCount == 0 || posXOffset < 0 || posYOffset < 0 || posZOffset < 0) {
        Logger::Log(LogLevel::Error, "[3DGS] Unsupported or invalid PLY structure: " + path);
        return false;
    }

    FilePath = path;
    Gaussians.resize(vertexCount);

    std::vector<uint8_t> buffer(currentStride * vertexCount);
    file.read(reinterpret_cast<char*>(buffer.data()), buffer.size());

    constexpr float SH_C0 = 0.28209479177387814f;

    for (size_t i = 0; i < vertexCount; ++i) {
        const uint8_t* record = buffer.data() + (i * currentStride);
        RawGaussian& g = Gaussians[i];

        // 1. Position
        std::memcpy(&g.Position.x, record + posXOffset, 4);
        std::memcpy(&g.Position.y, record + posYOffset, 4);
        std::memcpy(&g.Position.z, record + posZOffset, 4);

        // 2. Scale (exp decoded from log-space)
        if (scaleXOffset >= 0 && scaleYOffset >= 0 && scaleZOffset >= 0) {
            float sx, sy, sz;
            std::memcpy(&sx, record + scaleXOffset, 4);
            std::memcpy(&sy, record + scaleYOffset, 4);
            std::memcpy(&sz, record + scaleZOffset, 4);
            g.Scale = { std::exp(sx), std::exp(sy), std::exp(sz) };
        } else {
            g.Scale = { 0.05f, 0.05f, 0.05f };
        }

        // 3. Rotation (quaternion)
        if (rotWOffset >= 0 && rotXOffset >= 0 && rotYOffset >= 0 && rotZOffset >= 0) {
            float qw, qx, qy, qz;
            std::memcpy(&qw, record + rotWOffset, 4);
            std::memcpy(&qx, record + rotXOffset, 4);
            std::memcpy(&qy, record + rotYOffset, 4);
            std::memcpy(&qz, record + rotZOffset, 4);
            g.Rotation = Quat(qw, qx, qy, qz).Normalized();
        } else {
            g.Rotation = Quat::Identity();
        }

        // 4. Opacity (sigmoid decoded from logit)
        if (opacityOffset >= 0) {
            float rawOp;
            std::memcpy(&rawOp, record + opacityOffset, 4);
            g.Opacity = 1.0f / (1.0f + std::exp(-rawOp));
        } else {
            g.Opacity = 1.0f;
        }

        // 5. Color (SH Degree 0 or raw RGB)
        if (shDc0Offset >= 0 && shDc1Offset >= 0 && shDc2Offset >= 0) {
            float dc0, dc1, dc2;
            std::memcpy(&dc0, record + shDc0Offset, 4);
            std::memcpy(&dc1, record + shDc1Offset, 4);
            std::memcpy(&dc2, record + shDc2Offset, 4);
            g.Color.x = std::clamp(0.5f + SH_C0 * dc0, 0.0f, 1.0f);
            g.Color.y = std::clamp(0.5f + SH_C0 * dc1, 0.0f, 1.0f);
            g.Color.z = std::clamp(0.5f + SH_C0 * dc2, 0.0f, 1.0f);
        } else if (redOffset >= 0 && greenOffset >= 0 && blueOffset >= 0) {
            uint8_t r = record[redOffset];
            uint8_t g_val = record[greenOffset];
            uint8_t b = record[blueOffset];
            g.Color = { r / 255.0f, g_val / 255.0f, b / 255.0f };
        } else {
            g.Color = { 1.0f, 1.0f, 1.0f };
        }
    }

    ComputeCovariances();
    Logger::Log(LogLevel::Success, "[3DGS] Successfully parsed " + std::to_string(vertexCount) + " splats from: " + path);
    return true;
}

// =============================================================================
// GaussianSplatSystem Implementation
// =============================================================================

GaussianSplatSystem::~GaussianSplatSystem() {
    Shutdown();
}

bool GaussianSplatSystem::Initialize() {
    if (!CompileShaders()) {
        Logger::Log(LogLevel::Error, "[3DGS] Failed to compile Gaussian Splat shaders.");
        return false;
    }
    InitGLBuffers();
    Logger::Log(LogLevel::Success, "[3DGS] 3D Gaussian Splatting + PBR Hybrid System Initialized.");
    return true;
}

void GaussianSplatSystem::Shutdown() {
    if (m_InstanceVBO) { glDeleteBuffers(1, &m_InstanceVBO); m_InstanceVBO = 0; }
    if (m_QuadVBO) { glDeleteBuffers(1, &m_QuadVBO); m_QuadVBO = 0; }
    if (m_VAO) { glDeleteVertexArrays(1, &m_VAO); m_VAO = 0; }
    if (m_ShaderProgram) { glDeleteProgram(m_ShaderProgram); m_ShaderProgram = 0; }
    m_ModelCache.clear();
}

void GaussianSplatSystem::InvalidateCache(const std::string& path) {
    if (path.empty()) {
        m_ModelCache.clear();
    } else {
        m_ModelCache.erase(path);
    }
}

bool GaussianSplatSystem::CompileShaders() {
    // Try to load shader from assets/shaders/ if file exists; otherwise use robust fallback strings
    auto loadShaderSource = [](const std::string& path, const char* fallback) -> std::string {
        std::ifstream f(path);
        if (f.is_open()) {
            std::stringstream ss;
            ss << f.rdbuf();
            return ss.str();
        }
        return std::string(fallback);
    };

    std::string vsSrc = loadShaderSource("assets/shaders/gaussian_splat_vertex.glsl", s_FallbackVertexShader);
    std::string fsSrc = loadShaderSource("assets/shaders/gaussian_splat_fragment.glsl", s_FallbackFragmentShader);

    const char* vsCStr = vsSrc.c_str();
    const char* fsCStr = fsSrc.c_str();

    auto checkCompile = [](GLuint shader, const char* name) -> bool {
        GLint success;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
        if (!success) {
            char log[1024];
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            Logger::Log(LogLevel::Error, std::string("[3DGS Shader] ") + name + " error:\n" + log);
            return false;
        }
        return true;
    };

    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vsCStr, nullptr);
    glCompileShader(vs);
    if (!checkCompile(vs, "Vertex")) { glDeleteShader(vs); return false; }

    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fsCStr, nullptr);
    glCompileShader(fs);
    if (!checkCompile(fs, "Fragment")) { glDeleteShader(vs); glDeleteShader(fs); return false; }

    m_ShaderProgram = glCreateProgram();
    glAttachShader(m_ShaderProgram, vs);
    glAttachShader(m_ShaderProgram, fs);
    glLinkProgram(m_ShaderProgram);

    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = 0;
    glGetProgramiv(m_ShaderProgram, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[1024];
        glGetProgramInfoLog(m_ShaderProgram, sizeof(log), nullptr, log);
        Logger::Log(LogLevel::Error, std::string("[3DGS Shader Link Error]: ") + log);
        return false;
    }

    m_LocViewportSize = glGetUniformLocation(m_ShaderProgram, "uViewportSize");
    return true;
}

void GaussianSplatSystem::InitGLBuffers() {
    // 2D Unit Billboard Quad: 2 triangles [-1, 1]
    static const float quadVertices[] = {
        -1.0f, -1.0f,
         1.0f, -1.0f,
        -1.0f,  1.0f,
        -1.0f,  1.0f,
         1.0f, -1.0f,
         1.0f,  1.0f
    };

    glGenVertexArrays(1, &m_VAO);
    glBindVertexArray(m_VAO);

    // Quad geometry VBO (attribute 0)
    glGenBuffers(1, &m_QuadVBO);
    glBindBuffer(GL_ARRAY_BUFFER, m_QuadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);

    // Per-Instance dynamic VBO (attributes 1, 2, 3)
    glGenBuffers(1, &m_InstanceVBO);
    glBindBuffer(GL_ARRAY_BUFFER, m_InstanceVBO);

    // Preallocate for 64K splats dynamically expandable
    glBufferData(GL_ARRAY_BUFFER, 65536 * sizeof(SplatInstanceData), nullptr, GL_DYNAMIC_DRAW);

    // Attribute 1: ScreenPosRadius (vec4)
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(SplatInstanceData), (void*)offsetof(SplatInstanceData, ScreenPosRadius));
    glVertexAttribDivisor(1, 1);

    // Attribute 2: Conic (vec4)
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(SplatInstanceData), (void*)offsetof(SplatInstanceData, Conic));
    glVertexAttribDivisor(2, 1);

    // Attribute 3: ColorAlpha (vec4)
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(SplatInstanceData), (void*)offsetof(SplatInstanceData, ColorAlpha));
    glVertexAttribDivisor(3, 1);

    glBindVertexArray(0);
}

std::shared_ptr<GaussianSplatModel> GaussianSplatSystem::GetOrLoadModel(const std::string& path) {
    if (path.empty()) return nullptr;

    auto it = m_ModelCache.find(path);
    if (it != m_ModelCache.end()) return it->second;

    auto model = std::make_shared<GaussianSplatModel>();
    if (path == "__demo__" || path == "demo" || path == "default") {
        model->GenerateProceduralDemoScene(5000);
        m_ModelCache[path] = model;
        return model;
    }

    if (model->LoadFromPLY(path)) {
        m_ModelCache[path] = model;
        return model;
    }

    return nullptr;
}

void GaussianSplatSystem::UpdateAndSort(const std::shared_ptr<GaussianSplatModel>& model,
                                      const Mat4& worldTransform,
                                      const Mat4& viewMatrix,
                                      const Mat4& projMatrix,
                                      int viewportW, int viewportH,
                                      float splatScale,
                                      float alphaCutoff) {
    if (!model || model->Gaussians.empty() || viewportW <= 0 || viewportH <= 0) {
        m_VisibleCount = 0;
        m_TotalSplats = 0;
        return;
    }

    m_TotalSplats = model->Gaussians.size();

    // Camera focal lengths in pixels from projection matrix
    const float fx = 0.5f * static_cast<float>(viewportW) * projMatrix.m[0];
    const float fy = 0.5f * static_cast<float>(viewportH) * projMatrix.m[5];

    // Upper 3x3 rotation/scale from world transform
    const float w00 = worldTransform.m[0], w01 = worldTransform.m[4], w02 = worldTransform.m[8];
    const float w10 = worldTransform.m[1], w11 = worldTransform.m[5], w12 = worldTransform.m[9];
    const float w20 = worldTransform.m[2], w21 = worldTransform.m[6], w22 = worldTransform.m[10];

    // Upper 3x3 view matrix rotation rows
    const float v00 = viewMatrix.m[0], v01 = viewMatrix.m[4], v02 = viewMatrix.m[8];
    const float v10 = viewMatrix.m[1], v11 = viewMatrix.m[5], v12 = viewMatrix.m[9];
    const float v20 = viewMatrix.m[2], v21 = viewMatrix.m[6], v22 = viewMatrix.m[10];

    struct SortRecord {
        float Depth;
        SplatInstanceData Data;
    };

    thread_local static std::vector<SortRecord> s_SortList;
    s_SortList.clear();
    s_SortList.reserve(std::min(model->Gaussians.size(), size_t(100000)));

    const float s2 = splatScale * splatScale;
    const size_t count = model->Gaussians.size();

    for (size_t i = 0; i < count; ++i) {
        const auto& g = model->Gaussians[i];
        if (g.Opacity < alphaCutoff) continue;

        // 1. World Position
        Vec3 pWorld = worldTransform.TransformPoint(g.Position);

        // 2. Camera space position: t = View * (pWorld, 1)
        float tx = v00 * pWorld.x + v01 * pWorld.y + v02 * pWorld.z + viewMatrix.m[12];
        float ty = v10 * pWorld.x + v11 * pWorld.y + v12 * pWorld.z + viewMatrix.m[13];
        float tz = v20 * pWorld.x + v21 * pWorld.y + v22 * pWorld.z + viewMatrix.m[14];

        // OpenGL camera looks down -Z: points in front have tz < -0.2f
        float depthDist = -tz;
        if (depthDist <= 0.2f) continue; // Behind camera near plane

        // 3. World 3D Covariance: Sigma_w = W_rot * Sigma_local * W_rot^T * splatScale^2
        const auto& c = model->Covariances[i];
        // Rotate local covariance by world transform
        float m00 = (w00 * c.c00 + w01 * c.c01 + w02 * c.c02) * s2;
        float m01 = (w00 * c.c01 + w01 * c.c11 + w02 * c.c12) * s2;
        float m02 = (w00 * c.c02 + w01 * c.c12 + w02 * c.c22) * s2;
        float m10 = (w10 * c.c00 + w11 * c.c01 + w12 * c.c02) * s2;
        float m11 = (w10 * c.c01 + w11 * c.c11 + w12 * c.c12) * s2;
        float m12 = (w10 * c.c02 + w11 * c.c12 + w12 * c.c22) * s2;
        float m20 = (w20 * c.c00 + w21 * c.c01 + w22 * c.c02) * s2;
        float m21 = (w20 * c.c01 + w21 * c.c11 + w22 * c.c12) * s2;
        float m22 = (w20 * c.c02 + w21 * c.c12 + w22 * c.c22) * s2;

        float sig00 = m00 * w00 + m01 * w01 + m02 * w02;
        float sig01 = m00 * w10 + m01 * w11 + m02 * w12;
        float sig02 = m00 * w20 + m01 * w21 + m02 * w22;
        float sig11 = m10 * w10 + m11 * w11 + m12 * w12;
        float sig12 = m10 * w20 + m11 * w21 + m12 * w22;
        float sig22 = m20 * w20 + m21 * w21 + m22 * w22;

        // 4. View-space Covariance V = V_rot * Sigma_w * V_rot^T
        float t00 = v00 * sig00 + v01 * sig01 + v02 * sig02;
        float t01 = v00 * sig01 + v01 * sig11 + v02 * sig12;
        float t02 = v00 * sig02 + v01 * sig12 + v02 * sig22;
        float t10 = v10 * sig00 + v11 * sig01 + v12 * sig02;
        float t11 = v10 * sig01 + v11 * sig11 + v12 * sig12;
        float t12 = v10 * sig02 + v11 * sig12 + v12 * sig22;
        float t20 = v20 * sig00 + v21 * sig01 + v22 * sig02;
        float t21 = v20 * sig01 + v21 * sig11 + v22 * sig12;
        float t22 = v20 * sig02 + v21 * sig12 + v22 * sig22;

        float V00 = t00 * v00 + t01 * v01 + t02 * v02;
        float V01 = t00 * v10 + t01 * v11 + t02 * v12;
        float V02 = t00 * v20 + t01 * v21 + t02 * v22;
        float V11 = t10 * v10 + t11 * v11 + t12 * v12;
        float V12 = t10 * v20 + t11 * v21 + t12 * v22;
        float V22 = t20 * v20 + t21 * v21 + t22 * v22;

        // 5. Jacobian of perspective projection J (EWA projective transformation)
        float invZ = 1.0f / depthDist;
        float invZ2 = invZ * invZ;
        float J00 = fx * invZ;
        float J02 = -fx * tx * invZ2;
        float J11 = fy * invZ;
        float J12 = -fy * ty * invZ2;

        // 6. 2D Screen Covariance: Sigma' = J * V * J^T (plus 0.3 low-pass anti-aliasing)
        float S00 = J00 * J00 * V00 + 2.0f * J00 * J02 * V02 + J02 * J02 * V22 + 0.3f;
        float S01 = J00 * J11 * V01 + J00 * J12 * V02 + J02 * J11 * V12 + J02 * J12 * V22;
        float S11 = J11 * J11 * V11 + 2.0f * J11 * J12 * V12 + J12 * J12 * V22 + 0.3f;

        // Determinant
        float det = S00 * S11 - S01 * S01;
        if (det <= 0.0001f) continue;

        // Conic coefficients (inverse covariance)
        float invDet = 1.0f / det;
        float conicA = S11 * invDet;
        float conicB = -S01 * invDet;
        float conicC = S00 * invDet;

        // Eigenvalues for bounding radius
        float mid = 0.5f * (S00 + S11);
        float disc = std::max(0.1f, mid * mid - det);
        float lambda1 = mid + std::sqrt(disc);
        float radius = std::clamp(3.0f * std::sqrt(std::max(0.1f, lambda1)), 1.0f, 96.0f);

        if (radius < 1.0f || radius > 1024.0f) continue;

        // Screen coordinates
        float screenX = 0.5f * static_cast<float>(viewportW) + (tx * invZ) * fx;
        float screenY = 0.5f * static_cast<float>(viewportH) - (ty * invZ) * fy;

        // Frustum bounding test
        if (screenX + radius < 0.0f || screenX - radius > static_cast<float>(viewportW) ||
            screenY + radius < 0.0f || screenY - radius > static_cast<float>(viewportH)) {
            continue;
        }

        // NDC Depth calculation for hardware depth buffer testing
        float clipZ = projMatrix.m[10] * tz + projMatrix.m[14];
        float clipW = -tz;
        float ndcZ = clipZ / clipW;

        SortRecord item;
        item.Depth = depthDist;
        item.Data.ScreenPosRadius = Vec4(screenX, screenY, ndcZ, radius);
        item.Data.Conic = Vec4(conicA, conicB, conicC, 0.0f);
        item.Data.ColorAlpha = Vec4(g.Color.x, g.Color.y, g.Color.z, g.Opacity);

        s_SortList.push_back(item);
    }

    // 7. Sort back-to-front for correct alpha blending
    std::sort(s_SortList.begin(), s_SortList.end(), [](const SortRecord& a, const SortRecord& b) {
        return a.Depth > b.Depth;
    });

    m_VisibleCount = s_SortList.size();

    // 8. Copy to instance buffer and upload to GPU
    m_InstanceBuffer.resize(m_VisibleCount);
    for (size_t i = 0; i < m_VisibleCount; ++i) {
        m_InstanceBuffer[i] = s_SortList[i].Data;
    }

    if (glBindBuffer != nullptr && m_InstanceVBO != 0) {
        glBindBuffer(GL_ARRAY_BUFFER, m_InstanceVBO);
        glBufferData(GL_ARRAY_BUFFER, m_InstanceBuffer.size() * sizeof(SplatInstanceData),
                     m_InstanceBuffer.empty() ? nullptr : m_InstanceBuffer.data(), GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }
}

void GaussianSplatSystem::Render(int viewportW, int viewportH) {
    if (m_VisibleCount == 0 || m_ShaderProgram == 0 || m_VAO == 0) return;

    // Enable Depth Testing for occlusion against UE5 Manny & opaque meshes, but disable Depth Mask
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    // Alpha blending: Standard smooth alpha blending to prevent HDR bloom runaway
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glUseProgram(m_ShaderProgram);
    glUniform2f(m_LocViewportSize, static_cast<float>(viewportW), static_cast<float>(viewportH));

    glBindVertexArray(m_VAO);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(m_VisibleCount));
    glBindVertexArray(0);

    // Restore default state
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void GaussianSplatSystem::SyncPhysicsFloor(PhysicsEngine* physics, uint32_t entityID,
                                          const std::shared_ptr<GaussianSplatModel>& model,
                                          const Mat4& worldTransform, float heightOffset) {
    if (!physics || !model) return;

    RigidBody* rb = physics->GetBodyByEntityID(entityID);
    if (!rb) {
        // Create static box collider for the floor
        rb = physics->CreateBody(entityID, BodyType::Static, ColliderShape::Box, 0.0f);
        if (!rb) return;

        Vec3 size = model->BoundingBoxMax - model->BoundingBoxMin;
        float extentX = std::max(size.x * 0.5f, 5.0f);
        float extentZ = std::max(size.z * 0.5f, 5.0f);
        float extentY = 0.5f;

        rb->BoxHalfExtents = { extentX, extentY, extentZ };

        // Position at bottom of bounding box + heightOffset
        Vec3 localFloor = {
            (model->BoundingBoxMin.x + model->BoundingBoxMax.x) * 0.5f,
            model->GroundHeight - extentY + heightOffset,
            (model->BoundingBoxMin.z + model->BoundingBoxMax.z) * 0.5f
        };

        rb->Position = worldTransform.TransformPoint(localFloor);
        rb->Restitution = 0.1f;
        rb->Friction = 0.8f;
        Logger::Log(LogLevel::Success, "[3DGS Physics] Auto-created Jolt static floor collider for scanned scene.");
    }
}

} // namespace Hela
