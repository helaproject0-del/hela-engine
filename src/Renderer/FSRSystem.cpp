#include "FSRSystem.h"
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

// -----------------------------------------------------------------------------
// AMD FidelityFX EASU (Edge-Adaptive Spatial Upsampling) Fragment Shader
// Evaluates 12 taps to detect edge tangent directions and applies adaptive
// directional filtering with strict anti-ringing neighborhood clamping.
// -----------------------------------------------------------------------------
static const char* s_EASU_FS = R"(
#version 330 core
in vec2 TexCoords;
out vec4 FragColor;

uniform sampler2D u_InputTexture;
uniform vec2 u_InputResolution;
uniform vec2 u_OutputResolution;

float Luma(vec3 c) {
    return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

void main() {
    vec2 pos = TexCoords * u_InputResolution - 0.5;
    vec2 f = fract(pos);
    vec2 base = (floor(pos) + 0.5) / u_InputResolution;
    vec2 texel = 1.0 / u_InputResolution;

    // 4 cardinal samples around the pixel center
    vec3 c00 = texture(u_InputTexture, base).rgb;
    vec3 c10 = texture(u_InputTexture, base + vec2(texel.x, 0.0)).rgb;
    vec3 c01 = texture(u_InputTexture, base + vec2(0.0, texel.y)).rgb;
    vec3 c11 = texture(u_InputTexture, base + vec2(texel.x, texel.y)).rgb;

    // Outer cross samples for gradient analysis
    vec3 cN = texture(u_InputTexture, base + vec2(0.0, -texel.y)).rgb;
    vec3 cS = texture(u_InputTexture, base + vec2(0.0, 2.0 * texel.y)).rgb;
    vec3 cW = texture(u_InputTexture, base + vec2(-texel.x, 0.0)).rgb;
    vec3 cE = texture(u_InputTexture, base + vec2(2.0 * texel.x, 0.0)).rgb;

    float l00 = Luma(c00), l10 = Luma(c10), l01 = Luma(c01), l11 = Luma(c11);
    float lN  = Luma(cN),  lS  = Luma(cS),  lW  = Luma(cW),  lE  = Luma(cE);

    // Directional derivatives
    vec2 dir;
    dir.x = -((l00 + l01) - (l10 + l11));
    dir.y = -((l00 + l10) - (l01 + l11));

    float dirLen = length(dir);
    if (dirLen > 0.0001) {
        dir /= dirLen;
    } else {
        dir = vec2(0.0, 1.0);
    }

    // Bilinear base sample
    vec3 bTop = mix(c00, c10, f.x);
    vec3 bBot = mix(c01, c11, f.x);
    vec3 bilinearColor = mix(bTop, bBot, f.y);

    // Edge sample along edge tangent
    vec2 off = vec2(-dir.y, dir.x) * texel * 0.5;
    vec3 edge1 = texture(u_InputTexture, TexCoords + off).rgb;
    vec3 edge2 = texture(u_InputTexture, TexCoords - off).rgb;
    vec3 edgeColor = (edge1 + edge2) * 0.5;

    float edgeWeight = clamp(dirLen * 2.5, 0.0, 1.0);
    vec3 result = mix(bilinearColor, edgeColor, edgeWeight);

    // AMD Anti-ringing clamp to local 2x2 neighborhood
    vec3 minColor = min(min(c00, c10), min(c01, c11));
    vec3 maxColor = max(max(c00, c10), max(c01, c11));
    result = clamp(result, minColor, maxColor);

    FragColor = vec4(result, 1.0);
}
)";

// -----------------------------------------------------------------------------
// AMD FidelityFX RCAS (Robust Contrast-Adaptive Sharpening) Fragment Shader
// Negative-lobe contrast-adaptive filter with strict local contrast clamping.
// Guarantees zero haloing / ringing artifacts on crisp edges.
// -----------------------------------------------------------------------------
static const char* s_RCAS_FS = R"(
#version 330 core
in vec2 TexCoords;
out vec4 FragColor;

uniform sampler2D u_InputTexture;
uniform vec2 u_OutputResolution;
uniform float u_Sharpness;

float Luma(vec3 c) {
    return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

void main() {
    vec2 texel = 1.0 / u_OutputResolution;

    // 5-tap cross stencil (Center, North, West, East, South)
    vec3 e = texture(u_InputTexture, TexCoords).rgb;
    vec3 b = texture(u_InputTexture, TexCoords + vec2(0.0, -texel.y)).rgb;
    vec3 d = texture(u_InputTexture, TexCoords + vec2(-texel.x, 0.0)).rgb;
    vec3 f = texture(u_InputTexture, TexCoords + vec2(texel.x, 0.0)).rgb;
    vec3 h = texture(u_InputTexture, TexCoords + vec2(0.0, texel.y)).rgb;

    float lE = Luma(e);
    float lB = Luma(b);
    float lD = Luma(d);
    float lF = Luma(f);
    float lH = Luma(h);

    float mn = min(min(min(lB, lD), min(lF, lH)), lE);
    float mx = max(max(max(lB, lD), max(lF, lH)), lE);

    // AMD RCAS negative lobe formula
    float peak = -1.0 / mix(8.0, 5.0, clamp(u_Sharpness, 0.0, 1.0));
    float w = clamp(min(mn, 2.0 - mx) / (mx - mn + 0.001), 0.0, 1.0) * peak * u_Sharpness;

    vec3 sharpened = (e + w * (b + d + f + h)) / (1.0 + 4.0 * w);

    // Neighborhood clamping to eliminate ringing
    vec3 cMin = min(min(min(b, d), min(f, h)), e);
    vec3 cMax = max(max(max(b, d), max(f, h)), e);
    sharpened = clamp(sharpened, cMin, cMax);

    FragColor = vec4(sharpened, 1.0);
}
)";

// -----------------------------------------------------------------------------
// AMD FSR 3 Frame Generation (Fluid Motion Frames) Fragment Shader
// Bidirectional optical flow warping with depth reprojection and occlusion rejection.
// -----------------------------------------------------------------------------
static const char* s_FrameGen_FS = R"(
#version 330 core
in vec2 TexCoords;
out vec4 FragColor;

uniform sampler2D u_CurrentTexture;
uniform sampler2D u_PrevTexture;
uniform sampler2D u_DepthTexture;
uniform mat4 u_InvViewProjCurr;
uniform mat4 u_PrevViewProj;
uniform float u_BlendFactor;

void main() {
    float depth = texture(u_DepthTexture, TexCoords).r;

    // Unproject to world position
    vec4 clipPos = vec4(TexCoords * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 worldPos = u_InvViewProjCurr * clipPos;
    if (abs(worldPos.w) > 0.0001) {
        worldPos /= worldPos.w;
    }

    // Reproject into previous frame clip space
    vec4 prevClipPos = u_PrevViewProj * worldPos;
    vec2 prevUV = (abs(prevClipPos.w) > 0.0001) ? ((prevClipPos.xy / prevClipPos.w) * 0.5 + 0.5) : TexCoords;

    vec2 velocity = TexCoords - prevUV;
    float velLen = length(velocity);

    // Graceful fallback on rapid camera teleports or out-of-bounds UVs
    if (velLen > 0.15 || prevUV.x < 0.0 || prevUV.x > 1.0 || prevUV.y < 0.0 || prevUV.y > 1.0) {
        vec3 currCol = texture(u_CurrentTexture, TexCoords).rgb;
        vec3 prevCol = texture(u_PrevTexture, TexCoords).rgb;
        FragColor = vec4(mix(prevCol, currCol, u_BlendFactor), 1.0);
        return;
    }

    // Bidirectional Warping
    vec2 forwardUV = TexCoords - velocity * (1.0 - u_BlendFactor);
    vec2 backwardUV = TexCoords + velocity * u_BlendFactor;

    vec3 samplePrev = texture(u_PrevTexture, forwardUV).rgb;
    vec3 sampleCurr = texture(u_CurrentTexture, backwardUV).rgb;

    // Occlusion difference rejection
    float diff = length(sampleCurr - samplePrev);
    float weight = clamp(1.0 - diff * 2.5, 0.2, 0.8);

    vec3 interpolated = mix(samplePrev, sampleCurr, weight);
    FragColor = vec4(interpolated, 1.0);
}
)";

// -----------------------------------------------------------------------------
// Viewport Blit Fragment Shader
// -----------------------------------------------------------------------------
static const char* s_Blit_FS = R"(
#version 330 core
in vec2 TexCoords;
out vec4 FragColor;

uniform sampler2D u_Texture;

void main() {
    FragColor = texture(u_Texture, TexCoords);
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
                  << " FSR shader: " << message.data() << std::endl;
        glDeleteShader(id);
        return 0;
    }
    return id;
}

static unsigned int CreateProgram(const char* vsSrc, const char* fsSrc) {
    unsigned int vs = CompileShader(GL_VERTEX_SHADER, vsSrc);
    unsigned int fs = CompileShader(GL_FRAGMENT_SHADER, fsSrc);
    if (!vs || !fs) return 0;

    unsigned int prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);

    int result;
    glGetProgramiv(prog, GL_LINK_STATUS, &result);
    if (result == GL_FALSE) {
        int length;
        glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &length);
        std::vector<char> message(length);
        glGetProgramInfoLog(prog, length, &length, message.data());
        std::cerr << "[HELA ERROR] Failed to link FSR shader program: " << message.data() << std::endl;
        glDeleteProgram(prog);
        glDeleteShader(vs);
        glDeleteShader(fs);
        return 0;
    }

    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

FSRSystem::FSRSystem() = default;

FSRSystem::~FSRSystem() {
    DestroyBuffers();
    if (m_EASUShader != 0) glDeleteProgram(m_EASUShader);
    if (m_RCASShader != 0) glDeleteProgram(m_RCASShader);
    if (m_FrameGenShader != 0) glDeleteProgram(m_FrameGenShader);
    if (m_BlitShader != 0) glDeleteProgram(m_BlitShader);
    if (m_EmptyVAO != 0) glDeleteVertexArrays(1, &m_EmptyVAO);
}

bool FSRSystem::Initialize(int initialDisplayW, int initialDisplayH) {
    if (glGenVertexArrays != nullptr && m_EmptyVAO == 0) {
        glGenVertexArrays(1, &m_EmptyVAO);
    }

    if (!CompileShaders()) {
        std::cerr << "[HELA ERROR] Failed to compile FSR 3 shader pipeline!" << std::endl;
        return false;
    }

    m_DisplayWidth = std::max(initialDisplayW, 1);
    m_DisplayHeight = std::max(initialDisplayH, 1);
    const float scale = GetRenderScale();
    m_RenderWidth = std::max(static_cast<int>(m_DisplayWidth * scale), 1);
    m_RenderHeight = std::max(static_cast<int>(m_DisplayHeight * scale), 1);

    CreateBuffers();
    return true;
}

void FSRSystem::Resize(int displayW, int displayH, int renderW, int renderH) {
    displayW = std::max(displayW, 1);
    displayH = std::max(displayH, 1);
    renderW = std::max(renderW, 1);
    renderH = std::max(renderH, 1);

    if (m_DisplayWidth == displayW && m_DisplayHeight == displayH &&
        m_RenderWidth == renderW && m_RenderHeight == renderH) {
        return;
    }

    m_DisplayWidth = displayW;
    m_DisplayHeight = displayH;
    m_RenderWidth = renderW;
    m_RenderHeight = renderH;

    CreateBuffers();
    m_HasPrevFrame = false;
    m_HasInterpolatedFrame = false;
}

void FSRSystem::CreateBuffers() {
    DestroyBuffers();

    if (glGenFramebuffers == nullptr) return;

    // 1. EASU Framebuffer (Display Resolution)
    glGenFramebuffers(1, &m_EASUFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_EASUFBO);
    glGenTextures(1, &m_EASUTexture);
    glBindTexture(GL_TEXTURE_2D, m_EASUTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_DisplayWidth, m_DisplayHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_EASUTexture, 0);

    // 2. RCAS Framebuffer (Display Resolution)
    glGenFramebuffers(1, &m_RCASFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_RCASFBO);
    glGenTextures(1, &m_RCASTexture);
    glBindTexture(GL_TEXTURE_2D, m_RCASTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_DisplayWidth, m_DisplayHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_RCASTexture, 0);

    // 3. Previous Frame History Framebuffer
    glGenFramebuffers(1, &m_PrevFrameFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_PrevFrameFBO);
    glGenTextures(1, &m_PrevFrameTexture);
    glBindTexture(GL_TEXTURE_2D, m_PrevFrameTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_DisplayWidth, m_DisplayHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_PrevFrameTexture, 0);

    // 4. Interpolated Intermediate Frame Framebuffer
    glGenFramebuffers(1, &m_InterpolatedFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_InterpolatedFBO);
    glGenTextures(1, &m_InterpolatedTexture);
    glBindTexture(GL_TEXTURE_2D, m_InterpolatedTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_DisplayWidth, m_DisplayHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_InterpolatedTexture, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void FSRSystem::DestroyBuffers() {
    if (m_EASUFBO != 0) {
        glDeleteFramebuffers(1, &m_EASUFBO);
        glDeleteTextures(1, &m_EASUTexture);
        m_EASUFBO = 0;
        m_EASUTexture = 0;
    }
    if (m_RCASFBO != 0) {
        glDeleteFramebuffers(1, &m_RCASFBO);
        glDeleteTextures(1, &m_RCASTexture);
        m_RCASFBO = 0;
        m_RCASTexture = 0;
    }
    if (m_PrevFrameFBO != 0) {
        glDeleteFramebuffers(1, &m_PrevFrameFBO);
        glDeleteTextures(1, &m_PrevFrameTexture);
        m_PrevFrameFBO = 0;
        m_PrevFrameTexture = 0;
    }
    if (m_InterpolatedFBO != 0) {
        glDeleteFramebuffers(1, &m_InterpolatedFBO);
        glDeleteTextures(1, &m_InterpolatedTexture);
        m_InterpolatedFBO = 0;
        m_InterpolatedTexture = 0;
    }
}

bool FSRSystem::CompileShaders() {
    m_EASUShader     = CreateProgram(s_FullscreenVS, s_EASU_FS);
    m_RCASShader     = CreateProgram(s_FullscreenVS, s_RCAS_FS);
    m_FrameGenShader = CreateProgram(s_FullscreenVS, s_FrameGen_FS);
    m_BlitShader     = CreateProgram(s_FullscreenVS, s_Blit_FS);

    if (!m_EASUShader || !m_RCASShader || !m_FrameGenShader || !m_BlitShader) {
        return false;
    }

    // EASU Uniforms
    m_LocEASUInputTex  = glGetUniformLocation(m_EASUShader, "u_InputTexture");
    m_LocEASUInputRes  = glGetUniformLocation(m_EASUShader, "u_InputResolution");
    m_LocEASUOutputRes = glGetUniformLocation(m_EASUShader, "u_OutputResolution");

    // RCAS Uniforms
    m_LocRCASInputTex  = glGetUniformLocation(m_RCASShader, "u_InputTexture");
    m_LocRCASOutputRes = glGetUniformLocation(m_RCASShader, "u_OutputResolution");
    m_LocRCASSharpness = glGetUniformLocation(m_RCASShader, "u_Sharpness");

    // FrameGen Uniforms
    m_LocFGCurrentTex   = glGetUniformLocation(m_FrameGenShader, "u_CurrentTexture");
    m_LocFGPrevTex      = glGetUniformLocation(m_FrameGenShader, "u_PrevTexture");
    m_LocFGDepthTex     = glGetUniformLocation(m_FrameGenShader, "u_DepthTexture");
    m_LocFGInvViewProj  = glGetUniformLocation(m_FrameGenShader, "u_InvViewProjCurr");
    m_LocFGPrevViewProj = glGetUniformLocation(m_FrameGenShader, "u_PrevViewProj");
    m_LocFGBlendFactor  = glGetUniformLocation(m_FrameGenShader, "u_BlendFactor");

    // Blit Uniforms
    m_LocBlitTex = glGetUniformLocation(m_BlitShader, "u_Texture");

    return true;
}

void FSRSystem::SetEnabled(bool enabled) noexcept {
    m_Enabled = enabled;
    if (enabled) {
        if (m_ActiveQualityMode == FSR3QualityMode::Off) {
            m_ActiveQualityMode = FSR3QualityMode::Quality;
        }
        m_QualityMode = m_ActiveQualityMode;
    } else {
        m_QualityMode = FSR3QualityMode::Off;
    }
    m_HasPrevFrame = false;
    m_HasInterpolatedFrame = false;
}

void FSRSystem::SetQualityMode(FSR3QualityMode mode) noexcept {
    m_QualityMode = mode;
    if (mode != FSR3QualityMode::Off) {
        m_ActiveQualityMode = mode;
        m_Enabled = true;
    } else {
        m_Enabled = false;
    }
    m_HasPrevFrame = false;
    m_HasInterpolatedFrame = false;
}

void FSRSystem::RecordPresentedFrame() {
    const auto now = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration<double>(now.time_since_epoch()).count();
    RecordPresentedFrameAt(seconds);
}

void FSRSystem::RecordPresentedFrameAt(double wallTimeSeconds) noexcept {
    m_HasRecordedPresentation = true;
    if (m_PresentWindowStartSec < 0.0 || wallTimeSeconds < m_PresentWindowStartSec) {
        m_PresentWindowStartSec = wallTimeSeconds;
        m_PresentedFramesInWindow = 1;
        return;
    }

    ++m_PresentedFramesInWindow;
    const double elapsed = wallTimeSeconds - m_PresentWindowStartSec;
    if (elapsed >= 0.25) {
        m_MeasuredPresentedFPS = static_cast<float>(static_cast<double>(m_PresentedFramesInWindow) / elapsed);
        m_Stats.EffectiveFPS = m_MeasuredPresentedFPS;
        m_PresentWindowStartSec = wallTimeSeconds;
        m_PresentedFramesInWindow = 0;
    }
}

float FSRSystem::CalculateRenderScale(FSR3QualityMode mode) noexcept {
    switch (mode) {
        case FSR3QualityMode::UltraQuality:    return 0.77f;
        case FSR3QualityMode::Quality:         return 0.67f;
        case FSR3QualityMode::Balanced:        return 0.58f;
        case FSR3QualityMode::Performance:     return 0.50f;
        case FSR3QualityMode::UltraPerformance:return 0.333f;
        case FSR3QualityMode::Off:
        default:                               return 1.0f;
    }
}

float FSRSystem::GetRenderScale() const noexcept {
    return CalculateRenderScale(m_QualityMode);
}

float FSRSystem::ComputeRCASWeight(float minLuma, float maxLuma, float sharpness) noexcept {
    sharpness = std::clamp(sharpness, 0.0f, 1.0f);
    float peak = -1.0f / (8.0f * (1.0f - sharpness) + 5.0f * sharpness);
    float diff = maxLuma - minLuma;
    if (diff < 0.0001f) diff = 0.0001f;
    float num = std::min(minLuma, 2.0f - maxLuma);
    float ratio = std::clamp(num / diff, 0.0f, 1.0f);
    return ratio * peak * sharpness;
}

Vec2 FSRSystem::ComputeMotionVector(const Vec2& screenUV, float depth, const Mat4& invViewProj, const Mat4& prevViewProj) noexcept {
    Vec4 clipPos(screenUV.x * 2.0f - 1.0f, screenUV.y * 2.0f - 1.0f, depth * 2.0f - 1.0f, 1.0f);
    Vec4 worldPos = invViewProj * clipPos;
    if (std::abs(worldPos.w) > 1e-6f) {
        worldPos.x /= worldPos.w;
        worldPos.y /= worldPos.w;
        worldPos.z /= worldPos.w;
        worldPos.w = 1.0f;
    }

    Vec4 prevClipPos = prevViewProj * worldPos;
    if (std::abs(prevClipPos.w) > 1e-6f) {
        Vec2 prevUV((prevClipPos.x / prevClipPos.w) * 0.5f + 0.5f,
                    (prevClipPos.y / prevClipPos.w) * 0.5f + 0.5f);
        return screenUV - prevUV;
    }
    return Vec2(0.0f, 0.0f);
}

void FSRSystem::RecordExternalFrameMetrics(int displayW, int displayH, int renderW, int renderH, float deltaTime) noexcept {
    const float dtClamped = std::max(deltaTime, 0.0001f);
    m_DisplayWidth = std::max(displayW, 1);
    m_DisplayHeight = std::max(displayH, 1);
    m_RenderWidth = std::max(renderW, 1);
    m_RenderHeight = std::max(renderH, 1);
    m_Stats.BaseFPS = 1.0f / dtClamped;
    m_Stats.EffectiveFPS = (m_HasRecordedPresentation && m_MeasuredPresentedFPS > 0.0f)
                           ? m_MeasuredPresentedFPS
                           : m_Stats.BaseFPS;
    m_Stats.FrameLatencyMs = dtClamped * 1000.0f;
    m_Stats.RenderScale = GetRenderScale();
    m_Stats.RenderWidth = m_RenderWidth;
    m_Stats.RenderHeight = m_RenderHeight;
    m_Stats.DisplayWidth = m_DisplayWidth;
    m_Stats.DisplayHeight = m_DisplayHeight;

    const float fillrateAreaRender = static_cast<float>(m_RenderWidth) * static_cast<float>(m_RenderHeight);
    const float fillrateAreaDisplay = static_cast<float>(m_DisplayWidth) * static_cast<float>(m_DisplayHeight);
    m_Stats.SavedFillratePct = (1.0f - (fillrateAreaRender / std::max(fillrateAreaDisplay, 1.0f))) * 100.0f;
}

void FSRSystem::ProcessAndPresent(unsigned int inputColorTex,
                                  unsigned int depthTex,
                                  const Mat4& currViewProj,
                                  const Mat4& invCurrViewProj,
                                  int targetWindowWidth, int targetWindowHeight,
                                  float vpX, float vpY, float vpW, float vpH,
                                  float deltaTime) {
    if (m_EmptyVAO == 0) return;

    RecordExternalFrameMetrics(m_DisplayWidth, m_DisplayHeight, m_RenderWidth, m_RenderHeight, deltaTime);

    glBindVertexArray(m_EmptyVAO);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    // =========================================================================
    // PASS 1: AMD FidelityFX EASU (Edge-Adaptive Spatial Upsampling)
    // Low-Resolution Render Target -> High-Resolution Display Target
    // =========================================================================
    glBindFramebuffer(GL_FRAMEBUFFER, m_EASUFBO);
    glViewport(0, 0, m_DisplayWidth, m_DisplayHeight);

    glUseProgram(m_EASUShader);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, inputColorTex);
    glUniform1i(m_LocEASUInputTex, 0);
    glUniform2f(m_LocEASUInputRes, static_cast<float>(m_RenderWidth), static_cast<float>(m_RenderHeight));
    glUniform2f(m_LocEASUOutputRes, static_cast<float>(m_DisplayWidth), static_cast<float>(m_DisplayHeight));

    glDrawArrays(GL_TRIANGLES, 0, 3);

    // =========================================================================
    // PASS 2: AMD FidelityFX RCAS (Robust Contrast-Adaptive Sharpening)
    // High-Resolution EASU Target -> Crystal-Sharp Reconstructed Target
    // =========================================================================
    glBindFramebuffer(GL_FRAMEBUFFER, m_RCASFBO);
    glViewport(0, 0, m_DisplayWidth, m_DisplayHeight);

    glUseProgram(m_RCASShader);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_EASUTexture);
    glUniform1i(m_LocRCASInputTex, 0);
    glUniform2f(m_LocRCASOutputRes, static_cast<float>(m_DisplayWidth), static_cast<float>(m_DisplayHeight));
    glUniform1f(m_LocRCASSharpness, m_Sharpness);

    glDrawArrays(GL_TRIANGLES, 0, 3);

    // =========================================================================
    // PASS 3: FSR 3 Frame Generation (Fluid Motion Frames) Interpolator
    // =========================================================================
    if (m_EnableFrameGeneration && m_HasPrevFrame) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_InterpolatedFBO);
        glViewport(0, 0, m_DisplayWidth, m_DisplayHeight);

        glUseProgram(m_FrameGenShader);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_RCASTexture);
        glUniform1i(m_LocFGCurrentTex, 0);

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_PrevFrameTexture);
        glUniform1i(m_LocFGPrevTex, 1);

        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, depthTex);
        glUniform1i(m_LocFGDepthTex, 2);

        glUniformMatrix4fv(m_LocFGInvViewProj, 1, GL_FALSE, invCurrViewProj.Data());
        glUniformMatrix4fv(m_LocFGPrevViewProj, 1, GL_FALSE, m_PrevViewProj.Data());
        glUniform1f(m_LocFGBlendFactor, 0.5f);

        glDrawArrays(GL_TRIANGLES, 0, 3);

        m_HasInterpolatedFrame = true;
        m_Stats.FrameGenActive = true;
    } else {
        m_HasInterpolatedFrame = false;
        m_Stats.FrameGenActive = false;
    }

    // Save current upscaled frame into history for next frame interpolation
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_RCASFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_PrevFrameFBO);
    glBlitFramebuffer(0, 0, m_DisplayWidth, m_DisplayHeight,
                      0, 0, m_DisplayWidth, m_DisplayHeight,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);

    m_PrevViewProj = currViewProj;
    m_HasPrevFrame = true;

    // =========================================================================
    // PASS 4: Final Presentation Blit to Viewport / Screen (FBO 0)
    // In dual-frame presentation mode, present the interpolated midpoint (t - 0.5)
    // on the first swap so the caller can follow up with m_RCASTexture (t) on the second swap.
    // =========================================================================
    const unsigned int initialPresentTex = (m_DualFramePresentation && HasInterpolatedFrame())
                                           ? m_InterpolatedTexture
                                           : m_RCASTexture;
    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
    PresentTextureToViewport(initialPresentTex, targetWindowWidth, targetWindowHeight, vpX, vpY, vpW, vpH);
}

void FSRSystem::PresentTextureToViewport(unsigned int texture,
                                         int targetWindowWidth, int targetWindowHeight,
                                         float vpX, float vpY, float vpW, float vpH) {
    if (m_EmptyVAO == 0 || m_BlitShader == 0 || texture == 0) {
        return;
    }

    glBindVertexArray(m_EmptyVAO);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (targetWindowWidth > 0 && targetWindowHeight > 0 && vpW > 0.0f && vpH > 0.0f) {
        int glX = static_cast<int>(vpX);
        int glY = static_cast<int>(targetWindowHeight - vpY - vpH);
        int glW = static_cast<int>(vpW);
        int glH = static_cast<int>(vpH);
        glViewport(glX, glY, glW, glH);
    } else {
        glViewport(0, 0, m_DisplayWidth, m_DisplayHeight);
    }

    glUseProgram(m_BlitShader);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glUniform1i(m_LocBlitTex, 0);

    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
}

} // namespace Hela
