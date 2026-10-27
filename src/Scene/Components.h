#pragma once

#include <string>
#include "../Math/HelaMath.h"

namespace Hela {

enum class PBRMaterialType {
    FloorCobblestone,
    RelicCyberGold,
    PillarMarble,
    TeakWood
};

enum class MeshShape {
    None,
    Cube,
    Cylinder,
    Sphere,
    CustomModel
};

struct TagComponent {
    std::string Tag = "Entity";
    bool Active = true;

    TagComponent() = default;
    TagComponent(const std::string& tag) : Tag(tag) {}
};

struct TransformComponent {
    Vec3 Position = {0.0f, 0.0f, 0.0f};
    Vec3 Rotation = {0.0f, 0.0f, 0.0f}; // Euler angles in degrees (Pitch, Yaw, Roll)
    Vec3 Scale = {1.0f, 1.0f, 1.0f};

    TransformComponent() = default;
    TransformComponent(const Vec3& pos) : Position(pos) {}
    TransformComponent(const Vec3& pos, const Vec3& rot, const Vec3& scale)
        : Position(pos), Rotation(rot), Scale(scale) {}

    [[nodiscard]] Mat4 GetTransform() const {
        return Mat4::Translation(Position) *
               Mat4::RotateY(ToRadians(Rotation.y)) *
               Mat4::RotateX(ToRadians(Rotation.x)) *
               Mat4::RotateZ(ToRadians(Rotation.z)) *
               Mat4::Scale(Scale);
    }
};

struct MeshComponent {
    MeshShape Shape = MeshShape::Cube;
    PBRMaterialType MaterialType = PBRMaterialType::FloorCobblestone;
    float Metallic = 0.0f;
    float Roughness = 0.5f;
    float AO = 1.0f;
    float Emissive = 0.0f;
    bool UseTriplanar = true;
    float TriplanarScale = 1.0f;
    bool CastsShadow = true;
    std::string ModelPath = "";

    MeshComponent() = default;
    MeshComponent(MeshShape shape, PBRMaterialType mat, bool triplanar = true, float triScale = 1.0f)
        : Shape(shape), MaterialType(mat), UseTriplanar(triplanar), TriplanarScale(triScale) {}
    MeshComponent(const std::string& modelPath, PBRMaterialType mat)
        : Shape(MeshShape::CustomModel), MaterialType(mat), ModelPath(modelPath), UseTriplanar(false) {}
};

struct PointLightComponent {
    Vec3 Color = {1.0f, 1.0f, 1.0f};
    float Intensity = 1.5f;
    float Radius = 10.0f;
    bool Flickers = false;
    float FlickerSpeed = 8.0f;

    PointLightComponent() = default;
    PointLightComponent(const Vec3& color, float intensity, float radius, bool flickers = false, float flickerSpeed = 8.0f)
        : Color(color), Intensity(intensity), Radius(radius), Flickers(flickers), FlickerSpeed(flickerSpeed) {}
};

enum class InteractiveType {
    None,
    Brazier,
    CyberRelic,
    DestructibleUrn,
    TargetDummy
};

struct InteractiveComponent {
    InteractiveType Type = InteractiveType::None;
    int Index = 0; // 0..3 for braziers
    bool IsLit = true;
    bool IsCarried = false;
    float Health = 100.0f;
    float MaxHealth = 100.0f;
    std::string PromptText;

    InteractiveComponent() = default;
    InteractiveComponent(InteractiveType type, int index = 0, bool lit = true, float hp = 100.0f)
        : Type(type), Index(index), IsLit(lit), Health(hp), MaxHealth(hp) {}
};

} // namespace Hela
