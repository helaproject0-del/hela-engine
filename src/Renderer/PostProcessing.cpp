#include "PostProcessing.h"
#include <glad/glad.h>
#include <iostream>
#include <cmath>
#include <algorithm>

namespace Hela {

static const char* s_FullscreenVS = R"(
#version 330 core
out vec2 TexCoords;

void main() {
    float x = -1.0 + float((gl_VertexID & 1) << 2);
    float y = -1.0 + float((gl_VertexID & 2) << 1);
    TexCoords = vec2(x * 0.5 + 0.5, y * 0.5 + 0.5);
    gl_Position = vec4(x, y, 0.0, 1.0);
}
)";

static const char* s_DownsampleFS = R"(
#version 330 core
in vec2 TexCoords;
out vec3 FragColor;

uniform sampler2D u_SrcTexture;
uniform vec2 u_SrcResolution;
uniform int u_MipLevel;
uniform float u_Threshold;
uniform float u_SoftKnee;

vec3 Prefilter(vec3 color) {
    float brightness = max(color.r, max(color.g, color.b));
    float knee = u_Threshold * u_SoftKnee;
    float soft = brightness - u_Threshold + knee;
    soft = clamp(soft, 0.0, 2.0 * knee);
    soft = (soft * soft) / (4.0 * knee + 0.00001);
    float contribution = max(soft, brightness - u_Threshold);
    contribution /= max(brightness, 0.00001);
    return color * max(contribution, 0.0);
}

void main() {
    vec2 texelSize = 1.0 / u_SrcResolution;
    float x = texelSize.x;
    float y = texelSize.y;

    // 13-tap tent filter sampling pattern (Call of Duty / Jorge Jimenez)
    vec3 a = texture(u_SrcTexture, vec2(TexCoords.x - 2.0 * x, TexCoords.y + 2.0 * y)).rgb;
    vec3 b = texture(u_SrcTexture, vec2(TexCoords.x,           TexCoords.y + 2.0 * y)).rgb;
    vec3 c = texture(u_SrcTexture, vec2(TexCoords.x + 2.0 * x, TexCoords.y + 2.0 * y)).rgb;

    vec3 d = texture(u_SrcTexture, vec2(TexCoords.x - x,       TexCoords.y + y)).rgb;
    vec3 e = texture(u_SrcTexture, vec2(TexCoords.x + x,       TexCoords.y + y)).rgb;

    vec3 f = texture(u_SrcTexture, vec2(TexCoords.x - 2.0 * x, TexCoords.y)).rgb;
    vec3 g = texture(u_SrcTexture, vec2(TexCoords.x,           TexCoords.y)).rgb;
    vec3 h = texture(u_SrcTexture, vec2(TexCoords.x + 2.0 * x, TexCoords.y)).rgb;

    vec3 i = texture(u_SrcTexture, vec2(TexCoords.x - x,       TexCoords.y - y)).rgb;
    vec3 j = texture(u_SrcTexture, vec2(TexCoords.x + x,       TexCoords.y - y)).rgb;

    vec3 k = texture(u_SrcTexture, vec2(TexCoords.x - 2.0 * x, TexCoords.y - 2.0 * y)).rgb;
    vec3 l = texture(u_SrcTexture, vec2(TexCoords.x,           TexCoords.y - 2.0 * y)).rgb;
    vec3 m = texture(u_SrcTexture, vec2(TexCoords.x + 2.0 * x, TexCoords.y - 2.0 * y)).rgb;

    // Prefilter threshold on first downsample step (Mip 0)
    if (u_MipLevel == 0) {
        a = Prefilter(a); b = Prefilter(b); c = Prefilter(c);
        d = Prefilter(d); e = Prefilter(e);
        f = Prefilter(f); g = Prefilter(g); h = Prefilter(h);
        i = Prefilter(i); j = Prefilter(j);
        k = Prefilter(k); l = Prefilter(l); m = Prefilter(m);
    }

    vec3 downsampled = e * 0.125 +
                       (a + c + k + m) * 0.03125 +
                       (b + f + h + l) * 0.0625 +
                       (d + e + i + j) * 0.125;

    downsampled = clamp(downsampled, vec3(0.0), vec3(65000.0));
    FragColor = downsampled;
}
)";

static const char* s_UpsampleFS = R"(
#version 330 core
in vec2 TexCoords;
out vec3 FragColor;

uniform sampler2D u_SrcTexture;
uniform float u_FilterRadius;

void main() {
    float x = u_FilterRadius;
    float y = u_FilterRadius;

    // 9-tap 3x3 tent filter
    vec3 a = texture(u_SrcTexture, vec2(TexCoords.x - x, TexCoords.y + y)).rgb;
    vec3 b = texture(u_SrcTexture, vec2(TexCoords.x,     TexCoords.y + y)).rgb;
    vec3 c = texture(u_SrcTexture, vec2(TexCoords.x + x, TexCoords.y + y)).rgb;

    vec3 d = texture(u_SrcTexture, vec2(TexCoords.x - x, TexCoords.y)).rgb;
    vec3 e = texture(u_SrcTexture, vec2(TexCoords.x,     TexCoords.y)).rgb;
    vec3 f = texture(u_SrcTexture, vec2(TexCoords.x + x, TexCoords.y)).rgb;

    vec3 g = texture(u_SrcTexture, vec2(TexCoords.x - x, TexCoords.y - y)).rgb;
    vec3 h = texture(u_SrcTexture, vec2(TexCoords.x,     TexCoords.y - y)).rgb;
    vec3 i = texture(u_SrcTexture, vec2(TexCoords.x + x, TexCoords.y - y)).rgb;

    vec3 upsampled = e * 4.0;
    upsampled += (b + d + f + h) * 2.0;
    upsampled += (a + c + g + i);
    upsampled *= (1.0 / 16.0);

    FragColor = clamp(upsampled, vec3(0.0), vec3(65000.0));
}
)";

static const char* s_CompositeFS = R"(
#version 330 core
in vec2 TexCoords;
out vec4 FragColor;

uniform sampler2D u_SceneTexture;
uniform sampler2D u_BloomTexture;
uniform float u_BloomIntensity;
uniform bool u_BloomEnabled;
uniform float u_Exposure;
uniform int u_Tonemapper;
uniform float u_VignetteStrength;
uniform float u_ChromaticAberration;
uniform float u_Gamma;

vec3 ACESFilm(vec3 x) {
    float a = 2.51;
    float b = 0.03;
    float c = 2.43;
    float d = 0.59;
    float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

vec3 Reinhard(vec3 x) {
    return x / (x + vec3(1.0));
}

vec3 Uncharted2Tonemap(vec3 x) {
    float A = 0.15; float B = 0.50; float C = 0.10;
    float D = 0.20; float E = 0.02; float F = 0.30;
    return ((x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F)) - E / F;
}

void main() {
    vec2 uv = TexCoords;

    // 1. Chromatic Aberration with shockwave dynamic boost
    vec3 sceneColor;
    if (u_ChromaticAberration > 0.0001) {
        vec2 dir = uv - vec2(0.5);
        float distSq = dot(dir, dir);
        vec2 offset = dir * distSq * u_ChromaticAberration * 2.2;

        float r = texture(u_SceneTexture, uv - offset).r;
        float g = texture(u_SceneTexture, uv).g;
        float b = texture(u_SceneTexture, uv + offset).b;
        sceneColor = vec3(r, g, b);
    } else {
        sceneColor = texture(u_SceneTexture, uv).rgb;
    }

    // 2. Multi-Scale Dual-Filter Bloom Blend
    vec3 bloomColor = vec3(0.0);
    if (u_BloomEnabled) {
        bloomColor = texture(u_BloomTexture, uv).rgb * u_BloomIntensity;
    }
    vec3 hdrColor = sceneColor + bloomColor;

    // 3. Exposure Adjustment
    hdrColor *= u_Exposure;

    // 4. Tonemapping Operator
    vec3 mapped;
    if (u_Tonemapper == 0) {
        mapped = ACESFilm(hdrColor);
    } else if (u_Tonemapper == 1) {
        mapped = Reinhard(hdrColor);
    } else if (u_Tonemapper == 2) {
        vec3 curr = Uncharted2Tonemap(hdrColor * 2.0);
        vec3 whiteScale = 1.0 / Uncharted2Tonemap(vec3(11.2));
        mapped = clamp(curr * whiteScale, 0.0, 1.0);
    } else {
        mapped = clamp(hdrColor, 0.0, 1.0);
    }

    // 5. Film-Grade Lens Vignette
    if (u_VignetteStrength > 0.001) {
        vec2 vCoord = (uv - vec2(0.5)) * vec2(1.0, 0.95);
        float vDist = length(vCoord);
        float vig = smoothstep(0.85, 0.25, vDist * (1.0 + u_VignetteStrength * 0.7));
        mapped *= mix(0.70, 1.0, vig);
    }

    // 6. Gamma Correction (Linear -> sRGB)
    mapped = pow(mapped, vec3(1.0 / u_Gamma));

    FragColor = vec4(mapped, 1.0);
}
)";

static unsigned int CompileShader(unsigned int type, const char* source) {
    unsigned int id = glCreateShader(type);
    glShaderSource(id, 1, &source, nullptr);
    glCompileShader(id);

    int result;
    glGetShaderiv(id, GL_COMPILE_STATUS, &result);
    if (result == GL_FALSE) {
        int length;
        glGetShaderiv(id, GL_INFO_LOG_LENGTH, &length);
        std::vector<char> message(length);
        glGetShaderInfoLog(id, length, &length, message.data());
        std::cerr << "[HELA ERROR] Failed to compile "
                  << (type == GL_VERTEX_SHADER ? "Vertex" : "Fragment")
                  << " Post-Processing shader: " << message.data() << std::endl;
        glDeleteShader(id);
        return 0;
    }
    return id;
}

static unsigned int CreateProgram(const char* vsSource, const char* fsSource) {
    unsigned int program = glCreateProgram();
    unsigned int vs = CompileShader(GL_VERTEX_SHADER, vsSource);
    unsigned int fs = CompileShader(GL_FRAGMENT_SHADER, fsSource);

    if (vs == 0 || fs == 0) return 0;

    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);

    int isLinked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &isLinked);
    if (isLinked == GL_FALSE) {
        int length;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
        std::vector<char> message(length);
        glGetProgramInfoLog(program, length, &length, message.data());
        std::cerr << "[HELA ERROR] Failed to link Post-Processing program: " << message.data() << std::endl;
        glDeleteProgram(program);
        glDeleteShader(vs);
        glDeleteShader(fs);
        return 0;
    }

    glDeleteShader(vs);
    glDeleteShader(fs);
    return program;
}

PostProcessing::~PostProcessing() {
    DestroyBuffers();
    if (m_DownsampleShader != 0) glDeleteProgram(m_DownsampleShader);
    if (m_UpsampleShader != 0) glDeleteProgram(m_UpsampleShader);
    if (m_CompositeShader != 0) glDeleteProgram(m_CompositeShader);
    if (m_EmptyVAO != 0) glDeleteVertexArrays(1, &m_EmptyVAO);
}

void PostProcessing::DestroyBuffers() {
    if (m_HDRFBO != 0) {
        glDeleteFramebuffers(1, &m_HDRFBO);
        glDeleteTextures(1, &m_HDRColorTexture);
        glDeleteRenderbuffers(1, &m_HDRDepthRBO);
        m_HDRFBO = 0;
        m_HDRColorTexture = 0;
        m_HDRDepthRBO = 0;
    }

    for (auto& mip : m_BloomMips) {
        if (mip.FBO != 0) glDeleteFramebuffers(1, &mip.FBO);
        if (mip.Texture != 0) glDeleteTextures(1, &mip.Texture);
    }
    m_BloomMips.clear();
}

bool PostProcessing::CompileShaders() {
    m_DownsampleShader = CreateProgram(s_FullscreenVS, s_DownsampleFS);
    m_UpsampleShader   = CreateProgram(s_FullscreenVS, s_UpsampleFS);
    m_CompositeShader  = CreateProgram(s_FullscreenVS, s_CompositeFS);

    if (!m_DownsampleShader || !m_UpsampleShader || !m_CompositeShader) {
        return false;
    }

    // Downsample Uniforms
    m_LocDownSrcTexture    = glGetUniformLocation(m_DownsampleShader, "u_SrcTexture");
    m_LocDownSrcResolution = glGetUniformLocation(m_DownsampleShader, "u_SrcResolution");
    m_LocDownMipLevel      = glGetUniformLocation(m_DownsampleShader, "u_MipLevel");
    m_LocDownThreshold     = glGetUniformLocation(m_DownsampleShader, "u_Threshold");
    m_LocDownSoftKnee      = glGetUniformLocation(m_DownsampleShader, "u_SoftKnee");

    // Upsample Uniforms
    m_LocUpSrcTexture      = glGetUniformLocation(m_UpsampleShader, "u_SrcTexture");
    m_LocUpFilterRadius    = glGetUniformLocation(m_UpsampleShader, "u_FilterRadius");

    // Composite Uniforms
    m_LocCompSceneTexture       = glGetUniformLocation(m_CompositeShader, "u_SceneTexture");
    m_LocCompBloomTexture       = glGetUniformLocation(m_CompositeShader, "u_BloomTexture");
    m_LocCompBloomIntensity     = glGetUniformLocation(m_CompositeShader, "u_BloomIntensity");
    m_LocCompBloomEnabled       = glGetUniformLocation(m_CompositeShader, "u_BloomEnabled");
    m_LocCompExposure           = glGetUniformLocation(m_CompositeShader, "u_Exposure");
    m_LocCompTonemapper         = glGetUniformLocation(m_CompositeShader, "u_Tonemapper");
    m_LocCompVignette           = glGetUniformLocation(m_CompositeShader, "u_VignetteStrength");
    m_LocCompChromaticAberration = glGetUniformLocation(m_CompositeShader, "u_ChromaticAberration");
    m_LocCompGamma              = glGetUniformLocation(m_CompositeShader, "u_Gamma");

    return true;
}

void PostProcessing::CreateHDRFramebuffer(int width, int height) {
    if (m_HDRFBO != 0) {
        glDeleteFramebuffers(1, &m_HDRFBO);
        glDeleteTextures(1, &m_HDRColorTexture);
        glDeleteRenderbuffers(1, &m_HDRDepthRBO);
        m_HDRFBO = 0;
    }

    glGenFramebuffers(1, &m_HDRFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_HDRFBO);

    // 16-bit Floating-Point HDR Color Target
    glGenTextures(1, &m_HDRColorTexture);
    glBindTexture(GL_TEXTURE_2D, m_HDRColorTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_HDRColorTexture, 0);

    // 24-bit Depth & 8-bit Stencil Renderbuffer
    glGenRenderbuffers(1, &m_HDRDepthRBO);
    glBindRenderbuffer(GL_RENDERBUFFER, m_HDRDepthRBO);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, m_HDRDepthRBO);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[HELA ERROR] Failed to create HDR Framebuffer!" << std::endl;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void PostProcessing::CreateBloomChain(int width, int height) {
    for (auto& mip : m_BloomMips) {
        if (mip.FBO != 0) glDeleteFramebuffers(1, &mip.FBO);
        if (mip.Texture != 0) glDeleteTextures(1, &mip.Texture);
    }
    m_BloomMips.clear();

    int curW = width;
    int curH = height;

    for (size_t i = 0; i < BLOOM_MIP_COUNT; ++i) {
        curW = std::max(curW >> 1, 1);
        curH = std::max(curH >> 1, 1);

        BloomMip mip;
        mip.Width = curW;
        mip.Height = curH;

        glGenFramebuffers(1, &mip.FBO);
        glBindFramebuffer(GL_FRAMEBUFFER, mip.FBO);

        glGenTextures(1, &mip.Texture);
        glBindTexture(GL_TEXTURE_2D, mip.Texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, curW, curH, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mip.Texture, 0);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            std::cerr << "[HELA ERROR] Failed to create Bloom Mip level " << i << std::endl;
        }

        m_BloomMips.push_back(mip);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

bool PostProcessing::Initialize(int width, int height) {
    m_Width = std::max(width, 1);
    m_Height = std::max(height, 1);

    if (!CompileShaders()) {
        std::cerr << "[HELA ERROR] Failed to initialize Post-Processing Shaders!" << std::endl;
        return false;
    }

    // Zero-VBO Fullscreen VAO (required in OpenGL Core Profile)
    glGenVertexArrays(1, &m_EmptyVAO);

    CreateHDRFramebuffer(m_Width, m_Height);
    CreateBloomChain(m_Width, m_Height);

    std::cout << "[HELA OK] HDR Post-Processing Pipeline Initialized (ACES Tonemapper, Dual-Filter Bloom 5-Mip Pyramid, Vignette & Chromatic Aberration)!" << std::endl;
    return true;
}

void PostProcessing::Resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    if (width == m_Width && height == m_Height) return;

    m_Width = width;
    m_Height = height;

    CreateHDRFramebuffer(m_Width, m_Height);
    CreateBloomChain(m_Width, m_Height);
}

void PostProcessing::BeginScene(float r, float g, float b, float a) {
    glBindFramebuffer(GL_FRAMEBUFFER, m_HDRFBO);
    glViewport(0, 0, m_Width, m_Height);
    glClearColor(r, g, b, a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
}

void PostProcessing::EndSceneAndComposite(float cameraTrauma) {
    // -------------------------------------------------------------------------
    // PASS A: Dual-Filter Bloom Downsample & Progressive Upsample Chain
    // -------------------------------------------------------------------------
    if (m_Settings.EnableBloom && !m_BloomMips.empty()) {
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glBindVertexArray(m_EmptyVAO);

        // --- Progressive Downsampling ---
        glUseProgram(m_DownsampleShader);
        glUniform1f(m_LocDownThreshold, m_Settings.BloomThreshold);
        glUniform1f(m_LocDownSoftKnee, m_Settings.BloomSoftKnee);

        unsigned int inputTex = m_HDRColorTexture;
        int inputW = m_Width;
        int inputH = m_Height;

        for (size_t i = 0; i < m_BloomMips.size(); ++i) {
            const auto& mip = m_BloomMips[i];
            glViewport(0, 0, mip.Width, mip.Height);
            glBindFramebuffer(GL_FRAMEBUFFER, mip.FBO);

            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, inputTex);
            glUniform1i(m_LocDownSrcTexture, 0);
            glUniform2f(m_LocDownSrcResolution, static_cast<float>(inputW), static_cast<float>(inputH));
            glUniform1i(m_LocDownMipLevel, static_cast<int>(i));

            glDrawArrays(GL_TRIANGLES, 0, 3);

            inputTex = mip.Texture;
            inputW = mip.Width;
            inputH = mip.Height;
        }

        // --- Progressive Upsampling with Additive Blending (Tent Filter) ---
        glUseProgram(m_UpsampleShader);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);

        for (int i = static_cast<int>(m_BloomMips.size()) - 1; i > 0; --i) {
            const auto& currentMip = m_BloomMips[i];
            const auto& nextMip = m_BloomMips[i - 1];

            glViewport(0, 0, nextMip.Width, nextMip.Height);
            glBindFramebuffer(GL_FRAMEBUFFER, nextMip.FBO);

            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, currentMip.Texture);
            glUniform1i(m_LocUpSrcTexture, 0);
            glUniform1f(m_LocUpFilterRadius, 0.005f);

            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glDisable(GL_BLEND);
    }

    // -------------------------------------------------------------------------
    // PASS B: Final Composite Pass onto Target Framebuffer (Screen 0)
    // -------------------------------------------------------------------------
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, m_Width, m_Height);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    glUseProgram(m_CompositeShader);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_HDRColorTexture);
    glUniform1i(m_LocCompSceneTexture, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, (!m_BloomMips.empty() && m_Settings.EnableBloom) ? m_BloomMips[0].Texture : 0);
    glUniform1i(m_LocCompBloomTexture, 1);

    glUniform1f(m_LocCompBloomIntensity, m_Settings.BloomIntensity);
    glUniform1i(m_LocCompBloomEnabled, m_Settings.EnableBloom ? 1 : 0);
    glUniform1f(m_LocCompExposure, m_Settings.Exposure);
    glUniform1i(m_LocCompTonemapper, static_cast<int>(m_Settings.Tonemapper));
    glUniform1f(m_LocCompVignette, m_Settings.EnableVignette ? m_Settings.VignetteStrength : 0.0f);

    float aberration = m_Settings.EnableChromaticAberration ?
                       (m_Settings.ChromaticAberration * (1.0f + cameraTrauma * 3.5f)) : 0.0f;
    glUniform1f(m_LocCompChromaticAberration, aberration);
    glUniform1f(m_LocCompGamma, m_Settings.Gamma);

    glBindVertexArray(m_EmptyVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glEnable(GL_DEPTH_TEST);
}

} // namespace Hela
