#include "CharacterProfile.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <filesystem>
#include <algorithm>
#include <cctype>

namespace Hela {

static inline void Trim(std::string& s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
}

static inline bool ParseBool(const std::string& val) {
    std::string lower = val;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return (lower == "1" || lower == "true" || lower == "yes" || lower == "on");
}

static inline Vec3 ParseVec3(const std::string& val) {
    Vec3 v = {0.0f, 0.0f, 0.0f};
    std::istringstream iss(val);
    iss >> v.x >> v.y >> v.z;
    return v;
}

bool CharacterProfile::LoadFromFile(const std::string& filepath) {
    if (!std::filesystem::exists(filepath)) {
        std::cerr << "[CharacterProfile] File not found: " << filepath << std::endl;
        return false;
    }

    std::ifstream file(filepath);
    if (!file.is_open()) {
        std::cerr << "[CharacterProfile] Failed to open: " << filepath << std::endl;
        return false;
    }

    std::string currentSection;
    std::string line;
    CharacterWeaponDef currentWeapon;
    bool inWeaponSection = false;

    auto CommitCurrentWeapon = [&]() {
        if (inWeaponSection && !currentWeapon.Name.empty()) {
            Weapons.push_back(currentWeapon);
            currentWeapon = CharacterWeaponDef{};
        }
        inWeaponSection = false;
    };

    Weapons.clear();

    while (std::getline(file, line)) {
        size_t commentPos = line.find(';');
        if (commentPos != std::string::npos) line.erase(commentPos);
        commentPos = line.find('#');
        if (commentPos != std::string::npos) line.erase(commentPos);

        Trim(line);
        if (line.empty()) continue;

        if (line.front() == '[' && line.back() == ']') {
            CommitCurrentWeapon();
            currentSection = line.substr(1, line.size() - 2);
            Trim(currentSection);
            if (currentSection.rfind("Weapon", 0) == 0 && currentSection != "Weapons") {
                inWeaponSection = true;
                currentWeapon = CharacterWeaponDef{};
            }
            continue;
        }

        size_t eqPos = line.find('=');
        if (eqPos == std::string::npos) continue;

        std::string key = line.substr(0, eqPos);
        std::string val = line.substr(eqPos + 1);
        Trim(key);
        Trim(val);

        if (currentSection == "Character") {
            if (key == "Name") Name = val;
            else if (key == "Description") Description = val;
            else if (key == "MeshMode") MeshMode = val;
            else if (key == "ModelPath") ModelPath = val;
            else if (key == "AnimationSourceFBX") AnimationSourceFBX = val;
            else if (key == "MotoricaModelPath") MotoricaModelPath = val;
            else if (key == "AlbedoTexturePath") AlbedoTexturePath = val;
            else if (key == "NormalTexturePath") NormalTexturePath = val;
            else if (key == "RoughnessTexturePath") RoughnessTexturePath = val;
            else if (key == "Scale") { try { ModelScale = std::stof(val); } catch (...) {} }
            else if (key == "ShowCape") ShowCape = ParseBool(val);
            else if (key == "HighPolyParts") HighPolyPartsEnabled = ParseBool(val);
        } else if (currentSection == "Locomotion") {
            if (key == "WalkSpeed") { try { WalkSpeed = std::stof(val); } catch (...) {} }
            else if (key == "SprintSpeed") { try { SprintSpeed = std::stof(val); } catch (...) {} }
            else if (key == "CrouchSpeed") { try { CrouchSpeed = std::stof(val); } catch (...) {} }
            else if (key == "JumpForce") { try { JumpForce = std::stof(val); } catch (...) {} }
            else if (key == "CapsuleRadius") { try { CapsuleRadius = std::stof(val); } catch (...) {} }
            else if (key == "CapsuleHeight") { try { CapsuleHeight = std::stof(val); } catch (...) {} }
            else if (key == "EyeHeight") { try { EyeHeight = std::stof(val); } catch (...) {} }
            else if (key == "TurnSmoothRate") { try { TurnSmoothRate = std::stof(val); } catch (...) {} }
            else if (key == "EnableFootIK") EnableFootIK = ParseBool(val);
            else if (key == "UseMotionMatching") UseMotionMatching = ParseBool(val);
        } else if (currentSection == "Weapons") {
            if (key == "Enabled") WeaponsEnabled = ParseBool(val);
            else if (key == "DefaultEquippedIndex") { try { DefaultEquippedIndex = std::stoi(val); } catch (...) {} }
        } else if (inWeaponSection) {
            if (key == "Name") currentWeapon.Name = val;
            else if (key == "ModelPath") currentWeapon.ModelPath = val;
            else if (key == "Socket") currentWeapon.SocketName = val;
            else if (key == "Offset") currentWeapon.Offset = ParseVec3(val);
            else if (key == "Rotation") currentWeapon.RotationDeg = ParseVec3(val);
            else if (key == "Scale") currentWeapon.Scale = ParseVec3(val);
            else if (key == "Muzzle") currentWeapon.LocalMuzzle = ParseVec3(val);
            else if (key == "Damage") { try { currentWeapon.Damage = std::stof(val); } catch (...) {} }
            else if (key == "FireRate") { try { currentWeapon.FireRate = std::stof(val); } catch (...) {} }
            else if (key == "Recoil") { try { currentWeapon.RecoilForce = std::stof(val); } catch (...) {} }
        }
    }

    CommitCurrentWeapon();

    std::cout << "[CharacterProfile] Loaded profile '" << Name << "' from " << filepath
              << " (" << Weapons.size() << " weapons, Mode=" << MeshMode << ")" << std::endl;
    return true;
}

bool CharacterProfile::SaveToFile(const std::string& filepath) const {
    std::filesystem::path p(filepath);
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path());
    }

    std::ofstream out(filepath);
    if (!out.is_open()) return false;

    out << "; HELA Character Profile (.hela_char)\n";
    out << "; Universal Data-Driven Player Archetype\n\n";

    out << "[Character]\n";
    out << "Name = " << Name << "\n";
    out << "Description = " << Description << "\n";
    out << "MeshMode = " << MeshMode << "\n";
    out << "ModelPath = " << ModelPath << "\n";
    out << "AnimationSourceFBX = " << AnimationSourceFBX << "\n";
    out << "MotoricaModelPath = " << MotoricaModelPath << "\n";
    if (!AlbedoTexturePath.empty()) out << "AlbedoTexturePath = " << AlbedoTexturePath << "\n";
    if (!NormalTexturePath.empty()) out << "NormalTexturePath = " << NormalTexturePath << "\n";
    if (!RoughnessTexturePath.empty()) out << "RoughnessTexturePath = " << RoughnessTexturePath << "\n";
    out << "Scale = " << ModelScale << "\n";
    out << "ShowCape = " << (ShowCape ? "true" : "false") << "\n";
    out << "HighPolyParts = " << (HighPolyPartsEnabled ? "true" : "false") << "\n\n";

    out << "[Locomotion]\n";
    out << "WalkSpeed = " << WalkSpeed << "\n";
    out << "SprintSpeed = " << SprintSpeed << "\n";
    out << "CrouchSpeed = " << CrouchSpeed << "\n";
    out << "JumpForce = " << JumpForce << "\n";
    out << "CapsuleRadius = " << CapsuleRadius << "\n";
    out << "CapsuleHeight = " << CapsuleHeight << "\n";
    out << "EyeHeight = " << EyeHeight << "\n";
    out << "TurnSmoothRate = " << TurnSmoothRate << "\n";
    out << "EnableFootIK = " << (EnableFootIK ? "true" : "false") << "\n";
    out << "UseMotionMatching = " << (UseMotionMatching ? "true" : "false") << "\n\n";

    out << "[Weapons]\n";
    out << "Enabled = " << (WeaponsEnabled ? "true" : "false") << "\n";
    out << "DefaultEquippedIndex = " << DefaultEquippedIndex << "\n\n";

    for (size_t i = 0; i < Weapons.size(); ++i) {
        const auto& w = Weapons[i];
        out << "[Weapon" << i << "]\n";
        out << "Name = " << w.Name << "\n";
        out << "ModelPath = " << w.ModelPath << "\n";
        out << "Socket = " << w.SocketName << "\n";
        out << "Offset = " << w.Offset.x << " " << w.Offset.y << " " << w.Offset.z << "\n";
        out << "Rotation = " << w.RotationDeg.x << " " << w.RotationDeg.y << " " << w.RotationDeg.z << "\n";
        out << "Scale = " << w.Scale.x << " " << w.Scale.y << " " << w.Scale.z << "\n";
        out << "Muzzle = " << w.LocalMuzzle.x << " " << w.LocalMuzzle.y << " " << w.LocalMuzzle.z << "\n";
        out << "Damage = " << w.Damage << "\n";
        out << "FireRate = " << w.FireRate << "\n";
        out << "Recoil = " << w.RecoilForce << "\n\n";
    }

    return true;
}

CharacterProfile CharacterProfile::CreateDefaultMannequin() {
    CharacterProfile p;
    p.Name = "Default Mannequin";
    p.Description = "HELA Manny with Real Motorica Motion Matching & Full Weapon Arsenal";
    p.MeshMode = "CustomPlayerModel";
    p.ModelPath = "assets/models/player/ue5_manny/manny.emm";
    p.AnimationSourceFBX = "assets/animations/quaternius/UAL1_Standard.fbx";
    p.MotoricaModelPath = "assets/models/player/ue5_manny/manny.emm";
    p.ModelScale = 1.0f;
    p.ShowCape = false;
    p.HighPolyPartsEnabled = true;

    p.WalkSpeed = 3.2f;
    p.SprintSpeed = 6.8f;
    p.JumpForce = 6.95f;
    p.CapsuleRadius = 0.35f;
    p.CapsuleHeight = 1.80f;
    p.TurnSmoothRate = 12.0f;
    p.EnableFootIK = true;
    p.UseMotionMatching = true;

    p.WeaponsEnabled = true;
    p.DefaultEquippedIndex = 0;

    CharacterWeaponDef ar7;
    ar7.Name = "AR-7 Vanguard";
    ar7.ModelPath = "assets/models/weapons/ar7/SM_AR7_Vanguard.obj";
    ar7.SocketName = "hand_r";
    ar7.Offset = {0.0f, 0.04f, 0.03f};
    ar7.RotationDeg = {-90.0f, 0.0f, 0.0f};
    ar7.Scale = {1.0f, 1.0f, 1.0f};
    ar7.LocalMuzzle = {0.0f, -0.545f, 0.035f};
    ar7.Damage = 28.0f;
    ar7.FireRate = 0.11f;
    ar7.RecoilForce = 1.0f;
    p.Weapons.push_back(ar7);

    CharacterWeaponDef sg12;
    sg12.Name = "SG-12 Breacher";
    sg12.ModelPath = "assets/models/weapons/sg12/SM_SG12_Breacher.obj";
    sg12.SocketName = "hand_r";
    sg12.Offset = {0.0f, 0.05f, 0.03f};
    sg12.RotationDeg = {-90.0f, 0.0f, 0.0f};
    sg12.Scale = {1.0f, 1.0f, 1.0f};
    sg12.LocalMuzzle = {0.0f, -0.672f, 0.021f};
    sg12.Damage = 85.0f;
    sg12.FireRate = 0.65f;
    sg12.RecoilForce = 2.4f;
    p.Weapons.push_back(sg12);

    CharacterWeaponDef pistol;
    pistol.Name = "M9 Tactical Pistol";
    pistol.ModelPath = "assets/models/polyhaven/service_pistol/service_pistol_1k.gltf";
    pistol.SocketName = "hand_r";
    pistol.Offset = {0.02f, 0.01f, 0.0f};
    pistol.RotationDeg = {0.0f, -90.0f, 0.0f};
    pistol.Scale = {1.15f, 1.15f, 1.15f};
    pistol.LocalMuzzle = {0.173f, 0.015f, 0.0f};
    pistol.Damage = 35.0f;
    pistol.FireRate = 0.22f;
    pistol.RecoilForce = 0.7f;
    p.Weapons.push_back(pistol);

    CharacterWeaponDef sniper;
    sniper.Name = "7.62 Bolt Rifle";
    sniper.ModelPath = "assets/models/polyhaven/bolt_action_rifle_7_62/bolt_action_rifle_7_62_1k.gltf";
    sniper.SocketName = "hand_r";
    sniper.Offset = {-0.16f, 0.01f, 0.0f};
    sniper.RotationDeg = {0.0f, -90.0f, 0.0f};
    sniper.Scale = {1.0f, 1.0f, 1.0f};
    sniper.LocalMuzzle = {1.160f, 0.015f, 0.0f};
    sniper.Damage = 110.0f;
    sniper.FireRate = 1.10f;
    sniper.RecoilForce = 2.8f;
    p.Weapons.push_back(sniper);

    return p;
}

CharacterProfile CharacterProfile::CreateYakshaRanger() {
    CharacterProfile p = CreateDefaultMannequin();
    p.Name = "Yaksha Ranger";
    p.Description = "Armored Vanguard Combatant with Royal Cape";
    p.ShowCape = true;
    p.ModelScale = 1.05f;
    p.WalkSpeed = 3.6f;
    p.SprintSpeed = 7.5f;
    p.JumpForce = 9.2f;
    return p;
}

CharacterProfile CharacterProfile::CreateUnarmedExplorer() {
    CharacterProfile p;
    p.Name = "Unarmed Explorer";
    p.Description = "Exploration, Horror, and Peaceful Adventure Protagonist";
    p.MeshMode = "CustomPlayerModel";
    p.ModelPath = "assets/animations/quaternius/UAL1_Standard.fbx";
    p.AnimationSourceFBX = "assets/animations/quaternius/UAL2_Standard.fbx";
    p.ModelScale = 1.0f;
    p.ShowCape = false;
    p.HighPolyPartsEnabled = true;

    p.WalkSpeed = 3.0f;
    p.SprintSpeed = 6.2f;
    p.JumpForce = 8.0f;
    p.CapsuleRadius = 0.35f;
    p.CapsuleHeight = 1.80f;
    p.TurnSmoothRate = 14.0f;
    p.EnableFootIK = true;
    p.UseMotionMatching = true;

    p.WeaponsEnabled = false;
    p.DefaultEquippedIndex = -1;
    p.Weapons.clear();

    return p;
}

} // namespace Hela
