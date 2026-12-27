// HELA Path Tracer - offline CPU path tracer (milestone 0)
//
// A standalone, dependency-free path tracer that renders a simple .ptscene file
// to PNG. It is the first step toward a GPU (compute / RT) path tracing pipeline
// for HELA Engine. The existing raster renderer is left completely untouched.
//
// Usage:
//   HelaPathTracer.exe scene.ptscene --out out.png
//   (width/height/samples/bounces can also be set inside the scene file)
//
// Scene file (one command per line, '#' comments):
//   camera px py pz lx ly lz fovDegrees
//   sun dx dy dz r g b intensity
//   sky r g b
//   exposure value
//   samples n
//   bounces n
//   width n
//   height n
//   material r g b roughness metallic emissionR emissionG emissionB
//   sphere cx cy cz radius materialIndex [segments]
//   box minx miny minz maxx maxy maxz materialIndex
//   quad ax ay az bx by bz cx cy cz dx dy dz materialIndex
//   obj path materialIndex

#include "../Core/PngWriter.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace pt {

constexpr float PI = 3.14159265358979323846f;

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;

    Vec3() = default;
    Vec3(float a, float b, float c) : x(a), y(b), z(c) {}
    explicit Vec3(float s) : x(s), y(s), z(s) {}

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(const Vec3& o) const { return {x * o.x, y * o.y, z * o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
};

inline Vec3 operator*(float s, const Vec3& v) { return v * s; }
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(const Vec3& v) { return std::sqrt(dot(v, v)); }
inline Vec3 normalize(const Vec3& v) {
    const float l = length(v);
    return (l > 1e-8f) ? v / l : Vec3(0.0f, 0.0f, 0.0f);
}
inline Vec3 vmin(const Vec3& a, const Vec3& b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline Vec3 vmax(const Vec3& a, const Vec3& b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) { return a * (1.0f - t) + b * t; }
inline float luminance(const Vec3& c) { return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z; }

struct RNG {
    uint32_t state;
    explicit RNG(uint32_t seed) : state(seed ? seed : 0x9E3779B9u) {}
    uint32_t next() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    float nextFloat() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }
};

static uint32_t Hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

struct Ray {
    Vec3 origin, dir;
};

struct Material {
    Vec3 albedo{0.8f};
    Vec3 emission{0.0f};
    float roughness = 0.8f;
    float metallic = 0.0f;
};

struct Triangle {
    Vec3 v0, v1, v2;
    Vec3 n0, n1, n2;
    int material = 0;
};

struct Hit {
    float t = 0.0f;
    Vec3 point;
    Vec3 normal;
    int material = 0;
    bool hit = false;
};

struct AABB {
    Vec3 mn{std::numeric_limits<float>::infinity()};
    Vec3 mx{-std::numeric_limits<float>::infinity()};
    void grow(const Vec3& p) { mn = vmin(mn, p); mx = vmax(mx, p); }
    void grow(const AABB& b) { mn = vmin(mn, b.mn); mx = vmax(mx, b.mx); }
};

inline bool intersectAABB(const AABB& box, const Ray& r, float tmax, float invDirX, float invDirY, float invDirZ) {
    float t0 = 0.0f, t1 = tmax;
    auto slab = [&](float origin, float invDir, float mn, float mx) {
        if (std::fabs(invDir) < 1e-12f) {
            return (origin >= mn && origin <= mx);
        }
        float a = (mn - origin) * invDir;
        float b = (mx - origin) * invDir;
        if (a > b) std::swap(a, b);
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
        return t0 <= t1;
    };
    if (!slab(r.origin.x, invDirX, box.mn.x, box.mx.x)) return false;
    if (!slab(r.origin.y, invDirY, box.mn.y, box.mx.y)) return false;
    if (!slab(r.origin.z, invDirZ, box.mn.z, box.mx.z)) return false;
    return t1 > 0.0f;
}

// ---------------------------------------------------------------- BVH
struct BVHNode {
    AABB box;
    int left = -1;
    int right = -1;
    int start = 0;
    int count = 0;
};

class BVH {
public:
    std::vector<Triangle> tris;
    std::vector<int> order;
    std::vector<BVHNode> nodes;

    void build() {
        order.resize(tris.size());
        for (size_t i = 0; i < tris.size(); ++i) order[i] = static_cast<int>(i);
        nodes.clear();
        if (!tris.empty()) buildNode(0, static_cast<int>(tris.size()));
    }

    bool intersect(const Ray& r, float tmax, Hit& out) const {
        if (nodes.empty()) return false;
        const Vec3 inv = Vec3(1.0f / (std::fabs(r.dir.x) > 1e-12f ? r.dir.x : 1e-12f),
                              1.0f / (std::fabs(r.dir.y) > 1e-12f ? r.dir.y : 1e-12f),
                              1.0f / (std::fabs(r.dir.z) > 1e-12f ? r.dir.z : 1e-12f));
        int stack[96];
        int sp = 0;
        stack[sp++] = 0;
        bool any = false;
        float best = tmax;
        Hit bestHit;
        while (sp > 0) {
            const int ni = stack[--sp];
            const BVHNode& node = nodes[ni];
            if (!intersectAABB(node.box, r, best, inv.x, inv.y, inv.z)) continue;
            if (node.count > 0) {
                for (int i = node.start; i < node.start + node.count; ++i) {
                    Hit h;
                    if (hitTriangle(tris[order[i]], r, best, h)) {
                        best = h.t;
                        bestHit = h;
                        any = true;
                    }
                }
            } else {
                if (node.left >= 0) stack[sp++] = node.left;
                if (node.right >= 0) stack[sp++] = node.right;
            }
        }
        if (any) out = bestHit;
        return any;
    }

    bool occluded(const Ray& r, float tmax) const {
        if (nodes.empty()) return false;
        const Vec3 inv = Vec3(1.0f / (std::fabs(r.dir.x) > 1e-12f ? r.dir.x : 1e-12f),
                              1.0f / (std::fabs(r.dir.y) > 1e-12f ? r.dir.y : 1e-12f),
                              1.0f / (std::fabs(r.dir.z) > 1e-12f ? r.dir.z : 1e-12f));
        int stack[96];
        int sp = 0;
        stack[sp++] = 0;
        while (sp > 0) {
            const int ni = stack[--sp];
            const BVHNode& node = nodes[ni];
            if (!intersectAABB(node.box, r, tmax, inv.x, inv.y, inv.z)) continue;
            if (node.count > 0) {
                for (int i = node.start; i < node.start + node.count; ++i) {
                    Hit h;
                    if (hitTriangle(tris[order[i]], r, tmax, h)) return true;
                }
            } else {
                if (node.left >= 0) stack[sp++] = node.left;
                if (node.right >= 0) stack[sp++] = node.right;
            }
        }
        return false;
    }

private:
    static bool hitTriangle(const Triangle& t, const Ray& r, float tmax, Hit& out) {
        const Vec3 e1 = t.v1 - t.v0;
        const Vec3 e2 = t.v2 - t.v0;
        const Vec3 p = cross(r.dir, e2);
        const float det = dot(e1, p);
        if (std::fabs(det) < 1e-12f) return false;
        const float invDet = 1.0f / det;
        const Vec3 s = r.origin - t.v0;
        const float u = dot(s, p) * invDet;
        if (u < 0.0f || u > 1.0f) return false;
        const Vec3 q = cross(s, e1);
        const float v = dot(r.dir, q) * invDet;
        if (v < 0.0f || u + v > 1.0f) return false;
        const float tt = dot(e2, q) * invDet;
        if (tt < 1e-4f || tt > tmax) return false;
        out.t = tt;
        out.point = r.origin + r.dir * tt;
        out.normal = normalize(t.n0 * (1.0f - u - v) + t.n1 * u + t.n2 * v);
        out.material = t.material;
        out.hit = true;
        return true;
    }

    int buildNode(int lo, int hi) {
        const int idx = static_cast<int>(nodes.size());
        nodes.emplace_back();
        AABB box, centroidBox;
        for (int i = lo; i < hi; ++i) {
            const Triangle& t = tris[order[i]];
            AABB tb;
            tb.grow(t.v0); tb.grow(t.v1); tb.grow(t.v2);
            box.grow(tb);
            centroidBox.grow((t.v0 + t.v1 + t.v2) / 3.0f);
        }
        nodes[idx].box = box;
        const int count = hi - lo;
        if (count <= 2) {
            nodes[idx].start = lo;
            nodes[idx].count = count;
            return idx;
        }
        const Vec3 extent = centroidBox.mx - centroidBox.mn;
        int axis = 0;
        if (extent.y > extent.x && extent.y >= extent.z) axis = 1;
        else if (extent.z > extent.x && extent.z > extent.y) axis = 2;
        const int mid = (lo + hi) / 2;
        std::nth_element(order.begin() + lo, order.begin() + mid, order.begin() + hi,
                         [&](int a, int b) {
                             const Vec3 ca = (tris[a].v0 + tris[a].v1 + tris[a].v2) / 3.0f;
                             const Vec3 cb = (tris[b].v0 + tris[b].v1 + tris[b].v2) / 3.0f;
                             const float va = axis == 0 ? ca.x : (axis == 1 ? ca.y : ca.z);
                             const float vb = axis == 0 ? cb.x : (axis == 1 ? cb.y : cb.z);
                             return va < vb;
                         });
        const int left = buildNode(lo, mid);
        const int right = buildNode(mid, hi);
        nodes[idx].left = left;
        nodes[idx].right = right;
        return idx;
    }
};

// ---------------------------------------------------------------- camera
struct Camera {
    Vec3 origin{0.0f, 1.6f, 4.0f};
    Vec3 lookAt{0.0f, 1.0f, 0.0f};
    Vec3 up{0.0f, 1.0f, 0.0f};
    float fovDegrees = 55.0f;

    Vec3 forward, right, upv;
    float tanHalfFov = 0.0f;
    float aspect = 16.0f / 9.0f;

    void setup(int width, int height) {
        forward = normalize(lookAt - origin);
        right = normalize(cross(forward, up));
        upv = cross(right, forward);
        tanHalfFov = std::tan(fovDegrees * PI / 360.0f);
        aspect = static_cast<float>(width) / static_cast<float>(std::max(height, 1));
    }

    Ray pinhole(float sx, float sy) const {
        // sx, sy in [0,1], y=0 is top
        const float ndcX = sx * 2.0f - 1.0f;
        const float ndcY = 1.0f - sy * 2.0f;
        Vec3 dir = forward + right * (ndcX * aspect * tanHalfFov) + upv * (ndcY * tanHalfFov);
        return {origin, normalize(dir)};
    }
};

// ---------------------------------------------------------------- scene
class Scene {
public:
    Camera camera;
    BVH bvh;
    std::vector<Material> materials;
    Vec3 sunDir{0.0f, 1.0f, 0.0f};
    Vec3 sunColor{1.0f, 1.0f, 1.0f};
    float sunIntensity = 2.0f;
    Vec3 skyTop{0.52f, 0.66f, 0.86f};
    Vec3 skyHorizon{0.52f, 0.66f, 0.86f};
    bool skyGradient = false;
    float exposure = 1.0f;

    struct PointLight {
        Vec3 position;
        Vec3 color{1.0f, 1.0f, 1.0f};
        float intensity = 1.0f;
    };
    std::vector<PointLight> lights;
    int samplesPerPixel = 64;
    int maxBounces = 6;
    int width = 960;
    int height = 540;

    bool load(const std::string& path) {
        std::ifstream in(path);
        if (!in) {
            std::cerr << "Cannot open scene: " << path << "\n";
            return false;
        }
        std::string line;
        while (std::getline(in, line)) {
            const size_t hash = line.find('#');
            if (hash != std::string::npos) line.erase(hash);
            std::istringstream iss(line);
            std::string cmd;
            if (!(iss >> cmd)) continue;
            if (cmd == "camera") {
                iss >> camera.origin.x >> camera.origin.y >> camera.origin.z
                    >> camera.lookAt.x >> camera.lookAt.y >> camera.lookAt.z >> camera.fovDegrees;
            } else if (cmd == "sun") {
                Vec3 dir;
                iss >> dir.x >> dir.y >> dir.z >> sunColor.x >> sunColor.y >> sunColor.z >> sunIntensity;
                sunDir = normalize(dir);
            } else if (cmd == "sky") {
                iss >> skyTop.x >> skyTop.y >> skyTop.z;
                skyHorizon = skyTop;
                skyGradient = false;
            } else if (cmd == "skyTop") {
                iss >> skyTop.x >> skyTop.y >> skyTop.z;
                skyGradient = true;
            } else if (cmd == "skyHorizon") {
                iss >> skyHorizon.x >> skyHorizon.y >> skyHorizon.z;
                skyGradient = true;
            } else if (cmd == "point") {
                PointLight l;
                iss >> l.position.x >> l.position.y >> l.position.z
                    >> l.color.x >> l.color.y >> l.color.z >> l.intensity;
                lights.push_back(l);
            } else if (cmd == "tri") {
                Vec3 a, b, c, na, nb, nc;
                int mat;
                iss >> a.x >> a.y >> a.z >> b.x >> b.y >> b.z >> c.x >> c.y >> c.z
                    >> na.x >> na.y >> na.z >> nb.x >> nb.y >> nb.z >> nc.x >> nc.y >> nc.z
                    >> mat;
                addTriangle(a, b, c, na, nb, nc, mat);
            } else if (cmd == "exposure") {
                iss >> exposure;
            } else if (cmd == "samples") {
                iss >> samplesPerPixel;
            } else if (cmd == "bounces") {
                iss >> maxBounces;
            } else if (cmd == "width") {
                iss >> width;
            } else if (cmd == "height") {
                iss >> height;
            } else if (cmd == "material") {
                Material m;
                iss >> m.albedo.x >> m.albedo.y >> m.albedo.z
                    >> m.roughness >> m.metallic
                    >> m.emission.x >> m.emission.y >> m.emission.z;
                materials.push_back(m);
            } else if (cmd == "sphere") {
                Vec3 c; float radius; int mat;
                int segments = 32;
                iss >> c.x >> c.y >> c.z >> radius >> mat;
                if (iss >> segments) {}
                addSphere(c, radius, mat, std::max(segments, 8));
            } else if (cmd == "box") {
                Vec3 mn, mx; int mat;
                iss >> mn.x >> mn.y >> mn.z >> mx.x >> mx.y >> mx.z >> mat;
                addBox(mn, mx, mat);
            } else if (cmd == "quad") {
                Vec3 a, b, c, d; int mat;
                iss >> a.x >> a.y >> a.z >> b.x >> b.y >> b.z >> c.x >> c.y >> c.z
                    >> d.x >> d.y >> d.z >> mat;
                addQuad(a, b, c, d, mat);
            } else if (cmd == "obj") {
                std::string objPath; int mat;
                iss >> objPath >> mat;
                addObj(objPath, mat);
            } else {
                std::cerr << "Unknown scene command: " << cmd << "\n";
            }
        }
        bvh.build();
        return true;
    }

    Vec3 Environment(const Vec3& dir) const {
        if (!skyGradient) return skyHorizon;
        float t = std::clamp(dir.y, 0.0f, 1.0f);
        t = t * t * (3.0f - 2.0f * t);
        return lerp(skyHorizon, skyTop, t);
    }

    Vec3 trace(const Ray& firstRay, RNG& rng) const {
        Ray ray = firstRay;
        Vec3 radiance(0.0f);
        Vec3 throughput(1.0f);
        const Vec3 invDir = Vec3(1.0f / (std::fabs(ray.dir.x) > 1e-12f ? ray.dir.x : 1e-12f),
                                 1.0f / (std::fabs(ray.dir.y) > 1e-12f ? ray.dir.y : 1e-12f),
                                 1.0f / (std::fabs(ray.dir.z) > 1e-12f ? ray.dir.z : 1e-12f));
        (void)invDir;
        for (int bounce = 0; bounce < maxBounces; ++bounce) {
            Hit hit;
            if (!bvh.intersect(ray, 1e30f, hit)) {
                radiance += throughput * Environment(ray.dir);
                break;
            }
            const Material& mat = materials[static_cast<size_t>(std::clamp(hit.material, 0, static_cast<int>(materials.size()) - 1))];
            radiance += throughput * mat.emission;

            Vec3 N = hit.normal;
            if (dot(N, ray.dir) > 0.0f) N = -N;
            const Vec3 P = hit.point + N * 1e-3f;
            const Vec3 V = -ray.dir;

            // Next event estimation: directional sun.
            if (sunIntensity > 0.0f) {
                const float ndl = dot(N, sunDir);
                if (ndl > 0.0f) {
                    const Ray shadowRay{P, sunDir};
                    if (!bvh.occluded(shadowRay, 1e30f)) {
                        const Vec3 fDiff = mat.albedo * ((1.0f - mat.metallic) / PI);
                        radiance += throughput * fDiff * (ndl * sunIntensity) * sunColor;
                    }
                }
            }

            // Next event estimation: explicit point lights (inverse-square falloff).
            for (const PointLight& l : lights) {
                const Vec3 toLight = l.position - P;
                const float dist2 = dot(toLight, toLight);
                const float dist = std::sqrt(std::max(dist2, 1e-8f));
                const Vec3 L = toLight / dist;
                const float ndl = dot(N, L);
                if (ndl <= 0.0f) continue;
                const Ray shadowRay{P, L};
                if (bvh.occluded(shadowRay, dist - 1e-3f)) continue;
                const Vec3 fDiff = mat.albedo * ((1.0f - mat.metallic) / PI);
                const float falloff = l.intensity / std::max(dist2, 0.25f);
                radiance += throughput * fDiff * (ndl * falloff) * l.color;
            }

            // BSDF sampling: mixture of cosine diffuse + GGX specular.
            const Vec3 f0 = lerp(Vec3(0.04f), mat.albedo, mat.metallic);
            const Vec3 diffuseAlbedo = mat.albedo * (1.0f - mat.metallic);
            const float alpha = std::max(mat.roughness * mat.roughness, 0.001f);
            const float pSpec = std::clamp(0.04f + 0.96f * mat.metallic, 0.04f, 0.99f);
            const bool sampleSpecular = (rng.nextFloat() < pSpec);

            Vec3 T, B;
            {
                const Vec3 helper = std::fabs(N.x) > 0.9f ? Vec3(0.0f, 1.0f, 0.0f) : Vec3(1.0f, 0.0f, 0.0f);
                T = normalize(cross(helper, N));
                B = cross(N, T);
            }

            Vec3 L;
            float pdfSpec = 0.0f;
            Vec3 H(0.0f);
            if (sampleSpecular) {
                const float u1 = rng.nextFloat();
                const float u2 = rng.nextFloat();
                const float phi = 2.0f * PI * u1;
                const float cosTheta = std::sqrt((1.0f - u2) / (1.0f + (alpha * alpha - 1.0f) * u2));
                const float sinTheta = std::sqrt(std::max(0.0f, 1.0f - cosTheta * cosTheta));
                H = T * (sinTheta * std::cos(phi)) + B * (sinTheta * std::sin(phi)) + N * cosTheta;
                L = normalize(H * (2.0f * dot(V, H)) - V);
                const float NoH = std::max(dot(N, H), 1e-4f);
                const float VoH = std::max(dot(V, H), 1e-4f);
                const float denom = NoH * NoH * (alpha * alpha - 1.0f) + 1.0f;
                const float D = (alpha * alpha) / (PI * denom * denom);
                pdfSpec = D * NoH / (4.0f * VoH);
            } else {
                const float u1 = rng.nextFloat();
                const float u2 = rng.nextFloat();
                const float r = std::sqrt(u1);
                const float phi = 2.0f * PI * u2;
                const float x = r * std::cos(phi);
                const float y = r * std::sin(phi);
                const float z = std::sqrt(std::max(0.0f, 1.0f - u1));
                L = normalize(T * x + B * y + N * z);
            }

            const float NoL = dot(N, L);
            if (NoL <= 0.0f) break;

            const float NoV = std::max(dot(N, V), 1e-4f);
            const float NoH = std::max(dot(N, H), 0.0f);
            const float VoH = std::max(dot(V, H), 0.0f);

            const Vec3 fDiff = diffuseAlbedo * (1.0f / PI);
            const float fresnel = std::pow(1.0f - VoH, 5.0f);
            const Vec3 F = f0 + (Vec3(1.0f) - f0) * fresnel;
            const float D = (NoH > 0.0f)
                ? (alpha * alpha) / (PI * std::pow(NoH * NoH * (alpha * alpha - 1.0f) + 1.0f, 2.0f))
                : 0.0f;
            const float g1v = 2.0f * NoV / (NoV + std::sqrt(alpha * alpha + (1.0f - alpha * alpha) * NoV * NoV));
            const float g1l = 2.0f * NoL / (NoL + std::sqrt(alpha * alpha + (1.0f - alpha * alpha) * NoL * NoL));
            const Vec3 fSpec = F * (D * g1v * g1l / (4.0f * NoV * NoL));
            const Vec3 f = fDiff + fSpec;

            const float pdfDiff = NoL / PI;
            const float pdf = pSpec * pdfSpec + (1.0f - pSpec) * pdfDiff;
            if (pdf <= 1e-6f) break;

            throughput = throughput * f * (NoL / pdf);
            if (throughput.x > 10.0f || throughput.y > 10.0f || throughput.z > 10.0f) {
                throughput = throughput * 0.1f; // tame fireflies
            }
            ray = {P, normalize(L)};

            // Russian roulette after a few bounces.
            if (bounce >= 3) {
                const float p = std::clamp(std::max({throughput.x, throughput.y, throughput.z}), 0.05f, 1.0f);
                if (rng.nextFloat() > p) break;
                throughput = throughput / p;
            }
        }
        return radiance;
    }

    void render(const std::string& outPath) {
        camera.setup(width, height);
        std::vector<Vec3> image(static_cast<size_t>(width) * static_cast<size_t>(height));
        std::atomic<int> nextRow{0};
        const unsigned threads = std::max(1u, std::thread::hardware_concurrency());
        const auto start = std::chrono::steady_clock::now();

        auto worker = [&]() {
            for (;;) {
                const int y = nextRow.fetch_add(1);
                if (y >= height) break;
                for (int x = 0; x < width; ++x) {
                    Vec3 sum(0.0f);
                    for (int s = 0; s < samplesPerPixel; ++s) {
                        RNG rng(Hash32(static_cast<uint32_t>(x) * 73856093u ^
                                       static_cast<uint32_t>(y) * 19349663u ^
                                       static_cast<uint32_t>(s) * 83492791u ^ 0xA5A5A5A5u));
                        const float sx = (static_cast<float>(x) + rng.nextFloat()) / static_cast<float>(width);
                        const float sy = (static_cast<float>(y) + rng.nextFloat()) / static_cast<float>(height);
                        const Ray ray = camera.pinhole(sx, sy);
                        sum += trace(ray, rng);
                    }
                    image[static_cast<size_t>(y) * width + x] = sum / static_cast<float>(samplesPerPixel);
                }
            }
        };

        std::vector<std::thread> pool;
        pool.reserve(threads);
        for (unsigned i = 0; i < threads; ++i) pool.emplace_back(worker);
        for (auto& t : pool) t.join();

        const auto end = std::chrono::steady_clock::now();
        const double seconds = std::chrono::duration<double>(end - start).count();
        std::printf("Rendered %dx%d, %d spp, %d bounces in %.2f s (%u threads)\n",
                    width, height, samplesPerPixel, maxBounces, seconds, threads);

        std::vector<uint8_t> rgba(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
        for (size_t i = 0; i < image.size(); ++i) {
            Vec3 c = image[i] * exposure;
            // ACES filmic approximation
            auto aces = [](float v) {
                const float a = 2.51f, b = 0.03f, cc = 2.43f, d = 0.59f, e = 0.14f;
                return std::clamp((v * (a * v + b)) / (v * (cc * v + d) + e), 0.0f, 1.0f);
            };
            auto toSrgb = [&](float value) {
                value = aces(value);
                return value <= 0.0031308f ? 12.92f * value : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f;
            };
            rgba[i * 4 + 0] = static_cast<uint8_t>(std::clamp(toSrgb(c.x), 0.0f, 1.0f) * 255.0f + 0.5f);
            rgba[i * 4 + 1] = static_cast<uint8_t>(std::clamp(toSrgb(c.y), 0.0f, 1.0f) * 255.0f + 0.5f);
            rgba[i * 4 + 2] = static_cast<uint8_t>(std::clamp(toSrgb(c.z), 0.0f, 1.0f) * 255.0f + 0.5f);
            rgba[i * 4 + 3] = 255;
        }
        if (!Hela::SaveRGBA_PNG(outPath, rgba.data(), width, height, false)) {
            std::cerr << "Failed to write PNG: " << outPath << "\n";
        } else {
            std::cout << "Wrote " << outPath << "\n";
        }
    }

private:
    void addTriangle(const Vec3& a, const Vec3& b, const Vec3& c,
                     const Vec3& na, const Vec3& nb, const Vec3& nc, int mat) {
        Triangle t;
        t.v0 = a; t.v1 = b; t.v2 = c;
        t.n0 = normalize(na); t.n1 = normalize(nb); t.n2 = normalize(nc);
        t.material = mat;
        bvh.tris.push_back(t);
    }

    void addQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, int mat) {
        const Vec3 n = normalize(cross(b - a, c - a));
        addTriangle(a, b, c, n, n, n, mat);
        addTriangle(a, c, d, n, n, n, mat);
    }

    void addBox(const Vec3& mn, const Vec3& mx, int mat) {
        const Vec3 c000(mn.x, mn.y, mn.z), c001(mn.x, mn.y, mx.z);
        const Vec3 c010(mn.x, mx.y, mn.z), c011(mn.x, mx.y, mx.z);
        const Vec3 c100(mx.x, mn.y, mn.z), c101(mx.x, mn.y, mx.z);
        const Vec3 c110(mx.x, mx.y, mn.z), c111(mx.x, mx.y, mx.z);
        addQuad(c000, c001, c011, c010, mat); // -X
        addQuad(c100, c110, c111, c101, mat); // +X
        addQuad(c000, c100, c101, c001, mat); // -Y
        addQuad(c010, c011, c111, c110, mat); // +Y
        addQuad(c000, c010, c110, c100, mat); // -Z
        addQuad(c001, c101, c111, c011, mat); // +Z
    }

    void addSphere(const Vec3& center, float radius, int mat, int segments) {
        const int rings = std::max(segments / 2, 4);
        std::vector<std::vector<Vec3>> positions(rings + 1, std::vector<Vec3>(segments + 1));
        std::vector<std::vector<Vec3>> normals(rings + 1, std::vector<Vec3>(segments + 1));
        for (int i = 0; i <= rings; ++i) {
            const float theta = PI * static_cast<float>(i) / static_cast<float>(rings);
            const float st = std::sin(theta), ct = std::cos(theta);
            for (int j = 0; j <= segments; ++j) {
                const float phi = 2.0f * PI * static_cast<float>(j) / static_cast<float>(segments);
                const Vec3 n(st * std::cos(phi), ct, st * std::sin(phi));
                normals[i][j] = n;
                positions[i][j] = center + n * radius;
            }
        }
        for (int i = 0; i < rings; ++i) {
            for (int j = 0; j < segments; ++j) {
                const Vec3 p00 = positions[i][j], p01 = positions[i][j + 1];
                const Vec3 p10 = positions[i + 1][j], p11 = positions[i + 1][j + 1];
                const Vec3 n00 = normals[i][j], n01 = normals[i][j + 1];
                const Vec3 n10 = normals[i + 1][j], n11 = normals[i + 1][j + 1];
                addTriangle(p00, p10, p11, n00, n10, n11, mat);
                addTriangle(p00, p11, p01, n00, n11, n01, mat);
            }
        }
    }

    void addObj(const std::string& objPath, int mat) {
        std::ifstream in(objPath);
        if (!in) {
            std::cerr << "Cannot open OBJ: " << objPath << "\n";
            return;
        }
        std::vector<Vec3> positions;
        std::vector<Vec3> normals;
        std::string line;
        while (std::getline(in, line)) {
            if (line.rfind("v ", 0) == 0) {
                std::istringstream iss(line.substr(2));
                Vec3 p;
                if (iss >> p.x >> p.y >> p.z) positions.push_back(p);
            } else if (line.rfind("vn ", 0) == 0) {
                std::istringstream iss(line.substr(3));
                Vec3 n;
                if (iss >> n.x >> n.y >> n.z) normals.push_back(n);
            } else if (line.rfind("f ", 0) == 0) {
                std::istringstream iss(line.substr(2));
                std::vector<int> vi, ni;
                std::string token;
                while (iss >> token) {
                    const size_t s1 = token.find('/');
                    const std::string p = s1 == std::string::npos ? token : token.substr(0, s1);
                    int idx = std::stoi(p);
                    idx = idx < 0 ? static_cast<int>(positions.size()) + idx : idx - 1;
                    vi.push_back(idx);
                    const size_t s2 = token.find('/', s1 == std::string::npos ? token.size() : s1 + 1);
                    if (s1 != std::string::npos && s2 != std::string::npos && s2 + 1 < token.size()) {
                        int nidx = std::stoi(token.substr(s2 + 1));
                        nidx = nidx < 0 ? static_cast<int>(normals.size()) + nidx : nidx - 1;
                        ni.push_back(nidx);
                    } else {
                        ni.push_back(-1);
                    }
                }
                if (vi.size() < 3) continue;
                for (size_t k = 1; k + 1 < vi.size(); ++k) {
                    const Vec3 a = positions[vi[0]], b = positions[vi[k]], c = positions[vi[k + 1]];
                    const Vec3 flat = normalize(cross(b - a, c - a));
                    const Vec3 na = (ni[0] >= 0) ? normals[ni[0]] : flat;
                    const Vec3 nb = (ni[k] >= 0) ? normals[ni[k]] : flat;
                    const Vec3 nc = (ni[k + 1] >= 0) ? normals[ni[k + 1]] : flat;
                    addTriangle(a, b, c, na, nb, nc, mat);
                }
            }
        }
    }
};

} // namespace pt

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cout << "HELA Path Tracer (CPU, offline)\n"
                     "Usage: HelaPathTracer.exe <scene.ptscene> [--out out.png] [--samples N] "
                     "[--width W] [--height H] [--bounces N]\n";
        return 0;
    }
    const std::string scenePath = argv[1];
    std::string outPath = "pathtrace.png";

    pt::Scene scene;
    if (!scene.load(scenePath)) return 1;

    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--out" && i + 1 < argc) outPath = argv[++i];
        else if (arg == "--samples" && i + 1 < argc) scene.samplesPerPixel = std::atoi(argv[++i]);
        else if (arg == "--width" && i + 1 < argc) scene.width = std::atoi(argv[++i]);
        else if (arg == "--height" && i + 1 < argc) scene.height = std::atoi(argv[++i]);
        else if (arg == "--bounces" && i + 1 < argc) scene.maxBounces = std::atoi(argv[++i]);
    }

    if (scene.materials.empty()) {
        std::cerr << "Scene has no materials.\n";
        return 1;
    }
    if (scene.bvh.tris.empty()) {
        std::cerr << "Scene has no geometry.\n";
        return 1;
    }
    scene.render(outPath);
    return 0;
}
