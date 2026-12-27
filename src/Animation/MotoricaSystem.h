#pragma once
// =============================================================================
// HELA ENGINE - MOTORICA MOTION MATCHING & UE5 MANNY RETARGETING SYSTEM
// =============================================================================
// Direct integration of Ember Engine's MotionPack (.emp), SkinnedModel (.emm),
// MotionDatabase, MotionMatcher, Spring-Damper Inertializer, and MannyRetarget
// for the Motorica Motion Matching Dataset v1 + Unreal Engine 5 Manny.
// =============================================================================

#include "../Math/HelaMath.h"
#include "TraversalController.h"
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

    bool load(const char* path) { return loadOrAppend(path, false); }
    bool appendEMP(const char* path) { return loadOrAppend(path, true); }

private:
    bool loadOrAppend(const char* path, bool append) {
        FILE* f = std::fopen(path, "rb");
        if (!f) return false;
        auto rd = [&](void* p, size_t n) { return std::fread(p, 1, n, f) == n; };
        char magic[4];
        uint32_t nj = 0, nc = 0;
        bool ok = rd(magic, 4) && std::string(magic, 4) == "EMP1" && rd(&nj, 4) && nj > 1 && nj < 512;
        if (!ok) { std::fclose(f); return false; }

        if (append && nj != skeleton.joints.size()) {
            std::fclose(f);
            return false;
        }
        std::vector<Joint> parsedJoints(nj);
        for (auto& j : parsedJoints) {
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
        if (append) {
            for (uint32_t i = 0; i < nj; ++i) {
                if (parsedJoints[i].name != skeleton.joints[i].name) {
                    std::fclose(f);
                    return false;
                }
            }
        } else {
            skeleton.joints = std::move(parsedJoints);
            owned.clear();
            ptrs.clear();
        }
        rd(&nc, 4);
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
    // Contact-aware transition penalty: a candidate frame whose planted-foot
    // state disagrees with the current pose pays a surcharge on top of the
    // weighted pose/trajectory cost (kills support-foot pops and foot skating).
    float wContactMismatch = 1.25f;
    // Bounded playback-rate warping: scales cadence and root speed together so the
    // played clip tracks the requested speed without stretching the stride (feet
    // stay planted because stride length and step rate scale by the same factor).
    float warpMinRate = 0.85f;
    float warpMaxRate = 1.22f;
    float warpResponse = 6.0f;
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
    std::vector<unsigned char> clipIsTurn;        // idle turn-in-place clip (only wanted when yaw is off)
    std::vector<unsigned char> clipIsDynamicTurn; // moving turn / pivot / curve / breakout clip
    std::vector<unsigned char> clipIsStartStop;   // acceleration / deceleration / gait transition clip
    std::vector<unsigned char> clipIsStrafe;      // omnidirectional aim-strafe clip
    std::vector<float> clipAvgSpeed;    // average root speed of the clip (m/s)
    std::vector<float> clipForwardness; // how much the clip travels "forward" in its own yaw frame
    std::vector<float> clipStraightness; // net displacement / travelled path
    std::vector<Vec3> frameVel;         // per-frame local root velocity (m/s, XZ only)
    std::vector<float> frameSpeed;      // per-frame local root speed (m/s)
    std::vector<Vec3> frameFutureVel;   // local root velocity at +maxT horizon (for UE5 stop/pivot/start gating)
    std::vector<float> frameFutureSpeed; // local root speed at +maxT horizon (m/s)
    std::vector<float> frameFutureYaw;  // wrapped root yaw delta over +maxT horizon (rad)
    std::vector<unsigned char> frameContact; // per-frame foot contact bits: 1 = left planted, 2 = right planted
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
        clipIsDynamicTurn.assign(clips.size(), 0);
        clipIsStartStop.assign(clips.size(), 0);
        clipIsStrafe.assign(clips.size(), 0);
        clipAvgSpeed.assign(clips.size(), 0.0f);
        clipForwardness.assign(clips.size(), 0.0f);
        clipStraightness.assign(clips.size(), 0.0f);
        frameVel.clear();
        frameSpeed.clear();
        frameFutureVel.clear();
        frameFutureSpeed.clear();
        frameFutureYaw.clear();
        frameContact.clear();
        features.clear();
        velP.clear();
        velR.clear();
        dim = featureDim();
        size_t nj = sk.joints.size();
        std::vector<float> raw;
        float dt = 1.0f / cfg.sampleRate;

        for (int ci = 0; ci < static_cast<int>(clips.size()); ci++) {
            const AnimClip& clip = *clips[ci];
            int n = std::max(2, static_cast<int>(std::ceil(clip.duration * cfg.sampleRate)));
            float maxT = cfg.trajTimes.empty() ? 0.0f : cfg.trajTimes.back();
            int paddedCount = n + static_cast<int>(std::ceil(maxT * cfg.sampleRate)) + 2;
            std::vector<Pose> poses(paddedCount);
            std::vector<std::vector<Mat4>> globals(paddedCount);
            std::vector<Vec3> rootP(paddedCount);
            std::vector<float> rootYaw(paddedCount);
            Pose startPose = bindPose(sk), endPose = bindPose(sk);
            clip.sample(0.0f, startPose);
            clip.sample(clip.duration, endPose);
            const Vec3 cycleStart = startPose.t[cfg.rootJoint];
            const Vec3 cycleEnd = endPose.t[cfg.rootJoint];
            const float cycleYaw = wrapAngle(quatYaw(endPose.r[cfg.rootJoint]) - quatYaw(startPose.r[cfg.rootJoint]));
            const Quat cycleRot = Quat::fromAxisAngle({0, 1, 0}, cycleYaw);
            auto idx = [](int f) { return f + 1; };
            for (int f = -1; f < paddedCount - 1; f++) {
                int i = idx(f);
                float time = f * dt;
                int cycles = clip.loop ? static_cast<int>(std::floor(time / clip.duration)) : 0;
                float sampleTime = clip.loop ? time - cycles * clip.duration : Clamp(time, 0.0f, clip.duration);
                poses[i] = bindPose(sk);
                clip.sample(sampleTime, poses[i]);
                Vec3& p = poses[i].t[cfg.rootJoint];
                Quat& r = poses[i].r[cfg.rootJoint];
                // Loop cycles accumulate root displacement and heading, not a teleport back to frame zero.
                for (int k = 0; k < cycles; k++) {
                    p = cycleEnd + rotateY(p - cycleStart, cycleYaw);
                    r = (cycleRot * r).normalized();
                }
                for (int k = 0; k > cycles; k--) {
                    p = cycleStart + rotateY(p - cycleEnd, -cycleYaw);
                    r = (quatConj(cycleRot) * r).normalized();
                }
                computeSkinMatrices(sk, poses[i], &globals[i]);
                rootP[i] = p;
                rootYaw[i] = quatYaw(r);
            }
            int lastValid = clip.loop ? n - 1 : std::max(0, n - 1 - static_cast<int>(std::ceil(maxT * cfg.sampleRate)));

            // ---- Gait classification + root-motion statistics ----------------
            // Used to keep motion matching inside the gait the player asked for,
            // while unlocking dynamic turns, pivots, starts/stops, transitions, and strafes.
            {
                std::string lower = clip.name;
                std::transform(lower.begin(), lower.end(), lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                auto has = [&lower](const char* k) { return lower.find(k) != std::string::npos; };

                const bool isTurnInPlace = has("turn_in_place") || has("turninplace");
                const bool isStrafe = has("strafe");
                // "idle" as a substring would swallow transitions/run_to_idle. Starts and
                // stops stay in their own bucket so a steady walk cannot lock onto them.
                const bool isStartStop = has("startstop") || has("shuffle") || has("stop_") || has("_stop") ||
                                          has("/stop") || (lower.rfind("transitions/", 0) == 0);
                const bool isDynTurn = !isTurnInPlace &&
                    (has("turn") || has("pivot") || has("curve") || has("circle") || has("breakout") || has("spin"));

                int gait = 5;
                if (isStartStop) {
                    gait = 5;
                } else if (has("idle") || isTurnInPlace) {
                    gait = 0;
                } else if (lower.rfind("walking/", 0) == 0 || has("_to_walk")) {
                    gait = 1;
                } else if (lower.rfind("running/", 0) == 0 || has("walk_to_run") || has("sprint_to_run")) {
                    gait = 2;
                } else if (lower.rfind("sprinting/", 0) == 0 || has("_to_sprint")) {
                    gait = 3;
                }
                clipGait[ci] = gait;
                clipIsTurn[ci] = isTurnInPlace ? 1 : 0;
                clipIsDynamicTurn[ci] = isDynTurn ? 1 : 0;
                clipIsStartStop[ci] = isStartStop ? 1 : 0;
                clipIsStrafe[ci] = isStrafe ? 1 : 0;
            }
            {
                double path = 0.0;
                Vec3 prev = cycleStart;
                for (int f = 1; f < n; f++) {
                    Vec3 p = rootP[idx(f)];
                    Vec3 d = p - prev;
                    d.y = 0.0f;
                    path += d.length();
                    prev = p;
                }
                Vec3 tail = cycleEnd - prev;
                tail.y = 0.0f;
                path += tail.length();
                Vec3 net = rotateY(cycleEnd - cycleStart, -rootYaw[idx(0)]);
                net.y = 0.0f;
                const float netLen = net.length();
                const float dur = clip.duration;
                clipAvgSpeed[ci] = dur > 1e-4f ? static_cast<float>(path) / dur : 0.0f;
                clipStraightness[ci] = path > 1e-4 ? static_cast<float>(netLen / path) : 0.0f;
                clipForwardness[ci] = netLen > 1e-4f ? (-net.z / netLen) : 0.0f;
            }

            clipFirstFrame[ci] = static_cast<int>(frames.size());
            clipFrameCount[ci] = std::max(0, lastValid + 1);

            for (int f = 0; f <= lastValid; f++) {
                int fi = idx(f), fn = idx(f + 1), fp = idx(f - 1);
                float yaw = rootYaw[fi];
                Vec3 rp = rootP[fi];
                float span = clip.loop ? 2.0f * dt : Clamp((f + 1) * dt, 0.0f, clip.duration) - Clamp((f - 1) * dt, 0.0f, clip.duration);
                float invSpan = span > 1e-5f ? 1.0f / span : 0.0f;
                auto local = [&](const Vec3& worldP) { return rotateY(worldP - rp, -yaw); };
                auto gp = [&](int frame, int j) { return jointPos(globals[frame][j]); };
                std::vector<float> v;
                v.reserve(dim);
                auto push3 = [&](const Vec3& a) { v.push_back(a.x); v.push_back(a.y); v.push_back(a.z); };
                push3(local(gp(fi, cfg.leftFoot)));
                push3(local(gp(fi, cfg.rightFoot)));
                auto velOf = [&](int j) {
                    Vec3 d = gp(fn, j) - gp(fp, j);
                    return rotateY(d * invSpan, -yaw);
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
                Vec3 rootVel = rotateY((rootP[fn] - rootP[fp]) * invSpan, -yaw);
                rootVel.y = 0.0f;
                frameVel.push_back(rootVel);
                frameSpeed.push_back(rootVel.length());
                {
                    // Baked UE5 Pose-Search future horizon kinematics (+maxT) so stops, starts,
                    // 90/180-deg pivots, and gait transitions are gated by WHERE the clip goes,
                    // never falsely rejected by instantaneous incoming momentum!
                    const int futSteps = std::max(1, static_cast<int>(std::round(maxT * cfg.sampleRate)));
                    const int fFut  = std::clamp(idx(f + futSteps), 0, paddedCount - 1);
                    const int fFutN = std::clamp(idx(f + futSteps + 1), 0, paddedCount - 1);
                    const int fFutP = std::clamp(idx(f + futSteps - 1), 0, paddedCount - 1);
                    const float futSpan = clip.loop
                        ? 2.0f * dt
                        : (Clamp((f + futSteps + 1) * dt, 0.0f, clip.duration) -
                           Clamp((f + futSteps - 1) * dt, 0.0f, clip.duration));
                    const float invFutSpan = futSpan > 1e-5f ? 1.0f / futSpan : 0.0f;
                    Vec3 futVel = rotateY((rootP[fFutN] - rootP[fFutP]) * invFutSpan, -yaw);
                    futVel.y = 0.0f;
                    frameFutureVel.push_back(futVel);
                    frameFutureSpeed.push_back(futVel.length());
                    frameFutureYaw.push_back(wrapAngle(rootYaw[fFut] - yaw));
                }
                {
                    // Baked foot-contact state for contact-aware transition penalties.
                    // Uses the exact same predicate as the runtime query pose.
                    const Vec3 flp = local(gp(fi, cfg.leftFoot)), frp = local(gp(fi, cfg.rightFoot));
                    const Vec3 flv = velOf(cfg.leftFoot), frv = velOf(cfg.rightFoot);
                    auto planted = [](const Vec3& p, const Vec3& v) {
                        return (p.y < 0.14f && v.lengthSq() < 1.44f) ? 1u : 0u;
                    };
                    frameContact.push_back(static_cast<unsigned char>(planted(flp, flv) | (planted(frp, frv) << 1)));
                }
                std::vector<Vec3> vp(nj), vr(nj);
                for (size_t j = 0; j < nj; j++) {
                    vp[j] = (poses[fn].t[j] - poses[fp].t[j]) * invSpan;
                    vr[j] = quatToRotVec(poses[fn].r[j] * quatConj(poses[fp].r[j])) * invSpan;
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
        return search(q, std::forward<Skip>(skip), bestCostOut, [](int) { return 0.0f; });
    }

    // Extra-cost variant: the caller supplies a non-negative per-frame surcharge
    // (e.g. contact mismatch). The AABB lower bound stays admissible because the
    // surcharge is >= 0, so block pruning remains correct.
    template <typename Skip, typename Extra>
    int search(const std::vector<float>& q, Skip&& skip, float& bestCostOut, Extra&& extra) const {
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
                float c = cost(q, i) + extra(static_cast<int>(i));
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

    // UE5 Pose-Search Intent Gate: evaluates candidate frames using BOTH instantaneous
    // momentum and baked future (+0.6s) trajectory kinematics so starts, plant-and-stops,
    // 90/180-deg pivots, gait transitions, and 8-way strafes all pass cleanly without thrashing.
    bool acceptsGait(int frame, float desiredSpeed, const Vec3& desiredLocalVel, float yawError = 0.0f, bool isGaitTransition = false, bool isBraking = false) const {
        if (frame < 0 || frame >= static_cast<int>(frames.size())) return false;
        if (frame >= static_cast<int>(frameSpeed.size())) return false;
        const int want = desiredGait(desiredSpeed);
        const int clip = frames[frame].clip;
        const int gait = gaitOfClip(clip);
        const float fs = frameSpeed[frame];
        const float futS = (frame < static_cast<int>(frameFutureSpeed.size())) ? frameFutureSpeed[frame] : fs;
        const Vec3  futV = (frame < static_cast<int>(frameFutureVel.size()))   ? frameFutureVel[frame]   : frameVel[frame];

        const bool isStrafeClip    = (clip >= 0 && clip < static_cast<int>(clipIsStrafe.size()) && clipIsStrafe[clip] != 0);
        const bool isDynTurnClip   = (clip >= 0 && clip < static_cast<int>(clipIsDynamicTurn.size()) && clipIsDynamicTurn[clip] != 0);
        const bool isStartStopClip = (clip >= 0 && clip < static_cast<int>(clipIsStartStop.size()) && clipIsStartStop[clip] != 0);
        const bool isBridgeClip    = (gait == 5) || isStartStopClip || isDynTurnClip;
        const bool wantsSharpTurn  = std::abs(yawError) >= 0.52f;

        if (want == 0) {
            if (gait == 0 && fs < 0.50f) {
                if (clip >= 0 && clip < static_cast<int>(clipIsTurn.size()) && clipIsTurn[clip] &&
                    std::abs(yawError) < 0.42f) {
                    return false;
                }
                return true;
            }
            // Plant-and-stop clip: allow full Run/Sprint/Walk deceleration entry frames
            // as long as the clip actually brakes toward standstill over the future horizon!
            if (isBraking && isBridgeClip) {
                if ((futS < 1.25f && futS <= fs + 0.12f && fs < 6.80f) ||
                    (fs < 1.50f && futS <= fs + 0.15f)) {
                    return true;
                }
            }
            return false;
        }

        const float dl = std::sqrt(desiredLocalVel.x * desiredLocalVel.x + desiredLocalVel.z * desiredLocalVel.z);
        const Vec3 ddir = (dl > 0.05f) ? (desiredLocalVel / dl) : Vec3{0.0f, 0.0f, -1.0f};
        const bool wantsStrafe = (dl > 0.05f) && (ddir.z > -0.78f);

        // Allow authentic mocap gait-transition / breakout clips during acceleration/downshift,
        // provided their +0.6s future speed genuinely reaches the target gait band (blocks shuffle traps!).
        const bool validTransitionBridge = isGaitTransition && isBridgeClip && !isStrafeClip &&
                                           (futS >= desiredSpeed * 0.62f && futS <= desiredSpeed * 1.48f + 0.35f);
        const bool allowBridge = isBraking || wantsSharpTurn || validTransitionBridge;

        if (gait != want) {
            if (!(allowBridge && isBridgeClip)) return false;
        } else {
            if (!wantsStrafe && isStrafeClip) return false;
            if (!wantsSharpTurn && !wantsStrafe && isDynTurnClip) return false;
            if (!allowBridge && isStartStopClip) return false;
        }

        const bool looseSpeed = allowBridge && isBridgeClip;
        if (wantsSharpTurn) {
            // Pivot apexes briefly drop instantaneous root speed as the plant foot absorbs momentum;
            // require either current or +0.6s exit speed to sustain locomotion.
            const float peakWindowSpeed = std::max(fs, futS);
            if (peakWindowSpeed < desiredSpeed * 0.32f || fs > desiredSpeed * 2.10f + 1.40f) return false;
        } else {
            const float minSpeed = looseSpeed ? 0.0f : (desiredSpeed * 0.48f);
            const float maxSpeed = looseSpeed ? (desiredSpeed * 2.60f + 1.80f) : (desiredSpeed * 1.68f + 0.45f);
            if (fs < minSpeed || fs > maxSpeed) return false;
        }

        if (dl > 0.05f) {
            const Vec3 fdir   = (fs > 0.20f)   ? (frameVel[frame] / fs) : ddir;
            const Vec3 futDir = (futS > 0.20f) ? (futV / futS)          : fdir;
            if (wantsSharpTurn) {
                // Critical fix for 90/135/180-deg pivots: at the plant frame, instantaneous velocity fdir
                // still carries incoming momentum (Dot <= 0), while future velocity futDir exits along ddir!
                if (Dot(futDir, ddir) < 0.22f && Dot(fdir, ddir) < 0.25f) return false;
            } else if (fs > 0.20f) {
                const float minDot = looseSpeed ? 0.15f : (wantsStrafe ? 0.65f : 0.80f);
                if (Dot(fdir, ddir) < minDot && Dot(futDir, ddir) < minDot) return false;
            }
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
    out.localPos.reserve(times.size());
    out.localDir.reserve(times.size());
    const float response = std::max(velResponse, 1e-5f);
    const float yawDelta = wrapAngle(desiredYaw - yaw);
    for (float t : times) {
        float integral = -std::expm1(-response * t) / response;
        Vec3 p = desiredVel * t + (vel - desiredVel) * integral;
        float turn = yawDelta * -std::expm1(-turnResponse * t);
        out.localPos.push_back(rotateY(p, -yaw));
        out.localDir.push_back(yawForward(turn));
    }
    return out;
}

class Inertializer {
public:
    float halflife = 0.18f;
    void init(size_t nj) { oP.assign(nj, {}); vP.assign(nj, {}); oR.assign(nj, {}); vR.assign(nj, {}); }
    void transition(const Pose& shown, const std::vector<Vec3>& shownVelP, const std::vector<Vec3>& shownVelR,
                    const Pose& target, const std::vector<Vec3>& tgtVelP, const std::vector<Vec3>& tgtVelR) {
        auto clampVec = [](Vec3 v, float maxLen) {
            const float lSq = v.lengthSq();
            return (lSq > maxLen * maxLen) ? (v * (maxLen / std::sqrt(lSq))) : v;
        };
        for (size_t j = 0; j < oP.size(); j++) {
            oP[j] = clampVec(shown.t[j] - target.t[j], 0.55f);
            vP[j] = clampVec(shownVelP[j] - tgtVelP[j], 3.80f);
            oR[j] = quatToRotVec(shown.r[j] * quatConj(target.r[j]));
            vR[j] = clampVec(shownVelR[j] - tgtVelR[j], 14.0f);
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
    float lastWarpRate = 1.0f; // effective playback-rate warp applied to the current clip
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
        prevDesiredYaw_ = yaw;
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
        const int curFrameIdx = db->frameIndexFor(currentClip, currentTime);
        const bool curIsLoop = (currentClip >= 0 && currentClip < static_cast<int>(db->clips.size()) && db->clips[currentClip]->loop);
        const bool curIsBridge = (curGait == 5) ||
            (currentClip >= 0 && currentClip < static_cast<int>(db->clipIsStartStop.size()) && db->clipIsStartStop[currentClip] != 0);
        const bool curIsTurnInPlace =
            (currentClip >= 0 && currentClip < static_cast<int>(db->clipIsTurn.size()) && db->clipIsTurn[currentClip] != 0);

        const float carriedSpeed = smoothedVel_.length();
        const bool isBraking = (wantGait == 0)
            ? (carriedSpeed > 0.55f)
            : (carriedSpeed > 0.85f && desiredSpeed < carriedSpeed * 0.70f);

        const bool nearNonLoopEnd = db->isNearNonLoopEnd(currentClip, currentTime);
        const float yawError = wrapAngle(desiredYaw - yaw);
        const Vec3 desiredLocalVel = rotateY(desiredVel, -yaw);

        // Recognize active mocap stop / transition / pivot bridge clips so gaitMismatch (gait=5 != wantGait)
        // NEVER triggers 60Hz transition thrashing while a stop or transition clip is doing its job!
        bool activeBridgePlaying = false;
        if (curIsBridge && !nearNonLoopEnd && curFrameIdx >= 0) {
            const float curFS   = (curFrameIdx < static_cast<int>(db->frameSpeed.size())) ? db->frameSpeed[curFrameIdx] : 0.0f;
            const float curFutS = (curFrameIdx < static_cast<int>(db->frameFutureSpeed.size())) ? db->frameFutureSpeed[curFrameIdx] : curFS;
            if (wantGait == 0) {
                // Keep playing the plant-and-stop clip smoothly until root speed settles near zero,
                // then perform ONE clean inertialized handoff to Idle_Loop!
                activeBridgePlaying = (curFutS < 1.25f) && (curFS > 0.22f || carriedSpeed > 0.30f);
            } else {
                // Stay in the authentic gait-transition clip until its baked future speed leaves
                // the requested gait band or the clip nears its end. (No arbitrary 0.5 s cutoff:
                // long transitions were being cut short and forcing a bridge-chain every 0.5 s.)
                activeBridgePlaying = (curFutS >= desiredSpeed * 0.60f && curFutS <= desiredSpeed * 1.50f + 0.35f);
            }
        }

        const bool gaitMismatch = (curGait != wantGait) && !activeBridgePlaying;
        const float intentDelta = (desiredVel - prevDesiredVel_).length();
        const float yawIntentDelta = std::abs(wrapAngle(desiredYaw - prevDesiredYaw_));
        const bool suddenIntentChange = ((intentDelta > 1.35f || (desiredSpeed > 0.5f && yawIntentDelta > 0.72f)) &&
                                         sinceTransition_ >= 0.15f);
        prevDesiredVel_ = Lerp(prevDesiredVel_, desiredVel, Clamp(dt * 12.0f, 0.0f, 1.0f));
        prevDesiredYaw_ = wrapAngle(prevDesiredYaw_ + wrapAngle(desiredYaw - prevDesiredYaw_) * Clamp(dt * 12.0f, 0.0f, 1.0f));

        // UE5 Loop Stability: stay locked on continuous mocap loops when gait, speed, and heading already match!
        const bool calmIdleLock = (wantGait == 0 && curGait == 0 && curIsLoop && !isBraking &&
                                   std::abs(yawError) < 0.42f && !forceTransition_);
        bool steadyLoopLock = false;
        if (!forceTransition_ && wantGait > 0 && curGait == wantGait && curIsLoop &&
            !isBraking && !suddenIntentChange && std::abs(yawError) < 0.28f &&
            sinceTransition_ >= 0.24f && curFrameIdx >= 0 && desiredSpeed > 0.20f) {
            const Vec3 curFV = db->frameVel[curFrameIdx];
            const float curFS = db->frameSpeed[curFrameIdx];
            const float avgS = db->clipAvgSpeed[currentClip];
            const Vec3 ddir = desiredLocalVel / desiredSpeed;
            if (curFS > 0.20f && Dot(curFV / curFS, ddir) > 0.88f &&
                std::abs(avgS - desiredSpeed) < desiredSpeed * 0.36f + 0.25f) {
                steadyLoopLock = true;
            }
        }

        const bool cooldownReady = forceTransition_ || nearNonLoopEnd || gaitMismatch ||
                                   (isBraking && !activeBridgePlaying && sinceTransition_ >= 0.10f) ||
                                   (sinceTransition_ >= 0.18f);
        if (calmIdleLock || steadyLoopLock) {
            sinceSearch_ = 0.0f;
        } else if (cooldownReady && (sinceSearch_ >= cfg.searchInterval || nearNonLoopEnd || suddenIntentChange || gaitMismatch || (isBraking && !activeBridgePlaying))) {
            sinceSearch_ = 0.0f;

            // Pose and trajectory features share the current character-local frame.
            lastTraj = predictTrajectory(smoothedVel_, yaw, desiredVel, desiredYaw, cfg.trajTimes, velResponse, turnResponse);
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

            auto planted = [](const Vec3& p, const Vec3& v) {
                return p.y < 0.14f && v.lengthSq() < 1.44f;
            };
            const unsigned char curContact = static_cast<unsigned char>(
                (prevValid_ && planted(footLocal_[0], footVel_[0]) ? 1 : 0) |
                (prevValid_ && planted(footLocal_[1], footVel_[1]) ? 2 : 0));
            const Vec3 curLocalRootVel = rotateY(smoothedVel_, -yaw);
            const bool checkMomentum = prevValid_ && (isBraking || std::abs(yawError) >= 0.52f);

            auto extraPenalty = [&](int i) -> float {
                const unsigned char c = (i >= 0 && i < static_cast<int>(db->frameContact.size()))
                    ? db->frameContact[i] : static_cast<unsigned char>(0);
                float pen = 0.0f;
                if ((c & 1u) != (curContact & 1u)) pen += cfg.wContactMismatch;
                if ((c & 2u) != (curContact & 2u)) pen += cfg.wContactMismatch;
                // Incoming momentum matching for stops & 90/180 pivots: ensures we enter at the
                // authentic plant/deceleration frame rather than skipping ahead to the exit stride!
                if (checkMomentum && i >= 0 && i < static_cast<int>(db->frameVel.size())) {
                    const Vec3 dv = db->frameVel[i] - curLocalRootVel;
                    pen += 0.16f * (dv.x * dv.x + dv.z * dv.z);
                }
                // Authentic TLOU2 Plant-and-Stop: when braking from a run/sprint, strongly penalize
                // snapping straight to static Idle_Loop so a real deceleration/stop clip wins!
                if (wantGait == 0 && isBraking && carriedSpeed > 0.90f &&
                    i >= 0 && i < static_cast<int>(db->frames.size())) {
                    if (db->gaitOfClip(db->frames[i].clip) == 0) {
                        pen += 2.25f;
                    }
                }
                return pen;
            };

            const bool curValidForIntent = (curFrameIdx >= 0 && !nearNonLoopEnd) &&
                (activeBridgePlaying || db->acceptsGait(curFrameIdx, desiredSpeed, desiredLocalVel, yawError, false, isBraking));
            float curCost = curValidForIntent
                ? (db->cost(q, static_cast<size_t>(curFrameIdx)) + extraPenalty(curFrameIdx))
                : std::numeric_limits<float>::max();

            float bestCost = 0.0f;
            int best = db->search(q, [&](int i) {
                const DBFrame& f = db->frames[i];
                if (f.clip == currentClip && std::abs(f.time - currentTime) < cfg.ignoreRangeSec) return true;
                if (db->isNearNonLoopEnd(f.clip, f.time)) return true;
                // Never chain one transition/bridge clip straight into another. Once the
                // matcher is already on a bridge, the next cut must land on a steady clip of
                // the desired gait (or Idle when braking); this prevents transition thrashing
                // on long run->sprint / sprint->stop handoffs.
                const bool allowBridge = !curIsBridge;
                if (!db->acceptsGait(i, desiredSpeed, desiredLocalVel, yawError,
                                     (gaitMismatch || suddenIntentChange) && allowBridge,
                                     isBraking && allowBridge)) return true;
                return false;
            }, bestCost, extraPenalty);
            lastMatchCost = bestCost;

            // UE5 Continuing-Pose Cost Bias: favor staying on the natural mocap timeline unless a candidate
            // genuinely improves trajectory/pose fidelity beyond hysteresis margin.
            float margin = cfg.transitionMargin;
            if (!nearNonLoopEnd && !suddenIntentChange && !gaitMismatch) {
                margin += activeBridgePlaying ? 0.55f : 0.38f;
            }
            if (!nearNonLoopEnd && !suddenIntentChange && !gaitMismatch && sinceTransition_ < cfg.inertHalflife * 1.8f) {
                margin *= 2.4f;
            }

            if (best >= 0 && (forceTransition_ || nearNonLoopEnd || gaitMismatch || bestCost + margin < curCost)) {
                startTransition(best);
                forceTransition_ = false;
                db->breakdownCost(q, static_cast<size_t>(best), lastPoseCost, lastTrajCost);
            } else if (curFrameIdx >= 0) {
                if (forceTransition_) {
                    startTransition(curFrameIdx);
                    forceTransition_ = false;
                }
                db->breakdownCost(q, static_cast<size_t>(curFrameIdx), lastPoseCost, lastTrajCost);
            }
        }

        // ---- Bounded speed/stride warping -------------------------------------
        {
            int wf = db->frameIndexFor(currentClip, currentTime);
            float clipSpeed = (wf >= 0 && wf < static_cast<int>(db->frameSpeed.size())) ? db->frameSpeed[wf] : 0.0f;
            if (clipSpeed < 0.25f && currentClip >= 0 && currentClip < static_cast<int>(db->clipAvgSpeed.size())) {
                clipSpeed = db->clipAvgSpeed[currentClip];
            }
            const bool stopOrTurnBridge =
                (currentClip >= 0 && currentClip < static_cast<int>(db->clipIsStartStop.size()) && db->clipIsStartStop[currentClip] != 0) ||
                (currentClip >= 0 && currentClip < static_cast<int>(db->clipIsTurn.size()) && db->clipIsTurn[currentClip] != 0) ||
                db->gaitOfClip(currentClip) == 5;
            float minRate = cfg.warpMinRate;
            if (!stopOrTurnBridge && clipSpeed > 0.25f && desiredSpeed < clipSpeed * 0.75f) {
                minRate = (desiredSpeed < cfg.idleSpeedThreshold) ? 0.0f : std::min(minRate, 0.50f);
            }
            const float targetRate = stopOrTurnBridge ? 1.0f
                : ((clipSpeed > 0.25f) ? Clamp(desiredSpeed / clipSpeed, minRate, cfg.warpMaxRate) : 1.0f);
            warpRate_ = Lerp(warpRate_, targetRate, -std::expm1(-dt * cfg.warpResponse));
            lastWarpRate = warpRate_;
        }

        const AnimClip* clip = db->clips[currentClip];
        float t0 = currentTime, t1 = currentTime + dt * warpRate_;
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

        // Mocap-first heading alignment:
        // - During mocap pivot/turn clips, authored root rotation in applyRoot() drives the turn;
        //   only apply light residual alignment so planted feet never spin on the floor.
        // - During steady/curved locomotion, constant-rate exponential steering guarantees exact
        //   frame-rate independence across 30/60/120/240 Hz.
        if (desiredVel.lengthSq() > 0.05f) {
            const float yawErr = wrapAngle(desiredYaw - yaw);
            const float absErr = std::abs(yawErr);
            const bool turnClip =
                (currentClip >= 0 && currentClip < static_cast<int>(db->clipIsDynamicTurn.size()) && db->clipIsDynamicTurn[currentClip] != 0) ||
                curIsTurnInPlace;
            float steerRate = 4.6f;
            if (turnClip) {
                steerRate = 1.4f;
            } else if (absErr > 1.05f) {
                steerRate = 2.6f;
            }
            yaw = wrapAngle(yaw + yawErr * -std::expm1(-dt * steerRate));
        } else if (curIsTurnInPlace) {
            const float yawErr = wrapAngle(desiredYaw - yaw);
            yaw = wrapAngle(yaw + yawErr * -std::expm1(-dt * 2.2f));
        }

        Pose target = bindPose(*skeleton);
        clip->sample(currentTime, target);
        neutralizeRoot(target);
        db->sampleClipVelocities(currentClip, currentTime, tVP_, tVR_);

        float blendDt = dt;
        if (wrappedLoop) {
            // Blend the actual seam poses; the previous rendered frame is not the loop endpoint.
            Pose endPose = bindPose(*skeleton);
            clip->sample(clip->duration, endPose);
            neutralizeRoot(endPose);
            db->sampleClipVelocities(currentClip, clip->duration, tVP_, tVR_);
            inert_.apply(clip->duration - t0, endPose, outVP_, outVR_, tVP_, tVR_, static_cast<size_t>(cfg.rootJoint) + 1);
            Pose startPose = bindPose(*skeleton);
            clip->sample(0.0f, startPose);
            neutralizeRoot(startPose);
            db->sampleClipVelocities(currentClip, 0.0f, tVP_, tVR_);
            inert_.transition(endPose, outVP_, outVR_, startPose, tVP_, tVR_);
            db->sampleClipVelocities(currentClip, currentTime, tVP_, tVR_);
            blendDt = currentTime;
        }
        pose = target;
        inert_.apply(blendDt, pose, outVP_, outVR_, tVP_, tVR_, static_cast<size_t>(db->cfg.rootJoint) + 1);

        // Compute query features from clean target pose blended with inertialized pose to prevent blend-velocity feedback loops
        Pose featurePose = blend(target, pose, 0.35f);
        std::vector<Mat4> g;
        computeSkinMatrices(*skeleton, featurePose, &g);
        Vec3 fl[2] = {jointPos(g[db->cfg.leftFoot]), jointPos(g[db->cfg.rightFoot])};
        Vec3 hip = jointPos(g[db->cfg.hipJoint]);
        Vec3 wf[2] = {position + rotateY(fl[0], yaw), position + rotateY(fl[1], yaw)};
        Vec3 wh = position + rotateY(hip, yaw);
        if (prevValid_ && dt > 1e-5f) {
            float vSmooth = -std::expm1(-dt * 18.0f);
            for (int i = 0; i < 2; i++) {
                Vec3 rawFV = rotateY((wf[i] - prevWorldFoot_[i]) / dt, -yaw);
                footVel_[i] = Lerp(rotateY(footVel_[i], prevYaw_ - yaw), rawFV, vSmooth);
            }
            Vec3 rawHV = rotateY((wh - prevWorldHip_) / dt, -yaw);
            hipVel_ = Lerp(rotateY(hipVel_, prevYaw_ - yaw), rawHV, vSmooth);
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
        smoothedVel_ = Lerp(smoothedVel_, velocity_, -std::expm1(-dt * 14.0f));
        prevPos_ = position;
        prevYaw_ = yaw;
    }

    void setPosition(const Vec3& p) {
        Vec3 diff = p - position;
        position = p;
        prevPos_ += diff;
        prevWorldFoot_[0] += diff;
        prevWorldFoot_[1] += diff;
        prevWorldHip_ += diff;
    }

    void resetVelocity() {
        velocity_ = {};
        smoothedVel_ = {};
        prevDesiredVel_ = {};
        footVel_[0] = {};
        footVel_[1] = {};
        hipVel_ = {};
        sinceSearch_ = 1e9f;
        forceTransition_ = true;
    }

    const Vec3& footLocal(int i) const { return footLocal_[i]; }
    const Vec3& footVel(int i) const { return footVel_[i]; }
    const AnimClip& currentClipRef() const { return *db->clips[currentClip]; }

    // Capture exact rendered pose at jump launch so bunny-hops / mid-recovery jumps have C1/C2 continuity
    void onTakeoff(const Pose& currentRenderPose) {
        if (!db || !skeleton || currentRenderPose.t.size() != pose.t.size()) return;
        pose = currentRenderPose;
        neutralizeRoot(pose);
    }

    // Hand off the exact airborne Ground-Reach pose into the 89-bone second-order Spring-Damper Inertializer
    // upon touchdown, pose-matching the character's actual landing foot stagger into the database so Frame N+1 never snaps!
    void onLanded(const Pose& touchdownPose, const Vec3& postLandDesiredVel = {}, float impactSpeed = 5.0f) {
        if (!db || !skeleton || touchdownPose.t.size() != pose.t.size()) return;
        pose = touchdownPose;
        neutralizeRoot(pose);
        std::fill(outVP_.begin(), outVP_.end(), Vec3{});
        std::fill(outVR_.begin(), outVR_.end(), Vec3{});

        // Carry damped downward pelvis momentum into the Inertializer so impact feels weighty from Frame 0
        if (db->cfg.hipJoint >= 0 && db->cfg.hipJoint < static_cast<int>(outVP_.size())) {
            outVP_[db->cfg.hipJoint].y = -Clamp(impactSpeed * 0.14f, 0.22f, 0.95f);
        }

        // Measure actual touchdown foot stagger in character-local space for nearest-frame matching
        std::vector<Mat4> touchGlobals;
        computeSkinMatrices(*skeleton, pose, &touchGlobals);
        const Vec3 touchFL = (db->cfg.leftFoot >= 0 && db->cfg.leftFoot < static_cast<int>(touchGlobals.size()))
            ? jointPos(touchGlobals[db->cfg.leftFoot]) : footLocal_[0];
        const Vec3 touchFR = (db->cfg.rightFoot >= 0 && db->cfg.rightFoot < static_cast<int>(touchGlobals.size()))
            ? jointPos(touchGlobals[db->cfg.rightFoot]) : footLocal_[1];

        const float desSpd = std::sqrt(postLandDesiredVel.x * postLandDesiredVel.x + postLandDesiredVel.z * postLandDesiredVel.z);
        const int wantGait = db->desiredGait(desSpd);

        // Pose-match landing frame across clips of the desired gait so lead/trail feet align with zero hip flip
        int bestFrame = -1;
        float bestScore = 1e30f;
        const int dim = db->dim;
        for (size_t fi = 0; fi < db->frames.size(); ++fi) {
            const int ci = db->frames[fi].clip;
            if (ci < 0 || ci >= static_cast<int>(db->clips.size()) || !db->clips[ci]) continue;
            if (db->gaitOfClip(ci) != wantGait) continue;
            if (wantGait > 0) {
                if (ci < static_cast<int>(db->clipIsDynamicTurn.size()) && db->clipIsDynamicTurn[ci] != 0) continue;
                if (ci < static_cast<int>(db->clipIsStartStop.size()) && db->clipIsStartStop[ci] != 0) continue;
                if (ci < static_cast<int>(db->clipStraightness.size()) && db->clipStraightness[ci] <= 0.85f) continue;
            }
            const float* f = &db->features[fi * dim];
            const Vec3 dbFL{
                f[0] * db->scale[0] + db->mean[0],
                f[1] * db->scale[1] + db->mean[1],
                f[2] * db->scale[2] + db->mean[2]
            };
            const Vec3 dbFR{
                f[3] * db->scale[3] + db->mean[3],
                f[4] * db->scale[4] + db->mean[4],
                f[5] * db->scale[5] + db->mean[5]
            };
            const Vec3 dL = dbFL - touchFL;
            const Vec3 dR = dbFR - touchFR;
            // Weight fore-aft (Z) and lateral (X) foot stagger strongly so landing lead foot stays consistent
            float score = (dL.x * dL.x + dL.z * dL.z * 2.2f + dL.y * dL.y * 0.6f)
                        + (dR.x * dR.x + dR.z * dR.z * 2.2f + dR.y * dR.y * 0.6f);
            if (wantGait > 0 && fi < db->frameSpeed.size()) {
                const float sd = db->frameSpeed[fi] - desSpd;
                score += sd * sd * 0.12f;
            }
            if (score < bestScore) {
                bestScore = score;
                bestFrame = static_cast<int>(fi);
            }
        }

        if (bestFrame >= 0) {
            currentClip = db->frames[bestFrame].clip;
            currentTime = db->frames[bestFrame].time;
        } else if (currentClip < 0 || currentClip >= static_cast<int>(db->clips.size()) ||
                   db->gaitOfClip(currentClip) != wantGait) {
            for (size_t ci = 0; ci < db->clips.size(); ++ci) {
                if (!db->clips[ci]) continue;
                if (db->gaitOfClip(static_cast<int>(ci)) == wantGait) {
                    currentClip = static_cast<int>(ci);
                    currentTime = 0.0f;
                    break;
                }
            }
        }

        if (currentClip >= 0 && currentClip < static_cast<int>(db->clips.size()) && db->clips[currentClip]) {
            Pose curTarget = bindPose(*skeleton);
            db->clips[currentClip]->sample(currentTime, curTarget);
            neutralizeRoot(curTarget);
            db->sampleClipVelocities(currentClip, currentTime, tVP_, tVR_);
            inert_.transition(pose, outVP_, outVR_, curTarget, tVP_, tVR_);
            // Advance pose onto curTarget + inertial spring offset so touchdown frame is immediately continuous
            pose = curTarget;
            inert_.apply(1.0f / 60.0f, pose, outVP_, outVR_, tVP_, tVR_, static_cast<size_t>(db->cfg.rootJoint) + 1);
        }
        footLocal_[0] = touchFL;
        footLocal_[1] = touchFR;
        smoothedVel_ = postLandDesiredVel;
        velocity_ = postLandDesiredVel;
        sinceSearch_ = 0.0f;
        sinceTransition_ = 0.0f;
        forceTransition_ = false;
    }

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
    bool forceTransition_ = false;
    float sinceSearch_ = 0.0f;
    float sinceTransition_ = 1e9f;
    float prevYaw_ = 0.0f;
    float prevDesiredYaw_ = 0.0f;
    float warpRate_ = 1.0f;
};

// Samples an offline-packed EMP1 mocap clip onto the in-place capsule frame while keeping
// world XZ neutral and preserving controlled vertical hip compression/elevation.
inline bool sampleParkourClipInCapsule(const MotionPack& pk, const char* clipName, float u01,
                                       float verticalWeight, float baseHipY, Pose& outPose) {
    int cIdx = pk.clip(clipName);
    if (cIdx < 0 || cIdx >= static_cast<int>(pk.owned.size()) || !pk.owned[cIdx]) return false;
    const AnimClip& clip = *pk.owned[cIdx];

    Pose p0 = bindPose(pk.skeleton);
    clip.sample(0.0f, p0);
    outPose = bindPose(pk.skeleton);
    clip.sample(Clamp(u01, 0.0f, 1.0f) * clip.duration, outPose);

    if (!outPose.t.empty()) {
        outPose.t[0] = {};
        outPose.r[0] = Quat{};
    }
    int jHips = pk.joint("Hips");
    if (jHips >= 0 && jHips < static_cast<int>(outPose.t.size())) {
        float y0 = (jHips < static_cast<int>(p0.t.size())) ? p0.t[jHips].y : 0.94f;
        float dy = outPose.t[jHips].y - y0;
        outPose.t[jHips].x = Clamp(outPose.t[jHips].x, -0.07f, 0.07f);
        outPose.t[jHips].z = Clamp(outPose.t[jHips].z, -0.07f, 0.07f);
        outPose.t[jHips].y = Clamp(baseHipY + dy * verticalWeight, 0.56f, 1.12f);
    }
    return true;
}

// ---------- AAA Multi-Phase Jump / Apex Hover / Ground-Distance Reach / Overlapping Spring Landing (UE5.5 GASP) ----------
inline void applyJumpAndLandPose(Pose& pose, const Skeleton& skel, const MotionPack& pack,
                                 float velY, float airBlend, float landTimer,
                                 float leadSign = 1.0f, float airTime = 0.0f,
                                 float horizSpeed = 0.0f, float impactScale = 1.0f,
                                 const MotionPack* parkourPack = nullptr,
                                 float groundClearance = 1.0f,
                                 float landDuration = 0.28f,
                                 float obstacleTuck = 0.0f) {
    auto smooth01 = [](float x) {
        x = Clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    };
    const float speed01 = smooth01(horizSpeed / 4.4f);
    const float obsTuck = smooth01(obstacleTuck);

    if (airBlend > 0.001f) {
        const float smoothAir = smooth01(airBlend);
        const int jHips = pack.joint("Hips");
        const float curHipY = (jHips >= 0 && jHips < static_cast<int>(pose.t.size())) ? pose.t[jHips].y : 0.94f;

        bool usedMocapAir = false;
        if (parkourPack) {
            const char* jumpClip =
                (horizSpeed < 1.8f) ? "parkour/jump_stand_lafan" :
                (horizSpeed < 3.4f) ? "parkour/jump_jog_lafan" :
                (horizSpeed < 5.0f) ? "parkour/jump_run_lafan" : "parkour/jump_sprint_lafan";
            const float flightT = Clamp(airTime / 0.72f, 0.0f, 1.0f);
            const float velArc  = Clamp(0.34f - velY / 15.0f, 0.06f, 0.62f);
            const float jumpU   = Clamp(Lerp(velArc, flightT * 0.62f, 0.45f), 0.06f, 0.64f);
            Pose mocapAir;
            if (sampleParkourClipInCapsule(*parkourPack, jumpClip, jumpU, 0.25f, curHipY, mocapAir)) {
                pose = blend(pose, mocapAir, smoothAir * 0.94f);
                usedMocapAir = true;
            }
        }

        if (!usedMocapAir) {
            Pose air = bindPose(skel);
            air.t[0] = {};
            air.r[0] = Quat{};
            if (jHips >= 0 && jHips < static_cast<int>(pose.t.size())) {
                // Keep hip height anchored cleanly to current stride height without snapping downward
                air.t[jHips] = {pose.t[jHips].x * 0.30f, Lerp(0.955f, pose.t[jHips].y, 0.65f), pose.t[jHips].z * 0.30f};
            }

            // UE5.5 GASP 4-Phase Continuous Biomechanical Flight Envelope:
            //   1. pushW  : Explosive Triple-Extension Takeoff (proud chest, trail push-off, athletic knee drive)
            //   2. apexW  : Weightless Apex Coiled Suspension (compact standing jump / hurdle running jump)
            //   3. fallW  : Balanced High-Air Descent
            //   4. reachW : Distance-Matched Pre-Impact Ground Reach (suppressed while clearing a raised obstacle!)
            const float upRaw    = smooth01(velY / 5.4f);
            const float downRaw  = smooth01(-velY / 5.6f);
            const float pushW    = upRaw * (1.0f - smooth01((airTime - 0.03f) / 0.16f));
            const float riseW    = upRaw * (1.0f - pushW * 0.62f);
            const float riseNorm = Clamp(velY / 4.6f, -1.0f, 1.0f);
            const float apexW    = std::exp(-3.4f * riseNorm * riseNorm) * smooth01(airTime / 0.09f);
            const float nearFloor = (velY < -0.25f) ? (1.0f - smooth01((groundClearance - 0.08f) / 0.54f)) : 0.0f;
            // Suppress downward landing reach whenever passing over a raised obstacle so feet NEVER poke down into it!
            const float reachW   = downRaw * Lerp(0.28f, 1.0f, nearFloor) * (1.0f - obsTuck * 0.90f);
            const float fallW    = downRaw * (1.0f - reachW * 0.72f);

            // Standing jumps stay compact & natural; running/sprinting jumps expand into full athletic hurdle asymmetry
            const float asym     = Lerp(0.26f, 1.0f, speed01);
            const float sign     = (leadSign >= 0.0f) ? 1.0f : -1.0f;
            const float airWave  = std::sin(airTime * 4.2f);
            const float airWave2 = std::cos(airTime * 3.1f);

            if (jHips >= 0 && jHips < static_cast<int>(air.t.size())) {
                air.t[jHips].y += 0.030f * pushW + 0.036f * apexW + 0.045f * obsTuck - 0.024f * reachW;
                air.t[jHips].z -= 0.022f * speed01 * (pushW + 0.5f * riseW);
            }

            auto setR = [&](const char* n, Quat q) {
                int j = pack.joint(n);
                if (j >= 0 && j < static_cast<int>(air.r.size())) {
                    air.r[j] = (air.r[j] * q).normalized();
                }
            };

            // 1. 3D Pelvis Orientation (Proud athletic launch, subtle lead-hip hike, poised ground-reach prep)
            const float hipPitch = (-1.5f * pushW + 2.0f * riseW) * (0.4f + 0.6f * speed01)
                                 - 2.2f * apexW + 2.8f * reachW + 6.0f * obsTuck;
            const float hipYaw   = sign * (6.0f * pushW + 5.5f * riseW + 4.0f * apexW + 2.2f * fallW) * asym;
            const float hipRoll  = -sign * (2.6f * riseW + 2.4f * apexW) * asym;
            setR("Hips", Quat::fromAxisAngle({1, 0, 0}, Radians(hipPitch)) *
                         Quat::fromAxisAngle({0, 1, 0}, Radians(hipYaw)) *
                         Quat::fromAxisAngle({0, 0, 1}, Radians(hipRoll)));

            // 2. Asymmetric Lead & Trail Leg Kinematics + Dynamic Obstacle Hurdle Tuck
            //    (Hips-local: -Xrot = thigh forward/up, +Xrot = knee bend / plantarflex)
            const float leadThigh  = -( (18.0f + 24.0f * speed01) * pushW
                                      + (28.0f + 20.0f * speed01) * riseW
                                      + (26.0f + 14.0f * speed01) * apexW
                                      + 22.0f * fallW
                                      + 10.0f * reachW
                                      + 42.0f * obsTuck );
            const float leadKnee   =    (32.0f + 26.0f * speed01) * pushW
                                      + (50.0f + 22.0f * speed01) * riseW
                                      + (48.0f + 16.0f * speed01) * apexW
                                      + 40.0f * fallW
                                      + 18.0f * reachW
                                      + 52.0f * obsTuck;
            const float leadFoot   =   -(8.0f * pushW + 12.0f * riseW + 8.0f * apexW + 14.0f * obsTuck)
                                      +  3.0f * fallW
                                      + 14.0f * reachW;
            const float leadToe    =   -(6.0f * riseW + 8.0f * obsTuck) + 10.0f * reachW;

            const float trailThigh =    (4.0f + 16.0f * speed01) * pushW * (1.0f - obsTuck)
                                      - (12.0f - 6.0f * speed01) * riseW
                                      - (20.0f + 6.0f * (1.0f - speed01)) * apexW
                                      - 18.0f * fallW
                                      - 14.0f * reachW
                                      - 46.0f * obsTuck;
            const float trailKnee  =    16.0f * pushW
                                      + (38.0f + 18.0f * speed01) * riseW
                                      + 58.0f * apexW
                                      + 48.0f * fallW
                                      + 26.0f * reachW
                                      + 56.0f * obsTuck;
            const float trailFoot  =    26.0f * pushW * (1.0f - obsTuck)
                                      + 14.0f * riseW * (1.0f - obsTuck)
                                      +  4.0f * apexW
                                      +  6.0f * fallW
                                      + 12.0f * reachW
                                      - 14.0f * obsTuck;
            const float trailToe   =    18.0f * pushW * (1.0f - obsTuck) + 8.0f * riseW + 8.0f * reachW;

            const float lThigh = (sign > 0.0f) ? leadThigh : trailThigh;
            const float lKnee  = (sign > 0.0f) ? leadKnee  : trailKnee;
            const float lFoot  = (sign > 0.0f) ? leadFoot  : trailFoot;
            const float lToe   = (sign > 0.0f) ? leadToe   : trailToe;

            const float rThigh = (sign > 0.0f) ? trailThigh : leadThigh;
            const float rKnee  = (sign > 0.0f) ? trailKnee  : leadKnee;
            const float rFoot  = (sign > 0.0f) ? trailFoot  : leadFoot;
            const float rToe   = (sign > 0.0f) ? trailToe   : leadToe;

            setR("LeftUpLeg",    Quat::fromAxisAngle({1, 0, 0}, Radians(lThigh)) * Quat::fromAxisAngle({0, 0, 1}, Radians(-2.4f)));
            setR("LeftLeg",      Quat::fromAxisAngle({1, 0, 0}, Radians(lKnee)));
            setR("LeftFoot",     Quat::fromAxisAngle({1, 0, 0}, Radians(lFoot)));
            setR("LeftToeBase",  Quat::fromAxisAngle({1, 0, 0}, Radians(lToe)));

            setR("RightUpLeg",   Quat::fromAxisAngle({1, 0, 0}, Radians(rThigh)) * Quat::fromAxisAngle({0, 0, 1}, Radians(2.4f)));
            setR("RightLeg",     Quat::fromAxisAngle({1, 0, 0}, Radians(rKnee)));
            setR("RightFoot",    Quat::fromAxisAngle({1, 0, 0}, Radians(rFoot)));
            setR("RightToeBase", Quat::fromAxisAngle({1, 0, 0}, Radians(rToe)));

            // 3. Multi-Segment Spine Counter-Torsion & Horizon-Spotting Head IK
            // Proud chest on takeoff launch (-3 deg), subtle athletic forward poise at apex/descent
            const float spinePitch = (-3.0f * pushW + 2.8f * riseW) * (0.45f + 0.55f * speed01)
                                   + 1.5f * apexW + 3.5f * fallW + 4.8f * reachW + 8.0f * obsTuck;
            const float spineTwist = -sign * (4.8f * pushW + 4.4f * riseW + 3.0f * apexW + 1.6f * fallW) * asym;
            setR("Spine",  Quat::fromAxisAngle({1, 0, 0}, Radians(spinePitch * 0.34f)) * Quat::fromAxisAngle({0, 1, 0}, Radians(spineTwist * 0.35f)));
            setR("Spine1", Quat::fromAxisAngle({1, 0, 0}, Radians(spinePitch * 0.30f)) * Quat::fromAxisAngle({0, 1, 0}, Radians(spineTwist * 0.35f)));
            setR("Spine2", Quat::fromAxisAngle({1, 0, 0}, Radians(spinePitch * 0.22f)) * Quat::fromAxisAngle({0, 1, 0}, Radians(spineTwist * 0.20f)));
            setR("Spine3", Quat::fromAxisAngle({1, 0, 0}, Radians(spinePitch * 0.14f)) * Quat::fromAxisAngle({0, 1, 0}, Radians(spineTwist * 0.10f)));
            const float lookVert = -4.5f * pushW - 2.5f * riseW + 0.5f * apexW + 6.0f * fallW + 8.0f * reachW;
            setR("Neck",   Quat::fromAxisAngle({1, 0, 0}, Radians(lookVert * 0.55f)));
            setR("Head",   Quat::fromAxisAngle({1, 0, 0}, Radians(lookVert * 0.45f)));

            // 4. Compact Athletic Contralateral Arm Drive (close to ribs like UE5 GASP — zero T-pose wing flare!)
            const float clavLift = 3.5f * pushW + 5.0f * riseW + 5.5f * apexW + 5.0f * fallW + 3.5f * reachW;
            setR("LeftShoulder",  Quat::fromAxisAngle({0, 0, 1}, Radians(-clavLift)));
            setR("RightShoulder", Quat::fromAxisAngle({0, 0, 1}, Radians( clavLift)));

            const float driveFwdDeg  = (18.0f + 26.0f * speed01) * (pushW + 0.75f * riseW) + 14.0f * apexW + 10.0f * fallW + 14.0f * reachW;
            const float countFwdDeg  = ( 6.0f - 20.0f * speed01) * (pushW + 0.75f * riseW) +  6.0f * apexW +  6.0f * fallW + 10.0f * reachW;
            const float fwdL = (sign > 0.0f) ? countFwdDeg : driveFwdDeg;
            const float fwdR = (sign > 0.0f) ? driveFwdDeg : countFwdDeg;

            // Keep arms tucked athletically (~62 deg down from T-pose; never splayed horizontally at 42 deg!)
            const float downBase = 65.0f * pushW + 60.0f * riseW + 57.0f * apexW + 55.0f * fallW + 62.0f * reachW;
            const float armDownL = Clamp(downBase - ((sign < 0.0f) ? 6.0f * riseW : 0.0f) - 1.6f * airWave, 48.0f, 74.0f);
            const float armDownR = Clamp(downBase - ((sign > 0.0f) ? 6.0f * riseW : 0.0f) + 1.6f * airWave, 48.0f, 74.0f);

            const float elbDrive = 72.0f * (pushW + 0.7f * riseW) + 54.0f * apexW + 46.0f * fallW + 40.0f * reachW;
            const float elbCount = 50.0f * (pushW + 0.7f * riseW) + 46.0f * apexW + 42.0f * fallW + 38.0f * reachW;
            const float elbL = ((sign > 0.0f) ? elbCount : elbDrive) + 2.0f * airWave2;
            const float elbR = ((sign > 0.0f) ? elbDrive : elbCount) - 2.0f * airWave2;

            setR("LeftArm",      Quat::fromAxisAngle({0, 0, 1}, Radians(-armDownL)) * Quat::fromAxisAngle({0, 1, 0}, Radians(-fwdL)));
            setR("RightArm",     Quat::fromAxisAngle({0, 0, 1}, Radians( armDownR)) * Quat::fromAxisAngle({0, 1, 0}, Radians( fwdR)));
            setR("LeftForeArm",  Quat::fromAxisAngle({0, 1, 0}, Radians(-elbL)));
            setR("RightForeArm", Quat::fromAxisAngle({0, 1, 0}, Radians( elbR)));
            setR("LeftHand",     Quat::fromAxisAngle({1, 0, 0}, Radians(-6.0f * apexW - 10.0f * (fallW + reachW))));
            setR("RightHand",    Quat::fromAxisAngle({1, 0, 0}, Radians(-6.0f * apexW - 10.0f * (fallW + reachW))));

            pose = blend(pose, air, smoothAir);
        }
    }

    // Phase 5: UE5.5 GASP Grounded-Foot Shock Absorption with Fast-Attack Impact Compression & Smooth Recovery!
    // Attacks immediately on touchdown (peaking around u ~ 0.15 / ~42ms instead of 80ms late!) and settles smoothly.
    if (landTimer > 0.001f) {
        const float mocapDampen = parkourPack ? 0.50f : 1.0f;
        const float landDur = std::max(0.16f, landDuration);
        const float u = Clamp(1.0f - (landTimer / landDur), 0.0f, 1.0f);
        const float imp = Clamp(impactScale, 0.30f, 1.70f) * mocapDampen;

        // Primary Pelvis Wave: crisp fast attack on touchdown + critically damped recovery to 0 at u=1
        const float attackP = smooth01(u / 0.14f);
        const float tailOut = 1.0f - smooth01((u - 0.62f) / 0.38f);
        const float wPelvis = attackP * std::exp(-2.15f * u) * tailOut * 1.48f * imp;

        // Secondary Delayed Wave (~28ms phase lag): torso, head, and arms follow through organically
        const float uFollow = Clamp((u - 0.07f) / 0.93f, 0.0f, 1.0f);
        const float attackF = smooth01(uFollow / 0.18f);
        const float tailF   = 1.0f - smooth01((uFollow - 0.65f) / 0.35f);
        const float wFollow = attackF * std::exp(-1.90f * uFollow) * tailF * 1.38f * imp;

        // Moving landings absorb through forward momentum rather than deep vertical squat
        const float vertAtten = Lerp(1.0f, 0.54f, speed01);
        const float fwdLeanBoost = Lerp(1.0f, 1.32f, speed01);

        int jHips = pack.joint("Hips");
        const float pelvisDrop = Clamp(0.125f * wPelvis * vertAtten, 0.0f, 0.24f);
        if (jHips >= 0 && jHips < static_cast<int>(pose.t.size())) {
            pose.t[jHips].y -= pelvisDrop;
            pose.t[jHips].z -= 0.024f * wPelvis * Lerp(0.6f, 1.2f, speed01);
        }

        auto addAxisDeg = [&](const char* n, const Vec3& axis, float deg) {
            int j = pack.joint(n);
            if (j >= 0 && j < static_cast<int>(pose.r.size())) {
                pose.r[j] = (pose.r[j] * Quat::fromAxisAngle(axis, Radians(deg))).normalized();
            }
        };

        // Trigonometrically matched pre-IK knee flexion hint (~14 deg thigh / ~28 deg knee per 0.12m drop)
        // so FK ankles NEVER pull up off the floor, allowing FootIKSolver to lock both feet 100% solid!
        const float legFlexScale = pelvisDrop / 0.12f;
        addAxisDeg("Hips",       {1, 0, 0},  3.6f * wPelvis);
        addAxisDeg("LeftUpLeg",  {1, 0, 0}, -13.5f * legFlexScale);
        addAxisDeg("LeftLeg",    {1, 0, 0},  27.0f * legFlexScale);
        addAxisDeg("LeftFoot",   {1, 0, 0}, -11.5f * legFlexScale);
        addAxisDeg("RightUpLeg", {1, 0, 0}, -13.5f * legFlexScale);
        addAxisDeg("RightLeg",   {1, 0, 0},  27.0f * legFlexScale);
        addAxisDeg("RightFoot",  {1, 0, 0}, -11.5f * legFlexScale);

        // Phase-delayed Thoracic & Cervical inertial follow-through
        addAxisDeg("Spine",  {1, 0, 0},  6.4f * wFollow * fwdLeanBoost);
        addAxisDeg("Spine1", {1, 0, 0},  5.2f * wFollow * fwdLeanBoost);
        addAxisDeg("Spine2", {1, 0, 0},  3.8f * wFollow * fwdLeanBoost);
        addAxisDeg("Spine3", {1, 0, 0},  2.2f * wFollow);
        addAxisDeg("Neck",   {1, 0, 0},  2.8f * wFollow - 4.2f * wPelvis);
        addAxisDeg("Head",   {1, 0, 0},  2.2f * wFollow - 3.6f * wPelvis);

        // Phase-delayed Clavicle & Arm inertial drop-and-rebound
        addAxisDeg("LeftShoulder",  {0, 0, 1},  3.4f * wFollow);
        addAxisDeg("RightShoulder", {0, 0, 1}, -3.4f * wFollow);
        addAxisDeg("LeftArm",       {0, 0, 1}, -6.5f * wFollow);
        addAxisDeg("RightArm",      {0, 0, 1},  6.5f * wFollow);
        addAxisDeg("LeftArm",       {0, 1, 0}, -5.5f * wFollow);
        addAxisDeg("RightArm",      {0, 1, 0},  5.5f * wFollow);
        addAxisDeg("LeftForeArm",   {0, 1, 0}, -9.5f * wFollow);
        addAxisDeg("RightForeArm",  {0, 1, 0},  9.5f * wFollow);
    }
}

// ---------- UE5 Orientation Warping (Cardinal / Diagonal Anti-Crabbing) ----------
// Rotates lower-body pelvis & legs smoothly toward the exact ground velocity vector while
// counter-rotating the lumbar/thoracic spine chain so feet track 1:1 with zero sideways crabbing.
inline void applyOrientationWarping(Pose& pose, const MotionPack& pack, float warpYawRad, float weight) {
    if (weight <= 0.001f || std::abs(warpYawRad) < 1e-4f || pose.r.empty()) return;
    const float w = Clamp(weight, 0.0f, 1.0f);
    const float clampedRad = Clamp(warpYawRad, -Radians(26.0f), Radians(26.0f)) * w;

    const int jHips = pack.joint("Hips");
    if (jHips >= 0 && jHips < static_cast<int>(pose.r.size())) {
        // Pre-multiply around character-model vertical (+Y) so hip pitch/roll stay uncorrupted
        pose.r[jHips] = (Quat::fromAxisAngle({0, 1, 0}, clampedRad) * pose.r[jHips]).normalized();
    }

    auto counterSpin = [&](const char* name, float share) {
        int j = pack.joint(name);
        if (j >= 0 && j < static_cast<int>(pose.r.size())) {
            pose.r[j] = (pose.r[j] * Quat::fromAxisAngle({0, 1, 0}, -clampedRad * share)).normalized();
        }
    };
    counterSpin("Spine",  0.30f);
    counterSpin("Spine1", 0.28f);
    counterSpin("Spine2", 0.24f);
    counterSpin("Spine3", 0.18f);
}

// ---------- UE5 GASP / TLOU2 Procedural Layer (Subtle Residual Lean, Anticipatory Look-At & Exertion Breathing) ----------
inline void applyTLOUProceduralLayer(Pose& pose, const MotionPack& pack,
                                     float yawRate, const Vec3& localAccel, float horizSpeed,
                                     float lookYawDelta, float breathPhase, float exertion,
                                     float groundWeight) {
    if (groundWeight <= 0.001f || pose.r.empty()) return;

    auto addLocalRot = [&](const char* name, const Quat& dq) {
        int j = pack.joint(name);
        if (j >= 0 && j < static_cast<int>(pose.r.size())) {
            pose.r[j] = (pose.r[j] * dq).normalized();
        }
    };

    // 1. Weighty TLOU2 Centrifugal Banking into Curves (makes turns feel athletic and grounded)
    const float bankDeg = Clamp(-yawRate * horizSpeed * 1.65f, -9.5f, 9.5f) * groundWeight;
    const int jHips = pack.joint("Hips");
    if (jHips >= 0 && jHips < static_cast<int>(pose.t.size())) {
        pose.t[jHips].x += Clamp(-yawRate * horizSpeed * 0.0048f, -0.024f, 0.024f) * groundWeight;
    }

    // 2. Smooth Inertial Acceleration / Braking Torso Pitch (-Z is character forward)
    const float fwdAccel = -localAccel.z;
    const float latAccel =  localAccel.x;
    const float pitchDeg = (Clamp(fwdAccel * 0.95f, -6.0f, 6.5f) + Clamp(horizSpeed * 0.35f, 0.0f, 2.2f)) * groundWeight;
    const float strafeBankDeg = Clamp(-latAccel * 0.50f, -4.5f, 4.5f) * groundWeight;
    const float totalRollDeg = bankDeg + strafeBankDeg;

    // 3. Anticipatory Turn & Camera Look-At IK (Eyes -> Head -> Neck -> Upper Chest lead the turn)
    const float absLook = std::abs(lookYawDelta);
    const float fovFade = 1.0f - Clamp((absLook - 1.45f) / 0.85f, 0.0f, 1.0f);
    const float lookDeg = Clamp(lookYawDelta * (180.0f / M_PI_F), -55.0f, 55.0f) * fovFade * groundWeight;

    // 4. Exertion-Driven Thoracic & Clavicle Breathing (Stronger after sprinting, subtle while moving)
    const float idleFactor = Clamp(1.0f - horizSpeed / 2.5f, 0.20f, 1.0f);
    const float breathWave = std::sin(breathPhase);
    const float breathPitchDeg = (0.48f + 1.35f * Clamp(exertion, 0.0f, 1.0f)) * breathWave * idleFactor * groundWeight;
    const float clavBreathDeg  = (0.65f + 1.65f * Clamp(exertion, 0.0f, 1.0f)) * breathWave * idleFactor * groundWeight;

    // Apply coupled Spine + Pelvis banking, acceleration pitch, and thoracic look-at twist
    addLocalRot("Hips",   Quat::fromAxisAngle({0, 0, 1}, Radians(totalRollDeg * 0.16f)));
    addLocalRot("Spine",  Quat::fromAxisAngle({1, 0, 0}, Radians(pitchDeg * 0.36f)) *
                          Quat::fromAxisAngle({0, 0, 1}, Radians(totalRollDeg * 0.28f)) *
                          Quat::fromAxisAngle({0, 1, 0}, Radians(lookDeg * 0.08f)));
    addLocalRot("Spine1", Quat::fromAxisAngle({1, 0, 0}, Radians(pitchDeg * 0.34f + breathPitchDeg * 0.55f)) *
                          Quat::fromAxisAngle({0, 0, 1}, Radians(totalRollDeg * 0.28f)) *
                          Quat::fromAxisAngle({0, 1, 0}, Radians(lookDeg * 0.14f)));
    addLocalRot("Spine2", Quat::fromAxisAngle({1, 0, 0}, Radians(pitchDeg * 0.24f + breathPitchDeg * 0.45f)) *
                          Quat::fromAxisAngle({0, 0, 1}, Radians(totalRollDeg * 0.24f)) *
                          Quat::fromAxisAngle({0, 1, 0}, Radians(lookDeg * 0.18f)));

    // Cervical Look-At + Vestibulo-Ocular Horizon Stabilization (keeps head level while torso banks/leans)
    addLocalRot("Neck", Quat::fromAxisAngle({1, 0, 0}, Radians(-pitchDeg * 0.42f - breathPitchDeg * 0.35f)) *
                        Quat::fromAxisAngle({0, 0, 1}, Radians(-totalRollDeg * 0.30f)) *
                        Quat::fromAxisAngle({0, 1, 0}, Radians(lookDeg * 0.28f)));
    addLocalRot("Head", Quat::fromAxisAngle({1, 0, 0}, Radians(-pitchDeg * 0.38f)) *
                        Quat::fromAxisAngle({0, 0, 1}, Radians(-totalRollDeg * 0.35f)) *
                        Quat::fromAxisAngle({0, 1, 0}, Radians(lookDeg * 0.32f)));

    // Subtle Clavicle breathing (no local arm-Z wobble during locomotion swings)
    addLocalRot("LeftShoulder",  Quat::fromAxisAngle({0, 0, 1}, Radians(-clavBreathDeg)));
    addLocalRot("RightShoulder", Quat::fromAxisAngle({0, 0, 1}, Radians( clavBreathDeg)));
}

// ---------- TLOU2 Smooth Wall-Brace & Wall-Brush Procedural Upper-Body Layer ----------
// Modulates shoulders, spine stagger, knees and neck seamlessly over Motorica locomotion/idle
// while World-Space Dual-Hand Arm IK anchors palms onto the wall normal.
inline void applyWallBracePose(Pose& pose, const MotionPack& pack,
                               float braceWeight, float leftW, float rightW, float sideSign) {
    if (braceWeight <= 0.001f || pose.r.empty()) return;
    const float w = Clamp(braceWeight, 0.0f, 1.0f);
    const float s = w * w * (3.0f - 2.0f * w);

    auto addLocal = [&](const char* name, const Quat& dq) {
        int j = pack.joint(name);
        if (j >= 0 && j < static_cast<int>(pose.r.size())) {
            pose.r[j] = (pose.r[j] * dq).normalized();
        }
    };

    const bool isBrush = (std::abs(sideSign) >= 0.5f);
    if (isBrush) {
        // Parallel wall brush: subtle protective shoulder rotation away from wall + relaxed head check
        const float leanDeg = sideSign * 4.5f * s;
        const float twistDeg = -sideSign * 5.0f * s;
        addLocal("Spine1", Quat::fromAxisAngle({0, 0, 1}, Radians(leanDeg)) *
                           Quat::fromAxisAngle({0, 1, 0}, Radians(twistDeg * 0.6f)));
        addLocal("Spine2", Quat::fromAxisAngle({0, 1, 0}, Radians(twistDeg * 0.5f)));
        addLocal("Neck",   Quat::fromAxisAngle({0, 1, 0}, Radians(-twistDeg * 0.5f)));
        return;
    }

    // Frontal wall brace: TLOU2 natural asymmetric protective stance (one shoulder slightly forward, soft knees)
    const int jHips = pack.joint("Hips");
    if (jHips >= 0 && jHips < static_cast<int>(pose.t.size())) {
        pose.t[jHips].z += 0.020f * s;
        pose.t[jHips].y -= 0.018f * s;
    }

    const float asymSign = (rightW >= leftW) ? 1.0f : -1.0f;
    const float dualRatio = Clamp(std::min(leftW, rightW) / std::max(std::max(leftW, rightW), 0.01f), 0.0f, 1.0f);
    // Single-hand brace turns torso ~10 deg protectively; dual-hand brace squares chest ~3 deg
    const float torsoTurnDeg = asymSign * Lerp(11.0f, 3.0f, dualRatio) * s;

    addLocal("Spine",  Quat::fromAxisAngle({1, 0, 0}, Radians(-2.0f * s)) *
                       Quat::fromAxisAngle({0, 1, 0}, Radians(torsoTurnDeg * 0.45f)));
    addLocal("Spine1", Quat::fromAxisAngle({1, 0, 0}, Radians(-2.0f * s)) *
                       Quat::fromAxisAngle({0, 1, 0}, Radians(torsoTurnDeg * 0.55f)));
    addLocal("Spine2", Quat::fromAxisAngle({1, 0, 0}, Radians(-1.5f * s)));
    addLocal("Neck",   Quat::fromAxisAngle({1, 0, 0}, Radians(3.5f * s)) *
                       Quat::fromAxisAngle({0, 1, 0}, Radians(-torsoTurnDeg * 0.45f)));
    addLocal("Head",   Quat::fromAxisAngle({1, 0, 0}, Radians(2.0f * s)) *
                       Quat::fromAxisAngle({0, 1, 0}, Radians(-torsoTurnDeg * 0.45f)));

    // Soft knee cushion so legs never lock stiff while hands contact wall
    addLocal("LeftUpLeg",  Quat::fromAxisAngle({1, 0, 0}, Radians(-5.5f * s)));
    addLocal("LeftLeg",    Quat::fromAxisAngle({1, 0, 0}, Radians(11.0f * s)));
    addLocal("RightUpLeg", Quat::fromAxisAngle({1, 0, 0}, Radians(-5.5f * s)));
    addLocal("RightLeg",   Quat::fromAxisAngle({1, 0, 0}, Radians(11.0f * s)));

    if (leftW > 0.05f)  addLocal("LeftShoulder",  Quat::fromAxisAngle({0, 1, 0}, Radians(-5.0f * s * leftW)));
    if (rightW > 0.05f) addLocal("RightShoulder", Quat::fromAxisAngle({0, 1, 0}, Radians( 5.0f * s * rightW)));
}

// ---------- AAA Two-Handed Parkour Vault / Low Mantle / High Climb Synthesis ----------
// Blends dynamic torso pitch, natural forward-bent pre-IK arms (never T-pose!),
// knee-drive climb & hurdle leg-tuck atop Motorica pose while MannyRetarget's
// Twist-Decomposed 2-Bone Arm IK pins both palms firmly to the ledge.
// mode: 1 = VaultOver, 2 = LowMantle, 3 = HighClimb
inline void applyTraversalPose(Pose& pose, const Skeleton& skel, const MotionPack& pack,
                               int mode, float phase, float blendWeight, float leadSign = 1.0f,
                               const MotionPack* parkourPack = nullptr) {
    if (mode <= 0 || blendWeight <= 0.001f || pose.r.empty()) return;

    auto smooth01 = [](float e0, float e1, float x) {
        float t = Clamp((x - e0) / std::max(e1 - e0, 1e-5f), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    };

    const float u = Clamp(phase, 0.0f, 1.0f);
    const float w = smooth01(0.0f, 1.0f, blendWeight);
    const int jHips = pack.joint("Hips");
    const float curHipY = (jHips >= 0 && jHips < static_cast<int>(pose.t.size())) ? pose.t[jHips].y : 0.94f;

    if (parkourPack) {
        Pose mocapTrav;
        bool okMocap = false;
        if (mode == 1) {
            // VaultOver: alternate clean Ubisoft LAFAN1 forward-aligned hurdle/vault mocap by stride lead foot
            // Layer realistic Kong-vault torso dive & hip crouch so shoulders reach waist-height obstacles cleanly
            const char* vaultClip = (leadSign >= 0.0f) ? "parkour/vault_hurdle_low_lafan" : "parkour/vault_sprint_lafan";
            okMocap = sampleParkourClipInCapsule(*parkourPack, vaultClip,
                                                 Lerp(0.08f, 0.94f, u), 0.20f, curHipY, mocapTrav);
            if (okMocap) {
                const float diveW = smooth01(0.06f, 0.26f, u) * (1.0f - smooth01(0.58f, 0.88f, u));
                if (jHips >= 0 && jHips < static_cast<int>(mocapTrav.t.size())) {
                    mocapTrav.t[jHips].y = Clamp(mocapTrav.t[jHips].y - 0.19f * diveW, 0.54f, 1.12f);
                }
                auto addV = [&](const char* bn, const Quat& dq) {
                    int j = pack.joint(bn);
                    if (j >= 0 && j < static_cast<int>(mocapTrav.r.size())) {
                        mocapTrav.r[j] = (mocapTrav.r[j] * dq).normalized();
                    }
                };
                addV("Spine",  Quat::fromAxisAngle({1, 0, 0}, Radians(18.0f * diveW)));
                addV("Spine1", Quat::fromAxisAngle({1, 0, 0}, Radians(16.0f * diveW)));
                addV("Spine2", Quat::fromAxisAngle({1, 0, 0}, Radians(12.0f * diveW)));
                addV("Neck",   Quat::fromAxisAngle({1, 0, 0}, Radians(-22.0f * diveW)));
                addV("Head",   Quat::fromAxisAngle({1, 0, 0}, Radians(-18.0f * diveW)));
            }
        } else if (mode == 2) {
            // LowMantle: authentic Ubisoft LAFAN1 obstacle step-mantle
            okMocap = sampleParkourClipInCapsule(*parkourPack, "parkour/climb_step_lafan",
                                                 Lerp(0.04f, 0.98f, u), 0.14f, curHipY, mocapTrav);
        } else {
            // HighClimb: seamlessly crossfade wall pull-up -> top-out step onto ledge
            Pose pWall, pStep;
            const bool hasWall = sampleParkourClipInCapsule(*parkourPack, "parkour/climb_wall_lafan",
                                                            Lerp(0.14f, 0.86f, Clamp(u / 0.72f, 0.0f, 1.0f)),
                                                            0.14f, curHipY, pWall);
            const bool hasStep = sampleParkourClipInCapsule(*parkourPack, "parkour/climb_step_lafan",
                                                            Lerp(0.42f, 0.98f, Clamp((u - 0.35f) / 0.65f, 0.0f, 1.0f)),
                                                            0.14f, curHipY, pStep);
            if (hasWall && hasStep) {
                mocapTrav = blend(pWall, pStep, smooth01(0.44f, 0.72f, u));
                okMocap = true;
            } else if (hasStep) {
                mocapTrav = std::move(pStep);
                okMocap = true;
            } else if (hasWall) {
                mocapTrav = std::move(pWall);
                okMocap = true;
            }
        }
        if (okMocap) {
            pose = blend(pose, mocapTrav, w * 0.94f);
            return;
        }
    }

    Pose trav = bindPose(skel);
    trav.t[0] = {};
    trav.r[0] = Quat{};

    if (jHips >= 0 && jHips < static_cast<int>(pose.t.size())) {
        trav.t[jHips] = pose.t[jHips];
    }

    auto setR = [&](const char* n, Quat q) {
        int j = pack.joint(n);
        if (j >= 0 && j < static_cast<int>(trav.r.size())) {
            trav.r[j] = (trav.r[j] * q).normalized();
        }
    };

    const float sign = (leadSign >= 0.0f) ? 1.0f : -1.0f;

    if (mode == 1) {
        // ---- VAULT OVER: High-Clearance Two-Handed Kong / Speed Vault (Zero Leg Clipping!) ----
        // Knees tuck EARLY (before front wall) and STAY tucked through back edge clearance!
        const float reachW = smooth01(0.00f, 0.14f, u) * (1.0f - smooth01(0.52f, 0.78f, u));
        const float tuckW  = smooth01(0.05f, 0.24f, u) * (1.0f - smooth01(0.70f, 0.90f, u));
        const float landW  = smooth01(0.74f, 0.96f, u);

        if (jHips >= 0 && jHips < static_cast<int>(trav.t.size())) {
            // Subtle athletic crouch into Kong-vault torso dive (keeps pelvis high above hurdle while shoulders reach palms!)
            trav.t[jHips].y -= 0.12f * tuckW + 0.055f * landW;
            trav.t[jHips].x += sign * 0.08f * tuckW;
        }

        const float hipPitch   = 32.0f * tuckW + 5.0f * landW;
        const float torsoPitch = 32.0f * reachW + 30.0f * tuckW + 10.0f * landW;
        const float torsoRoll  = -sign * 14.0f * tuckW;
        setR("Hips",   Quat::fromAxisAngle({1, 0, 0}, Radians(hipPitch)) *
                       Quat::fromAxisAngle({0, 0, 1}, Radians(-sign * 8.0f * tuckW)));
        setR("Spine",  Quat::fromAxisAngle({1, 0, 0}, Radians(torsoPitch * 0.42f)) *
                       Quat::fromAxisAngle({0, 0, 1}, Radians(torsoRoll * 0.4f)));
        setR("Spine1", Quat::fromAxisAngle({1, 0, 0}, Radians(torsoPitch * 0.36f)) *
                       Quat::fromAxisAngle({0, 0, 1}, Radians(torsoRoll * 0.4f)));
        setR("Spine2", Quat::fromAxisAngle({1, 0, 0}, Radians(torsoPitch * 0.24f)));
        setR("Neck",   Quat::fromAxisAngle({1, 0, 0}, Radians(-torsoPitch * 0.56f)));
        setR("Head",   Quat::fromAxisAngle({1, 0, 0}, Radians(-torsoPitch * 0.40f)));

        // High tight athletic hurdle tuck -> clean staggered grounded landing stance at u -> 1.0
        const float leadThigh  = -(106.0f * tuckW + 16.0f * landW);
        const float leadKnee   =  128.0f * tuckW + 26.0f * landW;
        const float trailThigh = -(96.0f  * tuckW + 10.0f * landW);
        const float trailKnee  =  122.0f * tuckW + 22.0f * landW;

        const float lThigh = (sign > 0.0f) ? leadThigh : trailThigh;
        const float lKnee  = (sign > 0.0f) ? leadKnee  : trailKnee;
        const float rThigh = (sign > 0.0f) ? trailThigh : leadThigh;
        const float rKnee  = (sign > 0.0f) ? trailKnee  : leadKnee;

        setR("LeftUpLeg",  Quat::fromAxisAngle({1, 0, 0}, Radians(lThigh)) * Quat::fromAxisAngle({0, 0, 1}, Radians(-sign * 12.0f * tuckW)));
        setR("LeftLeg",    Quat::fromAxisAngle({1, 0, 0}, Radians(lKnee)));
        setR("LeftFoot",   Quat::fromAxisAngle({1, 0, 0}, Radians(-22.0f * tuckW - 8.0f * landW)));
        setR("RightUpLeg", Quat::fromAxisAngle({1, 0, 0}, Radians(rThigh)) * Quat::fromAxisAngle({0, 0, 1}, Radians(-sign * 12.0f * tuckW)));
        setR("RightLeg",   Quat::fromAxisAngle({1, 0, 0}, Radians(rKnee)));
        setR("RightFoot",  Quat::fromAxisAngle({1, 0, 0}, Radians(-22.0f * tuckW - 8.0f * landW)));

        // Natural athletic arm posture from T-Pose (-Z forward: LeftArm -Z/-Y, RightArm +Z/+Y)
        const float downDeg  = Lerp(64.0f, 34.0f, reachW);
        const float fwdDeg   = Lerp(16.0f, 66.0f, reachW);
        const float elbowDeg = Lerp(28.0f, 40.0f, reachW);
        setR("LeftShoulder",  Quat::fromAxisAngle({0, 0, 1}, Radians(-6.0f * reachW)));
        setR("RightShoulder", Quat::fromAxisAngle({0, 0, 1}, Radians( 6.0f * reachW)));
        setR("LeftArm",       Quat::fromAxisAngle({0, 0, 1}, Radians(-downDeg)) * Quat::fromAxisAngle({0, 1, 0}, Radians(-fwdDeg)));
        setR("RightArm",      Quat::fromAxisAngle({0, 0, 1}, Radians( downDeg)) * Quat::fromAxisAngle({0, 1, 0}, Radians( fwdDeg)));
        setR("LeftForeArm",   Quat::fromAxisAngle({0, 1, 0}, Radians(-elbowDeg)));
        setR("RightForeArm",  Quat::fromAxisAngle({0, 1, 0}, Radians( elbowDeg)));
    } else {
        // ---- LOW MANTLE (mode=2) & HIGH LEDGE CLIMB (mode=3) ----
        const bool isHigh  = (mode == 3);
        const float reachW = smooth01(0.00f, 0.20f, u) * (1.0f - smooth01(0.72f, 0.92f, u));
        const float pullW  = smooth01(0.20f, 0.52f, u) * (1.0f - smooth01(0.70f, 0.96f, u));
        const float stepW  = smooth01(0.42f, 0.72f, u) * (1.0f - smooth01(0.84f, 1.00f, u));
        const float recW   = smooth01(0.74f, 0.90f, u) * (1.0f - smooth01(0.90f, 1.00f, u));

        if (jHips >= 0 && jHips < static_cast<int>(trav.t.size())) {
            trav.t[jHips].y -= (isHigh ? 0.08f : 0.24f) * reachW + 0.20f * stepW + 0.06f * recW;
            trav.t[jHips].x += sign * 0.045f * stepW;
            trav.t[jHips].z -= 0.045f * pullW;
        }

        setR("Hips", Quat::fromAxisAngle({1, 0, 0}, Radians(9.0f * pullW + 12.0f * stepW)));
        const float leanFwd = (isHigh ? 32.0f : 28.0f) * pullW + 20.0f * stepW + 6.0f * recW;
        const float hipRot  = sign * (isHigh ? 7.0f : 5.0f) * pullW;
        setR("Spine",  Quat::fromAxisAngle({1, 0, 0}, Radians(leanFwd * 0.42f)) * Quat::fromAxisAngle({0, 1, 0}, Radians(hipRot * 0.5f)));
        setR("Spine1", Quat::fromAxisAngle({1, 0, 0}, Radians(leanFwd * 0.36f)) * Quat::fromAxisAngle({0, 1, 0}, Radians(-hipRot * 0.3f)));
        setR("Spine2", Quat::fromAxisAngle({1, 0, 0}, Radians(leanFwd * 0.24f)));
        setR("Neck",   Quat::fromAxisAngle({1, 0, 0}, Radians(-14.0f * reachW - 6.0f * pullW)));
        setR("Head",   Quat::fromAxisAngle({1, 0, 0}, Radians(-10.0f * reachW - 4.0f * pullW)));

        const float leadUp    = smooth01(0.16f, 0.58f, u) * (1.0f - smooth01(0.72f, 0.96f, u));
        const float trailPush = smooth01(0.12f, 0.42f, u) * (1.0f - smooth01(0.45f, 0.72f, u));
        const float trailStep = smooth01(0.50f, 0.78f, u) * (1.0f - smooth01(0.84f, 1.00f, u));

        const float leadThighDeg  = -(isHigh ? 108.0f : 90.0f) * leadUp - 16.0f * recW;
        const float leadKneeDeg   =  (isHigh ? 120.0f : 105.0f) * leadUp + 28.0f * recW;
        const float trailThighDeg =  16.0f * trailPush - 58.0f * trailStep - 14.0f * recW;
        const float trailKneeDeg  =  26.0f * trailPush + 74.0f * trailStep + 22.0f * recW;

        const float lThigh = (sign > 0.0f) ? leadThighDeg  : trailThighDeg;
        const float lKnee  = (sign > 0.0f) ? leadKneeDeg   : trailKneeDeg;
        const float rThigh = (sign > 0.0f) ? trailThighDeg : leadThighDeg;
        const float rKnee  = (sign > 0.0f) ? trailKneeDeg  : leadKneeDeg;

        setR("LeftUpLeg",  Quat::fromAxisAngle({1, 0, 0}, Radians(lThigh)) * Quat::fromAxisAngle({0, 0, 1}, Radians(-3.0f)));
        setR("LeftLeg",    Quat::fromAxisAngle({1, 0, 0}, Radians(lKnee)));
        setR("LeftFoot",   Quat::fromAxisAngle({1, 0, 0}, Radians(-12.0f * (leadUp + trailStep))));
        setR("RightUpLeg", Quat::fromAxisAngle({1, 0, 0}, Radians(rThigh)) * Quat::fromAxisAngle({0, 0, 1}, Radians( 3.0f)));
        setR("RightLeg",   Quat::fromAxisAngle({1, 0, 0}, Radians(rKnee)));
        setR("RightFoot",  Quat::fromAxisAngle({1, 0, 0}, Radians(-12.0f * (leadUp + trailStep))));

        // Natural forward arm reach-and-press posture (downward + forward + bent elbows, zero T-pose!)
        const float downDeg  = Lerp(62.0f, isHigh ? 14.0f : 34.0f, reachW);
        const float fwdDeg   = Lerp(16.0f, isHigh ? 68.0f : 56.0f, reachW);
        const float elbowDeg = Lerp(22.0f, 52.0f, reachW);
        const float clavLift = (isHigh ? 12.0f : 7.0f) * (reachW + pullW * 0.5f);
        setR("LeftShoulder",  Quat::fromAxisAngle({0, 0, 1}, Radians(-clavLift)));
        setR("RightShoulder", Quat::fromAxisAngle({0, 0, 1}, Radians( clavLift)));
        setR("LeftArm",       Quat::fromAxisAngle({0, 0, 1}, Radians(-downDeg)) * Quat::fromAxisAngle({0, 1, 0}, Radians(-fwdDeg)));
        setR("RightArm",      Quat::fromAxisAngle({0, 0, 1}, Radians( downDeg)) * Quat::fromAxisAngle({0, 1, 0}, Radians( fwdDeg)));
        setR("LeftForeArm",   Quat::fromAxisAngle({0, 1, 0}, Radians(-elbowDeg)));
        setR("RightForeArm",  Quat::fromAxisAngle({0, 1, 0}, Radians( elbowDeg)));
    }

    pose = blend(pose, trav, w);
}

// ---------- Analytic Two-Bone IK & Terrain-Adaptive Foot IK Solver ----------
inline Quat shortestArc(const Vec3& aRaw, const Vec3& bRaw) {
    Vec3 a = aRaw.normalized();
    Vec3 b = bRaw.normalized();
    if (a.lengthSq() < 1e-8f || b.lengthSq() < 1e-8f) return Quat{};
    float d = Clamp(Dot(a, b), -1.0f, 1.0f);
    if (d > 0.99995f) return Quat{};
    if (d < -0.9999f) {
        Vec3 ortho = Cross({1.0f, 0.0f, 0.0f}, a);
        if (ortho.lengthSq() < 1e-4f) ortho = Cross({0.0f, 0.0f, 1.0f}, a);
        return Quat::fromAxisAngle(ortho.normalized(), M_PI_F);
    }
    Vec3 c = Cross(a, b);
    return Quat{c.x, c.y, c.z, 1.0f + d}.normalized();
}

inline Quat mat3ToQuat(const Vec3& c0, const Vec3& c1, const Vec3& c2) {
    const float m00 = c0.x, m01 = c1.x, m02 = c2.x;
    const float m10 = c0.y, m11 = c1.y, m12 = c2.y;
    const float m20 = c0.z, m21 = c1.z, m22 = c2.z;
    const float trace = m00 + m11 + m22;
    Quat q;
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        q.w = 0.25f * s;
        q.x = (m21 - m12) / s;
        q.y = (m02 - m20) / s;
        q.z = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(std::max(1e-7f, 1.0f + m00 - m11 - m22)) * 2.0f;
        q.w = (m21 - m12) / s;
        q.x = 0.25f * s;
        q.y = (m01 + m10) / s;
        q.z = (m02 + m20) / s;
    } else if (m11 > m22) {
        const float s = std::sqrt(std::max(1e-7f, 1.0f + m11 - m00 - m22)) * 2.0f;
        q.w = (m02 - m20) / s;
        q.x = (m01 + m10) / s;
        q.y = 0.25f * s;
        q.z = (m12 + m21) / s;
    } else {
        const float s = std::sqrt(std::max(1e-7f, 1.0f + m22 - m00 - m11)) * 2.0f;
        q.w = (m10 - m01) / s;
        q.x = (m02 + m20) / s;
        q.y = (m12 + m21) / s;
        q.z = 0.25f * s;
    }
    return q.normalized();
}

// Constructs the exact rotation mapping orthonormal bind vectors (localAim, localHinge)
// onto (worldAim, worldHinge) with zero axial torsion error.
inline Quat quatFromAimAndHinge(const Vec3& localAim, const Vec3& localHinge,
                                const Vec3& worldAim, const Vec3& worldHinge) {
    const Vec3 a0 = localAim.normalized();
    Vec3 b0 = (localHinge - a0 * Dot(localHinge, a0));
    if (b0.lengthSq() < 1e-6f) b0 = Cross(a0, std::abs(a0.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0});
    b0 = b0.normalized();
    const Vec3 c0 = Cross(a0, b0);

    const Vec3 a1 = worldAim.normalized();
    Vec3 b1 = (worldHinge - a1 * Dot(worldHinge, a1));
    if (b1.lengthSq() < 1e-6f) b1 = Cross(a1, std::abs(a1.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0});
    b1 = b1.normalized();
    const Vec3 c1 = Cross(a1, b1);

    // R = [a1 b1 c1] * transpose([a0 b0 c0])
    const Vec3 col0{a1.x * a0.x + b1.x * b0.x + c1.x * c0.x,
                    a1.y * a0.x + b1.y * b0.x + c1.y * c0.x,
                    a1.z * a0.x + b1.z * b0.x + c1.z * c0.x};
    const Vec3 col1{a1.x * a0.y + b1.x * b0.y + c1.x * c0.y,
                    a1.y * a0.y + b1.y * b0.y + c1.y * c0.y,
                    a1.z * a0.y + b1.z * b0.y + c1.z * c0.y};
    const Vec3 col2{a1.x * a0.z + b1.x * b0.z + c1.x * c0.z,
                    a1.y * a0.z + b1.y * b0.z + c1.y * c0.z,
                    a1.z * a0.z + b1.z * b0.z + c1.z * c0.z};
    return mat3ToQuat(col0, col1, col2);
}

// Decomposes quaternion q = outSwing * twist(axisUnit, outTwistRad)
inline void decomposeSwingTwist(Quat q, const Vec3& axisRaw, Quat& outSwing, float& outTwistRad) {
    q = q.normalized();
    if (q.w < 0.0f) q = {-q.x, -q.y, -q.z, -q.w};
    const Vec3 axis = axisRaw.normalized();
    const float proj = q.x * axis.x + q.y * axis.y + q.z * axis.z;
    const Vec3 tv = axis * proj;
    const Quat twist = Quat{tv.x, tv.y, tv.z, q.w}.normalized();
    const float sinHalf = std::sqrt(twist.x * twist.x + twist.y * twist.y + twist.z * twist.z);
    outTwistRad = 2.0f * std::atan2(sinHalf, twist.w);
    if (proj < 0.0f) outTwistRad = -outTwistRad;
    outSwing = (q * quatConj(twist)).normalized();
}

inline bool solveTwoBoneIK(const Vec3& root, const Vec3& mid, const Vec3& end, const Vec3& target,
                           const Vec3& poleHint, Vec3& outMid, Vec3& outEnd) {
    float l1 = (mid - root).length(), l2 = (end - mid).length();
    if (l1 < 1e-4f || l2 < 1e-4f) return false;
    Vec3 toT = target - root;
    float minD = std::max(0.05f, std::abs(l1 - l2) + 0.01f);
    float maxD = std::max(minD + 0.01f, l1 + l2 - 0.002f);
    float d = Clamp(toT.length(), minD, maxD);
    Vec3 dir = (toT.lengthSq() > 1e-8f) ? toT.normalized() : Vec3{0.0f, -1.0f, 0.0f};
    float cosA = Clamp((l1 * l1 + d * d - l2 * l2) / (2.0f * l1 * d), -1.0f, 1.0f);
    float a = std::acos(cosA);
    Vec3 pole = poleHint - dir * Dot(poleHint, dir);
    if (pole.lengthSq() < 1e-5f) {
        Vec3 fallback = (std::abs(dir.y) < 0.9f) ? Vec3{0.0f, -1.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f};
        pole = fallback - dir * Dot(fallback, dir);
    }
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
        resetLocks();
        return ready_;
    }

    void resetLocks() {
        footLocked_[0] = footLocked_[1] = false;
        lockWeight_[0] = lockWeight_[1] = 0.0f;
        previousValid_[0] = previousValid_[1] = false;
        pelvisOffset_ = footOffset_[0] = footOffset_[1] = 0.0f;
        footNormal_[0] = footNormal_[1] = {0, 1, 0};
    }

    bool isLocked(int side) const { return footLocked_[side]; }
    float lockWeight(int side) const { return lockWeight_[side]; }
    const Vec3& lockedPosition(int side) const { return lockedWorldPos_[side]; }

    template <typename RaycastFn>
    void apply(const Skeleton& sk, Pose& pose, RaycastFn&& raycast, const Vec3& charPos, float charYaw, float dt, float weight = 1.0f, float modelScale = 1.0f) {
        if (!ready_ || weight <= 0.001f) {
            resetLocks();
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
        Vec3  localPinDelta[2] = {{}, {}};
        for (int s = 0; s < 2; s++) {
            Vec3 fLocal = gP[foot_[s]];
            Vec3 fWorld = charPos + rotateY(fLocal * modelScale, charYaw);
            Vec3 footVelocity = previousValid_[s] && dt > 1e-5f ? (fWorld - previousWorldPos_[s]) / (dt * modelScale) : Vec3{};
            previousWorldPos_[s] = fWorld;
            previousValid_[s] = true;

            Vec3 probe = footLocked_[s] ? lockedWorldPos_[s] : fWorld;
            Vec3 rayOrig{probe.x, charPos.y + (maxStepUp + 0.45f) * modelScale, probe.z};
            Vec3 hitPoint{}, hitNormal{0, 1, 0};
            bool hasGround = raycast(rayOrig, Vec3{0, -1, 0}, (maxStepUp + maxStepDn + 0.9f) * modelScale, hitPoint, hitNormal) && hitNormal.y > 0.45f;
            float groundLocalY = hasGround ? (hitPoint.y - charPos.y) / modelScale : 0.0f;
            float heightAboveFloor = fLocal.y - footHeight - groundLocalY;
            float horizontalSpeed = std::sqrt(footVelocity.x * footVelocity.x + footVelocity.z * footVelocity.z);
            bool lowFoot = fLocal.y - footHeight < 0.068f;
            if (!footLocked_[s]) {
                if (hasGround && lowFoot && heightAboveFloor < 0.072f && horizontalSpeed < 1.85f && std::abs(footVelocity.y) < 0.85f && lockWeight_[s] < 0.14f) {
                    footLocked_[s] = true;
                    lockedWorldPos_[s] = {fWorld.x, hitPoint.y + footHeight * modelScale, fWorld.z};
                }
            } else {
                Vec3 drift = (fWorld - lockedWorldPos_[s]) / modelScale;
                float driftSq = drift.x * drift.x + drift.z * drift.z;
                if (!hasGround || fLocal.y - footHeight > 0.088f || heightAboveFloor > 0.088f || footVelocity.y > 1.15f || driftSq > 0.32f * 0.32f) {
                    footLocked_[s] = false;
                }
            }
            float lockRate = footLocked_[s] ? 32.0f : 20.0f;
            lockWeight_[s] = Lerp(lockWeight_[s], footLocked_[s] ? 1.0f : 0.0f, -std::expm1(-dt * lockRate));
            if (lockWeight_[s] > 0.001f) {
                Vec3 rawPin = rotateY((lockedWorldPos_[s] - fWorld) / modelScale, -charYaw);
                rawPin.y = 0.0f;
                float pinLen = rawPin.length();
                // 0.20 m covers the foot travel of a single pivot step. Beyond that
                // the plant releases instead of stretching the leg under the body.
                if (pinLen > 0.20f) rawPin = rawPin * (0.20f / pinLen);
                localPinDelta[s] = rawPin * (lockWeight_[s] * weight);
            }

            if (hasGround) {
                float stanceW = Clamp(1.0f - (fLocal.y - footHeight) / 0.14f, 0.0f, 1.0f);
                float antiPenetration = std::max(0.0f, (groundLocalY + footHeight) - fLocal.y);
                if (std::abs(groundLocalY) > 0.02f) {
                    targetOffset[s] = Clamp(groundLocalY * stanceW + antiPenetration * (1.0f - stanceW), -maxStepDn, maxStepUp);
                } else {
                    targetOffset[s] = Clamp(antiPenetration, 0.0f, 0.30f);
                }
                localNormal[s] = rotateY(hitNormal, -charYaw).normalized();
            }
            const float curAntiPen = hasGround ? std::max(0.0f, (groundLocalY + footHeight) - fLocal.y) : 0.0f;
            const float offsetRate = (curAntiPen > 0.025f && targetOffset[s] > footOffset_[s]) ? 48.0f : 16.0f;
            footOffset_[s] = Lerp(footOffset_[s], targetOffset[s], -std::expm1(-dt * offsetRate));
            footNormal_[s] = Lerp(footNormal_[s], localNormal[s], -std::expm1(-dt * 14.0f)).normalized();
        }

        float desiredPelvis = std::min({0.0f, footOffset_[0], footOffset_[1]});
        // Reach-preserving pelvis cushion: if a horizontal stance pin stretches either leg near
        // full extension during a wide stop/pivot, lower the pelvis slightly so knees never snap straight!
        for (int s = 0; s < 2; s++) {
            if (localPinDelta[s].lengthSq() < 1e-5f) continue;
            const Vec3 hipP = gP[upLeg_[s]], kneeP = gP[leg_[s]], ankP = gP[foot_[s]];
            const float maxReach = ((kneeP - hipP).length() + (ankP - kneeP).length()) * 0.985f;
            const Vec3 pinnedAnk{ankP.x + localPinDelta[s].x, ankP.y + footOffset_[s], ankP.z + localPinDelta[s].z};
            const Vec3 d = pinnedAnk - hipP;
            if (d.length() > maxReach) {
                const float hSq = d.x * d.x + d.z * d.z;
                if (hSq < maxReach * maxReach) {
                    const float maxVert = std::sqrt(maxReach * maxReach - hSq);
                    const float curVert = std::max(0.0f, hipP.y - pinnedAnk.y);
                    desiredPelvis = std::min(desiredPelvis, -(curVert - maxVert));
                }
            }
        }
        desiredPelvis = Clamp(desiredPelvis, -maxStepDn, 0.0f);
        pelvisOffset_ = Lerp(pelvisOffset_, desiredPelvis, -std::expm1(-dt * 10.0f));
        pose.t[hips_].y += pelvisOffset_ * weight;
        fk();

        for (int s = 0; s < 2; s++) {
            int iU = upLeg_[s], iL = leg_[s], iF = foot_[s];
            Vec3 hipP = gP[iU], kneeP = gP[iL], ankP = gP[iF];
            float swingFade = Clamp(1.0f - (ankP.y - footHeight - 0.02f) * 5.0f, 0.0f, 1.0f) * weight;
            float netOffset = (footOffset_[s] - pelvisOffset_) * swingFade;
            if (std::abs(netOffset) < 0.002f && localPinDelta[s].lengthSq() < 1e-6f && footNormal_[s].y > 0.995f) continue;

            Vec3 targetAnk = ankP;
            targetAnk.x += localPinDelta[s].x;
            targetAnk.y += netOffset;
            targetAnk.z += localPinDelta[s].z;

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
            // Swing feet keep the clip's ankle. Planted feet take the ground angle,
            // and the blend follows how locked the plant is, not a flat 0/1 switch.
            const float plant = Clamp(std::max(lockWeight_[s], swingFade), 0.0f, 1.0f);
            Quat slopeRot = Slerp(Quat{}, shortestArc({0, 1, 0}, n), swingFade * plant);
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
    bool footLocked_[2] = {false, false};
    float lockWeight_[2] = {0.0f, 0.0f};
    Vec3 lockedWorldPos_[2] = {{}, {}};
    Vec3 previousWorldPos_[2] = {{}, {}};
    bool previousValid_[2] = {false, false};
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

        // Resolve arm, elbow-hinge, palm & progressive twist bones for UE5 Control-Rig quality IK
        spine05_ = m.bone("spine_05");
        if (spine05_ < 0) spine05_ = m.bone("spine_03");
        armChains_[0] = {
            m.bone("clavicle_l"), m.bone("upperarm_l"), m.bone("lowerarm_l"), m.bone("hand_l"),
            m.bone("upperarm_twist_01_l"), m.bone("upperarm_twist_02_l"),
            m.bone("lowerarm_twist_01_l"), m.bone("lowerarm_twist_02_l")
        };
        armChains_[1] = {
            m.bone("clavicle_r"), m.bone("upperarm_r"), m.bone("lowerarm_r"), m.bone("hand_r"),
            m.bone("upperarm_twist_01_r"), m.bone("upperarm_twist_02_r"),
            m.bone("lowerarm_twist_01_r"), m.bone("lowerarm_twist_02_r")
        };
        isUnderArm_[0].assign(nb, 0);
        isUnderArm_[1].assign(nb, 0);
        legChains_[0] = {
            m.bone("thigh_l"), m.bone("calf_l"), m.bone("foot_l"), m.bone("ball_l"),
            m.bone("thigh_twist_01_l"), m.bone("thigh_twist_02_l"),
            m.bone("calf_twist_01_l"), m.bone("calf_twist_02_l")
        };
        legChains_[1] = {
            m.bone("thigh_r"), m.bone("calf_r"), m.bone("foot_r"), m.bone("ball_r"),
            m.bone("thigh_twist_01_r"), m.bone("thigh_twist_02_r"),
            m.bone("calf_twist_01_r"), m.bone("calf_twist_02_r")
        };
        isUnderLeg_[0].assign(nb, 0);
        isUnderLeg_[1].assign(nb, 0);
        fingerTier_.assign(nb, 0);
        auto isDescendant = [&](int node, int anc) {
            if (anc < 0) return false;
            int cur = node;
            for (int hop = 0; hop < 32 && cur >= 0; ++hop) {
                if (cur == anc) return true;
                cur = parent_[cur];
            }
            return false;
        };
        for (size_t k = 0; k < nb; ++k) {
            const std::string& nm = names_[k];
            if (nm.find("index_01") != std::string::npos || nm.find("middle_01") != std::string::npos ||
                nm.find("ring_01")  != std::string::npos || nm.find("pinky_01")  != std::string::npos) {
                fingerTier_[k] = 1;
            } else if ((nm.find("index_02") != std::string::npos || nm.find("index_03") != std::string::npos ||
                        nm.find("middle_02") != std::string::npos || nm.find("middle_03") != std::string::npos ||
                        nm.find("ring_02") != std::string::npos || nm.find("ring_03") != std::string::npos ||
                        nm.find("pinky_02") != std::string::npos || nm.find("pinky_03") != std::string::npos)) {
                fingerTier_[k] = 2;
            } else if (nm.find("thumb_") != std::string::npos) {
                fingerTier_[k] = 3;
            }
        }
        for (int s = 0; s < 2; ++s) {
            const ArmChain& ch = armChains_[s];
            const char* midN  = (s == 0) ? "middle_01_l" : "middle_01_r";
            const char* idxN  = (s == 0) ? "index_01_l"  : "index_01_r";
            const char* pnkN  = (s == 0) ? "pinky_01_l"  : "pinky_01_r";
            const int iMid = m.bone(midN), iIdx = m.bone(idxN), iPnk = m.bone(pnkN);
            Vec3 fwdBind  = (iMid >= 0 && ch.Hand >= 0) ? (p0_[iMid] - p0_[ch.Hand]).normalized()
                                                        : ((ch.Hand >= 0 && ch.LowerArm >= 0) ? (p0_[ch.Hand] - p0_[ch.LowerArm]).normalized() : Vec3{0.0f, -1.0f, 0.0f});
            Vec3 sideBind = (iIdx >= 0 && iPnk >= 0) ? (p0_[iIdx] - p0_[iPnk]).normalized()
                                                     : ((s == 0) ? Vec3{0.0f, 0.0f, -1.0f} : Vec3{0.0f, 0.0f, 1.0f});
            Vec3 palmBind = Cross(fwdBind, sideBind).normalized();
            if (palmBind.lengthSq() < 1e-4f) {
                palmBind = (s == 0) ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{-1.0f, 0.0f, 0.0f};
            }
            const Vec3 motoArmAim   = (s == 0) ? Vec3{-1.0f, 0.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
            const Vec3 motoElbowAxis = (s == 0) ? Vec3{0.0f, -1.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f};
            if (ch.Hand >= 0) {
                const Vec3 inwardDown = (Vec3{0.0f, -0.75f, 0.0f} + (p0_[pelvis_] - p0_[ch.Hand]).normalized()).normalized();
                if (Dot(palmBind, inwardDown) < 0.0f) palmBind = -palmBind;
                handLocalFwd_[s]  = quatConj(r0_[ch.Hand]).rotate(fwdBind).normalized();
                handLocalPalm_[s] = quatConj(r0_[ch.Hand]).rotate(palmBind).normalized();
                handLocalCurl_[s] = Cross(handLocalPalm_[s], handLocalFwd_[s]).normalized();
                // Zero-holonomy orthonormal wrist retargeting: aligns BOTH finger aim AND palm normal
                // with Motorica's T-pose (-X/+X aim, -Y palm), eliminating ~25 deg A-pose wrist twist!
                if (mapTo_[ch.Hand] >= 0) {
                    qfix_[ch.Hand] = quatFromAimAndHinge(fwdBind, palmBind, motoArmAim, Vec3{0.0f, -1.0f, 0.0f});
                }
            }
            if (ch.UpperArm >= 0 && ch.LowerArm >= 0 && ch.Hand >= 0) {
                const Vec3 uBind = (p0_[ch.LowerArm] - p0_[ch.UpperArm]).normalized();
                const Vec3 fBind = (p0_[ch.Hand] - p0_[ch.LowerArm]).normalized();
                Vec3 hBind = Cross(uBind, fBind);
                if (hBind.lengthSq() < 1e-4f) hBind = motoElbowAxis;
                hBind = hBind.normalized();
                if (Dot(hBind, motoElbowAxis) < 0.0f) hBind = -hBind;
                uLocalAim_[s]   = quatConj(r0_[ch.UpperArm]).rotate(uBind).normalized();
                uLocalHinge_[s] = quatConj(r0_[ch.UpperArm]).rotate(hBind).normalized();
                lLocalAim_[s]   = quatConj(r0_[ch.LowerArm]).rotate(fBind).normalized();
                lLocalHinge_[s] = quatConj(r0_[ch.LowerArm]).rotate(hBind).normalized();
                bindHandRelLo_[s] = (quatConj(r0_[ch.LowerArm]) * r0_[ch.Hand]).normalized();
                if (ch.Clavicle >= 0) {
                    bindClavRelUpper_[s] = (quatConj(r0_[ch.Clavicle]) * r0_[ch.UpperArm]).normalized();
                }
                // Orthonormal hinge-locked T-pose calibration for UpperArm & LowerArm:
                // guarantees 0.00 deg axial twist discontinuity across the elbow joint!
                if (mapTo_[ch.UpperArm] >= 0) {
                    qfix_[ch.UpperArm] = quatFromAimAndHinge(uBind, hBind, motoArmAim, motoElbowAxis);
                }
                if (mapTo_[ch.LowerArm] >= 0) {
                    qfix_[ch.LowerArm] = quatFromAimAndHinge(fBind, hBind, motoArmAim, motoElbowAxis);
                }
            }
            const LegChain& lc = legChains_[s];
            if (lc.Thigh >= 0 && lc.Calf >= 0 && lc.Foot >= 0) {
                const Vec3 tBind = (p0_[lc.Calf] - p0_[lc.Thigh]).normalized();
                const Vec3 cBind = (p0_[lc.Foot] - p0_[lc.Calf]).normalized();
                tLocalAim_[s] = quatConj(r0_[lc.Thigh]).rotate(tBind).normalized();
                cLocalAim_[s] = quatConj(r0_[lc.Calf]).rotate(cBind).normalized();
                bindThighRelPelvis_[s] = (quatConj(r0_[pelvis_]) * r0_[lc.Thigh]).normalized();
                bindFootRelCalf_[s]    = (quatConj(r0_[lc.Calf]) * r0_[lc.Foot]).normalized();
                if (mapTo_[lc.Thigh] >= 0 && mapTo_[lc.Calf] >= 0) {
                    const Vec3 mtBind = (mp0_[mapTo_[lc.Calf]] - mp0_[mapTo_[lc.Thigh]]).normalized();
                    qfix_[lc.Thigh] = quatFromAimAndHinge(tBind, Vec3{1.0f, 0.0f, 0.0f}, mtBind, Vec3{1.0f, 0.0f, 0.0f});
                }
                if (mapTo_[lc.Calf] >= 0 && mapTo_[lc.Foot] >= 0) {
                    const Vec3 mcBind = (mp0_[mapTo_[lc.Foot]] - mp0_[mapTo_[lc.Calf]]).normalized();
                    qfix_[lc.Calf] = quatFromAimAndHinge(cBind, Vec3{1.0f, 0.0f, 0.0f}, mcBind, Vec3{1.0f, 0.0f, 0.0f});
                }
                if (lc.Ball >= 0 && mapTo_[lc.Foot] >= 0 && mapTo_[lc.Ball] >= 0) {
                    const Vec3 fbBind  = (p0_[lc.Ball] - p0_[lc.Foot]).normalized();
                    const Vec3 mfbBind = (mp0_[mapTo_[lc.Ball]] - mp0_[mapTo_[lc.Foot]]).normalized();
                    qfix_[lc.Foot] = quatFromAimAndHinge(fbBind, Vec3{1.0f, 0.0f, 0.0f}, mfbBind, Vec3{1.0f, 0.0f, 0.0f});
                    qfix_[lc.Ball] = qfix_[lc.Foot];
                }
            }
            const int anc = (ch.Clavicle >= 0) ? ch.Clavicle : ch.UpperArm;
            for (size_t k = 0; k < nb; ++k) {
                if (isDescendant(static_cast<int>(k), anc)) {
                    isUnderArm_[s][k] = 1;
                }
                if (isDescendant(static_cast<int>(k), legChains_[s].Thigh)) {
                    isUnderLeg_[s][k] = 1;
                }
            }
        }

        ok_ = mapped >= 20;
        return ok_;
    }

    bool ready() const { return ok_; }

    void evaluate(const Pose& pose, std::vector<Hela::Mat4>& outHelaPalette,
                  std::unordered_map<std::string, Hela::Mat4>* outBoneGlobals = nullptr,
                  float sprintHandCurl = 0.0f) {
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
        applyControlRigTwistAndFingers(sprintHandCurl, outHelaPalette, outBoneGlobals);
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

    void applyWorldTraversalSupportIK(const Vec3& charFeetPos, float charYawRad, float modelScale,
                                      const TraversalRenderState& state,
                                      std::vector<Hela::Mat4>& outHelaPalette,
                                      std::unordered_map<std::string, Hela::Mat4>* outBoneGlobals = nullptr) {
        if (!ok_ || pk_.size() != parent_.size() || state.Mode == TraversalMode::VaultOver) return;
        const size_t nb = parent_.size();
        const float invScale = 1.0f / modelScale;
        auto toModel = [&](const Hela::Vec3& p) {
            return rotateY(Vec3{p.x, p.y, p.z} - charFeetPos, -charYawRad) * invScale;
        };
        const Vec3 normal = rotateY({state.HandSurfaceNormal.x, state.HandSurfaceNormal.y,
                                    state.HandSurfaceNormal.z}, -charYawRad).normalized();
        const Vec3 forward = (Vec3{0, 0, -1} - normal * Dot(Vec3{0, 0, -1}, normal)).normalized();
        const Vec3 wrists[2] = {toModel(state.LeftHandWorld) + normal * 0.008f - forward * 0.042f,
                                toModel(state.RightHandWorld) + normal * 0.008f - forward * 0.042f};
        const float hands[2] = {state.LeftHandIKWeight, state.RightHandIKWeight};
        Vec3 offset{};
        // The pelvis follows reachable support contacts before the limb solvers, never stretching the arms.
        for (int iteration = 0; iteration < 8; ++iteration) {
            Vec3 correction{};
            float totalWeight = 0.0f;
            for (int side = 0; side < 2; ++side) {
                const auto& arm = armChains_[side];
                if (arm.UpperArm < 0 || arm.LowerArm < 0 || arm.Hand < 0 || hands[side] <= 0.001f) continue;
                const float length = (pk_[arm.LowerArm] - pk_[arm.UpperArm]).length() +
                                     (pk_[arm.Hand] - pk_[arm.LowerArm]).length();
                const Vec3 delta = pk_[arm.UpperArm] + offset - wrists[side];
                const float distance = delta.length();
                const float reachable = Clamp(distance, length * 0.55f, length * 0.96f);
                const float weight = hands[side] * hands[side] * (3.0f - 2.0f * hands[side]);
                if (distance > 1e-5f) correction += delta * ((reachable / distance - 1.0f) * weight);
                const float forwardOverreach = Dot(delta, forward) + 0.16f;
                if (forwardOverreach > 0.0f) correction -= forward * (forwardOverreach * weight);
                totalWeight += weight;
            }
            if (totalWeight <= 0.001f) break;
            offset += correction / totalWeight;
            const float distance = offset.length();
            if (distance > 0.75f) offset = offset * (0.75f / distance);
        }
        const float supportWeight = std::max(hands[0], hands[1]);
        offset = offset * (supportWeight * supportWeight * (3.0f - 2.0f * supportWeight));
        for (size_t k = 0; k < nb; ++k) {
            int ancestor = static_cast<int>(k);
            while (ancestor >= 0 && ancestor != pelvis_) ancestor = parent_[ancestor];
            if (ancestor == pelvis_) pk_[k] += offset;
        }

        const Vec3 targets[2] = {toModel(state.LeftFootWorld), toModel(state.RightFootWorld)};
        const float weights[2] = {state.LeftFootIKWeight, state.RightFootIKWeight};
        for (int side = 0; side < 2; ++side) {
            const auto& leg = legChains_[side];
            if (leg.Thigh < 0 || leg.Calf < 0 || leg.Foot < 0 || weights[side] <= 0.001f) continue;
            const float w = weights[side] * weights[side] * (3.0f - 2.0f * weights[side]);
            std::vector<Quat> relative(nb);
            for (size_t k = 0; k < nb; ++k)
                if (isUnderLeg_[side][k] && parent_[k] >= 0)
                    relative[k] = (quatConj(rk_[parent_[k]]) * rk_[k]).normalized();
            const Vec3 thigh = pk_[leg.Thigh], calf = pk_[leg.Calf], foot = pk_[leg.Foot];
            const Vec3 target = targets[side] + normal * p0_[leg.Foot].y;
            Vec3 newCalf{}, newFoot{};
            if (!solveTwoBoneIK(thigh, calf, foot, target, {0, 0, -1}, newCalf, newFoot)) continue;
            const Quat upper = (shortestArc(calf - thigh, newCalf - thigh) * rk_[leg.Thigh]).normalized();
            const Quat lower = (shortestArc(foot - calf, newFoot - newCalf) * rk_[leg.Calf]).normalized();
            const Vec3 footUp = (rk_[leg.Foot] * quatConj(r0_[leg.Foot])).rotate({0, 1, 0});
            const Quat ankle = (shortestArc(footUp, normal) * rk_[leg.Foot]).normalized();
            rk_[leg.Thigh] = Slerp(rk_[leg.Thigh], upper, w).normalized();
            pk_[leg.Calf] = thigh + rk_[leg.Thigh].rotate(local_[leg.Calf]);
            rk_[leg.Calf] = Slerp((rk_[leg.Thigh] * relative[leg.Calf]).normalized(), lower, w).normalized();
            pk_[leg.Foot] = pk_[leg.Calf] + rk_[leg.Calf].rotate(local_[leg.Foot]);
            rk_[leg.Foot] = Slerp(rk_[leg.Foot], ankle, w).normalized();
            for (size_t k = 0; k < nb; ++k) {
                if (!isUnderLeg_[side][k] || static_cast<int>(k) == leg.Thigh ||
                    static_cast<int>(k) == leg.Calf || static_cast<int>(k) == leg.Foot) continue;
                pk_[k] = pk_[parent_[k]] + rk_[parent_[k]].rotate(local_[k]);
                rk_[k] = (rk_[parent_[k]] * relative[k]).normalized();
            }
        }
        for (size_t k = 0; k < nb; ++k) {
            palette_[k] = Mat4::translate(pk_[k]) * Mat4::rotate(rk_[k]) * inv_[k];
            outHelaPalette[k] = palette_[k].toHela();
            if (outBoneGlobals && !names_[k].empty())
                (*outBoneGlobals)[names_[k]] = (Mat4::translate(pk_[k]) * Mat4::rotate(rk_[k])).toHela();
        }
    }

    // World-space Kong/Speed-Vault Pelvis Support & Guaranteed Zero-Clipping Leg Clearance IK
    template <typename RaycastFn>
    void applyWorldVaultLegClearance(const Vec3& charFeetPos, float charYawRad, float modelScale,
                                     const TraversalRenderState& state,
                                     RaycastFn&& raycast,
                                     std::vector<Hela::Mat4>& outHelaPalette,
                                     std::unordered_map<std::string, Hela::Mat4>* outBoneGlobals = nullptr) {
        if (!ok_ || pk_.size() != parent_.size() || state.Mode != TraversalMode::VaultOver) return;
        const size_t nb = parent_.size();
        const float safeScale = std::max(modelScale, 0.05f);
        const float invScale = 1.0f / safeScale;
        const float u = Clamp(state.Phase, 0.0f, 1.0f);

        auto toWorld = [&](const Vec3& mPos) -> Vec3 {
            return charFeetPos + rotateY(mPos * safeScale, charYawRad);
        };
        auto toModel = [&](const Vec3& wPos) -> Vec3 {
            return rotateY(wPos - charFeetPos, -charYawRad) * invScale;
        };
        auto smooth01 = [](float e0, float e1, float x) {
            const float t = Clamp((x - e0) / std::max(e1 - e0, 1e-5f), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        };

        const Vec3 frontPt{state.ObstacleFrontPoint.x, state.ObstacleTopY, state.ObstacleFrontPoint.z};
        Vec3 intoWall{-state.ObstacleWallNormalXZ.x, 0.0f, -state.ObstacleWallNormalXZ.z};
        if (intoWall.lengthSq() < 1e-4f) intoWall = yawForward(charYawRad);
        else intoWall = intoWall.normalized();
        const float depth = std::max(state.ObstacleDepth, 0.35f);
        const float topYModel = (state.ObstacleTopY - charFeetPos.y) * invScale;

        auto alongObstacle = [&](const Vec3& wPos) -> float {
            const Vec3 d{wPos.x - frontPt.x, 0.0f, wPos.z - frontPt.z};
            return Dot(d, intoWall);
        };

        auto shiftPelvisHierarchy = [&](const Vec3& deltaM) {
            if (deltaM.lengthSq() < 1e-9f) return;
            for (size_t k = 0; k < nb; ++k) {
                int anc = static_cast<int>(k);
                while (anc >= 0 && anc != pelvis_) anc = parent_[anc];
                if (anc == pelvis_) pk_[k] += deltaM;
            }
        };

        // 1. Arm-reach pelvis support so planted palms stay glued to the hurdle top while strictly protecting hurdle clearance
        const float handW = std::max(state.LeftHandIKWeight, state.RightHandIKWeight);
        if (handW > 0.01f) {
            const Vec3 normal = rotateY({state.HandSurfaceNormal.x, state.HandSurfaceNormal.y,
                                         state.HandSurfaceNormal.z}, -charYawRad).normalized();
            const Vec3 forward = (Vec3{0, 0, -1} - normal * Dot(Vec3{0, 0, -1}, normal)).normalized();
            const Vec3 wrists[2] = {
                toModel({state.LeftHandWorld.x, state.LeftHandWorld.y, state.LeftHandWorld.z}) + normal * 0.008f - forward * 0.042f,
                toModel({state.RightHandWorld.x, state.RightHandWorld.y, state.RightHandWorld.z}) + normal * 0.008f - forward * 0.042f
            };
            const float hands[2] = {state.LeftHandIKWeight, state.RightHandIKWeight};
            Vec3 offset{};
            for (int iter = 0; iter < 8; ++iter) {
                Vec3 corr{};
                float totW = 0.0f;
                for (int side = 0; side < 2; ++side) {
                    const auto& arm = armChains_[side];
                    if (arm.UpperArm < 0 || arm.LowerArm < 0 || arm.Hand < 0 || hands[side] <= 0.01f) continue;
                    const float armLen = (pk_[arm.LowerArm] - pk_[arm.UpperArm]).length() +
                                         (pk_[arm.Hand] - pk_[arm.LowerArm]).length();
                    const Vec3 d = pk_[arm.UpperArm] + offset - wrists[side];
                    const float dist = d.length();
                    const float reachable = Clamp(dist, armLen * 0.58f, armLen * 0.92f);
                    if (dist > 1e-5f) {
                        const float w = hands[side] * hands[side] * (3.0f - 2.0f * hands[side]);
                        corr += d * ((reachable / dist - 1.0f) * w);
                        totW += w;
                    }
                }
                if (totW <= 0.01f) break;
                offset += corr / totW;
            }
            // Never let arm-reach drop pelvis below safe clearance above the obstacle top!
            const float minSafePelvisY = topYModel + 0.34f;
            if (pelvis_ >= 0 && pk_[pelvis_].y + offset.y < minSafePelvisY) {
                offset.y = minSafePelvisY - pk_[pelvis_].y;
            }
            offset.x = Clamp(offset.x, -0.18f, 0.18f);
            offset.z = Clamp(offset.z, -0.32f, 0.32f);
            shiftPelvisHierarchy(offset * (handW * handW * (3.0f - 2.0f * handW)));
        }

        // 2. Ensure pelvis & thighs themselves have enough vertical room over the obstacle footprint
        const float pelvisAlong = (pelvis_ >= 0) ? alongObstacle(toWorld(pk_[pelvis_])) : -1.0f;
        if (pelvis_ >= 0 && u > 0.06f && pelvisAlong > -0.35f * safeScale && pelvisAlong < (depth + 0.35f) * safeScale) {
            const float minPelvisOverTop = topYModel + 0.34f;
            if (pk_[pelvis_].y < minPelvisOverTop) {
                const float gate = smooth01(-0.35f * safeScale, -0.08f * safeScale, pelvisAlong) *
                                   (1.0f - smooth01((depth + 0.08f) * safeScale, (depth + 0.35f) * safeScale, pelvisAlong));
                shiftPelvisHierarchy({0.0f, (minPelvisOverTop - pk_[pelvis_].y) * gate, 0.0f});
            }
        }

        // 3. Per-leg analytical Two-Bone IK obstacle clearance (active through full vault completion u -> 1.0!)
        const float phaseGate = smooth01(0.03f, 0.10f, u);
        for (int side = 0; side < 2; ++side) {
            const auto& leg = legChains_[side];
            if (leg.Thigh < 0 || leg.Calf < 0 || leg.Foot < 0) continue;

            const Vec3 wCalf = toWorld(pk_[leg.Calf]);
            const Vec3 wFoot = toWorld(pk_[leg.Foot]);
            const Vec3 wBall = (leg.Ball >= 0) ? toWorld(pk_[leg.Ball]) : wFoot;

            const float aCalf = alongObstacle(wCalf);
            const float aFoot = alongObstacle(wFoot);
            const float aBall = alongObstacle(wBall);

            auto spanWeight = [&](float a) -> float {
                const float inW  = smooth01(-0.24f * safeScale, -0.05f * safeScale, a);
                const float outW = 1.0f - smooth01((depth + 0.05f) * safeScale, (depth + 0.24f) * safeScale, a);
                return inW * outW;
            };
            float clearW = std::max({spanWeight(aCalf), spanWeight(aFoot), spanWeight(aBall)}) * phaseGate;

            // Also probe real physics collider directly beneath foot & ball to catch beveled/wide caps
            float obstacleWorldTop = state.ObstacleTopY;
            auto probeTop = [&](const Vec3& wp) {
                Vec3 hitP{}, hitN{};
                const Vec3 orig{wp.x, std::max(wp.y, state.ObstacleTopY) + 0.45f * safeScale, wp.z};
                if (raycast(orig, Vec3{0.0f, -1.0f, 0.0f}, 1.25f * safeScale, hitP, hitN) && hitN.y >= 0.50f) {
                    if (hitP.y >= state.ObstacleTopY - 0.18f * safeScale) {
                        obstacleWorldTop = std::max(obstacleWorldTop, hitP.y);
                        clearW = std::max(clearW, phaseGate);
                    }
                }
            };
            if (phaseGate > 0.02f) {
                probeTop(wFoot);
                probeTop(wBall);
            }
            if (clearW <= 0.005f) continue;

            const float surfTopM = (obstacleWorldTop - charFeetPos.y) * invScale;
            const float ballDropM = (leg.Ball >= 0) ? std::max(0.0f, pk_[leg.Foot].y - pk_[leg.Ball].y) : 0.04f;
            const float minFootM = surfTopM + std::max(p0_[leg.Foot].y, 0.08f) + ballDropM + 0.085f;
            const float minCalfM = surfTopM + 0.12f;

            const float footDeficit = minFootM - pk_[leg.Foot].y;
            const float calfDeficit = minCalfM - pk_[leg.Calf].y;
            if (footDeficit <= 0.002f && calfDeficit <= 0.002f) continue;

            std::vector<Quat> relative(nb);
            for (size_t k = 0; k < nb; ++k) {
                if (isUnderLeg_[side][k] && parent_[k] >= 0) {
                    relative[k] = (quatConj(rk_[parent_[k]]) * rk_[k]).normalized();
                }
            }

            const Vec3 thigh = pk_[leg.Thigh], calf = pk_[leg.Calf], foot = pk_[leg.Foot];
            const float sideSign = (side == 0) ? -1.0f : 1.0f;
            Vec3 targetFoot = foot;
            targetFoot.y = std::max(foot.y, minFootM);
            // Pull tucked ankle slightly forward and outward in model space so knee folds cleanly high above the hurdle
            targetFoot.z -= 0.05f * clearW;
            targetFoot.x += sideSign * 0.04f * clearW;

            // Clamp target inside comfortable folded leg radius while keeping Y >= minFootM
            const float l1 = (calf - thigh).length();
            const float l2 = (foot - calf).length();
            const float minReach = std::max(0.14f, std::abs(l1 - l2) + 0.05f);
            const float maxReach = std::max(minReach + 0.05f, (l1 + l2) * 0.92f);
            Vec3 toT = targetFoot - thigh;
            if (toT.length() < minReach) {
                targetFoot = thigh + Vec3{sideSign * 0.06f, std::max(targetFoot.y - thigh.y, -0.05f), -0.14f}.normalized() * minReach;
                targetFoot.y = std::max(targetFoot.y, minFootM);
            } else if (toT.length() > maxReach) {
                targetFoot = thigh + toT.normalized() * maxReach;
            }

            const Vec3 highForwardPole = Vec3{sideSign * 0.28f, 0.58f, -1.0f}.normalized();
            Vec3 newCalf{}, newFoot{};
            if (!solveTwoBoneIK(thigh, calf, foot, targetFoot, highForwardPole, newCalf, newFoot)) continue;

            // If knee still dips near obstacle top, bias pole even higher upward
            if (newCalf.y < minCalfM) {
                const Vec3 higherPole = Vec3{sideSign * 0.22f, 0.95f, -0.75f}.normalized();
                solveTwoBoneIK(thigh, calf, foot, targetFoot, higherPole, newCalf, newFoot);
            }

            const Quat upper = (shortestArc(calf - thigh, newCalf - thigh) * rk_[leg.Thigh]).normalized();
            const Quat lower = (shortestArc(foot - calf, newFoot - newCalf) * rk_[leg.Calf]).normalized();
            rk_[leg.Thigh] = Slerp(rk_[leg.Thigh], upper, clearW).normalized();
            pk_[leg.Calf]  = thigh + rk_[leg.Thigh].rotate(local_[leg.Calf]);
            rk_[leg.Calf]  = Slerp((rk_[leg.Thigh] * relative[leg.Calf]).normalized(), lower, clearW).normalized();
            pk_[leg.Foot]  = pk_[leg.Calf] + rk_[leg.Calf].rotate(local_[leg.Foot]);
            // Dorsiflex ankle slightly upward so toes never droop toward the hurdle top
            const Quat footDorsi = (Quat::fromAxisAngle({1, 0, 0}, Radians(-18.0f * clearW)) * rk_[leg.Calf] * relative[leg.Foot]).normalized();
            rk_[leg.Foot]  = Slerp(rk_[leg.Foot], footDorsi, clearW).normalized();

            for (size_t k = 0; k < nb; ++k) {
                if (!isUnderLeg_[side][k] || static_cast<int>(k) == leg.Thigh ||
                    static_cast<int>(k) == leg.Calf || static_cast<int>(k) == leg.Foot) continue;
                pk_[k] = pk_[parent_[k]] + rk_[parent_[k]].rotate(local_[k]);
                rk_[k] = (rk_[parent_[k]] * relative[k]).normalized();
            }

            // Final hard anti-penetration residual check on Ball/Foot/Calf: lift pelvis minimally if leg geometry alone couldn't clear
            float lowestBoneY = std::min(pk_[leg.Foot].y - 0.04f, pk_[leg.Calf].y - 0.05f);
            if (leg.Ball >= 0) lowestBoneY = std::min(lowestBoneY, pk_[leg.Ball].y - 0.025f);
            const float hardFloorM = surfTopM + 0.045f;
            if (lowestBoneY < hardFloorM) {
                shiftPelvisHierarchy({0.0f, (hardFloorM - lowestBoneY) * clearW, 0.0f});
            }
        }

        for (size_t k = 0; k < nb; ++k) {
            palette_[k] = Mat4::translate(pk_[k]) * Mat4::rotate(rk_[k]) * inv_[k];
            outHelaPalette[k] = palette_[k].toHela();
            if (outBoneGlobals && !names_[k].empty())
                (*outBoneGlobals)[names_[k]] = (Mat4::translate(pk_[k]) * Mat4::rotate(rk_[k])).toHela();
        }
    }

    // World-space Airborne Jump Obstacle Leg-Clearance IK:
    // Whenever a jumping player swings a foot/shin over a raised hurdle/ledge, smoothly tuck that leg over the surface!
    template <typename RaycastFn>
    void applyWorldAirborneLegClearance(const Vec3& charFeetPos, float charYawRad, float modelScale,
                                        float takeoffGroundY, float velY,
                                        RaycastFn&& raycast,
                                        std::vector<Hela::Mat4>& outHelaPalette,
                                        std::unordered_map<std::string, Hela::Mat4>* outBoneGlobals = nullptr) {
        if (!ok_ || pk_.size() != parent_.size()) return;
        const size_t nb = parent_.size();
        const float safeScale = std::max(modelScale, 0.05f);
        const float invScale = 1.0f / safeScale;

        auto toWorld = [&](const Vec3& mPos) -> Vec3 {
            return charFeetPos + rotateY(mPos * safeScale, charYawRad);
        };

        bool anyAdjusted = false;
        for (int side = 0; side < 2; ++side) {
            const auto& leg = legChains_[side];
            if (leg.Thigh < 0 || leg.Calf < 0 || leg.Foot < 0) continue;

            const Vec3 wThigh = toWorld(pk_[leg.Thigh]);
            const Vec3 wCalf  = toWorld(pk_[leg.Calf]);
            const Vec3 wFoot  = toWorld(pk_[leg.Foot]);
            const Vec3 wBall  = (leg.Ball >= 0) ? toWorld(pk_[leg.Ball]) : wFoot;

            float highestObstacleY = -1e9f;
            bool hitRaisedSurface = false;
            auto probePoint = [&](const Vec3& wp) {
                Vec3 hitP{}, hitN{};
                const float probeTopY = std::max({wThigh.y, wCalf.y + 0.16f * safeScale, wp.y + 0.35f * safeScale});
                const float probeDist = (probeTopY - std::min(wFoot.y, wBall.y)) + 0.28f * safeScale;
                if (probeDist <= 0.05f) return;
                if (raycast(Vec3{wp.x, probeTopY, wp.z}, Vec3{0.0f, -1.0f, 0.0f}, probeDist, hitP, hitN) && hitN.y >= 0.48f) {
                    const bool isRaisedObstacle = (hitP.y > takeoffGroundY + 0.14f * safeScale);
                    const bool isDescendingClip = (velY <= -0.1f && (wFoot.y < hitP.y + 0.03f * safeScale || wBall.y < hitP.y + 0.02f * safeScale));
                    if (isRaisedObstacle || isDescendingClip) {
                        highestObstacleY = std::max(highestObstacleY, hitP.y);
                        hitRaisedSurface = true;
                    }
                }
            };
            probePoint(wFoot);
            probePoint(wBall);
            probePoint(wCalf);
            if (!hitRaisedSurface) continue;

            // Keep generous hurdle clearance while ascending/crossing; land flush without hovering when descending onto a platform top
            const bool landingOntoPlatform = (velY < -0.8f && charFeetPos.y >= highestObstacleY - 0.02f * safeScale);
            const float marginM = landingOntoPlatform ? 0.010f : 0.055f;
            const float surfTopM = (highestObstacleY - charFeetPos.y) * invScale;
            const float ballDropM = (leg.Ball >= 0) ? std::max(0.0f, pk_[leg.Foot].y - pk_[leg.Ball].y) : 0.04f;
            const float safeFootM = surfTopM + std::max(p0_[leg.Foot].y, 0.075f) + ballDropM + marginM;

            const float deficit = safeFootM - pk_[leg.Foot].y;
            if (deficit <= 0.002f) continue;

            // Limit excessive single-leg snap if obstacle is far above pelvis (e.g. player jumped straight into a tall wall)
            if (surfTopM > pk_[leg.Thigh].y + 0.08f) continue;

            std::vector<Quat> relative(nb);
            for (size_t k = 0; k < nb; ++k) {
                if (isUnderLeg_[side][k] && parent_[k] >= 0) {
                    relative[k] = (quatConj(rk_[parent_[k]]) * rk_[k]).normalized();
                }
            }

            const Vec3 thigh = pk_[leg.Thigh], calf = pk_[leg.Calf], foot = pk_[leg.Foot];
            const float sideSign = (side == 0) ? -1.0f : 1.0f;
            Vec3 targetFoot = foot;
            targetFoot.y = std::min(safeFootM, thigh.y + 0.02f);
            targetFoot.z -= std::min(deficit * 0.25f, 0.08f);

            const Vec3 kneePole = Vec3{sideSign * 0.16f, 0.48f, -1.0f}.normalized();
            Vec3 newCalf{}, newFoot{};
            if (!solveTwoBoneIK(thigh, calf, foot, targetFoot, kneePole, newCalf, newFoot)) continue;

            const float blendW = Clamp(deficit / 0.06f, 0.35f, 1.0f);
            const Quat upper = (shortestArc(calf - thigh, newCalf - thigh) * rk_[leg.Thigh]).normalized();
            const Quat lower = (shortestArc(foot - calf, newFoot - newCalf) * rk_[leg.Calf]).normalized();
            rk_[leg.Thigh] = Slerp(rk_[leg.Thigh], upper, blendW).normalized();
            pk_[leg.Calf]  = thigh + rk_[leg.Thigh].rotate(local_[leg.Calf]);
            rk_[leg.Calf]  = Slerp((rk_[leg.Thigh] * relative[leg.Calf]).normalized(), lower, blendW).normalized();
            pk_[leg.Foot]  = pk_[leg.Calf] + rk_[leg.Calf].rotate(local_[leg.Foot]);
            if (!landingOntoPlatform) {
                const Quat footUpR = (Quat::fromAxisAngle({1, 0, 0}, Radians(-14.0f * blendW)) * rk_[leg.Calf] * relative[leg.Foot]).normalized();
                rk_[leg.Foot] = Slerp(rk_[leg.Foot], footUpR, blendW).normalized();
            }

            for (size_t k = 0; k < nb; ++k) {
                if (!isUnderLeg_[side][k] || static_cast<int>(k) == leg.Thigh ||
                    static_cast<int>(k) == leg.Calf || static_cast<int>(k) == leg.Foot) continue;
                pk_[k] = pk_[parent_[k]] + rk_[parent_[k]].rotate(local_[k]);
                rk_[k] = (rk_[parent_[k]] * relative[k]).normalized();
            }
            anyAdjusted = true;
        }

        if (anyAdjusted) {
            for (size_t k = 0; k < nb; ++k) {
                palette_[k] = Mat4::translate(pk_[k]) * Mat4::rotate(rk_[k]) * inv_[k];
                outHelaPalette[k] = palette_[k].toHela();
                if (outBoneGlobals && !names_[k].empty())
                    (*outBoneGlobals)[names_[k]] = (Mat4::translate(pk_[k]) * Mat4::rotate(rk_[k])).toHela();
            }
        }
    }

    // World-space Analytical Two-Bone Arm IK + Hinge-Locked Orthonormal Frame +
    // Soft-IK Anti-Hyperextension + UE5 Progressive Deltoid/Forearm Twist Distribution
    void applyWorldArmAndPalmIK(const Vec3& charFeetPos, float charYawRad, float modelScale,
                                const Vec3& leftTargetWorld, float leftWeight,
                                const Vec3& rightTargetWorld, float rightWeight,
                                const Vec3& surfaceNormalWorld,
                                std::vector<Hela::Mat4>& outHelaPalette,
                                std::unordered_map<std::string, Hela::Mat4>* outBoneGlobals = nullptr,
                                bool plantedSupport = false) {
        if (!ok_ || pk_.size() < parent_.size()) return;
        const size_t nb = parent_.size();
        const float invScale = 1.0f / std::max(modelScale, 0.05f);

        Vec3 surfNormM = rotateY(surfaceNormalWorld, -charYawRad).normalized();
        if (surfNormM.lengthSq() < 1e-4f) surfNormM = {0.0f, 1.0f, 0.0f};

        const float horizBlend = Clamp((surfNormM.y - 0.35f) / 0.35f, 0.0f, 1.0f);
        const Vec3 prefFwdM = Lerp(Vec3{0.0f, 1.0f, 0.0f}, Vec3{0.0f, 0.0f, -1.0f}, horizBlend);
        Vec3 surfFwd = prefFwdM - surfNormM * Dot(prefFwdM, surfNormM);
        if (surfFwd.lengthSq() < 1e-4f) surfFwd = Cross(surfNormM, Vec3{1.0f, 0.0f, 0.0f});
        surfFwd = surfFwd.normalized();

        const Quat chestDeltaR = (spine05_ >= 0 && static_cast<size_t>(spine05_) < rk_.size())
            ? (rk_[spine05_] * quatConj(r0_[spine05_])).normalized()
            : Quat{};

        for (int s = 0; s < 2; ++s) {
            const float rawW = (s == 0) ? leftWeight : rightWeight;
            if (rawW <= 0.002f) continue;
            const ArmChain& ch = armChains_[s];
            if (ch.UpperArm < 0 || ch.LowerArm < 0 || ch.Hand < 0) continue;

            const float w = Clamp(rawW, 0.0f, 1.0f);
            const float smoothW = w * w * (3.0f - 2.0f * w);
            const Vec3& targetWorld = (s == 0) ? leftTargetWorld : rightTargetWorld;
            const Vec3 targetPalmM = rotateY(targetWorld - charFeetPos, -charYawRad) * invScale;
            // Hand pivot sits at the carpal joint (~8mm off surface skin, ~4.2cm behind mid-palm)
            const Vec3 rawWristTargetM = targetPalmM + surfNormM * 0.008f - surfFwd * 0.042f;

            // Snapshot pre-IK local rotations so un-overridden branches/fingers keep baseline pose
            std::vector<Quat> relLocalR(nb, Quat{});
            for (size_t k = 0; k < nb; ++k) {
                if (!isUnderArm_[s][k]) continue;
                int par = parent_[k];
                if (par >= 0) relLocalR[k] = (quatConj(rk_[par]) * rk_[k]).normalized();
            }

            // 1. Chest-oriented biomechanical elbow pole (points cleanly behind bent torso, never ribs)
            const Vec3 localPole = ((s == 0) ? Vec3{-0.46f, -0.62f, 0.64f} : Vec3{0.46f, -0.62f, 0.64f}).normalized();
            const Vec3 chestPole = chestDeltaR.rotate(localPole).normalized();
            const Vec3 posedMid  = (pk_[ch.UpperArm] + pk_[ch.Hand]) * 0.5f;
            const Vec3 posedPole = ((pk_[ch.LowerArm] - posedMid).lengthSq() > 1e-4f)
                ? (pk_[ch.LowerArm] - posedMid).normalized() : chestPole;
            const Vec3 supportSide = Cross(surfFwd, surfNormM) * (s == 0 ? -1.0f : 1.0f);
            const Vec3 supportPole = (rawWristTargetM + surfNormM * 0.28f + supportSide * 0.30f - surfFwd * 0.16f - posedMid).normalized();
            const Vec3 poleHint = plantedSupport ? supportPole
                : Lerp(posedPole, chestPole, 0.75f + 0.25f * smoothW).normalized();

            // 2. Subtle Clavicle Protraction (capped <= 13 deg so shoulders don't detach)
            if (ch.Clavicle >= 0) {
                const float l1c = (pk_[ch.LowerArm] - pk_[ch.UpperArm]).length();
                const float l2c = (pk_[ch.Hand] - pk_[ch.LowerArm]).length();
                const float maxSpan = l1c + l2c;
                const float distS = (rawWristTargetM - pk_[ch.UpperArm]).length();
                const float extFrac = Clamp((distS - maxSpan * 0.78f) / std::max(maxSpan * 0.34f, 0.05f), 0.0f, 1.0f);
                if (extFrac > 0.005f) {
                    const Quat clavDelta = shortestArc(
                        (pk_[ch.UpperArm] - pk_[ch.Clavicle]).normalized(),
                        (rawWristTargetM - pk_[ch.Clavicle]).normalized());
                    Vec3 cRot = quatToRotVec(clavDelta);
                    const float cAng = cRot.length();
                    if (cAng > Radians(13.0f)) cRot = cRot * (Radians(13.0f) / cAng);
                    const Quat clampedClavDelta = quatFromRotVec(cRot * (extFrac * 0.65f * smoothW));
                    rk_[ch.Clavicle] = (clampedClavDelta * rk_[ch.Clavicle]).normalized();
                    pk_[ch.UpperArm] = pk_[ch.Clavicle] + rk_[ch.Clavicle].rotate(local_[ch.UpperArm]);
                    rk_[ch.UpperArm] = (rk_[ch.Clavicle] * relLocalR[ch.UpperArm]).normalized();
                    pk_[ch.LowerArm] = pk_[ch.UpperArm] + rk_[ch.UpperArm].rotate(local_[ch.LowerArm]);
                    rk_[ch.LowerArm] = (rk_[ch.UpperArm] * relLocalR[ch.LowerArm]).normalized();
                    pk_[ch.Hand]     = pk_[ch.LowerArm] + rk_[ch.LowerArm].rotate(local_[ch.Hand]);
                }
            }

            // 3. Soft-IK Cushioning (retains >= ~15 deg natural athletic elbow bend; never locks stiff)
            const Vec3 shP = pk_[ch.UpperArm];
            const Vec3 elP = pk_[ch.LowerArm];
            const Vec3 wrP = pk_[ch.Hand];
            const float l1 = (elP - shP).length();
            const float l2 = (wrP - elP).length();
            const float maxLen = l1 + l2;
            const float minLen = std::max(plantedSupport ? maxLen * 0.55f : 0.08f, std::abs(l1 - l2) + 0.03f);
            Vec3 toTarget = rawWristTargetM - shP;
            float distRaw = toTarget.length();
            Vec3 softWristTargetM = rawWristTargetM;
            if (distRaw > 1e-4f) {
                const float softStart = maxLen * (plantedSupport ? 0.97f : 0.87f);
                const float maxReach  = maxLen * (plantedSupport ? 0.995f : 0.985f);
                float dSoft = std::max(distRaw, minLen);
                if (dSoft > softStart && maxReach > softStart + 1e-4f) {
                    const float softSpan = maxReach - softStart;
                    dSoft = softStart + softSpan * (1.0f - std::exp(-(dSoft - softStart) / softSpan));
                }
                softWristTargetM = shP + (toTarget / distRaw) * std::min(dSoft, maxReach);
            }

            Vec3 newElbow{}, newWrist{};
            if (!solveTwoBoneIK(shP, elP, wrP, softWristTargetM, poleHint, newElbow, newWrist)) continue;

            // 4. Zero-Torsion Hinge-Locked Anatomical Frame for UpperArm & LowerArm
            const Vec3 uTargetDir = (newElbow - shP).normalized();
            const Vec3 fTargetDir = (newWrist - newElbow).normalized();
            Vec3 flexHinge = Cross(uTargetDir, fTargetDir);
            if (flexHinge.lengthSq() < 1e-4f) {
                const Vec3 chordDir = (newWrist - shP).normalized();
                const Vec3 perpPole = (poleHint - chordDir * Dot(poleHint, chordDir)).normalized();
                flexHinge = Cross(perpPole, uTargetDir);
            }
            flexHinge = flexHinge.normalized();

            const Quat ikUpperR = quatFromAimAndHinge(uLocalAim_[s], uLocalHinge_[s], uTargetDir, flexHinge);
            const Quat ikLowerR = quatFromAimAndHinge(lLocalAim_[s], lLocalHinge_[s], fTargetDir, flexHinge);

            rk_[ch.UpperArm] = Slerp(rk_[ch.UpperArm], ikUpperR, smoothW).normalized();
            pk_[ch.LowerArm] = pk_[ch.UpperArm] + rk_[ch.UpperArm].rotate(local_[ch.LowerArm]);

            rk_[ch.LowerArm] = Slerp((rk_[ch.UpperArm] * relLocalR[ch.LowerArm]).normalized(), ikLowerR, smoothW).normalized();
            pk_[ch.Hand]     = pk_[ch.LowerArm] + rk_[ch.LowerArm].rotate(local_[ch.Hand]);

            // 5. Surface Palm Orientation with Anatomical Wrist Dorsiflexion / Pronation Clamping
            Quat bindHandNeutral = (rk_[ch.LowerArm] * bindHandRelLo_[s]).normalized();
            Quat origHandR = (rk_[ch.LowerArm] * relLocalR[ch.Hand]).normalized();

            // Pitch palm slightly away from surface normal (+surfFwd) so heel rests solidly while flattened fingers clear the surface
            Quat rawTargetHandR{};
            if (plantedSupport) {
                const Vec3 palmNormal = -surfNormM;
                const Vec3 fingerForward = surfFwd;
                rawTargetHandR = quatFromAimAndHinge(handLocalFwd_[s], handLocalPalm_[s], fingerForward, palmNormal);
            } else {
                const Vec3 palmNormal = Lerp(-surfNormM, surfFwd, 0.14f).normalized();
                const Quat palmAlign = (shortestArc(bindHandNeutral.rotate(handLocalPalm_[s]), palmNormal) * bindHandNeutral).normalized();
                rawTargetHandR = (shortestArc(palmAlign.rotate(handLocalFwd_[s]), surfFwd) * palmAlign).normalized();
            }

            // Clamp hand offset relative to neutral wrist in Model Space:
            // max +-78 deg forearm pronation around forearm axis, max 58 deg wrist dorsiflexion
            const Vec3 foreWorldAxis = rk_[ch.LowerArm].rotate(lLocalAim_[s]).normalized();
            if (plantedSupport) {
                Quat swing{};
                float twist = 0.0f;
                decomposeSwingTwist((rawTargetHandR * quatConj(bindHandNeutral)).normalized(), foreWorldAxis, swing, twist);
                const Quat pronation = Quat::fromAxisAngle(foreWorldAxis, Clamp(twist, -Radians(90.0f), Radians(90.0f)) * smoothW);
                rk_[ch.LowerArm] = (pronation * rk_[ch.LowerArm]).normalized();
                bindHandNeutral = (rk_[ch.LowerArm] * bindHandRelLo_[s]).normalized();
                origHandR = (rk_[ch.LowerArm] * relLocalR[ch.Hand]).normalized();
            }
            const Quat modelDelta = (rawTargetHandR * quatConj(bindHandNeutral)).normalized();
            Quat wristSwingModel{};
            float pronationRad = 0.0f;
            decomposeSwingTwist(modelDelta, foreWorldAxis, wristSwingModel, pronationRad);

            const float maxPronationRad = Radians(78.0f);
            pronationRad = Clamp(pronationRad, -maxPronationRad, maxPronationRad);
            Vec3 swingVec = quatToRotVec(wristSwingModel);
            const float swingAng = swingVec.length();
            const float maxWristBendRad = Radians(82.0f);
            if (swingAng > maxWristBendRad) {
                swingVec = swingVec * (maxWristBendRad / swingAng);
            }
            const Quat safeTargetHandR = (quatFromRotVec(swingVec) * Quat::fromAxisAngle(foreWorldAxis, pronationRad) * bindHandNeutral).normalized();
            // Open/cock palm upright slightly ahead of full wrist contact so fingers never graze surface during blend-in
            const float palmOrientW = Clamp(smoothW * 1.45f, 0.0f, 1.0f);
            rk_[ch.Hand] = Slerp(origHandR, safeTargetHandR, palmOrientW).normalized();

            // 6. UE5 Control-Rig Progressive Forearm & Upperarm Deltoid Twist Distribution
            // Eliminates wrist candy-wrapping and deltoid pinching across the 4 twist bones!
            if (ch.LoTwist2 >= 0 || ch.LoTwist1 >= 0) {
                Quat unusedSwing{};
                float appliedPronRad = 0.0f;
                const Quat loTwistQ = (rk_[ch.Hand] * quatConj(bindHandNeutral)).normalized();
                decomposeSwingTwist(loTwistQ, foreWorldAxis, unusedSwing, appliedPronRad);
                appliedPronRad = Clamp(appliedPronRad, -maxPronationRad, maxPronationRad) * smoothW;

                if (ch.LoTwist2 >= 0) {
                    const Quat baseT2 = (rk_[ch.LowerArm] * (quatConj(r0_[ch.LowerArm]) * r0_[ch.LoTwist2])).normalized();
                    rk_[ch.LoTwist2] = (Quat::fromAxisAngle(foreWorldAxis, appliedPronRad * 0.33f) * baseT2).normalized();
                    pk_[ch.LoTwist2] = pk_[ch.LowerArm] + rk_[ch.LowerArm].rotate(local_[ch.LoTwist2]);
                }
                if (ch.LoTwist1 >= 0) {
                    const Quat baseT1 = (rk_[ch.LowerArm] * (quatConj(r0_[ch.LowerArm]) * r0_[ch.LoTwist1])).normalized();
                    rk_[ch.LoTwist1] = (Quat::fromAxisAngle(foreWorldAxis, appliedPronRad * 0.67f) * baseT1).normalized();
                    pk_[ch.LoTwist1] = pk_[ch.LowerArm] + rk_[ch.LowerArm].rotate(local_[ch.LoTwist1]);
                }
            }

            if (ch.Clavicle >= 0 && (ch.UpTwist1 >= 0 || ch.UpTwist2 >= 0)) {
                const Vec3 upWorldAxis = rk_[ch.UpperArm].rotate(uLocalAim_[s]).normalized();
                const Quat baseDeltoid = (rk_[ch.Clavicle] * bindClavRelUpper_[s]).normalized();
                const Quat zeroTwistUp = (shortestArc(baseDeltoid.rotate(uLocalAim_[s]), upWorldAxis) * baseDeltoid).normalized();
                const Quat upTwistQ    = (rk_[ch.UpperArm] * quatConj(zeroTwistUp)).normalized();
                Quat unusedSwingUp{};
                float humerusTwistRad = 0.0f;
                decomposeSwingTwist(upTwistQ, upWorldAxis, unusedSwingUp, humerusTwistRad);
                humerusTwistRad = Clamp(humerusTwistRad, -Radians(85.0f), Radians(85.0f));

                if (ch.UpTwist1 >= 0) {
                    const Quat baseUT1 = (rk_[ch.UpperArm] * (quatConj(r0_[ch.UpperArm]) * r0_[ch.UpTwist1])).normalized();
                    rk_[ch.UpTwist1] = (Quat::fromAxisAngle(upWorldAxis, -humerusTwistRad * 0.65f * smoothW) * baseUT1).normalized();
                    pk_[ch.UpTwist1] = pk_[ch.UpperArm] + rk_[ch.UpperArm].rotate(local_[ch.UpTwist1]);
                }
                if (ch.UpTwist2 >= 0) {
                    const Quat baseUT2 = (rk_[ch.UpperArm] * (quatConj(r0_[ch.UpperArm]) * r0_[ch.UpTwist2])).normalized();
                    rk_[ch.UpTwist2] = (Quat::fromAxisAngle(upWorldAxis, -humerusTwistRad * 0.30f * smoothW) * baseUT2).normalized();
                    pk_[ch.UpTwist2] = pk_[ch.UpperArm] + rk_[ch.UpperArm].rotate(local_[ch.UpTwist2]);
                }
            }

            // 7. Propagate hand fingers & refresh skinning palette cleanly in topological order
            for (size_t k = 0; k < nb; ++k) {
                if (!isUnderArm_[s][k]) continue;
                const int ki = static_cast<int>(k);
                const int par = parent_[k];
                if (ki != ch.Clavicle && ki != ch.UpperArm && ki != ch.LowerArm && ki != ch.Hand &&
                    ki != ch.UpTwist1 && ki != ch.UpTwist2 && ki != ch.LoTwist1 && ki != ch.LoTwist2 && par >= 0) {
                    pk_[k] = pk_[par] + rk_[par].rotate(local_[k]);
                    Quat naturalFinger = (rk_[par] * (quatConj(r0_[par]) * r0_[k])).normalized();
                    if (fingerTier_[k] == 1 || fingerTier_[k] == 2) {
                        const Vec3 curlAxisW = rk_[ch.Hand].rotate(handLocalCurl_[s]).normalized();
                        // Positive angle around Cross(palm, fwd) rotates fingers toward -palm (flat open hand)
                        const float openDeg = (fingerTier_[k] == 1) ? 18.0f : 14.0f;
                        naturalFinger = (Quat::fromAxisAngle(curlAxisW, Radians(openDeg * smoothW)) * naturalFinger).normalized();
                    } else if (plantedSupport && fingerTier_[k] == 3) {
                        for (size_t child = k + 1; child < nb; ++child) {
                            if (parent_[child] != ki) continue;
                            const Vec3 aim = naturalFinger.rotate(local_[child]);
                            const Vec3 flatAim = aim - surfNormM * std::min(0.0f, Dot(aim, surfNormM));
                            naturalFinger = (shortestArc(aim, flatAim) * naturalFinger).normalized();
                            break;
                        }
                    }
                    rk_[k] = Slerp((rk_[par] * relLocalR[k]).normalized(), naturalFinger, smoothW).normalized();
                }
                palette_[k] = Mat4::translate(pk_[k]) * Mat4::rotate(rk_[k]) * inv_[k];
                outHelaPalette[k] = palette_[k].toHela();
                if (outBoneGlobals && !names_[k].empty()) {
                    (*outBoneGlobals)[names_[k]] = (Mat4::translate(pk_[k]) * Mat4::rotate(rk_[k])).toHela();
                }
            }
        }
    }

private:
    // UE5 Control-Rig Progressive Twist Solver (Deltoid, Forearm, Femur & Calf) + Athletic Runner Finger Curl
    void applyControlRigTwistAndFingers(float sprintHandCurl,
                                        std::vector<Hela::Mat4>& outHelaPalette,
                                        std::unordered_map<std::string, Hela::Mat4>* outBoneGlobals) {
        const size_t nb = parent_.size();
        auto syncBone = [&](int idx) {
            if (idx < 0 || static_cast<size_t>(idx) >= nb) return;
            palette_[idx] = Mat4::translate(pk_[idx]) * Mat4::rotate(rk_[idx]) * inv_[idx];
            outHelaPalette[idx] = palette_[idx].toHela();
            if (outBoneGlobals && !names_[idx].empty()) {
                (*outBoneGlobals)[names_[idx]] = (Mat4::translate(pk_[idx]) * Mat4::rotate(rk_[idx])).toHela();
            }
        };

        for (int s = 0; s < 2; ++s) {
            const ArmChain& ch = armChains_[s];
            if (ch.LowerArm >= 0 && ch.Hand >= 0 && (ch.LoTwist1 >= 0 || ch.LoTwist2 >= 0)) {
                const Vec3 foreAxis = rk_[ch.LowerArm].rotate(lLocalAim_[s]).normalized();
                const Quat bindHandNeutral = (rk_[ch.LowerArm] * bindHandRelLo_[s]).normalized();
                Quat unusedSwing{};
                float pronRad = 0.0f;
                decomposeSwingTwist((rk_[ch.Hand] * quatConj(bindHandNeutral)).normalized(), foreAxis, unusedSwing, pronRad);
                pronRad = Clamp(pronRad, -Radians(78.0f), Radians(78.0f));
                if (ch.LoTwist2 >= 0) {
                    const Quat baseT2 = (rk_[ch.LowerArm] * (quatConj(r0_[ch.LowerArm]) * r0_[ch.LoTwist2])).normalized();
                    rk_[ch.LoTwist2] = (Quat::fromAxisAngle(foreAxis, pronRad * 0.33f) * baseT2).normalized();
                    pk_[ch.LoTwist2] = pk_[ch.LowerArm] + rk_[ch.LowerArm].rotate(local_[ch.LoTwist2]);
                    syncBone(ch.LoTwist2);
                }
                if (ch.LoTwist1 >= 0) {
                    const Quat baseT1 = (rk_[ch.LowerArm] * (quatConj(r0_[ch.LowerArm]) * r0_[ch.LoTwist1])).normalized();
                    rk_[ch.LoTwist1] = (Quat::fromAxisAngle(foreAxis, pronRad * 0.67f) * baseT1).normalized();
                    pk_[ch.LoTwist1] = pk_[ch.LowerArm] + rk_[ch.LowerArm].rotate(local_[ch.LoTwist1]);
                    syncBone(ch.LoTwist1);
                }
            }
            if (ch.Clavicle >= 0 && ch.UpperArm >= 0 && (ch.UpTwist1 >= 0 || ch.UpTwist2 >= 0)) {
                const Vec3 upAxis = rk_[ch.UpperArm].rotate(uLocalAim_[s]).normalized();
                const Quat baseDelt = (rk_[ch.Clavicle] * bindClavRelUpper_[s]).normalized();
                const Quat zeroTwistUp = (shortestArc(baseDelt.rotate(uLocalAim_[s]), upAxis) * baseDelt).normalized();
                Quat unusedSwing{};
                float humTwist = 0.0f;
                decomposeSwingTwist((rk_[ch.UpperArm] * quatConj(zeroTwistUp)).normalized(), upAxis, unusedSwing, humTwist);
                humTwist = Clamp(humTwist, -Radians(80.0f), Radians(80.0f));
                if (ch.UpTwist1 >= 0) {
                    const Quat baseUT1 = (rk_[ch.UpperArm] * (quatConj(r0_[ch.UpperArm]) * r0_[ch.UpTwist1])).normalized();
                    rk_[ch.UpTwist1] = (Quat::fromAxisAngle(upAxis, -humTwist * 0.65f) * baseUT1).normalized();
                    pk_[ch.UpTwist1] = pk_[ch.UpperArm] + rk_[ch.UpperArm].rotate(local_[ch.UpTwist1]);
                    syncBone(ch.UpTwist1);
                }
                if (ch.UpTwist2 >= 0) {
                    const Quat baseUT2 = (rk_[ch.UpperArm] * (quatConj(r0_[ch.UpperArm]) * r0_[ch.UpTwist2])).normalized();
                    rk_[ch.UpTwist2] = (Quat::fromAxisAngle(upAxis, -humTwist * 0.30f) * baseUT2).normalized();
                    pk_[ch.UpTwist2] = pk_[ch.UpperArm] + rk_[ch.UpperArm].rotate(local_[ch.UpTwist2]);
                    syncBone(ch.UpTwist2);
                }
            }

            const LegChain& lc = legChains_[s];
            if (pelvis_ >= 0 && lc.Thigh >= 0 && (lc.ThighTwist1 >= 0 || lc.ThighTwist2 >= 0)) {
                const Vec3 thAxis = rk_[lc.Thigh].rotate(tLocalAim_[s]).normalized();
                const Quat baseHip = (rk_[pelvis_] * bindThighRelPelvis_[s]).normalized();
                const Quat zeroTwistTh = (shortestArc(baseHip.rotate(tLocalAim_[s]), thAxis) * baseHip).normalized();
                Quat unusedSwing{};
                float femTwist = 0.0f;
                decomposeSwingTwist((rk_[lc.Thigh] * quatConj(zeroTwistTh)).normalized(), thAxis, unusedSwing, femTwist);
                femTwist = Clamp(femTwist, -Radians(65.0f), Radians(65.0f));
                if (lc.ThighTwist1 >= 0) {
                    const Quat baseTT1 = (rk_[lc.Thigh] * (quatConj(r0_[lc.Thigh]) * r0_[lc.ThighTwist1])).normalized();
                    rk_[lc.ThighTwist1] = (Quat::fromAxisAngle(thAxis, -femTwist * 0.55f) * baseTT1).normalized();
                    pk_[lc.ThighTwist1] = pk_[lc.Thigh] + rk_[lc.Thigh].rotate(local_[lc.ThighTwist1]);
                    syncBone(lc.ThighTwist1);
                }
                if (lc.ThighTwist2 >= 0) {
                    const Quat baseTT2 = (rk_[lc.Thigh] * (quatConj(r0_[lc.Thigh]) * r0_[lc.ThighTwist2])).normalized();
                    rk_[lc.ThighTwist2] = (Quat::fromAxisAngle(thAxis, -femTwist * 0.25f) * baseTT2).normalized();
                    pk_[lc.ThighTwist2] = pk_[lc.Thigh] + rk_[lc.Thigh].rotate(local_[lc.ThighTwist2]);
                    syncBone(lc.ThighTwist2);
                }
            }
            if (lc.Calf >= 0 && lc.Foot >= 0 && (lc.CalfTwist1 >= 0 || lc.CalfTwist2 >= 0)) {
                const Vec3 calfAxis = rk_[lc.Calf].rotate(cLocalAim_[s]).normalized();
                const Quat bindFootNeutral = (rk_[lc.Calf] * bindFootRelCalf_[s]).normalized();
                Quat unusedSwing{};
                float shinTwist = 0.0f;
                decomposeSwingTwist((rk_[lc.Foot] * quatConj(bindFootNeutral)).normalized(), calfAxis, unusedSwing, shinTwist);
                shinTwist = Clamp(shinTwist, -Radians(60.0f), Radians(60.0f));
                if (lc.CalfTwist2 >= 0) {
                    const Quat baseCT2 = (rk_[lc.Calf] * (quatConj(r0_[lc.Calf]) * r0_[lc.CalfTwist2])).normalized();
                    rk_[lc.CalfTwist2] = (Quat::fromAxisAngle(calfAxis, shinTwist * 0.33f) * baseCT2).normalized();
                    pk_[lc.CalfTwist2] = pk_[lc.Calf] + rk_[lc.Calf].rotate(local_[lc.CalfTwist2]);
                    syncBone(lc.CalfTwist2);
                }
                if (lc.CalfTwist1 >= 0) {
                    const Quat baseCT1 = (rk_[lc.Calf] * (quatConj(r0_[lc.Calf]) * r0_[lc.CalfTwist1])).normalized();
                    rk_[lc.CalfTwist1] = (Quat::fromAxisAngle(calfAxis, shinTwist * 0.67f) * baseCT1).normalized();
                    pk_[lc.CalfTwist1] = pk_[lc.Calf] + rk_[lc.Calf].rotate(local_[lc.CalfTwist1]);
                    syncBone(lc.CalfTwist1);
                }
            }

            // Subtle athletic runner's grip curl during jogging/sprinting (atop Manny's sculpted 56-deg relaxed hand)
            if (sprintHandCurl > 0.01f && ch.Hand >= 0) {
                const float curlW = Clamp(sprintHandCurl, 0.0f, 1.0f);
                const Vec3 curlAxisW = rk_[ch.Hand].rotate(handLocalCurl_[s]).normalized();
                for (size_t k = 0; k < nb; ++k) {
                    if (!isUnderArm_[s][k] || fingerTier_[k] == 0) continue;
                    const int par = parent_[k];
                    if (par < 0) continue;
                    pk_[k] = pk_[par] + rk_[par].rotate(local_[k]);
                    Quat baseF = (rk_[par] * (quatConj(r0_[par]) * r0_[k])).normalized();
                    if (fingerTier_[k] == 1 || fingerTier_[k] == 2) {
                        // Negative angle around Cross(palm, fwd) curls fingers gently inward toward palm
                        const float curlDeg = (fingerTier_[k] == 1) ? -8.5f : -10.5f;
                        baseF = (Quat::fromAxisAngle(curlAxisW, Radians(curlDeg * curlW)) * baseF).normalized();
                    }
                    rk_[k] = baseF;
                    syncBone(static_cast<int>(k));
                }
            }
        }
    }

    struct LegChain {
        int Thigh = -1, Calf = -1, Foot = -1, Ball = -1;
        int ThighTwist1 = -1, ThighTwist2 = -1, CalfTwist1 = -1, CalfTwist2 = -1;
    };
    LegChain legChains_[2];
    std::vector<unsigned char> isUnderLeg_[2];
    struct ArmChain {
        int Clavicle = -1, UpperArm = -1, LowerArm = -1, Hand = -1;
        int UpTwist1 = -1, UpTwist2 = -1, LoTwist1 = -1, LoTwist2 = -1;
    };
    ArmChain armChains_[2];
    int spine05_ = -1;
    Vec3 uLocalAim_[2]     = {{1.0f, 0.0f, 0.0f},  {1.0f, 0.0f, 0.0f}};
    Vec3 uLocalHinge_[2]   = {{0.0f, 0.0f, 1.0f},  {0.0f, 0.0f, 1.0f}};
    Vec3 lLocalAim_[2]     = {{1.0f, 0.0f, 0.0f},  {1.0f, 0.0f, 0.0f}};
    Vec3 lLocalHinge_[2]   = {{0.0f, 0.0f, 1.0f},  {0.0f, 0.0f, 1.0f}};
    Vec3 tLocalAim_[2]     = {{0.0f, -1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}};
    Vec3 cLocalAim_[2]     = {{0.0f, -1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}};
    Vec3 handLocalFwd_[2]  = {{0.0f, -1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}};
    Vec3 handLocalPalm_[2] = {{1.0f, 0.0f, 0.0f},  {-1.0f, 0.0f, 0.0f}};
    Vec3 handLocalCurl_[2] = {{0.0f, 0.0f, 1.0f},  {0.0f, 0.0f, -1.0f}};
    Quat bindHandRelLo_[2]      = {Quat{}, Quat{}};
    Quat bindClavRelUpper_[2]   = {Quat{}, Quat{}};
    Quat bindThighRelPelvis_[2] = {Quat{}, Quat{}};
    Quat bindFootRelCalf_[2]    = {Quat{}, Quat{}};
    std::vector<unsigned char> isUnderArm_[2];
    std::vector<unsigned char> fingerTier_;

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

    static std::unordered_map<std::string, ufbx_scene*>& getSceneCache() {
        static std::unordered_map<std::string, ufbx_scene*> s_SceneCache;
        return s_SceneCache;
    }

    static void clearSceneCache() {
        auto& cache = getSceneCache();
        for (auto& kv : cache) {
            if (kv.second) ufbx_free_scene(kv.second);
        }
        cache.clear();
    }

    static ufbx_scene* getOrLoadCachedScene(const std::string& filepath) {
        auto& sceneCache = getSceneCache();
        auto it = sceneCache.find(filepath);
        if (it != sceneCache.end()) return it->second;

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
            sceneCache[filepath] = sc;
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

        std::vector<Vec3> rawPelvisPos(numFrames, Vec3{0.0f, 0.88f, 0.0f});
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
                        rawPelvisPos[f] = animP * hipsScale;
                        frames[f].bones[b].pos = rawPelvisPos[f];
                    } else if (par >= 0) {
                        // Strict Forward Kinematics preserves exact Manny bone lengths on ALL clips (never stretches limbs!)
                        Vec3 localOff = quatConj(mannyModel.bones[par].rot).rotate(mannyModel.bones[b].pos - mannyModel.bones[par].pos);
                        frames[f].bones[b].pos = frames[f].bones[par].pos + frames[f].bones[par].rot.rotate(localOff);
                    } else {
                        frames[f].bones[b].pos = mannyModel.bones[b].pos;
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

        // Detrend linear horizontal root travel so character stays centered inside physics capsule
        // while keeping organic hip sway, knee bends, and vertical compression!
        if (pelvisIdx >= 0 && numFrames >= 2) {
            const Vec3 pStart = rawPelvisPos.front();
            const Vec3 pEnd   = rawPelvisPos.back();
            for (int f = 0; f < numFrames; ++f) {
                if (frames[f].bones.size() < nb) continue;
                const float u = static_cast<float>(f) / static_cast<float>(numFrames - 1);
                const float linX = Lerp(pStart.x, pEnd.x, u);
                const float linZ = Lerp(pStart.z, pEnd.z, u);
                Vec3 pelP = rawPelvisPos[f];
                pelP.x = Clamp(pelP.x - linX, -0.22f, 0.22f);
                pelP.z = Clamp(pelP.z - linZ, -0.22f, 0.22f);
                const Vec3 delta = pelP - frames[f].bones[pelvisIdx].pos;
                for (size_t b = 0; b < nb; ++b) {
                    int par = mannyModel.bones[b].parent;
                    if (static_cast<int>(b) == pelvisIdx) {
                        frames[f].bones[b].pos = pelP;
                    } else if (par >= 0) {
                        frames[f].bones[b].pos = frames[f].bones[b].pos + delta;
                    }
                }
            }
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
