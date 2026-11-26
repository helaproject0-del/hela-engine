#include "VideoDecoder.h"
#include "../Vendor/stb_image.h"

#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propvarutil.h>
#endif

namespace Hela::RealityForge {

namespace fs = std::filesystem;

namespace {

template <typename T>
void SafeRelease(T*& ptr) noexcept {
    if (ptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

std::string ToLowerExt(const fs::path& p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

bool IsSupportedImageExt(const std::string& ext) {
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga";
}

// Compute proportional working dimensions preserving aspect ratio
void ComputeTargetDimensions(int srcW, int srcH, int maxW, int maxH, int& outW, int& outH) {
    if (srcW <= 0 || srcH <= 0) {
        outW = std::max(64, maxW);
        outH = std::max(64, maxH);
        return;
    }
    float aspect = static_cast<float>(srcW) / static_cast<float>(srcH);
    int w = maxW;
    int h = static_cast<int>(std::round(static_cast<float>(w) / aspect));
    if (h > maxH) {
        h = maxH;
        w = static_cast<int>(std::round(static_cast<float>(h) * aspect));
    }
    // Align to even numbers cleanly
    outW = std::max(64, (w + 1) & ~1);
    outH = std::max(64, (h + 1) & ~1);
}

RealityKeyframe BuildKeyframeFromRGB(int index, double timestampSec, const RealityImage& rawRGB,
                                     const RealityCaptureConfig& config) {
    RealityKeyframe kf;
    kf.Index = index;
    kf.TimestampSec = timestampSec;

    // 1. Preserve crisp HighResRGB (capped cleanly to HighResColorMaxWidth to fit VRAM/RAM budgets)
    if (rawRGB.Width > config.HighResColorMaxWidth) {
        int hrW = 0, hrH = 0;
        ComputeTargetDimensions(rawRGB.Width, rawRGB.Height, config.HighResColorMaxWidth,
                                config.HighResColorMaxWidth, hrW, hrH);
        kf.HighResRGB = VideoDecoder::ResizeRGB(rawRGB, hrW, hrH);
    } else {
        kf.HighResRGB = rawRGB;
    }

    // 2. Build tracking/depth working image preserving video aspect ratio
    int workW = 0, workH = 0;
    ComputeTargetDimensions(rawRGB.Width, rawRGB.Height, config.TrackingWidth, config.TrackingHeight, workW, workH);
    kf.WorkRGB = VideoDecoder::ResizeRGB(rawRGB, workW, workH);
    VideoDecoder::ComputeGrayscaleFloat(kf.WorkRGB, kf.WorkGray);
    kf.SharpnessScore = VideoDecoder::ComputeLaplacianSharpness(kf.WorkGray, kf.WorkRGB.Width, kf.WorkRGB.Height);
    kf.Intrinsics = CameraIntrinsics::FromFov(kf.WorkRGB.Width, kf.WorkRGB.Height, config.EstimatedHorizontalFovDeg);
    return kf;
}

#ifdef _WIN32

struct ScopedCOM {
    bool NeedsUninit = false;
    bool MFStarted = false;
    ScopedCOM() {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(hr)) {
            NeedsUninit = true;
        } else if (hr == RPC_E_CHANGED_MODE) {
            // Thread already initialized in STA mode; Media Foundation can still operate cleanly
            NeedsUninit = false;
        }
        if (SUCCEEDED(MFStartup(MF_VERSION))) {
            MFStarted = true;
        }
    }
    ~ScopedCOM() {
        if (MFStarted) MFShutdown();
        if (NeedsUninit) CoUninitialize();
    }
};

std::wstring ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
    if (len <= 0) return std::wstring(utf8.begin(), utf8.end());
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), out.data(), len);
    return out;
}

bool DecodeMediaFoundationSample(IMFSample* sample, int width, int height, LONG stride, RealityImage& outRGB) {
    if (!sample || width <= 0 || height <= 0) return false;

    IMFMediaBuffer* buffer = nullptr;
    if (FAILED(sample->ConvertToContiguousBuffer(&buffer)) || !buffer) {
        return false;
    }

    BYTE* data = nullptr;
    DWORD maxLen = 0, curLen = 0;
    bool ok = false;
    if (SUCCEEDED(buffer->Lock(&data, &maxLen, &curLen)) && data) {
        outRGB.Width = width;
        outRGB.Height = height;
        outRGB.RGB.resize(static_cast<size_t>(width) * height * 3);

        const bool bottomUp = (stride < 0);
        const int absStride = std::abs(static_cast<int>(stride));
        const int effectiveStride = (absStride >= width * 4) ? absStride : width * 4;
        const size_t minRequired = static_cast<size_t>(height) * effectiveStride;

        if (curLen >= minRequired) {
            for (int y = 0; y < height; ++y) {
                const int srcY = bottomUp ? (height - 1 - y) : y;
                const BYTE* srcRow = data + static_cast<size_t>(srcY) * effectiveStride;
                uint8_t* dstRow = outRGB.RGB.data() + static_cast<size_t>(y) * width * 3;
                for (int x = 0; x < width; ++x) {
                    // MFVideoFormat_RGB32 is BGRX in little-endian memory
                    dstRow[x * 3 + 0] = srcRow[x * 4 + 2]; // R
                    dstRow[x * 3 + 1] = srcRow[x * 4 + 1]; // G
                    dstRow[x * 3 + 2] = srcRow[x * 4 + 0]; // B
                }
            }
            ok = true;
        }
        buffer->Unlock();
    }
    SafeRelease(buffer);
    return ok;
}

bool ExtractFromVideoFile(const RealityCaptureConfig& config,
                          std::vector<RealityKeyframe>& outKeyframes,
                          std::string& outError,
                          const std::atomic<bool>* cancelFlag,
                          const std::function<void(float, int, const RealityKeyframe&)>& onFrame) {
    ScopedCOM comScope;
    if (!comScope.MFStarted) {
        outError = "Failed to initialize Windows Media Foundation runtime.";
        return false;
    }

    IMFAttributes* attrs = nullptr;
    if (FAILED(MFCreateAttributes(&attrs, 1))) {
        outError = "Failed to create Media Foundation source attributes.";
        return false;
    }
    attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);

    IMFSourceReader* reader = nullptr;
    std::wstring wpath = ToWide(config.InputPath);
    HRESULT hr = MFCreateSourceReaderFromURL(wpath.c_str(), attrs, &reader);
    SafeRelease(attrs);

    if (FAILED(hr) || !reader) {
        outError = "Could not open video file via Media Foundation: " + config.InputPath;
        return false;
    }

    // Request RGB32 output format
    IMFMediaType* targetType = nullptr;
    MFCreateMediaType(&targetType);
    targetType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    targetType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    hr = reader->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr, targetType);
    SafeRelease(targetType);

    if (FAILED(hr)) {
        SafeRelease(reader);
        outError = "Video codec cannot be converted to RGB32.";
        return false;
    }

    IMFMediaType* currentType = nullptr;
    if (FAILED(reader->GetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &currentType)) || !currentType) {
        SafeRelease(reader);
        outError = "Failed to query decoded video dimensions.";
        return false;
    }

    UINT32 frameW = 0, frameH = 0;
    MFGetAttributeSize(currentType, MF_MT_FRAME_SIZE, &frameW, &frameH);

    LONG stride = static_cast<LONG>(frameW) * 4;
    UINT32 rawStride = 0;
    if (SUCCEEDED(currentType->GetUINT32(MF_MT_DEFAULT_STRIDE, &rawStride))) {
        stride = static_cast<LONG>(rawStride);
    } else {
        LONG computedStride = 0;
        if (SUCCEEDED(MFGetStrideForBitmapInfoHeader(MFVideoFormat_RGB32.Data1, frameW, &computedStride))) {
            stride = computedStride;
        }
    }
    SafeRelease(currentType);

    if (frameW == 0 || frameH == 0) {
        SafeRelease(reader);
        outError = "Decoded video reports zero dimensions.";
        return false;
    }

    // Query video duration in 100-nanosecond units
    LONGLONG duration100ns = 0;
    PROPVARIANT var;
    PropVariantInit(&var);
    if (SUCCEEDED(reader->GetPresentationAttribute(static_cast<DWORD>(MF_SOURCE_READER_MEDIASOURCE),
                                                 MF_PD_DURATION, &var))) {
        if (var.vt == VT_UI8) duration100ns = static_cast<LONGLONG>(var.uhVal.QuadPart);
        else if (var.vt == VT_I8) duration100ns = var.hVal.QuadPart;
    }
    PropVariantClear(&var);

    const int targetCount = std::clamp(config.TargetKeyframeCount, 4, 160);
    outKeyframes.clear();
    outKeyframes.reserve(static_cast<size_t>(targetCount));

    // Step across video duration selecting sharpest frame in each slot via Laplacian burst check
    const double totalSeconds = (duration100ns > 0) ? (static_cast<double>(duration100ns) / 10000000.0) : 0.0;

    if (totalSeconds > 0.25) {
        const double stepSec = totalSeconds / static_cast<double>(targetCount);
        for (int k = 0; k < targetCount; ++k) {
            if (cancelFlag && cancelFlag->load()) {
                SafeRelease(reader);
                outError = "Cancelled by user.";
                return false;
            }

            double targetSec = (static_cast<double>(k) + 0.25) * stepSec;
            LONGLONG seekPos = static_cast<LONGLONG>(targetSec * 10000000.0);

            PROPVARIANT seekVar;
            PropVariantInit(&seekVar);
            seekVar.vt = VT_I8;
            seekVar.hVal.QuadPart = seekPos;
            reader->SetCurrentPosition(GUID_NULL, seekVar);
            PropVariantClear(&seekVar);

            // Inspect up to 3 consecutive decoded frames near seek target and keep the sharpest one!
            RealityKeyframe bestKf;
            bool haveCandidate = false;

            for (int burst = 0; burst < 3; ++burst) {
                DWORD streamFlags = 0;
                LONGLONG sampleTime = 0;
                IMFSample* sample = nullptr;
                hr = reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM),
                                        0, nullptr, &streamFlags, &sampleTime, &sample);
                if (FAILED(hr) || (streamFlags & MF_SOURCE_READERF_ENDOFSTREAM)) {
                    SafeRelease(sample);
                    break;
                }
                if (sample) {
                    RealityImage rawRGB;
                    if (DecodeMediaFoundationSample(sample, static_cast<int>(frameW), static_cast<int>(frameH), stride, rawRGB)) {
                        double ts = static_cast<double>(sampleTime) / 10000000.0;
                        RealityKeyframe cand = BuildKeyframeFromRGB(k, ts, rawRGB, config);
                        if (!haveCandidate || cand.SharpnessScore > bestKf.SharpnessScore) {
                            bestKf = std::move(cand);
                            haveCandidate = true;
                        }
                    }
                    SafeRelease(sample);
                }
            }

            if (haveCandidate) {
                bestKf.Index = static_cast<int>(outKeyframes.size());
                outKeyframes.push_back(std::move(bestKf));
                if (onFrame) {
                    onFrame(static_cast<float>(k + 1) / static_cast<float>(targetCount),
                            static_cast<int>(outKeyframes.size()), outKeyframes.back());
                }
            }
        }
    } else {
        // Fallback sequential scan if container doesn't report duration
        int decodedIndex = 0;
        while (static_cast<int>(outKeyframes.size()) < targetCount) {
            if (cancelFlag && cancelFlag->load()) {
                SafeRelease(reader);
                outError = "Cancelled by user.";
                return false;
            }
            DWORD streamFlags = 0;
            LONGLONG sampleTime = 0;
            IMFSample* sample = nullptr;
            hr = reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM),
                                    0, nullptr, &streamFlags, &sampleTime, &sample);
            if (FAILED(hr) || (streamFlags & MF_SOURCE_READERF_ENDOFSTREAM)) {
                SafeRelease(sample);
                break;
            }
            if (sample) {
                if (decodedIndex % 4 == 0) {
                    RealityImage rawRGB;
                    if (DecodeMediaFoundationSample(sample, static_cast<int>(frameW), static_cast<int>(frameH), stride, rawRGB)) {
                        double ts = static_cast<double>(sampleTime) / 10000000.0;
                        RealityKeyframe kf = BuildKeyframeFromRGB(static_cast<int>(outKeyframes.size()), ts, rawRGB, config);
                        outKeyframes.push_back(std::move(kf));
                        if (onFrame) {
                            onFrame(static_cast<float>(outKeyframes.size()) / static_cast<float>(targetCount),
                                    static_cast<int>(outKeyframes.size()), outKeyframes.back());
                        }
                    }
                }
                ++decodedIndex;
                SafeRelease(sample);
            }
        }
    }

    SafeRelease(reader);
    if (outKeyframes.size() < 2) {
        outError = "Video yielded fewer than 2 readable frames.";
        return false;
    }
    return true;
}

#endif // _WIN32

bool ExtractFromImageDirectory(const RealityCaptureConfig& config,
                               std::vector<RealityKeyframe>& outKeyframes,
                               std::string& outError,
                               const std::atomic<bool>* cancelFlag,
                               const std::function<void(float, int, const RealityKeyframe&)>& onFrame) {
    std::vector<fs::path> imagePaths;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(config.InputPath, ec)) {
        if (!entry.is_regular_file()) continue;
        if (IsSupportedImageExt(ToLowerExt(entry.path()))) {
            imagePaths.push_back(entry.path());
        }
    }
    if (ec) {
        outError = "Failed to scan image folder: " + ec.message();
        return false;
    }
    std::sort(imagePaths.begin(), imagePaths.end(), [](const fs::path& a, const fs::path& b) {
        return a.filename().string() < b.filename().string();
    });

    if (imagePaths.size() < 2) {
        outError = "Image sequence directory must contain at least 2 images (.png/.jpg/.bmp).";
        return false;
    }

    const int maxFrames = std::clamp(config.TargetKeyframeCount, 2, 160);
    const size_t total = imagePaths.size();
    const size_t stride = std::max<size_t>(1, total / static_cast<size_t>(maxFrames));

    outKeyframes.clear();
    for (size_t i = 0; i < total && static_cast<int>(outKeyframes.size()) < maxFrames; i += stride) {
        if (cancelFlag && cancelFlag->load()) {
            outError = "Cancelled by user.";
            return false;
        }
        int w = 0, h = 0, ch = 0;
        stbi_set_flip_vertically_on_load(0);
        uint8_t* pixels = stbi_load(imagePaths[i].string().c_str(), &w, &h, &ch, 3);
        if (!pixels || w <= 0 || h <= 0) {
            if (pixels) stbi_image_free(pixels);
            continue;
        }

        RealityImage rawRGB;
        rawRGB.Width = w;
        rawRGB.Height = h;
        rawRGB.RGB.assign(pixels, pixels + static_cast<size_t>(w) * h * 3);
        stbi_image_free(pixels);

        RealityKeyframe kf = BuildKeyframeFromRGB(static_cast<int>(outKeyframes.size()),
                                                  static_cast<double>(outKeyframes.size()) * 0.25, rawRGB, config);
        outKeyframes.push_back(std::move(kf));
        if (onFrame) {
            onFrame(static_cast<float>(i + 1) / static_cast<float>(total),
                    static_cast<int>(outKeyframes.size()), outKeyframes.back());
        }
    }

    if (outKeyframes.size() < 2) {
        outError = "Could not load at least 2 valid images from directory.";
        return false;
    }
    return true;
}

} // namespace

bool VideoDecoder::ExtractKeyframes(const RealityCaptureConfig& config,
                                    std::vector<RealityKeyframe>& outKeyframes,
                                    std::string& outError,
                                    const std::atomic<bool>* cancelFlag,
                                    const std::function<void(float, int, const RealityKeyframe&)>& onFrame) {
    if (config.InputPath.empty()) {
        outError = "Input path is empty.";
        return false;
    }

    std::error_code ec;
    if (!fs::exists(config.InputPath, ec)) {
        outError = "Input path does not exist: " + config.InputPath;
        return false;
    }

    if (fs::is_directory(config.InputPath, ec)) {
        return ExtractFromImageDirectory(config, outKeyframes, outError, cancelFlag, onFrame);
    }

#ifdef _WIN32
    return ExtractFromVideoFile(config, outKeyframes, outError, cancelFlag, onFrame);
#else
    outError = "Native video file decoding is only supported on Windows; pass an image sequence folder instead.";
    return false;
#endif
}

RealityImage VideoDecoder::ResizeRGB(const RealityImage& src, int targetW, int targetH) {
    RealityImage dst;
    if (!src.IsValid() || targetW <= 0 || targetH <= 0) return dst;
    if (src.Width == targetW && src.Height == targetH) return src;

    dst.Width = targetW;
    dst.Height = targetH;
    dst.RGB.resize(static_cast<size_t>(targetW) * targetH * 3);

    const float scaleX = static_cast<float>(src.Width) / static_cast<float>(targetW);
    const float scaleY = static_cast<float>(src.Height) / static_cast<float>(targetH);

    // Area-averaged box sampling when downscaling (>1.5x) avoids moire aliasing on leaves/bricks
    const bool useBox = (scaleX > 1.5f || scaleY > 1.5f);

    for (int y = 0; y < targetH; ++y) {
        uint8_t* dstRow = dst.RGB.data() + static_cast<size_t>(y) * targetW * 3;
        if (useBox) {
            int sy0 = std::clamp(static_cast<int>(std::floor(y * scaleY)), 0, src.Height - 1);
            int sy1 = std::clamp(static_cast<int>(std::ceil((y + 1) * scaleY)), sy0 + 1, src.Height);
            for (int x = 0; x < targetW; ++x) {
                int sx0 = std::clamp(static_cast<int>(std::floor(x * scaleX)), 0, src.Width - 1);
                int sx1 = std::clamp(static_cast<int>(std::ceil((x + 1) * scaleX)), sx0 + 1, src.Width);
                uint32_t sumR = 0, sumG = 0, sumB = 0, count = 0;
                for (int sy = sy0; sy < sy1; ++sy) {
                    const uint8_t* srcRow = src.RGB.data() + static_cast<size_t>(sy) * src.Width * 3;
                    for (int sx = sx0; sx < sx1; ++sx) {
                        sumR += srcRow[sx * 3 + 0];
                        sumG += srcRow[sx * 3 + 1];
                        sumB += srcRow[sx * 3 + 2];
                        ++count;
                    }
                }
                count = std::max(1u, count);
                dstRow[x * 3 + 0] = static_cast<uint8_t>(sumR / count);
                dstRow[x * 3 + 1] = static_cast<uint8_t>(sumG / count);
                dstRow[x * 3 + 2] = static_cast<uint8_t>(sumB / count);
            }
        } else {
            float srcYf = (static_cast<float>(y) + 0.5f) * scaleY - 0.5f;
            float srcYfClamped = std::clamp(srcYf, 0.0f, static_cast<float>(src.Height - 1));
            int y0 = static_cast<int>(std::floor(srcYfClamped));
            int y1 = std::min(y0 + 1, src.Height - 1);
            float fy = srcYfClamped - static_cast<float>(y0);

            for (int x = 0; x < targetW; ++x) {
                float srcXf = (static_cast<float>(x) + 0.5f) * scaleX - 0.5f;
                float srcXfClamped = std::clamp(srcXf, 0.0f, static_cast<float>(src.Width - 1));
                int x0 = static_cast<int>(std::floor(srcXfClamped));
                int x1 = std::min(x0 + 1, src.Width - 1);
                float fx = srcXfClamped - static_cast<float>(x0);

                for (int c = 0; c < 3; ++c) {
                    float c00 = src.RGB[(static_cast<size_t>(y0) * src.Width + x0) * 3 + c];
                    float c10 = src.RGB[(static_cast<size_t>(y0) * src.Width + x1) * 3 + c];
                    float c01 = src.RGB[(static_cast<size_t>(y1) * src.Width + x0) * 3 + c];
                    float c11 = src.RGB[(static_cast<size_t>(y1) * src.Width + x1) * 3 + c];
                    float val = (c00 * (1.0f - fx) + c10 * fx) * (1.0f - fy) +
                                (c01 * (1.0f - fx) + c11 * fx) * fy;
                    dstRow[x * 3 + c] = static_cast<uint8_t>(std::clamp(std::round(val), 0.0f, 255.0f));
                }
            }
        }
    }
    return dst;
}

void VideoDecoder::ComputeGrayscaleFloat(const RealityImage& rgb, std::vector<float>& outGray) {
    if (!rgb.IsValid()) {
        outGray.clear();
        return;
    }
    const size_t n = static_cast<size_t>(rgb.Width) * rgb.Height;
    outGray.resize(n);
    for (size_t i = 0; i < n; ++i) {
        float r = rgb.RGB[i * 3 + 0];
        float g = rgb.RGB[i * 3 + 1];
        float b = rgb.RGB[i * 3 + 2];
        outGray[i] = 0.299f * r + 0.587f * g + 0.114f * b;
    }
}

float VideoDecoder::ComputeLaplacianSharpness(const std::vector<float>& gray, int w, int h) {
    if (w < 4 || h < 4 || gray.size() < static_cast<size_t>(w) * h) return 0.0f;
    double sumSq = 0.0;
    size_t count = 0;
    for (int y = 1; y < h - 1; y += 2) {
        const float* prev = gray.data() + static_cast<size_t>(y - 1) * w;
        const float* curr = gray.data() + static_cast<size_t>(y) * w;
        const float* next = gray.data() + static_cast<size_t>(y + 1) * w;
        for (int x = 1; x < w - 1; x += 2) {
            float lap = prev[x] + next[x] + curr[x - 1] + curr[x + 1] - 4.0f * curr[x];
            sumSq += static_cast<double>(lap) * static_cast<double>(lap);
            ++count;
        }
    }
    return count > 0 ? static_cast<float>(sumSq / static_cast<double>(count)) : 0.0f;
}

std::vector<uint8_t> VideoDecoder::ColorizeDepthMap(const std::vector<float>& depth, int w, int h) {
    const size_t n = static_cast<size_t>(w) * h;
    std::vector<uint8_t> out(n * 3, 0);
    if (n == 0 || depth.size() < n) return out;

    float minInv = 1e9f, maxInv = -1e9f;
    for (size_t i = 0; i < n; ++i) {
        float d = depth[i];
        if (!std::isfinite(d) || d <= 0.01f) continue;
        float invD = 1.0f / d;
        minInv = std::min(minInv, invD);
        maxInv = std::max(maxInv, invD);
    }
    float span = std::max(1e-4f, maxInv - minInv);

    for (size_t i = 0; i < n; ++i) {
        float d = depth[i];
        if (!std::isfinite(d) || d <= 0.01f) continue;
        float t = std::clamp(((1.0f / d) - minInv) / span, 0.0f, 1.0f);
        // Turbo-like perceptual heatmap: near (t=1) warm yellow/orange, far (t=0) deep blue/indigo
        float r = std::clamp(1.5f * t - 0.25f, 0.0f, 1.0f);
        float g = std::clamp(std::sin(t * 3.14159f) * 1.1f, 0.0f, 1.0f);
        float b = std::clamp(1.0f - 1.4f * t, 0.05f, 1.0f);
        out[i * 3 + 0] = static_cast<uint8_t>(r * 255.0f);
        out[i * 3 + 1] = static_cast<uint8_t>(g * 255.0f);
        out[i * 3 + 2] = static_cast<uint8_t>(b * 255.0f);
    }
    return out;
}

} // namespace Hela::RealityForge
