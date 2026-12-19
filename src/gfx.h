#pragma once

#include "pch.h"
#include "core/geometry.h"
#include "util.h"

namespace lw {

class GraphicsDevice {
public:
    bool Initialize(std::wstring* error);
    void Shutdown();

    ID3D11Device* Device() const { return device_.Get(); }
    ID3D11DeviceContext* Context() const { return context_.Get(); }
    IMFDXGIDeviceManager* DeviceManager() const { return manager_.Get(); }
    ID3D11VideoDevice* VideoDevice() const { return videoDevice_.Get(); }
    ID3D11VideoContext* VideoContext() const { return videoContext_.Get(); }
    bool IsHardware() const { return hardware_; }
    const std::wstring& AdapterName() const { return adapterName_; }

private:
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<ID3D11VideoDevice> videoDevice_;
    ComPtr<ID3D11VideoContext> videoContext_;
    ComPtr<IMFDXGIDeviceManager> manager_;
    UINT resetToken_ = 0;
    bool hardware_ = false;
    std::wstring adapterName_;
};

class VideoSurface {
public:
    VideoSurface() = default;
    ~VideoSurface() { Destroy(); }
    VideoSurface(const VideoSurface&) = delete;
    VideoSurface& operator=(const VideoSurface&) = delete;

    bool Create(GraphicsDevice* gfx, HWND hwnd, int width, int height, std::wstring* error);
    void Destroy();
    bool Resize(int width, int height, std::wstring* error);
    bool ConfigureVideo(UINT videoWidth, UINT videoHeight, FitMode fitMode, std::wstring* error);
    bool SetFitMode(FitMode mode, std::wstring* error = nullptr);
    bool PresentTexture(ID3D11Texture2D* texture, UINT arraySlice, std::wstring* error);
    bool PresentNv12Cpu(const BYTE* data, int rowPitch, int chromaPitch, int width, int height, std::wstring* error);
    int Width() const { return targetWidth_; }
    int Height() const { return targetHeight_; }
    int RenderWidth() const { return renderWidth_; }
    int RenderHeight() const { return renderHeight_; }
    bool HasVideo() const { return videoWidth_ > 0 && videoHeight_ > 0 && vp_ != nullptr; }
    FitMode GetFitMode() const { return fitMode_; }

private:
    bool CreateCompositionSwapChain(UINT width, UINT height, ComPtr<IDXGISwapChain1>* out, std::wstring* error);
    bool CreateBlackBackdrop(std::wstring* error);
    bool CreateOutputResources(std::wstring* error);
    bool CreateOutputView(std::wstring* error);
    void ReleaseOutputResources();
    bool ApplyVisualTransforms();
    bool BlitAndPresent(ID3D11Texture2D* texture, UINT arraySlice, bool inputIsBgra, std::wstring* error);

    GraphicsDevice* gfx_ = nullptr;
    HWND hwnd_ = nullptr;
    int targetWidth_ = 0;
    int targetHeight_ = 0;
    int renderWidth_ = 0;
    int renderHeight_ = 0;

    ComPtr<IDCompositionDevice> dcomp_;
    ComPtr<IDCompositionTarget> target_;
    ComPtr<IDCompositionVisual> rootVisual_;
    ComPtr<IDCompositionVisual> backdropVisual_;
    ComPtr<IDCompositionVisual> videoVisual_;
    ComPtr<IDCompositionMatrixTransform> backdropTransform_;
    ComPtr<IDCompositionMatrixTransform> videoTransform_;
    ComPtr<IDXGISwapChain1> backdropSwapChain_;
    ComPtr<IDXGISwapChain1> videoSwapChain_;

    UINT videoWidth_ = 0;
    UINT videoHeight_ = 0;
    FitMode fitMode_ = FitMode::Cover;
    ComPtr<ID3D11VideoProcessorEnumerator> vpEnum_;
    ComPtr<ID3D11VideoProcessor> vp_;
    ComPtr<ID3D11VideoProcessorOutputView> outputView_;

    ComPtr<ID3D11Texture2D> cpuBgraTexture_;
    UINT cpuBgraWidth_ = 0;
    UINT cpuBgraHeight_ = 0;
    std::vector<BYTE> cpuBgraPixels_;
};

}  // namespace lw
