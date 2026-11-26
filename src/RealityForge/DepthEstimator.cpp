#include "DepthEstimator.h"
#include "VideoDecoder.h"
#include "../Vendor/onnxruntime/onnxruntime_c_api.h"

#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace Hela::RealityForge {

namespace fs = std::filesystem;

namespace {

#ifdef _WIN32
struct IDMLDevice;
struct ID3D12CommandQueue;
struct ID3D12Resource;

enum class OrtDmlPref : uint32_t { Default = 0, HighPerformance = 1, MinimumPower = 2 };
enum class OrtDmlFilter : uint32_t { Gpu = 1 << 0 };

struct OrtDmlDeviceOptsCompat {
    OrtDmlPref Preference;
    OrtDmlFilter Filter;
};

// Binary-compatible layout with Microsoft's OrtDmlApi from dml_provider_factory.h
struct OrtDmlApiCompat {
    OrtStatus*(ORT_API_CALL* SessionOptionsAppendExecutionProvider_DML)(OrtSessionOptions* options, int device_id);
    OrtStatus*(ORT_API_CALL* SessionOptionsAppendExecutionProvider_DML1)(OrtSessionOptions* options, IDMLDevice* dml_device, ID3D12CommandQueue* cmd_queue);
    OrtStatus*(ORT_API_CALL* CreateGPUAllocationFromD3DResource)(ID3D12Resource* d3d_resource, void** dml_resource);
    OrtStatus*(ORT_API_CALL* FreeGPUAllocation)(void* dml_resource);
    OrtStatus*(ORT_API_CALL* GetD3D12ResourceFromAllocation)(OrtAllocator* provider, void* dml_resource, ID3D12Resource** d3d_resource);
    OrtStatus*(ORT_API_CALL* SessionOptionsAppendExecutionProvider_DML2)(OrtSessionOptions* options, OrtDmlDeviceOptsCompat* device_opts);
};

std::wstring ToWideStr(const std::string& utf8) {
    if (utf8.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
    if (len <= 0) return std::wstring(utf8.begin(), utf8.end());
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), out.data(), len);
    return out;
}

std::string FindFirstExistingFile(const std::vector<std::string>& candidates) {
    std::error_code ec;
    for (const auto& c : candidates) {
        if (!c.empty() && fs::exists(c, ec) && fs::is_regular_file(c, ec)) {
            return c;
        }
    }
    return {};
}
#endif

} // namespace

struct DepthEstimator::Impl {
#ifdef _WIN32
    HMODULE OrtDll = nullptr;
    HMODULE DmlDll = nullptr;
#endif
    const OrtApi* Api = nullptr;
    OrtEnv* Env = nullptr;
    OrtSessionOptions* SessionOpts = nullptr;
    OrtSession* Session = nullptr;
    OrtMemoryInfo* CpuMemInfo = nullptr;
    OrtAllocator* Allocator = nullptr;

    std::string InputName = "pixel_values";
    std::string OutputName = "predicted_depth";
    int ModelInputW = 518;
    int ModelInputH = 518;
    bool Ready = false;
};

DepthEstimator::DepthEstimator() : m_Impl(std::make_unique<Impl>()) {}

DepthEstimator::~DepthEstimator() {
    Shutdown();
}

DepthBackendStatus DepthEstimator::ProbeHardwareAndModels() {
    DepthBackendStatus status;
#ifdef _WIN32
    char exePath[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exePath, MAX_PATH);
    fs::path exeDir = fs::path(exePath).parent_path();

    status.OnnxDllPath = FindFirstExistingFile({
        (fs::path("assets/ai/onnxruntime.dll")).string(),
        (exeDir / "onnxruntime.dll").string(),
        (fs::path("assets/models/ai/onnxruntime.dll")).string()
    });
    if (status.OnnxDllPath.empty()) {
        // Fallback check in local Python site-packages (CPU inference if DirectML package isn't installed yet)
        if (const char* localApp = std::getenv("LOCALAPPDATA")) {
            for (const char* pyVer : {"Python312", "Python313", "Python311", "Python310"}) {
                fs::path candidate = fs::path(localApp) / "Programs/Python" / pyVer / "Lib/site-packages/onnxruntime/capi/onnxruntime.dll";
                std::error_code ec;
                if (fs::exists(candidate, ec)) {
                    status.OnnxDllPath = candidate.string();
                    break;
                }
            }
        }
    }
    status.OnnxDllFound = !status.OnnxDllPath.empty();

    if (status.OnnxDllFound) {
        fs::path dllDir = fs::path(status.OnnxDllPath).parent_path();
        std::error_code ec;
        bool hasDirectMLRuntime = fs::exists(dllDir / "DirectML.dll", ec) ||
                                  fs::exists("assets/ai/DirectML.dll", ec) ||
                                  fs::exists(exeDir / "DirectML.dll", ec) ||
                                  fs::exists("C:/Windows/System32/DirectML.dll", ec);
        if (hasDirectMLRuntime) {
            HMODULE probeMod = LoadLibraryExW(ToWideStr(status.OnnxDllPath).c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
            if (probeMod) {
                status.DirectMLEnabled = (GetProcAddress(probeMod, "OrtSessionOptionsAppendExecutionProvider_DML") != nullptr);
                FreeLibrary(probeMod);
            }
        }
    }

    status.ModelPath = FindFirstExistingFile({
        "assets/ai/depth_anything_v2_vits/model.onnx",
        "assets/ai/depth_anything_v2_vits/model_fp16.onnx",
        "assets/ai/depth_anything_v2_vits.onnx",
        "assets/ai/depth_anything.onnx",
        "assets/models/ai/depth_anything_v2_vits.onnx"
    });
    status.ModelFileFound = !status.ModelPath.empty();

    if (status.OnnxDllFound && status.ModelFileFound) {
        status.Description = status.DirectMLEnabled
            ? "DirectML GPU (RX 580) + Depth-Anything-V2 Neural Depth"
            : "ONNX Runtime CPU + Depth-Anything-V2 Neural Depth";
    } else {
        status.Description = "Pure C++ Multi-View Plane-Sweep Stereo (Install AI Pack for Indoor/Flat Walls)";
    }
#endif
    return status;
}

bool DepthEstimator::Initialize(bool useAIDepthIfAvailable) {
    Shutdown();
    m_Status = ProbeHardwareAndModels();
    if (!useAIDepthIfAvailable || !m_Status.OnnxDllFound || !m_Status.ModelFileFound) {
        return false; // Gracefully use built-in Plane-Sweep Stereo
    }

#ifdef _WIN32
    fs::path dllDir = fs::path(m_Status.OnnxDllPath).parent_path();
    // Pre-load DirectML.dll from same directory or assets/ai if present so ORT finds it cleanly
    fs::path dmlPath = dllDir / "DirectML.dll";
    std::error_code ec;
    if (!fs::exists(dmlPath, ec) && fs::exists("assets/ai/DirectML.dll", ec)) {
        dmlPath = "assets/ai/DirectML.dll";
    }
    if (fs::exists(dmlPath, ec)) {
        m_Impl->DmlDll = LoadLibraryW(dmlPath.wstring().c_str());
    }

    m_Impl->OrtDll = LoadLibraryW(ToWideStr(m_Status.OnnxDllPath).c_str());
    if (!m_Impl->OrtDll) {
        m_Status.Description = "Failed loading onnxruntime.dll - Falling back to C++ Stereo";
        return false;
    }

    using GetApiBaseFn = const OrtApiBase*(ORT_API_CALL*)(void);
    auto getApiBase = reinterpret_cast<GetApiBaseFn>(GetProcAddress(m_Impl->OrtDll, "OrtGetApiBase"));
    if (!getApiBase || !getApiBase()) {
        Shutdown();
        return false;
    }

    // Request ORT API v17 (stable ABI across ORT 1.17 -> 1.31+)
    m_Impl->Api = getApiBase()->GetApi(17);
    if (!m_Impl->Api) {
        m_Impl->Api = getApiBase()->GetApi(14);
    }
    if (!m_Impl->Api) {
        Shutdown();
        return false;
    }

    const OrtApi* api = m_Impl->Api;
    auto checkStatus = [&](OrtStatus* st) -> bool {
        if (!st) return true;
        api->ReleaseStatus(st);
        return false;
    };

    if (!checkStatus(api->CreateEnv(ORT_LOGGING_LEVEL_WARNING, "HelaRealityForge", &m_Impl->Env))) {
        Shutdown();
        return false;
    }
    if (!checkStatus(api->CreateSessionOptions(&m_Impl->SessionOpts))) {
        Shutdown();
        return false;
    }
    api->SetSessionGraphOptimizationLevel(m_Impl->SessionOpts, ORT_ENABLE_ALL);

    // Attempt DirectML Execution Provider activation for AMD RX 580 GPU
    bool dmlAttached = false;
    const OrtDmlApiCompat* dmlApi = nullptr;
    if (checkStatus(api->GetExecutionProviderApi("DML", 17, reinterpret_cast<const void**>(&dmlApi))) && dmlApi) {
        if (dmlApi->SessionOptionsAppendExecutionProvider_DML) {
            if (checkStatus(dmlApi->SessionOptionsAppendExecutionProvider_DML(m_Impl->SessionOpts, 0))) {
                dmlAttached = true;
            }
        }
    }
    if (!dmlAttached) {
        using AppendDmlFn = OrtStatus*(ORT_API_CALL*)(OrtSessionOptions*, int);
        if (auto fn = reinterpret_cast<AppendDmlFn>(GetProcAddress(m_Impl->OrtDll, "OrtSessionOptionsAppendExecutionProvider_DML"))) {
            if (checkStatus(fn(m_Impl->SessionOpts, 0))) {
                dmlAttached = true;
            }
        }
    }

    if (dmlAttached) {
        // DirectML requires sequential execution & no mem pattern optimization
        api->DisableMemPattern(m_Impl->SessionOpts);
        api->SetSessionExecutionMode(m_Impl->SessionOpts, ORT_SEQUENTIAL);
    }
    m_Status.DirectMLEnabled = dmlAttached;

    std::wstring wModelPath = ToWideStr(m_Status.ModelPath);
    if (!checkStatus(api->CreateSession(m_Impl->Env, wModelPath.c_str(), m_Impl->SessionOpts, &m_Impl->Session))) {
        Shutdown();
        m_Status.Description = "ONNX model load failed - Falling back to C++ Stereo";
        return false;
    }

    checkStatus(api->GetAllocatorWithDefaultOptions(&m_Impl->Allocator));
    checkStatus(api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &m_Impl->CpuMemInfo));

    // Query exact input & output names + fixed resolution if any
    size_t numInputs = 0, numOutputs = 0;
    api->SessionGetInputCount(m_Impl->Session, &numInputs);
    api->SessionGetOutputCount(m_Impl->Session, &numOutputs);

    if (numInputs > 0 && m_Impl->Allocator) {
        char* inName = nullptr;
        if (checkStatus(api->SessionGetInputName(m_Impl->Session, 0, m_Impl->Allocator, &inName)) && inName) {
            m_Impl->InputName = inName;
            api->AllocatorFree(m_Impl->Allocator, inName);
        }
        OrtTypeInfo* typeInfo = nullptr;
        if (checkStatus(api->SessionGetInputTypeInfo(m_Impl->Session, 0, &typeInfo)) && typeInfo) {
            const OrtTensorTypeAndShapeInfo* tensorInfo = nullptr;
            if (checkStatus(api->CastTypeInfoToTensorInfo(typeInfo, &tensorInfo)) && tensorInfo) {
                size_t dimsCount = 0;
                api->GetDimensionsCount(tensorInfo, &dimsCount);
                if (dimsCount == 4) {
                    int64_t dims[4] = {};
                    api->GetDimensions(tensorInfo, dims, 4);
                    // Typical Depth-Anything input is [1, 3, H, W] (518x518 or dynamic -1)
                    if (dims[2] >= 140 && dims[2] <= 1024) m_Impl->ModelInputH = static_cast<int>(dims[2]);
                    if (dims[3] >= 140 && dims[3] <= 1024) m_Impl->ModelInputW = static_cast<int>(dims[3]);
                }
            }
            api->ReleaseTypeInfo(typeInfo);
        }
    }

    if (numOutputs > 0 && m_Impl->Allocator) {
        char* outName = nullptr;
        if (checkStatus(api->SessionGetOutputName(m_Impl->Session, 0, m_Impl->Allocator, &outName)) && outName) {
            m_Impl->OutputName = outName;
            api->AllocatorFree(m_Impl->Allocator, outName);
        }
    }

    m_Status.Description = dmlAttached
        ? "DirectML GPU (RX 580) + Depth-Anything-V2 Neural Depth"
        : "ONNX Runtime CPU + Depth-Anything-V2 Neural Depth";
    m_Impl->Ready = true;
    return true;
#else
    return false;
#endif
}

void DepthEstimator::Shutdown() {
    if (!m_Impl) return;
    if (m_Impl->Api) {
        if (m_Impl->CpuMemInfo) { m_Impl->Api->ReleaseMemoryInfo(m_Impl->CpuMemInfo); m_Impl->CpuMemInfo = nullptr; }
        if (m_Impl->Session) { m_Impl->Api->ReleaseSession(m_Impl->Session); m_Impl->Session = nullptr; }
        if (m_Impl->SessionOpts) { m_Impl->Api->ReleaseSessionOptions(m_Impl->SessionOpts); m_Impl->SessionOpts = nullptr; }
        if (m_Impl->Env) { m_Impl->Api->ReleaseEnv(m_Impl->Env); m_Impl->Env = nullptr; }
    }
#ifdef _WIN32
    if (m_Impl->OrtDll) { FreeLibrary(m_Impl->OrtDll); m_Impl->OrtDll = nullptr; }
    if (m_Impl->DmlDll) { FreeLibrary(m_Impl->DmlDll); m_Impl->DmlDll = nullptr; }
#endif
    m_Impl->Api = nullptr;
    m_Impl->Allocator = nullptr;
    m_Impl->Ready = false;
}

bool DepthEstimator::InferOnnxInverseDepth(const RealityImage& rgb, std::vector<float>& outInvDepth, int& outW, int& outH) {
    if (!m_Impl || !m_Impl->Ready || !m_Impl->Api || !rgb.IsValid()) return false;

    const OrtApi* api = m_Impl->Api;
    const int inW = m_Impl->ModelInputW;
    const int inH = m_Impl->ModelInputH;

    RealityImage resized = VideoDecoder::ResizeRGB(rgb, inW, inH);
    const size_t planeSize = static_cast<size_t>(inW) * inH;
    std::vector<float> inputTensorData(planeSize * 3);

    // ImageNet normalization expected by Depth-Anything-V2
    constexpr float mean[3] = {0.485f, 0.456f, 0.406f};
    constexpr float invStd[3] = {1.0f / 0.229f, 1.0f / 0.224f, 1.0f / 0.225f};
    constexpr float inv255 = 1.0f / 255.0f;

    for (size_t i = 0; i < planeSize; ++i) {
        inputTensorData[0 * planeSize + i] = (resized.RGB[i * 3 + 0] * inv255 - mean[0]) * invStd[0];
        inputTensorData[1 * planeSize + i] = (resized.RGB[i * 3 + 1] * inv255 - mean[1]) * invStd[1];
        inputTensorData[2 * planeSize + i] = (resized.RGB[i * 3 + 2] * inv255 - mean[2]) * invStd[2];
    }

    int64_t inputShape[4] = {1, 3, inH, inW};
    OrtValue* inputTensor = nullptr;
    OrtStatus* st = api->CreateTensorWithDataAsOrtValue(
        m_Impl->CpuMemInfo, inputTensorData.data(), inputTensorData.size() * sizeof(float),
        inputShape, 4, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &inputTensor);
    if (st || !inputTensor) {
        if (st) api->ReleaseStatus(st);
        return false;
    }

    const char* inputNames[] = {m_Impl->InputName.c_str()};
    const char* outputNames[] = {m_Impl->OutputName.c_str()};
    OrtValue* outputTensor = nullptr;

    st = api->Run(m_Impl->Session, nullptr, inputNames, &inputTensor, 1, outputNames, 1, &outputTensor);
    api->ReleaseValue(inputTensor);

    if (st || !outputTensor) {
        if (st) api->ReleaseStatus(st);
        if (outputTensor) api->ReleaseValue(outputTensor);
        return false;
    }

    OrtTensorTypeAndShapeInfo* outInfo = nullptr;
    bool ok = false;
    if (!api->GetTensorTypeAndShape(outputTensor, &outInfo) && outInfo) {
        size_t dimsCount = 0;
        api->GetDimensionsCount(outInfo, &dimsCount);
        std::vector<int64_t> dims(dimsCount);
        api->GetDimensions(outInfo, dims.data(), dimsCount);

        if (dimsCount >= 2) {
            outH = static_cast<int>(dims[dimsCount - 2]);
            outW = static_cast<int>(dims[dimsCount - 1]);
            float* rawOut = nullptr;
            if (!api->GetTensorMutableData(outputTensor, reinterpret_cast<void**>(&rawOut)) && rawOut && outW > 0 && outH > 0) {
                const size_t n = static_cast<size_t>(outW) * outH;
                outInvDepth.resize(n);
                std::memcpy(outInvDepth.data(), rawOut, n * sizeof(float));
                ok = true;
            }
        }
        api->ReleaseTensorTypeAndShapeInfo(outInfo);
    }

    api->ReleaseValue(outputTensor);
    return ok;
}

void DepthEstimator::JointBilateralUpsample(const std::vector<float>& lowDepth, int lw, int lh,
                                            const RealityImage& highRGB,
                                            std::vector<float>& outHighDepth) {
    const int hw = highRGB.Width;
    const int hh = highRGB.Height;
    outHighDepth.resize(static_cast<size_t>(hw) * hh, 1.0f);
    if (lw <= 1 || lh <= 1 || hw <= 1 || hh <= 1 || lowDepth.size() < static_cast<size_t>(lw) * lh) return;

    const float scaleX = static_cast<float>(lw) / static_cast<float>(hw);
    const float scaleY = static_cast<float>(lh) / static_cast<float>(hh);
    const float invTwoSigmaColorSq = 1.0f / (2.0f * 24.0f * 24.0f);

    // Downsample guide colors to lowDepth grid for color-similarity weighting
    RealityImage guideLow = VideoDecoder::ResizeRGB(highRGB, lw, lh);

    for (int y = 0; y < hh; ++y) {
        float lyf = (static_cast<float>(y) + 0.5f) * scaleY - 0.5f;
        int ly0 = std::clamp(static_cast<int>(std::floor(lyf)), 0, lh - 1);

        for (int x = 0; x < hw; ++x) {
            float lxf = (static_cast<float>(x) + 0.5f) * scaleX - 0.5f;
            int lx0 = std::clamp(static_cast<int>(std::floor(lxf)), 0, lw - 1);

            size_t hIdx = (static_cast<size_t>(y) * hw + x) * 3;
            float hr = highRGB.RGB[hIdx + 0];
            float hg = highRGB.RGB[hIdx + 1];
            float hb = highRGB.RGB[hIdx + 2];

            double sumVal = 0.0;
            double sumW = 0.0;

            for (int dy = -1; dy <= 1; ++dy) {
                int gy = std::clamp(ly0 + dy, 0, lh - 1);
                for (int dx = -1; dx <= 1; ++dx) {
                    int gx = std::clamp(lx0 + dx, 0, lw - 1);
                    size_t lIdx = static_cast<size_t>(gy) * lw + gx;
                    float dVal = lowDepth[lIdx];
                    if (!std::isfinite(dVal)) continue;

                    float lr = guideLow.RGB[lIdx * 3 + 0];
                    float lg = guideLow.RGB[lIdx * 3 + 1];
                    float lb = guideLow.RGB[lIdx * 3 + 2];
                    float cd = (hr - lr) * (hr - lr) + (hg - lg) * (hg - lg) + (hb - lb) * (hb - lb);
                    float sd = static_cast<float>(dx * dx + dy * dy);
                    double w = std::exp(-sd * 0.45f - cd * invTwoSigmaColorSq);
                    sumVal += w * dVal;
                    sumW += w;
                }
            }
            outHighDepth[static_cast<size_t>(y) * hw + x] =
                (sumW > 1e-9) ? static_cast<float>(sumVal / sumW) : lowDepth[static_cast<size_t>(ly0) * lw + lx0];
        }
    }
}

void DepthEstimator::ComputePlaneSweepStereoDepth(const std::vector<RealityKeyframe>& keyframes,
                                                  size_t targetIdx,
                                                  std::vector<float>& outDepth,
                                                  std::vector<float>& outConf) {
    const auto& kf = keyframes[targetIdx];
    const int w = kf.WorkRGB.Width;
    const int h = kf.WorkRGB.Height;
    const size_t n = static_cast<size_t>(w) * h;

    outDepth.assign(n, 3.0f);
    outConf.assign(n, 0.25f);
    if (keyframes.size() < 2 || w < 16 || h < 16) return;

    // Pick best baseline partner frame within [-3..+3]
    size_t bestPartner = (targetIdx + 1 < keyframes.size()) ? (targetIdx + 1) : (targetIdx - 1);
    float bestScore = -1.0f;
    for (int offset : {1, -1, 2, -2, 3, -3}) {
        int cand = static_cast<int>(targetIdx) + offset;
        if (cand < 0 || cand >= static_cast<int>(keyframes.size())) continue;
        float dist = (keyframes[cand].Pose.Position - kf.Pose.Position).Length();
        // Ideal stereo baseline for 1-10m scenes is ~0.08m to 0.55m
        float score = (dist > 0.02f) ? std::min(dist, 0.35f) / (1.0f + std::abs(offset) * 0.25f) : 0.0f;
        if (score > bestScore) {
            bestScore = score;
            bestPartner = static_cast<size_t>(cand);
        }
    }

    const auto& partner = keyframes[bestPartner];
    const CameraIntrinsics& K = kf.Intrinsics;
    const float baselineLen = (partner.Pose.Position - kf.Pose.Position).Length();

    // Precompute relative transform P_partner = R_rel * P_kf + t_rel
    Quat qRel = (partner.Pose.Rotation.Conjugate() * kf.Pose.Rotation).Normalized();
    Vec3 tRel = partner.Pose.Rotation.Conjugate().Rotate(kf.Pose.Position - partner.Pose.Position);

    constexpr int numPlanes = 36;
    const float invDMin = 1.0f / 14.0f;
    const float invDMax = 1.0f / 0.45f;

    std::vector<float> rawDepth(n, 3.0f);
    std::vector<float> rawConf(n, 0.0f);

    if (baselineLen < 0.015f) {
        // Nearly stationary camera: fall back to smooth optical flow gradient heuristic
        std::vector<Vec2> flow;
        std::vector<float> flowConf;
        if (VisualOdometry::ComputeOpticalFlowGrid(kf.WorkGray, partner.WorkGray, w, h, flow, flowConf)) {
            for (size_t i = 0; i < n; ++i) {
                float mag = std::sqrt(flow[i].x * flow[i].x + flow[i].y * flow[i].y);
                rawDepth[i] = std::clamp(18.0f / (mag + 2.5f), 0.6f, 12.0f);
                rawConf[i] = 0.35f;
            }
        }
    } else {
        // Plane-Sweep Stereo evaluating 3x3 SAD in inverse-depth space on 2x2 step grid then refining
        const float* gA = kf.WorkGray.data();
        const float* gB = partner.WorkGray.data();
        const int step = 2;

        auto sampleB = [&](float bx, float by) -> float {
            bx = std::clamp(bx, 0.0f, static_cast<float>(w - 1));
            by = std::clamp(by, 0.0f, static_cast<float>(h - 1));
            int x0 = static_cast<int>(bx), y0 = static_cast<int>(by);
            int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
            float fx = bx - x0, fy = by - y0;
            return (gB[y0 * w + x0] * (1 - fx) + gB[y0 * w + x1] * fx) * (1 - fy) +
                   (gB[y1 * w + x0] * (1 - fx) + gB[y1 * w + x1] * fx) * fy;
        };

        for (int y = 2; y < h - 2; y += step) {
            for (int x = 2; x < w - 2; x += step) {
                // Check local texture contrast so blank walls aren't over-confident
                float meanA = 0.0f;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        meanA += gA[(y + dy) * w + (x + dx)];
                meanA /= 9.0f;

                float texVar = 0.0f;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        float diff = gA[(y + dy) * w + (x + dx)] - meanA;
                        texVar += diff * diff;
                    }

                Vec3 rayA = {(static_cast<float>(x) - K.cx) / K.fx, (static_cast<float>(y) - K.cy) / K.fy, 1.0f};
                Vec3 rotRay = qRel.Rotate(rayA);

                float bestCost = 1e9f;
                float secondCost = 1e9f;
                int bestPlane = numPlanes / 2;
                float planeCosts[numPlanes];

                for (int p = 0; p < numPlanes; ++p) {
                    float invD = invDMin + (invDMax - invDMin) * (static_cast<float>(p) / static_cast<float>(numPlanes - 1));
                    float depth = 1.0f / invD;
                    Vec3 pB = rotRay * depth + tRel;
                    if (pB.z <= 0.1f) {
                        planeCosts[p] = 1e6f;
                        continue;
                    }
                    Vec2 uvB = K.Project(pB);
                    if (uvB.x < 2.0f || uvB.x >= w - 3.0f || uvB.y < 2.0f || uvB.y >= h - 3.0f) {
                        planeCosts[p] = 1e6f;
                        continue;
                    }

                    // Mean-subtracted 3x3 SAD compensates for auto-exposure changes between frames
                    float patchB[9], meanB = 0.0f;
                    int k = 0;
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            float val = sampleB(uvB.x + dx, uvB.y + dy);
                            patchB[k++] = val;
                            meanB += val;
                        }
                    }
                    meanB /= 9.0f;

                    float sad = 0.0f;
                    k = 0;
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            float aCentered = gA[(y + dy) * w + (x + dx)] - meanA;
                            float bCentered = patchB[k++] - meanB;
                            sad += std::abs(aCentered - bCentered);
                        }
                    }
                    planeCosts[p] = sad;
                    if (sad < bestCost) {
                        secondCost = bestCost;
                        bestCost = sad;
                        bestPlane = p;
                    } else if (sad < secondCost) {
                        secondCost = sad;
                    }
                }

                // Parabolic sub-plane interpolation for smooth continuous depth
                float subPlane = static_cast<float>(bestPlane);
                if (bestPlane > 0 && bestPlane < numPlanes - 1) {
                    float cL = planeCosts[bestPlane - 1];
                    float cM = planeCosts[bestPlane];
                    float cR = planeCosts[bestPlane + 1];
                    float denom = 2.0f * (cL - 2.0f * cM + cR);
                    if (std::abs(denom) > 1e-4f) {
                        subPlane += std::clamp((cL - cR) / denom, -0.5f, 0.5f);
                    }
                }

                float bestInvD = invDMin + (invDMax - invDMin) * (subPlane / static_cast<float>(numPlanes - 1));
                float depth = std::clamp(1.0f / std::max(bestInvD, 1e-4f), 0.35f, 16.0f);

                // Confidence combines uniqueness ratio and local texture variance
                float uniqueness = (secondCost > 1e-3f) ? std::clamp((secondCost - bestCost) / (secondCost + 5.0f), 0.0f, 1.0f) : 0.0f;
                float texFactor = std::clamp(texVar / 350.0f, 0.02f, 1.0f);
                float conf = std::clamp(uniqueness * texFactor * 1.4f, 0.02f, 1.0f);

                for (int sy = 0; sy < step && (y + sy) < h; ++sy) {
                    for (int sx = 0; sx < step && (x + sx) < w; ++sx) {
                        size_t idx = static_cast<size_t>(y + sy) * w + (x + sx);
                        rawDepth[idx] = depth;
                        rawConf[idx] = conf;
                    }
                }
            }
        }
    }

    // Confidence-weighted Joint Bilateral Smooth propagates textured edges across flat regions
    constexpr int radius = 3;
    constexpr float invColorSig = 1.0f / (2.0f * 20.0f * 20.0f);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            size_t cIdx = static_cast<size_t>(y) * w + x;
            float cr = kf.WorkRGB.RGB[cIdx * 3 + 0];
            float cg = kf.WorkRGB.RGB[cIdx * 3 + 1];
            float cb = kf.WorkRGB.RGB[cIdx * 3 + 2];

            double sumInvD = 0.0;
            double sumW = 0.0;
            float maxConf = 0.0f;

            for (int dy = -radius; dy <= radius; ++dy) {
                int ny = std::clamp(y + dy, 0, h - 1);
                for (int dx = -radius; dx <= radius; ++dx) {
                    int nx = std::clamp(x + dx, 0, w - 1);
                    size_t nIdx = static_cast<size_t>(ny) * w + nx;
                    float nr = kf.WorkRGB.RGB[nIdx * 3 + 0];
                    float ng = kf.WorkRGB.RGB[nIdx * 3 + 1];
                    float nb = kf.WorkRGB.RGB[nIdx * 3 + 2];
                    float cd = (cr - nr) * (cr - nr) + (cg - ng) * (cg - ng) + (cb - nb) * (cb - nb);
                    float sd = static_cast<float>(dx * dx + dy * dy);
                    double wVal = (0.05 + rawConf[nIdx]) * std::exp(-sd * 0.16f - cd * invColorSig);
                    sumInvD += wVal / std::max(0.25f, rawDepth[nIdx]);
                    sumW += wVal;
                    maxConf = std::max(maxConf, rawConf[nIdx]);
                }
            }
            float smoothedInvD = (sumW > 1e-8) ? static_cast<float>(sumInvD / sumW) : (1.0f / rawDepth[cIdx]);
            outDepth[cIdx] = std::clamp(1.0f / std::max(smoothedInvD, 1e-4f), 0.35f, 20.0f);
            outConf[cIdx] = std::clamp(maxConf * 0.7f + rawConf[cIdx] * 0.3f, 0.1f, 1.0f);
        }
    }
}

void DepthEstimator::CalibrateMetricDepthWithLandmarks(const std::vector<float>& rawInvDepth,
                                                       int w, int h,
                                                       const CameraPose& pose,
                                                       const std::vector<FrameLandmarkObservation>& obs,
                                                       const std::vector<SparseLandmark>& landmarks,
                                                       std::vector<float>& outMetricDepth,
                                                       float fallbackMedianDepth) {
    const size_t n = static_cast<size_t>(w) * h;
    outMetricDepth.resize(n);
    if (rawInvDepth.size() < n) {
        std::fill(outMetricDepth.begin(), outMetricDepth.end(), fallbackMedianDepth);
        return;
    }

    // Normalize raw neural output cleanly to [0..1] first for numeric conditioning
    float dMin = 1e9f, dMax = -1e9f;
    for (float v : rawInvDepth) {
        if (!std::isfinite(v)) continue;
        dMin = std::min(dMin, v);
        dMax = std::max(dMax, v);
    }
    float dSpan = std::max(1e-5f, dMax - dMin);

    std::vector<float> xSamples, ySamples; // x = normalized inv depth [0..1], y = 1 / Z_sfm
    xSamples.reserve(obs.size());
    ySamples.reserve(obs.size());

    for (const auto& o : obs) {
        if (o.LandmarkIndex < 0 || o.LandmarkIndex >= static_cast<int>(landmarks.size())) continue;
        const auto& lm = landmarks[o.LandmarkIndex];
        if (!lm.Valid) continue;
        Vec3 pCam = pose.WorldToCamPoint(lm.WorldPosition);
        if (pCam.z < 0.25f || pCam.z > 35.0f) continue;

        int px = std::clamp(static_cast<int>(std::round(o.Pixel.x)), 0, w - 1);
        int py = std::clamp(static_cast<int>(std::round(o.Pixel.y)), 0, h - 1);
        float raw = rawInvDepth[static_cast<size_t>(py) * w + px];
        if (!std::isfinite(raw)) continue;

        xSamples.push_back((raw - dMin) / dSpan);
        ySamples.push_back(1.0f / pCam.z);
    }

    // Huber Iteratively Reweighted Least Squares fit: (1 / Z) = s * normInvD + b
    double scale = 1.0 / std::max(0.5f, fallbackMedianDepth);
    double shift = 0.08;
    bool calibrated = false;

    if (xSamples.size() >= 6) {
        std::vector<double> weights(xSamples.size(), 1.0);
        for (int iter = 0; iter < 8; ++iter) {
            double sW = 0, sX = 0, sY = 0, sXX = 0, sXY = 0;
            for (size_t i = 0; i < xSamples.size(); ++i) {
                double wi = weights[i];
                double xi = xSamples[i];
                double yi = ySamples[i];
                sW += wi;
                sX += wi * xi;
                sY += wi * yi;
                sXX += wi * xi * xi;
                sXY += wi * xi * yi;
            }
            double denom = sW * sXX - sX * sX;
            if (std::abs(denom) > 1e-8) {
                scale = (sW * sXY - sX * sY) / denom;
                shift = (sY - scale * sX) / sW;
                calibrated = true;
            }
            // Update Huber weights
            for (size_t i = 0; i < xSamples.size(); ++i) {
                double r = std::abs((scale * xSamples[i] + shift) - ySamples[i]);
                weights[i] = (r <= 0.1) ? 1.0 : (0.1 / r);
            }
        }
    }

    if (!calibrated || scale <= 0.02 || !std::isfinite(scale) || !std::isfinite(shift)) {
        // Fallback anchored to [0.75m .. 9.0m]
        double invNear = 1.0 / std::max(0.6, fallbackMedianDepth * 0.4);
        double invFar = 1.0 / std::max(2.0, fallbackMedianDepth * 2.5);
        scale = invNear - invFar;
        shift = invFar;
    }

    for (size_t i = 0; i < n; ++i) {
        float raw = std::isfinite(rawInvDepth[i]) ? ((rawInvDepth[i] - dMin) / dSpan) : 0.5f;
        double invZ = std::clamp(scale * raw + shift, 1.0 / 35.0, 1.0 / 0.25);
        outMetricDepth[i] = static_cast<float>(1.0 / invZ);
    }
}

void DepthEstimator::FilterEdgesAndComputeNormals(RealityKeyframe& kf) {
    const int w = kf.WorkRGB.Width;
    const int h = kf.WorkRGB.Height;
    const size_t n = static_cast<size_t>(w) * h;
    kf.NormalMap.assign(n, {0.0f, 0.0f, -1.0f});
    if (kf.DepthMap.size() < n || w < 3 || h < 3) return;
    if (kf.ConfidenceMap.size() < n) kf.ConfidenceMap.assign(n, 0.85f);

    const CameraIntrinsics& K = kf.Intrinsics;

    // Step 1: Reject boundary silhouette flying pixels where relative depth jumps sharply
    for (int y = 1; y < h - 1; ++y) {
        for (int x = 1; x < w - 1; ++x) {
            size_t idx = static_cast<size_t>(y) * w + x;
            float zc = kf.DepthMap[idx];
            if (!std::isfinite(zc) || zc < 0.2f || zc > 35.0f) {
                kf.ConfidenceMap[idx] = 0.0f;
                continue;
            }
            float zL = kf.DepthMap[idx - 1];
            float zR = kf.DepthMap[idx + 1];
            float zU = kf.DepthMap[idx - w];
            float zD = kf.DepthMap[idx + w];

            float maxJump = std::max({
                std::abs(zR - zc) / zc,
                std::abs(zL - zc) / zc,
                std::abs(zD - zc) / zc,
                std::abs(zU - zc) / zc
            });
            if (maxJump > 0.11f) {
                kf.ConfidenceMap[idx] = 0.0f; // Flying pixel at foreground/background edge
            }
        }
    }

    // Borders have lower edge stability
    for (int x = 0; x < w; ++x) {
        kf.ConfidenceMap[x] = 0.0f;
        kf.ConfidenceMap[static_cast<size_t>(h - 1) * w + x] = 0.0f;
    }
    for (int y = 0; y < h; ++y) {
        kf.ConfidenceMap[static_cast<size_t>(y) * w] = 0.0f;
        kf.ConfidenceMap[static_cast<size_t>(y) * w + (w - 1)] = 0.0f;
    }

    // Step 2: Compute smooth camera-space surface normals via finite differences
    for (int y = 1; y < h - 1; ++y) {
        for (int x = 1; x < w - 1; ++x) {
            size_t idx = static_cast<size_t>(y) * w + x;
            if (kf.ConfidenceMap[idx] <= 0.01f) continue;

            Vec3 pL = K.Unproject(static_cast<float>(x - 1), static_cast<float>(y), kf.DepthMap[idx - 1]);
            Vec3 pR = K.Unproject(static_cast<float>(x + 1), static_cast<float>(y), kf.DepthMap[idx + 1]);
            Vec3 pU = K.Unproject(static_cast<float>(x), static_cast<float>(y - 1), kf.DepthMap[idx - w]);
            Vec3 pD = K.Unproject(static_cast<float>(x), static_cast<float>(y + 1), kf.DepthMap[idx + w]);

            Vec3 dX = pR - pL;
            Vec3 dY = pD - pU;
            // In OpenCV camera (+X right, +Y down, +Z forward), dY x dX points toward camera (-Z)
            Vec3 nVec = Vec3::Cross(dY, dX);
            float lenSq = nVec.LengthSquared();
            if (lenSq > 1e-10f) {
                nVec = nVec / std::sqrt(lenSq);
                if (nVec.z > 0.0f) nVec = -nVec; // Always face camera
                kf.NormalMap[idx] = nVec;
            }
        }
    }
}

bool DepthEstimator::EstimateKeyframesDepth(std::vector<RealityKeyframe>& keyframes,
                                            const VisualOdometryOutput& vo,
                                            const std::atomic<bool>* cancelFlag,
                                            const std::function<void(float, const RealityKeyframe&)>& onProgress) {
    if (keyframes.empty()) return false;

    const bool useAI = (m_Impl && m_Impl->Ready);
    float runningMedianDepth = 2.8f;

    for (size_t i = 0; i < keyframes.size(); ++i) {
        if (cancelFlag && cancelFlag->load()) return false;

        auto& kf = keyframes[i];
        const int w = kf.WorkRGB.Width;
        const int h = kf.WorkRGB.Height;

        bool gotAI = false;
        if (useAI) {
            std::vector<float> lowInvD;
            int lw = 0, lh = 0;
            if (InferOnnxInverseDepth(kf.HighResRGB.IsValid() ? kf.HighResRGB : kf.WorkRGB, lowInvD, lw, lh)) {
                std::vector<float> highInvD;
                JointBilateralUpsample(lowInvD, lw, lh, kf.WorkRGB, highInvD);

                const std::vector<FrameLandmarkObservation> emptyObs;
                const auto& frameObs = (i < vo.FrameObservations.size()) ? vo.FrameObservations[i] : emptyObs;
                CalibrateMetricDepthWithLandmarks(highInvD, w, h, kf.Pose, frameObs, vo.Landmarks,
                                                  kf.DepthMap, runningMedianDepth);
                kf.ConfidenceMap.assign(static_cast<size_t>(w) * h, 0.90f);
                gotAI = true;
            }
        }

        if (!gotAI) {
            ComputePlaneSweepStereoDepth(keyframes, i, kf.DepthMap, kf.ConfidenceMap);
        }

        // Update smooth median depth tracker for fallback consistency across frames
        if (!kf.DepthMap.empty()) {
            std::vector<float> sample;
            sample.reserve(256);
            for (size_t k = 0; k < kf.DepthMap.size(); k += std::max<size_t>(1, kf.DepthMap.size() / 256)) {
                if (std::isfinite(kf.DepthMap[k]) && kf.DepthMap[k] > 0.2f && kf.DepthMap[k] < 20.0f) {
                    sample.push_back(kf.DepthMap[k]);
                }
            }
            if (!sample.empty()) {
                std::nth_element(sample.begin(), sample.begin() + sample.size() / 2, sample.end());
                runningMedianDepth = 0.7f * runningMedianDepth + 0.3f * sample[sample.size() / 2];
            }
        }

        FilterEdgesAndComputeNormals(kf);
        kf.HasValidDepth = true;

        if (onProgress) {
            onProgress(static_cast<float>(i + 1) / static_cast<float>(keyframes.size()), kf);
        }
    }
    return true;
}

} // namespace Hela::RealityForge
