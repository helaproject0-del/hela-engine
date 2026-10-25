#include "Renderer.h"
#include <iostream>
#include <vector>

namespace Hela {

static const char* s_VertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec3 aColor;
layout (location = 3) in vec2 aTexCoord;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
uniform vec2 uUVScale;

out vec3 FragPos;
out vec3 Normal;
out vec3 Color;
out vec2 TexCoord;

void main() {
    FragPos = vec3(uModel * vec4(aPos, 1.0));
    Normal = mat3(transpose(inverse(uModel))) * aNormal;
    Color = aColor;
    TexCoord = aTexCoord * uUVScale;

    gl_Position = uProjection * uView * vec4(FragPos, 1.0);
}
)";

static const char* s_FragmentShaderSource = R"(
#version 330 core
in vec3 FragPos;
in vec3 Normal;
in vec3 Color;
in vec2 TexCoord;

out vec4 FragColor;

uniform vec3 uLightDir;
uniform vec3 uViewPos;
uniform sampler2D uTexture;
uniform float uSpecularStrength;
uniform float uShininess;

void main() {
    // Sample Photorealistic Material Texture
    vec4 texColor = texture(uTexture, TexCoord);
    vec3 albedo = texColor.rgb * Color;

    // Ambient Lighting
    float ambientStrength = 0.32;
    vec3 ambient = ambientStrength * vec3(0.85, 0.90, 1.0) * albedo;

    // Diffuse Directional Lighting
    vec3 norm = normalize(Normal);
    vec3 lightDir = normalize(uLightDir);
    float diff = max(dot(norm, lightDir), 0.0);
    vec3 diffuse = diff * vec3(1.0, 0.96, 0.88) * albedo; // Sunlight

    // Specular Highlight (Blinn-Phong microfacet reflection)
    vec3 viewDir = normalize(uViewPos - FragPos);
    vec3 halfwayDir = normalize(lightDir + viewDir);
    float spec = pow(max(dot(norm, halfwayDir), 0.0), uShininess);
    vec3 specular = uSpecularStrength * spec * vec3(1.0, 0.98, 0.92);

    vec3 result = ambient + diffuse + specular;
    FragColor = vec4(result, 1.0);
}
)";

bool Renderer3D::Initialize(LinearArena& frameArena) {
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);

    // Allocate 36 vertices in LinearArena (Zero Heap Allocations)
    Vertex3D* cubeVertices = frameArena.AllocateTyped<Vertex3D>(36);
    if (!cubeVertices) {
        std::cerr << "[HELA ERROR] Failed to allocate cube vertices in LinearArena!" << std::endl;
        return false;
    }

    int idx = 0;
    auto addQuad = [&](Vec3 p1, Vec3 p2, Vec3 p3, Vec3 p4, Vec3 n, Vec3 col) {
        cubeVertices[idx++] = {p1, n, col, {0.0f, 0.0f}};
        cubeVertices[idx++] = {p2, n, col, {1.0f, 0.0f}};
        cubeVertices[idx++] = {p3, n, col, {1.0f, 1.0f}};
        cubeVertices[idx++] = {p1, n, col, {0.0f, 0.0f}};
        cubeVertices[idx++] = {p3, n, col, {1.0f, 1.0f}};
        cubeVertices[idx++] = {p4, n, col, {0.0f, 1.0f}};
    };

    Vec3 white = {1.0f, 1.0f, 1.0f};

    // Front (Z+)
    addQuad({-0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}, {0, 0, 1}, white);
    // Back (Z-)
    addQuad({ 0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, {0, 0, -1}, white);
    // Top (Y+)
    addQuad({-0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}, {0, 1, 0}, white);
    // Bottom (Y-)
    addQuad({-0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f,  0.5f}, {-0.5f, -0.5f,  0.5f}, {0, -1, 0}, white);
    // Right (X+)
    addQuad({ 0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f,  0.5f}, {1, 0, 0}, white);
    // Left (X-)
    addQuad({-0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f, -0.5f}, {-1, 0, 0}, white);

    glGenVertexArrays(1, &m_VAO);
    glGenBuffers(1, &m_VBO);

    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferData(GL_ARRAY_BUFFER, 36 * sizeof(Vertex3D), cubeVertices, GL_STATIC_DRAW);

    // Location 0: Position (vec3)
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, Position));
    glEnableVertexAttribArray(0);

    // Location 1: Normal (vec3)
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, Normal));
    glEnableVertexAttribArray(1);

    // Location 2: Color (vec3)
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, Color));
    glEnableVertexAttribArray(2);

    // Location 3: TexCoord (vec2)
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, TexCoord));
    glEnableVertexAttribArray(3);

    unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &s_VertexShaderSource, nullptr);
    glCompileShader(vs);

    unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &s_FragmentShaderSource, nullptr);
    glCompileShader(fs);

    m_ShaderProgram = glCreateProgram();
    glAttachShader(m_ShaderProgram, vs);
    glAttachShader(m_ShaderProgram, fs);
    glLinkProgram(m_ShaderProgram);

    glDeleteShader(vs);
    glDeleteShader(fs);

    m_LocModel = glGetUniformLocation(m_ShaderProgram, "uModel");
    m_LocView = glGetUniformLocation(m_ShaderProgram, "uView");
    m_LocProjection = glGetUniformLocation(m_ShaderProgram, "uProjection");
    m_LocLightDir = glGetUniformLocation(m_ShaderProgram, "uLightDir");
    m_LocViewPos = glGetUniformLocation(m_ShaderProgram, "uViewPos");
    m_LocUVScale = glGetUniformLocation(m_ShaderProgram, "uUVScale");
    m_LocSpecularStrength = glGetUniformLocation(m_ShaderProgram, "uSpecularStrength");
    m_LocShininess = glGetUniformLocation(m_ShaderProgram, "uShininess");
    m_LocTexture = glGetUniformLocation(m_ShaderProgram, "uTexture");

    // Initialize Procedural High-Definition Textures
    m_FloorTexture = Texture2D::CreateStoneFloor(512);
    m_RelicTexture = Texture2D::CreateGoldRelic(512);
    m_PillarTexture = Texture2D::CreateMarblePillar(512);
    m_WoodTexture = Texture2D::CreateWoodPlank(512);

    std::cout << "[HELA OK] 3D World Scene Renderer & Material System Initialized!" << std::endl;
    return true;
}

void Renderer3D::DrawScene(const Camera3D& camera, float deltaTime, int windowWidth, int windowHeight) {
    glViewport(0, 0, windowWidth, windowHeight);
    glClearColor(0.04f, 0.05f, 0.08f, 1.0f); // Deep Obsidian Sky
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glUseProgram(m_ShaderProgram);

    m_GlobalRotation += deltaTime * 45.0f;

    // View Matrix from Camera
    Mat4 view = camera.GetViewMatrix();

    // Projection Matrix
    float aspect = (windowHeight > 0) ? (static_cast<float>(windowWidth) / static_cast<float>(windowHeight)) : 1.777f;
    Mat4 projection = Mat4::Perspective(ToRadians(55.0f), aspect, 0.1f, 150.0f);

    glUniformMatrix4fv(m_LocView, 1, GL_FALSE, view.Data());
    glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, projection.Data());
    glUniform3f(m_LocLightDir, 0.6f, 1.0f, 0.8f);

    Vec3 camPos = camera.GetPosition();
    glUniform3f(m_LocViewPos, camPos.x, camPos.y, camPos.z);
    glUniform1i(m_LocTexture, 0);

    glBindVertexArray(m_VAO);

    // 1. Draw Large Ground Floor Platform (Cobblestone / Flagstone Pavers)
    if (m_FloorTexture) {
        m_FloorTexture->Bind(0);
        glUniform2f(m_LocUVScale, 16.0f, 16.0f);
        glUniform1f(m_LocSpecularStrength, 0.18f); // Matte stone reflectance
        glUniform1f(m_LocShininess, 16.0f);

        Mat4 model = Mat4::Translation({0.0f, -0.6f, 0.0f}) * Mat4::Scale({28.0f, 0.2f, 28.0f});
        glUniformMatrix4fv(m_LocModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 2. Draw Center Rotating Relic Cube (Ancient Polished Gold & Cyber Runes)
    if (m_RelicTexture) {
        m_RelicTexture->Bind(0);
        glUniform2f(m_LocUVScale, 1.0f, 1.0f);
        glUniform1f(m_LocSpecularStrength, 0.85f); // High metallic gloss
        glUniform1f(m_LocShininess, 64.0f);

        Mat4 model = Mat4::Translation({0.0f, 0.8f, 0.0f}) *
                     Mat4::RotateY(ToRadians(m_GlobalRotation)) *
                     Mat4::RotateX(ToRadians(m_GlobalRotation * 0.5f)) *
                     Mat4::Scale({1.3f, 1.3f, 1.3f});
        glUniformMatrix4fv(m_LocModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 3. Draw Temple Pillars (Marble & Dark Veined Granite)
    if (m_PillarTexture) {
        m_PillarTexture->Bind(0);
        glUniform2f(m_LocUVScale, 1.0f, 3.0f);
        glUniform1f(m_LocSpecularStrength, 0.50f); // Polished marble sheen
        glUniform1f(m_LocShininess, 32.0f);

        Vec3 pillarPositions[] = {
            {-6.0f, 1.5f, -6.0f},
            { 6.0f, 1.5f, -6.0f},
            {-6.0f, 1.5f,  6.0f},
            { 6.0f, 1.5f,  6.0f},
            {-4.0f, 1.0f,  0.0f},
            { 4.0f, 1.0f,  0.0f},
            { 0.0f, 1.0f, -6.0f},
            { 0.0f, 1.0f,  6.0f},
        };

        for (const auto& pos : pillarPositions) {
            Mat4 model = Mat4::Translation(pos) * Mat4::Scale({0.9f, 3.5f, 0.9f});
            glUniformMatrix4fv(m_LocModel, 1, GL_FALSE, model.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }

    // 4. Draw Wooden Pedestals & Benches (Teak & Mahogany Wood)
    if (m_WoodTexture) {
        m_WoodTexture->Bind(0);
        glUniform2f(m_LocUVScale, 2.0f, 1.0f);
        glUniform1f(m_LocSpecularStrength, 0.15f); // Soft wood sheen
        glUniform1f(m_LocShininess, 8.0f);

        Vec3 woodPositions[] = {
            { 0.0f, -0.3f,  3.0f},
            { 0.0f, -0.3f, -3.0f},
            { 3.0f, -0.3f,  0.0f},
            {-3.0f, -0.3f,  0.0f},
        };

        for (const auto& pos : woodPositions) {
            Mat4 model = Mat4::Translation(pos) * Mat4::Scale({1.8f, 0.4f, 1.0f});
            glUniformMatrix4fv(m_LocModel, 1, GL_FALSE, model.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }

    // 5. Floating Ancient Runes / Satellites orbiting in the sky
    if (m_RelicTexture) {
        m_RelicTexture->Bind(0);
        glUniform2f(m_LocUVScale, 1.0f, 1.0f);
        glUniform1f(m_LocSpecularStrength, 0.90f);
        glUniform1f(m_LocShininess, 80.0f);

        Mat4 model = Mat4::Translation({-3.0f, 3.2f + std::sin(ToRadians(m_GlobalRotation * 2.0f)) * 0.4f, -3.0f}) *
                     Mat4::RotateY(ToRadians(-m_GlobalRotation * 2.0f)) *
                     Mat4::Scale({0.55f, 0.55f, 0.55f});
        glUniformMatrix4fv(m_LocModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 model2 = Mat4::Translation({3.0f, 3.2f + std::cos(ToRadians(m_GlobalRotation * 2.0f)) * 0.4f, 3.0f}) *
                      Mat4::RotateY(ToRadians(m_GlobalRotation * 2.0f)) *
                      Mat4::Scale({0.55f, 0.55f, 0.55f});
        glUniformMatrix4fv(m_LocModel, 1, GL_FALSE, model2.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }
}

Renderer3D::~Renderer3D() {
    if (m_VAO) glDeleteVertexArrays(1, &m_VAO);
    if (m_VBO) glDeleteBuffers(1, &m_VBO);
    if (m_ShaderProgram) glDeleteProgram(m_ShaderProgram);
}

} // namespace Hela
