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
#include <memory>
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

        std::mutex g_logMutex;
        std::unordered_set<std::string> g_loggedMessages;
        std::wstring g_logPath;

        // GTA releases its scene depth view before Script Hook V's Present
        // callback. Track matching output-merger bindings while the game
        // renders, then reuse the scene DSV for this final world-space pass.
        using OMSetRenderTargetsFn = void(STDMETHODCALLTYPE*)(
            ID3D11DeviceContext*, UINT, ID3D11RenderTargetView* const*,
            ID3D11DepthStencilView*);
        constexpr std::size_t OmSetRenderTargetsVtableIndex = 33;
        constexpr std::size_t DeviceContextVtableSize = 115;

        struct ContextHookState
        {
            std::mutex mutex;
            ID3D11DeviceContext* context{};
            void** originalVtable{};
            std::unique_ptr<void*[]> hookedVtable;
            OMSetRenderTargetsFn originalOmSetRenderTargets{};
            ComPtr<ID3D11DepthStencilView> sceneDepthView;
            UINT width{};
            UINT height{};
            UINT sampleCount{};
            bool loggedSceneDepthCapture{};
        };

        ContextHookState g_contextHook;

        void DebugMessage(const char* message) noexcept;

        void RestoreContextHookLocked() noexcept
        {
            if (g_contextHook.context && g_contextHook.hookedVtable)
            {
                auto** objectVtable =
                    reinterpret_cast<void***>(g_contextHook.context);
                if (objectVtable &&
                    *objectVtable == g_contextHook.hookedVtable.get())
                    *objectVtable = g_contextHook.originalVtable;
            }

            g_contextHook.sceneDepthView.Reset();
            g_contextHook.context = nullptr;
            g_contextHook.originalVtable = nullptr;
            g_contextHook.originalOmSetRenderTargets = nullptr;
            g_contextHook.hookedVtable.reset();
            g_contextHook.width = 0;
            g_contextHook.height = 0;
            g_contextHook.sampleCount = 0;
            g_contextHook.loggedSceneDepthCapture = false;
        }

        void UninstallContextHook() noexcept
        {
            std::lock_guard<std::mutex> lock(g_contextHook.mutex);
            RestoreContextHookLocked();
        }

        void STDMETHODCALLTYPE HookOmSetRenderTargets(
            ID3D11DeviceContext* context,
            UINT renderTargetCount,
            ID3D11RenderTargetView* const* renderTargets,
            ID3D11DepthStencilView* depthView)
        {
            OMSetRenderTargetsFn original{};
            {
                std::lock_guard<std::mutex> lock(g_contextHook.mutex);
                if (context == g_contextHook.context)
                    original = g_contextHook.originalOmSetRenderTargets;
                else
                {
                    // Shutdown/device replacement restores the original
                    // vtable while holding this same lock. If this callback
                    // was already entered, the object's current table is now
                    // safe to use as the original dispatch target.
                    auto** objectVtable = reinterpret_cast<void***>(context);
                    if (objectVtable && *objectVtable)
                        original = reinterpret_cast<OMSetRenderTargetsFn>(
                            (*objectVtable)[OmSetRenderTargetsVtableIndex]);
                }
            }
            if (original)
                original(context, renderTargetCount, renderTargets, depthView);
            else
                return;

            if (!depthView || renderTargetCount == 0 || !renderTargets ||
                !renderTargets[0])
                return;

            ComPtr<ID3D11Resource> targetResource;
            ComPtr<ID3D11Resource> depthResource;
            renderTargets[0]->GetResource(&targetResource);
            depthView->GetResource(&depthResource);
            ComPtr<ID3D11Texture2D> targetTexture;
            ComPtr<ID3D11Texture2D> depthTexture;
            if (!targetResource || !depthResource ||
                FAILED(targetResource.As(&targetTexture)) ||
                FAILED(depthResource.As(&depthTexture)))
                return;

            D3D11_TEXTURE2D_DESC targetDesc{};
            D3D11_TEXTURE2D_DESC depthDesc{};
            targetTexture->GetDesc(&targetDesc);
            depthTexture->GetDesc(&depthDesc);
            if (targetDesc.Width == 0 || targetDesc.Height == 0 ||
                targetDesc.Width != depthDesc.Width ||
                targetDesc.Height != depthDesc.Height ||
                targetDesc.SampleDesc.Count != depthDesc.SampleDesc.Count)
                return;

            bool firstCapture = false;
            {
                std::lock_guard<std::mutex> lock(g_contextHook.mutex);
                if (context != g_contextHook.context)
                    return;
                firstCapture = !g_contextHook.loggedSceneDepthCapture;
                g_contextHook.loggedSceneDepthCapture = true;
                g_contextHook.sceneDepthView = depthView;
                g_contextHook.width = depthDesc.Width;
                g_contextHook.height = depthDesc.Height;
                g_contextHook.sampleCount = depthDesc.SampleDesc.Count;
            }
            if (firstCapture)
                DebugMessage("BullyHealthRingV renderer: captured a scene depth view matching the active GTA render target.\\r\\n");
        }

        bool InstallContextHook(ID3D11DeviceContext* context)
        {
            if (!context)
                return false;

            std::lock_guard<std::mutex> lock(g_contextHook.mutex);
            if (g_contextHook.context == context && g_contextHook.hookedVtable)
                return true;

            // The renderer uninstalls the previous hook before releasing its
            // old immediate context. Keep the defensive restore here too.
            RestoreContextHookLocked();

            auto** objectVtable = reinterpret_cast<void***>(context);
            void** originalVtable = objectVtable ? *objectVtable : nullptr;
            if (!originalVtable)
                return false;

            auto hookedVtable =
                std::make_unique<void*[]>(DeviceContextVtableSize);
            std::copy_n(originalVtable, DeviceContextVtableSize,
                hookedVtable.get());
            const auto original =
                reinterpret_cast<OMSetRenderTargetsFn>(
                    originalVtable[OmSetRenderTargetsVtableIndex]);
            if (!original)
                return false;

            hookedVtable[OmSetRenderTargetsVtableIndex] =
                reinterpret_cast<void*>(&HookOmSetRenderTargets);
            g_contextHook.context = context;
            g_contextHook.originalVtable = originalVtable;
            g_contextHook.originalOmSetRenderTargets = original;
            g_contextHook.hookedVtable = std::move(hookedVtable);
            *objectVtable = g_contextHook.hookedVtable.get();
            DebugMessage("BullyHealthRingV renderer: installed D3D11 scene-depth tracking hook.\\r\\n");
            return true;
        }

        ComPtr<ID3D11DepthStencilView> GetTrackedDepthView(
            UINT width, UINT height, UINT sampleCount)
        {
            std::lock_guard<std::mutex> lock(g_contextHook.mutex);
            if (!g_contextHook.sceneDepthView ||
                g_contextHook.width != width ||
                g_contextHook.height != height ||
                g_contextHook.sampleCount != sampleCount)
                return {};
            return g_contextHook.sceneDepthView;
        }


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

        // Restore the old context's vtable before releasing our last COM
        // reference; otherwise a device reset could leave a dangling shadow
        // vtable installed on a context still owned by the game.
        UninstallContextHook();
        m_device = std::move(device);
        m_context.Reset();
        m_device->GetImmediateContext(&m_context);
        if (!InstallContextHook(m_context.Get()))
            DebugMessage("BullyHealthRingV renderer: unable to install D3D11 scene-depth tracking hook.\\r\\n");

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
        // Called before the ASI is unloaded so no game-owned D3D context keeps
        // a vtable entry pointing into an unloaded module.
        UninstallContextHook();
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
        if (!depthView)
        {
            depthView = GetTrackedDepthView(
                targetDesc.Width, targetDesc.Height,
                targetDesc.SampleDesc.Count);
            if (depthView)
                DebugMessage("BullyHealthRingV renderer: recovered matching scene depth view tracked during GTA V rendering.\\r\\n");
        }
        if (!depthView)
        {
            DebugMessage("BullyHealthRingV renderer: no matching scene depth view is available; skipping frame to avoid drawing through characters.\\r\\n");
            return;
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
            depthDesc.DepthEnable = TRUE;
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
        m_context->PSSetShader(m_pixelShader.Get(), nullptr, 0);
        m_context->GSSetShader(nullptr, nullptr, 0);
        m_context->HSSetShader(nullptr, nullptr, 0);
        m_context->DSSetShader(nullptr, nullptr, 0);
        m_context->OMSetBlendState(m_blendState.Get(), nullptr, 0xffffffff);
        m_context->OMSetDepthStencilState(m_depthState.Get(), stencilRef);
        m_context->RSSetState(m_rasterizerState.Get());
        ID3D11SamplerState* sampler = m_sampler.Get();
        m_context->PSSetSamplers(0, 1, &sampler);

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
