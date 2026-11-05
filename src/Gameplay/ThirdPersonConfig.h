#pragma once

#include <string>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <iostream>
#include <algorithm>
#include <cctype>
#include "../Math/HelaMath.h"

namespace Hela {

// =============================================================================
// Data-driven Third Person Template Settings
// Every gameplay/camera "feel" value lives here, loaded from a plain text file
// (assets/config/third_person.cfg) and hot-reloaded while the engine is running.
// =============================================================================
struct ThirdPersonConfig {
    // ---- Movement ----
    float WalkSpeed        = 3.2f;
    float SprintSpeed      = 6.8f;
    float CrouchFactor     = 0.45f;   // multiplier applied while "slow down" is held
    float JumpForce        = 8.6f;
    float Gravity          = -24.0f;
    float EyeHeight        = 1.6f;
    float PlayerRadius     = 0.35f;

    // ---- Spring arm ----
    float ArmLength        = 3.40f;
    float AimArmLength     = 1.85f;
    float MinArmLength     = 0.40f;
    float CollisionPadding = 0.25f;
    float ArmRecoverSpeed  = 14.0f;   // how fast the arm eases back out after an obstacle
    Vec3  ShoulderOffset   = {0.45f, 0.20f, 0.0f};
    float AimShoulderX     = 0.62f;

    // ---- Camera lag / feel ----
    float PivotLagHorizontal = 16.0f; // higher = tighter follow
    float PivotLagVertical   = 9.0f;  // lower = smoother stairs/jumps
    float AimBlendSpeed      = 10.0f;

    // ---- Field of view ----
    float FovBase          = 60.0f;
    float FovSprintKick    = 7.0f;
    float FovAimDelta      = -14.0f;
    float FovBlendSpeed    = 6.0f;

    // ---- Look ----
    float MouseSensitivity = 0.12f;
    float PitchMin         = -75.0f;
    float PitchMax         = 80.0f;

    // ---- Trauma shake ----
    float ShakeDecay       = 2.4f;
    float ShakeFrequency   = 48.0f;
    float ShakeMaxYaw      = 0.055f;
    float ShakeMaxPitch    = 0.045f;

    // ---- Motion Matching speed bands (m/s) ----
    float MMWalkSpeed      = 3.2f;
    float MMSprintSpeed    = 5.8f;

    static std::string DefaultFileText() {
        return
"# =============================================================\n"
"#  HELA Third Person Template - gameplay & camera tuning\n"
"#  Edit and save this file while the game runs: it hot-reloads.\n"
"#  Vectors are written as three numbers: x y z\n"
"# =============================================================\n"
"\n[Movement]\n"
"WalkSpeed = 3.2\nSprintSpeed = 6.8\nCrouchFactor = 0.45\nJumpForce = 8.6\nGravity = -24.0\nEyeHeight = 1.6\nPlayerRadius = 0.35\n"
"\n[SpringArm]\n"
"ArmLength = 3.40\nAimArmLength = 1.85\nMinArmLength = 0.40\nCollisionPadding = 0.25\nArmRecoverSpeed = 14.0\nShoulderOffset = 0.45 0.20 0.0\nAimShoulderX = 0.62\n"
"\n[CameraFeel]\n"
"PivotLagHorizontal = 16.0\nPivotLagVertical = 9.0\nAimBlendSpeed = 10.0\n"
"\n[Fov]\n"
"FovBase = 60.0\nFovSprintKick = 7.0\nFovAimDelta = -14.0\nFovBlendSpeed = 6.0\n"
"\n[Look]\n"
"MouseSensitivity = 0.12\nPitchMin = -75.0\nPitchMax = 80.0\n"
"\n[Shake]\n"
"ShakeDecay = 2.4\nShakeFrequency = 48.0\nShakeMaxYaw = 0.055\nShakeMaxPitch = 0.045\n"
"\n[MotionMatching]\n"
"MMWalkSpeed = 3.2\nMMSprintSpeed = 5.8\n";
    }

    // Parses key=value text. Unknown keys are reported, bad numbers are ignored.
    bool Parse(const std::string& text) {
        std::istringstream in(text);
        std::string line;
        int lineNo = 0;
        while (std::getline(in, line)) {
            ++lineNo;
            size_t hash = line.find('#');
            if (hash != std::string::npos) line.erase(hash);
            Trim(line);
            if (line.empty() || line.front() == '[') continue;
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = line.substr(0, eq);
            std::string val = line.substr(eq + 1);
            Trim(key); Trim(val);
            if (!Assign(key, val)) {
                std::cerr << "[HELA CONFIG] third_person.cfg line " << lineNo
                          << ": unknown or invalid key '" << key << "'\n";
            }
        }
        Sanitize();
        return true;
    }

    // Keeps designer typos from breaking the game (negative arm lengths, etc.).
    void Sanitize() {
        WalkSpeed = std::max(WalkSpeed, 0.1f);
        SprintSpeed = std::max(SprintSpeed, WalkSpeed);
        CrouchFactor = std::clamp(CrouchFactor, 0.05f, 1.0f);
        Gravity = std::min(Gravity, -1.0f);
        EyeHeight = std::clamp(EyeHeight, 0.5f, 3.0f);
        PlayerRadius = std::clamp(PlayerRadius, 0.1f, 1.0f);
        MinArmLength = std::max(MinArmLength, 0.1f);
        ArmLength = std::max(ArmLength, MinArmLength);
        AimArmLength = std::clamp(AimArmLength, MinArmLength, ArmLength);
        FovBase = std::clamp(FovBase, 30.0f, 120.0f);
        PitchMin = std::clamp(PitchMin, -89.0f, 0.0f);
        PitchMax = std::clamp(PitchMax, 0.0f, 89.0f);
        MouseSensitivity = std::clamp(MouseSensitivity, 0.01f, 2.0f);
    }

private:
    static void Trim(std::string& s) {
        auto notSpace = [](unsigned char c) { return !std::isspace(c); };
        s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
        s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
    }
    static bool ToFloat(const std::string& v, float& out) {
        try { size_t n = 0; out = std::stof(v, &n); return n > 0; } catch (...) { return false; }
    }
    static bool ToVec3(const std::string& v, Vec3& out) {
        std::istringstream in(v);
        float x, y, z;
        if (!(in >> x >> y >> z)) return false;
        out = {x, y, z};
        return true;
    }
    bool Assign(const std::string& k, const std::string& v) {
        float f = 0.0f;
        #define HELA_CFG_F(name) if (k == #name) { if (!ToFloat(v, f)) return false; name = f; return true; }
        HELA_CFG_F(WalkSpeed) HELA_CFG_F(SprintSpeed) HELA_CFG_F(CrouchFactor) HELA_CFG_F(JumpForce)
        HELA_CFG_F(Gravity) HELA_CFG_F(EyeHeight) HELA_CFG_F(PlayerRadius)
        HELA_CFG_F(ArmLength) HELA_CFG_F(AimArmLength) HELA_CFG_F(MinArmLength) HELA_CFG_F(CollisionPadding)
        HELA_CFG_F(ArmRecoverSpeed) HELA_CFG_F(AimShoulderX)
        HELA_CFG_F(PivotLagHorizontal) HELA_CFG_F(PivotLagVertical) HELA_CFG_F(AimBlendSpeed)
        HELA_CFG_F(FovBase) HELA_CFG_F(FovSprintKick) HELA_CFG_F(FovAimDelta) HELA_CFG_F(FovBlendSpeed)
        HELA_CFG_F(MouseSensitivity) HELA_CFG_F(PitchMin) HELA_CFG_F(PitchMax)
        HELA_CFG_F(ShakeDecay) HELA_CFG_F(ShakeFrequency) HELA_CFG_F(ShakeMaxYaw) HELA_CFG_F(ShakeMaxPitch)
        HELA_CFG_F(MMWalkSpeed) HELA_CFG_F(MMSprintSpeed)
        #undef HELA_CFG_F
        if (k == "ShoulderOffset") return ToVec3(v, ShoulderOffset);
        return false;
    }
};

// =============================================================================
// Loads the config from disk, creates a commented default file if missing,
// and reports when the file changed so the game can hot-reload it.
// =============================================================================
class ThirdPersonConfigFile {
public:
    explicit ThirdPersonConfigFile(std::string path = "assets/config/third_person.cfg")
        : m_Path(std::move(path)) {}

    ThirdPersonConfig Load() {
        namespace fs = std::filesystem;
        std::error_code ec;
        if (!fs::exists(m_Path, ec)) {
            fs::create_directories(fs::path(m_Path).parent_path(), ec);
            std::ofstream out(m_Path);
            if (out) out << ThirdPersonConfig::DefaultFileText();
            std::cout << "[HELA CONFIG] Created default " << m_Path << "\n";
        }
        ThirdPersonConfig cfg;
        std::ifstream in(m_Path);
        if (in) {
            std::stringstream ss;
            ss << in.rdbuf();
            cfg.Parse(ss.str());
        }
        m_LastWrite = fs::last_write_time(m_Path, ec);
        return cfg;
    }

    // Returns true (and fills outCfg) when the file changed since the last load.
    bool PollChanged(float dt, ThirdPersonConfig& outCfg) {
        m_PollTimer += dt;
        if (m_PollTimer < 0.5f) return false;
        m_PollTimer = 0.0f;
        std::error_code ec;
        auto t = std::filesystem::last_write_time(m_Path, ec);
        if (ec || t == m_LastWrite) return false;
        outCfg = Load();
        std::cout << "[HELA CONFIG] Hot-reloaded " << m_Path << "\n";
        return true;
    }

    [[nodiscard]] const std::string& GetPath() const noexcept { return m_Path; }

private:
    std::string m_Path;
    std::filesystem::file_time_type m_LastWrite{};
    float m_PollTimer = 0.0f;
};

} // namespace Hela
