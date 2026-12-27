#include "VRSystem.h"
#include <iostream>
#include <cmath>
#include <algorithm>

#include <cstring>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace Hela {

static const char* s_VRCompositeVertexShader = R"(
#version 330 core
layout (location = 0) in vec2 aPos;
out vec2 TexCoord;

void main() {
    TexCoord = aPos * 0.5 + 0.5;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

static const char* s_VRCompositeFragmentShader = R"(
#version 330 core
in vec2 TexCoord;
out vec4 FragColor;

uniform sampler2D uLeftTex;
uniform sampler2D uRightTex;
uniform int uVRMode; // 1 = SideBySide, 2 = AnaglyphRedCyan, 3 = TopBottom
uniform int uDistortionEnabled;
uniform float uDistortionCoeff;

// Brown-Conrady Barrel Lens Distortion for VR Fresnel/Pancake Optics
vec2 ApplyLensDistortion(vec2 uv) {
    if (uDistortionEnabled == 0) return uv;
    vec2 coord = uv * 2.0 - 1.0;
    float r2 = dot(coord, coord);
    vec2 distorted = coord * (1.0 + uDistortionCoeff * r2 + 0.05 * r2 * r2);
    return distorted * 0.5 + 0.5;
}

void main() {
    // Mode 1: Side-By-Side (SBS) Stereo
    if (uVRMode == 1) {
        if (TexCoord.x < 0.5) {
            vec2 eyeUV = vec2(TexCoord.x * 2.0, TexCoord.y);
            eyeUV = ApplyLensDistortion(eyeUV);
            if (eyeUV.x < 0.0 || eyeUV.x > 1.0 || eyeUV.y < 0.0 || eyeUV.y > 1.0) {
                FragColor = vec4(0.0, 0.0, 0.0, 1.0);
            } else {
                FragColor = texture(uLeftTex, eyeUV);
            }
        } else {
            vec2 eyeUV = vec2((TexCoord.x - 0.5) * 2.0, TexCoord.y);
            eyeUV = ApplyLensDistortion(eyeUV);
            if (eyeUV.x < 0.0 || eyeUV.x > 1.0 || eyeUV.y < 0.0 || eyeUV.y > 1.0) {
                FragColor = vec4(0.0, 0.0, 0.0, 1.0);
            } else {
                FragColor = texture(uRightTex, eyeUV);
            }
        }
        return;
    }

    // Mode 2: Anaglyph Red-Cyan (True 3D with 3D Glasses on any Monitor)
    if (uVRMode == 2) {
        vec3 leftColor = texture(uLeftTex, TexCoord).rgb;
        vec3 rightColor = texture(uRightTex, TexCoord).rgb;

        // Optimized Color Anaglyph (Preserves natural lighting and specular highlights)
        float red = leftColor.r * 0.75 + leftColor.g * 0.25;
        float green = rightColor.g * 0.85 + rightColor.b * 0.15;
        float blue = rightColor.b * 0.90 + rightColor.g * 0.10;

        FragColor = vec4(red, green, blue, 1.0);
        return;
    }

    // Mode 3: Top-Bottom Stereo
    if (uVRMode == 3) {
        if (TexCoord.y >= 0.5) {
            vec2 eyeUV = vec2(TexCoord.x, (TexCoord.y - 0.5) * 2.0);
            FragColor = texture(uLeftTex, eyeUV);
        } else {
            vec2 eyeUV = vec2(TexCoord.x, TexCoord.y * 2.0);
            FragColor = texture(uRightTex, eyeUV);
        }
        return;
    }

    // Fallback pass-through
    FragColor = texture(uLeftTex, TexCoord);
}
)";

static const char* s_VRGizmoVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;

uniform mat4 uMVP;

void main() {
    gl_Position = uMVP * vec4(aPos, 1.0);
}
)";

static const char* s_VRGizmoFragmentShader = R"(
#version 330 core
out vec4 FragColor;

uniform vec4 uColor;

void main() {
    FragColor = uColor;
}
)";

VRSystem::VRSystem() {
    DetectOpenXRRuntime();
}

VRSystem::~VRSystem() {
    DestroyStereoBuffers();

    if (m_CompositeShader) glDeleteProgram(m_CompositeShader);
    if (m_GizmoShader) glDeleteProgram(m_GizmoShader);
    if (m_GizmoVAO) glDeleteVertexArrays(1, &m_GizmoVAO);
    if (m_GizmoVBO) glDeleteBuffers(1, &m_GizmoVBO);
    if (m_FullscreenVAO) glDeleteVertexArrays(1, &m_FullscreenVAO);
}

void VRSystem::DetectOpenXRRuntime() {
    m_OpenXRInfo.Available = false;
    m_OpenXRInfo.SupportsVulkanXR = false;
    m_OpenXRInfo.LoaderProbed = true;
    m_OpenXRInfo.VulkanExtensions.clear();
    m_OpenXRInfo.RuntimeName = "HELA Desktop VR Simulator (6-DoF)";
    m_OpenXRInfo.SystemName = "Simulated Virtual Headset";
    m_OpenXRInfo.TargetWidthPerEye = 1832;
    m_OpenXRInfo.TargetHeightPerEye = 1920;
    m_OpenXRInfo.TargetRefreshRate = 90.0f;

#ifdef _WIN32
    // Modular dynamic probe against Khronos OpenXR 1.0 C ABI (zero hard DLL dependency)
    HMODULE hLoader = LoadLibraryA("openxr_loader.dll");
    if (hLoader) {
        using PFN_xrGetInstanceProcAddr = int(__stdcall*)(void*, const char*, void**);
        using PFN_xrEnumerateInstanceExtensionProperties =
            int(__stdcall*)(const char*, uint32_t, uint32_t*, void*);
        struct XrExtPropsABI {
            int32_t type;
            void* next;
            char extensionName[128];
            uint32_t extensionVersion;
        };

        m_OpenXRInfo.Available = true;
        m_OpenXRInfo.RuntimeName = "Hardware OpenXR 1.0 Loader Active";
        m_TrackingState = VRTrackingState::Connected;

        auto pGetProc = reinterpret_cast<PFN_xrGetInstanceProcAddr>(GetProcAddress(hLoader, "xrGetInstanceProcAddr"));
        auto pEnumExt = reinterpret_cast<PFN_xrEnumerateInstanceExtensionProperties>(
            GetProcAddress(hLoader, "xrEnumerateInstanceExtensionProperties"));
        if (!pEnumExt && pGetProc) {
            void* fnPtr = nullptr;
            if (pGetProc(nullptr, "xrEnumerateInstanceExtensionProperties", &fnPtr) == 0) {
                pEnumExt = reinterpret_cast<PFN_xrEnumerateInstanceExtensionProperties>(fnPtr);
            }
        }
        if (pEnumExt) {
            uint32_t extCount = 0;
            if (pEnumExt(nullptr, 0, &extCount, nullptr) >= 0 && extCount > 0 && extCount < 256u) {
                std::vector<XrExtPropsABI> props(extCount);
                for (auto& p : props) {
                    std::memset(&p, 0, sizeof(p));
                    p.type = 2; // XR_TYPE_EXTENSION_PROPERTIES
                }
                if (pEnumExt(nullptr, extCount, &extCount, props.data()) == 0) {
                    for (const auto& p : props) {
                        std::string extName(p.extensionName);
                        if (extName == "XR_KHR_vulkan_enable" || extName == "XR_KHR_vulkan_enable2") {
                            m_OpenXRInfo.SupportsVulkanXR = true;
                            m_OpenXRInfo.VulkanExtensions.push_back(extName);
                        }
                    }
                }
            }
        }
        FreeLibrary(hLoader);
    }

    // Check Windows Registry for Active OpenXR Runtime (Meta Quest / SteamVR)
    HKEY hKey;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Khronos\\OpenXR\\1", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        char runtimePath[512] = {0};
        DWORD bufSize = sizeof(runtimePath);
        if (RegQueryValueExA(hKey, "ActiveRuntime", nullptr, nullptr, (LPBYTE)runtimePath, &bufSize) == ERROR_SUCCESS) {
            std::string path(runtimePath);
            m_OpenXRInfo.Available = true;
            if (path.find("oculus") != std::string::npos || path.find("Oculus") != std::string::npos) {
                m_OpenXRInfo.RuntimeName = "Meta Quest / Oculus Link OpenXR";
                m_OpenXRInfo.SystemName = "Meta Quest 3 / Quest 2 / Quest Pro";
            } else if (path.find("steamvr") != std::string::npos || path.find("SteamVR") != std::string::npos) {
                m_OpenXRInfo.RuntimeName = "Valve SteamVR OpenXR";
                m_OpenXRInfo.SystemName = "SteamVR Headset (Index / Vive)";
            } else if (path.find("MixedReality") != std::string::npos) {
                m_OpenXRInfo.RuntimeName = "Windows Mixed Reality OpenXR";
                m_OpenXRInfo.SystemName = "WMR Headset";
            } else {
                m_OpenXRInfo.RuntimeName = "System OpenXR (" + path + ")";
            }
        }
        RegCloseKey(hKey);
    }
#endif
}

bool VRSystem::Initialize(int width, int height) {
    if (!BuildCompositeShader()) return false;
    if (!BuildGizmoShader()) return false;

    // Fullscreen triangle VAO for compositing
    glGenVertexArrays(1, &m_FullscreenVAO);

    // Gizmo line buffer
    glGenVertexArrays(1, &m_GizmoVAO);
    glGenBuffers(1, &m_GizmoVBO);

    CreateStereoBuffers(width, height);

    std::cout << "[HELA OK] VR/XR Stereoscopic Subsystem Initialized! (Mode: " 
              << m_OpenXRInfo.RuntimeName << ")" << std::endl;
    return true;
}

void VRSystem::Resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    if (width != m_StereoWidth || height != m_StereoHeight) {
        CreateStereoBuffers(width, height);
    }
}

void VRSystem::CreateStereoBuffers(int width, int height) {
    DestroyStereoBuffers();

    m_StereoWidth = std::max(width, 100);
    m_StereoHeight = std::max(height, 100);

    glGenFramebuffers(1, &m_StereoFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_StereoFBO);

    // Left Eye Texture
    glGenTextures(1, &m_LeftEyeColorTex);
    glBindTexture(GL_TEXTURE_2D, m_LeftEyeColorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, m_StereoWidth, m_StereoHeight, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // Right Eye Texture
    glGenTextures(1, &m_RightEyeColorTex);
    glBindTexture(GL_TEXTURE_2D, m_RightEyeColorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, m_StereoWidth, m_StereoHeight, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // Shared Depth Texture
    glGenTextures(1, &m_StereoDepthTex);
    glBindTexture(GL_TEXTURE_2D, m_StereoDepthTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, m_StereoWidth, m_StereoHeight, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_LeftEyeColorTex, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, m_StereoDepthTex, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void VRSystem::DestroyStereoBuffers() {
    if (m_StereoFBO) { glDeleteFramebuffers(1, &m_StereoFBO); m_StereoFBO = 0; }
    if (m_LeftEyeColorTex) { glDeleteTextures(1, &m_LeftEyeColorTex); m_LeftEyeColorTex = 0; }
    if (m_RightEyeColorTex) { glDeleteTextures(1, &m_RightEyeColorTex); m_RightEyeColorTex = 0; }
    if (m_StereoDepthTex) { glDeleteTextures(1, &m_StereoDepthTex); m_StereoDepthTex = 0; }
}

bool VRSystem::BuildCompositeShader() {
    auto compileShader = [](GLenum type, const char* src, const char* name) -> GLuint {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024];
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            std::cerr << "[HELA VR ERROR] " << name << " compile failed:\n" << log << std::endl;
            glDeleteShader(s);
            return 0;
        }
        return s;
    };

    GLuint vs = compileShader(GL_VERTEX_SHADER, s_VRCompositeVertexShader, "VRCompositeVS");
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, s_VRCompositeFragmentShader, "VRCompositeFS");
    if (!vs || !fs) return false;

    m_CompositeShader = glCreateProgram();
    glAttachShader(m_CompositeShader, vs);
    glAttachShader(m_CompositeShader, fs);
    glLinkProgram(m_CompositeShader);

    glDeleteShader(vs);
    glDeleteShader(fs);

    m_LocLeftTex = glGetUniformLocation(m_CompositeShader, "uLeftTex");
    m_LocRightTex = glGetUniformLocation(m_CompositeShader, "uRightTex");
    m_LocVRMode = glGetUniformLocation(m_CompositeShader, "uVRMode");
    m_LocDistortionEnabled = glGetUniformLocation(m_CompositeShader, "uDistortionEnabled");
    m_LocDistortionCoeff = glGetUniformLocation(m_CompositeShader, "uDistortionCoeff");

    return true;
}

bool VRSystem::BuildGizmoShader() {
    auto compileShader = [](GLenum type, const char* src, const char* name) -> GLuint {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024];
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            std::cerr << "[HELA VR ERROR] " << name << " compile failed:\n" << log << std::endl;
            glDeleteShader(s);
            return 0;
        }
        return s;
    };

    GLuint vs = compileShader(GL_VERTEX_SHADER, s_VRGizmoVertexShader, "VRGizmoVS");
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, s_VRGizmoFragmentShader, "VRGizmoFS");
    if (!vs || !fs) return false;

    m_GizmoShader = glCreateProgram();
    glAttachShader(m_GizmoShader, vs);
    glAttachShader(m_GizmoShader, fs);
    glLinkProgram(m_GizmoShader);

    glDeleteShader(vs);
    glDeleteShader(fs);

    m_LocGizmoMVP = glGetUniformLocation(m_GizmoShader, "uMVP");
    m_LocGizmoColor = glGetUniformLocation(m_GizmoShader, "uColor");

    return true;
}

void VRSystem::Update(float dt, const Camera3D& baseCamera) {
    (void)dt;
    if (m_Config.Mode == VRMode::Disabled) return;

    Vec3 headPos = baseCamera.GetPosition() + m_Config.HeadOffset;
    Vec3 front = baseCamera.GetFront();
    Vec3 right = baseCamera.GetRight();
    Vec3 up = baseCamera.GetUp();

    // Position virtual controllers slightly forward, lower and to the sides of head/chest
    Vec3 leftTargetPos = headPos + front * 0.45f - right * 0.22f - up * 0.25f;
    Vec3 rightTargetPos = headPos + front * 0.45f + right * 0.22f - up * 0.25f;

    m_LeftController.Position = leftTargetPos;
    m_LeftController.LaserEnd = leftTargetPos + (front * 0.90f - up * 0.10f) * 6.0f;

    m_RightController.Position = rightTargetPos;
    m_RightController.LaserEnd = rightTargetPos + (front * 0.90f - up * 0.10f) * 6.0f;
}

void VRSystem::CalculateEyeCameras(const Camera3D& baseCamera, float aspect, EyeCamera& outLeft, EyeCamera& outRight) const {
    Vec3 headPos = baseCamera.GetPosition() + m_Config.HeadOffset;
    Vec3 front = baseCamera.GetFront();
    Vec3 right = baseCamera.GetRight();
    Vec3 up = baseCamera.GetUp();

    float halfIPD = m_Config.IPD * 0.5f;
    float convDist = std::max(m_Config.ConvergenceDist, 0.5f);

    // Symmetrical human binocular convergence target point in front of user
    Vec3 convergenceTarget = headPos + front * convDist;

    // Left Eye Camera
    outLeft.Position = headPos - right * halfIPD;
    outLeft.ViewMatrix = Mat4::LookAt(outLeft.Position, convergenceTarget, up);

    // Right Eye Camera
    outRight.Position = headPos + right * halfIPD;
    outRight.ViewMatrix = Mat4::LookAt(outRight.Position, convergenceTarget, up);

    // Stereo Projections with customizable Eye FOV
    float fovRad = ToRadians(m_Config.EyeFov);
    outLeft.Aspect = aspect;
    outLeft.FovY = m_Config.EyeFov;
    outLeft.ProjectionMatrix = Mat4::Perspective(fovRad, aspect, 0.05f, 200.0f);

    outRight.Aspect = aspect;
    outRight.FovY = m_Config.EyeFov;
    outRight.ProjectionMatrix = Mat4::Perspective(fovRad, aspect, 0.05f, 200.0f);
}

void VRSystem::SetupEyeViewport(int eyeIndex, int totalWidth, int totalHeight) const {
    if (m_Config.Mode == VRMode::SideBySide) {
        int halfW = totalWidth / 2;
        if (eyeIndex == 0) {
            glViewport(0, 0, halfW, totalHeight);
            glScissor(0, 0, halfW, totalHeight);
        } else {
            glViewport(halfW, 0, halfW, totalHeight);
            glScissor(halfW, 0, halfW, totalHeight);
        }
    } else if (m_Config.Mode == VRMode::TopBottom) {
        int halfH = totalHeight / 2;
        if (eyeIndex == 0) {
            glViewport(0, halfH, totalWidth, halfH);
            glScissor(0, halfH, totalWidth, halfH);
        } else {
            glViewport(0, 0, totalWidth, halfH);
            glScissor(0, 0, totalWidth, halfH);
        }
    } else {
        glViewport(0, 0, totalWidth, totalHeight);
        glScissor(0, 0, totalWidth, totalHeight);
    }
}

void VRSystem::BindEyeFBO(int eyeIndex) {
    if (!m_StereoFBO) return;

    glBindFramebuffer(GL_FRAMEBUFFER, m_StereoFBO);
    unsigned int colorTex = (eyeIndex == 0) ? m_LeftEyeColorTex : m_RightEyeColorTex;
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);

    glViewport(0, 0, m_StereoWidth, m_StereoHeight);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void VRSystem::UnbindEyeFBO() {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void VRSystem::CompositeStereo(int outputWidth, int outputHeight) {
    if (!m_CompositeShader || m_Config.Mode == VRMode::Disabled) return;

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glViewport(0, 0, outputWidth, outputHeight);

    glUseProgram(m_CompositeShader);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_LeftEyeColorTex);
    glUniform1i(m_LocLeftTex, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_RightEyeColorTex);
    glUniform1i(m_LocRightTex, 1);

    int modeVal = 1;
    if (m_Config.Mode == VRMode::SideBySide || m_Config.Mode == VRMode::OpenXR) modeVal = 1;
    else if (m_Config.Mode == VRMode::AnaglyphRedCyan) modeVal = 2;
    else if (m_Config.Mode == VRMode::TopBottom) modeVal = 3;

    glUniform1i(m_LocVRMode, modeVal);
    glUniform1i(m_LocDistortionEnabled, m_Config.EnableDistortion ? 1 : 0);
    glUniform1f(m_LocDistortionCoeff, m_Config.DistortionCoeff);

    // Draw full-screen quad (3 vertices in core profile without VBO)
    static const float s_QuadVertices[] = {
        -1.0f, -1.0f,
         3.0f, -1.0f,
        -1.0f,  3.0f
    };

    glBindVertexArray(m_FullscreenVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_GizmoVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(s_QuadVertices), s_QuadVertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    glDrawArrays(GL_TRIANGLES, 0, 3);

    glEnable(GL_DEPTH_TEST);
}

void VRSystem::RenderVRControllers(const Mat4& view, const Mat4& projection) {
    if (!m_Config.ShowControllers || !m_GizmoShader) return;

    Mat4 vp = projection * view;
    glUseProgram(m_GizmoShader);
    glLineWidth(2.5f);

    auto drawController = [&](const VRControllerState& ctrl, const Vec4& color) {
        if (!ctrl.Active) return;

        // Controller Wireframe Gizmo (Handle + Ring + Laser Beam)
        Vec3 p = ctrl.Position;
        float hx = 0.04f, hy = 0.08f, hz = 0.04f;

        float vertices[] = {
            // Handle Box
            p.x - hx, p.y - hy, p.z - hz,  p.x + hx, p.y - hy, p.z - hz,
            p.x + hx, p.y - hy, p.z - hz,  p.x + hx, p.y + hy, p.z - hz,
            p.x + hx, p.y + hy, p.z - hz,  p.x - hx, p.y + hy, p.z - hz,
            p.x - hx, p.y + hy, p.z - hz,  p.x - hx, p.y - hy, p.z - hz,

            p.x - hx, p.y - hy, p.z + hz,  p.x + hx, p.y - hy, p.z + hz,
            p.x + hx, p.y - hy, p.z + hz,  p.x + hx, p.y + hy, p.z + hz,
            p.x + hx, p.y + hy, p.z + hz,  p.x - hx, p.y + hy, p.z + hz,
            p.x - hx, p.y + hy, p.z + hz,  p.x - hx, p.y - hy, p.z + hz,

            p.x - hx, p.y - hy, p.z - hz,  p.x - hx, p.y - hy, p.z + hz,
            p.x + hx, p.y - hy, p.z - hz,  p.x + hx, p.y - hy, p.z + hz,
            p.x + hx, p.y + hy, p.z - hz,  p.x + hx, p.y + hy, p.z + hz,
            p.x - hx, p.y + hy, p.z - hz,  p.x - hx, p.y + hy, p.z + hz,

            // Laser Pointer
            p.x, p.y, p.z,  ctrl.LaserEnd.x, ctrl.LaserEnd.y, ctrl.LaserEnd.z
        };

        glUniformMatrix4fv(m_LocGizmoMVP, 1, GL_FALSE, vp.Data());
        glUniform4f(m_LocGizmoColor, color.x, color.y, color.z, color.w);

        glBindVertexArray(m_GizmoVAO);
        glBindBuffer(GL_ARRAY_BUFFER, m_GizmoVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_DYNAMIC_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);

        glDrawArrays(GL_LINES, 0, 26);
    };

    // Draw Left Controller (Neon Cyan) and Right Controller (Vivid Orange / Red)
    drawController(m_LeftController, Vec4(0.2f, 0.85f, 1.0f, 0.90f));
    drawController(m_RightController, Vec4(1.0f, 0.45f, 0.15f, 0.90f));

    glLineWidth(1.0f);
}

void VRSystem::RecenterHeadPose() noexcept {
    m_Config.HeadOffset = Vec3(0.0f, 0.0f, 0.0f);
    m_Config.HeadRotation = Vec3(0.0f, 0.0f, 0.0f);
}

void VRSystem::ToggleVRMode() noexcept {
    if (m_Config.Mode == VRMode::Disabled) {
        m_Config.Mode = VRMode::SideBySide;
    } else if (m_Config.Mode == VRMode::SideBySide) {
        m_Config.Mode = VRMode::AnaglyphRedCyan;
    } else {
        m_Config.Mode = VRMode::Disabled;
    }
}

} // namespace Hela
