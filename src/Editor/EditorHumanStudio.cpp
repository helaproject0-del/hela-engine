#include "EditorLayer.h"
#include "EditorHelpers.h"
#include "../Gameplay/CharacterProfile.h"
#include "../Renderer/Character.h"
#include "../Renderer/Renderer.h"
#include "../Renderer/Camera.h"
#include "../Scene/Scene.h"
#include "../Core/Engine.h"

#include <imgui.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
#include <string>
#include <random>
#include <cmath>

namespace Hela {
namespace {

struct HumanStudioState {
    // Identity
    char NameBuf[128] = "Sol Thorne";
    char DescBuf[256] = "Photorealistic Next-Gen Digital Human Operator created with HELA Human Studio";
    int SelectedArchetype = 0; // 0: UE5 Mannequin, 1: Sci-Fi Soldier, 2: TLOU Survivor, 3: Yaksha Ranger, 4: Serendib Explorer

    // Skin & Subsurface Scattering (Photorealism)
    int ComplexionPreset = 1; // 0: Nordic Fair, 1: South Asian Honey, 2: Mediterranean Olive, 3: Deep Bronze, 4: Cyber Pale, 5: Custom
    float SkinColor[3] = {0.78f, 0.56f, 0.44f};
    float SSSAmount = 0.68f;
    float SSSBloodColor[3] = {0.92f, 0.26f, 0.14f};
    float SkinRoughnessOffset = -0.05f; // Slight natural moisture
    float MicroPoreScale = 1.45f;
    float WrinkleIntensity = 0.28f;
    float CartilageTranslucency = 0.75f; // Ears and nose backlight glow

    // Photoreal Eyes
    int IrisColorPreset = 0; // 0: Deep Brown, 1: Warm Amber, 2: Emerald Green, 3: Nordic Blue, 4: Cyber Gold
    float IrisTint[3] = {0.26f, 0.15f, 0.08f};
    float CorneaWetness = 0.92f;
    float PupilDilation = 0.45f;
    float TearLineGlint = 0.85f;

    // Facial & Body Anatomy (Morph Parameters)
    float HeadScale = 1.0f;
    float JawWidth = 1.0f;
    float ChinDepth = 1.0f;
    float NoseBridge = 1.0f;
    float NoseTipWidth = 1.0f;
    float EyeScale = 1.0f;
    float EyeSpacing = 1.0f;
    float BrowProminence = 1.0f;
    float CheekboneHeight = 1.0f;
    float LipFullness = 1.0f;
    float BodyScale = 1.0f;

    // Hair & Facial Hair
    int Hairstyle = 1; // 0: Tactical Crewcut, 1: Modern Undercut, 2: Long Wavy Topknot, 3: Cyberpunk Crop, 4: Clean Shave
    float HairColor[3] = {0.06f, 0.05f, 0.04f};
    float HairAnisotropicSheen = 0.65f;
    int BeardStyle = 1; // 0: Clean, 1: 5 O'Clock Shadow, 2: Trimmed Box Beard, 3: Full Warrior Beard

    // Wardrobe & Combat
    int OutfitIndex = 0; // 0: Tactical Combat Armor, 1: Survivor Leather Jacket, 2: Explorer Linen, 3: Nano-Suit
    bool ShowCape = false;
    bool HighPolyParts = true;
    int PrimaryWeaponSlot = 0; // 0: M4A1 Tactical, 1: Shotgun, 2: Pistol, 3: Hunting Rifle

    // Locomotion & Physics
    float WalkSpeed = 3.2f;
    float SprintSpeed = 6.8f;
    float CrouchSpeed = 1.8f;
    float JumpForce = 8.6f;
    bool EnableFootIK = true;
    bool UseMotionMatching = true;

    // File Management
    char OutputCharBuf[256] = "assets/characters/sol_thorne.hela_char";
    bool Initialized = false;
};

static HumanStudioState s_StudioState;

static void ApplyArchetype(HumanStudioState& s, int archetype) {
    s.SelectedArchetype = archetype;
    switch (archetype) {
        case 0: // HELA Photoreal Stylized Mannequin
            std::strncpy(s.NameBuf, "Manny (HELA Standard)", sizeof(s.NameBuf));
            std::strncpy(s.DescBuf, "HELA Echo Mannequin with Full Motorica Motion Matching & PBR Rig", sizeof(s.DescBuf));
            s.ComplexionPreset = 4; // Cyber Pale
            s.SkinColor[0] = 0.88f; s.SkinColor[1] = 0.89f; s.SkinColor[2] = 0.92f;
            s.SSSAmount = 0.35f;
            s.BodyScale = 1.0f;
            s.HighPolyParts = true;
            s.ShowCape = false;
            s.WalkSpeed = 3.2f; s.SprintSpeed = 6.8f; s.JumpForce = 8.6f;
            s.PrimaryWeaponSlot = 0;
            break;
        case 1: // Sci-Fi Tactical Specialist
            std::strncpy(s.NameBuf, "Commander Vance", sizeof(s.NameBuf));
            std::strncpy(s.DescBuf, "Armored Sci-Fi Tactical Specialist with Dual-Lobe PBR & Motion Matching", sizeof(s.DescBuf));
            s.ComplexionPreset = 0; // Fair
            s.SkinColor[0] = 0.92f; s.SkinColor[1] = 0.77f; s.SkinColor[2] = 0.68f;
            s.SSSAmount = 0.65f;
            s.JawWidth = 1.12f;
            s.BodyScale = 1.05f;
            s.OutfitIndex = 0;
            s.PrimaryWeaponSlot = 0;
            s.ShowCape = false;
            break;
        case 2: // Quarantine Zone Survivor
            std::strncpy(s.NameBuf, "Kaelen (QZ Smuggler)", sizeof(s.NameBuf));
            std::strncpy(s.DescBuf, "Weathered Quarantine Zone Survivor with Distressed Leather & Heavy Ballistics", sizeof(s.DescBuf));
            s.ComplexionPreset = 1; // Warm South Asian / Olive Honey
            s.SkinColor[0] = 0.76f; s.SkinColor[1] = 0.55f; s.SkinColor[2] = 0.43f;
            s.SSSAmount = 0.72f;
            s.WrinkleIntensity = 0.65f;
            s.JawWidth = 1.15f;
            s.BeardStyle = 2; // Trimmed box beard
            s.OutfitIndex = 1; // Survivor leather
            s.WalkSpeed = 3.0f; s.SprintSpeed = 6.1f; s.JumpForce = 7.8f;
            s.PrimaryWeaponSlot = 1; // Shotgun
            break;
        case 3: // Ancient Yaksha Ranger
            std::strncpy(s.NameBuf, "Ravana Yaksha Scout", sizeof(s.NameBuf));
            std::strncpy(s.DescBuf, "Serendib Highland Yaksha Ranger with Traditional Pauldron & Agility Parkour", sizeof(s.DescBuf));
            s.ComplexionPreset = 3; // Deep Bronze
            s.SkinColor[0] = 0.48f; s.SkinColor[1] = 0.33f; s.SkinColor[2] = 0.24f;
            s.SSSAmount = 0.68f;
            s.EyeScale = 1.05f;
            s.ShowCape = true;
            s.WalkSpeed = 3.4f; s.SprintSpeed = 7.2f; s.JumpForce = 9.2f;
            s.PrimaryWeaponSlot = 2;
            break;
        case 4: // Serendib Modern Explorer
            std::strncpy(s.NameBuf, "Sol Thorne (Explorer)", sizeof(s.NameBuf));
            std::strncpy(s.DescBuf, "Agile Expedition Specialist with Lightweight Gear & High Mobility", sizeof(s.DescBuf));
            s.ComplexionPreset = 1;
            s.SkinColor[0] = 0.78f; s.SkinColor[1] = 0.56f; s.SkinColor[2] = 0.44f;
            s.SSSAmount = 0.65f;
            s.WalkSpeed = 3.3f; s.SprintSpeed = 6.9f; s.JumpForce = 8.8f;
            s.ShowCape = false;
            break;
    }
}

static void RandomizeHuman(HumanStudioState& s) {
    static std::mt19937 rng(1337);
    std::uniform_real_distribution<float> dist01(0.0f, 1.0f);
    std::uniform_real_distribution<float> morphDist(0.85f, 1.15f);

    s.ComplexionPreset = static_cast<int>(dist01(rng) * 4.99f);
    switch (s.ComplexionPreset) {
        case 0: s.SkinColor[0] = 0.93f; s.SkinColor[1] = 0.77f; s.SkinColor[2] = 0.69f; break; // Nordic
        case 1: s.SkinColor[0] = 0.78f; s.SkinColor[1] = 0.56f; s.SkinColor[2] = 0.44f; break; // South Asian
        case 2: s.SkinColor[0] = 0.83f; s.SkinColor[1] = 0.65f; s.SkinColor[2] = 0.51f; break; // Olive
        case 3: s.SkinColor[0] = 0.46f; s.SkinColor[1] = 0.31f; s.SkinColor[2] = 0.23f; break; // Bronze
        case 4: s.SkinColor[0] = 0.88f; s.SkinColor[1] = 0.89f; s.SkinColor[2] = 0.92f; break; // Pale
    }

    s.SSSAmount = 0.50f + dist01(rng) * 0.35f;
    s.SkinRoughnessOffset = -0.15f + dist01(rng) * 0.20f;
    s.JawWidth = morphDist(rng);
    s.ChinDepth = morphDist(rng);
    s.NoseBridge = morphDist(rng);
    s.EyeScale = morphDist(rng);
    s.BrowProminence = morphDist(rng);
    s.CheekboneHeight = morphDist(rng);
    s.BodyScale = 0.92f + dist01(rng) * 0.16f;

    s.IrisColorPreset = static_cast<int>(dist01(rng) * 4.99f);
    s.Hairstyle = static_cast<int>(dist01(rng) * 4.99f);
    s.BeardStyle = static_cast<int>(dist01(rng) * 3.99f);
    s.OutfitIndex = static_cast<int>(dist01(rng) * 3.99f);
}

static CharacterProfile BuildProfileFromStudio(const HumanStudioState& s) {
    CharacterProfile prof;
    prof.Name = s.NameBuf;
    prof.Description = s.DescBuf;

    switch (s.SelectedArchetype) {
        case 0:
            prof = CharacterProfile::CreateDefaultMannequin();
            prof.Name = s.NameBuf;
            prof.Description = s.DescBuf;
            break;
        case 1:
            prof.MeshMode = "CustomPlayerModel";
            prof.ModelPath = "assets/models/player/scifi_soldier/sci-fi-soldier-rigged.fbx";
            prof.AnimationSourceFBX = "assets/animations/quaternius/UAL1_Standard.fbx";
            break;
        case 2:
            prof.MeshMode = "CustomPlayerModel";
            prof.ModelPath = "assets/animations/quaternius/UAL1_Standard.fbx";
            prof.AnimationSourceFBX = "assets/animations/quaternius/UAL2_Standard.fbx";
            prof.AlbedoTexturePath = "assets/textures/polyhaven/brown_leather/brown_leather_diff.jpg";
            prof.NormalTexturePath = "assets/textures/polyhaven/brown_leather/brown_leather_nor.jpg";
            prof.RoughnessTexturePath = "assets/textures/polyhaven/brown_leather/brown_leather_arm.jpg";
            break;
        case 3:
            prof = CharacterProfile::CreateYakshaRanger();
            prof.Name = s.NameBuf;
            prof.Description = s.DescBuf;
            break;
        default:
            prof.MeshMode = "CustomPlayerModel";
            prof.ModelPath = "assets/characters/default_mannequin.hela_char";
            break;
    }

    prof.ModelScale = s.BodyScale;
    prof.ShowCape = s.ShowCape;
    prof.HighPolyPartsEnabled = s.HighPolyParts;
    prof.WalkSpeed = s.WalkSpeed;
    prof.SprintSpeed = s.SprintSpeed;
    prof.CrouchSpeed = s.CrouchSpeed;
    prof.JumpForce = s.JumpForce;
    prof.EnableFootIK = s.EnableFootIK;
    prof.UseMotionMatching = s.UseMotionMatching;
    prof.WeaponsEnabled = true;
    prof.DefaultEquippedIndex = s.PrimaryWeaponSlot;

    return prof;
}

} // anonymous namespace

void EditorLayer::DrawHumanStudioWindow(Scene* scene, Camera3D& camera, Renderer3D* renderer) {
    if (!m_ShowHumanStudioWindow) return;

    HumanStudioState& s = s_StudioState;
    if (!s.Initialized) {
        s.Initialized = true;
        ApplyArchetype(s, 0); // Default to UE5 Standard Mannequin
    }

    ImGui::SetNextWindowSize(ImVec2(820, 680), ImGuiCond_FirstUseEver);
    ImGuiWindowFlags winFlags = ImGuiWindowFlags_NoCollapse;

    ImGui::PushStyleColor(ImGuiCol_TitleBgActive, ImVec4(0.18f, 0.12f, 0.28f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.65f, 0.35f, 0.95f, 0.85f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f);

    const bool windowOpen = ImGui::Begin(ICON_FA_USER "  HELA Human Studio // Digital Human & Character Creator###HELA_HumanStudio",
                                         &m_ShowHumanStudioWindow, winFlags);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);

    if (!windowOpen) {
        ImGui::End();
        return;
    }

    // Top Header Banner
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.11f, 0.08f, 0.18f, 0.95f));
    ImGui::BeginChild("HumanStudioHeader", ImVec2(0, 62), true);
    ImGui::TextColored(ImVec4(0.85f, 0.65f, 1.0f, 1.0f), ICON_FA_USER "  HELA STUDIO PRO // NEXT-GEN DIGITAL HUMAN SUITE");
    ImGui::SameLine();
    ImGui::TextDisabled(" |  C++20 Multi-Lobe SSS, Anatomical Morphs & Motion Matching");
    ImGui::Spacing();

    // Quick Archetype Presets
    ImGui::Text("Archetypes: ");
    ImGui::SameLine();
    if (ImGui::SmallButton("HELA Mannequin")) { ApplyArchetype(s, 0); }
    ImGui::SameLine();
    if (ImGui::SmallButton("Sci-Fi Operator")) { ApplyArchetype(s, 1); }
    ImGui::SameLine();
    if (ImGui::SmallButton("QZ Survivor")) { ApplyArchetype(s, 2); }
    ImGui::SameLine();
    if (ImGui::SmallButton("Yaksha Ranger")) { ApplyArchetype(s, 3); }
    ImGui::SameLine();
    if (ImGui::SmallButton("Serendib Explorer")) { ApplyArchetype(s, 4); }
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.25f, 0.75f, 0.8f));
    if (ImGui::SmallButton(ICON_FA_MAGIC "  Randomize")) { RandomizeHuman(s); }
    ImGui::PopStyleColor();

    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::Spacing();

    // Tab Bar
    if (ImGui::BeginTabBar("HumanStudioTabs", ImGuiTabBarFlags_None)) {
        // TAB 1: Identity & Profile
        if (ImGui::BeginTabItem(ICON_FA_USER "  Identity")) {
            ImGui::Spacing();
            ImGui::InputText("Character Name", s.NameBuf, sizeof(s.NameBuf));
            ImGui::InputText("Description", s.DescBuf, sizeof(s.DescBuf));
            ImGui::Separator();

            ImGui::TextColored(ImVec4(0.8f, 0.8f, 0.4f, 1.0f), "Base Anatomical Rig:");
            const char* archetypes[] = {
                "HELA Photoreal Mannequin (16 Anatomical Joint Meshes)",
                "Sci-Fi Tactical Operator (Rigged FBX + PBR)",
                "Quarantine Zone Survivor (Grounded Smuggler)",
                "Ancient Yaksha Ranger (Serendib Parkour Rig)",
                "Serendib Modern Explorer (Dynamic Locomotion)"
            };
            if (ImGui::Combo("Preset Rig", &s.SelectedArchetype, archetypes, IM_ARRAYSIZE(archetypes))) {
                ApplyArchetype(s, s.SelectedArchetype);
            }

            ImGui::Checkbox("High-Poly Anatomical Parts Enabled", &s.HighPolyParts);
            ImGui::Checkbox("Show Embroidered Cape", &s.ShowCape);
            ImGui::SliderFloat("Overall Model Scale", &s.BodyScale, 0.80f, 1.30f, "%.2fx");

            ImGui::EndTabItem();
        }

        // TAB 2: Photoreal Skin & SSS
        if (ImGui::BeginTabItem(ICON_FA_SUN "  Skin & SSS (Photorealism)")) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.4f, 1.0f), "Dermal Subsurface Scattering & Melanin Simulation");
            ImGui::TextDisabled("Physics-based multi-layer dermal transport & hemoglobin backscatter");
            ImGui::Separator();

            const char* complexions[] = {
                "Fair / Nordic Pale",
                "Warm South Asian / Serendib Honey",
                "Mediterranean / Olive",
                "Deep Sun-Kissed Bronze",
                "Cybernetic Synthetic",
                "Custom Albedo"
            };
            if (ImGui::Combo("Complexion Preset", &s.ComplexionPreset, complexions, IM_ARRAYSIZE(complexions))) {
                switch (s.ComplexionPreset) {
                    case 0: s.SkinColor[0] = 0.93f; s.SkinColor[1] = 0.77f; s.SkinColor[2] = 0.69f; break;
                    case 1: s.SkinColor[0] = 0.78f; s.SkinColor[1] = 0.56f; s.SkinColor[2] = 0.44f; break;
                    case 2: s.SkinColor[0] = 0.83f; s.SkinColor[1] = 0.65f; s.SkinColor[2] = 0.51f; break;
                    case 3: s.SkinColor[0] = 0.46f; s.SkinColor[1] = 0.31f; s.SkinColor[2] = 0.23f; break;
                    case 4: s.SkinColor[0] = 0.88f; s.SkinColor[1] = 0.89f; s.SkinColor[2] = 0.92f; break;
                    default: break;
                }
            }

            ImGui::ColorEdit3("Skin Tone (Base Melanin)", s.SkinColor);
            ImGui::SliderFloat("Subsurface Scattering (SSS) Power", &s.SSSAmount, 0.0f, 1.0f, "%.2f (Translucency)");
            ImGui::ColorEdit3("Hemoglobin Blood Tint", s.SSSBloodColor);
            ImGui::SliderFloat("Cartilage Glow (Ears & Nose)", &s.CartilageTranslucency, 0.0f, 1.0f, "%.2f");
            ImGui::Separator();

            ImGui::TextColored(ImVec4(0.7f, 0.9f, 0.7f, 1.0f), "Surface Micro-Detail:");
            ImGui::SliderFloat("Epidermis Oiliness / Roughness Offset", &s.SkinRoughnessOffset, -0.25f, 0.25f, "%.2f");
            ImGui::SliderFloat("Micro-Pore Normal Scale", &s.MicroPoreScale, 0.5f, 3.0f, "%.2fx");
            ImGui::SliderFloat("Facial Wrinkle Intensity", &s.WrinkleIntensity, 0.0f, 1.0f, "%.2f");

            ImGui::EndTabItem();
        }

        // TAB 3: Facial & Body Anatomy (Morphs)
        if (ImGui::BeginTabItem(ICON_FA_SLIDERS_H "  Anatomy & Morphs")) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Anatomical Proportions & Bone Morphs (RigLogic Emulation)");
            ImGui::Separator();

            ImGui::SliderFloat("Head Scale", &s.HeadScale, 0.85f, 1.15f, "%.2f");
            ImGui::SliderFloat("Jaw Width / Chiseled Jawline", &s.JawWidth, 0.80f, 1.25f, "%.2f");
            ImGui::SliderFloat("Chin Depth & Projection", &s.ChinDepth, 0.75f, 1.25f, "%.2f");
            ImGui::SliderFloat("Nose Bridge Height", &s.NoseBridge, 0.80f, 1.20f, "%.2f");
            ImGui::SliderFloat("Nose Tip Width", &s.NoseTipWidth, 0.80f, 1.20f, "%.2f");
            ImGui::SliderFloat("Eye Size & Orbit", &s.EyeScale, 0.85f, 1.15f, "%.2f");
            ImGui::SliderFloat("Eye Spacing / Distance", &s.EyeSpacing, 0.85f, 1.15f, "%.2f");
            ImGui::SliderFloat("Brow Prominence", &s.BrowProminence, 0.80f, 1.20f, "%.2f");
            ImGui::SliderFloat("Cheekbone Fullness", &s.CheekboneHeight, 0.80f, 1.25f, "%.2f");
            ImGui::SliderFloat("Lip Fullness", &s.LipFullness, 0.80f, 1.25f, "%.2f");
            ImGui::Separator();

            if (ImGui::Button("Reset All Morphs to Neutral (1.0)")) {
                s.HeadScale = 1.0f;
                s.JawWidth = 1.0f;
                s.ChinDepth = 1.0f;
                s.NoseBridge = 1.0f;
                s.NoseTipWidth = 1.0f;
                s.EyeScale = 1.0f;
                s.EyeSpacing = 1.0f;
                s.BrowProminence = 1.0f;
                s.CheekboneHeight = 1.0f;
                s.LipFullness = 1.0f;
            }

            ImGui::EndTabItem();
        }

        // TAB 4: Photoreal Eyes
        if (ImGui::BeginTabItem(ICON_FA_EYE "  Photoreal Eyes")) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.9f, 1.0f), "Parallax Iris Depth, Cornea Refraction & Tear Line Specular");
            ImGui::Separator();

            const char* irises[] = {
                "Deep Ceylon Brown / Espresso",
                "Warm Golden Amber",
                "Highland Emerald Green",
                "Nordic Sky Blue",
                "Cybernetic Luminous Gold"
            };
            if (ImGui::Combo("Iris Pigment Preset", &s.IrisColorPreset, irises, IM_ARRAYSIZE(irises))) {
                switch (s.IrisColorPreset) {
                    case 0: s.IrisTint[0] = 0.26f; s.IrisTint[1] = 0.15f; s.IrisTint[2] = 0.08f; break;
                    case 1: s.IrisTint[0] = 0.65f; s.IrisTint[1] = 0.42f; s.IrisTint[2] = 0.12f; break;
                    case 2: s.IrisTint[0] = 0.18f; s.IrisTint[1] = 0.52f; s.IrisTint[2] = 0.28f; break;
                    case 3: s.IrisTint[0] = 0.22f; s.IrisTint[1] = 0.48f; s.IrisTint[2] = 0.82f; break;
                    case 4: s.IrisTint[0] = 0.88f; s.IrisTint[1] = 0.72f; s.IrisTint[2] = 0.15f; break;
                }
            }

            ImGui::ColorEdit3("Iris Custom Color", s.IrisTint);
            ImGui::SliderFloat("Cornea Wetness / Moisture", &s.CorneaWetness, 0.5f, 1.0f, "%.2f");
            ImGui::SliderFloat("Pupil Dilation (Aperture)", &s.PupilDilation, 0.20f, 0.80f, "%.2f");
            ImGui::SliderFloat("Tear Line Specular Glint", &s.TearLineGlint, 0.0f, 1.0f, "%.2f");

            ImGui::EndTabItem();
        }

        // TAB 5: Hair & Groom
        if (ImGui::BeginTabItem(ICON_FA_PAINT_BRUSH "  Hair & Groom")) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.5f, 1.0f), "Hair Cards & Anisotropic Kajiya-Kay Highlights");
            ImGui::Separator();

            const char* hairstyles[] = {
                "Tactical Military Buzzcut",
                "Modern Textured Undercut",
                "Long Tied Wavy Topknot",
                "Cyberpunk Side-Crop",
                "Clean Shaved"
            };
            ImGui::Combo("Hairstyle", &s.Hairstyle, hairstyles, IM_ARRAYSIZE(hairstyles));

            ImGui::ColorEdit3("Hair Melanin / Color", s.HairColor);
            ImGui::SliderFloat("Anisotropic Specular Ring Sheen", &s.HairAnisotropicSheen, 0.0f, 1.0f, "%.2f");
            ImGui::Separator();

            const char* beards[] = {
                "Clean Shaven",
                "5 O'Clock Stubble Shadow",
                "Short Trimmed Boxed Beard",
                "Full Highland Warrior Beard"
            };
            ImGui::Combo("Facial Hair / Beard", &s.BeardStyle, beards, IM_ARRAYSIZE(beards));

            ImGui::EndTabItem();
        }

        // TAB 6: Locomotion & Combat
        if (ImGui::BeginTabItem(ICON_FA_GAMEPAD "  Locomotion & Combat")) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.5f, 0.95f, 0.5f, 1.0f), "Gait Kinematics, Parkour & Weapon Loadout");
            ImGui::Separator();

            ImGui::SliderFloat("Walk Speed (m/s)", &s.WalkSpeed, 1.5f, 5.0f, "%.1f m/s");
            ImGui::SliderFloat("Sprint Speed (m/s)", &s.SprintSpeed, 4.0f, 10.0f, "%.1f m/s");
            ImGui::SliderFloat("Jump Force", &s.JumpForce, 5.0f, 14.0f, "%.1f");

            ImGui::Checkbox("Enable Foot IK (Two-Bone Law of Cosines)", &s.EnableFootIK);
            ImGui::Checkbox("Enable Motion Matching (Motorica + EMP)", &s.UseMotionMatching);
            ImGui::Separator();

            const char* weapons[] = {
                "Primary 0: M4A1 Tactical Rifle (5.56mm)",
                "Primary 1: SG-12 Tactical Breacher Shotgun",
                "Primary 2: M9 Tactical Sidearm Pistol",
                "Primary 3: 7.62mm Highland Hunting Rifle"
            };
            ImGui::Combo("Equipped Weapon", &s.PrimaryWeaponSlot, weapons, IM_ARRAYSIZE(weapons));

            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }

    ImGui::Spacing();
    ImGui::Separator();

    // Footer Action Bar
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.09f, 0.07f, 0.14f, 0.95f));
    ImGui::BeginChild("HumanStudioFooter", ImVec2(0, 50), true);

    // Button 1: Apply Live to Scene Player
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.55f, 0.32f, 0.9f));
    if (ImGui::Button(ICON_FA_PLAY "  Apply Live to Scene Player")) {
        CharacterProfile prof = BuildProfileFromStudio(s);
        if (renderer && renderer->GetCharacter()) {
            renderer->GetCharacter()->ApplyProfile(prof);
            ShowStatusMessage("Applied Digital Human Profile to Scene Player!");
            AddLog("OK", "Human Studio: Live profile '" + prof.Name + "' applied to active player.",
                   ImVec4(0.4f, 0.95f, 0.5f, 1.0f));
        }
    }
    ImGui::PopStyleColor();
    ImGui::SameLine();

    // Button 2: Focus Camera on Face
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.42f, 0.68f, 0.9f));
    if (ImGui::Button(ICON_FA_CAMERA "  Focus Camera on Face")) {
        Vec3 targetFace = {0.0f, 1.62f, 0.0f};
        if (scene) {
            for (const auto& ent : scene->GetEntities()) {
                if (IsPlayerEntity(ent)) {
                    targetFace = ent.Transform.Position + Vec3(0.0f, 1.62f * s.BodyScale, 0.0f);
                    break;
                }
            }
        }
        // Position camera 1.15m in front of character's face for cinematic portrait inspect
        Vec3 camPos = targetFace + Vec3(0.0f, 0.02f, 1.18f);
        camera.SetPositionAndOrientation(camPos, -90.0f, -1.0f);
        ShowStatusMessage("Camera focused on Character Face for Inspection.");
    }
    ImGui::PopStyleColor();
    ImGui::SameLine();

    // Button 3: Save Character Profile
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.32f, 0.82f, 0.9f));
    if (ImGui::Button(ICON_FA_SAVE "  Save Profile (.hela_char)")) {
        CharacterProfile prof = BuildProfileFromStudio(s);
        std::string filename = "assets/characters/";
        std::string cleanName = prof.Name;
        for (char& c : cleanName) {
            if (c == ' ' || c == '/' || c == '\\') c = '_';
            c = static_cast<char>(std::tolower(c));
        }
        filename += cleanName + ".hela_char";
        if (prof.SaveToFile(filename)) {
            ShowStatusMessage("Saved Character Profile: " + filename);
            AddLog("OK", "Human Studio: Profile saved successfully to " + filename,
                   ImVec4(0.5f, 0.85f, 1.0f, 1.0f));
        }
    }
    ImGui::PopStyleColor();

    ImGui::EndChild();
    ImGui::PopStyleColor();

    ImGui::End();
}

} // namespace Hela
