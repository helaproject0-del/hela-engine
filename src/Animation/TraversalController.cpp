#include "TraversalController.h"
#include "../Physics/PhysicsEngine.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>

namespace Hela {

namespace {

constexpr float kPi = 3.14159265358979323846f;

float WrapAngleRad(float a) noexcept {
    while (a > kPi)  a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}

float SmoothStep01(float edge0, float edge1, float x) noexcept {
    const float diff = edge1 - edge0;
    if (std::abs(diff) < 1e-5f) return (x >= edge1) ? 1.0f : 0.0f;
    const float t = std::clamp((x - edge0) / diff, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Evaluate Motorica / Manny world forward direction from yaw (-Z forward at yaw = 0)
Vec3 YawToForwardXZ(float yawRad) noexcept {
    return {-std::sin(yawRad), 0.0f, -std::cos(yawRad)};
}

float ForwardXZToYaw(const Vec3& dir) noexcept {
    return std::atan2(-dir.x, -dir.z);
}

Vec3 RotateHoriz(const Vec3& dirXZ, float angleRad) noexcept {
    const float c = std::cos(angleRad);
    const float s = std::sin(angleRad);
    return {c * dirXZ.x + s * dirXZ.z, 0.0f, -s * dirXZ.x + c * dirXZ.z};
}

Vec3 RightFromForwardXZ(const Vec3& fwd) noexcept {
    return {-fwd.z, 0.0f, fwd.x};
}

float LerpAngleRad(float a, float b, float t) noexcept {
    return WrapAngleRad(a + WrapAngleRad(b - a) * std::clamp(t, 0.0f, 1.0f));
}

// Evaluates a C2 quintic smootherstep t in [0, 1]
float SmootherStep01(float x) noexcept {
    const float t = std::clamp(x, 0.0f, 1.0f);
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

// Tests whether direction `candDir` is blocked horizontally across knee-to-chest height.
bool ProbeCorridor(PhysicsEngine* physics,
                   const Vec3& feetPos,
                   const Vec3& candDir,
                   float maxDist,
                   PhysicsRaycastHit& outBestHit,
                   float sphereRadius = 0.28f) {
    outBestHit = {};
    outBestHit.Distance = maxDist;
    if (!physics || maxDist <= 0.05f) return false;

    bool blocked = false;
    auto considerHit = [&](const PhysicsRaycastHit& h) {
        if (!h.Hit) return;
        // Walkable gentle slopes (<= 45 deg) and steps <= 0.40m are NOT obstacles
        if (std::abs(h.Normal.y) >= 0.62f) return;
        if (h.Distance < outBestHit.Distance) {
            outBestHit = h;
            blocked = true;
        }
    };

    // Horizontal ray just above walkable 0.40m step-up catches vertical faces of 0.45m-0.75m low hurdles cleanly
    PhysicsRaycastHit hWaist{};
    if (physics->RaycastSolid(Ray{feetPos + Vec3{0.0f, 0.46f, 0.0f}, candDir}, maxDist + sphereRadius * 0.4f, hWaist)) {
        considerHit(hWaist);
    }
    // Sweep sphere covering 0.46m..0.98m vertical span (catches corners & rails)
    PhysicsRaycastHit hLow{};
    if (physics->SphereCastSolid(feetPos + Vec3{0.0f, 0.72f, 0.0f}, candDir, sphereRadius * 0.92f, maxDist, hLow)) {
        considerHit(hLow);
    }
    // Companion chest ray at +1.18m catches awnings and head-height beams
    PhysicsRaycastHit hHigh{};
    if (physics->RaycastSolid(Ray{feetPos + Vec3{0.0f, 1.18f, 0.0f}, candDir}, maxDist + sphereRadius * 0.6f, hHigh)) {
        considerHit(hHigh);
    }
    return blocked;
}

} // namespace

void TraversalController::Reset() noexcept {
    m_CommittedAvoidSide = 0;
    m_CommitTimer = 0.0f;
    m_ClearTimer = 0.0f;
    m_HasSmoothedSteer = false;
    m_SmoothedBraceWeight = 0.0f;
    m_SmoothedLeftBraceW = 0.0f;
    m_SmoothedRightBraceW = 0.0f;
    m_BraceHoldTimer = 0.0f;
    m_CachedSideSign = 0.0f;
    m_LastSteering = {};

    m_Mode = TraversalMode::None;
    m_ActiveLedge = {};
    m_Elapsed = 0.0f;
    m_Cooldown = 0.0f;
    m_JumpBufferTimer = 0.0f;
    m_FiredPlantSFX = false;
    m_FiredStepSFX = false;
    m_RenderState = {};
}

void TraversalController::UpdateCooldown(float dt) noexcept {
    const float clampedDt = std::clamp(dt, 0.0f, 0.05f);
    m_Cooldown = std::max(0.0f, m_Cooldown - clampedDt);
    m_JumpBufferTimer = std::max(0.0f, m_JumpBufferTimer - clampedDt);
}

SteeringResult TraversalController::EvaluateAvoidanceAndBrace(
    float dt,
    const Vec3& feetPos,
    float currentYawRad,
    const Vec3& desiredDirXZ,
    float desiredSpeed,
    float desiredYawRad,
    const TraversalConfig& cfg,
    PhysicsEngine* physics) {

    const float clampedDt = std::clamp(dt, 1e-4f, 0.05f);
    m_CommitTimer = std::max(0.0f, m_CommitTimer - clampedDt);
    m_BraceHoldTimer = std::max(0.0f, m_BraceHoldTimer - clampedDt);

    Vec3 inputDir = {desiredDirXZ.x, 0.0f, desiredDirXZ.z};
    const float inputLenSq = inputDir.LengthSquared();
    const bool hasMoveInput = (inputLenSq > 1e-4f && desiredSpeed > 0.05f);
    if (hasMoveInput) {
        inputDir = inputDir / std::sqrt(inputLenSq);
    } else {
        inputDir = YawToForwardXZ(currentYawRad);
    }

    SteeringResult res;
    res.SteeredDir = inputDir;
    res.SteeredSpeed = hasMoveInput ? desiredSpeed : 0.0f;
    res.SteeredYawRad = hasMoveInput ? desiredYawRad : currentYawRad;
    res.LookYawRad = res.SteeredYawRad;

    if (!physics || (!cfg.AutoAvoidObstacles && !cfg.EnableWallBrace)) {
        m_SmoothedBraceWeight = 0.0f;
        m_SmoothedLeftBraceW = 0.0f;
        m_SmoothedRightBraceW = 0.0f;
        m_HasSmoothedSteer = false;
        m_LastSteering = res;
        return res;
    }

    const Vec3 bodyFwd = YawToForwardXZ(currentYawRad);
    const Vec3 bodyRight = RightFromForwardXZ(bodyFwd);

    // -------------------------------------------------------------------------
    // 1. Whisker Fan Obstacle Scanning (only if moving or wall-brace cooling down)
    // -------------------------------------------------------------------------
    float targetBraceW = 0.0f;
    float targetLeftW  = 0.0f;
    float targetRightW = 0.0f;
    float targetSideSign = 0.0f;
    Vec3 targetLeftWorld  = m_CachedBraceLeft;
    Vec3 targetRightWorld = m_CachedBraceRight;
    Vec3 targetWallNorm   = m_CachedBraceNormal;

    if (hasMoveInput) {
        const float speed01 = std::clamp(desiredSpeed / 5.5f, 0.0f, 1.0f);
        const float lookAhead = std::clamp(cfg.AvoidanceLookAhead * (0.58f + 0.50f * speed01), 0.72f, 1.95f);

        PhysicsRaycastHit centerHit{};
        const bool centerBlocked = ProbeCorridor(physics, feetPos, inputDir, lookAhead, centerHit, 0.28f);

        if (centerBlocked) {
            m_ClearTimer = 0.0f;
            Vec3 flatWallN = {centerHit.Normal.x, 0.0f, centerHit.Normal.z};
            if (flatWallN.LengthSquared() < 1e-4f) flatWallN = inputDir * -1.0f;
            flatWallN = flatWallN.Normalized();
            const float intoWall = Vec3::Dot(inputDir, flatWallN * -1.0f); // 1.0 = head-on

            // Candidate angles fan out symmetrically left (-) and right (+)
            static constexpr std::array<float, 4> kHalfFanDeg = {20.0f, 40.0f, 60.0f, 78.0f};
            struct SideCandidate {
                bool Valid = false;
                float AngleRad = 0.0f;
                Vec3 Dir = {};
                float ClearDist = 0.0f;
                float Score = -1e9f;
            };

            auto evalSide = [&](int sideSign) -> SideCandidate {
                SideCandidate best;
                const float reqClear = std::max(centerHit.Distance + 0.48f, lookAhead * 0.80f);
                for (float deg : kHalfFanDeg) {
                    // RotateHoriz(+a): rotates -Z toward +X? Let's verify:
                    // input=(0,0,-1), RotateHoriz(a): x = sin(-a) = -sin(a), so +ang is RIGHT (-deg? Wait):
                    // RotateHoriz({0,0,-1}, a): x = c*0 + s*(-1) = -s, z = -s*0 + c*(-1) = -c.
                    // For a > 0, x < 0 (LEFT!). For a < 0, x > 0 (RIGHT!).
                    const float signedAngRad = -static_cast<float>(sideSign) * ToRadians(deg);
                    const Vec3 candDir = RotateHoriz(inputDir, signedAngRad).Normalized();
                    PhysicsRaycastHit candHit{};
                    const bool candBlocked = ProbeCorridor(physics, feetPos, candDir, lookAhead * 1.18f, candHit, 0.25f);
                    const float clearD = candBlocked ? candHit.Distance : (lookAhead * 1.18f);
                    if (!candBlocked || clearD >= reqClear) {
                        const float turnPenalty = (deg / 78.0f) * 0.55f;
                        const float distReward  = (clearD / (lookAhead * 1.18f)) * 0.90f;
                        const float hysteresis  = (m_CommittedAvoidSide == sideSign && m_CommitTimer > 0.0f) ? 0.50f : 0.0f;
                        const Vec3 wallTan = RightFromForwardXZ(flatWallN * -1.0f) * static_cast<float>(sideSign);
                        const float tangentBonus = std::clamp(Vec3::Dot(inputDir, wallTan), -0.35f, 0.35f) * 0.45f;
                        const float score = distReward + hysteresis + tangentBonus - turnPenalty;
                        if (score > best.Score) {
                            best.Valid = true;
                            best.AngleRad = signedAngRad;
                            best.Dir = candDir;
                            best.ClearDist = clearD;
                            best.Score = score;
                        }
                    }
                }
                return best;
            };

            const SideCandidate leftCand = evalSide(-1);
            const SideCandidate rightCand = evalSide(+1);

            // Dead-on push into wide flat wall (<0.92m, intoWall > 0.84f, best passable needs extreme turn or none found)
            const bool hasModerateCorridor = (leftCand.Valid && std::abs(leftCand.AngleRad) <= ToRadians(62.0f)) ||
                                             (rightCand.Valid && std::abs(rightCand.AngleRad) <= ToRadians(62.0f));
            const bool allowAvoidCurve = cfg.AutoAvoidObstacles &&
                                         (hasModerateCorridor || (intoWall < 0.88f && (leftCand.Valid || rightCand.Valid)));

            if (allowAvoidCurve && (leftCand.Valid || rightCand.Valid)) {
                int chosenSide = 0;
                const SideCandidate* chosen = nullptr;
                if (leftCand.Valid && rightCand.Valid) {
                    if (leftCand.Score >= rightCand.Score) {
                        chosenSide = -1; chosen = &leftCand;
                    } else {
                        chosenSide = +1; chosen = &rightCand;
                    }
                } else if (leftCand.Valid) {
                    chosenSide = -1; chosen = &leftCand;
                } else {
                    chosenSide = +1; chosen = &rightCand;
                }

                m_CommittedAvoidSide = chosenSide;
                m_CommitTimer = 0.40f;

                // Blend strength scales smoothly as capsule closes into obstacle
                const float urg = SmoothStep01(lookAhead, 0.36f, centerHit.Distance);
                Vec3 rawSteer = Vec3::Lerp(inputDir, chosen->Dir, std::clamp(0.45f + 0.55f * urg, 0.0f, 1.0f));
                rawSteer.y = 0.0f;
                if (rawSteer.LengthSquared() > 1e-5f) rawSteer = rawSteer.Normalized();

                if (!m_HasSmoothedSteer) {
                    m_SmoothedSteerDir = rawSteer;
                    m_HasSmoothedSteer = true;
                } else {
                    const float kDir = 1.0f - std::exp(-11.0f * clampedDt);
                    m_SmoothedSteerDir = Vec3::Lerp(m_SmoothedSteerDir, rawSteer, kDir).Normalized();
                }

                const float alignCos = std::clamp(Vec3::Dot(inputDir, m_SmoothedSteerDir), 0.25f, 1.0f);
                res.AvoidActive = true;
                res.SteeredDir = m_SmoothedSteerDir;
                res.SteeredSpeed = desiredSpeed * (0.76f + 0.22f * alignCos);
                res.SteeredYawRad = ForwardXZToYaw(m_SmoothedSteerDir);
                res.LookYawRad = ForwardXZToYaw(chosen->Dir); // TLOU2 head leads into curve
            } else if (cfg.EnableWallBrace) {
                // Wide head-on wall: measure true chest-to-wall distance so arms only brace inside natural ~0.72m reach
                m_HasSmoothedSteer = false;
                PhysicsRaycastHit chestWallRay{};
                const float chestY = feetPos.y + 1.28f;
                const bool hasChestWall = physics->RaycastSolid(
                    Ray{Vec3{feetPos.x, chestY, feetPos.z}, flatWallN * -1.0f}, 1.20f, chestWallRay) &&
                    std::abs(chestWallRay.Normal.y) < 0.55f;
                const float trueWallDist = hasChestWall ? chestWallRay.Distance : (centerHit.Distance + 0.25f);

                const float standoffDist = 0.50f; // Stops capsule comfortably clear before 0.35m Jolt collider
                const float slowZone = 1.10f;
                if (trueWallDist < slowZone) {
                    const float freeFrac = SmoothStep01(standoffDist, slowZone, trueWallDist);
                    res.SteeredSpeed = desiredSpeed * freeFrac;
                    if (intoWall > 0.72f) {
                        res.SteeredYawRad = LerpAngleRad(desiredYawRad, ForwardXZToYaw(flatWallN * -1.0f), 1.0f - freeFrac);
                    }
                }

                if (trueWallDist <= 0.74f) {
                    const Vec3 wallTan = RightFromForwardXZ(flatWallN * -1.0f);
                    const Vec3 braceRef = hasChestWall
                        ? Vec3{chestWallRay.Point.x, chestY, chestWallRay.Point.z}
                        : Vec3{centerHit.Point.x, chestY, centerHit.Point.z};

                    auto refineWallPoint = [&](float latOff, float heightOff, Vec3& outPt) -> bool {
                        const Vec3 origin = feetPos + Vec3{0.0f, 1.28f + heightOff, 0.0f} + wallTan * latOff;
                        PhysicsRaycastHit h{};
                        if (physics->RaycastSolid(Ray{origin, flatWallN * -1.0f}, 0.90f, h) && std::abs(h.Normal.y) < 0.55f) {
                            outPt = h.Point + Vec3{h.Normal.x, 0.0f, h.Normal.z} * 0.028f;
                            return true;
                        }
                        return false;
                    };

                    // Asymmetric TLOU2 palm heights & widths (natural upward forearm angle, zero robotic symmetry)
                    const bool hasL = refineWallPoint(-0.20f, -0.04f, targetLeftWorld);
                    const bool hasR = refineWallPoint(+0.20f,  0.03f, targetRightWorld);
                    if (!hasL) targetLeftWorld  = braceRef + flatWallN * 0.028f - wallTan * 0.20f + Vec3{0.0f, -0.04f, 0.0f};
                    if (!hasR) targetRightWorld = braceRef + flatWallN * 0.028f + wallTan * 0.20f + Vec3{0.0f,  0.03f, 0.0f};

                    const float proxW = SmoothStep01(0.74f, 0.50f, trueWallDist);
                    targetBraceW = proxW * std::clamp((intoWall - 0.35f) / 0.45f, 0.40f, 1.0f);
                    targetWallNorm = flatWallN;
                    targetSideSign = 0.0f;

                    // TLOU2: lead palm braces firmly, off-hand softly joins only when squared close (<0.60m)
                    if (intoWall >= 0.88f && trueWallDist <= 0.62f) {
                        targetRightW = targetBraceW;
                        targetLeftW  = targetBraceW * 0.78f;
                    } else {
                        const float sideDot = Vec3::Dot(bodyRight, flatWallN * -1.0f);
                        if (sideDot >= -0.15f) {
                            targetRightW = targetBraceW;
                            targetLeftW  = 0.0f;
                        } else {
                            targetLeftW  = targetBraceW;
                            targetRightW = 0.0f;
                        }
                    }
                    m_BraceHoldTimer = 0.25f;
                }
            }
        } else {
            // Center corridor clear: decay avoidance hysteresis cleanly
            m_ClearTimer += clampedDt;
            if (m_ClearTimer > 0.36f) {
                m_CommittedAvoidSide = 0;
                m_HasSmoothedSteer = false;
            }

            // TLOU2 Parallel Wall-Brush: engage only along a verified continuous wall within 0.62m
            if (cfg.EnableWallBrace && desiredSpeed > 0.85f) {
                for (int s : {-1, +1}) {
                    const Vec3 latDir = bodyRight * static_cast<float>(s);
                    PhysicsRaycastHit latHit{}, latAhead{};
                    if (physics->RaycastSolid(Ray{feetPos + Vec3{0.0f, 1.12f, 0.0f}, latDir}, 0.62f, latHit) &&
                        std::abs(latHit.Normal.y) < 0.45f && latHit.Distance >= 0.34f &&
                        physics->RaycastSolid(Ray{feetPos + bodyFwd * 0.55f + Vec3{0.0f, 1.12f, 0.0f}, latDir}, 0.68f, latAhead) &&
                        Vec3::Dot(latHit.Normal, latAhead.Normal) > 0.90f &&
                        std::abs(latHit.Distance - latAhead.Distance) < 0.16f) {
                        const float latProx = SmoothStep01(0.62f, 0.42f, latHit.Distance);
                        targetBraceW = latProx * 0.52f;
                        targetWallNorm = {latHit.Normal.x, 0.0f, latHit.Normal.z};
                        if (targetWallNorm.LengthSquared() > 1e-4f) targetWallNorm = targetWallNorm.Normalized();
                        else targetWallNorm = latDir * -1.0f;
                        const Vec3 palmTarget = latHit.Point + targetWallNorm * 0.028f + bodyFwd * 0.10f;
                        if (s < 0) {
                            targetLeftWorld = palmTarget;
                            targetLeftW = targetBraceW;
                            targetRightW = 0.0f;
                        } else {
                            targetRightWorld = palmTarget;
                            targetRightW = targetBraceW;
                            targetLeftW = 0.0f;
                        }
                        targetSideSign = static_cast<float>(s);
                        res.WallBrushActive = true;
                        m_BraceHoldTimer = 0.12f;
                        break;
                    }
                }
            }
        }
    } else if (cfg.EnableWallBrace) {
        // When standing still right next to a wall, fade smoothly back to relaxed idle unless facing closely
        PhysicsRaycastHit closeHit{};
        if (physics->RaycastSolid(Ray{feetPos + Vec3{0.0f, 1.28f, 0.0f}, bodyFwd}, 0.62f, closeHit) &&
            std::abs(closeHit.Normal.y) < 0.50f && m_BraceHoldTimer > 0.0f) {
            Vec3 flatWallN = {closeHit.Normal.x, 0.0f, closeHit.Normal.z};
            if (flatWallN.LengthSquared() > 1e-4f) flatWallN = flatWallN.Normalized();
            else flatWallN = bodyFwd * -1.0f;
            const Vec3 wallTan = RightFromForwardXZ(flatWallN * -1.0f);
            targetLeftWorld  = Vec3{closeHit.Point.x, feetPos.y + 1.24f, closeHit.Point.z} + flatWallN * 0.028f - wallTan * 0.20f;
            targetRightWorld = Vec3{closeHit.Point.x, feetPos.y + 1.31f, closeHit.Point.z} + flatWallN * 0.028f + wallTan * 0.20f;
            targetWallNorm   = flatWallN;
            targetBraceW     = 0.55f * SmoothStep01(0.0f, 0.25f, m_BraceHoldTimer);
            targetLeftW      = targetBraceW * 0.85f;
            targetRightW     = targetBraceW;
            targetSideSign   = 0.0f;
        }
    }

    // Critically damped / exponential smooth for TLOU2 Wall Brace IK
    const float braceRate = (targetBraceW > m_SmoothedBraceWeight) ? 10.5f : 6.5f;
    const float kBrace = 1.0f - std::exp(-braceRate * clampedDt);
    m_SmoothedBraceWeight += (targetBraceW - m_SmoothedBraceWeight) * kBrace;
    m_SmoothedLeftBraceW  += (targetLeftW  - m_SmoothedLeftBraceW)  * kBrace;
    m_SmoothedRightBraceW += (targetRightW - m_SmoothedRightBraceW) * kBrace;

    if (targetBraceW > 0.01f) {
        const float kPt = 1.0f - std::exp(-16.0f * clampedDt);
        if (m_CachedBraceLeft.LengthSquared() < 1e-5f) m_CachedBraceLeft = targetLeftWorld;
        if (m_CachedBraceRight.LengthSquared() < 1e-5f) m_CachedBraceRight = targetRightWorld;
        m_CachedBraceLeft   = Vec3::Lerp(m_CachedBraceLeft, targetLeftWorld, kPt);
        m_CachedBraceRight  = Vec3::Lerp(m_CachedBraceRight, targetRightWorld, kPt);
        m_CachedBraceNormal = Vec3::Lerp(m_CachedBraceNormal, targetWallNorm, kPt).Normalized();
        m_CachedSideSign    = targetSideSign;
    }

    res.WallBraceActive      = (m_SmoothedBraceWeight > 0.02f) && (std::abs(m_CachedSideSign) < 0.5f);
    res.WallBrushActive      = res.WallBrushActive || ((m_SmoothedBraceWeight > 0.02f) && (std::abs(m_CachedSideSign) >= 0.5f));
    res.BraceWeight          = m_SmoothedBraceWeight;
    res.BraceLeftHandWorld   = m_CachedBraceLeft;
    res.BraceRightHandWorld  = m_CachedBraceRight;
    res.BraceSurfaceNormal   = m_CachedBraceNormal;
    res.BraceLeftHandWeight  = m_SmoothedLeftBraceW;
    res.BraceRightHandWeight = m_SmoothedRightBraceW;
    res.BraceSideSign        = m_CachedSideSign;

    m_LastSteering = res;
    return res;
}

TraversalController::LedgeCandidate TraversalController::ScanClimbableLedge(
    const Vec3& feetPos,
    float currentYawRad,
    const Vec3& probeDirXZ,
    const TraversalConfig& cfg,
    PhysicsEngine* physics,
    float modelScale) const {

    LedgeCandidate cand;
    if (!physics) return cand;

    Vec3 dir = {probeDirXZ.x, 0.0f, probeDirXZ.z};
    if (dir.LengthSquared() < 1e-4f) dir = YawToForwardXZ(currentYawRad);
    else dir = dir.Normalized();

    // 1. Overhead ceiling clamp so downward ledge probes inside rooms do not hit the ceiling
    float safeCeilY = feetPos.y + cfg.MaxClimbHeight + 0.55f;
    {
        PhysicsRaycastHit ceilHit{};
        if (physics->SphereCastSolid(feetPos + Vec3{0.0f, 0.90f, 0.0f}, Vec3{0.0f, 1.0f, 0.0f},
                                     0.24f, cfg.MaxClimbHeight + 0.45f, ceilHit, true)) {
            safeCeilY = std::min(safeCeilY, ceilHit.Point.y - 0.08f);
        }
    }

    // 2. Front obstacle face detection across shin/waist/chest/reach heights (start 0.14m behind center)
    // Crisp horizontal rays ensure low 0.44m-0.65m hurdles hit their vertical front face without top-lip normal distortion.
    const float reachDist = 1.28f;
    PhysicsRaycastHit frontHit{};
    bool foundFront = false;
    static constexpr std::array<float, 5> kRayHeights = {0.44f, 0.68f, 0.96f, 1.28f, 1.62f};
    for (float h : kRayHeights) {
        const Vec3 startPt = feetPos + Vec3{0.0f, h, 0.0f} - dir * 0.14f;
        PhysicsRaycastHit hit{};
        if (physics->RaycastSolid(Ray{startPt, dir}, reachDist + 0.14f, hit, true)) {
            if (std::abs(hit.Normal.y) < 0.48f && (!foundFront || hit.Distance < frontHit.Distance)) {
                frontHit = hit;
                foundFront = true;
            }
        }
    }
    if (!foundFront) {
        static constexpr std::array<float, 2> kSphereHeights = {0.72f, 1.18f};
        for (float h : kSphereHeights) {
            const Vec3 startPt = feetPos + Vec3{0.0f, h, 0.0f} - dir * 0.14f;
            PhysicsRaycastHit hit{};
            if (physics->SphereCastSolid(startPt, dir, 0.18f, reachDist + 0.14f, hit, true)) {
                if (std::abs(hit.Normal.y) < 0.48f && (!foundFront || hit.Distance < frontHit.Distance)) {
                    frontHit = hit;
                    foundFront = true;
                }
            }
        }
    }
    if (!foundFront) return cand;

    Vec3 wallNormalXZ = {frontHit.Normal.x, 0.0f, frontHit.Normal.z};
    if (wallNormalXZ.LengthSquared() < 1e-4f) wallNormalXZ = dir * -1.0f;
    wallNormalXZ = wallNormalXZ.Normalized();
    const Vec3 intoWall = wallNormalXZ * -1.0f;

    // Require player intent to be reasonably aligned toward the obstacle
    if (Vec3::Dot(dir, intoWall) < 0.52f) return cand;

    // 3. Probe downward slightly inside top edge to locate exact flat ledge height
    PhysicsRaycastHit topHit{};
    bool foundTop = false;
    static constexpr std::array<float, 3> kEdgeInsets = {0.10f, 0.22f, 0.34f};
    for (float inset : kEdgeInsets) {
        const Vec3 topOrigin{
            frontHit.Point.x + intoWall.x * inset,
            safeCeilY,
            frontHit.Point.z + intoWall.z * inset
        };
        const float downSpan = (safeCeilY - (feetPos.y + cfg.MinClimbHeight)) + 0.12f;
        if (downSpan <= 0.15f) continue;
        PhysicsRaycastHit h{};
        if (physics->RaycastSolid(Ray{topOrigin, Vec3{0.0f, -1.0f, 0.0f}}, downSpan, h, true)) {
            if (h.Normal.y >= 0.68f) {
                const float ledgeH = h.Point.y - feetPos.y;
                if (ledgeH >= cfg.MinClimbHeight && ledgeH <= cfg.MaxClimbHeight) {
                    topHit = h;
                    foundTop = true;
                    break;
                }
            }
        }
    }
    if (!foundTop) return cand;

    const float ledgeHeight = topHit.Point.y - feetPos.y;
    if (ledgeHeight > 2.30f * modelScale) return cand;
    const Vec3 ledgeTan = RightFromForwardXZ(intoWall);

    // 4. Verify BOTH Left & Right Hand Contacts on top surface (with fallback narrower grip on pillars)
    PhysicsRaycastHit leftHandHit{}, rightHandHit{};
    bool bothHandsSupported = false;
    for (float halfSpan : {0.23f * modelScale, 0.15f * modelScale}) {
        auto probePalm = [&](float sideOffset, PhysicsRaycastHit& outPalm) -> bool {
            const Vec3 pOrigin{
                frontHit.Point.x + intoWall.x * 0.12f + ledgeTan.x * sideOffset,
                topHit.Point.y + 0.24f,
                frontHit.Point.z + intoWall.z * 0.12f + ledgeTan.z * sideOffset
            };
            return physics->RaycastSolid(Ray{pOrigin, Vec3{0.0f, -1.0f, 0.0f}}, 0.48f, outPalm, true) &&
                   outPalm.Normal.y >= 0.62f &&
                   std::abs(outPalm.Point.y - topHit.Point.y) <= 0.20f;
        };
        if (probePalm(-halfSpan, leftHandHit) && probePalm(+halfSpan, rightHandHit)) {
            bothHandsSupported = true;
            break;
        }
    }
    if (!bothHandsSupported) return cand;

    const Vec3 surfNorm = (leftHandHit.Normal + rightHandHit.Normal).Normalized();
    const Vec3 leftPalmWorld  = leftHandHit.Point  + leftHandHit.Normal * 0.028f;
    const Vec3 rightPalmWorld = rightHandHit.Point + rightHandHit.Normal * 0.028f;

    // 5. Determine VaultOver vs LowMantle / HighClimb by probing obstacle thickness & far ground drop
    bool isVault = false;
    float vaultDepth = 0.0f;
    Vec3 vaultLandingFeet = {};

    if (ledgeHeight <= 1.38f) {
        // Ensure top path across hurdle is unobstructed for torso clearance
        PhysicsRaycastHit topObstruction{};
        const Vec3 sweepStart = Vec3{frontHit.Point.x, topHit.Point.y + 0.34f, frontHit.Point.z} - intoWall * 0.15f;
        const bool blockedAbove = physics->SphereCastSolid(
            sweepStart, intoWall, 0.24f, cfg.MaxVaultDepth + 0.55f, topObstruction, true);

        if (!blockedAbove) {
            for (float d = 0.42f; d <= cfg.MaxVaultDepth + 0.25f; d += 0.18f) {
                const Vec3 probeXZ = Vec3{frontHit.Point.x, topHit.Point.y + 0.16f, frontHit.Point.z} + intoWall * d;
                PhysicsRaycastHit farDown{};
                if (physics->RaycastSolid(Ray{probeXZ, Vec3{0.0f, -1.0f, 0.0f}}, ledgeHeight + 1.50f, farDown, true)) {
                    // Dropped off the back side onto a valid landing floor
                    if (farDown.Point.y < topHit.Point.y - 0.30f &&
                        farDown.Point.y >= feetPos.y - 1.35f &&
                        farDown.Normal.y >= 0.65f) {
                        isVault = true;
                        vaultDepth = d;
                        // Athletic vault landing clearance: land ~0.54m past back lip so trailing leg clears cleanly
                        bool foundClearLanding = false;
                        for (float extraClear : {0.54f, 0.40f, 0.26f}) {
                            const Vec3 landOrigin = Vec3{frontHit.Point.x, topHit.Point.y + 0.18f, frontHit.Point.z} +
                                                    intoWall * (d + extraClear);
                            PhysicsRaycastHit finalFloor{};
                            if (physics->RaycastSolid(Ray{landOrigin, Vec3{0.0f, -1.0f, 0.0f}}, ledgeHeight + 1.50f, finalFloor, true) &&
                                finalFloor.Normal.y >= 0.65f &&
                                std::abs(finalFloor.Point.y - farDown.Point.y) < 0.35f) {
                                vaultLandingFeet = finalFloor.Point + Vec3{0.0f, 0.015f, 0.0f};
                                foundClearLanding = true;
                                break;
                            }
                        }
                        if (!foundClearLanding) {
                            vaultLandingFeet = farDown.Point + intoWall * 0.34f + Vec3{0.0f, 0.015f, 0.0f};
                        }
                        break;
                    }
                }
            }
        }
    }

    // 6. Compute Landing Spot + Standing Headroom Check
    Vec3 landingPos;
    TraversalMode chosenMode;
    if (isVault) {
        chosenMode = TraversalMode::VaultOver;
        landingPos = vaultLandingFeet;
    } else {
        chosenMode = (ledgeHeight <= 1.05f) ? TraversalMode::LowMantle : TraversalMode::HighClimb;
        // Landing onto top platform 0.48m past the front lip
        const Vec3 standProbe{
            frontHit.Point.x + intoWall.x * 0.48f,
            topHit.Point.y + 0.25f,
            frontHit.Point.z + intoWall.z * 0.48f
        };
        PhysicsRaycastHit topLandingHit{};
        if (!physics->RaycastSolid(Ray{standProbe, Vec3{0.0f, -1.0f, 0.0f}}, 0.55f, topLandingHit, true) ||
            topLandingHit.Normal.y < 0.65f ||
            std::abs(topLandingHit.Point.y - topHit.Point.y) > 0.22f) {
            return cand;
        }
        landingPos = topLandingHit.Point + Vec3{0.0f, 0.015f, 0.0f};
    }

    Vec3 footTargets[2]{};
    if (!isVault) {
        for (int side = 0; side < 2; ++side) {
            const float sideOffset = (side == 0 ? -0.10f : 0.10f) * modelScale;
            const bool lead = (side == 0) == (-m_LeadSide > 0.0f);
            // AAA: Find actual foothold on wall surface, not just fixed offset
            Vec3 bestFoot = {};
            bool foundFoot = false;
            // Try multiple heights on the wall for a foothold
            for (float wallH : {0.35f, 0.55f, 0.75f}) {
                const Vec3 wallProbe = frontHit.Point + intoWall * (0.05f * modelScale) +
                                       ledgeTan * sideOffset +
                                       Vec3{0.0f, wallH * modelScale, 0.0f} +
                                       frontHit.Normal * 0.02f;
                PhysicsRaycastHit wallHit{};
                // Raycast into the wall to find a ledge/step
                if (physics->RaycastSolid(Ray{wallProbe, intoWall * -1.0f}, 0.30f, wallHit, true) &&
                    wallHit.Normal.y < 0.48f) {
                    // Found wall face - use as foothold reference
                    bestFoot = wallHit.Point + wallHit.Normal * 0.04f;
                    foundFoot = true;
                    break;
                }
            }
            if (!foundFoot) {
                // Fallback: use top surface near edge
                const Vec3 support = lead
                    ? Vec3{frontHit.Point.x, landingPos.y, frontHit.Point.z} + intoWall * (0.25f * modelScale)
                    : landingPos;
                const Vec3 origin = support + ledgeTan * sideOffset + Vec3{0.0f, 0.24f, 0.0f};
                PhysicsRaycastHit footHit{};
                if (!physics->RaycastSolid(Ray{origin, {0.0f, -1.0f, 0.0f}}, 0.50f, footHit, true) ||
                    footHit.Normal.y < 0.65f || std::abs(footHit.Point.y - topHit.Point.y) > 0.20f) return cand;
                bestFoot = footHit.Point;
            }
            footTargets[side] = bestFoot;
        }
    }

    // Standing headroom clearance at landing destination (sphere radius 0.26m swept 1.25m up)
    PhysicsRaycastHit headHit{};
    if (physics->SphereCastSolid(landingPos + Vec3{0.0f, 0.38f, 0.0f}, Vec3{0.0f, 1.0f, 0.0f},
                                 0.26f, 1.22f, headHit, true)) {
        return cand;
    }

    cand.Valid           = true;
    cand.Mode            = chosenMode;
    cand.LedgeHeight     = ledgeHeight;
    cand.Depth           = vaultDepth;
    cand.FrontWallPoint  = frontHit.Point;
    cand.WallNormalXZ    = wallNormalXZ;
    cand.LedgeTopPoint   = topHit.Point;
    cand.SurfaceNormal   = surfNorm;
    cand.LeftHandTarget  = leftPalmWorld;
    cand.RightHandTarget = rightPalmWorld;
    cand.LeftFootTarget  = footTargets[0];
    cand.RightFootTarget = footTargets[1];
    cand.LandingFeetPos  = landingPos;
    cand.ApproachYawRad  = ForwardXZToYaw(intoWall);
    return cand;
}

bool TraversalController::TryStartTraversal(
    const Vec3& feetPos,
    float currentYawRad,
    const Vec3& inputDirXZ,
    float desiredSpeed,
    bool isGrounded,
    bool triggerRequested,
    const TraversalConfig& cfg,
    PhysicsEngine* physics,
    float modelScale) {

    if (m_Mode != TraversalMode::None || m_Cooldown > 0.0f || !physics) return false;
    if (!triggerRequested && m_JumpBufferTimer <= 0.0f && !cfg.AutoClimbLedges) return false;

    const bool hasInput = (inputDirXZ.LengthSquared() > 1e-4f);
    // Require forward movement input when auto-climb is enabled
    if (!triggerRequested && m_JumpBufferTimer <= 0.0f && cfg.AutoClimbLedges && !hasInput) return false;

    const Vec3 probeDir = hasInput ? inputDirXZ.Normalized() : YawToForwardXZ(currentYawRad);
    const LedgeCandidate cand = ScanClimbableLedge(feetPos, currentYawRad, probeDir, cfg, physics, modelScale);
    if (!cand.Valid) return false;

    // Start traversal smoothly!
    m_Mode            = cand.Mode;
    m_ActiveLedge     = cand;
    m_StartFeetPos    = feetPos;
    m_ModelScale      = modelScale;
    m_PrevFeetPos     = feetPos;
    m_StartYawRad     = currentYawRad;
    m_Elapsed         = 0.0f;
    m_FiredPlantSFX   = false;
    m_FiredStepSFX    = false;
    m_JumpBufferTimer = 0.0f;
    m_LeadSide        = -m_LeadSide;

    // Apex point clears obstacle top lip without capsule embedding inside the block
    const Vec3 intoWall = cand.WallNormalXZ * -1.0f;
    if (m_Mode == TraversalMode::VaultOver) {
        const float midDist = std::clamp(cand.Depth * 0.52f + 0.08f, 0.30f, 0.82f);
        // Balance root apex right in the Kong-vault sweet spot: shoulders stay inside natural arm reach
        // of planted palms on the hurdle top while tucked legs clear cleanly above the obstacle!
        const float rootOffsetBelowTop = std::clamp(cand.LedgeHeight * 0.26f, 0.14f, 0.24f) * modelScale;
        m_ApexFeetPos = Vec3{
            cand.FrontWallPoint.x + intoWall.x * midDist,
            cand.LedgeTopPoint.y - rootOffsetBelowTop,
            cand.FrontWallPoint.z + intoWall.z * midDist
        };
        m_Duration = std::clamp(0.60f + cand.LedgeHeight * 0.14f, 0.62f, 0.80f);
        m_ExitSpeed = std::max(desiredSpeed, 3.6f);
    } else if (m_Mode == TraversalMode::LowMantle) {
        m_ApexFeetPos = Vec3{
            cand.FrontWallPoint.x - intoWall.x * 0.14f,
            cand.LedgeTopPoint.y + 0.02f,
            cand.FrontWallPoint.z - intoWall.z * 0.14f
        };
        m_Duration = std::clamp(0.52f + (cand.LedgeHeight - 0.42f) * 0.22f, 0.54f, 0.72f);
        m_ExitSpeed = std::max(desiredSpeed, 2.2f);
    } else {
        // HighClimb: stay clear of wall vertically until feet approach ledge top, then crest edge cleanly
        m_ApexFeetPos = Vec3{
            cand.FrontWallPoint.x - intoWall.x * 0.32f,
            cand.LedgeTopPoint.y - 0.08f,
            cand.FrontWallPoint.z - intoWall.z * 0.32f
        };
        m_Duration = std::clamp(0.86f + (cand.LedgeHeight - 1.05f) * 0.26f, 0.88f, 1.28f);
        m_ExitSpeed = hasInput ? std::max(desiredSpeed * 0.65f, 1.6f) : 0.4f;
    }

    (void)isGrounded;
    physics->BeginCharacterVirtualTraversal();
    m_CommittedAvoidSide = 0;
    m_HasSmoothedSteer   = false;
    m_SmoothedBraceWeight = 0.0f;

    std::cout << "[HELA TRAVERSAL] Started mode="
              << (m_Mode == TraversalMode::VaultOver ? "VaultOver"
                  : (m_Mode == TraversalMode::LowMantle ? "LowMantle" : "HighClimb"))
              << " height=" << cand.LedgeHeight << "m dur=" << m_Duration << "s" << std::endl;
    return true;
}

bool TraversalController::StepActiveTraversal(
    float dt,
    PhysicsEngine* physics,
    Vec3& outFeetPos,
    Vec3& outApproxVel,
    float& outYawRad,
    TraversalRenderState& outState) {

    outState = {};
    if (m_Mode == TraversalMode::None) return false;

    const float clampedDt = std::clamp(dt, 1e-4f, 0.05f);
    m_Elapsed += clampedDt;
    const float u = std::clamp(m_Elapsed / std::max(m_Duration, 0.1f), 0.0f, 1.0f);

    Vec3 curFeet = m_StartFeetPos;
    if (m_Mode == TraversalMode::VaultOver) {
        // Athletic Kong/Speed Vault arc:
        // 1. Vertical rises EARLY (u in [0, 0.34]) BEFORE crossing front face,
        // 2. Holds a high crown plateau across the full hurdle depth (u in [0.34, 0.66]),
        // 3. Descends cleanly onto the far floor AFTER clearing the back edge (u in [0.66, 1.0]).
        const float delayedHoriz = SmootherStep01(SmoothStep01(0.06f, 0.94f, u));
        const float horizT = 0.72f * delayedHoriz + 0.28f * SmootherStep01(u);
        curFeet.x = std::lerp(m_StartFeetPos.x, m_ActiveLedge.LandingFeetPos.x, horizT);
        curFeet.z = std::lerp(m_StartFeetPos.z, m_ActiveLedge.LandingFeetPos.z, horizT);

        if (u < 0.34f) {
            const float v = SmootherStep01(u / 0.34f);
            curFeet.y = std::lerp(m_StartFeetPos.y, m_ApexFeetPos.y, v);
        } else if (u < 0.66f) {
            const float crownPhase = (u - 0.34f) / 0.32f;
            curFeet.y = m_ApexFeetPos.y + 0.055f * m_ModelScale * std::sin(crownPhase * kPi);
        } else {
            const float v = SmootherStep01((u - 0.66f) / 0.34f);
            curFeet.y = std::lerp(m_ApexFeetPos.y, m_ActiveLedge.LandingFeetPos.y, v);
        }
    } else if (m_Mode == TraversalMode::LowMantle) {
        const float yT = SmoothStep01(0.12f, 0.74f, u);
        const float xzT = SmoothStep01(0.28f, 0.96f, u);
        curFeet.x = std::lerp(m_StartFeetPos.x, m_ActiveLedge.LandingFeetPos.x, xzT);
        curFeet.z = std::lerp(m_StartFeetPos.z, m_ActiveLedge.LandingFeetPos.z, xzT);
        curFeet.y = std::lerp(m_StartFeetPos.y, m_ActiveLedge.LandingFeetPos.y, yT);
    } else {
        // HighClimb:
        // Phase A (0..0.52): vertical pull-up slightly outside wall lip (capsule never collides inside block)
        // Phase B (0.48..0.92): crest forward onto top landing position
        const Vec3 wallStandoffXZ = m_ActiveLedge.FrontWallPoint + m_ActiveLedge.WallNormalXZ * 0.42f;
        const float upT      = SmoothStep01(0.14f, 0.66f, u);
        const float alignT   = SmoothStep01(0.00f, 0.25f, u);
        const float crestT   = SmoothStep01(0.48f, 0.92f, u);

        const float preX = std::lerp(m_StartFeetPos.x, wallStandoffXZ.x, alignT);
        const float preZ = std::lerp(m_StartFeetPos.z, wallStandoffXZ.z, alignT);
        curFeet.x = std::lerp(preX, m_ActiveLedge.LandingFeetPos.x, crestT);
        curFeet.z = std::lerp(preZ, m_ActiveLedge.LandingFeetPos.z, crestT);
        curFeet.y = std::lerp(m_StartFeetPos.y, m_ActiveLedge.LandingFeetPos.y, upT);
    }

    outApproxVel = (clampedDt > 1e-5f) ? ((curFeet - m_PrevFeetPos) / clampedDt) : Vec3{0.0f, 0.0f, 0.0f};
    m_PrevFeetPos = curFeet;
    outFeetPos = curFeet;

    const float yawBlend = SmoothStep01(0.0f, 0.22f, u);
    outYawRad = LerpAngleRad(m_StartYawRad, m_ActiveLedge.ApproachYawRad, yawBlend);

    if (physics) {
        physics->SetCharacterVirtualTraversalFeetPosition(outFeetPos, outApproxVel);
    }

    // Hand IK lock envelope: silky reach onto ledge, firmly pinned during pull/vault, gentle release at stand-up
    const float ikIn  = (m_Mode == TraversalMode::VaultOver)
        ? SmoothStep01(0.03f, 0.16f, u)
        : SmoothStep01(0.02f, 0.20f, u);
    const float ikOut = (m_Mode == TraversalMode::VaultOver)
        ? (1.0f - SmoothStep01(0.50f, 0.72f, u))
        : (1.0f - SmoothStep01(0.62f, 0.90f, u));
    const float handIK = ikIn * ikOut;
    const bool isVault = (m_Mode == TraversalMode::VaultOver);

    const float leadFoot = isVault ? 0.0f : SmoothStep01(0.45f, 0.62f, u) * (1.0f - SmoothStep01(0.86f, 0.98f, u));
    const float trailFoot = isVault ? 0.0f : SmoothStep01(0.62f, 0.80f, u) * (1.0f - SmoothStep01(0.90f, 1.0f, u));

    const float poseIn  = isVault ? SmoothStep01(0.00f, 0.12f, u) : SmoothStep01(0.00f, 0.18f, u);
    // Keep VaultOver pose weight at 1.0 through touchdown (u=1.0) so we NEVER blend back into
    // the stale pre-vault sprint pose; onLanded() inertializes seamlessly into the exit stride!
    const float poseOut = isVault ? 1.0f : (1.0f - SmoothStep01(0.78f, 1.00f, u));

    outState.Mode              = m_Mode;
    outState.Phase             = u;
    outState.BlendWeight       = poseIn * poseOut;
    outState.LedgeHeight       = m_ActiveLedge.LedgeHeight;
    outState.ApproachYawRad    = outYawRad;
    outState.LeadSide          = m_LeadSide;
    outState.ObstacleFrontPoint   = m_ActiveLedge.FrontWallPoint;
    outState.ObstacleWallNormalXZ = m_ActiveLedge.WallNormalXZ;
    outState.ObstacleTopY         = m_ActiveLedge.LedgeTopPoint.y;
    outState.ObstacleDepth        = std::max(m_ActiveLedge.Depth, 0.35f);
    outState.LeftHandWorld     = m_ActiveLedge.LeftHandTarget;
    outState.RightHandWorld    = m_ActiveLedge.RightHandTarget;
    outState.HandSurfaceNormal = m_ActiveLedge.SurfaceNormal;
    outState.LeftHandIKWeight  = handIK;
    outState.RightHandIKWeight = handIK;
    Vec3 leftFootTarget = m_ActiveLedge.LeftFootTarget;
    Vec3 rightFootTarget = m_ActiveLedge.RightFootTarget;
    if (m_Mode == TraversalMode::HighClimb) {
        const float footTransfer = SmootherStep01((u - 0.45f) / 0.28f);
        const float upperFootholdY = m_ActiveLedge.LedgeTopPoint.y - 0.06f * m_ModelScale;
        leftFootTarget.y = std::lerp(leftFootTarget.y, upperFootholdY, footTransfer);
        rightFootTarget.y = std::lerp(rightFootTarget.y, upperFootholdY, footTransfer);
    }
    outState.LeftFootWorld     = leftFootTarget;
    outState.RightFootWorld    = rightFootTarget;
    outState.LeftFootIKWeight  = m_LeadSide > 0.0f ? leadFoot : trailFoot;
    outState.RightFootIKWeight = m_LeadSide > 0.0f ? trailFoot : leadFoot;

    const float warpPhase = SmoothStep01(0.15f, 0.55f, u) * (1.0f - SmoothStep01(0.85f, 1.0f, u));
    outState.WarpEnabled = true;
    outState.WarpWeight = warpPhase * outState.BlendWeight;
    outState.WarpTargetPos = m_ActiveLedge.LandingFeetPos;
    outState.WarpTargetDir = YawToForwardXZ(m_ActiveLedge.ApproachYawRad);

    if (!m_FiredPlantSFX && u >= 0.15f) {
        m_FiredPlantSFX = true;
        outState.TriggerHandPlantSFX = true;
    }
    if (!m_FiredStepSFX && u >= 0.78f) {
        m_FiredStepSFX = true;
        outState.TriggerStepOutSFX = true;
    }

    m_RenderState = outState;

    if (u >= 1.0f) {
        const Vec3 exitFwd = YawToForwardXZ(outYawRad);
        const Vec3 exitVel = exitFwd * m_ExitSpeed;
        if (physics) {
            physics->EndCharacterVirtualTraversal(m_ActiveLedge.LandingFeetPos, exitVel);
        }
        outFeetPos = m_ActiveLedge.LandingFeetPos;
        outApproxVel = exitVel;
        m_Mode = TraversalMode::None;
        m_Cooldown = 0.25f;
        m_RenderState = {};
        outState = {};
        outState.TriggerStepOutSFX = !m_FiredStepSFX;
        return false; // Completed cleanly!
    }

    return true;
}

} // namespace Hela
