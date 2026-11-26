#include <glad/glad.h>
#include "EditorHelpers.h"
#include "../Core/PngWriter.h"
#include "../Renderer/Model.h"
#include "../Renderer/Texture.h"
#include "../Renderer/SurfelSystem.h"
#include "../NEXUS/Serialization/PLYImporter.h"
#include "../Vendor/cgltf.h"
#include "../Vendor/stb_image.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#include <commdlg.h>
#endif

namespace fs = std::filesystem;

namespace Hela {
namespace {

constexpr float kPi = 3.14159265358979323846f;

struct AI3DGenWorkerState {
    std::mutex Mutex;
    std::thread Worker;
    std::atomic<bool> Running{ false };
    std::atomic<bool> HasFinishedResult{ false };

    float Progress = 0.0f;
    std::string StatusText = "Ready — Enter a prompt or pick an image to generate a 3D PBR Mesh / 3DGS.";
    std::string ErrorMessage;
    std::string OutputGlbPath;
    std::string OutputPlyPath;
    std::string OutputHSurfPath;
    std::string OutputPreviewPath;
    bool LastSuccess = false;

    ~AI3DGenWorkerState() {
        if (Worker.joinable()) {
            Worker.join();
        }
    }
};

AI3DGenWorkerState g_AI3DWorker;

struct AI3DLibraryThumbEntry {
    std::shared_ptr<Texture2D> Texture;
    std::string PreviewPath;
    float YawDeg = 32.0f;
    uint32_t ElementCount = 0;   // Triangles for meshes, splats for .ply
    uint32_t VertexCount = 0;
    bool AttemptedLoad = false;
    bool RenderedFrom3D = false;
};

std::unordered_map<std::string, AI3DLibraryThumbEntry> g_AI3DThumbCache;

std::string ToLowerCopy(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

bool EndsWithInsensitive(const std::string& str, const std::string& suffix) {
    if (suffix.size() > str.size()) return false;
    return ToLowerCopy(str.substr(str.size() - suffix.size())) == ToLowerCopy(suffix);
}

std::string FormatAssetDisplayName(const fs::path& assetPath) {
    std::string stem = assetPath.stem().string();
    // Strip trailing random 4-6 digit timestamp suffix (e.g. "test_lantern_80788" -> "Test Lantern")
    const size_t lastUnderscore = stem.rfind('_');
    if (lastUnderscore != std::string::npos && lastUnderscore + 1 < stem.size()) {
        bool allDigits = true;
        const size_t suffixLen = stem.size() - lastUnderscore - 1;
        if (suffixLen >= 4 && suffixLen <= 8) {
            for (size_t i = lastUnderscore + 1; i < stem.size(); ++i) {
                if (!std::isdigit(static_cast<unsigned char>(stem[i]))) {
                    allDigits = false;
                    break;
                }
            }
            if (allDigits && lastUnderscore > 0) {
                stem = stem.substr(0, lastUnderscore);
            }
        }
    }
    bool capNext = true;
    for (char& c : stem) {
        if (c == '_' || c == '-') {
            c = ' ';
            capNext = true;
        } else if (capNext) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            capNext = false;
        }
    }
    return stem.empty() ? assetPath.filename().string() : stem;
}

std::string GetPreviewPathForAsset(const fs::path& assetPath, bool isPly, bool preferDedicatedPly = false) {
    const fs::path dir = assetPath.parent_path();
    const std::string stem = assetPath.stem().string();
    const fs::path sharedPath = dir / (stem + "_preview.png");
    const fs::path plyDedicatedPath = dir / (stem + "_ply_preview.png");

    std::error_code ec;
    if (isPly) {
        if (fs::exists(plyDedicatedPath, ec) && fs::file_size(plyDedicatedPath, ec) > 256) {
            return plyDedicatedPath.generic_string();
        }
        const bool siblingGlbExists = fs::exists(dir / (stem + ".glb"), ec) ||
                                      fs::exists(dir / (stem + ".gltf"), ec);
        if (preferDedicatedPly && siblingGlbExists) {
            return plyDedicatedPath.generic_string();
        }
    }
    return sharedPath.generic_string();
}

// ============================================================================
// Native C++ 3D Studio Thumbnail Renderer (2x2 SSAA Software PBR & 3DGS)
// Works identically across Vulkan 1.3, DirectX 12, OpenGL, and headless tests.
// ============================================================================

struct EmbeddedAlbedoImage {
    int Width = 0;
    int Height = 0;
    std::vector<uint8_t> Pixels; // RGBA8

    [[nodiscard]] bool Valid() const noexcept {
        return Width > 0 && Height > 0 && Pixels.size() == static_cast<size_t>(Width) * static_cast<size_t>(Height) * 4u;
    }

    [[nodiscard]] Vec3 SampleLinear(float u, float v) const noexcept {
        if (!Valid()) return { 0.65f, 0.62f, 0.58f };
        u = u - std::floor(u);
        v = v - std::floor(v);
        const float fx = u * static_cast<float>(Width - 1);
        const float fy = v * static_cast<float>(Height - 1);
        const int x0 = std::clamp(static_cast<int>(fx), 0, Width - 1);
        const int y0 = std::clamp(static_cast<int>(fy), 0, Height - 1);
        const int x1 = std::min(x0 + 1, Width - 1);
        const int y1 = std::min(y0 + 1, Height - 1);
        const float tx = fx - static_cast<float>(x0);
        const float ty = fy - static_cast<float>(y0);

        auto fetch = [&](int x, int y) -> Vec3 {
            const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(Width) + static_cast<size_t>(x)) * 4u;
            const float r = static_cast<float>(Pixels[idx + 0]) / 255.0f;
            const float g = static_cast<float>(Pixels[idx + 1]) / 255.0f;
            const float b = static_cast<float>(Pixels[idx + 2]) / 255.0f;
            // sRGB -> Linear approximation
            return { r * r, g * g, b * b };
        };
        const Vec3 c00 = fetch(x0, y0);
        const Vec3 c10 = fetch(x1, y0);
        const Vec3 c01 = fetch(x0, y1);
        const Vec3 c11 = fetch(x1, y1);
        const Vec3 top = c00 * (1.0f - tx) + c10 * tx;
        const Vec3 bot = c01 * (1.0f - tx) + c11 * tx;
        return top * (1.0f - ty) + bot * ty;
    }
};

void TryDecodeEmbeddedGltfBaseColor(const std::string& modelPath, EmbeddedAlbedoImage& outImg) {
    outImg = {};
    const std::string ext = ToLowerCopy(fs::path(modelPath).extension().string());
    if (ext == ".obj") {
        const fs::path dir = fs::path(modelPath).parent_path();
        const std::string stem = fs::path(modelPath).stem().string();
        const fs::path albedoCandidate = dir / (stem + "_albedo.png");
        std::error_code ec;
        if (fs::exists(albedoCandidate, ec)) {
            int w = 0, h = 0, ch = 0;
            stbi_set_flip_vertically_on_load(1);
            unsigned char* pixels = stbi_load(albedoCandidate.string().c_str(), &w, &h, &ch, 4);
            stbi_set_flip_vertically_on_load(0);
            if (pixels && w > 0 && h > 0) {
                outImg.Width = w;
                outImg.Height = h;
                outImg.Pixels.assign(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
                stbi_image_free(pixels);
            }
        }
        return;
    }
    if (ext != ".glb" && ext != ".gltf") return;

    cgltf_options options{};
    cgltf_data* data = nullptr;
    if (cgltf_parse_file(&options, modelPath.c_str(), &data) != cgltf_result_success || !data) {
        return;
    }
    if (cgltf_load_buffers(&options, data, modelPath.c_str()) != cgltf_result_success) {
        cgltf_free(data);
        return;
    }

    const cgltf_image* chosenImage = nullptr;
    for (cgltf_size i = 0; i < data->materials_count; ++i) {
        const cgltf_material& mat = data->materials[i];
        if (mat.has_pbr_metallic_roughness &&
            mat.pbr_metallic_roughness.base_color_texture.texture &&
            mat.pbr_metallic_roughness.base_color_texture.texture->image) {
            chosenImage = mat.pbr_metallic_roughness.base_color_texture.texture->image;
            break;
        }
    }
    if (!chosenImage && data->images_count > 0) {
        chosenImage = &data->images[0];
    }

    if (chosenImage) {
        int w = 0, h = 0, ch = 0;
        unsigned char* pixels = nullptr;
        stbi_set_flip_vertically_on_load(0);
        if (chosenImage->buffer_view && chosenImage->buffer_view->buffer && chosenImage->buffer_view->buffer->data) {
            const uint8_t* raw = static_cast<const uint8_t*>(chosenImage->buffer_view->buffer->data) +
                                 chosenImage->buffer_view->offset;
            const int len = static_cast<int>(chosenImage->buffer_view->size);
            if (len > 0) {
                pixels = stbi_load_from_memory(raw, len, &w, &h, &ch, 4);
            }
        } else if (chosenImage->uri && std::strncmp(chosenImage->uri, "data:", 5) != 0) {
            fs::path imgPath = fs::path(modelPath).parent_path() / chosenImage->uri;
            std::error_code ec;
            if (fs::exists(imgPath, ec)) {
                pixels = stbi_load(imgPath.string().c_str(), &w, &h, &ch, 4);
            }
        }
        if (pixels && w > 0 && h > 0) {
            outImg.Width = w;
            outImg.Height = h;
            outImg.Pixels.assign(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
            stbi_image_free(pixels);
        }
    }

    cgltf_free(data);
}

inline Vec3 ACESFilmicTonemap(const Vec3& x) noexcept {
    auto curve = [](float v) -> float {
        v = std::max(0.0f, v);
        const float a = 2.51f;
        const float b = 0.03f;
        const float c = 2.43f;
        const float d = 0.59f;
        const float e = 0.14f;
        return std::clamp((v * (a * v + b)) / (v * (c * v + d) + e), 0.0f, 1.0f);
    };
    return { curve(x.x), curve(x.y), curve(x.z) };
}

inline uint8_t LinearToSRGB8(float v) noexcept {
    const float clamped = std::clamp(v, 0.0f, 1.0f);
    const float srgb = std::pow(clamped, 1.0f / 2.2f);
    return static_cast<uint8_t>(std::clamp(std::lround(srgb * 255.0f), 0l, 255l));
}

void FillStudioBackdrop(std::vector<Vec3>& hdrBuf, int W, int H, bool isGaussianAccent) {
    hdrBuf.resize(static_cast<size_t>(W) * static_cast<size_t>(H));
    const float invW = 1.0f / static_cast<float>(W);
    const float invH = 1.0f / static_cast<float>(H);

    // Subtle cool cyan (PBR mesh) vs warm amber-slate (3DGS) studio spotlight tint
    const Vec3 glowTint = isGaussianAccent ? Vec3{ 0.15f, 0.135f, 0.115f } : Vec3{ 0.095f, 0.130f, 0.185f };
    const Vec3 cornerTint = { 0.014f, 0.018f, 0.028f };
    const Vec3 floorTint = { 0.022f, 0.028f, 0.042f };

    for (int y = 0; y < H; ++y) {
        const float ny = (static_cast<float>(y) + 0.5f) * invH; // 0 = top, 1 = bottom
        for (int x = 0; x < W; ++x) {
            const float nx = (static_cast<float>(x) + 0.5f) * invW;
            // Studio cyclorama radial softbox glow centered slightly above midpoint
            const float dx = (nx - 0.50f) * 1.45f;
            const float dy = (ny - 0.40f) * 1.35f;
            const float r2 = dx * dx + dy * dy;
            const float spot = std::exp(-r2 * 1.85f);

            Vec3 col = cornerTint * (1.0f - spot) + glowTint * spot;

            // Subtle turntable plinth horizon below y = 0.76
            if (ny > 0.74f) {
                const float t = std::clamp((ny - 0.74f) / 0.26f, 0.0f, 1.0f);
                const float horizonSheen = std::exp(-std::pow((ny - 0.755f) * 42.0f, 2.0f)) *
                                           std::exp(-std::pow((nx - 0.5f) * 2.4f, 2.0f));
                col = col * (1.0f - t * 0.55f) + floorTint * (t * 0.55f);
                col = col + (isGaussianAccent ? Vec3{ 0.08f, 0.065f, 0.03f } : Vec3{ 0.035f, 0.075f, 0.105f }) * (horizonSheen * 0.55f);
            }

            // Soft elliptical ambient-occlusion contact shadow directly under subject
            const float sdx = (nx - 0.50f) / 0.30f;
            const float sdy = (ny - 0.855f) / 0.058f;
            const float sr2 = sdx * sdx + sdy * sdy;
            if (sr2 < 4.5f) {
                const float shadow = 0.68f * std::exp(-sr2 * 1.35f);
                col = col * (1.0f - shadow);
            }

            hdrBuf[static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x)] = col;
        }
    }
}

bool RenderMeshStudioPreviewRGBA(const std::string& modelPath,
                                 float yawDeg,
                                 std::vector<uint8_t>& outRGBA256,
                                 uint32_t* outTriCount,
                                 uint32_t* outVertCount) {
    auto model = ModelManager::GetOrLoadModel(modelPath);
    if (!model || !model->IsLoaded() || model->GetSubmeshes().empty()) {
        return false;
    }

    // Gather tight bounding box + vertex color variance + stats
    Vec3 bMin{  std::numeric_limits<float>::max(),  std::numeric_limits<float>::max(),  std::numeric_limits<float>::max() };
    Vec3 bMax{ -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max() };
    Vec3 cMin{  std::numeric_limits<float>::max(),  std::numeric_limits<float>::max(),  std::numeric_limits<float>::max() };
    Vec3 cMax{ -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max() };
    uint32_t totalVerts = 0;
    uint32_t totalTris = 0;

    for (const auto& sub : model->GetSubmeshes()) {
        const auto& verts = sub.CPUBuffers_Vertices;
        if (verts.empty()) continue;
        totalVerts += static_cast<uint32_t>(verts.size());
        if (!sub.CPUBuffers_Indices.empty()) {
            totalTris += static_cast<uint32_t>(sub.CPUBuffers_Indices.size() / 3u);
        } else {
            totalTris += static_cast<uint32_t>(verts.size() / 3u);
        }
        for (const auto& v : verts) {
            if (!std::isfinite(v.Position.x) || !std::isfinite(v.Position.y) || !std::isfinite(v.Position.z)) continue;
            bMin.x = std::min(bMin.x, v.Position.x);
            bMin.y = std::min(bMin.y, v.Position.y);
            bMin.z = std::min(bMin.z, v.Position.z);
            bMax.x = std::max(bMax.x, v.Position.x);
            bMax.y = std::max(bMax.y, v.Position.y);
            bMax.z = std::max(bMax.z, v.Position.z);
            cMin.x = std::min(cMin.x, v.Color.x);
            cMin.y = std::min(cMin.y, v.Color.y);
            cMin.z = std::min(cMin.z, v.Color.z);
            cMax.x = std::max(cMax.x, v.Color.x);
            cMax.y = std::max(cMax.y, v.Color.y);
            cMax.z = std::max(cMax.z, v.Color.z);
        }
    }
    const bool hasMeaningfulVertexColors =
        ((cMax.x - cMin.x) > 0.04f || (cMax.y - cMin.y) > 0.04f || (cMax.z - cMin.z) > 0.04f);
    if (totalVerts == 0 || totalTris == 0 || bMin.x > bMax.x) {
        return false;
    }
    if (outTriCount) *outTriCount = totalTris;
    if (outVertCount) *outVertCount = totalVerts;

    // Decode embedded glTF baseColor texture if present (gives full PBR textured previews!)
    EmbeddedAlbedoImage embeddedAlbedo;
    TryDecodeEmbeddedGltfBaseColor(modelPath, embeddedAlbedo);
    const bool useEmbeddedTex = embeddedAlbedo.Valid();

    // Camera basis (turntable yaw + 17 deg studio elevation)
    const Vec3 center = (bMin + bMax) * 0.5f;
    const float yawRad = yawDeg * (kPi / 180.0f);
    const float pitchRad = 17.0f * (kPi / 180.0f);
    const Vec3 viewDir = Vec3{
        std::cos(pitchRad) * std::sin(yawRad),
        std::sin(pitchRad),
        std::cos(pitchRad) * std::cos(yawRad)
    }.Normalized();
    const Vec3 forward = viewDir * -1.0f;
    Vec3 right = Vec3::Cross(forward, Vec3{ 0.0f, 1.0f, 0.0f });
    if (right.LengthSquared() < 1e-6f) right = { 1.0f, 0.0f, 0.0f };
    right = right.Normalized();
    const Vec3 up = Vec3::Cross(right, forward).Normalized();

    const float fovYRad = 36.0f * (kPi / 180.0f);
    const float tanHalfFov = std::tan(fovYRad * 0.5f);
    const float fillFactor = 0.76f;

    // Exact tight frustum distance fit across actual vertices (sampled cleanly if huge)
    float requiredDist = 0.25f;
    for (const auto& sub : model->GetSubmeshes()) {
        const auto& verts = sub.CPUBuffers_Vertices;
        const size_t stride = std::max<size_t>(1, verts.size() / 4096u);
        for (size_t i = 0; i < verts.size(); i += stride) {
            const Vec3 d = verts[i].Position - center;
            const float rx = std::abs(Vec3::Dot(d, right));
            const float ry = std::abs(Vec3::Dot(d, up));
            const float rz = Vec3::Dot(d, viewDir);
            requiredDist = std::max(requiredDist, rz + rx / (fillFactor * tanHalfFov));
            requiredDist = std::max(requiredDist, rz + ry / (fillFactor * tanHalfFov));
        }
    }
    const float camDist = requiredDist * 1.05f;
    const Vec3 camPos = center + viewDir * camDist;

    // 2x2 SSAA high-res render target (512x512 -> 256x256 output)
    constexpr int kOutSize = 256;
    constexpr int kSS = 2;
    constexpr int kW = kOutSize * kSS;
    constexpr int kH = kOutSize * kSS;

    std::vector<Vec3> hdrColor;
    FillStudioBackdrop(hdrColor, kW, kH, false);
    std::vector<float> zBuf(static_cast<size_t>(kW) * static_cast<size_t>(kH), std::numeric_limits<float>::infinity());

    // 3-Point Unreal Studio Light Rig (in world space anchored to camera!)
    const Vec3 Lkey  = (right * 0.72f + up * 0.65f + viewDir * 0.42f).Normalized();
    const Vec3 Lfill = (right * -0.85f + up * 0.15f + viewDir * 0.35f).Normalized();
    const Vec3 Lrim  = (right * -0.45f + up * 0.62f - viewDir * 0.68f).Normalized();

    const Vec3 keyCol   = { 1.65f, 1.48f, 1.24f }; // Sculpted warm studio key softbox
    const Vec3 fillCol  = { 0.24f, 0.36f, 0.56f }; // Deep cool studio fill for rich 3D shadow contrast
    const Vec3 rimCol   = { 0.62f, 0.90f, 1.22f }; // Crisp cyan studio rim silhouette highlight
    const Vec3 skyAmb   = { 0.10f, 0.14f, 0.21f };
    const Vec3 gndAmb   = { 0.05f, 0.045f, 0.04f };
    const Vec3 clayBase = { 0.48f, 0.45f, 0.40f }; // Rich sculpted sandstone/granite clay (linear)

    const float halfW = 0.5f * static_cast<float>(kW);
    const float halfH = 0.5f * static_cast<float>(kH);
    const float projScaleX = halfW / tanHalfFov;
    const float projScaleY = halfH / tanHalfFov;

    struct ProjVert {
        float sx = 0.0f;
        float sy = 0.0f;
        float vz = 1.0f;
        float invZ = 1.0f;
        Vec3 worldPos{};
        Vec3 normal{};
        Vec3 color{};
        Vec2 uv{};
        bool valid = false;
    };

    std::vector<ProjVert> projVerts;

    auto edgeFn = [](float ax, float ay, float bx, float by, float px, float py) noexcept -> float {
        return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
    };

    for (const auto& sub : model->GetSubmeshes()) {
        const auto& verts = sub.CPUBuffers_Vertices;
        if (verts.empty()) continue;

        const bool hasIdx = !sub.CPUBuffers_Indices.empty();
        const size_t triCount = hasIdx ? (sub.CPUBuffers_Indices.size() / 3u) : (verts.size() / 3u);

        // Detect missing or uniform placeholder normals (e.g. legacy cached .hmesh with all (0,1,0))
        bool normalsLookValid = false;
        const Vec3 refN = verts[0].Normal;
        const size_t checkStep = std::max<size_t>(1, verts.size() / 512u);
        for (size_t i = 0; i < verts.size(); i += checkStep) {
            const Vec3& n = verts[i].Normal;
            if (n.LengthSquared() > 0.25f && (n - refN).LengthSquared() > 0.02f) {
                normalsLookValid = true;
                break;
            }
        }

        std::vector<Vec3> computedNormals;
        if (!normalsLookValid && triCount > 0) {
            computedNormals.assign(verts.size(), Vec3{ 0.0f, 0.0f, 0.0f });
            for (size_t t = 0; t < triCount; ++t) {
                const uint32_t i0 = hasIdx ? sub.CPUBuffers_Indices[t * 3u + 0u] : static_cast<uint32_t>(t * 3u + 0u);
                const uint32_t i1 = hasIdx ? sub.CPUBuffers_Indices[t * 3u + 1u] : static_cast<uint32_t>(t * 3u + 1u);
                const uint32_t i2 = hasIdx ? sub.CPUBuffers_Indices[t * 3u + 2u] : static_cast<uint32_t>(t * 3u + 2u);
                if (i0 >= verts.size() || i1 >= verts.size() || i2 >= verts.size()) continue;
                const Vec3 fn = Vec3::Cross(verts[i1].Position - verts[i0].Position,
                                            verts[i2].Position - verts[i0].Position);
                computedNormals[i0] = computedNormals[i0] + fn;
                computedNormals[i1] = computedNormals[i1] + fn;
                computedNormals[i2] = computedNormals[i2] + fn;
            }
            for (auto& cn : computedNormals) {
                const float lenSq = cn.LengthSquared();
                cn = (lenSq > 1e-12f) ? (cn * (1.0f / std::sqrt(lenSq))) : Vec3{ 0.0f, 1.0f, 0.0f };
            }
        }

        projVerts.resize(verts.size());
        for (size_t i = 0; i < verts.size(); ++i) {
            const auto& v = verts[i];
            const Vec3 rel = v.Position - camPos;
            const float vz = Vec3::Dot(rel, forward);
            ProjVert& pv = projVerts[i];
            if (vz <= 1e-4f || !std::isfinite(vz)) {
                pv.valid = false;
                continue;
            }
            const float vx = Vec3::Dot(rel, right);
            const float vy = Vec3::Dot(rel, up);
            const float invZ = 1.0f / vz;
            pv.sx = halfW + (vx * invZ) * projScaleX;
            pv.sy = halfH - (vy * invZ) * projScaleY;
            pv.vz = vz;
            pv.invZ = invZ;
            pv.worldPos = v.Position;
            pv.normal = normalsLookValid ? v.Normal : computedNormals[i];
            pv.color = v.Color;
            pv.uv = v.TexCoord;
            pv.valid = true;
        }

        for (size_t t = 0; t < triCount; ++t) {
            const uint32_t i0 = hasIdx ? sub.CPUBuffers_Indices[t * 3u + 0u] : static_cast<uint32_t>(t * 3u + 0u);
            const uint32_t i1 = hasIdx ? sub.CPUBuffers_Indices[t * 3u + 1u] : static_cast<uint32_t>(t * 3u + 1u);
            const uint32_t i2 = hasIdx ? sub.CPUBuffers_Indices[t * 3u + 2u] : static_cast<uint32_t>(t * 3u + 2u);
            if (i0 >= projVerts.size() || i1 >= projVerts.size() || i2 >= projVerts.size()) continue;

            const ProjVert& v0 = projVerts[i0];
            const ProjVert& v1 = projVerts[i1];
            const ProjVert& v2 = projVerts[i2];
            if (!v0.valid || !v1.valid || !v2.valid) continue;

            float area = edgeFn(v0.sx, v0.sy, v1.sx, v1.sy, v2.sx, v2.sy);
            if (std::abs(area) < 1e-5f) continue;

            // Ensure consistent positive winding for double-sided rasterization
            const ProjVert* p0 = &v0;
            const ProjVert* p1 = &v1;
            const ProjVert* p2 = &v2;
            if (area < 0.0f) {
                std::swap(p1, p2);
                area = -area;
            }
            const float invArea = 1.0f / area;

            const int minX = std::max(0, static_cast<int>(std::floor(std::min({ p0->sx, p1->sx, p2->sx }))));
            const int maxX = std::min(kW - 1, static_cast<int>(std::ceil(std::max({ p0->sx, p1->sx, p2->sx }))));
            const int minY = std::max(0, static_cast<int>(std::floor(std::min({ p0->sy, p1->sy, p2->sy }))));
            const int maxY = std::min(kH - 1, static_cast<int>(std::ceil(std::max({ p0->sy, p1->sy, p2->sy }))));
            if (minX > maxX || minY > maxY) continue;

            // Fallback geometric face normal if vertex normals are degenerate
            Vec3 faceN = Vec3::Cross(p1->worldPos - p0->worldPos, p2->worldPos - p0->worldPos);
            const float faceLenSq = faceN.LengthSquared();
            if (faceLenSq > 1e-12f) {
                faceN = faceN * (1.0f / std::sqrt(faceLenSq));
            } else {
                faceN = viewDir;
            }

            const Vec3 n0 = (p0->normal.LengthSquared() > 1e-4f) ? p0->normal.Normalized() : faceN;
            const Vec3 n1 = (p1->normal.LengthSquared() > 1e-4f) ? p1->normal.Normalized() : faceN;
            const Vec3 n2 = (p2->normal.LengthSquared() > 1e-4f) ? p2->normal.Normalized() : faceN;

            for (int py = minY; py <= maxY; ++py) {
                const float fy = static_cast<float>(py) + 0.5f;
                for (int px = minX; px <= maxX; ++px) {
                    const float fx = static_cast<float>(px) + 0.5f;
                    const float w0 = edgeFn(p1->sx, p1->sy, p2->sx, p2->sy, fx, fy) * invArea;
                    if (w0 < -1e-4f) continue;
                    const float w1 = edgeFn(p2->sx, p2->sy, p0->sx, p0->sy, fx, fy) * invArea;
                    if (w1 < -1e-4f) continue;
                    const float w2 = 1.0f - w0 - w1;
                    if (w2 < -1e-4f) continue;

                    const float invZ = w0 * p0->invZ + w1 * p1->invZ + w2 * p2->invZ;
                    if (invZ <= 1e-7f) continue;
                    const float depth = 1.0f / invZ;

                    const size_t pixIdx = static_cast<size_t>(py) * static_cast<size_t>(kW) + static_cast<size_t>(px);
                    if (depth >= zBuf[pixIdx]) continue;
                    zBuf[pixIdx] = depth;

                    // Perspective-correct weights
                    const float cw0 = (w0 * p0->invZ) * depth;
                    const float cw1 = (w1 * p1->invZ) * depth;
                    const float cw2 = (w2 * p2->invZ) * depth;

                    Vec3 N = n0 * cw0 + n1 * cw1 + n2 * cw2;
                    const float nLen = N.Length();
                    N = (nLen > 1e-5f) ? (N * (1.0f / nLen)) : faceN;

                    const Vec3 worldP = p0->worldPos * cw0 + p1->worldPos * cw1 + p2->worldPos * cw2;
                    const Vec3 V = (camPos - worldP).Normalized();
                    if (Vec3::Dot(N, V) < 0.0f) {
                        N = N * -1.0f;
                    }

                    // Surface base albedo
                    Vec3 albedo = clayBase;
                    if (useEmbeddedTex) {
                        const float u = p0->uv.x * cw0 + p1->uv.x * cw1 + p2->uv.x * cw2;
                        const float v = p0->uv.y * cw0 + p1->uv.y * cw1 + p2->uv.y * cw2;
                        albedo = embeddedAlbedo.SampleLinear(u, v);
                    } else if (hasMeaningfulVertexColors) {
                        Vec3 vc = p0->color * cw0 + p1->color * cw1 + p2->color * cw2;
                        albedo = { vc.x * vc.x, vc.y * vc.y, vc.z * vc.z };
                    }

                    // 3-Point Studio PBR Shading (Diffuse + Blinn-Phong Specular + Fresnel Rim)
                    const float ndlKey  = std::max(0.0f, Vec3::Dot(N, Lkey));
                    const float ndlFill = std::max(0.0f, Vec3::Dot(N, Lfill));
                    const float ndlRim  = std::max(0.0f, Vec3::Dot(N, Lrim));
                    const float ndv     = std::max(0.0f, Vec3::Dot(N, V));

                    const Vec3 Hkey = (Lkey + V).Normalized();
                    const float specKey = std::pow(std::max(0.0f, Vec3::Dot(N, Hkey)), 36.0f) * 0.24f;
                    const Vec3 Hrim = (Lrim + V).Normalized();
                    const float specRim = std::pow(std::max(0.0f, Vec3::Dot(N, Hrim)), 20.0f) * 0.16f;
                    const float fresnel = std::pow(1.0f - ndv, 3.2f) * 0.34f;

                    // Soft vertical height-based AO grounding near object's base
                    const float hNorm = std::clamp((worldP.y - bMin.y) / std::max(1e-4f, bMax.y - bMin.y), 0.0f, 1.0f);
                    const float baseAO = 0.72f + 0.28f * std::sqrt(hNorm);

                    const float hemi = N.y * 0.5f + 0.5f;
                    const Vec3 ambient = (gndAmb * (1.0f - hemi) + skyAmb * hemi) * baseAO;

                    const Vec3 diffIrradiance = ambient + keyCol * ndlKey + fillCol * ndlFill + rimCol * (ndlRim * 0.48f);
                    Vec3 lit = Vec3{
                        albedo.x * diffIrradiance.x,
                        albedo.y * diffIrradiance.y,
                        albedo.z * diffIrradiance.z
                    } + keyCol * specKey
                      + rimCol * (specRim + fresnel * (0.45f + 0.55f * std::max(0.0f, Vec3::Dot(N, up))));

                    hdrColor[pixIdx] = lit;
                }
            }
        }
    }

    // 2x2 SSAA Box Downsample + ACES Filmic Tonemap -> 256x256 RGBA8
    outRGBA256.resize(static_cast<size_t>(kOutSize) * static_cast<size_t>(kOutSize) * 4u);
    for (int y = 0; y < kOutSize; ++y) {
        for (int x = 0; x < kOutSize; ++x) {
            const Vec3 c00 = hdrColor[static_cast<size_t>(y * 2 + 0) * kW + static_cast<size_t>(x * 2 + 0)];
            const Vec3 c10 = hdrColor[static_cast<size_t>(y * 2 + 0) * kW + static_cast<size_t>(x * 2 + 1)];
            const Vec3 c01 = hdrColor[static_cast<size_t>(y * 2 + 1) * kW + static_cast<size_t>(x * 2 + 0)];
            const Vec3 c11 = hdrColor[static_cast<size_t>(y * 2 + 1) * kW + static_cast<size_t>(x * 2 + 1)];
            const Vec3 avg = (c00 + c10 + c01 + c11) * 0.25f;
            const Vec3 mapped = ACESFilmicTonemap(avg);

            const size_t dst = (static_cast<size_t>(y) * static_cast<size_t>(kOutSize) + static_cast<size_t>(x)) * 4u;
            outRGBA256[dst + 0] = LinearToSRGB8(mapped.x);
            outRGBA256[dst + 1] = LinearToSRGB8(mapped.y);
            outRGBA256[dst + 2] = LinearToSRGB8(mapped.z);
            outRGBA256[dst + 3] = 255;
        }
    }
    return true;
}

bool RenderSurfelStudioPreviewRGBA(const std::string& hsurfPath,
                                   float yawDeg,
                                   std::vector<uint8_t>& outRGBA256,
                                   uint32_t* outSurfelCount) {
    SurfelModel model;
    if (!model.LoadFromHSurf(hsurfPath) || model.IsEmpty()) {
        return false;
    }
    if (outSurfelCount) *outSurfelCount = static_cast<uint32_t>(model.Count());

    const Vec3 center = model.Center;
    const Vec3 halfExt = (model.BoundingBoxMax - model.BoundingBoxMin) * 0.5f;
    const float radius = std::max(0.1f, halfExt.Length());

    const float yawRad = yawDeg * (kPi / 180.0f);
    const float pitchRad = 18.0f * (kPi / 180.0f);
    const Vec3 viewDir = Vec3{
        std::cos(pitchRad) * std::sin(yawRad),
        std::sin(pitchRad),
        std::cos(pitchRad) * std::cos(yawRad)
    }.Normalized();
    const Vec3 forward = viewDir * -1.0f;
    Vec3 right = Vec3::Cross(forward, Vec3{ 0.0f, 1.0f, 0.0f });
    if (right.LengthSquared() < 1e-6f) right = { 1.0f, 0.0f, 0.0f };
    right = right.Normalized();
    const Vec3 up = Vec3::Cross(right, forward).Normalized();

    const float fovYRad = 38.0f * (kPi / 180.0f);
    const float tanHalfFov = std::tan(fovYRad * 0.5f);
    const float camDist = (radius / (0.75f * tanHalfFov));
    const Vec3 camPos = center + viewDir * camDist;

    constexpr int kSize = 256;
    const float halfSize = 0.5f * static_cast<float>(kSize);
    const float focalPx = halfSize / tanHalfFov;

    std::vector<Vec3> hdrColor;
    FillStudioBackdrop(hdrColor, kSize, kSize, false);
    std::vector<float> zBuf(static_cast<size_t>(kSize) * static_cast<size_t>(kSize), std::numeric_limits<float>::infinity());

    // 3-Point Light Rig
    const Vec3 Lkey  = (right * 0.72f + up * 0.65f + viewDir * 0.42f).Normalized();
    const Vec3 Lfill = (right * -0.85f + up * 0.15f + viewDir * 0.35f).Normalized();
    const Vec3 Lrim  = (right * -0.45f + up * 0.62f - viewDir * 0.68f).Normalized();

    const Vec3 keyCol  = { 1.60f, 1.45f, 1.25f };
    const Vec3 fillCol = { 0.25f, 0.38f, 0.58f };
    const Vec3 rimCol  = { 0.65f, 0.92f, 1.25f };
    const Vec3 ambient = { 0.12f, 0.15f, 0.22f };

    for (const auto& s : model.Surfels) {
        const Vec3 rel = s.Position - camPos;
        const float vz = Vec3::Dot(rel, forward);
        if (vz <= 0.02f) continue;

        const float vx = Vec3::Dot(rel, right);
        const float vy = Vec3::Dot(rel, up);
        const float sx = halfSize + (vx / vz) * focalPx;
        const float sy = halfSize - (vy / vz) * focalPx;
        const float radPx = std::clamp((s.Radius / vz) * focalPx * 1.25f, 1.5f, 25.0f);

        const int rInt = static_cast<int>(std::ceil(radPx));
        const int minX = std::max(0, static_cast<int>(std::floor(sx)) - rInt);
        const int maxX = std::min(kSize - 1, static_cast<int>(std::ceil(sx)) + rInt);
        const int minY = std::max(0, static_cast<int>(std::floor(sy)) - rInt);
        const int maxY = std::min(kSize - 1, static_cast<int>(std::ceil(sy)) + rInt);
        const float invR2 = 1.0f / (radPx * radPx);

        // Surface normal & PBR unpack
        Vec3 N = s.Normal.LengthSquared() > 0.1f ? s.Normal.Normalized() : Vec3{0, 1, 0};
        const Vec3 V = (camPos - s.Position).Normalized();
        if (Vec3::Dot(N, V) < 0.0f) N = N * -1.0f;

        const float r8 = static_cast<float>(s.Color & 0xFF) / 255.0f;
        const float g8 = static_cast<float>((s.Color >> 8) & 0xFF) / 255.0f;
        const float b8 = static_cast<float>((s.Color >> 16) & 0xFF) / 255.0f;
        const Vec3 albedo = { r8 * r8, g8 * g8, b8 * b8 };

        const float ndlKey = std::max(0.0f, Vec3::Dot(N, Lkey));
        const float ndlFill = std::max(0.0f, Vec3::Dot(N, Lfill));
        const float ndlRim = std::max(0.0f, Vec3::Dot(N, Lrim));
        const float rough = static_cast<float>(s.Roughness) / 255.0f;

        const Vec3 Hkey = (Lkey + V).Normalized();
        const float specKey = std::pow(std::max(0.0f, Vec3::Dot(N, Hkey)), 32.0f) * (1.0f - rough) * 0.35f;

        const Vec3 diffIrradiance = ambient + keyCol * ndlKey + fillCol * ndlFill + rimCol * (ndlRim * 0.45f);
        const Vec3 litColor = Vec3{
            albedo.x * diffIrradiance.x,
            albedo.y * diffIrradiance.y,
            albedo.z * diffIrradiance.z
        } + keyCol * specKey + rimCol * (0.25f * (1.0f - std::max(0.0f, Vec3::Dot(N, V))));

        for (int py = minY; py <= maxY; ++py) {
            const float dy = (static_cast<float>(py) + 0.5f) - sy;
            for (int px = minX; px <= maxX; ++px) {
                const float dx = (static_cast<float>(px) + 0.5f) - sx;
                const float d2 = (dx * dx + dy * dy) * invR2;
                if (d2 > 1.0f) continue;

                const size_t pixIdx = static_cast<size_t>(py) * kSize + static_cast<size_t>(px);
                if (vz >= zBuf[pixIdx]) continue;
                zBuf[pixIdx] = vz;

                // Micro-Facet Curvature: curves normal toward disc perimeter so adjacent discs blend seamlessly
                const float localU = dx / std::max(0.1f, radPx);
                const float localV = dy / std::max(0.1f, radPx);
                const Vec3 curvedN = (N + (right * localU - up * localV) * 0.38f).Normalized();
                const float cNdlKey = std::max(0.0f, Vec3::Dot(curvedN, Lkey));
                const float cNdlFill = std::max(0.0f, Vec3::Dot(curvedN, Lfill));
                const float cNdlRim = std::max(0.0f, Vec3::Dot(curvedN, Lrim));
                const float cSpecKey = std::pow(std::max(0.0f, Vec3::Dot(curvedN, Hkey)), 48.0f) * (1.0f - rough) * 0.45f;
                const Vec3 cDiff = ambient + keyCol * cNdlKey + fillCol * cNdlFill + rimCol * (cNdlRim * 0.45f);
                hdrColor[pixIdx] = Vec3{
                    albedo.x * cDiff.x,
                    albedo.y * cDiff.y,
                    albedo.z * cDiff.z
                } + keyCol * cSpecKey;
            }
        }
    }

    outRGBA256.resize(static_cast<size_t>(kSize) * static_cast<size_t>(kSize) * 4u);
    for (int i = 0; i < kSize * kSize; ++i) {
        const Vec3 mapped = ACESFilmicTonemap(hdrColor[static_cast<size_t>(i)]);
        outRGBA256[static_cast<size_t>(i) * 4u + 0u] = LinearToSRGB8(mapped.x);
        outRGBA256[static_cast<size_t>(i) * 4u + 1u] = LinearToSRGB8(mapped.y);
        outRGBA256[static_cast<size_t>(i) * 4u + 2u] = LinearToSRGB8(mapped.z);
        outRGBA256[static_cast<size_t>(i) * 4u + 3u] = 255;
    }
    return true;
}

bool RenderGaussianStudioPreviewRGBA(const std::string& plyPath,
                                     float yawDeg,
                                     std::vector<uint8_t>& outRGBA256,
                                     uint32_t* outSplatCount) {
    NEXUS::GaussianModel model;
    NEXUS::PLYImportOptions opts;
    opts.Coordinates = NEXUS::CoordinateConvention::ColmapOpenCV;
    opts.LoadHigherOrderSH = false;
    opts.MinOpacityCutoff = 0.05f;

    if (NEXUS::PLYImporter::ImportFromFile(plyPath, model, opts) != NEXUS::NexusResult::Success || model.IsEmpty()) {
        return false;
    }
    if (outSplatCount) *outSplatCount = static_cast<uint32_t>(model.Count());

    // Robust trimmed bounds (5th..95th percentile) so stray floaters don't wreck framing
    std::vector<float> xs, ys, zs;
    const size_t sampleStep = std::max<size_t>(1, model.Points.size() / 16384u);
    xs.reserve(std::min<size_t>(model.Points.size(), 16384u));
    ys.reserve(xs.capacity());
    zs.reserve(xs.capacity());
    for (size_t i = 0; i < model.Points.size(); i += sampleStep) {
        const auto& pt = model.Points[i];
        if (pt.Opacity < 0.15f) continue;
        if (!std::isfinite(pt.Position.x) || !std::isfinite(pt.Position.y) || !std::isfinite(pt.Position.z)) continue;
        xs.push_back(pt.Position.x);
        ys.push_back(pt.Position.y);
        zs.push_back(pt.Position.z);
    }
    if (xs.empty()) return false;

    auto pct = [](std::vector<float>& v, float q) -> float {
        const size_t idx = std::min(v.size() - 1, static_cast<size_t>(q * static_cast<float>(v.size() - 1)));
        std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(idx), v.end());
        return v[idx];
    };
    const Vec3 trimMin{ pct(xs, 0.04f), pct(ys, 0.04f), pct(zs, 0.04f) };
    const Vec3 trimMax{ pct(xs, 0.96f), pct(ys, 0.96f), pct(zs, 0.96f) };
    const Vec3 center = (trimMin + trimMax) * 0.5f;
    const Vec3 halfExt = (trimMax - trimMin) * 0.5f;
    const float radius = std::max(0.05f, halfExt.Length());

    const float yawRad = yawDeg * (kPi / 180.0f);
    const float pitchRad = 16.0f * (kPi / 180.0f);
    const Vec3 viewDir = Vec3{
        std::cos(pitchRad) * std::sin(yawRad),
        std::sin(pitchRad),
        std::cos(pitchRad) * std::cos(yawRad)
    }.Normalized();
    const Vec3 forward = viewDir * -1.0f;
    Vec3 right = Vec3::Cross(forward, Vec3{ 0.0f, 1.0f, 0.0f });
    if (right.LengthSquared() < 1e-6f) right = { 1.0f, 0.0f, 0.0f };
    right = right.Normalized();
    const Vec3 up = Vec3::Cross(right, forward).Normalized();

    const float fovYRad = 40.0f * (kPi / 180.0f);
    const float tanHalfFov = std::tan(fovYRad * 0.5f);
    const float camDist = (radius / tanHalfFov) * 1.15f;
    const Vec3 camPos = center + viewDir * camDist;

    constexpr int kSize = 256;
    const float halfSize = 0.5f * static_cast<float>(kSize);
    const float focalPx = halfSize / tanHalfFov;

    std::vector<Vec3> hdrColor;
    FillStudioBackdrop(hdrColor, kSize, kSize, true);

    struct ProjSplat {
        float sx;
        float sy;
        float depth;
        float radPx;
        float alpha;
        Vec3 colorLin;
    };
    std::vector<ProjSplat> projected;
    const size_t drawStep = std::max<size_t>(1, model.Points.size() / 90000u);
    projected.reserve(std::min<size_t>(model.Points.size(), 90000u));

    const float maxAllowedDist = radius * 2.2f;
    for (size_t i = 0; i < model.Points.size(); i += drawStep) {
        const auto& pt = model.Points[i];
        if (pt.Opacity < 0.12f) continue;
        if ((pt.Position - center).Length() > maxAllowedDist) continue;
        const Vec3 rel = pt.Position - camPos;
        const float vz = Vec3::Dot(rel, forward);
        if (vz <= 0.02f) continue;

        const float vx = Vec3::Dot(rel, right);
        const float vy = Vec3::Dot(rel, up);
        const float sx = halfSize + (vx / vz) * focalPx;
        const float sy = halfSize - (vy / vz) * focalPx;
        if (sx < -20.0f || sx > kSize + 20.0f || sy < -20.0f || sy > kSize + 20.0f) continue;

        const float avgScale = (pt.Scale.x + pt.Scale.y + pt.Scale.z) / 3.0f;
        const float radPx = std::clamp((avgScale / vz) * focalPx * 1.65f, 1.15f, 14.0f);
        const Vec3 cLin{
            std::clamp(pt.Color.x, 0.0f, 1.0f) * std::clamp(pt.Color.x, 0.0f, 1.0f),
            std::clamp(pt.Color.y, 0.0f, 1.0f) * std::clamp(pt.Color.y, 0.0f, 1.0f),
            std::clamp(pt.Color.z, 0.0f, 1.0f) * std::clamp(pt.Color.z, 0.0f, 1.0f)
        };
        projected.push_back({ sx, sy, vz, radPx, std::clamp(pt.Opacity, 0.0f, 1.0f), cLin });
    }

    // Back-to-front painter's sort
    std::sort(projected.begin(), projected.end(), [](const ProjSplat& a, const ProjSplat& b) {
        return a.depth > b.depth;
    });

    for (const auto& s : projected) {
        const int rInt = static_cast<int>(std::ceil(s.radPx));
        const int minX = std::max(0, static_cast<int>(std::floor(s.sx)) - rInt);
        const int maxX = std::min(kSize - 1, static_cast<int>(std::ceil(s.sx)) + rInt);
        const int minY = std::max(0, static_cast<int>(std::floor(s.sy)) - rInt);
        const int maxY = std::min(kSize - 1, static_cast<int>(std::ceil(s.sy)) + rInt);
        const float invR2 = 1.0f / std::max(0.25f, s.radPx * s.radPx);

        for (int py = minY; py <= maxY; ++py) {
            const float dy = (static_cast<float>(py) + 0.5f) - s.sy;
            for (int px = minX; px <= maxX; ++px) {
                const float dx = (static_cast<float>(px) + 0.5f) - s.sx;
                const float r2 = (dx * dx + dy * dy) * invR2;
                if (r2 > 1.0f) continue;
                const float w = std::exp(-2.8f * r2) * s.alpha;
                if (w < 0.01f) continue;
                Vec3& dst = hdrColor[static_cast<size_t>(py) * kSize + static_cast<size_t>(px)];
                dst = dst * (1.0f - w) + s.colorLin * w;
            }
        }
    }

    outRGBA256.resize(static_cast<size_t>(kSize) * static_cast<size_t>(kSize) * 4u);
    for (int i = 0; i < kSize * kSize; ++i) {
        const Vec3 mapped = ACESFilmicTonemap(hdrColor[static_cast<size_t>(i)]);
        outRGBA256[static_cast<size_t>(i) * 4u + 0u] = LinearToSRGB8(mapped.x);
        outRGBA256[static_cast<size_t>(i) * 4u + 1u] = LinearToSRGB8(mapped.y);
        outRGBA256[static_cast<size_t>(i) * 4u + 2u] = LinearToSRGB8(mapped.z);
        outRGBA256[static_cast<size_t>(i) * 4u + 3u] = 255;
    }
    return true;
}

bool RenderAndCacheAssetThumbnail(const std::string& assetPath,
                                  bool isPly,
                                  AI3DLibraryThumbEntry& entry,
                                  bool forceReRender3D) {
    const std::string previewPath = GetPreviewPathForAsset(assetPath, isPly, forceReRender3D);
    entry.PreviewPath = previewPath;
    entry.AttemptedLoad = true;

    std::error_code ec;
    if (!forceReRender3D && fs::exists(previewPath, ec) && fs::file_size(previewPath, ec) > 256) {
        auto tex = std::make_shared<Texture2D>();
        if (tex->LoadFromFile(previewPath, false)) {
            entry.Texture = std::move(tex);
            return true;
        }
    }

    // Generate genuine 3D studio render (mesh PBR, Gaussian splat, or 2D PBR Surfel)
    std::vector<uint8_t> rgba256;
    uint32_t elemCount = 0;
    uint32_t vertCount = 0;
    bool ok = false;
    const std::string ext = ToLowerCopy(fs::path(assetPath).extension().string());
    if (ext == ".hsurf") {
        ok = RenderSurfelStudioPreviewRGBA(assetPath, entry.YawDeg, rgba256, &elemCount);
    } else if (ext == ".ply" || isPly) {
        ok = RenderGaussianStudioPreviewRGBA(assetPath, entry.YawDeg, rgba256, &elemCount);
    } else {
        ok = RenderMeshStudioPreviewRGBA(assetPath, entry.YawDeg, rgba256, &elemCount, &vertCount);
    }
    if (!ok || rgba256.size() != 256u * 256u * 4u) {
        return false;
    }

    entry.ElementCount = elemCount;
    entry.VertexCount = vertCount;
    entry.RenderedFrom3D = true;

    // Persist crisp 256x256 PNG to disk so future sessions load instantaneously
    (void)SaveRGBA_PNG(previewPath, rgba256.data(), 256, 256, false);

    auto tex = std::make_shared<Texture2D>();
    if (tex->LoadFromMemory(256, 256, rgba256.data(), false)) {
        entry.Texture = std::move(tex);
        return true;
    }
    return false;
}

std::string PickReferenceImageDialog() {
#ifdef _WIN32
    char fileBuf[512] = {};
    OPENFILENAMEA ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = nullptr;
    ofn.lpstrFilter = "Image Files (*.png;*.jpg;*.jpeg;*.webp)\0*.png;*.jpg;*.jpeg;*.webp\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = sizeof(fileBuf);
    ofn.lpstrTitle = "Select Concept Reference Image for AI 3D Generation";
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameA(&ofn)) {
        return std::string(fileBuf);
    }
#endif
    return {};
}

std::string EscapeShellArg(const std::string& raw) {
    std::string out;
    out.reserve(raw.size() + 4);
    for (char c : raw) {
        if (c == '"' || c == '\r' || c == '\n' || c == '`' || c == '$' || c == ';') {
            out.push_back(' ');
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string LoadSavedHFToken() {
    std::ifstream in("hela_ai_3dgen.cfg");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("HF_TOKEN=", 0) == 0) {
            std::string tok = line.substr(9);
            while (!tok.empty() && (tok.back() == '\r' || tok.back() == '\n' || tok.back() == ' ')) tok.pop_back();
            return tok;
        }
    }
    return {};
}

void SaveHFToken(const std::string& token) {
    std::ofstream out("hela_ai_3dgen.cfg", std::ios::trunc);
    if (out.is_open()) {
        out << "HF_TOKEN=" << token << "\n";
    }
}

void StartAI3DGenerationJob(int backendIdx, const std::string& prompt, const std::string& imagePath,
                            const std::string& hfToken) {
    if (g_AI3DWorker.Running.load()) return;
    if (g_AI3DWorker.Worker.joinable()) {
        g_AI3DWorker.Worker.join();
    }

    {
        std::lock_guard<std::mutex> lk(g_AI3DWorker.Mutex);
        g_AI3DWorker.Progress = 0.04f;
        g_AI3DWorker.StatusText = "Launching HELA AI 3D Cloud Bridge (tools/hela_ai_3dgen.py)...";
        g_AI3DWorker.ErrorMessage.clear();
        g_AI3DWorker.OutputGlbPath.clear();
        g_AI3DWorker.OutputPlyPath.clear();
        g_AI3DWorker.OutputPreviewPath.clear();
        g_AI3DWorker.LastSuccess = false;
    }
    g_AI3DWorker.HasFinishedResult.store(false);
    g_AI3DWorker.Running.store(true);

    const char* backendArg = (backendIdx == 1) ? "trellis" : ((backendIdx == 2) ? "hunyuan_fast" : "hunyuan3d");
    std::string cmd = "python tools/hela_ai_3dgen.py --backend ";
    cmd += backendArg;
    if (!prompt.empty()) {
        cmd += " --prompt \"" + EscapeShellArg(prompt) + "\"";
    }
    if (!imagePath.empty()) {
        cmd += " --image \"" + EscapeShellArg(imagePath) + "\"";
    }
    if (!hfToken.empty()) {
        cmd += " --hf-token \"" + EscapeShellArg(hfToken) + "\"";
    }
    cmd += " --out-dir assets/models/ai_generated 2>&1";

    g_AI3DWorker.Worker = std::thread([cmd]() {
        std::string foundGlb;
        std::string foundPly;
        std::string foundPreview;
        std::string foundErr;

#ifdef _WIN32
        FILE* pipe = _popen(cmd.c_str(), "r");
#else
        FILE* pipe = popen(cmd.c_str(), "r");
#endif
        if (!pipe) {
            std::lock_guard<std::mutex> lk(g_AI3DWorker.Mutex);
            g_AI3DWorker.ErrorMessage = "Failed to spawn Python process. Ensure 'python' is on PATH.";
            g_AI3DWorker.StatusText = "Failed to launch Python bridge.";
            g_AI3DWorker.LastSuccess = false;
            g_AI3DWorker.Running.store(false);
            g_AI3DWorker.HasFinishedResult.store(true);
            return;
        }

        char lineBuf[1024];
        while (std::fgets(lineBuf, sizeof(lineBuf), pipe) != nullptr) {
            std::string line(lineBuf);
            while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
            if (line.empty()) continue;

            if (line.rfind("STATUS:", 0) == 0) {
                const size_t sep = line.find(':', 7);
                if (sep != std::string::npos) {
                    int pct = 0;
                    try { pct = std::stoi(line.substr(7, sep - 7)); } catch (...) { pct = 0; }
                    std::string msg = line.substr(sep + 1);
                    std::lock_guard<std::mutex> lk(g_AI3DWorker.Mutex);
                    g_AI3DWorker.Progress = std::clamp(static_cast<float>(pct) / 100.0f, 0.0f, 1.0f);
                    g_AI3DWorker.StatusText = msg;
                }
            } else if (line.rfind("DONE_GLB:", 0) == 0) {
                foundGlb = line.substr(9);
            } else if (line.rfind("DONE_PLY:", 0) == 0) {
                foundPly = line.substr(9);
            } else if (line.rfind("DONE_PREVIEW:", 0) == 0) {
                foundPreview = line.substr(13);
            } else if (line.rfind("ERROR:", 0) == 0) {
                foundErr = line.substr(6);
            }
        }

#ifdef _WIN32
        const int exitCode = _pclose(pipe);
#else
        const int exitCode = pclose(pipe);
#endif
        {
            std::lock_guard<std::mutex> lk(g_AI3DWorker.Mutex);
            g_AI3DWorker.OutputGlbPath = foundGlb;
            g_AI3DWorker.OutputPlyPath = foundPly;
            g_AI3DWorker.OutputPreviewPath = foundPreview;
            g_AI3DWorker.LastSuccess = (exitCode == 0 && (!foundGlb.empty() || !foundPly.empty()));
            if (g_AI3DWorker.LastSuccess) {
                g_AI3DWorker.Progress = 1.0f;
                g_AI3DWorker.StatusText = "Generation complete! Ready in assets/models/ai_generated/";
                g_AI3DWorker.ErrorMessage.clear();
            } else {
                g_AI3DWorker.ErrorMessage = !foundErr.empty()
                    ? foundErr
                    : "Cloud AI generator returned exit code " + std::to_string(exitCode);
                g_AI3DWorker.StatusText = "Generation failed (see message below).";
            }
        }
        g_AI3DWorker.Running.store(false);
        g_AI3DWorker.HasFinishedResult.store(true);
    });
}

void StartPhotoToMeshJob(const std::string& imagePath, const std::string& resolution, float depthScale, const std::string& shape = "auto") {
    if (g_AI3DWorker.Running.load()) return;
    if (g_AI3DWorker.Worker.joinable()) {
        g_AI3DWorker.Worker.join();
    }

    {
        std::lock_guard<std::mutex> lk(g_AI3DWorker.Mutex);
        g_AI3DWorker.Progress = 0.05f;
        g_AI3DWorker.StatusText = "Launching Local AI Photo-to-Triangle PBR Mesh Generator (tools/hela_photo_to_mesh.py)...";
        g_AI3DWorker.ErrorMessage.clear();
        g_AI3DWorker.OutputGlbPath.clear();
        g_AI3DWorker.OutputPlyPath.clear();
        g_AI3DWorker.OutputHSurfPath.clear();
        g_AI3DWorker.OutputPreviewPath.clear();
        g_AI3DWorker.LastSuccess = false;
    }
    g_AI3DWorker.HasFinishedResult.store(false);
    g_AI3DWorker.Running.store(true);

    std::string cmd = "python tools/hela_photo_to_mesh.py --image \"" + EscapeShellArg(imagePath) + "\"";
    cmd += " --resolution " + resolution;
    cmd += " --depth-scale " + std::to_string(depthScale);
    cmd += " --shape " + shape;
    cmd += " --out-dir assets/models/generated 2>&1";

    g_AI3DWorker.Worker = std::thread([cmd]() {
        std::string foundObj;
        std::string foundPreview;
        std::string foundErr;

#ifdef _WIN32
        FILE* pipe = _popen(cmd.c_str(), "r");
#else
        FILE* pipe = popen(cmd.c_str(), "r");
#endif
        if (!pipe) {
            std::lock_guard<std::mutex> lk(g_AI3DWorker.Mutex);
            g_AI3DWorker.ErrorMessage = "Failed to spawn Python process. Ensure 'python' is on PATH.";
            g_AI3DWorker.StatusText = "Failed to launch Python tool.";
            g_AI3DWorker.LastSuccess = false;
            g_AI3DWorker.Running.store(false);
            g_AI3DWorker.HasFinishedResult.store(true);
            return;
        }

        char lineBuf[1024];
        while (std::fgets(lineBuf, sizeof(lineBuf), pipe) != nullptr) {
            std::string line(lineBuf);
            while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
            if (line.empty()) continue;

            if (line.rfind("STATUS:", 0) == 0) {
                const size_t sep = line.find(':', 7);
                if (sep != std::string::npos) {
                    int pct = 0;
                    try { pct = std::stoi(line.substr(7, sep - 7)); } catch (...) { pct = 0; }
                    std::string msg = line.substr(sep + 1);
                    std::lock_guard<std::mutex> lk(g_AI3DWorker.Mutex);
                    g_AI3DWorker.Progress = std::clamp(static_cast<float>(pct) / 100.0f, 0.0f, 1.0f);
                    g_AI3DWorker.StatusText = msg;
                }
            } else if (line.rfind("DONE_OBJ:", 0) == 0) {
                foundObj = line.substr(9);
            } else if (line.rfind("DONE_PREVIEW:", 0) == 0) {
                foundPreview = line.substr(13);
            } else if (line.rfind("ERROR:", 0) == 0) {
                foundErr = line.substr(6);
            }
        }

#ifdef _WIN32
        const int exitCode = _pclose(pipe);
#else
        const int exitCode = pclose(pipe);
#endif
        {
            std::lock_guard<std::mutex> lk(g_AI3DWorker.Mutex);
            g_AI3DWorker.OutputGlbPath = foundObj;
            g_AI3DWorker.OutputPreviewPath = foundPreview;
            g_AI3DWorker.LastSuccess = (exitCode == 0 && !foundObj.empty());
            if (g_AI3DWorker.LastSuccess) {
                g_AI3DWorker.Progress = 1.0f;
                g_AI3DWorker.StatusText = "Photorealistic Triangle Mesh (.obj + PBR Maps) ready in assets/models/generated/";
                g_AI3DWorker.ErrorMessage.clear();
            } else {
                g_AI3DWorker.ErrorMessage = !foundErr.empty()
                    ? foundErr
                    : "Photo-to-Mesh generator returned exit code " + std::to_string(exitCode);
                g_AI3DWorker.StatusText = "Photo conversion failed.";
            }
        }
        g_AI3DWorker.Running.store(false);
        g_AI3DWorker.HasFinishedResult.store(true);
    });
}

void StartPhotoToSurfelJob(const std::string& imagePath, const std::string& density, float depthScale, const std::string& shape = "auto") {
    if (g_AI3DWorker.Running.load()) return;
    if (g_AI3DWorker.Worker.joinable()) {
        g_AI3DWorker.Worker.join();
    }

    {
        std::lock_guard<std::mutex> lk(g_AI3DWorker.Mutex);
        g_AI3DWorker.Progress = 0.05f;
        g_AI3DWorker.StatusText = "Launching Local AI Photo-to-Surfel Generator (tools/hela_photo_to_surfel.py)...";
        g_AI3DWorker.ErrorMessage.clear();
        g_AI3DWorker.OutputGlbPath.clear();
        g_AI3DWorker.OutputPlyPath.clear();
        g_AI3DWorker.OutputHSurfPath.clear();
        g_AI3DWorker.OutputPreviewPath.clear();
        g_AI3DWorker.LastSuccess = false;
    }
    g_AI3DWorker.HasFinishedResult.store(false);
    g_AI3DWorker.Running.store(true);

    std::string cmd = "python tools/hela_photo_to_surfel.py --image \"" + EscapeShellArg(imagePath) + "\"";
    cmd += " --density " + density;
    cmd += " --depth-scale " + std::to_string(depthScale);
    cmd += " --shape " + shape;
    cmd += " --out-dir assets/models/surfels 2>&1";

    g_AI3DWorker.Worker = std::thread([cmd]() {
        std::string foundHSurf;
        std::string foundPreview;
        std::string foundErr;

#ifdef _WIN32
        FILE* pipe = _popen(cmd.c_str(), "r");
#else
        FILE* pipe = popen(cmd.c_str(), "r");
#endif
        if (!pipe) {
            std::lock_guard<std::mutex> lk(g_AI3DWorker.Mutex);
            g_AI3DWorker.ErrorMessage = "Failed to spawn Python process. Ensure 'python' is on PATH.";
            g_AI3DWorker.StatusText = "Failed to launch Python tool.";
            g_AI3DWorker.LastSuccess = false;
            g_AI3DWorker.Running.store(false);
            g_AI3DWorker.HasFinishedResult.store(true);
            return;
        }

        char lineBuf[1024];
        while (std::fgets(lineBuf, sizeof(lineBuf), pipe) != nullptr) {
            std::string line(lineBuf);
            while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
            if (line.empty()) continue;

            if (line.rfind("STATUS:", 0) == 0) {
                const size_t sep = line.find(':', 7);
                if (sep != std::string::npos) {
                    int pct = 0;
                    try { pct = std::stoi(line.substr(7, sep - 7)); } catch (...) { pct = 0; }
                    std::string msg = line.substr(sep + 1);
                    std::lock_guard<std::mutex> lk(g_AI3DWorker.Mutex);
                    g_AI3DWorker.Progress = std::clamp(static_cast<float>(pct) / 100.0f, 0.0f, 1.0f);
                    g_AI3DWorker.StatusText = msg;
                }
            } else if (line.rfind("DONE_HSURF:", 0) == 0) {
                foundHSurf = line.substr(11);
            } else if (line.rfind("DONE_PREVIEW:", 0) == 0) {
                foundPreview = line.substr(13);
            } else if (line.rfind("ERROR:", 0) == 0) {
                foundErr = line.substr(6);
            }
        }

#ifdef _WIN32
        const int exitCode = _pclose(pipe);
#else
        const int exitCode = pclose(pipe);
#endif
        {
            std::lock_guard<std::mutex> lk(g_AI3DWorker.Mutex);
            g_AI3DWorker.OutputHSurfPath = foundHSurf;
            g_AI3DWorker.OutputPreviewPath = foundPreview;
            g_AI3DWorker.LastSuccess = (exitCode == 0 && !foundHSurf.empty());
            if (g_AI3DWorker.LastSuccess) {
                g_AI3DWorker.Progress = 1.0f;
                g_AI3DWorker.StatusText = "Local Surfel conversion complete! Ready in assets/models/surfels/";
                g_AI3DWorker.ErrorMessage.clear();
            } else {
                g_AI3DWorker.ErrorMessage = !foundErr.empty()
                    ? foundErr
                    : "Surfel generator returned exit code " + std::to_string(exitCode);
                g_AI3DWorker.StatusText = "Photo conversion failed.";
            }
        }
        g_AI3DWorker.Running.store(false);
        g_AI3DWorker.HasFinishedResult.store(true);
    });
}

} // namespace

bool GenerateAI3DStudioPreviewPNG(const std::string& assetPath,
                                  const std::string& outPngPath,
                                  float yawDeg,
                                  uint32_t* outElementCount,
                                  uint32_t* outVertexCount) {
    if (assetPath.empty() || outPngPath.empty()) return false;
    const std::string ext = ToLowerCopy(fs::path(assetPath).extension().string());
    std::vector<uint8_t> rgba256;
    bool ok = false;
    if (ext == ".hsurf") {
        ok = RenderSurfelStudioPreviewRGBA(assetPath, yawDeg, rgba256, outElementCount);
        if (outVertexCount) *outVertexCount = 0;
    } else if (ext == ".ply") {
        ok = RenderGaussianStudioPreviewRGBA(assetPath, yawDeg, rgba256, outElementCount);
        if (outVertexCount) *outVertexCount = 0;
    } else if (ext == ".glb" || ext == ".gltf" || ext == ".obj") {
        ok = RenderMeshStudioPreviewRGBA(assetPath, yawDeg, rgba256, outElementCount, outVertexCount);
    }
    if (!ok || rgba256.size() != 256u * 256u * 4u) return false;
    return SaveRGBA_PNG(outPngPath, rgba256.data(), 256, 256, false);
}

void EditorLayer::DrawAI3DGeneratorWindow(Scene* scene, Camera3D& camera, Renderer3D* renderer) {
    if (!m_ShowAI3DGeneratorWindow) return;

    static char s_PromptBuf[512] = "Mossy ancient Sri Lankan stone temple pillar, weathered carved granite";
    static char s_ImageBuf[512] = "";
    static char s_TokenBuf[256] = "";
    static char s_LibrarySearch[128] = "";
    static char s_SurfelPhotoBuf[512] = "assets/models/polyhaven/thumbs/antique_ceramic_vase_01.png";
    static int s_LocalFormatIdx = 0;   // 0: Photorealistic Triangle Mesh (.obj + PBR Maps) [DEFAULT], 1: Micro-Surfels (.hsurf)
    static int s_SurfelDensityIdx = 2; // 0: Low, 1: Med, 2: High, 3: Ultra Nanite
    static int s_SurfelShapeIdx = 0;   // 0: Auto, 1: Revolve 360°, 2: Volume Dome, 3: Bas-Relief
    static float s_SurfelDepthScale = 0.85f;
    static bool s_TokenLoaded = false;
    static int s_BackendIdx = 0;
    static bool s_AutoSpawn = true;
    static bool s_AttachCollider = true;
    static float s_SpawnScale = 1.25f;
    static bool s_ForceReRenderAll3D = false;

    if (!s_TokenLoaded) {
        s_TokenLoaded = true;
        std::string saved = LoadSavedHFToken();
        if (!saved.empty()) {
            std::strncpy(s_TokenBuf, saved.c_str(), sizeof(s_TokenBuf) - 1);
            s_TokenBuf[sizeof(s_TokenBuf) - 1] = '\0';
        }
    }

    auto spawnGeneratedAsset = [&](const std::string& assetPath, int assetMode) {
        // assetMode: 0 = Mesh, 1 = 3DGS, 2 = Surfel
        if (!scene || assetPath.empty()) return;
        std::string stem = fs::path(assetPath).stem().string();
        std::string prefix = (assetMode == 2) ? "AI_SURFEL_" : ((assetMode == 1) ? "AI_3DGS_" : "AI_PBR_");
        Entity ent = scene->CreateEntity(prefix + stem);
        Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 4.5f;
        spawnPos.y = std::max(0.5f, spawnPos.y - 0.5f);
        ent.GetTransform().Position = spawnPos;
        ent.GetTransform().Scale = { s_SpawnScale, s_SpawnScale, s_SpawnScale };

        if (assetMode == 2) {
            SurfelComponent sm(assetPath, 1.0f, s_AttachCollider);
            ent.AddSurfelModel(sm);
        } else if (assetMode == 1) {
            GaussianSplatComponent gs(assetPath, 1.0f, true);
            gs.MinFloaterOpacity = 0.15f;
            ent.AddGaussianSplat(gs);
            if (renderer) renderer->InvalidateGaussianModelCache(assetPath);
        } else {
            ent.AddMesh(MeshComponent(assetPath, PBRMaterialType::PillarMarble));
            if (s_AttachCollider) {
                ent.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
            }
        }
        m_SelectedEntityID = ent.GetID();
        m_MultiSelectedIDs = { ent.GetID() };
        FocusOnEntity(scene, camera);
        ShowStatusMessage("Spawned 3D Asset: " + stem);
        AddLog("OK", "[AI 3D Gen] Spawned " + assetPath + " into scene!", ImVec4(0.30f, 0.95f, 0.55f, 1.0f));
    };

    // Handle newly completed async job on UI thread
    if (g_AI3DWorker.HasFinishedResult.exchange(false)) {
        bool ok = false;
        std::string glb, ply, hsurf, preview, err;
        {
            std::lock_guard<std::mutex> lk(g_AI3DWorker.Mutex);
            ok = g_AI3DWorker.LastSuccess;
            glb = g_AI3DWorker.OutputGlbPath;
            ply = g_AI3DWorker.OutputPlyPath;
            hsurf = g_AI3DWorker.OutputHSurfPath;
            preview = g_AI3DWorker.OutputPreviewPath;
            err = g_AI3DWorker.ErrorMessage;
        }
        if (ok) {
            if (!glb.empty()) g_AI3DThumbCache.erase(glb);
            if (!ply.empty()) g_AI3DThumbCache.erase(ply);
            if (!hsurf.empty()) g_AI3DThumbCache.erase(hsurf);
            std::string generatedPath = !hsurf.empty() ? hsurf : (!glb.empty() ? glb : ply);
            AddLog("OK", "[AI 3D Gen] Generated -> " + generatedPath, ImVec4(0.30f, 0.95f, 0.60f, 1.0f));
            if (s_AutoSpawn && scene) {
                if (!hsurf.empty()) {
                    spawnGeneratedAsset(hsurf, 2);
                } else if (!ply.empty() && s_BackendIdx == 1) {
                    spawnGeneratedAsset(ply, 1);
                } else if (!glb.empty()) {
                    spawnGeneratedAsset(glb, 0);
                }
            }
        } else {
            AddLog("ERR", "[AI 3D Gen] " + err, ImVec4(0.95f, 0.35f, 0.30f, 1.0f));
            ShowStatusMessage("AI 3D Generation failed — check log");
        }
    }

    ImGui::SetNextWindowSize(ImVec2(720, 760), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(ICON_FA_MAGIC "  HELA Generative 3D Studio (Local Surfel & Cloud AI)", &m_ShowAI3DGeneratorWindow)) {
        ImGui::End();
        return;
    }

    ImGui::TextColored(ImVec4(0.32f, 0.92f, 1.0f, 1.0f), "HELA GENERATIVE 3D STUDIO // Local 2D PBR Micro-Surfel & Cloud AI");
    ImGui::TextWrapped("Create photorealistic game props 100%% locally from phone photos via Micro-Surfels (.hsurf), or generate PBR Meshes & 3DGS from text prompts via Cloud GPUs.");
    ImGui::Separator();

    const bool busy = g_AI3DWorker.Running.load();
    if (busy) ImGui::BeginDisabled();

    if (ImGui::BeginTabBar("AI3DStudioTabs", ImGuiTabBarFlags_None)) {
        // Tab 1: Local Photo -> 3D Studio (Photorealistic Triangle Mesh Default + Surfel Option)
        if (ImGui::BeginTabItem(ICON_FA_IMAGE "  Photo -> 3D PBR Mesh Studio (100%% Local)")) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.65f, 1.0f), "HELA Photorealistic Photo-to-3D Triangle Mesh & PBR Generator (100%% Offline)");
            ImGui::TextWrapped("Feed any 2D photo from your phone or texture library. HELA builds a clean, watertight 3D Triangle Mesh (.obj) with analytical smooth normals, seamless UV unwrapping, and baked 1K PBR Maps (Albedo + Sobel Tangent Normal + ORM) ready for all GPUs!");
            ImGui::Spacing();

            const char* formatNames[] = {
                "Photorealistic Triangle Mesh (.obj + 1K PBR Maps) [Default // All GPUs]",
                "2D PBR Micro-Surfel Cloud (.hsurf // Point-Disc Experimental)"
            };
            ImGui::Combo("Output 3D Architecture", &s_LocalFormatIdx, formatNames, 2);

            ImGui::InputText("Photo Path##SurfelPhoto", s_SurfelPhotoBuf, sizeof(s_SurfelPhotoBuf));
            ImGui::SameLine();
            if (ImGui::Button("Browse...##SurfelBrowse")) {
                std::string picked = PickReferenceImageDialog();
                if (!picked.empty()) {
                    std::strncpy(s_SurfelPhotoBuf, picked.c_str(), sizeof(s_SurfelPhotoBuf) - 1);
                    s_SurfelPhotoBuf[sizeof(s_SurfelPhotoBuf) - 1] = '\0';
                }
            }

            // Quick presets
            ImGui::TextDisabled("Quick Sample Photos:");
            ImGui::SameLine();
            if (ImGui::SmallButton("Ceramic Vase")) {
                std::strncpy(s_SurfelPhotoBuf, "assets/models/polyhaven/thumbs/antique_ceramic_vase_01.png", sizeof(s_SurfelPhotoBuf) - 1);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Brass Vase")) {
                std::strncpy(s_SurfelPhotoBuf, "assets/models/polyhaven/thumbs/brass_vase_01.png", sizeof(s_SurfelPhotoBuf) - 1);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Granite Boulder")) {
                std::strncpy(s_SurfelPhotoBuf, "assets/models/polyhaven/thumbs/boulder_01.png", sizeof(s_SurfelPhotoBuf) - 1);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Vintage Clock")) {
                std::strncpy(s_SurfelPhotoBuf, "assets/models/polyhaven/thumbs/alarm_clock_01.png", sizeof(s_SurfelPhotoBuf) - 1);
            }

            if (s_LocalFormatIdx == 0) {
                const char* meshResNames[] = {
                    "Low-Poly Game Ready (~3,200 Triangles // 1K PBR Maps)",
                    "Standard Photorealistic (~5,800 Triangles // 1K PBR Maps)",
                    "High-Detail Hero Prop (~10,600 Triangles // 1K PBR Maps)",
                    "Ultra-Fine Subdivision (~10,600 Triangles // 1K PBR Maps)"
                };
                ImGui::Combo("Mesh Resolution", &s_SurfelDensityIdx, meshResNames, 4);
            } else {
                const char* densityNames[] = {
                    "Low Density (~30,000 surfels // 1.0 MB)",
                    "Standard Density (~75,000 surfels // 2.5 MB)",
                    "High Density (~180,000 Micro-Surfels // 6.5 MB)",
                    "Ultra-Sharp Micro-Mesh (~350,000 Micro-Surfels // 12.0 MB)"
                };
                ImGui::Combo("Surfel Density", &s_SurfelDensityIdx, densityNames, 4);
            }

            const char* shapeNames[] = {
                "Auto (Smart Symmetrical Detection)",
                "Revolve 360 deg (Vases, Pots, Pillars, Bottles, Barrels)",
                "Volume Dome (Coins, Medallions, Shields, Rocks)",
                "Bas-Relief (Wall Carvings, Plaques, Terrains)"
            };
            ImGui::Combo("3D Shape Geometry", &s_SurfelShapeIdx, shapeNames, 4);

            ImGui::SliderFloat("Depth Extrusion", &s_SurfelDepthScale, 0.1f, 2.5f, "%.2f x");
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Controls 3D thickness and volume extrusion from the estimated depth map.");
            }

            ImGui::Checkbox("Auto-Spawn in Scene##Surfel", &s_AutoSpawn);
            ImGui::SameLine();
            ImGui::Checkbox("Add Jolt Collider##Surfel", &s_AttachCollider);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(140.0f);
            ImGui::SliderFloat("Scale##Surfel", &s_SpawnScale, 0.2f, 5.0f, "%.2f m");

            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.58f, 0.35f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.74f, 0.44f, 1.0f));
            const char* btnLabel = (s_LocalFormatIdx == 0)
                ? ICON_FA_MAGIC "  Generate Photorealistic 3D Triangle Mesh (.obj + PBR) [Local]"
                : ICON_FA_MAGIC "  Convert Photo to 3D Surfel Prop (.hsurf) [Local]";
            if (ImGui::Button(btnLabel, ImVec2(-1.0f, 32.0f))) {
                const char* shapeArg = (s_SurfelShapeIdx == 1) ? "revolve" : ((s_SurfelShapeIdx == 2) ? "dome" : ((s_SurfelShapeIdx == 3) ? "relief" : "auto"));
                if (s_LocalFormatIdx == 0) {
                    const char* resArg = (s_SurfelDensityIdx == 0) ? "low" : ((s_SurfelDensityIdx == 1) ? "medium" : "high");
                    StartPhotoToMeshJob(s_SurfelPhotoBuf, resArg, s_SurfelDepthScale, shapeArg);
                } else {
                    const char* densArg = (s_SurfelDensityIdx == 0) ? "low" : ((s_SurfelDensityIdx == 1) ? "medium" : ((s_SurfelDensityIdx == 2) ? "high" : "ultra"));
                    StartPhotoToSurfelJob(s_SurfelPhotoBuf, densArg, s_SurfelDepthScale, shapeArg);
                }
            }
            ImGui::PopStyleColor(2);

            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.36f, 0.68f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.46f, 0.84f, 1.0f));
            if (ImGui::Button(ICON_FA_CLOUD "  True AI Neural Image-to-3D Mesh (.glb // Complex Chairs, Cars, Characters)", ImVec2(-1.0f, 28.0f))) {
                StartAI3DGenerationJob(0, "Photorealistic 3D asset from reference image", s_SurfelPhotoBuf, s_TokenBuf);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Uses Hunyuan3D-2 multi-view neural network to reconstruct full 360-degree unseen legs, back, and complex limbs from your photo.");
            }
            ImGui::PopStyleColor(2);

            ImGui::EndTabItem();
        }

        // Tab 2: Cloud 3D Generator
        if (ImGui::BeginTabItem(ICON_FA_CLOUD "  Cloud 3D Generator (Prompt -> PBR / 3DGS)")) {
            ImGui::Spacing();
            const char* backends[] = {
                "Hunyuan3D-2 (Text/Image -> 3D PBR .glb Mesh)",
                "TRELLIS (Text/Image -> PBR .glb + Native 3DGS .ply)",
                "Hunyuan3D-2 Fast (Rapid Geometry .glb)"
            };
            ImGui::Combo("Cloud AI Model", &s_BackendIdx, backends, 3);

            ImGui::Text("3D Asset Prompt:");
            ImGui::InputTextMultiline("##AI3DPrompt", s_PromptBuf, sizeof(s_PromptBuf), ImVec2(-1.0f, 54.0f));

            // Quick AAA / Sri Lankan Inspiration Presets
            ImGui::TextDisabled("Quick Presets:");
            ImGui::SameLine();
            if (ImGui::SmallButton("Stone Pillar")) {
                std::strncpy(s_PromptBuf, "Ancient mossy Sri Lankan carved granite temple pillar, photorealistic PBR", sizeof(s_PromptBuf) - 1);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Abandoned Tuk-Tuk")) {
                std::strncpy(s_PromptBuf, "Rusted abandoned red Sri Lankan tuk-tuk three-wheeler, post-apocalyptic overgrown", sizeof(s_PromptBuf) - 1);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Oil Lantern")) {
                std::strncpy(s_PromptBuf, "Antique brass oil lantern with weathered glass, realistic game asset", sizeof(s_PromptBuf) - 1);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Concrete Barrier")) {
                std::strncpy(s_PromptBuf, "Cracked weathered concrete military roadblock barrier with rebar, realistic", sizeof(s_PromptBuf) - 1);
            }

            ImGui::Spacing();
            ImGui::InputText("Ref Image (Optional)", s_ImageBuf, sizeof(s_ImageBuf));
            ImGui::SameLine();
            if (ImGui::Button("Browse...##AI3DImg")) {
                std::string picked = PickReferenceImageDialog();
                if (!picked.empty()) {
                    std::strncpy(s_ImageBuf, picked.c_str(), sizeof(s_ImageBuf) - 1);
                    s_ImageBuf[sizeof(s_ImageBuf) - 1] = '\0';
                }
            }

            ImGui::InputText("Free HF Token (Optional)", s_TokenBuf, sizeof(s_TokenBuf), ImGuiInputTextFlags_Password);
            ImGui::SameLine();
            if (ImGui::SmallButton("Save Token")) {
                SaveHFToken(s_TokenBuf);
                ShowStatusMessage("Saved Hugging Face token to hela_ai_3dgen.cfg");
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Free token from huggingface.co/settings/tokens gives 5x more free Cloud ZeroGPU quota!");
            }

            ImGui::Checkbox("Auto-Spawn in Scene##Cloud", &s_AutoSpawn);
            ImGui::SameLine();
            ImGui::Checkbox("Add Jolt Collider##Cloud", &s_AttachCollider);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(140.0f);
            ImGui::SliderFloat("Scale##Cloud", &s_SpawnScale, 0.2f, 5.0f, "%.2f m");

            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.58f, 0.34f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.72f, 0.42f, 1.0f));
            if (ImGui::Button(ICON_FA_BOLT "  Generate 3D Asset (Cloud GPU)", ImVec2(-1.0f, 32.0f))) {
                StartAI3DGenerationJob(s_BackendIdx, s_PromptBuf, s_ImageBuf, s_TokenBuf);
            }
            ImGui::PopStyleColor(2);

            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }

    if (busy) ImGui::EndDisabled();

    // Progress & Status Bar
    float progress = 0.0f;
    std::string status, errMsg;
    {
        std::lock_guard<std::mutex> lk(g_AI3DWorker.Mutex);
        progress = g_AI3DWorker.Progress;
        status = g_AI3DWorker.StatusText;
        errMsg = g_AI3DWorker.ErrorMessage;
    }
    ImGui::ProgressBar(progress, ImVec2(-1.0f, 0.0f));
    ImGui::TextWrapped("%s", status.c_str());
    if (!errMsg.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.38f, 0.32f, 1.0f), "Error: %s", errMsg.c_str());
    }

    // ========================================================================
    // UE5-Style Visual Preview Card Library (assets/models/ai_generated/)
    // ========================================================================
    ImGui::Spacing();
    ImGui::Separator();

    struct LibraryAssetItem {
        std::string RelPath;
        fs::path FilePath;
        std::string DisplayName;
        std::string FileName;
        std::string ExtUpper;
        uint64_t FileSizeBytes = 0;
        fs::file_time_type LastWriteTime{};
        bool IsPly = false;
        int AssetType = 0; // 0 = Mesh, 1 = 3DGS, 2 = Surfel
    };

    std::vector<LibraryAssetItem> items;
    std::error_code ec;
    const std::string searchLower = ToLowerCopy(s_LibrarySearch);

    auto scanDirectory = [&](const fs::path& dir, int defaultType) {
        if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) return;
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const std::string fname = entry.path().filename().string();
            if (EndsWithInsensitive(fname, "_preview.png")) continue;

            const std::string ext = ToLowerCopy(entry.path().extension().string());
            if (ext != ".glb" && ext != ".gltf" && ext != ".obj" && ext != ".ply" && ext != ".hsurf") continue;

            std::string disp = FormatAssetDisplayName(entry.path());
            if (!searchLower.empty()) {
                if (ToLowerCopy(fname).find(searchLower) == std::string::npos &&
                    ToLowerCopy(disp).find(searchLower) == std::string::npos) {
                    continue;
                }
            }

            LibraryAssetItem item;
            item.RelPath = (dir / fname).generic_string();
            item.FilePath = entry.path();
            item.DisplayName = std::move(disp);
            item.FileName = fname;
            if (ext == ".hsurf") {
                item.AssetType = 2;
                item.IsPly = false;
                item.ExtUpper = "SURFEL .HSURF";
            } else if (ext == ".ply") {
                item.AssetType = 1;
                item.IsPly = true;
                item.ExtUpper = "3DGS .PLY";
            } else {
                item.AssetType = 0;
                item.IsPly = false;
                item.ExtUpper = (ext == ".obj") ? "MESH .OBJ" : "PBR .GLB";
            }
            item.FileSizeBytes = entry.file_size(ec);
            item.LastWriteTime = entry.last_write_time(ec);
            items.push_back(std::move(item));
        }
    };

    // Scan Local Triangle PBR Meshes, Local Surfels, and Cloud AI Generated models
    scanDirectory(fs::path("assets/models/generated"), 0);
    scanDirectory(fs::path("assets/models/surfels"), 2);
    scanDirectory(fs::path("assets/models/ai_generated"), 0);

    // Newest generated assets appear first at top-left
    std::sort(items.begin(), items.end(), [](const LibraryAssetItem& a, const LibraryAssetItem& b) {
        if (a.LastWriteTime != b.LastWriteTime) return a.LastWriteTime > b.LastWriteTime;
        return a.FileName < b.FileName;
    });

    // Header + Toolbar
    ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.32f, 1.0f),
                       ICON_FA_CUBES "  Generated & Local Surfel Library (%zu)", items.size());
    ImGui::SameLine();
    const float rightControlsW = 315.0f;
    if (ImGui::GetContentRegionAvail().x > rightControlsW) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - rightControlsW);
    }
    ImGui::SetNextItemWidth(145.0f);
    ImGui::InputTextWithHint("##AI3DLibFilter", ICON_FA_SEARCH " Filter...", s_LibrarySearch, sizeof(s_LibrarySearch));
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_SYNC " Refresh")) {
        g_AI3DThumbCache.clear();
        ShowStatusMessage("Refreshed AI 3D Asset Library thumbnails");
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Reload thumbnails from disk");
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_CUBE " Render 3D")) {
        g_AI3DThumbCache.clear();
        s_ForceReRenderAll3D = true;
        ShowStatusMessage("Rendering fresh 3D studio previews for library...");
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Re-render live 3D studio turntable thumbnails from actual 3D geometry");
    }

    // Visual Card Grid Container
    ImGui::BeginChild("AI3DLibraryGrid", ImVec2(0, 0), true);

    if (items.empty()) {
        ImGui::Spacing();
        ImGui::TextDisabled(searchLower.empty()
            ? "No 3D assets yet — convert a photo above or enter a prompt and click Generate!"
            : "No assets match your filter.");
    } else {
        const float availW = ImGui::GetContentRegionAvail().x;
        const float cardW = 148.0f;
        const float cardH = 216.0f;
        const float spacingX = 10.0f;
        const float spacingY = 10.0f;
        const int numCols = std::max(1, static_cast<int>((availW + spacingX) / (cardW + spacingX)));

        // Cap software 3D renders to 1 uncached asset per frame so Editor UI stays smooth 60 FPS
        int renderedThisFrame = 0;
        bool anyPending3DRender = false;
        std::string pendingDeleteRelPath;
        bool pendingDeleteIsPly = false;
        int pendingDeleteAssetType = 0;

        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(spacingX, spacingY));
        for (size_t idx = 0; idx < items.size(); ++idx) {
            const auto& item = items[idx];
            if (static_cast<int>(idx) % numCols != 0) {
                ImGui::SameLine();
            }

            auto& thumb = g_AI3DThumbCache[item.RelPath];
            if (!thumb.AttemptedLoad) {
                const std::string existingPreview = GetPreviewPathForAsset(item.FilePath, item.IsPly, false);
                const bool hasDiskPreview = !s_ForceReRenderAll3D &&
                                            fs::exists(existingPreview, ec) &&
                                            fs::file_size(existingPreview, ec) > 256;
                if (hasDiskPreview) {
                    RenderAndCacheAssetThumbnail(item.RelPath, item.IsPly, thumb, false);
                } else if (renderedThisFrame < 1) {
                    RenderAndCacheAssetThumbnail(item.RelPath, item.IsPly, thumb, s_ForceReRenderAll3D);
                    ++renderedThisFrame;
                } else {
                    anyPending3DRender = true;
                }
            }

            ImGui::PushID(static_cast<int>(idx));
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.102f, 0.114f, 0.141f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Border, (item.AssetType == 2)
                ? ImVec4(0.18f, 0.72f, 0.44f, 0.85f)
                : (item.IsPly ? ImVec4(0.55f, 0.43f, 0.16f, 0.72f) : ImVec4(0.19f, 0.36f, 0.48f, 0.75f)));
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 7.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(7.0f, 7.0f));

            ImGui::BeginChild("ai3d_card", ImVec2(cardW, cardH), true,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

            const float thumbSize = cardW - 14.0f; // 134 x 134 studio preview
            const ImVec2 p0 = ImGui::GetCursorScreenPos();
            const ImVec2 p1 = ImVec2(p0.x + thumbSize, p0.y + thumbSize);
            ImDrawList* dl = ImGui::GetWindowDrawList();

            // Studio card background
            dl->AddRectFilled(p0, p1, IM_COL32(16, 20, 28, 255), 5.0f);

            uintptr_t texHandle = 0;
            if (thumb.Texture) {
                texHandle = thumb.Texture->GetOrCreateImGuiTextureHandle();
            }

            if (texHandle != 0) {
                dl->AddImageRounded(reinterpret_cast<ImTextureID>(texHandle),
                                    p0, p1, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                                    IM_COL32(255, 255, 255, 255), 5.0f);
            } else {
                const char* placeholder = thumb.AttemptedLoad ? "No 3D Preview" : "Rendering 3D...";
                const ImVec2 textSz = ImGui::CalcTextSize(placeholder);
                dl->AddText(ImVec2(p0.x + (thumbSize - textSz.x) * 0.5f, p0.y + (thumbSize - textSz.y) * 0.5f),
                            IM_COL32(145, 165, 195, 210), placeholder);
            }

            // Corner Pill: Format badge (top-left)
            const ImU32 badgeBg = (item.AssetType == 2)
                ? IM_COL32(18, 140, 75, 230)
                : (item.IsPly ? IM_COL32(185, 130, 24, 220) : IM_COL32(22, 135, 175, 220));
            const ImVec2 badgeTextSz = ImGui::CalcTextSize(item.ExtUpper.c_str());
            const ImVec2 bMin(p0.x + 5.0f, p0.y + 5.0f);
            const ImVec2 bMax(bMin.x + badgeTextSz.x + 8.0f, bMin.y + badgeTextSz.y + 3.0f);
            dl->AddRectFilled(bMin, bMax, badgeBg, 4.0f);
            dl->AddText(ImVec2(bMin.x + 4.0f, bMin.y + 1.5f), IM_COL32(255, 255, 255, 245), item.ExtUpper.c_str());

            // Corner Pill: File Size (top-right)
            char sizeBuf[24];
            const double sizeMB = static_cast<double>(item.FileSizeBytes) / (1024.0 * 1024.0);
            if (sizeMB >= 1.0) {
                std::snprintf(sizeBuf, sizeof(sizeBuf), "%.1f MB", sizeMB);
            } else {
                std::snprintf(sizeBuf, sizeof(sizeBuf), "%.0f KB", static_cast<double>(item.FileSizeBytes) / 1024.0);
            }
            const ImVec2 szText = ImGui::CalcTextSize(sizeBuf);
            const ImVec2 sMax(p1.x - 5.0f, p0.y + 5.0f + szText.y + 3.0f);
            const ImVec2 sMin(sMax.x - szText.x - 8.0f, p0.y + 5.0f);
            dl->AddRectFilled(sMin, sMax, IM_COL32(10, 14, 22, 200), 4.0f);
            dl->AddText(ImVec2(sMin.x + 4.0f, sMin.y + 1.5f), IM_COL32(215, 228, 245, 235), sizeBuf);

            // Subtle Turntable Yaw Pill (bottom-right when rendered from 3D)
            if (thumb.RenderedFrom3D) {
                char yawBuf[16];
                std::snprintf(yawBuf, sizeof(yawBuf), "%d deg", static_cast<int>(std::fmod(thumb.YawDeg, 360.0f)));
                const ImVec2 ySz = ImGui::CalcTextSize(yawBuf);
                const ImVec2 yMax(p1.x - 5.0f, p1.y - 5.0f);
                const ImVec2 yMin(yMax.x - ySz.x - 8.0f, yMax.y - ySz.y - 3.0f);
                dl->AddRectFilled(yMin, yMax, IM_COL32(12, 16, 24, 185), 3.0f);
                dl->AddText(ImVec2(yMin.x + 4.0f, yMin.y + 1.5f), IM_COL32(175, 220, 255, 225), yawBuf);
            }

            // Interactive Thumbnail Area (Hover Glow + HD 240x240 Zoom Tooltip + Double-Click Spawn)
            ImGui::InvisibleButton("##thumb_btn", ImVec2(thumbSize, thumbSize));
            if (ImGui::IsItemHovered()) {
                const ImU32 hoverBorderCol = (item.AssetType == 2)
                    ? IM_COL32(50, 240, 130, 245)
                    : (item.IsPly ? IM_COL32(255, 208, 72, 240) : IM_COL32(66, 225, 255, 240));
                dl->AddRect(p0, p1, hoverBorderCol, 5.0f, 0, 2.0f);
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                    spawnGeneratedAsset(item.RelPath, item.AssetType);
                }

                // HD 240x240 Studio Preview Zoom Tooltip
                ImGui::BeginTooltip();
                if (texHandle != 0) {
                    ImGui::Image(reinterpret_cast<ImTextureID>(texHandle), ImVec2(240.0f, 240.0f));
                }
                ImGui::TextColored((item.AssetType == 2)
                                       ? ImVec4(0.35f, 0.95f, 0.65f, 1.0f)
                                       : (item.IsPly ? ImVec4(1.0f, 0.84f, 0.34f, 1.0f) : ImVec4(0.35f, 0.92f, 1.0f, 1.0f)),
                                   "%s", item.DisplayName.c_str());
                ImGui::TextDisabled("%s (%s)", item.FileName.c_str(), sizeBuf);
                if (thumb.ElementCount > 0) {
                    if (item.AssetType == 2) {
                        ImGui::Text("Micro-Surfels: %u surfels (2D PBR discs)", thumb.ElementCount);
                    } else if (item.IsPly) {
                        ImGui::Text("3D Gaussians: %u splats", thumb.ElementCount);
                    } else {
                        ImGui::Text("Geometry: %u tris | %u verts", thumb.ElementCount, thumb.VertexCount);
                    }
                }
                ImGui::TextDisabled("Double-click card to Spawn | Click '3D' to rotate +45 deg");
                ImGui::EndTooltip();
            }

            // Clean Asset Title
            ImGui::Spacing();
            ImGui::TextUnformatted(item.DisplayName.c_str());

            // Action Row: [ Spawn ] [ 3D ] [ X ]
            const float rowW = thumbSize;
            const float spinBtnW = 30.0f;
            const float delBtnW = 24.0f;
            const float btnGap = 4.0f;
            const float spawnBtnW = std::max(44.0f, rowW - spinBtnW - delBtnW - btnGap * 2.0f);

            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(btnGap, 0.0f));

            ImGui::PushStyleColor(ImGuiCol_Button, (item.AssetType == 2)
                ? ImVec4(0.12f, 0.58f, 0.35f, 1.0f)
                : (item.IsPly ? ImVec4(0.68f, 0.48f, 0.12f, 1.0f) : ImVec4(0.13f, 0.54f, 0.34f, 1.0f)));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (item.AssetType == 2)
                ? ImVec4(0.16f, 0.74f, 0.44f, 1.0f)
                : (item.IsPly ? ImVec4(0.84f, 0.60f, 0.16f, 1.0f) : ImVec4(0.18f, 0.69f, 0.44f, 1.0f)));
            if (ImGui::Button("Spawn", ImVec2(spawnBtnW, 22.0f))) {
                spawnGeneratedAsset(item.RelPath, item.AssetType);
            }
            ImGui::PopStyleColor(2);

            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.26f, 0.38f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.38f, 0.56f, 1.0f));
            if (ImGui::Button("3D", ImVec2(spinBtnW, 22.0f))) {
                thumb.YawDeg = std::fmod(thumb.YawDeg + 45.0f, 360.0f);
                if (RenderAndCacheAssetThumbnail(item.RelPath, item.IsPly, thumb, true)) {
                    ShowStatusMessage("Rotated 3D studio preview -> " + std::to_string(static_cast<int>(thumb.YawDeg)) + " deg");
                }
            }
            ImGui::PopStyleColor(2);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Rotate 3D studio preview +45 deg (renders live 3D geometry)");
            }

            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.45f, 0.16f, 0.18f, 0.85f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.72f, 0.22f, 0.24f, 1.0f));
            if (ImGui::Button("X", ImVec2(delBtnW, 22.0f))) {
                pendingDeleteRelPath = item.RelPath;
                pendingDeleteIsPly = item.IsPly;
                pendingDeleteAssetType = item.AssetType;
            }
            ImGui::PopStyleColor(2);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Delete asset & thumbnail from disk");
            }

            ImGui::PopStyleVar(2);

            ImGui::EndChild();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(2);
            ImGui::PopID();
        }
        ImGui::PopStyleVar();

        if (!anyPending3DRender) {
            s_ForceReRenderAll3D = false;
        }

        // Handle deferred asset deletion cleanly outside iteration
        if (!pendingDeleteRelPath.empty()) {
            const fs::path targetPath(pendingDeleteRelPath);
            const std::string stem = targetPath.stem().string();
            const fs::path dir = targetPath.parent_path();
            std::error_code delEc;
            fs::remove(targetPath, delEc);

            if (pendingDeleteAssetType == 2) {
                fs::remove(dir / (stem + "_preview.png"), delEc);
            } else if (pendingDeleteIsPly) {
                fs::remove(dir / (stem + "_ply_preview.png"), delEc);
                if (!fs::exists(dir / (stem + ".glb"), delEc) && !fs::exists(dir / (stem + ".gltf"), delEc)) {
                    fs::remove(dir / (stem + "_preview.png"), delEc);
                }
            } else {
                if (!fs::exists(dir / (stem + ".ply"), delEc)) {
                    fs::remove(dir / (stem + "_preview.png"), delEc);
                }
            }
            g_AI3DThumbCache.erase(pendingDeleteRelPath);
            ModelManager::UnloadModel(pendingDeleteRelPath);
            ShowStatusMessage("Deleted asset: " + targetPath.filename().string());
        }
    }

    ImGui::EndChild();
    ImGui::End();
}

} // namespace Hela
