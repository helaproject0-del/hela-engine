#include "Model.h"
#include <GLFW/glfw3.h>
#include "MeshOptimizer.h"
#include "../Core/PakArchive.h"
#include "../Core/Json.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <unordered_map>
#include <filesystem>
#include <mutex>
#include <iomanip>

#define CGLTF_IMPLEMENTATION
#include "../Vendor/cgltf.h"
#include "../Vendor/ufbx.h"
#include "../Animation/MotoricaSystem.h"

namespace Hela {

namespace {
thread_local bool tl_DeferGPUAndTextures = false;
std::mutex s_ModelCacheMutex;

bool ShouldUploadGLNow() noexcept {
    return !tl_DeferGPUAndTextures &&
           (glfwGetCurrentContext() != nullptr) &&
           (glGenVertexArrays != nullptr) &&
           (glGenBuffers != nullptr) &&
           (glBindVertexArray != nullptr);
}

std::shared_ptr<Texture2D> LoadTexOrDefer(const std::string& path, bool sRGB, std::string& outCachedPath) {
    if (path.empty()) return nullptr;
    outCachedPath = path;
    if (tl_DeferGPUAndTextures) return nullptr;
    return Texture2D::GetOrLoad(path, sRGB);
}

void UploadSubmeshGL(Submesh& sub) {
    if (!ShouldUploadGLNow() || sub.CPUBuffers_Vertices.empty() || sub.CPUBuffers_Indices.empty()) return;
    if (sub.VAO == 0) {
        glGenVertexArrays(1, &sub.VAO);
        glGenBuffers(1, &sub.VBO);
        glGenBuffers(1, &sub.EBO);

        glBindVertexArray(sub.VAO);
        glBindBuffer(GL_ARRAY_BUFFER, sub.VBO);
        glBufferData(GL_ARRAY_BUFFER, sub.CPUBuffers_Vertices.size() * sizeof(ModelVertex),
                     sub.CPUBuffers_Vertices.data(), GL_STATIC_DRAW);

        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sub.EBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, sub.CPUBuffers_Indices.size() * sizeof(uint32_t),
                     sub.CPUBuffers_Indices.data(), GL_STATIC_DRAW);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Position));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Normal));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Color));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, TexCoord));
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Tangent));
        glBindVertexArray(0);
    }

    for (auto& lod : sub.LODs) {
        if (lod.VAO != 0 || lod.Indices.empty()) continue;
        glGenVertexArrays(1, &lod.VAO);
        glGenBuffers(1, &lod.EBO);
        glBindVertexArray(lod.VAO);
        glBindBuffer(GL_ARRAY_BUFFER, sub.VBO);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, lod.EBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, lod.Indices.size() * sizeof(uint32_t),
                     lod.Indices.data(), GL_STATIC_DRAW);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Position));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Normal));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Color));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, TexCoord));
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Tangent));
        glBindVertexArray(0);
    }
}

void UploadSubmeshSkinGL(Submesh& sub) {
    if (glfwGetCurrentContext() == nullptr ||
        glGenBuffers == nullptr || glBindVertexArray == nullptr ||
        glGenTextures == nullptr || glBindTexture == nullptr ||
        glActiveTexture == nullptr || glTexImage2D == nullptr ||
        sub.VAO == 0 || sub.CPUBuffers_SkinInfluences.empty() || sub.SkinClusterCount == 0) {
        return;
    }
    if (sub.SkinInfluenceVBO == 0) {
        glGenBuffers(1, &sub.SkinInfluenceVBO);
        glBindVertexArray(sub.VAO);
        glBindBuffer(GL_ARRAY_BUFFER, sub.SkinInfluenceVBO);
        glBufferData(GL_ARRAY_BUFFER, sub.CPUBuffers_SkinInfluences.size() * sizeof(SkinInfluence),
                     sub.CPUBuffers_SkinInfluences.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(5);
        glVertexAttribIPointer(5, 4, GL_UNSIGNED_INT, sizeof(SkinInfluence), (void*)offsetof(SkinInfluence, JointIndices));
        glEnableVertexAttribArray(6);
        glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, sizeof(SkinInfluence), (void*)offsetof(SkinInfluence, Weights));
        glBindVertexArray(0);
    }
    if (sub.SkinMatrixTexture == 0) {
        if (sub.SkinMatrixData.size() < sub.SkinClusterCount * 16) {
            sub.SkinMatrixData.resize(sub.SkinClusterCount * 16, 0.0f);
            for (size_t c = 0; c < sub.SkinClusterCount; ++c) {
                Mat4 id = Mat4::Identity();
                std::memcpy(&sub.SkinMatrixData[c * 16], id.m, 16 * sizeof(float));
            }
        }
        glGenTextures(1, &sub.SkinMatrixTexture);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, sub.SkinMatrixTexture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 4, static_cast<GLsizei>(sub.SkinClusterCount), 0,
                     GL_RGBA, GL_FLOAT, sub.SkinMatrixData.data());
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

Quat QuatFromMat4(const Mat4& M) noexcept {
    Vec3 c0(M.m[0], M.m[1], M.m[2]);
    Vec3 c1(M.m[4], M.m[5], M.m[6]);
    Vec3 c2(M.m[8], M.m[9], M.m[10]);
    const float l0 = c0.Length(); if (l0 > 1e-6f) c0 = c0 * (1.0f / l0);
    const float l1 = c1.Length(); if (l1 > 1e-6f) c1 = c1 * (1.0f / l1);
    const float l2 = c2.Length(); if (l2 > 1e-6f) c2 = c2 * (1.0f / l2);

    const float m00 = c0.x, m10 = c0.y, m20 = c0.z;
    const float m01 = c1.x, m11 = c1.y, m21 = c1.z;
    const float m02 = c2.x, m12 = c2.y, m22 = c2.z;
    const float trace = m00 + m11 + m22;
    Quat q = Quat::Identity();
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        q = { 0.25f * s, (m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s };
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(std::max(1e-8f, 1.0f + m00 - m11 - m22)) * 2.0f;
        q = { (m21 - m12) / s, 0.25f * s, (m01 + m10) / s, (m02 + m20) / s };
    } else if (m11 > m22) {
        const float s = std::sqrt(std::max(1e-8f, 1.0f + m11 - m00 - m22)) * 2.0f;
        q = { (m02 - m20) / s, (m01 + m10) / s, 0.25f * s, (m12 + m21) / s };
    } else {
        const float s = std::sqrt(std::max(1e-8f, 1.0f + m22 - m00 - m11)) * 2.0f;
        q = { (m10 - m01) / s, (m02 + m20) / s, (m12 + m21) / s, 0.25f * s };
    }
    return q.Normalized();
}

Quat ShortestArcQuat(const Vec3& fromDir, const Vec3& toDir) noexcept {
    const Vec3 a = fromDir.Normalized();
    const Vec3 b = toDir.Normalized();
    const float d = std::clamp(Vec3::Dot(a, b), -1.0f, 1.0f);
    if (d < -0.9999f) {
        Vec3 ortho = Vec3::Cross({0.0f, 1.0f, 0.0f}, a);
        if (ortho.LengthSquared() < 1e-5f) ortho = Vec3::Cross({1.0f, 0.0f, 0.0f}, a);
        return Quat::FromAxisAngle(ortho.Normalized(), 3.1415926535f);
    }
    const Vec3 c = Vec3::Cross(a, b);
    return Quat(1.0f + d, c.x, c.y, c.z).Normalized();
}

uint64_t Fnv1a64(const std::string& s) noexcept {
    uint64_t h = 14695981039346656037ull;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ull;
    }
    return h;
}

bool GetFileStamp(const std::string& path, uint64_t& outSize, int64_t& outMtime) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::exists(path, ec)) return false;
    outSize = static_cast<uint64_t>(fs::file_size(path, ec));
    if (ec) return false;
    auto ft = fs::last_write_time(path, ec);
    if (ec) return false;
    outMtime = static_cast<int64_t>(ft.time_since_epoch().count());
    return true;
}

constexpr char kHMeshMagic[4] = { 'H', 'M', 'S', 'H' };
constexpr uint32_t kHMeshVersion = 13u;

void ComputeSmoothTangentsWithHandedness(std::vector<ModelVertex>& vertices, const std::vector<uint32_t>& indices) {
    if (vertices.empty() || indices.size() < 3) return;
    std::vector<Vec3> accumT(vertices.size(), Vec3(0.0f, 0.0f, 0.0f));
    std::vector<Vec3> accumB(vertices.size(), Vec3(0.0f, 0.0f, 0.0f));

    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const uint32_t i0 = indices[i];
        const uint32_t i1 = indices[i + 1];
        const uint32_t i2 = indices[i + 2];
        if (i0 >= vertices.size() || i1 >= vertices.size() || i2 >= vertices.size()) continue;

        const Vec3& p0 = vertices[i0].Position;
        const Vec3& p1 = vertices[i1].Position;
        const Vec3& p2 = vertices[i2].Position;
        const Vec2& uv0 = vertices[i0].TexCoord;
        const Vec2& uv1 = vertices[i1].TexCoord;
        const Vec2& uv2 = vertices[i2].TexCoord;

        const Vec3 edge1 = p1 - p0;
        const Vec3 edge2 = p2 - p0;
        const float dU1 = uv1.x - uv0.x;
        const float dV1 = uv1.y - uv0.y;
        const float dU2 = uv2.x - uv0.x;
        const float dV2 = uv2.y - uv0.y;

        const float f = dU1 * dV2 - dU2 * dV1;
        if (std::abs(f) > 1e-8f) {
            const float invF = 1.0f / f;
            const Vec3 triT = (edge1 * dV2 - edge2 * dV1) * invF;
            const Vec3 triB = (edge2 * dU1 - edge1 * dU2) * invF;
            accumT[i0] += triT; accumT[i1] += triT; accumT[i2] += triT;
            accumB[i0] += triB; accumB[i1] += triB; accumB[i2] += triB;
        }
    }

    for (size_t v = 0; v < vertices.size(); ++v) {
        Vec3 n = vertices[v].Normal;
        if (n.LengthSquared() > 1e-8f) n = n.Normalized();
        else n = Vec3(0.0f, 1.0f, 0.0f);

        const Vec3 t = accumT[v];
        Vec3 orthoT = t - n * Vec3::Dot(n, t);
        if (orthoT.LengthSquared() < 1e-8f) {
            Vec3 c1 = Vec3::Cross(n, Vec3(0.0f, 0.0f, 1.0f));
            Vec3 c2 = Vec3::Cross(n, Vec3(0.0f, 1.0f, 0.0f));
            orthoT = (c1.LengthSquared() > c2.LengthSquared()) ? c1 : c2;
            vertices[v].Tangent = (orthoT.LengthSquared() > 1e-8f) ? orthoT.Normalized() : Vec3(1.0f, 0.0f, 0.0f);
            vertices[v].TangentSign = 1.0f;
        } else {
            const Vec3 T = orthoT.Normalized();
            vertices[v].Tangent = T;
            vertices[v].TangentSign = (Vec3::Dot(Vec3::Cross(n, T), accumB[v]) < 0.0f) ? -1.0f : 1.0f;
        }
    }
}

bool ContainsAnyLowerToken(const std::string& haystackLower, std::initializer_list<const char*> tokens) {
    if (haystackLower.empty()) return false;
    for (const char* tok : tokens) {
        if (haystackLower.find(tok) != std::string::npos) return true;
    }
    return false;
}

bool ComputeIsFoliageSubmesh(const std::string& matNameLower, const std::string& albedoPathLower,
                             const std::string& meshNameLower, const std::string& modelNameLower,
                             MaterialAlphaMode alphaMode) {
    auto hasNonFoliageGuard = [](const std::string& s) {
        return ContainsAnyLowerToken(s, {
            "bark", "trunk", "stump", "wood", "crate", "metal", "iron", "roof",
            "fence", "chainlink", "wire", "grate", "cable", "lamp", "ammo",
            "cabinet", "glass", "concrete", "brick", "stone", "rock", "plaster",
            "plastic", "rubber", "fabric", "cloth", "leather", "pistol", "rifle",
            "barrel", "cart", "bench", "chair", "table", "shelf", "shelves",
            "suitcase", "radio", "clock", "flashlight", "jerrycan", "generator",
            "searchlight", "camera", "extinguisher",
            "skin", "face", "eye", "hair", "lash", "brow", "mouth", "iris",
            "body", "tops", "bottoms", "shoes"
        });
    };
    if (hasNonFoliageGuard(matNameLower) || hasNonFoliageGuard(albedoPathLower) || hasNonFoliageGuard(meshNameLower)) {
        return false;
    }
    auto hasBotanical = [](const std::string& s) {
        return ContainsAnyLowerToken(s, {
            "leaf", "leaves", "foliage", "fern", "shrub", "bush", "frond",
            "needle", "ivy", "vine", "grass", "weed", "flower", "petal",
            "twig", "canopy", "branch"
        });
    };
    if (hasBotanical(matNameLower) || hasBotanical(albedoPathLower) ||
        hasBotanical(meshNameLower) || hasBotanical(modelNameLower)) {
        return true;
    }
    if (alphaMode == MaterialAlphaMode::Mask) {
        return true;
    }
    return false;
}

void WriteStr(std::ostream& os, const std::string& s) {
    const uint32_t len = static_cast<uint32_t>(s.size());
    os.write(reinterpret_cast<const char*>(&len), sizeof(len));
    if (len > 0) os.write(s.data(), len);
}

bool ReadStr(std::istream& is, std::string& s) {
    uint32_t len = 0;
    if (!is.read(reinterpret_cast<char*>(&len), sizeof(len)) || len > 65536u) return false;
    s.resize(len);
    if (len > 0 && !is.read(s.data(), len)) return false;
    return true;
}
} // namespace

struct IndexTriplet {
    int p = 0;
    int t = 0;
    int n = 0;

    bool operator==(const IndexTriplet& o) const noexcept {
        return p == o.p && t == o.t && n == o.n;
    }
};

struct IndexTripletHash {
    size_t operator()(const IndexTriplet& k) const noexcept {
        size_t h1 = std::hash<int>{}(k.p);
        size_t h2 = std::hash<int>{}(k.t);
        size_t h3 = std::hash<int>{}(k.n);
        return h1 ^ (h2 << 1) ^ (h3 << 2);
    }
};

static void CapMegaSubmeshForRealtime(Submesh& sub,
                                      std::vector<ModelVertex>& vertices,
                                      std::vector<uint32_t>& indices,
                                      const std::string& modelName) {
    if (sub.SkinClusterCount > 0 || vertices.empty() || indices.size() < 3) return;
    const size_t origTris = indices.size() / 3;
    const bool isFoliage = sub.IsFoliage;

    constexpr size_t kMaxFoliageTris = 140000u;
    constexpr size_t kMaxSolidTris   = 85000u;
    const size_t capThreshold = isFoliage ? 160000u : 100000u;
    if (origTris <= capThreshold) return;

    std::vector<uint32_t> reduced;
    if (isFoliage) {
        const float ratio = static_cast<float>(kMaxFoliageTris) / static_cast<float>(origTris);
        reduced = MeshOptimizer::ThinFoliageComponents(vertices, indices, ratio, true);
    } else {
        // For huge opaque 3D-needle/foliage scans (e.g. 5M-tri Intel Sponza ivy/cypress), keep lush 140k-tri components
        if (origTris > 250000u) {
            const float ratio = static_cast<float>(kMaxFoliageTris) / static_cast<float>(origTris);
            reduced = MeshOptimizer::ThinFoliageComponents(vertices, indices, ratio, true);
        } else {
            const float ratio = static_cast<float>(kMaxSolidTris) / static_cast<float>(origTris);
            reduced = MeshOptimizer::SimplifyMesh(vertices, indices, ratio, 0.025f, true);
        }
        // Fallback: if strict border locks prevented simplification, relax border lock
        if (reduced.size() / 3 > capThreshold && origTris <= 250000u) {
            const float ratio = static_cast<float>(kMaxSolidTris) / static_cast<float>(origTris);
            reduced = MeshOptimizer::SimplifyMesh(vertices, indices, ratio, 0.055f, false);
        }
    }

    if (reduced.size() >= 3 && reduced.size() < indices.size()) {
        indices.swap(reduced);
        MeshOptimizer::OptimizeStaticMeshFetch(vertices, indices);
        Model::ComputeSmoothNormals(vertices, indices);
        sub.VertexCount = vertices.size();
        sub.IndexCount = indices.size();
        sub.CPUBuffers_Vertices = vertices;
        sub.CPUBuffers_Indices = indices;
        std::cout << "[HELA OPTIMIZER] Auto-capped mega-submesh '" << modelName << "': "
                  << origTris << " tris -> " << (indices.size() / 3) << " tris ("
                  << vertices.size() << " verts)" << std::endl;
    }
}

static void BuildSubmeshLODs(Submesh& sub, const std::vector<ModelVertex>& vertices, const std::vector<uint32_t>& indices) {
    if (!vertices.empty()) {
        Vec3 sMin(1e9f, 1e9f, 1e9f);
        Vec3 sMax(-1e9f, -1e9f, -1e9f);
        sub.CollisionPositions.resize(vertices.size());
        for (size_t v = 0; v < vertices.size(); ++v) {
            const Vec3& p = vertices[v].Position;
            sub.CollisionPositions[v] = p;
            sMin.x = std::min(sMin.x, p.x);
            sMin.y = std::min(sMin.y, p.y);
            sMin.z = std::min(sMin.z, p.z);
            sMax.x = std::max(sMax.x, p.x);
            sMax.y = std::max(sMax.y, p.y);
            sMax.z = std::max(sMax.z, p.z);
        }
        if (sub.Bounds.max.x <= sub.Bounds.min.x && sub.Bounds.max.y <= sub.Bounds.min.y && sub.Bounds.max.z <= sub.Bounds.min.z) {
            sub.Bounds = { sMin, sMax };
        }
        sub.CollisionIndices = indices;
    }

    if (indices.size() < 2400 || vertices.empty()) return; // Meshes with < 800 triangles do not need LODs

    // Never run triangle decimation on skinned character submeshes
    if (sub.SkinClusterCount > 0) return;

    const bool isFoliage = sub.IsFoliage;

    std::vector<std::vector<uint32_t>> lodIndexBuffers;
    if (isFoliage) {
        // Component-preserving foliage LODs (zero UV warping, zero spiky glitch polygons!)
        if (indices.size() < 4500) return;
        std::vector<ModelVertex> vertsReadOnly = vertices;
        const float foliageRatios[3] = { 0.50f, 0.25f, 0.12f };
        lodIndexBuffers.resize(3);
        for (int lod = 0; lod < 3; ++lod) {
            lodIndexBuffers[lod] = MeshOptimizer::ThinFoliageComponents(vertsReadOnly, indices, foliageRatios[lod], false);
        }
    } else {
        MeshOptimizer::GenerateLODLevels(vertices, indices, lodIndexBuffers);
    }

    // For high-poly submeshes (> 4000 triangles), use a simplified LOD index buffer for fast Jolt MeshShape collision!
    if (indices.size() > 12000 && !lodIndexBuffers.empty()) {
        for (const auto& cand : lodIndexBuffers) {
            if (cand.size() >= 300 && cand.size() <= 12000) {
                sub.CollisionIndices = cand;
                break;
            }
        }
        if (sub.CollisionIndices.size() > 12000 && !lodIndexBuffers[0].empty()) {
            sub.CollisionIndices = lodIndexBuffers[0];
        }
    }

    for (size_t i = 0; i < lodIndexBuffers.size(); ++i) {
        const auto& lodIndices = lodIndexBuffers[i];
        if (lodIndices.empty() || lodIndices.size() >= indices.size()) continue;

        SubmeshLOD lod;
        lod.IndexCount = lodIndices.size();
        lod.TargetRatio = (i == 0) ? 0.50f : ((i == 1) ? 0.25f : 0.10f);
        lod.Indices = lodIndices;

        if (ShouldUploadGLNow()) {
            glGenVertexArrays(1, &lod.VAO);
            glGenBuffers(1, &lod.EBO);

            glBindVertexArray(lod.VAO);
            glBindBuffer(GL_ARRAY_BUFFER, sub.VBO);

            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, lod.EBO);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, lodIndices.size() * sizeof(uint32_t), lodIndices.data(), GL_STATIC_DRAW);

            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Position));
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Normal));
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Color));
            glEnableVertexAttribArray(3);
            glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, TexCoord));
            glEnableVertexAttribArray(4);
            glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Tangent));

            if (sub.SkinInfluenceVBO != 0) {
                glBindBuffer(GL_ARRAY_BUFFER, sub.SkinInfluenceVBO);
                glEnableVertexAttribArray(5);
                glVertexAttribIPointer(5, 4, GL_UNSIGNED_INT, sizeof(SkinInfluence), (void*)offsetof(SkinInfluence, JointIndices));
                glEnableVertexAttribArray(6);
                glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, sizeof(SkinInfluence), (void*)offsetof(SkinInfluence, Weights));
            }

            glBindVertexArray(0);
        }

        sub.LODs.push_back(lod);
    }
}

bool Model::LoadFromOBJ(const std::string& filepath) {
    m_FilePath = filepath;
    m_Name = std::filesystem::path(filepath).stem().string();

    std::ifstream file(filepath);
    if (!file.is_open()) {
        std::cerr << "[HELA ERROR] Failed to open 3D model file: " << filepath << std::endl;
        m_Loaded = false;
        return false;
    }

    std::vector<Vec3> tempPositions;
    std::vector<Vec2> tempUVs;
    std::vector<Vec3> tempNormals;

    std::vector<ModelVertex> uniqueVertices;
    std::vector<uint32_t> indices;
    std::unordered_map<IndexTriplet, uint32_t, IndexTripletHash> vertexCache;

    Vec3 minPos{1e9f, 1e9f, 1e9f};
    Vec3 maxPos{-1e9f, -1e9f, -1e9f};

    auto parseFaceToken = [](const std::string& token, int& outP, int& outT, int& outN) {
        outP = 0; outT = 0; outN = 0;
        size_t slash1 = token.find('/');
        if (slash1 == std::string::npos) {
            try { outP = std::stoi(token); } catch (...) {}
            return;
        }
        try { outP = std::stoi(token.substr(0, slash1)); } catch (...) {}

        size_t slash2 = token.find('/', slash1 + 1);
        if (slash2 == std::string::npos) {
            std::string tStr = token.substr(slash1 + 1);
            if (!tStr.empty()) {
                try { outT = std::stoi(tStr); } catch (...) {}
            }
            return;
        }

        std::string tStr = token.substr(slash1 + 1, slash2 - slash1 - 1);
        if (!tStr.empty()) {
            try { outT = std::stoi(tStr); } catch (...) {}
        }
        std::string nStr = token.substr(slash2 + 1);
        if (!nStr.empty()) {
            try { outN = std::stoi(nStr); } catch (...) {}
        }
    };

    auto resolveIndex = [](int idx, size_t count) -> int {
        if (idx > 0) return idx - 1;
        if (idx < 0) return static_cast<int>(count) + idx;
        return -1;
    };

    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;

        std::stringstream ss(line);
        std::string prefix;
        ss >> prefix;

        if (prefix == "v") {
            Vec3 pos;
            ss >> pos.x >> pos.y >> pos.z;
            tempPositions.push_back(pos);

            minPos.x = std::min(minPos.x, pos.x);
            minPos.y = std::min(minPos.y, pos.y);
            minPos.z = std::min(minPos.z, pos.z);
            maxPos.x = std::max(maxPos.x, pos.x);
            maxPos.y = std::max(maxPos.y, pos.y);
            maxPos.z = std::max(maxPos.z, pos.z);
        } else if (prefix == "vt") {
            Vec2 uv;
            ss >> uv.x >> uv.y;
            tempUVs.push_back(uv);
        } else if (prefix == "vn") {
            Vec3 norm;
            ss >> norm.x >> norm.y >> norm.z;
            tempNormals.push_back(norm.Normalized());
        } else if (prefix == "f") {
            std::vector<IndexTriplet> faceTokens;
            std::string token;
            while (ss >> token) {
                int pRaw = 0, tRaw = 0, nRaw = 0;
                parseFaceToken(token, pRaw, tRaw, nRaw);

                int pIdx = resolveIndex(pRaw, tempPositions.size());
                int tIdx = resolveIndex(tRaw, tempUVs.size());
                int nIdx = resolveIndex(nRaw, tempNormals.size());

                if (pIdx >= 0) {
                    faceTokens.push_back({pIdx, tIdx, nIdx});
                }
            }

            // Triangulate n-gon with Triangle Fan
            if (faceTokens.size() >= 3) {
                for (size_t k = 1; k + 1 < faceTokens.size(); ++k) {
                    IndexTriplet tri[3] = { faceTokens[0], faceTokens[k], faceTokens[k + 1] };

                    for (int i = 0; i < 3; ++i) {
                        const auto& trip = tri[i];
                        auto it = vertexCache.find(trip);
                        if (it != vertexCache.end()) {
                            indices.push_back(it->second);
                        } else {
                            ModelVertex vert;
                            vert.Position = tempPositions[trip.p];
                            vert.TexCoord = (trip.t >= 0 && trip.t < static_cast<int>(tempUVs.size())) ? tempUVs[trip.t] : Vec2(vert.Position.x, vert.Position.z);
                            vert.Normal = (trip.n >= 0 && trip.n < static_cast<int>(tempNormals.size())) ? tempNormals[trip.n] : Vec3(0.0f, 1.0f, 0.0f);
                            vert.Color = Vec3(1.0f, 1.0f, 1.0f);
                            vert.Tangent = Vec3(0.0f, 0.0f, 0.0f);

                            uint32_t newIdx = static_cast<uint32_t>(uniqueVertices.size());
                            uniqueVertices.push_back(vert);
                            vertexCache[trip] = newIdx;
                            indices.push_back(newIdx);
                        }
                    }
                }
            }
        }
    }

    if (uniqueVertices.empty() || indices.empty()) {
        std::cerr << "[HELA ERROR] 3D Model file had no valid triangle geometry: " << filepath << std::endl;
        m_Loaded = false;
        return false;
    }

    // 1. Generate Normals Fallback if missing
    if (tempNormals.empty()) {
        for (size_t i = 0; i < indices.size(); i += 3) {
            uint32_t i0 = indices[i];
            uint32_t i1 = indices[i + 1];
            uint32_t i2 = indices[i + 2];

            Vec3 p0 = uniqueVertices[i0].Position;
            Vec3 p1 = uniqueVertices[i1].Position;
            Vec3 p2 = uniqueVertices[i2].Position;

            Vec3 faceNorm = Vec3::Cross(p1 - p0, p2 - p0).Normalized();
            uniqueVertices[i0].Normal += faceNorm;
            uniqueVertices[i1].Normal += faceNorm;
            uniqueVertices[i2].Normal += faceNorm;
        }

        for (auto& v : uniqueVertices) {
            v.Normal = v.Normal.Normalized();
        }
    }

    // 2. Compute Tangent Vectors and Bitangent Handedness for Tangent-Space Normal Mapping
    ComputeSmoothTangentsWithHandedness(uniqueVertices, indices);
    Model::ComputeSmoothNormals(uniqueVertices, indices);

    // 3. Create GPU OpenGL Buffers + CPU RHI Mirrors
    Submesh submesh;
    submesh.Bounds = {minPos, maxPos};
    submesh.IndexCount = indices.size();
    submesh.VertexCount = uniqueVertices.size();
    submesh.HasIndices = true;
    submesh.CPUBuffers_Vertices = uniqueVertices;
    submesh.CPUBuffers_Indices = indices;

    if (ShouldUploadGLNow()) {
        glGenVertexArrays(1, &submesh.VAO);
        glGenBuffers(1, &submesh.VBO);
        glGenBuffers(1, &submesh.EBO);

        glBindVertexArray(submesh.VAO);

        glBindBuffer(GL_ARRAY_BUFFER, submesh.VBO);
        glBufferData(GL_ARRAY_BUFFER, uniqueVertices.size() * sizeof(ModelVertex), uniqueVertices.data(), GL_STATIC_DRAW);

        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, submesh.EBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint32_t), indices.data(), GL_STATIC_DRAW);

        // Attributes matching HELA Engine Vertex3D layout:
        // Location 0: Position
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Position));

        // Location 1: Normal
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Normal));

        // Location 2: Color
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Color));

        // Location 3: TexCoord
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, TexCoord));

        // Location 4: Tangent + TangentSign (vec4)
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Tangent));

        glBindVertexArray(0);
    }

    BuildSubmeshLODs(submesh, uniqueVertices, indices);
    m_Submeshes.push_back(submesh);
    m_TotalVertices = uniqueVertices.size();
    m_TotalTriangles = indices.size() / 3;
    m_BoundingBox = {minPos, maxPos};
    m_Loaded = true;
    AutoDetectTextures();

    std::cout << "[HELA OK] 3D Model Loaded: '" << m_Name << "' (" << m_TotalTriangles << " Tris, "
              << m_TotalVertices << " Verts) from " << filepath << std::endl;
    return true;
}

void Model::AutoDetectTextures() {
    if (m_TexturesSearched) return;
    m_TexturesSearched = true;

    std::filesystem::path modelPath(m_FilePath);
    std::filesystem::path dir = modelPath.parent_path();
    if (!std::filesystem::exists(dir)) return;

    std::vector<std::filesystem::path> searchDirs = { dir, dir / "textures", dir / "Textures", dir / "tex", dir / "Tex" };
    if (dir.has_parent_path()) {
        searchDirs.push_back(dir.parent_path() / "textures");
    }

    std::filesystem::path albedoPath;
    std::filesystem::path normalPath;
    std::filesystem::path roughnessPath;
    std::filesystem::path metallicPath;
    std::filesystem::path aoPath;
    std::filesystem::path ormPath;
    std::vector<std::filesystem::path> fallbackImages;

    std::string modelStem = modelPath.stem().string();
    std::transform(modelStem.begin(), modelStem.end(), modelStem.begin(), ::tolower);

    for (const auto& d : searchDirs) {
        if (!std::filesystem::exists(d) || !std::filesystem::is_directory(d)) continue;

        for (const auto& entry : std::filesystem::directory_iterator(d)) {
            if (!entry.is_regular_file()) continue;
            std::error_code ec;
            auto fsize = std::filesystem::file_size(entry.path(), ec);
            if (ec || fsize < 512) continue; // Skip corrupted 404 or empty files

            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext != ".jpg" && ext != ".png" && ext != ".jpeg" && ext != ".tga" && ext != ".bmp") continue;

            std::string stem = entry.path().stem().string();
            std::transform(stem.begin(), stem.end(), stem.begin(), ::tolower);

            // Never mistake UI library thumbnails / preview renders for PBR surface textures!
            if (stem.find("_preview") != std::string::npos || stem.find("_thumb") != std::string::npos ||
                stem == "preview" || stem == "thumbnail") {
                continue;
            }

            fallbackImages.push_back(entry.path());
            const bool matchesModelStem = !modelStem.empty() && (stem.find(modelStem) != std::string::npos);

            // Albedo / Diffuse / BaseColor
            if (albedoPath.empty() || matchesModelStem) {
                if (stem.find("basecolor") != std::string::npos || stem.find("albedo") != std::string::npos ||
                    stem.find("diff") != std::string::npos || stem == "image_0" ||
                    stem.find("color") != std::string::npos || stem.find("d_1k") != std::string::npos ||
                    stem == "t_m_sk_mannequin") {
                    if (albedoPath.empty() || matchesModelStem) albedoPath = entry.path();
                }
            }

            // Normal Map
            if (normalPath.empty() || matchesModelStem) {
                if (stem.find("normal") != std::string::npos || stem.find("norm") != std::string::npos ||
                    stem.find("nrm") != std::string::npos || stem == "image_2" ||
                    stem == "t_ue4_mannequin") {
                    if (normalPath.empty() || matchesModelStem) normalPath = entry.path();
                }
            }

            // Packed ORM / ARM
            if (ormPath.empty() || matchesModelStem) {
                if (stem.find("_orm") != std::string::npos || stem.find("_arm") != std::string::npos ||
                    (stem.find("metallic") != std::string::npos && stem.find("roughness") != std::string::npos &&
                     stem.find("_metallic") == std::string::npos && stem.find("_roughness") == std::string::npos)) {
                    if (ormPath.empty() || matchesModelStem) ormPath = entry.path();
                }
            }

            // Separate Roughness
            if (roughnessPath.empty()) {
                if (stem.find("roughness") != std::string::npos || stem.find("rough") != std::string::npos ||
                    stem.find("rgh") != std::string::npos || stem.find("image_1_roughness") != std::string::npos) {
                    roughnessPath = entry.path();
                }
            }

            // Separate Metallic
            if (metallicPath.empty()) {
                if (stem.find("metallic") != std::string::npos || stem.find("metal") != std::string::npos ||
                    stem.find("met") != std::string::npos || stem.find("image_1_metallic") != std::string::npos) {
                    metallicPath = entry.path();
                }
            }

            // Ambient Occlusion
            if (aoPath.empty()) {
                if (stem.find("_ao") != std::string::npos || stem.find("occlusion") != std::string::npos ||
                    stem.find("ambient") != std::string::npos) {
                    aoPath = entry.path();
                }
            }
        }
    }

    // Fallback: If no albedo map matched by name but images exist, take the first non-normal image
    if (albedoPath.empty() && !fallbackImages.empty()) {
        for (const auto& p : fallbackImages) {
            std::string stem = p.stem().string();
            std::transform(stem.begin(), stem.end(), stem.begin(), ::tolower);
            if (stem.find("norm") == std::string::npos && stem.find("rough") == std::string::npos &&
                stem.find("metal") == std::string::npos && stem.find("arm") == std::string::npos &&
                stem.find("orm") == std::string::npos) {
                albedoPath = p;
                break;
            }
        }
    }

    if (!albedoPath.empty()) {
        m_AlbedoMap = LoadTexOrDefer(albedoPath.string(), true, m_CachedAlbedoPath);
    }
    if (!normalPath.empty()) {
        m_NormalMap = LoadTexOrDefer(normalPath.string(), false, m_CachedNormalPath);
    }

    // Load or synthesize packed ORM
    if (!ormPath.empty()) {
        m_RoughnessMap = LoadTexOrDefer(ormPath.string(), false, m_CachedORMPath);
    } else if (!roughnessPath.empty() || !metallicPath.empty() || !aoPath.empty()) {
        if (!tl_DeferGPUAndTextures) {
            m_RoughnessMap = Texture2D::GetOrLoadPackedORM(
                aoPath.empty() ? "" : aoPath.string(),
                roughnessPath.empty() ? "" : roughnessPath.string(),
                metallicPath.empty() ? "" : metallicPath.string()
            );
        } else {
            m_CachedORMPath = !roughnessPath.empty() ? roughnessPath.string()
                             : (!metallicPath.empty() ? metallicPath.string() : aoPath.string());
        }
    }

    if (m_AlbedoMap || !m_CachedAlbedoPath.empty()) {
        m_HasCustomTextures = true;
        for (auto& sub : m_Submeshes) {
            if (!sub.AlbedoMap) sub.AlbedoMap = m_AlbedoMap;
            if (!sub.NormalMap) sub.NormalMap = m_NormalMap;
            if (!sub.ORMMap && (m_RoughnessMap || !m_CachedORMPath.empty())) {
                sub.ORMMap = m_RoughnessMap;
                sub.HasPackedORM = true;
            }
            if (sub.CachedAlbedoPath.empty()) sub.CachedAlbedoPath = m_CachedAlbedoPath;
            if (sub.CachedNormalPath.empty()) sub.CachedNormalPath = m_CachedNormalPath;
            if (sub.CachedORMPath.empty()) sub.CachedORMPath = m_CachedORMPath;
        }
        if (m_AlbedoMap) {
            std::cout << "[HELA MODEL] Auto-detected PBR Textures for '" << m_Name << "': Albedo ("
                      << m_AlbedoMap->GetWidth() << "x" << m_AlbedoMap->GetHeight() << ")"
                      << (m_NormalMap ? " + Normal" : "")
                      << (m_RoughnessMap ? " + Packed ORM" : "") << std::endl;
        }
    }
}

void Model::BindCustomTextures() const {
    auto alb = m_AlbedoMap;
    if (!alb) {
        for (const auto& sub : m_Submeshes) {
            if (sub.AlbedoMap) { alb = sub.AlbedoMap; break; }
        }
    }
    if (alb && alb->GetRendererID() != 0) {
        alb->Bind(0);
    } else {
        auto defWhite = Texture2D::GetDefaultWhite();
        if (defWhite) defWhite->Bind(0);
    }

    auto nrm = m_NormalMap;
    if (!nrm) {
        for (const auto& sub : m_Submeshes) {
            if (sub.NormalMap) { nrm = sub.NormalMap; break; }
        }
    }
    if (nrm && nrm->GetRendererID() != 0) {
        nrm->Bind(1);
    } else {
        auto defNormal = Texture2D::GetDefaultFlatNormal();
        if (defNormal) defNormal->Bind(1);
    }

    auto orm = m_RoughnessMap;
    if (!orm) {
        for (const auto& sub : m_Submeshes) {
            if (sub.ORMMap) { orm = sub.ORMMap; break; }
        }
    }
    if (orm && orm->GetRendererID() != 0) {
        orm->Bind(5);
    }
}

void Model::Draw(unsigned int shaderProgram, int lodLevel, bool preserveExternalTextures) const {
    if (!m_Loaded) return;
    if (glfwGetCurrentContext() == nullptr || glBindVertexArray == nullptr || glDrawElements == nullptr || glDrawArrays == nullptr) {
        return;
    }

    struct CachedDrawLocs {
        GLint skinEnabled = -1;
        GLint skinTexture = -1;
        GLint albedo = -1;
        GLint normal = -1;
        GLint orm = -1;
        GLint useORM = -1;
        GLint isFoliage = -1;
        GLint sssStrength = -1;
        GLint alphaCutoff = -1;
    };
    static std::unordered_map<GLuint, CachedDrawLocs> s_DrawLocCache;

    CachedDrawLocs locs;
    if (shaderProgram != 0 && glGetUniformLocation != nullptr) {
        auto it = s_DrawLocCache.find(shaderProgram);
        if (it == s_DrawLocCache.end()) {
            CachedDrawLocs fresh;
            fresh.skinEnabled = glGetUniformLocation(shaderProgram, "uSkinningEnabled");
            fresh.skinTexture = glGetUniformLocation(shaderProgram, "uSkinMatrixTexture");
            fresh.albedo      = glGetUniformLocation(shaderProgram, "uAlbedoMap");
            fresh.normal      = glGetUniformLocation(shaderProgram, "uNormalMap");
            fresh.orm         = glGetUniformLocation(shaderProgram, "uMetallicRoughnessMap");
            fresh.useORM      = glGetUniformLocation(shaderProgram, "uUseMetallicRoughnessMap");
            fresh.isFoliage   = glGetUniformLocation(shaderProgram, "uIsFoliage");
            fresh.sssStrength = glGetUniformLocation(shaderProgram, "uSSSStrength");
            fresh.alphaCutoff = glGetUniformLocation(shaderProgram, "uAlphaCutoff");
            it = s_DrawLocCache.emplace(shaderProgram, fresh).first;
        }
        locs = it->second;
    }

    const bool modelHasSkin = shaderProgram != 0 && std::any_of(m_Submeshes.begin(), m_Submeshes.end(), [](const Submesh& sub) {
        return sub.SkinMatrixTexture != 0 && sub.SkinClusterCount > 0;
    });
    const GLint skinEnabledLocation = modelHasSkin ? locs.skinEnabled : -1;
    const GLint skinTextureLocation = modelHasSkin ? locs.skinTexture : -1;
    const GLint albedoLocation = locs.albedo;
    const GLint normalLocation = locs.normal;
    const GLint ormLocation = locs.orm;
    const GLint useORMLocation = locs.useORM;
    if (skinTextureLocation >= 0) glUniform1i(skinTextureLocation, 10);
    if (albedoLocation >= 0) glUniform1i(albedoLocation, 0);
    if (normalLocation >= 0) glUniform1i(normalLocation, 1);
    if (ormLocation >= 0) glUniform1i(ormLocation, 5);

    bool boundSubmeshORM = false;
    const bool hasMultipleSubmeshes = m_Submeshes.size() > 1;
    for (const auto& sub : m_Submeshes) {
        const bool subHasOwnTextures = (sub.AlbedoMap != nullptr || sub.NormalMap != nullptr || sub.ORMMap != nullptr);
        if (!preserveExternalTextures || (hasMultipleSubmeshes && subHasOwnTextures)) {
            auto alb = (sub.AlbedoMap && sub.AlbedoMap->GetRendererID() != 0) ? sub.AlbedoMap : m_AlbedoMap;
            auto nrm = (sub.NormalMap && sub.NormalMap->GetRendererID() != 0) ? sub.NormalMap : m_NormalMap;
            auto orm = (sub.ORMMap && sub.ORMMap->GetRendererID() != 0) ? sub.ORMMap : m_RoughnessMap;

            if (alb && alb->GetRendererID() != 0) {
                alb->Bind(0);
            } else if (auto defWhite = Texture2D::GetDefaultWhite()) {
                defWhite->Bind(0);
            }

            if (nrm && nrm->GetRendererID() != 0) {
                nrm->Bind(1);
            } else if (auto flatNorm = Texture2D::GetDefaultFlatNormal()) {
                flatNorm->Bind(1);
            }

            if (useORMLocation >= 0) {
                if (orm && orm->GetRendererID() != 0) {
                    orm->Bind(5);
                    glUniform1f(useORMLocation, 1.0f);
                    boundSubmeshORM = true;
                } else {
                    glUniform1f(useORMLocation, 0.0f);
                }
            }
        }

        const bool hasSkin = sub.SkinMatrixTexture != 0 && sub.SkinClusterCount > 0 && modelHasSkin;
        if (skinEnabledLocation >= 0) glUniform1i(skinEnabledLocation, hasSkin ? 1 : 0);
        if (hasSkin) {
            glActiveTexture(GL_TEXTURE10);
            glBindTexture(GL_TEXTURE_2D, sub.SkinMatrixTexture);
        }

        const bool isFoliageOrDoubleSided = sub.DoubleSided || sub.HasAlphaCutout ||
                                            (sub.AlphaMode != MaterialAlphaMode::Blend && sub.AlbedoMap && sub.AlbedoMap->HasAlphaCutout());
        if (locs.isFoliage >= 0) {
            glUniform1f(locs.isFoliage, sub.IsFoliage ? 1.0f : 0.0f);
        }
        if (locs.sssStrength >= 0) {
            glUniform1f(locs.sssStrength, sub.IsFoliage ? std::max(sub.SSSStrength, 0.35f) : 0.0f);
        }
        if (locs.alphaCutoff >= 0) {
            float cutoff = (sub.AlphaMode == MaterialAlphaMode::Mask && sub.AlphaCutoff > 0.01f) ? sub.AlphaCutoff : 0.0f;
            glUniform1f(locs.alphaCutoff, cutoff);
        }
        GLboolean wasCullEnabled = GL_TRUE;
        if (isFoliageOrDoubleSided && glIsEnabled != nullptr && glDisable != nullptr) {
            wasCullEnabled = glIsEnabled(GL_CULL_FACE);
            if (wasCullEnabled) glDisable(GL_CULL_FACE);
        }

        // Determine VAO and index count for the requested LOD level (both solid QEM & component-preserving foliage LODs)
        unsigned int drawVAO = sub.VAO;
        size_t drawIndexCount = sub.IndexCount;

        if (lodLevel > 0 && !sub.LODs.empty()) {
            size_t lodIdx = static_cast<size_t>(lodLevel - 1); // lod 1 is LODs[0], lod 2 is LODs[1], etc.
            if (lodIdx >= sub.LODs.size()) lodIdx = sub.LODs.size() - 1;
            if (sub.LODs[lodIdx].VAO != 0 && sub.LODs[lodIdx].IndexCount > 0) {
                drawVAO = sub.LODs[lodIdx].VAO;
                drawIndexCount = sub.LODs[lodIdx].IndexCount;
            }
        }

        if (drawVAO == 0) {
            // If upload was deferred or skipped, try uploading now on render thread
            if (const_cast<Submesh&>(sub).VAO == 0 && !sub.CPUBuffers_Vertices.empty()) {
                UploadSubmeshGL(const_cast<Submesh&>(sub));
                UploadSubmeshSkinGL(const_cast<Submesh&>(sub));
                drawVAO = sub.VAO;
                drawIndexCount = sub.IndexCount;
            }
            if (drawVAO == 0) {
                // Never execute glDraw* with VAO 0 in OpenGL core profile
                if (isFoliageOrDoubleSided && wasCullEnabled && glEnable != nullptr) {
                    glEnable(GL_CULL_FACE);
                }
                continue;
            }
        }

        glBindVertexArray(drawVAO);
        if (sub.HasIndices) {
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(drawIndexCount), GL_UNSIGNED_INT, nullptr);
        } else {
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(sub.VertexCount));
        }

        if (isFoliageOrDoubleSided && wasCullEnabled && glEnable != nullptr) {
            glEnable(GL_CULL_FACE);
        }
    }
    if (boundSubmeshORM && useORMLocation >= 0) {
        glUniform1f(useORMLocation, 0.0f);
    }
    if (locs.isFoliage >= 0) glUniform1f(locs.isFoliage, 0.0f);
    if (locs.sssStrength >= 0) glUniform1f(locs.sssStrength, 0.0f);
    if (locs.alphaCutoff >= 0) glUniform1f(locs.alphaCutoff, 0.0f);
    if (skinEnabledLocation >= 0) glUniform1i(skinEnabledLocation, 0);
    if (modelHasSkin) {
        glActiveTexture(GL_TEXTURE10);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
    }
    glBindVertexArray(0);
}

size_t Model::DrawInstanced(unsigned int shaderProgram, int lodLevel, bool preserveExternalTextures,
                            unsigned int instanceVBO, const std::vector<Mat4>& transforms,
                            size_t maxInstancesPerBatch) const {
    if (!m_Loaded || transforms.empty() || instanceVBO == 0) return 0;
    if (glfwGetCurrentContext() == nullptr || glBindVertexArray == nullptr ||
        glDrawElementsInstanced == nullptr || glDrawArraysInstanced == nullptr) {
        return 0;
    }

    struct CachedInstDrawLocs {
        GLint skinEnabled = -1;
        GLint albedo = -1;
        GLint normal = -1;
        GLint orm = -1;
        GLint useORM = -1;
        GLint isFoliage = -1;
        GLint sssStrength = -1;
        GLint alphaCutoff = -1;
    };
    static std::unordered_map<GLuint, CachedInstDrawLocs> s_InstLocCache;

    CachedInstDrawLocs locs;
    if (shaderProgram != 0 && glGetUniformLocation != nullptr) {
        auto it = s_InstLocCache.find(shaderProgram);
        if (it == s_InstLocCache.end()) {
            CachedInstDrawLocs fresh;
            fresh.skinEnabled = glGetUniformLocation(shaderProgram, "uSkinningEnabled");
            fresh.albedo      = glGetUniformLocation(shaderProgram, "uAlbedoMap");
            fresh.normal      = glGetUniformLocation(shaderProgram, "uNormalMap");
            fresh.orm         = glGetUniformLocation(shaderProgram, "uMetallicRoughnessMap");
            fresh.useORM      = glGetUniformLocation(shaderProgram, "uUseMetallicRoughnessMap");
            fresh.isFoliage   = glGetUniformLocation(shaderProgram, "uIsFoliage");
            fresh.sssStrength = glGetUniformLocation(shaderProgram, "uSSSStrength");
            fresh.alphaCutoff = glGetUniformLocation(shaderProgram, "uAlphaCutoff");
            it = s_InstLocCache.emplace(shaderProgram, fresh).first;
        }
        locs = it->second;
    }

    if (locs.skinEnabled >= 0) glUniform1i(locs.skinEnabled, 0);
    if (locs.albedo >= 0) glUniform1i(locs.albedo, 0);
    if (locs.normal >= 0) glUniform1i(locs.normal, 1);
    if (locs.orm >= 0) glUniform1i(locs.orm, 5);

    const size_t totalInstances = transforms.size();
    const size_t batchLimit = std::max<size_t>(maxInstancesPerBatch, 1);
    size_t drawCalls = 0;
    bool boundSubmeshORM = false;
    const bool hasMultipleSubmeshes = m_Submeshes.size() > 1;

    for (const auto& sub : m_Submeshes) {
        const bool subHasOwnTextures = (sub.AlbedoMap != nullptr || sub.NormalMap != nullptr || sub.ORMMap != nullptr);
        if (!preserveExternalTextures || (hasMultipleSubmeshes && subHasOwnTextures)) {
            auto alb = (sub.AlbedoMap && sub.AlbedoMap->GetRendererID() != 0) ? sub.AlbedoMap : m_AlbedoMap;
            auto nrm = (sub.NormalMap && sub.NormalMap->GetRendererID() != 0) ? sub.NormalMap : m_NormalMap;
            auto orm = (sub.ORMMap && sub.ORMMap->GetRendererID() != 0) ? sub.ORMMap : m_RoughnessMap;

            if (alb && alb->GetRendererID() != 0) {
                alb->Bind(0);
            } else if (auto defWhite = Texture2D::GetDefaultWhite()) {
                defWhite->Bind(0);
            }

            if (nrm && nrm->GetRendererID() != 0) {
                nrm->Bind(1);
            } else if (auto flatNorm = Texture2D::GetDefaultFlatNormal()) {
                flatNorm->Bind(1);
            }

            if (locs.useORM >= 0) {
                if (orm && orm->GetRendererID() != 0) {
                    orm->Bind(5);
                    glUniform1f(locs.useORM, 1.0f);
                    boundSubmeshORM = true;
                } else {
                    glUniform1f(locs.useORM, 0.0f);
                }
            }
        }

        const bool isFoliageOrDoubleSided = sub.DoubleSided || sub.HasAlphaCutout ||
                                            (sub.AlphaMode != MaterialAlphaMode::Blend && sub.AlbedoMap && sub.AlbedoMap->HasAlphaCutout());
        if (locs.isFoliage >= 0) glUniform1f(locs.isFoliage, sub.IsFoliage ? 1.0f : 0.0f);
        if (locs.sssStrength >= 0) glUniform1f(locs.sssStrength, sub.IsFoliage ? std::max(sub.SSSStrength, 0.35f) : 0.0f);
        if (locs.alphaCutoff >= 0) {
            float cutoff = (sub.AlphaMode == MaterialAlphaMode::Mask && sub.AlphaCutoff > 0.01f) ? sub.AlphaCutoff : 0.0f;
            glUniform1f(locs.alphaCutoff, cutoff);
        }

        GLboolean wasCullEnabled = GL_TRUE;
        if (isFoliageOrDoubleSided && glIsEnabled != nullptr && glDisable != nullptr) {
            wasCullEnabled = glIsEnabled(GL_CULL_FACE);
            if (wasCullEnabled) glDisable(GL_CULL_FACE);
        }

        unsigned int drawVAO = sub.VAO;
        size_t drawIndexCount = sub.IndexCount;
        unsigned int* boundVboPtr = &sub.BoundInstanceVBO;

        if (lodLevel > 0 && !sub.LODs.empty()) {
            size_t lodIdx = static_cast<size_t>(lodLevel - 1);
            if (lodIdx >= sub.LODs.size()) lodIdx = sub.LODs.size() - 1;
            if (sub.LODs[lodIdx].VAO != 0 && sub.LODs[lodIdx].IndexCount > 0) {
                drawVAO = sub.LODs[lodIdx].VAO;
                drawIndexCount = sub.LODs[lodIdx].IndexCount;
                boundVboPtr = &sub.LODs[lodIdx].BoundInstanceVBO;
            }
        }

        if (drawVAO == 0) {
            if (const_cast<Submesh&>(sub).VAO == 0 && !sub.CPUBuffers_Vertices.empty()) {
                UploadSubmeshGL(const_cast<Submesh&>(sub));
                UploadSubmeshSkinGL(const_cast<Submesh&>(sub));
                drawVAO = sub.VAO;
                drawIndexCount = sub.IndexCount;
                boundVboPtr = &sub.BoundInstanceVBO;
            }
            if (drawVAO == 0) {
                if (isFoliageOrDoubleSided && wasCullEnabled && glEnable != nullptr) {
                    glEnable(GL_CULL_FACE);
                }
                continue;
            }
        }

        glBindVertexArray(drawVAO);
        if (*boundVboPtr != instanceVBO) {
            glBindBuffer(GL_ARRAY_BUFFER, instanceVBO);
            for (int i = 0; i < 4; ++i) {
                glEnableVertexAttribArray(7 + i);
                glVertexAttribPointer(7 + i, 4, GL_FLOAT, GL_FALSE, sizeof(Mat4),
                                      reinterpret_cast<void*>(static_cast<uintptr_t>(i) * sizeof(Vec4)));
                glVertexAttribDivisor(7 + i, 1);
            }
            *boundVboPtr = instanceVBO;
        }

        glBindBuffer(GL_ARRAY_BUFFER, instanceVBO);
        for (size_t offset = 0; offset < totalInstances; offset += batchLimit) {
            const size_t chunkSize = std::min(totalInstances - offset, batchLimit);
            glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(chunkSize * sizeof(Mat4)), &transforms[offset]);
            if (sub.HasIndices) {
                glDrawElementsInstanced(GL_TRIANGLES, static_cast<GLsizei>(drawIndexCount), GL_UNSIGNED_INT, nullptr,
                                        static_cast<GLsizei>(chunkSize));
            } else {
                glDrawArraysInstanced(GL_TRIANGLES, 0, static_cast<GLsizei>(sub.VertexCount),
                                      static_cast<GLsizei>(chunkSize));
            }
            ++drawCalls;
        }

        if (isFoliageOrDoubleSided && wasCullEnabled && glEnable != nullptr) {
            glEnable(GL_CULL_FACE);
        }
    }

    if (boundSubmeshORM && locs.useORM >= 0) glUniform1f(locs.useORM, 0.0f);
    if (locs.isFoliage >= 0) glUniform1f(locs.isFoliage, 0.0f);
    if (locs.sssStrength >= 0) glUniform1f(locs.sssStrength, 0.0f);
    if (locs.alphaCutoff >= 0) glUniform1f(locs.alphaCutoff, 0.0f);
    glBindVertexArray(0);
    return drawCalls;
}

void Model::DrawLOD(unsigned int shaderProgram, float distanceToCamera, float boundingRadius, bool isShadowPass) const {
    int lod = CalculateLOD(distanceToCamera, boundingRadius, isShadowPass);
    Draw(shaderProgram, lod);
}

int Model::CalculateLOD(float distanceToCamera, float boundingRadius, bool isShadowPass) const {
    int maxLOD = GetMaxLODLevel();
    if (maxLOD <= 0) return 0;
    return MeshOptimizer::CalculateOptimalLOD(distanceToCamera, boundingRadius, isShadowPass, maxLOD);
}

int Model::GetMaxLODLevel() const noexcept {
    int maxLOD = 0;
    for (const auto& sub : m_Submeshes) {
        if (!sub.LODs.empty()) {
            maxLOD = std::max(maxLOD, static_cast<int>(sub.LODs.size()));
        }
    }
    return maxLOD;
}

size_t Model::GetLODTriangleCount(int lodLevel) const {
    if (lodLevel <= 0) return m_TotalTriangles;
    size_t count = 0;
    for (const auto& sub : m_Submeshes) {
        if (sub.LODs.empty()) {
            count += sub.IndexCount / 3;
        } else {
            size_t lodIdx = static_cast<size_t>(lodLevel - 1);
            if (lodIdx >= sub.LODs.size()) lodIdx = sub.LODs.size() - 1;
            count += sub.LODs[lodIdx].IndexCount / 3;
        }
    }
    return count;
}

void Model::GenerateLODChain() {
    // LOD levels are automatically generated on model import/load per submesh
}

// Blends a submesh's morph deltas onto its base vertices using the current weights, then refreshes
// bounds and collision positions. CPU-only; Model::UpdateMorphTargets handles the GL re-upload.
static void BlendMorphSubmesh(Submesh& sub, const std::vector<float>& weights) {
    if (sub.MorphDeltas.empty() || sub.MorphBaseVertices.size() != sub.CPUBuffers_Vertices.size()) return;

    std::vector<ModelVertex>& verts = sub.CPUBuffers_Vertices;
    verts = sub.MorphBaseVertices;

    bool blendedNormals = false;
    for (const MorphTargetDelta& delta : sub.MorphDeltas) {
        const float w = delta.TargetIndex < weights.size() ? weights[delta.TargetIndex] : 0.0f;
        if (w == 0.0f) continue;
        if (delta.PositionDeltas.size() == verts.size()) {
            for (size_t v = 0; v < verts.size(); ++v) {
                verts[v].Position = verts[v].Position + delta.PositionDeltas[v] * w;
            }
        }
        if (delta.NormalDeltas.size() == verts.size()) {
            blendedNormals = true;
            for (size_t v = 0; v < verts.size(); ++v) {
                verts[v].Normal = verts[v].Normal + delta.NormalDeltas[v] * w;
            }
        }
    }
    if (blendedNormals) {
        for (ModelVertex& v : verts) {
            if (v.Normal.LengthSquared() > 1e-12f) v.Normal = v.Normal.Normalized();
        }
    }

    if (!verts.empty()) {
        Vec3 mn(1e9f, 1e9f, 1e9f);
        Vec3 mx(-1e9f, -1e9f, -1e9f);
        for (const ModelVertex& v : verts) {
            mn.x = std::min(mn.x, v.Position.x);
            mn.y = std::min(mn.y, v.Position.y);
            mn.z = std::min(mn.z, v.Position.z);
            mx.x = std::max(mx.x, v.Position.x);
            mx.y = std::max(mx.y, v.Position.y);
            mx.z = std::max(mx.z, v.Position.z);
        }
        sub.Bounds.min = mn;
        sub.Bounds.max = mx;
    }
    if (sub.CollisionPositions.size() == verts.size()) {
        for (size_t v = 0; v < verts.size(); ++v) sub.CollisionPositions[v] = verts[v].Position;
    }
    ++sub.MorphVersion;
}

int Model::FindMorphTarget(const std::string& name) const {
    for (size_t i = 0; i < m_MorphTargetNames.size(); ++i) {
        if (m_MorphTargetNames[i] == name) return static_cast<int>(i);
    }
    return -1;
}

bool Model::SetMorphWeight(size_t index, float weight) {
    if (index >= m_MorphWeights.size() || !std::isfinite(weight)) return false;
    if (m_MorphWeights[index] != weight) {
        m_MorphWeights[index] = weight;
        m_MorphDirty = true;
    }
    return true;
}

bool Model::UpdateMorphTargets() {
    if (!m_MorphDirty) return false;
    m_MorphDirty = false;

    bool updated = false;
    for (Submesh& sub : m_Submeshes) {
        if (sub.MorphDeltas.empty()) continue;
        BlendMorphSubmesh(sub, m_MorphWeights);
        updated = true;
        if (sub.VBO != 0 && !sub.CPUBuffers_Vertices.empty()) {
            glBindBuffer(GL_ARRAY_BUFFER, sub.VBO);
            glBufferSubData(GL_ARRAY_BUFFER, 0,
                            static_cast<GLsizeiptr>(sub.CPUBuffers_Vertices.size() * sizeof(ModelVertex)),
                            sub.CPUBuffers_Vertices.data());
            glBindBuffer(GL_ARRAY_BUFFER, 0);
        }
    }
    return updated;
}

bool Model::LoadFromGLTF(const std::string& filepath) {
    m_FilePath = filepath;
    m_Name = std::filesystem::path(filepath).stem().string();

    cgltf_options options = {};
    cgltf_data* data = NULL;
    cgltf_result result = cgltf_parse_file(&options, filepath.c_str(), &data);
    if (result != cgltf_result_success) {
        std::cerr << "[HELA ERROR] Failed to parse glTF file: " << filepath << std::endl;
        m_Loaded = false;
        return false;
    }

    result = cgltf_load_buffers(&options, data, filepath.c_str());
    if (result != cgltf_result_success) {
        cgltf_free(data);
        std::cerr << "[HELA ERROR] Failed to load glTF buffers for: " << filepath << std::endl;
        m_Loaded = false;
        return false;
    }

    Vec3 minPos{1e9f, 1e9f, 1e9f};
    Vec3 maxPos{-1e9f, -1e9f, -1e9f};
    m_Submeshes.clear();
    m_TotalVertices = 0;
    m_TotalTriangles = 0;
    m_MorphTargetNames.clear();
    m_MorphWeights.clear();
    m_MorphDirty = false;
    m_IsEMMModel = false;
    m_IsVRMModel = false;
    m_HasFBXSkinning = false;
    m_FacesPositiveZ = false;
    m_VrmNodes.clear();
    m_VrmNodeOrder.clear();
    m_VrmSkins.clear();
    m_VrmSubmeshSkin.clear();
    m_VrmHipsNode = -1;
    m_VrmLegHip[0] = m_VrmLegHip[1] = -1;
    m_VrmLegKnee[0] = m_VrmLegKnee[1] = -1;
    m_VrmLegFoot[0] = m_VrmLegFoot[1] = -1;
    m_VrmLegToe[0] = m_VrmLegToe[1] = -1;
    m_VrmArmUpper[0] = m_VrmArmUpper[1] = -1;
    m_VrmArmLower[0] = m_VrmArmLower[1] = -1;
    m_VrmArmHand[0] = m_VrmArmHand[1] = -1;
    m_VrmHasBellSkirt = false;
    m_VrmLegLength = 0.0f;
    m_VrmFootState[0] = VrmFootLockState{};
    m_VrmFootState[1] = VrmFootLockState{};
    m_VrmPelvisDropSmooth = 0.0f;
    m_VrmSpringColliders.clear();
    m_VrmSpringChains.clear();
    m_VrmSpringClock = 0.0f;
    m_VrmPrevRootWorldPos = {0.0f, 0.0f, 0.0f};
    m_VrmHasPrevRoot = false;
    m_VrmBoneNames.clear();
    m_EvaluatedNodeTransforms.clear();

    std::string ext = std::filesystem::path(filepath).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    // Map glTF nodes, skins, and mesh-to-node ownership
    std::unordered_map<const cgltf_node*, int> nodePtrToIndex;
    std::unordered_map<const cgltf_mesh*, int> meshToNodeIndex;
    std::unordered_map<const cgltf_skin*, int> skinPtrToIndex;
    if (data->nodes_count > 0) {
        m_VrmNodes.resize(data->nodes_count);
        for (cgltf_size i = 0; i < data->nodes_count; ++i) {
            nodePtrToIndex[&data->nodes[i]] = static_cast<int>(i);
        }
        for (cgltf_size i = 0; i < data->nodes_count; ++i) {
            const cgltf_node& cn = data->nodes[i];
            VrmSkeletonNode& vn = m_VrmNodes[i];
            vn.Name = cn.name ? cn.name : ("node_" + std::to_string(i));
            if (cn.parent) {
                auto it = nodePtrToIndex.find(cn.parent);
                if (it != nodePtrToIndex.end()) vn.Parent = it->second;
            }
            if (cn.has_translation) {
                vn.BindLocalPos = {cn.translation[0], cn.translation[1], cn.translation[2]};
            }
            if (cn.has_rotation) {
                vn.BindLocalRot = Quat(cn.rotation[3], cn.rotation[0], cn.rotation[1], cn.rotation[2]).Normalized();
            }
            if (cn.has_scale) {
                vn.BindLocalScale = {cn.scale[0], cn.scale[1], cn.scale[2]};
            }
            if (cn.has_matrix && !cn.has_translation && !cn.has_rotation) {
                Mat4 localM;
                std::memcpy(localM.m, cn.matrix, 16 * sizeof(float));
                vn.BindLocalPos = {localM.m[12], localM.m[13], localM.m[14]};
                vn.BindLocalRot = QuatFromMat4(localM);
            }
            if (cn.mesh && meshToNodeIndex.find(cn.mesh) == meshToNodeIndex.end()) {
                meshToNodeIndex[cn.mesh] = static_cast<int>(i);
            }
        }

        // Topological parent-before-child evaluation order
        std::vector<std::vector<int>> children(data->nodes_count);
        std::vector<int> roots;
        for (size_t i = 0; i < m_VrmNodes.size(); ++i) {
            int p = m_VrmNodes[i].Parent;
            if (p >= 0 && static_cast<size_t>(p) < m_VrmNodes.size()) {
                children[p].push_back(static_cast<int>(i));
            } else {
                roots.push_back(static_cast<int>(i));
            }
        }
        std::vector<uint8_t> visited(data->nodes_count, 0);
        auto pushTree = [&](int startIdx) {
            std::vector<int> stack = {startIdx};
            while (!stack.empty()) {
                int cur = stack.back();
                stack.pop_back();
                if (cur < 0 || static_cast<size_t>(cur) >= m_VrmNodes.size() || visited[cur]) continue;
                visited[cur] = 1;
                m_VrmNodeOrder.push_back(cur);
                const auto& ch = children[cur];
                for (auto it = ch.rbegin(); it != ch.rend(); ++it) {
                    stack.push_back(*it);
                }
            }
        };
        for (int r : roots) pushTree(r);
        for (size_t i = 0; i < m_VrmNodes.size(); ++i) {
            if (!visited[i]) pushTree(static_cast<int>(i));
        }

        for (int idx : m_VrmNodeOrder) {
            VrmSkeletonNode& vn = m_VrmNodes[idx];
            if (vn.Parent >= 0) {
                const VrmSkeletonNode& pn = m_VrmNodes[vn.Parent];
                const Vec3 scaledLocal{
                    vn.BindLocalPos.x * pn.BindLocalScale.x,
                    vn.BindLocalPos.y * pn.BindLocalScale.y,
                    vn.BindLocalPos.z * pn.BindLocalScale.z
                };
                vn.BindWorldPos = pn.BindWorldPos + pn.BindWorldRot.Rotate(scaledLocal);
                vn.BindWorldRot = (pn.BindWorldRot * vn.BindLocalRot).Normalized();
                vn.BindOffsetFromParent = pn.BindWorldRot.Conjugate().Rotate(vn.BindWorldPos - pn.BindWorldPos);
                vn.BindRelRotFromParent = (pn.BindWorldRot.Conjugate() * vn.BindWorldRot).Normalized();
            } else {
                vn.BindWorldPos = vn.BindLocalPos;
                vn.BindWorldRot = vn.BindLocalRot;
                vn.BindOffsetFromParent = vn.BindLocalPos;
                vn.BindRelRotFromParent = vn.BindLocalRot;
            }
            if (!vn.Name.empty()) {
                m_EvaluatedNodeTransforms[vn.Name] = Mat4::Translation(vn.BindWorldPos) * vn.BindWorldRot.ToMat4();
            }
        }
    }

    if (data->skins_count > 0) {
        m_VrmSkins.resize(data->skins_count);
        for (cgltf_size s = 0; s < data->skins_count; ++s) {
            const cgltf_skin& cs = data->skins[s];
            skinPtrToIndex[&cs] = static_cast<int>(s);
            VrmSkinBinding& sb = m_VrmSkins[s];
            sb.JointNodeIndices.resize(cs.joints_count, -1);
            sb.InverseBindMatrices.resize(cs.joints_count, Mat4::Identity());
            for (cgltf_size j = 0; j < cs.joints_count; ++j) {
                auto nit = nodePtrToIndex.find(cs.joints[j]);
                const int nj = (nit != nodePtrToIndex.end()) ? nit->second : -1;
                sb.JointNodeIndices[j] = nj;
                if (cs.inverse_bind_matrices && j < cs.inverse_bind_matrices->count) {
                    cgltf_accessor_read_float(cs.inverse_bind_matrices, j, sb.InverseBindMatrices[j].m, 16);
                } else if (nj >= 0) {
                    const VrmSkeletonNode& jn = m_VrmNodes[nj];
                    sb.InverseBindMatrices[j] = (Mat4::Translation(jn.BindWorldPos) * jn.BindWorldRot.ToMat4()).Inverse();
                }
            }
            if (cs.joints_count > 0 && m_VrmBoneNames.empty()) {
                for (int nj : sb.JointNodeIndices) {
                    if (nj >= 0 && static_cast<size_t>(nj) < m_VrmNodes.size()) {
                        m_VrmBoneNames.push_back(m_VrmNodes[nj].Name);
                    }
                }
            }
        }
        for (cgltf_size i = 0; i < data->nodes_count; ++i) {
            const cgltf_node& cn = data->nodes[i];
            if (cn.mesh && cn.skin) {
                auto sit = skinPtrToIndex.find(cn.skin);
                if (sit != skinPtrToIndex.end()) {
                    m_VrmSkins[sit->second].MeshNodeIndex = static_cast<int>(i);
                }
            }
        }
    }

    // Parse VRM 1.0 ("VRMC_vrm") or VRM 0.x ("VRM") humanoid bone table from top-level glTF extensions
    std::unordered_map<std::string, int> vrmHumanBones;
    std::vector<Vrm0xMaterialProps> vrm0xMaterials;
    bool hasVrmExtension = false;
    for (cgltf_size e = 0; e < data->data_extensions_count; ++e) {
        const cgltf_extension& ex = data->data_extensions[e];
        if (!ex.name || !ex.data) continue;
        if (std::strcmp(ex.name, "VRMC_vrm") == 0) {
            hasVrmExtension = true;
            std::string js(ex.data);
            const size_t hbKey = js.find("\"humanBones\"");
            const size_t objOpen = (hbKey != std::string::npos) ? js.find('{', hbKey) : std::string::npos;
            if (objOpen != std::string::npos) {
                int depth = 0;
                size_t p = objOpen;
                std::string curBone;
                while (p < js.size()) {
                    const char c = js[p];
                    if (c == '{') { ++depth; ++p; continue; }
                    if (c == '}') {
                        --depth;
                        if (depth <= 0) break;
                        ++p;
                        continue;
                    }
                    if (c == '"') {
                        const size_t endQ = js.find('"', p + 1);
                        if (endQ == std::string::npos) break;
                        std::string key = js.substr(p + 1, endQ - p - 1);
                        p = endQ + 1;
                        if (depth == 1) {
                            curBone = key;
                        } else if (depth == 2 && key == "node" && !curBone.empty()) {
                            const size_t colon = js.find(':', p);
                            if (colon != std::string::npos) {
                                size_t np = colon + 1;
                                while (np < js.size() && std::isspace(static_cast<unsigned char>(js[np]))) ++np;
                                char* endNum = nullptr;
                                long nodeVal = std::strtol(js.c_str() + np, &endNum, 10);
                                if (endNum != js.c_str() + np && nodeVal >= 0 && static_cast<size_t>(nodeVal) < m_VrmNodes.size()) {
                                    vrmHumanBones[curBone] = static_cast<int>(nodeVal);
                                }
                                p = static_cast<size_t>(endNum - js.c_str());
                                continue;
                            }
                        }
                        continue;
                    }
                    ++p;
                }
            }
            break;
        } else if (std::strcmp(ex.name, "VRM") == 0) {
            hasVrmExtension = true;
            std::string js(ex.data);
            const size_t hbKey = js.find("\"humanBones\"");
            const size_t arrOpen = (hbKey != std::string::npos) ? js.find('[', hbKey) : std::string::npos;
            if (arrOpen != std::string::npos) {
                int arrDepth = 0;
                size_t p = arrOpen;
                std::string itemBone;
                int itemNode = -1;
                int objDepth = 0;
                while (p < js.size()) {
                    const char c = js[p];
                    if (c == '[') { ++arrDepth; ++p; continue; }
                    if (c == ']') { --arrDepth; if (arrDepth <= 0) break; ++p; continue; }
                    if (c == '{') {
                        if (objDepth == 0) { itemBone.clear(); itemNode = -1; }
                        ++objDepth; ++p; continue;
                    }
                    if (c == '}') {
                        --objDepth;
                        if (objDepth == 0 && !itemBone.empty() && itemNode >= 0 && static_cast<size_t>(itemNode) < m_VrmNodes.size()) {
                            vrmHumanBones[itemBone] = itemNode;
                        }
                        ++p; continue;
                    }
                    if (c == '"' && objDepth == 1) {
                        const size_t endQ = js.find('"', p + 1);
                        if (endQ == std::string::npos) break;
                        std::string key = js.substr(p + 1, endQ - p - 1);
                        p = endQ + 1;
                        if (key == "bone") {
                            const size_t q1 = js.find('"', p);
                            const size_t q2 = (q1 != std::string::npos) ? js.find('"', q1 + 1) : std::string::npos;
                            if (q2 != std::string::npos) {
                                itemBone = js.substr(q1 + 1, q2 - q1 - 1);
                                p = q2 + 1;
                                continue;
                            }
                        } else if (key == "node") {
                            const size_t colon = js.find(':', p);
                            if (colon != std::string::npos) {
                                size_t np = colon + 1;
                                while (np < js.size() && std::isspace(static_cast<unsigned char>(js[np]))) ++np;
                                char* endNum = nullptr;
                                long nodeVal = std::strtol(js.c_str() + np, &endNum, 10);
                                if (endNum != js.c_str() + np) itemNode = static_cast<int>(nodeVal);
                                p = static_cast<size_t>(endNum - js.c_str());
                                continue;
                            }
                        }
                        continue;
                    }
                    ++p;
                }
            }
            ParseVrm0xMaterialPropertiesJson(js, vrm0xMaterials);
        }
    }

    if (vrmHumanBones.empty() && !m_VrmNodes.empty() && !m_VrmSkins.empty()) {
        auto findAny = [&](std::initializer_list<const char*> cands) -> int {
            for (const char* c : cands) {
                for (size_t i = 0; i < m_VrmNodes.size(); ++i) {
                    if (m_VrmNodes[i].Name == c) return static_cast<int>(i);
                }
            }
            return -1;
        };
        auto reg = [&](const char* vName, std::initializer_list<const char*> aliases) {
            int idx = findAny(aliases);
            if (idx >= 0) vrmHumanBones[vName] = idx;
        };
        reg("hips",          {"J_Bip_C_Hips", "Hips", "mixamorig:Hips", "pelvis"});
        reg("spine",         {"J_Bip_C_Spine", "Spine", "mixamorig:Spine", "spine_01"});
        reg("chest",         {"J_Bip_C_Chest", "Chest", "Spine1", "mixamorig:Spine1", "spine_02"});
        reg("upperChest",    {"J_Bip_C_UpperChest", "UpperChest", "Spine2", "mixamorig:Spine2", "spine_03"});
        reg("neck",          {"J_Bip_C_Neck", "Neck", "mixamorig:Neck", "neck_01"});
        reg("head",          {"J_Bip_C_Head", "Head", "mixamorig:Head", "head"});
        reg("leftShoulder",  {"J_Bip_L_Shoulder", "LeftShoulder", "mixamorig:LeftShoulder", "clavicle_l"});
        reg("leftUpperArm",  {"J_Bip_L_UpperArm", "LeftArm", "mixamorig:LeftArm", "upperarm_l"});
        reg("leftLowerArm",  {"J_Bip_L_LowerArm", "LeftForeArm", "mixamorig:LeftForeArm", "lowerarm_l"});
        reg("leftHand",      {"J_Bip_L_Hand", "LeftHand", "mixamorig:LeftHand", "hand_l"});
        reg("rightShoulder", {"J_Bip_R_Shoulder", "RightShoulder", "mixamorig:RightShoulder", "clavicle_r"});
        reg("rightUpperArm", {"J_Bip_R_UpperArm", "RightArm", "mixamorig:RightArm", "upperarm_r"});
        reg("rightLowerArm", {"J_Bip_R_LowerArm", "RightForeArm", "mixamorig:RightForeArm", "lowerarm_r"});
        reg("rightHand",     {"J_Bip_R_Hand", "RightHand", "mixamorig:RightHand", "hand_r"});
        reg("leftUpperLeg",  {"J_Bip_L_UpperLeg", "LeftUpLeg", "mixamorig:LeftUpLeg", "thigh_l"});
        reg("leftLowerLeg",  {"J_Bip_L_LowerLeg", "LeftLeg", "mixamorig:LeftLeg", "calf_l"});
        reg("leftFoot",      {"J_Bip_L_Foot", "LeftFoot", "mixamorig:LeftFoot", "foot_l"});
        reg("leftToes",      {"J_Bip_L_ToeBase", "LeftToeBase", "mixamorig:LeftToeBase", "ball_l"});
        reg("rightUpperLeg", {"J_Bip_R_UpperLeg", "RightUpLeg", "mixamorig:RightUpLeg", "thigh_r"});
        reg("rightLowerLeg", {"J_Bip_R_LowerLeg", "RightLeg", "mixamorig:RightLeg", "calf_r"});
        reg("rightFoot",     {"J_Bip_R_Foot", "RightFoot", "mixamorig:RightFoot", "foot_r"});
        reg("rightToes",     {"J_Bip_R_ToeBase", "RightToeBase", "mixamorig:RightToeBase", "ball_r"});
    }

    int mappedVrmCount = 0;
    if (!vrmHumanBones.empty() && !m_VrmNodes.empty()) {
        const bool hasUpperChest = (vrmHumanBones.find("upperChest") != vrmHumanBones.end());
        struct VrmToManny { const char* vrmKey; const char* mannyName; };
        const VrmToManny table[] = {
            {"hips", "pelvis"},
            {"spine", "spine_02"},
            {"chest", hasUpperChest ? "spine_03" : "spine_05"},
            {"upperChest", "spine_05"},
            {"neck", "neck_01"},
            {"head", "head"},
            {"leftShoulder", "clavicle_l"},
            {"leftUpperArm", "upperarm_l"},
            {"leftLowerArm", "lowerarm_l"},
            {"leftHand", "hand_l"},
            {"rightShoulder", "clavicle_r"},
            {"rightUpperArm", "upperarm_r"},
            {"rightLowerArm", "lowerarm_r"},
            {"rightHand", "hand_r"},
            {"leftUpperLeg", "thigh_l"},
            {"leftLowerLeg", "calf_l"},
            {"leftFoot", "foot_l"},
            {"leftToes", "ball_l"},
            {"rightUpperLeg", "thigh_r"},
            {"rightLowerLeg", "calf_r"},
            {"rightFoot", "foot_r"},
            {"rightToes", "ball_r"}
        };
        for (const auto& e : table) {
            auto it = vrmHumanBones.find(e.vrmKey);
            if (it != vrmHumanBones.end() && it->second >= 0 && static_cast<size_t>(it->second) < m_VrmNodes.size()) {
                m_VrmNodes[it->second].MappedMannyBone = e.mannyName;
                ++mappedVrmCount;
            }
        }
        auto hIt = vrmHumanBones.find("hips");
        if (hIt != vrmHumanBones.end()) m_VrmHipsNode = hIt->second;

        auto setRole = [&](const char* vrmKey, VrmRetargetRole role) {
            auto it = vrmHumanBones.find(vrmKey);
            if (it != vrmHumanBones.end() && it->second >= 0 && static_cast<size_t>(it->second) < m_VrmNodes.size()) {
                m_VrmNodes[it->second].Role = role;
            }
        };
        setRole("leftUpperLeg",  VrmRetargetRole::UpperLegL);
        setRole("rightUpperLeg", VrmRetargetRole::UpperLegR);
        setRole("leftLowerLeg",  VrmRetargetRole::LowerLegL);
        setRole("rightLowerLeg", VrmRetargetRole::LowerLegR);
        setRole("leftFoot",      VrmRetargetRole::FootL);
        setRole("rightFoot",     VrmRetargetRole::FootR);
        setRole("leftUpperArm",  VrmRetargetRole::UpperArmL);
        setRole("rightUpperArm", VrmRetargetRole::UpperArmR);

        if (m_VrmHipsNode >= 0 && static_cast<size_t>(m_VrmHipsNode) < m_VrmNodes.size()) {
            const Vec3& hipsBindPos = m_VrmNodes[m_VrmHipsNode].BindWorldPos;
            const Quat& hipsBindRot = m_VrmNodes[m_VrmHipsNode].BindWorldRot;
            const Quat hipsBindConj = hipsBindRot.Conjugate();
            for (auto& vn : m_VrmNodes) {
                vn.BindOffsetFromHips = hipsBindConj.Rotate(vn.BindWorldPos - hipsBindPos);
                vn.BindRelRotFromHips = (hipsBindConj * vn.BindWorldRot).Normalized();
                if (vn.MappedMannyBone.empty() && vn.Parent >= 0 && static_cast<size_t>(vn.Parent) < m_VrmNodes.size()) {
                    const VrmRetargetRole pRole = m_VrmNodes[vn.Parent].Role;
                    if (vn.Name.find("CoatSkirt") != std::string::npos &&
                        (pRole == VrmRetargetRole::LowerLegL || pRole == VrmRetargetRole::LowerLegR)) {
                        vn.Role = VrmRetargetRole::CoatSkirt;
                    } else if (vn.Name.find("Skirt") != std::string::npos &&
                               (pRole == VrmRetargetRole::UpperLegL || pRole == VrmRetargetRole::UpperLegR)) {
                        vn.Role = VrmRetargetRole::SkirtLeg;
                    }
                }
            }
        }

        // Mark non-thumb proximal/intermediate fingers for gentle natural curl in idle/run
        for (const auto& kv : vrmHumanBones) {
            const std::string& bn = kv.first;
            if ((bn.find("Index") != std::string::npos || bn.find("Middle") != std::string::npos ||
                 bn.find("Ring") != std::string::npos  || bn.find("Little") != std::string::npos) &&
                (bn.find("Proximal") != std::string::npos || bn.find("Intermediate") != std::string::npos)) {
                m_VrmNodes[kv.second].IsFingerProxOrMid = true;
                m_VrmNodes[kv.second].IsLeftFinger = (bn.rfind("left", 0) == 0);
            }
        }

        // Detect +Z forward orientation (standard VRM 0.x/1.0 faces +Z with +X on left)
        auto getNodeIdx = [&](const char* k) -> int {
            auto it = vrmHumanBones.find(k);
            return (it != vrmHumanBones.end()) ? it->second : -1;
        };
        const int iLFoot = getNodeIdx("leftFoot");
        const int iLToe  = getNodeIdx("leftToes");
        const int iLArm  = getNodeIdx("leftUpperArm");
        m_VrmLegHip[0]  = getNodeIdx("leftUpperLeg");
        m_VrmLegHip[1]  = getNodeIdx("rightUpperLeg");
        m_VrmLegKnee[0] = getNodeIdx("leftLowerLeg");
        m_VrmLegKnee[1] = getNodeIdx("rightLowerLeg");
        m_VrmLegFoot[0] = iLFoot;
        m_VrmLegFoot[1] = getNodeIdx("rightFoot");
        m_VrmLegToe[0]  = iLToe;
        m_VrmLegToe[1]  = getNodeIdx("rightToes");
        m_VrmArmUpper[0] = getNodeIdx("leftUpperArm");
        m_VrmArmUpper[1] = getNodeIdx("rightUpperArm");
        m_VrmArmLower[0] = getNodeIdx("leftLowerArm");
        m_VrmArmLower[1] = getNodeIdx("rightLowerArm");
        m_VrmArmHand[0]  = getNodeIdx("leftHand");
        m_VrmArmHand[1]  = getNodeIdx("rightHand");
        for (const auto& vn : m_VrmNodes) {
            if (vn.Role == VrmRetargetRole::SkirtLeg || vn.Role == VrmRetargetRole::CoatSkirt ||
                vn.Name.find("Skirt") != std::string::npos || vn.Name.find("skirt") != std::string::npos) {
                m_VrmHasBellSkirt = true;
                break;
            }
        }
        {
            float sumLeg = 0.0f;
            int cntLeg = 0;
            for (int s = 0; s < 2; ++s) {
                if (m_VrmLegHip[s] >= 0 && m_VrmLegKnee[s] >= 0 && m_VrmLegFoot[s] >= 0) {
                    const float l1 = (m_VrmNodes[m_VrmLegKnee[s]].BindWorldPos - m_VrmNodes[m_VrmLegHip[s]].BindWorldPos).Length();
                    const float l2 = (m_VrmNodes[m_VrmLegFoot[s]].BindWorldPos - m_VrmNodes[m_VrmLegKnee[s]].BindWorldPos).Length();
                    if (l1 + l2 > 0.1f) { sumLeg += (l1 + l2); ++cntLeg; }
                }
            }
            m_VrmLegLength = (cntLeg > 0) ? (sumLeg / static_cast<float>(cntLeg)) : 0.0f;
        }
        if (iLFoot >= 0 && iLToe >= 0) {
            m_FacesPositiveZ = (m_VrmNodes[iLToe].BindWorldPos.z > m_VrmNodes[iLFoot].BindWorldPos.z);
        } else if (iLArm >= 0 && m_VrmHipsNode >= 0) {
            m_FacesPositiveZ = (m_VrmNodes[iLArm].BindWorldPos.x > m_VrmNodes[m_VrmHipsNode].BindWorldPos.x);
        } else if (hasVrmExtension || ext == ".vrm") {
            m_FacesPositiveZ = true;
        }

        // Only compute limb BindAlignFix when a glTF limb deviates >12 degrees from standard T-pose
        // (VRM spec T-pose arms/legs already align within 0-5 degrees, preserving natural joint poise).
        auto applyArmLegTPoseFix = [&](int nodeIdx, int childIdx, const Vec3& expectedDir) {
            if (nodeIdx < 0 || childIdx < 0) return;
            Vec3 curDir = m_VrmNodes[childIdx].BindWorldPos - m_VrmNodes[nodeIdx].BindWorldPos;
            if (curDir.LengthSquared() < 1e-6f) return;
            curDir = curDir.Normalized();
            if (Vec3::Dot(curDir, expectedDir) < 0.978f) {
                m_VrmNodes[nodeIdx].BindAlignFix = ShortestArcQuat(curDir, expectedDir);
            }
        };
        const float leftSign = m_FacesPositiveZ ? 1.0f : -1.0f;
        applyArmLegTPoseFix(getNodeIdx("leftUpperArm"),  getNodeIdx("leftLowerArm"),  { leftSign, 0.0f, 0.0f});
        applyArmLegTPoseFix(getNodeIdx("leftLowerArm"),  getNodeIdx("leftHand"),      { leftSign, 0.0f, 0.0f});
        applyArmLegTPoseFix(getNodeIdx("rightUpperArm"), getNodeIdx("rightLowerArm"), {-leftSign, 0.0f, 0.0f});
        applyArmLegTPoseFix(getNodeIdx("rightLowerArm"), getNodeIdx("rightHand"),     {-leftSign, 0.0f, 0.0f});
        applyArmLegTPoseFix(getNodeIdx("leftUpperLeg"),  getNodeIdx("leftLowerLeg"),  {0.0f, -1.0f, 0.0f});
        applyArmLegTPoseFix(getNodeIdx("leftLowerLeg"),  getNodeIdx("leftFoot"),      {0.0f, -1.0f, 0.0f});
        applyArmLegTPoseFix(getNodeIdx("rightUpperLeg"), getNodeIdx("rightLowerLeg"), {0.0f, -1.0f, 0.0f});
        applyArmLegTPoseFix(getNodeIdx("rightLowerLeg"), getNodeIdx("rightFoot"),     {0.0f, -1.0f, 0.0f});

        // Register common socket aliases so weapon/camera queries find eyes, head, hands cleanly
        auto addAlias = [&](const char* aliasName, const char* vrmKey) {
            const int ni = getNodeIdx(vrmKey);
            if (ni >= 0) {
                m_EvaluatedNodeTransforms[aliasName] =
                    Mat4::Translation(m_VrmNodes[ni].BindWorldPos) * m_VrmNodes[ni].BindWorldRot.ToMat4();
            }
        };
        addAlias("pelvis", "hips");
        addAlias("head",   "head");
        addAlias("hand_l", "leftHand");
        addAlias("hand_r", "rightHand");

        // Parse VRM 1.0 VRMC_springBone physics (hair, skirt/dress, coat hem, fox tail, bust + sphere/capsule colliders)
        for (cgltf_size e = 0; e < data->data_extensions_count; ++e) {
            const cgltf_extension& ex = data->data_extensions[e];
            if (!ex.name || !ex.data || std::strcmp(ex.name, "VRMC_springBone") != 0) continue;
            auto parsed = JsonValue::Parse(ex.data);
            if (!parsed || !parsed->IsObject()) break;

            const JsonValue& sb = *parsed;
            std::vector<int> legColliderIndices;
            std::vector<int> torsoColliderIndices;

            const JsonValue& colsArr = sb.Get("colliders");
            if (colsArr.IsArray()) {
                for (const JsonValue& cj : colsArr.AsArray()) {
                    VrmSpringCollider col{};
                    col.NodeIndex = cj.GetInt("node", -1);
                    if (col.NodeIndex < 0 || static_cast<size_t>(col.NodeIndex) >= m_VrmNodes.size()) {
                        m_VrmSpringColliders.push_back(col);
                        continue;
                    }
                    const JsonValue& shape = cj.Get("shape");
                    if (shape.IsObject()) {
                        if (shape.Has("sphere") && shape.Get("sphere").IsObject()) {
                            const JsonValue& sp = shape.Get("sphere");
                            col.Offset = sp.GetVec3("offset", {0.0f, 0.0f, 0.0f});
                            col.Radius = std::max(0.005f, sp.GetFloat("radius", 0.05f));
                            col.IsCapsule = false;
                        } else if (shape.Has("capsule") && shape.Get("capsule").IsObject()) {
                            const JsonValue& cp = shape.Get("capsule");
                            col.Offset     = cp.GetVec3("offset", {0.0f, 0.0f, 0.0f});
                            col.TailOffset = cp.GetVec3("tail", {0.0f, -0.1f, 0.0f});
                            col.Radius     = std::max(0.005f, cp.GetFloat("radius", 0.05f));
                            col.IsCapsule  = true;
                        }
                    }
                    const int colIdx = static_cast<int>(m_VrmSpringColliders.size());
                    m_VrmSpringColliders.push_back(col);

                    const std::string& nName = m_VrmNodes[col.NodeIndex].Name;
                    if (nName.find("UpperLeg") != std::string::npos || nName.find("LowerLeg") != std::string::npos) {
                        legColliderIndices.push_back(colIdx);
                    } else if (nName.find("Spine") != std::string::npos || nName.find("Hips") != std::string::npos) {
                        torsoColliderIndices.push_back(colIdx);
                    }
                }
            }

            // Append synthetic shin/knee colliders on both LowerLegs so CoatSkirt & long skirts never clip knees/calves
            for (int s = 0; s < 2; ++s) {
                if (m_VrmLegKnee[s] >= 0 && static_cast<size_t>(m_VrmLegKnee[s]) < m_VrmNodes.size()) {
                    VrmSpringCollider kneeCol{};
                    kneeCol.NodeIndex = m_VrmLegKnee[s];
                    kneeCol.Offset = {0.0f, -0.04f, 0.01f};
                    kneeCol.Radius = 0.068f;
                    kneeCol.IsCapsule = false;
                    legColliderIndices.push_back(static_cast<int>(m_VrmSpringColliders.size()));
                    m_VrmSpringColliders.push_back(kneeCol);

                    VrmSpringCollider shinCol{};
                    shinCol.NodeIndex = m_VrmLegKnee[s];
                    shinCol.Offset = {0.0f, -0.16f, 0.0f};
                    shinCol.Radius = 0.062f;
                    shinCol.IsCapsule = false;
                    legColliderIndices.push_back(static_cast<int>(m_VrmSpringColliders.size()));
                    m_VrmSpringColliders.push_back(shinCol);
                }
            }

            std::vector<std::vector<int>> colliderGroups;
            const JsonValue& cgsArr = sb.Get("colliderGroups");
            if (cgsArr.IsArray()) {
                for (const JsonValue& cgj : cgsArr.AsArray()) {
                    std::vector<int> grp;
                    const JsonValue& ciArr = cgj.Get("colliders");
                    if (ciArr.IsArray()) {
                        for (const JsonValue& idxVal : ciArr.AsArray()) {
                            const int ci = idxVal.AsInt(-1);
                            if (ci >= 0 && static_cast<size_t>(ci) < m_VrmSpringColliders.size()) {
                                grp.push_back(ci);
                            }
                        }
                    }
                    colliderGroups.push_back(std::move(grp));
                }
            }

            auto appendUnique = [](std::vector<int>& dst, int val) {
                if (std::find(dst.begin(), dst.end(), val) == dst.end()) dst.push_back(val);
            };

            const JsonValue& springsArr = sb.Get("springs");
            if (springsArr.IsArray()) {
                size_t chainIdx = 0;
                for (const JsonValue& spj : springsArr.AsArray()) {
                    VrmSpringChain chain{};
                    chain.Name = spj.GetString("name", "");
                    std::string lowName = chain.Name;
                    std::transform(lowName.begin(), lowName.end(), lowName.begin(),
                                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

                    if (lowName.find("hair") != std::string::npos || lowName.find("bang") != std::string::npos ||
                        lowName.find("pony") != std::string::npos || lowName.find("twin") != std::string::npos) {
                        chain.KindType = VrmSpringChain::Kind::Hair;
                        chain.MaxAngleRad = 0.78f;
                        chain.WindScale = 0.11f;
                    } else if (lowName.find("skirt") != std::string::npos || lowName.find("coat") != std::string::npos ||
                               lowName.find("dress") != std::string::npos || lowName.find("cape") != std::string::npos ||
                               lowName.find("ribbon") != std::string::npos) {
                        chain.KindType = VrmSpringChain::Kind::Skirt;
                        chain.MaxAngleRad = 0.58f;
                        chain.WindScale = 0.065f;
                    } else if (lowName.find("tail") != std::string::npos) {
                        chain.KindType = VrmSpringChain::Kind::Tail;
                        chain.MaxAngleRad = 0.65f;
                        chain.WindScale = 0.16f;
                    } else if (lowName.find("bust") != std::string::npos || lowName.find("breast") != std::string::npos) {
                        chain.KindType = VrmSpringChain::Kind::Bust;
                        chain.MaxAngleRad = 0.16f;
                        chain.WindScale = 0.0f;
                    } else {
                        chain.KindType = VrmSpringChain::Kind::Generic;
                        chain.MaxAngleRad = 0.60f;
                        chain.WindScale = 0.05f;
                    }
                    chain.PhaseOffset = static_cast<float>(chainIdx) * 1.13f;

                    struct RawJoint {
                        int nodeIdx = -1;
                        float hitRadius = 0.015f;
                        float stiffness = 0.7f;
                        float dragForce = 0.4f;
                        float gravityPower = 0.25f;
                        Vec3  gravityDir{0.0f, -1.0f, 0.0f};
                    };
                    std::vector<RawJoint> rawJoints;
                    const JsonValue& jArr = spj.Get("joints");
                    if (jArr.IsArray()) {
                        for (const JsonValue& jj : jArr.AsArray()) {
                            const int nIdx = jj.GetInt("node", -1);
                            if (nIdx < 0 || static_cast<size_t>(nIdx) >= m_VrmNodes.size()) continue;
                            if (!m_VrmNodes[nIdx].MappedMannyBone.empty()) continue;
                            RawJoint rj{};
                            rj.nodeIdx      = nIdx;
                            rj.hitRadius    = std::max(0.005f, jj.GetFloat("hitRadius", 0.018f));
                            rj.stiffness    = jj.GetFloat("stiffness", 0.7f);
                            rj.dragForce    = jj.GetFloat("dragForce", 0.4f);
                            rj.gravityPower = jj.GetFloat("gravityPower", 0.25f);
                            rj.gravityDir   = jj.GetVec3("gravityDir", {0.0f, -1.0f, 0.0f});
                            if (rj.gravityDir.LengthSquared() > 1e-6f) rj.gravityDir = rj.gravityDir.Normalized();
                            else rj.gravityDir = {0.0f, -1.0f, 0.0f};
                            rawJoints.push_back(rj);
                        }
                    }

                    // VRoid Studio VRM 1.0 exports put the root bone in spring.name and start joints[] at its child.
                    // Prepend that parent node when it matches spring.name so the entire hair/skirt/coat/tail swings from its root!
                    if (!rawJoints.empty() && !chain.Name.empty()) {
                        const int pIdx = m_VrmNodes[rawJoints[0].nodeIdx].Parent;
                        if (pIdx >= 0 && static_cast<size_t>(pIdx) < m_VrmNodes.size() &&
                            m_VrmNodes[pIdx].MappedMannyBone.empty() &&
                            m_VrmNodes[pIdx].Name == chain.Name) {
                            RawJoint rootJ = rawJoints[0];
                            rootJ.nodeIdx = pIdx;
                            rawJoints.insert(rawJoints.begin(), rootJ);
                        }
                    }

                    for (size_t k = 0; k + 1 < rawJoints.size(); ++k) {
                        const RawJoint& a = rawJoints[k];
                        const RawJoint& b = rawJoints[k + 1];
                        const float segLen = (m_VrmNodes[b.nodeIdx].BindWorldPos - m_VrmNodes[a.nodeIdx].BindWorldPos).Length();
                        if (segLen < 0.004f) continue;

                        VrmSpringJoint sj{};
                        sj.NodeIndex = a.nodeIdx;
                        sj.ChildNodeIndex = b.nodeIdx;
                        sj.BoneLength = segLen;
                        sj.GravityDir = a.gravityDir;
                        if (chain.KindType == VrmSpringChain::Kind::Hair) {
                            sj.HitRadius    = std::max(a.hitRadius, 0.018f);
                            sj.Stiffness    = std::clamp(a.stiffness * 0.45f, 0.28f, 0.72f);
                            sj.DragForce    = std::clamp(a.dragForce, 0.22f, 0.48f);
                            sj.GravityPower = std::clamp(std::max(a.gravityPower, 0.28f), 0.18f, 0.55f);
                        } else if (chain.KindType == VrmSpringChain::Kind::Skirt) {
                            sj.HitRadius    = std::max(a.hitRadius, 0.024f);
                            sj.Stiffness    = std::clamp(a.stiffness * 0.52f, 0.38f, 0.82f);
                            sj.DragForce    = std::clamp(a.dragForce, 0.28f, 0.52f);
                            sj.GravityPower = std::clamp(std::max(a.gravityPower, 0.30f), 0.20f, 0.58f);
                        } else if (chain.KindType == VrmSpringChain::Kind::Tail) {
                            sj.HitRadius    = std::max(a.hitRadius, 0.025f);
                            sj.Stiffness    = 0.34f;
                            sj.DragForce    = 0.28f;
                            sj.GravityPower = 0.12f;
                        } else if (chain.KindType == VrmSpringChain::Kind::Bust) {
                            sj.HitRadius    = a.hitRadius;
                            sj.Stiffness    = 1.35f;
                            sj.DragForce    = 0.52f;
                            sj.GravityPower = 0.08f;
                        } else {
                            sj.HitRadius    = a.hitRadius;
                            sj.Stiffness    = std::clamp(a.stiffness * 0.6f, 0.35f, 1.0f);
                            sj.DragForce    = std::clamp(a.dragForce, 0.25f, 0.55f);
                            sj.GravityPower = std::clamp(a.gravityPower, 0.1f, 0.5f);
                        }
                        chain.Joints.push_back(sj);
                    }

                    if (chain.Joints.empty()) continue;

                    const JsonValue& scgArr = spj.Get("colliderGroups");
                    if (scgArr.IsArray()) {
                        for (const JsonValue& cgVal : scgArr.AsArray()) {
                            const int cgIdx = cgVal.AsInt(-1);
                            if (cgIdx >= 0 && static_cast<size_t>(cgIdx) < colliderGroups.size()) {
                                for (int ci : colliderGroups[cgIdx]) appendUnique(chain.ColliderIndices, ci);
                            }
                        }
                    }
                    // Ensure Skirt, CoatSkirt, and Tail always collide against thighs + shins (and torso for tail)
                    if (chain.KindType == VrmSpringChain::Kind::Skirt || chain.KindType == VrmSpringChain::Kind::Tail) {
                        for (int ci : legColliderIndices) appendUnique(chain.ColliderIndices, ci);
                    }
                    if (chain.KindType == VrmSpringChain::Kind::Tail) {
                        for (int ci : torsoColliderIndices) appendUnique(chain.ColliderIndices, ci);
                    }

                    m_VrmSpringChains.push_back(std::move(chain));
                    ++chainIdx;
                }
            }
            if (!m_VrmSpringChains.empty()) {
                std::cout << "[Model] Loaded VRM SpringBone physics: " << m_VrmSpringChains.size()
                          << " chains, " << m_VrmSpringColliders.size() << " colliders" << std::endl;
            }
            break;
        }
    }

    m_IsVRMModel = (ext == ".vrm" || hasVrmExtension || (mappedVrmCount >= 14 && !m_VrmSkins.empty()));
    m_HasFBXSkinning = !m_VrmSkins.empty() && mappedVrmCount > 0;

    std::vector<bool> shouldLoadMesh(data->meshes_count, true);
    bool singleSelectedVariant = false;
    cgltf_size loadedMeshCount = data->meshes_count;
    if (!m_IsVRMModel && data->meshes_count > 1 && data->nodes_count > 0) {
        auto toLowerStr = [](std::string s) {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        };

        // 1) LOD filtering: if nodes encode _lod0/_lod1/..., keep only _lod0 meshes
        std::vector<int> meshMinLod(data->meshes_count, std::numeric_limits<int>::max());
        bool hasAnyLod0 = false;
        for (cgltf_size nIdx = 0; nIdx < data->nodes_count; ++nIdx) {
            const cgltf_node& node = data->nodes[nIdx];
            if (!node.mesh || !node.name) continue;
            const size_t mIdx = static_cast<size_t>(node.mesh - data->meshes);
            if (mIdx >= data->meshes_count) continue;
            const std::string nName = toLowerStr(node.name);
            const size_t lodPos = nName.rfind("_lod");
            if (lodPos != std::string::npos && lodPos + 4 < nName.size()) {
                size_t p = lodPos + 4;
                if (std::isdigit(static_cast<unsigned char>(nName[p]))) {
                    int lodVal = 0;
                    while (p < nName.size() && std::isdigit(static_cast<unsigned char>(nName[p]))) {
                        lodVal = lodVal * 10 + (nName[p] - '0');
                        ++p;
                    }
                    if (p == nName.size() || nName[p] == '_' || nName[p] == '.') {
                        meshMinLod[mIdx] = std::min(meshMinLod[mIdx], lodVal);
                        if (lodVal == 0) hasAnyLod0 = true;
                    }
                }
            }
        }
        if (hasAnyLod0) {
            for (cgltf_size m = 0; m < data->meshes_count; ++m) {
                if (meshMinLod[m] != std::numeric_limits<int>::max() && meshMinLod[m] > 0) {
                    shouldLoadMesh[m] = false;
                }
            }
        }

        // 2) Whole-asset variant filtering: strip _1k/_2k/_4k/_8k from m_Name to get assetStem,
        // and only treat nodes named <assetStem>_<variantOnly> covering all active meshes as a variant pack.
        std::string assetStem = toLowerStr(m_Name);
        for (const char* resTag : {"_1k", "_2k", "_4k", "_8k"}) {
            const size_t tagLen = std::strlen(resTag);
            if (assetStem.size() > tagLen && assetStem.compare(assetStem.size() - tagLen, tagLen, resTag) == 0) {
                assetStem.resize(assetStem.size() - tagLen);
                break;
            }
        }

        auto stripTrailingLod = [](std::string s) {
            const size_t lodPos = s.rfind("_lod");
            if (lodPos != std::string::npos && lodPos + 4 < s.size()) {
                bool allDigits = true;
                for (size_t i = lodPos + 4; i < s.size(); ++i) {
                    if (!std::isdigit(static_cast<unsigned char>(s[i]))) { allDigits = false; break; }
                }
                if (allDigits) s.resize(lodPos);
            }
            return s;
        };

        auto isVariantOnlySuffix = [&](std::string suffix) -> bool {
            suffix = stripTrailingLod(std::move(suffix));
            if (suffix.empty()) return false;
            // Single letter variant (_a, _b, ...)
            if (suffix.size() == 1 && suffix[0] >= 'a' && suffix[0] <= 'z') return true;
            // rock01..rock99
            if (suffix.rfind("rock", 0) == 0 && suffix.size() > 4) {
                bool digits = true;
                for (size_t i = 4; i < suffix.size(); ++i) {
                    if (!std::isdigit(static_cast<unsigned char>(suffix[i]))) { digits = false; break; }
                }
                if (digits) return true;
            }
            // var01 / variant01 / 01
            auto isAllDigits = [](const std::string& str) {
                if (str.empty()) return false;
                for (char ch : str) if (!std::isdigit(static_cast<unsigned char>(ch))) return false;
                return true;
            };
            if (isAllDigits(suffix)) return true;
            if (suffix.rfind("var", 0) == 0 && isAllDigits(suffix.substr(3))) return true;
            if (suffix.rfind("variant_", 0) == 0 && isAllDigits(suffix.substr(8))) return true;
            // Size/age variant tokens (optionally followed by _<letter> or _<digits>)
            for (const char* sizeTok : {"small", "medium", "large", "tall", "tiny", "aged", "short", "wide", "long"}) {
                const size_t slen = std::strlen(sizeTok);
                if (suffix == sizeTok) return true;
                if (suffix.rfind(sizeTok, 0) == 0 && suffix.size() > slen + 1 && suffix[slen] == '_') {
                    const std::string tail = suffix.substr(slen + 1);
                    if ((tail.size() == 1 && tail[0] >= 'a' && tail[0] <= 'z') || isAllDigits(tail)) {
                        return true;
                    }
                }
            }
            return false;
        };

        std::unordered_map<cgltf_size, std::string> variantMeshToSuffix;
        const std::string stemPrefix = assetStem + "_";
        for (cgltf_size nIdx = 0; nIdx < data->nodes_count; ++nIdx) {
            const cgltf_node& node = data->nodes[nIdx];
            if (!node.mesh || !node.name) continue;
            const cgltf_size mIdx = static_cast<cgltf_size>(node.mesh - data->meshes);
            if (mIdx >= data->meshes_count || !shouldLoadMesh[mIdx]) continue;
            const std::string nName = toLowerStr(node.name);
            if (nName.rfind(stemPrefix, 0) == 0) {
                const std::string suffix = nName.substr(stemPrefix.size());
                if (isVariantOnlySuffix(suffix)) {
                    variantMeshToSuffix.emplace(mIdx, stripTrailingLod(suffix));
                }
            }
        }

        size_t activeMeshCount = 0;
        for (cgltf_size m = 0; m < data->meshes_count; ++m) {
            if (shouldLoadMesh[m]) ++activeMeshCount;
        }
        if (variantMeshToSuffix.size() >= 2 && variantMeshToSuffix.size() == activeMeshCount) {
            cgltf_size primaryMesh = data->meshes_count;
            auto pickSuffix = [&](const char* target) {
                for (const auto& [mIdx, suf] : variantMeshToSuffix) {
                    if (suf == target && (primaryMesh == data->meshes_count || mIdx < primaryMesh)) {
                        primaryMesh = mIdx;
                    }
                }
            };
            pickSuffix("a");
            if (primaryMesh == data->meshes_count) pickSuffix("rock01");
            if (primaryMesh == data->meshes_count) pickSuffix("01");
            if (primaryMesh == data->meshes_count) pickSuffix("1");
            if (primaryMesh == data->meshes_count) pickSuffix("medium");
            if (primaryMesh == data->meshes_count) pickSuffix("large");
            if (primaryMesh == data->meshes_count) {
                for (cgltf_size m = 0; m < data->meshes_count; ++m) {
                    if (shouldLoadMesh[m]) { primaryMesh = m; break; }
                }
            }
            for (cgltf_size m = 0; m < data->meshes_count; ++m) {
                shouldLoadMesh[m] = (m == primaryMesh);
            }
            singleSelectedVariant = true;
        }

        loadedMeshCount = 0;
        for (cgltf_size m = 0; m < data->meshes_count; ++m) {
            if (shouldLoadMesh[m]) ++loadedMeshCount;
        }
    }

    std::filesystem::path modelDir = std::filesystem::path(filepath).parent_path();
    auto resolveTexPath = [&](const char* uri) -> std::string {
        if (!uri || strlen(uri) == 0) return "";
        if (std::strncmp(uri, "data:", 5) == 0) return "";
        std::vector<std::filesystem::path> candidates = {
            modelDir / uri,
            modelDir / "textures" / uri,
            modelDir / std::filesystem::path(uri).filename(),
            modelDir / "textures" / std::filesystem::path(uri).filename()
        };
        for (const auto& c : candidates) {
            if (std::filesystem::exists(c)) return c.string();
        }
        return "";
    };

    std::unordered_map<uint64_t, std::shared_ptr<Texture2D>> embeddedTexCache;
    auto loadGltfImage = [&](const cgltf_image* img, bool sRGB, std::string& outCachedPath) -> std::shared_ptr<Texture2D> {
        if (!img) return nullptr;
        const uint64_t key = (reinterpret_cast<uintptr_t>(img) << 1) | (sRGB ? 1ull : 0ull);
        auto it = embeddedTexCache.find(key);
        if (it != embeddedTexCache.end()) return it->second;

        std::shared_ptr<Texture2D> loaded;
        if (img->buffer_view && img->buffer_view->buffer && img->buffer_view->buffer->data && img->buffer_view->size > 0) {
            const uint8_t* bytes = static_cast<const uint8_t*>(img->buffer_view->buffer->data) + img->buffer_view->offset;
            const size_t len = static_cast<size_t>(img->buffer_view->size);
            auto tex = std::make_shared<Texture2D>();
            if (tex->LoadFromMemoryEncoded(bytes, len, false, sRGB)) {
                loaded = std::move(tex);
            }
        } else if (img->uri) {
            std::string p = resolveTexPath(img->uri);
            if (!p.empty()) {
                loaded = LoadTexOrDefer(p, sRGB, outCachedPath);
            }
        }
        embeddedTexCache[key] = loaded;
        return loaded;
    };

    bool anyPrimitiveMaterialTex = false;

    for (cgltf_size mIdx = 0; mIdx < data->meshes_count; ++mIdx) {
        if (!shouldLoadMesh[mIdx]) continue;
        const cgltf_mesh& mesh = data->meshes[mIdx];
        int meshNodeIdx = -1;
        int meshSkinIdx = -1;
        auto mnit = meshToNodeIndex.find(&mesh);
        if (mnit != meshToNodeIndex.end()) {
            meshNodeIdx = mnit->second;
            const cgltf_node& mn = data->nodes[meshNodeIdx];
            if (mn.skin) {
                auto sit = skinPtrToIndex.find(mn.skin);
                if (sit != skinPtrToIndex.end()) meshSkinIdx = sit->second;
            }
        }

        bool bakeNodeTransform = false;
        cgltf_float nodeMat[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
        float nodeDet3x3 = 1.0f;
        const bool hasSingleNodeTransform =
            (loadedMeshCount == 1 && meshNodeIdx >= 0 &&
             (data->nodes[meshNodeIdx].has_scale || data->nodes[meshNodeIdx].has_rotation ||
              data->nodes[meshNodeIdx].has_matrix || data->nodes[meshNodeIdx].parent != nullptr));
        if (!m_IsVRMModel && meshSkinIdx < 0 && !singleSelectedVariant && meshNodeIdx >= 0 &&
            (loadedMeshCount > 1 || hasSingleNodeTransform)) {
            cgltf_node_transform_world(&data->nodes[meshNodeIdx], nodeMat);
            bakeNodeTransform = true;
            nodeDet3x3 = nodeMat[0] * (nodeMat[5] * nodeMat[10] - nodeMat[6] * nodeMat[9])
                       - nodeMat[4] * (nodeMat[1] * nodeMat[10] - nodeMat[2] * nodeMat[9])
                       + nodeMat[8] * (nodeMat[1] * nodeMat[6]  - nodeMat[2] * nodeMat[5]);
        }

        for (cgltf_size pIdx = 0; pIdx < mesh.primitives_count; ++pIdx) {
            const cgltf_primitive& prim = mesh.primitives[pIdx];
            if (prim.type != cgltf_primitive_type_triangles) continue;

            const cgltf_accessor* posAcc = nullptr;
            const cgltf_accessor* normAcc = nullptr;
            const cgltf_accessor* uvAcc = nullptr;
            const cgltf_accessor* tanAcc = nullptr;
            const cgltf_accessor* colorAcc = nullptr;
            const cgltf_accessor* jointsAcc = nullptr;
            const cgltf_accessor* weightsAcc = nullptr;

            for (cgltf_size aIdx = 0; aIdx < prim.attributes_count; ++aIdx) {
                const auto& attr = prim.attributes[aIdx];
                if (attr.type == cgltf_attribute_type_position) posAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_normal) normAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_texcoord && (!uvAcc || attr.index == 0)) uvAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_tangent) tanAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_color && (!colorAcc || attr.index == 0)) colorAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_joints && (!jointsAcc || attr.index == 0)) jointsAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_weights && (!weightsAcc || attr.index == 0)) weightsAcc = attr.data;
            }

            if (!posAcc) continue;

            std::vector<ModelVertex> vertices(posAcc->count);
            for (cgltf_size v = 0; v < posAcc->count; ++v) {
                float pos[3] = {0};
                cgltf_accessor_read_float(posAcc, v, pos, 3);
                Vec3 vp(pos[0], pos[1], pos[2]);
                if (bakeNodeTransform) {
                    vp = Vec3(
                        nodeMat[0] * pos[0] + nodeMat[4] * pos[1] + nodeMat[8]  * pos[2] + nodeMat[12],
                        nodeMat[1] * pos[0] + nodeMat[5] * pos[1] + nodeMat[9]  * pos[2] + nodeMat[13],
                        nodeMat[2] * pos[0] + nodeMat[6] * pos[1] + nodeMat[10] * pos[2] + nodeMat[14]
                    );
                }
                vertices[v].Position = vp;
                if (colorAcc) {
                    float vc[4] = {1.0f, 1.0f, 1.0f, 1.0f};
                    const cgltf_size numComp = std::min<cgltf_size>(cgltf_num_components(colorAcc->type), 4u);
                    if (numComp >= 3u && cgltf_accessor_read_float(colorAcc, v, vc, numComp)) {
                        vertices[v].Color = Vec3(std::clamp(vc[0], 0.0f, 1.0f),
                                                 std::clamp(vc[1], 0.0f, 1.0f),
                                                 std::clamp(vc[2], 0.0f, 1.0f));
                    } else {
                        vertices[v].Color = Vec3(1.0f, 1.0f, 1.0f);
                    }
                } else {
                    vertices[v].Color = Vec3(1.0f, 1.0f, 1.0f);
                }

                minPos.x = std::min(minPos.x, vp.x);
                minPos.y = std::min(minPos.y, vp.y);
                minPos.z = std::min(minPos.z, vp.z);
                maxPos.x = std::max(maxPos.x, vp.x);
                maxPos.y = std::max(maxPos.y, vp.y);
                maxPos.z = std::max(maxPos.z, vp.z);

                if (normAcc) {
                    float norm[3] = {0, 1, 0};
                    cgltf_accessor_read_float(normAcc, v, norm, 3);
                    Vec3 vn(norm[0], norm[1], norm[2]);
                    if (bakeNodeTransform) {
                        vn = Vec3(
                            nodeMat[0] * norm[0] + nodeMat[4] * norm[1] + nodeMat[8]  * norm[2],
                            nodeMat[1] * norm[0] + nodeMat[5] * norm[1] + nodeMat[9]  * norm[2],
                            nodeMat[2] * norm[0] + nodeMat[6] * norm[1] + nodeMat[10] * norm[2]
                        );
                        if (vn.LengthSquared() > 1e-8f) vn = vn.Normalized();
                        else vn = Vec3(0, 1, 0);
                    }
                    vertices[v].Normal = vn;
                } else {
                    vertices[v].Normal = Vec3(0, 1, 0);
                }

                if (uvAcc) {
                    float uv[2] = {0};
                    cgltf_accessor_read_float(uvAcc, v, uv, 2);
                    vertices[v].TexCoord = Vec2(uv[0], uv[1]);
                } else {
                    vertices[v].TexCoord = Vec2(0, 0);
                }

                if (tanAcc) {
                    float tan[4] = {1, 0, 0, 1};
                    cgltf_accessor_read_float(tanAcc, v, tan, 4);
                    Vec3 vt(tan[0], tan[1], tan[2]);
                    float tSign = (tan[3] < 0.0f) ? -1.0f : 1.0f;
                    if (bakeNodeTransform) {
                        vt = Vec3(
                            nodeMat[0] * tan[0] + nodeMat[4] * tan[1] + nodeMat[8]  * tan[2],
                            nodeMat[1] * tan[0] + nodeMat[5] * tan[1] + nodeMat[9]  * tan[2],
                            nodeMat[2] * tan[0] + nodeMat[6] * tan[1] + nodeMat[10] * tan[2]
                        );
                        if (nodeDet3x3 < 0.0f) tSign = -tSign;
                    }
                    const Vec3& n = vertices[v].Normal;
                    vt = vt - n * Vec3::Dot(n, vt);
                    if (vt.LengthSquared() > 1e-8f) vt = vt.Normalized();
                    else vt = Vec3(1.0f, 0.0f, 0.0f);
                    vertices[v].Tangent = vt;
                    vertices[v].TangentSign = tSign;
                } else {
                    vertices[v].Tangent = Vec3(0.0f, 0.0f, 0.0f);
                    vertices[v].TangentSign = 1.0f;
                }
            }

            std::vector<uint32_t> indices;
            if (prim.indices) {
                indices.resize(prim.indices->count);
                for (cgltf_size i = 0; i < prim.indices->count; ++i) {
                    indices[i] = static_cast<uint32_t>(cgltf_accessor_read_index(prim.indices, i));
                }
            } else {
                indices.resize(vertices.size());
                for (size_t i = 0; i < vertices.size(); ++i) indices[i] = static_cast<uint32_t>(i);
            }

            // Compute smooth area-weighted vertex normals if glTF primitive omitted NORMAL attribute
            // (common on AI-generated geometry meshes such as Hunyuan3D-2 shape .glb outputs).
            if (!normAcc && indices.size() >= 3) {
                for (auto& v : vertices) {
                    v.Normal = Vec3(0.0f, 0.0f, 0.0f);
                }
                for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                    const uint32_t ia = indices[i + 0];
                    const uint32_t ib = indices[i + 1];
                    const uint32_t ic = indices[i + 2];
                    if (ia >= vertices.size() || ib >= vertices.size() || ic >= vertices.size()) continue;
                    const Vec3 fn = Vec3::Cross(vertices[ib].Position - vertices[ia].Position,
                                                vertices[ic].Position - vertices[ia].Position);
                    vertices[ia].Normal = vertices[ia].Normal + fn;
                    vertices[ib].Normal = vertices[ib].Normal + fn;
                    vertices[ic].Normal = vertices[ic].Normal + fn;
                }
                for (auto& v : vertices) {
                    const float lenSq = v.Normal.LengthSquared();
                    v.Normal = (lenSq > 1e-12f) ? (v.Normal * (1.0f / std::sqrt(lenSq))) : Vec3(0.0f, 1.0f, 0.0f);
                }
            }

            // Generate clean triplanar box-projected UVs when glTF omitted TEXCOORD_0 so PBR materials tile seamlessly
            if (!uvAcc && !vertices.empty()) {
                const float invSpan = 1.0f / std::max(0.25f, std::max({ maxPos.x - minPos.x, maxPos.y - minPos.y, maxPos.z - minPos.z }) * 0.5f);
                for (auto& v : vertices) {
                    const float ax = std::abs(v.Normal.x);
                    const float ay = std::abs(v.Normal.y);
                    const float az = std::abs(v.Normal.z);
                    if (ax >= ay && ax >= az) {
                        v.TexCoord = Vec2(v.Position.z * invSpan, v.Position.y * invSpan);
                    } else if (ay >= az) {
                        v.TexCoord = Vec2(v.Position.x * invSpan, v.Position.z * invSpan);
                    } else {
                        v.TexCoord = Vec2(v.Position.x * invSpan, v.Position.y * invSpan);
                    }
                }
            }

            if (!tanAcc && indices.size() >= 3) {
                ComputeSmoothTangentsWithHandedness(vertices, indices);
            }
            if (indices.size() >= 3) {
                Model::ComputeSmoothNormals(vertices, indices);
            }

            // Morph targets (blendshapes): sparse per-submesh deltas with the import node transform applied.
            // Target names come from mesh.extras.targetNames (cgltf target_names), else morph_<index>.
            std::vector<MorphTargetDelta> morphDeltas;
            const auto morphLinear = [&](const float* d) {
                if (!bakeNodeTransform) return Vec3(d[0], d[1], d[2]);
                return Vec3(
                    nodeMat[0] * d[0] + nodeMat[4] * d[1] + nodeMat[8] * d[2],
                    nodeMat[1] * d[0] + nodeMat[5] * d[1] + nodeMat[9] * d[2],
                    nodeMat[2] * d[0] + nodeMat[6] * d[1] + nodeMat[10] * d[2]);
            };
            for (cgltf_size t = 0; t < prim.targets_count; ++t) {
                const cgltf_morph_target& target = prim.targets[t];
                const cgltf_accessor* dPosAcc = nullptr;
                const cgltf_accessor* dNrmAcc = nullptr;
                for (cgltf_size a = 0; a < target.attributes_count; ++a) {
                    const cgltf_attribute& attr = target.attributes[a];
                    if (attr.type == cgltf_attribute_type_position) dPosAcc = attr.data;
                    else if (attr.type == cgltf_attribute_type_normal) dNrmAcc = attr.data;
                }
                if (!dPosAcc || dPosAcc->count != vertices.size()) continue;
                if (dNrmAcc && dNrmAcc->count != vertices.size()) dNrmAcc = nullptr;

                std::string targetName = "morph_" + std::to_string(t);
                if (mesh.target_names && t < mesh.target_names_count && mesh.target_names[t]) {
                    targetName = mesh.target_names[t];
                }
                size_t modelTarget = m_MorphTargetNames.size();
                for (size_t n = 0; n < m_MorphTargetNames.size(); ++n) {
                    if (m_MorphTargetNames[n] == targetName) { modelTarget = n; break; }
                }
                if (modelTarget == m_MorphTargetNames.size()) {
                    m_MorphTargetNames.push_back(targetName);
                    m_MorphWeights.push_back(t < mesh.weights_count ? mesh.weights[t] : 0.0f);
                }

                MorphTargetDelta delta;
                delta.TargetIndex = static_cast<uint32_t>(modelTarget);
                delta.PositionDeltas.resize(vertices.size());
                for (cgltf_size v = 0; v < vertices.size(); ++v) {
                    float d[3] = {0.0f, 0.0f, 0.0f};
                    cgltf_accessor_read_float(dPosAcc, v, d, 3);
                    delta.PositionDeltas[v] = morphLinear(d);
                }
                if (dNrmAcc) {
                    delta.NormalDeltas.resize(vertices.size());
                    for (cgltf_size v = 0; v < vertices.size(); ++v) {
                        float d[3] = {0.0f, 0.0f, 0.0f};
                        cgltf_accessor_read_float(dNrmAcc, v, d, 3);
                        delta.NormalDeltas[v] = morphLinear(d);
                    }
                }
                morphDeltas.push_back(std::move(delta));
            }

            Submesh sub;
            sub.VertexCount = vertices.size();
            sub.IndexCount = indices.size();
            sub.HasIndices = true;
            sub.CPUBuffers_Vertices = vertices;
            sub.CPUBuffers_Indices = indices;
            if (!morphDeltas.empty()) {
                sub.MorphBaseVertices = vertices;
                sub.MorphDeltas = std::move(morphDeltas);
            }

            int subSkinIdx = -1;
            if (jointsAcc && weightsAcc && meshSkinIdx >= 0 && static_cast<size_t>(meshSkinIdx) < m_VrmSkins.size()) {
                const size_t jointCount = m_VrmSkins[meshSkinIdx].JointNodeIndices.size();
                if (jointCount > 0) {
                    subSkinIdx = meshSkinIdx;
                    sub.SkinClusterCount = jointCount;
                    sub.CPUBuffers_SkinInfluences.resize(vertices.size());
                    for (cgltf_size v = 0; v < vertices.size(); ++v) {
                        cgltf_uint jIdx[4] = {0, 0, 0, 0};
                        float jW[4] = {1.0f, 0.0f, 0.0f, 0.0f};
                        if (v < jointsAcc->count) cgltf_accessor_read_uint(jointsAcc, v, jIdx, 4);
                        if (v < weightsAcc->count) cgltf_accessor_read_float(weightsAcc, v, jW, 4);
                        SkinInfluence& inf = sub.CPUBuffers_SkinInfluences[v];
                        float wSum = 0.0f;
                        for (int k = 0; k < 4; ++k) {
                            inf.JointIndices[k] = (jIdx[k] < jointCount) ? static_cast<uint32_t>(jIdx[k]) : 0u;
                            inf.Weights[k] = (jW[k] > 0.0f) ? jW[k] : 0.0f;
                            wSum += inf.Weights[k];
                        }
                        if (wSum > 1e-6f) {
                            const float invSum = 1.0f / wSum;
                            for (int k = 0; k < 4; ++k) inf.Weights[k] *= invSum;
                        } else {
                            inf.JointIndices[0] = 0u;
                            inf.Weights[0] = 1.0f;
                        }
                    }
                    sub.SkinMatrixData.resize(jointCount * 16, 0.0f);
                    for (size_t j = 0; j < jointCount; ++j) {
                        Mat4 id = Mat4::Identity();
                        std::memcpy(&sub.SkinMatrixData[j * 16], id.m, 16 * sizeof(float));
                    }
                    sub.PrevSkinMatrixData = sub.SkinMatrixData;
                }
            }

            std::string matNameLower;
            if (prim.material) {
                const cgltf_material* mat = prim.material;
                sub.MaterialIndex = static_cast<int>(mat - data->materials);
                if (mat->alpha_mode == cgltf_alpha_mode_mask) {
                    sub.AlphaMode = MaterialAlphaMode::Mask;
                } else if (mat->alpha_mode == cgltf_alpha_mode_blend) {
                    sub.AlphaMode = MaterialAlphaMode::Blend;
                } else {
                    sub.AlphaMode = MaterialAlphaMode::Opaque;
                }
                sub.AlphaCutoff = mat->alpha_cutoff;
                sub.DoubleSided = (mat->double_sided != 0) || (sub.AlphaMode == MaterialAlphaMode::Mask);
                sub.HasAlphaCutout = (sub.AlphaMode == MaterialAlphaMode::Mask);

                const cgltf_image* occImg = (mat->occlusion_texture.texture && mat->occlusion_texture.texture->image)
                    ? mat->occlusion_texture.texture->image : nullptr;
                const cgltf_image* mrImg = nullptr;

                if (mat->has_pbr_metallic_roughness) {
                    const auto& pbr = mat->pbr_metallic_roughness;
                    sub.BaseColorFactor = Vec4(
                        pbr.base_color_factor[0], pbr.base_color_factor[1],
                        pbr.base_color_factor[2], pbr.base_color_factor[3]);
                    sub.MetallicFactor = pbr.metallic_factor;
                    sub.RoughnessFactor = pbr.roughness_factor;
                    if (pbr.base_color_texture.texture && pbr.base_color_texture.texture->image) {
                        sub.AlbedoMap = loadGltfImage(pbr.base_color_texture.texture->image, true, sub.CachedAlbedoPath);
                    }
                    if (pbr.metallic_roughness_texture.texture && pbr.metallic_roughness_texture.texture->image) {
                        mrImg = pbr.metallic_roughness_texture.texture->image;
                    }
                }
                if (mat->normal_texture.texture && mat->normal_texture.texture->image) {
                    sub.NormalMap = loadGltfImage(mat->normal_texture.texture->image, false, sub.CachedNormalPath);
                }

                const float emissiveStrength = mat->has_emissive_strength
                    ? mat->emissive_strength.emissive_strength : 1.0f;
                sub.EmissiveFactor = Vec3(
                    mat->emissive_factor[0] * emissiveStrength,
                    mat->emissive_factor[1] * emissiveStrength,
                    mat->emissive_factor[2] * emissiveStrength);
                if (mat->emissive_texture.texture && mat->emissive_texture.texture->image) {
                    sub.EmissiveMap = loadGltfImage(mat->emissive_texture.texture->image, true, sub.CachedEmissivePath);
                }

                if (occImg) {
                    sub.OcclusionMap = loadGltfImage(occImg, false, sub.CachedOcclusionPath);
                }

                if (mrImg) {
                    bool isPackedORM = (mrImg == occImg);
                    if (!isPackedORM && mrImg->uri) {
                        std::string uriLower = mrImg->uri;
                        std::transform(uriLower.begin(), uriLower.end(), uriLower.begin(), [](unsigned char c) {
                            return static_cast<char>(std::tolower(c));
                        });
                        if (uriLower.find("_arm") != std::string::npos || uriLower.find("_orm") != std::string::npos) {
                            isPackedORM = true;
                        }
                    }

                    if (isPackedORM) {
                        sub.ORMMap = loadGltfImage(mrImg, false, sub.CachedORMPath);
                        sub.HasPackedORM = (sub.ORMMap != nullptr || !sub.CachedORMPath.empty());
                    } else {
                        std::string mrPath;
                        const uint8_t* mrBytes = nullptr;
                        size_t mrLen = 0;
                        if (mrImg->buffer_view && mrImg->buffer_view->buffer &&
                            mrImg->buffer_view->buffer->data && mrImg->buffer_view->size > 0) {
                            mrBytes = static_cast<const uint8_t*>(mrImg->buffer_view->buffer->data) + mrImg->buffer_view->offset;
                            mrLen = static_cast<size_t>(mrImg->buffer_view->size);
                        } else if (mrImg->uri) {
                            mrPath = resolveTexPath(mrImg->uri);
                            sub.CachedORMPath = mrPath;
                        }

                        std::string occPath = sub.CachedOcclusionPath;
                        const uint8_t* occBytes = nullptr;
                        size_t occLen = 0;
                        if (occImg) {
                            if (occImg->buffer_view && occImg->buffer_view->buffer &&
                                occImg->buffer_view->buffer->data && occImg->buffer_view->size > 0) {
                                occBytes = static_cast<const uint8_t*>(occImg->buffer_view->buffer->data) + occImg->buffer_view->offset;
                                occLen = static_cast<size_t>(occImg->buffer_view->size);
                            } else if (occPath.empty() && occImg->uri) {
                                occPath = resolveTexPath(occImg->uri);
                                sub.CachedOcclusionPath = occPath;
                            }
                        }

                        sub.HasPackedORM = (occImg != nullptr);
                        if ((!tl_DeferGPUAndTextures && !mrPath.empty()) || (mrBytes != nullptr && mrLen > 0)) {
                            std::string cacheTag = m_FilePath + "#img:" + std::to_string(mrImg - data->images);
                            if (occImg) {
                                cacheTag += "#occ:" + std::to_string(occImg - data->images);
                            }
                            sub.ORMMap = Texture2D::GetOrLoadGLTFMetallicRoughnessORM(
                                mrPath, mrBytes, mrLen, occPath, occBytes, occLen, cacheTag);
                        }
                    }
                }

                if (mat->name && strlen(mat->name) > 0) {
                    matNameLower = mat->name;
                    std::transform(matNameLower.begin(), matNameLower.end(), matNameLower.begin(), [](unsigned char c) {
                        return static_cast<char>(std::tolower(c));
                    });
                }
                sub.Role = Model::ClassifySubmeshRole(matNameLower);

                // Parse VRM 1.0 VRMC_materials_mtoon / KHR_materials_unlit or VRM 0.x materialProperties
                bool hasUnlitExt = false;
                bool hasMToon1Ext = false;
                for (cgltf_size me = 0; me < mat->extensions_count; ++me) {
                    const cgltf_extension& mex = mat->extensions[me];
                    if (!mex.name) continue;
                    if (std::strcmp(mex.name, "KHR_materials_unlit") == 0) {
                        hasUnlitExt = true;
                    } else if (std::strcmp(mex.name, "VRMC_materials_mtoon") == 0 && mex.data) {
                        auto parsedMtoon = JsonValue::Parse(mex.data);
                        if (parsedMtoon && parsedMtoon->IsObject()) {
                            hasMToon1Ext = true;
                            sub.IsMToon = true;
                            const JsonValue& mt = *parsedMtoon;

                            const JsonValue& scArr = mt.Get("shadeColorFactor");
                            if (scArr.IsArray() && scArr.Size() >= 3) {
                                sub.ShadeColorFactor = Vec3(
                                    std::clamp(scArr[0].AsFloat(1.0f), 0.0f, 1.0f),
                                    std::clamp(scArr[1].AsFloat(1.0f), 0.0f, 1.0f),
                                    std::clamp(scArr[2].AsFloat(1.0f), 0.0f, 1.0f));
                            }
                            sub.ShadingShiftFactor = std::clamp(mt.GetFloat("shadingShiftFactor", 0.0f), -1.0f, 1.0f);
                            sub.ShadingToonyFactor = std::clamp(mt.GetFloat("shadingToonyFactor", 0.9f), 0.0f, 1.0f);

                            const JsonValue& rcArr = mt.Get("parametricRimColorFactor");
                            if (rcArr.IsArray() && rcArr.Size() >= 3) {
                                sub.RimColorFactor = Vec3(
                                    std::max(0.0f, rcArr[0].AsFloat(0.0f)),
                                    std::max(0.0f, rcArr[1].AsFloat(0.0f)),
                                    std::max(0.0f, rcArr[2].AsFloat(0.0f)));
                            }
                            sub.RimFresnelPower = std::max(0.01f, mt.GetFloat("parametricRimFresnelPowerFactor", 1.0f));
                            const float rimMixVal = mt.Contains("rimLightingMixFactor")
                                ? mt.GetFloat("rimLightingMixFactor", 1.0f)
                                : mt.GetFloat("parametricRimLightingMixFactor", 1.0f);
                            sub.RimLightingMixFactor = std::clamp(rimMixVal, 0.0f, 1.0f);
                            sub.RimLiftFactor = std::clamp(mt.GetFloat("parametricRimLiftFactor", 0.0f), 0.0f, 1.0f);

                            sub.GiEqualizationFactor = std::clamp(mt.GetFloat("giEqualizationFactor", 0.9f), 0.0f, 1.0f);
                            sub.RenderQueueOffset = mt.GetInt("renderQueueOffsetNumber", 0);

                            const std::string owMode = mt.GetString("outlineWidthMode", "none");
                            if (owMode == "worldCoordinates") {
                                sub.OutlineMode = OutlineWidthMode::WorldCoordinates;
                            } else if (owMode == "screenCoordinates") {
                                sub.OutlineMode = OutlineWidthMode::ScreenCoordinates;
                            } else {
                                sub.OutlineMode = OutlineWidthMode::None;
                            }
                            sub.OutlineWidthFactor = std::max(0.0f, mt.GetFloat("outlineWidthFactor", 0.0f));
                            sub.OutlineLightingMixFactor = std::clamp(mt.GetFloat("outlineLightingMixFactor", 1.0f), 0.0f, 1.0f);
                            const JsonValue& ocArr = mt.Get("outlineColorFactor");
                            if (ocArr.IsArray() && ocArr.Size() >= 3) {
                                sub.OutlineColorFactor = Vec3(
                                    std::clamp(ocArr[0].AsFloat(0.0f), 0.0f, 1.0f),
                                    std::clamp(ocArr[1].AsFloat(0.0f), 0.0f, 1.0f),
                                    std::clamp(ocArr[2].AsFloat(0.0f), 0.0f, 1.0f));
                            }

                            auto resolveGltfTexIdx = [&](int texIdx, bool sRGB, std::string& cachedPath) -> std::shared_ptr<Texture2D> {
                                if (texIdx < 0 || static_cast<cgltf_size>(texIdx) >= data->textures_count) return nullptr;
                                const cgltf_texture& tex = data->textures[texIdx];
                                return tex.image ? loadGltfImage(tex.image, sRGB, cachedPath) : nullptr;
                            };

                            const JsonValue& shadeTexObj = mt.Get("shadeMultiplyTexture");
                            if (shadeTexObj.IsObject()) {
                                const int idx = shadeTexObj.GetInt("index", -1);
                                sub.ShadeMap = resolveGltfTexIdx(idx, true, sub.CachedShadePath);
                            }
                            const JsonValue& matcapTexObj = mt.Get("matcapTexture");
                            if (matcapTexObj.IsObject()) {
                                const int idx = matcapTexObj.GetInt("index", -1);
                                sub.MatcapMap = resolveGltfTexIdx(idx, true, sub.CachedMatcapPath);
                            }
                            const JsonValue& mcArr = mt.Get("matcapFactor");
                            if (mcArr.IsArray() && mcArr.Size() >= 3) {
                                sub.MatcapFactor = Vec3(
                                    std::max(0.0f, mcArr[0].AsFloat(1.0f)),
                                    std::max(0.0f, mcArr[1].AsFloat(1.0f)),
                                    std::max(0.0f, mcArr[2].AsFloat(1.0f)));
                            } else if (sub.MatcapMap) {
                                sub.MatcapFactor = Vec3(1.0f, 1.0f, 1.0f);
                            }
                            const JsonValue& outTexObj = mt.Get("outlineWidthMultiplyTexture");
                            if (outTexObj.IsObject()) {
                                const int idx = outTexObj.GetInt("index", -1);
                                sub.OutlineWidthMap = resolveGltfTexIdx(idx, false, sub.CachedOutlineWidthPath);
                            }
                        }
                    }
                }

                if (!hasMToon1Ext && sub.MaterialIndex >= 0 &&
                    static_cast<size_t>(sub.MaterialIndex) < vrm0xMaterials.size()) {
                    const auto& vp = vrm0xMaterials[static_cast<size_t>(sub.MaterialIndex)];
                    ApplyVrm0xMaterialPropsToSubmesh(vp, sub);
                    auto resolveGltfTexIdx = [&](int texIdx, bool sRGB, std::string& cachedPath) -> std::shared_ptr<Texture2D> {
                        if (texIdx < 0 || static_cast<cgltf_size>(texIdx) >= data->textures_count) return nullptr;
                        const cgltf_texture& tex = data->textures[texIdx];
                        return tex.image ? loadGltfImage(tex.image, sRGB, cachedPath) : nullptr;
                    };
                    if (vp.ShadeTextureIndex >= 0) {
                        sub.ShadeMap = resolveGltfTexIdx(vp.ShadeTextureIndex, true, sub.CachedShadePath);
                    }
                    if (vp.MatcapTextureIndex >= 0) {
                        sub.MatcapMap = resolveGltfTexIdx(vp.MatcapTextureIndex, true, sub.CachedMatcapPath);
                    }
                    if (vp.OutlineWidthTextureIndex >= 0) {
                        sub.OutlineWidthMap = resolveGltfTexIdx(vp.OutlineWidthTextureIndex, false, sub.CachedOutlineWidthPath);
                    }
                }

                if (sub.IsMToon || hasUnlitExt) {
                    sub.MetallicFactor = 0.0f;
                    if (sub.RoughnessFactor >= 0.99f) {
                        sub.RoughnessFactor = 0.72f;
                    }
                }

                // glTF 2.0 KHR_materials_specular PBR wiring & dielectric fix:
                // Many production glTF exports (e.g. NVIDIA ORCA / Amazon Lumberyard Bistro) place packed
                // (G=Roughness, B=Metallic) maps in KHR_materials_specular.specularTexture and omit metallicFactor
                // (causing cgltf to default metallic_factor to 1.0 = pure chrome!). Wire the real specular/ORM map
                // and assign physically grounded roughness, clearcoat, emissive, and botanical SSS parameters.
                if (!mrImg && mat->has_specular) {
                    const cgltf_image* specImg = (mat->specular.specular_texture.texture &&
                                                  mat->specular.specular_texture.texture->image)
                        ? mat->specular.specular_texture.texture->image : nullptr;
                    if (specImg) {
                        sub.ORMMap = loadGltfImage(specImg, false, sub.CachedORMPath);
                        sub.HasPackedORM = (sub.ORMMap != nullptr || !sub.CachedORMPath.empty());
                    }

                    const bool isGlass = (mat->has_transmission && mat->transmission.transmission_factor > 0.1f) ||
                                         matNameLower.find("glass") != std::string::npos ||
                                         matNameLower.find("window") != std::string::npos ||
                                         matNameLower.find("headlight") != std::string::npos ||
                                         matNameLower.find("bottle") != std::string::npos;
                    const bool isMetal = matNameLower.find("metal") != std::string::npos ||
                                         matNameLower.find("chrome") != std::string::npos ||
                                         matNameLower.find("brass") != std::string::npos ||
                                         matNameLower.find("copper") != std::string::npos ||
                                         matNameLower.find("iron") != std::string::npos ||
                                         matNameLower.find("steel") != std::string::npos ||
                                         matNameLower.find("gold") != std::string::npos ||
                                         matNameLower.find("bollard") != std::string::npos ||
                                         matNameLower.find("lamp") != std::string::npos ||
                                         matNameLower.find("railing") != std::string::npos ||
                                         matNameLower.find("balcony") != std::string::npos ||
                                         matNameLower.find("antenna") != std::string::npos ||
                                         matNameLower.find("streetlight") != std::string::npos;
                    const bool isPaintedVehicle = matNameLower.find("vespa") != std::string::npos;
                    const bool isStoneOrBrick = matNameLower.find("brick") != std::string::npos ||
                                                matNameLower.find("stone") != std::string::npos ||
                                                matNameLower.find("concrete") != std::string::npos ||
                                                matNameLower.find("plaster") != std::string::npos ||
                                                matNameLower.find("stucco") != std::string::npos ||
                                                matNameLower.find("roof") != std::string::npos ||
                                                matNameLower.find("ceramic") != std::string::npos ||
                                                matNameLower.find("planter") != std::string::npos;
                    const bool isWetCobble = matNameLower.find("cobble") != std::string::npos &&
                                             matNameLower.find("wet") != std::string::npos;
                    const bool isCobble = matNameLower.find("cobble") != std::string::npos ||
                                          matNameLower.find("road") != std::string::npos ||
                                          matNameLower.find("street") != std::string::npos ||
                                          matNameLower.find("curb") != std::string::npos ||
                                          matNameLower.find("sidewalk") != std::string::npos;
                    const bool isBotanical = matNameLower.find("foliage") != std::string::npos ||
                                             matNameLower.find("leaf") != std::string::npos ||
                                             matNameLower.find("leaves") != std::string::npos ||
                                             matNameLower.find("hedge") != std::string::npos ||
                                             matNameLower.find("flower") != std::string::npos ||
                                             matNameLower.find("ivy") != std::string::npos;
                    const bool isCloth = matNameLower.find("fabric") != std::string::npos ||
                                         matNameLower.find("awning") != std::string::npos ||
                                         matNameLower.find("banner") != std::string::npos;
                    const bool isPaintedWood = matNameLower.find("wood_painted") != std::string::npos ||
                                               matNameLower.find("main_door") != std::string::npos;

                    if (sub.HasPackedORM) {
                        // ORM texture's B channel carries per-pixel metallic (0..1) and G channel carries roughness
                        sub.MetallicFactor = 0.0f;
                        if (isGlass) {
                            sub.RoughnessFactor = 0.18f;
                            sub.ClearCoat = 0.42f;
                            sub.ClearCoatRoughness = 0.08f;
                        } else if (isPaintedVehicle) {
                            sub.RoughnessFactor = 0.85f;
                            sub.ClearCoat = 0.88f;
                            sub.ClearCoatRoughness = 0.05f;
                        } else if (isWetCobble) {
                            // Physically damp Parisian granite: deep charcoal-warm stone with controlled specular glints (no icy white glare)
                            sub.BaseColorFactor.x *= 0.58f;
                            sub.BaseColorFactor.y *= 0.56f;
                            sub.BaseColorFactor.z *= 0.53f;
                            sub.RoughnessFactor = 0.52f;
                            sub.ClearCoat = 0.08f;
                            sub.ClearCoatRoughness = 0.18f;
                        } else if (isMetal) {
                            sub.RoughnessFactor = 0.50f;
                        } else if (isPaintedWood) {
                            sub.RoughnessFactor = 0.58f;
                            sub.ClearCoat = 0.24f;
                            sub.ClearCoatRoughness = 0.14f;
                        } else if (isCobble) {
                            sub.BaseColorFactor.x *= 0.86f;
                            sub.BaseColorFactor.y *= 0.83f;
                            sub.BaseColorFactor.z *= 0.78f;
                            sub.RoughnessFactor = 0.88f;
                        } else if (isBotanical) {
                            sub.RoughnessFactor = 0.92f;
                            sub.SSSStrength = 0.55f;
                        } else if (isCloth) {
                            sub.RoughnessFactor = 1.0f;
                        } else if (isStoneOrBrick) {
                            sub.RoughnessFactor = 1.0f;
                        } else {
                            sub.RoughnessFactor = 0.92f;
                        }
                    } else if (sub.MetallicFactor >= 0.99f) {
                        sub.MetallicFactor = 0.0f;
                        if (isGlass) {
                            sub.MetallicFactor = 0.04f;
                            sub.RoughnessFactor = 0.10f;
                            sub.ClearCoat = 0.65f;
                            sub.ClearCoatRoughness = 0.04f;
                        } else if (isPaintedVehicle) {
                            sub.MetallicFactor = 0.25f;
                            sub.RoughnessFactor = 0.22f;
                            sub.ClearCoat = 0.88f;
                            sub.ClearCoatRoughness = 0.05f;
                        } else if (isMetal) {
                            sub.MetallicFactor = 0.85f;
                            sub.RoughnessFactor = 0.32f;
                        } else if (isWetCobble) {
                            sub.RoughnessFactor = 0.28f;
                            sub.ClearCoat = 0.32f;
                            sub.ClearCoatRoughness = 0.14f;
                        } else if (isCobble) {
                            sub.RoughnessFactor = 0.58f;
                        } else if (isStoneOrBrick) {
                            sub.RoughnessFactor = 0.84f;
                        } else if (isBotanical) {
                            sub.RoughnessFactor = 0.78f;
                            sub.SSSStrength = 0.55f;
                        } else if (isCloth) {
                            sub.RoughnessFactor = 0.84f;
                        } else {
                            sub.RoughnessFactor = std::clamp(sub.RoughnessFactor, 0.48f, 0.86f);
                        }
                    }

                    // Ensure glowing lantern/bulb materials without explicit glTF emissiveFactor still emit warm light
                    if (sub.EmissiveFactor.x + sub.EmissiveFactor.y + sub.EmissiveFactor.z < 0.05f &&
                        (matNameLower.find("lanternemissive") != std::string::npos ||
                         matNameLower.find("spotlight_emissive") != std::string::npos ||
                         matNameLower.find("light_bulb") != std::string::npos)) {
                        sub.EmissiveFactor = Vec3(1.0f, 0.72f, 0.36f);
                    }
                }

                if (!sub.AlbedoMap && !matNameLower.empty() && !m_IsVRMModel) {
                    std::vector<std::string> keys;
                    if (matNameLower.find("leave") != std::string::npos || matNameLower.find("leaf") != std::string::npos || matNameLower.find("foliage") != std::string::npos) {
                        keys = {"leave", "leaf", "foliage"};
                    } else if (matNameLower.find("twig") != std::string::npos) {
                        keys = {"twig"};
                    } else if (matNameLower.find("branch") != std::string::npos) {
                        keys = {"branch"};
                    } else if (matNameLower.find("bark") != std::string::npos) {
                        keys = {"bark"};
                    } else if (matNameLower.find("trunk") != std::string::npos) {
                        keys = {"trunk"};
                    }

                    std::string fbOrmPath, fbRoughPath, fbMetalPath, fbAoPath;
                    std::vector<std::filesystem::path> searchDirs = { modelDir / "textures", modelDir };
                    for (const auto& sdir : searchDirs) {
                        if (!std::filesystem::exists(sdir) || !std::filesystem::is_directory(sdir)) continue;
                        for (const auto& entry : std::filesystem::directory_iterator(sdir)) {
                            if (!entry.is_regular_file()) continue;
                            std::string stem = entry.path().stem().string();
                            std::transform(stem.begin(), stem.end(), stem.begin(), ::tolower);

                            bool matched = false;
                            for (const auto& k : keys) {
                                if (stem.find(k) != std::string::npos) { matched = true; break; }
                            }
                            if (!matched && !keys.empty()) continue;

                            if (!sub.AlbedoMap && sub.CachedAlbedoPath.empty() && (stem.find("diff") != std::string::npos || stem.find("albedo") != std::string::npos || stem.find("basecolor") != std::string::npos || stem.find("col") != std::string::npos)) {
                                sub.AlbedoMap = LoadTexOrDefer(entry.path().string(), true, sub.CachedAlbedoPath);
                            }
                            if (!sub.NormalMap && sub.CachedNormalPath.empty() && (stem.find("nor") != std::string::npos || stem.find("normal") != std::string::npos)) {
                                sub.NormalMap = LoadTexOrDefer(entry.path().string(), false, sub.CachedNormalPath);
                            }
                            if (!sub.ORMMap && sub.CachedORMPath.empty()) {
                                if (fbOrmPath.empty() && (stem.find("_arm") != std::string::npos || stem.find("_orm") != std::string::npos)) {
                                    fbOrmPath = entry.path().string();
                                } else if (fbRoughPath.empty() && stem.find("rough") != std::string::npos) {
                                    fbRoughPath = entry.path().string();
                                } else if (fbMetalPath.empty() && stem.find("metal") != std::string::npos) {
                                    fbMetalPath = entry.path().string();
                                } else if (fbAoPath.empty() && (stem.find("_ao") != std::string::npos || stem.find("occlusion") != std::string::npos)) {
                                    fbAoPath = entry.path().string();
                                }
                            }
                        }
                    }
                    if (!sub.ORMMap && sub.CachedORMPath.empty()) {
                        if (!fbOrmPath.empty()) {
                            sub.ORMMap = LoadTexOrDefer(fbOrmPath, false, sub.CachedORMPath);
                            sub.HasPackedORM = true;
                        } else if (!fbRoughPath.empty() || !fbMetalPath.empty() || !fbAoPath.empty()) {
                            sub.CachedORMPath = !fbRoughPath.empty() ? fbRoughPath : (!fbMetalPath.empty() ? fbMetalPath : fbAoPath);
                            if (!fbAoPath.empty()) sub.CachedOcclusionPath = fbAoPath;
                            sub.HasPackedORM = true;
                            if (!tl_DeferGPUAndTextures) {
                                sub.ORMMap = Texture2D::GetOrLoadPackedORM(fbAoPath, fbRoughPath, fbMetalPath);
                            }
                        }
                    }
                }
            }

            if (sub.AlbedoMap || sub.NormalMap || sub.ORMMap || sub.OcclusionMap || sub.EmissiveMap) {
                anyPrimitiveMaterialTex = true;
            }
            if (sub.AlbedoMap) {
                m_HasCustomTextures = true;
                if (!m_AlbedoMap && data->materials_count <= 1) m_AlbedoMap = sub.AlbedoMap;
                if (sub.AlphaMode != MaterialAlphaMode::Blend && sub.AlbedoMap->HasAlphaCutout()) {
                    sub.HasAlphaCutout = true;
                    sub.DoubleSided = true;
                }
            }
            if (sub.NormalMap && !m_NormalMap && data->materials_count <= 1) m_NormalMap = sub.NormalMap;
            if (sub.ORMMap && !m_RoughnessMap && data->materials_count <= 1) m_RoughnessMap = sub.ORMMap;

            if (m_IsVRMModel || sub.IsMToon) {
                sub.IsFoliage = false;
                sub.SSSStrength = 0.0f;
            } else {
                auto toLower = [](std::string s) {
                    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                    return s;
                };
                const std::string albedoLower = toLower(sub.CachedAlbedoPath);
                const std::string meshNameLower = mesh.name ? toLower(mesh.name) : std::string();
                const std::string modelNameLower = toLower(m_Name);
                const MaterialAlphaMode effAlpha = (sub.HasAlphaCutout && sub.AlphaMode != MaterialAlphaMode::Blend)
                    ? MaterialAlphaMode::Mask : sub.AlphaMode;
                sub.IsFoliage = ComputeIsFoliageSubmesh(matNameLower, albedoLower, meshNameLower, modelNameLower, effAlpha);
                sub.SSSStrength = sub.IsFoliage ? 0.45f : 0.0f;
            }

            // Morph submeshes keep their vertex order: CapMega reorders vertices and would misalign the deltas.
            if (sub.MorphDeltas.empty()) {
                CapMegaSubmeshForRealtime(sub, vertices, indices, m_Name);
            }

            if (ShouldUploadGLNow()) {
                UploadSubmeshGL(sub);
                UploadSubmeshSkinGL(sub);
            }

            BuildSubmeshLODs(sub, vertices, indices);
            m_Submeshes.push_back(std::move(sub));
            m_VrmSubmeshSkin.push_back(subSkinIdx);

            m_TotalVertices += vertices.size();
            m_TotalTriangles += indices.size() / 3;
        }
    }

    if (!m_MorphTargetNames.empty()) {
        m_MorphDirty = true;
        UpdateMorphTargets();
    }

    if (!anyPrimitiveMaterialTex && !m_IsVRMModel) {
        std::string fbOrmPath, fbRoughPath, fbMetalPath, fbAoPath;
        for (cgltf_size mIdx = 0; mIdx < data->materials_count; ++mIdx) {
            const cgltf_material& mat = data->materials[mIdx];
            if (mat.has_pbr_metallic_roughness) {
                const auto& pbr = mat.pbr_metallic_roughness;
                if (!m_AlbedoMap && m_CachedAlbedoPath.empty() && pbr.base_color_texture.texture && pbr.base_color_texture.texture->image && pbr.base_color_texture.texture->image->uri) {
                    std::string p = resolveTexPath(pbr.base_color_texture.texture->image->uri);
                    if (!p.empty()) {
                        m_AlbedoMap = LoadTexOrDefer(p, true, m_CachedAlbedoPath);
                    }
                }
                if (!m_RoughnessMap && m_CachedORMPath.empty() && pbr.metallic_roughness_texture.texture && pbr.metallic_roughness_texture.texture->image && pbr.metallic_roughness_texture.texture->image->uri) {
                    std::string p = resolveTexPath(pbr.metallic_roughness_texture.texture->image->uri);
                    if (!p.empty()) {
                        std::string pLower = p;
                        std::transform(pLower.begin(), pLower.end(), pLower.begin(), ::tolower);
                        if (pLower.find("_arm") != std::string::npos || pLower.find("_orm") != std::string::npos) {
                            m_RoughnessMap = LoadTexOrDefer(p, false, m_CachedORMPath);
                        } else {
                            m_CachedORMPath = p;
                            std::string occP;
                            if (mat.occlusion_texture.texture && mat.occlusion_texture.texture->image && mat.occlusion_texture.texture->image->uri) {
                                occP = resolveTexPath(mat.occlusion_texture.texture->image->uri);
                            }
                            if (!tl_DeferGPUAndTextures) {
                                m_RoughnessMap = Texture2D::GetOrLoadGLTFMetallicRoughnessORM(p, nullptr, 0, occP, nullptr, 0, p);
                            }
                        }
                    }
                }
            }
            if (!m_NormalMap && m_CachedNormalPath.empty() && mat.normal_texture.texture && mat.normal_texture.texture->image && mat.normal_texture.texture->image->uri) {
                std::string p = resolveTexPath(mat.normal_texture.texture->image->uri);
                if (!p.empty()) {
                    m_NormalMap = LoadTexOrDefer(p, false, m_CachedNormalPath);
                }
            }
        }

        for (cgltf_size iIdx = 0; iIdx < data->images_count; ++iIdx) {
            if (!data->images[iIdx].uri) continue;
            std::filesystem::path p = modelDir / data->images[iIdx].uri;
            if (!std::filesystem::exists(p)) continue;
            std::string s = data->images[iIdx].uri;
            std::transform(s.begin(), s.end(), s.begin(), ::tolower);
            if (!m_AlbedoMap && m_CachedAlbedoPath.empty() && (s.find("diff") != std::string::npos || s.find("albedo") != std::string::npos || s.find("basecolor") != std::string::npos || s.find("col") != std::string::npos)) {
                m_AlbedoMap = LoadTexOrDefer(p.string(), true, m_CachedAlbedoPath);
            } else if (!m_NormalMap && m_CachedNormalPath.empty() && (s.find("nor") != std::string::npos || s.find("normal") != std::string::npos)) {
                m_NormalMap = LoadTexOrDefer(p.string(), false, m_CachedNormalPath);
            } else if (!m_RoughnessMap && m_CachedORMPath.empty()) {
                if (fbOrmPath.empty() && (s.find("_arm") != std::string::npos || s.find("_orm") != std::string::npos)) {
                    fbOrmPath = p.string();
                } else if (fbRoughPath.empty() && s.find("rough") != std::string::npos) {
                    fbRoughPath = p.string();
                } else if (fbMetalPath.empty() && s.find("metal") != std::string::npos) {
                    fbMetalPath = p.string();
                } else if (fbAoPath.empty() && (s.find("_ao") != std::string::npos || s.find("occlusion") != std::string::npos)) {
                    fbAoPath = p.string();
                }
            }
        }
        if (!m_RoughnessMap && m_CachedORMPath.empty()) {
            if (!fbOrmPath.empty()) {
                m_RoughnessMap = LoadTexOrDefer(fbOrmPath, false, m_CachedORMPath);
            } else if (!fbRoughPath.empty() || !fbMetalPath.empty() || !fbAoPath.empty()) {
                m_CachedORMPath = !fbRoughPath.empty() ? fbRoughPath : (!fbMetalPath.empty() ? fbMetalPath : fbAoPath);
                if (!tl_DeferGPUAndTextures) {
                    m_RoughnessMap = Texture2D::GetOrLoadPackedORM(fbAoPath, fbRoughPath, fbMetalPath);
                }
            }
        }
    }

    cgltf_free(data);
    m_BoundingBox.min = minPos;
    m_BoundingBox.max = maxPos;
    m_Loaded = !m_Submeshes.empty();
    if (m_Loaded) {
        if (!anyPrimitiveMaterialTex && !m_IsVRMModel && (!m_AlbedoMap || !m_NormalMap || !m_RoughnessMap)) {
            AutoDetectTextures();
        } else {
            m_HasCustomTextures = true;
        }
        if (m_Submeshes.size() <= 1) {
            for (auto& s : m_Submeshes) {
                if (!s.AlbedoMap) s.AlbedoMap = m_AlbedoMap;
                if (!s.NormalMap) s.NormalMap = m_NormalMap;
                if (!s.ORMMap) s.ORMMap = m_RoughnessMap;
            }
        }
    }
    std::cout << "[HELA OK] " << (m_IsVRMModel ? "VRM" : "glTF") << " 3D Model Loaded: '" << m_Name << "' ("
              << m_TotalTriangles << " Tris, " << m_TotalVertices << " Verts, "
              << m_Submeshes.size() << " Submeshes, " << m_VrmSkins.size() << " Skins) from " << filepath << std::endl;
    return m_Loaded;
}

static void CurlTacticalHandFingers(Vec3& pos, Vec3& norm, Vec3& tan,
                                    const ufbx_matrix& geomToBone, const ufbx_matrix& boneToGeom,
                                    bool isRightHand) {
    ufbx_vec3 p = { pos.x, pos.y, pos.z };
    ufbx_vec3 n = { norm.x, norm.y, norm.z };
    ufbx_vec3 t = { tan.x, tan.y, tan.z };

    ufbx_vec3 lp = ufbx_transform_position(&geomToBone, p);
    ufbx_vec3 ln = ufbx_transform_direction(&geomToBone, n);
    ufbx_vec3 lt = ufbx_transform_direction(&geomToBone, t);

    const bool isThumb = (lp.y < 0.14 && lp.z < -0.025 && lp.y > 0.035);
    const bool isFinger = (lp.y >= 0.075 && !isThumb);

    if (isFinger) {
        const float fanT = std::clamp(static_cast<float>((lp.y - 0.075) / 0.12), 0.0f, 1.0f);
        const float targetCenterX = isRightHand ? 0.018f : -0.018f;
        lp.x -= (lp.x - targetCenterX) * 0.38f * fanT;

        const float fy = std::clamp(static_cast<float>((lp.y - 0.075) / 0.125), 0.0f, 1.0f);
        const float angle = fy * 1.10f; // ~63 degree natural curved tactical grip
        const float knuckleY = 0.075f;
        const float knuckleZ = 0.015f;

        const float ry = static_cast<float>(lp.y - knuckleY);
        const float rz = static_cast<float>(lp.z - knuckleZ);
        const float cosA = std::cos(angle);
        const float sinA = std::sin(angle);

        lp.y = knuckleY + (ry * cosA + rz * sinA);
        lp.z = knuckleZ + (-ry * sinA + rz * cosA);

        const float ny = static_cast<float>(ln.y * cosA + ln.z * sinA);
        const float nz = static_cast<float>(-ln.y * sinA + ln.z * cosA);
        ln.y = ny; ln.z = nz;

        const float ty = static_cast<float>(lt.y * cosA + lt.z * sinA);
        const float tz = static_cast<float>(-lt.y * sinA + lt.z * cosA);
        lt.y = ty; lt.z = tz;
    } else if (isThumb) {
        const float ty = std::clamp(static_cast<float>((lp.y - 0.035) / 0.095), 0.0f, 1.0f);
        const float angle = ty * 0.55f; // ~31 degree natural thumb opposition
        const float thumbRootY = 0.035f;
        const float thumbRootZ = -0.025f;

        const float rty = static_cast<float>(lp.y - thumbRootY);
        const float rtz = static_cast<float>(lp.z - thumbRootZ);
        const float cosT = std::cos(angle);
        const float sinT = std::sin(angle);

        lp.y = thumbRootY + (rty * cosT - rtz * sinT);
        lp.z = thumbRootZ + (rty * sinT + rtz * cosT) * 0.88f + 0.010f * ty;
        const float thumbXShift = isRightHand ? -0.012f : 0.012f;
        lp.x += thumbXShift * ty;

        const float ny = static_cast<float>(ln.y * cosT - ln.z * sinT);
        const float nz = static_cast<float>(ln.y * sinT + ln.z * cosT);
        ln.y = ny; ln.z = nz;

        const float ty_rot = static_cast<float>(lt.y * cosT - lt.z * sinT);
        const float tz_rot = static_cast<float>(lt.y * sinT + lt.z * cosT);
        lt.y = ty_rot; lt.z = tz_rot;
    }

    p = ufbx_transform_position(&boneToGeom, lp);
    n = ufbx_transform_direction(&boneToGeom, ln);
    t = ufbx_transform_direction(&boneToGeom, lt);

    pos = Vec3(static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z));
    norm = Vec3(static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)).Normalized();
    tan = Vec3(static_cast<float>(t.x), static_cast<float>(t.y), static_cast<float>(t.z)).Normalized();
}

bool Model::LoadFromFBX(const std::string& filepath) {
    m_FilePath = filepath;
    m_Name = std::filesystem::path(filepath).stem().string();

    // If loading Manny FBX and prebaked manny.emm is available, load via EMM for exact 89-bone skinning + dual PBR materials.
    if (m_Name == "Manny_Unreal_Engine_5" || m_Name == "manny") {
        // Only use the prebaked .emm that sits next to the requested FBX. The old
        // global fallbacks silently replaced any imported Manny FBX with the stock
        // manny.emm, which discarded the animation clips of the model the user picked.
        std::filesystem::path siblingEmm = std::filesystem::path(filepath).parent_path() / "manny.emm";
        if (std::filesystem::exists(siblingEmm)) {
            return LoadFromEMM(siblingEmm.string());
        }
    }

    ufbx_load_opts opts = { 0 };
    opts.target_axes = ufbx_axes_right_handed_y_up;
    opts.target_unit_meters = 1.0f;
    opts.generate_missing_normals = true;

    ufbx_error error;
    ufbx_scene* scene = ufbx_load_file(filepath.c_str(), &opts, &error);
    if (!scene) {
        std::cerr << "[HELA ERROR] Failed to load FBX model '" << filepath << "': " << error.description.data << std::endl;
        return false;
    }

    // Extract embedded material textures from FBX scene if missing on disk (before any donor rig substitution)
    for (size_t t = 0; t < scene->textures.count; ++t) {
        ufbx_texture* tex = scene->textures.data[t];
        if (!tex) continue;
        std::string texFile;
        if (tex->filename.length > 0) texFile = tex->filename.data;
        else if (tex->relative_filename.length > 0) texFile = tex->relative_filename.data;
        if (!texFile.empty()) {
            std::filesystem::path tp(texFile);
            std::filesystem::path fullTp = std::filesystem::path(filepath).parent_path() / tp.filename();
            if (!std::filesystem::exists(fullTp) && tex->content.size > 0 && tex->content.data) {
                std::ofstream outTex(fullTp, std::ios::binary);
                if (outTex.is_open()) {
                    outTex.write(reinterpret_cast<const char*>(tex->content.data), static_cast<std::streamsize>(tex->content.size));
                }
            }
        }
    }

    Vec3 minPos(1e9f, 1e9f, 1e9f);
    Vec3 maxPos(-1e9f, -1e9f, -1e9f);

    for (size_t m = 0; m < scene->meshes.count; ++m) {
        ufbx_mesh* mesh = scene->meshes.data[m];
        if (!mesh || mesh->num_triangles == 0) continue;

        // The supplied mannequin FBX includes a separate 48-triangle UE4 logo card.
        // It is a display prop, not part of the player body.
        if (m_Name == "UE4_Mannequin" && mesh->num_triangles <= 64) continue;

        ufbx_node* meshNode = mesh->instances.count > 0 ? mesh->instances.data[0] : nullptr;
        const bool hasSkin = mesh->skin_deformers.count > 0;
        if (hasSkin) m_HasFBXSkinning = true;

        Vec3 meshBaseColor(1.0f, 1.0f, 1.0f);
        int subMatIndex = 0;
        if (mesh->name.length > 0) {
            std::string mName(mesh->name.data, mesh->name.length);
            for (char& c : mName) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (mName.find("joint") != std::string::npos) subMatIndex = 1;
        }
        if (mesh->materials.count > 0 && mesh->materials.data[0]) {
            const ufbx_material* mat = mesh->materials.data[0];
            if (mat->name.length > 0) {
                std::string matName(mat->name.data, mat->name.length);
                for (char& c : matName) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (matName.find("joint") != std::string::npos) subMatIndex = 1;
            }
            if (!mat->pbr.base_color.texture && !mat->fbx.diffuse_color.texture &&
                mat->pbr.base_color.has_value && mat->pbr.base_color.value_components >= 3) {
                ufbx_vec3 bc = mat->pbr.base_color.value_vec3;
                if (bc.x > 0.01 || bc.y > 0.01 || bc.z > 0.01) {
                    meshBaseColor = Vec3(static_cast<float>(bc.x), static_cast<float>(bc.y), static_cast<float>(bc.z));
                }
            }
        }

        std::vector<ModelVertex> vertices;
        std::vector<uint32_t> indices;
        std::vector<uint32_t> sourceVertexIndices;

        std::vector<uint32_t> tri_indices;
        tri_indices.resize(mesh->max_face_triangles * 3 + 1);

        for (size_t f = 0; f < mesh->faces.count; ++f) {
            ufbx_face face = mesh->faces.data[f];
            if (face.num_indices < 3) continue;

            uint32_t num_tris = ufbx_triangulate_face(tri_indices.data(), tri_indices.size(), mesh, face);
            for (uint32_t t = 0; t < num_tris * 3; ++t) {
                uint32_t idx = tri_indices[t];

                ModelVertex vert;
                ufbx_vec3 p = ufbx_get_vertex_vec3(&mesh->vertex_position, idx);
                ufbx_vec3 boundPosition = p;
                if (meshNode) boundPosition = ufbx_transform_position(&meshNode->geometry_to_world, boundPosition);
                if (meshNode && !hasSkin) p = boundPosition;
                vert.Position = Vec3(static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z));

                if (mesh->vertex_normal.exists) {
                    ufbx_vec3 n = ufbx_get_vertex_vec3(&mesh->vertex_normal, idx);
                    if (meshNode && !hasSkin) n = ufbx_transform_direction(&meshNode->geometry_to_world, n);
                    vert.Normal = Vec3(static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z));
                    vert.Normal = vert.Normal.Normalized();
                } else {
                    vert.Normal = Vec3(0.0f, 1.0f, 0.0f);
                }

                if (mesh->vertex_uv.exists) {
                    ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, idx);
                    // FBX UVs are bottom-left origin (V up); textures are uploaded top-row-first, so flip V.
                    vert.TexCoord = Vec2(static_cast<float>(uv.x), 1.0f - static_cast<float>(uv.y));
                } else {
                    vert.TexCoord = Vec2(vert.Position.x, vert.Position.z);
                }

                if (mesh->vertex_tangent.exists) {
                    ufbx_vec3 tan = ufbx_get_vertex_vec3(&mesh->vertex_tangent, idx);
                    if (meshNode && !hasSkin) tan = ufbx_transform_direction(&meshNode->geometry_to_world, tan);
                    Vec3 vt(static_cast<float>(tan.x), static_cast<float>(tan.y), static_cast<float>(tan.z));
                    vt = vt - vert.Normal * Vec3::Dot(vert.Normal, vt);
                    if (vt.LengthSquared() > 1e-8f) vt = vt.Normalized();
                    else vt = Vec3(1.0f, 0.0f, 0.0f);
                    vert.Tangent = vt;
                    if (mesh->vertex_bitangent.exists) {
                        ufbx_vec3 bitan = ufbx_get_vertex_vec3(&mesh->vertex_bitangent, idx);
                        if (meshNode && !hasSkin) bitan = ufbx_transform_direction(&meshNode->geometry_to_world, bitan);
                        // FBX UVs flip V (1.0f - uv.y), so the flipped bitangent is -bitan
                        const Vec3 flippedBitan(-static_cast<float>(bitan.x), -static_cast<float>(bitan.y), -static_cast<float>(bitan.z));
                        vert.TangentSign = (Vec3::Dot(Vec3::Cross(vert.Normal, vert.Tangent), flippedBitan) < 0.0f) ? -1.0f : 1.0f;
                    } else {
                        vert.TangentSign = 1.0f;
                    }
                } else {
                    vert.Tangent = Vec3(0.0f, 0.0f, 0.0f);
                    vert.TangentSign = 1.0f;
                }

                vert.Color = (m_FilePath.find("models/player") != std::string::npos || m_FilePath.find("models\\player") != std::string::npos)
                             ? Vec3(1.0f, 1.0f, 1.0f) : meshBaseColor;

                minPos.x = std::min(minPos.x, static_cast<float>(boundPosition.x));
                minPos.y = std::min(minPos.y, static_cast<float>(boundPosition.y));
                minPos.z = std::min(minPos.z, static_cast<float>(boundPosition.z));

                maxPos.x = std::max(maxPos.x, static_cast<float>(boundPosition.x));
                maxPos.y = std::max(maxPos.y, static_cast<float>(boundPosition.y));
                maxPos.z = std::max(maxPos.z, static_cast<float>(boundPosition.z));

                indices.push_back(static_cast<uint32_t>(vertices.size()));
                vertices.push_back(vert);
                sourceVertexIndices.push_back(idx);
            }
        }

        if (vertices.empty()) continue;

        if (!mesh->vertex_tangent.exists && indices.size() >= 3) {
            ComputeSmoothTangentsWithHandedness(vertices, indices);
        }
        if (indices.size() >= 3) {
            Model::ComputeSmoothNormals(vertices, indices);
        }

        Submesh sub;
        std::vector<SkinInfluence> influences;
        if (hasSkin) {
            ufbx_skin_deformer* skin = mesh->skin_deformers.data[0];
            sub.SkinClusterCount = skin->clusters.count;
            sub.SkinMatrixData.resize(sub.SkinClusterCount * 16, 0.0f);
            sub.PrevSkinMatrixData.resize(sub.SkinClusterCount * 16, 0.0f);
            influences.resize(vertices.size());
            for (size_t vertex = 0; vertex < influences.size(); ++vertex) {
                const uint32_t corner = sourceVertexIndices[vertex];
                if (corner >= mesh->vertex_position.indices.count) continue;
                const uint32_t positionIndex = mesh->vertex_position.indices.data[corner];
                if (positionIndex >= skin->vertices.count) continue;
                const ufbx_skin_vertex& sourceInfluence = skin->vertices.data[positionIndex];
                SkinInfluence& influence = influences[vertex];
                float totalWeight = 0.0f;
                const size_t count = std::min<size_t>(4, sourceInfluence.num_weights);
                for (size_t i = 0; i < count; ++i) {
                    const size_t weightIndex = static_cast<size_t>(sourceInfluence.weight_begin) + i;
                    if (weightIndex >= skin->weights.count) break;
                    const ufbx_skin_weight& weight = skin->weights.data[weightIndex];
                    if (weight.cluster_index >= sub.SkinClusterCount || weight.weight <= 0.0) continue;
                    influence.JointIndices[i] = weight.cluster_index;
                    influence.Weights[i] = static_cast<float>(weight.weight);
                    totalWeight += influence.Weights[i];
                }
                if (totalWeight > 1e-8f) {
                    for (float& weight : influence.Weights) weight /= totalWeight;
                } else if (sub.SkinClusterCount > 0) {
                    influence.JointIndices[0] = 0;
                    influence.Weights[0] = 1.0f;
                }
            }

            // Natural tactical grip: If this model has hand clusters without finger bones,
            // curl the fingers into a natural relaxed combat grip so they are never left splayed/flat.
            bool hasFingerBones = false;
            int lHandCluster = -1;
            int rHandCluster = -1;
            for (size_t c = 0; c < skin->clusters.count; ++c) {
                if (!skin->clusters.data[c]->bone_node) continue;
                std::string bname = skin->clusters.data[c]->bone_node->name.data;
                for (char& ch : bname) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (bname.find("thumb") != std::string::npos || bname.find("index") != std::string::npos ||
                    bname.find("middle") != std::string::npos || bname.find("ring") != std::string::npos ||
                    bname.find("pinky") != std::string::npos || bname.find("finger") != std::string::npos) {
                    hasFingerBones = true;
                }
                if (bname.find("lefthand") != std::string::npos || bname == "hand_l" || bname == "hand.l" || bname == "hand l 1") {
                    lHandCluster = static_cast<int>(c);
                }
                if (bname.find("righthand") != std::string::npos || bname == "hand_r" || bname == "hand.r" || bname == "hand r 1") {
                    rHandCluster = static_cast<int>(c);
                }
            }

            if (!hasFingerBones && (lHandCluster >= 0 || rHandCluster >= 0)) {
                ufbx_matrix lG2B = (lHandCluster >= 0) ? skin->clusters.data[lHandCluster]->geometry_to_bone : ufbx_identity_matrix;
                ufbx_matrix lB2G = (lHandCluster >= 0) ? ufbx_matrix_invert(&lG2B) : ufbx_identity_matrix;
                ufbx_matrix rG2B = (rHandCluster >= 0) ? skin->clusters.data[rHandCluster]->geometry_to_bone : ufbx_identity_matrix;
                ufbx_matrix rB2G = (rHandCluster >= 0) ? ufbx_matrix_invert(&rG2B) : ufbx_identity_matrix;

                for (size_t v = 0; v < vertices.size(); ++v) {
                    const auto& inf = influences[v];
                    for (size_t w = 0; w < 4; ++w) {
                        if (inf.Weights[w] > 0.45f) {
                            int joint = static_cast<int>(inf.JointIndices[w]);
                            if (joint == lHandCluster || joint == rHandCluster) {
                                const bool isRight = (joint == rHandCluster);
                                const ufbx_matrix& g2b = isRight ? rG2B : lG2B;
                                const ufbx_matrix& b2g = isRight ? rB2G : lB2G;
                                CurlTacticalHandFingers(vertices[v].Position, vertices[v].Normal, vertices[v].Tangent, g2b, b2g, isRight);
                            }
                            break;
                        }
                    }
                }
            }
        }

        const bool hasGL = ShouldUploadGLNow();
        if (hasGL) {
            glGenVertexArrays(1, &sub.VAO);
            glGenBuffers(1, &sub.VBO);
            glGenBuffers(1, &sub.EBO);

            glBindVertexArray(sub.VAO);
            glBindBuffer(GL_ARRAY_BUFFER, sub.VBO);
            glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(ModelVertex), vertices.data(), GL_STATIC_DRAW);

            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sub.EBO);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint32_t), indices.data(), GL_STATIC_DRAW);

            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Position));
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Normal));
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Color));
            glEnableVertexAttribArray(3);
            glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, TexCoord));
            glEnableVertexAttribArray(4);
            glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Tangent));

            glBindVertexArray(0);
        }

        sub.VertexCount = vertices.size();
        sub.IndexCount = indices.size();
        sub.HasIndices = true;
        sub.FBXMeshIndex = m;
        sub.MaterialIndex = subMatIndex;
        sub.CPUBuffers_Vertices = vertices;
        sub.CPUBuffers_Indices = indices;

        if (hasSkin) {
            sub.CPUBuffers_SkinInfluences = influences;
            ufbx_skin_deformer* skin = mesh->skin_deformers.data[0];
            auto storeClusterMatrix = [](std::vector<float>& data, size_t clusterIndex, const ufbx_matrix& matrix) {
                const size_t offset = clusterIndex * 16;
                data[offset + 0] = static_cast<float>(matrix.m00);
                data[offset + 1] = static_cast<float>(matrix.m10);
                data[offset + 2] = static_cast<float>(matrix.m20);
                data[offset + 3] = 0.0f;
                data[offset + 4] = static_cast<float>(matrix.m01);
                data[offset + 5] = static_cast<float>(matrix.m11);
                data[offset + 6] = static_cast<float>(matrix.m21);
                data[offset + 7] = 0.0f;
                data[offset + 8] = static_cast<float>(matrix.m02);
                data[offset + 9] = static_cast<float>(matrix.m12);
                data[offset + 10] = static_cast<float>(matrix.m22);
                data[offset + 11] = 0.0f;
                data[offset + 12] = static_cast<float>(matrix.m03);
                data[offset + 13] = static_cast<float>(matrix.m13);
                data[offset + 14] = static_cast<float>(matrix.m23);
                data[offset + 15] = 1.0f;
            };
            for (size_t cluster = 0; cluster < sub.SkinClusterCount; ++cluster) {
                storeClusterMatrix(sub.SkinMatrixData, cluster, skin->clusters.data[cluster]->geometry_to_world);
            }
            sub.PrevSkinMatrixData = sub.SkinMatrixData;

            if (hasGL) {
                glGenBuffers(1, &sub.SkinInfluenceVBO);
                glBindVertexArray(sub.VAO);
                glBindBuffer(GL_ARRAY_BUFFER, sub.SkinInfluenceVBO);
                glBufferData(GL_ARRAY_BUFFER, influences.size() * sizeof(SkinInfluence), influences.data(), GL_STATIC_DRAW);
                glEnableVertexAttribArray(5);
                glVertexAttribIPointer(5, 4, GL_UNSIGNED_INT, sizeof(SkinInfluence), (void*)offsetof(SkinInfluence, JointIndices));
                glEnableVertexAttribArray(6);
                glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, sizeof(SkinInfluence), (void*)offsetof(SkinInfluence, Weights));

                glGenTextures(1, &sub.SkinMatrixTexture);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, sub.SkinMatrixTexture);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 4, static_cast<GLsizei>(sub.SkinClusterCount), 0,
                             GL_RGBA, GL_FLOAT, sub.SkinMatrixData.data());
                glBindTexture(GL_TEXTURE_2D, 0);
            }
        } else if (m_FilePath.find("models/player/") != std::string::npos || m_FilePath.find("models\\player\\") != std::string::npos) {
            // Auto-rig unrigged humanoid character meshes by transferring
            // artist skin weights from the matching 1.80m A-pose donor rig (sci-fi-soldier-rigged.fbx).
            std::filesystem::path donorPath = "assets/models/player/scifi_soldier/sci-fi-soldier-rigged.fbx";
            if (!std::filesystem::exists(donorPath)) {
                donorPath = "../assets/models/player/scifi_soldier/sci-fi-soldier-rigged.fbx";
            }
            if (std::filesystem::exists(donorPath)) {
                ufbx_error dErr = {};
                ufbx_scene* donorScene = ufbx_load_file(donorPath.string().c_str(), &opts, &dErr);
                if (donorScene && donorScene->meshes.count > 0 &&
                    donorScene->meshes.data[0]->skin_deformers.count > 0) {
                    ufbx_mesh* dMesh = donorScene->meshes.data[0];
                    ufbx_skin_deformer* dSkin = dMesh->skin_deformers.data[0];
                    const size_t dVertCount = std::min(dMesh->vertex_position.values.count, dSkin->vertices.count);

                    struct DonorSample {
                        Vec3 Pos;
                        SkinInfluence Inf;
                    };
                    constexpr size_t kDonorStride = 4;
                    const size_t sampledCount = (dVertCount + kDonorStride - 1) / kDonorStride;
                    std::vector<DonorSample> donorSamples(sampledCount);
                    constexpr int kSlabs = 36;
                    std::vector<uint32_t> slabs[kSlabs];

                    size_t sIdx = 0;
                    for (size_t dv = 0; dv < dVertCount; dv += kDonorStride) {
                        const ufbx_vec3 dp = dMesh->vertex_position.values.data[dv];
                        donorSamples[sIdx].Pos = Vec3(static_cast<float>(dp.x), static_cast<float>(dp.y), static_cast<float>(dp.z));

                        const ufbx_skin_vertex& sv = dSkin->vertices.data[dv];
                        SkinInfluence& inf = donorSamples[sIdx].Inf;
                        float totalW = 0.0f;
                        const size_t wCount = std::min<size_t>(4, sv.num_weights);
                        for (size_t wi = 0; wi < wCount; ++wi) {
                            const size_t wIdx = static_cast<size_t>(sv.weight_begin) + wi;
                            if (wIdx >= dSkin->weights.count) break;
                            const ufbx_skin_weight& sw = dSkin->weights.data[wIdx];
                            if (sw.cluster_index >= dSkin->clusters.count || sw.weight <= 0.0) continue;
                            inf.JointIndices[wi] = sw.cluster_index;
                            inf.Weights[wi] = static_cast<float>(sw.weight);
                            totalW += inf.Weights[wi];
                        }
                        if (totalW > 1e-8f) {
                            for (float& w : inf.Weights) w /= totalW;
                        } else {
                            inf.JointIndices[0] = 0;
                            inf.Weights[0] = 1.0f;
                        }

                        int slab = std::clamp(static_cast<int>((donorSamples[sIdx].Pos.y + 0.05f) / 1.90f * kSlabs), 0, kSlabs - 1);
                        slabs[slab].push_back(static_cast<uint32_t>(sIdx));
                        ++sIdx;
                    }

                    const size_t cpCount = mesh->vertex_position.values.count;
                    std::vector<SkinInfluence> cpInfluences(cpCount);
                    for (size_t cp = 0; cp < cpCount; ++cp) {
                        ufbx_vec3 up = mesh->vertex_position.values.data[cp];
                        if (meshNode) up = ufbx_transform_position(&meshNode->geometry_to_world, up);
                        const Vec3 p(static_cast<float>(up.x), static_cast<float>(up.y), static_cast<float>(up.z));
                        const int centerSlab = std::clamp(static_cast<int>((p.y + 0.05f) / 1.90f * kSlabs), 0, kSlabs - 1);

                        uint32_t bestIdx = 0;
                        float bestDistSq = 1e30f;
                        for (int s = std::max(0, centerSlab - 2); s <= std::min(kSlabs - 1, centerSlab + 2); ++s) {
                            for (uint32_t dv : slabs[s]) {
                                const Vec3& dp = donorSamples[dv].Pos;
                                if (p.x > 0.02f && dp.x < -0.01f) continue;
                                if (p.x < -0.02f && dp.x > 0.01f) continue;
                                const float dx = p.x - dp.x;
                                const float dy = p.y - dp.y;
                                const float dz = p.z - dp.z;
                                const float d2 = dx * dx + dy * dy + dz * dz;
                                if (d2 < bestDistSq) {
                                    bestDistSq = d2;
                                    bestIdx = dv;
                                }
                            }
                        }
                        if (bestDistSq > 1e20f) {
                            for (size_t dv = 0; dv < sampledCount; ++dv) {
                                const Vec3& dp = donorSamples[dv].Pos;
                                const float d2 = (p - dp).LengthSquared();
                                if (d2 < bestDistSq) {
                                    bestDistSq = d2;
                                    bestIdx = static_cast<uint32_t>(dv);
                                }
                            }
                        }
                        cpInfluences[cp] = donorSamples[bestIdx].Inf;
                    }

                    std::vector<SkinInfluence> influences(vertices.size());
                    for (size_t v = 0; v < influences.size(); ++v) {
                        const uint32_t corner = sourceVertexIndices[v];
                        if (corner < mesh->vertex_position.indices.count) {
                            const uint32_t posIdx = mesh->vertex_position.indices.data[corner];
                            if (posIdx < cpCount) {
                                influences[v] = cpInfluences[posIdx];
                                continue;
                            }
                        }
                        influences[v].JointIndices[0] = 0;
                        influences[v].Weights[0] = 1.0f;
                    }

                    sub.FBXMeshIndex = 0;
                    sub.SkinClusterCount = dSkin->clusters.count;
                    sub.CPUBuffers_SkinInfluences = influences;
                    sub.SkinMatrixData.resize(sub.SkinClusterCount * 16, 0.0f);
                    for (size_t c = 0; c < sub.SkinClusterCount; ++c) {
                        Mat4 id = Mat4::Identity();
                        std::memcpy(&sub.SkinMatrixData[c * 16], id.m, 16 * sizeof(float));
                    }
                    sub.PrevSkinMatrixData = sub.SkinMatrixData;

                    if (hasGL) {
                        glGenBuffers(1, &sub.SkinInfluenceVBO);
                        glBindVertexArray(sub.VAO);
                        glBindBuffer(GL_ARRAY_BUFFER, sub.SkinInfluenceVBO);
                        glBufferData(GL_ARRAY_BUFFER, influences.size() * sizeof(SkinInfluence), influences.data(), GL_STATIC_DRAW);
                        glEnableVertexAttribArray(5);
                        glVertexAttribIPointer(5, 4, GL_UNSIGNED_INT, sizeof(SkinInfluence), (void*)offsetof(SkinInfluence, JointIndices));
                        glEnableVertexAttribArray(6);
                        glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, sizeof(SkinInfluence), (void*)offsetof(SkinInfluence, Weights));
                        glBindVertexArray(0);

                        glGenTextures(1, &sub.SkinMatrixTexture);
                        glActiveTexture(GL_TEXTURE0);
                        glBindTexture(GL_TEXTURE_2D, sub.SkinMatrixTexture);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 4, static_cast<GLsizei>(sub.SkinClusterCount), 0,
                                     GL_RGBA, GL_FLOAT, sub.SkinMatrixData.data());
                        glBindTexture(GL_TEXTURE_2D, 0);
                    }

                    m_HasFBXSkinning = true;
                    ufbx_free_scene(scene);
                    scene = donorScene;
                } else if (donorScene) {
                    ufbx_free_scene(donorScene);
                }
            }
        }
        BuildSubmeshLODs(sub, vertices, indices);
        m_Submeshes.push_back(sub);

        m_TotalVertices += vertices.size();
        m_TotalTriangles += indices.size() / 3;
        if (m_HasFBXSkinning && scene->meshes.count == 1) break;
    }



    m_BoundingBox.min = minPos;
    m_BoundingBox.max = maxPos;
    m_Loaded = !m_Submeshes.empty();
    if (m_Loaded) {
        m_FBXScene = scene;
        m_FacesPositiveZ = false;
        const char* leftArmNames[] = { "mixamorig:LeftArm", "LeftArm", "upperarm_l", "Shoulder L 1" };
        for (const char* la : leftArmNames) {
            if (const ufbx_node* laNode = ufbx_find_node(scene, la)) {
                double armX = laNode->node_to_world.m03;
                if (scene->meshes.count > 0 && scene->meshes.data[0]->skin_deformers.count > 0) {
                    const ufbx_skin_deformer* sk = scene->meshes.data[0]->skin_deformers.data[0];
                    for (size_t c = 0; c < sk->clusters.count; ++c) {
                        if (sk->clusters.data[c]->bone_node == laNode) {
                            armX = sk->clusters.data[c]->bind_to_world.m03;
                            break;
                        }
                    }
                }
                if (armX > 0.0) {
                    m_FacesPositiveZ = true;
                }
                break;
            }
        }
        m_EvaluatedNodeTransforms.clear();
        for (size_t n = 0; n < scene->nodes.count; ++n) {
            ufbx_node* node = scene->nodes.data[n];
            if (!node || node->name.length == 0) continue;
            const ufbx_matrix& matrix = node->node_to_world;
            Mat4 mat;
            mat.m[0]  = static_cast<float>(matrix.m00);
            mat.m[1]  = static_cast<float>(matrix.m10);
            mat.m[2]  = static_cast<float>(matrix.m20);
            mat.m[3]  = 0.0f;
            mat.m[4]  = static_cast<float>(matrix.m01);
            mat.m[5]  = static_cast<float>(matrix.m11);
            mat.m[6]  = static_cast<float>(matrix.m21);
            mat.m[7]  = 0.0f;
            mat.m[8]  = static_cast<float>(matrix.m02);
            mat.m[9]  = static_cast<float>(matrix.m12);
            mat.m[10] = static_cast<float>(matrix.m22);
            mat.m[11] = 0.0f;
            mat.m[12] = static_cast<float>(matrix.m03);
            mat.m[13] = static_cast<float>(matrix.m13);
            mat.m[14] = static_cast<float>(matrix.m23);
            mat.m[15] = 1.0f;
            m_EvaluatedNodeTransforms[node->name.data] = mat;
        }
    } else {
        ufbx_free_scene(scene);
    }
    if (m_Loaded) {
        AutoDetectTextures();
    }
    std::cout << "[HELA OK] FBX 3D Model Loaded: '" << m_Name << "' (" << m_TotalTriangles << " Tris, " << m_TotalVertices << " Verts) from " << filepath << std::endl;
    return m_Loaded;
}

namespace {
size_t SceneAnimationCount(const ufbx_scene* scene) noexcept {
    if (!scene) return 0;
    if (scene->anim_stacks.count > 0) return scene->anim_stacks.count;
    return scene->anim && scene->anim->layers.count > 0 ? 1 : 0;
}

ufbx_anim* SceneAnimation(ufbx_scene* scene, size_t index) noexcept {
    if (!scene || index >= SceneAnimationCount(scene)) return nullptr;
    return scene->anim_stacks.count > 0 ? scene->anim_stacks.data[index]->anim : scene->anim;
}

std::string SceneAnimationName(const ufbx_scene* scene, size_t index) {
    if (!scene || index >= SceneAnimationCount(scene)) return {};
    if (scene->anim_stacks.count == 0) return "Animation 1";
    const ufbx_string& name = scene->anim_stacks.data[index]->name;
    if (name.length == 0) return "Animation " + std::to_string(index + 1);
    std::string result(name.data, name.length);
    const size_t separator = result.find_last_of('|');
    if (separator != std::string::npos) result.erase(0, separator + 1);
    return result;
}

ufbx_quat Conjugate(const ufbx_quat& q) noexcept {
    return {-q.x, -q.y, -q.z, q.w};
}

Quat ToHelaQuat(const ufbx_quat& q) noexcept {
    return Quat(static_cast<float>(q.w), static_cast<float>(q.x), static_cast<float>(q.y), static_cast<float>(q.z)).Normalized();
}

ufbx_quat ToUfbxQuat(const Quat& q) noexcept {
    return { static_cast<double>(q.x), static_cast<double>(q.y), static_cast<double>(q.z), static_cast<double>(q.w) };
}

Quat QuatFromToVec(Vec3 u, Vec3 v) noexcept {
    float lu = u.Length();
    float lv = v.Length();
    if (lu < 1e-5f || lv < 1e-5f) return Quat::Identity();
    u = u * (1.0f / lu);
    v = v * (1.0f / lv);
    float d = Vec3::Dot(u, v);
    if (d >= 0.9999f) return Quat::Identity();
    if (d <= -0.9999f) {
        Vec3 axis = Vec3::Cross(Vec3(1.0f, 0.0f, 0.0f), u);
        if (axis.LengthSquared() < 1e-4f) axis = Vec3::Cross(Vec3(0.0f, 1.0f, 0.0f), u);
        axis = axis.Normalized();
        return Quat(0.0f, axis.x, axis.y, axis.z);
    }
    Vec3 c = Vec3::Cross(u, v);
    return Quat(1.0f + d, c.x, c.y, c.z).Normalized();
}

void ComputeSceneWorldRotsAndPositions(
    const ufbx_scene* scene,
    const std::vector<ufbx_transform>& locals,
    std::vector<Quat>& outWorldRots,
    std::vector<Vec3>& outWorldPos)
{
    const size_t count = scene ? scene->nodes.count : 0;
    outWorldRots.assign(count, Quat::Identity());
    outWorldPos.assign(count, Vec3(0.0f, 0.0f, 0.0f));
    if (!scene || count == 0) return;

    std::vector<ufbx_quat> uWorldRots(count, {0.0, 0.0, 0.0, 1.0});
    std::vector<ufbx_vec3> uWorldPos(count, {0.0, 0.0, 0.0});
    std::vector<ufbx_vec3> uWorldScales(count, {1.0, 1.0, 1.0});
    std::vector<uint8_t> done(count, 0);

    auto calc = [&](auto&& self, size_t i) -> void {
        if (done[i]) return;
        done[i] = 1;
        const ufbx_node* node = scene->nodes.data[i];
        ufbx_quat lr = ufbx_quat_normalize(locals[i].rotation);
        ufbx_vec3 lt = locals[i].translation;
        ufbx_vec3 ls = locals[i].scale;
        if (node && node->parent && node->parent->typed_id < count) {
            const size_t p = node->parent->typed_id;
            self(self, p);
            ufbx_vec3 scaledT = { lt.x * uWorldScales[p].x, lt.y * uWorldScales[p].y, lt.z * uWorldScales[p].z };
            ufbx_vec3 rotT = ufbx_quat_rotate_vec3(uWorldRots[p], scaledT);
            uWorldPos[i] = { uWorldPos[p].x + rotT.x, uWorldPos[p].y + rotT.y, uWorldPos[p].z + rotT.z };
            uWorldRots[i] = ufbx_quat_normalize(ufbx_quat_mul(uWorldRots[p], lr));
            uWorldScales[i] = { uWorldScales[p].x * ls.x, uWorldScales[p].y * ls.y, uWorldScales[p].z * ls.z };
        } else {
            uWorldPos[i] = lt;
            uWorldRots[i] = lr;
            uWorldScales[i] = ls;
        }
        outWorldRots[i] = ToHelaQuat(uWorldRots[i]);
        outWorldPos[i] = Vec3(static_cast<float>(uWorldPos[i].x), static_cast<float>(uWorldPos[i].y), static_cast<float>(uWorldPos[i].z));
    };
    for (size_t i = 0; i < count; ++i) calc(calc, i);
}

struct RetargetBonePair {
    const char* Source;
    const char* Target;
};

constexpr RetargetBonePair RETARGET_BONES[] = {
    {"root", "Root"}, {"pelvis", "Root Group"},
    {"spine_01", "Spine 00"}, {"spine_02", "Spine 01"}, {"spine_03", "Spine 02"},
    {"neck_01", "Head neck"}, {"head", "Head"},
    {"clavicle_l", "Shoulder L 0"}, {"upperarm_l", "Shoulder L 1"},
    {"lowerarm_l", "Hand L 0"}, {"hand_l", "Hand L 1"},
    {"clavicle_r", "Shoulder R 0"}, {"upperarm_r", "Shoulder R 1"},
    {"lowerarm_r", "Hand R 0"}, {"hand_r", "Hand R 1"},
    {"thigh_l", "Leg L 0"}, {"calf_l", "Leg L 1"}, {"foot_l", "Leg L 2"}, {"ball_l", "Leg L 3"},
    {"thigh_r", "Leg R 0"}, {"calf_r", "Leg R 1"}, {"foot_r", "Leg R 2"}, {"ball_r", "Leg R 3"},
    {"index_01_l", "Hand brush L 00"}, {"index_02_l", "Hand brush L 01"}, {"index_03_l", "Hand brush L 02"},
    {"middle_01_l", "Hand brush L 03"}, {"middle_02_l", "Hand brush L 04"}, {"middle_03_l", "Hand brush L 05"},
    {"ring_01_l", "Hand brush L 06"}, {"ring_02_l", "Hand brush L 07"}, {"ring_03_l", "Hand brush L 08"},
    {"pinky_01_l", "Hand brush L 09"}, {"pinky_02_l", "Hand brush L 10"}, {"pinky_03_l", "Hand brush L 11"},
    {"thumb_01_l", "Hand brush L 12"}, {"thumb_02_l", "Hand brush L 13"}, {"thumb_03_l", "Hand brush L 14"},
    {"index_01_r", "Hand brush R 00"}, {"index_02_r", "Hand brush R 01"}, {"index_03_r", "Hand brush R 02"},
    {"middle_01_r", "Hand brush R 03"}, {"middle_02_r", "Hand brush R 04"}, {"middle_03_r", "Hand brush R 05"},
    {"ring_01_r", "Hand brush R 06"}, {"ring_02_r", "Hand brush R 07"}, {"ring_03_r", "Hand brush R 08"},
    {"pinky_01_r", "Hand brush R 09"}, {"pinky_02_r", "Hand brush R 10"}, {"pinky_03_r", "Hand brush R 11"},
    {"thumb_01_r", "Hand brush R 12"}, {"thumb_02_r", "Hand brush R 13"}, {"thumb_03_r", "Hand brush R 14"},

    // Mixamo / X-Bot / character.fbx Bone Mappings (pelvis first so mixamorig:Hips maps to pelvis, not root!)
    {"pelvis", "mixamorig:Hips"}, {"Hips", "mixamorig:Hips"}, {"Root Group", "mixamorig:Hips"},
    {"spine_01", "mixamorig:Spine"}, {"spine_02", "mixamorig:Spine1"}, {"spine_03", "mixamorig:Spine2"},
    {"neck_01", "mixamorig:Neck"}, {"head", "mixamorig:Head"}, {"Head", "mixamorig:Head"},
    {"clavicle_l", "mixamorig:LeftShoulder"}, {"upperarm_l", "mixamorig:LeftArm"},
    {"lowerarm_l", "mixamorig:LeftForeArm"}, {"hand_l", "mixamorig:LeftHand"},
    {"clavicle_r", "mixamorig:RightShoulder"}, {"upperarm_r", "mixamorig:RightArm"},
    {"lowerarm_r", "mixamorig:RightForeArm"}, {"hand_r", "mixamorig:RightHand"},
    {"thigh_l", "mixamorig:LeftUpLeg"}, {"calf_l", "mixamorig:LeftLeg"}, {"foot_l", "mixamorig:LeftFoot"}, {"ball_l", "mixamorig:LeftToeBase"},
    {"thigh_r", "mixamorig:RightUpLeg"}, {"calf_r", "mixamorig:RightLeg"}, {"foot_r", "mixamorig:RightFoot"}, {"ball_r", "mixamorig:RightToeBase"},
    {"index_01_l", "mixamorig:LeftHandIndex1"}, {"index_02_l", "mixamorig:LeftHandIndex2"}, {"index_03_l", "mixamorig:LeftHandIndex3"},
    {"middle_01_l", "mixamorig:LeftHandMiddle1"}, {"middle_02_l", "mixamorig:LeftHandMiddle2"}, {"middle_03_l", "mixamorig:LeftHandMiddle3"},
    {"ring_01_l", "mixamorig:LeftHandRing1"}, {"ring_02_l", "mixamorig:LeftHandRing2"}, {"ring_03_l", "mixamorig:LeftHandRing3"},
    {"pinky_01_l", "mixamorig:LeftHandPinky1"}, {"pinky_02_l", "mixamorig:LeftHandPinky2"}, {"pinky_03_l", "mixamorig:LeftHandPinky3"},
    {"thumb_01_l", "mixamorig:LeftHandThumb1"}, {"thumb_02_l", "mixamorig:LeftHandThumb2"}, {"thumb_03_l", "mixamorig:LeftHandThumb3"},
    {"index_01_r", "mixamorig:RightHandIndex1"}, {"index_02_r", "mixamorig:RightHandIndex2"}, {"index_03_r", "mixamorig:RightHandIndex3"},
    {"middle_01_r", "mixamorig:RightHandMiddle1"}, {"middle_02_r", "mixamorig:RightHandMiddle2"}, {"middle_03_r", "mixamorig:RightHandMiddle3"},
    {"ring_01_r", "mixamorig:RightHandRing1"}, {"ring_02_r", "mixamorig:RightHandRing2"}, {"ring_03_r", "mixamorig:RightHandRing3"},
    {"pinky_01_r", "mixamorig:RightHandPinky1"}, {"pinky_02_r", "mixamorig:RightHandPinky2"}, {"pinky_03_r", "mixamorig:RightHandPinky3"},
    {"thumb_01_r", "mixamorig:RightHandThumb1"}, {"thumb_02_r", "mixamorig:RightHandThumb2"}, {"thumb_03_r", "mixamorig:RightHandThumb3"},

    // Unprefixed Mixamo / Blender Rig Bone Mappings
    {"pelvis", "Hips"},
    {"spine_01", "Spine"}, {"spine_02", "Spine1"}, {"spine_03", "Spine2"},
    {"neck_01", "Neck"}, {"neck_01", "neck"},
    {"clavicle_l", "LeftShoulder"}, {"upperarm_l", "LeftArm"}, {"lowerarm_l", "LeftForeArm"}, {"hand_l", "LeftHand"},
    {"clavicle_r", "RightShoulder"}, {"upperarm_r", "RightArm"}, {"lowerarm_r", "RightForeArm"}, {"hand_r", "RightHand"},
    {"thigh_l", "LeftUpLeg"}, {"calf_l", "LeftLeg"}, {"foot_l", "LeftFoot"}, {"ball_l", "LeftToeBase"},
    {"thigh_r", "RightUpLeg"}, {"calf_r", "RightLeg"}, {"foot_r", "RightFoot"}, {"ball_r", "RightToeBase"}
};
}

bool Model::AddFBXAnimationSource(const std::string& filepath) {
    const std::string stemName = std::filesystem::path(filepath).stem().string();
    for (const auto& existing : m_FBXAnimationSources) {
        if (existing.Name == stemName) return true;
    }

    ufbx_load_opts opts = {};
    opts.target_axes = ufbx_axes_right_handed_y_up;
    opts.target_unit_meters = 1.0f;
    opts.generate_missing_normals = false;

    ufbx_error error = {};
    ufbx_scene* scene = ufbx_load_file(filepath.c_str(), &opts, &error);
    if (!scene) {
        std::cerr << "[HELA ERROR] Failed to load animation source '" << filepath << "': " << error.description.data << std::endl;
        return false;
    }

    if (SceneAnimationCount(scene) == 0) {
        std::cerr << "[HELA ERROR] Animation FBX has no animation clips: " << filepath << std::endl;
        ufbx_free_scene(scene);
        return false;
    }

    float minY = std::numeric_limits<float>::max();
    float maxY = std::numeric_limits<float>::lowest();
    const ufbx_vec3 origin = {0.0, 0.0, 0.0};
    for (size_t i = 0; i < scene->nodes.count; ++i) {
        const ufbx_node* node = scene->nodes.data[i];
        if (!node->bone) continue;
        const ufbx_vec3 p = ufbx_transform_position(&node->node_to_world, origin);
        minY = std::min(minY, static_cast<float>(p.y));
        maxY = std::max(maxY, static_cast<float>(p.y));
    }

    FBXAnimationSource source;
    source.Scene = scene;
    source.Name = stemName;
    source.Height = maxY > minY ? maxY - minY : 1.0f;

    if (m_FBXScene) {
        source.TargetToSourceNode.resize(m_FBXScene->nodes.count, UINT32_MAX);
        int tgtLeftArm = -1;
        int srcLeftArm = -1;
        const bool hasReversedNumberedSpine = (ufbx_find_node(m_FBXScene, "Spine02") != nullptr);

        for (size_t n = 0; n < m_FBXScene->nodes.count; ++n) {
            const ufbx_node* targetNode = m_FBXScene->nodes.data[n];
            if (!targetNode || targetNode->name.length == 0) continue;
            std::string rawTgt(targetNode->name.data, targetNode->name.length);
            std::string cleanTgt = rawTgt;
            size_t nclPos = cleanTgt.find("_ncl");
            if (nclPos != std::string::npos) {
                cleanTgt = cleanTgt.substr(0, nclPos);
            }

            const ufbx_node* srcNode = ufbx_find_node(scene, rawTgt.c_str());
            if (!srcNode && cleanTgt != rawTgt) {
                srcNode = ufbx_find_node(scene, cleanTgt.c_str());
            }

            if (!srcNode && hasReversedNumberedSpine) {
                if (cleanTgt == "Spine02") srcNode = ufbx_find_node(scene, "spine_01");
                else if (cleanTgt == "Spine01") srcNode = ufbx_find_node(scene, "spine_02");
                else if (cleanTgt == "Spine") srcNode = ufbx_find_node(scene, "spine_03");
            }

            if (!srcNode) {
                // 1. Check RETARGET_BONES table (bidirectional alias search)
                for (const auto& pair : RETARGET_BONES) {
                    if (rawTgt == pair.Source || cleanTgt == pair.Source) {
                        srcNode = ufbx_find_node(scene, pair.Target);
                        if (srcNode) break;
                    } else if (rawTgt == pair.Target || cleanTgt == pair.Target) {
                        srcNode = ufbx_find_node(scene, pair.Source);
                        if (srcNode) break;
                    }
                }
            }
            if (!srcNode) {
                std::string tgtName = cleanTgt;
                for (size_t sn = 0; sn < scene->nodes.count; ++sn) {
                    const ufbx_node* cand = scene->nodes.data[sn];
                    if (!cand || cand->name.length != tgtName.size()) continue;
                    bool match = true;
                    for (size_t ci = 0; ci < tgtName.size(); ++ci) {
                        if (std::tolower(static_cast<unsigned char>(tgtName[ci])) !=
                            std::tolower(static_cast<unsigned char>(cand->name.data[ci]))) {
                            match = false;
                            break;
                        }
                    }
                    if (match) {
                        srcNode = cand;
                        if (cand->bone) break;
                    }
                }
            }
            if (srcNode) {
                source.TargetToSourceNode[n] = static_cast<uint32_t>(srcNode->typed_id);
                source.HasDirectMapping = true;

                if (source.TargetHipsNode < 0 &&
                    (cleanTgt == "mixamorig:Hips" || cleanTgt == "Hips" || cleanTgt == "pelvis" || cleanTgt == "Root Group")) {
                    source.TargetHipsNode = static_cast<int>(n);
                    source.SourceHipsNode = static_cast<int>(srcNode->typed_id);
                }
                if (tgtLeftArm < 0 &&
                    (cleanTgt == "mixamorig:LeftArm" || cleanTgt == "LeftArm" || cleanTgt == "upperarm_l" || cleanTgt == "Shoulder L 1")) {
                    tgtLeftArm = static_cast<int>(n);
                    srcLeftArm = static_cast<int>(srcNode->typed_id);
                }
            }
        }

        // Precompute true bind-pose world matrices from skin->clusters->bind_to_world
        // (essential for FBX files saved with a non-bind animation frame active in node_to_world)
        const size_t tgtCount = m_FBXScene->nodes.count;
        std::vector<ufbx_matrix> tgtBindWorldMat(tgtCount);
        for (size_t i = 0; i < tgtCount; ++i) {
            tgtBindWorldMat[i] = m_FBXScene->nodes.data[i]->node_to_world;
        }
        for (size_t m = 0; m < m_FBXScene->meshes.count; ++m) {
            const ufbx_mesh* mesh = m_FBXScene->meshes.data[m];
            if (!mesh || mesh->skin_deformers.count == 0) continue;
            const ufbx_skin_deformer* skin = mesh->skin_deformers.data[0];
            for (size_t c = 0; c < skin->clusters.count; ++c) {
                const ufbx_skin_cluster* cl = skin->clusters.data[c];
                if (cl->bone_node && cl->bone_node->typed_id < tgtCount) {
                    tgtBindWorldMat[cl->bone_node->typed_id] = cl->bind_to_world;
                }
            }
        }

        std::vector<ufbx_transform> tgtBindLocals(tgtCount);
        source.TargetBindPose.Data.resize(tgtCount * 10);
        for (size_t i = 0; i < tgtCount; ++i) {
            const ufbx_node* node = m_FBXScene->nodes.data[i];
            if (node && node->parent && node->parent->typed_id < tgtCount) {
                ufbx_matrix invP = ufbx_matrix_invert(&tgtBindWorldMat[node->parent->typed_id]);
                ufbx_matrix locM = ufbx_matrix_mul(&invP, &tgtBindWorldMat[i]);
                tgtBindLocals[i] = ufbx_matrix_to_transform(&locM);
            } else {
                tgtBindLocals[i] = ufbx_matrix_to_transform(&tgtBindWorldMat[i]);
            }
            const ufbx_transform& t = tgtBindLocals[i];
            const size_t o = i * 10;
            source.TargetBindPose.Data[o + 0] = static_cast<float>(t.translation.x);
            source.TargetBindPose.Data[o + 1] = static_cast<float>(t.translation.y);
            source.TargetBindPose.Data[o + 2] = static_cast<float>(t.translation.z);
            source.TargetBindPose.Data[o + 3] = static_cast<float>(t.rotation.x);
            source.TargetBindPose.Data[o + 4] = static_cast<float>(t.rotation.y);
            source.TargetBindPose.Data[o + 5] = static_cast<float>(t.rotation.z);
            source.TargetBindPose.Data[o + 6] = static_cast<float>(t.rotation.w);
            source.TargetBindPose.Data[o + 7] = static_cast<float>(t.scale.x);
            source.TargetBindPose.Data[o + 8] = static_cast<float>(t.scale.y);
            source.TargetBindPose.Data[o + 9] = static_cast<float>(t.scale.z);
        }

        std::vector<Vec3> tgtBindWorldPos;
        ComputeSceneWorldRotsAndPositions(m_FBXScene, tgtBindLocals, source.TargetBindWorldRot, tgtBindWorldPos);

        std::vector<ufbx_transform> srcBindLocals(scene->nodes.count);
        for (size_t i = 0; i < scene->nodes.count; ++i) {
            srcBindLocals[i] = scene->nodes.data[i]->local_transform;
        }
        std::vector<Vec3> srcBindWorldPos;
        ComputeSceneWorldRotsAndPositions(scene, srcBindLocals, source.SourceBindWorldRot, srcBindWorldPos);

        // Detect 180-degree Y facing difference between source and target bind skeletons
        if (tgtLeftArm >= 0 && srcLeftArm >= 0) {
            const double tgtX = tgtBindWorldPos[tgtLeftArm].x;
            const double srcX = srcBindWorldPos[srcLeftArm].x;
            source.Flip180 = (tgtX * srcX < 0.0);
        }
        const Quat qFlip = source.Flip180 ? Quat(0.0f, 0.0f, 1.0f, 0.0f) : Quat::Identity();

        if (source.TargetHipsNode >= 0 && source.SourceHipsNode >= 0) {
            source.SourceBindHipsWorldPos = srcBindWorldPos[source.SourceHipsNode];
            const double tgtHipsY = std::max(0.1f, tgtBindWorldPos[source.TargetHipsNode].y);
            const double srcHipsY = std::max(0.1f, srcBindWorldPos[source.SourceHipsNode].y);
            source.HipsScaleRatio = tgtHipsY / srcHipsY;
        }

        if (source.Flip180) {
            for (Quat& q : source.SourceBindWorldRot) {
                q = (qFlip * q).Normalized();
            }
            for (Vec3& p : srcBindWorldPos) {
                p.x = -p.x;
                p.z = -p.z;
            }
        }

        // Align A-pose vs T-pose limb vectors between target and source bind poses
        struct LimbSeg { const char* ParentSrc; const char* ChildSrc; bool AlignChildAlso; };
        constexpr LimbSeg kLimbSegs[] = {
            {"upperarm_l", "lowerarm_l", false},
            {"lowerarm_l", "hand_l",     true},
            {"upperarm_r", "lowerarm_r", false},
            {"lowerarm_r", "hand_r",     true},
            {"thigh_l",    "calf_l",     false},
            {"calf_l",     "foot_l",     false},
            {"thigh_r",    "calf_r",     false},
            {"calf_r",     "foot_r",     false},
        };
        auto findTgtNodeForSrc = [&](uint32_t srcId) -> int {
            for (size_t i = 0; i < source.TargetToSourceNode.size(); ++i) {
                if (source.TargetToSourceNode[i] == srcId) return static_cast<int>(i);
            }
            return -1;
        };
        for (const auto& seg : kLimbSegs) {
            const ufbx_node* sP = ufbx_find_node(scene, seg.ParentSrc);
            const ufbx_node* sC = ufbx_find_node(scene, seg.ChildSrc);
            if (!sP || !sC) continue;
            const int tP = findTgtNodeForSrc(sP->typed_id);
            const int tC = findTgtNodeForSrc(sC->typed_id);
            if (tP < 0 || tC < 0) continue;
            const Vec3 vSrc = srcBindWorldPos[sC->typed_id] - srcBindWorldPos[sP->typed_id];
            const Vec3 vTgt = tgtBindWorldPos[tC] - tgtBindWorldPos[tP];
            const Quat qAlign = QuatFromToVec(vTgt, vSrc);
            source.TargetBindWorldRot[tP] = (qAlign * source.TargetBindWorldRot[tP]).Normalized();
            if (seg.AlignChildAlso) {
                source.TargetBindWorldRot[tC] = (qAlign * source.TargetBindWorldRot[tC]).Normalized();
            }
        }
    }

    m_FBXAnimationSources.push_back(std::move(source));
    return true;
}

bool Model::ResolveAnimation(size_t index, ufbx_anim*& outAnim, const FBXAnimationSource*& outSource) const {
    outAnim = nullptr;
    outSource = nullptr;
    if (!m_FBXScene || !m_HasFBXSkinning) return false;

    const size_t modelCount = SceneAnimationCount(m_FBXScene);
    if (index < modelCount) {
        outAnim = SceneAnimation(m_FBXScene, index);
        outSource = nullptr;
        return (outAnim != nullptr);
    }
    index -= modelCount;
    for (const FBXAnimationSource& src : m_FBXAnimationSources) {
        const size_t count = SceneAnimationCount(src.Scene);
        if (index < count) {
            outAnim = SceneAnimation(src.Scene, index);
            outSource = &src;
            return (outAnim != nullptr);
        }
        index -= count;
    }
    return false;
}

double Model::GetAnimationDuration(size_t index) const {
    ufbx_anim* anim = nullptr;
    const FBXAnimationSource* src = nullptr;
    if (!ResolveAnimation(index, anim, src) || !anim) return 0.0;
    return std::max(0.0, anim->time_end - anim->time_begin);
}

bool Model::SampleAnimationPose(size_t index, double timeSeconds, bool loop, AnimPose& out) const {
    ufbx_anim* anim = nullptr;
    const FBXAnimationSource* source = nullptr;
    if (!ResolveAnimation(index, anim, source) || !anim || !m_FBXScene) return false;

    const size_t nodeCount = m_FBXScene->nodes.count;
    if (out.Data.size() != nodeCount * 10) {
        out.Data.resize(nodeCount * 10);
    }

    const double duration = std::max(0.0, anim->time_end - anim->time_begin);
    double sampleTime = anim->time_begin;
    if (duration > 1e-8) {
        if (loop) {
            sampleTime += std::fmod(std::max(0.0, timeSeconds), duration);
        } else {
            sampleTime += std::clamp(std::max(0.0, timeSeconds), 0.0, duration);
        }
    }

    if (!source) {
        for (size_t n = 0; n < nodeCount; ++n) {
            const ufbx_node* node = m_FBXScene->nodes.data[n];
            ufbx_transform t = ufbx_evaluate_transform(anim, node, sampleTime);
            const size_t o = n * 10;
            out.Data[o + 0] = static_cast<float>(t.translation.x);
            out.Data[o + 1] = static_cast<float>(t.translation.y);
            out.Data[o + 2] = static_cast<float>(t.translation.z);
            out.Data[o + 3] = static_cast<float>(t.rotation.x);
            out.Data[o + 4] = static_cast<float>(t.rotation.y);
            out.Data[o + 5] = static_cast<float>(t.rotation.z);
            out.Data[o + 6] = static_cast<float>(t.rotation.w);
            out.Data[o + 7] = static_cast<float>(t.scale.x);
            out.Data[o + 8] = static_cast<float>(t.scale.y);
            out.Data[o + 9] = static_cast<float>(t.scale.z);
        }
    } else {
        const size_t srcCount = source->Scene ? source->Scene->nodes.count : 0;
        std::vector<ufbx_transform> srcAnimLocals(srcCount);
        for (size_t i = 0; i < srcCount; ++i) {
            srcAnimLocals[i] = ufbx_evaluate_transform(anim, source->Scene->nodes.data[i], sampleTime);
        }

        std::vector<Quat> srcAnimWorldRots;
        std::vector<Vec3> srcAnimWorldPos;
        ComputeSceneWorldRotsAndPositions(source->Scene, srcAnimLocals, srcAnimWorldRots, srcAnimWorldPos);
        if (source->Flip180) {
            const Quat qFlip(0.0f, 0.0f, 1.0f, 0.0f);
            for (Quat& q : srcAnimWorldRots) {
                q = (qFlip * q).Normalized();
            }
        }

        std::vector<Quat> tgtAnimWorldRots(nodeCount, Quat::Identity());
        std::vector<ufbx_transform> tgtOutLocals(nodeCount);
        const bool hasBindPose = (source->TargetBindPose.NodeCount() == nodeCount);
        for (size_t n = 0; n < nodeCount; ++n) {
            if (hasBindPose) {
                const size_t o = n * 10;
                const auto& d = source->TargetBindPose.Data;
                tgtOutLocals[n].translation = { static_cast<double>(d[o + 0]), static_cast<double>(d[o + 1]), static_cast<double>(d[o + 2]) };
                tgtOutLocals[n].rotation    = { static_cast<double>(d[o + 3]), static_cast<double>(d[o + 4]), static_cast<double>(d[o + 5]), static_cast<double>(d[o + 6]) };
                tgtOutLocals[n].scale       = { static_cast<double>(d[o + 7]), static_cast<double>(d[o + 8]), static_cast<double>(d[o + 9]) };
            } else {
                tgtOutLocals[n] = m_FBXScene->nodes.data[n]->local_transform;
            }
        }

        std::vector<uint8_t> done(nodeCount, 0);
        auto solveNode = [&](auto&& self, size_t n) -> void {
            if (done[n]) return;
            done[n] = 1;
            const ufbx_node* tn = m_FBXScene->nodes.data[n];
            Quat parentWorldRot = Quat::Identity();
            if (tn && tn->parent && tn->parent->typed_id < nodeCount) {
                const size_t p = tn->parent->typed_id;
                self(self, p);
                parentWorldRot = tgtAnimWorldRots[p];
            }

            const uint32_t s = (n < source->TargetToSourceNode.size()) ? source->TargetToSourceNode[n] : UINT32_MAX;
            if (s != UINT32_MAX && s < srcAnimWorldRots.size() &&
                s < source->SourceBindWorldRot.size() && n < source->TargetBindWorldRot.size()) {
                // World-space bind-delta rotation:
                // D = R_src_anim * conj(R_src_bind)
                // R_tgt_anim = D * R_tgt_bind
                const Quat D = srcAnimWorldRots[s] * source->SourceBindWorldRot[s].Conjugate();
                tgtAnimWorldRots[n] = (D * source->TargetBindWorldRot[n]).Normalized();
            } else {
                const Quat bindLocal = ToHelaQuat(tgtOutLocals[n].rotation);
                tgtAnimWorldRots[n] = (parentWorldRot * bindLocal).Normalized();
            }

            const Quat localRot = (parentWorldRot.Conjugate() * tgtAnimWorldRots[n]).Normalized();
            tgtOutLocals[n].rotation = ToUfbxQuat(localRot);
        };
        for (size_t n = 0; n < nodeCount; ++n) solveNode(solveNode, n);

        // Retarget hips world displacement into target hips parent's local coordinate frame
        if (source->TargetHipsNode >= 0 && static_cast<size_t>(source->TargetHipsNode) < nodeCount &&
            source->SourceHipsNode >= 0 && static_cast<size_t>(source->SourceHipsNode) < srcAnimWorldPos.size()) {
            const Vec3& srcAnimHips = srcAnimWorldPos[source->SourceHipsNode];
            const Vec3& srcBindHips = source->SourceBindHipsWorldPos;
            const double flipSign = source->Flip180 ? -1.0 : 1.0;
            const double dx = std::clamp((srcAnimHips.x - srcBindHips.x) * flipSign * source->HipsScaleRatio, -0.25, 0.25);
            const double dy = (srcAnimHips.y - srcBindHips.y) * source->HipsScaleRatio;
            const double dz = std::clamp((srcAnimHips.z - srcBindHips.z) * flipSign * source->HipsScaleRatio, -0.25, 0.25);

            const ufbx_node* hipsNode = m_FBXScene->nodes.data[source->TargetHipsNode];
            if (hipsNode && hipsNode->parent) {
                ufbx_matrix invParent = ufbx_matrix_invert(&hipsNode->parent->node_to_world);
                ufbx_vec3 worldDelta = { dx, dy, dz };
                ufbx_vec3 localDelta = ufbx_transform_direction(&invParent, worldDelta);
                tgtOutLocals[source->TargetHipsNode].translation.x += localDelta.x;
                tgtOutLocals[source->TargetHipsNode].translation.y += localDelta.y;
                tgtOutLocals[source->TargetHipsNode].translation.z += localDelta.z;
            } else {
                tgtOutLocals[source->TargetHipsNode].translation.x += dx;
                tgtOutLocals[source->TargetHipsNode].translation.y += dy;
                tgtOutLocals[source->TargetHipsNode].translation.z += dz;
            }
        }

        for (size_t n = 0; n < nodeCount; ++n) {
            const ufbx_transform& t = tgtOutLocals[n];
            const size_t o = n * 10;
            out.Data[o + 0] = static_cast<float>(t.translation.x);
            out.Data[o + 1] = static_cast<float>(t.translation.y);
            out.Data[o + 2] = static_cast<float>(t.translation.z);
            out.Data[o + 3] = static_cast<float>(t.rotation.x);
            out.Data[o + 4] = static_cast<float>(t.rotation.y);
            out.Data[o + 5] = static_cast<float>(t.rotation.z);
            out.Data[o + 6] = static_cast<float>(t.rotation.w);
            out.Data[o + 7] = static_cast<float>(t.scale.x);
            out.Data[o + 8] = static_cast<float>(t.scale.y);
            out.Data[o + 9] = static_cast<float>(t.scale.z);
        }
    }
    return true;
}

void Model::BlendPoses(const AnimPose& a, const AnimPose& b, float weight, AnimPose& out) {
    if (!a.Valid() && !b.Valid()) return;
    if (!a.Valid()) { out = b; return; }
    if (!b.Valid() || weight <= 0.0001f) { out = a; return; }
    if (weight >= 0.9999f) { out = b; return; }

    const size_t count = std::min(a.NodeCount(), b.NodeCount());
    if (out.Data.size() != count * 10) {
        out.Data.resize(count * 10);
    }

    const float w = std::clamp(weight, 0.0f, 1.0f);
    for (size_t n = 0; n < count; ++n) {
        const size_t o = n * 10;

        out.Data[o + 0] = std::lerp(a.Data[o + 0], b.Data[o + 0], w);
        out.Data[o + 1] = std::lerp(a.Data[o + 1], b.Data[o + 1], w);
        out.Data[o + 2] = std::lerp(a.Data[o + 2], b.Data[o + 2], w);

        ufbx_quat qA = { a.Data[o + 3], a.Data[o + 4], a.Data[o + 5], a.Data[o + 6] };
        ufbx_quat qB = { b.Data[o + 3], b.Data[o + 4], b.Data[o + 5], b.Data[o + 6] };
        ufbx_quat qR = ufbx_quat_normalize(ufbx_quat_slerp(qA, qB, static_cast<double>(w)));

        out.Data[o + 3] = static_cast<float>(qR.x);
        out.Data[o + 4] = static_cast<float>(qR.y);
        out.Data[o + 5] = static_cast<float>(qR.z);
        out.Data[o + 6] = static_cast<float>(qR.w);

        out.Data[o + 7] = std::lerp(a.Data[o + 7], b.Data[o + 7], w);
        out.Data[o + 8] = std::lerp(a.Data[o + 8], b.Data[o + 8], w);
        out.Data[o + 9] = std::lerp(a.Data[o + 9], b.Data[o + 9], w);
    }
}

bool Model::ApplyAnimationPose(const AnimPose& pose) {
    if (!m_FBXScene || !m_HasFBXSkinning || !pose.Valid()) return false;
    if (m_LastAppliedPoseData.size() == pose.Data.size() &&
        std::memcmp(m_LastAppliedPoseData.data(), pose.Data.data(), pose.Data.size() * sizeof(float)) == 0) {
        return true;
    }
    const size_t nodeCount = std::min(m_FBXScene->nodes.count, pose.NodeCount());

    std::vector<ufbx_transform_override> overrides;
    overrides.reserve(nodeCount);

    for (size_t n = 0; n < nodeCount; ++n) {
        const size_t o = n * 10;
        ufbx_transform t;
        t.translation = { static_cast<double>(pose.Data[o + 0]), static_cast<double>(pose.Data[o + 1]), static_cast<double>(pose.Data[o + 2]) };
        t.rotation = { static_cast<double>(pose.Data[o + 3]), static_cast<double>(pose.Data[o + 4]), static_cast<double>(pose.Data[o + 5]), static_cast<double>(pose.Data[o + 6]) };
        t.scale = { static_cast<double>(pose.Data[o + 7]), static_cast<double>(pose.Data[o + 8]), static_cast<double>(pose.Data[o + 9]) };
        overrides.push_back({ static_cast<uint32_t>(n), t });
    }

    ufbx_anim_opts animOpts = {};
    animOpts.transform_overrides.data = overrides.data();
    animOpts.transform_overrides.count = overrides.size();

    ufbx_error error = {};
    ufbx_anim* anim = ufbx_create_anim(m_FBXScene, &animOpts, &error);
    if (!anim) {
        std::cerr << "[HELA ERROR] Failed to create anim from pose: " << error.description.data << std::endl;
        return false;
    }

    ufbx_scene* evaluated = ufbx_evaluate_scene(m_FBXScene, anim, 0.0, nullptr, &error);
    ufbx_free_anim(anim);

    if (!evaluated) {
        std::cerr << "[HELA ERROR] Failed to evaluate pose scene: " << error.description.data << std::endl;
        return false;
    }

    m_EvaluatedNodeTransforms.clear();
    for (size_t n = 0; n < evaluated->nodes.count; ++n) {
        ufbx_node* node = evaluated->nodes.data[n];
        if (!node || node->name.length == 0) continue;
        const ufbx_matrix& matrix = node->node_to_world;
        Mat4 mat;
        mat.m[0]  = static_cast<float>(matrix.m00);
        mat.m[1]  = static_cast<float>(matrix.m10);
        mat.m[2]  = static_cast<float>(matrix.m20);
        mat.m[3]  = 0.0f;
        mat.m[4]  = static_cast<float>(matrix.m01);
        mat.m[5]  = static_cast<float>(matrix.m11);
        mat.m[6]  = static_cast<float>(matrix.m21);
        mat.m[7]  = 0.0f;
        mat.m[8]  = static_cast<float>(matrix.m02);
        mat.m[9]  = static_cast<float>(matrix.m12);
        mat.m[10] = static_cast<float>(matrix.m22);
        mat.m[11] = 0.0f;
        mat.m[12] = static_cast<float>(matrix.m03);
        mat.m[13] = static_cast<float>(matrix.m13);
        mat.m[14] = static_cast<float>(matrix.m23);
        mat.m[15] = 1.0f;
        m_EvaluatedNodeTransforms[node->name.data] = mat;
    }

    const bool hasGL = (glfwGetCurrentContext() != nullptr && glActiveTexture != nullptr && glBindTexture != nullptr && glTexSubImage2D != nullptr);
    bool changed = false;
    for (Submesh& sub : m_Submeshes) {
        if (sub.FBXMeshIndex >= evaluated->meshes.count || (hasGL && sub.SkinMatrixTexture == 0)) continue;
        ufbx_mesh* mesh = evaluated->meshes.data[sub.FBXMeshIndex];
        if (!mesh || mesh->skin_deformers.count == 0) continue;
        ufbx_skin_deformer* skin = mesh->skin_deformers.data[0];
        if (skin->clusters.count != sub.SkinClusterCount) continue;

        for (size_t cluster = 0; cluster < sub.SkinClusterCount; ++cluster) {
            const ufbx_matrix& matrix = skin->clusters.data[cluster]->geometry_to_world;
            const size_t offset = cluster * 16;

            sub.SkinMatrixData[offset + 0]  = static_cast<float>(matrix.m00);
            sub.SkinMatrixData[offset + 1]  = static_cast<float>(matrix.m10);
            sub.SkinMatrixData[offset + 2]  = static_cast<float>(matrix.m20);
            sub.SkinMatrixData[offset + 3]  = 0.0f;
            sub.SkinMatrixData[offset + 4]  = static_cast<float>(matrix.m01);
            sub.SkinMatrixData[offset + 5]  = static_cast<float>(matrix.m11);
            sub.SkinMatrixData[offset + 6]  = static_cast<float>(matrix.m21);
            sub.SkinMatrixData[offset + 7]  = 0.0f;
            sub.SkinMatrixData[offset + 8]  = static_cast<float>(matrix.m02);
            sub.SkinMatrixData[offset + 9]  = static_cast<float>(matrix.m12);
            sub.SkinMatrixData[offset + 10] = static_cast<float>(matrix.m22);
            sub.SkinMatrixData[offset + 11] = 0.0f;
            sub.SkinMatrixData[offset + 12] = static_cast<float>(matrix.m03);
            sub.SkinMatrixData[offset + 13] = static_cast<float>(matrix.m13);
            sub.SkinMatrixData[offset + 14] = static_cast<float>(matrix.m23);
            sub.SkinMatrixData[offset + 15] = 1.0f;
        }

        if (hasGL && sub.SkinMatrixTexture != 0) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, sub.SkinMatrixTexture);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 4, static_cast<GLsizei>(sub.SkinClusterCount),
                            GL_RGBA, GL_FLOAT, sub.SkinMatrixData.data());
        }
        changed = true;
    }
    if (hasGL) {
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    ufbx_free_scene(evaluated);
    if (changed) {
        m_LastAppliedPoseData = pose.Data;
    }
    return changed;
}

bool Model::ComputeGlobalNodeTransforms(const AnimPose& pose, std::vector<Mat4>& outGlobals) const {
    if (!m_FBXScene || !pose.Valid()) return false;
    const size_t nodeCount = std::min(m_FBXScene->nodes.count, pose.NodeCount());
    outGlobals.assign(nodeCount, Mat4::Identity());
    std::vector<uint8_t> done(nodeCount, 0);

    auto compute = [&](auto&& self, size_t n) -> void {
        if (done[n]) return;
        done[n] = 1;
        const size_t o = n * 10;
        // Hela Quat is (w,x,y,z); AnimPose stores (x,y,z,w)
        Quat q(pose.Data[o + 6], pose.Data[o + 3], pose.Data[o + 4], pose.Data[o + 5]);
        Mat4 local = Mat4::Translation({pose.Data[o + 0], pose.Data[o + 1], pose.Data[o + 2]}) *
                     q.Normalized().ToMat4() *
                     Mat4::Scale({pose.Data[o + 7], pose.Data[o + 8], pose.Data[o + 9]});
        const ufbx_node* node = m_FBXScene->nodes.data[n];
        if (node && node->parent) {
            const size_t p = node->parent->typed_id;
            if (p < nodeCount) {
                self(self, p);
                outGlobals[n] = outGlobals[p] * local;
                return;
            }
        }
        outGlobals[n] = local;
    };
    for (size_t n = 0; n < nodeCount; ++n) compute(compute, n);
    return true;
}

size_t Model::GetAnimationCount() const noexcept {
    size_t count = SceneAnimationCount(m_FBXScene);
    for (const FBXAnimationSource& source : m_FBXAnimationSources) count += SceneAnimationCount(source.Scene);
    return count;
}

std::string Model::GetAnimationName(size_t index) const {
    const size_t modelCount = SceneAnimationCount(m_FBXScene);
    if (index < modelCount) return SceneAnimationName(m_FBXScene, index);
    index -= modelCount;
    for (const FBXAnimationSource& source : m_FBXAnimationSources) {
        const size_t count = SceneAnimationCount(source.Scene);
        if (index < count) return source.Name + " / " + SceneAnimationName(source.Scene, index);
        index -= count;
    }
    return {};
}

bool Model::HasSkeletalAnimation() const noexcept {
    return m_HasFBXSkinning && GetAnimationCount() > 0;
}

void Model::SnapshotPose() {
    for (Submesh& sub : m_Submeshes) {
        if (!sub.SkinMatrixData.empty()) {
            sub.PrevSkinMatrixData = sub.SkinMatrixData;
        }
    }
}

bool Model::UpdateAnimation(double timeSeconds, size_t animationIndex, float blendWeight) {
    AnimPose targetPose;
    if (!SampleAnimationPose(animationIndex, timeSeconds, true, targetPose)) return false;
    return ApplyAnimationPose(targetPose);
}

Model::~Model() {
    if (m_FBXScene) {
        ufbx_free_scene(m_FBXScene);
        m_FBXScene = nullptr;
    }
    for (FBXAnimationSource& source : m_FBXAnimationSources) {
        if (source.Scene) ufbx_free_scene(source.Scene);
    }
    m_FBXAnimationSources.clear();
    const bool hasGLCtx = (glfwGetCurrentContext() != nullptr);
    for (auto& sub : m_Submeshes) {
        if (hasGLCtx) {
            for (auto& lod : sub.LODs) {
                if (lod.VAO && glDeleteVertexArrays != nullptr) glDeleteVertexArrays(1, &lod.VAO);
                if (lod.EBO && glDeleteBuffers != nullptr) glDeleteBuffers(1, &lod.EBO);
            }
            if (sub.VAO && glDeleteVertexArrays != nullptr) glDeleteVertexArrays(1, &sub.VAO);
            if (sub.VBO && glDeleteBuffers != nullptr) glDeleteBuffers(1, &sub.VBO);
            if (sub.EBO && glDeleteBuffers != nullptr) glDeleteBuffers(1, &sub.EBO);
            if (sub.SkinInfluenceVBO && glDeleteBuffers != nullptr) glDeleteBuffers(1, &sub.SkinInfluenceVBO);
            if (sub.SkinMatrixTexture && glDeleteTextures != nullptr) glDeleteTextures(1, &sub.SkinMatrixTexture);
        }
    }
    m_Submeshes.clear();
}

bool Model::GetBoneTransform(const std::string& name, Mat4& outTransform) const {
    auto it = m_EvaluatedNodeTransforms.find(name);
    if (it != m_EvaluatedNodeTransforms.end()) {
        outTransform = it->second;
        return true;
    }
    std::string lowerTarget = name;
    std::transform(lowerTarget.begin(), lowerTarget.end(), lowerTarget.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    for (const auto& [nodeName, mat] : m_EvaluatedNodeTransforms) {
        std::string lowerNode = nodeName;
        std::transform(lowerNode.begin(), lowerNode.end(), lowerNode.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        if (lowerNode.find(lowerTarget) != std::string::npos) {
            outTransform = mat;
            return true;
        }
    }
    return false;
}

bool Model::GetRightHandWeaponMatrix(Mat4& outMatrix) const {
    return GetBoneTransform("hand_r", outMatrix);
}

void Model::ComputeSmoothNormals(std::vector<ModelVertex>& vertices, const std::vector<uint32_t>& indices) {
    if (vertices.empty()) return;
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
    accum.reserve(vertices.size());

    if (indices.size() >= 3) {
        for (size_t i = 0; i + 2 < indices.size(); i += 3) {
            const uint32_t i0 = indices[i];
            const uint32_t i1 = indices[i + 1];
            const uint32_t i2 = indices[i + 2];
            if (i0 >= vertices.size() || i1 >= vertices.size() || i2 >= vertices.size()) continue;

            const Vec3& p0 = vertices[i0].Position;
            const Vec3& p1 = vertices[i1].Position;
            const Vec3& p2 = vertices[i2].Position;
            const Vec3 e01 = p1 - p0;
            const Vec3 e02 = p2 - p0;
            const Vec3 e12 = p2 - p1;
            const float l01Sq = e01.LengthSquared();
            const float l02Sq = e02.LengthSquared();
            const float l12Sq = e12.LengthSquared();
            if (l01Sq <= 1e-16f || l02Sq <= 1e-16f || l12Sq <= 1e-16f) continue;

            const Vec3 areaNormal = Vec3::Cross(e01, e02);
            if (areaNormal.LengthSquared() <= 1e-16f) continue;

            // Angle-weighted unit face normal accumulation: invariant to quad triangulation diagonals
            const Vec3 unitN = areaNormal.Normalized();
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
    }

    for (auto& v : vertices) {
        const auto it = accum.find(makeKey(v.Position));
        if (it != accum.end() && it->second.LengthSquared() > 1e-12f) {
            v.SmoothNormal = it->second.Normalized();
        } else if (v.Normal.LengthSquared() > 1e-8f) {
            v.SmoothNormal = v.Normal.Normalized();
        } else {
            v.SmoothNormal = Vec3(0.0f, 1.0f, 0.0f);
        }
    }
}

SubmeshRole Model::ClassifySubmeshRole(const std::string& matNameLower) noexcept {
    if (matNameLower.empty()) return SubmeshRole::Default;
    if (matNameLower.find("hair") != std::string::npos) return SubmeshRole::Hair;
    if (matNameLower.find("eyeiris") != std::string::npos ||
        matNameLower.find("eyewhite") != std::string::npos ||
        matNameLower.find("eyehighlight") != std::string::npos ||
        matNameLower.find("_eye") != std::string::npos ||
        matNameLower.find("iris") != std::string::npos) {
        return SubmeshRole::Eye;
    }
    if (matNameLower.find("face") != std::string::npos ||
        matNameLower.find("brow") != std::string::npos ||
        matNameLower.find("lash") != std::string::npos ||
        matNameLower.find("mouth") != std::string::npos) {
        return SubmeshRole::Face;
    }
    if (matNameLower.find("skin") != std::string::npos ||
        matNameLower.find("body") != std::string::npos) {
        return SubmeshRole::Skin;
    }
    if (matNameLower.find("cloth") != std::string::npos ||
        matNameLower.find("tops") != std::string::npos ||
        matNameLower.find("bottoms") != std::string::npos ||
        matNameLower.find("shoes") != std::string::npos ||
        matNameLower.find("skirt") != std::string::npos ||
        matNameLower.find("dress") != std::string::npos ||
        matNameLower.find("shirt") != std::string::npos ||
        matNameLower.find("accessory") != std::string::npos) {
        return SubmeshRole::Clothing;
    }
    return SubmeshRole::Default;
}

static float SrgbToLinearChannel(float c) noexcept {
    c = std::clamp(c, 0.0f, 1.0f);
    return (c <= 0.04045f) ? (c / 12.92f) : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

bool Model::ParseVrm0xMaterialPropertiesJson(const std::string& vrmJson, std::vector<Vrm0xMaterialProps>& outProps) {
    outProps.clear();
    auto parsed = JsonValue::Parse(vrmJson);
    if (!parsed || !parsed->IsObject()) return false;

    const JsonValue& matPropsArr = parsed->Get("materialProperties");
    if (!matPropsArr.IsArray()) return false;

    auto readColor4Linear = [](const JsonValue& obj, const char* key, Vec4& outCol) -> bool {
        const JsonValue& arr = obj.Get(key);
        if (!arr.IsArray() || arr.Size() < 3) return false;
        outCol.x = SrgbToLinearChannel(arr[0].AsFloat(1.0f));
        outCol.y = SrgbToLinearChannel(arr[1].AsFloat(1.0f));
        outCol.z = SrgbToLinearChannel(arr[2].AsFloat(1.0f));
        outCol.w = (arr.Size() >= 4) ? std::clamp(arr[3].AsFloat(1.0f), 0.0f, 1.0f) : 1.0f;
        return true;
    };

    outProps.reserve(matPropsArr.Size());
    for (const JsonValue& mj : matPropsArr.AsArray()) {
        Vrm0xMaterialProps p{};
        if (!mj.IsObject()) {
            outProps.push_back(p);
            continue;
        }
        const std::string shader = mj.GetString("shader");
        p.IsMToon = (shader.find("MToon") != std::string::npos) ||
                    (shader.find("VRM/") != std::string::npos);
        p.RenderQueue = mj.GetInt("renderQueue", 2000);

        const JsonValue& vecProps = mj.Get("vectorProperties");
        if (vecProps.IsObject()) {
            Vec4 c4{1.0f, 1.0f, 1.0f, 1.0f};
            if (readColor4Linear(vecProps, "_Color", c4)) {
                p.Color = c4;
                p.HasColor = true;
            }
            if (readColor4Linear(vecProps, "_ShadeColor", c4)) {
                p.ShadeColor = {c4.x, c4.y, c4.z};
                p.HasShadeColor = true;
            }
            if (readColor4Linear(vecProps, "_RimColor", c4)) {
                p.RimColor = {c4.x, c4.y, c4.z};
                p.HasRimColor = true;
            }
            if (readColor4Linear(vecProps, "_OutlineColor", c4)) {
                p.OutlineColor = {c4.x, c4.y, c4.z};
                p.HasOutlineColor = true;
            }
        }

        const JsonValue& fltProps = mj.Get("floatProperties");
        if (fltProps.IsObject()) {
            if (fltProps.Contains("_Cutoff")) {
                p.Cutoff = std::clamp(fltProps.GetFloat("_Cutoff", 0.5f), 0.0f, 1.0f);
            }
            if (fltProps.Contains("_BlendMode")) {
                p.BlendMode = static_cast<int>(std::lround(fltProps.GetFloat("_BlendMode", 0.0f)));
            }
            if (fltProps.Contains("_CullMode")) {
                p.CullMode = static_cast<int>(std::lround(fltProps.GetFloat("_CullMode", 2.0f)));
            }
            const float shadeShift0x = fltProps.GetFloat("_ShadeShift", 0.0f);
            // VRM 0.x _ShadeShift [-1..+1] shifts shadow boundary oppositely to VRM 1.0 shadingShiftFactor
            p.ShadingShiftFactor = std::clamp(-0.5f * shadeShift0x, -1.0f, 1.0f);
            p.ShadingToonyFactor = std::clamp(fltProps.GetFloat("_ShadeToony", 0.9f), 0.0f, 1.0f);
            p.RimFresnelPower = std::max(0.01f, fltProps.GetFloat("_RimFresnelPower", 1.0f));
            p.RimLightingMix = std::clamp(fltProps.GetFloat("_RimLightingMix", 1.0f), 0.0f, 1.0f);
            p.RimLift = std::clamp(fltProps.GetFloat("_RimLift", 0.0f), 0.0f, 1.0f);
            const int owm = static_cast<int>(std::lround(fltProps.GetFloat("_OutlineWidthMode", 0.0f)));
            if (owm == 1) p.OutlineMode = OutlineWidthMode::WorldCoordinates;
            else if (owm == 2) p.OutlineMode = OutlineWidthMode::ScreenCoordinates;
            else p.OutlineMode = OutlineWidthMode::None;
            // VRM 0.x outline width is authored in cm (world) or % (screen); scale by 0.01 to match VRM 1.0 meters/ratio
            p.OutlineWidthFactor = std::max(0.0f, fltProps.GetFloat("_OutlineWidth", 0.0f) * 0.01f);
            p.OutlineLightingMix = std::clamp(fltProps.GetFloat("_OutlineLightingMix", 1.0f), 0.0f, 1.0f);
            const float giInt = std::clamp(fltProps.GetFloat("_GiIntensity", 0.1f), 0.0f, 1.0f);
            p.GiEqualizationFactor = 1.0f - giInt;
        }

        const JsonValue& texProps = mj.Get("textureProperties");
        if (texProps.IsObject()) {
            if (texProps.Contains("_ShadeTexture")) p.ShadeTextureIndex = texProps.GetInt("_ShadeTexture", -1);
            if (texProps.Contains("_SphereAdd")) p.MatcapTextureIndex = texProps.GetInt("_SphereAdd", -1);
            if (texProps.Contains("_OutlineWidthTexture")) p.OutlineWidthTextureIndex = texProps.GetInt("_OutlineWidthTexture", -1);
        }

        outProps.push_back(p);
    }
    return !outProps.empty();
}

void Model::ApplyVrm0xMaterialPropsToSubmesh(const Vrm0xMaterialProps& p, Submesh& sub) {
    if (!p.IsMToon) return;
    sub.IsMToon = true;
    sub.MetallicFactor = 0.0f;
    if (sub.RoughnessFactor >= 0.99f) sub.RoughnessFactor = 0.72f;
    if (p.HasColor) sub.BaseColorFactor = p.Color;
    if (p.HasShadeColor) sub.ShadeColorFactor = p.ShadeColor;
    if (p.HasRimColor) sub.RimColorFactor = p.RimColor;
    if (p.HasOutlineColor) sub.OutlineColorFactor = p.OutlineColor;
    if (p.Cutoff >= 0.0f) sub.AlphaCutoff = p.Cutoff;
    if (p.BlendMode == 0) {
        sub.AlphaMode = MaterialAlphaMode::Opaque;
        sub.HasAlphaCutout = false;
    } else if (p.BlendMode == 1) {
        sub.AlphaMode = MaterialAlphaMode::Mask;
        sub.HasAlphaCutout = true;
    } else if (p.BlendMode == 2 || p.BlendMode == 3) {
        sub.AlphaMode = MaterialAlphaMode::Blend;
        sub.HasAlphaCutout = false;
        sub.RenderQueueOffset = p.RenderQueue - 3000;
    }
    if (p.CullMode == 0) sub.DoubleSided = true;
    else if (p.CullMode == 2) sub.DoubleSided = (sub.AlphaMode == MaterialAlphaMode::Mask);
    sub.ShadingShiftFactor = p.ShadingShiftFactor;
    sub.ShadingToonyFactor = p.ShadingToonyFactor;
    sub.RimFresnelPower = p.RimFresnelPower;
    sub.RimLightingMixFactor = p.RimLightingMix;
    sub.RimLiftFactor = p.RimLift;
    sub.OutlineMode = p.OutlineMode;
    sub.OutlineWidthFactor = p.OutlineWidthFactor;
    sub.OutlineLightingMixFactor = p.OutlineLightingMix;
    sub.GiEqualizationFactor = p.GiEqualizationFactor;
    if (p.MatcapTextureIndex >= 0) sub.MatcapFactor = Vec3(1.0f, 1.0f, 1.0f);
}

int Model::FindNodeIndex(const std::string& name) const {
    if (!m_VrmNodes.empty() && !m_FBXScene) {
        for (size_t i = 0; i < m_VrmNodes.size(); ++i) {
            if (m_VrmNodes[i].Name == name) return static_cast<int>(i);
        }
        std::string lowerTarget = name;
        std::transform(lowerTarget.begin(), lowerTarget.end(), lowerTarget.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        for (size_t i = 0; i < m_VrmNodes.size(); ++i) {
            std::string lowerNode = m_VrmNodes[i].Name;
            std::transform(lowerNode.begin(), lowerNode.end(), lowerNode.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            if (lowerNode.find(lowerTarget) != std::string::npos) return static_cast<int>(i);
        }
        return -1;
    }
    if (!m_FBXScene) return -1;
    // Exact match
    for (size_t i = 0; i < m_FBXScene->nodes.count; ++i) {
        if (m_FBXScene->nodes.data[i] && m_FBXScene->nodes.data[i]->name.data) {
            if (name == m_FBXScene->nodes.data[i]->name.data) {
                return static_cast<int>(i);
            }
        }
    }
    // Substring case-insensitive match
    std::string lowerTarget = name;
    std::transform(lowerTarget.begin(), lowerTarget.end(), lowerTarget.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    for (size_t i = 0; i < m_FBXScene->nodes.count; ++i) {
        if (m_FBXScene->nodes.data[i] && m_FBXScene->nodes.data[i]->name.data) {
            std::string lowerNode = m_FBXScene->nodes.data[i]->name.data;
            std::transform(lowerNode.begin(), lowerNode.end(), lowerNode.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            if (lowerNode.find(lowerTarget) != std::string::npos) {
                return static_cast<int>(i);
            }
        }
    }
    return -1;
}

int Model::GetNodeCount() const noexcept {
    if (!m_VrmNodes.empty() && !m_FBXScene) return static_cast<int>(m_VrmNodes.size());
    return m_FBXScene ? static_cast<int>(m_FBXScene->nodes.count) : 0;
}

int Model::GetNodeParentIndex(int nodeIndex) const noexcept {
    if (!m_VrmNodes.empty() && !m_FBXScene) {
        if (nodeIndex < 0 || static_cast<size_t>(nodeIndex) >= m_VrmNodes.size()) return -1;
        return m_VrmNodes[static_cast<size_t>(nodeIndex)].Parent;
    }
    if (!m_FBXScene || nodeIndex < 0 || static_cast<size_t>(nodeIndex) >= m_FBXScene->nodes.count) {
        return -1;
    }
    const ufbx_node* node = m_FBXScene->nodes.data[static_cast<size_t>(nodeIndex)];
    if (!node || !node->parent) return -1;
    return static_cast<int>(node->parent->typed_id);
}

const char* Model::GetNodeName(int nodeIndex) const noexcept {
    if (!m_VrmNodes.empty() && !m_FBXScene) {
        if (nodeIndex < 0 || static_cast<size_t>(nodeIndex) >= m_VrmNodes.size()) return "";
        return m_VrmNodes[static_cast<size_t>(nodeIndex)].Name.c_str();
    }
    if (!m_FBXScene || nodeIndex < 0 || static_cast<size_t>(nodeIndex) >= m_FBXScene->nodes.count) {
        return "";
    }
    const ufbx_node* node = m_FBXScene->nodes.data[static_cast<size_t>(nodeIndex)];
    return (node && node->name.data) ? node->name.data : "";
}

std::vector<std::string> Model::GetBoneNames() const {
    if (m_IsEMMModel && !m_EMMBoneNames.empty()) {
        return m_EMMBoneNames;
    }
    if (m_IsVRMModel && !m_VrmBoneNames.empty()) {
        return m_VrmBoneNames;
    }
    std::vector<std::string> names;
    if (!m_FBXScene) return names;
    for (size_t i = 0; i < m_FBXScene->nodes.count; ++i) {
        if (m_FBXScene->nodes.data[i] && m_FBXScene->nodes.data[i]->name.data) {
            names.emplace_back(m_FBXScene->nodes.data[i]->name.data);
        }
    }
    return names;
}

bool Model::LoadFromEMM(const std::string& filepath) {
    m_FilePath = filepath;
    m_Name = std::filesystem::path(filepath).stem().string();

    Motorica::SkinnedModel emm;
    if (!emm.load(filepath.c_str())) {
        std::cerr << "[HELA ERROR] Failed to load EMM skinned model: " << filepath << std::endl;
        m_Loaded = false;
        return false;
    }

    m_EMMBoneNames.clear();
    m_EvaluatedNodeTransforms.clear();
    for (const auto& b : emm.bones) {
        m_EMMBoneNames.push_back(b.name);
        m_EvaluatedNodeTransforms[b.name] = (Motorica::Mat4::translate(b.pos) * Motorica::Mat4::rotate(b.rot)).toHela();
    }

    // Resolve UE5 Manny dual-material PBR texture sets (M_Manny_01 and M_Manny_02)
    auto findTexDir = [&]() -> std::filesystem::path {
        std::filesystem::path modelDir = std::filesystem::path(filepath).parent_path();
        std::vector<std::filesystem::path> dirs = {
            "assets/animations/mocap_ue5",
            "assets/textures/manny",
            modelDir / "textures",
            modelDir,
            "assets/models/player/ue5_manny/textures"
        };
        for (const auto& d : dirs) {
            if (std::filesystem::exists(d / "T_Manny_01_D.png") ||
                std::filesystem::exists(d / "T_Manny_01_D.PNG")) {
                return d;
            }
        }
        return "assets/animations/mocap_ue5";
    };
    const std::filesystem::path texDir = findTexDir();

    std::shared_ptr<Texture2D> albedoMat[2];
    std::shared_ptr<Texture2D> normalMat[2];
    std::shared_ptr<Texture2D> ormMat[2];
    {
        for (int matIdx = 0; matIdx < 2; ++matIdx) {
            const std::string prefix = (matIdx == 0) ? "T_Manny_01_" : "T_Manny_02_";
            const std::filesystem::path dPath = texDir / (prefix + "D.png");
            const std::filesystem::path aoPath = texDir / (prefix + "AO.png");
            const std::filesystem::path roughPath = texDir / (prefix + "ROUG.png");
            const std::filesystem::path metalPath = texDir / (prefix + "METAL.png");

            if (std::filesystem::exists(dPath)) {
                albedoMat[matIdx] = Texture2D::GetOrLoad(dPath.string(), true);
            }
            normalMat[matIdx] = Texture2D::GetDefaultFlatNormal();
            if (std::filesystem::exists(roughPath) || std::filesystem::exists(aoPath) || std::filesystem::exists(metalPath)) {
                ormMat[matIdx] = Texture2D::GetOrLoadPackedORM(
                    std::filesystem::exists(aoPath) ? aoPath.string() : "",
                    std::filesystem::exists(roughPath) ? roughPath.string() : "",
                    std::filesystem::exists(metalPath) ? metalPath.string() : ""
                );
            }
        }
        m_AlbedoMap = albedoMat[0] ? albedoMat[0] : albedoMat[1];
        m_NormalMap = Texture2D::GetDefaultFlatNormal();
        m_HasCustomTextures = (m_AlbedoMap != nullptr);
        m_TexturesSearched = true;
    }

    std::cout << "[HELA EMM TEXTURES] dir='" << texDir.string() << "'"
              << " albedo01=" << (albedoMat[0] ? 1 : 0)
              << " albedo02=" << (albedoMat[1] ? 1 : 0)
              << " orm01=" << (ormMat[0] ? 1 : 0)
              << " orm02=" << (ormMat[1] ? 1 : 0)
              << " custom=" << (m_HasCustomTextures ? 1 : 0) << std::endl;

    Vec3 minPos(1e9f, 1e9f, 1e9f);
    Vec3 maxPos(-1e9f, -1e9f, -1e9f);
    const size_t numBones = emm.bones.size();

    for (size_t pIdx = 0; pIdx < emm.parts.size(); ++pIdx) {
        const auto& part = emm.parts[pIdx];
        const auto& meshVertices = part.mesh.vertices;
        const auto& meshIndices = part.mesh.indices;
        if (meshVertices.empty() || meshIndices.empty()) continue;

        std::vector<ModelVertex> vertices(meshVertices.size());
        std::vector<SkinInfluence> influences(meshVertices.size());

        for (size_t v = 0; v < meshVertices.size(); ++v) {
            const auto& sv = meshVertices[v];
            ModelVertex mv;
            mv.Position = Vec3(sv.p[0], sv.p[1], sv.p[2]);
            mv.Normal = Vec3(sv.n[0], sv.n[1], sv.n[2]).Normalized();
            mv.Color = Vec3(1.0f, 1.0f, 1.0f);
            mv.TexCoord = Vec2(sv.uv[0], sv.uv[1]);
            mv.Tangent = Vec3(0.0f, 0.0f, 0.0f);
            vertices[v] = mv;

            minPos.x = std::min(minPos.x, mv.Position.x);
            minPos.y = std::min(minPos.y, mv.Position.y);
            minPos.z = std::min(minPos.z, mv.Position.z);
            maxPos.x = std::max(maxPos.x, mv.Position.x);
            maxPos.y = std::max(maxPos.y, mv.Position.y);
            maxPos.z = std::max(maxPos.z, mv.Position.z);

            SkinInfluence inf;
            float wSum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                inf.JointIndices[k] = static_cast<uint32_t>(sv.bi[k]);
                inf.Weights[k] = sv.bw[k];
                wSum += inf.Weights[k];
            }
            if (wSum > 1e-6f) {
                for (int k = 0; k < 4; ++k) inf.Weights[k] /= wSum;
            } else {
                inf.JointIndices[0] = 0;
                inf.Weights[0] = 1.0f;
            }
            influences[v] = inf;
        }

        // Compute smooth vertex tangents and handedness
        ComputeSmoothTangentsWithHandedness(vertices, meshIndices);
        Model::ComputeSmoothNormals(vertices, meshIndices);

        Submesh sub;
        sub.VertexCount = vertices.size();
        sub.IndexCount = meshIndices.size();
        sub.HasIndices = true;
        sub.FBXMeshIndex = pIdx;
        sub.MaterialIndex = std::clamp(part.material, 0, 1);
        sub.AlbedoMap = albedoMat[sub.MaterialIndex] ? albedoMat[sub.MaterialIndex] : m_AlbedoMap;
        sub.NormalMap = normalMat[sub.MaterialIndex];
        sub.ORMMap = ormMat[sub.MaterialIndex];
        sub.CPUBuffers_Vertices = vertices;
        sub.CPUBuffers_Indices = meshIndices;
        sub.CPUBuffers_SkinInfluences = influences;

        sub.SkinClusterCount = numBones;
        sub.SkinMatrixData.resize(numBones * 16, 0.0f);
        for (size_t b = 0; b < numBones; ++b) {
            Mat4 id = Mat4::Identity();
            std::memcpy(&sub.SkinMatrixData[b * 16], id.m, 16 * sizeof(float));
        }
        sub.PrevSkinMatrixData = sub.SkinMatrixData;

        if (ShouldUploadGLNow()) {
            glGenVertexArrays(1, &sub.VAO);
            glGenBuffers(1, &sub.VBO);
            glGenBuffers(1, &sub.EBO);

            glBindVertexArray(sub.VAO);
            glBindBuffer(GL_ARRAY_BUFFER, sub.VBO);
            glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(ModelVertex), vertices.data(), GL_STATIC_DRAW);

            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sub.EBO);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, meshIndices.size() * sizeof(uint32_t), meshIndices.data(), GL_STATIC_DRAW);

            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Position));
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Normal));
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Color));
            glEnableVertexAttribArray(3);
            glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, TexCoord));
            glEnableVertexAttribArray(4);
            glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Tangent));

            glGenBuffers(1, &sub.SkinInfluenceVBO);
            glBindBuffer(GL_ARRAY_BUFFER, sub.SkinInfluenceVBO);
            glBufferData(GL_ARRAY_BUFFER, influences.size() * sizeof(SkinInfluence), influences.data(), GL_STATIC_DRAW);
            glEnableVertexAttribArray(5);
            glVertexAttribIPointer(5, 4, GL_UNSIGNED_INT, sizeof(SkinInfluence), (void*)offsetof(SkinInfluence, JointIndices));
            glEnableVertexAttribArray(6);
            glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, sizeof(SkinInfluence), (void*)offsetof(SkinInfluence, Weights));

            glBindVertexArray(0);

            if (glGenTextures != nullptr && glActiveTexture != nullptr && glBindTexture != nullptr && glTexImage2D != nullptr) {
                glGenTextures(1, &sub.SkinMatrixTexture);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, sub.SkinMatrixTexture);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 4, static_cast<GLsizei>(sub.SkinClusterCount), 0,
                             GL_RGBA, GL_FLOAT, sub.SkinMatrixData.data());
                glBindTexture(GL_TEXTURE_2D, 0);
            }
        }

        BuildSubmeshLODs(sub, vertices, meshIndices);
        m_Submeshes.push_back(std::move(sub));
        m_TotalVertices += vertices.size();
        m_TotalTriangles += meshIndices.size() / 3;
    }

    m_BoundingBox.min = minPos;
    m_BoundingBox.max = maxPos;
    m_IsEMMModel = true;
    m_HasFBXSkinning = true;
    m_Loaded = !m_Submeshes.empty();

    std::cout << "[HELA OK] HELA Manny EMM Model Loaded: '" << m_Name << "' ("
              << m_TotalTriangles << " Tris, " << m_TotalVertices << " Verts, "
              << numBones << " Bones, " << m_Submeshes.size() << " PBR Parts) from " << filepath << std::endl;
    std::cout << "[HELA EMM BOUNDS] min=(" << minPos.x << "," << minPos.y << "," << minPos.z
              << ") max=(" << maxPos.x << "," << maxPos.y << "," << maxPos.z << ") height="
              << (maxPos.y - minPos.y) << " width=" << (maxPos.x - minPos.x)
              << " depth=" << (maxPos.z - minPos.z) << std::endl;
    return m_Loaded;
}

bool Model::RetargetVrmFromBoneGlobals(const std::unordered_map<std::string, Mat4>* boneGlobals,
                                       const std::unordered_map<std::string, Mat4>* refBoneGlobals,
                                       const VrmFootLockContext* footLockCtx) {
    if (!m_Loaded || !m_IsVRMModel || m_VrmNodes.empty() || m_VrmSkins.empty() ||
        m_VrmHipsNode < 0 || !boneGlobals || boneGlobals->empty()) {
        return false;
    }

    const size_t nodeCount = m_VrmNodes.size();
    std::vector<Vec3> worldPos(nodeCount, Vec3{0.0f, 0.0f, 0.0f});
    std::vector<Quat> worldRot(nodeCount, Quat::Identity());

    const Quat Q180 = m_FacesPositiveZ ? Quat(0.0f, 0.0f, 1.0f, 0.0f) : Quat::Identity();
    const Quat Q180Conj = Q180.Conjugate();

    Vec3 animPelvisPos{0.0f, 0.959f, 0.0f};
    if (auto it = boneGlobals->find("pelvis"); it != boneGlobals->end()) {
        animPelvisPos = {it->second.m[12], it->second.m[13], it->second.m[14]};
    }
    Vec3 refPelvisPos{0.0f, 0.959f, 0.0f};
    if (refBoneGlobals) {
        if (auto rit = refBoneGlobals->find("pelvis"); rit != refBoneGlobals->end()) {
            refPelvisPos = {rit->second.m[12], rit->second.m[13], rit->second.m[14]};
        }
    }
    const float hipsScale = m_VrmNodes[m_VrmHipsNode].BindWorldPos.y / std::max(0.05f, refPelvisPos.y);

    auto decomposeSwingTwistX = [](Quat q, Quat& outFlexX, float& outAngleX, Quat& outOffAxis) {
        q = q.Normalized();
        if (q.w < 0.0f) q = {-q.w, -q.x, -q.y, -q.z};
        const float lenX = std::sqrt(q.w * q.w + q.x * q.x);
        outFlexX = (lenX > 1e-5f) ? Quat(q.w / lenX, q.x / lenX, 0.0f, 0.0f) : Quat::Identity();
        outAngleX = 2.0f * std::atan2(outFlexX.x, outFlexX.w);
        outOffAxis = (outFlexX.Conjugate() * q).Normalized();
        if (outOffAxis.w < 0.0f) outOffAxis = {-outOffAxis.w, -outOffAxis.x, -outOffAxis.y, -outOffAxis.z};
    };
    auto clampQuatAngle = [](Quat q, float maxRad) -> Quat {
        if (q.w < 0.0f) q = {-q.w, -q.x, -q.y, -q.z};
        const float sinHalf = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
        if (sinHalf < 1e-5f) return Quat::Identity();
        const float angle = 2.0f * std::atan2(sinHalf, q.w);
        if (angle <= maxRad) return q;
        const float half = maxRad * 0.5f;
        const float s = std::sin(half) / sinHalf;
        return Quat(std::cos(half), q.x * s, q.y * s, q.z * s).Normalized();
    };

    for (int n : m_VrmNodeOrder) {
        const VrmSkeletonNode& vn = m_VrmNodes[n];
        const int par = vn.Parent;
        bool hasAnim = false;
        Mat4 animM = Mat4::Identity();
        if (!vn.MappedMannyBone.empty()) {
            auto it = boneGlobals->find(vn.MappedMannyBone);
            if (it != boneGlobals->end()) {
                animM = it->second;
                hasAnim = true;
            }
        }

        if (hasAnim) {
            const Quat rAnim = QuatFromMat4(animM);
            Quat rRef = rAnim;
            if (refBoneGlobals) {
                auto rit = refBoneGlobals->find(vn.MappedMannyBone);
                if (rit != refBoneGlobals->end()) {
                    rRef = QuatFromMat4(rit->second);
                }
            }
            const Quat deltaSrc = (rAnim * rRef.Conjugate()).Normalized();
            const Quat deltaVrm = m_FacesPositiveZ ? (Q180 * deltaSrc * Q180Conj).Normalized() : deltaSrc;
            Quat targetWorldRot = (deltaVrm * vn.BindAlignFix * vn.BindWorldRot).Normalized();

            // Biomechanical anime locomotion polish:
            // Preserve 100% pelvis-yaw counter-rotation on UpperLeg (so planted feet NEVER swivel sideways
            // with hip twist like roller skates!), while gently taming outward lateral thigh splay.
            if (par >= 0 && static_cast<size_t>(par) < nodeCount && vn.Role != VrmRetargetRole::Generic) {
                if (vn.Role == VrmRetargetRole::UpperLegL || vn.Role == VrmRetargetRole::UpperLegR) {
                    const Vec3 curDir = targetWorldRot.Rotate({0.0f, -1.0f, 0.0f}).Normalized();
                    const float clampedX = std::clamp(curDir.x * 0.38f, -0.14f, 0.14f);
                    const float remSq = std::max(1e-4f, 1.0f - clampedX * clampedX);
                    const float yzLen = std::sqrt(curDir.y * curDir.y + curDir.z * curDir.z);
                    if (yzLen > 0.15f) {
                        const float k = std::sqrt(remSq) / yzLen;
                        const Vec3 cleanDir{clampedX, curDir.y * k, curDir.z * k};
                        const Quat splayFix = ShortestArcQuat(curDir, cleanDir);
                        targetWorldRot = (splayFix * targetWorldRot).Normalized();
                    }
                } else if (vn.Role == VrmRetargetRole::LowerLegL || vn.Role == VrmRetargetRole::LowerLegR) {
                    const Quat localDelta = (worldRot[par].Conjugate() * targetWorldRot * vn.BindRelRotFromParent.Conjugate()).Normalized();
                    Quat qFlexX = Quat::Identity(), qOffAxis = Quat::Identity();
                    float angX = 0.0f;
                    decomposeSwingTwistX(localDelta, qFlexX, angX, qOffAxis);
                    const float clampedKnee = m_FacesPositiveZ ? std::clamp(angX, 0.0f, 1.78f) : std::clamp(angX, -1.78f, 0.0f);
                    const Quat cleanFlex = Quat::FromAxisAngle({1.0f, 0.0f, 0.0f}, clampedKnee);
                    const Quat cleanOff = clampQuatAngle(Quat::Slerp(Quat::Identity(), qOffAxis, 0.08f), 0.04f);
                    targetWorldRot = (worldRot[par] * cleanFlex * cleanOff * vn.BindRelRotFromParent).Normalized();
                } else if (vn.Role == VrmRetargetRole::FootL || vn.Role == VrmRetargetRole::FootR) {
                    const Quat localDelta = (worldRot[par].Conjugate() * targetWorldRot * vn.BindRelRotFromParent.Conjugate()).Normalized();
                    Quat qFlexX = Quat::Identity(), qOffAxis = Quat::Identity();
                    float angX = 0.0f;
                    decomposeSwingTwistX(localDelta, qFlexX, angX, qOffAxis);
                    const Quat cleanOff = clampQuatAngle(Quat::Slerp(Quat::Identity(), qOffAxis, 0.35f), 0.16f);
                    targetWorldRot = (worldRot[par] * qFlexX * cleanOff * vn.BindRelRotFromParent).Normalized();
                } else if (!m_VrmHasBellSkirt && (vn.Role == VrmRetargetRole::UpperArmL || vn.Role == VrmRetargetRole::UpperArmR)) {
                    const bool isLeft = (vn.Role == VrmRetargetRole::UpperArmL);
                    const float signX = (isLeft ? 1.0f : -1.0f) * (m_FacesPositiveZ ? 1.0f : -1.0f);
                    const Vec3 armDir = targetWorldRot.Rotate({signX, 0.0f, 0.0f});
                    if (armDir.y < -0.15f) {
                        // Gently soften wide male elbow flare inward during run/walk/idle without affecting overhead reach
                        const Quat inwardTuck = Quat::FromAxisAngle({0.0f, 0.0f, 1.0f}, isLeft ? -0.06f : 0.06f);
                        targetWorldRot = (inwardTuck * targetWorldRot).Normalized();
                    }
                }
            }

            worldRot[n] = targetWorldRot;

            if (n == m_VrmHipsNode) {
                Vec3 dp = animPelvisPos - refPelvisPos;
                if (m_FacesPositiveZ) dp = {-dp.x, dp.y, -dp.z};
                worldPos[n] = vn.BindWorldPos + dp * hipsScale;
            } else if (par >= 0 && static_cast<size_t>(par) < nodeCount) {
                worldPos[n] = worldPos[par] + worldRot[par].Rotate(vn.BindOffsetFromParent);
            } else {
                worldPos[n] = vn.BindWorldPos;
            }
        } else {
            Quat relRot = vn.BindRelRotFromParent;
            if (vn.IsFingerProxOrMid) {
                relRot = (relRot * Quat::FromEuler(0.0f, 0.0f, vn.IsLeftFinger ? -0.18f : 0.18f)).Normalized();
            }
            if (par >= 0 && static_cast<size_t>(par) < nodeCount) {
                if (vn.Role == VrmRetargetRole::SkirtLeg || vn.Role == VrmRetargetRole::CoatSkirt) {
                    const float rotFollow = (vn.Role == VrmRetargetRole::SkirtLeg) ? 0.36f : 0.12f;
                    const float posFollow = (vn.Role == VrmRetargetRole::SkirtLeg) ? 0.45f : 0.25f;
                    const Quat hipsAnchorRot = (worldRot[m_VrmHipsNode] * vn.BindRelRotFromHips).Normalized();
                    const Quat legFollowRot  = (worldRot[par] * relRot).Normalized();
                    worldRot[n] = Quat::Slerp(hipsAnchorRot, legFollowRot, rotFollow).Normalized();
                    const Vec3 hipsAnchorPos = worldPos[m_VrmHipsNode] + worldRot[m_VrmHipsNode].Rotate(vn.BindOffsetFromHips);
                    const Vec3 legFollowPos  = worldPos[par] + worldRot[par].Rotate(vn.BindOffsetFromParent);
                    worldPos[n] = hipsAnchorPos * (1.0f - posFollow) + legFollowPos * posFollow;
                } else {
                    worldRot[n] = (worldRot[par] * relRot).Normalized();
                    worldPos[n] = worldPos[par] + worldRot[par].Rotate(vn.BindOffsetFromParent);
                }
            } else {
                worldRot[n] = vn.BindWorldRot;
                worldPos[n] = vn.BindWorldPos;
            }
        }
    }

    // Bell-Skirt / Dress Arm & Hand Clearance Pass:
    // Prevents elbows, forearms, hands, and fingertips from clipping into wide flared anime dresses
    // during Idle, Walk, Run, Sprint, and Jump, while keeping arms graceful and natural.
    if (m_VrmHasBellSkirt && m_VrmHipsNode >= 0 && static_cast<size_t>(m_VrmHipsNode) < nodeCount) {
        const Vec3 hipsPos = worldPos[m_VrmHipsNode];
        auto skirtEnvelopeRadius = [](float dropBelowHips) -> float {
            if (dropBelowHips < -0.15f || dropBelowHips > 0.48f) return 0.0f;
            const float t = std::clamp((dropBelowHips + 0.14f) / 0.38f, 0.0f, 1.0f);
            float r = 0.140f + 0.242f * std::pow(t, 0.88f);
            if (dropBelowHips > 0.36f) {
                const float fade = std::clamp(1.0f - (dropBelowHips - 0.36f) / 0.12f, 0.0f, 1.0f);
                r *= fade;
            }
            return r;
        };

        const float leftSign = m_FacesPositiveZ ? 1.0f : -1.0f;
        bool armAdjusted[2] = {false, false};
        for (int s = 0; s < 2; ++s) {
            const int iU = m_VrmArmUpper[s];
            const int iL = m_VrmArmLower[s];
            const int iH = m_VrmArmHand[s];
            if (iU < 0 || iL < 0 || iH < 0 ||
                static_cast<size_t>(iU) >= nodeCount ||
                static_cast<size_t>(iL) >= nodeCount ||
                static_cast<size_t>(iH) >= nodeCount) continue;

            const float sideSign = (s == 0 ? 1.0f : -1.0f) * leftSign;
            const Vec3 shoulder = worldPos[iU];
            Vec3 elbow = worldPos[iL];
            Vec3 hand  = worldPos[iH];
            Vec3 foreDir = hand - elbow;
            foreDir = (foreDir.LengthSquared() > 1e-6f) ? foreDir.Normalized() : Vec3{0.0f, -1.0f, 0.0f};
            Vec3 tip = hand + foreDir * 0.08f;

            struct ArmSample { Vec3 pos; float pad; };
            const ArmSample samples[4] = {
                {elbow, 0.042f},
                {(elbow + hand) * 0.5f, 0.046f},
                {hand, 0.052f},
                {tip, 0.044f}
            };

            Quat bestUpperFix = Quat::Identity();
            float bestUpperAng = 0.0f;
            for (const auto& sp : samples) {
                const float drop = hipsPos.y - sp.pos.y;
                const float envR = skirtEnvelopeRadius(drop);
                if (envR <= 0.0f) continue;
                const float reqR = envR + sp.pad;
                const Vec3 relXZ{sp.pos.x - hipsPos.x, 0.0f, sp.pos.z - hipsPos.z};
                const float curR = relXZ.Length();
                if (curR < reqR) {
                    Vec3 outDir = relXZ + Vec3{sideSign * 0.22f, 0.0f, 0.0f};
                    outDir.y = 0.0f;
                    outDir = (outDir.LengthSquared() > 1e-6f) ? outDir.Normalized() : Vec3{sideSign, 0.0f, 0.0f};
                    const Vec3 tgtPos{hipsPos.x + outDir.x * reqR, sp.pos.y, hipsPos.z + outDir.z * reqR};
                    const Vec3 vOldRaw = sp.pos - shoulder;
                    const Vec3 vNewRaw = tgtPos - shoulder;
                    if (vOldRaw.LengthSquared() < 1e-6f || vNewRaw.LengthSquared() < 1e-6f) continue;
                    const Vec3 vOld = vOldRaw.Normalized();
                    const Vec3 vNew = vNewRaw.Normalized();
                    const float ang = std::acos(std::clamp(Vec3::Dot(vOld, vNew), -1.0f, 1.0f));
                    if (ang > bestUpperAng) {
                        bestUpperAng = ang;
                        bestUpperFix = clampQuatAngle(ShortestArcQuat(vOld, vNew), 0.72f);
                    }
                }
            }

            if (bestUpperAng > 1e-4f) {
                worldRot[iU] = (bestUpperFix * worldRot[iU]).Normalized();
                worldRot[iL] = (bestUpperFix * worldRot[iL]).Normalized();
                worldRot[iH] = (bestUpperFix * worldRot[iH]).Normalized();
                worldPos[iL] = (m_VrmNodes[iL].Parent == iU)
                    ? (shoulder + worldRot[iU].Rotate(m_VrmNodes[iL].BindOffsetFromParent))
                    : (shoulder + bestUpperFix.Rotate(elbow - shoulder));
                worldPos[iH] = (m_VrmNodes[iH].Parent == iL)
                    ? (worldPos[iL] + worldRot[iL].Rotate(m_VrmNodes[iH].BindOffsetFromParent))
                    : (shoulder + bestUpperFix.Rotate(hand - shoulder));
                armAdjusted[s] = true;
            }

            // Secondary forearm clearance pass if elbow flexion still angles hand/fingertips into the flared hem
            elbow = worldPos[iL];
            hand  = worldPos[iH];
            foreDir = hand - elbow;
            foreDir = (foreDir.LengthSquared() > 1e-6f) ? foreDir.Normalized() : Vec3{0.0f, -1.0f, 0.0f};
            tip = hand + foreDir * 0.08f;

            const ArmSample lowerSamples[2] = { {hand, 0.048f}, {tip, 0.040f} };
            Quat bestLowerFix = Quat::Identity();
            float bestLowerAng = 0.0f;
            for (const auto& sp : lowerSamples) {
                const float drop = hipsPos.y - sp.pos.y;
                const float envR = skirtEnvelopeRadius(drop);
                if (envR <= 0.0f) continue;
                const float reqR = envR + sp.pad;
                const Vec3 relXZ{sp.pos.x - hipsPos.x, 0.0f, sp.pos.z - hipsPos.z};
                const float curR = relXZ.Length();
                if (curR < reqR) {
                    Vec3 outDir = relXZ + Vec3{sideSign * 0.25f, 0.0f, 0.0f};
                    outDir.y = 0.0f;
                    outDir = (outDir.LengthSquared() > 1e-6f) ? outDir.Normalized() : Vec3{sideSign, 0.0f, 0.0f};
                    const Vec3 tgtPos{hipsPos.x + outDir.x * reqR, sp.pos.y, hipsPos.z + outDir.z * reqR};
                    const Vec3 vOldRaw = sp.pos - elbow;
                    const Vec3 vNewRaw = tgtPos - elbow;
                    if (vOldRaw.LengthSquared() < 1e-6f || vNewRaw.LengthSquared() < 1e-6f) continue;
                    const Vec3 vOld = vOldRaw.Normalized();
                    const Vec3 vNew = vNewRaw.Normalized();
                    const float ang = std::acos(std::clamp(Vec3::Dot(vOld, vNew), -1.0f, 1.0f));
                    if (ang > bestLowerAng) {
                        bestLowerAng = ang;
                        bestLowerFix = clampQuatAngle(ShortestArcQuat(vOld, vNew), 0.45f);
                    }
                }
            }

            if (bestLowerAng > 1e-4f) {
                worldRot[iL] = (bestLowerFix * worldRot[iL]).Normalized();
                worldRot[iH] = (bestLowerFix * worldRot[iH]).Normalized();
                worldPos[iH] = (m_VrmNodes[iH].Parent == iL)
                    ? (elbow + worldRot[iL].Rotate(m_VrmNodes[iH].BindOffsetFromParent))
                    : (elbow + bestLowerFix.Rotate(hand - elbow));
                armAdjusted[s] = true;
            }
        }

        if (armAdjusted[0] || armAdjusted[1]) {
            std::vector<uint8_t> armDirty(nodeCount, 0);
            for (int s = 0; s < 2; ++s) {
                if (!armAdjusted[s]) continue;
                armDirty[m_VrmArmUpper[s]] = 1;
                armDirty[m_VrmArmLower[s]] = 1;
                armDirty[m_VrmArmHand[s]]  = 1;
            }
            for (int n : m_VrmNodeOrder) {
                if (armDirty[n]) continue;
                const VrmSkeletonNode& vn = m_VrmNodes[n];
                const int par = vn.Parent;
                if (par >= 0 && static_cast<size_t>(par) < nodeCount && armDirty[par]) {
                    armDirty[n] = 1;
                    Quat relRot = vn.BindRelRotFromParent;
                    if (vn.IsFingerProxOrMid) {
                        relRot = (relRot * Quat::FromEuler(0.0f, 0.0f, vn.IsLeftFinger ? -0.18f : 0.18f)).Normalized();
                    }
                    worldRot[n] = (worldRot[par] * relRot).Normalized();
                    worldPos[n] = worldPos[par] + worldRot[par].Rotate(vn.BindOffsetFromParent);
                }
            }
        }
    }

    // World-Space Two-Bone VRM Foot-Lock & Grounding IK:
    // Compensates for stylized anime thigh/shin proportions directly on the VRM leg chain so planted boots
    // stay 100% glued to the exact floor tile during walk/run/sprint/idle (zero roller-skate sliding).
    if (footLockCtx && m_VrmLegHip[0] >= 0 && m_VrmLegKnee[0] >= 0 && m_VrmLegFoot[0] >= 0 &&
        m_VrmLegHip[1] >= 0 && m_VrmLegKnee[1] >= 0 && m_VrmLegFoot[1] >= 0) {
        const VrmFootLockContext& ctx = *footLockCtx;
        const float dt = std::clamp(ctx.DeltaTime, 1e-4f, 0.05f);
        const float wScale = std::max(ctx.WorldScale, 0.05f);
        const float invScale = 1.0f / wScale;

        auto modelToWorld = [&](const Vec3& pM) -> Vec3 {
            const Vec3 s{pM.x * wScale, (pM.y - ctx.BoundsMinY) * wScale, pM.z * wScale};
            return ctx.RootWorldPos + RotateY(s, ctx.RootYawRad);
        };
        auto worldToModel = [&](const Vec3& pW) -> Vec3 {
            const Vec3 u = RotateY(pW - ctx.RootWorldPos, -ctx.RootYawRad);
            return {u.x * invScale, u.y * invScale + ctx.BoundsMinY, u.z * invScale};
        };

        if (ctx.Reset || !ctx.IsGrounded) {
            for (int s = 0; s < 2; ++s) {
                m_VrmFootState[s].Locked = false;
                if (ctx.Reset) {
                    m_VrmFootState[s].LockWeight = 0.0f;
                    m_VrmFootState[s].HasPrev = false;
                } else {
                    const float kRel = 1.0f - std::exp(-28.0f * dt);
                    m_VrmFootState[s].LockWeight += (0.0f - m_VrmFootState[s].LockWeight) * kRel;
                }
            }
            const float kDrop = 1.0f - std::exp(-16.0f * dt);
            m_VrmPelvisDropSmooth += (0.0f - m_VrmPelvisDropSmooth) * kDrop;
        } else {
            const bool hints[2] = {ctx.LeftPlantedHint, ctx.RightPlantedHint};
            const float grounds[2] = {ctx.LeftGroundY, ctx.RightGroundY};
            Vec3 targetFootM[2]{};
            bool applyLegIK[2] = {false, false};
            float legLen[2] = {0.0f, 0.0f};
            float l1[2] = {0.0f, 0.0f};
            float l2[2] = {0.0f, 0.0f};

            for (int s = 0; s < 2; ++s) {
                const int iH = m_VrmLegHip[s], iK = m_VrmLegKnee[s], iF = m_VrmLegFoot[s];
                l1[s] = (m_VrmNodes[iK].BindWorldPos - m_VrmNodes[iH].BindWorldPos).Length();
                l2[s] = (m_VrmNodes[iF].BindWorldPos - m_VrmNodes[iK].BindWorldPos).Length();
                legLen[s] = l1[s] + l2[s];

                const float soleHeightM = std::max(0.02f, m_VrmNodes[iF].BindWorldPos.y - ctx.BoundsMinY);
                const float soleHeightW = soleHeightM * wScale;
                const Vec3 fkFootW = modelToWorld(worldPos[iF]);
                const float groundAnkleW = grounds[s] + soleHeightW;
                float clearanceW = fkFootW.y - groundAnkleW;
                const int iT = m_VrmLegToe[s];
                if (iT >= 0 && static_cast<size_t>(iT) < nodeCount) {
                    const float toeSoleW = std::max(0.012f, m_VrmNodes[iT].BindWorldPos.y - ctx.BoundsMinY) * wScale;
                    const Vec3 fkToeW = modelToWorld(worldPos[iT]);
                    clearanceW = std::min(clearanceW, fkToeW.y - (grounds[s] + toeSoleW));
                }

                VrmFootLockState& st = m_VrmFootState[s];
                const Vec3 fkVelW = st.HasPrev ? (fkFootW - st.PrevFkWorldPos) * (1.0f / dt) : Vec3{0.0f, 0.0f, 0.0f};
                st.PrevFkWorldPos = fkFootW;
                st.HasPrev = true;

                // Engage stance pin on foot strike (either Motorica contact hint or boot heel/forefoot touching floor)
                const bool lowFoot = (clearanceW < 0.058f);
                if (!st.Locked) {
                    if ((hints[s] && clearanceW < 0.090f && fkVelW.y < 0.65f) ||
                        (lowFoot && fkVelW.y < 0.45f && st.LockWeight < 0.28f)) {
                        st.Locked = true;
                        st.PinnedWorldPos = {fkFootW.x, groundAnkleW, fkFootW.z};
                        // On the exact touchdown frame PinnedWorldPos.xz == fkFootW.xz (zero visual pop),
                        // so pre-arm LockWeight to hold the boot solid from the very next frame of a fast run stride.
                        st.LockWeight = std::max(st.LockWeight, 0.88f);
                    }
                } else {
                    const float dx = fkFootW.x - st.PinnedWorldPos.x;
                    const float dz = fkFootW.z - st.PinnedWorldPos.z;
                    const float horizDrift = std::sqrt(dx * dx + dz * dz);
                    // Release cleanly on heel/toe lift into swing phase or if leg reaches max comfortable stride extension
                    if (clearanceW > 0.082f || fkVelW.y > 0.85f ||
                        (!hints[s] && clearanceW > 0.052f && fkVelW.y > 0.25f) ||
                        horizDrift > 0.36f) {
                        st.Locked = false;
                    } else {
                        st.PinnedWorldPos.y = groundAnkleW;
                    }
                }

                const float blendRate = st.Locked ? 45.0f : 22.0f;
                const float alpha = 1.0f - std::exp(-blendRate * dt);
                st.LockWeight += ((st.Locked ? 1.0f : 0.0f) - st.LockWeight) * alpha;

                Vec3 desiredW = fkFootW;
                if (st.LockWeight > 0.002f) {
                    Vec3 pinDelta{st.PinnedWorldPos.x - fkFootW.x, 0.0f, st.PinnedWorldPos.z - fkFootW.z};
                    const float pinLen = std::sqrt(pinDelta.x * pinDelta.x + pinDelta.z * pinDelta.z);
                    const float maxPin = 0.26f;
                    if (pinLen > maxPin) {
                        pinDelta = pinDelta * (maxPin / pinLen);
                    }
                    desiredW.x = fkFootW.x + pinDelta.x * st.LockWeight;
                    desiredW.z = fkFootW.z + pinDelta.z * st.LockWeight;
                    // Smoothly plant ankle onto exact ground level during stance, never sinking below floor
                    const float stanceFloorW = std::max(groundAnkleW, fkFootW.y);
                    desiredW.y = fkFootW.y + (groundAnkleW - fkFootW.y) * st.LockWeight;
                    if (desiredW.y < groundAnkleW) desiredW.y = stanceFloorW;
                    applyLegIK[s] = true;
                } else if (fkFootW.y < groundAnkleW) {
                    // Anti-penetration guard even during swing
                    desiredW.y = groundAnkleW;
                    applyLegIK[s] = true;
                }

                targetFootM[s] = worldToModel(desiredW);
            }

            // Compute subtle pelvis drop if either pinned foot exceeds comfortable leg extension
            float neededDropM = 0.0f;
            for (int s = 0; s < 2; ++s) {
                if (!applyLegIK[s]) continue;
                const int iH = m_VrmLegHip[s];
                const Vec3 d = targetFootM[s] - worldPos[iH];
                const float maxReach = legLen[s] * 0.985f;
                const float dist = d.Length();
                if (dist > maxReach) {
                    const float hSq = d.x * d.x + d.z * d.z;
                    const float maxVert = std::sqrt(std::max(0.0f, maxReach * maxReach - hSq));
                    const float curVert = std::max(0.0f, worldPos[iH].y - targetFootM[s].y);
                    neededDropM = std::max(neededDropM, std::clamp(curVert - maxVert, 0.0f, 0.075f));
                }
            }
            const float dropRate = (neededDropM > m_VrmPelvisDropSmooth) ? 24.0f : 14.0f;
            m_VrmPelvisDropSmooth += (neededDropM - m_VrmPelvisDropSmooth) * (1.0f - std::exp(-dropRate * dt));
            if (m_VrmPelvisDropSmooth > 1e-4f) {
                for (int n : m_VrmNodeOrder) {
                    worldPos[n].y -= m_VrmPelvisDropSmooth;
                }
            }

            // Analytical 2-Bone Law-of-Cosines IK on each VRM leg with forward-facing sagittal knee pole
            const Vec3 charFwdM = m_FacesPositiveZ ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{0.0f, 0.0f, -1.0f};
            for (int s = 0; s < 2; ++s) {
                if (!applyLegIK[s]) continue;
                const int iH = m_VrmLegHip[s], iK = m_VrmLegKnee[s], iF = m_VrmLegFoot[s];
                const Vec3 hipP = worldPos[iH];
                const Vec3 kneeP = worldPos[iK];
                const Vec3 footP = worldPos[iF];
                const float len1 = l1[s], len2 = l2[s];
                if (len1 < 0.05f || len2 < 0.05f) continue;

                Vec3 toTgt = targetFootM[s] - hipP;
                float dist = toTgt.Length();
                const float minD = std::abs(len1 - len2) + 0.015f;
                const float maxD = (len1 + len2) * 0.992f;
                if (dist < 1e-5f) continue;
                const Vec3 axis = toTgt * (1.0f / dist);
                dist = std::clamp(dist, minD, maxD);
                const Vec3 clampedFoot = hipP + axis * dist;

                // Blend current FK knee hint with strict character-forward pole so knee ALWAYS bends forward cleanly
                const Vec3 fkMid = (hipP + footP) * 0.5f;
                Vec3 pole = (kneeP - fkMid) * 0.35f + charFwdM * 0.65f;
                pole = pole - axis * Vec3::Dot(pole, axis);
                if (pole.LengthSquared() < 1e-5f) {
                    pole = charFwdM - axis * Vec3::Dot(charFwdM, axis);
                }
                pole = pole.Normalized();

                const float cosA = std::clamp((len1 * len1 + dist * dist - len2 * len2) / (2.0f * len1 * dist), -1.0f, 1.0f);
                const float sinA = std::sqrt(std::max(0.0f, 1.0f - cosA * cosA));
                const Vec3 newKnee = hipP + (axis * cosA + pole * sinA) * len1;

                const Vec3 oldThighDir = (kneeP - hipP).Normalized();
                const Vec3 newThighDir = (newKnee - hipP).Normalized();
                const Quat dHip = ShortestArcQuat(oldThighDir, newThighDir);
                worldRot[iH] = (dHip * worldRot[iH]).Normalized();
                worldPos[iK] = hipP + worldRot[iH].Rotate(m_VrmNodes[iK].BindOffsetFromParent);

                const Vec3 oldShinAfterHip = dHip.Rotate((footP - kneeP).Normalized()).Normalized();
                const Vec3 newShinDir = (clampedFoot - worldPos[iK]).Normalized();
                const Quat dKnee = ShortestArcQuat(oldShinAfterHip, newShinDir);
                worldRot[iK] = (dKnee * dHip * worldRot[iK]).Normalized();
                worldPos[iF] = worldPos[iK] + worldRot[iK].Rotate(m_VrmNodes[iF].BindOffsetFromParent);

                // Keep foot/toe level and non-penetrating during grounded stance
                const int iT = m_VrmLegToe[s];
                if (iT >= 0 && static_cast<size_t>(iT) < nodeCount) {
                    const Vec3 toePos = worldPos[iF] + worldRot[iF].Rotate(m_VrmNodes[iT].BindOffsetFromParent);
                    const float toeMinY = worldToModel({0.0f, grounds[s] + std::max(0.015f, m_VrmNodes[iT].BindWorldPos.y - ctx.BoundsMinY) * wScale, 0.0f}).y;
                    if (toePos.y < toeMinY) {
                        const Vec3 curToeDir = (toePos - worldPos[iF]).Normalized();
                        Vec3 tgtToe = toePos;
                        tgtToe.y = toeMinY;
                        const Vec3 newToeDir = (tgtToe - worldPos[iF]).Normalized();
                        const Quat dFoot = ShortestArcQuat(curToeDir, newToeDir);
                        worldRot[iF] = (dFoot * worldRot[iF]).Normalized();
                    }
                }
            }

            // Re-propagate children of leg joints (ToeBase, SkirtLeg, CoatSkirt, boot accessories)
            if (applyLegIK[0] || applyLegIK[1]) {
                std::vector<uint8_t> legDirty(nodeCount, 0);
                for (int s = 0; s < 2; ++s) {
                    if (!applyLegIK[s]) continue;
                    legDirty[m_VrmLegHip[s]]  = 1;
                    legDirty[m_VrmLegKnee[s]] = 1;
                    legDirty[m_VrmLegFoot[s]] = 1;
                }
                for (int n : m_VrmNodeOrder) {
                    if (legDirty[n]) continue; // Already solved directly by 2-bone IK
                    const VrmSkeletonNode& vn = m_VrmNodes[n];
                    const int par = vn.Parent;
                    if (par >= 0 && static_cast<size_t>(par) < nodeCount && legDirty[par]) {
                        legDirty[n] = 1;
                        if (vn.Role == VrmRetargetRole::SkirtLeg || vn.Role == VrmRetargetRole::CoatSkirt) {
                            const float rotFollow = (vn.Role == VrmRetargetRole::SkirtLeg) ? 0.36f : 0.12f;
                            const float posFollow = (vn.Role == VrmRetargetRole::SkirtLeg) ? 0.45f : 0.25f;
                            const Quat hipsAnchorRot = (worldRot[m_VrmHipsNode] * vn.BindRelRotFromHips).Normalized();
                            const Quat legFollowRot  = (worldRot[par] * vn.BindRelRotFromParent).Normalized();
                            worldRot[n] = Quat::Slerp(hipsAnchorRot, legFollowRot, rotFollow).Normalized();
                            const Vec3 hipsAnchorPos = worldPos[m_VrmHipsNode] + worldRot[m_VrmHipsNode].Rotate(vn.BindOffsetFromHips);
                            const Vec3 legFollowPos  = worldPos[par] + worldRot[par].Rotate(vn.BindOffsetFromParent);
                            worldPos[n] = hipsAnchorPos * (1.0f - posFollow) + legFollowPos * posFollow;
                        } else {
                            if (vn.MappedMannyBone.empty()) {
                                worldRot[n] = (worldRot[par] * vn.BindRelRotFromParent).Normalized();
                            }
                            worldPos[n] = worldPos[par] + worldRot[par].Rotate(vn.BindOffsetFromParent);
                        }
                    }
                }
            }
        }
    }

    // World-Space VRM 1.0 VRMC_springBone Physics (Hair, Dress/Skirt, Coat Hem, Fox Tail, Bust)
    if (!m_VrmSpringChains.empty()) {
        const float dt       = footLockCtx ? std::clamp(footLockCtx->DeltaTime, 1e-4f, 0.033f) : (1.0f / 60.0f);
        const float wScale   = footLockCtx ? std::max(footLockCtx->WorldScale, 0.05f) : 1.0f;
        const float invScale = 1.0f / wScale;
        const float boundsY  = footLockCtx ? footLockCtx->BoundsMinY : 0.0f;
        const Vec3  rootPos  = footLockCtx ? footLockCtx->RootWorldPos : Vec3{0.0f, 0.0f, 0.0f};
        const float rootYaw  = footLockCtx ? footLockCtx->RootYawRad : 0.0f;
        const bool  reqReset = footLockCtx ? footLockCtx->Reset : false;

        auto modelToWorldSB = [&](const Vec3& pM) -> Vec3 {
            const Vec3 s{pM.x * wScale, (pM.y - boundsY) * wScale, pM.z * wScale};
            return rootPos + RotateY(s, rootYaw);
        };
        auto worldToModelSB = [&](const Vec3& pW) -> Vec3 {
            const Vec3 u = RotateY(pW - rootPos, -rootYaw);
            return {u.x * invScale, u.y * invScale + boundsY, u.z * invScale};
        };

        const bool teleported = m_VrmHasPrevRoot && ((rootPos - m_VrmPrevRootWorldPos).Length() > 1.5f);
        const bool forceReset = reqReset || !m_VrmHasPrevRoot || teleported;
        m_VrmPrevRootWorldPos = rootPos;
        m_VrmHasPrevRoot = true;
        m_VrmSpringClock += dt;

        // Precompute collider shapes in world space once per frame
        struct WorldSpringCollider {
            Vec3  CenterW{0.0f, 0.0f, 0.0f};
            Vec3  TailW{0.0f, 0.0f, 0.0f};
            float RadiusW = 0.05f;
            bool  IsCapsule = false;
            bool  Valid = false;
        };
        std::vector<WorldSpringCollider> worldCols(m_VrmSpringColliders.size());
        for (size_t ci = 0; ci < m_VrmSpringColliders.size(); ++ci) {
            const VrmSpringCollider& c = m_VrmSpringColliders[ci];
            if (c.NodeIndex < 0 || static_cast<size_t>(c.NodeIndex) >= nodeCount) continue;
            WorldSpringCollider& wc = worldCols[ci];
            const Vec3 cPosM = worldPos[c.NodeIndex] + worldRot[c.NodeIndex].Rotate(c.Offset);
            wc.CenterW   = modelToWorldSB(cPosM);
            wc.RadiusW   = c.Radius * wScale;
            wc.IsCapsule = c.IsCapsule;
            if (c.IsCapsule) {
                const Vec3 tPosM = worldPos[c.NodeIndex] + worldRot[c.NodeIndex].Rotate(c.TailOffset);
                wc.TailW = modelToWorldSB(tPosM);
            }
            wc.Valid = true;
        }

        std::vector<uint8_t> springDirty(nodeCount, 0);
        const float step60 = dt * 60.0f;

        for (VrmSpringChain& chain : m_VrmSpringChains) {
            for (size_t j = 0; j < chain.Joints.size(); ++j) {
                VrmSpringJoint& jt = chain.Joints[j];
                const int node  = jt.NodeIndex;
                const int child = jt.ChildNodeIndex;
                if (node < 0 || child < 0 ||
                    static_cast<size_t>(node) >= nodeCount ||
                    static_cast<size_t>(child) >= nodeCount) continue;

                // Propagate from simulated parent joint along the chain
                if (j > 0) {
                    const int pNode = m_VrmNodes[node].Parent;
                    if (pNode >= 0 && static_cast<size_t>(pNode) < nodeCount) {
                        worldRot[node] = (worldRot[pNode] * m_VrmNodes[node].BindRelRotFromParent).Normalized();
                        worldPos[node] = worldPos[pNode] + worldRot[pNode].Rotate(m_VrmNodes[node].BindOffsetFromParent);
                    }
                }

                const Vec3 restTailM = worldPos[node] + worldRot[node].Rotate(m_VrmNodes[child].BindOffsetFromParent);
                const Vec3 headW     = modelToWorldSB(worldPos[node]);
                const Vec3 restTailW = modelToWorldSB(restTailM);
                const float lenW     = jt.BoneLength * wScale;
                if (lenW < 1e-4f) continue;

                if (!jt.Initialized || forceReset) {
                    jt.CurrTailWorld = restTailW;
                    jt.PrevTailWorld = restTailW;
                    jt.Initialized   = true;
                    continue;
                }

                Vec3 restDirW = restTailW - headW;
                const float restLen = restDirW.Length();
                if (restLen < 1e-5f) continue;
                restDirW = restDirW * (1.0f / restLen);

                // Framerate-independent Verlet inertia + gravity + soft sakura village breeze + restoring stiffness
                const float drag = std::clamp(jt.DragForce, 0.08f, 0.90f);
                const float velDamp = std::pow(1.0f - drag, step60);
                Vec3 vel = (jt.CurrTailWorld - jt.PrevTailWorld) * velDamp;
                const float maxDisp = lenW * 1.15f;
                const float velLen = vel.Length();
                if (velLen > maxDisp) vel = vel * (maxDisp / velLen);

                const Vec3 grav = jt.GravityDir * (jt.GravityPower * 9.81f * dt * dt * 0.55f);

                Vec3 breeze{0.0f, 0.0f, 0.0f};
                if (chain.WindScale > 1e-4f) {
                    const float wA = std::sin(m_VrmSpringClock * 2.35f + chain.PhaseOffset + static_cast<float>(j) * 0.72f);
                    const float wB = std::cos(m_VrmSpringClock * 1.48f + chain.PhaseOffset * 1.63f + static_cast<float>(j) * 0.48f);
                    breeze = Vec3{0.55f + 0.45f * wA, 0.10f * wB, 0.42f * wB} * (chain.WindScale * lenW * dt * 16.0f);
                }

                Vec3 nextTail = jt.CurrTailWorld + vel + grav + breeze;
                const float stiffAlpha = 1.0f - std::exp(-jt.Stiffness * 18.0f * dt);
                nextTail = nextTail + (restTailW - nextTail) * stiffAlpha;

                // Project onto bone length before collider test
                Vec3 dirW = nextTail - headW;
                dirW = (dirW.LengthSquared() > 1e-8f) ? dirW.Normalized() : restDirW;
                nextTail = headW + dirW * lenW;

                // Push out of VRM sphere & capsule colliders (Head, Neck, Chest, Arms, Thighs, Shins)
                const float hitRadW = jt.HitRadius * wScale;
                for (int colIdx : chain.ColliderIndices) {
                    if (colIdx < 0 || static_cast<size_t>(colIdx) >= worldCols.size()) continue;
                    const WorldSpringCollider& wc = worldCols[colIdx];
                    if (!wc.Valid) continue;

                    Vec3 colPt = wc.CenterW;
                    if (wc.IsCapsule) {
                        const Vec3 ab = wc.TailW - wc.CenterW;
                        const float abSq = ab.LengthSquared();
                        if (abSq > 1e-6f) {
                            const float tSeg = std::clamp(Vec3::Dot(nextTail - wc.CenterW, ab) / abSq, 0.0f, 1.0f);
                            colPt = wc.CenterW + ab * tSeg;
                        }
                    }

                    const Vec3 diff = nextTail - colPt;
                    const float minDist = wc.RadiusW + hitRadW;
                    const float distSq = diff.LengthSquared();
                    if (distSq < minDist * minDist) {
                        const Vec3 pushDir = (distSq > 1e-8f) ? (diff * (1.0f / std::sqrt(distSq))) : restDirW;
                        nextTail = colPt + pushDir * minDist;
                        Vec3 reDir = nextTail - headW;
                        if (reDir.LengthSquared() > 1e-8f) {
                            nextTail = headW + reDir.Normalized() * lenW;
                        }
                    }
                }

                // Final cone-angle clamp around restDirW so cloth/hair never folds inside-out
                dirW = nextTail - headW;
                dirW = (dirW.LengthSquared() > 1e-8f) ? dirW.Normalized() : restDirW;
                const float cosAng = std::clamp(Vec3::Dot(restDirW, dirW), -1.0f, 1.0f);
                const float ang = std::acos(cosAng);
                if (ang > chain.MaxAngleRad && ang > 1e-4f) {
                    Vec3 perp = dirW - restDirW * cosAng;
                    if (perp.LengthSquared() > 1e-8f) {
                        perp = perp.Normalized();
                        dirW = (restDirW * std::cos(chain.MaxAngleRad) + perp * std::sin(chain.MaxAngleRad)).Normalized();
                    }
                }
                nextTail = headW + dirW * lenW;

                if (!std::isfinite(nextTail.x) || !std::isfinite(nextTail.y) || !std::isfinite(nextTail.z)) {
                    nextTail = restTailW;
                }

                jt.PrevTailWorld = jt.CurrTailWorld;
                jt.CurrTailWorld = nextTail;

                const Vec3 newTailM = worldToModelSB(nextTail);
                const Vec3 oldDirRaw = restTailM - worldPos[node];
                const Vec3 newDirRaw = newTailM - worldPos[node];
                if (oldDirRaw.LengthSquared() > 1e-8f && newDirRaw.LengthSquared() > 1e-8f) {
                    const Quat dSim = ShortestArcQuat(oldDirRaw.Normalized(), newDirRaw.Normalized());
                    worldRot[node] = (dSim * worldRot[node]).Normalized();
                    worldPos[child] = worldPos[node] + worldRot[node].Rotate(m_VrmNodes[child].BindOffsetFromParent);
                    worldRot[child] = (worldRot[node] * m_VrmNodes[child].BindRelRotFromParent).Normalized();
                    springDirty[node] = 1;
                    springDirty[child] = 1;
                }
            }
        }

        // Propagate any unsimulated leaf accessories attached below simulated SpringBone tips
        for (int n : m_VrmNodeOrder) {
            if (springDirty[n]) continue;
            const VrmSkeletonNode& vn = m_VrmNodes[n];
            const int par = vn.Parent;
            if (par >= 0 && static_cast<size_t>(par) < nodeCount && springDirty[par]) {
                springDirty[n] = 1;
                worldRot[n] = (worldRot[par] * vn.BindRelRotFromParent).Normalized();
                worldPos[n] = worldPos[par] + worldRot[par].Rotate(vn.BindOffsetFromParent);
            }
        }
    }

    for (int n : m_VrmNodeOrder) {
        const VrmSkeletonNode& vn = m_VrmNodes[n];
        if (!vn.Name.empty()) {
            m_EvaluatedNodeTransforms[vn.Name] = Mat4::Translation(worldPos[n]) * worldRot[n].ToMat4();
        }
    }

    auto setAlias = [&](const char* aliasName, const char* mannyName) {
        for (int n : m_VrmNodeOrder) {
            if (m_VrmNodes[n].MappedMannyBone == mannyName) {
                m_EvaluatedNodeTransforms[aliasName] = Mat4::Translation(worldPos[n]) * worldRot[n].ToMat4();
                return;
            }
        }
    };
    setAlias("pelvis", "pelvis");
    setAlias("head",   "head");
    setAlias("hand_l", "hand_l");
    setAlias("hand_r", "hand_r");

    const bool hasGL = (glfwGetCurrentContext() != nullptr && glActiveTexture != nullptr && glBindTexture != nullptr && glTexSubImage2D != nullptr);
    bool updated = false;
    for (size_t si = 0; si < m_Submeshes.size(); ++si) {
        Submesh& sub = m_Submeshes[si];
        if (sub.SkinClusterCount == 0) continue;
        const int skinIdx = (si < m_VrmSubmeshSkin.size() && m_VrmSubmeshSkin[si] >= 0) ? m_VrmSubmeshSkin[si] : 0;
        if (skinIdx < 0 || static_cast<size_t>(skinIdx) >= m_VrmSkins.size()) continue;
        const VrmSkinBinding& sk = m_VrmSkins[skinIdx];
        const size_t count = std::min(sub.SkinClusterCount, sk.JointNodeIndices.size());

        Mat4 meshInvWorld = Mat4::Identity();
        if (sk.MeshNodeIndex >= 0 && static_cast<size_t>(sk.MeshNodeIndex) < nodeCount) {
            meshInvWorld = (Mat4::Translation(worldPos[sk.MeshNodeIndex]) * worldRot[sk.MeshNodeIndex].ToMat4()).Inverse();
        }

        for (size_t j = 0; j < count; ++j) {
            const int jNode = sk.JointNodeIndices[j];
            Mat4 skinMat = Mat4::Identity();
            if (jNode >= 0 && static_cast<size_t>(jNode) < nodeCount) {
                const Mat4 jWorld = Mat4::Translation(worldPos[jNode]) * worldRot[jNode].ToMat4();
                skinMat = meshInvWorld * jWorld * sk.InverseBindMatrices[j];
            }
            std::memcpy(&sub.SkinMatrixData[j * 16], skinMat.m, 16 * sizeof(float));
        }

        if (hasGL && sub.SkinMatrixTexture != 0) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, sub.SkinMatrixTexture);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 4, static_cast<GLsizei>(sub.SkinClusterCount),
                            GL_RGBA, GL_FLOAT, sub.SkinMatrixData.data());
        }
        updated = true;
    }
    if (hasGL) {
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    return updated;
}

bool Model::UploadSkinningPalette(const std::vector<Mat4>& palette,
                                  const std::unordered_map<std::string, Mat4>* boneGlobals,
                                  const std::unordered_map<std::string, Mat4>* refBoneGlobals,
                                  const VrmFootLockContext* footLockCtx) {
    if (!m_Loaded) return false;
    m_LastAppliedPoseData.clear();
    if (m_IsVRMModel && boneGlobals && !boneGlobals->empty()) {
        return RetargetVrmFromBoneGlobals(boneGlobals, refBoneGlobals, footLockCtx);
    }
    if (palette.empty()) return false;
    if (boneGlobals && !boneGlobals->empty()) {
        m_EvaluatedNodeTransforms = *boneGlobals;
    }

    const bool hasGL = (glfwGetCurrentContext() != nullptr && glActiveTexture != nullptr && glBindTexture != nullptr && glTexSubImage2D != nullptr);
    bool updated = false;
    for (Submesh& sub : m_Submeshes) {
        if (sub.SkinClusterCount == 0 || (hasGL && sub.SkinMatrixTexture == 0)) continue;
        const size_t count = std::min(sub.SkinClusterCount, palette.size());
        for (size_t b = 0; b < count; ++b) {
            std::memcpy(&sub.SkinMatrixData[b * 16], palette[b].m, 16 * sizeof(float));
        }
        if (hasGL && sub.SkinMatrixTexture != 0) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, sub.SkinMatrixTexture);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 4, static_cast<GLsizei>(sub.SkinClusterCount),
                            GL_RGBA, GL_FLOAT, sub.SkinMatrixData.data());
        }
        updated = true;
    }
    if (hasGL) {
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    return updated;
}

bool Model::SetPoseNodeRotation(AnimPose& pose, int nodeIndex, const Quat& rot) {
    if (nodeIndex < 0 || !pose.Valid()) return false;
    const size_t o = static_cast<size_t>(nodeIndex) * 10;
    if (o + 6 >= pose.Data.size()) return false;
    pose.Data[o + 3] = rot.x;
    pose.Data[o + 4] = rot.y;
    pose.Data[o + 5] = rot.z;
    pose.Data[o + 6] = rot.w;
    return true;
}

bool Model::SetPoseNodeTranslation(AnimPose& pose, int nodeIndex, const Vec3& pos) {
    if (nodeIndex < 0 || !pose.Valid()) return false;
    const size_t o = static_cast<size_t>(nodeIndex) * 10;
    if (o + 2 >= pose.Data.size()) return false;
    pose.Data[o + 0] = pos.x;
    pose.Data[o + 1] = pos.y;
    pose.Data[o + 2] = pos.z;
    return true;
}

Quat Model::GetPoseNodeRotation(const AnimPose& pose, int nodeIndex) noexcept {
    if (nodeIndex < 0 || !pose.Valid()) return Quat::Identity();
    const size_t o = static_cast<size_t>(nodeIndex) * 10;
    if (o + 6 >= pose.Data.size()) return Quat::Identity();
    return Quat(pose.Data[o + 6], pose.Data[o + 3], pose.Data[o + 4], pose.Data[o + 5]).Normalized();
}

Vec3 Model::GetPoseNodeTranslation(const AnimPose& pose, int nodeIndex) noexcept {
    if (nodeIndex < 0 || !pose.Valid()) return {0.0f, 0.0f, 0.0f};
    const size_t o = static_cast<size_t>(nodeIndex) * 10;
    if (o + 2 >= pose.Data.size()) return {0.0f, 0.0f, 0.0f};
    return {pose.Data[o + 0], pose.Data[o + 1], pose.Data[o + 2]};
}

bool Model::SaveToHMesh(const std::string& hmeshPath, uint64_t srcSize, int64_t srcMtime) const {
    if (!m_Loaded || m_Submeshes.empty()) return false;
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path outP(hmeshPath);
    if (outP.has_parent_path()) fs::create_directories(outP.parent_path(), ec);

    std::ofstream out(hmeshPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;

    out.write(kHMeshMagic, 4);
    out.write(reinterpret_cast<const char*>(&kHMeshVersion), sizeof(kHMeshVersion));
    out.write(reinterpret_cast<const char*>(&srcSize), sizeof(srcSize));
    out.write(reinterpret_cast<const char*>(&srcMtime), sizeof(srcMtime));
    out.write(reinterpret_cast<const char*>(&m_BoundingBox), sizeof(m_BoundingBox));
    const uint8_t posZ = m_FacesPositiveZ ? 1u : 0u;
    out.write(reinterpret_cast<const char*>(&posZ), sizeof(posZ));

    const std::string modelAlb = m_AlbedoMap ? m_AlbedoMap->GetFilePath() : m_CachedAlbedoPath;
    const std::string modelNrm = m_NormalMap ? m_NormalMap->GetFilePath() : m_CachedNormalPath;
    const std::string modelOrm = m_RoughnessMap ? m_RoughnessMap->GetFilePath() : m_CachedORMPath;
    WriteStr(out, modelAlb);
    WriteStr(out, modelNrm);
    WriteStr(out, modelOrm);

    const uint32_t morphCount = static_cast<uint32_t>(m_MorphTargetNames.size());
    out.write(reinterpret_cast<const char*>(&morphCount), sizeof(morphCount));
    for (size_t i = 0; i < m_MorphTargetNames.size(); ++i) {
        WriteStr(out, m_MorphTargetNames[i]);
        const float w = i < m_MorphWeights.size() ? m_MorphWeights[i] : 0.0f;
        out.write(reinterpret_cast<const char*>(&w), sizeof(w));
    }

    const uint32_t subCount = static_cast<uint32_t>(m_Submeshes.size());
    out.write(reinterpret_cast<const char*>(&subCount), sizeof(subCount));

    for (const auto& sub : m_Submeshes) {
        out.write(reinterpret_cast<const char*>(&sub.MaterialIndex), sizeof(sub.MaterialIndex));
        out.write(reinterpret_cast<const char*>(&sub.Bounds), sizeof(sub.Bounds));
        const uint8_t flags = (sub.DoubleSided ? 1u : 0u) |
                              (sub.HasAlphaCutout ? 2u : 0u) |
                              (sub.HasPackedORM ? 4u : 0u) |
                              (sub.IsFoliage ? 8u : 0u) |
                              (sub.IsMToon ? 16u : 0u);
        out.write(reinterpret_cast<const char*>(&flags), sizeof(flags));
        const uint8_t alphaMode = static_cast<uint8_t>(sub.AlphaMode);
        out.write(reinterpret_cast<const char*>(&alphaMode), sizeof(alphaMode));
        out.write(reinterpret_cast<const char*>(&sub.AlphaCutoff), sizeof(sub.AlphaCutoff));
        out.write(reinterpret_cast<const char*>(&sub.BaseColorFactor), sizeof(sub.BaseColorFactor));
        out.write(reinterpret_cast<const char*>(&sub.MetallicFactor), sizeof(sub.MetallicFactor));
        out.write(reinterpret_cast<const char*>(&sub.RoughnessFactor), sizeof(sub.RoughnessFactor));
        out.write(reinterpret_cast<const char*>(&sub.EmissiveFactor), sizeof(sub.EmissiveFactor));
        out.write(reinterpret_cast<const char*>(&sub.SSSStrength), sizeof(sub.SSSStrength));
        out.write(reinterpret_cast<const char*>(&sub.ClearCoat), sizeof(sub.ClearCoat));
        out.write(reinterpret_cast<const char*>(&sub.ClearCoatRoughness), sizeof(sub.ClearCoatRoughness));

        const uint8_t roleVal = static_cast<uint8_t>(sub.Role);
        const uint8_t outlineModeVal = static_cast<uint8_t>(sub.OutlineMode);
        const int32_t rqOffset = static_cast<int32_t>(sub.RenderQueueOffset);
        out.write(reinterpret_cast<const char*>(&roleVal), sizeof(roleVal));
        out.write(reinterpret_cast<const char*>(&outlineModeVal), sizeof(outlineModeVal));
        out.write(reinterpret_cast<const char*>(&rqOffset), sizeof(rqOffset));
        out.write(reinterpret_cast<const char*>(&sub.ShadeColorFactor), sizeof(sub.ShadeColorFactor));
        out.write(reinterpret_cast<const char*>(&sub.ShadingShiftFactor), sizeof(sub.ShadingShiftFactor));
        out.write(reinterpret_cast<const char*>(&sub.ShadingToonyFactor), sizeof(sub.ShadingToonyFactor));
        out.write(reinterpret_cast<const char*>(&sub.RimColorFactor), sizeof(sub.RimColorFactor));
        out.write(reinterpret_cast<const char*>(&sub.RimFresnelPower), sizeof(sub.RimFresnelPower));
        out.write(reinterpret_cast<const char*>(&sub.RimLightingMixFactor), sizeof(sub.RimLightingMixFactor));
        out.write(reinterpret_cast<const char*>(&sub.RimLiftFactor), sizeof(sub.RimLiftFactor));
        out.write(reinterpret_cast<const char*>(&sub.MatcapFactor), sizeof(sub.MatcapFactor));
        out.write(reinterpret_cast<const char*>(&sub.GiEqualizationFactor), sizeof(sub.GiEqualizationFactor));
        out.write(reinterpret_cast<const char*>(&sub.OutlineWidthFactor), sizeof(sub.OutlineWidthFactor));
        out.write(reinterpret_cast<const char*>(&sub.OutlineColorFactor), sizeof(sub.OutlineColorFactor));
        out.write(reinterpret_cast<const char*>(&sub.OutlineLightingMixFactor), sizeof(sub.OutlineLightingMixFactor));

        WriteStr(out, sub.AlbedoMap ? sub.AlbedoMap->GetFilePath() : sub.CachedAlbedoPath);
        WriteStr(out, sub.NormalMap ? sub.NormalMap->GetFilePath() : sub.CachedNormalPath);
        WriteStr(out, sub.ORMMap ? sub.ORMMap->GetFilePath() : sub.CachedORMPath);
        WriteStr(out, sub.OcclusionMap ? sub.OcclusionMap->GetFilePath() : sub.CachedOcclusionPath);
        WriteStr(out, sub.EmissiveMap ? sub.EmissiveMap->GetFilePath() : sub.CachedEmissivePath);
        WriteStr(out, sub.ShadeMap ? sub.ShadeMap->GetFilePath() : sub.CachedShadePath);
        WriteStr(out, sub.MatcapMap ? sub.MatcapMap->GetFilePath() : sub.CachedMatcapPath);
        WriteStr(out, sub.OutlineWidthMap ? sub.OutlineWidthMap->GetFilePath() : sub.CachedOutlineWidthPath);

        // Morph submeshes store the unmorphed base; weights are re-applied on load.
        const auto& baseVerts = sub.MorphDeltas.empty() ? sub.CPUBuffers_Vertices : sub.MorphBaseVertices;
        const uint32_t vCount = static_cast<uint32_t>(baseVerts.size());
        const uint32_t iCount = static_cast<uint32_t>(sub.CPUBuffers_Indices.size());
        out.write(reinterpret_cast<const char*>(&vCount), sizeof(vCount));
        out.write(reinterpret_cast<const char*>(&iCount), sizeof(iCount));
        if (vCount > 0) {
            out.write(reinterpret_cast<const char*>(baseVerts.data()),
                      static_cast<std::streamsize>(vCount) * sizeof(ModelVertex));
        }
        if (iCount > 0) {
            out.write(reinterpret_cast<const char*>(sub.CPUBuffers_Indices.data()),
                      static_cast<std::streamsize>(iCount) * sizeof(uint32_t));
        }

        const uint32_t morphDeltaCount = static_cast<uint32_t>(sub.MorphDeltas.size());
        out.write(reinterpret_cast<const char*>(&morphDeltaCount), sizeof(morphDeltaCount));
        for (const MorphTargetDelta& d : sub.MorphDeltas) {
            const uint32_t pCount = static_cast<uint32_t>(d.PositionDeltas.size());
            const uint32_t nCount = static_cast<uint32_t>(d.NormalDeltas.size());
            out.write(reinterpret_cast<const char*>(&d.TargetIndex), sizeof(d.TargetIndex));
            out.write(reinterpret_cast<const char*>(&pCount), sizeof(pCount));
            out.write(reinterpret_cast<const char*>(&nCount), sizeof(nCount));
            if (pCount > 0) {
                out.write(reinterpret_cast<const char*>(d.PositionDeltas.data()),
                          static_cast<std::streamsize>(pCount) * sizeof(Vec3));
            }
            if (nCount > 0) {
                out.write(reinterpret_cast<const char*>(d.NormalDeltas.data()),
                          static_cast<std::streamsize>(nCount) * sizeof(Vec3));
            }
        }

        const uint32_t lodCount = static_cast<uint32_t>(sub.LODs.size());
        out.write(reinterpret_cast<const char*>(&lodCount), sizeof(lodCount));
        for (const auto& lod : sub.LODs) {
            out.write(reinterpret_cast<const char*>(&lod.TargetRatio), sizeof(lod.TargetRatio));
            const uint32_t liCount = static_cast<uint32_t>(lod.Indices.size());
            out.write(reinterpret_cast<const char*>(&liCount), sizeof(liCount));
            if (liCount > 0) {
                out.write(reinterpret_cast<const char*>(lod.Indices.data()),
                          static_cast<std::streamsize>(liCount) * sizeof(uint32_t));
            }
        }
    }
    return out.good();
}

bool Model::LoadFromHMesh(const std::string& hmeshPath, uint64_t expectedSrcSize, int64_t expectedSrcMtime, bool ignoreStamp) {
    std::ifstream in(hmeshPath, std::ios::binary);
    if (!in.is_open()) return false;

    char magic[4]{};
    uint32_t ver = 0;
    uint64_t srcSize = 0;
    int64_t srcMtime = 0;
    if (!in.read(magic, 4) || std::memcmp(magic, kHMeshMagic, 4) != 0 ||
        !in.read(reinterpret_cast<char*>(&ver), sizeof(ver)) || ver != kHMeshVersion ||
        !in.read(reinterpret_cast<char*>(&srcSize), sizeof(srcSize)) ||
        !in.read(reinterpret_cast<char*>(&srcMtime), sizeof(srcMtime))) {
        return false;
    }
    if (!ignoreStamp && (srcSize != expectedSrcSize || srcMtime != expectedSrcMtime)) {
        return false;
    }

    AABB bbox{};
    uint8_t posZ = 0;
    if (!in.read(reinterpret_cast<char*>(&bbox), sizeof(bbox)) ||
        !in.read(reinterpret_cast<char*>(&posZ), sizeof(posZ))) {
        return false;
    }

    std::string modelAlb, modelNrm, modelOrm;
    if (!ReadStr(in, modelAlb) || !ReadStr(in, modelNrm) || !ReadStr(in, modelOrm)) return false;

    uint32_t morphCount = 0;
    if (!in.read(reinterpret_cast<char*>(&morphCount), sizeof(morphCount)) || morphCount > 1024u) return false;
    m_MorphTargetNames.assign(morphCount, std::string());
    m_MorphWeights.assign(morphCount, 0.0f);
    for (uint32_t i = 0; i < morphCount; ++i) {
        if (!ReadStr(in, m_MorphTargetNames[i]) ||
            !in.read(reinterpret_cast<char*>(&m_MorphWeights[i]), sizeof(float))) {
            return false;
        }
    }

    uint32_t subCount = 0;
    if (!in.read(reinterpret_cast<char*>(&subCount), sizeof(subCount)) || subCount == 0 || subCount > 4096u) {
        return false;
    }

    m_Submeshes.clear();
    m_TotalVertices = 0;
    m_TotalTriangles = 0;
    m_BoundingBox = bbox;
    m_FacesPositiveZ = (posZ != 0);
    m_CachedAlbedoPath = modelAlb;
    m_CachedNormalPath = modelNrm;
    m_CachedORMPath = modelOrm;

    for (uint32_t s = 0; s < subCount; ++s) {
        Submesh sub;
        uint8_t flags = 0;
        uint8_t alphaMode = 0;
        uint8_t roleVal = 0;
        uint8_t outlineModeVal = 0;
        int32_t rqOffset = 0;
        if (!in.read(reinterpret_cast<char*>(&sub.MaterialIndex), sizeof(sub.MaterialIndex)) ||
            !in.read(reinterpret_cast<char*>(&sub.Bounds), sizeof(sub.Bounds)) ||
            !in.read(reinterpret_cast<char*>(&flags), sizeof(flags)) ||
            !in.read(reinterpret_cast<char*>(&alphaMode), sizeof(alphaMode)) ||
            !in.read(reinterpret_cast<char*>(&sub.AlphaCutoff), sizeof(sub.AlphaCutoff)) ||
            !in.read(reinterpret_cast<char*>(&sub.BaseColorFactor), sizeof(sub.BaseColorFactor)) ||
            !in.read(reinterpret_cast<char*>(&sub.MetallicFactor), sizeof(sub.MetallicFactor)) ||
            !in.read(reinterpret_cast<char*>(&sub.RoughnessFactor), sizeof(sub.RoughnessFactor)) ||
            !in.read(reinterpret_cast<char*>(&sub.EmissiveFactor), sizeof(sub.EmissiveFactor)) ||
            !in.read(reinterpret_cast<char*>(&sub.SSSStrength), sizeof(sub.SSSStrength)) ||
            !in.read(reinterpret_cast<char*>(&sub.ClearCoat), sizeof(sub.ClearCoat)) ||
            !in.read(reinterpret_cast<char*>(&sub.ClearCoatRoughness), sizeof(sub.ClearCoatRoughness)) ||
            !in.read(reinterpret_cast<char*>(&roleVal), sizeof(roleVal)) ||
            !in.read(reinterpret_cast<char*>(&outlineModeVal), sizeof(outlineModeVal)) ||
            !in.read(reinterpret_cast<char*>(&rqOffset), sizeof(rqOffset)) ||
            !in.read(reinterpret_cast<char*>(&sub.ShadeColorFactor), sizeof(sub.ShadeColorFactor)) ||
            !in.read(reinterpret_cast<char*>(&sub.ShadingShiftFactor), sizeof(sub.ShadingShiftFactor)) ||
            !in.read(reinterpret_cast<char*>(&sub.ShadingToonyFactor), sizeof(sub.ShadingToonyFactor)) ||
            !in.read(reinterpret_cast<char*>(&sub.RimColorFactor), sizeof(sub.RimColorFactor)) ||
            !in.read(reinterpret_cast<char*>(&sub.RimFresnelPower), sizeof(sub.RimFresnelPower)) ||
            !in.read(reinterpret_cast<char*>(&sub.RimLightingMixFactor), sizeof(sub.RimLightingMixFactor)) ||
            !in.read(reinterpret_cast<char*>(&sub.RimLiftFactor), sizeof(sub.RimLiftFactor)) ||
            !in.read(reinterpret_cast<char*>(&sub.MatcapFactor), sizeof(sub.MatcapFactor)) ||
            !in.read(reinterpret_cast<char*>(&sub.GiEqualizationFactor), sizeof(sub.GiEqualizationFactor)) ||
            !in.read(reinterpret_cast<char*>(&sub.OutlineWidthFactor), sizeof(sub.OutlineWidthFactor)) ||
            !in.read(reinterpret_cast<char*>(&sub.OutlineColorFactor), sizeof(sub.OutlineColorFactor)) ||
            !in.read(reinterpret_cast<char*>(&sub.OutlineLightingMixFactor), sizeof(sub.OutlineLightingMixFactor)) ||
            !ReadStr(in, sub.CachedAlbedoPath) ||
            !ReadStr(in, sub.CachedNormalPath) ||
            !ReadStr(in, sub.CachedORMPath) ||
            !ReadStr(in, sub.CachedOcclusionPath) ||
            !ReadStr(in, sub.CachedEmissivePath) ||
            !ReadStr(in, sub.CachedShadePath) ||
            !ReadStr(in, sub.CachedMatcapPath) ||
            !ReadStr(in, sub.CachedOutlineWidthPath)) {
            m_Submeshes.clear();
            return false;
        }
        sub.DoubleSided = (flags & 1u) != 0;
        sub.HasAlphaCutout = (flags & 2u) != 0;
        sub.HasPackedORM = (flags & 4u) != 0;
        sub.IsFoliage = (flags & 8u) != 0;
        sub.IsMToon = (flags & 16u) != 0;
        sub.AlphaMode = (alphaMode <= 2u) ? static_cast<MaterialAlphaMode>(alphaMode) : MaterialAlphaMode::Opaque;
        sub.Role = (roleVal <= 5u) ? static_cast<SubmeshRole>(roleVal) : SubmeshRole::Default;
        sub.OutlineMode = (outlineModeVal <= 2u) ? static_cast<OutlineWidthMode>(outlineModeVal) : OutlineWidthMode::None;
        sub.RenderQueueOffset = static_cast<int>(rqOffset);

        uint32_t vCount = 0, iCount = 0;
        if (!in.read(reinterpret_cast<char*>(&vCount), sizeof(vCount)) ||
            !in.read(reinterpret_cast<char*>(&iCount), sizeof(iCount)) ||
            vCount > 5000000u || iCount > 15000000u) {
            m_Submeshes.clear();
            return false;
        }

        sub.CPUBuffers_Vertices.resize(vCount);
        sub.CPUBuffers_Indices.resize(iCount);
        if (vCount > 0 && !in.read(reinterpret_cast<char*>(sub.CPUBuffers_Vertices.data()),
                                   static_cast<std::streamsize>(vCount) * sizeof(ModelVertex))) {
            m_Submeshes.clear();
            return false;
        }
        if (iCount > 0 && !in.read(reinterpret_cast<char*>(sub.CPUBuffers_Indices.data()),
                                   static_cast<std::streamsize>(iCount) * sizeof(uint32_t))) {
            m_Submeshes.clear();
            return false;
        }
        uint32_t morphDeltaCount = 0;
        if (!in.read(reinterpret_cast<char*>(&morphDeltaCount), sizeof(morphDeltaCount)) || morphDeltaCount > 1024u) {
            m_Submeshes.clear();
            return false;
        }
        sub.MorphDeltas.clear();
        sub.MorphDeltas.reserve(morphDeltaCount);
        for (uint32_t md = 0; md < morphDeltaCount; ++md) {
            MorphTargetDelta d;
            uint32_t pCount = 0, nCount = 0;
            if (!in.read(reinterpret_cast<char*>(&d.TargetIndex), sizeof(d.TargetIndex)) ||
                !in.read(reinterpret_cast<char*>(&pCount), sizeof(pCount)) ||
                !in.read(reinterpret_cast<char*>(&nCount), sizeof(nCount)) ||
                d.TargetIndex >= m_MorphTargetNames.size() || pCount != vCount ||
                (nCount != 0 && nCount != vCount)) {
                m_Submeshes.clear();
                return false;
            }
            d.PositionDeltas.resize(pCount);
            d.NormalDeltas.resize(nCount);
            if (pCount > 0 && !in.read(reinterpret_cast<char*>(d.PositionDeltas.data()),
                                       static_cast<std::streamsize>(pCount) * sizeof(Vec3))) {
                m_Submeshes.clear();
                return false;
            }
            if (nCount > 0 && !in.read(reinterpret_cast<char*>(d.NormalDeltas.data()),
                                       static_cast<std::streamsize>(nCount) * sizeof(Vec3))) {
                m_Submeshes.clear();
                return false;
            }
            sub.MorphDeltas.push_back(std::move(d));
        }
        if (!sub.MorphDeltas.empty()) {
            sub.MorphBaseVertices = sub.CPUBuffers_Vertices;
            BlendMorphSubmesh(sub, m_MorphWeights);
        }

        sub.VertexCount = vCount;
        sub.IndexCount = iCount;
        sub.HasIndices = (iCount > 0);
        sub.CollisionPositions.resize(vCount);
        for (uint32_t v = 0; v < vCount; ++v) sub.CollisionPositions[v] = sub.CPUBuffers_Vertices[v].Position;
        sub.CollisionIndices = sub.CPUBuffers_Indices;

        uint32_t lodCount = 0;
        if (!in.read(reinterpret_cast<char*>(&lodCount), sizeof(lodCount)) || lodCount > 8u) {
            m_Submeshes.clear();
            return false;
        }
        for (uint32_t l = 0; l < lodCount; ++l) {
            SubmeshLOD lod;
            uint32_t liCount = 0;
            if (!in.read(reinterpret_cast<char*>(&lod.TargetRatio), sizeof(lod.TargetRatio)) ||
                !in.read(reinterpret_cast<char*>(&liCount), sizeof(liCount)) ||
                liCount > iCount) {
                m_Submeshes.clear();
                return false;
            }
            lod.IndexCount = liCount;
            lod.Indices.resize(liCount);
            if (liCount > 0 && !in.read(reinterpret_cast<char*>(lod.Indices.data()),
                                        static_cast<std::streamsize>(liCount) * sizeof(uint32_t))) {
                m_Submeshes.clear();
                return false;
            }
            sub.LODs.push_back(std::move(lod));
        }

        // Match BuildSubmeshLODs: use a simplified LOD buffer (<= 4000 tris) for fast Jolt MeshShape BVH collision!
        if (sub.CollisionIndices.size() > 12000 && !sub.LODs.empty()) {
            for (const auto& cand : sub.LODs) {
                if (cand.Indices.size() >= 300 && cand.Indices.size() <= 12000) {
                    sub.CollisionIndices = cand.Indices;
                    break;
                }
            }
            if (sub.CollisionIndices.size() > 12000 && !sub.LODs[0].Indices.empty()) {
                sub.CollisionIndices = sub.LODs[0].Indices;
            }
        }

        m_TotalVertices += vCount;
        m_TotalTriangles += iCount / 3;
        m_Submeshes.push_back(std::move(sub));
    }

    m_Loaded = !m_Submeshes.empty();
    if (m_Loaded && !tl_DeferGPUAndTextures) {
        FinalizeGLResources();
    }
    return m_Loaded;
}

void Model::FinalizeGLResources() {
    if (!m_Loaded) return;
    if (!m_AlbedoMap && !m_CachedAlbedoPath.empty()) m_AlbedoMap = Texture2D::GetOrLoad(m_CachedAlbedoPath, true);
    if (!m_NormalMap && !m_CachedNormalPath.empty()) m_NormalMap = Texture2D::GetOrLoad(m_CachedNormalPath, false);
    if (!m_RoughnessMap && !m_CachedORMPath.empty()) m_RoughnessMap = Texture2D::GetOrLoad(m_CachedORMPath, false);

    for (auto& sub : m_Submeshes) {
        if (!sub.AlbedoMap && !sub.CachedAlbedoPath.empty()) sub.AlbedoMap = Texture2D::GetOrLoad(sub.CachedAlbedoPath, true);
        if (!sub.NormalMap && !sub.CachedNormalPath.empty()) sub.NormalMap = Texture2D::GetOrLoad(sub.CachedNormalPath, false);
        if (!sub.OcclusionMap && !sub.CachedOcclusionPath.empty()) sub.OcclusionMap = Texture2D::GetOrLoad(sub.CachedOcclusionPath, false);
        if (!sub.EmissiveMap && !sub.CachedEmissivePath.empty()) sub.EmissiveMap = Texture2D::GetOrLoad(sub.CachedEmissivePath, true);
        if (!sub.ShadeMap && !sub.CachedShadePath.empty()) sub.ShadeMap = Texture2D::GetOrLoad(sub.CachedShadePath, true);
        if (!sub.MatcapMap && !sub.CachedMatcapPath.empty()) sub.MatcapMap = Texture2D::GetOrLoad(sub.CachedMatcapPath, true);
        if (!sub.OutlineWidthMap && !sub.CachedOutlineWidthPath.empty()) sub.OutlineWidthMap = Texture2D::GetOrLoad(sub.CachedOutlineWidthPath, false);
        if (!sub.ORMMap && !sub.CachedORMPath.empty()) {
            if (sub.HasPackedORM && sub.CachedOcclusionPath.empty()) {
                sub.ORMMap = Texture2D::GetOrLoad(sub.CachedORMPath, false);
            } else {
                sub.ORMMap = Texture2D::GetOrLoadGLTFMetallicRoughnessORM(
                    sub.CachedORMPath, nullptr, 0, sub.CachedOcclusionPath, nullptr, 0, sub.CachedORMPath);
            }
        }
        if (m_Submeshes.size() <= 1) {
            if (!sub.AlbedoMap && m_AlbedoMap) sub.AlbedoMap = m_AlbedoMap;
            if (!sub.NormalMap && m_NormalMap) sub.NormalMap = m_NormalMap;
            if (!sub.ORMMap && m_RoughnessMap) sub.ORMMap = m_RoughnessMap;
        }
        if (sub.AlbedoMap) {
            m_HasCustomTextures = true;
            if (sub.AlphaMode != MaterialAlphaMode::Blend && sub.AlbedoMap->HasAlphaCutout()) {
                sub.HasAlphaCutout = true;
                sub.DoubleSided = true;
            }
        }
        UploadSubmeshGL(sub);
        UploadSubmeshSkinGL(sub);
    }
}

std::string ModelManager::GetCookedHMeshPath(const std::string& filepath) {
    namespace fs = std::filesystem;
    std::string norm = PakArchive::NormalizeVirtualPath(filepath);
    const uint64_t h = Fnv1a64(norm);
    std::string stem = fs::path(filepath).stem().string();
    if (stem.empty()) stem = "mesh";
    std::ostringstream oss;
    oss << stem << "_" << std::hex << std::setw(16) << std::setfill('0') << h << ".hmesh";
    std::error_code ec;
    fs::path cacheRoot = fs::exists("assets", ec) ? fs::path("assets/.cache") : (fs::temp_directory_path(ec) / "hela_cache");
    return (cacheRoot / oss.str()).generic_string();
}

std::shared_ptr<Model> ModelManager::GetOrLoadModel(const std::string& filepath) {
    if (filepath.empty()) return nullptr;

    {
        std::lock_guard<std::mutex> lock(s_ModelCacheMutex);
        auto it = s_ModelCache.find(filepath);
        if (it != s_ModelCache.end() && it->second) {
            if (glfwGetCurrentContext() != nullptr && glGenVertexArrays != nullptr &&
                !it->second->GetSubmeshes().empty() && it->second->GetSubmeshes()[0].VAO == 0) {
                s_ModelCache.erase(it);
            } else {
                return it->second;
            }
        }
    }

    auto model = LoadStandaloneModel(filepath);
    if (model && model->IsLoaded()) {
        std::lock_guard<std::mutex> lock(s_ModelCacheMutex);
        s_ModelCache[filepath] = model;
        return model;
    }
    return nullptr;
}

std::future<std::shared_ptr<Model>> ModelManager::RequestModelAsync(const std::string& filepath) {
    return std::async(std::launch::async, [filepath]() -> std::shared_ptr<Model> {
        struct DeferGuard {
            DeferGuard() { tl_DeferGPUAndTextures = true; }
            ~DeferGuard() { tl_DeferGPUAndTextures = false; }
        } guard;
        return LoadStandaloneModel(filepath);
    });
}

std::shared_ptr<Model> ModelManager::LoadStandaloneModel(const std::string& filepath) {
    if (filepath.empty()) return nullptr;

    std::string resolvedPath = filepath;
    if (!std::filesystem::exists(resolvedPath) && std::filesystem::exists("../" + filepath)) {
        resolvedPath = "../" + filepath;
    }

    auto model = std::make_shared<Model>();
    std::string ext = std::filesystem::path(resolvedPath).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

    if (ext == ".hmesh") {
        if (model->LoadFromHMesh(resolvedPath, 0, 0, true)) {
            model->m_FilePath = filepath;
            model->m_Name = std::filesystem::path(filepath).stem().string();
            return model;
        }
        return nullptr;
    }

    uint64_t srcSize = 0;
    int64_t srcMtime = 0;
    const bool isSkinnedAssetExt = (ext == ".emm" || ext == ".vrm");
    const bool hasStamp = !isSkinnedAssetExt && GetFileStamp(resolvedPath, srcSize, srcMtime);
    const std::string cookedPath = hasStamp ? GetCookedHMeshPath(filepath) : "";
    if (hasStamp && !cookedPath.empty()) {
        std::error_code ec;
        if (std::filesystem::exists(cookedPath, ec) &&
            model->LoadFromHMesh(cookedPath, srcSize, srcMtime, false)) {
            model->m_FilePath = filepath;
            model->m_Name = std::filesystem::path(filepath).stem().string();
            return model;
        }
    }

    bool loaded = false;
    if (ext == ".emm") {
        loaded = model->LoadFromEMM(resolvedPath);
    } else if (ext == ".gltf" || ext == ".glb" || ext == ".vrm") {
        loaded = model->LoadFromGLTF(resolvedPath);
    } else if (ext == ".fbx") {
        loaded = model->LoadFromFBX(resolvedPath);
    } else {
        loaded = model->LoadFromOBJ(resolvedPath);
    }

    if (loaded && hasStamp && !cookedPath.empty() &&
        !model->HasSkeletalAnimation() && !model->m_HasFBXSkinning && !model->m_IsEMMModel && !model->m_IsVRMModel) {
        bool anySkinned = false;
        for (const auto& s : model->GetSubmeshes()) {
            if (s.SkinClusterCount > 0) { anySkinned = true; break; }
        }
        if (!anySkinned) {
            model->SaveToHMesh(cookedPath, srcSize, srcMtime);
        }
    }

    return loaded ? model : nullptr;
}

void ModelManager::PreloadBuiltinModels() {
    GetOrLoadModel("assets/models/mannequin.obj");
    GetOrLoadModel("assets/models/arcane_blade.obj");
    GetOrLoadModel("assets/models/crystal_obelisk.obj");
    GetOrLoadModel("assets/models/ancient_urn.obj");
    GetOrLoadModel("assets/models/target_dummy.obj");
    // Classical Architectural 3D Assets
    GetOrLoadModel("assets/models/greek_pillar.obj");
    GetOrLoadModel("assets/models/broken_pillar.obj");
    GetOrLoadModel("assets/models/roman_archway.obj");
    GetOrLoadModel("assets/models/temple_altar.obj");
    GetOrLoadModel("assets/models/statue_pedestal.obj");
    GetOrLoadModel("assets/models/ruined_wall.obj");
}

size_t ModelManager::PurgeUnused() {
    std::vector<std::shared_ptr<Model>> removed;
    {
        std::lock_guard<std::mutex> lock(s_ModelCacheMutex);
        for (auto it = s_ModelCache.begin(); it != s_ModelCache.end();) {
            if (!it->second || it->second.use_count() == 1) {
                if (it->second) removed.push_back(it->second);
                it = s_ModelCache.erase(it);
            } else {
                ++it;
            }
        }
    }
    const size_t count = removed.size();
    removed.clear(); // Model destructors free ufbx data and GL objects outside the cache lock
    return count;
}

size_t ModelManager::GetCacheSize() {
    std::lock_guard<std::mutex> lock(s_ModelCacheMutex);
    return s_ModelCache.size();
}

void ModelManager::Clear() {
    std::vector<std::shared_ptr<Model>> removed;
    {
        std::lock_guard<std::mutex> lock(s_ModelCacheMutex);
        removed.reserve(s_ModelCache.size());
        for (auto& [key, model] : s_ModelCache) {
            (void)key;
            if (model) removed.push_back(std::move(model));
        }
        s_ModelCache.clear();
    }
    removed.clear();
}

} // namespace Hela
