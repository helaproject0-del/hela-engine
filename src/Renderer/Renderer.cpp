#include "Renderer.h"
#include <iostream>
#include <vector>
#include <iomanip>
#include <sstream>

namespace Hela {

static const char* s_ShadowVertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;

uniform mat4 uLightSpaceMatrix;
uniform mat4 uModel;

void main() {
    gl_Position = uLightSpaceMatrix * uModel * vec4(aPos, 1.0);
}
)";

static const char* s_ShadowFragmentShaderSource = R"(
#version 330 core
void main() {
    // Hardware depth buffer write
}
)";

static const char* s_VertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec3 aColor;
layout (location = 3) in vec2 aTexCoord;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
uniform mat4 uLightSpaceMatrix;
uniform vec2 uUVScale;

out vec3 FragPos;
out vec3 Normal;
out vec3 Color;
out vec2 TexCoord;
out vec4 FragPosLightSpace;

void main() {
    FragPos = vec3(uModel * vec4(aPos, 1.0));
    Normal = mat3(transpose(inverse(uModel))) * aNormal;
    Color = aColor;
    TexCoord = aTexCoord * uUVScale;
    FragPosLightSpace = uLightSpaceMatrix * vec4(FragPos, 1.0);

    gl_Position = uProjection * uView * vec4(FragPos, 1.0);
}
)";

static const char* s_FragmentShaderSource = R"(
#version 330 core
in vec3 FragPos;
in vec3 Normal;
in vec3 Color;
in vec2 TexCoord;
in vec4 FragPosLightSpace;

out vec4 FragColor;

uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uAmbientColor;
uniform vec3 uViewPos;
uniform sampler2D uTexture;
uniform sampler2D uShadowMap;
uniform float uSpecularStrength;
uniform float uShininess;

float CalculateShadow(vec4 fragPosLightSpace, vec3 normal, vec3 lightDir) {
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
    projCoords = projCoords * 0.5 + 0.5;

    // Objects outside light frustum are not shadowed
    if (projCoords.z > 1.0) return 0.0;

    // Slope-scaled depth bias to completely eliminate shadow acne
    float bias = max(0.0028 * (1.0 - dot(normal, lightDir)), 0.0006);

    // 3x3 PCF (Percentage-Closer Filtering) kernel for smooth soft shadow penumbra
    float shadow = 0.0;
    vec2 texelSize = 1.0 / textureSize(uShadowMap, 0);
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float pcfDepth = texture(uShadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
            shadow += (projCoords.z - bias > pcfDepth) ? 1.0 : 0.0;
        }
    }
    return shadow / 9.0;
}

void main() {
    vec4 texColor = texture(uTexture, TexCoord);
    vec3 albedo = texColor.rgb * Color;

    vec3 norm = normalize(Normal);
    vec3 lightDir = normalize(uLightDir);

    // Ambient Lighting from Atmospheric Sky
    vec3 ambient = uAmbientColor * albedo;

    // Diffuse Directional Lighting
    float diff = max(dot(norm, lightDir), 0.0);
    vec3 diffuse = diff * uLightColor * albedo;

    // Specular Highlight (Blinn-Phong microfacet reflection)
    vec3 viewDir = normalize(uViewPos - FragPos);
    vec3 halfwayDir = normalize(lightDir + viewDir);
    float spec = pow(max(dot(norm, halfwayDir), 0.0), uShininess);
    vec3 specular = uSpecularStrength * spec * uLightColor;

    // Real-Time Dynamic Shadow Calculation
    float shadow = CalculateShadow(FragPosLightSpace, norm, lightDir);

    // Ambient light remains unshadowed; direct light & specular are occluded
    vec3 result = ambient + (1.0 - shadow * 0.85) * (diffuse + specular);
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

    if (hours >= 6 && hours < 8)        ss << " (Dawn / Sunrise)";
    else if (hours >= 8 && hours < 16)  ss << " (Daylight)";
    else if (hours >= 16 && hours < 19) ss << " (Golden Hour / Sunset)";
    else if (hours >= 19 && hours < 21) ss << " (Dusk / Twilight)";
    else                                 ss << " (Starry Night)";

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

    // 1. Compile Main Shader
    {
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
        m_LocLightSpaceMatrix = glGetUniformLocation(m_ShaderProgram, "uLightSpaceMatrix");
        m_LocLightDir = glGetUniformLocation(m_ShaderProgram, "uLightDir");
        m_LocLightColor = glGetUniformLocation(m_ShaderProgram, "uLightColor");
        m_LocAmbientColor = glGetUniformLocation(m_ShaderProgram, "uAmbientColor");
        m_LocViewPos = glGetUniformLocation(m_ShaderProgram, "uViewPos");
        m_LocUVScale = glGetUniformLocation(m_ShaderProgram, "uUVScale");
        m_LocSpecularStrength = glGetUniformLocation(m_ShaderProgram, "uSpecularStrength");
        m_LocShininess = glGetUniformLocation(m_ShaderProgram, "uShininess");
        m_LocTexture = glGetUniformLocation(m_ShaderProgram, "uTexture");
        m_LocShadowMap = glGetUniformLocation(m_ShaderProgram, "uShadowMap");
    }

    // 2. Compile Shadow Depth Shader
    {
        unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vs, 1, &s_ShadowVertexShaderSource, nullptr);
        glCompileShader(vs);

        unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fs, 1, &s_ShadowFragmentShaderSource, nullptr);
        glCompileShader(fs);

        m_ShadowShader = glCreateProgram();
        glAttachShader(m_ShadowShader, vs);
        glAttachShader(m_ShadowShader, fs);
        glLinkProgram(m_ShadowShader);

        glDeleteShader(vs);
        glDeleteShader(fs);

        m_LocShadowLightSpaceMatrix = glGetUniformLocation(m_ShadowShader, "uLightSpaceMatrix");
        m_LocShadowModel = glGetUniformLocation(m_ShadowShader, "uModel");
    }

    // 3. Create 2048x2048 High-Resolution Shadow Map Framebuffer & Depth Texture
    {
        glGenFramebuffers(1, &m_ShadowFBO);
        glGenTextures(1, &m_ShadowMap);
        glBindTexture(GL_TEXTURE_2D, m_ShadowMap);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, SHADOW_WIDTH, SHADOW_HEIGHT, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        float borderColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
        glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);

        glBindFramebuffer(GL_FRAMEBUFFER, m_ShadowFBO);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_ShadowMap, 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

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

    std::cout << "[HELA OK] 3D World Scene, Dynamic Shadow Map (2048x2048) & Atmosphere Initialized!" << std::endl;
    return true;
}

void Renderer3D::RenderSceneGeometry(unsigned int shaderProgram, bool isShadowPass) {
    int locModel = isShadowPass ? m_LocShadowModel : m_LocModel;

    // 1. Large Ground Floor Platform (Flagstone Cobblestones)
    if (!isShadowPass && m_FloorTexture) {
        m_FloorTexture->Bind(0);
        glUniform2f(m_LocUVScale, 16.0f, 16.0f);
        glUniform1f(m_LocSpecularStrength, 0.18f);
        glUniform1f(m_LocShininess, 16.0f);
    }
    {
        Mat4 model = Mat4::Translation({0.0f, -0.6f, 0.0f}) * Mat4::Scale({28.0f, 0.2f, 28.0f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 2. Center Rotating Ancient Relic Cube
    if (!isShadowPass && m_RelicTexture) {
        m_RelicTexture->Bind(0);
        glUniform2f(m_LocUVScale, 1.0f, 1.0f);
        glUniform1f(m_LocSpecularStrength, 0.85f);
        glUniform1f(m_LocShininess, 64.0f);
    }
    {
        Mat4 model = Mat4::Translation({0.0f, 0.8f, 0.0f}) *
                     Mat4::RotateY(ToRadians(m_GlobalRotation)) *
                     Mat4::RotateX(ToRadians(m_GlobalRotation * 0.5f)) *
                     Mat4::Scale({1.3f, 1.3f, 1.3f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 3. Temple Pillars (Marble & Granite)
    if (!isShadowPass && m_PillarTexture) {
        m_PillarTexture->Bind(0);
        glUniform2f(m_LocUVScale, 1.0f, 3.0f);
        glUniform1f(m_LocSpecularStrength, 0.50f);
        glUniform1f(m_LocShininess, 32.0f);
    }
    {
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
            glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }

    // 4. Wooden Benches & Pedestals
    if (!isShadowPass && m_WoodTexture) {
        m_WoodTexture->Bind(0);
        glUniform2f(m_LocUVScale, 2.0f, 1.0f);
        glUniform1f(m_LocSpecularStrength, 0.15f);
        glUniform1f(m_LocShininess, 8.0f);
    }
    {
        Vec3 woodPositions[] = {
            { 0.0f, -0.3f,  3.0f},
            { 0.0f, -0.3f, -3.0f},
            { 3.0f, -0.3f,  0.0f},
            {-3.0f, -0.3f,  0.0f},
        };

        for (const auto& pos : woodPositions) {
            Mat4 model = Mat4::Translation(pos) * Mat4::Scale({1.8f, 0.4f, 1.0f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }

    // 5. Floating Ancient Relics / Orbiting Cubes
    if (!isShadowPass && m_RelicTexture) {
        m_RelicTexture->Bind(0);
        glUniform2f(m_LocUVScale, 1.0f, 1.0f);
        glUniform1f(m_LocSpecularStrength, 0.90f);
        glUniform1f(m_LocShininess, 80.0f);
    }
    {
        Mat4 model1 = Mat4::Translation({-3.0f, 3.2f + std::sin(ToRadians(m_GlobalRotation * 2.0f)) * 0.4f, -3.0f}) *
                      Mat4::RotateY(ToRadians(-m_GlobalRotation * 2.0f)) *
                      Mat4::Scale({0.55f, 0.55f, 0.55f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model1.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 model2 = Mat4::Translation({3.0f, 3.2f + std::cos(ToRadians(m_GlobalRotation * 2.0f)) * 0.4f, 3.0f}) *
                      Mat4::RotateY(ToRadians(m_GlobalRotation * 2.0f)) *
                      Mat4::Scale({0.55f, 0.55f, 0.55f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model2.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }
}

void Renderer3D::DrawScene(const Camera3D& camera, float deltaTime, int windowWidth, int windowHeight) {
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

    // Light Space Matrix for Directional Shadow Mapping (Sun / Moon)
    Vec3 lightPos = lightDir * 32.0f;
    Vec3 lightTarget = {0.0f, 0.0f, 0.0f};
    Vec3 lightUp = (std::abs(lightDir.y) > 0.95f) ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(0.0f, 1.0f, 0.0f);
    Mat4 lightView = Mat4::LookAt(lightPos, lightTarget, lightUp);
    Mat4 lightProjection = Mat4::Ortho(-22.0f, 22.0f, -22.0f, 22.0f, 1.0f, 65.0f);
    Mat4 lightSpaceMatrix = lightProjection * lightView;

    // -------------------------------------------------------------------------
    // PASS 1: Render Shadow Depth Map (2048x2048)
    // -------------------------------------------------------------------------
    glViewport(0, 0, SHADOW_WIDTH, SHADOW_HEIGHT);
    glBindFramebuffer(GL_FRAMEBUFFER, m_ShadowFBO);
    glClear(GL_DEPTH_BUFFER_BIT);

    // Front-face culling to eliminate Peter-Panning / shadow detachment
    glCullFace(GL_FRONT);
    glEnable(GL_CULL_FACE);

    glUseProgram(m_ShadowShader);
    glUniformMatrix4fv(m_LocShadowLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrix.Data());

    glBindVertexArray(m_VAO);
    RenderSceneGeometry(m_ShadowShader, true);

    glCullFace(GL_BACK);
    glDisable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // -------------------------------------------------------------------------
    // PASS 2: Render Main Scene with Skybox & Soft PCF Dynamic Shadows
    // -------------------------------------------------------------------------
    glViewport(0, 0, windowWidth, windowHeight);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // View & Projection Matrices from First-Person Camera
    Mat4 view = camera.GetViewMatrix();
    float aspect = (windowHeight > 0) ? (static_cast<float>(windowWidth) / static_cast<float>(windowHeight)) : 1.777f;
    Mat4 projection = Mat4::Perspective(ToRadians(55.0f), aspect, 0.1f, 150.0f);

    // 1. Draw Infinite Atmospheric Skybox
    if (m_Skybox) {
        m_Skybox->Render(view, projection, sunDir, m_TimeOfDay);
    }

    // 2. Draw 3D World with Dynamic Soft Shadows
    glUseProgram(m_ShaderProgram);

    glUniformMatrix4fv(m_LocView, 1, GL_FALSE, view.Data());
    glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, projection.Data());
    glUniformMatrix4fv(m_LocLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrix.Data());
    glUniform3f(m_LocLightDir, lightDir.x, lightDir.y, lightDir.z);
    glUniform3f(m_LocLightColor, lightColor.x, lightColor.y, lightColor.z);
    glUniform3f(m_LocAmbientColor, ambientColor.x, ambientColor.y, ambientColor.z);

    Vec3 camPos = camera.GetPosition();
    glUniform3f(m_LocViewPos, camPos.x, camPos.y, camPos.z);

    // Bind Material Texture to Unit 0
    glUniform1i(m_LocTexture, 0);

    // Bind Shadow Map Texture to Unit 1
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_ShadowMap);
    glUniform1i(m_LocShadowMap, 1);

    glBindVertexArray(m_VAO);
    RenderSceneGeometry(m_ShaderProgram, false);
}

Renderer3D::~Renderer3D() {
    if (m_VAO) glDeleteVertexArrays(1, &m_VAO);
    if (m_VBO) glDeleteBuffers(1, &m_VBO);
    if (m_ShaderProgram) glDeleteProgram(m_ShaderProgram);
    if (m_ShadowShader) glDeleteProgram(m_ShadowShader);
    if (m_ShadowFBO) glDeleteFramebuffers(1, &m_ShadowFBO);
    if (m_ShadowMap) glDeleteTextures(1, &m_ShadowMap);
}

} // namespace Hela
