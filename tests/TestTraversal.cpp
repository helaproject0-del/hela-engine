#include "Animation/MotionMatching.h"
#include "Physics/PhysicsEngine.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

static int failures = 0;
#define CHECK(expr) do { if (!(expr)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); ++failures; } } while (0)

static Hela::Vec3 WorldBone(const Hela::MotionMatchingController& mm, const Hela::Vec3& feet,
                            float scale, const char* name) {
    const auto& globals = mm.GetMannyBoneGlobals();
    auto it = globals.find(name);
    CHECK(it != globals.end());
    if (it == globals.end()) return feet;
    const auto& m = it->second;
    Hela::Vec3 p{m.m[12], m.m[13], m.m[14]};
    return feet + Hela::RotateY(p * scale, mm.GetMotoricaCharacterYawRad());
}

static void TestClimb(Hela::Motorica::SkinnedModel& model, Hela::MotionMatchingController& mm,
                      float height, float scale, int fps, bool rotated = false, bool manualAction = false) {
    Hela::PhysicsEngine physics;
    physics.Initialize();
    const Hela::Vec3 dir = rotated ? Hela::Vec3{-1, 0, 0} : Hela::Vec3{0, 0, -1};
    const Hela::AABB ledge = rotated
        ? Hela::AABB({-4, 0, -3}, {-0.70f, height, 3})
        : Hela::AABB({-3, 0, -4}, {3, height, -0.70f});
    physics.SyncSceneColliders({Hela::AABB({-12, -0.5f, -12}, {12, 0, 12}), ledge});
    Hela::Vec3 feet = dir * 0.10f + Hela::Vec3{0, 0.02f, 0};
    physics.InitCharacterVirtual(feet);
    const int footBones[2] = {model.bone("foot_l"), model.bone("foot_r")};
    CHECK(footBones[0] >= 0 && footBones[1] >= 0);
    if (!mm.HasMotorica()) return;
    mm.TeleportMotorica(feet);
    mm.GetMotoricaMatcher().yaw = rotated ? Hela::Motorica::M_PI_F * 0.5f : 0.0f;
    const float dt = 1.0f / fps;
    for (int f = 0; f < fps / 2; ++f)
        mm.FinalizeMotoricaStep(dt, feet, true, 0, dir, 0, &physics, scale);
    if (manualAction && std::filesystem::exists("assets/animations/mocap_ue5/Boxing.fbx")) {
        CHECK(mm.PlayMannyAction("boxing", true));
        for (int f = 0; f < fps / 3; ++f)
            mm.FinalizeMotoricaStep(dt, feet, true, 0, dir, 0, &physics, scale);
    }
    Hela::Vec3 velocity{};
    Hela::TraversalRenderState state;
    CHECK(mm.TryStartOrStepTraversal(dt, dir, 2, true, &physics, feet, velocity, state));
    CHECK(state.Mode == (height - 0.02f > 1.05f ? Hela::TraversalMode::HighClimb : Hela::TraversalMode::LowMantle));
    float maxPinError = 0.0f;
    float maxFootError = 0.0f;
    int footSamples = 0;
    bool checkedTransfer = false;
    float minTipClearance = 10.0f;
    float maxBoneSpeed = 0.0f;
    float fastestPhase = 0.0f;
    float minPelvisClearance = 10.0f;
    Hela::Vec3 previousHand = WorldBone(mm, feet, scale, "hand_l");
    int pinnedSamples = 0;
    for (int f = 0; f < fps * 4 && mm.IsTraversing(); ++f) {
        mm.TryStartOrStepTraversal(dt, dir, 2, false, &physics, feet, velocity, state);
        mm.FinalizeMotoricaStep(dt, feet, true, velocity.y, dir, 0, &physics, scale);
        const auto hand = WorldBone(mm, feet, scale, "hand_l");
        const float handSpeed = (hand - previousHand).Length() / (dt * scale);
        if (handSpeed > maxBoneSpeed) {
            maxBoneSpeed = handSpeed;
            fastestPhase = state.Phase;
        }
        previousHand = hand;
        const auto pelvis = WorldBone(mm, feet, scale, "pelvis");
        if (std::getenv("HELA_CLIMB_TRACE") && height == 1.65f && scale == 1.0f && fps == 60 && !rotated && !manualAction) {
            auto clearance = [&](const Hela::Vec3& p) {
                const float front = 0.70f - Hela::Vec3::Dot(p, dir);
                const float top = p.y - height;
                if (front > 0.0f || top > 0.0f)
                    return std::sqrt(std::max(front, 0.0f) * std::max(front, 0.0f) + std::max(top, 0.0f) * std::max(top, 0.0f));
                return std::max(front, top);
            };
            const bool leftLead = state.LeadSide > 0.0f;
            const char* leadKnee = leftLead ? "calf_l" : "calf_r";
            const char* trailKnee = leftLead ? "calf_r" : "calf_l";
            const char* leadBall = leftLead ? "ball_l" : "ball_r";
            const char* trailBall = leftLead ? "ball_r" : "ball_l";
            const auto head = WorldBone(mm, feet, scale, "head");
            const auto lk = WorldBone(mm, feet, scale, leadKnee), tk = WorldBone(mm, feet, scale, trailKnee);
            const auto lb = WorldBone(mm, feet, scale, leadBall), tb = WorldBone(mm, feet, scale, trailBall);
            const auto chest = WorldBone(mm, feet, scale, "spine_05");
            std::printf("u=%.3f root=(%.3f,%.3f) pelvis=(%.3f,%.3f) chest=(%.3f,%.3f) head=(%.3f,%.3f) leadKnee=(%.3f,%.3f|%.3f) trailKnee=(%.3f,%.3f|%.3f) leadBall=(%.3f,%.3f|%.3f) trailBall=(%.3f,%.3f|%.3f) hands=(%.2f,%.2f) feet=(%.2f,%.2f) blend=%.2f\n",
                        state.Phase, feet.y, -feet.z, pelvis.y, -pelvis.z, chest.y, -chest.z, head.y, -head.z,
                        lk.y, -lk.z, clearance(lk), tk.y, -tk.z, clearance(tk), lb.y, -lb.z, clearance(lb), tb.y, -tb.z, clearance(tb),
                        leftLead ? state.LeftHandIKWeight : state.RightHandIKWeight,
                        leftLead ? state.RightHandIKWeight : state.LeftHandIKWeight,
                        leftLead ? state.LeftFootIKWeight : state.RightFootIKWeight,
                        leftLead ? state.RightFootIKWeight : state.LeftFootIKWeight, state.BlendWeight);
        }
        if (Hela::Vec3::Dot(pelvis, dir) > 0.72f && state.Mode != Hela::TraversalMode::None)
            minPelvisClearance = std::min(minPelvisClearance, (pelvis.y - height) / scale);
        for (const auto& matrix : mm.GetMannySkinPalette())
            for (float v : matrix.m) CHECK(std::isfinite(v));
        const float footWeights[2] = {state.LeftFootIKWeight, state.RightFootIKWeight};
        for (int side = 0; side < 2; ++side) {
            if (footWeights[side] <= 0.98f) continue;
            ++footSamples;
            const auto ankle = WorldBone(mm, feet, scale, side == 0 ? "foot_l" : "foot_r");
            const auto pin = side == 0 ? state.LeftFootWorld : state.RightFootWorld;
            const auto target = pin + state.HandSurfaceNormal * (model.bones[footBones[side]].pos.y * scale);
            maxFootError = std::max(maxFootError, (ankle - target).Length() / scale);
        }
        if (state.Phase >= 0.70f && state.Phase <= 0.77f) {
            checkedTransfer = true;
            CHECK(std::max(state.LeftFootIKWeight, state.RightFootIKWeight) > 0.90f);
        }
        const float handWeights[2] = {state.LeftHandIKWeight, state.RightHandIKWeight};
        for (int side = 0; side < 2; ++side) {
            if (handWeights[side] > 0.98f) {
                ++pinnedSamples;
                const auto wrist = WorldBone(mm, feet, scale, side == 0 ? "hand_l" : "hand_r");
                const auto pin = side == 0 ? state.LeftHandWorld : state.RightHandWorld;
                const auto target = pin + state.HandSurfaceNormal * (0.008f * scale) - dir * (0.042f * scale);
                maxPinError = std::max(maxPinError, (wrist - target).Length() / scale);
                const char* tips[2][5] = {
                    {"thumb_03_l", "index_03_l", "middle_03_l", "ring_03_l", "pinky_03_l"},
                    {"thumb_03_r", "index_03_r", "middle_03_r", "ring_03_r", "pinky_03_r"}
                };
                for (const char* name : tips[side]) {
                    const auto tip = WorldBone(mm, feet, scale, name);
                    minTipClearance = std::min(minTipClearance, (tip.y - height) / scale);
                }
            }
        }
    }
    CHECK(!mm.IsTraversing());
    CHECK(std::abs(feet.y - height - 0.015f) < 0.03f);
    CHECK(pinnedSamples > 0);
    CHECK(maxPinError < 0.04f);
    CHECK(footSamples > 0);
    CHECK(checkedTransfer);
    CHECK(maxFootError < 0.25f);
    CHECK(minTipClearance > -0.015f);
    CHECK(minPelvisClearance > 0.02f);
    CHECK(maxBoneSpeed < 25.0f);
    std::printf("climb height=%.2f scale=%.2f fps=%d rotated=%d pinError=%.4fm footError=%.4fm tipClearance=%.4fm pelvisClearance=%.4fm maxHandSpeed=%.2fm/s atPhase=%.3f\n",
                height, scale, fps, rotated, maxPinError, maxFootError, minTipClearance, minPelvisClearance, maxBoneSpeed, fastestPhase);
    physics.Reset();
}

static void TestRejectedSupport() {
    Hela::PhysicsEngine physics;
    physics.Initialize();
    const Hela::AABB floor({-12, -0.5f, -12}, {12, 0, 12});
    const Hela::Vec3 feet{0, 0.02f, -0.10f};
    physics.InitCharacterVirtual(feet);
    Hela::TraversalConfig cfg;
    Hela::TraversalController traversal;
    physics.SyncSceneColliders({floor, Hela::AABB({-3, 0, -4}, {3, 2.15f, -0.70f})});
    CHECK(!traversal.TryStartTraversal(feet, 0, {0, 0, -1}, 2, true, true, cfg, &physics, 0.7f));
    physics.SyncSceneColliders({floor, Hela::AABB({-0.08f, 0, -4}, {0.08f, 1.65f, -0.70f})});
    CHECK(!traversal.TryStartTraversal(feet, 0, {0, 0, -1}, 2, true, true, cfg, &physics));
    physics.SyncSceneColliders({floor, Hela::AABB({-3, 0, -4}, {3, 1.65f, -0.70f}),
                               Hela::AABB({-3, 2.25f, -4}, {3, 2.65f, -0.70f})});
    CHECK(!traversal.TryStartTraversal(feet, 0, {0, 0, -1}, 2, true, true, cfg, &physics));
    physics.Reset();
}

static void TestJumpAndLand(Hela::Motorica::SkinnedModel& model, Hela::MotionMatchingController& mm) {
    const float dt = 1.0f / 60.0f;
    const Hela::AABB floor({-24, -0.5f, -24}, {24, 0, 24});
    const int footL = model.bone("foot_l");
    const int footR = model.bone("foot_r");
    const int pelvB = model.bone("pelvis");
    CHECK(footL >= 0 && footR >= 0 && pelvB >= 0);
    const float bindFootY = model.bones[footL].pos.y;
    const float bindPelvisY = model.bones[pelvB].pos.y;

    auto runJumpSim = [&](bool holdJump, float runSpeed, float& outPeakY, float& outMinLandPelvisY,
                          float& outMaxLandFootY, float& outMinLandFootY) {
        Hela::PhysicsEngine physics;
        physics.Initialize();
        physics.SyncSceneColliders({floor});
        Hela::Vec3 feet{0.0f, 0.02f, 0.0f};
        physics.InitCharacterVirtual(feet);
        mm.TeleportMotorica(feet);
        mm.GetMotoricaMatcher().yaw = 0.0f;

        Hela::PhysicsEngine::CharacterJumpSettings js;
        js.JumpHeld = true;
        physics.SetCharacterJumpSettings(js);

        // Settle onto floor for 20 frames
        const Hela::Vec3 moveDir{0.0f, 0.0f, -1.0f};
        for (int f = 0; f < 20; ++f) {
            Hela::Vec3 hVel = (runSpeed > 0.0f) ? mm.StepMotoricaGrounded(dt, moveDir * runSpeed, 0.0f) : Hela::Vec3{};
            physics.UpdateCharacterVirtual(hVel, false, dt);
            feet = physics.GetCharacterVirtualFeetPosition();
            mm.FinalizeMotoricaStep(dt, feet, physics.IsCharacterVirtualOnGround(),
                                    physics.GetCharacterVirtualLinearVelocity().y,
                                    (runSpeed > 0.0f) ? moveDir : Hela::Vec3{}, runSpeed, &physics, 1.0f);
        }
        CHECK(physics.IsCharacterVirtualOnGround());

        outPeakY = feet.y;
        outMinLandPelvisY = 10.0f;
        outMaxLandFootY = -10.0f;
        outMinLandFootY = 10.0f;
        bool wasAirborne = false;
        bool sawLanding = false;

        for (int f = 0; f < 90; ++f) {
            const bool pressJump = (f == 0);
            js.JumpHeld = holdJump || (f < 3);
            physics.SetCharacterJumpSettings(js);

            const bool wasGrounded = physics.IsCharacterVirtualOnGround();
            Hela::Vec3 hVel{};
            if (wasGrounded) {
                hVel = mm.StepMotoricaGrounded(dt, (runSpeed > 0.0f) ? (moveDir * runSpeed) : Hela::Vec3{}, 0.0f);
                if (pressJump && runSpeed > 0.0f) hVel = moveDir * runSpeed;
            } else {
                hVel = (runSpeed > 0.0f) ? (moveDir * runSpeed) : Hela::Vec3{};
                mm.SteerMotoricaAirborne(dt, 0.0f, runSpeed > 0.0f);
            }
            physics.UpdateCharacterVirtual(hVel, pressJump, dt);
            if (pressJump) CHECK(physics.DidCharacterJustJump());

            feet = physics.GetCharacterVirtualFeetPosition();
            const bool onGround = physics.IsCharacterVirtualOnGround();
            float velY = physics.GetCharacterVirtualLinearVelocity().y;
            if (!onGround) {
                wasAirborne = true;
                outPeakY = std::max(outPeakY, feet.y);
            }
            if (wasAirborne && !wasGrounded && onGround) {
                sawLanding = true;
                CHECK(physics.GetLastLandingImpactSpeed() > 4.5f);
                velY = -physics.GetLastLandingImpactSpeed();
            }

            mm.FinalizeMotoricaStep(dt, feet, onGround, velY,
                                    (runSpeed > 0.0f) ? moveDir : Hela::Vec3{}, runSpeed, &physics, 1.0f);
            // Normal jumps must NEVER hijack into falling_idle or hard_landing mocap!
            CHECK(mm.GetActiveMannyAction().empty());
            for (const auto& mat : mm.GetMannySkinPalette())
                for (float v : mat.m) CHECK(std::isfinite(v));

            if (sawLanding && onGround && mm.GetMotoricaLandTimer() > 0.02f) {
                const float pelY = WorldBone(mm, feet, 1.0f, "pelvis").y - feet.y;
                const float flY  = WorldBone(mm, feet, 1.0f, "foot_l").y - feet.y;
                const float frY  = WorldBone(mm, feet, 1.0f, "foot_r").y - feet.y;
                outMinLandPelvisY = std::min(outMinLandPelvisY, pelY);
                if (runSpeed <= 0.01f && mm.GetMotoricaLandTimer() < 0.24f) {
                    outMaxLandFootY = std::max({outMaxLandFootY, flY, frY});
                    outMinLandFootY = std::min({outMinLandFootY, flY, frY});
                }
            }
        }
        CHECK(wasAirborne && sawLanding);
        physics.Reset();
    };

    float fullPeak = 0.0f, shortPeak = 0.0f, runPeak = 0.0f;
    float standMinPelvis = 0.0f, standMaxFoot = 0.0f, standMinFoot = 0.0f;
    float dummy1 = 0.0f, dummy2 = 0.0f, dummy3 = 0.0f;

    runJumpSim(true,  0.0f, fullPeak,  standMinPelvis, standMaxFoot, standMinFoot);
    runJumpSim(false, 0.0f, shortPeak, dummy1, dummy2, dummy3);
    runJumpSim(true,  4.0f, runPeak,   dummy1, dummy2, dummy3);

    // 1. Realistic UE5 GASP jump heights (~1.15m full hold, crisp lower short-hop on tap)
    CHECK(fullPeak > 0.92f && fullPeak < 1.35f);
    CHECK(shortPeak > 0.50f && shortPeak < fullPeak - 0.15f);
    CHECK(runPeak > 0.92f && runPeak < 1.35f);

    // 2. Grounded-Foot Landing IK: pelvis compresses significantly while BOTH feet stay anchored on the floor!
    CHECK(standMinPelvis < bindPelvisY - 0.055f);
    CHECK(standMinFoot > bindFootY - 0.028f);
    CHECK(standMaxFoot < bindFootY + 0.048f);

    // 3. Coyote-Time Ledge Grace Window verification
    {
        Hela::PhysicsEngine physics;
        physics.Initialize();
        physics.SyncSceneColliders({floor, Hela::AABB({-2, 0, -2}, {2, 1.0f, 0.0f})});
        physics.InitCharacterVirtual({0.0f, 1.02f, -0.15f});
        Hela::PhysicsEngine::CharacterJumpSettings js;
        physics.SetCharacterJumpSettings(js);
        for (int f = 0; f < 10; ++f) physics.UpdateCharacterVirtual({0, 0, 0}, false, dt);
        CHECK(physics.IsCharacterVirtualOnGround());
        // Run forward off the z=0 ledge into thin air
        for (int f = 0; f < 12 && physics.IsCharacterVirtualOnGround(); ++f) {
            physics.UpdateCharacterVirtual({0, 0, 6.0f}, false, dt);
        }
        CHECK(!physics.IsCharacterVirtualOnGround());
        // 2 frames (~33ms) after leaving the ledge, pressing Jump must still succeed via Coyote Time!
        physics.UpdateCharacterVirtual({0, 0, 6.0f}, false, dt);
        physics.UpdateCharacterVirtual({0, 0, 6.0f}, true, dt);
        CHECK(physics.DidCharacterJustJump());
        physics.Reset();
    }

    std::printf("jump & land: fullPeak=%.3fm shortPeak=%.3fm runPeak=%.3fm minPelvis=%.3fm (bind=%.3fm) footRange=[%.3f, %.3f]m (bind=%.3fm)\n",
                fullPeak, shortPeak, runPeak, standMinPelvis, bindPelvisY, standMinFoot, standMaxFoot, bindFootY);
}

static void TestVaultClearance(Hela::Motorica::SkinnedModel& model, Hela::MotionMatchingController& mm,
                               float hurdleHeight, float hurdleDepth) {
    Hela::PhysicsEngine physics;
    physics.Initialize();
    const float zFront = -0.70f;
    const float zBack  = zFront - hurdleDepth;
    const Hela::AABB floor({-12, -0.5f, -12}, {12, 0, 12});
    const Hela::AABB hurdle({-2.5f, 0.0f, zBack}, {2.5f, hurdleHeight, zFront});
    physics.SyncSceneColliders({floor, hurdle});

    Hela::Vec3 feet{0.0f, 0.02f, -0.10f};
    physics.InitCharacterVirtual(feet);
    mm.TeleportMotorica(feet);
    mm.GetMotoricaMatcher().yaw = 0.0f;

    const float dt = 1.0f / 60.0f;
    const Hela::Vec3 dir{0.0f, 0.0f, -1.0f};
    for (int f = 0; f < 20; ++f) {
        mm.FinalizeMotoricaStep(dt, feet, true, 0.0f, dir, 4.0f, &physics, 1.0f);
    }

    Hela::Vec3 velocity{};
    Hela::TraversalRenderState state;
    CHECK(mm.TryStartOrStepTraversal(dt, dir, 4.0f, true, &physics, feet, velocity, state));
    CHECK(state.Mode == Hela::TraversalMode::VaultOver);

    float minFootClearance = 10.0f;
    float minBallClearance = 10.0f;
    float minCalfClearance = 10.0f;
    float minPelvisClearance = 10.0f;
    float maxHandPinErr = 0.0f;
    int overHurdleSamples = 0;
    int pinnedSamples = 0;

    for (int f = 0; f < 180 && mm.IsTraversing(); ++f) {
        mm.TryStartOrStepTraversal(dt, dir, 4.0f, false, &physics, feet, velocity, state);
        mm.FinalizeMotoricaStep(dt, feet, true, velocity.y, dir, 4.0f, &physics, 1.0f);

        auto checkInside = [&](const char* boneName, float& minClear) {
            const Hela::Vec3 p = WorldBone(mm, feet, 1.0f, boneName);
            if (p.z <= zFront - 0.01f && p.z >= zBack + 0.01f) {
                ++overHurdleSamples;
                minClear = std::min(minClear, p.y - hurdleHeight);
            }
        };
        checkInside("foot_l", minFootClearance);
        checkInside("foot_r", minFootClearance);
        checkInside("ball_l", minBallClearance);
        checkInside("ball_r", minBallClearance);
        checkInside("calf_l", minCalfClearance);
        checkInside("calf_r", minCalfClearance);
        checkInside("pelvis", minPelvisClearance);

        if (std::getenv("HELA_VAULT_TRACE") && hurdleHeight > 0.85f) {
            const auto pl = WorldBone(mm, feet, 1.0f, "pelvis");
            const auto fl = WorldBone(mm, feet, 1.0f, "foot_l");
            const auto fr = WorldBone(mm, feet, 1.0f, "foot_r");
            const auto bl = WorldBone(mm, feet, 1.0f, "ball_l");
            const auto br = WorldBone(mm, feet, 1.0f, "ball_r");
            const auto cl = WorldBone(mm, feet, 1.0f, "calf_l");
            const auto cr = WorldBone(mm, feet, 1.0f, "calf_r");
            const auto hl = WorldBone(mm, feet, 1.0f, "hand_l");
            std::printf("u=%.2f feet=(%.2f,%.2f) pel=(%.2f,%.2f) cl=(%.2f,%.2f) cr=(%.2f,%.2f) fl=(%.2f,%.2f) fr=(%.2f,%.2f) bl=(%.2f,%.2f) br=(%.2f,%.2f) hl=(%.2f,%.2f) hw=%.2f\n",
                        state.Phase, feet.y, feet.z, pl.y, pl.z, cl.y, cl.z, cr.y, cr.z,
                        fl.y, fl.z, fr.y, fr.z, bl.y, bl.z, br.y, br.z, hl.y, hl.z, state.LeftHandIKWeight);
        }

        const float handW[2] = {state.LeftHandIKWeight, state.RightHandIKWeight};
        for (int s = 0; s < 2; ++s) {
            if (handW[s] > 0.98f) {
                ++pinnedSamples;
                const auto wrist = WorldBone(mm, feet, 1.0f, s == 0 ? "hand_l" : "hand_r");
                const auto pin = s == 0 ? state.LeftHandWorld : state.RightHandWorld;
                const auto target = pin + state.HandSurfaceNormal * 0.008f - dir * 0.042f;
                maxHandPinErr = std::max(maxHandPinErr, (wrist - target).Length());
            }
        }
    }

    CHECK(!mm.IsTraversing());
    CHECK(feet.z < zBack - 0.08f);
    CHECK(overHurdleSamples > 0);
    CHECK(pinnedSamples > 0);
    CHECK(maxHandPinErr < 0.06f);
    CHECK(minFootClearance > 0.015f);
    CHECK(minBallClearance > 0.005f);
    CHECK(minCalfClearance > 0.015f);
    CHECK(minPelvisClearance > 0.30f);

    std::printf("vault h=%.2fm d=%.2fm: minFoot=%.4fm minBall=%.4fm minCalf=%.4fm minPelvis=%.4fm handPinErr=%.4fm exitZ=%.2fm\n",
                hurdleHeight, hurdleDepth, minFootClearance, minBallClearance, minCalfClearance, minPelvisClearance, maxHandPinErr, feet.z);
    physics.Reset();
}

static void TestJumpOverObstacleClearance(Hela::Motorica::SkinnedModel& model, Hela::MotionMatchingController& mm,
                                          float hurdleHeight) {
    (void)model;
    Hela::PhysicsEngine physics;
    physics.Initialize();
    const float zFront = -1.35f;
    const float zBack  = -1.85f;
    const Hela::AABB floor({-24, -0.5f, -24}, {24, 0, 24});
    const Hela::AABB hurdle({-2.5f, 0.0f, zBack}, {2.5f, hurdleHeight, zFront});
    physics.SyncSceneColliders({floor, hurdle});

    Hela::Vec3 feet{0.0f, 0.02f, -0.15f};
    physics.InitCharacterVirtual(feet);
    mm.TeleportMotorica(feet);
    mm.GetMotoricaMatcher().yaw = 0.0f;

    Hela::PhysicsEngine::CharacterJumpSettings js;
    js.JumpHeld = true;
    physics.SetCharacterJumpSettings(js);

    const float dt = 1.0f / 60.0f;
    const Hela::Vec3 moveDir{0.0f, 0.0f, -1.0f};
    for (int f = 0; f < 10; ++f) {
        Hela::Vec3 hVel = mm.StepMotoricaGrounded(dt, moveDir * 4.4f, 0.0f);
        physics.UpdateCharacterVirtual(hVel, false, dt);
        feet = physics.GetCharacterVirtualFeetPosition();
        mm.FinalizeMotoricaStep(dt, feet, physics.IsCharacterVirtualOnGround(),
                                physics.GetCharacterVirtualLinearVelocity().y, moveDir, 4.4f, &physics, 1.0f);
    }

    float minFootClear = 10.0f;
    float minBallClear = 10.0f;
    int overSamples = 0;
    bool jumped = false;

    for (int f = 0; f < 85; ++f) {
        const bool pressJump = (!jumped && feet.z <= -0.55f);
        if (pressJump) jumped = true;
        const bool wasGrounded = physics.IsCharacterVirtualOnGround();
        Hela::Vec3 hVel = wasGrounded ? mm.StepMotoricaGrounded(dt, moveDir * 4.4f, 0.0f) : (moveDir * 4.4f);
        if (pressJump) hVel = moveDir * 4.4f;
        if (!wasGrounded) mm.SteerMotoricaAirborne(dt, 0.0f, true);
        physics.UpdateCharacterVirtual(hVel, pressJump, dt);
        feet = physics.GetCharacterVirtualFeetPosition();
        const bool onGround = physics.IsCharacterVirtualOnGround();
        float velY = physics.GetCharacterVirtualLinearVelocity().y;
        if (!wasGrounded && onGround) velY = -physics.GetLastLandingImpactSpeed();

        mm.FinalizeMotoricaStep(dt, feet, onGround, velY, moveDir, 4.4f, &physics, 1.0f);
        if (!onGround) {
            for (const char* bn : {"foot_l", "foot_r"}) {
                const auto p = WorldBone(mm, feet, 1.0f, bn);
                if (p.z <= zFront - 0.02f && p.z >= zBack + 0.02f) {
                    ++overSamples;
                    minFootClear = std::min(minFootClear, p.y - hurdleHeight);
                }
            }
            for (const char* bn : {"ball_l", "ball_r"}) {
                const auto p = WorldBone(mm, feet, 1.0f, bn);
                if (p.z <= zFront - 0.02f && p.z >= zBack + 0.02f) {
                    minBallClear = std::min(minBallClear, p.y - hurdleHeight);
                }
            }
        }
    }

    CHECK(jumped);
    CHECK(feet.z < zBack - 0.25f);
    CHECK(overSamples > 0);
    CHECK(minFootClear > 0.005f);
    CHECK(minBallClear > -0.005f);
    std::printf("jump over hurdle h=%.2fm: samples=%d minFoot=%.4fm minBall=%.4fm finalZ=%.2fm\n",
                hurdleHeight, overSamples, minFootClear, minBallClear, feet.z);
    physics.Reset();
}

int main() {
    TestRejectedSupport();
    Hela::Motorica::SkinnedModel model;
    CHECK(model.load("assets/models/player/ue5_manny/manny.emm"));
    Hela::MotionMatchingController mm;
    CHECK(mm.HasMotorica());
    TestJumpAndLand(model, mm);
    TestVaultClearance(model, mm, 0.92f, 0.56f);
    TestVaultClearance(model, mm, 0.70f, 0.50f);
    TestJumpOverObstacleClearance(model, mm, 0.65f);
    TestClimb(model, mm, 1.65f, 1.0f, 60);
    TestClimb(model, mm, 2.15f, 1.0f, 60);
    TestClimb(model, mm, 0.85f, 1.0f, 60);
    TestClimb(model, mm, 1.65f, 0.8f, 60);
    TestClimb(model, mm, 1.65f, 1.2f, 60);
    TestClimb(model, mm, 1.65f, 1.0f, 30);
    TestClimb(model, mm, 1.65f, 1.0f, 120);
    TestClimb(model, mm, 1.65f, 1.0f, 60, true);
    TestClimb(model, mm, 1.65f, 1.0f, 60, false, true);
    std::printf("Traversal: %s (%d failures)\n", failures ? "FAIL" : "PASS", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
