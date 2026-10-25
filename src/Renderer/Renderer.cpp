#include "Renderer.h"
#include <iostream>
#include <vector>
#include <iomanip>
#include <sstream>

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
uniform vec3 uLightColor;
uniform vec3 uAmbientColor;
uniform vec3 uViewPos;
uniform sampler2D uTexture;
uniform float uSpecularStrength;
uniform float uShininess;

void main() {
    // Sample Photorealistic Material Texture
    vec4 texColor = texture(uTexture, TexCoord);
    vec3 albedo = texColor.rgb * Color;

    // Ambient Lighting from Atmospheric Sky
    vec3 ambient = uAmbientColor * albedo;

    // Diffuse Directional Lighting (Sun / Moon)
    vec3 norm = normalize(Normal);
    vec3 lightDir = normalize(uLightDir);
    float diff = max(dot(norm, lightDir), 0.0);
    vec3 diffuse = diff * uLightColor * albedo;

    // Specular Highlight (Blinn-Phong microfacet reflection)
    vec3 viewDir = normalize(uViewPos - FragPos);
    vec3 halfwayDir = normalize(lightDir + viewDir);
    float spec = pow(max(dot(norm, halfwayDir), 0.0), uShininess);
    vec3 specular = uSpecularStrength * spec * uLightColor;

    vec3 result = ambient + diffuse + specular;
    FragColor = vec4(result, 1.0);
}
)";

std::string Renderer3D::GetTimeString() const {
    int totalMinutes = static_cast<int>(m_TimeOfDay * 60.0f) % (24 * 60);
    int hours = totalMinutes / 60;
    int mins = totalMinutes % 60;

    std::ostringstream ss;
    ss << std::setfill('0') << std::setw(2) << hours << ":"
       << std::setfill('0') << std::setw(2) << mins;

    if (hours >= 6 && hours < 8)       ss << " (Dawn / Sunrise)";
    else if (hours >= 8 && hours < 16) ss << " (Daylight)";
    else if (hours >= 16 && hours < 19) ss << " (Golden Hour / Sunset)";
    else if (hours >= 19 && hours < 21) ss << " (Dusk / Twilight)";
    else                                ss << " (Starry Night)";

    return ss.str();
}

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

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, Position));
    glEnableVertexAttribArray(0);

    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, Normal));
    glEnableVertexAttribArray(1);

    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, Color));
    glEnableVertexAttribArray(2);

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
    m_LocLightColor = glGetUniformLocation(m_ShaderProgram, "uLightColor");
    m_LocAmbientColor = glGetUniformLocation(m_ShaderProgram, "uAmbientColor");
    m_LocViewPos = glGetUniformLocation(m_ShaderProgram, "uViewPos");
    m_LocUVScale = glGetUniformLocation(m_ShaderProgram, "uUVScale");
    m_LocSpecularStrength = glGetUniformLocation(m_ShaderProgram, "uSpecularStrength");
    m_LocShininess = glGetUniformLocation(m_ShaderProgram, "uShininess");
    m_LocTexture = glGetUniformLocation(m_ShaderProgram, "uTexture");

    // Initialize Procedural Materials
    m_FloorTexture = Texture2D::CreateStoneFloor(512);
    m_RelicTexture = Texture2D::CreateGoldRelic(512);
    m_PillarTexture = Texture2D::CreateMarblePillar(512);
    m_WoodTexture = Texture2D::CreateWoodPlank(512);

    // Initialize Atmospheric Skybox
    m_Skybox = std::make_unique<Skybox>();
    if (!m_Skybox->Initialize()) {
        std::cerr << "[HELA ERROR] Failed to initialize Skybox!" << std::endl;
        return false;
    }

    std::cout << "[HELA OK] 3D World Scene Renderer, Materials & Skybox Initialized!" << std::endl;
    return true;
}

void Renderer3D::DrawScene(const Camera3D& camera, float deltaTime, int windowWidth, int windowHeight) {
    glViewport(0, 0, windowWidth, windowHeight);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    m_GlobalRotation += deltaTime * 45.0f;

    // Time of Day Update
    if (m_CycleTime) {
        m_TimeOfDay += deltaTime * m_TimeSpeed;
        if (m_TimeOfDay >= 24.0f) m_TimeOfDay -= 24.0f;
        if (m_TimeOfDay < 0.0f)   m_TimeOfDay += 24.0f;
    }

    // Calculate Sun Vector based on current time (6h: sunrise, 12h: noon, 18h: sunset)
    float sunAngle = ((m_TimeOfDay - 6.0f) / 24.0f) * 2.0f * PI;
    Vec3 sunDir = Vec3(std::cos(sunAngle), std::sin(sunAngle), 0.35f).Normalized();
    float sunHeight = sunDir.y;

    // Dynamic Atmosphere Light response
    Vec3 lightDir;
    Vec3 lightColor;
    Vec3 ambientColor;

    if (sunHeight > 0.08f) {
        // Daylight
        lightDir = sunDir;
        float dayT = std::clamp((sunHeight - 0.08f) / 0.40f, 0.0f, 1.0f);
        lightColor = Vec3(1.0f, 0.96f, 0.88f) * (0.85f + 0.35f * dayT);
        ambientColor = Vec3(0.26f, 0.32f, 0.42f) * (0.7f + 0.4f * dayT);
    } else if (sunHeight > -0.15f) {
        // Sunset / Sunrise Golden Glow
        lightDir = sunDir;
        float sunsetT = (sunHeight + 0.15f) / 0.23f;
        lightColor = Vec3(1.0f, 0.46f, 0.16f) * (0.35f + 0.65f * sunsetT);
        ambientColor = Vec3(0.35f, 0.20f, 0.16f) * (0.45f + 0.55f * sunsetT);
    } else {
        // Starry Night & Lunar Glow
        lightDir = (sunDir * -1.0f).Normalized();
        lightColor = Vec3(0.24f, 0.35f, 0.58f) * 0.42f; // Soft cool moonlight
        ambientColor = Vec3(0.06f, 0.08f, 0.14f);        // Ambient starlight
    }

    // View & Projection Matrices
    Mat4 view = camera.GetViewMatrix();
    float aspect = (windowHeight > 0) ? (static_cast<float>(windowWidth) / static_cast<float>(windowHeight)) : 1.777f;
    Mat4 projection = Mat4::Perspective(ToRadians(55.0f), aspect, 0.1f, 150.0f);

    // 1. Render Atmospheric Skybox (Infinite sky, Sun, Moon, Stars)
    if (m_Skybox) {
        m_Skybox->Render(view, projection, sunDir, m_TimeOfDay);
    }

    // 2. Render 3D Lit & Textured Objects
    glUseProgram(m_ShaderProgram);

    glUniformMatrix4fv(m_LocView, 1, GL_FALSE, view.Data());
    glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, projection.Data());
    glUniform3f(m_LocLightDir, lightDir.x, lightDir.y, lightDir.z);
    glUniform3f(m_LocLightColor, lightColor.x, lightColor.y, lightColor.z);
    glUniform3f(m_LocAmbientColor, ambientColor.x, ambientColor.y, ambientColor.z);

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
