#pragma once

#include <string>
#include <vector>
#include <memory>
#include "../Math/HelaMath.h"

namespace Hela {

// =============================================================================
// Data-Driven Character Weapon Slot Definition
// =============================================================================
struct CharacterWeaponDef {
    std::string Name = "Default Weapon";
    std::string ModelPath;
    std::string SocketName = "hand_r";
    Vec3 Offset = {0.0f, 0.0f, 0.0f};
    Vec3 RotationDeg = {0.0f, 0.0f, 0.0f};
    Vec3 Scale = {1.0f, 1.0f, 1.0f};
    Vec3 LocalMuzzle = {0.0f, 0.0f, 0.0f};
    float Damage = 25.0f;
    float FireRate = 0.1f;
    float RecoilForce = 1.0f;
};

// =============================================================================
// Data-Driven Character Profile (.hela_char)
// Completely decouples Player Character visuals, locomotion, weapons, and physics
// from compiled C++ engine logic.
// =============================================================================
struct CharacterProfile {
    // Identity
    std::string Name = "Default Explorer";
    std::string Description = "Generic Player Character";

    // 3D Visual Mesh
    std::string MeshMode = "CustomPlayerModel"; // "CustomPlayerModel", "PhotorealImportedMannequin", "ArticulatedMoCapRig"
    std::string ModelPath = "assets/models/player/character/character.fbx";
    std::string AnimationSourceFBX = "assets/animations/quaternius/UAL1_Standard.fbx";
    std::string MotoricaModelPath = "";
    std::string AlbedoTexturePath = "";
    std::string NormalTexturePath = "";
    std::string RoughnessTexturePath = "";
    float ModelScale = 1.0f;
    bool ShowCape = false;
    bool HighPolyPartsEnabled = true;

    // Locomotion & Physics
    float WalkSpeed = 3.2f;
    float SprintSpeed = 6.8f;
    float CrouchSpeed = 1.8f;
    float JumpForce = 6.95f;
    float CapsuleRadius = 0.35f;
    float CapsuleHeight = 1.80f;
    float EyeHeight = 1.60f;
    float TurnSmoothRate = 12.0f;
    bool EnableFootIK = true;
    bool UseMotionMatching = true;

    // Weapons & Combat
    bool WeaponsEnabled = true;
    int DefaultEquippedIndex = 0;
    std::vector<CharacterWeaponDef> Weapons;

    // Serialization & Parsing
    bool LoadFromFile(const std::string& filepath);
    bool SaveToFile(const std::string& filepath) const;

    // Archetype Factories
    static CharacterProfile CreateDefaultMannequin();
    static CharacterProfile CreateYakshaRanger();
    static CharacterProfile CreateUnarmedExplorer();
};

} // namespace Hela
