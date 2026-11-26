#include "D3D12Device.h"
#include "Renderer/PostProcessing.h"

#include <algorithm>
#include <cstring>
#include <iostream>

using Microsoft::WRL::ComPtr;

namespace Hela::RHI::D3D12 {

namespace {

void TransitionResource(
    ID3D12GraphicsCommandList* cmd,
    ID3D12Resource* resource,
    D3D12_RESOURCE_STATES beforeState,
    D3D12_RESOURCE_STATES afterState) {
    if (!cmd || !resource || beforeState == afterState) return;
    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = resource;
    barrier.Transition.StateBefore = beforeState;
    barrier.Transition.StateAfter = afterState;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    cmd->ResourceBarrier(1, &barrier);
}

} // namespace

bool D3D12Device::CreateHdrAndBloomTargets(uint32_t width, uint32_t height) {
    if (!m_Device || !m_RtvHeap || !m_SrvHeap || width == 0 || height == 0) {
        return false;
    }

    m_HdrTarget.Reset();
    m_HdrTargetAllocation.reset();
    for (uint32_t i = 0; i < BLOOM_MIP_COUNT; ++i) {
        m_BloomTargets[i].Reset();
        m_BloomTargetAllocations[i].reset();
    }
    m_SceneDepthCopy.Reset();
    m_SceneDepthCopyAllocation.reset();

    auto createPooledRT = [&](uint32_t rtW, uint32_t rtH, DXGI_FORMAT format, const float clearColor[4],
                              D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle, D3D12_CPU_DESCRIPTOR_HANDLE srvCpuHandle,
                              ComPtr<ID3D12Resource>& outRes, std::shared_ptr<void>& outAlloc) -> bool {
        D3D12_RESOURCE_DESC desc = {};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = std::max(1u, rtW);
        desc.Height = std::max(1u, rtH);
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = format;
        desc.SampleDesc.Count = 1;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

        D3D12_CLEAR_VALUE clearVal = {};
        clearVal.Format = format;
        std::memcpy(clearVal.Color, clearColor, sizeof(clearVal.Color));

        if (!AllocateD3D12Resource(D3D12_HEAP_TYPE_DEFAULT, desc, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                                   &clearVal, outRes, outAlloc)) {
            return false;
        }

        D3D12_RENDER_TARGET_VIEW_DESC rtvDesc = {};
        rtvDesc.Format = format;
        rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        m_Device->CreateRenderTargetView(outRes.Get(), &rtvDesc, rtvHandle);

        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
        srvDesc.Format = format;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc.Texture2D.MipLevels = 1;
        m_Device->CreateShaderResourceView(outRes.Get(), &srvDesc, srvCpuHandle);
        return true;
    };

    auto getRtvHandle = [this](uint32_t slot) {
        D3D12_CPU_DESCRIPTOR_HANDLE h = m_RtvHeap->GetCPUDescriptorHandleForHeapStart();
        h.ptr += static_cast<SIZE_T>(slot) * m_RtvDescriptorSize;
        return h;
    };
    auto getSrvCpuHandle = [this](uint32_t slot) {
        D3D12_CPU_DESCRIPTOR_HANDLE h = m_SrvHeap->GetCPUDescriptorHandleForHeapStart();
        h.ptr += static_cast<SIZE_T>(slot) * m_SrvDescriptorSize;
        return h;
    };
    auto getSrvGpuHandle = [this](uint32_t slot) {
        D3D12_GPU_DESCRIPTOR_HANDLE h = m_SrvHeap->GetGPUDescriptorHandleForHeapStart();
        h.ptr += static_cast<SIZE_T>(slot) * m_SrvDescriptorSize;
        return h;
    };

    const float hdrClear[4] = { 0.04f, 0.05f, 0.08f, 1.0f };
    m_HdrRtvHandle = getRtvHandle(RTV_SLOT_HDR_COLOR);
    m_HdrSrvGpu = getSrvGpuHandle(SRV_SLOT_HDR_COLOR);
    if (!createPooledRT(
            width,
            height,
            DXGI_FORMAT_R16G16B16A16_FLOAT,
            hdrClear,
            m_HdrRtvHandle,
            getSrvCpuHandle(SRV_SLOT_HDR_COLOR),
            m_HdrTarget,
            m_HdrTargetAllocation)) {
        std::cerr << "[D3D12 ERROR] Failed to create HDR color target!" << std::endl;
        return false;
    }

    const float blackClear[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    const uint32_t mipWidths[BLOOM_MIP_COUNT] = {
        std::max(1u, width / 2),
        std::max(1u, width / 2),
        std::max(1u, width / 4),
        std::max(1u, width / 4)
    };
    const uint32_t mipHeights[BLOOM_MIP_COUNT] = {
        std::max(1u, height / 2),
        std::max(1u, height / 2),
        std::max(1u, height / 4),
        std::max(1u, height / 4)
    };

    for (uint32_t i = 0; i < BLOOM_MIP_COUNT; ++i) {
        m_BloomWidths[i] = mipWidths[i];
        m_BloomHeights[i] = mipHeights[i];
        m_BloomRtvHandles[i] = getRtvHandle(RTV_SLOT_BLOOM_BASE + i);
        m_BloomSrvGpus[i] = getSrvGpuHandle(SRV_SLOT_BLOOM_MIP0 + i);
        if (!createPooledRT(
                mipWidths[i],
                mipHeights[i],
                DXGI_FORMAT_R16G16B16A16_FLOAT,
                blackClear,
                m_BloomRtvHandles[i],
                getSrvCpuHandle(SRV_SLOT_BLOOM_MIP0 + i),
                m_BloomTargets[i],
                m_BloomTargetAllocations[i])) {
            std::cerr << "[D3D12 ERROR] Failed to create Bloom target mip " << i << std::endl;
            return false;
        }
    }

    // Create depth copy resource (R32_TYPELESS -> R32_FLOAT SRV) for projected decal reconstruction
    {
        D3D12_RESOURCE_DESC depthCopyDesc = {};
        depthCopyDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        depthCopyDesc.Width = width;
        depthCopyDesc.Height = height;
        depthCopyDesc.DepthOrArraySize = 1;
        depthCopyDesc.MipLevels = 1;
        depthCopyDesc.Format = DXGI_FORMAT_R32_TYPELESS;
        depthCopyDesc.SampleDesc.Count = 1;
        depthCopyDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

        if (!AllocateD3D12Resource(D3D12_HEAP_TYPE_DEFAULT, depthCopyDesc, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                                   nullptr, m_SceneDepthCopy, m_SceneDepthCopyAllocation)) {
            std::cerr << "[D3D12 ERROR] Failed to create SceneDepthCopy resource!" << std::endl;
            return false;
        }

        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
        srvDesc.Format = DXGI_FORMAT_R32_FLOAT;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc.Texture2D.MipLevels = 1;
        m_Device->CreateShaderResourceView(m_SceneDepthCopy.Get(), &srvDesc, getSrvCpuHandle(SRV_SLOT_SCENE_DEPTH));
        m_SceneDepthSrvGpu = getSrvGpuHandle(SRV_SLOT_SCENE_DEPTH);
    }

    return true;
}

void D3D12Device::CopySceneDepthForDecals() {
    if (!m_CommandList || !m_DepthStencilBuffer || !m_SceneDepthCopy) return;
    TransitionResource(m_CommandList.Get(), m_DepthStencilBuffer.Get(), D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_COPY_SOURCE);
    TransitionResource(m_CommandList.Get(), m_SceneDepthCopy.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    m_CommandList->CopyResource(m_SceneDepthCopy.Get(), m_DepthStencilBuffer.Get());
    TransitionResource(m_CommandList.Get(), m_DepthStencilBuffer.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    TransitionResource(m_CommandList.Get(), m_SceneDepthCopy.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}

void D3D12Device::ExecutePostProcessAndBlit(void* postProcessingPtr) {
    if (!m_CommandList || !m_HdrTarget || !m_PostProcessRootSig || !m_TonemapPSO) return;

    // Resolve PostProcess settings (use engine PostProcessing if bound, else cinematic defaults)
    D3D12PostProcessConstants ppBase = {};
    ppBase.Exposure = 1.0f;
    ppBase.Gamma = 2.2f;
    ppBase.BloomThreshold = 1.0f;
    ppBase.BloomIntensity = 0.35f;
    ppBase.TonemapperType = 0; // ACESFilm
    ppBase.VignetteIntensity = 0.22f;
    ppBase.ChromaticAberration = 0.0f;
    ppBase.Saturation = 1.0f;
    ppBase.Contrast = 1.0f;
    ppBase.EnableBloom = 1;
    ppBase.EnableVignette = 1;
    ppBase.EnableCA = 0;

    if (auto* pp = static_cast<::Hela::PostProcessing*>(postProcessingPtr)) {
        const auto& s = pp->GetSettings();
        ppBase.Exposure = s.Exposure;
        ppBase.Gamma = s.Gamma;
        ppBase.BloomThreshold = s.BloomThreshold;
        ppBase.BloomIntensity = s.BloomIntensity;
        ppBase.TonemapperType = static_cast<int32_t>(s.Tonemapper);
        ppBase.VignetteIntensity = s.VignetteStrength;
        ppBase.ChromaticAberration = s.ChromaticAberration;
        ppBase.Saturation = s.Saturation;
        ppBase.Contrast = s.Contrast;
        ppBase.EnableBloom = s.EnableBloom ? 1 : 0;
        ppBase.EnableVignette = s.EnableVignette ? 1 : 0;
        ppBase.EnableCA = s.EnableChromaticAberration ? 1 : 0;
    }

    uint8_t* ppMapped = static_cast<uint8_t*>(m_PostProcessConstantBufferMapped[m_FrameIndex]);
    D3D12_GPU_VIRTUAL_ADDRESS ppBaseGpu = m_PostProcessConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress();
    uint32_t passIndex = 0;

    auto dispatchFullscreenPass = [&](
        ID3D12PipelineState* pso,
        uint32_t targetW,
        uint32_t targetH,
        D3D12_CPU_DESCRIPTOR_HANDLE rtv,
        D3D12_GPU_DESCRIPTOR_HANDLE srcTex,
        D3D12_GPU_DESCRIPTOR_HANDLE bloomTex,
        const D3D12PostProcessConstants& constants,
        bool useViewportScissor) {
        if (!pso || passIndex >= MAX_POST_PROCESS_PASSES) return;
        std::memcpy(ppMapped + static_cast<size_t>(passIndex) * 256, &constants, sizeof(D3D12PostProcessConstants));

        D3D12_VIEWPORT vp = { 0.0f, 0.0f, static_cast<float>(targetW), static_cast<float>(targetH), 0.0f, 1.0f };
        D3D12_RECT scissor = { 0, 0, static_cast<LONG>(targetW), static_cast<LONG>(targetH) };
        if (useViewportScissor && m_ViewportWidth > 0.0f && m_ViewportHeight > 0.0f) {
            scissor.left = std::max<LONG>(0, static_cast<LONG>(m_ViewportX));
            scissor.top = std::max<LONG>(0, static_cast<LONG>(m_ViewportY));
            scissor.right = std::min<LONG>(static_cast<LONG>(targetW), static_cast<LONG>(m_ViewportX + m_ViewportWidth));
            scissor.bottom = std::min<LONG>(static_cast<LONG>(targetH), static_cast<LONG>(m_ViewportY + m_ViewportHeight));
        }

        m_CommandList->RSSetViewports(1, &vp);
        m_CommandList->RSSetScissorRects(1, &scissor);
        m_CommandList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        m_CommandList->SetPipelineState(pso);
        m_CommandList->SetGraphicsRootConstantBufferView(0, ppBaseGpu + static_cast<UINT64>(passIndex) * 256);
        m_CommandList->SetGraphicsRootDescriptorTable(1, srcTex);
        m_CommandList->SetGraphicsRootDescriptorTable(2, bloomTex);
        m_CommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_CommandList->DrawInstanced(3, 1, 0, 0);
        ++passIndex;
    };

    // Scene HDR target finished writing -> readable SRV
    TransitionResource(m_CommandList.Get(), m_HdrTarget.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

    m_CommandList->SetGraphicsRootSignature(m_PostProcessRootSig.Get());
    ID3D12DescriptorHeap* heaps[] = { m_SrvHeap.Get() };
    m_CommandList->SetDescriptorHeaps(1, heaps);

    D3D12_GPU_DESCRIPTOR_HANDLE finalBloomGpu = m_DefaultWhiteSrvGpu;
    if (ppBase.EnableBloom != 0 && m_BloomTargets[0] && m_BloomTargets[1] && m_BloomTargets[2] && m_BloomTargets[3]) {
        // 1. Bright threshold extract into Bloom Mip 0
        D3D12PostProcessConstants c0 = ppBase;
        c0.TexelSize = { 1.0f / static_cast<float>(std::max(1u, m_Width)), 1.0f / static_cast<float>(std::max(1u, m_Height)) };
        c0.ViewportSizePP = { static_cast<float>(m_BloomWidths[0]), static_cast<float>(m_BloomHeights[0]) };
        TransitionResource(m_CommandList.Get(), m_BloomTargets[0].Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        dispatchFullscreenPass(m_BloomExtractPSO.Get(), m_BloomWidths[0], m_BloomHeights[0], m_BloomRtvHandles[0], m_HdrSrvGpu, m_DefaultWhiteSrvGpu, c0, false);
        TransitionResource(m_CommandList.Get(), m_BloomTargets[0].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        // 2. Horizontal blur Mip 0 -> Mip 1
        D3D12PostProcessConstants c1 = ppBase;
        c1.TexelSize = { 1.0f / static_cast<float>(m_BloomWidths[0]), 0.0f };
        c1.ViewportSizePP = { static_cast<float>(m_BloomWidths[1]), static_cast<float>(m_BloomHeights[1]) };
        TransitionResource(m_CommandList.Get(), m_BloomTargets[1].Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        dispatchFullscreenPass(m_BloomBlurPSO.Get(), m_BloomWidths[1], m_BloomHeights[1], m_BloomRtvHandles[1], m_BloomSrvGpus[0], m_DefaultWhiteSrvGpu, c1, false);
        TransitionResource(m_CommandList.Get(), m_BloomTargets[1].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        // 3. Vertical blur Mip 1 -> Mip 0
        D3D12PostProcessConstants c2 = ppBase;
        c2.TexelSize = { 0.0f, 1.0f / static_cast<float>(m_BloomHeights[1]) };
        c2.ViewportSizePP = { static_cast<float>(m_BloomWidths[0]), static_cast<float>(m_BloomHeights[0]) };
        TransitionResource(m_CommandList.Get(), m_BloomTargets[0].Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        dispatchFullscreenPass(m_BloomBlurPSO.Get(), m_BloomWidths[0], m_BloomHeights[0], m_BloomRtvHandles[0], m_BloomSrvGpus[1], m_DefaultWhiteSrvGpu, c2, false);
        TransitionResource(m_CommandList.Get(), m_BloomTargets[0].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        // 4. Quarter-res Horizontal blur Mip 0 -> Mip 2
        D3D12PostProcessConstants c3 = ppBase;
        c3.TexelSize = { 1.0f / static_cast<float>(m_BloomWidths[2]), 0.0f };
        c3.ViewportSizePP = { static_cast<float>(m_BloomWidths[2]), static_cast<float>(m_BloomHeights[2]) };
        TransitionResource(m_CommandList.Get(), m_BloomTargets[2].Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        dispatchFullscreenPass(m_BloomBlurPSO.Get(), m_BloomWidths[2], m_BloomHeights[2], m_BloomRtvHandles[2], m_BloomSrvGpus[0], m_DefaultWhiteSrvGpu, c3, false);
        TransitionResource(m_CommandList.Get(), m_BloomTargets[2].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        // 5. Quarter-res Vertical blur Mip 2 -> Mip 3
        D3D12PostProcessConstants c4 = ppBase;
        c4.TexelSize = { 0.0f, 1.0f / static_cast<float>(m_BloomHeights[2]) };
        c4.ViewportSizePP = { static_cast<float>(m_BloomWidths[3]), static_cast<float>(m_BloomHeights[3]) };
        TransitionResource(m_CommandList.Get(), m_BloomTargets[3].Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        dispatchFullscreenPass(m_BloomBlurPSO.Get(), m_BloomWidths[3], m_BloomHeights[3], m_BloomRtvHandles[3], m_BloomSrvGpus[2], m_DefaultWhiteSrvGpu, c4, false);
        TransitionResource(m_CommandList.Get(), m_BloomTargets[3].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        finalBloomGpu = m_BloomSrvGpus[3];
    }

    // 6. Final Tonemap + Vignette + CA + Gamma composite into SwapChain BackBuffer (currently RENDER_TARGET)
    D3D12_CPU_DESCRIPTOR_HANDLE backBufferRtv = m_RtvHeap->GetCPUDescriptorHandleForHeapStart();
    backBufferRtv.ptr += static_cast<SIZE_T>(m_FrameIndex) * m_RtvDescriptorSize;

    D3D12PostProcessConstants finalConst = ppBase;
    finalConst.TexelSize = { 1.0f / static_cast<float>(std::max(1u, m_Width)), 1.0f / static_cast<float>(std::max(1u, m_Height)) };
    finalConst.ViewportSizePP = {
        (m_ViewportWidth > 0.0f) ? m_ViewportWidth : static_cast<float>(m_Width),
        (m_ViewportHeight > 0.0f) ? m_ViewportHeight : static_cast<float>(m_Height)
    };
    dispatchFullscreenPass(m_TonemapPSO.Get(), m_Width, m_Height, backBufferRtv, m_HdrSrvGpu, finalBloomGpu, finalConst, true);

    // Ensure full-window scissor and backbuffer+depth remain bound for ImGui RenderUI()
    D3D12_VIEWPORT fullVp = { 0.0f, 0.0f, static_cast<float>(m_Width), static_cast<float>(m_Height), 0.0f, 1.0f };
    D3D12_RECT fullRect = { 0, 0, static_cast<LONG>(m_Width), static_cast<LONG>(m_Height) };
    m_CommandList->RSSetViewports(1, &fullVp);
    m_CommandList->RSSetScissorRects(1, &fullRect);
    D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = m_DsvHeap->GetCPUDescriptorHandleForHeapStart();
    m_CommandList->OMSetRenderTargets(1, &backBufferRtv, FALSE, &dsvHandle);
}

} // namespace Hela::RHI::D3D12
