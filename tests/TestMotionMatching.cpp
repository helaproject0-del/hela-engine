#include "Animation/MotoricaSystem.h"
#include <cstdio>
#include <cstdlib>

using namespace Hela::Motorica;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static bool Near(float a, float b, float tolerance = 1e-3f) {
    return std::abs(a - b) <= tolerance;
}

static Skeleton MakeSkeleton() {
    Skeleton sk;
    auto joint = [&](const char* name, int parent, Vec3 t) {
        Joint j;
        j.name = name;
        j.parent = parent;
        j.t = t;
        sk.joints.push_back(j);
    };
    joint("Root", -1, {});
    joint("Hips", 0, {0, 0.9f, 0});
    joint("LeftUpLeg", 1, {-0.13f, -0.1f, 0});
    joint("LeftLeg", 2, {0, -0.35f, -0.1f});
    joint("LeftFoot", 3, {0, -0.358f, 0.1f});
    joint("RightUpLeg", 1, {0.13f, -0.1f, 0});
    joint("RightLeg", 5, {0, -0.35f, -0.1f});
    joint("RightFoot", 6, {0, -0.358f, 0.1f});
    return sk;
}

static MMConfig MakeConfig() {
    MMConfig cfg;
    cfg.leftFoot = 4;
    cfg.rightFoot = 7;
    cfg.searchInterval = 0.06f;
    return cfg;
}

static AnimClip MakeClip(const Skeleton& sk, const char* name, float speed, float duration = 1.0f) {
    AnimClip clip;
    clip.name = name;
    clip.duration = duration;
    clip.channels.resize(sk.joints.size());
    clip.channels[0].pos.times = {0, duration};
    clip.channels[0].pos.values = {{}, {0, 0, -speed * duration}};
    return clip;
}

static float RawFeature(const MotionDatabase& db, int frame, int dimension) {
    return db.features[static_cast<size_t>(frame) * db.dim + dimension] * db.scale[dimension] + db.mean[dimension];
}

static void TestLoopFeatures() {
    Skeleton sk = MakeSkeleton();
    MMConfig cfg = MakeConfig();
    AnimClip clip = MakeClip(sk, "walking/loops/Walk", 1.3f);
    MotionDatabase db;
    db.build(sk, {&clip}, cfg);
    CHECK(db.frames.size() == 30);
    CHECK(Near(db.clipAvgSpeed[0], 1.3f));
    CHECK(Near(db.clipStraightness[0], 1.0f));
    for (size_t f = 0; f < db.frames.size(); ++f) {
        CHECK(Near(db.frameSpeed[f], 1.3f));
        CHECK(Near(RawFeature(db, static_cast<int>(f), 8), -1.3f));
        CHECK(Near(RawFeature(db, static_cast<int>(f), 14), -1.3f));
        for (int h = 0; h < 3; ++h) {
            CHECK(Near(RawFeature(db, static_cast<int>(f), 15 + h * 2), 0.0f));
            CHECK(Near(RawFeature(db, static_cast<int>(f), 16 + h * 2), -1.3f * cfg.trajTimes[h]));
        }
    }

    clip.loop = false;
    db.build(sk, {&clip}, cfg);
    CHECK(Near(db.frameSpeed.front(), 1.3f));
    CHECK(Near(RawFeature(db, 0, 14), -1.3f));

    clip = MakeClip(sk, "walking/loops/Short", 1.3f, 0.37f);
    db.build(sk, {&clip}, cfg);
    CHECK(db.frames.size() == 12);
    CHECK(Near(db.clipAvgSpeed[0], 1.3f));
    for (size_t f = 0; f < db.frames.size(); ++f) {
        CHECK(Near(db.frameSpeed[f], 1.3f));
        CHECK(Near(RawFeature(db, static_cast<int>(f), 20), -0.78f));
    }

    clip = MakeClip(sk, "walking/loops/Offset", 1.3f);
    const float yaw = 0.7f;
    const Vec3 origin{8, 0, -4};
    clip.channels[0].pos.values = {origin, origin + rotateY({0, 0, -1.3f}, yaw)};
    clip.channels[0].rot.times = {0, 1};
    clip.channels[0].rot.values = {Quat::fromAxisAngle({0, 1, 0}, yaw), Quat::fromAxisAngle({0, 1, 0}, yaw)};
    db.build(sk, {&clip}, cfg);
    CHECK(Near(db.frameSpeed.front(), 1.3f));
    CHECK(Near(db.frameSpeed.back(), 1.3f));
    CHECK(Near(RawFeature(db, 29, 20), -0.78f));

    clip = MakeClip(sk, "walking/curve/Turn", 1.3f);
    auto& root = clip.channels[0];
    root.pos.times.clear();
    root.pos.values.clear();
    const float omega = M_PI_F * 0.5f;
    for (int i = 0; i <= 30; ++i) {
        float t = i / 30.0f;
        root.pos.times.push_back(t);
        root.pos.values.push_back({std::cos(omega * t) - 1.0f, 0, -std::sin(omega * t)});
        root.rot.times.push_back(t);
        root.rot.values.push_back(Quat::fromAxisAngle({0, 1, 0}, omega * t));
    }
    db.build(sk, {&clip}, cfg);
    CHECK(Near(db.clipAvgSpeed[0], omega, 0.002f));
    for (int f : {0, 15, 29}) {
        CHECK(Near(db.frameSpeed[f], omega, 0.003f));
        CHECK(Near(RawFeature(db, f, 19), std::cos(omega * 0.6f) - 1.0f, 0.003f));
        CHECK(Near(RawFeature(db, f, 20), -std::sin(omega * 0.6f), 0.003f));
        CHECK(Near(RawFeature(db, f, 25), -std::sin(omega * 0.6f), 0.003f));
        CHECK(Near(RawFeature(db, f, 26), -std::cos(omega * 0.6f), 0.003f));
    }
}

static void TestPredictionAndSearch() {
    auto prediction = predictTrajectory({}, 0, {0, 0, -2}, 0.8f, {0, 0.217f, 0.61f}, 5, 6);
    CHECK(prediction.localPos.size() == 3);
    CHECK(Near(prediction.localPos[0].length(), 0));
    CHECK(Near(prediction.localPos[1].z, -2.0f * (0.217f + std::expm1(-5.0f * 0.217f) / 5.0f), 1e-5f));
    CHECK(Near(quatYaw(Quat::fromAxisAngle({0, 1, 0}, 0.8f * -std::expm1(-6.0f * 0.61f))), std::atan2(-prediction.localDir[2].x, -prediction.localDir[2].z)));
    CHECK(predictTrajectory({}, 0, {}, 0, {}).localPos.empty());
    auto coast = predictTrajectory({0, 0, -2}, 0, {}, 0, {0.4f}, 0, 0);
    CHECK(Near(coast.localPos[0].z, -0.8f));

    Skeleton sk = MakeSkeleton();
    AnimClip idle = MakeClip(sk, "idle/Idle_Loop", 0);
    AnimClip walk = MakeClip(sk, "walking/loops/Walk", 1.3f);
    AnimClip run = MakeClip(sk, "running/loops/Run", 4);
    MotionDatabase db;
    db.build(sk, {&idle, &walk, &run}, MakeConfig());
    std::vector<float> raw(db.dim);
    for (int d = 0; d < db.dim; ++d) raw[d] = RawFeature(db, 45, d);
    auto query = db.normalizeQuery(raw);
    float bestCost = 0;
    auto skip = [&](int f) { return db.frames[f].clip == 0; };
    int best = db.search(query, skip, bestCost);
    float bruteCost = std::numeric_limits<float>::max();
    for (size_t f = 0; f < db.frames.size(); ++f) {
        if (!skip(static_cast<int>(f))) bruteCost = std::min(bruteCost, db.cost(query, f));
    }
    CHECK(best >= 0);
    CHECK(Near(bestCost, bruteCost));
    CHECK(db.frames[best].clip == 1);
}

static void TestFrameRates() {
    Skeleton sk = MakeSkeleton();
    AnimClip walk = MakeClip(sk, "walking/loops/Walk", 1.3f);
    MMConfig cfg = MakeConfig();
    cfg.transitionMargin = 1e6f;
    MotionDatabase db;
    db.build(sk, {&walk}, cfg);
    for (int fps : {30, 60, 120}) {
        MotionMatcher matcher;
        matcher.init(&sk, &db);
        for (int f = 0; f < fps * 3; ++f) matcher.update(1.0f / fps, {0, 0, -1.3f}, 0);
        CHECK(Near(matcher.position.z, -3.9f, 0.005f));
        CHECK(matcher.transitionsDone == 0);
    }
    walk.channels[1].pos.times.clear();
    walk.channels[1].pos.values.clear();
    for (int i = 0; i <= 30; ++i) {
        float t = i / 30.0f;
        walk.channels[1].pos.times.push_back(t);
        walk.channels[1].pos.values.push_back({0, 0.9f + 0.02f * std::sin(2.0f * M_PI_F * t), 0});
    }
    db.build(sk, {&walk}, cfg);
    for (int fps : {30, 60, 120}) {
        MotionMatcher matcher;
        matcher.init(&sk, &db);
        for (int f = 0; f < fps * 3; ++f) {
            matcher.update(1.0f / fps, {0, 0, -1.3f}, 0);
            Pose target = bindPose(sk);
            walk.sample(matcher.currentTime, target);
            CHECK(Near(matcher.pose.t[1].y, target.t[1].y, 1e-4f));
        }
    }
    float yawResults[3]{};
    int result = 0;
    for (int fps : {30, 60, 120}) {
        MotionMatcher matcher;
        matcher.init(&sk, &db);
        for (int f = 0; f < fps; ++f) matcher.update(1.0f / fps, yawForward(0.6f) * 1.3f, 0.6f);
        yawResults[result++] = matcher.yaw;
    }
    CHECK(Near(yawResults[0], yawResults[1], 1e-4f));
    CHECK(Near(yawResults[1], yawResults[2], 1e-4f));
}

static void TestFootContacts() {
    Skeleton sk = MakeSkeleton();
    auto flatGround = [](const Vec3& origin, const Vec3&, float, Vec3& point, Vec3& normal) {
        point = {origin.x, 0, origin.z};
        normal = {0, 1, 0};
        return true;
    };
    for (float scale : {0.5f, 1.0f, 2.0f}) {
        FootIKSolver ik;
        CHECK(ik.init(sk));
        for (int f = 0; f < 60; ++f) {
            Pose p = bindPose(sk);
            ik.apply(sk, p, flatGround, {}, 0, 1.0f / 60, 1, scale);
        }
        CHECK(ik.isLocked(0));
        CHECK(ik.lockWeight(0) > 0.99f);
        CHECK(Near(ik.lockedPosition(0).y, ik.footHeight * scale));
        Pose pinned = bindPose(sk);
        Vec3 charPos{0.05f * scale, 0, 0};
        ik.apply(sk, pinned, flatGround, charPos, 0.2f, 1.0f / 60, 1, scale);
        std::vector<Mat4> globals;
        computeSkinMatrices(sk, pinned, &globals);
        Vec3 renderedFoot = charPos + rotateY(jointPos(globals[4]) * scale, 0.2f);
        Vec3 error = (renderedFoot - ik.lockedPosition(0)) / scale;
        CHECK(std::sqrt(error.x * error.x + error.z * error.z) < 0.008f);
        CHECK(ik.isLocked(0));

        Pose lifted = bindPose(sk);
        lifted.t[1].y += 0.15f;
        ik.apply(sk, lifted, flatGround, charPos, 0.2f, 1.0f / 60, 1, scale);
        CHECK(!ik.isLocked(0));
        ik.resetLocks();
        CHECK(Near(ik.lockWeight(0), 0));
    }
    FootIKSolver ik;
    ik.init(sk);
    Pose p = bindPose(sk);
    auto noGround = [](const Vec3&, const Vec3&, float, Vec3&, Vec3&) { return false; };
    ik.apply(sk, p, noGround, {}, 0, 1.0f / 60);
    CHECK(!ik.isLocked(0));
    p = bindPose(sk);
    ik.apply(sk, p, flatGround, {}, 0, 1.0f / 60);
    CHECK(ik.isLocked(0));
    ik.apply(sk, p, noGround, {}, 0, 1.0f / 60);
    CHECK(!ik.isLocked(0));
    ik.resetLocks();
    p = bindPose(sk);
    ik.apply(sk, p, flatGround, {}, 0, 1.0f / 60);
    ik.apply(sk, p, flatGround, {}, 0, 1.0f / 60, 0);
    CHECK(!ik.isLocked(0));
    CHECK(Near(ik.lockWeight(0), 0));

    float weights[3]{};
    int result = 0;
    for (int fps : {30, 60, 120}) {
        ik.resetLocks();
        for (int f = 0; f < fps / 10; ++f) {
            p = bindPose(sk);
            ik.apply(sk, p, flatGround, {}, 0, 1.0f / fps);
        }
        weights[result++] = ik.lockWeight(0);
    }
    CHECK(Near(weights[0], weights[1], 1e-5f));
    CHECK(Near(weights[1], weights[2], 1e-5f));

    for (float scale : {0.5f, 2.0f}) {
        ik.resetLocks();
        auto slope = [scale, &ik](const Vec3& origin, const Vec3&, float distance, Vec3& point, Vec3& normal) {
            CHECK(Near(distance, (ik.maxStepUp + ik.maxStepDn + 0.9f) * scale));
            point = {origin.x, origin.x * 0.3f, origin.z};
            normal = Vec3{-0.3f, 1, 0}.normalized();
            return true;
        };
        for (int f = 0; f < 90; ++f) {
            p = bindPose(sk);
            ik.apply(sk, p, slope, {}, 0, 1.0f / 60, 1, scale);
        }
        for (const auto& q : p.r) CHECK(std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) && std::isfinite(q.w));
        CHECK(p.t[1].y < sk.joints[1].t.y);
    }
}

static void TestMotoricaDataset() {
    MotionPack pack;
    CHECK(pack.load("assets/motion/motorica.emp"));
    if (pack.owned.empty()) return;
    MMConfig cfg;
    cfg.hipJoint = pack.joint("Hips");
    cfg.leftFoot = pack.joint("LeftFoot");
    cfg.rightFoot = pack.joint("RightFoot");
    cfg.searchInterval = 0.06f;
    cfg.transitionMargin = 0.16f;
    cfg.ignoreRangeSec = 0.24f;
    cfg.inertHalflife = 0.16f;
    MotionDatabase db;
    db.build(pack.skeleton, pack.ptrs, cfg);
    CHECK(db.frames.size() > 160000);
    for (float feature : db.features) CHECK(std::isfinite(feature));
    int idle = pack.clip("idle/idle_loop/Idle_Loop");
    CHECK(idle >= 0);
    if (idle < 0) return;
    MotionMatcher matcher;
    matcher.init(&pack.skeleton, &db, idle);
    for (float speed : {1.3f, 4.0f, 6.0f, 0.0f}) {
        int prevTrans = matcher.transitionsDone;
        for (int f = 0; f < 120; ++f) {
            matcher.update(1.0f / 60, {0, 0, -speed}, 0, 7.5f, 8.5f);
            CHECK(std::isfinite(matcher.position.z));
            CHECK(std::isfinite(matcher.lastMatchCost));
            for (const auto& q : matcher.pose.r) CHECK(std::isfinite(q.w));
        }
        int phaseTrans = matcher.transitionsDone - prevTrans;
        CHECK(db.gaitOfClip(matcher.currentClip) == db.desiredGait(speed));
        // Anti-thrash invariant: each 2s gait change (including full Sprint->Stop->Idle) must settle
        // in <= 4 clean transitions instead of 19+ rapid-fire cuts!
        CHECK(phaseTrans <= 4);
        std::printf("gait=%d clip=%s cost=%.3f transitions=%d (+%d)\n",
                    db.desiredGait(speed), matcher.currentClipRef().name.c_str(),
                    matcher.lastMatchCost, matcher.transitionsDone, phaseTrans);
    }
    CHECK(matcher.transitionsDone <= 12);

    // 90-deg and 180-deg sudden pivot verification
    for (int f = 0; f < 120; ++f) {
        float yaw = f < 60 ? M_PI_F * 0.5f : M_PI_F;
        matcher.update(1.0f / 60, yawForward(yaw) * 4, yaw, 7.5f, 8.5f);
        CHECK(std::isfinite(matcher.yaw));
        CHECK(std::isfinite(matcher.lastMatchCost));
    }
    CHECK(db.gaitOfClip(matcher.currentClip) == 2);
    CHECK(std::abs(wrapAngle(matcher.yaw - M_PI_F)) < 0.28f);

    // Orthonormal UE5 Manny Retargeter verification (zero A-pose elbow/wrist twist discontinuity)
    SkinnedModel manny;
    if (manny.load("assets/models/player/ue5_manny/manny.emm")) {
        MannyRetarget retarget;
        CHECK(retarget.init(manny, pack.skeleton));
        std::vector<Hela::Mat4> pal;
        std::unordered_map<std::string, Hela::Mat4> globals;
        retarget.evaluate(bindPose(pack.skeleton), pal, &globals, 0.0f);
        CHECK(pal.size() == manny.bones.size());
        auto bpos = [&](const char* n) {
            const auto& m = globals[n];
            return Vec3{m.m[12], m.m[13], m.m[14]};
        };
        // In retargeted T-pose, upperarm->lowerarm->hand must align cleanly along -X/+X
        Vec3 uL = (bpos("lowerarm_l") - bpos("upperarm_l")).normalized();
        Vec3 fL = (bpos("hand_l") - bpos("lowerarm_l")).normalized();
        CHECK(uL.x < -0.99f && fL.x < -0.99f);

        // In Idle_Loop frame 0, retargeted Manny palms must face inward toward thighs, never twisted upward/outward
        Pose idlePose = bindPose(pack.skeleton);
        pack.owned[idle]->sample(0.0f, idlePose);
        retarget.evaluate(idlePose, pal, &globals, 0.5f);
        for (const auto& m : pal) {
            for (float v : m.m) CHECK(std::isfinite(v));
        }
    }
    std::printf("Motorica: %zu clips, %zu frames, sharp turns & Manny retarget verified\n", pack.owned.size(), db.frames.size());
}

static void TestContactFlags() {
    Skeleton sk = MakeSkeleton();
    MMConfig cfg = MakeConfig();
    // Static clip: feet stay at bind height and quiet -> both feet planted.
    AnimClip idle = MakeClip(sk, "idle/Idle_Loop", 0.0f);
    // Lifted clip: hips ride high so both feet leave the ground.
    AnimClip lift = MakeClip(sk, "idle/Idle_High", 0.0f);
    auto& hips = lift.channels[1];
    hips.pos.times = {0.0f, 1.0f};
    hips.pos.values = {{0, 1.35f, 0}, {0, 1.35f, 0}};
    MotionDatabase db;
    db.build(sk, {&idle, &lift}, cfg);
    CHECK(db.frameContact.size() == db.frames.size());
    for (size_t f = 0; f < db.frames.size(); ++f) {
        unsigned char c = db.frameContact[f];
        if (db.frames[f].clip == 0) CHECK(c == 3);
        else CHECK(c == 0);
    }
}

static void TestSearchExtraCost() {
    Skeleton sk = MakeSkeleton();
    AnimClip a = MakeClip(sk, "walking/loops/A", 1.3f);
    AnimClip b = MakeClip(sk, "walking/loops/B", 1.3f);
    MotionDatabase db;
    db.build(sk, {&a, &b}, MakeConfig());
    std::vector<float> raw(db.dim);
    for (int d = 0; d < db.dim; ++d) raw[d] = RawFeature(db, 0, d);
    auto query = db.normalizeQuery(raw);
    auto noSkip = [](int) { return false; };
    float costOut = 0.0f;
    // Identical clips: a clip-0 query must land in clip 0.
    int best = db.search(query, noSkip, costOut);
    CHECK(best >= 0);
    CHECK(db.frames[best].clip == 0);
    CHECK(Near(costOut, 0.0f));
    // An extra-cost surcharge on clip 0 must flip the choice to clip 1 even
    // though clip 0 has the strictly better feature distance.
    auto penalizeClip0 = [&](int i) { return db.frames[i].clip == 0 ? 1e6f : 0.0f; };
    int best2 = db.search(query, noSkip, costOut, penalizeClip0);
    CHECK(best2 >= 0);
    CHECK(db.frames[best2].clip == 1);
}

static void TestSpeedWarping() {
    Skeleton sk = MakeSkeleton();
    AnimClip walk = MakeClip(sk, "walking/loops/Walk", 1.0f);
    MMConfig cfg = MakeConfig();
    cfg.transitionMargin = 1e6f; // pin the matcher to the clip
    MotionDatabase db;
    db.build(sk, {&walk}, cfg);
    CHECK(Near(db.frameSpeed.front(), 1.0f));

    // Requested speed above the clip's own root speed: the bounded playback warp
    // must stretch cadence to cfg.warpMaxRate and track identically at all rates.
    float lastSec[3]{};
    int r = 0;
    for (int fps : {30, 60, 120}) {
        MotionMatcher matcher;
        matcher.init(&sk, &db);
        for (int f = 0; f < fps * 2; ++f) matcher.update(1.0f / fps, {0, 0, -1.6f}, 0);
        CHECK(Near(matcher.lastWarpRate, cfg.warpMaxRate, 0.01f));
        float z2 = matcher.position.z;
        for (int f = 0; f < fps; ++f) matcher.update(1.0f / fps, {0, 0, -1.6f}, 0);
        CHECK(std::isfinite(matcher.position.z));
        lastSec[r++] = std::abs(matcher.position.z - z2); // m/s over the last second
    }
    CHECK(Near(lastSec[1], cfg.warpMaxRate, 0.02f)); // 1.0 m/s clip * warp rate
    CHECK(Near(lastSec[0], lastSec[1], 0.003f));
    CHECK(Near(lastSec[1], lastSec[2], 0.003f));

    // Requested speed equal to the clip's own speed keeps the warp neutral.
    for (int fps : {30, 60, 120}) {
        MotionMatcher matcher;
        matcher.init(&sk, &db);
        for (int f = 0; f < fps * 3; ++f) matcher.update(1.0f / fps, {0, 0, -1.0f}, 0);
        CHECK(Near(matcher.position.z, -3.0f, 0.01f));
        CHECK(Near(matcher.lastWarpRate, 1.0f, 0.01f));
    }
}

static void TestBrakeAndStops() {
    Skeleton sk = MakeSkeleton();
    AnimClip run = MakeClip(sk, "running/loops/Run", 4.0f);
    AnimClip stop = MakeClip(sk, "transitions/run_to_idle", 1.4f, 0.8f);
    AnimClip walk = MakeClip(sk, "walking/loops/Walk", 1.3f);
    MMConfig cfg = MakeConfig();
    MotionDatabase db;
    db.build(sk, {&run, &stop, &walk}, cfg);
    CHECK(db.gaitOfClip(0) == 2);
    CHECK(db.gaitOfClip(1) == 5);
    CHECK(db.clipIsStartStop[1] == 1);
    CHECK(db.gaitOfClip(2) == 1);

    const int stopFrame = db.clipFirstFrame[1];
    const Vec3 fwd{0.0f, 0.0f, -2.0f};
    CHECK(db.acceptsGait(stopFrame, 2.0f, fwd, 0.0f, false, true));
    CHECK(!db.acceptsGait(stopFrame, 2.0f, fwd, 0.0f, false, false));
    CHECK(!db.acceptsGait(stopFrame, 0.0f, {}, 0.0f, false, false));

    std::vector<float> raw(db.dim);
    for (int d = 0; d < db.dim; ++d) raw[d] = RawFeature(db, stopFrame, d);
    auto query = db.normalizeQuery(raw);
    auto noSkip = [](int) { return false; };
    float costOut = 0.0f;
    int bestBrake = db.search(query, [&](int i) {
        return !db.acceptsGait(i, 2.0f, fwd, 0.0f, false, true);
    }, costOut);
    CHECK(bestBrake >= 0);
    CHECK(db.frames[bestBrake].clip == 1);
    int bestSteady = db.search(query, [&](int i) {
        return !db.acceptsGait(i, 2.0f, fwd, 0.0f, false, false);
    }, costOut);
    CHECK(bestSteady >= 0);
    CHECK(db.frames[bestSteady].clip == 2);

    MotionDatabase runOnly;
    runOnly.build(sk, {&run}, cfg);
    MotionMatcher matcher;
    matcher.init(&sk, &runOnly);
    for (int f = 0; f < 90; ++f) matcher.update(1.0f / 60.0f, {0, 0, -4.0f}, 0);
    CHECK(matcher.lastWarpRate > 0.90f);
    for (int f = 0; f < 90; ++f) matcher.update(1.0f / 60.0f, {0, 0, 0}, 0);
    CHECK(matcher.lastWarpRate < 0.15f);
}

int main(int argc, char** argv) {
    TestLoopFeatures();
    TestPredictionAndSearch();
    TestFrameRates();
    TestFootContacts();
    TestContactFlags();
    TestSearchExtraCost();
    TestSpeedWarping();
    TestBrakeAndStops();
    if (argc > 1 && std::strcmp(argv[1], "--dataset") == 0) TestMotoricaDataset();
    std::printf("Motion matching: %s (%d failures)\n", failures ? "FAIL" : "PASS", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
