#pragma once

#include <windows.h>
#include <string>

namespace tycapture {
struct ViewSettings {
    unsigned int aspect = 0;
    bool keep_aspect = true;
    bool topmost = false;
    std::wstring display;
};
HRESULT save_view_settings(HKEY key, const ViewSettings& settings);
HRESULT load_view_settings(HKEY key, ViewSettings& settings);
struct RendererSettings { bool windowless = false; bool crosshair = false; };
HRESULT save_renderer_settings(HKEY key, const RendererSettings& settings);
HRESULT load_renderer_settings(HKEY key, RendererSettings& settings);
struct OverlaySettings { std::wstring path; unsigned char opacity = 128; };
HRESULT save_overlay_settings(HKEY key, const OverlaySettings& settings);
HRESULT load_overlay_settings(HKEY key, OverlaySettings& settings);
}
