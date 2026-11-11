#pragma once
#include <windows.h>
#include <dshow.h>
#include <d3d9.h>
#include <vmr9.h>
#include <wrl/client.h>
#include "overlay_image.h"

namespace tycapture {
class WindowlessRenderer {
public:
    ~WindowlessRenderer();
    WindowlessRenderer() = default;
    WindowlessRenderer(const WindowlessRenderer&) = delete;
    WindowlessRenderer& operator=(const WindowlessRenderer&) = delete;
    HRESULT initialize(IGraphBuilder* graph, HWND window);
    HRESULT reset();
    HRESULT set_crosshair(bool enabled);
    HRESULT set_picture_overlay(const OverlayImage* image, unsigned char opacity, bool crosshair);
    IBaseFilter* filter() const { return filter_.Get(); }
    IVMRWindowlessControl9* control() const { return control_.Get(); }
private:
    Microsoft::WRL::ComPtr<IGraphBuilder> graph_;
    Microsoft::WRL::ComPtr<IBaseFilter> filter_;
    Microsoft::WRL::ComPtr<IVMRWindowlessControl9> control_;
    Microsoft::WRL::ComPtr<IDirect3D9> overlay_d3d_;
    Microsoft::WRL::ComPtr<IDirect3DDevice9> overlay_device_;
    Microsoft::WRL::ComPtr<IDirect3DSurface9> overlay_surface_;
    HWND window_ = nullptr;
    HDC overlay_dc_ = nullptr;
    HBITMAP overlay_bitmap_ = nullptr;
    HGDIOBJ overlay_previous_ = nullptr;
    void clear_overlay();
};
}
