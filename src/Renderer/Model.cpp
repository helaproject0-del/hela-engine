#include "Model.h"
#include "MeshOptimizer.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <unordered_map>
#include <filesystem>

#define CGLTF_IMPLEMENTATION
#include "../Vendor/cgltf.h"
#include "../Vendor/ufbx.h"
#include "../Animation/MotoricaSystem.h"

namespace Hela {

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

static void BuildSubmeshLODs(Submesh& sub, const std::vector<ModelVertex>& vertices, const std::vector<uint32_t>& indices) {
    if (indices.size() < 2400 || vertices.empty()) return; // Meshes with < 800 triangles do not need LODs

    std::vector<std::vector<uint32_t>> lodIndexBuffers;
    MeshOptimizer::GenerateLODLevels(vertices, indices, lodIndexBuffers);

    for (size_t i = 0; i < lodIndexBuffers.size(); ++i) {
        const auto& lodIndices = lodIndexBuffers[i];
        if (lodIndices.empty() || lodIndices.size() >= indices.size()) continue;

        SubmeshLOD lod;
        lod.IndexCount = lodIndices.size();
        lod.TargetRatio = (i == 0) ? 0.50f : ((i == 1) ? 0.25f : 0.10f);

        if (glGenVertexArrays != nullptr) {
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
            glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Tangent));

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

    // 2. Compute Tangent Vectors for Tangent-Space Normal Mapping
    for (size_t i = 0; i < indices.size(); i += 3) {
        uint32_t i0 = indices[i];
        uint32_t i1 = indices[i + 1];
        uint32_t i2 = indices[i + 2];

        const auto& v0 = uniqueVertices[i0];
        const auto& v1 = uniqueVertices[i1];
        const auto& v2 = uniqueVertices[i2];

        Vec3 edge1 = v1.Position - v0.Position;
        Vec3 edge2 = v2.Position - v0.Position;
        float deltaU1 = v1.TexCoord.x - v0.TexCoord.x;
        float deltaV1 = v1.TexCoord.y - v0.TexCoord.y;
        float deltaU2 = v2.TexCoord.x - v0.TexCoord.x;
        float deltaV2 = v2.TexCoord.y - v0.TexCoord.y;

        float f = deltaU1 * deltaV2 - deltaU2 * deltaV1;
        Vec3 tangent;
        if (std::abs(f) > 0.00001f) {
            float invF = 1.0f / f;
            tangent = Vec3(
                invF * (deltaV2 * edge1.x - deltaV1 * edge2.x),
                invF * (deltaV2 * edge1.y - deltaV1 * edge2.y),
                invF * (deltaV2 * edge1.z - deltaV1 * edge2.z)
            ).Normalized();
        } else {
            Vec3 n = v0.Normal;
            Vec3 c1 = Vec3::Cross(n, Vec3(0.0f, 0.0f, 1.0f));
            Vec3 c2 = Vec3::Cross(n, Vec3(0.0f, 1.0f, 0.0f));
            tangent = (c1.LengthSquared() > c2.LengthSquared() ? c1 : c2).Normalized();
        }

        uniqueVertices[i0].Tangent += tangent;
        uniqueVertices[i1].Tangent += tangent;
        uniqueVertices[i2].Tangent += tangent;
    }

    // Gram-Schmidt Orthogonalization
    for (auto& vert : uniqueVertices) {
        Vec3 t = vert.Tangent;
        Vec3 n = vert.Normal;
        vert.Tangent = (t - n * Vec3::Dot(n, t)).Normalized();
        if (vert.Tangent.LengthSquared() < 0.001f) {
            Vec3 c1 = Vec3::Cross(n, Vec3(0.0f, 0.0f, 1.0f));
            Vec3 c2 = Vec3::Cross(n, Vec3(0.0f, 1.0f, 0.0f));
            vert.Tangent = (c1.LengthSquared() > c2.LengthSquared() ? c1 : c2).Normalized();
        }
    }

    // 3. Create GPU OpenGL Buffers
    Submesh submesh;
    submesh.Bounds = {minPos, maxPos};
    submesh.IndexCount = indices.size();
    submesh.VertexCount = uniqueVertices.size();
    submesh.HasIndices = true;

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

    // Location 4: Tangent
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Tangent));

    glBindVertexArray(0);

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

            fallbackImages.push_back(entry.path());

            std::string stem = entry.path().stem().string();
            std::transform(stem.begin(), stem.end(), stem.begin(), ::tolower);

            // Albedo / Diffuse / BaseColor
            if (albedoPath.empty()) {
                if (stem.find("basecolor") != std::string::npos || stem.find("albedo") != std::string::npos ||
                    stem.find("diff") != std::string::npos || stem == "image_0" ||
                    stem.find("color") != std::string::npos || stem.find("d_1k") != std::string::npos ||
                    stem == "t_m_sk_mannequin") {
                    albedoPath = entry.path();
                }
            }

            // Normal Map
            if (normalPath.empty()) {
                if (stem.find("normal") != std::string::npos || stem.find("norm") != std::string::npos ||
                    stem.find("nrm") != std::string::npos || stem == "image_2" ||
                    stem == "t_ue4_mannequin") {
                    normalPath = entry.path();
                }
            }

            // Packed ORM / ARM
            if (ormPath.empty()) {
                if (stem.find("_orm") != std::string::npos || stem.find("_arm") != std::string::npos ||
                    (stem.find("metallic") != std::string::npos && stem.find("roughness") != std::string::npos &&
                     stem.find("_metallic") == std::string::npos && stem.find("_roughness") == std::string::npos)) {
                    ormPath = entry.path();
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
        m_AlbedoMap = Texture2D::GetOrLoad(albedoPath.string(), true);
    }
    if (!normalPath.empty()) {
        m_NormalMap = Texture2D::GetOrLoad(normalPath.string(), false);
    }

    // Load or synthesize packed ORM
    if (!ormPath.empty()) {
        m_RoughnessMap = Texture2D::GetOrLoad(ormPath.string(), false);
    } else if (!roughnessPath.empty() || !metallicPath.empty() || !aoPath.empty()) {
        m_RoughnessMap = Texture2D::GetOrLoadPackedORM(
            aoPath.empty() ? "" : aoPath.string(),
            roughnessPath.empty() ? "" : roughnessPath.string(),
            metallicPath.empty() ? "" : metallicPath.string()
        );
    }

    if (m_AlbedoMap) {
        m_HasCustomTextures = true;
        for (auto& sub : m_Submeshes) {
            if (!sub.AlbedoMap) sub.AlbedoMap = m_AlbedoMap;
            if (!sub.NormalMap) sub.NormalMap = m_NormalMap;
            if (!sub.ORMMap) sub.ORMMap = m_RoughnessMap;
        }
        std::cout << "[HELA MODEL] Auto-detected PBR Textures for '" << m_Name << "': Albedo ("
                  << m_AlbedoMap->GetWidth() << "x" << m_AlbedoMap->GetHeight() << ")"
                  << (m_NormalMap ? " + Normal" : "")
                  << (m_RoughnessMap ? " + Packed ORM" : "") << std::endl;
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

void Model::Draw(unsigned int shaderProgram, int lodLevel) const {
    if (!m_Loaded) return;

    const bool modelHasSkin = shaderProgram != 0 && std::any_of(m_Submeshes.begin(), m_Submeshes.end(), [](const Submesh& sub) {
        return sub.SkinMatrixTexture != 0 && sub.SkinClusterCount > 0;
    });
    const GLint skinEnabledLocation = modelHasSkin ? glGetUniformLocation(shaderProgram, "uSkinningEnabled") : -1;
    const GLint skinTextureLocation = modelHasSkin ? glGetUniformLocation(shaderProgram, "uSkinMatrixTexture") : -1;
    const GLint albedoLocation = shaderProgram != 0 ? glGetUniformLocation(shaderProgram, "uAlbedoMap") : -1;
    const GLint normalLocation = shaderProgram != 0 ? glGetUniformLocation(shaderProgram, "uNormalMap") : -1;
    const GLint ormLocation = shaderProgram != 0 ? glGetUniformLocation(shaderProgram, "uMetallicRoughnessMap") : -1;
    const GLint useORMLocation = shaderProgram != 0 ? glGetUniformLocation(shaderProgram, "uUseMetallicRoughnessMap") : -1;
    if (skinTextureLocation >= 0) glUniform1i(skinTextureLocation, 10);
    if (albedoLocation >= 0) glUniform1i(albedoLocation, 0);
    if (normalLocation >= 0) glUniform1i(normalLocation, 1);
    if (ormLocation >= 0) glUniform1i(ormLocation, 5);

    bool boundSubmeshORM = false;
    for (const auto& sub : m_Submeshes) {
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

        const bool hasSkin = sub.SkinMatrixTexture != 0 && sub.SkinClusterCount > 0 && modelHasSkin;
        if (skinEnabledLocation >= 0) glUniform1i(skinEnabledLocation, hasSkin ? 1 : 0);
        if (hasSkin) {
            glActiveTexture(GL_TEXTURE10);
            glBindTexture(GL_TEXTURE_2D, sub.SkinMatrixTexture);
        }

        // Determine VAO and index count for the requested LOD level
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

        glBindVertexArray(drawVAO);
        if (sub.HasIndices) {
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(drawIndexCount), GL_UNSIGNED_INT, nullptr);
        } else {
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(sub.VertexCount));
        }
    }
    if (boundSubmeshORM && useORMLocation >= 0) {
        glUniform1f(useORMLocation, 0.0f);
    }
    if (skinEnabledLocation >= 0) glUniform1i(skinEnabledLocation, 0);
    if (modelHasSkin) {
        glActiveTexture(GL_TEXTURE10);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
    }
    glBindVertexArray(0);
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

    for (cgltf_size mIdx = 0; mIdx < data->meshes_count; ++mIdx) {
        const cgltf_mesh& mesh = data->meshes[mIdx];
        for (cgltf_size pIdx = 0; pIdx < mesh.primitives_count; ++pIdx) {
            const cgltf_primitive& prim = mesh.primitives[pIdx];
            if (prim.type != cgltf_primitive_type_triangles) continue;

            const cgltf_accessor* posAcc = nullptr;
            const cgltf_accessor* normAcc = nullptr;
            const cgltf_accessor* uvAcc = nullptr;
            const cgltf_accessor* tanAcc = nullptr;

            for (cgltf_size aIdx = 0; aIdx < prim.attributes_count; ++aIdx) {
                if (prim.attributes[aIdx].type == cgltf_attribute_type_position) posAcc = prim.attributes[aIdx].data;
                else if (prim.attributes[aIdx].type == cgltf_attribute_type_normal) normAcc = prim.attributes[aIdx].data;
                else if (prim.attributes[aIdx].type == cgltf_attribute_type_texcoord) uvAcc = prim.attributes[aIdx].data;
                else if (prim.attributes[aIdx].type == cgltf_attribute_type_tangent) tanAcc = prim.attributes[aIdx].data;
            }

            if (!posAcc) continue;

            std::vector<ModelVertex> vertices(posAcc->count);
            for (cgltf_size v = 0; v < posAcc->count; ++v) {
                float pos[3] = {0};
                cgltf_accessor_read_float(posAcc, v, pos, 3);
                vertices[v].Position = Vec3(pos[0], pos[1], pos[2]);
                vertices[v].Color = Vec3(1.0f, 1.0f, 1.0f);

                minPos.x = std::min(minPos.x, pos[0]);
                minPos.y = std::min(minPos.y, pos[1]);
                minPos.z = std::min(minPos.z, pos[2]);
                maxPos.x = std::max(maxPos.x, pos[0]);
                maxPos.y = std::max(maxPos.y, pos[1]);
                maxPos.z = std::max(maxPos.z, pos[2]);

                if (normAcc) {
                    float norm[3] = {0, 1, 0};
                    cgltf_accessor_read_float(normAcc, v, norm, 3);
                    vertices[v].Normal = Vec3(norm[0], norm[1], norm[2]);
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
                    vertices[v].Tangent = Vec3(tan[0], tan[1], tan[2]);
                } else {
                    vertices[v].Tangent = Vec3(0.0f, 0.0f, 0.0f);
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

            if (!tanAcc && indices.size() >= 3) {
                for (size_t i = 0; i < indices.size(); i += 3) {
                    ModelVertex& v0 = vertices[indices[i]];
                    ModelVertex& v1 = vertices[indices[i + 1]];
                    ModelVertex& v2 = vertices[indices[i + 2]];

                    Vec3 edge1 = v1.Position - v0.Position;
                    Vec3 edge2 = v2.Position - v0.Position;
                    float deltaU1 = v1.TexCoord.x - v0.TexCoord.x;
                    float deltaV1 = v1.TexCoord.y - v0.TexCoord.y;
                    float deltaU2 = v2.TexCoord.x - v0.TexCoord.x;
                    float deltaV2 = v2.TexCoord.y - v0.TexCoord.y;

                    float f = deltaU1 * deltaV2 - deltaU2 * deltaV1;
                    Vec3 tangent;
                    if (std::abs(f) > 0.00001f) {
                        float invF = 1.0f / f;
                        tangent.x = invF * (deltaV2 * edge1.x - deltaV1 * edge2.x);
                        tangent.y = invF * (deltaV2 * edge1.y - deltaV1 * edge2.y);
                        tangent.z = invF * (deltaV2 * edge1.z - deltaV1 * edge2.z);
                        tangent = tangent.Normalized();
                    } else {
                        tangent = Vec3(1.0f, 0.0f, 0.0f);
                    }

                    v0.Tangent = (v0.Tangent + tangent).Normalized();
                    v1.Tangent = (v1.Tangent + tangent).Normalized();
                    v2.Tangent = (v2.Tangent + tangent).Normalized();
                }
            }

            Submesh sub;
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
            glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Tangent));

            glBindVertexArray(0);

            sub.VertexCount = vertices.size();
            sub.IndexCount = indices.size();
            sub.HasIndices = true;

            // Direct glTF Material Texture Extraction for this Submesh / Primitive
            std::filesystem::path modelDir = std::filesystem::path(filepath).parent_path();
            auto resolveTexPath = [&](const char* uri) -> std::string {
                if (!uri || strlen(uri) == 0) return "";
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

            if (prim.material) {
                const cgltf_material* mat = prim.material;
                sub.MaterialIndex = static_cast<int>(mat - data->materials);

                if (mat->has_pbr_metallic_roughness) {
                    const auto& pbr = mat->pbr_metallic_roughness;
                    if (pbr.base_color_texture.texture && pbr.base_color_texture.texture->image && pbr.base_color_texture.texture->image->uri) {
                        std::string p = resolveTexPath(pbr.base_color_texture.texture->image->uri);
                        if (!p.empty()) {
                            sub.AlbedoMap = Texture2D::GetOrLoad(p, true);
                        }
                    }
                    if (pbr.metallic_roughness_texture.texture && pbr.metallic_roughness_texture.texture->image && pbr.metallic_roughness_texture.texture->image->uri) {
                        std::string p = resolveTexPath(pbr.metallic_roughness_texture.texture->image->uri);
                        if (!p.empty()) {
                            sub.ORMMap = Texture2D::GetOrLoad(p);
                        }
                    }
                }
                if (mat->normal_texture.texture && mat->normal_texture.texture->image && mat->normal_texture.texture->image->uri) {
                    std::string p = resolveTexPath(mat->normal_texture.texture->image->uri);
                    if (!p.empty()) {
                        sub.NormalMap = Texture2D::GetOrLoad(p);
                    }
                }

                // If texture URI wasn't directly in the glTF node or failed to load, match textures using material name keywords (e.g. leaves, twig, bark, trunk, branch)
                if (!sub.AlbedoMap && mat->name && strlen(mat->name) > 0) {
                    std::string matName = mat->name;
                    std::transform(matName.begin(), matName.end(), matName.begin(), ::tolower);

                    std::vector<std::string> keys;
                    if (matName.find("leave") != std::string::npos || matName.find("leaf") != std::string::npos || matName.find("foliage") != std::string::npos) {
                        keys = {"leave", "leaf", "foliage"};
                    } else if (matName.find("twig") != std::string::npos) {
                        keys = {"twig"};
                    } else if (matName.find("branch") != std::string::npos) {
                        keys = {"branch"};
                    } else if (matName.find("bark") != std::string::npos) {
                        keys = {"bark"};
                    } else if (matName.find("trunk") != std::string::npos) {
                        keys = {"trunk"};
                    }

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

                            if (!sub.AlbedoMap && (stem.find("diff") != std::string::npos || stem.find("albedo") != std::string::npos || stem.find("basecolor") != std::string::npos || stem.find("col") != std::string::npos)) {
                                sub.AlbedoMap = Texture2D::GetOrLoad(entry.path().string(), true);
                            }
                            if (!sub.NormalMap && (stem.find("nor") != std::string::npos || stem.find("normal") != std::string::npos)) {
                                sub.NormalMap = Texture2D::GetOrLoad(entry.path().string());
                            }
                            if (!sub.ORMMap && (stem.find("arm") != std::string::npos || stem.find("rough") != std::string::npos || stem.find("metal") != std::string::npos)) {
                                sub.ORMMap = Texture2D::GetOrLoad(entry.path().string());
                            }
                        }
                    }
                }
            }

            if (sub.AlbedoMap) {
                m_HasCustomTextures = true;
                if (!m_AlbedoMap) m_AlbedoMap = sub.AlbedoMap;
            }
            if (sub.NormalMap && !m_NormalMap) m_NormalMap = sub.NormalMap;
            if (sub.ORMMap && !m_RoughnessMap) m_RoughnessMap = sub.ORMMap;

            BuildSubmeshLODs(sub, vertices, indices);
            m_Submeshes.push_back(sub);

            m_TotalVertices += vertices.size();
            m_TotalTriangles += indices.size() / 3;
        }
    }

    // Direct glTF Material Texture Extraction
    std::filesystem::path modelDir = std::filesystem::path(filepath).parent_path();
    for (cgltf_size mIdx = 0; mIdx < data->materials_count; ++mIdx) {
        const cgltf_material& mat = data->materials[mIdx];
        if (mat.has_pbr_metallic_roughness) {
            const auto& pbr = mat.pbr_metallic_roughness;
            if (!m_AlbedoMap && pbr.base_color_texture.texture && pbr.base_color_texture.texture->image && pbr.base_color_texture.texture->image->uri) {
                std::filesystem::path p = modelDir / pbr.base_color_texture.texture->image->uri;
                if (std::filesystem::exists(p)) {
                    m_AlbedoMap = Texture2D::GetOrLoad(p.string(), true);
                }
            }
            if (!m_RoughnessMap && pbr.metallic_roughness_texture.texture && pbr.metallic_roughness_texture.texture->image && pbr.metallic_roughness_texture.texture->image->uri) {
                std::filesystem::path p = modelDir / pbr.metallic_roughness_texture.texture->image->uri;
                if (std::filesystem::exists(p)) {
                    m_RoughnessMap = Texture2D::GetOrLoad(p.string());
                }
            }
        }
        if (!m_NormalMap && mat.normal_texture.texture && mat.normal_texture.texture->image && mat.normal_texture.texture->image->uri) {
            std::filesystem::path p = modelDir / mat.normal_texture.texture->image->uri;
            if (std::filesystem::exists(p)) {
                m_NormalMap = Texture2D::GetOrLoad(p.string());
            }
        }
    }

    // Also check raw images list in glTF
    for (cgltf_size iIdx = 0; iIdx < data->images_count; ++iIdx) {
        if (!data->images[iIdx].uri) continue;
        std::filesystem::path p = modelDir / data->images[iIdx].uri;
        if (!std::filesystem::exists(p)) continue;
        std::string s = data->images[iIdx].uri;
        std::transform(s.begin(), s.end(), s.begin(), ::tolower);
        if (!m_AlbedoMap && (s.find("diff") != std::string::npos || s.find("albedo") != std::string::npos || s.find("basecolor") != std::string::npos || s.find("col") != std::string::npos)) {
            m_AlbedoMap = Texture2D::GetOrLoad(p.string(), true);
        } else if (!m_NormalMap && (s.find("nor") != std::string::npos || s.find("normal") != std::string::npos)) {
            m_NormalMap = Texture2D::GetOrLoad(p.string());
        } else if (!m_RoughnessMap && (s.find("arm") != std::string::npos || s.find("rough") != std::string::npos || s.find("metal") != std::string::npos)) {
            m_RoughnessMap = Texture2D::GetOrLoad(p.string());
        }
    }

    cgltf_free(data);
    m_BoundingBox.min = minPos;
    m_BoundingBox.max = maxPos;
    m_Loaded = !m_Submeshes.empty();
    if (m_Loaded) {
        if (!m_AlbedoMap || !m_NormalMap || !m_RoughnessMap) {
            AutoDetectTextures();
        } else {
            m_HasCustomTextures = true;
        }
        for (auto& s : m_Submeshes) {
            if (!s.AlbedoMap) s.AlbedoMap = m_AlbedoMap;
            if (!s.NormalMap) s.NormalMap = m_NormalMap;
            if (!s.ORMMap) s.ORMMap = m_RoughnessMap;
        }
    }
    std::cout << "[HELA OK] glTF 3D Model Loaded: '" << m_Name << "' (" << m_TotalTriangles << " Tris, " << m_TotalVertices << " Verts) from " << filepath << std::endl;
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
                    vert.Tangent = Vec3(static_cast<float>(tan.x), static_cast<float>(tan.y), static_cast<float>(tan.z));
                } else {
                    vert.Tangent = Vec3(0.0f, 0.0f, 0.0f);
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
            for (size_t i = 0; i < indices.size(); i += 3) {
                ModelVertex& v0 = vertices[indices[i]];
                ModelVertex& v1 = vertices[indices[i + 1]];
                ModelVertex& v2 = vertices[indices[i + 2]];

                Vec3 edge1 = v1.Position - v0.Position;
                Vec3 edge2 = v2.Position - v0.Position;
                float deltaU1 = v1.TexCoord.x - v0.TexCoord.x;
                float deltaV1 = v1.TexCoord.y - v0.TexCoord.y;
                float deltaU2 = v2.TexCoord.x - v0.TexCoord.x;
                float deltaV2 = v2.TexCoord.y - v0.TexCoord.y;

                float f = deltaU1 * deltaV2 - deltaU2 * deltaV1;
                Vec3 tangent;
                if (std::abs(f) > 0.00001f) {
                    float invF = 1.0f / f;
                    tangent.x = invF * (deltaV2 * edge1.x - deltaV1 * edge2.x);
                    tangent.y = invF * (deltaV2 * edge1.y - deltaV1 * edge2.y);
                    tangent.z = invF * (deltaV2 * edge1.z - deltaV1 * edge2.z);
                    tangent = tangent.Normalized();
                } else {
                    tangent = Vec3(1.0f, 0.0f, 0.0f);
                }

                v0.Tangent = (v0.Tangent + tangent).Normalized();
                v1.Tangent = (v1.Tangent + tangent).Normalized();
                v2.Tangent = (v2.Tangent + tangent).Normalized();
            }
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

        const bool hasGL = (glGenVertexArrays != nullptr);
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
            glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Tangent));

            glBindVertexArray(0);
        }

        sub.VertexCount = vertices.size();
        sub.IndexCount = indices.size();
        sub.HasIndices = true;
        sub.FBXMeshIndex = m;
        sub.MaterialIndex = subMatIndex;

        if (hasSkin) {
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

    const bool hasGL = (glGenVertexArrays != nullptr);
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
    for (auto& sub : m_Submeshes) {
        if (glDeleteVertexArrays != nullptr) {
            for (auto& lod : sub.LODs) {
                if (lod.VAO) glDeleteVertexArrays(1, &lod.VAO);
                if (lod.EBO) glDeleteBuffers(1, &lod.EBO);
            }
            if (sub.VAO) glDeleteVertexArrays(1, &sub.VAO);
            if (sub.VBO) glDeleteBuffers(1, &sub.VBO);
            if (sub.EBO) glDeleteBuffers(1, &sub.EBO);
            if (sub.SkinInfluenceVBO) glDeleteBuffers(1, &sub.SkinInfluenceVBO);
            if (sub.SkinMatrixTexture) glDeleteTextures(1, &sub.SkinMatrixTexture);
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

int Model::FindNodeIndex(const std::string& name) const {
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

std::vector<std::string> Model::GetBoneNames() const {
    if (m_IsEMMModel && !m_EMMBoneNames.empty()) {
        return m_EMMBoneNames;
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
            "assets/textures/manny",
            modelDir / "textures",
            modelDir,
            "assets/models/player/ue5_manny/textures"
        };
        for (const auto& d : dirs) {
            if (std::filesystem::exists(d / "T_Manny_01_D.png")) return d;
        }
        return "assets/textures/manny";
    };
    const std::filesystem::path texDir = findTexDir();

    std::shared_ptr<Texture2D> albedoMat[2];
    std::shared_ptr<Texture2D> normalMat[2];
    std::shared_ptr<Texture2D> ormMat[2];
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

        // Compute smooth vertex tangents
        for (size_t i = 0; i + 2 < meshIndices.size(); i += 3) {
            ModelVertex& v0 = vertices[meshIndices[i]];
            ModelVertex& v1 = vertices[meshIndices[i + 1]];
            ModelVertex& v2 = vertices[meshIndices[i + 2]];

            Vec3 edge1 = v1.Position - v0.Position;
            Vec3 edge2 = v2.Position - v0.Position;
            float deltaU1 = v1.TexCoord.x - v0.TexCoord.x;
            float deltaV1 = v1.TexCoord.y - v0.TexCoord.y;
            float deltaU2 = v2.TexCoord.x - v0.TexCoord.x;
            float deltaV2 = v2.TexCoord.y - v0.TexCoord.y;

            float det = deltaU1 * deltaV2 - deltaU2 * deltaV1;
            Vec3 tangent = (std::abs(det) > 1e-6f)
                ? ((edge1 * deltaV2 - edge2 * deltaV1) * (1.0f / det)).Normalized()
                : Vec3(1.0f, 0.0f, 0.0f);
            v0.Tangent += tangent;
            v1.Tangent += tangent;
            v2.Tangent += tangent;
        }
        for (auto& mv : vertices) {
            Vec3 t = mv.Tangent - mv.Normal * Vec3::Dot(mv.Normal, mv.Tangent);
            mv.Tangent = (t.LengthSquared() > 1e-5f) ? t.Normalized() : Vec3(1.0f, 0.0f, 0.0f);
        }

        Submesh sub;
        sub.Bounds = {minPos, maxPos};
        sub.VertexCount = vertices.size();
        sub.IndexCount = meshIndices.size();
        sub.HasIndices = true;
        sub.FBXMeshIndex = pIdx;
        sub.MaterialIndex = std::clamp(part.material, 0, 1);
        sub.AlbedoMap = albedoMat[sub.MaterialIndex] ? albedoMat[sub.MaterialIndex] : m_AlbedoMap;
        sub.NormalMap = normalMat[sub.MaterialIndex];
        sub.ORMMap = ormMat[sub.MaterialIndex];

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
        glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), (void*)offsetof(ModelVertex, Tangent));

        sub.SkinClusterCount = numBones;
        sub.SkinMatrixData.resize(numBones * 16, 0.0f);
        for (size_t b = 0; b < numBones; ++b) {
            Mat4 id = Mat4::Identity();
            std::memcpy(&sub.SkinMatrixData[b * 16], id.m, 16 * sizeof(float));
        }
        sub.PrevSkinMatrixData = sub.SkinMatrixData;

        glGenBuffers(1, &sub.SkinInfluenceVBO);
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

    std::cout << "[HELA OK] UE5 Manny EMM Model Loaded: '" << m_Name << "' ("
              << m_TotalTriangles << " Tris, " << m_TotalVertices << " Verts, "
              << numBones << " Bones, " << m_Submeshes.size() << " PBR Parts) from " << filepath << std::endl;
    std::cout << "[HELA EMM BOUNDS] min=(" << minPos.x << "," << minPos.y << "," << minPos.z
              << ") max=(" << maxPos.x << "," << maxPos.y << "," << maxPos.z << ") height="
              << (maxPos.y - minPos.y) << " width=" << (maxPos.x - minPos.x)
              << " depth=" << (maxPos.z - minPos.z) << std::endl;
    return m_Loaded;
}

bool Model::UploadSkinningPalette(const std::vector<Mat4>& palette, const std::unordered_map<std::string, Mat4>* boneGlobals) {
    if (!m_Loaded || palette.empty()) return false;
    m_LastAppliedPoseData.clear();
    if (boneGlobals && !boneGlobals->empty()) {
        m_EvaluatedNodeTransforms = *boneGlobals;
    }

    bool updated = false;
    for (Submesh& sub : m_Submeshes) {
        if (sub.SkinMatrixTexture == 0 || sub.SkinClusterCount == 0) continue;
        const size_t count = std::min(sub.SkinClusterCount, palette.size());
        for (size_t b = 0; b < count; ++b) {
            std::memcpy(&sub.SkinMatrixData[b * 16], palette[b].m, 16 * sizeof(float));
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, sub.SkinMatrixTexture);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 4, static_cast<GLsizei>(sub.SkinClusterCount),
                        GL_RGBA, GL_FLOAT, sub.SkinMatrixData.data());
        updated = true;
    }
    glBindTexture(GL_TEXTURE_2D, 0);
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

std::shared_ptr<Model> ModelManager::GetOrLoadModel(const std::string& filepath) {
    if (filepath.empty()) return nullptr;

    auto it = s_ModelCache.find(filepath);
    if (it != s_ModelCache.end()) {
        return it->second;
    }

    auto model = LoadStandaloneModel(filepath);
    if (model && model->IsLoaded()) {
        s_ModelCache[filepath] = model;
        return model;
    }
    return nullptr;
}

std::shared_ptr<Model> ModelManager::LoadStandaloneModel(const std::string& filepath) {
    if (filepath.empty()) return nullptr;

    auto model = std::make_shared<Model>();
    std::string ext = std::filesystem::path(filepath).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

    bool loaded = false;
    if (ext == ".emm") {
        loaded = model->LoadFromEMM(filepath);
    } else if (ext == ".gltf" || ext == ".glb") {
        loaded = model->LoadFromGLTF(filepath);
    } else if (ext == ".fbx") {
        loaded = model->LoadFromFBX(filepath);
    } else {
        loaded = model->LoadFromOBJ(filepath);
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

void ModelManager::Clear() {
    s_ModelCache.clear();
}

} // namespace Hela
