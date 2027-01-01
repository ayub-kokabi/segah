#include "composition_surface.hpp"

#include <iterator>

namespace segah {

CompositionSurface::~CompositionSurface() {
    Shutdown();
}

bool CompositionSurface::Initialize(GraphicsDevice& device) {
    if (device.D2DDevice() == nullptr || device.DxgiDevice() == nullptr ||
        device.D3DDevice() == nullptr || device.CompositionDevice() == nullptr) {
        return false;
    }
    device_ = &device;
    context_.Reset();
    if (FAILED(device.D2DDevice()->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,
                                                       context_.ReleaseAndGetAddressOf()))) {
        return false;
    }
    context_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    context_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    context_->SetUnitMode(D2D1_UNIT_MODE_PIXELS);

    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    if (FAILED(device.DxgiDevice()->GetAdapter(adapter.ReleaseAndGetAddressOf())) ||
        adapter == nullptr) {
        return false;
    }
    Microsoft::WRL::ComPtr<IDXGIFactory2> dxgiFactory;
    if (FAILED(adapter->GetParent(IID_PPV_ARGS(dxgiFactory.ReleaseAndGetAddressOf())))) {
        return false;
    }
    DXGI_SWAP_CHAIN_DESC1 swapDescription{};
    swapDescription.Width = 1;
    swapDescription.Height = 1;
    swapDescription.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    swapDescription.Stereo = FALSE;
    swapDescription.SampleDesc.Count = 1;
    swapDescription.SampleDesc.Quality = 0;
    swapDescription.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapDescription.BufferCount = 2;
    swapDescription.Scaling = DXGI_SCALING_STRETCH;
    swapDescription.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    swapDescription.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    swapDescription.Flags = 0;
    HRESULT const result = dxgiFactory->CreateSwapChainForComposition(
        device.D3DDevice(), &swapDescription, nullptr, swapChain_.ReleaseAndGetAddressOf());
    return SUCCEEDED(result) &&
           SUCCEEDED(device.CompositionDevice()->CreateVisual(visual_.ReleaseAndGetAddressOf())) &&
           SUCCEEDED(device.CompositionDevice()->CreateEffectGroup(
               effectGroup_.ReleaseAndGetAddressOf())) &&
           SUCCEEDED(visual_->SetContent(swapChain_.Get())) &&
           SUCCEEDED(visual_->SetEffect(effectGroup_.Get()));
}

void CompositionSurface::Shutdown() {
    UnbindWindow();
    target_.Reset();
    effectGroup_.Reset();
    visual_.Reset();
    targetBitmap_.Reset();
    context_.Reset();
    swapChain_.Reset();
    surfaceWidth_ = 0;
    surfaceHeight_ = 0;
    device_ = nullptr;
}

bool CompositionSurface::BindWindow(HWND window) {
    if (window == nullptr || device_ == nullptr || device_->CompositionDevice() == nullptr ||
        visual_ == nullptr) {
        return false;
    }
    if (FAILED(device_->CompositionDevice()->CreateTargetForHwnd(
            window, TRUE, target_.ReleaseAndGetAddressOf())) ||
        FAILED(target_->SetRoot(visual_.Get()))) {
        return false;
    }
    return SUCCEEDED(device_->CompositionDevice()->Commit());
}

void CompositionSurface::UnbindWindow() {
    target_.Reset();
}

bool CompositionSurface::EnsureSurface(int width, int height) {
    if (context_ == nullptr || swapChain_ == nullptr || width <= 0 || height <= 0) {
        return false;
    }
    if (targetBitmap_ != nullptr && width <= surfaceWidth_ && height <= surfaceHeight_) {
        return true;
    }
    if (width > surfaceWidth_) {
        surfaceWidth_ = width;
    }
    if (height > surfaceHeight_) {
        surfaceHeight_ = height;
    }
    context_->SetTarget(nullptr);
    targetBitmap_.Reset();
    if (FAILED(swapChain_->ResizeBuffers(0, static_cast<UINT>(surfaceWidth_),
                                         static_cast<UINT>(surfaceHeight_), DXGI_FORMAT_UNKNOWN,
                                         0))) {
        if (device_ != nullptr) {
            device_->MarkDeviceLost();
        }
        return false;
    }
    Microsoft::WRL::ComPtr<IDXGISurface> surface;
    if (FAILED(swapChain_->GetBuffer(0, IID_PPV_ARGS(surface.ReleaseAndGetAddressOf())))) {
        return false;
    }
    const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0F, 96.0F);
    if (FAILED(context_->CreateBitmapFromDxgiSurface(surface.Get(), &properties,
                                                     targetBitmap_.ReleaseAndGetAddressOf()))) {
        return false;
    }
    context_->SetTarget(targetBitmap_.Get());
    return true;
}

bool CompositionSurface::Present() {
    if (swapChain_ == nullptr || device_ == nullptr || device_->CompositionDevice() == nullptr) {
        return false;
    }
    const HRESULT result = swapChain_->Present(0, 0);
    if (FAILED(result)) {
        if (result == DXGI_ERROR_DEVICE_REMOVED || result == DXGI_ERROR_DEVICE_RESET ||
            (device_ != nullptr && device_->D3DDevice() != nullptr &&
             device_->D3DDevice()->GetDeviceRemovedReason() != S_OK)) {
            if (device_ != nullptr) {
                device_->MarkDeviceLost();
            }
        }
        return false;
    }
    return SUCCEEDED(device_->CompositionDevice()->Commit());
}

}
