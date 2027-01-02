#include "bhrv/d3d11_ring_renderer.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <d3dcompiler.h>
#include <wincodec.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace bhrv
{
    namespace
    {
        constexpr char VertexShaderSource[] = R"(
            struct VSInput
            {
                float4 position : POSITION;
                float2 uv : TEXCOORD0;
                float4 color : COLOR0;
            };

            struct VSOutput
            {
                float4 position : SV_POSITION;
                float2 uv : TEXCOORD0;
                float4 color : COLOR0;
            };

            VSOutput VSMain(VSInput input)
            {
                VSOutput output;
                output.position = input.position;
                output.uv = input.uv;
                output.color = input.color;
                return output;
            }
        )";

        constexpr char PixelShaderSource[] = R"(
            Texture2D ringTexture : register(t0);
            SamplerState ringSampler : register(s0);

            struct PSInput
            {
                float4 position : SV_POSITION;
                float2 uv : TEXCOORD0;
                float4 color : COLOR0;
            };

            float4 PSMain(PSInput input) : SV_TARGET
            {
                return ringTexture.Sample(ringSampler, input.uv) * input.color;
            }
        )";

        constexpr char OcclusionPixelShaderSource[] = R"(
            Texture2D ringTexture : register(t0);
            Texture2DMS<float> sceneDepth : register(t1);
            SamplerState ringSampler : register(s0);
            cbuffer DepthParameters : register(b0)
            {
                uint reversedDepth;
                float depthBias;
                uint2 padding;
            };
            struct PSInput
            {
                float4 position : SV_POSITION;
                float2 uv : TEXCOORD0;
                float4 color : COLOR0;
            };
            float4 PSMain(PSInput input) : SV_TARGET
            {
                uint width, height, samples;
                sceneDepth.GetDimensions(width, height, samples);
                uint2 pixel = uint2(input.position.xy);
                if (pixel.x >= width || pixel.y >= height || samples == 0)
                    discard;
                float sceneDepthValue = reversedDepth != 0 ? 0.0 : 1.0;
                [loop]
                for (uint sampleIndex = 0; sampleIndex < samples; ++sampleIndex)
                {
                    const float value = sceneDepth.Load(pixel, sampleIndex);
                    sceneDepthValue = reversedDepth != 0
                        ? max(sceneDepthValue, value)
                        : min(sceneDepthValue, value);
                }
                const float ringDepth = input.position.z;
                const bool visible = reversedDepth != 0
                    ? ringDepth + depthBias >= sceneDepthValue
                    : ringDepth <= sceneDepthValue + depthBias;
                if (!visible)
                    discard;
                return ringTexture.Sample(ringSampler, input.uv) * input.color;
            }
        )";

        std::mutex g_logMutex;
        std::unordered_set<std::string> g_loggedMessages;
        std::wstring g_logPath;

        void DebugMessage(const char* message) noexcept
        {
            std::lock_guard<std::mutex> lock(g_logMutex);
            if (!g_loggedMessages.insert(message).second)
                return;
            OutputDebugStringA(message);
            if (g_logPath.empty())
                return;
            HANDLE file = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA,
                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE)
                return;
            DWORD written = 0;
            const DWORD length = static_cast<DWORD>(std::strlen(message));
            WriteFile(file, message, length, &written, nullptr);
            CloseHandle(file);
        }

        void DebugStatsMessage(const char* message) noexcept
        {
            std::lock_guard<std::mutex> lock(g_logMutex);
            OutputDebugStringA(message);
            if (g_logPath.empty())
                return;
            HANDLE file = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA,
                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE)
                return;
            DWORD written = 0;
            const DWORD length = static_cast<DWORD>(std::strlen(message));
            WriteFile(file, message, length, &written, nullptr);
            CloseHandle(file);
        }

        void DebugHresult(const char* operation, HRESULT hr) noexcept
        {
            char line[256]{};
            sprintf_s(line, "BullyHealthRingV renderer: %s failed (HRESULT=0x%08lX).\\r\\n",
                operation, static_cast<unsigned long>(hr));
            DebugMessage(line);
        }

        template <typename Getter>
        void ScanBoundShaderResources(
            ID3D11DeviceContext* context,
            const char* stage,
            UINT targetWidth,
            UINT targetHeight,
            Getter getter,
            unsigned& candidateCount) noexcept
        {
            ID3D11ShaderResourceView* rawViews[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
            getter(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, rawViews);

            for (UINT slot = 0; slot < D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT; ++slot)
            {
                ComPtr<ID3D11ShaderResourceView> view;
                view.Attach(rawViews[slot]);
                if (!view)
                    continue;

                D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc{};
                view->GetDesc(&viewDesc);

                ComPtr<ID3D11Resource> resource;
                view->GetResource(&resource);
                ComPtr<ID3D11Texture2D> texture;
                if (!resource || FAILED(resource.As(&texture)))
                    continue;

                D3D11_TEXTURE2D_DESC textureDesc{};
                texture->GetDesc(&textureDesc);

                const bool depthFormat =
                    viewDesc.Format == DXGI_FORMAT_R24_UNORM_X8_TYPELESS ||
                    viewDesc.Format == DXGI_FORMAT_R32_FLOAT ||
                    viewDesc.Format == DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS ||
                    viewDesc.Format == DXGI_FORMAT_R16_UNORM ||
                    viewDesc.Format == DXGI_FORMAT_R16_FLOAT ||
                    viewDesc.Format == DXGI_FORMAT_R32_TYPELESS ||
                    viewDesc.Format == DXGI_FORMAT_R24G8_TYPELESS ||
                    viewDesc.Format == DXGI_FORMAT_R32G8X24_TYPELESS;
                const bool depthBindable =
                    (textureDesc.BindFlags & D3D11_BIND_DEPTH_STENCIL) != 0;
                const bool matchingSize =
                    (textureDesc.Width == targetWidth && textureDesc.Height == targetHeight) ||
                    (textureDesc.Width * 2 == targetWidth && textureDesc.Height * 2 == targetHeight) ||
                    (textureDesc.Width * 4 == targetWidth && textureDesc.Height * 4 == targetHeight);

                if (!depthFormat && !depthBindable &&
                    !(matchingSize && (viewDesc.Format == DXGI_FORMAT_R32_FLOAT ||
                                       viewDesc.Format == DXGI_FORMAT_R16_FLOAT)))
                    continue;

                ++candidateCount;
                if (candidateCount <= 16)
                {
                    char line[320]{};
                    sprintf_s(line,
                        "BullyHealthRingV renderer: depth SRV candidate stage=%s slot=%u resource=%p viewFormat=%u resourceFormat=%u size=%ux%u samples=%u bindFlags=0x%X.\\r\\n",
                        stage, slot, texture.Get(),
                        static_cast<unsigned>(viewDesc.Format),
                        static_cast<unsigned>(textureDesc.Format),
                        textureDesc.Width, textureDesc.Height,
                        textureDesc.SampleDesc.Count, textureDesc.BindFlags);
                    DebugStatsMessage(line);
                }
            }
        }

        ComPtr<ID3D11ShaderResourceView> FindMatchingMultisampledDepthSrv(
            ID3D11DeviceContext* context, UINT targetWidth, UINT targetHeight) noexcept
        {
            if (!context || targetWidth == 0 || targetHeight == 0)
                return {};
            const auto find = [&](auto getter) -> ComPtr<ID3D11ShaderResourceView>
            {
                ID3D11ShaderResourceView* rawViews[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
                getter(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, rawViews);
                for (UINT slot = 0; slot < D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT; ++slot)
                {
                    ComPtr<ID3D11ShaderResourceView> view;
                    view.Attach(rawViews[slot]);
                    if (!view) continue;
                    D3D11_SHADER_RESOURCE_VIEW_DESC vd{};
                    view->GetDesc(&vd);
                    if (vd.ViewDimension != D3D11_SRV_DIMENSION_TEXTURE2DMS ||
                        vd.Format != DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS)
                        continue;
                    ComPtr<ID3D11Resource> resource;
                    view->GetResource(&resource);
                    ComPtr<ID3D11Texture2D> texture;
                    if (!resource || FAILED(resource.As(&texture))) continue;
                    D3D11_TEXTURE2D_DESC td{};
                    texture->GetDesc(&td);
                    const UINT requiredFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
                    if (td.Width != targetWidth || td.Height != targetHeight ||
                        td.SampleDesc.Count <= 1 ||
                        td.Format != DXGI_FORMAT_R32G8X24_TYPELESS ||
                        (td.BindFlags & requiredFlags) != requiredFlags)
                        continue;
                    char line[256]{};
                    sprintf_s(line, "BullyHealthRingV renderer: validated matching MSAA scene-depth SRV %ux%u samples=%u stage candidate slot=%u.\\r\\n",
                        td.Width, td.Height, td.SampleDesc.Count, slot);
                    DebugMessage(line);
                    return view;
                }
                return {};
            };
            ComPtr<ID3D11ShaderResourceView> result;
            result = find([&](UINT first, UINT count, ID3D11ShaderResourceView** views)
                { context->PSGetShaderResources(first, count, views); });
            if (result) return result;
            result = find([&](UINT first, UINT count, ID3D11ShaderResourceView** views)
                { context->VSGetShaderResources(first, count, views); });
            if (result) return result;
            result = find([&](UINT first, UINT count, ID3D11ShaderResourceView** views)
                { context->CSGetShaderResources(first, count, views); });
            return result;
        }

        void DiagnoseBoundDepthShaderResources(
            ID3D11DeviceContext* context,
            UINT targetWidth,
            UINT targetHeight) noexcept
        {
            if (!context)
                return;

            unsigned candidates = 0;
            ScanBoundShaderResources(context, "VS", targetWidth, targetHeight,
                [context](UINT first, UINT count, ID3D11ShaderResourceView** views)
                { context->VSGetShaderResources(first, count, views); }, candidates);
            ScanBoundShaderResources(context, "PS", targetWidth, targetHeight,
                [context](UINT first, UINT count, ID3D11ShaderResourceView** views)
                { context->PSGetShaderResources(first, count, views); }, candidates);
            ScanBoundShaderResources(context, "GS", targetWidth, targetHeight,
                [context](UINT first, UINT count, ID3D11ShaderResourceView** views)
                { context->GSGetShaderResources(first, count, views); }, candidates);
            ScanBoundShaderResources(context, "HS", targetWidth, targetHeight,
                [context](UINT first, UINT count, ID3D11ShaderResourceView** views)
                { context->HSGetShaderResources(first, count, views); }, candidates);
            ScanBoundShaderResources(context, "DS", targetWidth, targetHeight,
                [context](UINT first, UINT count, ID3D11ShaderResourceView** views)
                { context->DSGetShaderResources(first, count, views); }, candidates);
            ScanBoundShaderResources(context, "CS", targetWidth, targetHeight,
                [context](UINT first, UINT count, ID3D11ShaderResourceView** views)
                { context->CSGetShaderResources(first, count, views); }, candidates);

            char summary[192]{};
            sprintf_s(summary,
                "BullyHealthRingV renderer: bound shader-resource depth scan found %u candidate texture(s).\\r\\n",
                candidates);
            DebugStatsMessage(summary);
        }

        class PipelineStateGuard
        {
        public:
            explicit PipelineStateGuard(ID3D11DeviceContext* context)
                : m_context(context)
            {
                ID3D11RenderTargetView* renderTargets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
                context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,
                    renderTargets, m_depthView.GetAddressOf());
                for (UINT i = 0; i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i)
                    m_renderTargets[i].Attach(renderTargets[i]);
                context->RSGetViewports(&m_viewportCount, m_viewports);
                context->RSGetScissorRects(&m_scissorCount, m_scissors);

                context->IAGetInputLayout(m_layout.GetAddressOf());
                context->IAGetPrimitiveTopology(&m_topology);
                context->IAGetVertexBuffers(0, 1, m_vertexBuffer.GetAddressOf(),
                    &m_vertexStride, &m_vertexOffset);
                context->VSGetShader(m_vs.GetAddressOf(), nullptr, nullptr);
                context->PSGetShader(m_ps.GetAddressOf(), nullptr, nullptr);
                context->GSGetShader(m_gs.GetAddressOf(), nullptr, nullptr);
                context->HSGetShader(m_hs.GetAddressOf(), nullptr, nullptr);
                context->DSGetShader(m_ds.GetAddressOf(), nullptr, nullptr);
                context->PSGetShaderResources(0, 1, m_srv.GetAddressOf());
                context->PSGetShaderResources(1, 1, m_depthSrv.GetAddressOf());
                context->PSGetConstantBuffers(0, 1, m_depthParameters.GetAddressOf());
                context->PSGetSamplers(0, 1, m_sampler.GetAddressOf());
                context->OMGetBlendState(m_blend.GetAddressOf(), m_blendFactor, &m_sampleMask);
                context->OMGetDepthStencilState(m_depth.GetAddressOf(), &m_stencilRef);
                context->RSGetState(m_rasterizer.GetAddressOf());
            }

            ~PipelineStateGuard()
            {
                if (!m_context)
                    return;

                ID3D11RenderTargetView* renderTargets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
                for (UINT i = 0; i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i)
                    renderTargets[i] = m_renderTargets[i].Get();
                m_context->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,
                    renderTargets, m_depthView.Get());
                m_context->RSSetViewports(m_viewportCount, m_viewports);
                m_context->RSSetScissorRects(m_scissorCount, m_scissors);

                m_context->IASetInputLayout(m_layout.Get());
                m_context->IASetPrimitiveTopology(m_topology);
                ID3D11Buffer* vb = m_vertexBuffer.Get();
                m_context->IASetVertexBuffers(0, 1, &vb, &m_vertexStride, &m_vertexOffset);
                m_context->VSSetShader(m_vs.Get(), nullptr, 0);
                m_context->PSSetShader(m_ps.Get(), nullptr, 0);
                m_context->GSSetShader(m_gs.Get(), nullptr, 0);
                m_context->HSSetShader(m_hs.Get(), nullptr, 0);
                m_context->DSSetShader(m_ds.Get(), nullptr, 0);
                ID3D11ShaderResourceView* srv = m_srv.Get();
                m_context->PSSetShaderResources(0, 1, &srv);
                ID3D11ShaderResourceView* depthSrv = m_depthSrv.Get();
                m_context->PSSetShaderResources(1, 1, &depthSrv);
                ID3D11Buffer* depthParameters = m_depthParameters.Get();
                m_context->PSSetConstantBuffers(0, 1, &depthParameters);
                ID3D11SamplerState* sampler = m_sampler.Get();
                m_context->PSSetSamplers(0, 1, &sampler);
                m_context->OMSetBlendState(m_blend.Get(), m_blendFactor, m_sampleMask);
                m_context->OMSetDepthStencilState(m_depth.Get(), m_stencilRef);
                m_context->RSSetState(m_rasterizer.Get());
            }

            PipelineStateGuard(const PipelineStateGuard&) = delete;
            PipelineStateGuard& operator=(const PipelineStateGuard&) = delete;

        private:
            ID3D11DeviceContext* m_context{};
            ComPtr<ID3D11RenderTargetView> m_renderTargets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT];
            ComPtr<ID3D11DepthStencilView> m_depthView;
            D3D11_VIEWPORT m_viewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
            RECT m_scissors[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
            UINT m_viewportCount{ D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE };
            UINT m_scissorCount{ D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE };
            ComPtr<ID3D11InputLayout> m_layout;
            ComPtr<ID3D11Buffer> m_vertexBuffer;
            ComPtr<ID3D11VertexShader> m_vs;
            ComPtr<ID3D11PixelShader> m_ps;
            ComPtr<ID3D11GeometryShader> m_gs;
            ComPtr<ID3D11HullShader> m_hs;
            ComPtr<ID3D11DomainShader> m_ds;
            ComPtr<ID3D11ShaderResourceView> m_srv;
            ComPtr<ID3D11ShaderResourceView> m_depthSrv;
            ComPtr<ID3D11Buffer> m_depthParameters;
            ComPtr<ID3D11SamplerState> m_sampler;
            ComPtr<ID3D11BlendState> m_blend;
            ComPtr<ID3D11DepthStencilState> m_depth;
            ComPtr<ID3D11RasterizerState> m_rasterizer;
            D3D11_PRIMITIVE_TOPOLOGY m_topology{ D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED };
            UINT m_vertexStride{};
            UINT m_vertexOffset{};
            FLOAT m_blendFactor[4]{};
            UINT m_sampleMask{ 0xffffffff };
            UINT m_stencilRef{};
        };
    }

    void D3D11RingRenderer::SetLogPath(std::wstring logPath)
    {
        std::lock_guard<std::mutex> lock(g_logMutex);
        g_logPath = std::move(logPath);
    }

    void D3D11RingRenderer::SetTexturePaths(
        std::wstring backgroundPath, std::wstring foregroundPath)
    {
        std::lock_guard<std::mutex> lock(m_pathMutex);
        m_backgroundPath = std::move(backgroundPath);
        m_foregroundPath = std::move(foregroundPath);
        m_resourcesReady.store(false, std::memory_order_relaxed);
    }

    void D3D11RingRenderer::PublishFrame(
        std::vector<D3D11RingDrawCommand>&& commands)
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_pendingFrame = std::move(commands);
        m_hasPendingFrame = true;
    }

    bool D3D11RingRenderer::UsesReversedDepth() const noexcept
    {
        return m_reversedDepth.load(std::memory_order_relaxed);
    }

    bool D3D11RingRenderer::CreateTextureFromPng(
        const std::wstring& path,
        ComPtr<ID3D11ShaderResourceView>& output)
    {
        const HRESULT comResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(comResult) && comResult != RPC_E_CHANGED_MODE)
            return false;

        ComPtr<IWICImagingFactory> factory;
        HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr,
            CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
        if (FAILED(hr))
            return false;

        ComPtr<IWICBitmapDecoder> decoder;
        hr = factory->CreateDecoderFromFilename(path.c_str(), nullptr,
            GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder);
        if (FAILED(hr))
            return false;

        ComPtr<IWICBitmapFrameDecode> frame;
        hr = decoder->GetFrame(0, &frame);
        if (FAILED(hr))
            return false;

        UINT width = 0;
        UINT height = 0;
        hr = frame->GetSize(&width, &height);
        if (FAILED(hr) || width == 0 || height == 0 ||
            width > (std::numeric_limits<UINT>::max() / 4))
            return false;

        const std::uint64_t byteCount =
            static_cast<std::uint64_t>(width) * height * 4;
        if (byteCount > std::numeric_limits<UINT>::max())
            return false;

        ComPtr<IWICFormatConverter> converter;
        hr = factory->CreateFormatConverter(&converter);
        if (FAILED(hr))
            return false;

        hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
            WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom);
        if (FAILED(hr))
            return false;

        std::vector<std::uint8_t> pixels(static_cast<std::size_t>(byteCount));
        hr = converter->CopyPixels(nullptr, width * 4,
            static_cast<UINT>(pixels.size()), pixels.data());
        if (FAILED(hr))
            return false;

        D3D11_TEXTURE2D_DESC textureDesc{};
        textureDesc.Width = width;
        textureDesc.Height = height;
        textureDesc.MipLevels = 1;
        textureDesc.ArraySize = 1;
        textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        textureDesc.SampleDesc.Count = 1;
        textureDesc.Usage = D3D11_USAGE_DEFAULT;
        textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA initialData{};
        initialData.pSysMem = pixels.data();
        initialData.SysMemPitch = width * 4;

        ComPtr<ID3D11Texture2D> texture;
        hr = m_device->CreateTexture2D(&textureDesc, &initialData, &texture);
        if (FAILED(hr))
            return false;

        hr = m_device->CreateShaderResourceView(texture.Get(), nullptr, &output);
        return SUCCEEDED(hr);
    }

    bool D3D11RingRenderer::CreatePipeline()
    {
        ComPtr<ID3DBlob> vertexCode;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3DCompile(VertexShaderSource, sizeof(VertexShaderSource) - 1,
            nullptr, nullptr, nullptr, "VSMain", "vs_4_0",
            D3DCOMPILE_ENABLE_STRICTNESS, 0, &vertexCode, &errors);
        if (FAILED(hr))
        {
            if (errors)
                DebugMessage(static_cast<const char*>(errors->GetBufferPointer()));
            return false;
        }

        ComPtr<ID3DBlob> pixelCode;
        errors.Reset();
        hr = D3DCompile(PixelShaderSource, sizeof(PixelShaderSource) - 1,
            nullptr, nullptr, nullptr, "PSMain", "ps_4_0",
            D3DCOMPILE_ENABLE_STRICTNESS, 0, &pixelCode, &errors);
        if (FAILED(hr))
        {
            if (errors)
                DebugMessage(static_cast<const char*>(errors->GetBufferPointer()));
            return false;
        }

        hr = m_device->CreateVertexShader(vertexCode->GetBufferPointer(),
            vertexCode->GetBufferSize(), nullptr, &m_vertexShader);
        if (FAILED(hr))
            return false;

        hr = m_device->CreatePixelShader(pixelCode->GetBufferPointer(),
            pixelCode->GetBufferSize(), nullptr, &m_pixelShader);
        if (FAILED(hr))
            return false;

        ComPtr<ID3DBlob> occlusionCode;
        errors.Reset();
        hr = D3DCompile(OcclusionPixelShaderSource, sizeof(OcclusionPixelShaderSource) - 1,
            nullptr, nullptr, nullptr, "PSMain", "ps_5_0",
            D3DCOMPILE_ENABLE_STRICTNESS, 0, &occlusionCode, &errors);
        if (FAILED(hr))
        {
            if (errors) DebugMessage(static_cast<const char*>(errors->GetBufferPointer()));
            return false;
        }
        hr = m_device->CreatePixelShader(occlusionCode->GetBufferPointer(),
            occlusionCode->GetBufferSize(), nullptr, &m_occlusionPixelShader);
        if (FAILED(hr)) return false;

        D3D11_BUFFER_DESC depthParametersDesc{};
        depthParametersDesc.ByteWidth = 16;
        depthParametersDesc.Usage = D3D11_USAGE_DEFAULT;
        depthParametersDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        hr = m_device->CreateBuffer(&depthParametersDesc, nullptr, &m_depthParametersBuffer);
        if (FAILED(hr)) return false;

        const D3D11_INPUT_ELEMENT_DESC elements[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0,
                D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 16,
                D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 24,
                D3D11_INPUT_PER_VERTEX_DATA, 0 }
        };
        hr = m_device->CreateInputLayout(elements, ARRAYSIZE(elements),
            vertexCode->GetBufferPointer(), vertexCode->GetBufferSize(), &m_inputLayout);
        if (FAILED(hr))
            return false;

        D3D11_SAMPLER_DESC samplerDesc{};
        samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
        hr = m_device->CreateSamplerState(&samplerDesc, &m_sampler);
        if (FAILED(hr))
            return false;

        D3D11_BLEND_DESC blendDesc{};
        auto& blend = blendDesc.RenderTarget[0];
        blend.BlendEnable = TRUE;
        blend.SrcBlend = D3D11_BLEND_SRC_ALPHA;
        blend.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        blend.BlendOp = D3D11_BLEND_OP_ADD;
        blend.SrcBlendAlpha = D3D11_BLEND_ONE;
        blend.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        blend.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        blend.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        hr = m_device->CreateBlendState(&blendDesc, &m_blendState);
        if (FAILED(hr))
            return false;

        D3D11_RASTERIZER_DESC rasterDesc{};
        rasterDesc.FillMode = D3D11_FILL_SOLID;
        rasterDesc.CullMode = D3D11_CULL_NONE;
        rasterDesc.DepthClipEnable = TRUE;
        rasterDesc.MultisampleEnable = TRUE;
        hr = m_device->CreateRasterizerState(&rasterDesc, &m_rasterizerState);
        return SUCCEEDED(hr);
    }

    bool D3D11RingRenderer::EnsureVertexBuffer(std::size_t vertexCount)
    {
        if (vertexCount <= m_vertexCapacity && m_vertexBuffer)
            return true;

        const std::size_t capacity = std::max<std::size_t>(vertexCount, 4096);
        if (capacity > (std::numeric_limits<UINT>::max() / sizeof(D3D11RingVertex)))
            return false;

        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = static_cast<UINT>(capacity * sizeof(D3D11RingVertex));
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

        ComPtr<ID3D11Buffer> buffer;
        const HRESULT hr = m_device->CreateBuffer(&desc, nullptr, &buffer);
        if (FAILED(hr))
            return false;

        m_vertexBuffer = std::move(buffer);
        m_vertexCapacity = capacity;
        return true;
    }

    bool D3D11RingRenderer::EnsureResources(IDXGISwapChain* swapChain)
    {
        if (!swapChain)
            return false;

        ComPtr<ID3D11Device> device;
        HRESULT hr = swapChain->GetDevice(IID_PPV_ARGS(&device));
        if (FAILED(hr))
        {
            DebugHresult("IDXGISwapChain::GetDevice", hr);
            return false;
        }

        if (m_device.Get() == device.Get() && m_resourcesReady.load(std::memory_order_relaxed))
            return true;

        m_device = std::move(device);
        m_context.Reset();
        m_device->GetImmediateContext(&m_context);

        std::wstring backgroundPath;
        std::wstring foregroundPath;
        {
            std::lock_guard<std::mutex> lock(m_pathMutex);
            backgroundPath = m_backgroundPath;
            foregroundPath = m_foregroundPath;
        }
        if (backgroundPath.empty() || foregroundPath.empty())
        {
            DebugMessage("BullyHealthRingV renderer: texture paths are empty.\\r\\n");
            return false;
        }

        m_backgroundTexture.Reset();
        m_foregroundTexture.Reset();
        m_vertexBuffer.Reset();
        m_vertexCapacity = 0;

        if (!CreateTextureFromPng(backgroundPath, m_backgroundTexture) ||
            !CreateTextureFromPng(foregroundPath, m_foregroundTexture) ||
            !CreatePipeline())
        {
            DebugMessage("BullyHealthRingV: failed to initialise Direct3D 11 ring resources.\n");
            m_resourcesReady = false;
            return false;
        }

        DebugMessage("BullyHealthRingV renderer: D3D11 device, PNG textures, shaders, input layout, blend/depth/rasterizer states initialised successfully.\\r\\n");
        m_resourcesReady.store(true, std::memory_order_relaxed);
        return true;
    }

    void D3D11RingRenderer::Shutdown() noexcept
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_pendingFrame.clear();
        m_currentFrame.clear();
        m_hasPendingFrame = false;
    }

    void D3D11RingRenderer::OnPresent(void* swapChain)
    {
        auto* chain = static_cast<IDXGISwapChain*>(swapChain);
        if (!EnsureResources(chain))
            return;

        {
            std::lock_guard<std::mutex> lock(m_frameMutex);
            if (m_hasPendingFrame)
            {
                m_currentFrame.swap(m_pendingFrame);
                m_pendingFrame.clear();
                m_hasPendingFrame = false;
            }
        }
        DrawFrame();
    }

    void D3D11RingRenderer::DrawFrame()
    {
        if (!m_context || !m_resourcesReady.load(std::memory_order_relaxed) || m_currentFrame.empty())
            return;

        ComPtr<ID3D11RenderTargetView> renderTarget;
        ComPtr<ID3D11DepthStencilView> depthView;
        m_context->OMGetRenderTargets(1, &renderTarget, &depthView);
        if (!renderTarget)
        {
            DebugMessage("BullyHealthRingV renderer: no D3D11 render target was bound at Present.\\r\\n");
            return;
        }
        D3D11_TEXTURE2D_DESC targetDesc{};
        ComPtr<ID3D11Resource> targetResource;
        renderTarget->GetResource(&targetResource);
        ComPtr<ID3D11Texture2D> targetTexture;
        if (!targetResource || FAILED(targetResource.As(&targetTexture)))
        {
            DebugMessage("BullyHealthRingV renderer: bound render target is not a D3D11 texture; skipping frame.\\r\\n");
            return;
        }
        targetTexture->GetDesc(&targetDesc);
        static bool loggedPresentTarget = false;
        if (!loggedPresentTarget)
        {
            char line[192]{};
            sprintf_s(line, "BullyHealthRingV renderer: Present target %ux%u format=%u samples=%u.\\r\\n",
                targetDesc.Width, targetDesc.Height,
                static_cast<unsigned>(targetDesc.Format), targetDesc.SampleDesc.Count);
            DebugMessage(line);
            loggedPresentTarget = true;
        }
        ComPtr<ID3D11ShaderResourceView> sceneDepthSrv;
        if (!depthView)
        {
            sceneDepthSrv = FindMatchingMultisampledDepthSrv(
                m_context.Get(), targetDesc.Width, targetDesc.Height);
            if (!sceneDepthSrv)
            {
                static unsigned noDepthScanFrames = 0;
                if ((noDepthScanFrames++ % 300) == 0)
                    DiagnoseBoundDepthShaderResources(m_context.Get(), targetDesc.Width, targetDesc.Height);
                DebugMessage("BullyHealthRingV renderer: no matching validated scene depth SRV is available; skipping frame.\\r\\n");
                return;
            }
        }
        const bool supportedFormat =
            targetDesc.Format == DXGI_FORMAT_R8G8B8A8_UNORM ||
            targetDesc.Format == DXGI_FORMAT_B8G8R8A8_UNORM ||
            targetDesc.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
            targetDesc.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
        if (targetDesc.Width == 0 || targetDesc.Height == 0 ||
            targetDesc.SampleDesc.Count == 0 || !supportedFormat)
        {
            DebugMessage("BullyHealthRingV renderer: unsupported or empty render-target description; skipping frame.\\r\\n");
            return;
        }

        UINT viewportCount = 0;
        m_context->RSGetViewports(&viewportCount, nullptr);
        if (viewportCount != 1)
        {
            DebugMessage("BullyHealthRingV renderer: expected exactly one active D3D11 viewport; skipping frame.\\r\\n");
            return;
        }
        D3D11_VIEWPORT viewport{};
        UINT requestedViewportCount = 1;
        m_context->RSGetViewports(&requestedViewportCount, &viewport);
        const float viewportRight = viewport.TopLeftX + viewport.Width;
        const float viewportBottom = viewport.TopLeftY + viewport.Height;
        if (!std::isfinite(viewport.TopLeftX) || !std::isfinite(viewport.TopLeftY) ||
            !std::isfinite(viewport.Width) || !std::isfinite(viewport.Height) ||
            viewport.TopLeftX < 0.0f || viewport.TopLeftY < 0.0f ||
            viewport.Width <= 0.0f || viewport.Height <= 0.0f ||
            viewportRight > static_cast<float>(targetDesc.Width) + 0.5f ||
            viewportBottom > static_cast<float>(targetDesc.Height) + 0.5f)
        {
            DebugMessage("BullyHealthRingV renderer: active viewport is invalid or outside the render target; skipping frame.\\r\\n");
            return;
        }

        ComPtr<ID3D11DepthStencilState> previousDepth;
        UINT stencilRef = 0;
        m_context->OMGetDepthStencilState(&previousDepth, &stencilRef);

        D3D11_DEPTH_STENCIL_DESC previousDepthDesc{};
        if (previousDepth)
            previousDepth->GetDesc(&previousDepthDesc);

        const D3D11_COMPARISON_FUNC observedDepthFunction =
            previousDepth ? previousDepthDesc.DepthFunc : D3D11_COMPARISON_LESS_EQUAL;
        const bool reversed =
            observedDepthFunction == D3D11_COMPARISON_GREATER ||
            observedDepthFunction == D3D11_COMPARISON_GREATER_EQUAL;
        const bool comparableDepthFunction =
            observedDepthFunction == D3D11_COMPARISON_LESS ||
            observedDepthFunction == D3D11_COMPARISON_LESS_EQUAL ||
            observedDepthFunction == D3D11_COMPARISON_GREATER ||
            observedDepthFunction == D3D11_COMPARISON_GREATER_EQUAL;
        m_reversedDepth.store(reversed, std::memory_order_relaxed);

        // Present callbacks can inherit a UI/post-processing depth state.
        // EQUAL, NEVER, ALWAYS and NOT_EQUAL are not suitable for projected
        // world geometry and can make every ring fragment fail. Preserve the
        // game's normal/reversed comparison only when it is a depth ordering.
        if (sceneDepthSrv && !comparableDepthFunction)
        {
            DebugMessage("BullyHealthRingV renderer: scene depth SRV found, but the active depth convention cannot be validated; skipping frame.\\r\\n");
            return;
        }
        const D3D11_COMPARISON_FUNC depthFunction = comparableDepthFunction
            ? observedDepthFunction
            : (reversed ? D3D11_COMPARISON_GREATER_EQUAL
                        : D3D11_COMPARISON_LESS_EQUAL);
        if (!comparableDepthFunction)
            DebugMessage("BullyHealthRingV renderer: inherited depth comparison is not suitable for world rings; using a depth-order comparison instead.\\r\\n");

        const bool depthEnabled = depthView != nullptr;
        if (!m_depthState || m_depthFunction != depthFunction ||
            m_depthEnabled != depthEnabled)
        {
            D3D11_DEPTH_STENCIL_DESC depthDesc{};
            // The pass is only allowed to run with a valid scene depth view.
            depthDesc.DepthEnable = depthView != nullptr;
            depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
            depthDesc.DepthFunc = depthFunction;
            const HRESULT hr = m_device->CreateDepthStencilState(
                &depthDesc, &m_depthState);
            if (FAILED(hr))
            {
                DebugHresult("CreateDepthStencilState", hr);
                return;
            }
            m_depthFunction = depthFunction;
            m_depthEnabled = depthEnabled;
        }

        PipelineStateGuard stateGuard(m_context.Get());

        m_context->IASetInputLayout(m_inputLayout.Get());
        m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
        m_context->PSSetShader(sceneDepthSrv ? m_occlusionPixelShader.Get() : m_pixelShader.Get(), nullptr, 0);
        m_context->GSSetShader(nullptr, nullptr, 0);
        m_context->HSSetShader(nullptr, nullptr, 0);
        m_context->DSSetShader(nullptr, nullptr, 0);
        m_context->OMSetBlendState(m_blendState.Get(), nullptr, 0xffffffff);
        m_context->OMSetDepthStencilState(m_depthState.Get(), stencilRef);
        m_context->RSSetState(m_rasterizerState.Get());
        ID3D11SamplerState* sampler = m_sampler.Get();
        m_context->PSSetSamplers(0, 1, &sampler);
        if (sceneDepthSrv)
        {
            struct DepthParameters { UINT reversed; float bias; UINT padding[2]; };
            const DepthParameters parameters{
                m_reversedDepth.load(std::memory_order_relaxed) ? 1U : 0U,
                0.00025f, { 0U, 0U } };
            m_context->UpdateSubresource(m_depthParametersBuffer.Get(), 0, nullptr,
                &parameters, 0, 0);
            ID3D11ShaderResourceView* depthResource = sceneDepthSrv.Get();
            m_context->PSSetShaderResources(1, 1, &depthResource);
            ID3D11Buffer* depthBuffer = m_depthParametersBuffer.Get();
            m_context->PSSetConstantBuffers(0, 1, &depthBuffer);
        }

        // Bind the exact target and viewport selected for this Present pass.
        // The guard restores every output target and rasterizer rectangle after drawing.
        ID3D11RenderTargetView* activeTarget = renderTarget.Get();
        m_context->OMSetRenderTargets(1, &activeTarget, depthView.Get());
        m_context->RSSetViewports(1, &viewport);

        static std::uint64_t diagnosticDrawFrames = 0;
        ++diagnosticDrawFrames;
        if (diagnosticDrawFrames == 1 || diagnosticDrawFrames % 300 == 0)
        {
            std::size_t commandCount = 0;
            std::size_t vertexCount = 0;
            std::size_t inClipCount = 0;
            double minX = std::numeric_limits<double>::max();
            double minY = std::numeric_limits<double>::max();
            double maxX = -std::numeric_limits<double>::max();
            double maxY = -std::numeric_limits<double>::max();
            for (const auto& item : m_currentFrame)
            {
                if (item.vertices.empty())
                    continue;
                ++commandCount;
                vertexCount += item.vertices.size();
                for (const auto& vertex : item.vertices)
                {
                    if (vertex.w <= 0.0f)
                        continue;
                    const double x = vertex.x / vertex.w;
                    const double y = vertex.y / vertex.w;
                    minX = (std::min)(minX, x);
                    minY = (std::min)(minY, y);
                    maxX = (std::max)(maxX, x);
                    maxY = (std::max)(maxY, y);
                    if (x >= -1.0 && x <= 1.0 && y >= -1.0 && y <= 1.0)
                        ++inClipCount;
                }
            }
            char line[512]{};
            if (vertexCount != 0)
                sprintf_s(line, "BullyHealthRingV renderer stats: commands=%zu vertices=%zu verticesInsideClip=%zu ndcBounds=[%.3f,%.3f]-[%.3f,%.3f] viewport=%.0fx%.0f target=%ux%u depthView=%s depthEnabled=%s\\r\\n",
                    commandCount, vertexCount, inClipCount, minX, minY, maxX, maxY,
                    viewport.Width, viewport.Height, targetDesc.Width, targetDesc.Height,
                    depthView ? "yes" : "no", depthEnabled ? "yes" : "no");
            else
                sprintf_s(line, "BullyHealthRingV renderer stats: commands=0 vertices=0 viewport=%.0fx%.0f target=%ux%u\\r\\n",
                    viewport.Width, viewport.Height, targetDesc.Width, targetDesc.Height);
            DebugStatsMessage(line);
        }

        for (const auto& command : m_currentFrame)
        {
            if (command.vertices.empty() ||
                !EnsureVertexBuffer(command.vertices.size()))
                continue;

            D3D11_MAPPED_SUBRESOURCE mapped{};
            const HRESULT mapResult = m_context->Map(m_vertexBuffer.Get(), 0,
                D3D11_MAP_WRITE_DISCARD, 0, &mapped);
            if (FAILED(mapResult))
            {
                DebugHresult("ID3D11DeviceContext::Map", mapResult);
                continue;
            }

            const std::size_t bytes =
                command.vertices.size() * sizeof(D3D11RingVertex);
            std::memcpy(mapped.pData, command.vertices.data(), bytes);
            m_context->Unmap(m_vertexBuffer.Get(), 0);

            const UINT stride = sizeof(D3D11RingVertex);
            const UINT offset = 0;
            ID3D11Buffer* vertexBuffer = m_vertexBuffer.Get();
            m_context->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);

            ID3D11ShaderResourceView* texture = command.foreground
                ? m_foregroundTexture.Get() : m_backgroundTexture.Get();
            m_context->PSSetShaderResources(0, 1, &texture);
            m_context->Draw(static_cast<UINT>(command.vertices.size()), 0);
        }
    }
}
