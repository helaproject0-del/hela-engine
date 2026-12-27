#define HELA_FILAMENT_EXPORTS
#include "hela_filament.h"

#include <filament/Camera.h>
#include <filament/ColorGrading.h>
#include <filament/Engine.h>
#include <filament/IndexBuffer.h>
#include <filament/IndirectLight.h>
#include <filament/LightManager.h>
#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/RenderableManager.h>
#include <filament/Renderer.h>
#include <filament/Scene.h>
#include <filament/Skybox.h>
#include <filament/SwapChain.h>
#include <filament/Texture.h>
#include <filament/TextureSampler.h>
#include <filament/TransformManager.h>
#include <filament/VertexBuffer.h>
#include <filament/View.h>
#include <filament/Viewport.h>

#include <filament-iblprefilter/IBLPrefilterContext.h>
#include <filamat/MaterialBuilder.h>

#include <gltfio/AssetLoader.h>
#include <gltfio/FilamentAsset.h>
#include <gltfio/FilamentInstance.h>
#include <gltfio/MaterialProvider.h>
#include <gltfio/ResourceLoader.h>
#include <gltfio/TextureProvider.h>
#include <gltfio/materials/uberarchive.h>

#include <math/mat4.h>
#include <math/norm.h>
#include <math/vec3.h>
#include <math/vec4.h>
#include <utils/EntityManager.h>

#include "stb_image.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

using namespace filament;
using namespace filament::math;

namespace {

struct PbrVertex {
    float3 pos;
    short4 tangentFrame; // packed quaternion
    float2 uv;
};

struct BoxGeometry {
    VertexBuffer* vb = nullptr;
    IndexBuffer* ib = nullptr;
};

struct FilamentState {
    Engine* engine = nullptr;
    SwapChain* swapChain = nullptr;
    Renderer* renderer = nullptr;
    Scene* scene = nullptr;
    View* view = nullptr;
    Camera* camera = nullptr;
    ColorGrading* colorGrading = nullptr;
    Skybox* skybox = nullptr;
    IndirectLight* ibl = nullptr;
    Texture* skyCubemap = nullptr;
    Texture* iblSpecular = nullptr;
    Texture* iblIrradiance = nullptr;
    utils::Entity camEntity;
    utils::Entity sunEntity;

    Material* litTexMat = nullptr;
    Material* waterMat = nullptr;
    std::vector<MaterialInstance*> matInstances;
    std::vector<Texture*> textures;
    std::unordered_map<std::string, Texture*> texCache;
    std::vector<VertexBuffer*> vbs;
    std::vector<IndexBuffer*> ibs;
    std::vector<utils::Entity> extraEntities;
    BoxGeometry unitBox;

    gltfio::MaterialProvider* matProvider = nullptr;
    gltfio::AssetLoader* assetLoader = nullptr;
    gltfio::ResourceLoader* resourceLoader = nullptr;
    gltfio::TextureProvider* stbProvider = nullptr;
    std::vector<gltfio::FilamentAsset*> assets;
    std::unordered_map<std::string, gltfio::FilamentAsset*> assetCache;

    uint32_t width = 1600;
    uint32_t height = 900;
    float fovDeg = 50.0f;
} g_hf;

static std::vector<uint8_t> readFileBytes(const char* path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f.is_open()) return {};
    auto sz = f.tellg();
    if (sz <= 0) return {};
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    f.seekg(0);
    f.read(reinterpret_cast<char*>(buf.data()), sz);
    return buf;
}

static short4 packNormalQuat(float3 n, float3 t = { 1, 0, 0 }) {
    n = normalize(n);
    if (std::abs(dot(n, t)) > 0.99f) t = { 0, 0, 1 };
    float3 b = normalize(cross(n, t));
    t = cross(b, n);
    mat3f tbn(t, b, n);
    quatf q = mat3f::packTangentFrame(tbn);
    return packSnorm16(q.xyzw);
}

static Texture* loadSrgbTexture(const char* path) {
    if (!path || !*path) return nullptr;
    auto it = g_hf.texCache.find(path);
    if (it != g_hf.texCache.end()) return it->second;

    int w = 0, h = 0, comp = 0;
    uint8_t* pixels = stbi_load(path, &w, &h, &comp, 4);
    if (!pixels) return nullptr;

    size_t byteCount = size_t(w) * size_t(h) * 4;
    uint8_t* copy = static_cast<uint8_t*>(std::malloc(byteCount));
    std::memcpy(copy, pixels, byteCount);
    stbi_image_free(pixels);

    Texture* tex = Texture::Builder()
        .width(uint32_t(w))
        .height(uint32_t(h))
        .levels(0xff)
        .sampler(Texture::Sampler::SAMPLER_2D)
        .format(Texture::InternalFormat::SRGB8_A8)
        .usage(Texture::Usage::DEFAULT | Texture::Usage::GEN_MIPMAPPABLE)
        .build(*g_hf.engine);

    Texture::PixelBufferDescriptor pbd(
        copy, byteCount,
        Texture::Format::RGBA, Texture::Type::UBYTE,
        [](void* buf, size_t, void*) { std::free(buf); });
    tex->setImage(*g_hf.engine, 0, std::move(pbd));
    tex->generateMipmaps(*g_hf.engine);

    g_hf.textures.push_back(tex);
    g_hf.texCache[path] = tex;
    return tex;
}

static void buildRuntimeMaterials() {
    filamat::MaterialBuilder::init();

    // 1. Textured PBR Lit Material (Terrain + Temple Stone)
    {
        filamat::Package pkg = filamat::MaterialBuilder()
            .name("HelaLitTextured")
            .material(R"(
                void material(inout MaterialInputs material) {
                    prepareMaterial(material);
                    vec2 uv = getUV0() * materialParams.uvScale;
                    vec4 texCol = texture(materialParams_albedoMap, uv);
                    material.baseColor.rgb = mix(materialParams.baseColor, texCol.rgb * materialParams.baseColor, materialParams.useTex);
                    material.metallic = 0.0;
                    material.roughness = materialParams.roughness;
                    material.ambientOcclusion = 0.85;
                }
            )")
            .parameter("baseColor", filamat::MaterialBuilder::UniformType::FLOAT3)
            .parameter("roughness", filamat::MaterialBuilder::UniformType::FLOAT)
            .parameter("uvScale", filamat::MaterialBuilder::UniformType::FLOAT)
            .parameter("useTex", filamat::MaterialBuilder::UniformType::FLOAT)
            .parameter("albedoMap", filamat::MaterialBuilder::SamplerType::SAMPLER_2D)
            .require(VertexAttribute::UV0)
            .shading(filamat::MaterialBuilder::Shading::LIT)
            .targetApi(filamat::MaterialBuilder::TargetApi::ALL)
            .platform(filamat::MaterialBuilder::Platform::DESKTOP)
            .build(g_hf.engine->getJobSystem());

        g_hf.litTexMat = Material::Builder()
            .package(pkg.getData(), pkg.getSize())
            .build(*g_hf.engine);
    }

    // 2. Reflective ClearCoat Water Material
    {
        filamat::Package pkg = filamat::MaterialBuilder()
            .name("HelaWater")
            .material(R"(
                void material(inout MaterialInputs material) {
                    prepareMaterial(material);
                    material.baseColor = vec4(0.035, 0.11, 0.115, 0.88);
                    material.metallic = 0.08;
                    material.roughness = 0.06;
                    material.clearCoat = 1.0;
                    material.clearCoatRoughness = 0.04;
                    material.reflectance = 0.85;
                }
            )")
            .shading(filamat::MaterialBuilder::Shading::LIT)
            .blending(filamat::MaterialBuilder::BlendingMode::TRANSPARENT)
            .targetApi(filamat::MaterialBuilder::TargetApi::ALL)
            .platform(filamat::MaterialBuilder::Platform::DESKTOP)
            .build(g_hf.engine->getJobSystem());

        g_hf.waterMat = Material::Builder()
            .package(pkg.getData(), pkg.getSize())
            .build(*g_hf.engine);
    }

    filamat::MaterialBuilder::shutdown();
}

static void createUnitBoxGeometry() {
    struct Face { float3 n; float3 u; float3 v; };
    const Face faces[6] = {
        { { 0,  0,  1}, { 1, 0, 0}, {0, 1, 0} },
        { { 0,  0, -1}, {-1, 0, 0}, {0, 1, 0} },
        { { 1,  0,  0}, { 0, 0,-1}, {0, 1, 0} },
        { {-1,  0,  0}, { 0, 0, 1}, {0, 1, 0} },
        { { 0,  1,  0}, { 1, 0, 0}, {0, 0,-1} },
        { { 0, -1,  0}, { 1, 0, 0}, {0, 0, 1} },
    };
    auto* verts = static_cast<PbrVertex*>(std::malloc(sizeof(PbrVertex) * 24));
    auto* indices = static_cast<uint16_t*>(std::malloc(sizeof(uint16_t) * 36));
    for (int f = 0; f < 6; ++f) {
        short4 tf = packNormalQuat(faces[f].n, faces[f].u);
        float3 c = faces[f].n * 0.5f;
        float3 u = faces[f].u * 0.5f;
        float3 v = faces[f].v * 0.5f;
        int base = f * 4;
        verts[base + 0] = { c - u - v, tf, {0, 0} };
        verts[base + 1] = { c + u - v, tf, {1, 0} };
        verts[base + 2] = { c + u + v, tf, {1, 1} };
        verts[base + 3] = { c - u + v, tf, {0, 1} };
        int ib = f * 6;
        indices[ib + 0] = uint16_t(base + 0);
        indices[ib + 1] = uint16_t(base + 1);
        indices[ib + 2] = uint16_t(base + 2);
        indices[ib + 3] = uint16_t(base + 0);
        indices[ib + 4] = uint16_t(base + 2);
        indices[ib + 5] = uint16_t(base + 3);
    }

    g_hf.unitBox.vb = VertexBuffer::Builder()
        .vertexCount(24)
        .bufferCount(1)
        .attribute(VertexAttribute::POSITION, 0, VertexBuffer::AttributeType::FLOAT3, offsetof(PbrVertex, pos), sizeof(PbrVertex))
        .attribute(VertexAttribute::TANGENTS, 0, VertexBuffer::AttributeType::SHORT4, offsetof(PbrVertex, tangentFrame), sizeof(PbrVertex))
        .normalized(VertexAttribute::TANGENTS)
        .attribute(VertexAttribute::UV0,      0, VertexBuffer::AttributeType::FLOAT2, offsetof(PbrVertex, uv), sizeof(PbrVertex))
        .build(*g_hf.engine);
    g_hf.unitBox.vb->setBufferAt(*g_hf.engine, 0,
        VertexBuffer::BufferDescriptor(verts, sizeof(PbrVertex) * 24, [](void* p, size_t, void*) { std::free(p); }));

    g_hf.unitBox.ib = IndexBuffer::Builder()
        .indexCount(36)
        .bufferType(IndexBuffer::IndexType::USHORT)
        .build(*g_hf.engine);
    g_hf.unitBox.ib->setBuffer(*g_hf.engine,
        IndexBuffer::BufferDescriptor(indices, sizeof(uint16_t) * 36, [](void* p, size_t, void*) { std::free(p); }));
}

} // namespace

extern "C" {

HF_API int hf_init(void* hwnd, uint32_t width, uint32_t height, int use_vulkan) {
    if (!hwnd || width == 0 || height == 0) return 0;
    g_hf.width = width;
    g_hf.height = height;

    Engine::Backend backend = use_vulkan ? Engine::Backend::VULKAN : Engine::Backend::OPENGL;
    g_hf.engine = Engine::create(backend);
    if (!g_hf.engine && use_vulkan) {
        g_hf.engine = Engine::create(Engine::Backend::OPENGL);
    }
    if (!g_hf.engine) return 0;

    g_hf.swapChain = g_hf.engine->createSwapChain(hwnd);
    g_hf.renderer  = g_hf.engine->createRenderer();
    g_hf.scene     = g_hf.engine->createScene();
    g_hf.view      = g_hf.engine->createView();

    auto& em = utils::EntityManager::get();
    g_hf.camEntity = em.create();
    g_hf.camera = g_hf.engine->createCamera(g_hf.camEntity);
    g_hf.camera->setExposure(16.0f, 1.0f / 125.0f, 100.0f);
    g_hf.camera->setProjection(g_hf.fovDeg, double(width) / double(height), 0.1, 500.0);

    g_hf.colorGrading = ColorGrading::Builder()
        .toneMapping(ColorGrading::ToneMapping::ACES)
        .build(*g_hf.engine);

    g_hf.view->setScene(g_hf.scene);
    g_hf.view->setCamera(g_hf.camera);
    g_hf.view->setViewport({ 0, 0, width, height });
    g_hf.view->setColorGrading(g_hf.colorGrading);
    g_hf.view->setAntiAliasing(View::AntiAliasing::FXAA);
    g_hf.view->setShadowingEnabled(true);

    View::TemporalAntiAliasingOptions taa;
    taa.enabled = true;
    g_hf.view->setTemporalAntiAliasingOptions(taa);

    View::BloomOptions bloom;
    bloom.enabled = true;
    bloom.strength = 0.22f;
    g_hf.view->setBloomOptions(bloom);

    View::AmbientOcclusionOptions ao;
    ao.enabled = true;
    ao.radius = 0.65f;
    ao.intensity = 1.35f;
    g_hf.view->setAmbientOcclusionOptions(ao);

    View::ScreenSpaceReflectionsOptions ssr;
    ssr.enabled = true;
    ssr.thickness = 0.15f;
    ssr.maxDistance = 12.0f;
    g_hf.view->setScreenSpaceReflectionsOptions(ssr);

    View::FogOptions fog;
    fog.enabled = true;
    fog.distance = 10.0f;
    fog.maximumOpacity = 0.58f;
    fog.density = 0.018f;
    fog.color = { 0.85f, 0.72f, 0.52f };
    fog.inScatteringStart = 8.0f;
    fog.inScatteringSize = 24.0f;
    g_hf.view->setFogOptions(fog);

    g_hf.skybox = Skybox::Builder()
        .color({ 0.72f, 0.58f, 0.44f, 1.0f })
        .build(*g_hf.engine);
    g_hf.scene->setSkybox(g_hf.skybox);

    g_hf.sunEntity = em.create();
    LightManager::Builder(LightManager::Type::SUN)
        .color({ 1.0f, 0.86f, 0.65f })
        .intensity(115000.0f)
        .direction({ -0.55f, -0.35f, -0.75f })
        .castShadows(true)
        .sunAngularRadius(1.9f)
        .build(*g_hf.engine, g_hf.sunEntity);
    g_hf.scene->addEntity(g_hf.sunEntity);

    buildRuntimeMaterials();
    createUnitBoxGeometry();

    g_hf.matProvider = gltfio::createUbershaderProvider(
        g_hf.engine, UBERARCHIVE_DEFAULT_DATA, UBERARCHIVE_DEFAULT_SIZE);
    g_hf.assetLoader = gltfio::AssetLoader::create({ g_hf.engine, g_hf.matProvider });
    g_hf.stbProvider = gltfio::createStbProvider(g_hf.engine);
    g_hf.resourceLoader = new gltfio::ResourceLoader({ g_hf.engine, ".", true });
    g_hf.resourceLoader->addTextureProvider("image/jpeg", g_hf.stbProvider);
    g_hf.resourceLoader->addTextureProvider("image/png", g_hf.stbProvider);

    std::printf("[HelaFilament] Google Filament v1.81.0 AAA Pipeline initialized (%ux%u, backend=%s)\n",
        width, height,
        g_hf.engine->getBackend() == Engine::Backend::VULKAN ? "Vulkan" : "OpenGL");
    return 1;
}

HF_API int hf_set_hdri_sky(const char* hdr_path, float ibl_intensity) {
    if (!g_hf.engine || !hdr_path) return 0;
    int w = 0, h = 0, comp = 0;
    float* hdr = stbi_loadf(hdr_path, &w, &h, &comp, 4);
    if (!hdr) return 0;

    size_t byteCount = size_t(w) * size_t(h) * 4 * sizeof(float);
    float* copy = static_cast<float*>(std::malloc(byteCount));
    std::memcpy(copy, hdr, byteCount);
    stbi_image_free(hdr);

    Texture* equirect = Texture::Builder()
        .width(uint32_t(w))
        .height(uint32_t(h))
        .levels(0xff)
        .format(Texture::InternalFormat::RGBA32F)
        .sampler(Texture::Sampler::SAMPLER_2D)
        .usage(Texture::Usage::DEFAULT | Texture::Usage::GEN_MIPMAPPABLE)
        .build(*g_hf.engine);

    equirect->setImage(*g_hf.engine, 0, Texture::PixelBufferDescriptor(
        copy, byteCount, Texture::Format::RGBA, Texture::Type::FLOAT,
        [](void* p, size_t, void*) { std::free(p); }));
    equirect->generateMipmaps(*g_hf.engine);

    IBLPrefilterContext ctx(*g_hf.engine);
    IBLPrefilterContext::EquirectangularToCubemap equirectToCube(ctx);
    IBLPrefilterContext::SpecularFilter specFilter(ctx);
    IBLPrefilterContext::IrradianceFilter irrFilter(ctx);

    Texture* envCube = equirectToCube(equirect);
    Texture* specCube = specFilter(envCube);
    Texture* irrCube = irrFilter({ .generateMipmap = false }, envCube);
    g_hf.engine->destroy(equirect);

    if (g_hf.skybox) g_hf.engine->destroy(g_hf.skybox);
    if (g_hf.ibl) g_hf.engine->destroy(g_hf.ibl);
    if (g_hf.skyCubemap) g_hf.engine->destroy(g_hf.skyCubemap);
    if (g_hf.iblSpecular) g_hf.engine->destroy(g_hf.iblSpecular);
    if (g_hf.iblIrradiance) g_hf.engine->destroy(g_hf.iblIrradiance);

    g_hf.skyCubemap = envCube;
    g_hf.iblSpecular = specCube;
    g_hf.iblIrradiance = irrCube;

    g_hf.skybox = Skybox::Builder()
        .environment(g_hf.skyCubemap)
        .showSun(true)
        .build(*g_hf.engine);
    g_hf.scene->setSkybox(g_hf.skybox);

    g_hf.ibl = IndirectLight::Builder()
        .reflections(g_hf.iblSpecular)
        .irradiance(g_hf.iblIrradiance)
        .intensity(ibl_intensity)
        .build(*g_hf.engine);
    g_hf.scene->setIndirectLight(g_hf.ibl);

    std::printf("[HelaFilament] Loaded 2K HDRI Sky + Prefiltered IBL: %s\n", hdr_path);
    return 1;
}

HF_API int hf_add_terrain(int res, float size_m, float height_scale, const float* heights, const char* albedo_jpg) {
    if (!g_hf.engine || !heights || res < 2) return 0;
    const int nVerts = res * res;
    const int nTris = (res - 1) * (res - 1) * 2;
    auto* verts = static_cast<PbrVertex*>(std::malloc(sizeof(PbrVertex) * size_t(nVerts)));
    auto* indices = static_cast<uint32_t*>(std::malloc(sizeof(uint32_t) * size_t(nTris * 3)));

    const float half = size_m * 0.5f;
    const float step = size_m / float(res - 1);
    auto hAt = [&](int x, int z) -> float {
        x = std::max(0, std::min(res - 1, x));
        z = std::max(0, std::min(res - 1, z));
        return heights[z * res + x];
    };

    for (int z = 0; z < res; ++z) {
        for (int x = 0; x < res; ++x) {
            float px = -half + x * step;
            float pz = -half + z * step;
            float py = hAt(x, z);
            float hl = hAt(x - 1, z);
            float hr = hAt(x + 1, z);
            float hd = hAt(x, z - 1);
            float hu = hAt(x, z + 1);
            float3 n = normalize(float3{ hl - hr, 2.0f * step, hd - hu });
            verts[z * res + x] = { {px, py, pz}, packNormalQuat(n), { float(x) / (res - 1), float(z) / (res - 1) } };
        }
    }

    int idx = 0;
    for (int z = 0; z < res - 1; ++z) {
        for (int x = 0; x < res - 1; ++x) {
            uint32_t i0 = uint32_t(z * res + x);
            uint32_t i1 = i0 + 1;
            uint32_t i2 = i0 + uint32_t(res);
            uint32_t i3 = i2 + 1;
            indices[idx++] = i0; indices[idx++] = i2; indices[idx++] = i1;
            indices[idx++] = i1; indices[idx++] = i2; indices[idx++] = i3;
        }
    }

    VertexBuffer* vb = VertexBuffer::Builder()
        .vertexCount(uint32_t(nVerts))
        .bufferCount(1)
        .attribute(VertexAttribute::POSITION, 0, VertexBuffer::AttributeType::FLOAT3, offsetof(PbrVertex, pos), sizeof(PbrVertex))
        .attribute(VertexAttribute::TANGENTS, 0, VertexBuffer::AttributeType::SHORT4, offsetof(PbrVertex, tangentFrame), sizeof(PbrVertex))
        .normalized(VertexAttribute::TANGENTS)
        .attribute(VertexAttribute::UV0,      0, VertexBuffer::AttributeType::FLOAT2, offsetof(PbrVertex, uv), sizeof(PbrVertex))
        .build(*g_hf.engine);
    vb->setBufferAt(*g_hf.engine, 0, VertexBuffer::BufferDescriptor(verts, sizeof(PbrVertex) * size_t(nVerts), [](void* p, size_t, void*) { std::free(p); }));

    IndexBuffer* ib = IndexBuffer::Builder()
        .indexCount(uint32_t(nTris * 3))
        .bufferType(IndexBuffer::IndexType::UINT)
        .build(*g_hf.engine);
    ib->setBuffer(*g_hf.engine, IndexBuffer::BufferDescriptor(indices, sizeof(uint32_t) * size_t(nTris * 3), [](void* p, size_t, void*) { std::free(p); }));

    g_hf.vbs.push_back(vb);
    g_hf.ibs.push_back(ib);

    MaterialInstance* mi = g_hf.litTexMat->createInstance();
    Texture* tex = loadSrgbTexture(albedo_jpg);
    mi->setParameter("baseColor", float3{ 0.72f, 0.70f, 0.62f });
    mi->setParameter("roughness", 0.90f);
    mi->setParameter("uvScale", 22.0f);
    mi->setParameter("useTex", tex ? 1.0f : 0.0f);
    if (tex) {
        TextureSampler sampler(TextureSampler::MinFilter::LINEAR_MIPMAP_LINEAR, TextureSampler::MagFilter::LINEAR, TextureSampler::WrapMode::REPEAT);
        mi->setParameter("albedoMap", tex, sampler);
    }
    g_hf.matInstances.push_back(mi);

    utils::Entity ent = utils::EntityManager::get().create();
    RenderableManager::Builder(1)
        .boundingBox({ { -half, -height_scale, -half }, { half, height_scale, half } })
        .material(0, mi)
        .geometry(0, RenderableManager::PrimitiveType::TRIANGLES, vb, ib, 0, uint32_t(nTris * 3))
        .receiveShadows(true)
        .castShadows(false)
        .build(*g_hf.engine, ent);
    g_hf.scene->addEntity(ent);
    g_hf.extraEntities.push_back(ent);
    return 1;
}

HF_API int hf_add_water(float cx, float cy, float cz, float sx, float sz) {
    if (!g_hf.engine || !g_hf.waterMat) return 0;
    MaterialInstance* mi = g_hf.waterMat->createInstance();
    g_hf.matInstances.push_back(mi);

    utils::Entity ent = utils::EntityManager::get().create();
    RenderableManager::Builder(1)
        .boundingBox({ { -0.5f, -0.5f, -0.5f }, { 0.5f, 0.5f, 0.5f } })
        .material(0, mi)
        .geometry(0, RenderableManager::PrimitiveType::TRIANGLES, g_hf.unitBox.vb, g_hf.unitBox.ib, 0, 36)
        .receiveShadows(true)
        .castShadows(false)
        .build(*g_hf.engine, ent);

    auto& tm = g_hf.engine->getTransformManager();
    tm.create(ent);
    mat4f xf = mat4f::translation(float3{ cx, cy - 0.05f, cz }) * mat4f::scaling(float3{ sx, 0.1f, sz });
    tm.setTransform(tm.getInstance(ent), xf);

    g_hf.scene->addEntity(ent);
    g_hf.extraEntities.push_back(ent);
    return 1;
}

HF_API int hf_add_box(float px, float py, float pz,
                      float rx_deg, float ry_deg, float rz_deg,
                      float sx, float sy, float sz,
                      float r, float g, float b, float roughness, float uv_scale,
                      const char* albedo_jpg) {
    if (!g_hf.engine || !g_hf.litTexMat) return 0;
    MaterialInstance* mi = g_hf.litTexMat->createInstance();
    Texture* tex = loadSrgbTexture(albedo_jpg);
    mi->setParameter("baseColor", float3{ r, g, b });
    mi->setParameter("roughness", roughness);
    mi->setParameter("uvScale", uv_scale);
    mi->setParameter("useTex", tex ? 1.0f : 0.0f);
    if (tex) {
        TextureSampler sampler(TextureSampler::MinFilter::LINEAR_MIPMAP_LINEAR, TextureSampler::MagFilter::LINEAR, TextureSampler::WrapMode::REPEAT);
        mi->setParameter("albedoMap", tex, sampler);
    }
    g_hf.matInstances.push_back(mi);

    utils::Entity ent = utils::EntityManager::get().create();
    RenderableManager::Builder(1)
        .boundingBox({ { -0.5f, -0.5f, -0.5f }, { 0.5f, 0.5f, 0.5f } })
        .material(0, mi)
        .geometry(0, RenderableManager::PrimitiveType::TRIANGLES, g_hf.unitBox.vb, g_hf.unitBox.ib, 0, 36)
        .receiveShadows(true)
        .castShadows(true)
        .build(*g_hf.engine, ent);

    constexpr float kDeg2Rad = 3.14159265358979323846f / 180.0f;
    mat4f xf = mat4f::translation(float3{ px, py, pz })
        * mat4f::rotation(rz_deg * kDeg2Rad, float3{ 0, 0, 1 })
        * mat4f::rotation(ry_deg * kDeg2Rad, float3{ 0, 1, 0 })
        * mat4f::rotation(rx_deg * kDeg2Rad, float3{ 1, 0, 0 })
        * mat4f::scaling(float3{ sx, sy, sz });

    auto& tm = g_hf.engine->getTransformManager();
    tm.create(ent);
    tm.setTransform(tm.getInstance(ent), xf);

    g_hf.scene->addEntity(ent);
    g_hf.extraEntities.push_back(ent);
    return 1;
}

HF_API void hf_add_point_light(float px, float py, float pz,
                               float r, float g, float b,
                               float intensity, float radius) {
    if (!g_hf.engine) return;
    utils::Entity ent = utils::EntityManager::get().create();
    LightManager::Builder(LightManager::Type::POINT)
        .position({ px, py, pz })
        .color({ r, g, b })
        .intensity(intensity * 2800.0f)
        .falloff(radius)
        .castShadows(false)
        .build(*g_hf.engine, ent);
    g_hf.scene->addEntity(ent);
    g_hf.extraEntities.push_back(ent);
}

HF_API int hf_add_gltf(const char* path,
                       float px, float py, float pz,
                       float rx_deg, float ry_deg, float rz_deg,
                       float sx, float sy, float sz) {
    if (!g_hf.engine || !g_hf.assetLoader || !path) return 0;

    gltfio::FilamentAsset* asset = nullptr;
    gltfio::FilamentInstance* inst = nullptr;

    auto it = g_hf.assetCache.find(path);
    if (it != g_hf.assetCache.end()) {
        asset = it->second;
        inst = g_hf.assetLoader->createInstance(asset);
    } else {
        auto bytes = readFileBytes(path);
        if (bytes.empty()) return 0;
        asset = g_hf.assetLoader->createInstancedAsset(bytes.data(), uint32_t(bytes.size()), &inst, 1);
        if (!asset || !inst) return 0;

        delete g_hf.resourceLoader;
        g_hf.resourceLoader = new gltfio::ResourceLoader({ g_hf.engine, path, true });
        g_hf.resourceLoader->addTextureProvider("image/jpeg", g_hf.stbProvider);
        g_hf.resourceLoader->addTextureProvider("image/png", g_hf.stbProvider);
        g_hf.resourceLoader->loadResources(asset);

        g_hf.assets.push_back(asset);
        g_hf.assetCache[path] = asset;
    }

    if (!inst) return 0;

    constexpr float kDeg2Rad = 3.14159265358979323846f / 180.0f;
    mat4f xform = mat4f::translation(float3{ px, py, pz })
        * mat4f::rotation(rz_deg * kDeg2Rad, float3{ 0, 0, 1 })
        * mat4f::rotation(ry_deg * kDeg2Rad, float3{ 0, 1, 0 })
        * mat4f::rotation(rx_deg * kDeg2Rad, float3{ 1, 0, 0 })
        * mat4f::scaling(float3{ sx, sy, sz });

    auto& tm = g_hf.engine->getTransformManager();
    auto rootInst = tm.getInstance(inst->getRoot());
    if (rootInst) {
        tm.setTransform(rootInst, xform);
    }

    g_hf.scene->addEntities(inst->getEntities(), inst->getEntityCount());
    return 1;
}

HF_API void hf_set_camera(float ex, float ey, float ez,
                          float cx, float cy, float cz,
                          float fov_deg) {
    if (!g_hf.camera) return;
    g_hf.fovDeg = fov_deg;
    g_hf.camera->setProjection(fov_deg, double(g_hf.width) / double(g_hf.height), 0.1, 500.0);
    g_hf.camera->lookAt({ ex, ey, ez }, { cx, cy, cz }, { 0, 1, 0 });
}

HF_API void hf_set_sun(float dx, float dy, float dz,
                       float r, float g, float b, float intensity) {
    if (!g_hf.engine) return;
    auto& lm = g_hf.engine->getLightManager();
    auto inst = lm.getInstance(g_hf.sunEntity);
    if (inst) {
        lm.setDirection(inst, normalize(float3{ dx, dy, dz }));
        lm.setColor(inst, { r, g, b });
        lm.setIntensity(inst, intensity);
    }
}

HF_API void hf_resize(uint32_t width, uint32_t height) {
    if (!g_hf.view || !g_hf.camera || width == 0 || height == 0) return;
    g_hf.width = width;
    g_hf.height = height;
    g_hf.view->setViewport({ 0, 0, width, height });
    g_hf.camera->setProjection(g_hf.fovDeg, double(width) / double(height), 0.1, 500.0);
}

HF_API int hf_render(void) {
    if (!g_hf.renderer || !g_hf.swapChain || !g_hf.view) return 0;
    if (g_hf.renderer->beginFrame(g_hf.swapChain)) {
        g_hf.renderer->render(g_hf.view);
        g_hf.renderer->endFrame();
        return 1;
    }
    return 0;
}

HF_API void hf_shutdown(void) {
    if (!g_hf.engine) return;
    auto& em = utils::EntityManager::get();

    for (auto* a : g_hf.assets) {
        for (size_t i = 0; i < a->getAssetInstanceCount(); ++i) {
            auto* inst = a->getAssetInstances()[i];
            g_hf.scene->removeEntities(inst->getEntities(), inst->getEntityCount());
        }
        g_hf.assetLoader->destroyAsset(a);
    }
    g_hf.assets.clear();
    g_hf.assetCache.clear();

    for (auto ent : g_hf.extraEntities) {
        g_hf.scene->remove(ent);
        g_hf.engine->destroy(ent);
        em.destroy(ent);
    }
    g_hf.extraEntities.clear();

    delete g_hf.resourceLoader; g_hf.resourceLoader = nullptr;
    delete g_hf.stbProvider;    g_hf.stbProvider = nullptr;
    if (g_hf.assetLoader) gltfio::AssetLoader::destroy(&g_hf.assetLoader);
    if (g_hf.matProvider) { g_hf.matProvider->destroyMaterials(); delete g_hf.matProvider; g_hf.matProvider = nullptr; }

    for (auto* mi : g_hf.matInstances) g_hf.engine->destroy(mi);
    g_hf.matInstances.clear();
    if (g_hf.litTexMat) g_hf.engine->destroy(g_hf.litTexMat);
    if (g_hf.waterMat)  g_hf.engine->destroy(g_hf.waterMat);
    if (g_hf.unitBox.vb) g_hf.engine->destroy(g_hf.unitBox.vb);
    if (g_hf.unitBox.ib) g_hf.engine->destroy(g_hf.unitBox.ib);
    for (auto* vb : g_hf.vbs) g_hf.engine->destroy(vb);
    for (auto* ib : g_hf.ibs) g_hf.engine->destroy(ib);
    for (auto* t  : g_hf.textures) g_hf.engine->destroy(t);
    g_hf.vbs.clear(); g_hf.ibs.clear(); g_hf.textures.clear(); g_hf.texCache.clear();

    g_hf.scene->remove(g_hf.sunEntity);
    g_hf.engine->destroy(g_hf.sunEntity);
    em.destroy(g_hf.sunEntity);

    g_hf.engine->destroyCameraComponent(g_hf.camEntity);
    em.destroy(g_hf.camEntity);

    if (g_hf.ibl) g_hf.engine->destroy(g_hf.ibl);
    if (g_hf.skybox) g_hf.engine->destroy(g_hf.skybox);
    if (g_hf.skyCubemap) g_hf.engine->destroy(g_hf.skyCubemap);
    if (g_hf.iblSpecular) g_hf.engine->destroy(g_hf.iblSpecular);
    if (g_hf.iblIrradiance) g_hf.engine->destroy(g_hf.iblIrradiance);
    if (g_hf.colorGrading) g_hf.engine->destroy(g_hf.colorGrading);

    g_hf.engine->destroy(g_hf.view);
    g_hf.engine->destroy(g_hf.scene);
    g_hf.engine->destroy(g_hf.renderer);
    g_hf.engine->destroy(g_hf.swapChain);
    Engine::destroy(&g_hf.engine);
}

} // extern "C"
