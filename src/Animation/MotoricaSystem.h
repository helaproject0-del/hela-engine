#pragma once
// =============================================================================
// HELA ENGINE - MOTORICA MOTION MATCHING & UE5 MANNY RETARGETING SYSTEM
// =============================================================================
// Direct integration of Ember Engine's MotionPack (.emp), SkinnedModel (.emm),
// MotionDatabase, MotionMatcher, Spring-Damper Inertializer, and MannyRetarget
// for the Motorica Motion Matching Dataset v1 + Unreal Engine 5 Manny.
// =============================================================================

#include "../Math/HelaMath.h"
#include "../Vendor/ufbx.h"
#include <cstdio>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include <memory>
#include <limits>
#include <algorithm>
#include <unordered_map>
#include <filesystem>

namespace Hela::Motorica {

constexpr float M_PI_F = 3.14159265358979323846f;
inline float Radians(float d) { return d * M_PI_F / 180.0f; }
inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float Clamp(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    Vec3() = default;
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    float length() const { return std::sqrt(x * x + y * y + z * z); }
    float lengthSq() const { return x * x + y * y + z * z; }
    Vec3 normalized() const { float l = length(); return l > 1e-8f ? *this / l : Vec3{}; }
};

inline float Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 Cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Vec3 Lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }

struct Quat {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
    static Quat fromAxisAngle(const Vec3& axis, float rad) {
        Vec3 a = axis.normalized();
        float s = std::sin(rad * 0.5f);
        return {a.x * s, a.y * s, a.z * s, std::cos(rad * 0.5f)};
    }
    Quat operator*(const Quat& o) const {
        return {w * o.x + x * o.w + y * o.z - z * o.y,
                w * o.y - x * o.z + y * o.w + z * o.x,
                w * o.z + x * o.y - y * o.x + z * o.w,
                w * o.w - x * o.x - y * o.y - z * o.z};
    }
    Quat normalized() const {
        float l = std::sqrt(x * x + y * y + z * z + w * w);
        return l > 1e-8f ? Quat{x / l, y / l, z / l, w / l} : Quat{};
    }
    Vec3 rotate(const Vec3& v) const {
        Vec3 q{x, y, z};
        Vec3 t = Cross(q, v) * 2.0f;
        return v + t * w + Cross(q, t);
    }
};

inline Quat Slerp(Quat a, Quat b, float t) {
    float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (d < 0.0f) { b = {-b.x, -b.y, -b.z, -b.w}; d = -d; }
    if (d > 0.9995f) {
        return Quat{Lerp(a.x, b.x, t), Lerp(a.y, b.y, t), Lerp(a.z, b.z, t), Lerp(a.w, b.w, t)}.normalized();
    }
    float th = std::acos(d), s = std::sin(th);
    float wa = std::sin((1.0f - t) * th) / s, wb = std::sin(t * th) / s;
    return Quat{a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb}.normalized();
}

struct Mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float& at(int r, int c) { return m[c * 4 + r]; }
    float at(int r, int c) const { return m[c * 4 + r]; }
    Mat4 operator*(const Mat4& o) const {
        Mat4 r;
        for (int i = 0; i < 16; i++) r.m[i] = 0.0f;
        for (int c = 0; c < 4; c++)
            for (int k = 0; k < 4; k++)
                for (int rr = 0; rr < 4; rr++)
                    r.at(rr, c) += at(rr, k) * o.at(k, c);
        return r;
    }
    static Mat4 translate(const Vec3& t) {
        Mat4 r; r.at(0, 3) = t.x; r.at(1, 3) = t.y; r.at(2, 3) = t.z; return r;
    }
    static Mat4 scale(const Vec3& s) {
        Mat4 r; r.at(0, 0) = s.x; r.at(1, 1) = s.y; r.at(2, 2) = s.z; return r;
    }
    static Mat4 rotate(const Quat& q) {
        Mat4 r;
        float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
        float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z, wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
        r.at(0, 0) = 1 - 2 * (yy + zz); r.at(0, 1) = 2 * (xy - wz);     r.at(0, 2) = 2 * (xz + wy);
        r.at(1, 0) = 2 * (xy + wz);     r.at(1, 1) = 1 - 2 * (xx + zz); r.at(1, 2) = 2 * (yz - wx);
        r.at(2, 0) = 2 * (xz - wy);     r.at(2, 1) = 2 * (yz + wx);     r.at(2, 2) = 1 - 2 * (xx + yy);
        return r;
    }
    static Mat4 trs(const Vec3& t, const Quat& q, const Vec3& s) {
        return translate(t) * rotate(q) * scale(s);
    }
    Hela::Mat4 toHela() const {
        Hela::Mat4 out;
        std::memcpy(out.m, m, 16 * sizeof(float));
        return out;
    }
};

// ---------- Skeleton, Clips & Pose ----------
struct Joint { std::string name; int parent = -1; Mat4 inverseBind; Vec3 t; Quat r; Vec3 s{1, 1, 1}; };
struct Skeleton { std::vector<Joint> joints; };
struct Pose { std::vector<Vec3> t; std::vector<Quat> r; std::vector<Vec3> s; };

template <typename T> struct Track { std::vector<float> times; std::vector<T> values; };
struct JointChannel { Track<Vec3> pos; Track<Quat> rot; Track<Vec3> scl; };

struct AnimClip {
    std::string name;
    float duration = 1.0f;
    bool loop = true;
    std::vector<JointChannel> channels;

    static size_t findKey(const std::vector<float>& t, float x) {
        if (t.size() < 2) return 0;
        size_t i = static_cast<size_t>(std::upper_bound(t.begin(), t.end(), x) - t.begin());
        return i == 0 ? 0 : i - 1;
    }
    void sample(float time, Pose& out) const {
        for (size_t j = 0; j < channels.size() && j < out.t.size(); j++) {
            const auto& c = channels[j];
            if (!c.pos.times.empty()) out.t[j] = sampleVec(c.pos, time);
            if (!c.rot.times.empty()) out.r[j] = sampleQuat(c.rot, time);
            if (!c.scl.times.empty()) out.s[j] = sampleVec(c.scl, time);
        }
    }
private:
    static Vec3 sampleVec(const Track<Vec3>& tr, float x) {
        size_t i = findKey(tr.times, x);
        if (i + 1 >= tr.times.size()) return tr.values.back();
        float u = (x - tr.times[i]) / (tr.times[i + 1] - tr.times[i]);
        return Lerp(tr.values[i], tr.values[i + 1], u);
    }
    static Quat sampleQuat(const Track<Quat>& tr, float x) {
        size_t i = findKey(tr.times, x);
        if (i + 1 >= tr.times.size()) return tr.values.back();
        float u = (x - tr.times[i]) / (tr.times[i + 1] - tr.times[i]);
        return Slerp(tr.values[i], tr.values[i + 1], u);
    }
};

inline Pose bindPose(const Skeleton& sk) {
    Pose p;
    p.t.reserve(sk.joints.size());
    p.r.reserve(sk.joints.size());
    p.s.reserve(sk.joints.size());
    for (const auto& j : sk.joints) {
        p.t.push_back(j.t);
        p.r.push_back(j.r);
        p.s.push_back(j.s);
    }
    return p;
}

inline Pose blend(const Pose& a, const Pose& b, float w) {
    Pose o = a;
    for (size_t i = 0; i < a.t.size(); i++) {
        o.t[i] = Lerp(a.t[i], b.t[i], w);
        o.r[i] = Slerp(a.r[i], b.r[i], w);
        o.s[i] = Lerp(a.s[i], b.s[i], w);
    }
    return o;
}

inline std::vector<Mat4> computeSkinMatrices(const Skeleton& sk, const Pose& p, std::vector<Mat4>* globalsOut = nullptr) {
    size_t n = sk.joints.size();
    std::vector<Mat4> global(n), skin(n);
    for (size_t i = 0; i < n; i++) {
        Mat4 local = Mat4::trs(p.t[i], p.r[i], p.s[i]);
        global[i] = sk.joints[i].parent >= 0 ? global[sk.joints[i].parent] * local : local;
        skin[i] = global[i] * sk.joints[i].inverseBind;
    }
    if (globalsOut) *globalsOut = global;
    return skin;
}

// ---------- MotionPack (.emp loader) ----------
struct MotionPack {
    Skeleton skeleton;
    std::vector<std::unique_ptr<AnimClip>> owned;
    std::vector<const AnimClip*> ptrs;

    int joint(const char* name) const {
        for (size_t i = 0; i < skeleton.joints.size(); i++)
            if (skeleton.joints[i].name == name) return static_cast<int>(i);
        return -1;
    }
    int clip(const std::string& name) const {
        for (size_t i = 0; i < owned.size(); i++)
            if (owned[i]->name == name) return static_cast<int>(i);
        return -1;
    }

    bool load(const char* path) {
        FILE* f = std::fopen(path, "rb");
        if (!f) return false;
        auto rd = [&](void* p, size_t n) { return std::fread(p, 1, n, f) == n; };
        char magic[4];
        uint32_t nj = 0, nc = 0;
        bool ok = rd(magic, 4) && std::string(magic, 4) == "EMP1" && rd(&nj, 4) && nj > 1 && nj < 512;
        if (!ok) { std::fclose(f); return false; }
        skeleton.joints.resize(nj);
        for (auto& j : skeleton.joints) {
            uint8_t len = 0;
            rd(&len, 1);
            std::string nm(len, '\0');
            rd(&nm[0], len);
            int32_t par = -1;
            float p[3], q[4];
            rd(&par, 4);
            rd(p, 12);
            rd(q, 16);
            j.name = nm;
            j.parent = par;
            j.t = {p[0], p[1], p[2]};
            j.r = Quat{q[0], q[1], q[2], q[3]}.normalized();
            j.s = {1, 1, 1};
        }
        rd(&nc, 4);
        owned.clear();
        ptrs.clear();
        std::vector<float> buf;
        for (uint32_t c = 0; c < nc; c++) {
            uint8_t nl = 0;
            if (!rd(&nl, 1)) break;
            std::string name(nl, '\0');
            rd(&name[0], nl);
            uint8_t loop = 0;
            float fps = 30.0f;
            uint32_t n = 0;
            rd(&loop, 1);
            rd(&fps, 4);
            rd(&n, 4);
            size_t perFrame = 4 * static_cast<size_t>(nj) + 6;
            buf.resize(perFrame * n);
            if (!rd(buf.data(), buf.size() * 4)) { std::fclose(f); return false; }
            auto clipPtr = std::make_unique<AnimClip>();
            clipPtr->name = name;
            clipPtr->loop = (loop != 0);
            clipPtr->duration = (n > 1) ? ((n - 1) / fps) : (1.0f / fps);
            clipPtr->channels.resize(nj);
            for (uint32_t j = 0; j < nj; j++) {
                auto& ch = clipPtr->channels[j];
                ch.rot.times.reserve(n);
                ch.rot.values.reserve(n);
                if (j <= 1) {
                    ch.pos.times.reserve(n);
                    ch.pos.values.reserve(n);
                }
            }
            for (uint32_t fr = 0; fr < n; fr++) {
                const float* p = &buf[perFrame * fr];
                float t = fr / fps;
                for (uint32_t j = 0; j < nj; j++) {
                    auto& ch = clipPtr->channels[j];
                    if (j <= 1) {
                        ch.pos.times.push_back(t);
                        ch.pos.values.push_back({p[0], p[1], p[2]});
                        p += 3;
                    }
                    ch.rot.times.push_back(t);
                    ch.rot.values.push_back(Quat{p[0], p[1], p[2], p[3]}.normalized());
                    p += 4;
                }
            }
            ptrs.push_back(clipPtr.get());
            owned.push_back(std::move(clipPtr));
        }
        std::fclose(f);
        return !owned.empty();
    }
};

// ---------- Motion Matching Math Helpers ----------
inline float wrapAngle(float a) {
    while (a > M_PI_F) a -= 2.0f * M_PI_F;
    while (a < -M_PI_F) a += 2.0f * M_PI_F;
    return a;
}
inline Vec3 yawForward(float yaw) { return {-std::sin(yaw), 0.0f, -std::cos(yaw)}; }
inline Vec3 rotateY(const Vec3& v, float a) {
    float c = std::cos(a), s = std::sin(a);
    return {c * v.x + s * v.z, v.y, -s * v.x + c * v.z};
}
inline float quatYaw(const Quat& q) {
    Vec3 f = q.rotate({0.0f, 0.0f, -1.0f});
    return std::atan2(-f.x, -f.z);
}
inline Quat quatConj(const Quat& q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Vec3 quatToRotVec(Quat q) {
    if (q.w < 0.0f) q = {-q.x, -q.y, -q.z, -q.w};
    float s = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
    if (s < 1e-6f) return {q.x * 2.0f, q.y * 2.0f, q.z * 2.0f};
    float ang = 2.0f * std::atan2(s, q.w);
    return Vec3{q.x, q.y, q.z} * (ang / s);
}
inline Quat quatFromRotVec(const Vec3& v) {
    float ang = v.length();
    if (ang < 1e-6f) return Quat{v.x * 0.5f, v.y * 0.5f, v.z * 0.5f, 1.0f}.normalized();
    return Quat::fromAxisAngle(v / ang, ang);
}
inline Vec3 jointPos(const Mat4& g) { return {g.at(0, 3), g.at(1, 3), g.at(2, 3)}; }

// ---------- Motion Matching Configuration & Database ----------
struct MMConfig {
    int rootJoint = 0, hipJoint = 1, leftFoot = 2, rightFoot = 3;
    float sampleRate = 30.0f;
    std::vector<float> trajTimes{0.2f, 0.4f, 0.6f};
    float wFootPos = 0.75f, wFootVel = 0.5f, wHipVel = 0.5f, wTrajPos = 1.5f, wTrajDir = 1.0f;
    float searchInterval = 0.10f;
    float transitionMargin = 0.18f;
    float ignoreRangeSec = 0.30f;
    float inertHalflife = 0.18f;
    int blockSize = 16;
    // Intent gating: keeps motion matching inside the gait the player asked for
    // (idle / walk / run / sprint) instead of allowing slow strafe or start-stop
    // shuffle clips to win the pose cost and pin the capsule at walking pace.
    float idleSpeedThreshold = 0.22f;
    float walkRunSplit = 2.35f;
    float runSprintSplit = 4.85f;
};

struct DBFrame { int clip; float time; };

class MotionDatabase {
public:
    MMConfig cfg;
    std::vector<const AnimClip*> clips;
    std::vector<DBFrame> frames;
    std::vector<int> clipFirstFrame;
    std::vector<int> clipFrameCount;
    std::vector<int> clipGait;          // 0 idle, 1 walk, 2 run, 3 sprint, 4 transition, 5 other
    std::vector<unsigned char> clipIsTurn; // idle turn-in-place clip (only wanted when yaw is off)
    std::vector<float> clipAvgSpeed;    // average root speed of the clip (m/s)
    std::vector<float> clipForwardness; // how much the clip travels "forward" in its own yaw frame
    std::vector<float> clipStraightness; // net displacement / travelled path
    std::vector<Vec3> frameVel;         // per-frame local root velocity (m/s, XZ only)
    std::vector<float> frameSpeed;      // per-frame local root speed (m/s)
    std::vector<float> features;
    std::vector<float> mean, scale;
    std::vector<float> weights;
    std::vector<std::vector<Vec3>> velP, velR;
    int dim = 0;

    int featureDim() const { return 15 + 4 * static_cast<int>(cfg.trajTimes.size()); }

    void build(const Skeleton& sk, const std::vector<const AnimClip*>& inClips, const MMConfig& c) {
        cfg = c;
        clips = inClips;
        frames.clear();
        clipFirstFrame.assign(clips.size(), -1);
        clipFrameCount.assign(clips.size(), 0);
        clipGait.assign(clips.size(), 5);
        clipIsTurn.assign(clips.size(), 0);
        clipAvgSpeed.assign(clips.size(), 0.0f);
        clipForwardness.assign(clips.size(), 0.0f);
        clipStraightness.assign(clips.size(), 0.0f);
        frameVel.clear();
        frameSpeed.clear();
        features.clear();
        velP.clear();
        velR.clear();
        dim = featureDim();
        size_t nj = sk.joints.size();
        std::vector<float> raw;
        float dt = 1.0f / cfg.sampleRate;

        for (int ci = 0; ci < static_cast<int>(clips.size()); ci++) {
            const AnimClip& clip = *clips[ci];
            int n = std::max(2, static_cast<int>(std::floor(clip.duration * cfg.sampleRate)));
            std::vector<Pose> poses(n);
            std::vector<std::vector<Mat4>> globals(n);
            std::vector<Vec3> rootP(n);
            std::vector<float> rootYaw(n);
            for (int f = 0; f < n; f++) {
                poses[f] = bindPose(sk);
                clip.sample(f * dt, poses[f]);
                computeSkinMatrices(sk, poses[f], &globals[f]);
                rootP[f] = poses[f].t[cfg.rootJoint];
                rootYaw[f] = quatYaw(poses[f].r[cfg.rootJoint]);
            }
            auto idx = [&](int f) { return clip.loop ? ((f % n) + n) % n : std::min(std::max(f, 0), n - 1); };
            float maxT = cfg.trajTimes.empty() ? 0.0f : cfg.trajTimes.back();
            int lastValid = clip.loop ? n - 1 : std::max(0, n - 1 - static_cast<int>(std::ceil(maxT * cfg.sampleRate)));

            // ---- Gait classification + root-motion statistics ----------------
            // Used to keep motion matching inside the gait the player asked for.
            {
                std::string lower = clip.name;
                std::transform(lower.begin(), lower.end(), lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                auto has = [&lower](const char* k) { return lower.find(k) != std::string::npos; };
                int gait = 5;
                if (has("idle")) gait = 0;
                else if (has("strafe") || has("circle") || has("breakout") || has("square") ||
                         has("shuffle") || has("startstop") || has("turn")) gait = 5;
                else if (lower.rfind("walking/", 0) == 0) gait = 1;
                else if (lower.rfind("running/", 0) == 0) gait = 2;
                else if (lower.rfind("sprinting/", 0) == 0) gait = 3;
                else if (lower.rfind("transitions/", 0) == 0) gait = 4;
                clipGait[ci] = gait;
                clipIsTurn[ci] = has("turn_in_place") ? 1 : 0;
            }
            {
                double path = 0.0;
                for (int f = 0; f < n; f++) {
                    int fn = idx(f + 1);
                    Vec3 d = rotateY(rootP[fn] - rootP[f], -rootYaw[f]);
                    d.y = 0.0f;
                    path += d.length();
                }
                Vec3 net = rotateY(rootP[n - 1] - rootP[0], -rootYaw[0]);
                net.y = 0.0f;
                const float netLen = net.length();
                const float dur = static_cast<float>(n) / cfg.sampleRate;
                clipAvgSpeed[ci] = dur > 1e-4f ? static_cast<float>(path) / dur : 0.0f;
                clipStraightness[ci] = path > 1e-4 ? static_cast<float>(netLen / path) : 0.0f;
                clipForwardness[ci] = netLen > 1e-4f ? (-net.z / netLen) : 0.0f;
            }

            clipFirstFrame[ci] = static_cast<int>(frames.size());
            clipFrameCount[ci] = std::max(0, lastValid + 1);

            for (int f = 0; f <= lastValid; f++) {
                int fn = idx(f + 1), fp = idx(f - 1);
                float yaw = rootYaw[f];
                Vec3 rp = rootP[f];
                auto local = [&](const Vec3& worldP) { return rotateY(worldP - rp, -yaw); };
                auto gp = [&](int frame, int j) { return jointPos(globals[frame][j]); };
                std::vector<float> v;
                v.reserve(dim);
                auto push3 = [&](const Vec3& a) { v.push_back(a.x); v.push_back(a.y); v.push_back(a.z); };
                push3(local(gp(f, cfg.leftFoot)));
                push3(local(gp(f, cfg.rightFoot)));
                auto velOf = [&](int j) {
                    Vec3 d = gp(fn, j) - gp(fp, j);
                    return rotateY(d * (cfg.sampleRate * 0.5f), -yaw);
                };
                push3(velOf(cfg.leftFoot));
                push3(velOf(cfg.rightFoot));
                push3(velOf(cfg.hipJoint));
                for (float t : cfg.trajTimes) {
                    int ft = idx(f + static_cast<int>(std::round(t * cfg.sampleRate)));
                    Vec3 d = rotateY(rootP[ft] - rp, -yaw);
                    v.push_back(d.x);
                    v.push_back(d.z);
                }
                for (float t : cfg.trajTimes) {
                    int ft = idx(f + static_cast<int>(std::round(t * cfg.sampleRate)));
                    float rel = wrapAngle(rootYaw[ft] - yaw);
                    Vec3 fw = yawForward(rel);
                    v.push_back(fw.x);
                    v.push_back(fw.z);
                }
                raw.insert(raw.end(), v.begin(), v.end());
                frames.push_back({ci, f * dt});
                Vec3 rootVel = rotateY((rootP[fn] - rootP[fp]) * (cfg.sampleRate * 0.5f), -yaw);
                rootVel.y = 0.0f;
                frameVel.push_back(rootVel);
                frameSpeed.push_back(rootVel.length());
                std::vector<Vec3> vp(nj), vr(nj);
                for (size_t j = 0; j < nj; j++) {
                    vp[j] = (poses[fn].t[j] - poses[fp].t[j]) * (cfg.sampleRate * 0.5f);
                    vr[j] = quatToRotVec(poses[fn].r[j] * quatConj(poses[fp].r[j])) * (cfg.sampleRate * 0.5f);
                }
                velP.push_back(std::move(vp));
                velR.push_back(std::move(vr));
            }
        }
        size_t N = frames.size();
        mean.assign(dim, 0.0f);
        scale.assign(dim, 1.0f);
        weights.assign(dim, 1.0f);
        for (int d = 0; d < dim; d++) {
            double s = 0.0;
            for (size_t i = 0; i < N; i++) s += raw[i * dim + d];
            mean[d] = static_cast<float>(s / std::max<size_t>(N, 1));
        }
        auto groupScale = [&](int begin, int end) {
            double s = 0.0;
            size_t c = 0;
            for (int d = begin; d < end; d++) {
                for (size_t i = 0; i < N; i++) {
                    float x = raw[i * dim + d] - mean[d];
                    s += x * x;
                    c++;
                }
            }
            float sd = static_cast<float>(std::sqrt(s / std::max<size_t>(c, 1)));
            if (sd < 1e-4f) sd = 1.0f;
            for (int d = begin; d < end; d++) scale[d] = sd;
        };
        int nT = static_cast<int>(cfg.trajTimes.size());
        groupScale(0, 6);
        groupScale(6, 12);
        groupScale(12, 15);
        groupScale(15, 15 + 2 * nT);
        groupScale(15 + 2 * nT, 15 + 4 * nT);
        for (int d = 0; d < 6; d++) weights[d] = cfg.wFootPos;
        for (int d = 6; d < 12; d++) weights[d] = cfg.wFootVel;
        for (int d = 12; d < 15; d++) weights[d] = cfg.wHipVel;
        for (int d = 15; d < 15 + 2 * nT; d++) weights[d] = cfg.wTrajPos;
        for (int d = 15 + 2 * nT; d < dim; d++) weights[d] = cfg.wTrajDir;
        features.resize(raw.size());
        for (size_t i = 0; i < N; i++)
            for (int d = 0; d < dim; d++)
                features[i * dim + d] = (raw[i * dim + d] - mean[d]) / scale[d];

        int B = cfg.blockSize;
        size_t nb = (N + B - 1) / B;
        bmin_.assign(nb * dim, 1e30f);
        bmax_.assign(nb * dim, -1e30f);
        for (size_t i = 0; i < N; i++) {
            size_t b = i / B;
            for (int d = 0; d < dim; d++) {
                float x = features[i * dim + d];
                bmin_[b * dim + d] = std::min(bmin_[b * dim + d], x);
                bmax_[b * dim + d] = std::max(bmax_[b * dim + d], x);
            }
        }
    }

    std::vector<float> normalizeQuery(const std::vector<float>& raw) const {
        std::vector<float> q(dim);
        for (int d = 0; d < dim; d++) q[d] = (raw[d] - mean[d]) / scale[d];
        return q;
    }
    float cost(const std::vector<float>& q, size_t frame) const {
        float c = 0.0f;
        const float* f = &features[frame * dim];
        for (int d = 0; d < dim; d++) {
            float e = q[d] - f[d];
            c += weights[d] * e * e;
        }
        return c;
    }
    void breakdownCost(const std::vector<float>& q, size_t frame, float& outPoseCost, float& outTrajCost) const {
        outPoseCost = 0.0f;
        outTrajCost = 0.0f;
        if (frame >= frames.size()) return;
        const float* f = &features[frame * dim];
        for (int d = 0; d < 15 && d < dim; d++) {
            float e = q[d] - f[d];
            outPoseCost += weights[d] * e * e;
        }
        for (int d = 15; d < dim; d++) {
            float e = q[d] - f[d];
            outTrajCost += weights[d] * e * e;
        }
    }
    template <typename Skip>
    int search(const std::vector<float>& q, Skip&& skip, float& bestCostOut) const {
        int best = -1;
        float bestC = std::numeric_limits<float>::max();
        size_t N = frames.size();
        int B = cfg.blockSize;
        for (size_t b = 0; b * B < N; b++) {
            float lb = 0.0f;
            for (int d = 0; d < dim; d++) {
                float lo = bmin_[b * dim + d], hi = bmax_[b * dim + d], e = 0.0f;
                if (q[d] < lo) e = lo - q[d];
                else if (q[d] > hi) e = q[d] - hi;
                lb += weights[d] * e * e;
                if (lb >= bestC) break;
            }
            if (lb >= bestC) continue;
            size_t end = std::min(N, (b + 1) * static_cast<size_t>(B));
            for (size_t i = b * B; i < end; i++) {
                if (skip(static_cast<int>(i))) continue;
                float c = cost(q, i);
                if (c < bestC) {
                    bestC = c;
                    best = static_cast<int>(i);
                }
            }
        }
        bestCostOut = bestC;
        return best;
    }
    int frameIndexFor(int clip, float time) const {
        if (clip < 0 || clip >= static_cast<int>(clipFirstFrame.size())) return -1;
        int start = clipFirstFrame[clip];
        int count = clipFrameCount[clip];
        if (start < 0 || count <= 0) return -1;
        int offset = std::clamp(static_cast<int>(std::round(time * cfg.sampleRate)), 0, count - 1);
        return start + offset;
    }

    // Requested gait from the (already input-smoothed) desired speed.
    int desiredGait(float desiredSpeed) const {
        if (desiredSpeed < cfg.idleSpeedThreshold) return 0;
        if (desiredSpeed < cfg.walkRunSplit) return 1;
        if (desiredSpeed < cfg.runSprintSplit) return 2;
        return 3;
    }

    [[nodiscard]] int gaitOfClip(int clip) const {
        return (clip >= 0 && clip < static_cast<int>(clipGait.size())) ? clipGait[clip] : 5;
    }

    // Intent gate applied before the weighted pose/trajectory cost. Keeps the
    // matcher from choosing a slow start-stop or sideways strafe clip while the
    // player is running straight, which used to pin the capsule at walking pace.
    bool acceptsGait(int frame, float desiredSpeed, const Vec3& desiredLocalVel, float yawError = 0.0f) const {
        if (frame < 0 || frame >= static_cast<int>(frames.size())) return false;
        if (frame >= static_cast<int>(frameSpeed.size())) return false;
        const int want = desiredGait(desiredSpeed);
        const int gait = gaitOfClip(frames[frame].clip);
        const float fs = frameSpeed[frame];

        if (want == 0) {
            // Standing: only genuinely stationary clips may play.
            if (gait != 0 || fs >= 0.50f) return false;
            // Turn-in-place belongs to yaw correction, not default idling. With no
            // real yaw error it used to win the pose cost and play forever while
            // the character stood still. Prefer Idle_Loop unless we actually need
            // to turn (~35 degrees or more).
            const int clip = frames[frame].clip;
            if (clip >= 0 && clip < static_cast<int>(clipIsTurn.size()) && clipIsTurn[clip] &&
                std::abs(yawError) < 0.62f) {
                return false;
            }
            return true;
        }
        if (gait != want) return false;

        // The frame must move at a comparable speed to the request.
        const float minSpeed = desiredSpeed * 0.45f;
        const float maxSpeed = desiredSpeed * 1.75f + 0.45f;
        if (fs < minSpeed || fs > maxSpeed) return false;

        // The clip must travel in the requested local direction. Because the
        // query direction is built from desiredYaw, straight input is (0,0,-1),
        // so backward / 45 / 90 / strafe frames are rejected.
        const float dl = std::sqrt(desiredLocalVel.x * desiredLocalVel.x + desiredLocalVel.z * desiredLocalVel.z);
        if (dl > 0.05f && fs > 0.20f) {
            const Vec3 fdir = frameVel[frame] / fs;
            const Vec3 ddir = desiredLocalVel / dl;
            if (Dot(fdir, ddir) < 0.80f) return false;
        }
        return true;
    }

    bool isNearNonLoopEnd(int clip, float time) const {
        if (clip < 0 || clip >= static_cast<int>(clips.size())) return false;
        if (clips[clip]->loop) return false;
        int count = (clip < static_cast<int>(clipFrameCount.size())) ? clipFrameCount[clip] : 0;
        if (count <= 1) return true;
        float lastValidTime = static_cast<float>(count - 1) / cfg.sampleRate;
        return time >= (lastValidTime - 0.04f);
    }

    void sampleClipVelocities(int clip, float time, std::vector<Vec3>& outVP, std::vector<Vec3>& outVR) const {
        if (clip < 0 || clip >= static_cast<int>(clipFirstFrame.size())) return;
        int start = clipFirstFrame[clip];
        int count = clipFrameCount[clip];
        if (start < 0 || count <= 0) return;
        float exactF = std::max(0.0f, time * cfg.sampleRate);
        int f0 = std::min(static_cast<int>(std::floor(exactF)), count - 1);
        int f1 = clips[clip]->loop ? ((f0 + 1) % count) : std::min(f0 + 1, count - 1);
        float alpha = Clamp(exactF - static_cast<float>(f0), 0.0f, 1.0f);
        const auto& vp0 = velP[start + f0];
        const auto& vp1 = velP[start + f1];
        const auto& vr0 = velR[start + f0];
        const auto& vr1 = velR[start + f1];
        size_t nj = std::min(outVP.size(), vp0.size());
        for (size_t j = 0; j < nj; j++) {
            outVP[j] = Lerp(vp0[j], vp1[j], alpha);
            outVR[j] = Lerp(vr0[j], vr1[j], alpha);
        }
    }
private:
    std::vector<float> bmin_, bmax_;
};

// ---------- Trajectory Prediction & Spring Inertializer ----------
struct TrajectoryPrediction {
    std::vector<Vec3> localPos;
    std::vector<Vec3> localDir;
};

inline TrajectoryPrediction predictTrajectory(const Vec3& vel, float yaw, const Vec3& desiredVel, float desiredYaw,
                                              const std::vector<float>& times, float velResponse = 5.0f, float turnResponse = 6.0f) {
    TrajectoryPrediction out;
    Vec3 p, v = vel;
    float y = yaw, t = 0.0f, dt = 1.0f / 60.0f;
    size_t k = 0;
    float maxT = times.empty() ? 0.0f : times.back();
    while (k < times.size() && t <= maxT + dt) {
        if (t + dt * 0.5f >= times[k]) {
            out.localPos.push_back(rotateY(p, -yaw));
            out.localDir.push_back(yawForward(wrapAngle(y - yaw)));
            k++;
            continue;
        }
        float av = 1.0f - std::exp(-velResponse * dt);
        float ay = 1.0f - std::exp(-turnResponse * dt);
        v += (desiredVel - v) * av;
        p += v * dt;
        y += wrapAngle(desiredYaw - y) * ay;
        t += dt;
    }
    while (out.localPos.size() < times.size()) {
        out.localPos.push_back(rotateY(p, -yaw));
        out.localDir.push_back(yawForward(wrapAngle(y - yaw)));
    }
    return out;
}

class Inertializer {
public:
    float halflife = 0.18f;
    void init(size_t nj) { oP.assign(nj, {}); vP.assign(nj, {}); oR.assign(nj, {}); vR.assign(nj, {}); }
    void transition(const Pose& shown, const std::vector<Vec3>& shownVelP, const std::vector<Vec3>& shownVelR,
                    const Pose& target, const std::vector<Vec3>& tgtVelP, const std::vector<Vec3>& tgtVelR) {
        for (size_t j = 0; j < oP.size(); j++) {
            oP[j] = shown.t[j] - target.t[j];
            vP[j] = shownVelP[j] - tgtVelP[j];
            oR[j] = quatToRotVec(shown.r[j] * quatConj(target.r[j]));
            vR[j] = shownVelR[j] - tgtVelR[j];
        }
    }
    void apply(float dt, Pose& pose, std::vector<Vec3>& outVelP, std::vector<Vec3>& outVelR,
               const std::vector<Vec3>& tgtVelP, const std::vector<Vec3>& tgtVelR, size_t firstJoint) {
        float y = 2.0f * 0.69314718f / std::max(halflife, 1e-4f);
        float eq = std::exp(-y * dt);
        for (size_t j = 0; j < oP.size(); j++) {
            decay(oP[j], vP[j], y, eq, dt);
            decay(oR[j], vR[j], y, eq, dt);
            if (j < firstJoint) {
                outVelP[j] = tgtVelP[j];
                outVelR[j] = tgtVelR[j];
                continue;
            }
            pose.t[j] += oP[j];
            pose.r[j] = (quatFromRotVec(oR[j]) * pose.r[j]).normalized();
            outVelP[j] = tgtVelP[j] + vP[j];
            outVelR[j] = tgtVelR[j] + vR[j];
        }
    }
private:
    static void decay(Vec3& x, Vec3& v, float y, float eq, float dt) {
        auto one = [&](float& xs, float& vs) {
            float j0 = xs, j1 = vs + j0 * y;
            xs = (j0 + j1 * dt) * eq;
            vs = eq * (vs - j1 * y * dt);
        };
        one(x.x, v.x);
        one(x.y, v.y);
        one(x.z, v.z);
    }
    std::vector<Vec3> oP, vP, oR, vR;
};

// ---------- Runtime Motion Matcher ----------
class MotionMatcher {
public:
    const Skeleton* skeleton = nullptr;
    const MotionDatabase* db = nullptr;
    Vec3 position;
    float yaw = 0.0f;
    Pose pose;
    int currentClip = 0;
    float currentTime = 0.0f;
    int transitionsDone = 0;
    float lastMatchCost = 0.0f;
    float lastPoseCost = 0.0f;
    float lastTrajCost = 0.0f;
    TrajectoryPrediction lastTraj;

    void init(const Skeleton* sk, const MotionDatabase* d, int startClip = 0) {
        skeleton = sk;
        db = d;
        currentClip = std::max(0, startClip);
        currentTime = 0.0f;
        pose = bindPose(*sk);
        inert_.init(sk->joints.size());
        inert_.halflife = d->cfg.inertHalflife;
        size_t nj = sk->joints.size();
        outVP_.assign(nj, {});
        outVR_.assign(nj, {});
        tVP_.assign(nj, {});
        tVR_.assign(nj, {});
        if (currentClip < static_cast<int>(d->clips.size())) {
            d->clips[currentClip]->sample(0.0f, pose);
        }
        neutralizeRoot(pose);
        prevValid_ = false;
        sinceSearch_ = 1e9f;
        sinceTransition_ = 1e9f;
        prevPos_ = position;
        velocity_ = {};
        smoothedVel_ = {};
        prevDesiredVel_ = {};
    }

    // Cheap animation-clock advance for idle: keeps the current clip playing without
    // running the full motion-matching search (which is unnecessary while standing).
    void advanceOnly(float dt) {
        if (!db || !skeleton || currentClip < 0 || currentClip >= static_cast<int>(db->clips.size())) return;
        const AnimClip* clip = db->clips[currentClip];
        if (!clip) return;
        currentTime += std::max(dt, 0.0f);
        if (clip->loop) {
            if (clip->duration > 1e-4f) currentTime = std::fmod(currentTime, clip->duration);
        } else {
            currentTime = std::min(currentTime, clip->duration);
        }
        Pose target = bindPose(*skeleton);
        clip->sample(currentTime, target);
        neutralizeRoot(target);
        pose = target;
        sinceSearch_ = 0.0f;
    }

    void update(float dt, const Vec3& desiredVel, float desiredYaw, float velResponse = 5.0f, float turnResponse = 6.0f) {
        const MMConfig& cfg = db->cfg;
        sinceSearch_ += dt;
        sinceTransition_ += dt;

        const float desiredSpeed = std::sqrt(desiredVel.x * desiredVel.x + desiredVel.z * desiredVel.z);
        const int wantGait = db->desiredGait(desiredSpeed);
        const int curGait = db->gaitOfClip(currentClip);
        // Ask for the clip family matching the requested speed. Idle is also a
        // gait, so releasing the stick forces a clean transition back to Idle_Loop.
        const bool gaitMismatch = (curGait != wantGait);

        // Detect non-looping clip approaching end of valid trajectory window or sudden user intent change
        const bool nearNonLoopEnd = db->isNearNonLoopEnd(currentClip, currentTime);
        const float intentDelta = (desiredVel - prevDesiredVel_).length();
        const bool suddenIntentChange = (intentDelta > 1.15f && sinceTransition_ >= 0.07f);
        prevDesiredVel_ = Lerp(prevDesiredVel_, desiredVel, Clamp(dt * 12.0f, 0.0f, 1.0f));

        if (sinceSearch_ >= cfg.searchInterval || nearNonLoopEnd || suddenIntentChange || gaitMismatch) {
            sinceSearch_ = 0.0f;

            // Drive the query trajectory from the *requested* velocity. Using the
            // realized root-motion velocity here created a feedback deadlock: a
            // slow shuffle clip kept the prediction slow, so a slow clip stayed
            // the best match forever. Intent must lead, animation must follow.
            const float queryYaw = (desiredSpeed > cfg.idleSpeedThreshold) ? desiredYaw : yaw;
            const Vec3 trajSeed = (desiredSpeed > cfg.idleSpeedThreshold) ? desiredVel : smoothedVel_;
            lastTraj = predictTrajectory(trajSeed, queryYaw, desiredVel, desiredYaw, cfg.trajTimes, velResponse, turnResponse);
            const Vec3 desiredLocalVel = rotateY(desiredVel, -queryYaw);
            std::vector<float> raw;
            raw.reserve(db->dim);
            auto push3 = [&](const Vec3& a) { raw.push_back(a.x); raw.push_back(a.y); raw.push_back(a.z); };
            if (prevValid_) {
                push3(footLocal_[0]);
                push3(footLocal_[1]);
                push3(footVel_[0]);
                push3(footVel_[1]);
                push3(hipVel_);
            } else {
                for (int i = 0; i < 15; i++) raw.push_back(db->mean[i]);
            }
            for (const auto& p : lastTraj.localPos) { raw.push_back(p.x); raw.push_back(p.z); }
            for (const auto& d : lastTraj.localDir) { raw.push_back(d.x); raw.push_back(d.z); }
            auto q = db->normalizeQuery(raw);
            // Idle turn-in-place is only allowed when the body genuinely needs to
            // rotate toward the requested facing.
            const float yawError = wrapAngle(desiredYaw - yaw);
            int cur = db->frameIndexFor(currentClip, currentTime);
            float curCost = (cur >= 0 && !nearNonLoopEnd) ? db->cost(q, cur) : std::numeric_limits<float>::max();
            float bestCost = 0.0f;
            int best = db->search(q, [&](int i) {
                const DBFrame& f = db->frames[i];
                if (f.clip == currentClip && std::abs(f.time - currentTime) < cfg.ignoreRangeSec) return true;
                if (db->isNearNonLoopEnd(f.clip, f.time)) return true;
                if (!db->acceptsGait(i, desiredSpeed, desiredLocalVel, yawError)) return true;
                return false;
            }, bestCost);
            lastMatchCost = bestCost;

            // Adaptive hysteresis: avoid cascading transitions while inertializer is actively blending
            float margin = cfg.transitionMargin;
            if (!nearNonLoopEnd && !suddenIntentChange && !gaitMismatch) {
                margin += 0.22f; // Increased hysteresis during steady movement to prevent walk clip chatter
            }
            if (!nearNonLoopEnd && !suddenIntentChange && !gaitMismatch && sinceTransition_ < cfg.inertHalflife * 1.4f) {
                margin *= 2.2f;
            }
            if (best >= 0 && (nearNonLoopEnd || gaitMismatch || bestCost + margin < curCost)) {
                startTransition(best);
                db->breakdownCost(q, static_cast<size_t>(best), lastPoseCost, lastTrajCost);
            } else if (cur >= 0) {
                db->breakdownCost(q, static_cast<size_t>(cur), lastPoseCost, lastTrajCost);
            }
        }
        const AnimClip* clip = db->clips[currentClip];
        float t0 = currentTime, t1 = currentTime + dt;
        bool wrappedLoop = false;
        if (clip->loop && t1 >= clip->duration) {
            applyRoot(*clip, t0, clip->duration);
            t1 = std::fmod(t1, std::max(clip->duration, 1e-4f));
            applyRoot(*clip, 0.0f, t1);
            wrappedLoop = true;
        } else {
            t1 = std::min(t1, clip->duration);
            applyRoot(*clip, t0, t1);
        }
        currentTime = t1;

        // Smooth continuous steering assist when moving so mouse camera turns feel silk-smooth
        if (desiredVel.lengthSq() > 0.05f) {
            float yawErr = wrapAngle(desiredYaw - yaw);
            float absErr = std::abs(yawErr);
            float steerRate = (absErr > 2.0f) ? 9.5f : ((absErr > 0.8f) ? 7.5f : 5.5f);
            yaw = wrapAngle(yaw + yawErr * Clamp(dt * steerRate, 0.0f, 1.0f));
        }

        Pose target = bindPose(*skeleton);
        clip->sample(currentTime, target);
        neutralizeRoot(target);
        db->sampleClipVelocities(currentClip, currentTime, tVP_, tVR_);

        if (wrappedLoop) {
            inert_.transition(pose, outVP_, outVR_, target, tVP_, tVR_);
        }
        pose = target;
        inert_.apply(dt, pose, outVP_, outVR_, tVP_, tVR_, static_cast<size_t>(db->cfg.rootJoint) + 1);

        // Compute query features from clean target pose blended with inertialized pose to prevent blend-velocity feedback loops
        Pose featurePose = blend(target, pose, 0.35f);
        std::vector<Mat4> g;
        computeSkinMatrices(*skeleton, featurePose, &g);
        Vec3 fl[2] = {jointPos(g[db->cfg.leftFoot]), jointPos(g[db->cfg.rightFoot])};
        Vec3 hip = jointPos(g[db->cfg.hipJoint]);
        Vec3 wf[2] = {position + rotateY(fl[0], yaw), position + rotateY(fl[1], yaw)};
        Vec3 wh = position + rotateY(hip, yaw);
        if (prevValid_ && dt > 1e-5f) {
            float vSmooth = Clamp(dt * 18.0f, 0.0f, 1.0f);
            for (int i = 0; i < 2; i++) {
                Vec3 rawFV = rotateY((wf[i] - prevWorldFoot_[i]) / dt, -yaw);
                footVel_[i] = Lerp(footVel_[i], rawFV, vSmooth);
            }
            Vec3 rawHV = rotateY((wh - prevWorldHip_) / dt, -yaw);
            hipVel_ = Lerp(hipVel_, rawHV, vSmooth);
        } else {
            footVel_[0] = footVel_[1] = hipVel_ = {};
        }
        footLocal_[0] = fl[0];
        footLocal_[1] = fl[1];
        prevWorldFoot_[0] = wf[0];
        prevWorldFoot_[1] = wf[1];
        prevWorldHip_ = wh;
        prevValid_ = true;
        velocity_ = dt > 1e-5f ? (position - prevPos_) / dt : Vec3{};
        smoothedVel_ = Lerp(smoothedVel_, velocity_, Clamp(dt * 14.0f, 0.0f, 1.0f));
        prevPos_ = position;
    }

    void setPosition(const Vec3& p) {
        Vec3 diff = p - position;
        position = p;
        prevPos_ += diff;
        prevWorldFoot_[0] += diff;
        prevWorldFoot_[1] += diff;
        prevWorldHip_ += diff;
    }

    const Vec3& footLocal(int i) const { return footLocal_[i]; }
    const Vec3& footVel(int i) const { return footVel_[i]; }
    const AnimClip& currentClipRef() const { return *db->clips[currentClip]; }

private:
    void neutralizeRoot(Pose& p) const {
        int r = db->cfg.rootJoint;
        p.t[r] = {0.0f, 0.0f, 0.0f};
        p.r[r] = Quat{};
    }
    void rootAt(const AnimClip& c, float t, Vec3& p, float& y) const {
        Pose tmp = bindPose(*skeleton);
        c.sample(t, tmp);
        p = tmp.t[db->cfg.rootJoint];
        y = quatYaw(tmp.r[db->cfg.rootJoint]);
    }
    void applyRoot(const AnimClip& c, float a, float b) {
        if (b <= a) return;
        Vec3 pa, pb;
        float ya, yb;
        rootAt(c, a, pa, ya);
        rootAt(c, b, pb, yb);
        Vec3 local = rotateY(pb - pa, -ya);
        local.y = 0.0f;
        position += rotateY(local, yaw);
        yaw = wrapAngle(yaw + wrapAngle(yb - ya));
    }
    void startTransition(int frame) {
        const DBFrame& f = db->frames[frame];
        Pose newTarget = bindPose(*skeleton);
        db->clips[f.clip]->sample(f.time, newTarget);
        neutralizeRoot(newTarget);
        inert_.transition(pose, outVP_, outVR_, newTarget, db->velP[frame], db->velR[frame]);
        currentClip = f.clip;
        currentTime = f.time;
        sinceTransition_ = 0.0f;
        transitionsDone++;
    }
    Inertializer inert_;
    std::vector<Vec3> outVP_, outVR_, tVP_, tVR_;
    Vec3 footLocal_[2], footVel_[2], hipVel_, prevWorldFoot_[2], prevWorldHip_, velocity_, smoothedVel_, prevDesiredVel_, prevPos_;
    bool prevValid_ = false;
    float sinceSearch_ = 0.0f;
    float sinceTransition_ = 1e9f;
};

// ---------- Athletic Jump / Fall / Landing Pose Synthesis ----------
inline void applyJumpAndLandPose(Pose& pose, const Skeleton& skel, const MotionPack& pack,
                                 float velY, float airBlend, float landTimer) {
    if (airBlend > 0.001f) {
        Pose air = bindPose(skel);
        air.t[0] = {};
        air.r[0] = Quat{};
        int jHips = pack.joint("Hips");
        if (jHips >= 0) air.t[jHips] = pose.t[jHips];
        float rise = Clamp(velY / 7.5f, -1.0f, 1.0f);
        float up = std::max(0.0f, rise), down = std::max(0.0f, -rise);
        auto setR = [&](const char* n, Quat q) {
            int j = pack.joint(n);
            if (j >= 0 && j < static_cast<int>(air.r.size())) air.r[j] = (air.r[j] * q).normalized();
        };
        // Symmetric leg pose: same formula for both L and R during air
        float thigh = -(38.0f * up + 12.0f * down);
        float knee  =   65.0f * up + 20.0f * down;
        setR("LeftUpLeg",  Quat::fromAxisAngle({1, 0, 0}, Radians(thigh)));
        setR("LeftLeg",    Quat::fromAxisAngle({1, 0, 0}, Radians(knee)));
        setR("LeftFoot",   Quat::fromAxisAngle({1, 0, 0}, Radians(14.0f * rise)));
        setR("RightUpLeg", Quat::fromAxisAngle({1, 0, 0}, Radians(thigh)));
        setR("RightLeg",   Quat::fromAxisAngle({1, 0, 0}, Radians(knee)));
        setR("RightFoot",  Quat::fromAxisAngle({1, 0, 0}, Radians(14.0f * rise)));
        setR("Spine",      Quat::fromAxisAngle({1, 0, 0}, Radians(6.0f * up - 3.0f * down)));
        setR("Spine1",     Quat::fromAxisAngle({1, 0, 0}, Radians(6.0f * up - 2.0f * down)));
        setR("Neck",       Quat::fromAxisAngle({1, 0, 0}, Radians(-6.0f * rise)));
        float armDown = 50.0f - 14.0f * (1.0f - std::abs(rise));
        setR("LeftArm",      Quat::fromAxisAngle({0, 0, 1}, Radians(-armDown)) * Quat::fromAxisAngle({0, 1, 0}, Radians(-16.0f * up)));
        setR("RightArm",     Quat::fromAxisAngle({0, 0, 1}, Radians( armDown)) * Quat::fromAxisAngle({0, 1, 0}, Radians( 14.0f * down)));
        setR("LeftForeArm",  Quat::fromAxisAngle({0, 1, 0}, Radians(-58.0f)));
        setR("RightForeArm", Quat::fromAxisAngle({0, 1, 0}, Radians( 52.0f)));
        pose = blend(pose, air, airBlend);
    }
    if (landTimer > 0.001f) {
        float u = 1.0f - Clamp(landTimer / 0.22f, 0.0f, 1.0f);
        float w = std::sin(u * M_PI_F);
        int jHips = pack.joint("Hips");
        if (jHips >= 0 && jHips < static_cast<int>(pose.t.size())) pose.t[jHips].y -= 0.11f * w;
        auto addPitch = [&](const char* n, float deg) {
            int j = pack.joint(n);
            if (j >= 0 && j < static_cast<int>(pose.r.size()))
                pose.r[j] = (pose.r[j] * Quat::fromAxisAngle({1, 0, 0}, Radians(deg * w))).normalized();
        };
        addPitch("LeftUpLeg", -20.0f); addPitch("LeftLeg", 38.0f); addPitch("LeftFoot", -14.0f);
        addPitch("RightUpLeg", -20.0f); addPitch("RightLeg", 38.0f); addPitch("RightFoot", -14.0f);
        addPitch("Spine", 9.0f); addPitch("Spine1", 7.0f);
    }
}

// ---------- Analytic Two-Bone IK & Terrain-Adaptive Foot IK Solver ----------
inline bool solveTwoBoneIK(const Vec3& root, const Vec3& mid, const Vec3& end, const Vec3& target,
                           const Vec3& poleHint, Vec3& outMid, Vec3& outEnd) {
    float l1 = (mid - root).length(), l2 = (end - mid).length();
    Vec3 toT = target - root;
    float d = Clamp(toT.length(), 0.001f, l1 + l2 - 0.001f);
    Vec3 dir = toT.normalized();
    float cosA = Clamp((l1 * l1 + d * d - l2 * l2) / (2.0f * l1 * d), -1.0f, 1.0f);
    float a = std::acos(cosA);
    Vec3 pole = poleHint - dir * Dot(poleHint, dir);
    pole = pole.normalized();
    if (pole.lengthSq() < 1e-6f) return false;
    outMid = root + (dir * std::cos(a) + pole * std::sin(a)) * l1;
    outEnd = root + dir * d;
    return true;
}

class FootIKSolver {
public:
    float footHeight = 0.092f;
    float maxStepUp  = 0.48f;
    float maxStepDn  = 0.45f;

    bool init(const Skeleton& sk) {
        auto find = [&](const char* a, const char* b) {
            for (size_t i = 0; i < sk.joints.size(); i++)
                if (sk.joints[i].name == a || sk.joints[i].name == b) return static_cast<int>(i);
            return -1;
        };
        hips_     = find("Hips", "hip");
        upLeg_[0] = find("LeftUpLeg", "");  leg_[0] = find("LeftLeg", "");  foot_[0] = find("LeftFoot", "foot_l");
        upLeg_[1] = find("RightUpLeg", ""); leg_[1] = find("RightLeg", ""); foot_[1] = find("RightFoot", "foot_r");
        ready_ = hips_ >= 0 && upLeg_[0] >= 0 && leg_[0] >= 0 && foot_[0] >= 0 && upLeg_[1] >= 0 && leg_[1] >= 0 && foot_[1] >= 0;
        return ready_;
    }

    template <typename RaycastFn>
    void apply(const Skeleton& sk, Pose& pose, RaycastFn&& raycast, const Vec3& charPos, float charYaw, float dt, float weight = 1.0f) {
        if (!ready_ || weight <= 0.001f) {
            pelvisOffset_ = Lerp(pelvisOffset_, 0.0f, Clamp(dt * 12.0f, 0.0f, 1.0f));
            footOffset_[0] = Lerp(footOffset_[0], 0.0f, Clamp(dt * 12.0f, 0.0f, 1.0f));
            footOffset_[1] = Lerp(footOffset_[1], 0.0f, Clamp(dt * 12.0f, 0.0f, 1.0f));
            return;
        }
        size_t nj = sk.joints.size();
        std::vector<Quat> gR(nj);
        std::vector<Vec3> gP(nj);
        auto fk = [&]() {
            for (size_t j = 0; j < nj; j++) {
                int p = sk.joints[j].parent;
                if (p < 0) { gR[j] = pose.r[j]; gP[j] = pose.t[j]; }
                else { gR[j] = gR[p] * pose.r[j]; gP[j] = gP[p] + gR[p].rotate(pose.t[j]); }
            }
        };
        fk();

        float targetOffset[2] = {0.0f, 0.0f};
        Vec3  localNormal[2]  = {{0, 1, 0}, {0, 1, 0}};
        for (int s = 0; s < 2; s++) {
            Vec3 fLocal = gP[foot_[s]];
            Vec3 fWorld = charPos + rotateY(fLocal, charYaw);
            Vec3 rayOrig{fWorld.x, charPos.y + maxStepUp + 0.45f, fWorld.z};
            Vec3 hitPoint{}, hitNormal{0, 1, 0};
            if (raycast(rayOrig, Vec3{0, -1, 0}, maxStepUp + maxStepDn + 0.9f, hitPoint, hitNormal) && hitNormal.y > 0.45f) {
                // groundLocalY is the terrain elevation difference under this foot relative to the capsule base (0.0 on flat floor)
                float groundLocalY = hitPoint.y - charPos.y;
                float stanceW = Clamp(1.0f - (fLocal.y - footHeight) / 0.14f, 0.0f, 1.0f);
                float antiPenetration = std::max(0.0f, (groundLocalY + footHeight) - fLocal.y);
                if (std::abs(groundLocalY) > 0.02f) {
                    targetOffset[s] = Clamp(groundLocalY * stanceW + antiPenetration * (1.0f - stanceW), -maxStepDn, maxStepUp);
                } else {
                    targetOffset[s] = Clamp(antiPenetration, 0.0f, 0.08f);
                }
                localNormal[s] = rotateY(hitNormal, -charYaw).normalized();
            }
            footOffset_[s] = Lerp(footOffset_[s], targetOffset[s], Clamp(dt * 16.0f, 0.0f, 1.0f));
            footNormal_[s] = Lerp(footNormal_[s], localNormal[s],  Clamp(dt * 14.0f, 0.0f, 1.0f)).normalized();
        }

        float desiredPelvis = std::min({0.0f, footOffset_[0], footOffset_[1]});
        pelvisOffset_ = Lerp(pelvisOffset_, desiredPelvis, Clamp(dt * 10.0f, 0.0f, 1.0f));
        pose.t[hips_].y += pelvisOffset_ * weight;
        fk();

        for (int s = 0; s < 2; s++) {
            int iU = upLeg_[s], iL = leg_[s], iF = foot_[s];
            Vec3 hipP = gP[iU], kneeP = gP[iL], ankP = gP[iF];
            float swingFade = Clamp(1.0f - (ankP.y - footHeight - 0.02f) * 5.0f, 0.0f, 1.0f) * weight;
            float netOffset = (footOffset_[s] - pelvisOffset_) * swingFade;
            if (std::abs(netOffset) < 0.002f && footNormal_[s].y > 0.995f) continue;

            Vec3 targetAnk = ankP;
            targetAnk.y += netOffset;

            Vec3 pole = (kneeP - (hipP + ankP) * 0.5f) + Vec3{0, 0, -0.35f};
            Vec3 newKnee, newAnk;
            if (!solveTwoBoneIK(hipP, kneeP, ankP, targetAnk, pole, newKnee, newAnk)) continue;

            Quat origFootGlobal = gR[iF];
            Quat dU = shortestArc((kneeP - hipP).normalized(), (newKnee - hipP).normalized());
            Quat newGu = (dU * gR[iU]).normalized();
            int pU = sk.joints[iU].parent;
            pose.r[iU] = (quatConj(gR[pU]) * newGu).normalized();

            Quat calfAfterU = (dU * gR[iL]).normalized();
            Vec3 oldCalfDir = dU.rotate((ankP - kneeP).normalized());
            Vec3 newCalfDir = (newAnk - newKnee).normalized();
            Quat dL = shortestArc(oldCalfDir, newCalfDir);
            Quat newGl = (dL * calfAfterU).normalized();
            pose.r[iL] = (quatConj(newGu) * newGl).normalized();

            Vec3 n = footNormal_[s];
            if (n.y < 0.88f) { n.y = 0.88f; n = n.normalized(); }
            Quat slopeRot = Slerp(Quat{}, shortestArc({0, 1, 0}, n), swingFade);
            Quat newGf = (slopeRot * origFootGlobal).normalized();
            pose.r[iF] = (quatConj(newGl) * newGf).normalized();
        }
    }

private:
    static Quat shortestArc(const Vec3& a, const Vec3& b) {
        float d = Dot(a, b);
        if (d < -0.9999f) return Quat{1, 0, 0, 0};
        Vec3 c = Cross(a, b);
        return Quat{c.x, c.y, c.z, 1.0f + d}.normalized();
    }
    bool ready_ = false;
    int hips_ = -1, upLeg_[2] = {-1, -1}, leg_[2] = {-1, -1}, foot_[2] = {-1, -1};
    float pelvisOffset_ = 0.0f, footOffset_[2] = {0.0f, 0.0f};
    Vec3 footNormal_[2] = {{0, 1, 0}, {0, 1, 0}};
};

// ---------- SkinnedModel (.emm loader) & UE5 Manny Retargeter ----------
struct SkinVertex { float p[3], n[3], uv[2]; uint8_t bi[4]; float bw[4]; };
struct SkinMeshData { std::vector<SkinVertex> vertices; std::vector<uint32_t> indices; };

struct SkinnedModel {
    struct Bone { std::string name; int parent = -1; Vec3 pos; Quat rot; };
    struct Part { int material = 0; SkinMeshData mesh; };
    std::vector<Bone> bones;
    std::vector<Part> parts;

    int bone(const std::string& n) const {
        for (size_t i = 0; i < bones.size(); i++)
            if (bones[i].name == n) return static_cast<int>(i);
        return -1;
    }
    bool load(const char* path) {
        FILE* f = std::fopen(path, "rb");
        if (!f) return false;
        auto rd = [&](void* p, size_t n) { return std::fread(p, 1, n, f) == n; };
        char magic[4];
        uint32_t nb = 0, np = 0;
        if (!rd(magic, 4) || std::string(magic, 4) != "EMM1" || !rd(&nb, 4) || nb == 0 || nb > 128) {
            std::fclose(f);
            return false;
        }
        bones.resize(nb);
        for (auto& b : bones) {
            uint8_t len = 0;
            rd(&len, 1);
            b.name.assign(len, '\0');
            rd(&b.name[0], len);
            int32_t par = -1;
            float v[7];
            rd(&par, 4);
            rd(v, 28);
            b.parent = par;
            b.pos = {v[0], v[1], v[2]};
            b.rot = Quat{v[3], v[4], v[5], v[6]}.normalized();
        }
        rd(&np, 4);
        parts.resize(np);
        for (auto& p : parts) {
            uint32_t mat = 0, nv = 0, ni = 0;
            rd(&mat, 4);
            rd(&nv, 4);
            rd(&ni, 4);
            p.material = static_cast<int>(mat);
            p.mesh.vertices.resize(nv);
            p.mesh.indices.resize(ni);
            if (!rd(p.mesh.vertices.data(), nv * sizeof(SkinVertex)) || !rd(p.mesh.indices.data(), ni * 4)) {
                std::fclose(f);
                return false;
            }
        }
        std::fclose(f);
        return true;
    }
};

class MannyRetarget {
public:
    bool init(const SkinnedModel& m, const Skeleton& moto) {
        static const char* kMap[][2] = {
            {"pelvis", "Hips"}, {"spine_01", "Spine"}, {"spine_02", "Spine1"}, {"spine_03", "Spine2"}, {"spine_04", "Spine3"}, {"spine_05", "Spine4"},
            {"neck_01", "Neck"}, {"neck_02", "Neck1"}, {"head", "Head"},
            {"clavicle_l", "LeftShoulder"}, {"upperarm_l", "LeftArm"}, {"lowerarm_l", "LeftForeArm"}, {"hand_l", "LeftHand"},
            {"clavicle_r", "RightShoulder"}, {"upperarm_r", "RightArm"}, {"lowerarm_r", "RightForeArm"}, {"hand_r", "RightHand"},
            {"thigh_l", "LeftUpLeg"}, {"calf_l", "LeftLeg"}, {"foot_l", "LeftFoot"}, {"ball_l", "LeftToeBase"},
            {"thigh_r", "RightUpLeg"}, {"calf_r", "RightLeg"}, {"foot_r", "RightFoot"}, {"ball_r", "RightToeBase"}
        };
        size_t nb = m.bones.size(), nm = moto.joints.size();
        if (nb == 0 || nm < 2) return false;
        motoSkel_ = &moto;
        names_.resize(nb);
        parent_.resize(nb);
        mapTo_.assign(nb, -1);
        p0_.resize(nb);
        r0_.resize(nb);
        qfix_.assign(nb, Quat{});
        local_.resize(nb);
        inv_.resize(nb);
        for (size_t k = 0; k < nb; k++) {
            names_[k] = m.bones[k].name;
            parent_[k] = m.bones[k].parent;
            p0_[k] = m.bones[k].pos;
            r0_[k] = m.bones[k].rot;
        }
        auto motoIdx = [&](const char* n) {
            for (size_t j = 0; j < nm; j++)
                if (moto.joints[j].name == n) return static_cast<int>(j);
            return -1;
        };
        int mapped = 0;
        for (const auto& e : kMap) {
            int k = m.bone(e[0]), j = motoIdx(e[1]);
            if (k >= 0 && j >= 0) { mapTo_[k] = j; mapped++; }
        }
        pelvis_ = m.bone("pelvis");
        hips_ = motoIdx("Hips");
        if (pelvis_ < 0 || hips_ < 0) return false;

        mr0_.resize(nm);
        mp0_.resize(nm);
        for (size_t j = 0; j < nm; j++) {
            const Joint& J = moto.joints[j];
            int p = J.parent;
            if (p < 0) {
                mr0_[j] = J.r;
                mp0_[j] = J.t;
            } else {
                mr0_[j] = mr0_[p] * J.r;
                mp0_[j] = mp0_[p] + mr0_[p].rotate(J.t);
            }
        }
        hipsScale_ = p0_[pelvis_].y / std::max(mp0_[hips_].y, 1e-3f);

        for (size_t k = 0; k < nb; k++) {
            int par = parent_[k];
            local_[k] = par >= 0 ? quatConj(r0_[par]).rotate(p0_[k] - p0_[par]) : p0_[k];
            Quat ri = quatConj(r0_[k]);
            Vec3 t = ri.rotate(p0_[k]) * -1.0f;
            inv_[k] = Mat4::translate(t) * Mat4::rotate(ri);
            if (mapTo_[k] < 0) continue;
            int child = -1;
            for (size_t c = 0; c < nb; c++) {
                if (parent_[c] == static_cast<int>(k) && mapTo_[c] >= 0) {
                    child = static_cast<int>(c);
                    break;
                }
            }
            if (child >= 0) {
                Vec3 a = (p0_[child] - p0_[k]).normalized();
                Vec3 b = (mp0_[mapTo_[child]] - mp0_[mapTo_[k]]).normalized();
                Vec3 ax = Cross(a, b);
                qfix_[k] = Quat{ax.x, ax.y, ax.z, 1.0f + Dot(a, b)}.normalized();
            } else if (par >= 0 && mapTo_[par] >= 0) {
                qfix_[k] = qfix_[par];
            }
        }
        ok_ = mapped >= 20;
        return ok_;
    }

    bool ready() const { return ok_; }

    void evaluate(const Pose& pose, std::vector<Hela::Mat4>& outHelaPalette,
                  std::unordered_map<std::string, Hela::Mat4>* outBoneGlobals = nullptr) {
        size_t nb = parent_.size(), nm = pose.r.size();
        rm_.resize(nm);
        for (size_t j = 0; j < nm; j++) {
            int par = motoSkel_->joints[j].parent;
            rm_[j] = (j == 0 || par < 0) ? pose.r[j] : rm_[par] * pose.r[j];
        }
        palette_.assign(nb, Mat4{});
        rk_.resize(nb);
        pk_.resize(nb);
        outHelaPalette.resize(nb);
        if (outBoneGlobals) outBoneGlobals->clear();

        for (size_t k = 0; k < nb; k++) {
            int par = parent_[k], j = mapTo_[k];
            if (j < 0) {
                palette_[k] = par >= 0 ? palette_[par] : Mat4{};
                rk_[k] = par >= 0 ? rk_[par] * (quatConj(r0_[par]) * r0_[k]) : r0_[k];
                pk_[k] = par >= 0 ? pk_[par] + rk_[par].rotate(local_[k]) : p0_[k];
            } else {
                Quat D = rm_[j] * quatConj(mr0_[j]);
                Quat R = (D * qfix_[k] * r0_[k]).normalized();
                Vec3 P = (k == static_cast<size_t>(pelvis_) || par < 0 || mapTo_[par] < 0)
                    ? pose.t[hips_] * hipsScale_
                    : pk_[par] + rk_[par].rotate(local_[k]);
                rk_[k] = R;
                pk_[k] = P;
                palette_[k] = Mat4::translate(P) * Mat4::rotate(R) * inv_[k];
            }
            outHelaPalette[k] = palette_[k].toHela();
            if (outBoneGlobals && !names_[k].empty()) {
                (*outBoneGlobals)[names_[k]] = (Mat4::translate(pk_[k]) * Mat4::rotate(rk_[k])).toHela();
            }
        }
    }

    // Direct evaluation and blending with full-body or upper-body action animations (Roll, Box, Reload, Throw, etc.)
    void evaluateWithAction(const Pose& pose, const std::vector<Vec3>& actionPos, const std::vector<Quat>& actionRot,
                            float actionWeight, bool isUpperBodyOnly, std::vector<Hela::Mat4>& outHelaPalette,
                            std::unordered_map<std::string, Hela::Mat4>* outBoneGlobals = nullptr) {
        if (actionWeight <= 0.001f || actionPos.size() < parent_.size() || actionRot.size() < parent_.size()) {
            evaluate(pose, outHelaPalette, outBoneGlobals);
            return;
        }

        size_t nb = parent_.size(), nm = pose.r.size();
        rm_.resize(nm);
        for (size_t j = 0; j < nm; j++) {
            int par = motoSkel_->joints[j].parent;
            rm_[j] = (j == 0 || par < 0) ? pose.r[j] : rm_[par] * pose.r[j];
        }
        palette_.assign(nb, Mat4{});
        rk_.resize(nb);
        pk_.resize(nb);
        outHelaPalette.resize(nb);
        if (outBoneGlobals) outBoneGlobals->clear();

        const float w = Clamp(actionWeight, 0.0f, 1.0f);

        for (size_t k = 0; k < nb; k++) {
            int par = parent_[k], j = mapTo_[k];
            Quat baseR = r0_[k];
            Vec3 baseP = p0_[k];

            if (j < 0) {
                baseR = par >= 0 ? rk_[par] * (quatConj(r0_[par]) * r0_[k]) : r0_[k];
                baseP = par >= 0 ? pk_[par] + rk_[par].rotate(local_[k]) : p0_[k];
            } else {
                Quat D = rm_[j] * quatConj(mr0_[j]);
                baseR = (D * qfix_[k] * r0_[k]).normalized();
                baseP = (k == static_cast<size_t>(pelvis_) || par < 0 || mapTo_[par] < 0)
                    ? pose.t[hips_] * hipsScale_
                    : pk_[par] + rk_[par].rotate(local_[k]);
            }

            // Decide bone blend weight with cubic Hermite smoothstep for C1-continuous silky transitions
            float boneW = w;
            if (isUpperBodyOnly) {
                const std::string& bName = names_[k];
                bool isLower = (bName == "root" || bName == "pelvis" ||
                                bName.find("thigh") != std::string::npos ||
                                bName.find("calf") != std::string::npos ||
                                bName.find("foot") != std::string::npos ||
                                bName.find("ball") != std::string::npos ||
                                bName.find("ik_foot") != std::string::npos);
                if (isLower) boneW = 0.0f;
            }

            float smoothW = boneW * boneW * (3.0f - 2.0f * boneW);

            Quat finalR = (smoothW > 0.0005f) ? Slerp(baseR, actionRot[k], smoothW).normalized() : baseR;
            Vec3 finalP = baseP;
            if (smoothW > 0.0005f) {
                if (k == static_cast<size_t>(pelvis_) || par < 0) {
                    finalP = Lerp(baseP, actionPos[k], smoothW);
                } else {
                    finalP = pk_[par] + rk_[par].rotate(local_[k]);
                }
            } else {
                finalP = (k == static_cast<size_t>(pelvis_) || par < 0 || (j >= 0 && mapTo_[par] < 0))
                    ? baseP
                    : pk_[par] + rk_[par].rotate(local_[k]);
            }

            rk_[k] = finalR;
            pk_[k] = finalP;
            palette_[k] = Mat4::translate(finalP) * Mat4::rotate(finalR) * inv_[k];
            outHelaPalette[k] = palette_[k].toHela();
            if (outBoneGlobals && !names_[k].empty()) {
                (*outBoneGlobals)[names_[k]] = (Mat4::translate(finalP) * Mat4::rotate(finalR)).toHela();
            }
        }
    }

private:
    const Skeleton* motoSkel_ = nullptr;
    bool ok_ = false;
    int pelvis_ = -1, hips_ = -1;
    float hipsScale_ = 1.0f;
    std::vector<std::string> names_;
    std::vector<int> parent_, mapTo_;
    std::vector<Vec3> p0_, local_, mp0_, pk_;
    std::vector<Quat> r0_, qfix_, mr0_, rm_, rk_;
    std::vector<Mat4> inv_, palette_;
};

// ---------- Direct UE5 Mocap FBX Action Player ----------
// Pre-bakes mocap animations (boxing, climbing, sneaking, roll, reload, throw, etc.)
// into native Ember/Hela model-space coordinate frames with invariant bone lengths!
struct BakedBoneFrame {
    Vec3 pos;
    Quat rot;
};

struct BakedActionFrame {
    std::vector<BakedBoneFrame> bones;
};

class MannyActionAnimation {
public:
    std::string name;
    float duration = 1.0f;
    float fps = 30.0f;
    bool loop = false;
    bool isUpperBodyOnly = false;
    std::vector<BakedActionFrame> frames;

    static ufbx_scene* getOrLoadCachedScene(const std::string& filepath) {
        static std::unordered_map<std::string, ufbx_scene*> s_SceneCache;
        auto it = s_SceneCache.find(filepath);
        if (it != s_SceneCache.end()) return it->second;

        ufbx_load_opts opts = {};
        opts.generate_missing_normals = false;
        opts.ignore_embedded = true;
        opts.skip_skin_vertices = true;
        opts.skip_mesh_parts = true;
        opts.target_axes = ufbx_axes_right_handed_y_up;
        opts.target_unit_meters = 1.0f;

        ufbx_error err = {};
        ufbx_scene* sc = ufbx_load_file(filepath.c_str(), &opts, &err);
        if (sc) {
            s_SceneCache[filepath] = sc;
        }
        return sc;
    }

    static std::vector<std::string> listAnimationStacks(const char* filepath) {
        std::vector<std::string> result;
        if (!filepath) return result;
        ufbx_scene* scene = getOrLoadCachedScene(filepath);
        if (!scene) return result;
        result.reserve(scene->anim_stacks.count);
        for (size_t i = 0; i < scene->anim_stacks.count; ++i) {
            ufbx_anim_stack* st = scene->anim_stacks.data[i];
            if (!st || st->name.length == 0) continue;
            std::string raw(st->name.data, st->name.length);
            size_t bar = raw.find_last_of('|');
            if (bar != std::string::npos) raw = raw.substr(bar + 1);
            if (!raw.empty()) result.push_back(raw);
        }
        return result;
    }

    bool load(const char* fileSpec, const SkinnedModel& mannyModel) {
        if (!fileSpec || !fileSpec[0]) return false;

        std::string spec(fileSpec);
        std::string filepath = spec;
        std::string requestedStack;
        const size_t barPos = spec.find('|');
        const bool isMultiStackSpec = (barPos != std::string::npos);
        if (isMultiStackSpec) {
            filepath = spec.substr(0, barPos);
            requestedStack = spec.substr(barPos + 1);
        }

        ufbx_scene* scene = nullptr;
        bool ownsScene = false;
        if (isMultiStackSpec) {
            scene = getOrLoadCachedScene(filepath);
        } else {
            ufbx_load_opts opts = {};
            opts.generate_missing_normals = false;
            opts.ignore_embedded = true;
            opts.skip_skin_vertices = true;
            opts.skip_mesh_parts = true;
            opts.target_axes = ufbx_axes_right_handed_y_up;
            opts.target_unit_meters = 1.0f;
            ufbx_error err = {};
            scene = ufbx_load_file(filepath.c_str(), &opts, &err);
            ownsScene = true;
        }

        auto cleanupScene = [&]() {
            if (ownsScene && scene) {
                ufbx_free_scene(scene);
                scene = nullptr;
            }
        };

        if (!scene || scene->anim_stacks.count == 0) {
            cleanupScene();
            return false;
        }

        auto iequalsStr = [](const std::string& a, const std::string& b) {
            if (a.size() != b.size()) return false;
            for (size_t i = 0; i < a.size(); ++i) {
                if (std::tolower(static_cast<unsigned char>(a[i])) !=
                    std::tolower(static_cast<unsigned char>(b[i]))) {
                    return false;
                }
            }
            return true;
        };

        ufbx_anim* targetAnim = scene->anim;
        if (!requestedStack.empty()) {
            targetAnim = nullptr;
            for (size_t i = 0; i < scene->anim_stacks.count; ++i) {
                ufbx_anim_stack* st = scene->anim_stacks.data[i];
                if (!st || !st->anim) continue;
                std::string raw(st->name.data, st->name.length);
                std::string clean = raw;
                size_t b = clean.find_last_of('|');
                if (b != std::string::npos) clean = clean.substr(b + 1);
                if (clean == requestedStack || raw == requestedStack ||
                    iequalsStr(clean, requestedStack) || iequalsStr(raw, requestedStack)) {
                    targetAnim = st->anim;
                    name = clean;
                    break;
                }
            }
            if (!targetAnim) {
                cleanupScene();
                return false;
            }
        } else {
            name = std::filesystem::path(filepath).stem().string();
            if (!targetAnim && scene->anim_stacks.count > 0) {
                targetAnim = scene->anim_stacks.data[0]->anim;
            }
        }

        if (!targetAnim) {
            cleanupScene();
            return false;
        }

        double d = targetAnim->time_end - targetAnim->time_begin;
        duration = static_cast<float>(d > 1e-4 ? d : 1.0);

        std::string lowerName = name;
        std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        loop = (lowerName.find("loop") != std::string::npos ||
                lowerName.find("idle") != std::string::npos ||
                lowerName.find("sneak") != std::string::npos ||
                lowerName.find("climb") != std::string::npos ||
                lowerName.find("crouch_fwd") != std::string::npos ||
                lowerName.find("crawl_fwd") != std::string::npos ||
                lowerName.find("pistol_aim") != std::string::npos);

        // Upper body only actions allow simultaneous running / motion matching locomotion
        isUpperBodyOnly = (lowerName.find("reload") != std::string::npos ||
                           lowerName.find("throw") != std::string::npos ||
                           lowerName.find("punch") != std::string::npos ||
                           lowerName.find("box") != std::string::npos ||
                           lowerName.find("pistol_shoot") != std::string::npos ||
                           lowerName.find("pistol_aim") != std::string::npos ||
                           lowerName.find("spell_simple_shoot") != std::string::npos ||
                           lowerName.find("consume") != std::string::npos ||
                           lowerName.find("wave") != std::string::npos ||
                           lowerName.find("sword_block") != std::string::npos);

        // Map Manny's 89 bones to FBX nodes by name (case-insensitive fallback for Head <-> head)
        size_t nb = mannyModel.bones.size();
        std::vector<int> boneToNode(nb, -1);
        for (size_t b = 0; b < nb; ++b) {
            const std::string& bName = mannyModel.bones[b].name;
            for (size_t n = 0; n < scene->nodes.count; ++n) {
                ufbx_node* nd = scene->nodes.data[n];
                if (nd && nd->bone && bName == nd->name.data) {
                    boneToNode[b] = static_cast<int>(n);
                    break;
                }
            }
            if (boneToNode[b] < 0) {
                for (size_t n = 0; n < scene->nodes.count; ++n) {
                    ufbx_node* nd = scene->nodes.data[n];
                    if (!nd || nd->name.length == 0) continue;
                    std::string ndName(nd->name.data, nd->name.length);
                    if (iequalsStr(bName, ndName)) {
                        boneToNode[b] = static_cast<int>(n);
                        if (nd->bone) break;
                    }
                }
            }
        }

        // Auto-detect whether the FBX rest pose faces +Z (requiring 180-deg Y flip) or -Z (already aligned with Manny)
        bool flip180 = false;
        int upperArmLIdx = mannyModel.bone("upperarm_l");
        if (upperArmLIdx >= 0 && boneToNode[upperArmLIdx] >= 0) {
            ufbx_node* n = scene->nodes.data[boneToNode[upperArmLIdx]];
            ufbx_transform tr = ufbx_matrix_to_transform(&n->node_to_world);
            flip180 = (tr.translation.x > 0.0);
        }

        const ufbx_quat R180 = {0, 1, 0, 0};
        std::vector<Vec3> srcBindP(nb, Vec3{0, 0, 0});
        std::vector<Quat> srcBindR(nb, Quat{0, 0, 0, 1});
        for (size_t b = 0; b < nb; ++b) {
            int nodeIdx = boneToNode[b];
            if (nodeIdx >= 0) {
                ufbx_node* n = scene->nodes.data[nodeIdx];
                ufbx_transform tr = ufbx_matrix_to_transform(&n->node_to_world);
                if (flip180) {
                    srcBindP[b] = Vec3{-(float)tr.translation.x, (float)tr.translation.y, -(float)tr.translation.z};
                    ufbx_quat q = ufbx_quat_mul(R180, tr.rotation);
                    srcBindR[b] = Quat{(float)q.x, (float)q.y, (float)q.z, (float)q.w}.normalized();
                } else {
                    srcBindP[b] = Vec3{(float)tr.translation.x, (float)tr.translation.y, (float)tr.translation.z};
                    srcBindR[b] = Quat{(float)tr.rotation.x, (float)tr.rotation.y, (float)tr.rotation.z, (float)tr.rotation.w}.normalized();
                }
            } else {
                srcBindP[b] = mannyModel.bones[b].pos;
                srcBindR[b] = mannyModel.bones[b].rot;
            }
        }

        int pelvisIdx = mannyModel.bone("pelvis");
        bool useBindDelta = true;
        if (pelvisIdx >= 0 && boneToNode[pelvisIdx] >= 0) {
            const Quat& a = srcBindR[pelvisIdx];
            const Quat& b = mannyModel.bones[pelvisIdx].rot;
            float dot = std::abs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
            useBindDelta = (dot < 0.95f);
        }

        std::vector<Quat> qfix(nb, Quat{0, 0, 0, 1});
        if (useBindDelta) {
            static const char* kAimPairs[][2] = {
                {"clavicle_l", "upperarm_l"}, {"upperarm_l", "lowerarm_l"}, {"lowerarm_l", "hand_l"},
                {"clavicle_r", "upperarm_r"}, {"upperarm_r", "lowerarm_r"}, {"lowerarm_r", "hand_r"},
                {"thigh_l", "calf_l"}, {"calf_l", "foot_l"}, {"foot_l", "ball_l"},
                {"thigh_r", "calf_r"}, {"calf_r", "foot_r"}, {"foot_r", "ball_r"},
                {"pelvis", "spine_01"}, {"spine_01", "spine_02"}, {"spine_02", "spine_03"},
                {"spine_03", "neck_01"}, {"neck_01", "head"},
                {"index_01_l", "index_02_l"}, {"index_02_l", "index_03_l"},
                {"middle_01_l", "middle_02_l"}, {"middle_02_l", "middle_03_l"},
                {"ring_01_l", "ring_02_l"}, {"ring_02_l", "ring_03_l"},
                {"pinky_01_l", "pinky_02_l"}, {"pinky_02_l", "pinky_03_l"},
                {"thumb_01_l", "thumb_02_l"}, {"thumb_02_l", "thumb_03_l"},
                {"index_01_r", "index_02_r"}, {"index_02_r", "index_03_r"},
                {"middle_01_r", "middle_02_r"}, {"middle_02_r", "middle_03_r"},
                {"ring_01_r", "ring_02_r"}, {"ring_02_r", "ring_03_r"},
                {"pinky_01_r", "pinky_02_r"}, {"pinky_02_r", "pinky_03_r"},
                {"thumb_01_r", "thumb_02_r"}, {"thumb_02_r", "thumb_03_r"}
            };
            for (const auto& pair : kAimPairs) {
                int b0 = mannyModel.bone(pair[0]);
                int b1 = mannyModel.bone(pair[1]);
                if (b0 >= 0 && b1 >= 0 && boneToNode[b0] >= 0 && boneToNode[b1] >= 0) {
                    Vec3 dirManny = (mannyModel.bones[b1].pos - mannyModel.bones[b0].pos).normalized();
                    Vec3 dirSrc   = (srcBindP[b1] - srcBindP[b0]).normalized();
                    Vec3 ax = Cross(dirManny, dirSrc);
                    float dVal = Dot(dirManny, dirSrc);
                    if (dVal > -0.999f) {
                        qfix[b0] = Quat{ax.x, ax.y, ax.z, 1.0f + dVal}.normalized();
                    }
                }
            }
            static const char* kInheritQfix[][2] = {
                {"hand_l", "lowerarm_l"}, {"hand_r", "lowerarm_r"},
                {"head", "neck_01"}, {"ball_l", "foot_l"}, {"ball_r", "foot_r"},
                {"index_03_l", "index_02_l"}, {"middle_03_l", "middle_02_l"},
                {"ring_03_l", "ring_02_l"}, {"pinky_03_l", "pinky_02_l"}, {"thumb_03_l", "thumb_02_l"},
                {"index_03_r", "index_02_r"}, {"middle_03_r", "middle_02_r"},
                {"ring_03_r", "ring_02_r"}, {"pinky_03_r", "pinky_02_r"}, {"thumb_03_r", "thumb_02_r"}
            };
            for (const auto& inh : kInheritQfix) {
                int dst = mannyModel.bone(inh[0]);
                int src = mannyModel.bone(inh[1]);
                if (dst >= 0 && src >= 0) qfix[dst] = qfix[src];
            }
        }

        const float hipsScale = (pelvisIdx >= 0 && boneToNode[pelvisIdx] >= 0 && srcBindP[pelvisIdx].y > 0.1f)
            ? (mannyModel.bones[pelvisIdx].pos.y / srcBindP[pelvisIdx].y)
            : 1.0f;

        fps = 30.0f;
        int numFrames = std::max(2, static_cast<int>(std::ceil(duration * fps)) + 1);
        frames.resize(numFrames);

        Vec3 pelvisOriginXZ{0.0f, 0.0f, 0.0f};
        for (int f = 0; f < numFrames; ++f) {
            double t = targetAnim->time_begin + (static_cast<double>(f) / fps);
            if (t > targetAnim->time_end) t = targetAnim->time_end;
            ufbx_scene* eval_sc = ufbx_evaluate_scene(scene, targetAnim, t, nullptr, nullptr);
            if (!eval_sc) continue;

            frames[f].bones.resize(nb);
            for (size_t b = 0; b < nb; ++b) {
                int nodeIdx = boneToNode[b];
                int par = mannyModel.bones[b].parent;
                if (nodeIdx >= 0 && nodeIdx < static_cast<int>(eval_sc->nodes.count)) {
                    ufbx_node* n = eval_sc->nodes.data[nodeIdx];
                    ufbx_transform tr = ufbx_matrix_to_transform(&n->node_to_world);
                    Vec3 animP;
                    Quat animR;
                    if (flip180) {
                        animP = Vec3{-(float)tr.translation.x, (float)tr.translation.y, -(float)tr.translation.z};
                        ufbx_quat q = ufbx_quat_mul(R180, tr.rotation);
                        animR = Quat{(float)q.x, (float)q.y, (float)q.z, (float)q.w}.normalized();
                    } else {
                        animP = Vec3{(float)tr.translation.x, (float)tr.translation.y, (float)tr.translation.z};
                        animR = Quat{(float)tr.rotation.x, (float)tr.rotation.y, (float)tr.rotation.z, (float)tr.rotation.w}.normalized();
                    }

                    if (useBindDelta) {
                        Quat D = animR * quatConj(srcBindR[b]);
                        frames[f].bones[b].rot = (D * qfix[b] * mannyModel.bones[b].rot).normalized();
                    } else {
                        frames[f].bones[b].rot = animR;
                    }

                    if (static_cast<int>(b) == pelvisIdx) {
                        Vec3 scaledP = animP * hipsScale;
                        if (f == 0) {
                            pelvisOriginXZ = {scaledP.x, 0.0f, scaledP.z};
                        }
                        scaledP.x = Clamp(scaledP.x - pelvisOriginXZ.x, -0.45f, 0.45f);
                        scaledP.z = Clamp(scaledP.z - pelvisOriginXZ.z, -0.45f, 0.45f);
                        frames[f].bones[b].pos = scaledP;
                    } else if (useBindDelta && par >= 0) {
                        Vec3 localOff = quatConj(mannyModel.bones[par].rot).rotate(mannyModel.bones[b].pos - mannyModel.bones[par].pos);
                        frames[f].bones[b].pos = frames[f].bones[par].pos + frames[f].bones[par].rot.rotate(localOff);
                    } else {
                        frames[f].bones[b].pos = animP;
                    }
                } else {
                    if (par >= 0) {
                        frames[f].bones[b].rot = (frames[f].bones[par].rot * (quatConj(mannyModel.bones[par].rot) * mannyModel.bones[b].rot)).normalized();
                        Vec3 localOff = quatConj(mannyModel.bones[par].rot).rotate(mannyModel.bones[b].pos - mannyModel.bones[par].pos);
                        frames[f].bones[b].pos = frames[f].bones[par].pos + frames[f].bones[par].rot.rotate(localOff);
                    } else {
                        frames[f].bones[b].pos = mannyModel.bones[b].pos;
                        frames[f].bones[b].rot = mannyModel.bones[b].rot;
                    }
                }
            }
            ufbx_free_scene(eval_sc);
        }

        cleanupScene();
        return true;
    }

    void sample(float timeSeconds, const SkinnedModel& mannyModel,
                std::vector<Vec3>& outPos, std::vector<Quat>& outRot) const {
        size_t nb = mannyModel.bones.size();
        outPos.resize(nb);
        outRot.resize(nb);
        if (frames.empty()) {
            for (size_t b = 0; b < nb; ++b) {
                outPos[b] = mannyModel.bones[b].pos;
                outRot[b] = mannyModel.bones[b].rot;
            }
            return;
        }

        float t = timeSeconds;
        if (duration > 1e-4f) {
            if (loop) t = std::fmod(std::max(0.0f, t), duration);
            else t = std::clamp(t, 0.0f, duration);
        }
        float framePos = t * fps;
        int f0 = std::clamp(static_cast<int>(framePos), 0, static_cast<int>(frames.size()) - 1);
        int f1 = std::clamp(f0 + 1, 0, static_cast<int>(frames.size()) - 1);
        float frac = std::clamp(framePos - f0, 0.0f, 1.0f);

        const auto& b0 = frames[f0].bones;
        const auto& b1 = frames[f1].bones;
        for (size_t b = 0; b < nb; ++b) {
            outPos[b] = Lerp(b0[b].pos, b1[b].pos, frac);
            outRot[b] = Slerp(b0[b].rot, b1[b].rot, frac).normalized();
        }
    }
};

} // namespace Hela::Motorica
