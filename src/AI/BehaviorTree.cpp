#include "BehaviorTree.h"
#include <algorithm>
#include <cmath>

namespace Hela {

void AIPerception::Update(float dt, const Vec3& eyePos, const Vec3& forwardDir,
                          const Vec3& targetPos, float targetNoise, float targetVisibility,
                          const std::function<bool(const Vec3&, const Vec3&)>& losBlocked) {
    Vec3 toTarget = targetPos - eyePos;
    float dist = toTarget.Length();
    bool seen = false;

    // 1. Vision Cone & Line-of-Sight Occlusion Check
    if (dist <= ViewDistance && dist > 0.001f) {
        float cosHalfAngle = std::cos(ToRadians(ViewAngleDeg * 0.5f));
        float forwardDot = Vec3::Dot(forwardDir.Normalized(), toTarget.Normalized());

        if (forwardDot >= cosHalfAngle) {
            bool blocked = losBlocked ? losBlocked(eyePos, targetPos) : false;
            if (!blocked) {
                seen = true;
            }
        }
    }

    // 2. Hearing Radius & Acoustic Propagation Check
    bool heard = false;
    if (targetNoise > 0.05f) {
        float effectiveHearingDist = HearingRadius * std::min(targetNoise, 2.0f);
        if (dist <= effectiveHearingDist) {
            heard = true;
        }
    }

    // 3. Dynamic Awareness Escalation & Cooling Decay
    if (seen || heard) {
        float proximityFactor = 1.0f - std::clamp(dist / ViewDistance, 0.0f, 1.0f);
        float multiplier = seen ? std::max(targetVisibility, 0.35f) : 0.50f;
        float gain = GainRate * (0.6f + proximityFactor * 0.8f) * multiplier;

        Awareness = std::clamp(Awareness + gain * dt, 0.0f, 1.0f);
        LastKnownTargetPos = targetPos;
        HasTarget = true;
        TimeSinceLastSeen = 0.0f;
    } else {
        Awareness = std::clamp(Awareness - DecayRate * dt, 0.0f, 1.0f);
        TimeSinceLastSeen += dt;

        // Forget target location if completely unaware for over 7 seconds
        if (Awareness <= 0.01f && TimeSinceLastSeen > 7.0f) {
            HasTarget = false;
        }
    }
}

} // namespace Hela
