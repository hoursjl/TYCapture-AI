#include "display_catalog.h"
#include <new>
#include <utility>

namespace tycapture {
namespace {
struct Enumeration {
    std::vector<Display> displays;
    HRESULT error = S_OK;
};

BOOL CALLBACK collect_display(HMONITOR monitor, HDC, LPRECT, LPARAM parameter) {
    auto& state = *reinterpret_cast<Enumeration*>(parameter);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) {
        const DWORD error = GetLastError();
        state.error = error ? HRESULT_FROM_WIN32(error) : E_FAIL;
        return FALSE;
    }
    try {
        state.displays.push_back({info.szDevice, info.rcMonitor, (info.dwFlags & MONITORINFOF_PRIMARY) != 0});
    } catch (const std::bad_alloc&) {
        state.error = E_OUTOFMEMORY;
        return FALSE;
    }
    return TRUE;
}
}

HRESULT enumerate_displays(std::vector<Display>& displays) {
    Enumeration state;
    if (!EnumDisplayMonitors(nullptr, nullptr, collect_display, reinterpret_cast<LPARAM>(&state)))
        return FAILED(state.error) ? state.error : E_FAIL;
    displays = std::move(state.displays);
    return S_OK;
}

bool find_display(const std::vector<Display>& displays, const std::wstring& name, RECT& bounds) {
    if (name.empty()) return false;
    for (const auto& display : displays) {
        if (_wcsicmp(display.name.c_str(), name.c_str()) == 0) { bounds = display.bounds; return true; }
    }
    return false;
}
}
