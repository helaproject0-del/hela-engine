import sys

with open("src/Renderer/Terrain.cpp", "r", encoding="utf-8") as f:
    content = f.read()

# 1. Update Initialize to call ApplyDefaultGridPreset
old_init = """bool Terrain::Initialize(int resolution, float worldSize, float heightScale) {
    m_GridResolution = std::clamp(resolution, 32, 512);
    m_WorldWidth = worldSize;
    m_WorldDepth = worldSize;
    m_HeightScale = heightScale;

    BuildShaders();"""

new_init = """bool Terrain::Initialize(int resolution, float worldSize, float heightScale) {
    m_GridResolution = std::clamp(resolution, 32, 512);
    m_WorldWidth = worldSize;
    m_WorldDepth = worldSize;
    m_HeightScale = heightScale;

    // Apply iconic Unreal Engine 5 Dev Grid material by default
    ApplyDefaultGridPreset();

    BuildShaders();"""

if old_init in content:
    content = content.replace(old_init, new_init)
    print("Initialize updated.")
else:
    print("WARN: old_init not found.")

# 2. Add layer presets implementation before Raycast
preset_impl = """// =============================================================================
// Unreal Engine 5 Dev Grid & Layer Presets
// =============================================================================
void Terrain::SetLayerTexture(int layer, const std::string& albedoPath, const std::string& normalPath) {
    if (layer < 0 || layer >= 4) return;
    TerrainLayer& l = m_Layers[layer];
    if (!albedoPath.empty()) {
        l.AlbedoPath = albedoPath;
        l.AlbedoTex = Texture2D::GetOrLoad(albedoPath, true);
        l.HasCustomTexture = (l.AlbedoTex != nullptr);
    }
    if (!normalPath.empty()) {
        l.NormalPath = normalPath;
        l.NormalTex = Texture2D::GetOrLoad(normalPath, false);
    }
}

void Terrain::ApplyDefaultGridPreset() {
    m_UseDevGrid = true;
    m_Layers[0].Name = "Dev Grid Primary";
    m_Layers[0].TintColor = Vec3(0.68f, 0.70f, 0.73f);
    m_Layers[0].Tiling = 16.0f;
    m_Layers[0].Roughness = 0.60f;
    m_Layers[0].HasCustomTexture = false;
    m_Layers[0].AlbedoTex = nullptr;
    m_Layers[0].NormalTex = nullptr;

    m_Layers[1].Name = "Dev Grid Dark Slate";
    m_Layers[1].TintColor = Vec3(0.20f, 0.21f, 0.23f);
    m_Layers[1].Tiling = 16.0f;
    m_Layers[1].Roughness = 0.60f;
    m_Layers[1].HasCustomTexture = false;
    m_Layers[1].AlbedoTex = nullptr;
    m_Layers[1].NormalTex = nullptr;

    m_Layers[2].Name = "Accent Amber";
    m_Layers[2].TintColor = Vec3(0.95f, 0.48f, 0.12f);
    m_Layers[2].Tiling = 16.0f;
    m_Layers[2].Roughness = 0.50f;
    m_Layers[2].HasCustomTexture = false;
    m_Layers[2].AlbedoTex = nullptr;
    m_Layers[2].NormalTex = nullptr;

    m_Layers[3].Name = "Accent Cyan";
    m_Layers[3].TintColor = Vec3(0.12f, 0.65f, 0.95f);
    m_Layers[3].Tiling = 16.0f;
    m_Layers[3].Roughness = 0.50f;
    m_Layers[3].HasCustomTexture = false;
    m_Layers[3].AlbedoTex = nullptr;
    m_Layers[3].NormalTex = nullptr;
}

void Terrain::ApplyOvergrownQuarantinePreset() {
    m_UseDevGrid = false;
    m_Layers[0].Name = "Overgrown Pavers";
    m_Layers[0].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[0].Tiling = 14.0f;
    m_Layers[0].Roughness = 0.85f;
    SetLayerTexture(0, "assets/textures/polyhaven/overgrown_concrete_pavers/overgrown_concrete_pavers_diff.jpg",
                       "assets/textures/polyhaven/overgrown_concrete_pavers/overgrown_concrete_pavers_nor.jpg");

    m_Layers[1].Name = "Forest Mud & Leaves";
    m_Layers[1].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[1].Tiling = 12.0f;
    m_Layers[1].Roughness = 0.92f;
    SetLayerTexture(1, "assets/textures/polyhaven/brown_mud_leaves_01/brown_mud_leaves_01_diff.jpg",
                       "assets/textures/polyhaven/brown_mud_leaves_01/brown_mud_leaves_01_nor.jpg");

    m_Layers[2].Name = "Worn Asphalt";
    m_Layers[2].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[2].Tiling = 10.0f;
    m_Layers[2].Roughness = 0.75f;
    SetLayerTexture(2, "assets/textures/polyhaven/worn_asphalt/worn_asphalt_diff.jpg",
                       "assets/textures/polyhaven/worn_asphalt/worn_asphalt_nor.jpg");

    m_Layers[3].Name = "Concrete Moss";
    m_Layers[3].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[3].Tiling = 16.0f;
    m_Layers[3].Roughness = 0.88f;
    SetLayerTexture(3, "assets/textures/polyhaven/concrete_moss/concrete_moss_diff.jpg",
                       "assets/textures/polyhaven/concrete_moss/concrete_moss_nor.jpg");
}

void Terrain::ApplyWildernessPreset() {
    m_UseDevGrid = false;
    m_Layers[0].Name = "Forest Ground";
    m_Layers[0].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[0].Tiling = 14.0f;
    m_Layers[0].Roughness = 0.90f;
    SetLayerTexture(0, "assets/textures/polyhaven/forest_ground_04/forest_ground_04_diff.jpg",
                       "assets/textures/polyhaven/forest_ground_04/forest_ground_04_nor.jpg");

    m_Layers[1].Name = "Brown Mud";
    m_Layers[1].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[1].Tiling = 12.0f;
    m_Layers[1].Roughness = 0.92f;
    SetLayerTexture(1, "assets/textures/polyhaven/brown_mud_leaves_01/brown_mud_leaves_01_diff.jpg",
                       "assets/textures/polyhaven/brown_mud_leaves_01/brown_mud_leaves_01_nor.jpg");

    m_Layers[2].Name = "Cracked Concrete";
    m_Layers[2].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[2].Tiling = 10.0f;
    m_Layers[2].Roughness = 0.80f;
    SetLayerTexture(2, "assets/textures/polyhaven/cracked_concrete/cracked_concrete_diff.jpg",
                       "assets/textures/polyhaven/cracked_concrete/cracked_concrete_nor.jpg");

    m_Layers[3].Name = "Overgrown Pavers";
    m_Layers[3].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[3].Tiling = 16.0f;
    m_Layers[3].Roughness = 0.85f;
    SetLayerTexture(3, "assets/textures/polyhaven/overgrown_concrete_pavers/overgrown_concrete_pavers_diff.jpg",
                       "assets/textures/polyhaven/overgrown_concrete_pavers/overgrown_concrete_pavers_nor.jpg");
}
"""

# Replace Raycast with robust AABB-clipped adaptive Raycast
old_raycast = """bool Terrain::Raycast(const Ray& ray, float maxDist, Vec3& outHitPoint, Vec3& outNormal) const noexcept {
    float step = 0.25f;
    float t = 0.1f;

    while (t < maxDist) {
        Vec3 p = ray.Origin + ray.Direction * t;
        float h = GetHeightAt(p.x, p.z);
        if (p.y <= h) {
            // Binary search refinement
            float t0 = t - step;
            float t1 = t;
            for (int b = 0; b < 6; ++b) {
                float tm = (t0 + t1) * 0.5f;
                Vec3 pm = ray.Origin + ray.Direction * tm;
                if (pm.y <= GetHeightAt(pm.x, pm.z)) t1 = tm;
                else t0 = tm;
            }
            outHitPoint = ray.Origin + ray.Direction * t1;
            outNormal = GetNormalAt(outHitPoint.x, outHitPoint.z);
            return true;
        }
        t += step;
    }
    return false;
}"""

new_raycast = preset_impl + """
bool Terrain::Raycast(const Ray& ray, float maxDist, Vec3& outHitPoint, Vec3& outNormal) const noexcept {
    if (m_Heights.empty() || m_GridResolution <= 1) return false;

    const float halfW = m_WorldWidth * 0.5f;
    const float halfD = m_WorldDepth * 0.5f;
    const float boxMinX = m_WorldPosition.x - halfW;
    const float boxMaxX = m_WorldPosition.x + halfW;
    const float boxMinZ = m_WorldPosition.z - halfD;
    const float boxMaxZ = m_WorldPosition.z + halfD;
    const float boxMinY = m_WorldPosition.y - 10.0f;
    const float boxMaxY = m_WorldPosition.y + m_HeightScale + 10.0f;

    // Fast Ray-AABB slab intersection test
    float tMin = 0.0f;
    float tMax = maxDist;

    // X slab
    if (std::abs(ray.Direction.x) > 1e-6f) {
        float invD = 1.0f / ray.Direction.x;
        float t0 = (boxMinX - ray.Origin.x) * invD;
        float t1 = (boxMaxX - ray.Origin.x) * invD;
        if (t0 > t1) std::swap(t0, t1);
        tMin = std::max(tMin, t0);
        tMax = std::min(tMax, t1);
        if (tMin > tMax) return false;
    } else if (ray.Origin.x < boxMinX || ray.Origin.x > boxMaxX) {
        return false;
    }

    // Y slab
    if (std::abs(ray.Direction.y) > 1e-6f) {
        float invD = 1.0f / ray.Direction.y;
        float t0 = (boxMinY - ray.Origin.y) * invD;
        float t1 = (boxMaxY - ray.Origin.y) * invD;
        if (t0 > t1) std::swap(t0, t1);
        tMin = std::max(tMin, t0);
        tMax = std::min(tMax, t1);
        if (tMin > tMax) return false;
    } else if (ray.Origin.y < boxMinY || ray.Origin.y > boxMaxY) {
        return false;
    }

    // Z slab
    if (std::abs(ray.Direction.z) > 1e-6f) {
        float invD = 1.0f / ray.Direction.z;
        float t0 = (boxMinZ - ray.Origin.z) * invD;
        float t1 = (boxMaxZ - ray.Origin.z) * invD;
        if (t0 > t1) std::swap(t0, t1);
        tMin = std::max(tMin, t0);
        tMax = std::min(tMax, t1);
        if (tMin > tMax) return false;
    } else if (ray.Origin.z < boxMinZ || ray.Origin.z > boxMaxZ) {
        return false;
    }

    float t = std::max(tMin, 0.05f);
    const float step = std::clamp((m_WorldWidth / static_cast<float>(m_GridResolution)) * 0.45f, 0.25f, 1.0f);

    while (t <= tMax) {
        Vec3 p = ray.Origin + ray.Direction * t;
        float h = GetHeightAt(p.x, p.z);
        if (p.y <= h) {
            // Binary search refinement for sub-millimeter precision
            float t0 = std::max(t - step, tMin);
            float t1 = t;
            for (int b = 0; b < 7; ++b) {
                float tm = (t0 + t1) * 0.5f;
                Vec3 pm = ray.Origin + ray.Direction * tm;
                if (pm.y <= GetHeightAt(pm.x, pm.z)) t1 = tm;
                else t0 = tm;
            }
            outHitPoint = ray.Origin + ray.Direction * t1;
            // Verify hit point is truly inside bounds
            if (outHitPoint.x >= boxMinX && outHitPoint.x <= boxMaxX &&
                outHitPoint.z >= boxMinZ && outHitPoint.z <= boxMaxZ) {
                outNormal = GetNormalAt(outHitPoint.x, outHitPoint.z);
                return true;
            }
            return false;
        }
        t += step;
    }
    return false;
}"""

if old_raycast in content:
    content = content.replace(old_raycast, new_raycast)
    print("Raycast and presets replaced.")
else:
    print("WARN: old_raycast not found.")

# 3. Replace BuildShaders and Render
old_shaders = """void Terrain::BuildShaders() {
    const char* vertexShaderSource = R"(
        #version 330 core
        layout (location = 0) in vec3 aPos;
        layout (location = 1) in vec3 aNormal;
        layout (location = 2) in vec2 aTexCoord;
        layout (location = 3) in vec3 aTangent;
        layout (location = 4) in vec4 aSplatWeights;

        out vec3 vFragPos;
        out vec3 vNormal;
        out vec2 vTexCoord;
        out vec4 vSplatWeights;
        out vec4 vFragPosLightSpaceNear;
        out vec4 vFragPosLightSpaceMid;
        out vec4 vFragPosLightSpaceFar;

        uniform mat4 u_Model;
        uniform mat4 u_View;
        uniform mat4 u_Projection;
        uniform mat4 u_LightSpaceMatrixNear;
        uniform mat4 u_LightSpaceMatrixMid;
        uniform mat4 u_LightSpaceMatrixFar;

        void main() {
            vec4 worldPos = u_Model * vec4(aPos, 1.0);
            vFragPos = worldPos.xyz;
            vNormal = mat3(transpose(inverse(u_Model))) * aNormal;
            vTexCoord = aTexCoord;
            vSplatWeights = aSplatWeights;

            vFragPosLightSpaceNear = u_LightSpaceMatrixNear * worldPos;
            vFragPosLightSpaceMid  = u_LightSpaceMatrixMid  * worldPos;
            vFragPosLightSpaceFar  = u_LightSpaceMatrixFar  * worldPos;

            gl_Position = u_Projection * u_View * worldPos;
        }
    )";

    const char* fragmentShaderSource = R"(
        #version 330 core
        in vec3 vFragPos;
        in vec3 vNormal;
        in vec2 vTexCoord;
        in vec4 vSplatWeights;
        in vec4 vFragPosLightSpaceNear;
        in vec4 vFragPosLightSpaceMid;
        in vec4 vFragPosLightSpaceFar;

        layout (location = 0) out vec4 FragColor;
        layout (location = 1) out vec4 FragNormal;

        uniform vec3 u_ViewPos;
        uniform vec3 u_LightDir;
        uniform vec3 u_LightColor;
        uniform vec3 u_AmbientColor;

        uniform sampler2D u_ShadowMapNear;
        uniform sampler2D u_ShadowMapMid;
        uniform sampler2D u_ShadowMapFar;

        float CalculateShadow(vec4 fragPosLightSpace, sampler2D shadowMap, vec3 normal, vec3 lightDir) {
            vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
            projCoords = projCoords * 0.5 + 0.5;
            if (projCoords.z > 1.0) return 0.0;

            float currentDepth = projCoords.z;
            float bias = max(0.003 * (1.0 - dot(normal, lightDir)), 0.0008);

            float shadow = 0.0;
            vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0));
            for (int x = -1; x <= 1; ++x) {
                for (int y = -1; y <= 1; ++y) {
                    float pcfDepth = texture(shadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
                    shadow += currentDepth - bias > pcfDepth ? 1.0 : 0.0;
                }
            }
            return shadow / 9.0;
        }

        void main() {
            vec3 N = normalize(vNormal);
            vec3 L = normalize(u_LightDir);
            vec3 V = normalize(u_ViewPos - vFragPos);

            // Multi-Layer Linear PBR Palettes (Calibrated for ACES Filmic Tonemapping)
            vec3 colGrass = vec3(0.11, 0.28, 0.06); // Lush Island Meadow Green
            vec3 colDirt  = vec3(0.24, 0.17, 0.11); // Warm Earthy Soil & Tactical Trail
            vec3 colRock  = vec3(0.22, 0.23, 0.25); // Weathered Granite Cliff
            vec3 colSnow  = vec3(0.68, 0.72, 0.76); // High-Altitude Limestone / Peak

            // Micro-detail texture noise via UV harmonics
            float micro1 = sin(vTexCoord.x * 24.0) * cos(vTexCoord.y * 24.0) * 0.025;
            float micro2 = cos(vTexCoord.x * 48.0) * sin(vTexCoord.y * 48.0) * 0.020;
            colGrass += vec3(micro1 * 0.6, micro1 * 1.1, micro1 * 0.4);
            colRock  += vec3(micro2, micro2, micro2);

            vec3 albedo = colGrass * vSplatWeights.x +
                          colDirt  * vSplatWeights.y +
                          colRock  * vSplatWeights.z +
                          colSnow  * vSplatWeights.w;

            float roughness = 0.90 * vSplatWeights.x + 0.92 * vSplatWeights.y + 0.75 * vSplatWeights.z + 0.65 * vSplatWeights.w;

            // CSM 3 Cascades Selection
            float dist = length(u_ViewPos - vFragPos);
            float shadow = 0.0;
            if (dist < 11.0) {
                shadow = CalculateShadow(vFragPosLightSpaceNear, u_ShadowMapNear, N, L);
            } else if (dist < 32.0) {
                shadow = CalculateShadow(vFragPosLightSpaceMid, u_ShadowMapMid, N, L);
            } else {
                shadow = CalculateShadow(vFragPosLightSpaceFar, u_ShadowMapFar, N, L);
            }

            // Direct Lighting (Half-Lambert for organic ground lighting)
            float NdotL = max(dot(N, L), 0.0);
            float halfLambert = pow(NdotL * 0.65 + 0.35, 1.35);
            vec3 directDiff = albedo * u_LightColor * halfLambert * (1.0 - shadow * 0.78);

            // Subtle specular highlight on rocks
            vec3 H = normalize(L + V);
            float NdotH = max(dot(N, H), 0.0);
            float spec = pow(NdotH, (1.0 - roughness) * 48.0 + 4.0) * (1.0 - roughness) * 0.18;
            vec3 directSpec = u_LightColor * spec * (1.0 - shadow);

            // Ambient & Sky Hemisphere Bounce Lighting
            vec3 ambient = albedo * (u_AmbientColor * 1.45 + vec3(0.05, 0.07, 0.09));

            vec3 finalColor = directDiff + directSpec + ambient;

            // Atmospheric Distance Fog
            float fogFactor = clamp((dist - 48.0) / 110.0, 0.0, 0.55);
            vec3 fogColor = mix(u_AmbientColor * 1.35, vec3(0.55, 0.68, 0.82), 0.45);
            finalColor = mix(finalColor, fogColor, fogFactor);

            FragColor = vec4(finalColor, 1.0);
            FragNormal = vec4(N * 0.5 + 0.5, roughness);
        }
    )";

    unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vertexShaderSource, NULL);
    glCompileShader(vs);

    unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fragmentShaderSource, NULL);
    glCompileShader(fs);

    m_ShaderProgram = glCreateProgram();
    glAttachShader(m_ShaderProgram, vs);
    glAttachShader(m_ShaderProgram, fs);
    glLinkProgram(m_ShaderProgram);

    glDeleteShader(vs);
    glDeleteShader(fs);

    m_LocModel              = glGetUniformLocation(m_ShaderProgram, "u_Model");
    m_LocView               = glGetUniformLocation(m_ShaderProgram, "u_View");
    m_LocProjection         = glGetUniformLocation(m_ShaderProgram, "u_Projection");
    m_LocViewPos            = glGetUniformLocation(m_ShaderProgram, "u_ViewPos");
    m_LocLightDir           = glGetUniformLocation(m_ShaderProgram, "u_LightDir");
    m_LocLightColor         = glGetUniformLocation(m_ShaderProgram, "u_LightColor");
    m_LocAmbientColor       = glGetUniformLocation(m_ShaderProgram, "u_AmbientColor");
    m_LocShadowMapNear      = glGetUniformLocation(m_ShaderProgram, "u_ShadowMapNear");
    m_LocShadowMapMid       = glGetUniformLocation(m_ShaderProgram, "u_ShadowMapMid");
    m_LocShadowMapFar       = glGetUniformLocation(m_ShaderProgram, "u_ShadowMapFar");
    m_LocLightMatrixNear    = glGetUniformLocation(m_ShaderProgram, "u_LightSpaceMatrixNear");
    m_LocLightMatrixMid     = glGetUniformLocation(m_ShaderProgram, "u_LightSpaceMatrixMid");
    m_LocLightMatrixFar     = glGetUniformLocation(m_ShaderProgram, "u_LightSpaceMatrixFar");
}

void Terrain::Render(const Camera3D& camera, const Mat4& projection,
                     const Mat4& lightNear, const Mat4& lightMid, const Mat4& lightFar,
                     unsigned int shadowNear, unsigned int shadowMid, unsigned int shadowFar,
                     const Vec3& lightDir, const Vec3& lightColor, const Vec3& ambientColor) {
    if (!m_Initialized || !m_VAO || m_IndexCount == 0) return;

    glUseProgram(m_ShaderProgram);

    Mat4 model = Mat4::Identity();
    glUniformMatrix4fv(m_LocModel, 1, GL_FALSE, model.m);
    glUniformMatrix4fv(m_LocView, 1, GL_FALSE, camera.GetViewMatrix().m);
    glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, projection.m);

    Vec3 viewPos = camera.GetPosition();
    glUniform3f(m_LocViewPos, viewPos.x, viewPos.y, viewPos.z);
    glUniform3f(m_LocLightDir, lightDir.x, lightDir.y, lightDir.z);
    glUniform3f(m_LocLightColor, lightColor.x, lightColor.y, lightColor.z);
    glUniform3f(m_LocAmbientColor, ambientColor.x, ambientColor.y, ambientColor.z);

    glUniformMatrix4fv(m_LocLightMatrixNear, 1, GL_FALSE, lightNear.m);
    glUniformMatrix4fv(m_LocLightMatrixMid,  1, GL_FALSE, lightMid.m);
    glUniformMatrix4fv(m_LocLightMatrixFar,  1, GL_FALSE, lightFar.m);

    // Bind CSM Shadow Maps on Texture Units 2, 3, 4 (matching Renderer3D so Unit 5 ORM is untouched)
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, shadowNear);
    glUniform1i(m_LocShadowMapNear, 2);

    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, shadowMid);
    glUniform1i(m_LocShadowMapMid, 3);

    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, shadowFar);
    glUniform1i(m_LocShadowMapFar, 4);

    glBindVertexArray(m_VAO);
    glDrawElements(GL_TRIANGLES, m_IndexCount, GL_UNSIGNED_INT, 0);
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
}"""

new_shaders = """void Terrain::BuildShaders() {
    const char* vertexShaderSource = R"(
        #version 330 core
        layout (location = 0) in vec3 aPos;
        layout (location = 1) in vec3 aNormal;
        layout (location = 2) in vec2 aTexCoord;
        layout (location = 3) in vec3 aTangent;
        layout (location = 4) in vec4 aSplatWeights;

        out vec3 vFragPos;
        out vec3 vNormal;
        out vec2 vTexCoord;
        out vec4 vSplatWeights;
        out vec4 vFragPosLightSpaceNear;
        out vec4 vFragPosLightSpaceMid;
        out vec4 vFragPosLightSpaceFar;

        uniform mat4 u_Model;
        uniform mat4 u_View;
        uniform mat4 u_Projection;
        uniform mat4 u_LightSpaceMatrixNear;
        uniform mat4 u_LightSpaceMatrixMid;
        uniform mat4 u_LightSpaceMatrixFar;

        void main() {
            vec4 worldPos = u_Model * vec4(aPos, 1.0);
            vFragPos = worldPos.xyz;
            vNormal = mat3(transpose(inverse(u_Model))) * aNormal;
            vTexCoord = aTexCoord;
            vSplatWeights = aSplatWeights;

            vFragPosLightSpaceNear = u_LightSpaceMatrixNear * worldPos;
            vFragPosLightSpaceMid  = u_LightSpaceMatrixMid  * worldPos;
            vFragPosLightSpaceFar  = u_LightSpaceMatrixFar  * worldPos;

            gl_Position = u_Projection * u_View * worldPos;
        }
    )";

    const char* fragmentShaderSource = R"(
        #version 330 core
        in vec3 vFragPos;
        in vec3 vNormal;
        in vec2 vTexCoord;
        in vec4 vSplatWeights;
        in vec4 vFragPosLightSpaceNear;
        in vec4 vFragPosLightSpaceMid;
        in vec4 vFragPosLightSpaceFar;

        layout (location = 0) out vec4 FragColor;
        layout (location = 1) out vec4 FragNormal;

        uniform vec3 u_ViewPos;
        uniform vec3 u_LightDir;
        uniform vec3 u_LightColor;
        uniform vec3 u_AmbientColor;

        uniform sampler2D u_ShadowMapNear;
        uniform sampler2D u_ShadowMapMid;
        uniform sampler2D u_ShadowMapFar;

        // Unreal Dev Grid Mode (1 = UE5 Gray/White Checkers with 1m & 10m lines, 0 = PBR Blended Layers)
        uniform int u_UseDevGrid;

        // 4 Multi-Texture PBR Material Layers
        uniform sampler2D u_Layer0_Albedo;
        uniform sampler2D u_Layer1_Albedo;
        uniform sampler2D u_Layer2_Albedo;
        uniform sampler2D u_Layer3_Albedo;

        uniform sampler2D u_Layer0_Normal;
        uniform sampler2D u_Layer1_Normal;
        uniform sampler2D u_Layer2_Normal;
        uniform sampler2D u_Layer3_Normal;

        uniform int   u_HasLayerTex[4];
        uniform float u_LayerTiling[4];
        uniform float u_LayerRoughness[4];
        uniform vec3  u_LayerTint[4];

        float CalculateShadow(vec4 fragPosLightSpace, sampler2D shadowMap, vec3 normal, vec3 lightDir) {
            vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
            projCoords = projCoords * 0.5 + 0.5;
            if (projCoords.z > 1.0) return 0.0;

            float currentDepth = projCoords.z;
            float bias = max(0.003 * (1.0 - dot(normal, lightDir)), 0.0008);

            float shadow = 0.0;
            vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0));
            for (int x = -1; x <= 1; ++x) {
                for (int y = -1; y <= 1; ++y) {
                    float pcfDepth = texture(shadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
                    shadow += currentDepth - bias > pcfDepth ? 1.0 : 0.0;
                }
            }
            return shadow / 9.0;
        }

        void main() {
            vec3 N = normalize(vNormal);
            vec3 L = normalize(u_LightDir);
            vec3 V = normalize(u_ViewPos - vFragPos);

            vec3 albedo = vec3(0.5);
            float roughness = 0.85;

            if (u_UseDevGrid == 1) {
                // =========================================================================
                // UNREAL ENGINE 5 DEV GRID (WorldGridMaterial)
                // Alternating Slate-Gray & Cool-White 1m Checkers with Anti-Aliased Lines
                // =========================================================================
                vec2 worldUV = vFragPos.xz;
                vec2 checkCoord = floor(worldUV);
                float check = mod(checkCoord.x + checkCoord.y, 2.0);
                vec3 darkSlate  = vec3(0.20, 0.21, 0.23); // UE5 Dev Grid Dark Slate
                vec3 lightSlate = vec3(0.68, 0.70, 0.73); // UE5 Dev Grid Cool Gray/White
                vec3 baseCheck = mix(darkSlate, lightSlate, check);

                // Sub-pixel anti-aliased grid lines at 1-meter and 10-meter boundaries
                vec2 dUV = max(fwidth(worldUV), vec2(0.002));
                vec2 grid1 = abs(fract(worldUV - 0.5) - 0.5) / dUV;
                float line1 = 1.0 - clamp(min(grid1.x, grid1.y), 0.0, 1.0);

                vec2 grid10 = abs(fract(worldUV * 0.1 - 0.5) - 0.5) / (dUV * 0.1);
                float line10 = 1.0 - clamp(min(grid10.x, grid10.y), 0.0, 1.0);

                // Composite checker with grid lines
                vec3 devAlbedo = mix(baseCheck, vec3(0.12, 0.13, 0.14), line1 * 0.45);
                devAlbedo = mix(devAlbedo, vec3(0.06, 0.07, 0.08), line10 * 0.85);

                albedo = devAlbedo;
                roughness = 0.60;
            } else {
                // =========================================================================
                // MULTI-LAYER PBR TEXTURED TERRAIN WITH USER TEXTURES & SPLAT BLENDING
                // =========================================================================
                vec4 weights = vSplatWeights;
                float totalWeight = weights.x + weights.y + weights.z + weights.w;
                if (totalWeight > 1e-4) {
                    weights /= totalWeight;
                } else {
                    weights = vec4(1.0, 0.0, 0.0, 0.0);
                }

                // Layer 0
                vec2 uv0 = vFragPos.xz * (u_LayerTiling[0] * 0.0625);
                vec3 col0 = (u_HasLayerTex[0] == 1) ? texture(u_Layer0_Albedo, uv0).rgb * u_LayerTint[0] : u_LayerTint[0];
                float rough0 = u_LayerRoughness[0];

                // Layer 1
                vec2 uv1 = vFragPos.xz * (u_LayerTiling[1] * 0.0625);
                vec3 col1 = (u_HasLayerTex[1] == 1) ? texture(u_Layer1_Albedo, uv1).rgb * u_LayerTint[1] : u_LayerTint[1];
                float rough1 = u_LayerRoughness[1];

                // Layer 2
                vec2 uv2 = vFragPos.xz * (u_LayerTiling[2] * 0.0625);
                vec3 col2 = (u_HasLayerTex[2] == 1) ? texture(u_Layer2_Albedo, uv2).rgb * u_LayerTint[2] : u_LayerTint[2];
                float rough2 = u_LayerRoughness[2];

                // Layer 3
                vec2 uv3 = vFragPos.xz * (u_LayerTiling[3] * 0.0625);
                vec3 col3 = (u_HasLayerTex[3] == 1) ? texture(u_Layer3_Albedo, uv3).rgb * u_LayerTint[3] : u_LayerTint[3];
                float rough3 = u_LayerRoughness[3];

                // Subtle micro-surface harmonic detail noise
                float micro = sin(vFragPos.x * 12.0) * cos(vFragPos.z * 12.0) * 0.015;

                albedo = col0 * weights.x + col1 * weights.y + col2 * weights.z + col3 * weights.w + vec3(micro);
                roughness = rough0 * weights.x + rough1 * weights.y + rough2 * weights.z + rough3 * weights.w;
            }

            // CSM 3 Cascades Selection
            float dist = length(u_ViewPos - vFragPos);
            float shadow = 0.0;
            if (dist < 11.0) {
                shadow = CalculateShadow(vFragPosLightSpaceNear, u_ShadowMapNear, N, L);
            } else if (dist < 32.0) {
                shadow = CalculateShadow(vFragPosLightSpaceMid, u_ShadowMapMid, N, L);
            } else {
                shadow = CalculateShadow(vFragPosLightSpaceFar, u_ShadowMapFar, N, L);
            }

            // Direct Lighting (Half-Lambert for organic ground lighting)
            float NdotL = max(dot(N, L), 0.0);
            float halfLambert = pow(NdotL * 0.65 + 0.35, 1.35);
            vec3 directDiff = albedo * u_LightColor * halfLambert * (1.0 - shadow * 0.78);

            // Subtle specular highlight on rocks/surfaces
            vec3 H = normalize(L + V);
            float NdotH = max(dot(N, H), 0.0);
            float spec = pow(NdotH, (1.0 - roughness) * 48.0 + 4.0) * (1.0 - roughness) * 0.18;
            vec3 directSpec = u_LightColor * spec * (1.0 - shadow);

            // Ambient & Sky Hemisphere Bounce Lighting
            vec3 ambient = albedo * (u_AmbientColor * 1.45 + vec3(0.05, 0.07, 0.09));

            vec3 finalColor = directDiff + directSpec + ambient;

            // Atmospheric Distance Fog
            float fogFactor = clamp((dist - 48.0) / 110.0, 0.0, 0.55);
            vec3 fogColor = mix(u_AmbientColor * 1.35, vec3(0.55, 0.68, 0.82), 0.45);
            finalColor = mix(finalColor, fogColor, fogFactor);

            FragColor = vec4(finalColor, 1.0);
            FragNormal = vec4(N * 0.5 + 0.5, roughness);
        }
    )";

    unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vertexShaderSource, NULL);
    glCompileShader(vs);

    unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fragmentShaderSource, NULL);
    glCompileShader(fs);

    m_ShaderProgram = glCreateProgram();
    glAttachShader(m_ShaderProgram, vs);
    glAttachShader(m_ShaderProgram, fs);
    glLinkProgram(m_ShaderProgram);

    glDeleteShader(vs);
    glDeleteShader(fs);

    m_LocModel              = glGetUniformLocation(m_ShaderProgram, "u_Model");
    m_LocView               = glGetUniformLocation(m_ShaderProgram, "u_View");
    m_LocProjection         = glGetUniformLocation(m_ShaderProgram, "u_Projection");
    m_LocViewPos            = glGetUniformLocation(m_ShaderProgram, "u_ViewPos");
    m_LocLightDir           = glGetUniformLocation(m_ShaderProgram, "u_LightDir");
    m_LocLightColor         = glGetUniformLocation(m_ShaderProgram, "u_LightColor");
    m_LocAmbientColor       = glGetUniformLocation(m_ShaderProgram, "u_AmbientColor");
    m_LocShadowMapNear      = glGetUniformLocation(m_ShaderProgram, "u_ShadowMapNear");
    m_LocShadowMapMid       = glGetUniformLocation(m_ShaderProgram, "u_ShadowMapMid");
    m_LocShadowMapFar       = glGetUniformLocation(m_ShaderProgram, "u_ShadowMapFar");
    m_LocLightMatrixNear    = glGetUniformLocation(m_ShaderProgram, "u_LightSpaceMatrixNear");
    m_LocLightMatrixMid     = glGetUniformLocation(m_ShaderProgram, "u_LightSpaceMatrixMid");
    m_LocLightMatrixFar     = glGetUniformLocation(m_ShaderProgram, "u_LightSpaceMatrixFar");

    m_LocUseDevGrid         = glGetUniformLocation(m_ShaderProgram, "u_UseDevGrid");
    m_LocLayerAlbedo[0]     = glGetUniformLocation(m_ShaderProgram, "u_Layer0_Albedo");
    m_LocLayerAlbedo[1]     = glGetUniformLocation(m_ShaderProgram, "u_Layer1_Albedo");
    m_LocLayerAlbedo[2]     = glGetUniformLocation(m_ShaderProgram, "u_Layer2_Albedo");
    m_LocLayerAlbedo[3]     = glGetUniformLocation(m_ShaderProgram, "u_Layer3_Albedo");
    m_LocLayerNormal[0]     = glGetUniformLocation(m_ShaderProgram, "u_Layer0_Normal");
    m_LocLayerNormal[1]     = glGetUniformLocation(m_ShaderProgram, "u_Layer1_Normal");
    m_LocLayerNormal[2]     = glGetUniformLocation(m_ShaderProgram, "u_Layer2_Normal");
    m_LocLayerNormal[3]     = glGetUniformLocation(m_ShaderProgram, "u_Layer3_Normal");

    m_LocHasLayerTex[0]     = glGetUniformLocation(m_ShaderProgram, "u_HasLayerTex[0]");
    m_LocHasLayerTex[1]     = glGetUniformLocation(m_ShaderProgram, "u_HasLayerTex[1]");
    m_LocHasLayerTex[2]     = glGetUniformLocation(m_ShaderProgram, "u_HasLayerTex[2]");
    m_LocHasLayerTex[3]     = glGetUniformLocation(m_ShaderProgram, "u_HasLayerTex[3]");

    m_LocLayerTiling[0]     = glGetUniformLocation(m_ShaderProgram, "u_LayerTiling[0]");
    m_LocLayerTiling[1]     = glGetUniformLocation(m_ShaderProgram, "u_LayerTiling[1]");
    m_LocLayerTiling[2]     = glGetUniformLocation(m_ShaderProgram, "u_LayerTiling[2]");
    m_LocLayerTiling[3]     = glGetUniformLocation(m_ShaderProgram, "u_LayerTiling[3]");

    m_LocLayerRoughness[0]  = glGetUniformLocation(m_ShaderProgram, "u_LayerRoughness[0]");
    m_LocLayerRoughness[1]  = glGetUniformLocation(m_ShaderProgram, "u_LayerRoughness[1]");
    m_LocLayerRoughness[2]  = glGetUniformLocation(m_ShaderProgram, "u_LayerRoughness[2]");
    m_LocLayerRoughness[3]  = glGetUniformLocation(m_ShaderProgram, "u_LayerRoughness[3]");

    m_LocLayerTint[0]       = glGetUniformLocation(m_ShaderProgram, "u_LayerTint[0]");
    m_LocLayerTint[1]       = glGetUniformLocation(m_ShaderProgram, "u_LayerTint[1]");
    m_LocLayerTint[2]       = glGetUniformLocation(m_ShaderProgram, "u_LayerTint[2]");
    m_LocLayerTint[3]       = glGetUniformLocation(m_ShaderProgram, "u_LayerTint[3]");
}

void Terrain::Render(const Camera3D& camera, const Mat4& projection,
                     const Mat4& lightNear, const Mat4& lightMid, const Mat4& lightFar,
                     unsigned int shadowNear, unsigned int shadowMid, unsigned int shadowFar,
                     const Vec3& lightDir, const Vec3& lightColor, const Vec3& ambientColor) {
    if (!m_Initialized || !m_VAO || m_IndexCount == 0) return;

    glUseProgram(m_ShaderProgram);

    Mat4 model = Mat4::Identity();
    glUniformMatrix4fv(m_LocModel, 1, GL_FALSE, model.m);
    glUniformMatrix4fv(m_LocView, 1, GL_FALSE, camera.GetViewMatrix().m);
    glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, projection.m);

    Vec3 viewPos = camera.GetPosition();
    glUniform3f(m_LocViewPos, viewPos.x, viewPos.y, viewPos.z);
    glUniform3f(m_LocLightDir, lightDir.x, lightDir.y, lightDir.z);
    glUniform3f(m_LocLightColor, lightColor.x, lightColor.y, lightColor.z);
    glUniform3f(m_LocAmbientColor, ambientColor.x, ambientColor.y, ambientColor.z);

    glUniformMatrix4fv(m_LocLightMatrixNear, 1, GL_FALSE, lightNear.m);
    glUniformMatrix4fv(m_LocLightMatrixMid,  1, GL_FALSE, lightMid.m);
    glUniformMatrix4fv(m_LocLightMatrixFar,  1, GL_FALSE, lightFar.m);

    // Bind CSM Shadow Maps on Texture Units 2, 3, 4
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, shadowNear);
    glUniform1i(m_LocShadowMapNear, 2);

    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, shadowMid);
    glUniform1i(m_LocShadowMapMid, 3);

    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, shadowFar);
    glUniform1i(m_LocShadowMapFar, 4);

    // Upload Dev Grid Toggle
    glUniform1i(m_LocUseDevGrid, m_UseDevGrid ? 1 : 0);

    // Bind Layer 0..3 Albedo Textures (Units 5..8) and Normal Textures (Units 9..12)
    auto defaultWhite = Texture2D::GetDefaultWhite();
    auto defaultNormal = Texture2D::GetDefaultFlatNormal();
    unsigned int defWhiteId = defaultWhite ? defaultWhite->GetRendererID() : 0;
    unsigned int defNormalId = defaultNormal ? defaultNormal->GetRendererID() : 0;

    for (int i = 0; i < 4; ++i) {
        // Albedo
        glActiveTexture(GL_TEXTURE5 + i);
        unsigned int albId = (m_Layers[i].AlbedoTex && m_Layers[i].AlbedoTex->GetRendererID() != 0) 
                             ? m_Layers[i].AlbedoTex->GetRendererID() : defWhiteId;
        glBindTexture(GL_TEXTURE_2D, albId);
        glUniform1i(m_LocLayerAlbedo[i], 5 + i);

        // Normal
        glActiveTexture(GL_TEXTURE9 + i);
        unsigned int norId = (m_Layers[i].NormalTex && m_Layers[i].NormalTex->GetRendererID() != 0)
                             ? m_Layers[i].NormalTex->GetRendererID() : defNormalId;
        glBindTexture(GL_TEXTURE_2D, norId);
        glUniform1i(m_LocLayerNormal[i], 9 + i);

        // Uniform properties
        int hasTex = (m_Layers[i].HasCustomTexture && m_Layers[i].AlbedoTex) ? 1 : 0;
        glUniform1i(m_LocHasLayerTex[i], hasTex);
        glUniform1f(m_LocLayerTiling[i], std::max(m_Layers[i].Tiling, 0.1f));
        glUniform1f(m_LocLayerRoughness[i], std::clamp(m_Layers[i].Roughness, 0.05f, 1.0f));
        glUniform3f(m_LocLayerTint[i], m_Layers[i].TintColor.x, m_Layers[i].TintColor.y, m_Layers[i].TintColor.z);
    }

    glBindVertexArray(m_VAO);
    glDrawElements(GL_TRIANGLES, m_IndexCount, GL_UNSIGNED_INT, 0);
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
}"""

if old_shaders in content:
    content = content.replace(old_shaders, new_shaders)
    print("Shaders and Render replaced.")
else:
    print("WARN: old_shaders not found.")

with open("src/Renderer/Terrain.cpp", "w", encoding="utf-8") as f:
    f.write(content)

print("Finished updating src/Renderer/Terrain.cpp")
