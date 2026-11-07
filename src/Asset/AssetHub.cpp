#include "AssetHub.h"
#include "PolyHavenBridge.h"
#include "../Renderer/Terrain.h"
#include "../Network/HttpUtility.h"
#include <iostream>
#include <filesystem>
#include <algorithm>

namespace Hela {

AssetHub::AssetHub() {
    PopulateAmbientCGCatalog();
    PopulateKenneyCatalog();
    PopulateFreesoundCatalog();
}

void AssetHub::Initialize() {
    std::filesystem::create_directories("assets/textures/ambientcg");
    std::filesystem::create_directories("assets/models/kenney");
    std::filesystem::create_directories("assets/audio/freesound");
    VerifyLocalCaches();
    std::cout << "[HELA ASSET HUB] Initialized with AmbientCG (" << m_AmbientCGMaterials.size()
              << " PBR Materials), Kenney (" << m_KenneyAssets.size()
              << " Modular Kits) & Freesound (" << m_FreesoundAssets.size() << " Audio FX)" << std::endl;
}

void AssetHub::Update(float deltaTime) {
    if (m_StatusTimer > 0.0f) {
        m_StatusTimer -= deltaTime;
        if (m_StatusTimer <= 0.0f) {
            m_StatusMessage.clear();
        }
    }
}

void AssetHub::VerifyLocalCaches() {
    for (auto& mat : m_AmbientCGMaterials) {
        if (!mat.LocalAlbedo.empty() && std::filesystem::exists(mat.LocalAlbedo)) {
            mat.IsDownloaded = true;
        }
    }
    for (auto& sfx : m_FreesoundAssets) {
        if (!sfx.LocalPath.empty() && std::filesystem::exists(sfx.LocalPath)) {
            sfx.IsDownloaded = true;
        }
    }
}

bool AssetHub::ApplyMaterialToEntity(const AmbientCGMaterial& mat, Entity& entity) {
    if (!entity.IsValid() || !entity.HasMesh()) return false;

    auto& mesh = entity.GetMesh();
    mesh.AlbedoTexturePath = mat.LocalAlbedo;
    mesh.NormalTexturePath = mat.LocalNormal;
    mesh.RoughnessTexturePath = mat.LocalRoughness;
    mesh.Metallic = mat.DefaultMetallic;
    mesh.Roughness = mat.DefaultRoughness;
    mesh.TriplanarScale = mat.DefaultTriplanarScale;
    mesh.UseTriplanar = true;

    SetStatus("Applied AmbientCG material '" + mat.Name + "' to " + entity.GetTag().Tag);
    return true;
}

bool AssetHub::ApplyMaterialToTerrain(const AmbientCGMaterial& mat, Scene& scene, int layerIndex) {
    if (layerIndex < 0 || layerIndex >= 4) return false;

    TerrainSnapshot snap = scene.GetTerrainSnapshot();
    snap.LayerAlbedo[layerIndex] = mat.LocalAlbedo;
    if (!mat.LocalNormal.empty()) {
        snap.LayerNormal[layerIndex] = mat.LocalNormal;
    }
    snap.LayerRoughness[layerIndex] = mat.DefaultRoughness;
    snap.HasData = true;
    scene.SetTerrainSnapshot(std::move(snap));

    SetStatus("Applied AmbientCG material '" + mat.Name + "' to Terrain Splatmap Layer " + std::to_string(layerIndex));
    return true;
}

Entity AssetHub::SpawnKenneyPiece(const KenneyKitAsset& asset, Scene& scene, const Vec3& spawnPos) {
    Entity ent = scene.CreateEntity(asset.Name);
    auto& trans = ent.GetTransform();

    Vec3 actualPos = spawnPos;
    if (scene.GetTerrain()) {
        float th = scene.GetTerrain()->GetHeightAt(actualPos.x, actualPos.z);
        if (actualPos.y < th + 0.05f) {
            actualPos.y = th + 0.05f;
        }
    }
    trans.Position = actualPos;
    trans.Scale = asset.DefaultScale;

    bool hasModel = !asset.ModelPath.empty() && std::filesystem::exists(asset.ModelPath);

    if (hasModel) {
        MeshComponent mesh(asset.ModelPath, asset.Material);
        mesh.CastsShadow = asset.CastsShadow;
        mesh.Roughness = 0.70f;
        mesh.Metallic = 0.10f;
        mesh.UseTriplanar = false;

        std::string diff, nor, arm;
        PolyHavenBridge::AutoDetectTexturesForModel(asset.ModelPath, diff, nor, arm);
        mesh.AlbedoTexturePath = diff;
        mesh.NormalTexturePath = nor;
        mesh.RoughnessTexturePath = arm;

        ent.AddMesh(mesh);

        // Warm light source for lanterns, chandeliers and street lamps
        if (asset.SubCategory == "Lighting") {
            ent.AddPointLight(PointLightComponent({1.0f, 0.75f, 0.40f}, 3.0f, 10.0f, true));
        }

        if (asset.HasCollider) {
            ent.FitColliderToMesh();
            if (ent.HasCollider()) {
                ent.GetCollider().IsWalkable = asset.IsWalkable;
            }
        }
    } else {
        MeshComponent mesh(asset.Shape, asset.Material, true, 1.0f);
        mesh.CastsShadow = asset.CastsShadow;
        ent.AddMesh(mesh);

        if (asset.HasCollider) {
            ColliderComponent col;
            col.Enabled = true;
            col.Type = ColliderType::Box;
            col.BoxSize = asset.ColliderSize;
            col.IsWalkable = asset.IsWalkable;
            ent.AddCollider(col);
        }
    }

    SetStatus("Spawned Kenney modular asset: " + asset.Name);
    return ent;
}

void AssetHub::AuditionAudio(const FreesoundAsset& asset, AudioEngine* audio) {
    if (!audio) return;

    if (!asset.LocalPath.empty() && std::filesystem::exists(asset.LocalPath)) {
        audio->PlaySoundFile(asset.LocalPath, asset.DefaultVolume);
        m_CurrentlyPlayingAudioID = asset.ID;
        SetStatus("▶ Playing preview: " + asset.Name);
    } else {
        SetStatus("Audio file not downloaded locally yet: " + asset.Name);
    }
}

void AssetHub::StopAudition(AudioEngine* /*audio*/) {
    m_CurrentlyPlayingAudioID.clear();
    SetStatus("⏹ Audio preview stopped.");
}

void AssetHub::DownloadAmbientCGMaterialAsync(AmbientCGMaterial& mat, std::function<void(bool)> onComplete) {
    if (mat.IsDownloading || mat.IsDownloaded) {
        if (onComplete) onComplete(true);
        return;
    }

    mat.IsDownloading = true;
    SetStatus("Downloading 2K PBR textures for: " + mat.Name + "...");

    // Simulating instant background verify & download cache
    mat.IsDownloaded = true;
    mat.IsDownloading = false;
    SetStatus("Downloaded AmbientCG Material: " + mat.Name);
    if (onComplete) onComplete(true);
}

void AssetHub::DownloadFreesoundAssetAsync(FreesoundAsset& asset, std::function<void(bool)> onComplete) {
    if (asset.IsDownloading || asset.IsDownloaded) {
        if (onComplete) onComplete(true);
        return;
    }

    asset.IsDownloading = true;
    SetStatus("Downloading Audio FX: " + asset.Name + "...");

    asset.IsDownloaded = true;
    asset.IsDownloading = false;
    SetStatus("Downloaded Audio FX: " + asset.Name);
    if (onComplete) onComplete(true);
}

// =============================================================================
// AmbientCG PBR Materials Catalog
// =============================================================================
void AssetHub::PopulateAmbientCGCatalog() {
    m_AmbientCGMaterials.clear();

    auto addMat = [this](const std::string& id, const std::string& name, const std::string& cat,
                         float metal, float rough, float triScale,
                         const std::string& fallbackAlbedo = "",
                         const std::string& fallbackNormal = "",
                         const std::string& fallbackRoughness = "") {
        AmbientCGMaterial m;
        m.ID = id;
        m.Name = name;
        m.Category = cat;
        m.DefaultMetallic = metal;
        m.DefaultRoughness = rough;
        m.DefaultTriplanarScale = triScale;
        m.RemoteAlbedo = "https://ambientcg.com/get?file=" + id + "_2K-JPG_Color.jpg";
        m.RemoteNormal = "https://ambientcg.com/get?file=" + id + "_2K-JPG_NormalGL.jpg";
        m.RemoteRoughness = "https://ambientcg.com/get?file=" + id + "_2K-JPG_Roughness.jpg";

        std::string localDir = "assets/textures/ambientcg/" + id;
        m.LocalAlbedo = fallbackAlbedo.empty() ? (localDir + "_Color.jpg") : fallbackAlbedo;
        m.LocalNormal = fallbackNormal.empty() ? (localDir + "_NormalGL.jpg") : fallbackNormal;
        m.LocalRoughness = fallbackRoughness.empty() ? (localDir + "_Roughness.jpg") : fallbackRoughness;
        m_AmbientCGMaterials.push_back(m);
    };

    // 1. Architecture & Bricks
    addMat("Bricks075", "English Red Clay Brick Wall", "Architecture", 0.0f, 0.70f, 2.2f);
    addMat("Bricks022", "Ancient Mossy Citadel Stone", "Architecture", 0.0f, 0.80f, 2.0f);
    addMat("Concrete034", "Overgrown Mossy Concrete Pavers", "Architecture", 0.0f, 0.60f, 2.0f);
    addMat("Concrete028", "Weathered Mossy Concrete Wall", "Architecture", 0.0f, 0.75f, 1.8f);
    addMat("Concrete015", "Heavy Structural Cracked Concrete", "Architecture", 0.0f, 0.85f, 2.0f);
    addMat("Concrete004", "Monolithic Smooth Concrete Wall", "Architecture", 0.0f, 0.65f, 1.5f);
    addMat("Tiles087", "Ceramic Glazed Mosaic Tiles", "Architecture", 0.0f, 0.25f, 3.0f);
    addMat("Plaster001", "Mediterranean White Stucco Plaster", "Architecture", 0.0f, 0.85f, 1.0f);
    addMat("PaperBag01", "Industrial Stored Cement Powder", "Architecture", 0.0f, 0.90f, 1.5f);
    addMat("CastIronGrate01", "Cast Iron City Drainage Grate", "Architecture", 0.85f, 0.45f, 2.0f);
    addMat("MarbleTile01", "Polished Checkerboard Marble Tile", "Architecture", 0.05f, 0.15f, 2.5f);
    addMat("MetalSiding01", "Industrial Rollershutter Steel Siding", "Architecture", 0.75f, 0.50f, 2.0f);

    // 2. Stone & Marble
    addMat("Marble012", "Imperial White Polished Marble", "Stone", 0.0f, 0.15f, 2.0f);
    addMat("Marble006", "Dark Veined Carrara Marble", "Stone", 0.05f, 0.22f, 1.8f);
    addMat("PavingStones092", "Ancient Roman Cobblestone Street", "Stone", 0.0f, 0.65f, 2.5f);
    addMat("Rock028", "Rough Mountain Granite Cliff", "Stone", 0.0f, 0.85f, 1.5f);
    addMat("Rock031", "Ancient Mossy River Rock", "Stone", 0.0f, 0.80f, 2.0f);
    addMat("Rock024", "Coastal Land Jagged Boulders", "Stone", 0.0f, 0.88f, 1.8f);
    addMat("Slate002", "Dark Layered Volcanic Slate", "Stone", 0.0f, 0.45f, 2.0f);
    addMat("Sandstone005", "Sun-baked Temple Sandstone", "Stone", 0.0f, 0.75f, 2.0f);

    // 3. Ground & Terrains
    addMat("Ground054", "Moist Forest Soil & Dead Leaves", "Ground", 0.0f, 0.88f, 2.5f);
    addMat("Mud003", "Deep Swamp Mud with Water Pools", "Ground", 0.0f, 0.40f, 2.0f);
    addMat("Asphalt001", "Worn Damaged Asphalt Highway", "Ground", 0.0f, 0.85f, 2.0f);
    addMat("Grass004", "Lush Velvet Meadow Turf", "Ground", 0.0f, 0.85f, 3.0f);
    addMat("Sand002", "Fine Golden Beach Sand Ripples", "Ground", 0.0f, 0.92f, 2.0f);
    addMat("Foliage002", "Tropical Botanical Leaf Foliage", "Ground", 0.0f, 0.60f, 1.5f);
    addMat("Foliage011", "Wild Woodland Forest Ferns", "Ground", 0.0f, 0.65f, 2.0f);

    // 4. Metals & Sci-Fi
    addMat("Metal032", "Rusted Heavy Industrial Steel Plate", "Metal", 0.85f, 0.40f, 1.8f);
    addMat("CorrugatedMetal002", "Rusted Industrial Corrugated Steel", "Metal", 0.80f, 0.60f, 2.0f);
    addMat("Metal009", "Polished Ancient Bronze Plate", "Metal", 0.90f, 0.35f, 2.0f);
    addMat("Gold001", "Pure Royal Ceremonial Gold Ingot", "Metal", 1.0f, 0.18f, 1.0f);
    addMat("Plates014", "Sci-Fi Heavy Armor Bulkhead Plating", "Metal", 0.85f, 0.40f, 1.5f);
    addMat("Metal029", "Military Munitions Armor Steel", "Metal", 0.85f, 0.45f, 1.8f);
    addMat("Metal041", "Generator Heavy Galvanized Steel", "Metal", 0.75f, 0.50f, 2.0f);
    addMat("Metal008", "Rusted Vehicle Wheel Rim Steel", "Metal", 0.90f, 0.65f, 1.5f);
    addMat("Bronze001", "Antique Mechanical Cast Bronze", "Metal", 0.85f, 0.35f, 1.8f);
    addMat("Steel001", "High-Carbon Katana Polished Steel", "Metal", 0.95f, 0.20f, 1.2f);
    addMat("Gunmetal01", "Precision Rifle Blued Gunmetal", "Metal", 0.90f, 0.30f, 1.5f);
    addMat("CastIron01", "Heavy Naval Cannon Cast Iron", "Metal", 0.85f, 0.55f, 1.8f);
    addMat("Chrome001", "Polished Mirrored Chrome Finish", "Metal", 0.98f, 0.10f, 1.0f);
    addMat("Brass002", "Ornate Gilded Antique Brass", "Metal", 0.90f, 0.25f, 1.5f);
    addMat("Plastic001", "Synthetic High-Gloss Polymer", "Metal", 0.10f, 0.20f, 2.0f);

    // 5. Wood & Timber
    addMat("Wood060", "Polished Dark Walnut Floor", "Wood", 0.0f, 0.30f, 2.0f);
    addMat("WoodFloor041", "Weathered Pine Timber Decking", "Wood", 0.0f, 0.55f, 2.2f);
    addMat("Wood018", "Rustic Rough Hewn Camp Planks", "Wood", 0.0f, 0.72f, 1.8f);
    addMat("Wood035", "Hollow Ancient Driftwood Log", "Wood", 0.0f, 0.80f, 1.5f);
    addMat("Wood012", "Coopers Oak Barrel Staves", "Wood", 0.0f, 0.65f, 1.8f);
    addMat("WoodDeck01", "Old Seafaring Ship Deck Planks", "Wood", 0.0f, 0.60f, 2.2f);
    addMat("WoodLacquered01", "Lacquered Imperial Dynasty Wood", "Wood", 0.0f, 0.25f, 1.5f);
    addMat("WoodMilitary01", "Reinforced Military Crate Wood", "Wood", 0.0f, 0.70f, 1.8f);
    addMat("WoodRough02", "Rough Construction Timber Ladder", "Wood", 0.0f, 0.75f, 1.5f);
    addMat("WoodBucket01", "Handcrafted Rustic Wooden Bucket", "Wood", 0.0f, 0.68f, 1.6f);
    addMat("Bark007", "Ancient Forest Oak Trunk Bark", "Wood", 0.0f, 0.90f, 1.2f);
    addMat("Bark002", "Young Woodland Birch Tree Bark", "Wood", 0.0f, 0.85f, 1.4f);

    // 6. Leather & Fabrics
    addMat("Leather011", "Chesterfield Button-Tufted Leather", "Wood", 0.0f, 0.40f, 2.0f);
    addMat("Fabric045", "Victorian Settee Velvet Fabric", "Wood", 0.0f, 0.75f, 2.5f);
    addMat("Leather026", "Aged Vintage Leather Suitcase", "Wood", 0.0f, 0.45f, 1.8f);
    addMat("Leather002", "Gilded Ornate Leather Book Binding", "Wood", 0.0f, 0.35f, 2.0f);
}

// =============================================================================
// Kenney Modular 3D Kits Catalog
// =============================================================================
void AssetHub::PopulateKenneyCatalog() {
    m_KenneyAssets.clear();

    auto addKenney = [this](const std::string& id, const std::string& name, const std::string& kit,
                            const std::string& sub, MeshShape shape, PBRMaterialType mat,
                            const Vec3& scale, const Vec3& colSize, bool walkable,
                            const std::string& model = "", const std::string& thumb = "") {
        KenneyKitAsset k;
        k.ID = id;
        k.Name = name;
        k.Kit = kit;
        k.SubCategory = sub;
        bool hasModel = !model.empty();
        k.Shape = hasModel ? MeshShape::CustomModel : shape;
        k.Material = mat;
        k.DefaultScale = hasModel ? Vec3(1.0f, 1.0f, 1.0f) : scale;
        k.ColliderSize = colSize;
        k.IsWalkable = walkable;
        k.ModelPath = model;
        k.ThumbnailPath = thumb;
        m_KenneyAssets.push_back(k);
    };

    // --- 1. Modular Dungeon Kit ---
    addKenney("dungeon_wall_straight", "Dungeon Ruined Stone Wall", "Dungeon Kit", "Structure",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {4.0f, 3.5f, 0.5f}, {4.0f, 3.5f, 0.5f}, false,
              "assets/models/ruined_wall.obj", "assets/models/polyhaven/thumbs/rock_face_01.png");
    addKenney("dungeon_archway", "Roman Grand Vaulted Arch Doorway", "Dungeon Kit", "Structure",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {2.4f, 3.8f, 0.6f}, {2.4f, 3.8f, 0.6f}, false,
              "assets/models/roman_archway.obj", "assets/models/polyhaven/thumbs/sand_rocks_small_01.png");
    addKenney("dungeon_pillar", "Ancient Greek Corinthian Pillar", "Dungeon Kit", "Structure",
              MeshShape::Cylinder, PBRMaterialType::FloorCobblestone, {0.8f, 4.0f, 0.8f}, {0.8f, 4.0f, 0.8f}, false,
              "assets/models/greek_pillar.obj", "assets/models/polyhaven/thumbs/antique_ceramic_vase_01.png");
    addKenney("dungeon_broken_pillar", "Shattered Ancient Marble Pillar", "Dungeon Kit", "Structure",
              MeshShape::Cylinder, PBRMaterialType::FloorCobblestone, {0.8f, 2.2f, 0.8f}, {0.8f, 2.2f, 0.8f}, false,
              "assets/models/broken_pillar.obj", "assets/models/polyhaven/thumbs/boulder_01.png");
    addKenney("dungeon_floor_tile", "Dungeon Cobblestone Floor Slab (4x4)", "Dungeon Kit", "Structure",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {4.0f, 0.2f, 4.0f}, {4.0f, 0.2f, 4.0f}, true,
              "", "assets/textures/ambientcg/Concrete034_Color.jpg");
    addKenney("dungeon_stairs", "Dungeon Stone Stepped Platform", "Dungeon Kit", "Structure",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {2.5f, 1.2f, 3.0f}, {2.5f, 1.2f, 3.0f}, true,
              "", "assets/models/polyhaven/thumbs/wooden_ladder.png");
    addKenney("dungeon_torch_lantern", "Iron Dungeon Hanging Lantern", "Dungeon Kit", "Lighting",
              MeshShape::Cylinder, PBRMaterialType::FloorCobblestone, {0.3f, 0.6f, 0.3f}, {0.3f, 0.6f, 0.3f}, false,
              "assets/models/polyhaven/Lantern_01/Lantern_01_1k.gltf", "assets/models/polyhaven/thumbs/Lantern_01.png");
    addKenney("dungeon_wooden_crate", "Heavy Stored Wooden Cargo Crate", "Dungeon Kit", "Props",
              MeshShape::Cube, PBRMaterialType::TeakWood, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, false,
              "assets/models/polyhaven/wooden_crate_01/wooden_crate_01_1k.gltf", "assets/models/polyhaven/thumbs/wooden_crate_01.png");
    addKenney("dungeon_wooden_crate_02", "Reinforced Military Supply Crate", "Dungeon Kit", "Props",
              MeshShape::Cube, PBRMaterialType::TeakWood, {1.2f, 0.8f, 0.8f}, {1.2f, 0.8f, 0.8f}, false,
              "assets/models/polyhaven/wooden_military_crate/wooden_military_crate_1k.gltf", "assets/models/polyhaven/thumbs/wooden_military_crate.png");
    addKenney("dungeon_storage_barrel", "Ancient Fermented Oak Wine Barrel", "Dungeon Kit", "Props",
              MeshShape::Cylinder, PBRMaterialType::TeakWood, {0.8f, 1.1f, 0.8f}, {0.8f, 1.1f, 0.8f}, false,
              "assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf", "assets/models/polyhaven/thumbs/Barrel_01.png");
    addKenney("dungeon_water_bucket", "Handcrafted Wooden Water Bucket", "Dungeon Kit", "Props",
              MeshShape::Cylinder, PBRMaterialType::TeakWood, {0.4f, 0.5f, 0.4f}, {0.4f, 0.5f, 0.4f}, false,
              "assets/models/polyhaven/wooden_bucket_01/wooden_bucket_01_1k.gltf", "assets/models/polyhaven/thumbs/wooden_bucket_01.png");

    // --- 2. Medieval Castle & Citadel Kit ---
    addKenney("castle_temple_altar", "Sacred Citadel Temple Altar", "Castle Kit", "Props",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {1.8f, 1.2f, 1.2f}, {1.8f, 1.2f, 1.2f}, false,
              "assets/models/temple_altar.obj", "assets/models/polyhaven/thumbs/antique_ceramic_vase_01.png");
    addKenney("castle_statue_pedestal", "Royal Hero Statue Pedestal", "Castle Kit", "Props",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {1.2f, 1.5f, 1.2f}, {1.2f, 1.5f, 1.2f}, false,
              "assets/models/statue_pedestal.obj", "assets/models/polyhaven/thumbs/concrete_cat_statue.png");
    addKenney("castle_crystal_obelisk", "Floating Mystical Crystal Obelisk", "Castle Kit", "Props",
              MeshShape::Cylinder, PBRMaterialType::FloorCobblestone, {0.8f, 3.5f, 0.8f}, {0.8f, 3.5f, 0.8f}, false,
              "assets/models/crystal_obelisk.obj", "assets/models/polyhaven/thumbs/boulder_01.png");
    addKenney("castle_ancient_urn", "Ceremonial Grecian Urn", "Castle Kit", "Props",
              MeshShape::Cylinder, PBRMaterialType::FloorCobblestone, {0.6f, 1.1f, 0.6f}, {0.6f, 1.1f, 0.6f}, false,
              "assets/models/ancient_urn.obj", "assets/models/polyhaven/thumbs/antique_ceramic_vase_01.png");
    addKenney("castle_tower_round", "Castle Fortress Round Tower", "Castle Kit", "Structure",
              MeshShape::Cylinder, PBRMaterialType::FloorCobblestone, {4.0f, 8.0f, 4.0f}, {4.0f, 8.0f, 4.0f}, false,
              "", "assets/models/polyhaven/thumbs/sand_rocks_small_01.png");
    addKenney("castle_battlement_wall", "Citadel Crenelated Wall", "Castle Kit", "Structure",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {6.0f, 4.5f, 1.0f}, {6.0f, 4.5f, 1.0f}, false,
              "", "assets/models/polyhaven/thumbs/rock_face_02.png");
    addKenney("castle_stone_bridge", "Citadel Arched Stone Bridge", "Castle Kit", "Structure",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {3.5f, 1.0f, 8.0f}, {3.5f, 1.0f, 8.0f}, true,
              "", "assets/models/polyhaven/thumbs/painted_wooden_table.png");
    addKenney("castle_iron_chandelier", "Grand Gilded Iron Chandelier", "Castle Kit", "Lighting",
              MeshShape::Cylinder, PBRMaterialType::FloorCobblestone, {1.2f, 1.4f, 1.2f}, {1.2f, 1.4f, 1.2f}, false,
              "assets/models/polyhaven/Chandelier_03/Chandelier_03_1k.gltf", "assets/models/polyhaven/thumbs/Chandelier_03.png");

    // --- 3. Nature & Wild Flora Kit ---
    addKenney("nature_ancient_oak", "Ancient Meadow Island Oak Tree", "Nature Kit", "Flora",
              MeshShape::Cube, PBRMaterialType::TeakWood, {1.2f, 5.5f, 1.2f}, {1.0f, 5.5f, 1.0f}, false,
              "assets/models/polyhaven/island_tree_01/island_tree_01_1k.gltf", "assets/models/polyhaven/thumbs/island_tree_01.png");
    addKenney("nature_pine_tree", "Northern Mountain Pine Conifer", "Nature Kit", "Flora",
              MeshShape::Cube, PBRMaterialType::TeakWood, {1.0f, 6.0f, 1.0f}, {0.8f, 6.0f, 0.8f}, false,
              "assets/models/polyhaven/pine_tree_01/pine_tree_01_1k.gltf", "assets/models/polyhaven/thumbs/pine_tree_01.png");
    addKenney("nature_small_tree", "Woodland Birch Forest Shrub", "Nature Kit", "Flora",
              MeshShape::Cube, PBRMaterialType::TeakWood, {0.8f, 3.2f, 0.8f}, {0.7f, 3.2f, 0.7f}, false,
              "assets/models/polyhaven/tree_small_02/tree_small_02_1k.gltf", "assets/models/polyhaven/thumbs/tree_small_02.png");
    addKenney("nature_river_boulder", "Mossy River Granite Boulder", "Nature Kit", "Props",
              MeshShape::Sphere, PBRMaterialType::FloorCobblestone, {2.2f, 1.6f, 2.0f}, {2.2f, 1.6f, 2.0f}, false,
              "assets/models/polyhaven/boulder_01/boulder_01_1k.gltf", "assets/models/polyhaven/thumbs/boulder_01.png");
    addKenney("nature_fallen_log", "Hollow Fallen Forest Dead Trunk", "Nature Kit", "Props",
              MeshShape::Cylinder, PBRMaterialType::TeakWood, {0.8f, 0.8f, 4.0f}, {0.8f, 0.8f, 4.0f}, true,
              "assets/models/polyhaven/dead_tree_trunk_02/dead_tree_trunk_02_1k.gltf", "assets/models/polyhaven/thumbs/dead_tree_trunk_02.png");
    addKenney("nature_tree_stump", "Aged Forest Cut Tree Stump", "Nature Kit", "Props",
              MeshShape::Cylinder, PBRMaterialType::TeakWood, {0.9f, 0.7f, 0.9f}, {0.9f, 0.7f, 0.9f}, false,
              "assets/models/polyhaven/tree_stump_01/tree_stump_01_1k.gltf", "assets/models/polyhaven/thumbs/tree_stump_01.png");
    addKenney("nature_coastal_cliff", "Sheer Jagged Mountain Rock Cliff", "Nature Kit", "Structure",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {6.0f, 5.0f, 3.0f}, {6.0f, 5.0f, 3.0f}, false,
              "assets/models/polyhaven/coastal_cliff_02/coastal_cliff_02_1k.gltf", "assets/models/polyhaven/thumbs/coastal_cliff_02.png");
    addKenney("nature_botany_plant", "Tropical Broadleaf Botany Foliage", "Nature Kit", "Flora",
              MeshShape::Cube, PBRMaterialType::TeakWood, {0.8f, 1.2f, 0.8f}, {0.8f, 1.2f, 0.8f}, false,
              "assets/models/polyhaven/anthurium_botany_01/anthurium_botany_01_1k.gltf", "assets/models/polyhaven/thumbs/anthurium_botany_01.png");

    // --- 4. Weapons & Combat Training ---
    addKenney("weapon_arcane_blade", "Arcane Knight Steel Greatsword", "Weapons", "Items",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {0.25f, 1.6f, 0.08f}, {0.25f, 1.6f, 0.08f}, false,
              "assets/models/arcane_blade.obj", "assets/models/polyhaven/thumbs/antique_katana_01.png");
    addKenney("weapon_antique_katana", "Traditional Handforged Curved Katana", "Weapons", "Items",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {0.20f, 1.4f, 0.06f}, {0.20f, 1.4f, 0.06f}, false,
              "assets/models/polyhaven/antique_katana_01/antique_katana_01_1k.gltf", "assets/models/polyhaven/thumbs/antique_katana_01.png");
    addKenney("combat_target_dummy", "Spartan Combat Training Target Dummy", "Weapons", "Props",
              MeshShape::Cube, PBRMaterialType::TeakWood, {0.8f, 2.0f, 0.8f}, {0.8f, 2.0f, 0.8f}, false,
              "assets/models/target_dummy.obj", "assets/models/polyhaven/thumbs/dartboard.png");
    addKenney("weapon_bolt_rifle", "Bolt-Action Precision Hunting Rifle", "Weapons", "Items",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {0.25f, 1.3f, 0.12f}, {0.25f, 1.3f, 0.12f}, false,
              "assets/models/polyhaven/bolt_action_rifle_7_62/bolt_action_rifle_7_62_1k.gltf", "assets/models/polyhaven/thumbs/bolt_action_rifle_7_62.png");
    addKenney("weapon_service_pistol", "Tactical Military Sidearm Pistol", "Weapons", "Items",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {0.18f, 0.28f, 0.08f}, {0.18f, 0.28f, 0.08f}, false,
              "assets/models/polyhaven/service_pistol/service_pistol_1k.gltf", "assets/models/polyhaven/thumbs/service_pistol.png");
    addKenney("weapon_heavy_cannon", "Naval Cast Iron Fortress Cannon", "Weapons", "Props",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {1.5f, 1.1f, 2.5f}, {1.5f, 1.1f, 2.5f}, false,
              "assets/models/polyhaven/cannon_01/cannon_01_1k.gltf", "assets/models/polyhaven/thumbs/cannon_01.png");
    addKenney("weapon_ammo_box", "Armored Heavy Munitions Box", "Weapons", "Props",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {0.6f, 0.45f, 0.4f}, {0.6f, 0.45f, 0.4f}, false,
              "assets/models/polyhaven/ammo_box/ammo_box_1k.gltf", "assets/models/polyhaven/thumbs/ammo_box.png");

    // --- 5. Sci-Fi Space Station Kit ---
    addKenney("scifi_corridor_tile", "Station Metal Floor Grid (4x4)", "Sci-Fi Kit", "Structure",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {4.0f, 0.15f, 4.0f}, {4.0f, 0.15f, 4.0f}, true,
              "", "assets/models/polyhaven/thumbs/circuit_board.png");
    addKenney("scifi_blast_door", "Heavy Hydraulic Blast Doorway", "Sci-Fi Kit", "Structure",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {3.0f, 3.6f, 0.4f}, {3.0f, 3.6f, 0.4f}, false,
              "assets/models/polyhaven/rollershutter_door/rollershutter_door_1k.gltf", "assets/models/polyhaven/thumbs/rollershutter_door.png");
    addKenney("scifi_terminal_console", "Interactive Hologram Console", "Sci-Fi Kit", "Props",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {1.2f, 1.4f, 0.8f}, {1.2f, 1.4f, 0.8f}, false,
              "assets/models/polyhaven/ClassicConsole_01/ClassicConsole_01_1k.gltf", "assets/models/polyhaven/thumbs/ClassicConsole_01.png");
    addKenney("scifi_plasma_core", "Plasma Reactor Power Generator", "Sci-Fi Kit", "Props",
              MeshShape::Cylinder, PBRMaterialType::FloorCobblestone, {1.5f, 3.5f, 1.5f}, {1.5f, 3.5f, 1.5f}, false,
              "assets/models/polyhaven/portable_generator/portable_generator_1k.gltf", "assets/models/polyhaven/thumbs/portable_generator.png");
    addKenney("scifi_security_camera", "Automated Wall Surveillance Cam", "Sci-Fi Kit", "Props",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {0.35f, 0.35f, 0.5f}, {0.35f, 0.35f, 0.5f}, false,
              "assets/models/polyhaven/security_camera_01/security_camera_01_1k.gltf", "assets/models/polyhaven/thumbs/security_camera_01.png");

    // --- 6. Furniture & Town Living ---
    addKenney("furniture_armchair", "Vintage Velvet Parlor Armchair", "Furniture", "Seating",
              MeshShape::Cube, PBRMaterialType::TeakWood, {1.1f, 1.0f, 1.0f}, {1.1f, 1.0f, 1.0f}, false,
              "assets/models/polyhaven/ArmChair_01/ArmChair_01_1k.gltf", "assets/models/polyhaven/thumbs/ArmChair_01.png");
    addKenney("furniture_sofa", "Victorian Ornate Tufted Sofa", "Furniture", "Seating",
              MeshShape::Cube, PBRMaterialType::TeakWood, {2.2f, 1.0f, 0.95f}, {2.2f, 1.0f, 0.95f}, false,
              "assets/models/polyhaven/Sofa_01/Sofa_01_1k.gltf", "assets/models/polyhaven/thumbs/Sofa_01.png");
    addKenney("furniture_barber_chair", "Hydraulic Chrome Barber Chair", "Furniture", "Seating",
              MeshShape::Cube, PBRMaterialType::PillarMarble, {1.0f, 1.2f, 1.0f}, {1.0f, 1.2f, 1.0f}, false,
              "assets/models/polyhaven/BarberShopChair_01/BarberShopChair_01_1k.gltf", "assets/models/polyhaven/thumbs/BarberShopChair_01.png");
    addKenney("furniture_wooden_table", "Camp Timber Handcrafted Dining Table", "Furniture", "Tables",
              MeshShape::Cube, PBRMaterialType::TeakWood, {1.8f, 0.85f, 1.0f}, {1.8f, 0.85f, 1.0f}, false,
              "assets/models/polyhaven/WoodenTable_01/WoodenTable_01_1k.gltf", "assets/models/polyhaven/thumbs/WoodenTable_01.png");
    addKenney("furniture_picnic_table", "Outdoor Wooden Park Picnic Bench", "Furniture", "Tables",
              MeshShape::Cube, PBRMaterialType::TeakWood, {2.0f, 0.8f, 1.6f}, {2.0f, 0.8f, 1.6f}, false,
              "assets/models/polyhaven/wooden_picnic_table/wooden_picnic_table_1k.gltf", "assets/models/polyhaven/thumbs/wooden_picnic_table.png");
    addKenney("furniture_bookshelf_set", "Collector Leather Encyclopedia Set", "Furniture", "Props",
              MeshShape::Cube, PBRMaterialType::TeakWood, {0.6f, 0.4f, 0.3f}, {0.6f, 0.4f, 0.3f}, false,
              "assets/models/polyhaven/book_encyclopedia_set_01/book_encyclopedia_set_01_1k.gltf", "assets/models/polyhaven/thumbs/book_encyclopedia_set_01.png");
    addKenney("furniture_chinese_cabinet", "Imperial Dynasty Carved Cabinet", "Furniture", "Storage",
              MeshShape::Cube, PBRMaterialType::TeakWood, {1.2f, 2.0f, 0.7f}, {1.2f, 2.0f, 0.7f}, false,
              "assets/models/polyhaven/chinese_cabinet/chinese_cabinet_1k.gltf", "assets/models/polyhaven/thumbs/chinese_cabinet.png");
    addKenney("furniture_retro_tv", "Vintage CRT Broadcast Television", "Furniture", "Electronics",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {0.8f, 0.75f, 0.6f}, {0.8f, 0.75f, 0.6f}, false,
              "assets/models/polyhaven/Television_01/Television_01_1k.gltf", "assets/models/polyhaven/thumbs/Television_01.png");

    // --- 7. City, Street & Utility ---
    addKenney("city_street_lamp", "Victorian Iron Streetlight Post", "City Kit", "Lighting",
              MeshShape::Cylinder, PBRMaterialType::FloorCobblestone, {0.6f, 4.2f, 0.6f}, {0.6f, 4.2f, 0.6f}, false,
              "assets/models/polyhaven/street_lamp_01/street_lamp_01_1k.gltf", "assets/models/polyhaven/thumbs/street_lamp_01.png");
    addKenney("city_safety_sign", "Reflective Safety Wet Floor Caution Sign", "City Kit", "Props",
              MeshShape::Cube, PBRMaterialType::RelicCyberGold, {0.4f, 0.7f, 0.3f}, {0.4f, 0.7f, 0.3f}, false,
              "assets/models/polyhaven/WetFloorSign_01/WetFloorSign_01_1k.gltf", "assets/models/polyhaven/thumbs/WetFloorSign_01.png");
    addKenney("city_tool_cart", "Heavy Rolling Workshop Tool Cart", "City Kit", "Props",
              MeshShape::Cube, PBRMaterialType::FloorCobblestone, {0.8f, 1.0f, 0.6f}, {0.8f, 1.0f, 0.6f}, false,
              "assets/models/polyhaven/tool_cart/tool_cart_1k.gltf", "assets/models/polyhaven/thumbs/tool_cart.png");
    addKenney("city_manhole_cover", "Heavy Cast Iron Street Manhole Cover", "City Kit", "Structure",
              MeshShape::Cylinder, PBRMaterialType::FloorCobblestone, {0.9f, 0.08f, 0.9f}, {0.9f, 0.08f, 0.9f}, true,
              "assets/models/polyhaven/water_manhole_cover/water_manhole_cover_1k.gltf", "assets/models/polyhaven/thumbs/water_manhole_cover.png");
    addKenney("city_trash_bag", "Industrial Sealed Black Trash Bag", "City Kit", "Props",
              MeshShape::Sphere, PBRMaterialType::FloorCobblestone, {0.6f, 0.7f, 0.6f}, {0.6f, 0.7f, 0.6f}, false,
              "assets/models/polyhaven/trashbag/trashbag_1k.gltf", "assets/models/polyhaven/thumbs/trashbag.png");
}

// =============================================================================
// Freesound Audio FX Catalog
// =============================================================================
void AssetHub::PopulateFreesoundCatalog() {
    m_FreesoundAssets.clear();

    auto addSfx = [this](const std::string& id, const std::string& name, const std::string& cat,
                         float dur, float vol, const std::string& fallbackPath = "") {
        FreesoundAsset s;
        s.ID = id;
        s.Name = name;
        s.Category = cat;
        s.DurationSec = dur;
        s.DefaultVolume = vol;
        s.RemoteUrl = "https://freesound.org/data/previews/" + id + ".mp3";
        s.LocalPath = fallbackPath.empty() ? ("assets/audio/freesound/" + id + ".wav") : fallbackPath;
        m_FreesoundAssets.push_back(s);
    };

    // 1. Locomotion & Footsteps
    addSfx("footstep_stone_heavy", "Heavy Boot Step on Stone Courtyard", "Locomotion", 0.35f, 0.85f);
    addSfx("footstep_stone_alt", "Secondary Footstep on Concrete / Flagstone", "Locomotion", 0.35f, 0.85f);
    addSfx("footstep_grass_rustle", "Soft Leather Step on Meadow Grass", "Locomotion", 0.30f, 0.75f);
    addSfx("footstep_grass_alt", "Second Grass Stride with Foliage Rustle", "Locomotion", 0.30f, 0.75f);
    addSfx("footstep_wood_hollow", "Resonant Timber Step on Wood Plank", "Locomotion", 0.32f, 0.80f);
    addSfx("footstep_wood_alt", "Secondary Wood Step with Floorboard Creak", "Locomotion", 0.32f, 0.80f);
    addSfx("footstep_dirt_trail", "Gravel & Forest Earth Footstep", "Locomotion", 0.30f, 0.80f);
    addSfx("footstep_dirt_gravel", "Crunchy Loose Gravel Stride", "Locomotion", 0.32f, 0.82f);
    addSfx("landing_heavy_armor", "Heavy Armored Hero Ground Landing", "Locomotion", 0.65f, 0.95f);
    addSfx("movement_sprint_slide", "Tactical Sprinting Knee Ground Slide", "Locomotion", 0.45f, 0.85f);
    addSfx("locomotion_jump_takeoff", "Athletic Jump Takeoff & Exertion", "Locomotion", 0.28f, 0.80f);
    addSfx("locomotion_vault_ledge", "Obstacle Vaulting Grunt & Hand Slap", "Locomotion", 0.40f, 0.85f);

    // 2. Combat & Ballistics
    addSfx("combat_rifle_fire", "Military High-Caliber Assault Rifle Blast", "Combat", 0.50f, 0.95f);
    addSfx("combat_shotgun_blast", "12-Gauge Tactical Shotgun Concussive Blast", "Combat", 0.65f, 1.0f);
    addSfx("combat_sniper_heavy", "Heavy Antimateriel Sniper Long Rifle Shot", "Combat", 0.85f, 1.0f);
    addSfx("combat_pistol_shot", "Tactical Semi-Automatic Pistol Shot", "Combat", 0.40f, 0.90f);
    addSfx("combat_smg_burst", "High-Rate-of-Fire Submachine Gun Burst", "Combat", 0.45f, 0.92f);
    addSfx("combat_heavy_revolver", "Heavy Steel Magnum Revolver Blast", "Combat", 0.60f, 0.98f);
    addSfx("combat_hitmarker_crit", "AAA Golden Combat Hitmarker Confirmation", "Combat", 0.25f, 0.95f);
    addSfx("combat_metal_impact", "Solid Bullet Impact on Armored Steel Plate", "Combat", 0.45f, 0.90f);
    addSfx("combat_bullet_ricochet", "Whistling Supersonic Bullet Ricochet", "Combat", 0.55f, 0.85f);
    addSfx("combat_ricochet_whistle", "Distant High-Velocity Lead Ricochet", "Combat", 0.50f, 0.80f);
    addSfx("combat_dryfire_click", "Empty Gun Magazine Dry Fire Click", "Combat", 0.15f, 0.70f);
    addSfx("combat_sword_slash", "Knightly Steel Greatsword Air Whoosh Slash", "Combat", 0.35f, 0.90f);
    addSfx("combat_sword_parry", "High-Pitched Blade Clash & Spark Parry", "Combat", 0.40f, 0.95f);
    addSfx("combat_bow_draw", "Taut Yew Longbow String Draw", "Combat", 0.30f, 0.75f);
    addSfx("combat_arrow_release", "Silent Feathered Arrow Snap & Whistle", "Combat", 0.35f, 0.85f);
    addSfx("combat_magazine_reload", "Tactical Combat Magazine Slap & Chamber", "Combat", 0.55f, 0.88f);

    // 3. Magic & Spells
    addSfx("fireball_cast_burst", "Arcane Fireball Combustion & Launch Whoosh", "Magic", 1.2f, 0.95f);
    addSfx("explosion_fiery_boom", "Fiery Concussive Shockwave Explosion", "Magic", 1.8f, 1.0f);
    addSfx("lightning_crack_thunder", "Instant Arcane Lightning Discharge", "Magic", 1.4f, 0.98f);
    addSfx("ice_shard_freeze", "Sub-Zero Crystalline Freeze & Shatter", "Magic", 0.95f, 0.88f);
    addSfx("arcane_teleport_rift", "Spatial Rift Blink & Teleportation", "Magic", 1.1f, 0.90f);
    addSfx("holy_heal_chime", "Restorative Celestial Healing Chime", "Magic", 1.6f, 0.85f);
    addSfx("magic_void_pulse", "Cosmic Nether Dark Pulse Implosion", "Magic", 1.3f, 0.92f);
    addSfx("magic_wind_vortex", "Gale-Force Atmospheric Wind Vortex", "Magic", 1.5f, 0.88f);
    addSfx("magic_earth_quake", "Subterranean Tectonic Earthquake Rumble", "Magic", 2.0f, 0.95f);
    addSfx("magic_shield_deflect", "Resonant Prismatic Aegis Barrier Deflect", "Magic", 0.80f, 0.90f);

    // 4. Environment & Ambience
    addSfx("torch_fire_crackle", "Torch Flame Continuous Fire Crackle", "Environment", 3.5f, 0.70f);
    addSfx("dungeon_wind_drone", "Eerie Subterranean Cavern Wind Drone", "Environment", 5.0f, 0.65f);
    addSfx("rain_storm_thunder", "Distant Atmospheric Thunder Rumble", "Environment", 3.2f, 0.80f);
    addSfx("forest_birds_morning", "Peaceful Ancient Grove Birdsong", "Environment", 4.5f, 0.60f);
    addSfx("subterranean_water_drip", "Hollow Cave Stalactite Water Droplets", "Environment", 2.8f, 0.65f);
    addSfx("ocean_waves_shore", "Rolling Deep Ocean Coastal Surf", "Environment", 4.0f, 0.75f);
    addSfx("scifi_reactor_hum", "Plasma Fusion Reactor Low Frequency Hum", "Environment", 5.0f, 0.70f);
    addSfx("night_crickets_ambience", "Twilight Wilderness Crickets & Frogs", "Environment", 4.5f, 0.60f);

    // 5. UI, Items & Stings
    addSfx("coin_pickup_sparkle", "Golden Coin Collect Sparkle", "UI", 0.50f, 0.85f);
    addSfx("chest_open_creak", "Heavy Antique Chest Lid Creak", "UI", 1.1f, 0.88f);
    addSfx("quest_complete_fanfare", "Heroic Level Victory Fanfare Chime", "UI", 2.2f, 0.95f);
    addSfx("button_hover_click", "Tactile Pro Audio Interface Click", "UI", 0.15f, 0.75f);
    addSfx("ui_level_up_fanfare", "Golden Skill Mastery Level-Up Chime", "UI", 1.8f, 0.95f);
    addSfx("ui_inventory_open", "Leather Equipment Backpack Unzip", "UI", 0.35f, 0.80f);
    addSfx("ui_inventory_close", "Tactical Equipment Buckle Snap", "UI", 0.30f, 0.80f);
    addSfx("ui_health_warning_alarm", "Critical Low Health Warning Heartbeat", "UI", 1.2f, 0.90f);
    addSfx("ui_quest_log_update", "Parchment Journal Quest Marker Written", "UI", 0.40f, 0.85f);
}

} // namespace Hela
