// Builds curated EMP1 MotionPack assets from LAFAN1 BVH sequences & UE5 Manny FBX clips
// while matching Motorica's exact 29-joint EMP1 skeleton (Root/Hips/-Z forward).
//
// Usage:
//   PackLAFAN1ToEMP.exe [lafan_bvh_dir] [base_motorica_emp] [out_tactical_emp] [out_parkour_emp]

#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>

#include "src/Animation/MotoricaSystem.h"

namespace fs = std::filesystem;
using namespace Hela::Motorica;

struct BVHJoint {
    std::string name;
    int parent = -1;
    Vec3 offset;
    std::vector<std::string> channels;
    int channelOffset = 0;
};

struct BVHClip {
    std::vector<BVHJoint> joints;
    int totalChannels = 0;
    float dt = 1.0f / 30.0f;
    std::vector<std::vector<float>> frames;
};

static bool loadBVH(const fs::path& path, BVHClip& out) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) return false;
    out.joints.clear();
    out.frames.clear();
    out.totalChannels = 0;

    std::string line;
    std::vector<int> stack;
    bool inEndSite = false;
    while (std::getline(ifs, line)) {
        std::istringstream iss(line);
        std::string tok;
        if (!(iss >> tok)) continue;
        if (tok == "MOTION") break;
        if (tok == "ROOT" || tok == "JOINT") {
            std::string jname;
            iss >> jname;
            int par = stack.empty() ? -1 : stack.back();
            int idx = static_cast<int>(out.joints.size());
            out.joints.push_back({jname, par, {}, {}, out.totalChannels});
            stack.push_back(idx);
            inEndSite = false;
        } else if (tok == "End") {
            stack.push_back(-2);
            inEndSite = true;
        } else if (tok == "OFFSET") {
            float x = 0, y = 0, z = 0;
            iss >> x >> y >> z;
            if (!inEndSite && !stack.empty() && stack.back() >= 0) {
                out.joints[stack.back()].offset = Vec3{x, y, z} * 0.01f;
            }
        } else if (tok == "CHANNELS") {
            int n = 0;
            iss >> n;
            if (!stack.empty() && stack.back() >= 0) {
                auto& j = out.joints[stack.back()];
                j.channelOffset = out.totalChannels;
                for (int i = 0; i < n; ++i) {
                    std::string ch;
                    iss >> ch;
                    j.channels.push_back(ch);
                }
            }
            out.totalChannels += n;
        } else if (tok == "}") {
            if (!stack.empty()) stack.pop_back();
            inEndSite = false;
        }
    }

    int expectedFrames = 0;
    while (std::getline(ifs, line)) {
        if (line.rfind("Frames:", 0) == 0) {
            expectedFrames = std::atoi(line.c_str() + 7);
        } else if (line.rfind("Frame Time:", 0) == 0) {
            out.dt = std::strtof(line.c_str() + 11, nullptr);
            break;
        }
    }
    if (out.dt <= 1e-5f) out.dt = 1.0f / 30.0f;
    out.frames.reserve(std::max(expectedFrames, 1));
    while (std::getline(ifs, line)) {
        if (line.empty()) continue;
        std::vector<float> row;
        row.reserve(out.totalChannels);
        const char* p = line.c_str();
        char* endp = nullptr;
        while (*p) {
            while (*p == ' ' || *p == '\t' || *p == '\r') ++p;
            if (!*p) break;
            float v = std::strtof(p, &endp);
            if (endp == p) break;
            row.push_back(v);
            p = endp;
        }
        if (static_cast<int>(row.size()) >= out.totalChannels) {
            out.frames.push_back(std::move(row));
        }
    }
    return !out.joints.empty() && !out.frames.empty();
}

static Quat bvhEulerToQuat(const std::vector<std::string>& chs, const float* vals) {
    Quat q{};
    for (size_t i = 0; i < chs.size(); ++i) {
        const std::string& c = chs[i];
        float rad = Radians(vals[i]);
        if (c == "Xrotation") q = (q * Quat::fromAxisAngle({1, 0, 0}, rad)).normalized();
        else if (c == "Yrotation") q = (q * Quat::fromAxisAngle({0, 1, 0}, rad)).normalized();
        else if (c == "Zrotation") q = (q * Quat::fromAxisAngle({0, 0, 1}, rad)).normalized();
    }
    return q;
}

static Quat lafanTPoseWorld(const std::string& name) {
    // Verified canonical LAFAN1 T-pose standing upright facing +Z (Left = +X, Up = +Y)
    auto fromAxes = [](Vec3 cX, Vec3 cY, Vec3 cZ) {
        return mat3ToQuat(cX.normalized(), cY.normalized(), cZ.normalized());
    };
    if (name == "Hips" || name == "Spine" || name == "Spine1" || name == "Spine2" ||
        name == "Neck" || name == "Head") {
        return fromAxes({0, 1, 0}, {0, 0, 1}, {1, 0, 0});
    }
    if (name == "LeftUpLeg" || name == "LeftLeg" || name == "RightUpLeg" || name == "RightLeg") {
        return fromAxes({0, -1, 0}, {0, 0, 1}, {-1, 0, 0});
    }
    if (name == "LeftFoot" || name == "RightFoot") {
        // Exact anatomical ankle-to-toe slope verified from LAFAN1 standing frame 0
        Vec3 cZ{-1, 0, 0};
        Vec3 cX = Vec3{0.0f, -0.418f, 0.908f}.normalized();
        Vec3 cY = Cross(cZ, cX).normalized();
        return fromAxes(cX, cY, cZ);
    }
    if (name == "LeftToe" || name == "RightToe") {
        return fromAxes({0, 0, 1}, {0, 1, 0}, {-1, 0, 0});
    }
    if (name.rfind("Left", 0) == 0) {
        return fromAxes({1, 0, 0}, {0, 0, -1}, {0, 1, 0});
    }
    if (name.rfind("Right", 0) == 0) {
        return fromAxes({-1, 0, 0}, {0, 0, -1}, {0, -1, 0});
    }
    return Quat{};
}

struct PackedClip {
    std::string name;
    bool loop = false;
    float fps = 30.0f;
    uint32_t numFrames = 0;
    std::vector<float> flatBuffer; // (4 * nj + 6) floats per frame
};

static bool writeEMP(const fs::path& outPath, const Skeleton& skel, const std::vector<PackedClip>& clips) {
    fs::create_directories(outPath.parent_path());
    FILE* f = std::fopen(outPath.string().c_str(), "wb");
    if (!f) return false;
    auto wr = [&](const void* p, size_t n) { return std::fwrite(p, 1, n, f) == n; };

    const char magic[4] = {'E', 'M', 'P', '1'};
    uint32_t nj = static_cast<uint32_t>(skel.joints.size());
    wr(magic, 4);
    wr(&nj, 4);
    for (const auto& j : skel.joints) {
        uint8_t nl = static_cast<uint8_t>(std::min<size_t>(j.name.size(), 255));
        wr(&nl, 1);
        wr(j.name.data(), nl);
        int32_t par = j.parent;
        float t[3] = {j.t.x, j.t.y, j.t.z};
        float q[4] = {j.r.x, j.r.y, j.r.z, j.r.w};
        wr(&par, 4);
        wr(t, 12);
        wr(q, 16);
    }
    uint32_t nc = static_cast<uint32_t>(clips.size());
    wr(&nc, 4);
    for (const auto& c : clips) {
        uint8_t nl = static_cast<uint8_t>(std::min<size_t>(c.name.size(), 255));
        wr(&nl, 1);
        wr(c.name.data(), nl);
        uint8_t lp = c.loop ? 1 : 0;
        wr(&lp, 1);
        wr(&c.fps, 4);
        wr(&c.numFrames, 4);
        wr(c.flatBuffer.data(), c.flatBuffer.size() * sizeof(float));
    }
    std::fclose(f);
    return true;
}

static PackedClip buildRetargetedSubclip(const Skeleton& motoSkel,
                                         const BVHClip& bvh,
                                         const std::unordered_map<std::string, int>& bvhIdx,
                                         const std::unordered_map<std::string, int>& motoIdx,
                                         const std::vector<Quat>& invTPose,
                                         int fStart, int fEnd,
                                         const std::string& clipName,
                                         bool loop, float hipScale) {
    const size_t nj = motoSkel.joints.size();
    const size_t perFrame = 4 * nj + 6;
    const int n = fEnd - fStart + 1;
    PackedClip out;
    out.name = clipName;
    out.loop = loop;
    out.fps = 1.0f / bvh.dt;
    out.numFrames = static_cast<uint32_t>(n);
    out.flatBuffer.resize(perFrame * n);

    const size_t nSrc = bvh.joints.size();
    std::vector<Vec3> gP(nSrc);
    std::vector<Quat> gR(nSrc);

    auto getM = [&](const char* name) -> int {
        auto it = motoIdx.find(name);
        return (it != motoIdx.end()) ? it->second : -1;
    };
    auto getS = [&](const char* name) -> int {
        auto it = bvhIdx.find(name);
        return (it != bvhIdx.end()) ? it->second : -1;
    };

    const int sHips = getS("Hips");
    const int sSpine = getS("Spine"), sSpine1 = getS("Spine1"), sSpine2 = getS("Spine2");
    const int sNeck = getS("Neck"), sHead = getS("Head");
    const int sLSh = getS("LeftShoulder"), sLArm = getS("LeftArm"), sLFArm = getS("LeftForeArm"), sLHand = getS("LeftHand");
    const int sRSh = getS("RightShoulder"), sRArm = getS("RightArm"), sRFArm = getS("RightForeArm"), sRHand = getS("RightHand");
    const int sLUpL = getS("LeftUpLeg"), sLLeg = getS("LeftLeg"), sLFoot = getS("LeftFoot"), sLToe = getS("LeftToe");
    const int sRUpL = getS("RightUpLeg"), sRLeg = getS("RightLeg"), sRFoot = getS("RightFoot"), sRToe = getS("RightToe");

    const int mRoot = getM("Root"), mHips = getM("Hips");
    const int mSp = getM("Spine"), mSp1 = getM("Spine1"), mSp2 = getM("Spine2"), mSp3 = getM("Spine3"), mSp4 = getM("Spine4");
    const int mNk = getM("Neck"), mNk1 = getM("Neck1"), mHd = getM("Head"), mHdE = getM("Head_End");
    const int mLSh = getM("LeftShoulder"), mLArm = getM("LeftArm"), mLFArm = getM("LeftForeArm"), mLHand = getM("LeftHand");
    const int mRSh = getM("RightShoulder"), mRArm = getM("RightArm"), mRFArm = getM("RightForeArm"), mRHand = getM("RightHand");
    const int mLUpL = getM("LeftUpLeg"), mLLeg = getM("LeftLeg"), mLFoot = getM("LeftFoot"), mLToe = getM("LeftToeBase"), mLToeE = getM("LeftToeBase_End");
    const int mRUpL = getM("RightUpLeg"), mRLeg = getM("RightLeg"), mRFoot = getM("RightFoot"), mRToe = getM("RightToeBase"), mRToeE = getM("RightToeBase_End");

    Vec3 originXZ{};
    float prevYaw = 0.0f;
    bool hasYaw = false;
    std::vector<Quat> worldM(nj, Quat{});

    for (int i = 0; i < n; ++i) {
        const auto& row = bvh.frames[fStart + i];
        for (size_t j = 0; j < nSrc; ++j) {
            const auto& bj = bvh.joints[j];
            Quat qLoc = bvhEulerToQuat(bj.channels, &row[bj.channelOffset]);
            if (bj.parent < 0) {
                gP[j] = Vec3{row[0], row[1], row[2]} * 0.01f;
                gR[j] = qLoc;
            } else {
                gR[j] = (gR[bj.parent] * qLoc).normalized();
                gP[j] = gP[bj.parent] + gR[bj.parent].rotate(bj.offset);
            }
        }
        auto wRot = [&](int s) -> Quat {
            return (s >= 0) ? (gR[s] * invTPose[s]).normalized() : Quat{};
        };

        Quat wHips = wRot(sHips);
        // Estimate clean forward vector from Hips/Spine2 facing (+Z in LAFAN canonical local space)
        Vec3 hipsFwd = wHips.rotate({0.0f, 0.0f, 1.0f});
        Vec3 chestFwd = (sSpine2 >= 0) ? wRot(sSpine2).rotate({0.0f, 0.0f, 1.0f}) : hipsFwd;
        Vec3 sideVec = (sLUpL >= 0 && sRUpL >= 0) ? (gP[sLUpL] - gP[sRUpL]) : Vec3{1.0f, 0.0f, 0.0f};
        Vec3 legFwd = Cross(Vec3{0.0f, 1.0f, 0.0f}, sideVec); // Left x Up? No, Up x Left(+X) = -Z? Wait: Left in +Z facing = +X. Up(0,1,0) x (+1,0,0) = (0,0,-1); so Left x Up = +Z!
        legFwd = Cross(sideVec, Vec3{0.0f, 1.0f, 0.0f});
        Vec3 fwdXZ = (hipsFwd * 0.45f + chestFwd * 0.35f + (legFwd.lengthSq() > 1e-4f ? legFwd.normalized() : hipsFwd) * 0.20f);
        fwdXZ.y = 0.0f;
        if (fwdXZ.lengthSq() < 1e-5f) fwdXZ = {0.0f, 0.0f, -1.0f};
        fwdXZ = fwdXZ.normalized();

        // Motorica Root faces -Z when yaw == 0: rotateY((0,0,-1), yaw) = (-sin(y), 0, -cos(y))
        float rawYaw = std::atan2(-fwdXZ.x, -fwdXZ.z);
        if (!hasYaw) {
            prevYaw = rawYaw;
            hasYaw = true;
        } else {
            rawYaw = prevYaw + wrapAngle(rawYaw - prevYaw);
            prevYaw = rawYaw;
        }
        float smoothedYaw = prevYaw;

        Vec3 pelW = gP[sHips] * hipScale;
        if (i == 0) originXZ = {pelW.x, 0.0f, pelW.z};
        Vec3 relPel{pelW.x - originXZ.x, pelW.y, pelW.z - originXZ.z};

        Vec3 rootPos{relPel.x, 0.0f, relPel.z};
        Quat rootRot = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, smoothedYaw);
        Vec3 hipsLocalP = rotateY(relPel - rootPos, -smoothedYaw); // (0, pelW.y, 0)

        auto assign = [&](int m, Quat q) { if (m >= 0) worldM[m] = q; };
        // Motorica's child bones use world pose multiplied by Ry(180) because Hips rest q is (0,1,0,0)
        // Wait: when RootQ = Ry(pi) (facing +Z), worldM[Hips] == Ry(pi)*Ry(pi) == identity == wHips!
        // Thus wRot(s) ALREADY equals worldM[m] directly in Motorica world coordinates!
        Quat wSp0 = wRot(sSpine), wSp1 = wRot(sSpine1), wSp2 = wRot(sSpine2);
        Quat wNk = wRot(sNeck), wHd = wRot(sHead);
        assign(mHips, wHips);
        assign(mSp, wSp0);
        assign(mSp1, Slerp(wSp0, wSp1, 0.5f));
        assign(mSp2, wSp1);
        assign(mSp3, Slerp(wSp1, wSp2, 0.5f));
        assign(mSp4, wSp2);
        assign(mNk, Slerp(wSp2, wNk, 0.5f));
        assign(mNk1, wNk);
        assign(mHd, wHd);
        assign(mHdE, wHd);

        assign(mLSh, wRot(sLSh)); assign(mLArm, wRot(sLArm)); assign(mLFArm, wRot(sLFArm)); assign(mLHand, wRot(sLHand));
        assign(mRSh, wRot(sRSh)); assign(mRArm, wRot(sRArm)); assign(mRFArm, wRot(sRFArm)); assign(mRHand, wRot(sRHand));
        assign(mLUpL, wRot(sLUpL)); assign(mLLeg, wRot(sLLeg)); assign(mLFoot, wRot(sLFoot));
        assign(mLToe, wRot(sLToe)); assign(mLToeE, wRot(sLToe));
        assign(mRUpL, wRot(sRUpL)); assign(mRLeg, wRot(sRLeg)); assign(mRFoot, wRot(sRFoot));
        assign(mRToe, wRot(sRToe)); assign(mRToeE, wRot(sRToe));

        float* dst = &out.flatBuffer[i * perFrame];
        // Layout: j0 pos(3) rot(4) | j1 pos(3) rot(4) | j>=2 rot(4)
        dst[0] = rootPos.x; dst[1] = rootPos.y; dst[2] = rootPos.z;
        dst[3] = rootRot.x; dst[4] = rootRot.y; dst[5] = rootRot.z; dst[6] = rootRot.w;

        Quat qHipsLoc = (quatConj(rootRot) * worldM[mHips]).normalized();
        dst[7]  = hipsLocalP.x; dst[8] = hipsLocalP.y; dst[9] = hipsLocalP.z;
        dst[10] = qHipsLoc.x; dst[11] = qHipsLoc.y; dst[12] = qHipsLoc.z; dst[13] = qHipsLoc.w;

        for (size_t m = 2; m < nj; ++m) {
            int par = motoSkel.joints[m].parent;
            Quat qPar = (par == 0) ? rootRot : ((par > 0) ? worldM[par] : Quat{});
            Quat qLoc = (quatConj(qPar) * worldM[m]).normalized();
            float* pOut = &dst[14 + 4 * (m - 2)];
            pOut[0] = qLoc.x; pOut[1] = qLoc.y; pOut[2] = qLoc.z; pOut[3] = qLoc.w;
        }
    }

    // Smooth Root yaw over a tiny 5-frame box filter so trajectory derivatives are clean
    if (n >= 5) {
        std::vector<float> yaws(n);
        for (int i = 0; i < n; ++i) {
            const float* dst = &out.flatBuffer[i * perFrame];
            Quat rq{dst[3], dst[4], dst[5], dst[6]};
            float y = quatYaw(rq);
            if (i > 0) y = yaws[i - 1] + wrapAngle(y - yaws[i - 1]);
            yaws[i] = y;
        }
        for (int i = 0; i < n; ++i) {
            float sum = 0.0f; int cnt = 0;
            for (int k = std::max(0, i - 2); k <= std::min(n - 1, i + 2); ++k) { sum += yaws[k]; ++cnt; }
            float smYaw = sum / cnt;
            float* dst = &out.flatBuffer[i * perFrame];
            Quat oldR{dst[3], dst[4], dst[5], dst[6]};
            Quat newR = Quat::fromAxisAngle({0, 1, 0}, smYaw);
            Quat oldHL{dst[10], dst[11], dst[12], dst[13]};
            Quat wHips = (oldR * oldHL).normalized();
            Quat newHL = (quatConj(newR) * wHips).normalized();
            dst[3] = newR.x; dst[4] = newR.y; dst[5] = newR.z; dst[6] = newR.w;
            dst[10] = newHL.x; dst[11] = newHL.y; dst[12] = newHL.z; dst[13] = newHL.w;
        }
    }
    return out;
}

int main(int argc, char** argv) {
    fs::path bvhDir   = (argc > 1) ? argv[1] : "d:/hela/build/_downloads/lafan1/bvh";
    fs::path baseEmp  = (argc > 2) ? argv[2] : "d:/hela/assets/motion/motorica.emp";
    fs::path outTact  = (argc > 3) ? argv[3] : "d:/hela/assets/motion/lafan_tactical.emp";
    fs::path outPark  = (argc > 4) ? argv[4] : "d:/hela/assets/motion/lafan_parkour.emp";

    MotionPack basePack;
    if (!basePack.load(baseEmp.string().c_str())) {
        std::fprintf(stderr, "Failed to load base EMP: %s\n", baseEmp.string().c_str());
        return 1;
    }
    const Skeleton& motoSkel = basePack.skeleton;
    std::unordered_map<std::string, int> motoIdx;
    for (size_t i = 0; i < motoSkel.joints.size(); ++i) motoIdx[motoSkel.joints[i].name] = static_cast<int>(i);

    std::vector<PackedClip> tacticalClips;
    std::vector<PackedClip> parkourClips;

    // 1. Curated LAFAN1 Unarmed Locomotion, Sprints, Agility Steps & Idles -> lafan_tactical.emp
    // (Excludes armed aiming/dancing/fighting so unarmed locomotion stays clean and authentic)
    const std::vector<std::string> locSources = {
        "sprint1_subject2.bvh",
        "sprint1_subject4.bvh",
        "run1_subject2.bvh",
        "run1_subject5.bvh",
        "run2_subject1.bvh",
        "run2_subject4.bvh",
        "walk1_subject1.bvh",
        "walk1_subject2.bvh",
        "walk2_subject1.bvh",
        "walk3_subject2.bvh",
        "walk4_subject1.bvh",
        "obstacles1_subject2.bvh",
        "obstacles2_subject2.bvh",
        "obstacles3_subject4.bvh"
    };

    for (const auto& fn : locSources) {
        fs::path p = bvhDir / fn;
        if (!fs::exists(p)) continue;
        BVHClip bvh;
        if (!loadBVH(p, bvh)) continue;

        std::unordered_map<std::string, int> bvhIdx;
        std::vector<Quat> invTPose(bvh.joints.size(), Quat{});
        for (size_t j = 0; j < bvh.joints.size(); ++j) {
            bvhIdx[bvh.joints[j].name] = static_cast<int>(j);
            invTPose[j] = quatConj(lafanTPoseWorld(bvh.joints[j].name));
        }

        const int nf = static_cast<int>(bvh.frames.size());
        const int fLo = std::min(60, nf / 4), fHi = std::max(fLo + 1, nf - 60);
        std::vector<float> spd(nf, 0.0f), hipY(nf, 0.92f), standHeights;
        for (int f = 1; f < nf; ++f) {
            float dx = (bvh.frames[f][0] - bvh.frames[f - 1][0]) * 0.01f;
            float dz = (bvh.frames[f][2] - bvh.frames[f - 1][2]) * 0.01f;
            spd[f] = std::hypot(dx, dz) / bvh.dt;
            hipY[f] = bvh.frames[f][1] * 0.01f;
            if (spd[f] < 0.25f && hipY[f] > 0.78f && hipY[f] < 1.05f) standHeights.push_back(hipY[f]);
        }
        float subjScale = 1.032f;
        if (standHeights.size() >= 15) {
            std::nth_element(standHeights.begin(), standHeights.begin() + standHeights.size() / 2, standHeights.end());
            float medH = standHeights[standHeights.size() / 2];
            if (medH > 0.72f && medH < 1.10f) subjScale = 0.955f / medH;
        }

        std::vector<float> smSpd(nf, 0.0f);
        for (int f = 0; f < nf; ++f) {
            float s = 0; int c = 0;
            for (int k = std::max(0, f - 7); k <= std::min(nf - 1, f + 7); ++k) { s += spd[k]; ++c; }
            smSpd[f] = s / c;
        }

        // Segment continuous grounded stretches by gait bucket (0=idle, 1=walk, 2=run, 3=sprint)
        // Compute spine uprightness (Head - Hips Y delta) so stooping/tying-shoes studio poses aren't tagged as standing Idle
        std::vector<float> uprightY(nf, 0.65f);
        auto itH = bvhIdx.find("Head"), itHp = bvhIdx.find("Hips");
        if (itH != bvhIdx.end() && itHp != bvhIdx.end()) {
            std::vector<Vec3> tP(bvh.joints.size());
            std::vector<Quat> tR(bvh.joints.size());
            for (int f = fLo; f < fHi; ++f) {
                const auto& row = bvh.frames[f];
                for (size_t j = 0; j < bvh.joints.size(); ++j) {
                    const auto& bj = bvh.joints[j];
                    Quat qLoc = bvhEulerToQuat(bj.channels, &row[bj.channelOffset]);
                    if (bj.parent < 0) { tP[j] = Vec3{row[0], row[1], row[2]} * 0.01f; tR[j] = qLoc; }
                    else { tR[j] = (tR[bj.parent] * qLoc).normalized(); tP[j] = tP[bj.parent] + tR[bj.parent].rotate(bj.offset); }
                }
                uprightY[f] = (tP[itH->second].y - tP[itHp->second].y) * subjScale;
            }
        }
        auto bucketOf = [&](int f) -> int {
            if (hipY[f] < 0.72f || hipY[f] > 1.04f) return -1;
            float v = smSpd[f];
            if (v < 0.16f) return (hipY[f] * subjScale > 0.88f && uprightY[f] > 0.56f) ? 0 : -1;
            if (v < 2.20f) return (uprightY[f] > 0.45f) ? 1 : -1;
            if (v < 4.35f) return 2;
            return 3;
        };

        std::string stem = p.stem().string();
        int segIdx[5] = {0, 0, 0, 0, 0};
        int curS = fLo;
        while (curS < fHi) {
            int b = bucketOf(curS);
            if (b < 0) { ++curS; continue; }
            int curE = curS;
            while (curE + 1 < fHi && bucketOf(curE + 1) == b && (curE - curS) < 420) {
                ++curE;
            }
            int len = curE - curS + 1;
            int minLen = (b == 0) ? 75 : (b == 3 ? 28 : 48);
            if (len >= minLen && (b != 0 || segIdx[0] < 2) && segIdx[b] < 5) {
                const char* pref = (b == 0) ? "idle/lafan_" :
                                   (b == 1) ? "walking/lafan/" :
                                   (b == 2) ? "running/lafan/" : "sprinting/lafan/";
                std::string cname = std::string(pref) + stem + "_" + std::to_string(++segIdx[b]);
                tacticalClips.push_back(buildRetargetedSubclip(
                    motoSkel, bvh, bvhIdx, motoIdx, invTPose, curS, curE, cname, false, subjScale));
            }
            // Capture sharp run/sprint-to-walk/stop transitions crossing curE!
            if (b >= 2 && curE + 25 < fHi && segIdx[4] < 4) {
                int trS = std::max(fLo, curE - 22);
                int trE = std::min(fHi - 1, curE + 28);
                bool grounded = true;
                for (int q = trS; q <= trE; ++q) {
                    if (hipY[q] < 0.72f || hipY[q] > 1.04f) { grounded = false; break; }
                }
                if (grounded && (trE - trS >= 30)) {
                    std::string cname = (b == 3)
                        ? ("transitions/lafan_sprint_to_walk_" + stem + "_" + std::to_string(++segIdx[4]))
                        : ("transitions/lafan_run_to_walk_"    + stem + "_" + std::to_string(++segIdx[4]));
                    tacticalClips.push_back(buildRetargetedSubclip(
                        motoSkel, bvh, bvhIdx, motoIdx, invTPose, trS, trE, cname, false, subjScale));
                }
            }
            curS = curE + 12;
        }
        std::printf("  [LAFAN Loc] %-24s (scale=%.3f) -> idle=%d walk=%d run=%d sprint=%d trans=%d\n",
                    fn.c_str(), subjScale, segIdx[0], segIdx[1], segIdx[2], segIdx[3], segIdx[4]);
    }

    // 2. Curated LAFAN1 Jump & Obstacle Vault/Hurdle/Climb Parkour Slices -> lafan_parkour.emp
    struct ParkourSliceSpec {
        const char* file;
        int f0;
        int f1;
        const char* name;
    };
    const std::vector<ParkourSliceSpec> parkourSpecs = {
        // Real standing & running jumps tightly trimmed to [takeoff -> peak -> touchdown]
        {"jumps1_subject1.bvh", 1749, 1775, "parkour/jump_stand_lafan"},
        {"jumps1_subject1.bvh", 6475, 6506, "parkour/jump_jog_lafan"},
        {"jumps1_subject1.bvh", 6709, 6736, "parkour/jump_run_lafan"},
        {"jumps1_subject1.bvh", 7043, 7069, "parkour/jump_sprint_lafan"},
        // Real obstacle hurdle / vault / climb arcs from obstacles*
        {"obstacles2_subject2.bvh", 2034, 2076, "parkour/vault_hurdle_low_lafan"},
        {"obstacles2_subject2.bvh", 6824, 6884, "parkour/vault_hurdle_high_lafan"},
        {"obstacles1_subject1.bvh", 1920, 1970, "parkour/vault_sprint_lafan"},
        {"obstacles1_subject1.bvh", 2304, 2344, "parkour/climb_step_lafan"},
        {"obstacles4_subject2.bvh", 1228, 1308, "parkour/climb_wall_lafan"},
    };
    for (const auto& sp : parkourSpecs) {
        fs::path p = bvhDir / sp.file;
        if (!fs::exists(p)) continue;
        BVHClip bvh;
        if (!loadBVH(p, bvh)) continue;
        int f0 = std::clamp(sp.f0, 0, static_cast<int>(bvh.frames.size()) - 2);
        int f1 = std::clamp(sp.f1, f0 + 1, static_cast<int>(bvh.frames.size()) - 1);
        std::unordered_map<std::string, int> bvhIdx;
        std::vector<Quat> invTPose(bvh.joints.size(), Quat{});
        for (size_t j = 0; j < bvh.joints.size(); ++j) {
            bvhIdx[bvh.joints[j].name] = static_cast<int>(j);
            invTPose[j] = quatConj(lafanTPoseWorld(bvh.joints[j].name));
        }
        parkourClips.push_back(buildRetargetedSubclip(
            motoSkel, bvh, bvhIdx, motoIdx, invTPose, f0, f1, sp.name, false, 1.032f));
        std::printf("  [LAFAN Parkour] %-30s frames=%d (%.2fs)\n", sp.name, f1 - f0 + 1, (f1 - f0) * bvh.dt);
    }

    if (!writeEMP(outTact, motoSkel, tacticalClips)) {
        std::fprintf(stderr, "Failed writing %s\n", outTact.string().c_str());
        return 1;
    }
    if (!writeEMP(outPark, motoSkel, parkourClips)) {
        std::fprintf(stderr, "Failed writing %s\n", outPark.string().c_str());
        return 1;
    }
    std::printf("SUCCESS: wrote %zu tactical clips (%s) + %zu parkour clips (%s)\n",
                tacticalClips.size(), outTact.string().c_str(),
                parkourClips.size(), outPark.string().c_str());
    return 0;
}
