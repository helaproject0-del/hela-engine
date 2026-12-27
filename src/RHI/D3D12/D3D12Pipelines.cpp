#include "D3D12Device.h"
#include "D3D12Shaders.h"

#include <cstring>
#include <d3dcompiler.h>
#include <iostream>
#include <string>

#pragma comment(lib, "d3dcompiler.lib")

using Microsoft::WRL::ComPtr;

namespace Hela::RHI::D3D12 {

namespace {

bool CompileShaderFromSource(
    const char* bodySource,
    bool prependCommonHeader,
    const char* entryPoint,
    const char* target,
    const char* debugName,
    ComPtr<ID3DBlob>& outBlob) {
    std::string fullSource;
    if (prependCommonHeader) {
        fullSource.reserve(std::strlen(kCommonHeaderHLSL) + std::strlen(bodySource) + 4);
        fullSource.append(kCommonHeaderHLSL);
        fullSource.push_back('\n');
        fullSource.append(bodySource);
    } else {
        fullSource.assign(bodySource);
    }

    ComPtr<ID3DBlob> errorBlob;
    HRESULT hr = D3DCompile(
        fullSource.data(),
        fullSource.size(),
        debugName,
        nullptr,
        nullptr,
        entryPoint,
        target,
        D3DCOMPILE_OPTIMIZATION_LEVEL3,
        0,
        &outBlob,
        &errorBlob);
    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Shader compile failed (" << debugName << " :: " << entryPoint << "): ";
        if (errorBlob) {
            std::cerr << static_cast<const char*>(errorBlob->GetBufferPointer());
        }
        std::cerr << std::endl;
        return false;
    }
    return true;
}

bool SerializeAndCreateRootSignature(
    ID3D12Device* device,
    const D3D12_ROOT_SIGNATURE_DESC& desc,
    ComPtr<ID3D12RootSignature>& outSig,
    const char* debugName) {
    ComPtr<ID3DBlob> sigBlob;
    ComPtr<ID3DBlob> errBlob;
    HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &errBlob);
    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] RootSignature serialization failed (" << debugName << "): ";
        if (errBlob) {
            std::cerr << static_cast<const char*>(errBlob->GetBufferPointer());
        }
        std::cerr << std::endl;
        return false;
    }
    hr = device->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(), IID_PPV_ARGS(&outSig));
    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] CreateRootSignature failed (" << debugName << ") HRESULT: " << hr << std::endl;
        return false;
    }
    return true;
}

enum class BlendPreset {
    Opaque,
    AlphaBlend,
    Additive
};

struct GraphicsPsoSpec {
    ID3D12RootSignature* RootSig = nullptr;
    const D3D12_INPUT_ELEMENT_DESC* InputElements = nullptr;
    UINT NumInputElements = 0;
    ID3DBlob* VS = nullptr;
    ID3DBlob* PS = nullptr;
    DXGI_FORMAT RtvFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
    UINT NumRenderTargets = 1;
    DXGI_FORMAT DsvFormat = DXGI_FORMAT_D32_FLOAT;
    bool DepthEnable = true;
    bool DepthWrite = true;
    D3D12_COMPARISON_FUNC DepthFunc = D3D12_COMPARISON_FUNC_LESS;
    D3D12_CULL_MODE CullMode = D3D12_CULL_MODE_NONE;
    INT DepthBias = 0;
    FLOAT SlopeDepthBias = 0.0f;
    BlendPreset Blend = BlendPreset::Opaque;
    const char* DebugName = "PSO";
};

bool BuildGraphicsPso(ID3D12Device* device, const GraphicsPsoSpec& spec, ComPtr<ID3D12PipelineState>& outPso) {
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};
    desc.InputLayout = { spec.InputElements, spec.NumInputElements };
    desc.pRootSignature = spec.RootSig;
    if (spec.VS) desc.VS = { spec.VS->GetBufferPointer(), spec.VS->GetBufferSize() };
    if (spec.PS) desc.PS = { spec.PS->GetBufferPointer(), spec.PS->GetBufferSize() };

    desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    desc.RasterizerState.CullMode = spec.CullMode;
    desc.RasterizerState.FrontCounterClockwise = FALSE;
    desc.RasterizerState.DepthBias = spec.DepthBias;
    desc.RasterizerState.DepthBiasClamp = 0.0f;
    desc.RasterizerState.SlopeScaledDepthBias = spec.SlopeDepthBias;
    desc.RasterizerState.DepthClipEnable = TRUE;

    D3D12_RENDER_TARGET_BLEND_DESC rtBlend = {};
    rtBlend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    if (spec.Blend == BlendPreset::AlphaBlend) {
        rtBlend.BlendEnable = TRUE;
        rtBlend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
        rtBlend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        rtBlend.BlendOp = D3D12_BLEND_OP_ADD;
        rtBlend.SrcBlendAlpha = D3D12_BLEND_ONE;
        rtBlend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
        rtBlend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    } else if (spec.Blend == BlendPreset::Additive) {
        rtBlend.BlendEnable = TRUE;
        rtBlend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
        rtBlend.DestBlend = D3D12_BLEND_ONE;
        rtBlend.BlendOp = D3D12_BLEND_OP_ADD;
        rtBlend.SrcBlendAlpha = D3D12_BLEND_ONE;
        rtBlend.DestBlendAlpha = D3D12_BLEND_ONE;
        rtBlend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    }

    desc.BlendState.AlphaToCoverageEnable = FALSE;
    desc.BlendState.IndependentBlendEnable = FALSE;
    for (UINT i = 0; i < 8; ++i) {
        desc.BlendState.RenderTarget[i] = rtBlend;
    }

    desc.DepthStencilState.DepthEnable = spec.DepthEnable ? TRUE : FALSE;
    desc.DepthStencilState.DepthWriteMask = spec.DepthWrite ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
    desc.DepthStencilState.DepthFunc = spec.DepthFunc;
    desc.DepthStencilState.StencilEnable = FALSE;

    desc.SampleMask = UINT_MAX;
    desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    desc.NumRenderTargets = spec.NumRenderTargets;
    if (spec.NumRenderTargets > 0) {
        desc.RTVFormats[0] = spec.RtvFormat;
    }
    desc.DSVFormat = spec.DsvFormat;
    desc.SampleDesc.Count = 1;

    HRESULT hr = device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&outPso));
    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] CreateGraphicsPipelineState failed (" << spec.DebugName << ") HRESULT: " << hr << std::endl;
        return false;
    }
    return true;
}

} // namespace

bool D3D12Device::CreateRootSignatureAndPipelines() {
    static const D3D12_INPUT_ELEMENT_DESC staticLayout[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    };

    static const D3D12_INPUT_ELEMENT_DESC skinnedLayout[] = {
        { "POSITION",    0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "NORMAL",      0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD",    0, DXGI_FORMAT_R32G32_FLOAT,       0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "COLOR",       0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "BONEIDS",     0, DXGI_FORMAT_R32G32B32A32_SINT,  0, 48, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "BONEWEIGHTS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 64, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    };

    static const D3D12_INPUT_ELEMENT_DESC billboardLayout[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 20, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    };

    // -------------------------------------------------------------------------
    // 1. Shadow Root Signature & Pipelines (Static + Skinned)
    // -------------------------------------------------------------------------
    {
        D3D12_ROOT_PARAMETER shadowParams[3] = {};
        for (UINT i = 0; i < 3; ++i) {
            shadowParams[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
            shadowParams[i].Descriptor.ShaderRegister = i; // b0 Scene, b1 Object, b2 Bones
            shadowParams[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
        }
        D3D12_ROOT_SIGNATURE_DESC sigDesc = {};
        sigDesc.NumParameters = 3;
        sigDesc.pParameters = shadowParams;
        sigDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        if (!SerializeAndCreateRootSignature(m_Device.Get(), sigDesc, m_ShadowRootSig, "Shadow")) return false;

        ComPtr<ID3DBlob> vsStatic, vsSkinned;
        if (!CompileShaderFromSource(kShadowShaderHLSL, true, "VSStaticShadow", "vs_5_0", "ShadowStatic.hlsl", vsStatic)) return false;
        if (!CompileShaderFromSource(kShadowShaderHLSL, true, "VSSkinnedShadow", "vs_5_0", "ShadowSkinned.hlsl", vsSkinned)) return false;

        GraphicsPsoSpec staticSpec = {};
        staticSpec.RootSig = m_ShadowRootSig.Get();
        staticSpec.InputElements = staticLayout;
        staticSpec.NumInputElements = _countof(staticLayout);
        staticSpec.VS = vsStatic.Get();
        staticSpec.NumRenderTargets = 0;
        staticSpec.DsvFormat = DXGI_FORMAT_D32_FLOAT;
        staticSpec.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        staticSpec.DepthBias = 2500;
        staticSpec.SlopeDepthBias = 2.0f;
        staticSpec.DebugName = "StaticShadowPSO";
        if (!BuildGraphicsPso(m_Device.Get(), staticSpec, m_ShadowPSO)) return false;

        GraphicsPsoSpec skinnedSpec = staticSpec;
        skinnedSpec.InputElements = skinnedLayout;
        skinnedSpec.NumInputElements = _countof(skinnedLayout);
        skinnedSpec.VS = vsSkinned.Get();
        skinnedSpec.DebugName = "SkinnedShadowPSO";
        if (!BuildGraphicsPso(m_Device.Get(), skinnedSpec, m_SkinnedShadowPSO)) return false;
    }

    // -------------------------------------------------------------------------
    // 2. Unified Scene Root Signature & HDR Scene Pipelines
    // -------------------------------------------------------------------------
    {
        D3D12_DESCRIPTOR_RANGE srvRanges[4] = {};
        for (UINT i = 0; i < 4; ++i) {
            srvRanges[i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            srvRanges[i].NumDescriptors = 1;
            srvRanges[i].BaseShaderRegister = i; // t0 Shadow/Depth, t1 Albedo, t2 Normal, t3 ARM
            srvRanges[i].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
        }

        D3D12_ROOT_PARAMETER sceneParams[7] = {};
        sceneParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; // b0 SceneConstants
        sceneParams[0].Descriptor.ShaderRegister = 0;
        sceneParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        sceneParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; // b1 ObjectConstants
        sceneParams[1].Descriptor.ShaderRegister = 1;
        sceneParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        sceneParams[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; // b2 BoneConstants
        sceneParams[2].Descriptor.ShaderRegister = 2;
        sceneParams[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

        for (UINT i = 0; i < 4; ++i) {
            sceneParams[3 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
            sceneParams[3 + i].DescriptorTable.NumDescriptorRanges = 1;
            sceneParams[3 + i].DescriptorTable.pDescriptorRanges = &srvRanges[i];
            sceneParams[3 + i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        }

        D3D12_STATIC_SAMPLER_DESC samplers[3] = {};
        // s0: Anisotropic wrap texture sampler
        samplers[0].Filter = D3D12_FILTER_ANISOTROPIC;
        samplers[0].AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        samplers[0].AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        samplers[0].AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        samplers[0].MaxAnisotropy = 8;
        samplers[0].ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        samplers[0].MaxLOD = D3D12_FLOAT32_MAX;
        samplers[0].ShaderRegister = 0;
        samplers[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        // s1: Shadow comparison sampler
        samplers[1].Filter = D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        samplers[1].AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        samplers[1].AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        samplers[1].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        samplers[1].ComparisonFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        samplers[1].MaxLOD = D3D12_FLOAT32_MAX;
        samplers[1].ShaderRegister = 1;
        samplers[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        // s2: Clamped linear sampler (depth/particles)
        samplers[2].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        samplers[2].AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        samplers[2].AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        samplers[2].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        samplers[2].ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        samplers[2].MaxLOD = D3D12_FLOAT32_MAX;
        samplers[2].ShaderRegister = 2;
        samplers[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_ROOT_SIGNATURE_DESC sigDesc = {};
        sigDesc.NumParameters = 7;
        sigDesc.pParameters = sceneParams;
        sigDesc.NumStaticSamplers = 3;
        sigDesc.pStaticSamplers = samplers;
        sigDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        if (!SerializeAndCreateRootSignature(m_Device.Get(), sigDesc, m_RootSignature, "SceneRootSig")) return false;

        ComPtr<ID3DBlob> vsPbrStatic, vsPbrSkinned, psPbr;
        ComPtr<ID3DBlob> vsFoliage, psFoliage;
        ComPtr<ID3DBlob> vsWater, psWater;
        ComPtr<ID3DBlob> vsDecal, psDecal;
        ComPtr<ID3DBlob> vsBillboard, psParticle, psGaussian;

        if (!CompileShaderFromSource(kPbrShaderHLSL, true, "VSPbrStatic", "vs_5_0", "PbrStatic.hlsl", vsPbrStatic)) return false;
        if (!CompileShaderFromSource(kPbrShaderHLSL, true, "VSPbrSkinned", "vs_5_0", "PbrSkinned.hlsl", vsPbrSkinned)) return false;
        if (!CompileShaderFromSource(kPbrShaderHLSL, true, "PSPbrMain", "ps_5_0", "PbrPS.hlsl", psPbr)) return false;
        if (!CompileShaderFromSource(kFoliageShaderHLSL, true, "VSFoliage", "vs_5_0", "FoliageVS.hlsl", vsFoliage)) return false;
        if (!CompileShaderFromSource(kFoliageShaderHLSL, true, "PSFoliage", "ps_5_0", "FoliagePS.hlsl", psFoliage)) return false;
        if (!CompileShaderFromSource(kWaterShaderHLSL, true, "VSWater", "vs_5_0", "WaterVS.hlsl", vsWater)) return false;
        if (!CompileShaderFromSource(kWaterShaderHLSL, true, "PSWater", "ps_5_0", "WaterPS.hlsl", psWater)) return false;
        if (!CompileShaderFromSource(kDecalShaderHLSL, true, "VSDecal", "vs_5_0", "DecalVS.hlsl", vsDecal)) return false;
        if (!CompileShaderFromSource(kDecalShaderHLSL, true, "PSDecal", "ps_5_0", "DecalPS.hlsl", psDecal)) return false;
        if (!CompileShaderFromSource(kBillboardShaderHLSL, true, "VSBillboard", "vs_5_0", "BillboardVS.hlsl", vsBillboard)) return false;
        if (!CompileShaderFromSource(kBillboardShaderHLSL, true, "PSBillboardParticle", "ps_5_0", "ParticlePS.hlsl", psParticle)) return false;
        if (!CompileShaderFromSource(kBillboardShaderHLSL, true, "PSBillboardGaussian", "ps_5_0", "GaussianPS.hlsl", psGaussian)) return false;

        GraphicsPsoSpec baseSpec = {};
        baseSpec.RootSig = m_RootSignature.Get();
        baseSpec.InputElements = staticLayout;
        baseSpec.NumInputElements = _countof(staticLayout);
        baseSpec.RtvFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
        baseSpec.NumRenderTargets = 1;
        baseSpec.DsvFormat = DXGI_FORMAT_D32_FLOAT;

        // Static PBR
        baseSpec.VS = vsPbrStatic.Get();
        baseSpec.PS = psPbr.Get();
        baseSpec.DebugName = "PbrPSO";
        if (!BuildGraphicsPso(m_Device.Get(), baseSpec, m_PbrPSO)) return false;

        // Skinned PBR
        GraphicsPsoSpec skinnedSpec = baseSpec;
        skinnedSpec.InputElements = skinnedLayout;
        skinnedSpec.NumInputElements = _countof(skinnedLayout);
        skinnedSpec.VS = vsPbrSkinned.Get();
        skinnedSpec.DebugName = "SkinnedPbrPSO";
        if (!BuildGraphicsPso(m_Device.Get(), skinnedSpec, m_SkinnedPbrPSO)) return false;

        // Foliage
        GraphicsPsoSpec foliageSpec = baseSpec;
        foliageSpec.VS = vsFoliage.Get();
        foliageSpec.PS = psFoliage.Get();
        foliageSpec.DebugName = "FoliagePSO";
        if (!BuildGraphicsPso(m_Device.Get(), foliageSpec, m_FoliagePSO)) return false;

        // Water (transparent, no depth write)
        GraphicsPsoSpec waterSpec = baseSpec;
        waterSpec.VS = vsWater.Get();
        waterSpec.PS = psWater.Get();
        waterSpec.DepthWrite = false;
        waterSpec.Blend = BlendPreset::AlphaBlend;
        waterSpec.DebugName = "WaterPSO";
        if (!BuildGraphicsPso(m_Device.Get(), waterSpec, m_WaterPSO)) return false;

        // Projected Decal (reads depth copy SRV, culls front faces so inside-volume projection works)
        GraphicsPsoSpec decalSpec = baseSpec;
        decalSpec.VS = vsDecal.Get();
        decalSpec.PS = psDecal.Get();
        decalSpec.DepthEnable = false;
        decalSpec.DepthWrite = false;
        decalSpec.CullMode = D3D12_CULL_MODE_FRONT;
        decalSpec.Blend = BlendPreset::AlphaBlend;
        decalSpec.DebugName = "DecalPSO";
        if (!BuildGraphicsPso(m_Device.Get(), decalSpec, m_DecalPSO)) return false;

        // Additive Emissive Particle / Spell Billboards
        GraphicsPsoSpec particleSpec = baseSpec;
        particleSpec.InputElements = billboardLayout;
        particleSpec.NumInputElements = _countof(billboardLayout);
        particleSpec.VS = vsBillboard.Get();
        particleSpec.PS = psParticle.Get();
        particleSpec.DepthWrite = false;
        particleSpec.Blend = BlendPreset::Additive;
        particleSpec.DebugName = "ParticlePSO";
        if (!BuildGraphicsPso(m_Device.Get(), particleSpec, m_ParticlePSO)) return false;

        // Alpha-Blended 3D Gaussian Splats
        GraphicsPsoSpec splatSpec = particleSpec;
        splatSpec.PS = psGaussian.Get();
        splatSpec.Blend = BlendPreset::AlphaBlend;
        splatSpec.DebugName = "GaussianSplatPSO";
        if (!BuildGraphicsPso(m_Device.Get(), splatSpec, m_AlphaSplatPSO)) return false;
    }

    // -------------------------------------------------------------------------
    // 3. Skybox Root Signature & HDR PSO
    // -------------------------------------------------------------------------
    {
        D3D12_ROOT_PARAMETER skyParam = {};
        skyParam.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; // b0 SceneConstants
        skyParam.Descriptor.ShaderRegister = 0;
        skyParam.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        D3D12_ROOT_SIGNATURE_DESC sigDesc = {};
        sigDesc.NumParameters = 1;
        sigDesc.pParameters = &skyParam;
        sigDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        if (!SerializeAndCreateRootSignature(m_Device.Get(), sigDesc, m_SkyboxRootSig, "SkyboxRootSig")) return false;

        ComPtr<ID3DBlob> vsSky, psSky;
        if (!CompileShaderFromSource(kSkyboxShaderHLSL, true, "VSSkybox", "vs_5_0", "SkyboxVS.hlsl", vsSky)) return false;
        if (!CompileShaderFromSource(kSkyboxShaderHLSL, true, "PSSkybox", "ps_5_0", "SkyboxPS.hlsl", psSky)) return false;

        GraphicsPsoSpec skySpec = {};
        skySpec.RootSig = m_SkyboxRootSig.Get();
        skySpec.InputElements = staticLayout;
        skySpec.NumInputElements = _countof(staticLayout);
        skySpec.VS = vsSky.Get();
        skySpec.PS = psSky.Get();
        skySpec.RtvFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
        skySpec.DsvFormat = DXGI_FORMAT_D32_FLOAT;
        skySpec.DepthEnable = true;
        skySpec.DepthWrite = false;
        skySpec.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        skySpec.CullMode = D3D12_CULL_MODE_NONE;
        skySpec.DebugName = "SkyboxPSO";
        if (!BuildGraphicsPso(m_Device.Get(), skySpec, m_SkyboxPSO)) return false;
    }

    // -------------------------------------------------------------------------
    // 4. HDR Bloom & Tonemap Composite Root Signature & PSOs
    // -------------------------------------------------------------------------
    {
        D3D12_DESCRIPTOR_RANGE texRanges[2] = {};
        texRanges[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        texRanges[0].NumDescriptors = 1;
        texRanges[0].BaseShaderRegister = 0; // t0 Source
        texRanges[0].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

        texRanges[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        texRanges[1].NumDescriptors = 1;
        texRanges[1].BaseShaderRegister = 1; // t1 Bloom
        texRanges[1].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

        D3D12_ROOT_PARAMETER ppParams[3] = {};
        ppParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; // b0 PostProcessConstants
        ppParams[0].Descriptor.ShaderRegister = 0;
        ppParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        ppParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        ppParams[1].DescriptorTable.NumDescriptorRanges = 1;
        ppParams[1].DescriptorTable.pDescriptorRanges = &texRanges[0];
        ppParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        ppParams[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        ppParams[2].DescriptorTable.NumDescriptorRanges = 1;
        ppParams[2].DescriptorTable.pDescriptorRanges = &texRanges[1];
        ppParams[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_STATIC_SAMPLER_DESC linearClamp = {};
        linearClamp.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        linearClamp.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        linearClamp.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        linearClamp.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        linearClamp.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        linearClamp.MaxLOD = D3D12_FLOAT32_MAX;
        linearClamp.ShaderRegister = 0;
        linearClamp.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_ROOT_SIGNATURE_DESC sigDesc = {};
        sigDesc.NumParameters = 3;
        sigDesc.pParameters = ppParams;
        sigDesc.NumStaticSamplers = 1;
        sigDesc.pStaticSamplers = &linearClamp;
        sigDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;
        if (!SerializeAndCreateRootSignature(m_Device.Get(), sigDesc, m_PostProcessRootSig, "PostProcessRootSig")) return false;

        ComPtr<ID3DBlob> vsFull, psBloomExtract, psBloomBlur, psTonemap;
        if (!CompileShaderFromSource(kPostProcessShaderHLSL, false, "VSFullscreen", "vs_5_0", "FullscreenVS.hlsl", vsFull)) return false;
        if (!CompileShaderFromSource(kPostProcessShaderHLSL, false, "PSBloomExtract", "ps_5_0", "BloomExtractPS.hlsl", psBloomExtract)) return false;
        if (!CompileShaderFromSource(kPostProcessShaderHLSL, false, "PSBloomBlur", "ps_5_0", "BloomBlurPS.hlsl", psBloomBlur)) return false;
        if (!CompileShaderFromSource(kPostProcessShaderHLSL, false, "PSTonemapComposite", "ps_5_0", "TonemapCompositePS.hlsl", psTonemap)) return false;

        GraphicsPsoSpec ppSpec = {};
        ppSpec.RootSig = m_PostProcessRootSig.Get();
        ppSpec.InputElements = nullptr;
        ppSpec.NumInputElements = 0;
        ppSpec.VS = vsFull.Get();
        ppSpec.PS = psBloomExtract.Get();
        ppSpec.RtvFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
        ppSpec.DsvFormat = DXGI_FORMAT_UNKNOWN;
        ppSpec.DepthEnable = false;
        ppSpec.DepthWrite = false;
        ppSpec.DebugName = "BloomExtractPSO";
        if (!BuildGraphicsPso(m_Device.Get(), ppSpec, m_BloomExtractPSO)) return false;

        ppSpec.PS = psBloomBlur.Get();
        ppSpec.DebugName = "BloomBlurPSO";
        if (!BuildGraphicsPso(m_Device.Get(), ppSpec, m_BloomBlurPSO)) return false;

        ppSpec.PS = psTonemap.Get();
        ppSpec.RtvFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
        ppSpec.DebugName = "TonemapCompositePSO";
        if (!BuildGraphicsPso(m_Device.Get(), ppSpec, m_TonemapPSO)) return false;
    }

    std::cout << "[D3D12 SUCCESS] Modular HDR, Shadow, Skinned, Foliage, Water, Decal, Particle, 3DGS & PostProcess PSOs active!" << std::endl;
    return true;
}

} // namespace Hela::RHI::D3D12
