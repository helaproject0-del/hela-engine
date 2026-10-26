#include "Model.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <cmath>
#include <algorithm>
#include <unordered_map>
#include <filesystem>

#define CGLTF_IMPLEMENTATION
#include "../Vendor/cgltf.h"
#include "../Vendor/ufbx.h"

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
    AutoDetectTextures();

    std::cout << "[HELA OK] 3D Model Loaded: '" << m_Name << "' (" << m_TotalTriangles << " Tris, "
              << m_TotalVertices << " Verts) from " << filepath << std::endl;
    return true;
}

void Model::AutoDetectTextures() {
    std::filesystem::path modelPath(m_FilePath);
    std::filesystem::path dir = modelPath.parent_path();
    if (!std::filesystem::exists(dir)) return;

    std::vector<std::filesystem::path> searchDirs = { dir, dir / "textures", dir / "Textures", dir / "tex", dir / "Tex" };
    if (dir.has_parent_path()) {
        searchDirs.push_back(dir.parent_path() / "textures");
    }

    std::vector<std::filesystem::path> candidateImages;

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

            candidateImages.push_back(entry.path());

            std::string stemLower = entry.path().stem().string();
            std::transform(stemLower.begin(), stemLower.end(), stemLower.begin(), ::tolower);

            if (!m_AlbedoMap && (stemLower.find("diff") != std::string::npos || stemLower.find("albedo") != std::string::npos ||
                                 stemLower.find("basecolor") != std::string::npos || stemLower.find("col") != std::string::npos ||
                                 stemLower.find("color") != std::string::npos || stemLower.find("d_1k") != std::string::npos)) {
                m_AlbedoMap = Texture2D::GetOrLoad(entry.path().string());
            } else if (!m_NormalMap && (stemLower.find("nor") != std::string::npos || stemLower.find("normal") != std::string::npos || stemLower.find("nrm") != std::string::npos)) {
                m_NormalMap = Texture2D::GetOrLoad(entry.path().string());
            } else if (!m_RoughnessMap && (stemLower.find("rough") != std::string::npos || stemLower.find("arm") != std::string::npos || stemLower.find("metal") != std::string::npos || stemLower.find("rgh") != std::string::npos)) {
                m_RoughnessMap = Texture2D::GetOrLoad(entry.path().string());
            }
        }
    }

    // Fallback: If no albedo map matched by name but images exist, take the first non-normal image
    if (!m_AlbedoMap && !candidateImages.empty()) {
        for (const auto& p : candidateImages) {
            std::string stem = p.stem().string();
            std::transform(stem.begin(), stem.end(), stem.begin(), ::tolower);
            if (stem.find("nor") == std::string::npos && stem.find("rough") == std::string::npos && stem.find("arm") == std::string::npos) {
                m_AlbedoMap = Texture2D::GetOrLoad(p.string());
                break;
            }
        }
    }

    if (m_AlbedoMap) {
        m_HasCustomTextures = true;
        std::cout << "[HELA MODEL] Auto-detected PBR Textures for '" << m_Name << "' (Albedo: " << m_AlbedoMap->GetWidth() << "x" << m_AlbedoMap->GetHeight() << ")!" << std::endl;
    }
}

void Model::BindCustomTextures() const {
    if (m_AlbedoMap && m_AlbedoMap->GetRendererID() != 0) {
        m_AlbedoMap->Bind(0);
    } else {
        auto defWhite = Texture2D::GetDefaultWhite();
        if (defWhite) defWhite->Bind(0);
    }

    if (m_NormalMap && m_NormalMap->GetRendererID() != 0) {
        m_NormalMap->Bind(1);
    } else {
        auto defNormal = Texture2D::GetDefaultFlatNormal();
        if (defNormal) defNormal->Bind(1);
    }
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
                    m_AlbedoMap = Texture2D::GetOrLoad(p.string());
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
            m_AlbedoMap = Texture2D::GetOrLoad(p.string());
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
    }
    std::cout << "[HELA OK] glTF 3D Model Loaded: '" << m_Name << "' (" << m_TotalTriangles << " Tris, " << m_TotalVertices << " Verts) from " << filepath << std::endl;
    return m_Loaded;
}

bool Model::LoadFromFBX(const std::string& filepath) {
    m_FilePath = filepath;
    m_Name = std::filesystem::path(filepath).stem().string();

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

    Vec3 minPos(1e9f, 1e9f, 1e9f);
    Vec3 maxPos(-1e9f, -1e9f, -1e9f);

    for (size_t m = 0; m < scene->meshes.count; ++m) {
        ufbx_mesh* mesh = scene->meshes.data[m];
        if (!mesh || mesh->num_triangles == 0) continue;

        std::vector<ModelVertex> vertices;
        std::vector<uint32_t> indices;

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
                vert.Position = Vec3(static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z));

                if (mesh->vertex_normal.exists) {
                    ufbx_vec3 n = ufbx_get_vertex_vec3(&mesh->vertex_normal, idx);
                    vert.Normal = Vec3(static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z));
                } else {
                    vert.Normal = Vec3(0.0f, 1.0f, 0.0f);
                }

                if (mesh->vertex_uv.exists) {
                    ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, idx);
                    vert.TexCoord = Vec2(static_cast<float>(uv.x), static_cast<float>(uv.y));
                } else {
                    vert.TexCoord = Vec2(vert.Position.x, vert.Position.z);
                }

                if (mesh->vertex_tangent.exists) {
                    ufbx_vec3 tan = ufbx_get_vertex_vec3(&mesh->vertex_tangent, idx);
                    vert.Tangent = Vec3(static_cast<float>(tan.x), static_cast<float>(tan.y), static_cast<float>(tan.z));
                } else {
                    vert.Tangent = Vec3(0.0f, 0.0f, 0.0f);
                }

                vert.Color = Vec3(1.0f, 1.0f, 1.0f);

                minPos.x = std::min(minPos.x, vert.Position.x);
                minPos.y = std::min(minPos.y, vert.Position.y);
                minPos.z = std::min(minPos.z, vert.Position.z);

                maxPos.x = std::max(maxPos.x, vert.Position.x);
                maxPos.y = std::max(maxPos.y, vert.Position.y);
                maxPos.z = std::max(maxPos.z, vert.Position.z);

                indices.push_back(static_cast<uint32_t>(vertices.size()));
                vertices.push_back(vert);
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
        m_Submeshes.push_back(sub);

        m_TotalVertices += vertices.size();
        m_TotalTriangles += indices.size() / 3;
    }

    // Check material textures from FBX scene
    for (size_t t = 0; t < scene->textures.count; ++t) {
        ufbx_texture* tex = scene->textures.data[t];
        if (!tex) continue;
        std::string texFile;
        if (tex->filename.length > 0) texFile = tex->filename.data;
        else if (tex->relative_filename.length > 0) texFile = tex->relative_filename.data;
        if (!texFile.empty()) {
            std::filesystem::path tp(texFile);
            std::filesystem::path fullTp = std::filesystem::path(filepath).parent_path() / tp.filename();
            if (std::filesystem::exists(fullTp) && !m_AlbedoMap) {
                m_AlbedoMap = Texture2D::GetOrLoad(fullTp.string());
                if (m_AlbedoMap) m_HasCustomTextures = true;
            }
        }
    }

    ufbx_free_scene(scene);

    m_BoundingBox.min = minPos;
    m_BoundingBox.max = maxPos;
    m_Loaded = !m_Submeshes.empty();
    if (m_Loaded) {
        AutoDetectTextures();
    }
    std::cout << "[HELA OK] FBX 3D Model Loaded: '" << m_Name << "' (" << m_TotalTriangles << " Tris, " << m_TotalVertices << " Verts) from " << filepath << std::endl;
    return m_Loaded;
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
        if (!it->second->HasCustomTextures()) {
            it->second->AutoDetectTextures();
        }
        return it->second;
    }

    auto model = std::make_shared<Model>();
    std::string ext = std::filesystem::path(filepath).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

    bool loaded = false;
    if (ext == ".gltf" || ext == ".glb") {
        loaded = model->LoadFromGLTF(filepath);
    } else if (ext == ".fbx") {
        loaded = model->LoadFromFBX(filepath);
    } else {
        loaded = model->LoadFromOBJ(filepath);
    }

    if (loaded) {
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
