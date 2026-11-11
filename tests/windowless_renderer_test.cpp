#include "windowless_renderer.h"
#include <cassert>

int main() {
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    {
        Microsoft::WRL::ComPtr<IGraphBuilder> graph;
        assert(SUCCEEDED(CoCreateInstance(CLSID_FilterGraph, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&graph))));
        HWND window = CreateWindowW(L"STATIC", L"", WS_OVERLAPPED, 0, 0, 320, 240, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        assert(window);
        tycapture::WindowlessRenderer renderer;
        tycapture::OverlayImage picture{1, 1, {0, 0, 255, 128}};
        assert(renderer.set_picture_overlay(&picture, 128, false) == VFW_E_NOT_CONNECTED);
        assert(renderer.set_picture_overlay(nullptr, 128, false) == VFW_E_NOT_CONNECTED);
        assert(renderer.initialize(nullptr, window) == E_INVALIDARG);
        assert(renderer.initialize(graph.Get(), nullptr) == E_INVALIDARG);
        assert(SUCCEEDED(renderer.initialize(graph.Get(), window)));
        assert(renderer.filter() && renderer.control());
        assert(renderer.initialize(graph.Get(), window) == VFW_E_WRONG_STATE);
        assert(SUCCEEDED(renderer.reset()));
        assert(!renderer.filter() && !renderer.control());
        Microsoft::WRL::ComPtr<IEnumFilters> filters;
        Microsoft::WRL::ComPtr<IBaseFilter> remaining;
        assert(SUCCEEDED(graph->EnumFilters(&filters)) && filters->Next(1, &remaining, nullptr) == S_FALSE);
        assert(SUCCEEDED(renderer.initialize(graph.Get(), window)));
        assert(SUCCEEDED(renderer.reset()));
        DestroyWindow(window);
    }
    CoUninitialize();
}
