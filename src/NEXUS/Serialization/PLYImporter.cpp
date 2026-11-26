#include "PLYImporter.h"
#include "../Representations/Gaussian/GaussianMath.h"
#include <fstream>
#include <sstream>
#include <chrono>
#include <cstring>
#include <cmath>
#include <array>

namespace Hela::NEXUS {

static constexpr float SH_C0 = 0.28209479177387814f;

NexusResult PLYImporter::ImportFromFile(const std::string& filepath,
                                       GaussianModel& outModel,
                                       const PLYImportOptions& options,
                                       PLYImportStats* outStats) {
    auto startTime = std::chrono::high_resolution_clock::now();

    std::ifstream file(filepath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        if (outStats) outStats->ErrorMessage = "Failed to open file: " + filepath;
        return NexusResult::FileNotFound;
    }

    std::streamsize fileSize = file.tellg();
    if (fileSize <= 0) {
        if (outStats) outStats->ErrorMessage = "File is empty: " + filepath;
        return NexusResult::MalformedPayload;
    }

    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> buffer(static_cast<size_t>(fileSize));
    if (!file.read(reinterpret_cast<char*>(buffer.data()), fileSize)) {
        if (outStats) outStats->ErrorMessage = "Failed to read file buffer into memory.";
        return NexusResult::MalformedPayload;
    }

    NexusResult result = ImportFromMemory(buffer.data(), buffer.size(), outModel, options, outStats);
    outModel.SourcePath = filepath;

    if (outStats) {
        auto endTime = std::chrono::high_resolution_clock::now();
        outStats->ParseTimeMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();
    }

    return result;
}

NexusResult PLYImporter::ImportFromMemory(const uint8_t* data,
                                         size_t sizeBytes,
                                         GaussianModel& outModel,
                                         const PLYImportOptions& options,
                                         PLYImportStats* outStats) {
    if (!data || sizeBytes < 12) {
        if (outStats) outStats->ErrorMessage = "Data buffer is null or too small for PLY header.";
        return NexusResult::MalformedPayload;
    }

    // 1. Verify "ply" magic signature
    if (std::memcmp(data, "ply", 3) != 0) {
        if (outStats) outStats->ErrorMessage = "Missing 'ply' signature in file header.";
        return NexusResult::InvalidHeader;
    }

    // 2. Parse ASCII Header
    const char* strData = reinterpret_cast<const char*>(data);
    const char* endData = strData + sizeBytes;
    const char* curr = strData;

    bool isBinaryLittleEndian = false;
    bool isFormatSpecified = false;
    size_t vertexCount = 0;
    bool inVertexElement = false;

    struct PropertyLayout {
        std::string name;
        std::string type;
        size_t size = 4;
        size_t offset = 0;
    };

    std::vector<PropertyLayout> properties;
    size_t currentStride = 0;

    int posX = -1, posY = -1, posZ = -1;
    int scaleX = -1, scaleY = -1, scaleZ = -1;
    int rotW = -1, rotX = -1, rotY = -1, rotZ = -1;
    int opacity = -1;
    int shDc0 = -1, shDc1 = -1, shDc2 = -1;
    int red = -1, green = -1, blue = -1;
    std::array<int, 45> fRestOffsets;
    fRestOffsets.fill(-1);

    const char* headerEnd = nullptr;

    while (curr < endData) {
        // Find line end
        const char* lineEnd = curr;
        while (lineEnd < endData && *lineEnd != '\n') {
            ++lineEnd;
        }

        std::string line(curr, (lineEnd > curr && *(lineEnd - 1) == '\r') ? (lineEnd - 1) : lineEnd);
        curr = (lineEnd < endData) ? (lineEnd + 1) : endData;

        if (line.rfind("format", 0) == 0) {
            isFormatSpecified = true;
            if (line.find("binary_little_endian 1.0") != std::string::npos) {
                isBinaryLittleEndian = true;
            } else if (line.find("ascii") != std::string::npos) {
                if (outStats) outStats->ErrorMessage = "ASCII PLY format is not supported (binary little-endian required).";
                return NexusResult::UnsupportedFormat;
            } else if (line.find("binary_big_endian") != std::string::npos) {
                if (outStats) outStats->ErrorMessage = "Big-endian binary PLY is not supported.";
                return NexusResult::UnsupportedFormat;
            } else {
                if (outStats) outStats->ErrorMessage = "Unrecognized PLY format: " + line;
                return NexusResult::UnsupportedFormat;
            }
        } else if (line.rfind("element", 0) == 0) {
            std::istringstream ss(line);
            std::string tag, elemName;
            size_t count = 0;
            ss >> tag >> elemName >> count;
            if (elemName == "vertex") {
                inVertexElement = true;
                vertexCount = count;
            } else {
                inVertexElement = false;
            }
        } else if (line.rfind("property", 0) == 0 && inVertexElement) {
            std::istringstream ss(line);
            std::string tag, propType, propName;
            ss >> tag >> propType >> propName;

            size_t propSize = 4;
            if (propType == "float" || propType == "int" || propType == "uint" || propType == "int32" || propType == "uint32") {
                propSize = 4;
            } else if (propType == "double") {
                propSize = 8;
            } else if (propType == "uchar" || propType == "uint8" || propType == "char" || propType == "int8") {
                propSize = 1;
            } else if (propType == "short" || propType == "ushort" || propType == "int16" || propType == "uint16") {
                propSize = 2;
            } else {
                if (outStats) outStats->ErrorMessage = "Unsupported property type: " + propType;
                return NexusResult::UnsupportedFormat;
            }

            PropertyLayout p{ propName, propType, propSize, currentStride };

            if (propName == "x") posX = static_cast<int>(currentStride);
            else if (propName == "y") posY = static_cast<int>(currentStride);
            else if (propName == "z") posZ = static_cast<int>(currentStride);
            else if (propName == "scale_0") scaleX = static_cast<int>(currentStride);
            else if (propName == "scale_1") scaleY = static_cast<int>(currentStride);
            else if (propName == "scale_2") scaleZ = static_cast<int>(currentStride);
            else if (propName == "rot_0") rotW = static_cast<int>(currentStride);
            else if (propName == "rot_1") rotX = static_cast<int>(currentStride);
            else if (propName == "rot_2") rotY = static_cast<int>(currentStride);
            else if (propName == "rot_3") rotZ = static_cast<int>(currentStride);
            else if (propName == "opacity") opacity = static_cast<int>(currentStride);
            else if (propName == "f_dc_0") shDc0 = static_cast<int>(currentStride);
            else if (propName == "f_dc_1") shDc1 = static_cast<int>(currentStride);
            else if (propName == "f_dc_2") shDc2 = static_cast<int>(currentStride);
            else if (propName == "red") red = static_cast<int>(currentStride);
            else if (propName == "green") green = static_cast<int>(currentStride);
            else if (propName == "blue") blue = static_cast<int>(currentStride);
            else if (propName.rfind("f_rest_", 0) == 0) {
                try {
                    size_t propIdx = std::stoul(propName.substr(7));
                    if (propIdx < 45) {
                        fRestOffsets[propIdx] = static_cast<int>(currentStride);
                    }
                } catch (...) {
                    // Safe fallback for malformed property name
                }
            }

            properties.push_back(p);
            currentStride += propSize;
        } else if (line == "end_header") {
            headerEnd = curr;
            break;
        }
    }

    if (!isFormatSpecified || !isBinaryLittleEndian || !headerEnd) {
        if (outStats) outStats->ErrorMessage = "Incomplete or malformed PLY header (missing 'end_header' or binary specification).";
        return NexusResult::InvalidHeader;
    }

    if (posX < 0 || posY < 0 || posZ < 0) {
        if (outStats) outStats->ErrorMessage = "PLY element vertex does not declare mandatory 'x', 'y', 'z' properties.";
        return NexusResult::InvalidHeader;
    }

    if (vertexCount == 0) {
        outModel.Clear();
        if (outStats) { outStats->VertexCount = 0; outStats->StrideBytes = currentStride; }
        return NexusResult::Success;
    }

    if (vertexCount > options.MaxVertexCount) {
        if (outStats) {
            outStats->ErrorMessage = "Vertex count (" + std::to_string(vertexCount) + ") exceeds safety maximum (" +
                                     std::to_string(options.MaxVertexCount) + ").";
        }
        return NexusResult::BufferOverflow;
    }

    // 3. Verify buffer length against payload requirement
    size_t headerBytes = headerEnd - strData;
    size_t payloadBytes = sizeBytes - headerBytes;
    size_t expectedBytes = vertexCount * currentStride;

    if (payloadBytes < expectedBytes) {
        if (outStats) {
            outStats->ErrorMessage = "Truncated PLY binary payload: expected " + std::to_string(expectedBytes) +
                                     " bytes, got " + std::to_string(payloadBytes) + " bytes.";
        }
        return NexusResult::MalformedPayload;
    }

    // 4. Decode Primitives
    outModel.Clear();
    outModel.Coordinates = options.Coordinates;
    outModel.Points.resize(vertexCount);
    outModel.Covariances.resize(vertexCount);
    outModel.Bounds.Reset();

    // Determine highest complete SH degree available from consecutive f_rest properties
    size_t availableRestProps = 0;
    while (availableRestProps < 45 && fRestOffsets[availableRestProps] >= 0) {
        availableRestProps++;
    }

    uint8_t detectedDegree = 0;
    if (availableRestProps >= 45) {
        detectedDegree = 3;
    } else if (availableRestProps >= 24) {
        detectedDegree = 2;
    } else if (availableRestProps >= 9) {
        detectedDegree = 1;
    }

    size_t numBases = 0;
    size_t coeffsPerGaussian = 0;

    if (options.LoadHigherOrderSH && detectedDegree > 0) {
        outModel.SHDegree = detectedDegree;
        numBases = GaussianModel::GetBasesForDegree(detectedDegree);
        coeffsPerGaussian = numBases * 3;
        outModel.SHCoefficients.resize(vertexCount * coeffsPerGaussian);
    } else {
        outModel.SHDegree = 0;
    }

    const uint8_t* payloadPtr = reinterpret_cast<const uint8_t*>(headerEnd);
    float minY = 1e9f;
    const float scaleMultiplier = (options.SceneScale > 0.0f && std::isfinite(options.SceneScale)) ? options.SceneScale : 1.0f;

    for (size_t i = 0; i < vertexCount; ++i) {
        const uint8_t* record = payloadPtr + (i * currentStride);
        GaussianPoint& pt = outModel.Points[i];

        // 1. Position (x, y, z) transformed by coordinate convention and uniform scene scale
        Vec3 rawPos;
        std::memcpy(&rawPos.x, record + posX, 4);
        std::memcpy(&rawPos.y, record + posY, 4);
        std::memcpy(&rawPos.z, record + posZ, 4);
        pt.Position = GaussianMath::TransformPosition(rawPos, options.Coordinates, scaleMultiplier);

        outModel.Bounds.Encapsulate(pt.Position);
        minY = std::min(minY, pt.Position.y);

        // 2. Scale (exp decoded from log-space, scaled by scene scale)
        if (scaleX >= 0 && scaleY >= 0 && scaleZ >= 0) {
            float sx, sy, sz;
            std::memcpy(&sx, record + scaleX, 4);
            std::memcpy(&sy, record + scaleY, 4);
            std::memcpy(&sz, record + scaleZ, 4);
            pt.Scale = { std::exp(sx) * scaleMultiplier, std::exp(sy) * scaleMultiplier, std::exp(sz) * scaleMultiplier };
        } else {
            pt.Scale = { 0.05f * scaleMultiplier, 0.05f * scaleMultiplier, 0.05f * scaleMultiplier };
        }

        // 3. Rotation (quaternion) transformed by coordinate basis
        if (rotW >= 0 && rotX >= 0 && rotY >= 0 && rotZ >= 0) {
            float qw, qx, qy, qz;
            std::memcpy(&qw, record + rotW, 4);
            std::memcpy(&qx, record + rotX, 4);
            std::memcpy(&qy, record + rotY, 4);
            std::memcpy(&qz, record + rotZ, 4);
            Quat rawRot = GaussianMath::NormalizeQuaternion(Quat(qw, qx, qy, qz));
            pt.Rotation = GaussianMath::TransformQuaternionBasis(rawRot, options.Coordinates);
        } else {
            pt.Rotation = GaussianMath::TransformQuaternionBasis(Quat::Identity(), options.Coordinates);
        }

        // 4. Opacity (sigmoid decoded from logit)
        if (opacity >= 0) {
            float rawOp;
            std::memcpy(&rawOp, record + opacity, 4);
            pt.Opacity = 1.0f / (1.0f + std::exp(-rawOp));
        } else {
            pt.Opacity = 1.0f;
        }

        // 5. Base Color (SH Degree 0 or raw RGB)
        if (shDc0 >= 0 && shDc1 >= 0 && shDc2 >= 0) {
            float dc0, dc1, dc2;
            std::memcpy(&dc0, record + shDc0, 4);
            std::memcpy(&dc1, record + shDc1, 4);
            std::memcpy(&dc2, record + shDc2, 4);
            pt.Color.x = std::isfinite(dc0) ? (0.5f + SH_C0 * dc0) : 0.5f;
            pt.Color.y = std::isfinite(dc1) ? (0.5f + SH_C0 * dc1) : 0.5f;
            pt.Color.z = std::isfinite(dc2) ? (0.5f + SH_C0 * dc2) : 0.5f;
        } else if (red >= 0 && green >= 0 && blue >= 0) {
            uint8_t r = record[red];
            uint8_t g = record[green];
            uint8_t b = record[blue];
            pt.Color = { r / 255.0f, g / 255.0f, b / 255.0f };
        } else {
            pt.Color = { 1.0f, 1.0f, 1.0f };
        }

        // 6. Spherical Harmonics Contiguous Storage (Basis-Major Interleaved RGB)
        if (outModel.SHDegree > 0) {
            pt.SHDegree = outModel.SHDegree;
            pt.SHOffset = static_cast<uint32_t>(i * coeffsPerGaussian);
            float* gSh = outModel.SHCoefficients.data() + pt.SHOffset;

            for (size_t b = 0; b < numBases; ++b) {
                int rOff = fRestOffsets[b];
                int gOff = fRestOffsets[numBases + b];
                int bOff = fRestOffsets[2 * numBases + b];

                float r = 0.0f, g = 0.0f, b_val = 0.0f;
                if (rOff >= 0) std::memcpy(&r, record + rOff, 4);
                if (gOff >= 0) std::memcpy(&g, record + gOff, 4);
                if (bOff >= 0) std::memcpy(&b_val, record + bOff, 4);

                // Numerical sanitization: replace non-finite values (NaN / Inf) with 0.0f
                gSh[b * 3 + 0] = std::isfinite(r) ? r : 0.0f;
                gSh[b * 3 + 1] = std::isfinite(g) ? g : 0.0f;
                gSh[b * 3 + 2] = std::isfinite(b_val) ? b_val : 0.0f;
            }
        } else {
            pt.SHDegree = 0;
            pt.SHOffset = 0;
        }

        // 7. Derive 3D Covariance Sigma = R * S * S^T * R^T
        outModel.Covariances[i] = GaussianMath::ConstructCovariance3D(pt.Scale, pt.Rotation);
    }

    outModel.FloorHeight = (minY < 1e8f) ? minY : 0.0f;

    if (outStats) {
        outStats->VertexCount = vertexCount;
        outStats->StrideBytes = currentStride;
    }

    return NexusResult::Success;
}

} // namespace Hela::NEXUS
