#include "Model.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <cmath>
#include <algorithm>
#include <unordered_map>
#include <filesystem>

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

    m_Submeshes.push_back(submesh);
    m_TotalVertices = uniqueVertices.size();
    m_TotalTriangles = indices.size() / 3;
    m_BoundingBox = {minPos, maxPos};
    m_Loaded = true;

    std::cout << "[HELA OK] 3D Model Loaded: '" << m_Name << "' (" << m_TotalTriangles << " Tris, "
              << m_TotalVertices << " Verts) from " << filepath << std::endl;
    return true;
}

void Model::Draw() const {
    if (!m_Loaded) return;

    for (const auto& sub : m_Submeshes) {
        glBindVertexArray(sub.VAO);
        if (sub.HasIndices) {
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(sub.IndexCount), GL_UNSIGNED_INT, nullptr);
        } else {
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(sub.VertexCount));
        }
    }
    glBindVertexArray(0);
}

Model::~Model() {
    for (auto& sub : m_Submeshes) {
        if (sub.VAO) glDeleteVertexArrays(1, &sub.VAO);
        if (sub.VBO) glDeleteBuffers(1, &sub.VBO);
        if (sub.EBO) glDeleteBuffers(1, &sub.EBO);
    }
    m_Submeshes.clear();
}

std::shared_ptr<Model> ModelManager::GetOrLoadModel(const std::string& filepath) {
    if (filepath.empty()) return nullptr;

    auto it = s_ModelCache.find(filepath);
    if (it != s_ModelCache.end()) {
        return it->second;
    }

    auto model = std::make_shared<Model>();
    if (model->LoadFromOBJ(filepath)) {
        s_ModelCache[filepath] = model;
        return model;
    }
    return nullptr;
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
