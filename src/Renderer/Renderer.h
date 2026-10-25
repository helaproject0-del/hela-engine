#pragma once

#include <glad/glad.h>
#include <memory>
#include "../Math/HelaMath.h"
#include "../Core/MemoryArena.h"
#include "Camera.h"
#include "Texture.h"

namespace Hela {

struct Vertex3D {
    Vec3 Position;
    Vec3 Normal;
    Vec3 Color;
    Vec2 TexCoord;
};

class Renderer3D {
private:
    unsigned int m_VAO = 0;
    unsigned int m_VBO = 0;
    unsigned int m_ShaderProgram = 0;

    int m_LocModel = -1;
    int m_LocView = -1;
    int m_LocProjection = -1;
    int m_LocLightDir = -1;
    int m_LocViewPos = -1;
    int m_LocUVScale = -1;
    int m_LocSpecularStrength = -1;
    int m_LocShininess = -1;
    int m_LocTexture = -1;

    float m_GlobalRotation = 0.0f;

    // Photorealistic Materials & Procedural Textures
    std::unique_ptr<Texture2D> m_FloorTexture;
    std::unique_ptr<Texture2D> m_RelicTexture;
    std::unique_ptr<Texture2D> m_PillarTexture;
    std::unique_ptr<Texture2D> m_WoodTexture;

public:
    Renderer3D() = default;
    ~Renderer3D();

    bool Initialize(LinearArena& frameArena);
    void DrawScene(const Camera3D& camera, float deltaTime, int windowWidth, int windowHeight);
};

} // namespace Hela
