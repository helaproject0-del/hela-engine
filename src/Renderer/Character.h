#pragma once

#include <glad/glad.h>
#include <memory>
#include "../Math/HelaMath.h"
#include "Camera.h"
#include "Texture.h"

namespace Hela {

class CharacterModel {
private:
    unsigned int m_CubeVAO = 0;
    unsigned int m_CubeVBO = 0;

    float m_StrideTimer = 0.0f;
    float m_IdleTimer = 0.0f;

    void BuildMesh();

public:
    CharacterModel() = default;
    ~CharacterModel();

    CharacterModel(const CharacterModel&) = delete;
    CharacterModel& operator=(const CharacterModel&) = delete;

    bool Initialize();
    void Update(float deltaTime, bool isMoving, bool isSprinting);
    void Render(unsigned int shaderProgram, int locModel, int locMetallic, int locRoughness,
                int locAO, int locEmissive, int locUseTriplanar, const Camera3D& camera);
};

} // namespace Hela
