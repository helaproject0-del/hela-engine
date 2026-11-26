#include "SurfelSystem.h"
#include "../Physics/PhysicsEngine.h"
#include "../Core/AppPaths.h"
#include <fstream>
#include <iostream>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <filesystem>

namespace Hela {

// ============================================================================
// SurfelModel Implementation (.hsurf Binary Format)
// ============================================================================

#pragma pack(push, 1)
struct HSurfHeader {
    char Magic[8] = {'H', 'S', 'U', 'R', 'F', '0', '1', '\0'};
    uint32_t Version = 1;
    uint32_t SurfelCount = 0;
    float BoundingBoxMin[3]{ 1e9f,  1e9f,  1e9f};
    float BoundingBoxMax[3]{-1e9f, -1e9f, -1e9f};
    float Center[3]{0.0f, 0.0f, 0.0f};
    float GroundHeight = 0.0f;
    uint32_t Reserved[4]{0, 0, 0, 0};
};
#pragma pack(pop)

void SurfelModel::ComputeBounds() {
    BoundingBoxMin = { 1e9f,  1e9f,  1e9f};
    BoundingBoxMax = {-1e9f, -1e9f, -1e9f};
    if (Surfels.empty()) {
        Center = {0.0f, 0.0f, 0.0f};
        GroundHeight = 0.0f;
        return;
    }
    for (const auto& s : Surfels) {
        BoundingBoxMin.x = std::min(BoundingBoxMin.x, s.Position.x - s.Radius);
        BoundingBoxMin.y = std::min(BoundingBoxMin.y, s.Position.y - s.Radius);
        BoundingBoxMin.z = std::min(BoundingBoxMin.z, s.Position.z - s.Radius);
        BoundingBoxMax.x = std::max(BoundingBoxMax.x, s.Position.x + s.Radius);
        BoundingBoxMax.y = std::max(BoundingBoxMax.y, s.Position.y + s.Radius);
        BoundingBoxMax.z = std::max(BoundingBoxMax.z, s.Position.z + s.Radius);
    }
    Center = (BoundingBoxMin + BoundingBoxMax) * 0.5f;
    GroundHeight = BoundingBoxMin.y;
}

bool SurfelModel::SaveToHSurf(const std::string& path) const {
    std::filesystem::path dir = std::filesystem::path(path).parent_path();
    if (!dir.empty() && !std::filesystem::exists(dir)) {
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
    }

    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) return false;

    HSurfHeader header{};
    header.SurfelCount = static_cast<uint32_t>(Surfels.size());
    header.BoundingBoxMin[0] = BoundingBoxMin.x;
    header.BoundingBoxMin[1] = BoundingBoxMin.y;
    header.BoundingBoxMin[2] = BoundingBoxMin.z;
    header.BoundingBoxMax[0] = BoundingBoxMax.x;
    header.BoundingBoxMax[1] = BoundingBoxMax.y;
    header.BoundingBoxMax[2] = BoundingBoxMax.z;
    header.Center[0] = Center.x;
    header.Center[1] = Center.y;
    header.Center[2] = Center.z;
    header.GroundHeight = GroundHeight;

    out.write(reinterpret_cast<const char*>(&header), sizeof(header));
    if (!Surfels.empty()) {
        out.write(reinterpret_cast<const char*>(Surfels.data()), Surfels.size() * sizeof(Surfel));
    }
    return out.good();
}

bool SurfelModel::LoadFromHSurf(const std::string& path) {
    FilePath = path;
    Surfels.clear();
    Loaded = false;

    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return false;

    HSurfHeader header{};
    in.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (in.gcount() != sizeof(header)) return false;

    if (std::memcmp(header.Magic, "HSURF01", 7) != 0) {
        return false;
    }

    BoundingBoxMin = {header.BoundingBoxMin[0], header.BoundingBoxMin[1], header.BoundingBoxMin[2]};
    BoundingBoxMax = {header.BoundingBoxMax[0], header.BoundingBoxMax[1], header.BoundingBoxMax[2]};
    Center = {header.Center[0], header.Center[1], header.Center[2]};
    GroundHeight = header.GroundHeight;

    if (header.SurfelCount > 0) {
        Surfels.resize(header.SurfelCount);
        in.read(reinterpret_cast<char*>(Surfels.data()), header.SurfelCount * sizeof(Surfel));
        if (in.gcount() != static_cast<std::streamsize>(header.SurfelCount * sizeof(Surfel))) {
            Surfels.clear();
            return false;
        }
    }

    Loaded = true;
    return true;
}

void SurfelModel::GenerateProceduralRock(size_t count) {
    Surfels.clear();
    Surfels.reserve(count);

    // Procedural weathered Sri Lankan granite boulder with moss patches
    const float kGoldRatio = 1.61803398875f;
    for (size_t i = 0; i < count; ++i) {
        const float theta = 2.0f * 3.14159265f * static_cast<float>(i) / kGoldRatio;
        const float phi = std::acos(1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(count));

        const float nx0 = std::sin(phi) * std::cos(theta);
        const float ny0 = std::cos(phi);
        const float nz0 = std::sin(phi) * std::sin(theta);

        // Perturb radius with organic multi-frequency harmonics
        const float rPerturb = 1.0f
            + 0.18f * std::sin(nx0 * 4.2f + ny0 * 2.5f)
            + 0.10f * std::cos(nz0 * 5.1f + nx0 * 3.7f)
            + 0.05f * std::sin(ny0 * 8.3f + nz0 * 6.9f);

        const Vec3 pos = Vec3(nx0, ny0, nz0) * (rPerturb * 0.95f);
        Vec3 norm = Vec3(nx0, ny0, nz0).Normalized();

        // Color: Weathered dark granite (0.35, 0.33, 0.30) with mossy green top (ny0 > 0.35)
        uint8_t r = 90, g = 86, b = 80;
        uint8_t rough = 190;
        if (ny0 > 0.25f) {
            const float mossNoise = std::sin(pos.x * 6.5f) * std::cos(pos.z * 6.5f);
            if (mossNoise > -0.2f) {
                // Lush velvet green Sri Lankan moss
                r = static_cast<uint8_t>(48 + 12 * mossNoise);
                g = static_cast<uint8_t>(86 + 24 * mossNoise);
                b = static_cast<uint8_t>(38 + 10 * mossNoise);
                rough = 240; // Soft moss is highly rough
            }
        }

        Surfel s{};
        s.Position = pos;
        s.Normal = norm;
        s.Radius = 0.038f;
        s.Color = (static_cast<uint32_t>(255) << 24) |
                  (static_cast<uint32_t>(b) << 16) |
                  (static_cast<uint32_t>(g) << 8) |
                  static_cast<uint32_t>(r);
        s.Roughness = rough;
        s.Metallic = 0;
        s.AO = 255;
        Surfels.push_back(s);
    }
    ComputeBounds();
    Loaded = true;
}

// ============================================================================
// SurfelSystem Implementation (Vulkan & OpenGL Real-Time Instanced Rasterizer)
// ============================================================================

SurfelSystem::~SurfelSystem() {
    Shutdown();
}

bool SurfelSystem::Initialize() {
    if (m_Initialized) return true;
    InitGLBuffers();
    if (glCreateShader != nullptr) {
        CompileShaders();
    }
    m_Initialized = true;
    return true;
}

void SurfelSystem::Shutdown() {
    if (m_QuadVAO) {
        if (glDeleteVertexArrays) glDeleteVertexArrays(1, &m_QuadVAO);
        m_QuadVAO = 0;
    }
    if (m_QuadVBO) {
        if (glDeleteBuffers) glDeleteBuffers(1, &m_QuadVBO);
        m_QuadVBO = 0;
    }
    if (m_InstanceVBO) {
        if (glDeleteBuffers) glDeleteBuffers(1, &m_InstanceVBO);
        m_InstanceVBO = 0;
    }
    if (m_Program) {
        if (glDeleteProgram) glDeleteProgram(m_Program);
        m_Program = 0;
    }
    m_ModelCache.clear();
    m_InstanceBuffer.clear();
    m_Initialized = false;
}

std::shared_ptr<SurfelModel> SurfelSystem::GetOrLoadModel(const std::string& path) {
    if (path.empty()) return nullptr;
    auto it = m_ModelCache.find(path);
    if (it != m_ModelCache.end()) return it->second;

    auto model = std::make_shared<SurfelModel>();
    if (path == "demo" || path == "procedural_rock") {
        model->GenerateProceduralRock(6000);
        model->FilePath = path;
    } else {
        if (!model->LoadFromHSurf(path)) {
            return nullptr;
        }
    }
    m_ModelCache[path] = model;
    return model;
}

void SurfelSystem::InvalidateCache(const std::string& path) {
    if (path.empty()) {
        m_ModelCache.clear();
    } else {
        m_ModelCache.erase(path);
    }
}

void SurfelSystem::InitGLBuffers() {
    if (glGenVertexArrays == nullptr) return;

    // Unit billboard quad vertices in XY [-1..1] with UVs
    static const float kQuadVertices[] = {
        -1.0f, -1.0f, 0.0f,  0.0f, 0.0f,
         1.0f, -1.0f, 0.0f,  1.0f, 0.0f,
         1.0f,  1.0f, 0.0f,  1.0f, 1.0f,
        -1.0f, -1.0f, 0.0f,  0.0f, 0.0f,
         1.0f,  1.0f, 0.0f,  1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f,  0.0f, 1.0f
    };

    glGenVertexArrays(1, &m_QuadVAO);
    glGenBuffers(1, &m_QuadVBO);
    glGenBuffers(1, &m_InstanceVBO);

    glBindVertexArray(m_QuadVAO);

    // Quad geometry (attrib 0: pos, attrib 1: uv)
    glBindBuffer(GL_ARRAY_BUFFER, m_QuadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuadVertices), kQuadVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));

    // Instance attributes
    glBindBuffer(GL_ARRAY_BUFFER, m_InstanceVBO);
    // Attrib 2: WorldPosRadius (vec4)
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(SurfelInstanceData), (void*)offsetof(SurfelInstanceData, WorldPosRadius));
    glVertexAttribDivisor(2, 1);

    // Attrib 3: NormalRough (vec4)
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(SurfelInstanceData), (void*)offsetof(SurfelInstanceData, NormalRough));
    glVertexAttribDivisor(3, 1);

    // Attrib 4: ColorMetalAO (vec4)
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(SurfelInstanceData), (void*)offsetof(SurfelInstanceData, ColorMetalAO));
    glVertexAttribDivisor(4, 1);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

bool SurfelSystem::CompileShaders() {
    if (glCreateShader == nullptr) return false;

    const char* vsSrc = R"(#version 330 core
layout(location = 0) in vec3 a_QuadPos;
layout(location = 1) in vec2 a_QuadUV;

layout(location = 2) in vec4 a_WorldPosRadius;
layout(location = 3) in vec4 a_NormalRough;
layout(location = 4) in vec4 a_ColorMetalAO;

uniform mat4 u_View;
uniform mat4 u_Proj;
uniform vec3 u_CamPos;

out vec2 v_LocalUV;
out vec3 v_WorldPos;
out vec3 v_WorldNormal;
out vec3 v_Albedo;
out float v_Roughness;
out float v_Metallic;

void main() {
    v_LocalUV = a_QuadPos.xy; // [-1..1]
    vec3 N = normalize(a_NormalRough.xyz);
    float radius = a_WorldPosRadius.w;

    // Build local tangent plane (T, B) perpendicular to Normal N
    vec3 up = abs(N.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);

    // Displace quad vertex onto oriented disc plane
    vec3 worldVertex = a_WorldPosRadius.xyz + (T * a_QuadPos.x + B * a_QuadPos.y) * radius;

    v_WorldPos = worldVertex;
    v_WorldNormal = N;
    v_Albedo = a_ColorMetalAO.rgb;
    v_Roughness = a_NormalRough.w;
    v_Metallic = a_ColorMetalAO.w;

    gl_Position = u_Proj * (u_View * vec4(worldVertex, 1.0));
}
)";

    const char* fsSrc = R"(#version 330 core
in vec2 v_LocalUV;
in vec3 v_WorldPos;
in vec3 v_WorldNormal;
in vec3 v_Albedo;
in float v_Roughness;
in float v_Metallic;

uniform vec3 u_CamPos;
uniform vec3 u_SunDir;
uniform vec3 u_SunColor;

out vec4 FragColor;

void main() {
    // Exact disc clipping: discard outside unit circle
    float distSq = dot(v_LocalUV, v_LocalUV);
    if (distSq > 1.0) {
        discard;
    }

    vec3 baseN = normalize(v_WorldNormal);
    vec3 V = normalize(u_CamPos - v_WorldPos);
    if (dot(baseN, V) < 0.0) baseN = -baseN; // Two-sided surfel disc lighting

    // Micro-Facet Curvature: smoothly curve normal toward disc perimeter to eliminate visible facets
    vec3 up = abs(baseN.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 T = normalize(cross(up, baseN));
    vec3 B = cross(baseN, T);
    vec3 N = normalize(baseN + (T * v_LocalUV.x + B * v_LocalUV.y) * 0.38);

    vec3 L = normalize(u_SunDir);
    float ndl = max(0.0, dot(N, L));

    // Specular (Blinn-Phong with microfacet roughness scaling)
    vec3 H = normalize(L + V);
    float ndh = max(0.0, dot(N, H));
    float specPower = mix(24.0, 160.0, 1.0 - v_Roughness);
    float spec = pow(ndh, specPower) * (1.0 - v_Roughness) * 0.65;

    // Ambient sky/ground hemisphere
    float hemi = N.y * 0.5 + 0.5;
    vec3 ambient = mix(vec3(0.06, 0.06, 0.07), vec3(0.18, 0.22, 0.28), hemi);

    // Composite direct PBR lighting
    vec3 lit = v_Albedo * (ambient + u_SunColor * ndl) + u_SunColor * spec;

    // ACES filmic tonemap
    vec3 x = max(vec3(0.0), lit);
    vec3 color = (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);

    FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
)";

    auto compile = [](GLenum type, const char* src) -> GLuint {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[512];
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            std::cerr << "[HELA ERR] Surfel shader compile failed: " << log << std::endl;
            glDeleteShader(s);
            return 0;
        }
        return s;
    };

    GLuint vs = compile(GL_VERTEX_SHADER, vsSrc);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fsSrc);
    if (!vs || !fs) return false;

    m_Program = glCreateProgram();
    glAttachShader(m_Program, vs);
    glAttachShader(m_Program, fs);
    glLinkProgram(m_Program);

    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = 0;
    glGetProgramiv(m_Program, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[512];
        glGetProgramInfoLog(m_Program, sizeof(log), nullptr, log);
        std::cerr << "[HELA ERR] Surfel program link failed: " << log << std::endl;
        glDeleteProgram(m_Program);
        m_Program = 0;
        return false;
    }

    m_LocView = glGetUniformLocation(m_Program, "u_View");
    m_LocProj = glGetUniformLocation(m_Program, "u_Proj");
    m_LocCamPos = glGetUniformLocation(m_Program, "u_CamPos");
    m_LocSunDir = glGetUniformLocation(m_Program, "u_SunDir");
    m_LocSunCol = glGetUniformLocation(m_Program, "u_SunColor");

    return true;
}

void SurfelSystem::UpdateInstances(const std::shared_ptr<SurfelModel>& model,
                                   const Mat4& worldTransform,
                                   const Mat4& viewMatrix,
                                   const Mat4& projMatrix,
                                   float scale,
                                   float radiusMultiplier) {
    if (!model || model->IsEmpty()) return;

    m_TotalSurfels = model->Count();
    m_InstanceBuffer.clear();
    m_InstanceBuffer.reserve(model->Count());

    // 3x3 normal rotation matrix
    const float n00 = worldTransform.m[0], n01 = worldTransform.m[1], n02 = worldTransform.m[2];
    const float n10 = worldTransform.m[4], n11 = worldTransform.m[5], n12 = worldTransform.m[6];
    const float n20 = worldTransform.m[8], n21 = worldTransform.m[9], n22 = worldTransform.m[10];

    for (const auto& s : model->Surfels) {
        // World position
        const Vec3 localP = s.Position * scale;
        const Vec3 worldP = worldTransform.TransformPoint(localP);

        // World normal
        Vec3 worldN{
            s.Normal.x * n00 + s.Normal.y * n10 + s.Normal.z * n20,
            s.Normal.x * n01 + s.Normal.y * n11 + s.Normal.z * n21,
            s.Normal.x * n02 + s.Normal.y * n12 + s.Normal.z * n22
        };
        const float nLen = worldN.Length();
        if (nLen > 1e-5f) worldN = worldN * (1.0f / nLen);
        else worldN = Vec3{0.0f, 1.0f, 0.0f};

        // Linear albedo unpacking
        const float r8 = static_cast<float>(s.Color & 0xFF) / 255.0f;
        const float g8 = static_cast<float>((s.Color >> 8) & 0xFF) / 255.0f;
        const float b8 = static_cast<float>((s.Color >> 16) & 0xFF) / 255.0f;
        const Vec3 albedoLinear{ r8 * r8, g8 * g8, b8 * b8 };

        const float radius = s.Radius * scale * radiusMultiplier;
        const float roughness = static_cast<float>(s.Roughness) / 255.0f;
        const float metallic = static_cast<float>(s.Metallic) / 255.0f;

        SurfelInstanceData inst{};
        inst.WorldPosRadius = Vec4(worldP.x, worldP.y, worldP.z, radius);
        inst.NormalRough = Vec4(worldN.x, worldN.y, worldN.z, roughness);
        inst.ColorMetalAO = Vec4(albedoLinear.x, albedoLinear.y, albedoLinear.z, metallic);

        m_InstanceBuffer.push_back(inst);
    }

    m_VisibleCount = m_InstanceBuffer.size();

    // Stream instance buffer to GPU
    if (m_InstanceVBO && !m_InstanceBuffer.empty() && glBindBuffer != nullptr) {
        glBindBuffer(GL_ARRAY_BUFFER, m_InstanceVBO);
        glBufferData(GL_ARRAY_BUFFER, m_InstanceBuffer.size() * sizeof(SurfelInstanceData),
                     m_InstanceBuffer.data(), GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }
}

void SurfelSystem::Render(int viewportW, int viewportH,
                          const Mat4& viewMatrix,
                          const Mat4& projMatrix,
                          const Vec3& camPos,
                          const Vec3& sunDir,
                          const Vec3& sunColor) {
    if (!m_Program || !m_QuadVAO || m_VisibleCount == 0 || glDrawArraysInstanced == nullptr) return;

    glUseProgram(m_Program);

    if (m_LocView >= 0) glUniformMatrix4fv(m_LocView, 1, GL_FALSE, viewMatrix.m);
    if (m_LocProj >= 0) glUniformMatrix4fv(m_LocProj, 1, GL_FALSE, projMatrix.m);
    if (m_LocCamPos >= 0) glUniform3f(m_LocCamPos, camPos.x, camPos.y, camPos.z);
    if (m_LocSunDir >= 0) glUniform3f(m_LocSunDir, sunDir.x, sunDir.y, sunDir.z);
    if (m_LocSunCol >= 0) glUniform3f(m_LocSunCol, sunColor.x, sunColor.y, sunColor.z);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE); // Solid surfel discs write directly to the Depth Buffer!
    glDisable(GL_CULL_FACE); // Two-sided discs

    glBindVertexArray(m_QuadVAO);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(m_VisibleCount));
    glBindVertexArray(0);

    glUseProgram(0);
}

void SurfelSystem::SyncPhysicsCollider(PhysicsEngine* physics, uint32_t entityID,
                                       const std::shared_ptr<SurfelModel>& model,
                                       const Mat4& worldTransform, float heightOffset) {
    if (!physics || !model || model->IsEmpty()) return;

    const Vec3 bMin = model->BoundingBoxMin;
    const Vec3 bMax = model->BoundingBoxMax;
    const Vec3 center = (bMin + bMax) * 0.5f;
    const Vec3 halfExt = (bMax - bMin) * 0.5f;

    const Vec3 worldCenter = worldTransform.TransformPoint(center + Vec3(0.0f, heightOffset, 0.0f));

    RigidBody* rb = physics->GetBodyByEntityID(entityID);
    if (!rb) {
        rb = physics->CreateBody(entityID, BodyType::Static, ColliderShape::Box, 0.0f);
    }
    if (!rb) return;

    rb->BoxHalfExtents = Vec3(std::max(0.05f, halfExt.x),
                              std::max(0.05f, halfExt.y),
                              std::max(0.05f, halfExt.z));
    rb->Position = worldCenter;
    rb->Restitution = 0.1f;
    rb->Friction = 0.8f;
}

} // namespace Hela
