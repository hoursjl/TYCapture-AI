#include "windowless_renderer.h"
#include "crosshair.h"
#include "overlay_composition.h"
#include <algorithm>
#include <cstring>

namespace tycapture {
WindowlessRenderer::~WindowlessRenderer() { reset(); }

HRESULT WindowlessRenderer::initialize(IGraphBuilder* graph, HWND window) {
    if (!graph || !window || !IsWindow(window)) return E_INVALIDARG;
    if (filter_) return VFW_E_WRONG_STATE;
    Microsoft::WRL::ComPtr<IBaseFilter> filter;
    Microsoft::WRL::ComPtr<IVMRFilterConfig9> config;
    Microsoft::WRL::ComPtr<IVMRWindowlessControl9> control;
    HRESULT hr = CoCreateInstance(CLSID_VideoMixingRenderer9, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&filter));
    if (SUCCEEDED(hr)) hr = graph->AddFilter(filter.Get(), L"VMR9 windowless renderer");
    if (FAILED(hr)) return hr;
    hr = filter.As(&config);
    if (SUCCEEDED(hr)) hr = config->SetRenderingMode(VMR9Mode_Windowless);
    if (SUCCEEDED(hr)) hr = config->SetNumberOfStreams(1);
    if (SUCCEEDED(hr)) hr = filter.As(&control);
    if (SUCCEEDED(hr)) hr = control->SetVideoClippingWindow(window);
    if (FAILED(hr)) { graph->RemoveFilter(filter.Get()); return hr; }
    graph_ = graph;
    filter_ = filter;
    control_ = control;
    window_ = window;
    return S_OK;
}

HRESULT WindowlessRenderer::reset() {
    if (graph_ && filter_) {
        const HRESULT hr = graph_->RemoveFilter(filter_.Get());
        if (FAILED(hr)) return hr;
    }
    control_.Reset();
    filter_.Reset();
    graph_.Reset();
    overlay_surface_.Reset();
    overlay_device_.Reset();
    overlay_d3d_.Reset();
    window_ = nullptr;
    clear_overlay();
    return S_OK;
}

HRESULT WindowlessRenderer::set_picture_overlay(const OverlayImage* image, unsigned char opacity, bool crosshair) {
    if (!filter_ || !control_) return VFW_E_NOT_CONNECTED;
    if (!image) {
        HRESULT hr = S_OK;
        if (crosshair) hr = set_crosshair(true);
        else if (overlay_surface_) {
            Microsoft::WRL::ComPtr<IVMRMixerBitmap9> mixer;
            VMR9AlphaBitmap params{};
            hr = filter_.As(&mixer);
            if (SUCCEEDED(hr)) hr = mixer->GetAlphaBitmapParameters(&params);
            if (SUCCEEDED(hr)) { params.dwFlags |= VMR9AlphaBitmap_Disable; hr = mixer->UpdateAlphaBitmapParameters(&params); }
        } else hr = set_crosshair(false);
        if (SUCCEEDED(hr)) { overlay_surface_.Reset(); overlay_device_.Reset(); overlay_d3d_.Reset(); }
        return hr;
    }
    long native_width = 0, native_height = 0;
    HRESULT hr = control_->GetNativeVideoSize(&native_width, &native_height, nullptr, nullptr);
    if (FAILED(hr)) return hr;
    if (native_width < 3 || native_height < 3) return E_INVALIDARG;
    const auto largest = (std::max)(native_width, native_height);
    const unsigned int width = static_cast<unsigned int>((std::max)(3LL, static_cast<long long>(native_width) * (std::min)(largest, 1024L) / largest));
    const unsigned int height = static_cast<unsigned int>((std::max)(3LL, static_cast<long long>(native_height) * (std::min)(largest, 1024L) / largest));
    OverlayImage canvas;
    hr = compose_preview_overlay(image, width, height, opacity, crosshair, canvas);
    if (FAILED(hr)) return hr;
    Microsoft::WRL::ComPtr<IDirect3D9> d3d;
    Microsoft::WRL::ComPtr<IDirect3DDevice9> device;
    Microsoft::WRL::ComPtr<IDirect3DSurface9> surface;
    Microsoft::WRL::ComPtr<IVMRMixerBitmap9> mixer;
    d3d.Attach(Direct3DCreate9(D3D_SDK_VERSION));
    if (!d3d) return E_FAIL;
    D3DPRESENT_PARAMETERS params{};
    params.Windowed = TRUE; params.SwapEffect = D3DSWAPEFFECT_DISCARD; params.hDeviceWindow = window_; params.BackBufferFormat = D3DFMT_UNKNOWN;
    hr = d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window_, D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED, &params, &device);
    if (SUCCEEDED(hr)) hr = device->CreateOffscreenPlainSurface(width, height, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &surface, nullptr);
    D3DLOCKED_RECT lock{};
    if (SUCCEEDED(hr)) hr = surface->LockRect(&lock, nullptr, 0);
    if (SUCCEEDED(hr)) {
        if (lock.Pitch < 0 || static_cast<unsigned int>(lock.Pitch) < width * 4) hr = E_FAIL;
        else for (unsigned int y = 0; y < height; ++y)
            std::memcpy(static_cast<BYTE*>(lock.pBits) + static_cast<size_t>(y) * lock.Pitch, canvas.bgra.data() + static_cast<size_t>(y) * width * 4, width * 4);
        const HRESULT unlocked = surface->UnlockRect();
        if (SUCCEEDED(hr)) hr = unlocked;
    }
    if (SUCCEEDED(hr)) hr = filter_.As(&mixer);
    if (SUCCEEDED(hr)) {
        VMR9AlphaBitmap bitmap{};
        bitmap.dwFlags = VMR9AlphaBitmap_EntireDDS; bitmap.pDDS = surface.Get();
        bitmap.rDest = {0.0f, 0.0f, 1.0f, 1.0f}; bitmap.fAlpha = 1.0f;
        hr = mixer->SetAlphaBitmap(&bitmap);
    }
    if (FAILED(hr)) return hr;
    clear_overlay();
    overlay_surface_ = surface; overlay_device_ = device; overlay_d3d_ = d3d;
    return S_OK;
}

void WindowlessRenderer::clear_overlay() {
    if (overlay_dc_ && overlay_previous_) SelectObject(overlay_dc_, overlay_previous_);
    if (overlay_bitmap_) DeleteObject(overlay_bitmap_);
    if (overlay_dc_) DeleteDC(overlay_dc_);
    overlay_previous_ = nullptr; overlay_bitmap_ = nullptr; overlay_dc_ = nullptr;
}

HRESULT WindowlessRenderer::set_crosshair(bool enabled) {
    if (!filter_ || !control_) return VFW_E_NOT_CONNECTED;
    Microsoft::WRL::ComPtr<IVMRMixerBitmap9> mixer;
    HRESULT hr = filter_.As(&mixer);
    if (FAILED(hr)) return hr;
    if (!enabled) {
        if (!overlay_dc_) return S_OK;
        VMR9AlphaBitmap params{};
        hr = mixer->GetAlphaBitmapParameters(&params);
        if (SUCCEEDED(hr)) { params.dwFlags |= VMR9AlphaBitmap_Disable; hr = mixer->UpdateAlphaBitmapParameters(&params); }
        if (SUCCEEDED(hr)) clear_overlay();
        return hr;
    }
    if (overlay_dc_) return S_OK;
    HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = 257; info.bmiHeader.biHeight = -257;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32; info.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr;
    HBITMAP bitmap = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0) : nullptr;
    HGDIOBJ previous = bitmap ? SelectObject(dc, bitmap) : nullptr;
    if (!dc || !bitmap || !previous || previous == HGDI_ERROR) hr = E_OUTOFMEMORY;
    HBRUSH key = SUCCEEDED(hr) ? CreateSolidBrush(RGB(255, 0, 255)) : nullptr;
    const RECT area{0, 0, 257, 257};
    if (SUCCEEDED(hr) && (!key || !FillRect(dc, &area, key) || !draw_composition_grid(dc, area))) hr = E_FAIL;
    if (key) DeleteObject(key);
    if (SUCCEEDED(hr)) {
        VMR9AlphaBitmap alpha{};
        alpha.dwFlags = VMR9AlphaBitmap_hDC | VMR9AlphaBitmap_SrcColorKey;
        alpha.hdc = dc; alpha.rSrc = area; alpha.rDest = {0.0f, 0.0f, 1.0f, 1.0f};
        alpha.fAlpha = 1.0f; alpha.clrSrcKey = RGB(255, 0, 255);
        hr = mixer->SetAlphaBitmap(&alpha);
    }
    if (FAILED(hr)) {
        if (dc && previous && previous != HGDI_ERROR) SelectObject(dc, previous);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
        return hr;
    }
    overlay_dc_ = dc; overlay_bitmap_ = bitmap; overlay_previous_ = previous;
    return S_OK;
}
}
