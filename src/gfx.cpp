#include "pch.h"
#include "gfx.h"
#include "util.h"

#include <cmath>
#include <cstring>

namespace lw {
namespace {

const wchar_t* DriverErrorText(HRESULT hr) {
    switch (hr) {
        case DXGI_ERROR_DEVICE_REMOVED: return L"图形设备已被系统移除";
        case DXGI_ERROR_DEVICE_RESET: return L"图形驱动已重置";
        case DXGI_ERROR_DEVICE_HUNG: return L"图形设备无响应";
        case DXGI_ERROR_UNSUPPORTED: return L"图形设备不支持此操作";
        case E_OUTOFMEMORY: return L"显存或内存不足";
        case E_NOINTERFACE: return L"显卡驱动缺少所需视频接口";
        default: return L"图形初始化失败";
    }
}

std::wstring HrError(const wchar_t* prefix, HRESULT hr) {
    return std::wstring(prefix) + L"（" + DriverErrorText(hr) + L"，" + HrHex(hr) + L"）";
}

void ConvertNv12ToBgra(const BYTE* yPlane, const BYTE* uvPlane, int yPitch, int uvPitch,
                       int width, int height, std::vector<BYTE>& out) {
    out.resize(static_cast<size_t>(width) * height * 4);
    for (int row = 0; row < height; ++row) {
        const BYTE* yRow = yPlane + static_cast<size_t>(row) * yPitch;
        const BYTE* uvRow = uvPlane + static_cast<size_t>(row / 2) * uvPitch;
        BYTE* dst = out.data() + static_cast<size_t>(row) * width * 4;
        for (int x = 0; x < width; ++x) {
            const int c = std::max(0, static_cast<int>(yRow[x]) - 16);
            const int u = static_cast<int>(uvRow[(x & ~1)]) - 128;
            const int v = static_cast<int>(uvRow[(x & ~1) + 1]) - 128;
            int r = (298 * c + 459 * v + 128) >> 8;
            int g = (298 * c - 55 * u - 136 * v + 128) >> 8;
            int b = (298 * c + 541 * u + 128) >> 8;
            r = std::clamp(r, 0, 255);
            g = std::clamp(g, 0, 255);
            b = std::clamp(b, 0, 255);
            dst[x * 4 + 0] = static_cast<BYTE>(b);
            dst[x * 4 + 1] = static_cast<BYTE>(g);
            dst[x * 4 + 2] = static_cast<BYTE>(r);
            dst[x * 4 + 3] = 255;
        }
    }
}

}  // namespace

bool GraphicsDevice::Initialize(std::wstring* error) {
    Shutdown();
    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};

    HRESULT hr = E_FAIL;
    for (int attempt = 0; attempt < 2; ++attempt) {
        const D3D_DRIVER_TYPE type = attempt == 0 ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP;
        ComPtr<ID3D11Device> dev;
        ComPtr<ID3D11DeviceContext> ctx;
        D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_11_0;
        hr = D3D11CreateDevice(nullptr, type, nullptr, flags, levels, static_cast<UINT>(std::size(levels)),
                               D3D11_SDK_VERSION, &dev, &got, &ctx);
        if (SUCCEEDED(hr) && dev && ctx) {
            device_ = dev;
            context_ = ctx;
            hardware_ = (attempt == 0);
            hr = S_OK;
            break;
        }
        LogLine(L"GraphicsDevice: D3D11CreateDevice type=%d failed hr=%ls", static_cast<int>(type), HrHex(hr).c_str());
    }
    if (FAILED(hr) || !device_) {
        if (error) *error = HrError(L"Direct3D 11 设备创建失败", hr);
        return false;
    }

    ComPtr<IDXGIDevice> dxgiDevice;
    if (SUCCEEDED(device_.As(&dxgiDevice))) {
        ComPtr<IDXGIAdapter> adapter;
        if (SUCCEEDED(dxgiDevice->GetAdapter(&adapter))) {
            DXGI_ADAPTER_DESC desc{};
            if (SUCCEEDED(adapter->GetDesc(&desc))) adapterName_ = desc.Description;
        }
    }

    ComPtr<ID3D10Multithread> multithread;
    if (SUCCEEDED(device_.As(&multithread))) multithread->SetMultithreadProtected(TRUE);

    hr = device_.As(&videoDevice_);
    if (FAILED(hr) || !videoDevice_) {
        if (error) *error = HrError(L"显卡不支持 Direct3D 视频处理", hr);
        Shutdown();
        return false;
    }
    hr = context_.As(&videoContext_);
    if (FAILED(hr) || !videoContext_) {
        if (error) *error = HrError(L"获取视频处理上下文失败", hr);
        Shutdown();
        return false;
    }

    hr = MFCreateDXGIDeviceManager(&resetToken_, &manager_);
    if (FAILED(hr) || !manager_) {
        if (error) *error = HrError(L"创建 DXGI 设备管理器失败", hr);
        Shutdown();
        return false;
    }
    hr = manager_->ResetDevice(device_.Get(), resetToken_);
    if (FAILED(hr)) {
        if (error) *error = HrError(L"绑定硬件解码设备失败", hr);
        Shutdown();
        return false;
    }

    LogLine(L"GraphicsDevice: ready type=%ls adapter=%ls", hardware_ ? L"hardware" : L"warp", adapterName_.c_str());
    return true;
}

void GraphicsDevice::Shutdown() {
    videoContext_.Reset();
    videoDevice_.Reset();
    manager_.Reset();
    context_.Reset();
    device_.Reset();
    resetToken_ = 0;
    hardware_ = false;
    adapterName_.clear();
}

bool VideoSurface::CreateCompositionSwapChain(UINT width, UINT height, ComPtr<IDXGISwapChain1>* out, std::wstring* error) {
    if (!out) return false;
    out->Reset();
    ComPtr<IDXGIDevice> dxgiDevice;
    HRESULT hr = gfx_->Device()->QueryInterface(IID_PPV_ARGS(&dxgiDevice));
    if (FAILED(hr)) {
        if (error) *error = HrError(L"获取 DXGI 设备失败", hr);
        return false;
    }
    ComPtr<IDXGIAdapter> adapter;
    hr = dxgiDevice->GetAdapter(&adapter);
    if (FAILED(hr)) {
        if (error) *error = HrError(L"获取显卡适配器失败", hr);
        return false;
    }
    ComPtr<IDXGIFactory2> factory;
    hr = adapter->GetParent(IID_PPV_ARGS(&factory));
    if (FAILED(hr)) {
        if (error) *error = HrError(L"获取 DXGI 工厂失败", hr);
        return false;
    }

    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = width;
    desc.Height = height;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.Stereo = FALSE;
    desc.SampleDesc.Count = 1;
    desc.SampleDesc.Quality = 0;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    hr = factory->CreateSwapChainForComposition(gfx_->Device(), &desc, nullptr, out->GetAddressOf());
    if (FAILED(hr) || !*out) {
        if (error) *error = HrError(L"创建桌面合成缓冲区失败", hr);
        return false;
    }
    return true;
}

bool VideoSurface::CreateBlackBackdrop(std::wstring* error) {
    if (!backdropSwapChain_ || !gfx_) return false;
    // Clear both 1x1 flip-model buffers; DirectComposition stretches this tiny opaque surface
    // across the whole window, providing pillarbox/letterbox bars without a full-size buffer.
    const FLOAT black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    for (int i = 0; i < 2; ++i) {
        ComPtr<ID3D11Texture2D> backBuffer;
        HRESULT hr = backdropSwapChain_->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
        if (FAILED(hr) || !backBuffer) {
            if (error) *error = HrError(L"获取黑色底层缓冲失败", hr);
            return false;
        }
        ComPtr<ID3D11RenderTargetView> view;
        hr = gfx_->Device()->CreateRenderTargetView(backBuffer.Get(), nullptr, &view);
        if (FAILED(hr) || !view) {
            if (error) *error = HrError(L"创建黑色底层视图失败", hr);
            return false;
        }
        gfx_->Context()->ClearRenderTargetView(view.Get(), black);
        hr = backdropSwapChain_->Present(0, 0);
        if (FAILED(hr)) {
            if (error) *error = HrError(L"提交黑色底层失败", hr);
            return false;
        }
    }
    return true;
}

bool VideoSurface::Create(GraphicsDevice* gfx, HWND hwnd, int width, int height, std::wstring* error) {
    Destroy();
    if (!gfx || !gfx->Device() || !hwnd || width <= 0 || height <= 0) {
        if (error) *error = L"壁纸画布参数无效";
        return false;
    }
    gfx_ = gfx;
    hwnd_ = hwnd;
    targetWidth_ = width;
    targetHeight_ = height;

    ComPtr<IDXGIDevice> dxgiDevice;
    HRESULT hr = gfx_->Device()->QueryInterface(IID_PPV_ARGS(&dxgiDevice));
    if (FAILED(hr)) {
        if (error) *error = HrError(L"获取 DXGI 设备失败", hr);
        Destroy();
        return false;
    }
    hr = DCompositionCreateDevice(dxgiDevice.Get(), IID_PPV_ARGS(&dcomp_));
    if (FAILED(hr) || !dcomp_) {
        if (error) *error = HrError(L"DirectComposition 初始化失败", hr);
        Destroy();
        return false;
    }
    hr = dcomp_->CreateTargetForHwnd(hwnd_, TRUE, &target_);
    if (FAILED(hr) || !target_) {
        if (error) *error = HrError(L"DirectComposition 目标创建失败", hr);
        Destroy();
        return false;
    }

    std::wstring localError;
    if (!CreateCompositionSwapChain(1, 1, &backdropSwapChain_, &localError)) {
        if (error) *error = localError;
        Destroy();
        return false;
    }
    if (!CreateBlackBackdrop(&localError)) {
        if (error) *error = localError;
        Destroy();
        return false;
    }
    if (!CreateCompositionSwapChain(2, 2, &videoSwapChain_, &localError)) {
        if (error) *error = localError;
        Destroy();
        return false;
    }
    renderWidth_ = 2;
    renderHeight_ = 2;

    hr = dcomp_->CreateVisual(&rootVisual_);
    if (SUCCEEDED(hr)) hr = dcomp_->CreateVisual(&backdropVisual_);
    if (SUCCEEDED(hr)) hr = dcomp_->CreateVisual(&videoVisual_);
    if (SUCCEEDED(hr)) hr = dcomp_->CreateMatrixTransform(&backdropTransform_);
    if (SUCCEEDED(hr)) hr = dcomp_->CreateMatrixTransform(&videoTransform_);
    if (FAILED(hr) || !rootVisual_ || !backdropVisual_ || !videoVisual_ || !backdropTransform_ || !videoTransform_) {
        if (error) *error = HrError(L"DirectComposition 视觉创建失败", hr);
        Destroy();
        return false;
    }
    hr = backdropVisual_->SetContent(backdropSwapChain_.Get());
    if (SUCCEEDED(hr)) hr = videoVisual_->SetContent(videoSwapChain_.Get());
    if (SUCCEEDED(hr)) hr = backdropVisual_->SetTransform(backdropTransform_.Get());
    if (SUCCEEDED(hr)) hr = videoVisual_->SetTransform(videoTransform_.Get());
    if (SUCCEEDED(hr)) hr = rootVisual_->AddVisual(backdropVisual_.Get(), TRUE, nullptr);
    if (SUCCEEDED(hr)) hr = rootVisual_->AddVisual(videoVisual_.Get(), TRUE, backdropVisual_.Get());
    if (SUCCEEDED(hr)) hr = target_->SetRoot(rootVisual_.Get());
    if (FAILED(hr)) {
        if (error) *error = HrError(L"组装合成视觉树失败", hr);
        Destroy();
        return false;
    }
    if (!ApplyVisualTransforms()) {
        if (error) *error = L"应用合成变换失败";
        Destroy();
        return false;
    }
    LogLine(L"VideoSurface: created hwnd=0x%llx target=%dx%d backdrop=1x1",
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(hwnd_)), targetWidth_, targetHeight_);
    return true;
}

void VideoSurface::Destroy() {
    ReleaseOutputResources();
    cpuBgraTexture_.Reset();
    cpuBgraWidth_ = 0;
    cpuBgraHeight_ = 0;
    cpuBgraPixels_.clear();
    if (dcomp_) {
        if (backdropVisual_) backdropVisual_->SetContent(nullptr);
        if (videoVisual_) videoVisual_->SetContent(nullptr);
        if (target_) target_->SetRoot(nullptr);
        dcomp_->Commit();
    }
    videoVisual_.Reset();
    backdropVisual_.Reset();
    rootVisual_.Reset();
    videoTransform_.Reset();
    backdropTransform_.Reset();
    target_.Reset();
    videoSwapChain_.Reset();
    backdropSwapChain_.Reset();
    dcomp_.Reset();
    videoWidth_ = 0;
    videoHeight_ = 0;
    gfx_ = nullptr;
    hwnd_ = nullptr;
    targetWidth_ = 0;
    targetHeight_ = 0;
    renderWidth_ = 0;
    renderHeight_ = 0;
}

bool VideoSurface::Resize(int width, int height, std::wstring* error) {
    if (!gfx_ || !videoSwapChain_ || width <= 0 || height <= 0) {
        if (error) *error = L"壁纸画布尚未创建";
        return false;
    }
    if (width == targetWidth_ && height == targetHeight_) return true;
    const int oldWidth = targetWidth_;
    const int oldHeight = targetHeight_;
    ReleaseOutputResources();
    targetWidth_ = width;
    targetHeight_ = height;
    if (videoWidth_ > 0 && videoHeight_ > 0) {
        const RenderPlan plan = ComputeRenderPlan(static_cast<int>(videoWidth_), static_cast<int>(videoHeight_),
                                                  targetWidth_, targetHeight_, fitMode_);
        if (plan.bufferWidth != renderWidth_ || plan.bufferHeight != renderHeight_) {
            const HRESULT hr = videoSwapChain_->ResizeBuffers(2, static_cast<UINT>(plan.bufferWidth),
                                                             static_cast<UINT>(plan.bufferHeight),
                                                             DXGI_FORMAT_B8G8R8A8_UNORM, 0);
            if (FAILED(hr)) {
                if (error) *error = HrError(L"调整壁纸合成缓冲失败", hr);
                targetWidth_ = oldWidth;
                targetHeight_ = oldHeight;
                CreateOutputResources(nullptr);
                ApplyVisualTransforms();
                return false;
            }
            renderWidth_ = plan.bufferWidth;
            renderHeight_ = plan.bufferHeight;
        }
        if (!CreateOutputResources(error)) return false;
    }
    if (!ApplyVisualTransforms()) {
        if (error) *error = L"更新画面适配变换失败";
        return false;
    }
    LogLine(L"VideoSurface: resized target=%dx%d render=%dx%d", targetWidth_, targetHeight_, renderWidth_, renderHeight_);
    return true;
}

bool VideoSurface::ConfigureVideo(UINT videoWidth, UINT videoHeight, FitMode fitMode, std::wstring* error) {
    if (!gfx_ || !videoSwapChain_ || videoWidth < 2 || videoHeight < 2) {
        if (error) *error = L"视频尺寸无效";
        return false;
    }
    const RenderPlan plan = ComputeRenderPlan(static_cast<int>(videoWidth), static_cast<int>(videoHeight),
                                              targetWidth_, targetHeight_, fitMode);
    ReleaseOutputResources();
    if (plan.bufferWidth != renderWidth_ || plan.bufferHeight != renderHeight_) {
        HRESULT hr = videoSwapChain_->ResizeBuffers(2, static_cast<UINT>(plan.bufferWidth), static_cast<UINT>(plan.bufferHeight),
                                                    DXGI_FORMAT_B8G8R8A8_UNORM, 0);
        if (FAILED(hr)) {
            if (error) *error = HrError(L"创建视频尺寸合成缓冲失败", hr);
            return false;
        }
        renderWidth_ = plan.bufferWidth;
        renderHeight_ = plan.bufferHeight;
    }
    videoWidth_ = videoWidth;
    videoHeight_ = videoHeight;
    fitMode_ = fitMode;
    if (!CreateOutputResources(error)) {
        videoWidth_ = 0;
        videoHeight_ = 0;
        return false;
    }
    if (!ApplyVisualTransforms()) {
        videoWidth_ = 0;
        videoHeight_ = 0;
        if (error) *error = L"应用画面适配变换失败";
        return false;
    }
    LogLine(L"VideoSurface: render plan video=%ux%u target=%dx%d fit=%d buffer=%dx%d scale=%.4f offset=%.2f,%.2f",
            videoWidth_, videoHeight_, targetWidth_, targetHeight_, static_cast<int>(fitMode_), renderWidth_, renderHeight_,
            plan.scale, plan.offsetX, plan.offsetY);
    return true;
}

bool VideoSurface::SetFitMode(FitMode mode, std::wstring* error) {
    if (mode == fitMode_) return true;
    if (!gfx_ || !videoSwapChain_ || videoWidth_ == 0 || videoHeight_ == 0) {
        fitMode_ = mode;
        return true;
    }
    const FitMode previous = fitMode_;
    fitMode_ = mode;
    const RenderPlan plan = ComputeRenderPlan(static_cast<int>(videoWidth_), static_cast<int>(videoHeight_),
                                              targetWidth_, targetHeight_, mode);
    if (plan.bufferWidth != renderWidth_ || plan.bufferHeight != renderHeight_) {
        ReleaseOutputResources();
        HRESULT hr = videoSwapChain_->ResizeBuffers(2, static_cast<UINT>(plan.bufferWidth), static_cast<UINT>(plan.bufferHeight),
                                                    DXGI_FORMAT_B8G8R8A8_UNORM, 0);
        if (FAILED(hr)) {
            fitMode_ = previous;
            if (error) *error = HrError(L"切换画面适配时调整缓冲失败", hr);
            if (!CreateOutputResources(nullptr)) LogLine(L"VideoSurface: restoring output resources failed after fit change");
            ApplyVisualTransforms();
            return false;
        }
        renderWidth_ = plan.bufferWidth;
        renderHeight_ = plan.bufferHeight;
        if (!CreateOutputResources(error)) {
            fitMode_ = previous;
            return false;
        }
    }
    if (!ApplyVisualTransforms()) {
        if (error) *error = L"更新画面适配变换失败";
        return false;
    }
    LogLine(L"VideoSurface: fit changed video=%ux%u target=%dx%d fit=%d buffer=%dx%d scale=%.4f offset=%.2f,%.2f",
            videoWidth_, videoHeight_, targetWidth_, targetHeight_, static_cast<int>(fitMode_), renderWidth_, renderHeight_,
            plan.scale, plan.offsetX, plan.offsetY);
    return true;
}

void VideoSurface::ReleaseOutputResources() {
    outputView_.Reset();
    vp_.Reset();
    vpEnum_.Reset();
}

bool VideoSurface::ApplyVisualTransforms() {
    if (!dcomp_ || !backdropTransform_ || !videoTransform_) return false;
    D2D_MATRIX_3X2_F backdropMatrix{};
    backdropMatrix._11 = static_cast<FLOAT>(targetWidth_);
    backdropMatrix._22 = static_cast<FLOAT>(targetHeight_);
    HRESULT hr = backdropTransform_->SetMatrix(backdropMatrix);
    if (FAILED(hr)) return false;
    if (videoWidth_ > 0 && videoHeight_ > 0 && renderWidth_ > 0 && renderHeight_ > 0) {
        const RenderPlan plan = ComputeRenderPlan(static_cast<int>(videoWidth_), static_cast<int>(videoHeight_),
                                                  targetWidth_, targetHeight_, fitMode_);
        D2D_MATRIX_3X2_F videoMatrix{};
        videoMatrix._11 = plan.scale;
        videoMatrix._22 = plan.scale;
        videoMatrix._31 = plan.offsetX;
        videoMatrix._32 = plan.offsetY;
        hr = videoTransform_->SetMatrix(videoMatrix);
        if (FAILED(hr)) return false;
    }
    hr = dcomp_->Commit();
    return SUCCEEDED(hr);
}

bool VideoSurface::CreateOutputResources(std::wstring* error) {
    ReleaseOutputResources();
    if (!gfx_ || !gfx_->VideoDevice() || !videoSwapChain_ || renderWidth_ <= 0 || renderHeight_ <= 0) return false;
    D3D11_VIDEO_PROCESSOR_CONTENT_DESC content{};
    content.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
    content.InputWidth = videoWidth_;
    content.InputHeight = videoHeight_;
    content.OutputWidth = static_cast<UINT>(renderWidth_);
    content.OutputHeight = static_cast<UINT>(renderHeight_);
    content.Usage = D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;
    HRESULT hr = gfx_->VideoDevice()->CreateVideoProcessorEnumerator(&content, &vpEnum_);
    if (FAILED(hr) || !vpEnum_) {
        if (error) *error = HrError(L"创建视频处理器枚举失败", hr);
        return false;
    }
    hr = gfx_->VideoDevice()->CreateVideoProcessor(vpEnum_.Get(), 0, &vp_);
    if (FAILED(hr) || !vp_) {
        if (error) *error = HrError(L"创建视频处理器失败", hr);
        return false;
    }
    if (!CreateOutputView(error)) return false;

    ID3D11VideoContext* vc = gfx_->VideoContext();
    vc->VideoProcessorSetOutputAlphaFillMode(vp_.Get(), D3D11_VIDEO_PROCESSOR_ALPHA_FILL_MODE_OPAQUE, 0);
    D3D11_VIDEO_COLOR background{};
    background.RGBA.R = 0.0f;
    background.RGBA.G = 0.0f;
    background.RGBA.B = 0.0f;
    background.RGBA.A = 1.0f;
    vc->VideoProcessorSetOutputBackgroundColor(vp_.Get(), FALSE, &background);
    D3D11_VIDEO_PROCESSOR_COLOR_SPACE outCs{};
    outCs.Usage = 0;
    outCs.RGB_Range = 0;
    outCs.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255;
    vc->VideoProcessorSetOutputColorSpace(vp_.Get(), &outCs);
    return true;
}

bool VideoSurface::CreateOutputView(std::wstring* error) {
    outputView_.Reset();
    if (!videoSwapChain_ || !vpEnum_ || !gfx_ || !gfx_->VideoDevice()) return false;
    ComPtr<ID3D11Texture2D> backBuffer;
    HRESULT hr = videoSwapChain_->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
    if (FAILED(hr) || !backBuffer) {
        if (error) *error = HrError(L"获取视频合成缓冲失败", hr);
        return false;
    }
    D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC desc{};
    desc.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
    desc.Texture2D.MipSlice = 0;
    hr = gfx_->VideoDevice()->CreateVideoProcessorOutputView(backBuffer.Get(), vpEnum_.Get(), &desc, &outputView_);
    if (FAILED(hr) || !outputView_) {
        if (error) *error = HrError(L"创建视频输出视图失败", hr);
        return false;
    }
    return true;
}

bool VideoSurface::BlitAndPresent(ID3D11Texture2D* texture, UINT arraySlice, bool inputIsBgra, std::wstring* error) {
    if (!texture || !vp_ || !vpEnum_ || !outputView_ || !gfx_) {
        if (error) *error = L"视频输出管线尚未就绪";
        return false;
    }

    D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC ivd{};
    ivd.FourCC = 0;
    ivd.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
    ivd.Texture2D.MipSlice = 0;
    ivd.Texture2D.ArraySlice = arraySlice;
    ComPtr<ID3D11VideoProcessorInputView> inputView;
    HRESULT hr = gfx_->VideoDevice()->CreateVideoProcessorInputView(texture, vpEnum_.Get(), &ivd, &inputView);
    if (FAILED(hr) || !inputView) {
        if (error) *error = HrError(L"创建视频输入视图失败", hr);
        return false;
    }

    const RenderPlan plan = ComputeRenderPlan(static_cast<int>(videoWidth_), static_cast<int>(videoHeight_),
                                              targetWidth_, targetHeight_, fitMode_);
    RECT src{plan.source.x, plan.source.y, plan.source.x + plan.source.w, plan.source.y + plan.source.h};
    RECT full{0, 0, renderWidth_, renderHeight_};

    ID3D11VideoContext* vc = gfx_->VideoContext();
    vc->VideoProcessorSetStreamFrameFormat(vp_.Get(), 0, D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
    vc->VideoProcessorSetStreamSourceRect(vp_.Get(), 0, TRUE, &src);
    vc->VideoProcessorSetStreamDestRect(vp_.Get(), 0, TRUE, &full);
    vc->VideoProcessorSetOutputTargetRect(vp_.Get(), TRUE, &full);
    vc->VideoProcessorSetStreamAutoProcessingMode(vp_.Get(), 0, FALSE);

    D3D11_VIDEO_PROCESSOR_COLOR_SPACE inCs{};
    inCs.Usage = 0;
    inCs.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255;
    if (inputIsBgra) {
        inCs.RGB_Range = 0;
    } else {
        inCs.YCbCr_Matrix = 1;  // BT.709 for HD wallpaper material
        inCs.YCbCr_xvYCC = 0;
        inCs.RGB_Range = 0;
        inCs.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_16_235;
    }
    vc->VideoProcessorSetStreamColorSpace(vp_.Get(), 0, &inCs);

    D3D11_VIDEO_PROCESSOR_STREAM stream{};
    stream.Enable = TRUE;
    stream.OutputIndex = 0;
    stream.InputFrameOrField = 0;
    stream.pInputSurface = inputView.Get();
    hr = vc->VideoProcessorBlt(vp_.Get(), outputView_.Get(), 0, 1, &stream);
    if (FAILED(hr)) {
        if (error) *error = HrError(L"视频画面绘制失败", hr);
        return false;
    }
    hr = videoSwapChain_->Present(1, 0);
    if (FAILED(hr)) {
        if (error) *error = HrError(L"提交壁纸画面失败", hr);
        return false;
    }
    return true;
}

bool VideoSurface::PresentTexture(ID3D11Texture2D* texture, UINT arraySlice, std::wstring* error) {
    return BlitAndPresent(texture, arraySlice, false, error);
}

bool VideoSurface::PresentNv12Cpu(const BYTE* data, int rowPitch, int chromaPitch, int width, int height, std::wstring* error) {
    if (!gfx_ || !data || width <= 0 || height <= 0 || rowPitch < width || chromaPitch < (width & ~1)) {
        if (error) *error = L"CPU 视频帧格式无效";
        return false;
    }
    if (!cpuBgraTexture_ || cpuBgraWidth_ != static_cast<UINT>(width) || cpuBgraHeight_ != static_cast<UINT>(height)) {
        cpuBgraTexture_.Reset();
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = static_cast<UINT>(width);
        desc.Height = static_cast<UINT>(height);
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        HRESULT hr = gfx_->Device()->CreateTexture2D(&desc, nullptr, &cpuBgraTexture_);
        if (FAILED(hr) || !cpuBgraTexture_) {
            if (error) *error = HrError(L"创建 CPU 回退纹理失败", hr);
            return false;
        }
        cpuBgraWidth_ = static_cast<UINT>(width);
        cpuBgraHeight_ = static_cast<UINT>(height);
    }
    const BYTE* uvPlane = data + static_cast<size_t>(rowPitch) * height;
    ConvertNv12ToBgra(data, uvPlane, rowPitch, chromaPitch, width, height, cpuBgraPixels_);
    gfx_->Context()->UpdateSubresource(cpuBgraTexture_.Get(), 0, nullptr, cpuBgraPixels_.data(),
                                       static_cast<UINT>(width * 4), 0);
    return BlitAndPresent(cpuBgraTexture_.Get(), 0, true, error);
}

}  // namespace lw
