#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

namespace bhrv
{
    struct D3D11RingVertex
    {
        float x{}, y{}, depth{}, w{ 1.0f };
        float u{}, v{};
        float r{}, g{}, b{}, a{};
    };

    struct D3D11RingDrawCommand
    {
        bool foreground{ false };
        std::vector<D3D11RingVertex> vertices;
    };

    // The script thread publishes projected world-space triangles. The
    // Direct3D Present callback consumes them without invoking game natives.
    class D3D11RingRenderer
    {
    public:
        void SetTexturePaths(std::wstring backgroundPath, std::wstring foregroundPath);
        void SetLogPath(std::wstring logPath);
        void PublishFrame(std::vector<D3D11RingDrawCommand>&& commands);
        void OnPresent(void* swapChain);
        void Shutdown() noexcept;
        bool UsesReversedDepth() const noexcept;

    private:
        bool EnsureResources(IDXGISwapChain* swapChain);
        bool CreateTextureFromPng(const std::wstring& path,
            Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>& output);
        bool CreatePipeline();
        bool EnsureVertexBuffer(std::size_t vertexCount);
        void DrawFrame();

        std::mutex m_frameMutex;
        std::vector<D3D11RingDrawCommand> m_pendingFrame;
        std::vector<D3D11RingDrawCommand> m_currentFrame;
        bool m_hasPendingFrame{ false };

        std::mutex m_pathMutex;
        std::wstring m_backgroundPath;
        std::wstring m_foregroundPath;

        Microsoft::WRL::ComPtr<ID3D11Device> m_device;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_context;
        Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertexShader;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixelShader;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> m_occlusionPixelShader;
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_depthParametersBuffer;
        Microsoft::WRL::ComPtr<ID3D11InputLayout> m_inputLayout;
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertexBuffer;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_backgroundTexture;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_foregroundTexture;
        Microsoft::WRL::ComPtr<ID3D11SamplerState> m_sampler;
        Microsoft::WRL::ComPtr<ID3D11BlendState> m_blendState;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_depthState;
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_rasterizerState;

        std::atomic<bool> m_reversedDepth{ false };
        std::size_t m_vertexCapacity{ 0 };
        D3D11_COMPARISON_FUNC m_depthFunction{ D3D11_COMPARISON_NEVER };
        bool m_depthEnabled{ false };
        std::atomic<bool> m_resourcesReady{ false };
    };
}
