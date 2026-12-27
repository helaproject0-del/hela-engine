#include "Character.h"
#include "../Audio/AudioEngine.h"
#include "ParticleSystem.h"
#include "../Animation/MotionMatching.h"
#include "../Physics/PhysicsEngine.h"
#include <vector>
#include <cmath>
#include <algorithm>
#include <cctype>
#include <iostream>
#include <sstream>
#include <filesystem>

namespace Hela {

bool CharacterModel::SetPlayerModel(const std::string& filepath) {
    if (filepath.empty()) return false;

    std::filesystem::path modelPath(filepath);
    std::string extension = modelPath.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (extension != ".fbx" && extension != ".obj" && extension != ".gltf" && extension != ".glb" && extension != ".emm" && extension != ".vrm") {
        std::cerr << "[HELA ERROR] Player model format must be EMM, VRM, FBX, OBJ, glTF, or GLB: " << filepath << std::endl;
        return false;
    }

    if (m_CustomPlayerModel && m_CustomPlayerModel->IsLoaded() && m_CustomPlayerModelPath == filepath) {
        m_Profile.ModelPath = filepath;
        m_Profile.MeshMode = "CustomPlayerModel";
        m_MeshMode = CharacterMeshMode::CustomPlayerModel;
        return true;
    }

    std::shared_ptr<Model> loaded = ModelManager::LoadStandaloneModel(filepath);
    if (!loaded || !loaded->IsLoaded()) return false;

    m_CustomPlayerModel = std::move(loaded);
    m_CustomPlayerModelPath = filepath;
    m_Profile.ModelPath = filepath;
    m_Profile.MeshMode = "CustomPlayerModel";
    m_EMMFallbackActive = false;
    m_CustomAnimationIndex = 0;
    m_CustomIdleAnimationIndex = std::numeric_limits<size_t>::max();
    m_CustomSprintAnimationIndex = std::numeric_limits<size_t>::max();
    m_CustomJumpAnimationIndex = std::numeric_limits<size_t>::max();
    m_CustomCastAnimationIndex = std::numeric_limits<size_t>::max();
    m_CustomReloadAnimationIndex = std::numeric_limits<size_t>::max();
    m_CustomRunToStopAnimationIndex = std::numeric_limits<size_t>::max();
    m_CustomHardLandAnimationIndex = std::numeric_limits<size_t>::max();
    m_CustomWalkBwdAnimationIndex = std::numeric_limits<size_t>::max();
    m_CustomActiveAnimationIndex = std::numeric_limits<size_t>::max();
    m_CustomAnimationTime = 0.0;
    m_CustomLastAnimationSample = -1.0;
    m_Inertializer.Reset();
    m_FootIKSolver.Reset();
    m_LocomotionBlendSpace.Clear();
    m_MeshMode = CharacterMeshMode::CustomPlayerModel;
    if (extension == ".fbx") {
        auto appendClipSource = [&](const char* relPath) {
            if (std::filesystem::exists(relPath)) {
                m_CustomPlayerModel->AddFBXAnimationSource(relPath);
            } else {
                const std::string parentRel = std::string("../") + relPath;
                if (std::filesystem::exists(parentRel)) {
                    m_CustomPlayerModel->AddFBXAnimationSource(parentRel);
                }
            }
        };
        if (m_CustomPlayerModel->GetAnimationCount() <= 2) {
            appendClipSource("assets/animations/quaternius/UAL1_Standard.fbx");
            appendClipSource("assets/animations/quaternius/UAL2_Standard.fbx");
        }
        static const char* kSupplementMocapClips[] = {
            "assets/animations/mocap_ue5/Reloading.fbx",
            "assets/animations/mocap_ue5/run to stop.fbx",
            "assets/animations/mocap_ue5/jumping up.fbx",
            "assets/animations/mocap_ue5/jump.fbx",
            "assets/animations/mocap_ue5/falling idle.fbx",
            "assets/animations/mocap_ue5/hard landing.fbx",
            "assets/animations/mocap_ue5/falling to roll.fbx",
            "assets/animations/mocap_ue5/left turn 90.fbx",
            "assets/animations/mocap_ue5/right turn 90.fbx",
            "assets/animations/mocap_ue5/left strafe walking.fbx",
            "assets/animations/mocap_ue5/right strafe walking.fbx",
            "assets/animations/motorica/walking/loops/Walk_Bwd_Loop.fbx"
        };
        for (const char* clipRel : kSupplementMocapClips) {
            appendClipSource(clipRel);
        }
    }
    ConfigurePlayerAnimationSet();
    if (m_CustomIdleAnimationIndex < m_CustomPlayerModel->GetAnimationCount() &&
        m_CustomPlayerModel->SampleAnimationPose(m_CustomIdleAnimationIndex, 0.0, true, m_CurrentBlendedPose)) {
        m_CustomPlayerModel->ApplyAnimationPose(m_CurrentBlendedPose);
        m_PrevClipPose = m_CurrentBlendedPose;
        m_TargetClipPose = m_CurrentBlendedPose;
    }
    return true;
}

void CharacterModel::ConfigurePlayerAnimationSet() {
    if (!m_CustomPlayerModel) return;
    const size_t invalid = std::numeric_limits<size_t>::max();
    const size_t animationCount = m_CustomPlayerModel->GetAnimationCount();
    size_t walkIndex = invalid;

    m_CustomIdleAnimationIndex = invalid;
    m_CustomWalkAnimationIndex = invalid;
    m_CustomSprintAnimationIndex = invalid;
    m_CustomJogAnimationIndex = invalid;
    m_CustomJumpStartAnimationIndex = invalid;
    m_CustomJumpLoopAnimationIndex = invalid;
    m_CustomJumpLandAnimationIndex = invalid;
    m_CustomRollAnimationIndex = invalid;
    m_CustomAttackAAnimationIndex = invalid;
    m_CustomAttackBAnimationIndex = invalid;
    m_CustomAttackCAnimationIndex = invalid;
    m_CustomBlockAnimationIndex = invalid;
    m_CustomDanceAnimationIndex = invalid;
    m_CustomCastAnimationIndex = invalid;
    m_CustomTurnLeftAnimationIndex = invalid;
    m_CustomTurnRightAnimationIndex = invalid;
    m_CustomStrafeLeftAnimationIndex = invalid;
    m_CustomStrafeRightAnimationIndex = invalid;
    m_CustomReloadAnimationIndex = invalid;
    m_CustomRunToStopAnimationIndex = invalid;
    m_CustomHardLandAnimationIndex = invalid;
    m_CustomWalkBwdAnimationIndex = invalid;
    m_BoneMap.Resolve(*m_CustomPlayerModel);
    m_LocomotionBlendSpace.Clear();

    m_NodeUpperArmR = m_CustomPlayerModel->FindNodeIndex("upperarm_r");
    if (m_NodeUpperArmR < 0) m_NodeUpperArmR = m_CustomPlayerModel->FindNodeIndex("Shoulder R 1");
    if (m_NodeUpperArmR < 0) m_NodeUpperArmR = m_CustomPlayerModel->FindNodeIndex("mixamorig:RightArm");
    if (m_NodeUpperArmR < 0) m_NodeUpperArmR = m_CustomPlayerModel->FindNodeIndex("RightArm");

    m_NodeLowerArmR = m_CustomPlayerModel->FindNodeIndex("lowerarm_r");
    if (m_NodeLowerArmR < 0) m_NodeLowerArmR = m_CustomPlayerModel->FindNodeIndex("Hand R 0");
    if (m_NodeLowerArmR < 0) m_NodeLowerArmR = m_CustomPlayerModel->FindNodeIndex("mixamorig:RightForeArm");
    if (m_NodeLowerArmR < 0) m_NodeLowerArmR = m_CustomPlayerModel->FindNodeIndex("RightForeArm");

    m_NodeHandR     = m_CustomPlayerModel->FindNodeIndex("hand_r");
    if (m_NodeHandR < 0) m_NodeHandR = m_CustomPlayerModel->FindNodeIndex("Hand R 1");
    if (m_NodeHandR < 0) m_NodeHandR = m_CustomPlayerModel->FindNodeIndex("mixamorig:RightHand");
    if (m_NodeHandR < 0) m_NodeHandR = m_CustomPlayerModel->FindNodeIndex("RightHand");

    m_NodeUpperArmL = m_CustomPlayerModel->FindNodeIndex("upperarm_l");
    if (m_NodeUpperArmL < 0) m_NodeUpperArmL = m_CustomPlayerModel->FindNodeIndex("Shoulder L 1");
    if (m_NodeUpperArmL < 0) m_NodeUpperArmL = m_CustomPlayerModel->FindNodeIndex("mixamorig:LeftArm");
    if (m_NodeUpperArmL < 0) m_NodeUpperArmL = m_CustomPlayerModel->FindNodeIndex("LeftArm");

    m_NodeLowerArmL = m_CustomPlayerModel->FindNodeIndex("lowerarm_l");
    if (m_NodeLowerArmL < 0) m_NodeLowerArmL = m_CustomPlayerModel->FindNodeIndex("Hand L 0");
    if (m_NodeLowerArmL < 0) m_NodeLowerArmL = m_CustomPlayerModel->FindNodeIndex("mixamorig:LeftForeArm");
    if (m_NodeLowerArmL < 0) m_NodeLowerArmL = m_CustomPlayerModel->FindNodeIndex("LeftForeArm");

    m_NodeHandL     = m_CustomPlayerModel->FindNodeIndex("hand_l");
    if (m_NodeHandL < 0) m_NodeHandL = m_CustomPlayerModel->FindNodeIndex("Hand L 1");
    if (m_NodeHandL < 0) m_NodeHandL = m_CustomPlayerModel->FindNodeIndex("mixamorig:LeftHand");
    if (m_NodeHandL < 0) m_NodeHandL = m_CustomPlayerModel->FindNodeIndex("LeftHand");

    m_NodeClavicleR = m_CustomPlayerModel->FindNodeIndex("clavicle_r");
    if (m_NodeClavicleR < 0) m_NodeClavicleR = m_CustomPlayerModel->FindNodeIndex("Shoulder R 0");
    if (m_NodeClavicleR < 0) m_NodeClavicleR = m_CustomPlayerModel->FindNodeIndex("mixamorig:RightShoulder");
    if (m_NodeClavicleR < 0) m_NodeClavicleR = m_CustomPlayerModel->FindNodeIndex("RightShoulder");

    m_NodeClavicleL = m_CustomPlayerModel->FindNodeIndex("clavicle_l");
    if (m_NodeClavicleL < 0) m_NodeClavicleL = m_CustomPlayerModel->FindNodeIndex("Shoulder L 0");
    if (m_NodeClavicleL < 0) m_NodeClavicleL = m_CustomPlayerModel->FindNodeIndex("mixamorig:LeftShoulder");
    if (m_NodeClavicleL < 0) m_NodeClavicleL = m_CustomPlayerModel->FindNodeIndex("LeftShoulder");

    for (size_t i = 0; i < animationCount; ++i) {
        std::string name = m_CustomPlayerModel->GetAnimationName(i);
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });

        // 1. Idle (Natural standing breathing loop)
        if (m_CustomIdleAnimationIndex == invalid && name.find("idle_loop") != std::string::npos &&
            name.find("talking") == std::string::npos && name.find("crouch") == std::string::npos &&
            name.find("shield") == std::string::npos && name.find("zombie") == std::string::npos &&
            name.find("torch") == std::string::npos) {
            m_CustomIdleAnimationIndex = i;
        }

        // 2. Walk Loop
        if (m_CustomJogAnimationIndex == invalid && name.find("jog_fwd_loop") != std::string::npos) {
            m_CustomJogAnimationIndex = i;
        }
        if (walkIndex == invalid && name.find("walk_loop") != std::string::npos &&
            name.find("formal") == std::string::npos && name.find("carry") == std::string::npos &&
            name.find("zombie") == std::string::npos) {
            walkIndex = i;
        }

        // 3. Sprint Loop (matches "run_loop" and Motorica's "run_fwd_loop")
        if (m_CustomSprintAnimationIndex == invalid &&
            (name.find("sprint") != std::string::npos || name.find("run") != std::string::npos) &&
            name.find("loop") != std::string::npos &&
            name.find("turn") == std::string::npos &&
            name.find("strafe") == std::string::npos &&
            name.find("breakout") == std::string::npos &&
            name.find("circle") == std::string::npos &&
            name.find("bwd") == std::string::npos &&
            name.find("back") == std::string::npos) {
            m_CustomSprintAnimationIndex = i;
        }

        // 4. Jump 3-Phase Suite (Takeoff -> In-Air Apex -> Land)
        if (m_CustomJumpStartAnimationIndex == invalid &&
            (name.find("jump_start") != std::string::npos || name.find("jumping up") != std::string::npos) &&
            name.find("ninja") == std::string::npos) {
            m_CustomJumpStartAnimationIndex = i;
        }
        if (m_CustomJumpLoopAnimationIndex == invalid &&
            (name.find("jump_loop") != std::string::npos || name.find("falling idle") != std::string::npos) &&
            name.find("ninja") == std::string::npos) {
            m_CustomJumpLoopAnimationIndex = i;
        }
        if (m_CustomJumpLandAnimationIndex == invalid && name.find("jump_land") != std::string::npos && name.find("ninja") == std::string::npos) {
            m_CustomJumpLandAnimationIndex = i;
        }

        // 5. Combat Roll / Dodge
        if (m_CustomRollAnimationIndex == invalid && name.find("roll") != std::string::npos) {
            m_CustomRollAnimationIndex = i;
        }

        // 6. 3-Hit Combat Attack Combo
        if (m_CustomAttackAAnimationIndex == invalid && (name.find("sword_regular_a") != std::string::npos || name.find("sword_attack") != std::string::npos || name.find("punch_jab") != std::string::npos)) {
            m_CustomAttackAAnimationIndex = i;
        }
        if (m_CustomAttackBAnimationIndex == invalid && (name.find("sword_regular_b") != std::string::npos || name.find("punch_cross") != std::string::npos)) {
            m_CustomAttackBAnimationIndex = i;
        }
        if (m_CustomAttackCAnimationIndex == invalid && (name.find("sword_regular_c") != std::string::npos || name.find("sword_heavy_combo") != std::string::npos)) {
            m_CustomAttackCAnimationIndex = i;
        }

        // 7. Shield / Guard Block
        if (m_CustomBlockAnimationIndex == invalid && (name.find("sword_block") != std::string::npos || name.find("idle_shield_loop") != std::string::npos)) {
            m_CustomBlockAnimationIndex = i;
        }

        // 8. Spell Cast Shoot
        if (m_CustomCastAnimationIndex == invalid && (name.find("spell_simple_shoot") != std::string::npos || name.find("spell_simple_idle_loop") != std::string::npos)) {
            m_CustomCastAnimationIndex = i;
        }

        // 9. Dance Emote
        if (m_CustomDanceAnimationIndex == invalid && name.find("dance_loop") != std::string::npos) {
            m_CustomDanceAnimationIndex = i;
        }

        // 10. Directional locomotion: turn-in-place and strafe clips
        const bool isTurnClip = name.find("turninplace") != std::string::npos ||
                                name.find("turn_in_place") != std::string::npos ||
                                name.find("turn_left") != std::string::npos ||
                                name.find("turn_right") != std::string::npos ||
                                name.find("left turn") != std::string::npos ||
                                name.find("right turn") != std::string::npos;
        if (isTurnClip) {
            const bool leftTurn = name.find("left") != std::string::npos || name.find("_l") != std::string::npos;
            const bool rightTurn = name.find("right") != std::string::npos || name.find("_r") != std::string::npos;
            if (m_CustomTurnLeftAnimationIndex == invalid && leftTurn) m_CustomTurnLeftAnimationIndex = i;
            if (m_CustomTurnRightAnimationIndex == invalid && rightTurn) m_CustomTurnRightAnimationIndex = i;
        }
        if (name.find("strafe") != std::string::npos) {
            const bool leftStrafe = name.find("left") != std::string::npos || name.find("_l") != std::string::npos;
            const bool rightStrafe = name.find("right") != std::string::npos || name.find("_r") != std::string::npos;
            if (m_CustomStrafeLeftAnimationIndex == invalid && leftStrafe) m_CustomStrafeLeftAnimationIndex = i;
            if (m_CustomStrafeRightAnimationIndex == invalid && rightStrafe) m_CustomStrafeRightAnimationIndex = i;
        }
        if (m_CustomReloadAnimationIndex == invalid && name.find("reload") != std::string::npos) {
            m_CustomReloadAnimationIndex = i;
        }
        if (m_CustomRunToStopAnimationIndex == invalid &&
            (name.find("run to stop") != std::string::npos || name.find("run_to_stop") != std::string::npos)) {
            m_CustomRunToStopAnimationIndex = i;
        }
        if (m_CustomHardLandAnimationIndex == invalid &&
            (name.find("hard landing") != std::string::npos || name.find("hard_land") != std::string::npos)) {
            m_CustomHardLandAnimationIndex = i;
        }
        if (m_CustomWalkBwdAnimationIndex == invalid &&
            (name.find("walk_bwd") != std::string::npos || name.find("backward") != std::string::npos)) {
            m_CustomWalkBwdAnimationIndex = i;
        }
    }

    if (walkIndex == invalid) {
        for (size_t i = 0; i < animationCount; ++i) {
            std::string name = m_CustomPlayerModel->GetAnimationName(i);
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            const bool isJogLoop = name.find("jog") != std::string::npos && name.find("loop") != std::string::npos;
            if (name.find("jog_fwd_loop") != std::string::npos || isJogLoop || name.find("walk") != std::string::npos) {
                walkIndex = i;
                break;
            }
        }
    }

    auto clipName = [&](size_t index) {
        std::string name = m_CustomPlayerModel->GetAnimationName(index);
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return name;
    };
    const auto isDirectionalVariant = [](const std::string& name) {
        return name.find("bwd") != std::string::npos || name.find("back") != std::string::npos ||
               name.find("turn") != std::string::npos || name.find("strafe") != std::string::npos ||
               name.find("left") != std::string::npos || name.find("right") != std::string::npos ||
               name.find("circle") != std::string::npos || name.find("idle") != std::string::npos ||
               name.find("crouch") != std::string::npos;
    };

    // Forward-walk preference: a plain "walk" substring search can lock onto
    // walk_bwd_loop or a turn/strafe cycle, which made W play the wrong clip.
    if (walkIndex == invalid || isDirectionalVariant(clipName(walkIndex))) {
        walkIndex = invalid;
        int bestScore = -1;
        for (size_t i = 0; i < animationCount; ++i) {
            const std::string name = clipName(i);
            if (isDirectionalVariant(name)) continue;
            int score = -1;
            if (name.find("walk") != std::string::npos &&
                (name.find("fwd") != std::string::npos || name.find("forward") != std::string::npos)) {
                score = 100;
            } else if (name.find("walk_loop") != std::string::npos) {
                score = 90;
            } else if (name.find("walk") != std::string::npos && name.find("run") == std::string::npos) {
                score = 80;
            } else if (name.find("stride") != std::string::npos) {
                score = 70;
            } else if (name.find("jog") != std::string::npos && name.find("loop") != std::string::npos) {
                score = 50;
            } else if (name.find("run") != std::string::npos && name.find("loop") != std::string::npos) {
                score = 20;
            }
            if (score > bestScore) {
                bestScore = score;
                walkIndex = i;
            }
        }
    }

    // Airborne clips: without these the jump states silently reused the walk cycle,
    // so jumping looked like walking in mid-air.
    if (m_CustomJumpLoopAnimationIndex == invalid) {
        for (size_t i = 0; i < animationCount; ++i) {
            const std::string name = clipName(i);
            const bool airborne = name.find("jump") != std::string::npos ||
                                  name.find("air") != std::string::npos ||
                                  name.find("fall") != std::string::npos ||
                                  name.find("flip") != std::string::npos;
            if (!airborne) continue;
            if (name.find("start") != std::string::npos || name.find("land") != std::string::npos) continue;
            if (name.find("ninja") != std::string::npos) continue;
            m_CustomJumpLoopAnimationIndex = i;
            break;
        }
    }

    std::vector<std::string> missingClips;
    auto resolveClip = [&](size_t& slot, size_t fallbackIndex, const char* stateName) {
        if (slot == invalid) {
            slot = fallbackIndex;
            missingClips.push_back(stateName);
        }
    };

    if (walkIndex == invalid && animationCount > 0) walkIndex = 0;
    resolveClip(m_CustomIdleAnimationIndex, walkIndex, "Idle");
    resolveClip(m_CustomSprintAnimationIndex, walkIndex, "Sprint");
    resolveClip(m_CustomJumpLoopAnimationIndex, m_CustomIdleAnimationIndex, "JumpLoop");
    m_CustomJumpAnimationIndex = m_CustomJumpLoopAnimationIndex;
    resolveClip(m_CustomJumpStartAnimationIndex, m_CustomJumpLoopAnimationIndex, "JumpStart");
    resolveClip(m_CustomJumpLandAnimationIndex, m_CustomIdleAnimationIndex, "JumpLand");
    resolveClip(m_CustomRollAnimationIndex, m_CustomJumpStartAnimationIndex, "Roll");
    // Attack/Cast fall back to Idle rather than Walk so a missing combat clip can
    // never make the character look like it is walking while swinging.
    resolveClip(m_CustomAttackAAnimationIndex, m_CustomIdleAnimationIndex, "AttackA");
    resolveClip(m_CustomAttackBAnimationIndex, m_CustomAttackAAnimationIndex, "AttackB");
    resolveClip(m_CustomAttackCAnimationIndex, m_CustomAttackAAnimationIndex, "AttackC");
    resolveClip(m_CustomBlockAnimationIndex, m_CustomIdleAnimationIndex, "Block");
    resolveClip(m_CustomCastAnimationIndex, m_CustomAttackAAnimationIndex, "Cast");
    resolveClip(m_CustomDanceAnimationIndex, m_CustomIdleAnimationIndex, "Dance");
    m_CustomWalkAnimationIndex = walkIndex;
    m_CustomAnimationIndex = walkIndex;
    m_CustomAutoLocomotion = true;
    m_CustomActiveAnimationIndex = invalid;
    m_CustomAnimationTime = 0.0;
    m_CustomLastAnimationSample = -1.0;

    if (m_CustomIdleAnimationIndex != invalid) m_LocomotionBlendSpace.AddIndexedSample(0.0f, 0.0f, m_CustomIdleAnimationIndex, 0.0f);
    if (m_CustomWalkAnimationIndex != invalid) m_LocomotionBlendSpace.AddIndexedSample(1.6f, 0.0f, m_CustomWalkAnimationIndex, 1.6f);
    if (m_CustomStrafeLeftAnimationIndex != invalid) {
        m_LocomotionBlendSpace.AddIndexedSample(1.6f, -90.0f, m_CustomStrafeLeftAnimationIndex, 1.6f);
    } else if (m_CustomWalkAnimationIndex != invalid) {
        m_LocomotionBlendSpace.AddIndexedSample(1.6f, -90.0f, m_CustomWalkAnimationIndex, 1.6f);
    }
    if (m_CustomStrafeRightAnimationIndex != invalid) {
        m_LocomotionBlendSpace.AddIndexedSample(1.6f, 90.0f, m_CustomStrafeRightAnimationIndex, 1.6f);
    } else if (m_CustomWalkAnimationIndex != invalid) {
        m_LocomotionBlendSpace.AddIndexedSample(1.6f, 90.0f, m_CustomWalkAnimationIndex, 1.6f);
    }
    if (m_CustomWalkBwdAnimationIndex != invalid) {
        m_LocomotionBlendSpace.AddIndexedSample(1.6f, 180.0f, m_CustomWalkBwdAnimationIndex, 1.6f);
    } else if (m_CustomWalkAnimationIndex != invalid) {
        m_LocomotionBlendSpace.AddIndexedSample(1.6f, 180.0f, m_CustomWalkAnimationIndex, 1.6f);
    }
    if (m_CustomJogAnimationIndex != invalid) m_LocomotionBlendSpace.AddIndexedSample(3.8f, 0.0f, m_CustomJogAnimationIndex, 3.8f);
    if (m_CustomSprintAnimationIndex != invalid) m_LocomotionBlendSpace.AddIndexedSample(6.0f, 0.0f, m_CustomSprintAnimationIndex, 6.0f);

    if (animationCount > 0) {
        std::cout << "[HELA ANIM] Player clips (" << animationCount << "):";
        for (size_t i = 0; i < animationCount; ++i) {
            std::cout << " [" << i << "] " << m_CustomPlayerModel->GetAnimationName(i);
        }
        std::cout << std::endl;
    }

    if (animationCount == 0) {
        // .emm and .vrm characters ship without embedded clips: the Motorica motion-matching
        // database drives their skinning palette every frame, so this is expected.
        if (m_CustomPlayerModel && m_CustomPlayerModel->SupportsMotoricaRetarget()) {
            std::cout << "[HELA ANIM] Player model '" << m_CustomPlayerModelPath
                      << "' uses Motorica motion matching (no embedded clips required)." << std::endl;
        } else {
            std::cerr << "[HELA ANIM ERROR] Player model '" << m_CustomPlayerModelPath
                      << "' exposes no animation clips; it will be drawn as a static mesh." << std::endl;
        }
    } else if (!missingClips.empty()) {
        std::cout << "[HELA ANIM] No matching clip for: ";
        for (size_t i = 0; i < missingClips.size(); ++i) {
            std::cout << (i == 0 ? "" : ", ") << missingClips[i];
        }
        std::cout << " - using the closest fallback. Model: " << m_CustomPlayerModelPath << std::endl;
    }
}

void CharacterModel::SetPlayerAnimationIndex(size_t index) noexcept {
    if (m_CustomPlayerModel && index < m_CustomPlayerModel->GetAnimationCount()) {
        if (m_CustomPlayerModel->HasSkeletalAnimation()) {
            m_CustomPlayerModel->SnapshotPose();
            m_AnimTransitionTimer = 0.0f;
        }
        m_CustomAnimationIndex = index;
        m_CustomActiveAnimationIndex = std::numeric_limits<size_t>::max();
        m_CustomAnimationTime = 0.0;
        m_CustomLastAnimationSample = -1.0;
    }
}

void CharacterModel::SetPlayerModelScale(float scale) noexcept {
    m_CustomModelScale = std::clamp(scale, 0.1f, 5.0f);
}

struct CharVertex {
    Vec3 Position;
    Vec3 Normal;
    Vec3 Color;
    Vec2 TexCoord;
    Vec3 Tangent;
};

// =============================================================================
// MoCap Bone Pose Implementation
// =============================================================================
MoCapPose MoCapPose::Identity() noexcept {
    MoCapPose p;
    p.RootOffset    = {0.0f, 0.0f, 0.0f};
    p.RootRot       = Quat::Identity();
    p.SpineRot      = Quat::Identity();
    p.ChestRot      = Quat::Identity();
    p.HeadRot       = Quat::Identity();
    p.LeftClavicle  = Quat::Identity();
    p.LeftArm       = Quat::Identity();
    p.LeftForearm   = Quat::Identity();
    p.LeftHand      = Quat::Identity();
    p.RightClavicle = Quat::Identity();
    p.RightArm      = Quat::Identity();
    p.RightForearm  = Quat::Identity();
    p.RightHand     = Quat::Identity();
    p.LeftHip       = Quat::Identity();
    p.LeftKnee      = Quat::Identity();
    p.LeftAnkle     = Quat::Identity();
    p.RightHip      = Quat::Identity();
    p.RightKnee     = Quat::Identity();
    p.RightAnkle    = Quat::Identity();
    return p;
}

MoCapPose MoCapPose::Slerp(const MoCapPose& a, const MoCapPose& b, float t) noexcept {
    MoCapPose r;
    r.RootOffset    = a.RootOffset + (b.RootOffset - a.RootOffset) * t;
    r.RootRot       = Quat::Slerp(a.RootRot, b.RootRot, t);
    r.SpineRot      = Quat::Slerp(a.SpineRot, b.SpineRot, t);
    r.ChestRot      = Quat::Slerp(a.ChestRot, b.ChestRot, t);
    r.HeadRot       = Quat::Slerp(a.HeadRot, b.HeadRot, t);
    r.LeftClavicle  = Quat::Slerp(a.LeftClavicle, b.LeftClavicle, t);
    r.LeftArm       = Quat::Slerp(a.LeftArm, b.LeftArm, t);
    r.LeftForearm   = Quat::Slerp(a.LeftForearm, b.LeftForearm, t);
    r.LeftHand      = Quat::Slerp(a.LeftHand, b.LeftHand, t);
    r.RightClavicle = Quat::Slerp(a.RightClavicle, b.RightClavicle, t);
    r.RightArm      = Quat::Slerp(a.RightArm, b.RightArm, t);
    r.RightForearm  = Quat::Slerp(a.RightForearm, b.RightForearm, t);
    r.RightHand     = Quat::Slerp(a.RightHand, b.RightHand, t);
    r.LeftHip       = Quat::Slerp(a.LeftHip, b.LeftHip, t);
    r.LeftKnee      = Quat::Slerp(a.LeftKnee, b.LeftKnee, t);
    r.LeftAnkle     = Quat::Slerp(a.LeftAnkle, b.LeftAnkle, t);
    r.RightHip      = Quat::Slerp(a.RightHip, b.RightHip, t);
    r.RightKnee     = Quat::Slerp(a.RightKnee, b.RightKnee, t);
    r.RightAnkle    = Quat::Slerp(a.RightAnkle, b.RightAnkle, t);
    return r;
}

CharacterModel::~CharacterModel() {
    if (m_CylinderVAO) { glDeleteVertexArrays(1, &m_CylinderVAO); glDeleteBuffers(1, &m_CylinderVBO); }
    if (m_SphereVAO)   { glDeleteVertexArrays(1, &m_SphereVAO);   glDeleteBuffers(1, &m_SphereVBO); }
    if (m_BoxVAO)      { glDeleteVertexArrays(1, &m_BoxVAO);      glDeleteBuffers(1, &m_BoxVBO); }
}

const char* CharacterModel::GetStateName() const noexcept {
    switch (m_CurrentState) {
        case HeroAnimState::Idle:        return "Idle (Natural Breathing)";
        case HeroAnimState::Walk:        return "Walk (8-Phase Human Gait)";
        case HeroAnimState::Sprint:      return "Sprint (Athletic Drive)";
        case HeroAnimState::RunToStop:   return "Run-to-Stop (Planted Deceleration)";
        case HeroAnimState::Pivot:       return "Pivot (180 Direction Plant)";
        case HeroAnimState::JumpStart:   return "Jump Takeoff (Coiled Launch)";
        case HeroAnimState::JumpLoop:    return "Jump Airborne (Apex Float)";
        case HeroAnimState::JumpLand:    return "Jump Landing (Cushioned Recovery)";
        case HeroAnimState::HardLand:    return "Hard Landing (High-Impact Absorb)";
        case HeroAnimState::Roll:        return "Combat Roll (Acrobatic Evade)";
        case HeroAnimState::AttackA:     return "Melee Attack A (Sword Slash 1)";
        case HeroAnimState::AttackB:     return "Melee Attack B (Sword Slash 2)";
        case HeroAnimState::AttackC:     return "Melee Attack C (Heavy Finisher)";
        case HeroAnimState::Block:       return "Block & Guard (Shield Stance)";
        case HeroAnimState::Dance:       return "Dance (Emote Loop)";
        case HeroAnimState::Cast:        return "Spellcast (Arcane Conduit)";
        case HeroAnimState::Reload:      return "Reload (Masked Upper-Body)";
        case HeroAnimState::HitReaction: return "Hit Reaction (Spring Recovery)";
    }
    return "Unknown";
}

void CharacterModel::TriggerJump() noexcept {
    m_JumpTakeoffTimer = 0.22f;
    m_LandAnimTimer = 0.0f;
    m_HardLandTimer = 0.0f;
    m_IsDancing = false;
    m_AnimTransitionDuration = 0.12f;
}

void CharacterModel::TriggerReload() noexcept {
    if (m_ReloadTimer > 0.05f) return;
    double dur = 1.65;
    if (m_CustomPlayerModel && m_CustomReloadAnimationIndex < m_CustomPlayerModel->GetAnimationCount()) {
        const double clipDur = m_CustomPlayerModel->GetAnimationDuration(m_CustomReloadAnimationIndex);
        if (clipDur > 0.25 && clipDur < 4.5) dur = clipDur;
    }
    m_ReloadDuration = static_cast<float>(dur);
    m_ReloadTimer = m_ReloadDuration;
}

void CharacterModel::TriggerHitReaction(const Vec3& hitDirWorld, float impulseStrength) noexcept {
    const float str = std::clamp(impulseStrength, 0.1f, 2.0f);
    m_HitReactionTimer = 0.35f;
    const float yawRad = ToRadians(m_CharacterYaw);
    const Vec3 charFwd{std::sin(yawRad), 0.0f, std::cos(yawRad)};
    const Vec3 charRight{std::cos(yawRad), 0.0f, -std::sin(yawRad)};
    const Vec3 dir = (hitDirWorld.LengthSquared() > 1e-4f) ? hitDirWorld.Normalized() : -charFwd;
    m_HitReactionPitch = std::clamp(-Vec3::Dot(dir, charFwd) * 0.28f * str, -0.35f, 0.35f);
    m_HitReactionRoll  = std::clamp(Vec3::Dot(dir, charRight) * 0.24f * str, -0.30f, 0.30f);
}

Mat4 CharacterModel::ComputeCustomModelWorldTransform(const Vec3& worldPos) const noexcept {
    if (!m_CustomPlayerModel || !m_CustomPlayerModel->IsLoaded()) {
        return Mat4::Translation(worldPos) * Mat4::RotateY(ToRadians(m_CharacterYaw));
    }
    if (m_CustomPlayerModel->IsEMMModel()) {
        const float emmYawRad = m_HasActiveMotoricaYaw ? m_MotoricaYawRad : ToRadians(m_CharacterYaw + 180.0f);
        return Mat4::Translation(worldPos) *
               Mat4::RotateY(emmYawRad) *
               Mat4::Scale({m_CustomModelScale, m_CustomModelScale, m_CustomModelScale});
    }
    const AABB& bounds = m_CustomPlayerModel->GetBounds();
    const float height = std::max(0.01f, bounds.max.y - bounds.min.y);
    const float fitScale = (1.80f / height) * m_CustomModelScale;
    if (m_CustomPlayerModel->IsVRMModel()) {
        const float vrmYawRad = m_HasActiveMotoricaYaw
            ? (m_MotoricaYawRad + (m_CustomPlayerModel->FacesPositiveZ() ? PI : 0.0f))
            : ToRadians(m_CustomPlayerModel->FacesPositiveZ() ? m_CharacterYaw : (m_CharacterYaw + 180.0f));
        return Mat4::Translation(worldPos) *
               Mat4::RotateY(vrmYawRad) *
               Mat4::Scale({fitScale, fitScale, fitScale}) *
               Mat4::Translation({0.0f, -bounds.min.y, 0.0f});
    }
    // Skeletal models anchor bone roots cleanly around XZ=(0,0) in character space;
    // only offset XZ bounds center for rigid static meshes so asymmetric limbs/gear never shift the pivot.
    const Vec3 modelOrigin = m_CustomPlayerModel->HasSkeletalAnimation()
        ? Vec3(0.0f, bounds.min.y, 0.0f)
        : Vec3((bounds.min.x + bounds.max.x) * 0.5f, bounds.min.y, (bounds.min.z + bounds.max.z) * 0.5f);
    const float facingYawDeg = m_CustomPlayerModel->FacesPositiveZ() ? m_CharacterYaw : (m_CharacterYaw + 180.0f);
    return Mat4::Translation(worldPos) *
           Mat4::RotateY(ToRadians(facingYawDeg)) *
           Mat4::Scale({fitScale, fitScale, fitScale}) *
           Mat4::Translation({-modelOrigin.x, -modelOrigin.y, -modelOrigin.z});
}

Mat4 CharacterModel::ComputeWeaponMountTransform(const Camera3D& camera, Vec3& outForegripWorld) const noexcept {
    const float yawRad = ToRadians(m_CharacterYaw);
    const Vec3 charFwd{std::sin(yawRad), 0.0f, std::cos(yawRad)};
    const Vec3 charRight{std::cos(yawRad), 0.0f, -std::sin(yawRad)};
    const Vec3 worldUp{0.0f, 1.0f, 0.0f};

    const float aimPitch = std::clamp(camera.GetPitch(), -45.0f, 45.0f);
    const float aimPitchRad = ToRadians(aimPitch);
    const Vec3 aimFwd = (charFwd * std::cos(aimPitchRad) + worldUp * std::sin(aimPitchRad)).Normalized();
    const Vec3 aimRight = Vec3::Cross(worldUp, aimFwd).Normalized();

    const float totalRecoil = m_GunFireRecoilTimer + std::max(0.0f, m_RecoilSpringPos);
    const float recoilPush = totalRecoil * 0.045f;
    const float recoilPitch = totalRecoil * 0.09f;
    const Vec3 recoiledFront = (aimFwd + Vec3::Cross(aimFwd, aimRight).Normalized() * recoilPitch).Normalized();
    const Vec3 recoiledUp = Vec3::Cross(recoiledFront, aimRight).Normalized();

    const Vec3 playerPos = camera.IsFlyMode() ? m_EditPreviewPosition : camera.GetPlayerPosition();
    const float avgIKOffset = (m_LeftFootIKOffset + m_RightFootIKOffset) * 0.5f;
    const float crouchShift = std::clamp(avgIKOffset * 0.35f, -0.15f, 0.15f);
    const Vec3 rootPos{
        playerPos.x + m_CurrentPose.RootOffset.x,
        playerPos.y + m_CurrentPose.RootOffset.y + crouchShift,
        playerPos.z + m_CurrentPose.RootOffset.z
    };

    Vec3 gripPos;
    if (m_EquippedWeaponIndex == 2) {
        gripPos = rootPos + charRight * 0.13f + worldUp * 1.22f + aimFwd * (0.36f - recoilPush);
        outForegripWorld = gripPos - aimRight * 0.02f - recoiledUp * 0.04f + recoiledFront * 0.04f;
    } else if (m_EquippedWeaponIndex == 3) {
        gripPos = rootPos + charRight * 0.18f + worldUp * 1.20f + aimFwd * (0.24f - recoilPush);
        outForegripWorld = gripPos + recoiledFront * 0.30f - recoiledUp * 0.02f;
    } else if (m_EquippedWeaponIndex == 1) {
        gripPos = rootPos + charRight * 0.18f + worldUp * 1.15f + aimFwd * (0.26f - recoilPush);
        outForegripWorld = gripPos + recoiledFront * 0.27f - recoiledUp * 0.02f;
    } else {
        gripPos = rootPos + charRight * 0.18f + worldUp * 1.16f + aimFwd * (0.26f - recoilPush);
        outForegripWorld = gripPos + recoiledFront * 0.26f - recoiledUp * 0.02f;
    }

    Mat4 weaponBasis;
    weaponBasis.m[0]  = aimRight.x;      weaponBasis.m[1]  = aimRight.y;      weaponBasis.m[2]  = aimRight.z;      weaponBasis.m[3]  = 0.0f;
    weaponBasis.m[4]  = recoiledUp.x;    weaponBasis.m[5]  = recoiledUp.y;    weaponBasis.m[6]  = recoiledUp.z;    weaponBasis.m[7]  = 0.0f;
    weaponBasis.m[8]  = recoiledFront.x; weaponBasis.m[9]  = recoiledFront.y; weaponBasis.m[10] = recoiledFront.z; weaponBasis.m[11] = 0.0f;
    weaponBasis.m[12] = gripPos.x;       weaponBasis.m[13] = gripPos.y;       weaponBasis.m[14] = gripPos.z;       weaponBasis.m[15] = 1.0f;
    return weaponBasis;
}

float CharacterModel::GetGroundElevation(float x, float z) const noexcept {
    return -0.45f;
}

TwoBoneIKResult CharacterModel::SolveTwoBoneIK(float hipY, float footY, float forwardZ, float L1, float L2) const noexcept {
    TwoBoneIKResult res;
    float dy = footY - hipY; // Downward distance (negative)
    float dz = forwardZ;     // Forward / backward stride offset
    float dist = std::sqrt(dy * dy + dz * dz);

    float maxReach = (L1 + L2) * 0.998f;
    float minReach = std::abs(L1 - L2) + 0.005f;
    dist = std::clamp(dist, minReach, maxReach);

    float baseAngle = std::atan2(dz, -dy);

    // Law of Cosines for Knee Interior Angle:
    float cosKnee = (L1 * L1 + L2 * L2 - dist * dist) / (2.0f * L1 * L2);
    cosKnee = std::clamp(cosKnee, -1.0f, 1.0f);
    float kneeInterior = std::acos(cosKnee);
    res.KneePitch = 3.14159265f - kneeInterior;

    // Law of Cosines for Thigh Angle:
    float cosThigh = (L1 * L1 + dist * dist - L2 * L2) / (2.0f * L1 * dist);
    cosThigh = std::clamp(cosThigh, -1.0f, 1.0f);
    float thighAngle = std::acos(cosThigh);

    res.HipPitch = baseAngle - thighAngle;
    res.FootPitch = -(res.HipPitch + res.KneePitch);
    res.Solved = true;
    return res;
}

// =============================================================================
// Procedural High-Fidelity Mannequin Geometry Generators
// =============================================================================
void CharacterModel::BuildSmoothCylinderMesh() {
    std::vector<CharVertex> vertices;
    const int segments = 16;
    const float radius = 0.5f;
    const float halfHeight = 0.5f;
    Vec3 white = {1.0f, 1.0f, 1.0f};

    // Curved Side Walls
    for (int i = 0; i < segments; ++i) {
        float a1 = (float)i / (float)segments * 2.0f * PI;
        float a2 = (float)(i + 1) / (float)segments * 2.0f * PI;

        float c1 = std::cos(a1), s1 = std::sin(a1);
        float c2 = std::cos(a2), s2 = std::sin(a2);

        Vec3 n1 = {c1, 0.0f, s1};
        Vec3 n2 = {c2, 0.0f, s2};
        Vec3 t1 = {-s1, 0.0f, c1};
        Vec3 t2 = {-s2, 0.0f, c2};

        Vec3 p1_top = {c1 * radius,  halfHeight, s1 * radius};
        Vec3 p2_top = {c2 * radius,  halfHeight, s2 * radius};
        Vec3 p1_bot = {c1 * radius, -halfHeight, s1 * radius};
        Vec3 p2_bot = {c2 * radius, -halfHeight, s2 * radius};

        float u1 = (float)i / (float)segments;
        float u2 = (float)(i + 1) / (float)segments;

        // Quad = 2 Triangles
        vertices.push_back({p1_top, n1, white, {u1, 1.0f}, t1});
        vertices.push_back({p1_bot, n1, white, {u1, 0.0f}, t1});
        vertices.push_back({p2_bot, n2, white, {u2, 0.0f}, t2});

        vertices.push_back({p1_top, n1, white, {u1, 1.0f}, t1});
        vertices.push_back({p2_bot, n2, white, {u2, 0.0f}, t2});
        vertices.push_back({p2_top, n2, white, {u2, 1.0f}, t2});

        // Top Cap Fan
        Vec3 nTop = {0.0f, 1.0f, 0.0f};
        Vec3 tTop = {1.0f, 0.0f, 0.0f};
        vertices.push_back({{0.0f, halfHeight, 0.0f}, nTop, white, {0.5f, 0.5f}, tTop});
        vertices.push_back({p2_top, nTop, white, {0.5f + c2 * 0.5f, 0.5f + s2 * 0.5f}, tTop});
        vertices.push_back({p1_top, nTop, white, {0.5f + c1 * 0.5f, 0.5f + s1 * 0.5f}, tTop});

        // Bottom Cap Fan
        Vec3 nBot = {0.0f, -1.0f, 0.0f};
        Vec3 tBot = {-1.0f, 0.0f, 0.0f};
        vertices.push_back({{0.0f, -halfHeight, 0.0f}, nBot, white, {0.5f, 0.5f}, tBot});
        vertices.push_back({p1_bot, nBot, white, {0.5f + c1 * 0.5f, 0.5f - s1 * 0.5f}, tBot});
        vertices.push_back({p2_bot, nBot, white, {0.5f + c2 * 0.5f, 0.5f - s2 * 0.5f}, tBot});
    }

    m_CylinderVertexCount = (unsigned int)vertices.size();

    glGenVertexArrays(1, &m_CylinderVAO);
    glGenBuffers(1, &m_CylinderVBO);
    glBindVertexArray(m_CylinderVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_CylinderVBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(CharVertex), vertices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Position));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Color));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, TexCoord));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Tangent));
    glBindVertexArray(0);
}

void CharacterModel::BuildSmoothSphereMesh() {
    std::vector<CharVertex> vertices;
    const int rings = 14;
    const int sectors = 16;
    const float radius = 0.5f;
    Vec3 white = {1.0f, 1.0f, 1.0f};

    for (int r = 0; r < rings; ++r) {
        float phi1 = (float)r / (float)rings * PI;
        float phi2 = (float)(r + 1) / (float)rings * PI;

        float y1 = std::cos(phi1) * radius;
        float y2 = std::cos(phi2) * radius;
        float r1 = std::sin(phi1) * radius;
        float r2 = std::sin(phi2) * radius;

        for (int s = 0; s < sectors; ++s) {
            float theta1 = (float)s / (float)sectors * 2.0f * PI;
            float theta2 = (float)(s + 1) / (float)sectors * 2.0f * PI;

            Vec3 p1 = {r1 * std::cos(theta1), y1, r1 * std::sin(theta1)};
            Vec3 p2 = {r1 * std::cos(theta2), y1, r1 * std::sin(theta2)};
            Vec3 p3 = {r2 * std::cos(theta2), y2, r2 * std::sin(theta2)};
            Vec3 p4 = {r2 * std::cos(theta1), y2, r2 * std::sin(theta1)};

            Vec3 n1 = p1.Normalized();
            Vec3 n2 = p2.Normalized();
            Vec3 n3 = p3.Normalized();
            Vec3 n4 = p4.Normalized();

            Vec3 t1 = {-std::sin(theta1), 0.0f, std::cos(theta1)};
            Vec3 t2 = {-std::sin(theta2), 0.0f, std::cos(theta2)};

            float u1 = (float)s / (float)sectors;
            float u2 = (float)(s + 1) / (float)sectors;
            float v1 = (float)r / (float)rings;
            float v2 = (float)(r + 1) / (float)rings;

            vertices.push_back({p1, n1, white, {u1, v1}, t1});
            vertices.push_back({p4, n4, white, {u1, v2}, t1});
            vertices.push_back({p3, n3, white, {u2, v2}, t2});

            vertices.push_back({p1, n1, white, {u1, v1}, t1});
            vertices.push_back({p3, n3, white, {u2, v2}, t2});
            vertices.push_back({p2, n2, white, {u2, v1}, t2});
        }
    }

    m_SphereVertexCount = (unsigned int)vertices.size();

    glGenVertexArrays(1, &m_SphereVAO);
    glGenBuffers(1, &m_SphereVBO);
    glBindVertexArray(m_SphereVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_SphereVBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(CharVertex), vertices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Position));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Color));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, TexCoord));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Tangent));
    glBindVertexArray(0);
}

void CharacterModel::BuildBeveledBoxMesh() {
    std::vector<CharVertex> vertices;
    Vec3 white = {1.0f, 1.0f, 1.0f};

    auto addQuad = [&](Vec3 p1, Vec3 p2, Vec3 p3, Vec3 p4, Vec3 n, Vec3 tan) {
        vertices.push_back({p1, n, white, {0.0f, 0.0f}, tan});
        vertices.push_back({p2, n, white, {1.0f, 0.0f}, tan});
        vertices.push_back({p3, n, white, {1.0f, 1.0f}, tan});
        vertices.push_back({p1, n, white, {0.0f, 0.0f}, tan});
        vertices.push_back({p3, n, white, {1.0f, 1.0f}, tan});
        vertices.push_back({p4, n, white, {0.0f, 1.0f}, tan});
    };

    // Standard Unit Cube [-0.5, 0.5]
    addQuad({-0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}, {0, 0, 1}, {1, 0, 0});
    addQuad({ 0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, {0, 0, -1}, {-1, 0, 0});
    addQuad({-0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}, {0, 1, 0}, {1, 0, 0});
    addQuad({-0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f,  0.5f}, {-0.5f, -0.5f,  0.5f}, {0, -1, 0}, {1, 0, 0});
    addQuad({ 0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f,  0.5f}, {1, 0, 0}, {0, 0, -1});
    addQuad({-0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f, -0.5f}, {-1, 0, 0}, {0, 0, 1});

    m_BoxVertexCount = (unsigned int)vertices.size();

    glGenVertexArrays(1, &m_BoxVAO);
    glGenBuffers(1, &m_BoxVBO);
    glBindVertexArray(m_BoxVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_BoxVBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(CharVertex), vertices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Position));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Color));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, TexCoord));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(CharVertex), (void*)offsetof(CharVertex, Tangent));
    glBindVertexArray(0);
}

void CharacterModel::BuildMannequinMeshes() {
    BuildSmoothCylinderMesh();
    BuildSmoothSphereMesh();
    BuildBeveledBoxMesh();
}

bool CharacterModel::Initialize(bool loadDefaultProfile) {
    BuildMannequinMeshes();
    m_CurrentPose = MoCapPose::Identity();

    // 1. Masterwork Dark Damascus Iron & Burnished Bronze Knight Armor (256x256 PBR)
    const int armorSize = 256;
    std::vector<uint8_t> armorAlbedo(armorSize * armorSize * 4);
    std::vector<float> armorHeight(armorSize * armorSize);
    std::vector<float> armorRough(armorSize * armorSize);

    for (int y = 0; y < armorSize; ++y) {
        for (int x = 0; x < armorSize; ++x) {
            float fx = static_cast<float>(x) / armorSize;
            float fy = static_cast<float>(y) / armorSize;

            float fold = std::sin(fx * 32.0f + std::sin(fy * 24.0f) * 4.0f) * 0.5f + 0.5f;
            float microGrain = ((x * 17 + y * 31) % 19) / 19.0f * 0.04f;

            float r = 0.18f + fold * 0.05f + microGrain;
            float g = 0.20f + fold * 0.05f + microGrain;
            float b = 0.24f + fold * 0.06f + microGrain;

            float height = 0.50f + fold * 0.05f;
            float rough = 0.24f + fold * 0.06f;

            float borderX = std::min(fx, 1.0f - fx);
            float borderY = std::min(fy, 1.0f - fy);
            float distBorder = std::min(borderX, borderY);

            if (distBorder < 0.055f) {
                float t = distBorder / 0.055f;
                r = 0.86f * (1.0f - t) + r * t;
                g = 0.68f * (1.0f - t) + g * t;
                b = 0.32f * (1.0f - t) + b * t;
                height = 0.62f * (1.0f - t) + height * t;
                rough = 0.18f;
            }

            int idx = y * armorSize + x;
            armorHeight[idx] = height;
            armorRough[idx] = rough;

            int rgba = idx * 4;
            armorAlbedo[rgba + 0] = static_cast<uint8_t>(std::clamp(r * 255.0f, 0.0f, 255.0f));
            armorAlbedo[rgba + 1] = static_cast<uint8_t>(std::clamp(g * 255.0f, 0.0f, 255.0f));
            armorAlbedo[rgba + 2] = static_cast<uint8_t>(std::clamp(b * 255.0f, 0.0f, 255.0f));
            armorAlbedo[rgba + 3] = 255;
        }
    }
    m_TexWhiteArmor = std::make_unique<Texture2D>();
    m_TexWhiteArmor->LoadFromMemory(armorSize, armorSize, armorAlbedo.data());
    m_TexArmorNormal = Texture2D::CreateNormalAndRoughness(armorSize, armorSize, armorHeight.data(), armorRough.data(), 3.2f);

    // 2. Interlocking Mithril & Carbon Chainmail Joints (128x128 PBR)
    const int jointSize = 128;
    std::vector<uint8_t> jointAlbedo(jointSize * jointSize * 4);
    std::vector<float> jointHeight(jointSize * jointSize);
    std::vector<float> jointRough(jointSize * jointSize);

    for (int y = 0; y < jointSize; ++y) {
        for (int x = 0; x < jointSize; ++x) {
            float fx = static_cast<float>(x) / jointSize;
            float fy = static_cast<float>(y) / jointSize;

            float rx = std::fmod(fx * 24.0f, 1.0f) - 0.5f;
            float ry = std::fmod(fy * 24.0f, 1.0f) - 0.5f;
            float ringDist = std::abs(std::sqrt(rx * rx + ry * ry) - 0.32f);
            float link = std::clamp((0.10f - ringDist) * 10.0f, 0.0f, 1.0f);

            float r = 0.12f + link * 0.35f;
            float g = 0.13f + link * 0.38f;
            float b = 0.16f + link * 0.42f;

            float height = 0.35f + link * 0.30f;
            float rough = 0.48f - link * 0.18f;

            int idx = y * jointSize + x;
            jointHeight[idx] = height;
            jointRough[idx] = rough;

            int rgba = idx * 4;
            jointAlbedo[rgba + 0] = static_cast<uint8_t>(std::clamp(r * 255.0f, 0.0f, 255.0f));
            jointAlbedo[rgba + 1] = static_cast<uint8_t>(std::clamp(g * 255.0f, 0.0f, 255.0f));
            jointAlbedo[rgba + 2] = static_cast<uint8_t>(std::clamp(b * 255.0f, 0.0f, 255.0f));
            jointAlbedo[rgba + 3] = 255;
        }
    }
    m_TexDarkJoint = std::make_unique<Texture2D>();
    m_TexDarkJoint->LoadFromMemory(jointSize, jointSize, jointAlbedo.data());
    m_TexJointNormal = Texture2D::CreateNormalAndRoughness(jointSize, jointSize, jointHeight.data(), jointRough.data(), 2.8f);

    // 3. Electric Cyan & Sapphire Energy Core (128x128 PBR)
    const int glowSize = 128;
    std::vector<uint8_t> glowAlbedo(glowSize * glowSize * 4);
    for (int y = 0; y < glowSize; ++y) {
        for (int x = 0; x < glowSize; ++x) {
            float fx = static_cast<float>(x) / glowSize - 0.5f;
            float fy = static_cast<float>(y) / glowSize - 0.5f;
            float d = std::sqrt(fx * fx + fy * fy) * 2.0f;
            d = std::clamp(d, 0.0f, 1.0f);

            float r = (1.0f - d) * 0.65f;
            float g = (1.0f - d * 0.7f) * 0.95f;
            float b = 1.0f;

            int idx = (y * glowSize + x) * 4;
            glowAlbedo[idx + 0] = static_cast<uint8_t>(std::clamp(r * 255.0f, 0.0f, 255.0f));
            glowAlbedo[idx + 1] = static_cast<uint8_t>(std::clamp(g * 255.0f, 0.0f, 255.0f));
            glowAlbedo[idx + 2] = static_cast<uint8_t>(std::clamp(b * 255.0f, 0.0f, 255.0f));
            glowAlbedo[idx + 3] = 255;
        }
    }
    m_TexCyanGlow = std::make_unique<Texture2D>();
    m_TexCyanGlow->LoadFromMemory(glowSize, glowSize, glowAlbedo.data());

    // 4. Flat Normal Map Fallback (128, 128, 255, 255)
    uint8_t flatNormalData[16 * 4];
    for (int i = 0; i < 16; ++i) {
        flatNormalData[i * 4 + 0] = 128;
        flatNormalData[i * 4 + 1] = 128;
        flatNormalData[i * 4 + 2] = 255;
        flatNormalData[i * 4 + 3] = 255;
    }
    m_TexFlatNormal = std::make_unique<Texture2D>();
    m_TexFlatNormal->LoadFromMemory(4, 4, flatNormalData);

    // 5. Imperial Roman Crimson Velvet Cloak (128x128 PBR)
    const int capeSize = 128;
    std::vector<uint8_t> capeAlbedo(capeSize * capeSize * 4);
    std::vector<float> capeHeight(capeSize * capeSize);
    std::vector<float> capeRough(capeSize * capeSize);

    for (int y = 0; y < capeSize; ++y) {
        for (int x = 0; x < capeSize; ++x) {
            float fx = static_cast<float>(x) / capeSize;
            float fy = static_cast<float>(y) / capeSize;

            float crossWeave = (std::sin(fx * 96.0f) * std::cos(fy * 96.0f)) * 0.05f;
            float r = 0.52f + crossWeave;
            float g = 0.06f;
            float b = 0.12f;

            float height = 0.50f + crossWeave;
            float rough = 0.82f;

            // Golden embroidered trim along lower cape edge
            if (fy > 0.88f || fx < 0.06f || fx > 0.94f) {
                r = 0.88f; g = 0.72f; b = 0.28f; // Gold embroidery
                rough = 0.35f;
                height = 0.60f;
            }

            int idx = y * capeSize + x;
            capeHeight[idx] = height;
            capeRough[idx] = rough;

            int rgba = idx * 4;
            capeAlbedo[rgba + 0] = static_cast<uint8_t>(std::clamp(r * 255.0f, 0.0f, 255.0f));
            capeAlbedo[rgba + 1] = static_cast<uint8_t>(std::clamp(g * 255.0f, 0.0f, 255.0f));
            capeAlbedo[rgba + 2] = static_cast<uint8_t>(std::clamp(b * 255.0f, 0.0f, 255.0f));
            capeAlbedo[rgba + 3] = 255;
        }
    }
    m_TexCapeVelvet = std::make_unique<Texture2D>();
    m_TexCapeVelvet->LoadFromMemory(capeSize, capeSize, capeAlbedo.data());
    m_TexCapeNormal = Texture2D::CreateNormalAndRoughness(capeSize, capeSize, capeHeight.data(), capeRough.data(), 2.2f);

    // Load 16 Authentic High-Poly Stylized Mannequin Parts
    m_MeshHead      = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/head.obj");
    m_MeshChest     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/chest.obj");
    m_MeshSpine     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/spine.obj");
    m_MeshPelvis    = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/pelvis.obj");
    m_MeshUpperArmL = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/upperarm_l.obj");
    m_MeshLowerArmL = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/lowerarm_l.obj");
    m_MeshHandL     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/hand_l.obj");
    m_MeshUpperArmR = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/upperarm_r.obj");
    m_MeshLowerArmR = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/lowerarm_r.obj");
    m_MeshHandR     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/hand_r.obj");
    m_MeshThighL    = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/thigh_l.obj");
    m_MeshCalfL     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/calf_l.obj");
    m_MeshFootL     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/foot_l.obj");
    m_MeshThighR    = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/thigh_r.obj");
    m_MeshCalfR     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/calf_r.obj");
    m_MeshFootR     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/foot_r.obj");

    size_t totalTris = 0;
    if (m_MeshHead && m_MeshHead->IsLoaded()) totalTris += m_MeshHead->GetTriangleCount();
    if (m_MeshChest && m_MeshChest->IsLoaded()) totalTris += m_MeshChest->GetTriangleCount();
    if (m_MeshSpine && m_MeshSpine->IsLoaded()) totalTris += m_MeshSpine->GetTriangleCount();
    if (m_MeshPelvis && m_MeshPelvis->IsLoaded()) totalTris += m_MeshPelvis->GetTriangleCount();
    if (m_MeshUpperArmL && m_MeshUpperArmL->IsLoaded()) totalTris += m_MeshUpperArmL->GetTriangleCount();
    if (m_MeshLowerArmL && m_MeshLowerArmL->IsLoaded()) totalTris += m_MeshLowerArmL->GetTriangleCount();
    if (m_MeshHandL && m_MeshHandL->IsLoaded()) totalTris += m_MeshHandL->GetTriangleCount();
    if (m_MeshUpperArmR && m_MeshUpperArmR->IsLoaded()) totalTris += m_MeshUpperArmR->GetTriangleCount();
    if (m_MeshLowerArmR && m_MeshLowerArmR->IsLoaded()) totalTris += m_MeshLowerArmR->GetTriangleCount();
    if (m_MeshHandR && m_MeshHandR->IsLoaded()) totalTris += m_MeshHandR->GetTriangleCount();
    if (m_MeshThighL && m_MeshThighL->IsLoaded()) totalTris += m_MeshThighL->GetTriangleCount();
    if (m_MeshCalfL && m_MeshCalfL->IsLoaded()) totalTris += m_MeshCalfL->GetTriangleCount();
    if (m_MeshFootL && m_MeshFootL->IsLoaded()) totalTris += m_MeshFootL->GetTriangleCount();
    if (m_MeshThighR && m_MeshThighR->IsLoaded()) totalTris += m_MeshThighR->GetTriangleCount();
    if (m_MeshCalfR && m_MeshCalfR->IsLoaded()) totalTris += m_MeshCalfR->GetTriangleCount();
    if (m_MeshFootR && m_MeshFootR->IsLoaded()) totalTris += m_MeshFootR->GetTriangleCount();

    std::cout << "[HELA OK] High-Poly Stylized Mannequin Rig Initialized ("
              << totalTris << " Triangles across 16 Anatomical Joints)!" << std::endl;

    const std::string defaultCharProfile = std::filesystem::exists("assets/characters/default_mannequin.hela_char")
        ? "assets/characters/default_mannequin.hela_char"
        : "assets/characters/scifi_soldier.hela_char";
    if (!std::filesystem::exists(defaultCharProfile)) {
        CharacterProfile::CreateDefaultMannequin().SaveToFile(defaultCharProfile);
        CharacterProfile::CreateYakshaRanger().SaveToFile("assets/characters/yaksha_ranger.hela_char");
        CharacterProfile::CreateUnarmedExplorer().SaveToFile("assets/characters/unarmed_explorer.hela_char");
    }

    if (loadDefaultProfile) {
        if (std::filesystem::exists(defaultCharProfile)) {
            LoadProfile(defaultCharProfile);
        } else {
            ApplyProfile(CharacterProfile::CreateDefaultMannequin());
        }
    }

    Mat4 testBone;
    if (m_CustomPlayerModel && m_CustomPlayerModel->GetBoneTransform("hand_r", testBone)) {
        std::cout << "[HELA BONE] hand_r found! Pos: " << testBone.m[12] << ", " << testBone.m[13] << ", " << testBone.m[14] << std::endl;
    }

    return true;
}

bool CharacterModel::LoadProfile(const std::string& filepath) {
    CharacterProfile prof;
    if (prof.LoadFromFile(filepath)) {
        return ApplyProfile(prof);
    }
    return false;
}

bool CharacterModel::ApplyProfile(const CharacterProfile& profile) {
    m_Profile = profile;
    m_ShowCape = profile.ShowCape;
    m_UseHighPolyMeshes = profile.HighPolyPartsEnabled;
    m_CustomModelScale = profile.ModelScale;
    m_EnableFootIK = profile.EnableFootIK;
    m_UseMotionMatching = profile.UseMotionMatching;
    m_WeaponVisible = profile.WeaponsEnabled;

    // 1. Model Loading
    if (!profile.MotoricaModelPath.empty() && std::filesystem::exists(profile.MotoricaModelPath) && SetPlayerModel(profile.MotoricaModelPath)) {
        std::cout << "[HELA OK] Player Character Motorica EMM loaded: " << profile.MotoricaModelPath << std::endl;
    } else if (!profile.ModelPath.empty() && std::filesystem::exists(profile.ModelPath) && SetPlayerModel(profile.ModelPath)) {
        if (!profile.AnimationSourceFBX.empty() && std::filesystem::exists(profile.AnimationSourceFBX)) {
            m_CustomPlayerModel->AddFBXAnimationSource(profile.AnimationSourceFBX);
        }
        if (!profile.AlbedoTexturePath.empty() && std::filesystem::exists(profile.AlbedoTexturePath)) {
            auto alb = Texture2D::GetOrLoad(profile.AlbedoTexturePath, true);
            auto nrm = (!profile.NormalTexturePath.empty() && std::filesystem::exists(profile.NormalTexturePath))
                ? Texture2D::GetOrLoad(profile.NormalTexturePath, false) : nullptr;
            auto rgh = (!profile.RoughnessTexturePath.empty() && std::filesystem::exists(profile.RoughnessTexturePath))
                ? Texture2D::GetOrLoad(profile.RoughnessTexturePath, false) : nullptr;
            if (alb) {
                m_CustomPlayerModel->SetTextures(alb, nrm, rgh);
            }
        }
        ConfigurePlayerAnimationSet();
        std::cout << "[HELA OK] Player Character Model loaded: " << profile.ModelPath << std::endl;
    }

    // 2. Weapons Registration (load models on demand for the active slot so idle startup doesn't blow memory)
    m_LoadedWeapons.clear();
    m_WeaponLoadAttempted.clear();
    m_WeaponVisible = profile.WeaponsEnabled && (profile.DefaultEquippedIndex >= 0);
    if (profile.WeaponsEnabled) {
        for (const auto& wDef : profile.Weapons) {
            LoadedWeapon lw;
            lw.Def = wDef;
            m_LoadedWeapons.push_back(std::move(lw));
        }
        m_WeaponLoadAttempted.assign(m_LoadedWeapons.size(), false);
        if (!m_LoadedWeapons.empty()) {
            m_EquippedWeaponIndex = std::clamp(profile.DefaultEquippedIndex, 0, static_cast<int>(m_LoadedWeapons.size()) - 1);
            if (m_WeaponVisible) {
                EnsureEquippedWeaponLoaded();
            }
            std::cout << "[HELA OK] Registered " << m_LoadedWeapons.size()
                      << " data-driven weapons from character profile (on-demand load)." << std::endl;
        } else if (m_WeaponVisible) {
            EnsureEquippedWeaponLoaded();
        }
    }

    return true;
}

void CharacterModel::EnsureEquippedWeaponLoaded() {
    if (!m_LoadedWeapons.empty()) {
        if (m_EquippedWeaponIndex < 0 || m_EquippedWeaponIndex >= static_cast<int>(m_LoadedWeapons.size())) {
            return;
        }
        if (m_WeaponLoadAttempted.size() != m_LoadedWeapons.size()) {
            m_WeaponLoadAttempted.assign(m_LoadedWeapons.size(), false);
        }
        if (m_WeaponLoadAttempted[m_EquippedWeaponIndex]) {
            return;
        }
        m_WeaponLoadAttempted[m_EquippedWeaponIndex] = true;
        LoadedWeapon& lw = m_LoadedWeapons[m_EquippedWeaponIndex];
        if (!lw.ModelAsset && !lw.Def.ModelPath.empty() && std::filesystem::exists(lw.Def.ModelPath)) {
            lw.ModelAsset = ModelManager::GetOrLoadModel(lw.Def.ModelPath);
        }
        return;
    }

    switch (m_EquippedWeaponIndex) {
        case 0:
            if (!m_WeaponAR7) m_WeaponAR7 = ModelManager::GetOrLoadModel("assets/models/weapons/ar7/SM_AR7_Vanguard.obj");
            break;
        case 1:
            if (!m_WeaponSG12) m_WeaponSG12 = ModelManager::GetOrLoadModel("assets/models/weapons/sg12/SM_SG12_Breacher.obj");
            break;
        case 2:
            if (!m_WeaponPistol) m_WeaponPistol = ModelManager::GetOrLoadModel("assets/models/polyhaven/service_pistol/service_pistol_1k.gltf");
            break;
        case 3:
        default:
            if (!m_WeaponSniper) m_WeaponSniper = ModelManager::GetOrLoadModel("assets/models/polyhaven/bolt_action_rifle_7_62/bolt_action_rifle_7_62_1k.gltf");
            break;
    }
}

// =============================================================================
// Biomechanically Authentic MoCap Keyframe Sampling Curves
// =============================================================================
float CharacterModel::SolveHipPitch(float zFoot, float kneeFlex, float L1, float L2) noexcept {
    // kneeFlex is positive (backward knee flexion)
    float D_sq = L1 * L1 + L2 * L2 + 2.0f * L1 * L2 * std::cos(kneeFlex);
    float D = std::sqrt(std::max(0.001f, D_sq));

    float sinAlpha = std::clamp(zFoot / D, -0.999f, 0.999f);
    float alpha = std::asin(sinAlpha);

    float sinBeta = std::clamp((L2 * std::sin(kneeFlex)) / D, -0.999f, 0.999f);
    float beta = std::asin(sinBeta);

    // In our coordinate convention: negative pitch swings thigh forward (+Z)
    return -(alpha + beta);
}

MoCapPose CharacterModel::SampleMoCapIdle(float time) const noexcept {
    MoCapPose pose = MoCapPose::Identity();

    // 1. Respiration Cycle (Breathing rate ~ 0.30 Hz, period ~ 3.3s)
    float breathe = std::sin(time * 1.90f);
    float chestPitch = breathe * -0.022f; // Chest subtly expands & rises
    float spinePitch = breathe * 0.010f;

    // 2. Living Biomechanical Asymmetric Weight Shift (Period ~ 6.2s)
    // Real humans rarely stand with symmetric weight; weight rests predominantly on one leg
    float sway = std::sin(time * 1.05f);
    float swaySmooth = sway * std::abs(sway); // Dwells naturally on the loaded side
    float swayX = swaySmooth * 0.024f;        // 2.4 cm lateral center-of-mass shift
    float swayRoll = swaySmooth * 0.038f;     // Pelvic roll (cocked hip on loaded side)
    float swayYaw = std::cos(time * 1.05f) * 0.018f;

    pose.RootOffset = {swayX, std::abs(breathe) * 0.005f, 0.0f};
    pose.RootRot    = Quat::FromEuler(0.015f, swayYaw, swayRoll);
    pose.SpineRot   = Quat::FromEuler(spinePitch, -swayYaw * 0.55f, -swayRoll * 0.85f);
    pose.ChestRot   = Quat::FromEuler(chestPitch, -swayYaw * 0.45f, -swayRoll * 0.15f);
    pose.HeadRot    = Quat::FromEuler(-chestPitch * 0.65f, 0.0f, -swayRoll * 0.08f);

    // 3. Tactical Ballistic Ready Stance or Natural Arm Resting Hang
    float clavElev = 0.02f + breathe * 0.008f;
    if (m_WeaponVisible) {
        float recoilKick = m_GunFireRecoilTimer * 0.40f;
        pose.RightClavicle = Quat::FromEuler(0.04f, 0.0f, 0.02f);
        pose.RightArm      = Quat::FromEuler(-0.72f + recoilKick, -0.14f, 0.08f);
        pose.RightForearm  = Quat::FromEuler(-0.92f - recoilKick * 0.45f, 0.0f, 0.0f);
        pose.RightHand     = Quat::FromEuler(-0.16f, 0.0f, 0.0f);

        if (m_EquippedWeaponIndex != 2) { // 0=AR-7, 1=SG-12, 3=Sniper (Two-handed long gun support)
            pose.LeftClavicle  = Quat::FromEuler(0.04f, 0.0f, -0.04f);
            pose.LeftArm       = Quat::FromEuler(-0.52f + recoilKick * 0.3f, 0.36f, -0.32f);
            pose.LeftForearm   = Quat::FromEuler(-1.22f, 0.0f, 0.0f);
            pose.LeftHand      = Quat::FromEuler(-0.24f, 0.0f, 0.0f);
        } else { // 2 = M9 Pistol (Two-handed tactical grip)
            pose.LeftClavicle  = Quat::FromEuler(0.03f, 0.0f, -0.03f);
            pose.LeftArm       = Quat::FromEuler(-0.62f + recoilKick * 0.3f, 0.22f, -0.22f);
            pose.LeftForearm   = Quat::FromEuler(-1.02f, 0.0f, 0.0f);
            pose.LeftHand      = Quat::FromEuler(-0.14f, 0.0f, 0.0f);
        }
    } else {
        pose.LeftClavicle  = Quat::FromEuler(clavElev, 0.0f, -0.025f);
        pose.LeftArm       = Quat::FromEuler(-0.06f, 0.03f, -0.12f - breathe * 0.010f);
        pose.LeftForearm   = Quat::FromEuler(-0.32f, 0.0f, 0.0f);
        pose.LeftHand      = Quat::FromEuler(-0.05f, 0.0f, -0.04f);

        pose.RightClavicle = Quat::FromEuler(clavElev, 0.0f, 0.025f);
        pose.RightArm      = Quat::FromEuler(-0.06f, -0.03f, 0.12f + breathe * 0.010f);
        pose.RightForearm  = Quat::FromEuler(-0.32f, 0.0f, 0.0f);
        pose.RightHand     = Quat::FromEuler(-0.05f, 0.0f, 0.04f);
    }

    // 4. Relaxed Standing Leg Micro-Flexion on Unloaded Leg
    float leftKneeFlex  = (swaySmooth > 0.0f) ? 0.095f : 0.035f;
    float rightKneeFlex = (swaySmooth > 0.0f) ? 0.035f : 0.095f;

    pose.LeftHip    = Quat::FromEuler(0.015f, 0.0f, -swayRoll * 0.6f);
    pose.LeftKnee   = Quat::FromEuler(leftKneeFlex, 0.0f, 0.0f);
    pose.LeftAnkle  = Quat::FromEuler(-leftKneeFlex * 0.5f, 0.0f, 0.0f);

    pose.RightHip   = Quat::FromEuler(0.015f, 0.0f, -swayRoll * 0.6f);
    pose.RightKnee  = Quat::FromEuler(rightKneeFlex, 0.0f, 0.0f);
    pose.RightAnkle = Quat::FromEuler(-rightKneeFlex * 0.5f, 0.0f, 0.0f);

    return pose;
}

MoCapPose CharacterModel::SampleMoCapWalk(float phase) const noexcept {
    MoCapPose pose = MoCapPose::Identity();

    // 1. Pelvic 3D Inverted-Pendulum Gait Kinematics
    // Vertical bounce: lowest at heel strikes (phi = 0, PI), highest at mid-stance (phi = 0.5*PI, 1.5*PI)
    float vertBounce = -std::cos(2.0f * phase) * 0.022f;

    // Lateral pelvic weight shift toward planted stance foot (2.2 cm)
    float latShift = std::sin(phase) * 0.022f;

    // Pelvic transverse rotation (yaw): POSITIVE when Left leg swings forward!
    float pelvisYaw = std::sin(phase) * 0.070f;
    // Pelvic frontal tilt (roll): unsupported swing hip drops downward
    float pelvisRoll = std::sin(phase) * 0.035f;
    // Athletic forward torso posture (~3.2 deg)
    float forwardLean = 0.055f;

    pose.RootOffset = {latShift, vertBounce, 0.0f};
    pose.RootRot    = Quat::FromEuler(forwardLean, pelvisYaw, pelvisRoll);

    // Thorax & Spine counter-twist for angular momentum conservation
    pose.SpineRot   = Quat::FromEuler(0.018f, -pelvisYaw * 0.65f, -pelvisRoll * 0.75f);
    pose.ChestRot   = Quat::FromEuler(0.015f, -pelvisYaw * 0.50f, -pelvisRoll * 0.25f);
    pose.HeadRot    = Quat::FromEuler(-forwardLean * 0.60f, -pelvisYaw * 0.15f, 0.0f);

    // 2. Physical Zero-Sliding Ground Drive Kinematics
    const float zStrike = 0.36f; // Forward foot reach at heel strike
    const float zPush   = 0.32f; // Backward foot reach at toe-off

    auto evaluateLeg = [](float legPhase, const float zStk, const float zPsh,
                          float& outHipPitch, float& outKneeFlex, float& outAnklePitch, float& outHipRoll) {
        float p = std::fmod(legPhase, 2.0f * PI);
        if (p < 0.0f) p += 2.0f * PI;

        if (p < PI) {
            // STANCE PHASE (Foot planted, moving backward at constant linear ground velocity)
            float t = p / PI; // Normalized stance time [0, 1]
            float zFoot = zStk - t * (zStk + zPsh);

            // Double-Knee Bump: loading absorption at t=0.18, extension at mid-stance, flexion into toe-off
            float shockAbsorb = 0.20f * std::exp(-std::pow((t - 0.18f) / 0.12f, 2.0f));
            float toeOffPrep  = 0.26f * std::pow(t, 2.5f);
            outKneeFlex = 0.06f + shockAbsorb + toeOffPrep;

            outHipPitch = SolveHipPitch(zFoot, outKneeFlex);

            // Authentic Foot Roll:
            float calfPitch = outHipPitch + outKneeFlex;
            float ankleFlat = -calfPitch;
            if (t < 0.18f) {
                // Heel strike dorsiflexion (-0.22 rad) relaxing to flat sole
                outAnklePitch = ankleFlat - 0.22f * (1.0f - t / 0.18f);
            } else if (t > 0.65f) {
                // Push-off plantarflexion up to +0.35 rad (+20 deg)
                float push = 0.35f * std::pow((t - 0.65f) / 0.35f, 1.5f);
                outAnklePitch = ankleFlat + push;
            } else {
                outAnklePitch = ankleFlat; // 100% flat on cobblestones!
            }
            outHipRoll = 0.02f;
        } else {
            // SWING PHASE (Foot in air, swinging smoothly forward from -zPush to +zStrike)
            float t = (p - PI) / PI; // Normalized swing time [0, 1]
            float s = 3.0f * t * t - 2.0f * t * t * t; // Smooth cubic hermite
            float zFoot = -zPsh + s * (zStk + zPsh);

            // Ground clearance knee curve (peaks at 56 deg, smoothly straightens to 4.6 deg at strike)
            float base = 0.32f * std::pow(1.0f - t, 1.5f) + 0.06f * std::pow(t, 1.5f);
            float peak = 0.85f * std::pow(std::sin(t * PI), 1.2f);
            outKneeFlex = base + peak;

            outHipPitch = SolveHipPitch(zFoot, outKneeFlex);

            // Toe clearance dorsiflexion
            if (t < 0.25f) {
                float u = t / 0.25f;
                outAnklePitch = 0.25f * (1.0f - u) - 0.16f * u;
            } else {
                outAnklePitch = -0.16f; // Held in dorsiflexion to clear floor
            }

            // Slight adduction tracking as foot swings past the standing leg
            outHipRoll = 0.02f - 0.025f * std::sin(t * PI);
        }
    };

    float hipR = 0, kneeR = 0, ankleR = 0, rollR = 0;
    float hipL = 0, kneeL = 0, ankleL = 0, rollL = 0;

    evaluateLeg(phase, zStrike, zPush, hipR, kneeR, ankleR, rollR);
    evaluateLeg(phase + PI, zStrike, zPush, hipL, kneeL, ankleL, rollL);

    pose.RightHip   = Quat::FromEuler(hipR, 0.0f, rollR);
    pose.RightKnee  = Quat::FromEuler(kneeR, 0.0f, 0.0f);
    pose.RightAnkle = Quat::FromEuler(ankleR, 0.0f, 0.0f);

    pose.LeftHip    = Quat::FromEuler(hipL, 0.0f, -rollL);
    pose.LeftKnee   = Quat::FromEuler(kneeL, 0.0f, 0.0f);
    pose.LeftAnkle  = Quat::FromEuler(ankleL, 0.0f, 0.0f);

    // 3. Fluid Organic 3D Arm Pendulum Swings or Tactical Ballistic Weapon Carry
    if (m_WeaponVisible) {
        float recoilKick = m_GunFireRecoilTimer * 0.40f;
        float walkBob = std::sin(phase * 2.0f) * 0.025f;
        pose.RightClavicle = Quat::FromEuler(0.04f, 0.0f, 0.02f);
        pose.RightArm      = Quat::FromEuler(-0.70f + walkBob + recoilKick, -0.14f, 0.08f);
        pose.RightForearm  = Quat::FromEuler(-0.90f - recoilKick * 0.45f, 0.0f, 0.0f);
        pose.RightHand     = Quat::FromEuler(-0.16f, 0.0f, 0.0f);

        if (m_EquippedWeaponIndex != 2) { // Long guns
            pose.LeftClavicle  = Quat::FromEuler(0.04f, 0.0f, -0.04f);
            pose.LeftArm       = Quat::FromEuler(-0.50f + walkBob * 0.7f + recoilKick * 0.3f, 0.36f, -0.32f);
            pose.LeftForearm   = Quat::FromEuler(-1.20f, 0.0f, 0.0f);
            pose.LeftHand      = Quat::FromEuler(-0.24f, 0.0f, 0.0f);
        } else { // Pistol
            pose.LeftClavicle  = Quat::FromEuler(0.03f, 0.0f, -0.03f);
            pose.LeftArm       = Quat::FromEuler(-0.60f + walkBob * 0.7f + recoilKick * 0.3f, 0.22f, -0.22f);
            pose.LeftForearm   = Quat::FromEuler(-1.00f, 0.0f, 0.0f);
            pose.LeftHand      = Quat::FromEuler(-0.14f, 0.0f, 0.0f);
        }
    } else {
        // Left arm swings forward in anti-phase to Left leg (in sync with Right leg stance, phase)
        pose.LeftClavicle  = Quat::FromEuler(0.025f, 0.035f * std::cos(phase), -0.035f * std::sin(phase));
        float armPitchL    = -std::cos(phase) * 0.42f;
        float armYawL      = 0.04f + std::max(0.0f, -std::cos(phase)) * 0.08f;
        float armRollL     = -0.12f + std::cos(phase) * 0.04f;
        float elbowL       = 0.42f - std::cos(phase) * 0.20f;

        pose.LeftArm       = Quat::FromEuler(armPitchL, armYawL, armRollL);
        pose.LeftForearm   = Quat::FromEuler(-elbowL, 0.0f, 0.0f); // NEGATIVE = FORWARD!
        pose.LeftHand      = Quat::FromEuler(0.05f * std::cos(phase), 0.0f, -0.03f);

        // Right arm swings forward with Left leg stance (phase + PI)
        pose.RightClavicle = Quat::FromEuler(0.025f, -0.035f * std::cos(phase), 0.035f * std::sin(phase));
        float armPitchR    = -std::cos(phase + PI) * 0.42f;
        float armYawR      = -0.04f - std::max(0.0f, -std::cos(phase + PI)) * 0.08f;
        float armRollR     = 0.12f - std::cos(phase + PI) * 0.04f;
        float elbowR       = 0.42f - std::cos(phase + PI) * 0.20f;

        pose.RightArm      = Quat::FromEuler(armPitchR, armYawR, armRollR);
        pose.RightForearm  = Quat::FromEuler(-elbowR, 0.0f, 0.0f); // NEGATIVE = FORWARD!
        pose.RightHand     = Quat::FromEuler(0.05f * std::cos(phase + PI), 0.0f, 0.03f);
    }

    return pose;
}

MoCapPose CharacterModel::SampleMoCapSprint(float phase) const noexcept {
    MoCapPose pose = MoCapPose::Identity();

    // 1. High-Performance Athletic Sprint Biomechanics
    // Powerful vertical flight oscillation (4.5 cm amplitude)
    float vertBounce = -std::cos(2.0f * phase) * 0.045f;
    float latShift = std::sin(phase) * 0.028f;
    float pelvisYaw = std::sin(phase) * 0.13f;
    float pelvisRoll = std::sin(phase) * 0.055f;
    float forwardLean = 0.26f; // ~15 deg aggressive athletic torso drive!

    pose.RootOffset = {latShift, vertBounce, 0.0f};
    pose.RootRot    = Quat::FromEuler(forwardLean, pelvisYaw, pelvisRoll);

    pose.SpineRot   = Quat::FromEuler(0.025f, -pelvisYaw * 0.70f, 0.0f);
    pose.ChestRot   = Quat::FromEuler(0.020f, -pelvisYaw * 0.55f, 0.0f);
    pose.HeadRot    = Quat::FromEuler(-forwardLean * 0.75f, 0.0f, 0.0f);

    // 2. Sprint Leg Kinetics: High Knee Lift & Butt-Kick Heel Recovery
    const float zStrike = 0.50f;
    const float zPush   = 0.44f;

    auto evaluateSprintLeg = [](float legPhase, const float zStk, const float zPsh,
                                float& outHipPitch, float& outKneeFlex, float& outAnklePitch, float& outHipRoll) {
        float p = std::fmod(legPhase, 2.0f * PI);
        if (p < 0.0f) p += 2.0f * PI;

        if (p < PI) {
            // SPRINT STANCE (Forefoot strike, explosive push-off)
            float t = p / PI;
            float zFoot = zStk - t * (zStk + zPsh);

            float kneeAbsorb = 0.28f * std::exp(-std::pow((t - 0.20f) / 0.14f, 2.0f));
            float toeOffExt  = 0.35f * (t * t);
            outKneeFlex = 0.08f + kneeAbsorb + toeOffExt;
            outHipPitch = SolveHipPitch(zFoot, outKneeFlex);

            // Forefoot push-off plantarflexion
            float calfPitch = outHipPitch + outKneeFlex;
            float ankleFlat = -calfPitch;
            outAnklePitch = (t < 0.20f) ? (ankleFlat - 0.10f) : (ankleFlat + 0.45f * t);
            outHipRoll = 0.03f;
        } else {
            // SPRINT SWING (High knee lift & glute heel recovery up to 105 degrees!)
            float t = (p - PI) / PI;
            float s = 3.0f * t * t - 2.0f * t * t * t;
            float zFoot = -zPsh + s * (zStk + zPsh);

            // Explosive heel recovery bend (1.70 rad ~ 97 deg)
            outKneeFlex = 0.08f + 1.70f * std::pow(std::sin(t * PI), 1.25f);
            outHipPitch = SolveHipPitch(zFoot, outKneeFlex);

            outAnklePitch = -0.18f; // Held in tight dorsiflexion
            outHipRoll = 0.03f - 0.035f * std::sin(t * PI);
        }
    };

    float hipR = 0, kneeR = 0, ankleR = 0, rollR = 0;
    float hipL = 0, kneeL = 0, ankleL = 0, rollL = 0;

    evaluateSprintLeg(phase, zStrike, zPush, hipR, kneeR, ankleR, rollR);
    evaluateSprintLeg(phase + PI, zStrike, zPush, hipL, kneeL, ankleL, rollL);

    pose.RightHip   = Quat::FromEuler(hipR, 0.0f, rollR);
    pose.RightKnee  = Quat::FromEuler(kneeR, 0.0f, 0.0f);
    pose.RightAnkle = Quat::FromEuler(ankleR, 0.0f, 0.0f);

    pose.LeftHip    = Quat::FromEuler(hipL, 0.0f, -rollL);
    pose.LeftKnee   = Quat::FromEuler(kneeL, 0.0f, 0.0f);
    pose.LeftAnkle  = Quat::FromEuler(ankleL, 0.0f, 0.0f);

    // 3. Tactical Weapon Sprint Carry or Locked-Elbow Power Sprint Arm Drive
    if (m_WeaponVisible) {
        float recoilKick = m_GunFireRecoilTimer * 0.40f;
        float sprintBob = std::sin(phase * 2.0f) * 0.035f;
        pose.RightClavicle = Quat::FromEuler(0.04f, 0.0f, 0.02f);
        pose.RightArm      = Quat::FromEuler(-0.68f + sprintBob + recoilKick, -0.14f, 0.08f);
        pose.RightForearm  = Quat::FromEuler(-0.95f - recoilKick * 0.45f, 0.0f, 0.0f);
        pose.RightHand     = Quat::FromEuler(-0.16f, 0.0f, 0.0f);

        if (m_EquippedWeaponIndex != 2) {
            pose.LeftClavicle  = Quat::FromEuler(0.04f, 0.0f, -0.04f);
            pose.LeftArm       = Quat::FromEuler(-0.48f + sprintBob * 0.7f + recoilKick * 0.3f, 0.36f, -0.32f);
            pose.LeftForearm   = Quat::FromEuler(-1.22f, 0.0f, 0.0f);
            pose.LeftHand      = Quat::FromEuler(-0.24f, 0.0f, 0.0f);
        } else {
            pose.LeftClavicle  = Quat::FromEuler(0.03f, 0.0f, -0.03f);
            pose.LeftArm       = Quat::FromEuler(-0.58f + sprintBob * 0.7f + recoilKick * 0.3f, 0.22f, -0.22f);
            pose.LeftForearm   = Quat::FromEuler(-1.02f, 0.0f, 0.0f);
            pose.LeftHand      = Quat::FromEuler(-0.14f, 0.0f, 0.0f);
        }
    } else {
        pose.LeftClavicle  = Quat::FromEuler(0.04f, 0.06f * std::cos(phase), -0.05f * std::sin(phase));
        float armPitchL    = -std::cos(phase) * 0.85f;
        pose.LeftArm       = Quat::FromEuler(armPitchL, 0.0f, -0.15f);
        pose.LeftForearm   = Quat::FromEuler(-1.40f, 0.0f, 0.0f); // ~80.2 deg locked bend!
        pose.LeftHand      = Quat::FromEuler(-0.10f, 0.0f, 0.0f);

        pose.RightClavicle = Quat::FromEuler(0.04f, -0.06f * std::cos(phase), 0.05f * std::sin(phase));
        float armPitchR    = -std::cos(phase + PI) * 0.85f;
        pose.RightArm      = Quat::FromEuler(armPitchR, 0.0f, 0.15f);
        pose.RightForearm  = Quat::FromEuler(-1.40f, 0.0f, 0.0f); // ~80.2 deg locked bend!
        pose.RightHand     = Quat::FromEuler(-0.10f, 0.0f, 0.0f);
    }

    return pose;
}

MoCapPose CharacterModel::SampleMoCapJump(float airWeight, float velY, float airTime) const noexcept {
    MoCapPose pose = MoCapPose::Identity();
    (void)airWeight;

    auto smooth01 = [](float x) {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    };
    const float upW   = smooth01(velY / 5.2f);
    const float downW = smooth01(-velY / 5.8f);
    const float pushW = upW * (1.0f - smooth01((airTime - 0.04f) / 0.19f));
    const float riseN = std::clamp(velY / 4.8f, -1.0f, 1.0f);
    const float apexW = std::exp(-3.6f * riseN * riseN) * smooth01(airTime / 0.10f);

    // Multi-Phase UE5 Airborne Ballistics Pose (Push-Off Extension -> Apex Coil -> Ground Reach)
    pose.RootOffset = {0.0f, 0.025f * pushW + 0.040f * apexW - 0.020f * downW, 0.0f};
    pose.RootRot    = Quat::FromEuler(0.09f * upW - 0.03f * apexW + 0.06f * downW, 0.0f, 0.0f);
    pose.SpineRot   = Quat::FromEuler(-0.03f * apexW + 0.04f * downW, 0.0f, 0.0f);
    pose.ChestRot   = Quat::FromEuler(-0.03f * apexW + 0.03f * downW, 0.0f, 0.0f);
    pose.HeadRot    = Quat::FromEuler(-0.08f * upW + 0.10f * downW, 0.0f, 0.0f);

    // Lead leg drives up then extends down for landing; trail leg pushes off straight then coils
    pose.LeftHip    = Quat::FromEuler(-(0.48f * upW + 0.42f * apexW + 0.18f * downW), 0.0f, -0.05f);
    pose.LeftKnee   = Quat::FromEuler(  0.82f * upW + 0.76f * apexW + 0.28f * downW,  0.0f,  0.0f);
    pose.LeftAnkle  = Quat::FromEuler( -0.14f * upW + 0.24f * downW, 0.0f, 0.0f);

    pose.RightHip   = Quat::FromEuler(  0.22f * pushW - 0.30f * apexW - 0.22f * downW, 0.0f, 0.05f);
    pose.RightKnee  = Quat::FromEuler(  0.22f * pushW + 0.72f * apexW + 0.42f * downW, 0.0f, 0.0f);
    pose.RightAnkle = Quat::FromEuler(  0.38f * pushW + 0.14f * apexW + 0.22f * downW, 0.0f, 0.0f);

    // Arms flared naturally for aerial balance or maintaining weapon aim
    if (m_WeaponVisible) {
        float recoilKick = m_GunFireRecoilTimer * 0.40f;
        pose.RightClavicle = Quat::FromEuler(0.04f, 0.0f, 0.02f);
        pose.RightArm      = Quat::FromEuler(-0.70f + recoilKick, -0.14f, 0.08f);
        pose.RightForearm  = Quat::FromEuler(-0.92f - recoilKick * 0.45f, 0.0f, 0.0f);
        pose.RightHand     = Quat::FromEuler(-0.16f, 0.0f, 0.0f);

        if (m_EquippedWeaponIndex != 2) {
            pose.LeftClavicle  = Quat::FromEuler(0.04f, 0.0f, -0.04f);
            pose.LeftArm       = Quat::FromEuler(-0.50f + recoilKick * 0.3f, 0.36f, -0.32f);
            pose.LeftForearm   = Quat::FromEuler(-1.20f, 0.0f, 0.0f);
            pose.LeftHand      = Quat::FromEuler(-0.24f, 0.0f, 0.0f);
        } else {
            pose.LeftClavicle  = Quat::FromEuler(0.03f, 0.0f, -0.03f);
            pose.LeftArm       = Quat::FromEuler(-0.60f + recoilKick * 0.3f, 0.22f, -0.22f);
            pose.LeftForearm   = Quat::FromEuler(-1.00f, 0.0f, 0.0f);
            pose.LeftHand      = Quat::FromEuler(-0.14f, 0.0f, 0.0f);
        }
    } else {
        pose.LeftClavicle  = Quat::FromEuler(0.05f, 0.0f, -0.06f);
        pose.LeftArm       = Quat::FromEuler(-0.18f - 0.14f * apexW, 0.12f, -0.36f - 0.10f * apexW);
        pose.LeftForearm   = Quat::FromEuler(-0.62f, 0.0f, 0.0f);
        pose.LeftHand      = Quat::FromEuler(-0.10f, 0.0f, 0.0f);

        pose.RightClavicle = Quat::FromEuler(0.05f, 0.0f, 0.06f);
        pose.RightArm      = Quat::FromEuler(-0.34f * pushW - 0.22f * (apexW + downW), -0.12f, 0.36f + 0.10f * apexW);
        pose.RightForearm  = Quat::FromEuler(-0.75f * pushW - 0.58f * (apexW + downW), 0.0f, 0.0f);
        pose.RightHand     = Quat::FromEuler(-0.10f, 0.0f, 0.0f);
    }

    return pose;
}

MoCapPose CharacterModel::SampleMoCapCast(float recoil, const Camera3D& camera) const noexcept {
    MoCapPose pose = MoCapPose::Identity();

    // Grounded combat stance with right arm targeting
    float castPitch = ToRadians(-camera.GetPitch() * 0.85f);

    pose.RootOffset = {0.0f, -0.045f, 0.0f}; // Lower center of gravity
    pose.RootRot    = Quat::FromEuler(0.08f, 0.22f, 0.0f); // Torso angled into martial combat stance
    pose.SpineRot   = Quat::FromEuler(0.04f, 0.12f, 0.0f);
    pose.ChestRot   = Quat::FromEuler(0.02f, 0.10f, 0.0f);
    pose.HeadRot    = Quat::FromEuler(0.0f, -0.32f, 0.0f); // Head locked forward on target crosshair

    // Wide braced leg stance
    pose.LeftHip    = Quat::FromEuler(-0.12f, 0.0f, -0.14f);
    pose.LeftKnee   = Quat::FromEuler(0.24f, 0.0f, 0.0f);
    pose.LeftAnkle  = Quat::FromEuler(-0.12f, 0.0f, 0.0f);

    pose.RightHip   = Quat::FromEuler(0.18f, 0.0f, 0.14f);
    pose.RightKnee  = Quat::FromEuler(0.32f, 0.0f, 0.0f);
    pose.RightAnkle = Quat::FromEuler(-0.16f, 0.0f, 0.0f);

    // Left arm in martial fencing balance guard
    pose.LeftClavicle  = Quat::FromEuler(0.04f, 0.0f, -0.06f);
    pose.LeftArm       = Quat::FromEuler(-0.15f, 0.25f, -0.45f);
    pose.LeftForearm   = Quat::FromEuler(-1.15f, 0.0f, 0.0f); // NEGATIVE = FORWARD!
    pose.LeftHand      = Quat::FromEuler(-0.20f, 0.0f, 0.0f);

    // Right Arm raises into precise arcane targeting conduit aim!
    float recoilKick = recoil * 0.45f;
    pose.RightClavicle = Quat::FromEuler(0.06f, 0.0f, 0.04f);
    pose.RightArm      = Quat::FromEuler(castPitch - 0.85f + recoilKick, -0.18f, 0.12f);
    pose.RightForearm  = Quat::FromEuler(-0.25f - recoilKick * 0.5f, 0.0f, 0.0f); // NEGATIVE = FORWARD!
    pose.RightHand     = Quat::FromEuler(-0.15f, 0.0f, 0.0f);

    return pose;
}

// =============================================================================
// Update Loop & MoCap State Machine Blending
// =============================================================================
void CharacterModel::Update(float deltaTime, const Camera3D& camera, float spellRecoil, SpellElement activeElement,
                           AudioEngine* audio, ParticleSystem* particles,
                           MotionMatchingController* motionMatching,
                           PhysicsEngine* physics) {
    m_ActiveElement = activeElement;
    m_CastRecoil = spellRecoil;

    auto normalizeDeg = [](float deg) noexcept {
        while (deg > 180.0f) deg -= 360.0f;
        while (deg <= -180.0f) deg += 360.0f;
        return deg;
    };

    const bool isFly = camera.IsFlyMode();
    bool isMoving = !isFly && camera.IsMoving();
    bool isSprinting = !isFly && camera.IsSprinting();
    bool isGrounded = isFly || camera.IsGrounded();
    bool isCasting = !isFly && (spellRecoil > 0.02f);
    const Vec3 playerBaseNow = isFly ? m_EditPreviewPosition : camera.GetPlayerPosition();

    // Smooth state blending weights
    float targetWalk = (isMoving && isGrounded) ? 1.0f : 0.0f;
    float targetSprint = (isSprinting && isMoving && isGrounded) ? 1.0f : 0.0f;
    float targetJump = (!isFly && !isGrounded) ? 1.0f : 0.0f;
    float targetCast = isCasting ? 1.0f : 0.0f;

    m_WalkWeight   += (targetWalk - m_WalkWeight) * std::min(deltaTime * 10.0f, 1.0f);
    m_SprintWeight += (targetSprint - m_SprintWeight) * std::min(deltaTime * 8.5f, 1.0f);
    m_JumpWeight   += (targetJump - m_JumpWeight) * std::min(deltaTime * 12.0f, 1.0f);
    m_CastWeight   += (targetCast - m_CastWeight) * std::min(deltaTime * 14.0f, 1.0f);

    // Damped spring weapon recoil
    {
        const float sdt = std::clamp(deltaTime, 0.0f, 0.05f);
        constexpr float kRecoilOmega = 26.0f;
        const float y = std::exp(-kRecoilOmega * sdt);
        const float j = m_RecoilSpringVel + kRecoilOmega * m_RecoilSpringPos;
        m_RecoilSpringPos = (m_RecoilSpringPos + j * sdt) * y;
        m_RecoilSpringVel = (m_RecoilSpringVel - j * kRecoilOmega * sdt) * y;
    }

    // Timers countdown
    if (m_RollTimer > 0.0f) m_RollTimer -= deltaTime;
    if (m_AttackTimer > 0.0f) m_AttackTimer -= deltaTime;
    if (m_JumpTakeoffTimer > 0.0f) m_JumpTakeoffTimer -= deltaTime;
    if (m_LandAnimTimer > 0.0f) m_LandAnimTimer -= deltaTime;
    if (m_HardLandTimer > 0.0f) m_HardLandTimer = std::max(0.0f, m_HardLandTimer - deltaTime);
    if (m_RunToStopTimer > 0.0f) m_RunToStopTimer = std::max(0.0f, m_RunToStopTimer - deltaTime);
    if (m_PivotTimer > 0.0f) m_PivotTimer = std::max(0.0f, m_PivotTimer - deltaTime);
    if (m_ReloadTimer > 0.0f) m_ReloadTimer = std::max(0.0f, m_ReloadTimer - deltaTime);
    if (m_HitReactionTimer > 0.0f) m_HitReactionTimer = std::max(0.0f, m_HitReactionTimer - deltaTime);
    if (m_GunFireRecoilTimer > 0.0f) m_GunFireRecoilTimer = std::max(0.0f, m_GunFireRecoilTimer - deltaTime * 5.0f);
    if (m_ComboResetTimer > 0.0f) {
        m_ComboResetTimer -= deltaTime;
        if (m_ComboResetTimer <= 0.0f) m_ComboStep = 0;
    }

    if (!isFly && !isGrounded) {
        m_AirborneDuration += std::max(0.0f, deltaTime);
    }

    // Landing, Run-to-Stop, and 180-Pivot Event Triggers
    const bool justLanded = (!isFly && !m_WasGrounded && isGrounded);
    const float prevAirDur = m_AirborneDuration;
    if (justLanded) {
        const float impactSpd = std::max({camera.GetLastLandingImpactSpeed(), std::abs(camera.GetVelocityY()), prevAirDur * 7.8f});
        m_LastLandIntensity = std::clamp((impactSpd - 1.8f) / 6.8f, 0.28f, 1.45f);
        if (prevAirDur > 1.08f || impactSpd >= 12.5f) {
            m_HardLandTimer = 0.44f;
            m_LandAnimTimer = 0.0f;
        } else {
            m_LandAnimTimer = isMoving ? 0.18f : 0.28f; // Moving landings flow straight into locomotion!
        }
        m_AirborneDuration = 0.0f;
        m_JumpTakeoffTimer = 0.0f;
    }

    if (m_WasMovingPrev && !isMoving && isGrounded && !isFly && m_PrevSpeedForStop > 3.6f) {
        m_RunToStopTimer = 0.38f;
    }
    const Vec3 curMoveDir = camera.GetMoveDirection();
    if (isMoving && isGrounded && !isFly && m_PrevSpeedForStop > 2.2f && curMoveDir.LengthSquared() > 0.001f) {
        if (Vec3::Dot(curMoveDir.Normalized(), m_PrevMoveDirForPivot) < -0.55f) {
            m_PivotTimer = 0.28f;
        }
    }

    // Determine Active Hero Action State
    if (isFly) {
        m_CurrentState = HeroAnimState::Idle;
        m_LandAnimTimer = 0.0f;
        m_HardLandTimer = 0.0f;
        m_RunToStopTimer = 0.0f;
        m_PivotTimer = 0.0f;
        m_JumpTakeoffTimer = 0.0f;
        m_AirborneDuration = 0.0f;
    } else if (!isGrounded) {
        if (camera.GetVelocityY() > 1.2f || m_JumpTakeoffTimer > 0.0f) {
            m_CurrentState = HeroAnimState::JumpStart;
        } else {
            m_CurrentState = HeroAnimState::JumpLoop;
        }
    } else if (m_HardLandTimer > 0.0f) {
        m_CurrentState = HeroAnimState::HardLand;
    } else if (m_LandAnimTimer > 0.0f) {
        m_CurrentState = HeroAnimState::JumpLand;
    } else if (m_PivotTimer > 0.0f && isMoving) {
        m_CurrentState = HeroAnimState::Pivot;
    } else if (m_RunToStopTimer > 0.0f && !isMoving) {
        m_CurrentState = HeroAnimState::RunToStop;
    } else if (isSprinting && isMoving) {
        m_CurrentState = HeroAnimState::Sprint;
    } else if (isMoving) {
        m_CurrentState = HeroAnimState::Walk;
    } else if (m_HitReactionTimer > 0.0f) {
        m_CurrentState = HeroAnimState::HitReaction;
    } else if (m_ReloadTimer > 0.0f) {
        m_CurrentState = HeroAnimState::Reload;
    } else {
        m_CurrentState = HeroAnimState::Idle;
    }

    // Realistic Movement Direction Heading & Root-Yaw-Lock Threshold (AAA 3rd Person)
    if (!isFly) {
        if (isMoving && curMoveDir.LengthSquared() > 0.001f) {
            m_TargetYaw = ToDegrees(std::atan2(curMoveDir.x, curMoveDir.z));
            m_TurnStepActive = false;
        } else if (camera.IsAiming()) {
            m_TargetYaw = ToDegrees(std::atan2(camera.GetFront().x, camera.GetFront().z));
        }
        if (!isMoving && isGrounded) {
            const float standYawDelta = normalizeDeg(m_TargetYaw - m_CharacterYaw);
            if (!m_TurnStepActive && std::abs(standYawDelta) > 55.0f) {
                m_TurnStepActive = true;
            }
        }
    }

    const bool motoricaReady = m_CustomPlayerModel && m_CustomPlayerModel->SupportsMotoricaRetarget() &&
                               motionMatching && motionMatching->IsEnabled() && motionMatching->HasMotorica();
    if (m_CustomPlayerModel && m_CustomPlayerModel->IsEMMModel()) {
        if (!motoricaReady && !m_EMMFallbackActive) {
            std::cerr << "[HELA ANIM WARN] Motorica motion matching data is unavailable for .emm player model '"
                      << m_CustomPlayerModelPath
                      << "' - switching to the procedural MoCap rig so the character is never left in bind pose."
                      << std::endl;
        }
        m_EMMFallbackActive = !motoricaReady;
    }

    if (motoricaReady) {
        VrmFootLockContext vrmFootCtx{};
        const VrmFootLockContext* vrmFootPtr = nullptr;
        if (m_CustomPlayerModel->IsVRMModel()) {
            const AABB& bb = m_CustomPlayerModel->GetBounds();
            const float fitScale = GetPlayerFitScale();
            const Vec3 rootPos = isFly ? m_EditPreviewPosition : camera.GetPlayerPosition();
            const float motoricaYaw = motionMatching->GetMotoricaCharacterYawRad();
            const float vrmYawRad = isFly
                ? ToRadians(m_CustomPlayerModel->FacesPositiveZ() ? m_CharacterYaw : (m_CharacterYaw + 180.0f))
                : (motoricaYaw + (m_CustomPlayerModel->FacesPositiveZ() ? PI : 0.0f));
            vrmFootCtx.RootWorldPos = rootPos;
            vrmFootCtx.RootYawRad   = vrmYawRad;
            vrmFootCtx.WorldScale   = fitScale;
            vrmFootCtx.BoundsMinY   = bb.min.y;
            vrmFootCtx.DeltaTime    = deltaTime;
            vrmFootCtx.IsGrounded   = isGrounded && !isFly && !motionMatching->IsTraversing();
            vrmFootCtx.LeftPlantedHint  = motionMatching->IsLeftFootPlanted();
            vrmFootCtx.RightPlantedHint = motionMatching->IsRightFootPlanted();
            vrmFootCtx.LeftGroundY  = camera.GetGroundElevation(rootPos.x, rootPos.z, rootPos.y);
            vrmFootCtx.RightGroundY = vrmFootCtx.LeftGroundY;
            if (vrmFootCtx.IsGrounded) {
                Mat4 lfM{}, rfM{};
                if (m_CustomPlayerModel->GetBoneTransform("J_Bip_L_Foot", lfM)) {
                    const Vec3 lp = rootPos + RotateY(Vec3{lfM.m[12] * fitScale, 0.0f, lfM.m[14] * fitScale}, vrmYawRad);
                    vrmFootCtx.LeftGroundY = camera.GetGroundElevation(lp.x, lp.z, rootPos.y);
                }
                if (m_CustomPlayerModel->GetBoneTransform("J_Bip_R_Foot", rfM)) {
                    const Vec3 rp = rootPos + RotateY(Vec3{rfM.m[12] * fitScale, 0.0f, rfM.m[14] * fitScale}, vrmYawRad);
                    vrmFootCtx.RightGroundY = camera.GetGroundElevation(rp.x, rp.z, rootPos.y);
                }
            }
            vrmFootCtx.Reset = isFly || motionMatching->IsTraversing();
            vrmFootPtr = &vrmFootCtx;
        }
        m_CustomPlayerModel->UploadSkinningPalette(
            motionMatching->GetMannySkinPalette(),
            &motionMatching->GetMannyBoneGlobals(),
            &motionMatching->GetMannyTPoseGlobals(),
            vrmFootPtr);
    } else if (m_CustomPlayerModel && m_CustomPlayerModel->HasSkeletalAnimation()) {
        const size_t invalidIdx = std::numeric_limits<size_t>::max();
        const size_t animCount = m_CustomPlayerModel->GetAnimationCount();
        const float rawSpeed = isMoving ? camera.GetMovementSpeed() : 0.0f;
        const bool isLocomotionBlendState =
            (m_CurrentState == HeroAnimState::Idle || m_CurrentState == HeroAnimState::Walk ||
             m_CurrentState == HeroAnimState::Sprint);
        const bool useBlendSpace2D =
            m_CustomAutoLocomotion && !m_TurnStepActive &&
            !m_LocomotionBlendSpace.Samples.empty() && isLocomotionBlendState;

        bool poseSampled = false;
        const bool stateChanged = (m_CurrentState != m_PrevStateForInertializer);

        if (useBlendSpace2D) {
            const float facingRad = ToRadians(m_CharacterYaw);
            const Vec3 facingFwd{std::sin(facingRad), 0.0f, std::cos(facingRad)};
            const Vec3 facingRight{std::cos(facingRad), 0.0f, -std::sin(facingRad)};
            const Vec3 moveHoriz = (curMoveDir.LengthSquared() > 1e-4f) ? curMoveDir.Normalized() : facingFwd;
            const float relAngleDeg = isMoving
                                          ? ToDegrees(std::atan2(Vec3::Dot(moveHoriz, facingRight), Vec3::Dot(moveHoriz, facingFwd)))
                                          : 0.0f;

            std::vector<BlendSpace2DWeight> bsWeights;
            float cadenceRate = 1.0f;
            m_LocomotionBlendSpace.ComputeWeights(rawSpeed, relAngleDeg, bsWeights, cadenceRate);

            float meanDuration = 0.0f;
            float durWeight = 0.0f;
            for (const auto& bw : bsWeights) {
                const size_t clipIdx = m_LocomotionBlendSpace.Samples[bw.SampleIndex].ClipIndex;
                if (clipIdx < animCount && bw.Weight > 0.01f) {
                    const double d = m_CustomPlayerModel->GetAnimationDuration(clipIdx);
                    if (d > 0.05) {
                        meanDuration += static_cast<float>(d) * bw.Weight;
                        durWeight += bw.Weight;
                    }
                }
            }
            meanDuration = (durWeight > 1e-4f) ? (meanDuration / durWeight) : 1.0f;
            m_LocomotionPhase += (std::max(0.0f, deltaTime) * cadenceRate) / std::max(meanDuration, 0.05f);
            m_LocomotionPhase -= std::floor(m_LocomotionPhase);

            AnimPose blended;
            float accW = 0.0f;
            for (const auto& bw : bsWeights) {
                const size_t clipIdx = m_LocomotionBlendSpace.Samples[bw.SampleIndex].ClipIndex;
                if (clipIdx >= animCount || bw.Weight <= 0.02f) continue;
                const double clipDur = std::max(0.05, m_CustomPlayerModel->GetAnimationDuration(clipIdx));
                AnimPose samplePose;
                if (m_CustomPlayerModel->SampleAnimationPose(clipIdx, static_cast<double>(m_LocomotionPhase) * clipDur, true, samplePose)) {
                    if (accW <= 1e-4f) {
                        blended = std::move(samplePose);
                        accW = bw.Weight;
                    } else {
                        const float alpha = bw.Weight / (accW + bw.Weight);
                        AnimPose nextBlend;
                        Model::BlendPoses(blended, samplePose, alpha, nextBlend);
                        blended = std::move(nextBlend);
                        accW += bw.Weight;
                    }
                }
            }
            if (blended.Valid()) {
                if ((stateChanged || m_CustomActiveAnimationIndex != invalidIdx) && m_CurrentBlendedPose.Valid()) {
                    m_Inertializer.TriggerTransition(m_CurrentBlendedPose, blended, 0.14f);
                }
                m_CustomActiveAnimationIndex = invalidIdx;
                m_TargetClipPose = std::move(blended);
                poseSampled = true;
            }
        }

        if (!poseSampled) {
            size_t animationIndex = m_CustomAnimationIndex;
            bool directionalOneShot = false;
            if (m_CustomAutoLocomotion) {
                if (m_TurnStepActive && !isFly && !isMoving) {
                    const float yawDelta = normalizeDeg(m_TargetYaw - m_CharacterYaw);
                    const bool turningLeft = yawDelta > 0.0f;
                    size_t candidate = turningLeft ? m_CustomTurnLeftAnimationIndex : m_CustomTurnRightAnimationIndex;
                    if (candidate == invalidIdx) {
                        candidate = turningLeft ? m_CustomTurnRightAnimationIndex : m_CustomTurnLeftAnimationIndex;
                    }
                    if (candidate == invalidIdx && m_CustomWalkAnimationIndex != invalidIdx) {
                        candidate = m_CustomWalkAnimationIndex;
                    }
                    animationIndex = (candidate != invalidIdx) ? candidate : m_CustomIdleAnimationIndex;
                    directionalOneShot = (candidate != invalidIdx && candidate != m_CustomWalkAnimationIndex);
                } else {
                    switch (m_CurrentState) {
                        case HeroAnimState::Idle:
                        case HeroAnimState::Reload:
                        case HeroAnimState::HitReaction:
                            animationIndex = m_CustomIdleAnimationIndex;
                            break;
                        case HeroAnimState::Walk: {
                            const bool jogActive = m_CustomActiveAnimationIndex == m_CustomJogAnimationIndex;
                            const bool useJog = m_CustomJogAnimationIndex != invalidIdx &&
                                                rawSpeed > (jogActive ? 1.4f : 1.8f);
                            animationIndex = useJog ? m_CustomJogAnimationIndex : m_CustomWalkAnimationIndex;
                            break;
                        }
                        case HeroAnimState::Sprint:
                            animationIndex = (m_CustomSprintAnimationIndex != invalidIdx)
                                                 ? m_CustomSprintAnimationIndex
                                                 : m_CustomJogAnimationIndex;
                            break;
                        case HeroAnimState::RunToStop:
                            animationIndex = (m_CustomRunToStopAnimationIndex != invalidIdx)
                                                 ? m_CustomRunToStopAnimationIndex
                                                 : m_CustomIdleAnimationIndex;
                            directionalOneShot = (animationIndex == m_CustomRunToStopAnimationIndex);
                            break;
                        case HeroAnimState::Pivot:
                            animationIndex = (m_CustomWalkAnimationIndex != invalidIdx)
                                                 ? m_CustomWalkAnimationIndex
                                                 : m_CustomIdleAnimationIndex;
                            break;
                        case HeroAnimState::HardLand:
                            animationIndex = (m_CustomHardLandAnimationIndex != invalidIdx)
                                                 ? m_CustomHardLandAnimationIndex
                                                 : m_CustomJumpLandAnimationIndex;
                            directionalOneShot = true;
                            break;
                        case HeroAnimState::JumpStart:
                            animationIndex = (m_CustomJumpStartAnimationIndex != invalidIdx)
                                                 ? m_CustomJumpStartAnimationIndex
                                                 : m_CustomJumpLoopAnimationIndex;
                            break;
                        case HeroAnimState::JumpLoop:
                            animationIndex = (m_CustomJumpLoopAnimationIndex != invalidIdx)
                                                 ? m_CustomJumpLoopAnimationIndex
                                                 : m_CustomIdleAnimationIndex;
                            break;
                        case HeroAnimState::JumpLand:
                            animationIndex = (m_CustomJumpLandAnimationIndex != invalidIdx)
                                                 ? m_CustomJumpLandAnimationIndex
                                                 : m_CustomIdleAnimationIndex;
                            break;
                        default:
                            animationIndex = m_CustomIdleAnimationIndex;
                            break;
                    }
                }
            }
            if (animationIndex >= animCount) animationIndex = m_CustomAnimationIndex;
            if (animationIndex != m_CustomActiveAnimationIndex || stateChanged) {
                if (m_CurrentBlendedPose.Valid() && m_CustomPlayerModel->SampleAnimationPose(animationIndex, 0.0, false, m_TargetClipPose)) {
                    m_Inertializer.TriggerTransition(m_CurrentBlendedPose, m_TargetClipPose,
                                                     (m_CurrentState == HeroAnimState::JumpStart || m_CurrentState == HeroAnimState::Pivot) ? 0.10f : 0.14f);
                }
                m_CustomActiveAnimationIndex = animationIndex;
                m_CustomAnimationTime = 0.0;
            }

            float animRate = 1.0f;
            switch (m_CurrentState) {
                case HeroAnimState::Walk: {
                    const bool jogging = animationIndex == m_CustomJogAnimationIndex;
                    animRate = jogging ? std::clamp(rawSpeed / 5.4f, 0.55f, 1.5f)
                                       : std::clamp(rawSpeed / 1.0f, 0.5f, 1.8f);
                    break;
                }
                case HeroAnimState::Sprint:
                    animRate = std::clamp(rawSpeed / 8.2f, 0.6f, 1.3f);
                    break;
                case HeroAnimState::JumpStart: animRate = 1.50f; break;
                case HeroAnimState::JumpLoop:  animRate = 1.20f; break;
                case HeroAnimState::JumpLand:
                case HeroAnimState::HardLand:  animRate = 1.25f; break;
                case HeroAnimState::RunToStop:
                case HeroAnimState::Pivot:     animRate = 1.15f; break;
                default:                       animRate = (!isMoving && animationIndex == m_CustomWalkAnimationIndex) ? 0.95f : 1.05f; break;
            }

            const bool isLooping = !directionalOneShot &&
                                   (m_CurrentState == HeroAnimState::Idle ||
                                    m_CurrentState == HeroAnimState::Walk ||
                                    m_CurrentState == HeroAnimState::Sprint ||
                                    m_CurrentState == HeroAnimState::Pivot ||
                                    m_CurrentState == HeroAnimState::Reload ||
                                    m_CurrentState == HeroAnimState::HitReaction ||
                                    m_CurrentState == HeroAnimState::JumpLoop);
            m_CustomAnimationTime += static_cast<double>(std::max(0.0f, deltaTime * animRate));
            poseSampled = m_CustomPlayerModel->SampleAnimationPose(animationIndex, m_CustomAnimationTime, isLooping, m_TargetClipPose);
        }

        if (poseSampled && m_TargetClipPose.Valid()) {
            m_CurrentBlendedPose = m_TargetClipPose;
            m_Inertializer.Apply(m_CurrentBlendedPose, deltaTime);

            // 1. Masked Upper-Body Reload Overlay (lower body continues walking/sprinting/idling)
            if (m_ReloadTimer > 0.0f && m_CustomReloadAnimationIndex < animCount) {
                const double elapsedReload = static_cast<double>(std::max(0.0f, m_ReloadDuration - m_ReloadTimer));
                AnimPose reloadPose;
                if (m_CustomPlayerModel->SampleAnimationPose(m_CustomReloadAnimationIndex, elapsedReload, false, reloadPose)) {
                    const float fadeIn = std::clamp((m_ReloadDuration - m_ReloadTimer) / 0.14f, 0.0f, 1.0f);
                    const float fadeOut = std::clamp(m_ReloadTimer / 0.16f, 0.0f, 1.0f);
                    BlendUpperBodyMasked(*m_CustomPlayerModel, m_BoneMap, m_CurrentBlendedPose, reloadPose, std::min(fadeIn, fadeOut));
                }
            }

            // 2. Multi-Bone Spine/Neck/Head Aim Offset (pitch + standing root-yaw-lock twist)
            if (!isFly && m_BoneMap.HasSpineChain()) {
                const float pitchSign = m_CustomPlayerModel->FacesPositiveZ() ? -1.0f : 1.0f;
                const float aimPitchRad = pitchSign * std::clamp(ToRadians(camera.GetPitch()), -0.65f, 0.65f) * 0.60f;
                const float standYawDelta = (!isMoving && isGrounded) ? normalizeDeg(m_TargetYaw - m_CharacterYaw) : 0.0f;
                const float aimYawRad = std::clamp(ToRadians(standYawDelta), -0.95f, 0.95f);
                ApplyMultiBoneAimOffset(*m_CustomPlayerModel, m_BoneMap, m_CurrentBlendedPose, aimPitchRad, aimYawRad, 1.0f);
            }

            // 3. Hit-Reaction Upper-Body Spring Deflection
            if (m_HitReactionTimer > 0.0f && m_BoneMap.HasSpineChain()) {
                const float hw = std::clamp(m_HitReactionTimer / 0.35f, 0.0f, 1.0f);
                const float env = std::sin(hw * PI);
                const Quat hitDelta = Quat::FromEuler(m_HitReactionPitch * env, 0.0f, m_HitReactionRoll * env);
                const int targetSpine = (m_BoneMap.Spine02 >= 0) ? m_BoneMap.Spine02 : m_BoneMap.Spine01;
                if (targetSpine >= 0) {
                    Model::SetPoseNodeRotation(m_CurrentBlendedPose, targetSpine,
                                               (Model::GetPoseNodeRotation(m_CurrentBlendedPose, targetSpine) * hitDelta).Normalized());
                }
            }

            // 4. Layered Weapon Arm Posing + Left-Hand Two-Bone Foregrip IK
            const Mat4 modelToWorld = ComputeCustomModelWorldTransform(playerBaseNow);
            const Mat4 worldToModel = modelToWorld.Inverse();
            if (m_WeaponVisible && m_CurrentBlendedPose.Valid() && !m_CustomPlayerModel->FacesPositiveZ()) {
                const float recoil = m_GunFireRecoilTimer * 0.40f + std::max(0.0f, m_RecoilSpringPos) * 0.35f;
                if (m_EquippedWeaponIndex != 2) {
                    Model::SetPoseNodeRotation(m_CurrentBlendedPose, m_NodeUpperArmR, Quat::FromEuler(-0.85f + recoil, -0.25f, 0.15f));
                    Model::SetPoseNodeRotation(m_CurrentBlendedPose, m_NodeLowerArmR, Quat::FromEuler(-0.95f - recoil * 0.45f, 0.0f, 0.0f));
                    Model::SetPoseNodeRotation(m_CurrentBlendedPose, m_NodeHandR,     Quat::FromEuler(-0.16f, 0.0f, 0.0f));
                } else {
                    Model::SetPoseNodeRotation(m_CurrentBlendedPose, m_NodeUpperArmR, Quat::FromEuler(-0.76f + recoil, -0.10f, 0.06f));
                    Model::SetPoseNodeRotation(m_CurrentBlendedPose, m_NodeLowerArmR, Quat::FromEuler(-0.80f - recoil * 0.40f, 0.0f, 0.0f));
                    Model::SetPoseNodeRotation(m_CurrentBlendedPose, m_NodeHandR,     Quat::FromEuler(-0.12f, 0.0f, 0.0f));
                }
            }
            if (m_WeaponVisible && m_ReloadTimer <= 0.0f && m_BoneMap.HasArmChainL()) {
                Vec3 foregripWorld;
                (void)ComputeWeaponMountTransform(camera, foregripWorld);
                const Vec3 foregripModel{
                    worldToModel.m[0] * foregripWorld.x + worldToModel.m[4] * foregripWorld.y + worldToModel.m[8]  * foregripWorld.z + worldToModel.m[12],
                    worldToModel.m[1] * foregripWorld.x + worldToModel.m[5] * foregripWorld.y + worldToModel.m[9]  * foregripWorld.z + worldToModel.m[13],
                    worldToModel.m[2] * foregripWorld.x + worldToModel.m[6] * foregripWorld.y + worldToModel.m[10] * foregripWorld.z + worldToModel.m[14]
                };
                const Vec3 elbowPoleModel = m_CustomPlayerModel->FacesPositiveZ()
                                                ? Vec3{-0.55f, -0.65f, -0.50f}
                                                : Vec3{0.55f, -0.65f, 0.50f};
                ApplyTwoBoneChainToPose(*m_CustomPlayerModel, m_CurrentBlendedPose,
                                        m_BoneMap.UpperArmL, m_BoneMap.LowerArmL, m_BoneMap.HandL,
                                        foregripModel, elbowPoleModel, 0.88f);
            }

            // 5. Jolt Raycast Foot IK & Pelvis Compensation
            if (m_EnableFootIK && isGrounded && !isFly && m_BoneMap.HasPelvis()) {
                const Vec3 kneePoleModel = m_CustomPlayerModel->FacesPositiveZ()
                                               ? Vec3{0.0f, 0.0f, 1.0f}
                                               : Vec3{0.0f, 0.0f, -1.0f};
                m_FootIKSolver.Apply(
                    *m_CustomPlayerModel, m_BoneMap, modelToWorld, physics, playerBaseNow.y, kneePoleModel,
                    [&camera, &playerBaseNow](float wx, float wz) {
                        return camera.GetGroundElevation(wx, wz, playerBaseNow.y);
                    },
                    deltaTime, 1.0f - m_JumpWeight, m_CurrentBlendedPose);
                m_LeftFootIKOffset = m_FootIKSolver.GetLeftFootOffset();
                m_RightFootIKOffset = m_FootIKSolver.GetRightFootOffset();
            }

            m_CustomPlayerModel->ApplyAnimationPose(m_CurrentBlendedPose);
        }
    }

    // Dynamic Velocity-Locked Stride Cadence (Zero Foot-Sliding / Zero Moonwalking)
    m_IdleTimer += deltaTime;
    float diff = normalizeDeg(m_TargetYaw - m_CharacterYaw);

    if (isMoving && isGrounded) {
        float speed = camera.GetMovementSpeed();
        // Stride length for one complete 2-step cycle (2 * PI radians of phase)
        // Walk: 2 * (0.36 + 0.32) = 1.36m. Sprint: 2 * (0.50 + 0.44) = 1.88m.
        float cycleStrideLen = std::lerp(1.36f, 1.88f, m_SprintWeight);
        float cadence = (cycleStrideLen > 0.01f) ? ((2.0f * PI * speed) / cycleStrideLen) : 7.5f;
        cadence = std::clamp(cadence, 4.0f, 22.0f);
        m_StrideTimer += deltaTime * cadence;
    } else if (!isMoving && isGrounded && !isFly && m_TurnStepActive) {
        // Step cadence while turning in place with feet
        m_StrideTimer += deltaTime * 5.5f;
        m_WalkWeight = std::min(m_WalkWeight + deltaTime * 6.0f, 0.85f);
    } else {
        // When stopping or flying, smoothly settle the planted feet to the nearest stride rest phase
        float targetStride = std::round(m_StrideTimer / PI) * PI;
        m_StrideTimer += (targetStride - m_StrideTimer) * std::min(deltaTime * 8.0f, 1.0f);
    }

    if (!isFly) {
        if (!isMoving && isGrounded) {
            if (m_TurnStepActive) {
                const float maxStep = 280.0f * std::max(0.0f, deltaTime);
                const float step = (std::abs(diff) <= maxStep) ? diff : (diff > 0.0f ? maxStep : -maxStep);
                m_CharacterYaw = normalizeDeg(m_CharacterYaw + step);
                if (std::abs(normalizeDeg(m_TargetYaw - m_CharacterYaw)) < 8.0f) {
                    m_TurnStepActive = false;
                }
            }
            m_RootYawLock = normalizeDeg(m_TargetYaw - m_CharacterYaw);
        } else {
            m_TurnStepActive = false;
            m_RootYawLock = 0.0f;
            const float turnSpeed = isSprinting ? 14.0f : 10.5f;
            m_CharacterYaw = normalizeDeg(m_CharacterYaw + diff * std::min(deltaTime * turnSpeed, 1.0f));
        }
    }

    if (m_CustomPlayerModel && m_CustomPlayerModel->SupportsMotoricaRetarget() && motionMatching && motionMatching->IsEnabled() && motionMatching->HasMotorica()) {
        m_MotoricaYawRad = motionMatching->GetMotoricaCharacterYawRad();
        m_HasActiveMotoricaYaw = true;
        float motoricaDeg = motionMatching->GetMotoricaCharacterYawDeg();
        while (motoricaDeg > 180.0f)  motoricaDeg -= 360.0f;
        while (motoricaDeg < -180.0f) motoricaDeg += 360.0f;
        m_CharacterYaw = motoricaDeg;
        m_TargetYaw = motoricaDeg;
    } else {
        m_HasActiveMotoricaYaw = false;
    }

    // Dynamic Turning Bank / Lean into Curves
    float targetBank = isFly ? 0.0f : (std::clamp(diff / 45.0f, -1.0f, 1.0f) * (isSprinting ? 0.14f : 0.06f));
    m_TurnLeanAngle += (targetBank - m_TurnLeanAngle) * std::min(deltaTime * 10.0f, 1.0f);

    // Sample MoCap Poses
    MoCapPose idlePose   = SampleMoCapIdle(m_IdleTimer);
    MoCapPose walkPose   = SampleMoCapWalk(m_StrideTimer);
    MoCapPose sprintPose = SampleMoCapSprint(m_StrideTimer);
    MoCapPose jumpPose   = SampleMoCapJump(m_JumpWeight, camera.GetVelocityY(), m_AirborneDuration);
    MoCapPose castPose   = SampleMoCapCast(m_CastRecoil, camera);

    // Multi-Layer Slerp Pose Blending
    MoCapPose locPose = MoCapPose::Slerp(idlePose, walkPose, m_WalkWeight);
    locPose = MoCapPose::Slerp(locPose, sprintPose, m_SprintWeight);
    locPose = MoCapPose::Slerp(locPose, jumpPose, m_JumpWeight);
    MoCapPose baseAnimPose = MoCapPose::Slerp(locPose, castPose, m_CastWeight);

    // Advanced Next-Gen Motion Matching & Spring Inertialization Override
    if (motionMatching && motionMatching->IsEnabled() && m_UseMotionMatching) {
        const Skeleton& skel = motionMatching->GetSkeleton();
        int pPelvis = skel.FindBoneIndex("Pelvis");
        int pSpine  = skel.FindBoneIndex("Spine");
        int pChest  = skel.FindBoneIndex("Chest");
        int pHead   = skel.FindBoneIndex("Head");
        int pArmL   = skel.FindBoneIndex("UpperArm_L");
        int pForeL  = skel.FindBoneIndex("LowerArm_L");
        int pHandL  = skel.FindBoneIndex("Hand_L");
        int pArmR   = skel.FindBoneIndex("UpperArm_R");
        int pForeR  = skel.FindBoneIndex("LowerArm_R");
        int pHandR  = skel.FindBoneIndex("Hand_R");
        int pThighL = skel.FindBoneIndex("Thigh_L");
        int pCalfL  = skel.FindBoneIndex("Calf_L");
        int pFootL  = skel.FindBoneIndex("Foot_L");
        int pThighR = skel.FindBoneIndex("Thigh_R");
        int pCalfR  = skel.FindBoneIndex("Calf_R");
        int pFootR  = skel.FindBoneIndex("Foot_R");

        MoCapPose mmPose = baseAnimPose;

        // Drive Pelvis root offset and rotation directly from Motion Matching with Spring Inertialization
        if (pPelvis >= 0 && pPelvis < static_cast<int>(skel.Bones.size())) {
            mmPose.RootOffset = skel.Bones[pPelvis].LocalTranslation;
            mmPose.RootOffset.y -= 0.95f; // Relative to default standing height
            mmPose.RootRot = skel.Bones[pPelvis].LocalRotation;
        }

        // Spine & Chest
        if (pSpine >= 0 && pSpine < static_cast<int>(skel.Bones.size())) mmPose.SpineRot = skel.Bones[pSpine].LocalRotation;
        if (pChest >= 0 && pChest < static_cast<int>(skel.Bones.size())) mmPose.ChestRot = skel.Bones[pChest].LocalRotation;
        if (pHead >= 0 && pHead < static_cast<int>(skel.Bones.size()))   mmPose.HeadRot  = skel.Bones[pHead].LocalRotation;

        // Lower-body legs driven 100% by Motion Matching database
        if (pThighL >= 0 && pThighL < static_cast<int>(skel.Bones.size())) mmPose.LeftHip   = skel.Bones[pThighL].LocalRotation;
        if (pCalfL >= 0 && pCalfL < static_cast<int>(skel.Bones.size()))   mmPose.LeftKnee  = skel.Bones[pCalfL].LocalRotation;
        if (pFootL >= 0 && pFootL < static_cast<int>(skel.Bones.size()))   mmPose.LeftAnkle = skel.Bones[pFootL].LocalRotation;

        if (pThighR >= 0 && pThighR < static_cast<int>(skel.Bones.size())) mmPose.RightHip  = skel.Bones[pThighR].LocalRotation;
        if (pCalfR >= 0 && pCalfR < static_cast<int>(skel.Bones.size()))   mmPose.RightKnee = skel.Bones[pCalfR].LocalRotation;
        if (pFootR >= 0 && pFootR < static_cast<int>(skel.Bones.size()))   mmPose.RightAnkle = skel.Bones[pFootR].LocalRotation;

        // Masked Upper Body: when aiming, shooting, or casting, retain tactical weapon stance
        if (m_WeaponVisible || isCasting) {
            mmPose.LeftClavicle  = baseAnimPose.LeftClavicle;
            mmPose.LeftArm       = baseAnimPose.LeftArm;
            mmPose.LeftForearm   = baseAnimPose.LeftForearm;
            mmPose.LeftHand      = baseAnimPose.LeftHand;
            mmPose.RightClavicle = baseAnimPose.RightClavicle;
            mmPose.RightArm      = baseAnimPose.RightArm;
            mmPose.RightForearm  = baseAnimPose.RightForearm;
            mmPose.RightHand     = baseAnimPose.RightHand;
        } else {
            if (pArmL >= 0 && pArmL < static_cast<int>(skel.Bones.size()))   mmPose.LeftArm      = skel.Bones[pArmL].LocalRotation;
            if (pForeL >= 0 && pForeL < static_cast<int>(skel.Bones.size()))  mmPose.LeftForearm  = skel.Bones[pForeL].LocalRotation;
            if (pHandL >= 0 && pHandL < static_cast<int>(skel.Bones.size()))   mmPose.LeftHand     = skel.Bones[pHandL].LocalRotation;
            if (pArmR >= 0 && pArmR < static_cast<int>(skel.Bones.size()))   mmPose.RightArm     = skel.Bones[pArmR].LocalRotation;
            if (pForeR >= 0 && pForeR < static_cast<int>(skel.Bones.size()))  mmPose.RightForearm = skel.Bones[pForeR].LocalRotation;
            if (pHandR >= 0 && pHandR < static_cast<int>(skel.Bones.size()))   mmPose.RightHand    = skel.Bones[pHandR].LocalRotation;
        }

        // Air-time jump blend
        if (!isGrounded || m_JumpWeight > 0.05f) {
            mmPose = MoCapPose::Slerp(mmPose, jumpPose, m_JumpWeight);
        }

        m_CurrentPose = mmPose;
    } else {
        m_CurrentPose = baseAnimPose;
    }

    // Dynamic Banking into Curves
    if (std::abs(m_TurnLeanAngle) > 0.005f) {
        m_CurrentPose.RootRot  = m_CurrentPose.RootRot * Quat::FromEuler(0.0f, 0.0f, m_TurnLeanAngle);
        m_CurrentPose.SpineRot = m_CurrentPose.SpineRot * Quat::FromEuler(0.0f, 0.0f, m_TurnLeanAngle * 0.5f);
    }

    Vec3 playerBase = camera.IsFlyMode() ? m_EditPreviewPosition : camera.GetPlayerPosition();
    float yawRad = ToRadians(m_CharacterYaw);
    Vec3 forward = {std::sin(yawRad), 0.0f, std::cos(yawRad)};
    Vec3 right = {std::cos(yawRad), 0.0f, -std::sin(yawRad)};

    // 1. Landing Impact Detection (Transition from Airborne to Grounded)
    if (justLanded && !isFly) {
        m_LandTimer = 0.30f; // 300ms critically-damped landing spring compression
        SurfaceMaterial landMat = camera.GetSurfaceMaterial(playerBase.x, playerBase.z, playerBase.y);
        if (audio) {
            audio->PlayLanding(playerBase, landMat, m_LastLandIntensity);
        }
        if (particles) {
            // Subtle realistic surface dust puff on normal jumps; shockwave ring reserved strictly for extreme high-altitude slams
            particles->SpawnFootstepPuff(playerBase, Vec3(0, 0, 0), m_LastLandIntensity > 0.65f, landMat);
            if (m_LastLandIntensity >= 1.38f) {
                particles->SpawnShockwaveRing(playerBase, Vec3(0, 1, 0), Vec4(0.85f, 0.88f, 0.95f, 0.45f));
            }
        }
    }
    if (!isFly) {
        m_WasGrounded = isGrounded;
    }

    // Asymmetric Fast-Attack / Smooth-Spring Landing Compression Recovery (Procedural Fallback Rig)
    if (m_LandTimer > 0.0f) {
        m_LandTimer = std::max(0.0f, m_LandTimer - deltaTime);
        const float u = std::clamp(1.0f - (m_LandTimer / 0.30f), 0.0f, 1.0f);
        const float s = std::sin(u * PI);
        const float comp = s * s * std::exp(-1.9f * u) * 2.0f * std::clamp(m_LastLandIntensity, 0.35f, 1.35f);
        m_CurrentPose.RootOffset.y -= comp * 0.075f;
        m_CurrentPose.LeftKnee  = m_CurrentPose.LeftKnee * Quat::FromEuler(comp * 0.32f, 0.0f, 0.0f);
        m_CurrentPose.RightKnee = m_CurrentPose.RightKnee * Quat::FromEuler(comp * 0.32f, 0.0f, 0.0f);
        m_CurrentPose.SpineRot  = m_CurrentPose.SpineRot * Quat::FromEuler(comp * 0.10f, 0.0f, 0.0f);
    }

    // 2. Biomechanical Heel-Strike Triggers:
    // When Motorica FootIK is driving the skeleton, emit footstep audio & dust on actual planted contacts;
    // otherwise fall back to procedural MoCap stride phase crossings.
    if (m_CustomPlayerModel && m_CustomPlayerModel->SupportsMotoricaRetarget() && motionMatching && motionMatching->IsEnabled() && motionMatching->HasMotorica()) {
        const bool lPlanted = isGrounded && !isFly && !motionMatching->IsTraversing() && motionMatching->IsLeftFootPlanted();
        const bool rPlanted = isGrounded && !isFly && !motionMatching->IsTraversing() && motionMatching->IsRightFootPlanted();
        const bool stepActive = isMoving || std::abs(motionMatching->GetMotoricaSmoothedYawRate()) > 0.35f;
        if (stepActive) {
            auto emitStep = [&](const char* boneName, bool isLeft, const Vec3& fallbackSideOffset) {
                Vec3 footPos = playerBase + fallbackSideOffset;
                if (m_CustomPlayerModel->IsVRMModel()) {
                    Mat4 vrmFootM{};
                    const char* vrmBone = isLeft ? "J_Bip_L_ToeBase" : "J_Bip_R_ToeBase";
                    if (m_CustomPlayerModel->GetBoneTransform(vrmBone, vrmFootM)) {
                        const Mat4 wm = ComputeCustomModelWorldTransform(playerBase) * vrmFootM;
                        footPos.x = wm.m[12];
                        footPos.z = wm.m[14];
                    }
                } else {
                    const auto& globals = motionMatching->GetMannyBoneGlobals();
                    auto it = globals.find(boneName);
                    if (it != globals.end()) {
                        const Mat4 rotM = Mat4::RotateY(m_MotoricaYawRad);
                        const Vec4 wp = rotM * Vec4(it->second.m[12], it->second.m[13], it->second.m[14], 1.0f);
                        footPos.x = playerBase.x + wp.x * m_CustomModelScale;
                        footPos.z = playerBase.z + wp.z * m_CustomModelScale;
                    }
                }
                footPos.y = camera.GetGroundElevation(footPos.x, footPos.z, playerBase.y);
                const SurfaceMaterial mat = camera.GetSurfaceMaterial(footPos.x, footPos.z, footPos.y);
                if (audio) audio->PlayFootstep(footPos, mat, isSprinting, isLeft);
                if (particles) particles->SpawnFootstepPuff(footPos, forward, isSprinting, mat);
            };
            if (lPlanted && !m_PrevMotoricaLeftPlanted)  emitStep("ball_l", true,  right * -0.14f);
            if (rPlanted && !m_PrevMotoricaRightPlanted) emitStep("ball_r", false, right *  0.14f);
        }
        m_PrevMotoricaLeftPlanted = lPlanted;
        m_PrevMotoricaRightPlanted = rPlanted;
    } else if (isMoving && isGrounded && !isFly) {
        m_PrevMotoricaLeftPlanted = false;
        m_PrevMotoricaRightPlanted = false;
        const float twoPi = 2.0f * PI;
        // Right foot heel-strike phase occurs at phi = 0.0 (or 2*PI)
        int prevCycleR = static_cast<int>(std::floor(m_LastStridePhase / twoPi));
        int currCycleR = static_cast<int>(std::floor(m_StrideTimer / twoPi));

        // Left foot heel-strike phase occurs at phi = 1.0 * PI
        int prevCycleL = static_cast<int>(std::floor((m_LastStridePhase - PI) / twoPi));
        int currCycleL = static_cast<int>(std::floor((m_StrideTimer - PI) / twoPi));

        float strideReach = std::lerp(0.35f, 0.58f, m_SprintWeight);

        if (currCycleR > prevCycleR) {
            Vec3 posR = playerBase + right * 0.16f + forward * strideReach;
            posR.y = camera.GetGroundElevation(posR.x, posR.z, playerBase.y);
            SurfaceMaterial matR = camera.GetSurfaceMaterial(posR.x, posR.z, posR.y);
            if (audio) {
                audio->PlayFootstep(posR, matR, isSprinting, false);
            }
            if (particles) {
                particles->SpawnFootstepPuff(posR, forward, isSprinting, matR);
            }
        }

        if (currCycleL > prevCycleL) {
            Vec3 posL = playerBase - right * 0.16f + forward * strideReach;
            posL.y = camera.GetGroundElevation(posL.x, posL.z, playerBase.y);
            SurfaceMaterial matL = camera.GetSurfaceMaterial(posL.x, posL.z, posL.y);
            if (audio) {
                audio->PlayFootstep(posL, matL, isSprinting, true);
            }
            if (particles) {
                particles->SpawnFootstepPuff(posL, forward, isSprinting, matL);
            }
        }
    } else {
        m_PrevMotoricaLeftPlanted = false;
        m_PrevMotoricaRightPlanted = false;
    }

    // Procedural Foot IK Raycasts for Ground Adaptation (when custom FBX Jolt Foot IK is inactive)
    const bool usingCustomFootIK = m_CustomPlayerModel && m_CustomPlayerModel->HasSkeletalAnimation() && m_BoneMap.HasPelvis();
    if (m_EnableFootIK && !usingCustomFootIK) {
        float strideLen = std::lerp(0.32f, 0.54f, m_SprintWeight) * m_WalkWeight;
        float zNominalL = std::sin(m_StrideTimer) * strideLen;
        float zNominalR = -std::sin(m_StrideTimer) * strideLen;

        Vec3 posL = playerBase - right * 0.16f + forward * zNominalL;
        Vec3 posR = playerBase + right * 0.16f + forward * zNominalR;

        float groundL = camera.GetGroundElevation(posL.x, posL.z, playerBase.y);
        float groundR = camera.GetGroundElevation(posR.x, posR.z, playerBase.y);

        float targetOffsetL = std::clamp(groundL - playerBase.y, -0.22f, 0.22f);
        float targetOffsetR = std::clamp(groundR - playerBase.y, -0.22f, 0.22f);

        m_LeftFootIKOffset  += (targetOffsetL - m_LeftFootIKOffset) * std::min(deltaTime * 16.0f, 1.0f);
        m_RightFootIKOffset += (targetOffsetR - m_RightFootIKOffset) * std::min(deltaTime * 16.0f, 1.0f);
    } else if (!usingCustomFootIK) {
        m_LeftFootIKOffset = 0.0f;
        m_RightFootIKOffset = 0.0f;
    }

    // Dynamic Multi-Segment Royal Cape Physics
    float baseCapeAngle = std::lerp(0.08f, 0.44f, m_SprintWeight);
    if (!isGrounded) baseCapeAngle = 0.52f;
    float windRipple = std::sin(m_IdleTimer * 5.2f) * 0.045f;

    m_CapeMidAngle += (baseCapeAngle + windRipple - m_CapeMidAngle) * std::min(deltaTime * 12.0f, 1.0f);
    m_CapeLowAngle += (m_CapeMidAngle * 1.35f + windRipple * 1.4f - m_CapeLowAngle) * std::min(deltaTime * 9.0f, 1.0f);

    m_PrevStateForInertializer = m_CurrentState;
    m_WasMovingPrev = isMoving;
    m_PrevSpeedForStop = isMoving ? camera.GetMovementSpeed() : 0.0f;
    if (isMoving && curMoveDir.LengthSquared() > 0.001f) {
        m_PrevMoveDirForPivot = curMoveDir.Normalized();
    }
    m_LastStridePhase = m_StrideTimer;
    m_WasGrounded = isGrounded;
}

// =============================================================================
// Helper for Drawing Anatomical Mannequin Limbs & Sockets
// =============================================================================
void CharacterModel::ApplyMaterial(MannequinMaterialType matType, int locMetallic, int locRoughness, int locAO, int locEmissive) {
    m_CapturedMaterial = matType;
    if (m_CaptureList != nullptr) return;
    switch (matType) {
        case MannequinMaterialType::WhiteArmor:
            if (m_TexWhiteArmor)   m_TexWhiteArmor->Bind(0);
            if (m_TexArmorNormal)  m_TexArmorNormal->Bind(1);
            if (locMetallic >= 0)  glUniform1f(locMetallic, 0.94f);
            if (locRoughness >= 0) glUniform1f(locRoughness, 0.24f);
            if (locAO >= 0)        glUniform1f(locAO, 1.0f);
            if (locEmissive >= 0)  glUniform1f(locEmissive, 0.0f);
            break;

        case MannequinMaterialType::DarkJoint:
            if (m_TexDarkJoint)    m_TexDarkJoint->Bind(0);
            if (m_TexJointNormal)  m_TexJointNormal->Bind(1);
            if (locMetallic >= 0)  glUniform1f(locMetallic, 0.85f);
            if (locRoughness >= 0) glUniform1f(locRoughness, 0.36f);
            if (locAO >= 0)        glUniform1f(locAO, 1.0f);
            if (locEmissive >= 0)  glUniform1f(locEmissive, 0.0f);
            break;

        case MannequinMaterialType::CyanGlow:
            if (m_TexCyanGlow)    m_TexCyanGlow->Bind(0);
            if (m_TexFlatNormal)  m_TexFlatNormal->Bind(1);
            if (locMetallic >= 0)  glUniform1f(locMetallic, 0.05f);
            if (locRoughness >= 0) glUniform1f(locRoughness, 0.10f);
            if (locAO >= 0)        glUniform1f(locAO, 1.0f);
            if (locEmissive >= 0)  glUniform1f(locEmissive, 4.5f);
            break;

        case MannequinMaterialType::CrimsonCape:
            if (m_TexCapeVelvet)  m_TexCapeVelvet->Bind(0);
            if (m_TexCapeNormal)  m_TexCapeNormal->Bind(1);
            if (locMetallic >= 0)  glUniform1f(locMetallic, 0.05f);
            if (locRoughness >= 0) glUniform1f(locRoughness, 0.80f);
            if (locAO >= 0)        glUniform1f(locAO, 1.0f);
            if (locEmissive >= 0)  glUniform1f(locEmissive, 0.0f);
            break;
    }
}

void CharacterModel::DrawLimb(const Mat4& transform, const Vec3& scale, int locModel,
                              int locMetallic, int locRoughness, int locAO, int locEmissive,
                              MannequinMaterialType matType, bool isSphere) {
    ApplyMaterial(matType, locMetallic, locRoughness, locAO, locEmissive);

    Mat4 m = transform * Mat4::Scale(scale);
    if (m_CaptureList != nullptr) {
        auto makePart = [&](CharacterPartPrimitive prim) {
            CharacterRenderPart part;
            part.Primitive = prim;
            part.WorldTransform = m;
            switch (matType) {
                case MannequinMaterialType::WhiteArmor:
                    part.AlbedoTex = m_TexWhiteArmor.get(); part.NormalTex = m_TexArmorNormal.get();
                    part.Metallic = 0.94f; part.Roughness = 0.24f; part.BaseColor = {0.92f, 0.94f, 0.96f};
                    break;
                case MannequinMaterialType::DarkJoint:
                    part.AlbedoTex = m_TexDarkJoint.get(); part.NormalTex = m_TexJointNormal.get();
                    part.Metallic = 0.85f; part.Roughness = 0.36f; part.BaseColor = {0.18f, 0.20f, 0.24f};
                    break;
                case MannequinMaterialType::CyanGlow:
                    part.AlbedoTex = m_TexCyanGlow.get(); part.NormalTex = m_TexFlatNormal.get();
                    part.Metallic = 0.05f; part.Roughness = 0.10f; part.Emissive = 4.5f; part.BaseColor = {0.12f, 0.92f, 1.0f};
                    break;
                case MannequinMaterialType::CrimsonCape:
                    part.AlbedoTex = m_TexCapeVelvet.get(); part.NormalTex = m_TexCapeNormal.get();
                    part.Metallic = 0.05f; part.Roughness = 0.80f; part.BaseColor = {0.72f, 0.10f, 0.14f};
                    break;
            }
            return part;
        };
        m_CaptureList->push_back(makePart(isSphere ? CharacterPartPrimitive::Sphere : CharacterPartPrimitive::Cylinder));
        return;
    }
    glUniformMatrix4fv(locModel, 1, GL_FALSE, m.Data());

    if (isSphere) {
        if (m_SphereVAO == 0) return;
        glBindVertexArray(m_SphereVAO);
        glDrawArrays(GL_TRIANGLES, 0, m_SphereVertexCount);
    } else {
        if (m_CylinderVAO == 0) return;
        glBindVertexArray(m_CylinderVAO);
        glDrawArrays(GL_TRIANGLES, 0, m_CylinderVertexCount);
    }
}

void CharacterModel::DrawBox(const Mat4& transform, const Vec3& scale, int locModel,
                             int locMetallic, int locRoughness, int locAO, int locEmissive,
                             MannequinMaterialType matType) {
    if (m_CaptureList != nullptr) {
        DrawLimb(transform, scale, locModel, locMetallic, locRoughness, locAO, locEmissive, matType, false);
        m_CaptureList->back().Primitive = CharacterPartPrimitive::Box;
        return;
    }
    ApplyMaterial(matType, locMetallic, locRoughness, locAO, locEmissive);

    Mat4 m = transform * Mat4::Scale(scale);
    glUniformMatrix4fv(locModel, 1, GL_FALSE, m.Data());

    if (m_BoxVAO == 0) return;
    glBindVertexArray(m_BoxVAO);
    glDrawArrays(GL_TRIANGLES, 0, m_BoxVertexCount);
}

void CharacterModel::DrawMeshPart(const std::shared_ptr<Model>& model, const Mat4& transform,
                                  int locModel, int locMetallic, int locRoughness, int locAO, int locEmissive,
                                  MannequinMaterialType matType) {
    if (!model || !model->IsLoaded()) return;
    if (m_CaptureList != nullptr) {
        DrawLimb(transform, {1.0f, 1.0f, 1.0f}, locModel, locMetallic, locRoughness, locAO, locEmissive, matType, false);
        m_CaptureList->back().Primitive = CharacterPartPrimitive::ModelAsset;
        m_CaptureList->back().MeshModel = model.get();
        return;
    }
    ApplyMaterial(matType, locMetallic, locRoughness, locAO, locEmissive);
    // UE mannequin chunks are authored around local joint origins, so apply
    // the articulated joint transform directly to each mesh.
    glUniformMatrix4fv(locModel, 1, GL_FALSE, transform.Data());
    model->Draw();
}

void CharacterModel::RenderEquippedWeapon(unsigned int shaderProgram, int locModel,
                                          int locMetallic, int locRoughness, int locAO, int locEmissive,
                                          int locUseTriplanar, const Camera3D& camera) {
    if (!m_WeaponVisible) return;
    EnsureEquippedWeaponLoaded();

    std::shared_ptr<Model> currentWeapon = nullptr;
    Mat4 weaponSocket = Mat4::Identity();
    Vec3 localMuzzle = {0.0f, 0.0f, 0.0f};

    Vec3 foregripWorldUnused;
    Mat4 weaponBasis = ComputeWeaponMountTransform(camera, foregripWorldUnused);
    Vec3 gripPos{weaponBasis.m[12], weaponBasis.m[13], weaponBasis.m[14]};
    (void)gripPos;

    if (!m_LoadedWeapons.empty() && m_EquippedWeaponIndex >= 0 && m_EquippedWeaponIndex < static_cast<int>(m_LoadedWeapons.size())) {
        const auto& lw = m_LoadedWeapons[m_EquippedWeaponIndex];
        currentWeapon = lw.ModelAsset;
        weaponSocket = weaponBasis * Mat4::RotateX(ToRadians(lw.Def.RotationDeg.x))
                                   * Mat4::RotateY(ToRadians(lw.Def.RotationDeg.y))
                                   * Mat4::RotateZ(ToRadians(lw.Def.RotationDeg.z))
                                   * Mat4::Translation(lw.Def.Offset)
                                   * Mat4::Scale(lw.Def.Scale);
        localMuzzle = lw.Def.LocalMuzzle;
    } else {
        switch (m_EquippedWeaponIndex) {
            case 0: // AR-7 Vanguard Assault Rifle (0.90m, barrel along -Y, mag along -Z)
                currentWeapon = m_WeaponAR7;
                weaponSocket = weaponBasis * Mat4::RotateX(ToRadians(-90.0f))
                                           * Mat4::Translation({ 0.0f, 0.04f, 0.03f });
                localMuzzle = { 0.0f, -0.545f, 0.035f };
                break;
            case 1: // SG-12 Breacher Combat Shotgun (1.11m, barrel along -Y, mag along -Z)
                currentWeapon = m_WeaponSG12;
                weaponSocket = weaponBasis * Mat4::RotateX(ToRadians(-90.0f))
                                           * Mat4::Translation({ 0.0f, 0.05f, 0.03f });
                localMuzzle = { 0.0f, -0.672f, 0.021f };
                break;
            case 2: // M9 Tactical Service Pistol (0.22m, barrel along +X, slide along +Y)
                currentWeapon = m_WeaponPistol;
                weaponSocket = weaponBasis * Mat4::RotateY(ToRadians(-90.0f))
                                           * Mat4::Translation({ 0.02f, 0.01f, 0.0f })
                                           * Mat4::Scale({ 1.15f, 1.15f, 1.15f });
                localMuzzle = { 0.173f, 0.015f, 0.0f };
                break;
            case 3: // 7.62 Bolt-Action Sniper Rifle (1.28m, barrel along +X, scope along +Y)
            default:
                currentWeapon = m_WeaponSniper;
                weaponSocket = weaponBasis * Mat4::RotateY(ToRadians(-90.0f))
                                           * Mat4::Translation({ -0.16f, 0.01f, 0.0f })
                                           * Mat4::Scale({ 1.0f, 1.0f, 1.0f });
                localMuzzle = { 1.160f, 0.015f, 0.0f };
                break;
        }
    }

    Vec4 worldMuzzle = weaponSocket * Vec4(localMuzzle.x, localMuzzle.y, localMuzzle.z, 1.0f);
    m_LastMuzzlePosition = {worldMuzzle.x, worldMuzzle.y, worldMuzzle.z};
    m_LastRightHandTransform = weaponBasis;

    if (currentWeapon && currentWeapon->IsLoaded()) {
        if (m_CaptureList != nullptr) {
            CharacterRenderPart part;
            part.Primitive = CharacterPartPrimitive::ModelAsset;
            part.WorldTransform = weaponSocket;
            part.MeshModel = currentWeapon.get();
            part.AlbedoTex = currentWeapon->GetAlbedoMap();
            part.NormalTex = currentWeapon->GetNormalMap();
            part.ArmTex = currentWeapon->GetRoughnessMap();
            part.Metallic = 0.85f;
            part.Roughness = 0.35f;
            part.AO = 1.0f;
            part.Emissive = 0.0f;
            m_CaptureList->push_back(part);
            return;
        }
        glUniformMatrix4fv(locModel, 1, GL_FALSE, weaponSocket.Data());
        if (locUseTriplanar >= 0) glUniform1i(locUseTriplanar, 0);
        if (locMetallic >= 0) glUniform1f(locMetallic, 0.85f);
        if (locRoughness >= 0) glUniform1f(locRoughness, 0.35f);
        if (locAO >= 0) glUniform1f(locAO, 1.0f);
        if (locEmissive >= 0) glUniform1f(locEmissive, 0.0f);

        currentWeapon->BindCustomTextures();
        currentWeapon->Draw(shaderProgram);

        glBindVertexArray(0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

// =============================================================================
// Render Function: Sleek Anatomical Mannequin
// =============================================================================
void CharacterModel::Render(unsigned int shaderProgram, int locModel, int locMetallic, int locRoughness,
                            int locAO, int locEmissive, int locUseTriplanar, const Camera3D& camera) {
    if (camera.IsCutsceneFovOverride()) return;
    const bool isShadowPass = (locMetallic < 0 && locRoughness < 0);
    // In first-person view — or when 3rd-person anti-clipping spring-arm compresses tightly
    // against a corridor wall (< 0.72m) — hide player body from the main camera so the inside
    // of the helmet/torso NEVER blocks the player's view, while still casting realistic shadows!
    const bool compressedTooClose = camera.IsThirdPerson() && !camera.IsFlyMode() && camera.GetCurrentArmLength() < 0.72f;
    if ((!camera.IsThirdPerson() && !camera.IsFlyMode()) || compressedTooClose) {
        if (!isShadowPass) {
            return;
        }
    }

    {
        static bool s_LoggedRenderEntry = false;
        if (!s_LoggedRenderEntry) {
            s_LoggedRenderEntry = true;
            std::cout << "[HELA RENDER ENTRY] thirdPerson=" << (camera.IsThirdPerson() ? 1 : 0)
                      << " fly=" << (camera.IsFlyMode() ? 1 : 0)
                      << " meshMode=" << static_cast<int>(m_MeshMode)
                      << " fallback=" << (m_EMMFallbackActive ? 1 : 0)
                      << " modelLoaded=" << ((m_CustomPlayerModel && m_CustomPlayerModel->IsLoaded()) ? 1 : 0)
                      << " isEMM=" << ((m_CustomPlayerModel && m_CustomPlayerModel->IsEMMModel()) ? 1 : 0)
                      << std::endl;
        }
    }

    Vec3 playerPos = camera.IsFlyMode() ? m_EditPreviewPosition : camera.GetPlayerPosition();
    float yaw = camera.GetYaw();

    if (locUseTriplanar >= 0) glUniform1f(locUseTriplanar, 0.0f);

    // Dynamic crouching when absorbing foot height differences
    float avgIKOffset = (m_LeftFootIKOffset + m_RightFootIKOffset) * 0.5f;
    float crouchShift = std::clamp(avgIKOffset * 0.35f, -0.15f, 0.15f);

    // Player Root Coordinate Frame (Facing Camera Look Yaw + MoCap Root Offset)
    Vec3 rootPos = {
        playerPos.x + m_CurrentPose.RootOffset.x,
        playerPos.y + m_CurrentPose.RootOffset.y + crouchShift,
        playerPos.z + m_CurrentPose.RootOffset.z
    };

    Mat4 root = Mat4::Translation(rootPos) *
                Mat4::RotateY(ToRadians(m_CharacterYaw)) *
                m_CurrentPose.RootRot.ToMat4();

    if (!m_EMMFallbackActive && m_MeshMode == CharacterMeshMode::CustomPlayerModel && m_CustomPlayerModel && m_CustomPlayerModel->IsLoaded()) {
        const Mat4 modelMat = ComputeCustomModelWorldTransform(playerPos);

        if (m_CaptureList != nullptr) {
            CharacterRenderPart part;
            part.Primitive = CharacterPartPrimitive::ModelAsset;
            part.WorldTransform = modelMat;
            part.MeshModel = m_CustomPlayerModel.get();
            part.UseSkinning = true;
            if (m_CustomPlayerModel->HasCustomTextures()) {
                const bool multiMaterial = m_CustomPlayerModel->GetSubmeshes().size() > 1;
                part.AlbedoTex = multiMaterial ? nullptr : m_CustomPlayerModel->GetAlbedoMap();
                part.NormalTex = multiMaterial ? nullptr : m_CustomPlayerModel->GetNormalMap();
                part.ArmTex = multiMaterial ? nullptr : m_CustomPlayerModel->GetRoughnessMap();
                part.Metallic = 0.0f;
                part.Roughness = m_CustomPlayerModel->IsVRMModel() ? 0.72f : 0.5f;
            } else {
                part.AlbedoTex = m_TexWhiteArmor.get();
                part.NormalTex = m_TexArmorNormal.get();
                part.Metallic = m_CustomPlayerModel->FacesPositiveZ() ? 0.22f : 0.94f;
                part.Roughness = m_CustomPlayerModel->FacesPositiveZ() ? 0.32f : 0.24f;
            }
            m_CaptureList->push_back(part);
            RenderEquippedWeapon(shaderProgram, locModel, locMetallic, locRoughness, locAO, locEmissive, locUseTriplanar, camera);
            return;
        }

        if (m_CustomPlayerModel->HasCustomTextures()) {
            m_CustomPlayerModel->BindCustomTextures();
            const bool isMannyEMM = m_CustomPlayerModel->IsEMMModel();
            const GLint locBaseColor = (shaderProgram != 0) ? glGetUniformLocation(shaderProgram, "uBaseColor") : -1;
            if (locBaseColor >= 0) {
                if (isMannyEMM) glUniform3f(locBaseColor, 1.04f, 1.05f, 1.08f);
                else glUniform3f(locBaseColor, 1.0f, 1.0f, 1.0f);
            }
            const GLint locEmissiveColor = (shaderProgram != 0) ? glGetUniformLocation(shaderProgram, "uEmissiveColor") : -1;
            if (locEmissiveColor >= 0) glUniform3f(locEmissiveColor, 0.0f, 0.0f, 0.0f);
            const GLint locUVScale = (shaderProgram != 0) ? glGetUniformLocation(shaderProgram, "uUVScale") : -1;
            if (locUVScale >= 0) glUniform2f(locUVScale, 1.0f, 1.0f);
            if (locUseTriplanar >= 0) glUniform1f(locUseTriplanar, 0.0f);
            if (locMetallic >= 0) glUniform1f(locMetallic, isMannyEMM ? 0.35f : 0.0f);
            if (locRoughness >= 0) glUniform1f(locRoughness, m_CustomPlayerModel->IsVRMModel() ? 0.72f : (isMannyEMM ? 0.28f : 0.5f));
            if (locAO >= 0) glUniform1f(locAO, 1.0f);
            if (locEmissive >= 0) glUniform1f(locEmissive, 0.0f);
        } else {
            ApplyMaterial(MannequinMaterialType::WhiteArmor, locMetallic, locRoughness, locAO, locEmissive);
            if (m_CustomPlayerModel->FacesPositiveZ()) {
                if (auto defWhite = Texture2D::GetDefaultWhite()) defWhite->Bind(0);
                if (auto defNorm = Texture2D::GetDefaultFlatNormal()) defNorm->Bind(1);
                if (locMetallic >= 0) glUniform1f(locMetallic, 0.22f);
                if (locRoughness >= 0) glUniform1f(locRoughness, 0.32f);
            }
        }
        const GLint locAnimeStyle = (shaderProgram != 0) ? glGetUniformLocation(shaderProgram, "uAnimeStyle") : -1;
        if (locAnimeStyle >= 0) glUniform1f(locAnimeStyle, m_CustomPlayerModel->IsVRMModel() ? 1.0f : 0.0f);
        glUniformMatrix4fv(locModel, 1, GL_FALSE, modelMat.Data());
        m_CustomPlayerModel->Draw(shaderProgram);
        if (locAnimeStyle >= 0) glUniform1f(locAnimeStyle, 0.0f);
        {
            static bool s_LoggedEmmDraw = false;
            if (!s_LoggedEmmDraw) {
                s_LoggedEmmDraw = true;
                const AABB& bb = m_CustomPlayerModel->GetBounds();
                std::ostringstream oss;
                const Vec4 headWorld = modelMat * Vec4(0.0f, 1.5f, 0.0f, 1.0f);
                const Vec4 feetWorld = modelMat * Vec4(0.0f, 0.0f, 0.0f, 1.0f);
                const Mat4 viewM = camera.GetViewMatrix();
                const Mat4 projM = camera.GetProjectionMatrix(1296.0f / 759.0f);
                auto projectNdc = [&](const Vec4& world, Vec4& out) {
                    out = projM * (viewM * world);
                    if (out.w != 0.0f) { out.x /= out.w; out.y /= out.w; out.z /= out.w; }
                };
                Vec4 headNdc{}, feetNdc{};
                projectNdc(headWorld, headNdc);
                projectNdc(feetWorld, feetNdc);
                oss << " root=(" << playerPos.x << "," << playerPos.y << "," << playerPos.z
                    << ") yawDeg=" << (m_HasActiveMotoricaYaw ? (m_MotoricaYawRad * 57.29578f) : (m_CharacterYaw + 180.0f))
                    << " scale=" << m_CustomModelScale
                    << " boundsY=[" << bb.min.y << "," << bb.max.y << "]"
                    << " headNDC=(" << headNdc.x << "," << headNdc.y << "," << headNdc.z << ")"
                    << " feetNDC=(" << feetNdc.x << "," << feetNdc.y << "," << feetNdc.z << ")"
                    << " fallback=" << (m_EMMFallbackActive ? 1 : 0);
                std::cout << "[HELA EMM DRAW] " << oss.str() << std::endl;
            }
        }
        glBindVertexArray(0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);

        // Attach & Render Equipped Ballistic Weapon
        RenderEquippedWeapon(shaderProgram, locModel, locMetallic, locRoughness, locAO, locEmissive, locUseTriplanar, camera);
        return;
    }

    // Check if user selected the Real Photoreal Imported 3D Mannequin (.OBJ)
    if (m_MeshMode == CharacterMeshMode::PhotorealImportedMannequin) {
        if (!m_ImportedMannequin) {
            m_ImportedMannequin = ModelManager::GetOrLoadModel("assets/models/mannequin.obj");
        }
        if (m_ImportedMannequin && m_ImportedMannequin->IsLoaded()) {
            // Natural height alignment and scale for standing mannequin mesh
            Mat4 modelMat = root * Mat4::Translation({0.0f, -0.02f, 0.0f}) * Mat4::Scale({1.0f, 1.0f, 1.0f});
            DrawMeshPart(m_ImportedMannequin, modelMat, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);

            if (m_ShowCape) {
                Mat4 capeTop = root * Mat4::Translation({0.0f, 1.40f, -0.12f}) *
                               Mat4::RotateX(0.12f + m_CapeMidAngle * 0.4f);
                DrawBox(capeTop * Mat4::Translation({0.0f, -0.15f, 0.0f}), {0.44f, 0.30f, 0.024f},
                        locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CrimsonCape);

                Mat4 capeMid = capeTop * Mat4::Translation({0.0f, -0.30f, 0.0f}) *
                               Mat4::RotateX(m_CapeMidAngle * 0.6f);
                DrawBox(capeMid * Mat4::Translation({0.0f, -0.16f, 0.0f}), {0.48f, 0.32f, 0.022f},
                        locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CrimsonCape);

                Mat4 capeLow = capeMid * Mat4::Translation({0.0f, -0.32f, 0.0f}) *
                               Mat4::RotateX(m_CapeLowAngle * 0.7f);
                DrawBox(capeLow * Mat4::Translation({0.0f, -0.16f, 0.0f}), {0.52f, 0.32f, 0.020f},
                        locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CrimsonCape);
            }

            if (m_CaptureList == nullptr) {
                glBindVertexArray(0);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, 0);
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, 0);
            }

            Mat4 handSocket = root * Mat4::Translation({0.28f, 0.95f, -0.15f});
            m_LastRightHandTransform = handSocket;
            RenderEquippedWeapon(shaderProgram, locModel, locMetallic, locRoughness, locAO, locEmissive, locUseTriplanar, camera);
            return;
        }
    }

    // -------------------------------------------------------------------------
    // 1. Pelvis Core & Mechanical Hip Belt (UE4 SK_Mannequin Pelvis)
    // -------------------------------------------------------------------------
    Mat4 pelvisMat = root * Mat4::Translation({0.0f, 0.9757f, 0.0019f});
    if (m_UseHighPolyMeshes && m_MeshPelvis && m_MeshPelvis->IsLoaded()) {
        DrawMeshPart(m_MeshPelvis, pelvisMat, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
        // Cyan hip accent notches
        DrawLimb(pelvisMat * Mat4::Translation({-0.16f, 0.0f, 0.08f}), {0.035f, 0.03f, 0.035f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
        DrawLimb(pelvisMat * Mat4::Translation({ 0.16f, 0.0f, 0.08f}), {0.035f, 0.03f, 0.035f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
    } else {
        DrawLimb(pelvisMat, {0.34f, 0.16f, 0.22f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, true);
        DrawLimb(pelvisMat, {0.35f, 0.06f, 0.23f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, false);
        DrawLimb(pelvisMat * Mat4::Translation({-0.16f, 0.0f, 0.08f}), {0.035f, 0.03f, 0.035f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
        DrawLimb(pelvisMat * Mat4::Translation({ 0.16f, 0.0f, 0.08f}), {0.035f, 0.03f, 0.035f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
    }

    // -------------------------------------------------------------------------
    // 2. Lumbar Spine & Segmented Abdominal Core
    // -------------------------------------------------------------------------
    Mat4 spineMat = pelvisMat * Mat4::Translation({0.0f, 0.1328f, -0.0081f}) * m_CurrentPose.SpineRot.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshSpine && m_MeshSpine->IsLoaded()) {
        DrawMeshPart(m_MeshSpine, spineMat, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        DrawLimb(spineMat * Mat4::Translation({0.0f, 0.04f, 0.0f}), {0.24f, 0.06f, 0.18f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, false);
        DrawLimb(spineMat * Mat4::Translation({0.0f, 0.11f, 0.0f}), {0.26f, 0.06f, 0.19f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, false);
        DrawLimb(spineMat * Mat4::Translation({0.0f, 0.075f, 0.065f}), {0.18f, 0.09f, 0.06f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor, true);
    }

    // -------------------------------------------------------------------------
    // 3. Thoracic Ribcage & Sculpted Pectoral Cuirass (UE4 SK_Mannequin Chest)
    // -------------------------------------------------------------------------
    Mat4 chestMat = spineMat * Mat4::Translation({0.0f, 0.1746f, 0.0254f}) * m_CurrentPose.ChestRot.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshChest && m_MeshChest->IsLoaded()) {
        DrawMeshPart(m_MeshChest, chestMat, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);

        // Iconic Glowing Circular Chest Power Core (Center Sternum)
        DrawLimb(chestMat * Mat4::Translation({0.0f, 0.11f, 0.155f}), {0.09f, 0.09f, 0.022f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, true);
        DrawLimb(chestMat * Mat4::Translation({0.0f, 0.11f, 0.166f}), {0.06f, 0.06f, 0.016f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);

        // Dual Glowing Cyan Ribcage Accent Conduits
        DrawLimb(chestMat * Mat4::Translation({-0.125f, 0.08f, 0.10f}), {0.035f, 0.025f, 0.035f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
        DrawLimb(chestMat * Mat4::Translation({ 0.125f, 0.08f, 0.10f}), {0.035f, 0.025f, 0.035f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
    } else {
        DrawLimb(chestMat * Mat4::Translation({0.0f, 0.10f, 0.01f}), {0.42f, 0.28f, 0.24f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor, true);
        DrawLimb(chestMat * Mat4::Translation({0.0f, 0.10f, -0.09f}), {0.12f, 0.26f, 0.08f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, false);
        DrawLimb(chestMat * Mat4::Translation({-0.12f, 0.08f, 0.09f}), {0.04f, 0.025f, 0.04f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
        DrawLimb(chestMat * Mat4::Translation({ 0.12f, 0.08f, 0.09f}), {0.04f, 0.025f, 0.04f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
        DrawLimb(chestMat * Mat4::Translation({0.0f, 0.12f, 0.122f}), {0.10f, 0.10f, 0.024f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, true);
        DrawLimb(chestMat * Mat4::Translation({0.0f, 0.12f, 0.134f}), {0.065f, 0.065f, 0.018f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);

        if (!m_ShowCape) {
            DrawLimb(chestMat * Mat4::Translation({0.0f, 0.14f, -0.10f}), {0.36f, 0.18f, 0.05f},
                     locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor, true);
            DrawLimb(chestMat * Mat4::Translation({0.0f, 0.10f, -0.118f}), {0.024f, 0.24f, 0.024f},
                     locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
            DrawLimb(chestMat * Mat4::Translation({-0.09f, 0.02f, -0.105f}), {0.05f, 0.06f, 0.04f},
                     locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, false);
            DrawLimb(chestMat * Mat4::Translation({ 0.09f, 0.02f, -0.105f}), {0.05f, 0.06f, 0.04f},
                     locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, false);
        }
    }

    // -------------------------------------------------------------------------
    // 4. Cervical Neck & Sculpted Aerodynamic Helmet (UE4 SK_Mannequin Head)
    // -------------------------------------------------------------------------
    float pitchClamp = std::clamp(camera.GetPitch() * 0.45f, -30.0f, 30.0f);
    Mat4 neckMat = chestMat * Mat4::Translation({0.0f, 0.2635f, 0.0521f});
    Mat4 headMat = neckMat * m_CurrentPose.HeadRot.ToMat4() * Mat4::RotateX(ToRadians(pitchClamp));

    if (m_UseHighPolyMeshes && m_MeshHead && m_MeshHead->IsLoaded()) {
        DrawMeshPart(m_MeshHead, headMat, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
        // Sleek Cyan Visor Slot (High Dynamic Range Emissive Neon!)
        DrawLimb(headMat * Mat4::Translation({0.0f, 0.088f, 0.096f}), {0.14f, 0.022f, 0.022f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
    } else {
        DrawLimb(neckMat, {0.13f, 0.09f, 0.13f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, false);
        DrawLimb(headMat, {0.24f, 0.26f, 0.25f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, true);
        DrawLimb(headMat * Mat4::Translation({0.0f, -0.07f, 0.02f}), {0.18f, 0.12f, 0.18f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor, true);
        DrawLimb(headMat * Mat4::Translation({0.0f, 0.02f, 0.115f}), {0.20f, 0.055f, 0.035f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint, false);
        DrawLimb(headMat * Mat4::Translation({0.0f, 0.02f, 0.130f}), {0.17f, 0.032f, 0.032f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
    }

    // -------------------------------------------------------------------------
    // 5. Left Arm Articulation (Shoulder -> Bicep -> Elbow -> Forearm -> Hand)
    // -------------------------------------------------------------------------
    Mat4 clavicleMatL = chestMat * Mat4::Translation({-0.2667f, 0.2157f, 0.0966f}) * m_CurrentPose.LeftClavicle.ToMat4();
    Mat4 shoulderL = clavicleMatL * m_CurrentPose.LeftArm.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshUpperArmL && m_MeshUpperArmL->IsLoaded()) {
        DrawMeshPart(m_MeshUpperArmL, shoulderL, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        Mat4 clavicleL = chestMat * Mat4::Translation({-0.18f, 0.22f, 0.0f}) * m_CurrentPose.LeftClavicle.ToMat4();
        DrawLimb(clavicleL, {0.12f, 0.12f, 0.12f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        DrawLimb(shoulderL, {0.16f, 0.16f, 0.16f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, true);
        DrawLimb(shoulderL * Mat4::Translation({-0.07f, 0.0f, 0.0f}), {0.03f, 0.09f, 0.09f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
        Mat4 upperArmL = shoulderL * Mat4::Translation({0.0f, -0.13f, 0.0f});
        DrawLimb(upperArmL, {0.11f, 0.22f, 0.11f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 elbowL = shoulderL * Mat4::Translation({-0.1490f, -0.1541f, -0.0284f}) * m_CurrentPose.LeftForearm.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshLowerArmL && m_MeshLowerArmL->IsLoaded()) {
        DrawMeshPart(m_MeshLowerArmL, elbowL, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        DrawLimb(elbowL, {0.09f, 0.09f, 0.09f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        Mat4 foreArmL = elbowL * Mat4::Translation({0.0f, -0.13f, 0.0f});
        DrawLimb(foreArmL, {0.095f, 0.22f, 0.095f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 handL = elbowL * Mat4::Translation({-0.2608f, -0.2342f, -0.1467f}) * m_CurrentPose.LeftHand.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshHandL && m_MeshHandL->IsLoaded()) {
        DrawMeshPart(m_MeshHandL, handL, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint);
    } else {
        DrawLimb(handL, {0.075f, 0.10f, 0.09f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
    }

    // -------------------------------------------------------------------------
    // 6. Right Arm Articulation (Walk Swing + Arcane Spell Conduit Stance)
    // -------------------------------------------------------------------------
    Mat4 clavicleMatR = chestMat * Mat4::Translation({0.2667f, 0.2157f, 0.0966f}) * m_CurrentPose.RightClavicle.ToMat4();
    Mat4 shoulderR = clavicleMatR * m_CurrentPose.RightArm.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshUpperArmR && m_MeshUpperArmR->IsLoaded()) {
        DrawMeshPart(m_MeshUpperArmR, shoulderR, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        Mat4 clavicleR = chestMat * Mat4::Translation({ 0.18f, 0.22f, 0.0f}) * m_CurrentPose.RightClavicle.ToMat4();
        DrawLimb(clavicleR, {0.12f, 0.12f, 0.12f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        DrawLimb(shoulderR, {0.16f, 0.16f, 0.16f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, true);
        DrawLimb(shoulderR * Mat4::Translation({ 0.07f, 0.0f, 0.0f}), {0.03f, 0.09f, 0.09f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, true);
        Mat4 upperArmR = shoulderR * Mat4::Translation({0.0f, -0.13f, 0.0f});
        DrawLimb(upperArmR, {0.11f, 0.22f, 0.11f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 elbowR = shoulderR * Mat4::Translation({0.1490f, -0.1541f, -0.0284f}) * m_CurrentPose.RightForearm.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshLowerArmR && m_MeshLowerArmR->IsLoaded()) {
        DrawMeshPart(m_MeshLowerArmR, elbowR, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        DrawLimb(elbowR, {0.09f, 0.09f, 0.09f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        Mat4 foreArmR = elbowR * Mat4::Translation({0.0f, -0.13f, 0.0f});
        DrawLimb(foreArmR, {0.095f, 0.22f, 0.095f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 handR = elbowR * Mat4::Translation({0.2608f, -0.2342f, -0.1467f}) * m_CurrentPose.RightHand.ToMat4();
    if (m_UseHighPolyMeshes && m_MeshHandR && m_MeshHandR->IsLoaded()) {
        DrawMeshPart(m_MeshHandR, handR, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint);
    } else {
        DrawLimb(handR, {0.075f, 0.10f, 0.09f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
    }

    m_LastRightHandTransform = handR;
    RenderEquippedWeapon(shaderProgram, locModel, locMetallic, locRoughness, locAO, locEmissive, locUseTriplanar, camera);

    // -------------------------------------------------------------------------
    // 7. Left Leg Articulation (Hip -> Thigh -> Patella -> Shin -> Ankle -> Boot)
    // -------------------------------------------------------------------------
    const float L1 = 0.3537f;
    const float L2 = 0.4570f;

    Mat4 hipSocketL = pelvisMat * Mat4::Translation({-0.1114f, -0.0400f, -0.0023f});
    TwoBoneIKResult ikL = SolveTwoBoneIK(0.9357f, 0.1301f + m_LeftFootIKOffset, 0.0f, L1, L2);
    Mat4 hipL = hipSocketL * m_CurrentPose.LeftHip.ToMat4();
    if (m_EnableFootIK && std::abs(m_LeftFootIKOffset) > 0.015f && ikL.Solved) {
        hipL = hipL * Mat4::RotateX(ikL.HipPitch * 0.45f);
    }

    if (m_UseHighPolyMeshes && m_MeshThighL && m_MeshThighL->IsLoaded()) {
        DrawMeshPart(m_MeshThighL, hipL, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        DrawLimb(hipSocketL, {0.12f, 0.12f, 0.12f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        Mat4 thighL = hipL * Mat4::Translation({0.0f, -0.22f, 0.0f});
        DrawLimb(thighL, {0.15f, L1, 0.15f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 kneeL = hipL * Mat4::Translation({-0.0327f, -0.3515f, 0.0225f}) * m_CurrentPose.LeftKnee.ToMat4();
    if (m_EnableFootIK && std::abs(m_LeftFootIKOffset) > 0.015f && ikL.Solved) {
        kneeL = kneeL * Mat4::RotateX(ikL.KneePitch * 0.45f);
    }

    if (m_UseHighPolyMeshes && m_MeshCalfL && m_MeshCalfL->IsLoaded()) {
        DrawMeshPart(m_MeshCalfL, kneeL, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
        DrawLimb(kneeL * Mat4::Translation({0.0f, 0.01f, 0.065f}), {0.04f, 0.02f, 0.02f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
    } else {
        DrawLimb(kneeL, {0.11f, 0.11f, 0.11f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        DrawLimb(kneeL * Mat4::Translation({0.0f, 0.01f, 0.06f}), {0.10f, 0.11f, 0.05f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor, true);
        DrawLimb(kneeL * Mat4::Translation({0.0f, 0.01f, 0.082f}), {0.05f, 0.025f, 0.02f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
        Mat4 shinL = kneeL * Mat4::Translation({0.0f, -0.22f, 0.0f});
        DrawLimb(shinL, {0.12f, L2, 0.13f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 ankleL = kneeL * Mat4::Translation({-0.0238f, -0.4541f, 0.0982f}) * m_CurrentPose.LeftAnkle.ToMat4();
    if (m_EnableFootIK && std::abs(m_LeftFootIKOffset) > 0.015f && ikL.Solved) {
        ankleL = ankleL * Mat4::RotateX(ikL.FootPitch * 0.45f);
    }

    if (m_UseHighPolyMeshes && m_MeshFootL && m_MeshFootL->IsLoaded()) {
        DrawMeshPart(m_MeshFootL, ankleL, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        DrawLimb(ankleL, {0.10f, 0.08f, 0.10f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        DrawBox(ankleL * Mat4::Translation({0.0f, -0.04f, 0.05f}), {0.12f, 0.08f, 0.24f},
                locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
        DrawBox(ankleL * Mat4::Translation({0.0f, -0.075f, 0.05f}), {0.125f, 0.025f, 0.25f},
                locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint);
        DrawLimb(ankleL * Mat4::Translation({0.0f, 0.0f, 0.055f}), {0.08f, 0.02f, 0.02f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
    }

    // -------------------------------------------------------------------------
    // 8. Right Leg Articulation (Hip -> Thigh -> Patella -> Shin -> Ankle -> Boot)
    // -------------------------------------------------------------------------
    Mat4 hipSocketR = pelvisMat * Mat4::Translation({0.1114f, -0.0400f, -0.0023f});
    TwoBoneIKResult ikR = SolveTwoBoneIK(0.9357f, 0.1301f + m_RightFootIKOffset, 0.0f, L1, L2);
    Mat4 hipR = hipSocketR * m_CurrentPose.RightHip.ToMat4();
    if (m_EnableFootIK && std::abs(m_RightFootIKOffset) > 0.015f && ikR.Solved) {
        hipR = hipR * Mat4::RotateX(ikR.HipPitch * 0.45f);
    }

    if (m_UseHighPolyMeshes && m_MeshThighR && m_MeshThighR->IsLoaded()) {
        DrawMeshPart(m_MeshThighR, hipR, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        DrawLimb(hipSocketR, {0.12f, 0.12f, 0.12f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        Mat4 thighR = hipR * Mat4::Translation({0.0f, -0.22f, 0.0f});
        DrawLimb(thighR, {0.15f, L1, 0.15f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 kneeR = hipR * Mat4::Translation({0.0327f, -0.3515f, 0.0225f}) * m_CurrentPose.RightKnee.ToMat4();
    if (m_EnableFootIK && std::abs(m_RightFootIKOffset) > 0.015f && ikR.Solved) {
        kneeR = kneeR * Mat4::RotateX(ikR.KneePitch * 0.45f);
    }

    if (m_UseHighPolyMeshes && m_MeshCalfR && m_MeshCalfR->IsLoaded()) {
        DrawMeshPart(m_MeshCalfR, kneeR, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
        DrawLimb(kneeR * Mat4::Translation({0.0f, 0.01f, 0.065f}), {0.04f, 0.02f, 0.02f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
    } else {
        DrawLimb(kneeR, {0.11f, 0.11f, 0.11f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        DrawLimb(kneeR * Mat4::Translation({0.0f, 0.01f, 0.06f}), {0.10f, 0.11f, 0.05f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor, true);
        DrawLimb(kneeR * Mat4::Translation({0.0f, 0.01f, 0.082f}), {0.05f, 0.025f, 0.02f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
        Mat4 shinR = kneeR * Mat4::Translation({0.0f, -0.22f, 0.0f});
        DrawLimb(shinR, {0.12f, L2, 0.13f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::WhiteArmor, false);
    }

    Mat4 ankleR = kneeR * Mat4::Translation({0.0238f, -0.4541f, 0.0982f}) * m_CurrentPose.RightAnkle.ToMat4();
    if (m_EnableFootIK && std::abs(m_RightFootIKOffset) > 0.015f && ikR.Solved) {
        ankleR = ankleR * Mat4::RotateX(ikR.FootPitch * 0.45f);
    }

    if (m_UseHighPolyMeshes && m_MeshFootR && m_MeshFootR->IsLoaded()) {
        DrawMeshPart(m_MeshFootR, ankleR, locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
    } else {
        DrawLimb(ankleR, {0.10f, 0.08f, 0.10f}, locModel, locMetallic, locRoughness, locAO, locEmissive,
                 MannequinMaterialType::DarkJoint, true);
        DrawBox(ankleR * Mat4::Translation({0.0f, -0.04f, 0.05f}), {0.12f, 0.08f, 0.24f},
                locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::WhiteArmor);
        DrawBox(ankleR * Mat4::Translation({0.0f, -0.075f, 0.05f}), {0.125f, 0.025f, 0.25f},
                locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::DarkJoint);
        DrawLimb(ankleR * Mat4::Translation({0.0f, 0.0f, 0.055f}), {0.08f, 0.02f, 0.02f},
                 locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CyanGlow, false);
    }

    // -------------------------------------------------------------------------
    // 9. Dynamic Articulated Royal Cape (Optional)
    // -------------------------------------------------------------------------
    if (m_ShowCape) {
        Mat4 capeTop = chestMat * Mat4::Translation({0.0f, 0.22f, -0.12f}) *
                       Mat4::RotateX(0.12f + m_CapeMidAngle * 0.4f);
        DrawBox(capeTop * Mat4::Translation({0.0f, -0.15f, 0.0f}), {0.44f, 0.30f, 0.024f},
                locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CrimsonCape);

        Mat4 capeMid = capeTop * Mat4::Translation({0.0f, -0.30f, 0.0f}) *
                       Mat4::RotateX(m_CapeMidAngle * 0.6f);
        DrawBox(capeMid * Mat4::Translation({0.0f, -0.16f, 0.0f}), {0.48f, 0.32f, 0.022f},
                locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CrimsonCape);

        Mat4 capeLow = capeMid * Mat4::Translation({0.0f, -0.32f, 0.0f}) *
                       Mat4::RotateX(m_CapeLowAngle * 0.7f);
        DrawBox(capeLow * Mat4::Translation({0.0f, -0.16f, 0.0f}), {0.52f, 0.32f, 0.020f},
                locModel, locMetallic, locRoughness, locAO, locEmissive, MannequinMaterialType::CrimsonCape);
    }

    // Clean unbind
    if (m_CaptureList == nullptr) {
        glBindVertexArray(0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

void CharacterModel::CollectD3D12RenderParts(const Camera3D& camera, bool isShadowPass,
                                             std::vector<CharacterRenderPart>& outParts) {
    outParts.clear();
    m_CaptureList = &outParts;
    const int passFlag = isShadowPass ? -1 : 0;
    Render(0, -1, passFlag, passFlag, -1, -1, -1, camera);
    m_CaptureList = nullptr;
}

} // namespace Hela
