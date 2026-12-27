#include "MaterialAsset.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>
#include <iostream>
#include <glad/glad.h>

namespace Hela {

static bool IsStandaloneRoughnessPath(const std::string& path) {
    if (path.empty()) return false;
    std::string lower = path;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const bool looksLikeORM = (lower.find("_arm") != std::string::npos) ||
                              (lower.find("_orm") != std::string::npos) ||
                              (lower.find("metallicroughness") != std::string::npos) ||
                              (lower.find("metallic_roughness") != std::string::npos);
    if (looksLikeORM) return false;
    return (lower.find("_rough") != std::string::npos) ||
           (lower.find("roughness") != std::string::npos);
}

void MaterialAsset::LoadTextures() {
    if (!AlbedoMapPath.empty()) {
        AlbedoTexture = Texture2D::GetOrLoad(AlbedoMapPath, true);
    }
    if (!NormalMapPath.empty()) {
        NormalTexture = Texture2D::GetOrLoad(NormalMapPath, false);
    }
    if (!MetallicRoughnessMapPath.empty()) {
        if (IsStandaloneRoughnessPath(MetallicRoughnessMapPath)) {
            MetallicRoughnessTexture = Texture2D::GetOrLoadPackedORM(AOMapPath, MetallicRoughnessMapPath, "");
        } else {
            MetallicRoughnessTexture = Texture2D::GetOrLoad(MetallicRoughnessMapPath, false);
        }
    }
    if (!AOMapPath.empty()) {
        AOTexture = Texture2D::GetOrLoad(AOMapPath, false);
    }
    if (!EmissiveMapPath.empty()) {
        EmissiveTexture = Texture2D::GetOrLoad(EmissiveMapPath, true);
    }
    if (!ShadeTexturePath.empty()) {
        ShadeTexture = Texture2D::GetOrLoad(ShadeTexturePath, true);
    }
    if (!MatcapTexturePath.empty()) {
        MatcapTexture = Texture2D::GetOrLoad(MatcapTexturePath, true);
    }
}

void MaterialAsset::BindTextures(unsigned int albedoSlot, unsigned int normalSlot, unsigned int ormSlot, unsigned int emissiveSlot) const {
    if (AlbedoTexture && AlbedoTexture->GetRendererID() != 0) {
        AlbedoTexture->Bind(albedoSlot);
    } else if (auto def = Texture2D::GetDefaultWhite()) {
        def->Bind(albedoSlot);
    }
    if (NormalTexture && NormalTexture->GetRendererID() != 0) {
        NormalTexture->Bind(normalSlot);
    } else if (auto flat = Texture2D::GetDefaultFlatNormal()) {
        flat->Bind(normalSlot);
    }
    if (MetallicRoughnessTexture && MetallicRoughnessTexture->GetRendererID() != 0) {
        MetallicRoughnessTexture->Bind(ormSlot);
    }
    if (EmissiveTexture && EmissiveTexture->GetRendererID() != 0) {
        EmissiveTexture->Bind(emissiveSlot);
    }
}

bool MaterialAsset::Save(const std::string& path) {
    std::filesystem::path p(path);
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path());
    }

    std::ofstream out(path);
    if (!out.is_open()) {
        std::cerr << "[HELA MAT] Failed to open material file for writing: " << path << std::endl;
        return false;
    }

    out << "# HELA Engine Material Asset v1.0\n";
    out << "NAME " << Name << "\n";
    out << "BASE_COLOR " << BaseColor.x << " " << BaseColor.y << " " << BaseColor.z << "\n";
    out << "METALLIC " << Metallic << "\n";
    out << "ROUGHNESS " << Roughness << "\n";
    out << "AO " << AO << "\n";
    out << "EMISSIVE " << Emissive << "\n";
    out << "EMISSIVE_COLOR " << EmissiveColor.x << " " << EmissiveColor.y << " " << EmissiveColor.z << "\n";
    out << "UV_SCALE " << UVScale.x << " " << UVScale.y << "\n";
    out << "UV_OFFSET " << UVOffset.x << " " << UVOffset.y << "\n";
    out << "TRIPLANAR " << (UseTriplanar ? 1 : 0) << "\n";
    out << "TRIPLANAR_SCALE " << TriplanarScale << "\n";
    out << "DOUBLE_SIDED " << (DoubleSided ? 1 : 0) << "\n";
    out << "CLEAR_COAT " << ClearCoat << "\n";
    out << "CLEAR_COAT_ROUGHNESS " << ClearCoatRoughness << "\n";
    out << "ANISOTROPY " << Anisotropy << "\n";
    out << "SSS_STRENGTH " << SSSStrength << "\n";
    out << "SHADING_MODEL " << static_cast<int>(Shading) << "\n";
    if (AlphaMode != 0 || std::abs(AlphaCutoff - 0.5f) > 1e-4f) {
        out << "ALPHA_MODE " << static_cast<int>(AlphaMode) << "\n";
        out << "ALPHA_CUTOFF " << AlphaCutoff << "\n";
    }
    if (Shading != ShadingModel::PBR || OutlineWidth > 0.0f || OutlineWidthMode != 1 ||
        !ShadeTexturePath.empty() || !MatcapTexturePath.empty()) {
        out << "SHADE_COLOR " << ShadeColor.x << " " << ShadeColor.y << " " << ShadeColor.z << "\n";
        out << "SHADING_SHIFT " << ShadingShift << "\n";
        out << "SHADING_TOONY " << ShadingToony << "\n";
        out << "RIM_COLOR " << RimColor.x << " " << RimColor.y << " " << RimColor.z << "\n";
        out << "RIM_POWER " << RimPower << "\n";
        out << "RIM_LIFT " << RimLift << "\n";
        out << "OUTLINE_MODE " << static_cast<int>(OutlineWidthMode) << "\n";
        out << "OUTLINE_WIDTH " << OutlineWidth << "\n";
        out << "OUTLINE_COLOR " << OutlineColor.x << " " << OutlineColor.y << " " << OutlineColor.z << "\n";
        out << "OUTLINE_LIGHTING_MIX " << OutlineLightingMix << "\n";
        out << "GI_EQUALIZATION " << GiEqualization << "\n";
        out << "MATCAP_FACTOR " << MatcapFactor.x << " " << MatcapFactor.y << " " << MatcapFactor.z << "\n";
    }

    if (!AlbedoMapPath.empty()) out << "ALBEDO_MAP " << AlbedoMapPath << "\n";
    if (!NormalMapPath.empty()) out << "NORMAL_MAP " << NormalMapPath << "\n";
    if (!MetallicRoughnessMapPath.empty()) out << "ORM_MAP " << MetallicRoughnessMapPath << "\n";
    if (!AOMapPath.empty()) out << "AO_MAP " << AOMapPath << "\n";
    if (!EmissiveMapPath.empty()) out << "EMISSIVE_MAP " << EmissiveMapPath << "\n";
    if (!ShadeTexturePath.empty()) out << "SHADE_MAP " << ShadeTexturePath << "\n";
    if (!MatcapTexturePath.empty()) out << "MATCAP_MAP " << MatcapTexturePath << "\n";

    FilePath = path;
    std::cout << "[HELA MAT] Successfully saved material asset: " << path << std::endl;
    return true;
}

bool MaterialAsset::Load(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        std::cerr << "[HELA MAT] Failed to open material file for reading: " << path << std::endl;
        return false;
    }

    *this = MaterialAsset();
    FilePath = path;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;

        std::stringstream ss(line);
        std::string token;
        ss >> token;

        if (token == "NAME") {
            ss >> Name;
        } else if (token == "BASE_COLOR") {
            ss >> BaseColor.x >> BaseColor.y >> BaseColor.z;
        } else if (token == "METALLIC") {
            ss >> Metallic;
        } else if (token == "ROUGHNESS") {
            ss >> Roughness;
        } else if (token == "AO") {
            ss >> AO;
        } else if (token == "EMISSIVE") {
            ss >> Emissive;
        } else if (token == "EMISSIVE_COLOR") {
            ss >> EmissiveColor.x >> EmissiveColor.y >> EmissiveColor.z;
        } else if (token == "UV_SCALE") {
            ss >> UVScale.x >> UVScale.y;
        } else if (token == "UV_OFFSET") {
            ss >> UVOffset.x >> UVOffset.y;
        } else if (token == "TRIPLANAR") {
            int v = 0; ss >> v; UseTriplanar = (v != 0);
        } else if (token == "TRIPLANAR_SCALE") {
            ss >> TriplanarScale;
        } else if (token == "DOUBLE_SIDED") {
            int v = 0; ss >> v; DoubleSided = (v != 0);
        } else if (token == "CLEAR_COAT") {
            ss >> ClearCoat;
        } else if (token == "CLEAR_COAT_ROUGHNESS") {
            ss >> ClearCoatRoughness;
        } else if (token == "ANISOTROPY") {
            ss >> Anisotropy;
        } else if (token == "SSS_STRENGTH") {
            ss >> SSSStrength;
        } else if (token == "ALBEDO_MAP") {
            std::string p; ss >> p;
            if (p != "none" && p != "None" && p != "NONE") AlbedoMapPath = p;
        } else if (token == "NORMAL_MAP") {
            std::string p; ss >> p;
            if (p != "none" && p != "None" && p != "NONE") NormalMapPath = p;
        } else if (token == "ORM_MAP" || token == "ROUGHNESS_MAP") {
            std::string p; ss >> p;
            if (p != "none" && p != "None" && p != "NONE") MetallicRoughnessMapPath = p;
        } else if (token == "AO_MAP") {
            std::string p; ss >> p;
            if (p != "none" && p != "None" && p != "NONE") AOMapPath = p;
        } else if (token == "EMISSIVE_MAP") {
            std::string p; ss >> p;
            if (p != "none" && p != "None" && p != "NONE") EmissiveMapPath = p;
        } else if (token == "SHADING_MODEL") {
            int sm = 0; ss >> sm;
            if (sm == static_cast<int>(ShadingModel::AnimeCel)) Shading = ShadingModel::AnimeCel;
            else if (sm == static_cast<int>(ShadingModel::AnimeFoliage)) Shading = ShadingModel::AnimeFoliage;
            else Shading = ShadingModel::PBR;
        } else if (token == "ALPHA_MODE") {
            int am = 0; ss >> am;
            AlphaMode = static_cast<uint8_t>(std::clamp(am, 0, 2));
        } else if (token == "ALPHA_CUTOFF") {
            ss >> AlphaCutoff;
        } else if (token == "SHADE_COLOR") {
            ss >> ShadeColor.x >> ShadeColor.y >> ShadeColor.z;
        } else if (token == "SHADING_SHIFT") {
            ss >> ShadingShift;
        } else if (token == "SHADING_TOONY") {
            ss >> ShadingToony;
        } else if (token == "RIM_COLOR") {
            ss >> RimColor.x >> RimColor.y >> RimColor.z;
        } else if (token == "RIM_POWER") {
            ss >> RimPower;
        } else if (token == "RIM_LIFT") {
            ss >> RimLift;
        } else if (token == "OUTLINE_MODE") {
            int om = 1; ss >> om;
            OutlineWidthMode = static_cast<uint8_t>(std::clamp(om, 0, 2));
        } else if (token == "OUTLINE_WIDTH") {
            ss >> OutlineWidth;
        } else if (token == "OUTLINE_COLOR") {
            ss >> OutlineColor.x >> OutlineColor.y >> OutlineColor.z;
        } else if (token == "OUTLINE_LIGHTING_MIX") {
            ss >> OutlineLightingMix;
        } else if (token == "GI_EQUALIZATION") {
            ss >> GiEqualization;
        } else if (token == "MATCAP_FACTOR") {
            ss >> MatcapFactor.x >> MatcapFactor.y >> MatcapFactor.z;
        } else if (token == "SHADE_MAP") {
            std::string p; ss >> p;
            if (p != "none" && p != "None" && p != "NONE") ShadeTexturePath = p;
        } else if (token == "MATCAP_MAP") {
            std::string p; ss >> p;
            if (p != "none" && p != "None" && p != "NONE") MatcapTexturePath = p;
        }
    }

    LoadTextures();
    return true;
}

// =============================================================================
// MaterialManager Implementation
// =============================================================================
std::shared_ptr<MaterialAsset> MaterialManager::GetOrLoad(const std::string& path) {
    if (path.empty()) return nullptr;

    auto it = s_Materials.find(path);
    if (it != s_Materials.end()) {
        return it->second;
    }

    auto mat = std::make_shared<MaterialAsset>();
    if (mat->Load(path)) {
        s_Materials[path] = mat;
        return mat;
    }
    return nullptr;
}

std::shared_ptr<MaterialAsset> MaterialManager::CreateMaterial(const std::string& name, const std::string& savePath) {
    auto mat = std::make_shared<MaterialAsset>(name);
    if (!savePath.empty()) {
        mat->Save(savePath);
        s_Materials[savePath] = mat;
    }
    return mat;
}

void MaterialManager::Reload(const std::string& path) {
    auto it = s_Materials.find(path);
    if (it != s_Materials.end()) {
        it->second->Load(path);
    }
}

void MaterialManager::Clear() {
    s_Materials.clear();
}

size_t MaterialManager::PurgeUnused() {
    std::vector<std::shared_ptr<MaterialAsset>> removed;
    for (auto it = s_Materials.begin(); it != s_Materials.end();) {
        if (!it->second || it->second.use_count() == 1) {
            if (it->second) removed.push_back(it->second);
            it = s_Materials.erase(it);
        } else {
            ++it;
        }
    }
    const size_t count = removed.size();
    removed.clear();
    return count;
}

size_t MaterialManager::GetCacheSize() noexcept {
    return s_Materials.size();
}

} // namespace Hela
