#include "test_card_window.h"
#include "display_catalog.h"
#include "resource.h"
#include "test_card.h"
#include "ui_localization.h"
#include <cerrno>
#include <cwchar>
#include <limits>
#include <new>
#include <utility>

namespace tycapture {
namespace {
constexpr wchar_t kSettingsKey[] = L"Software\\TYcapture-AI";
constexpr wchar_t kSettingsValue[] = L"LedTestCard";
constexpr wchar_t kClassName[] = L"TYcaptureAILedTestCard";
constexpr int kGeometryFields[] = {IDC_TEST_CARD_X, IDC_TEST_CARD_Y, IDC_TEST_CARD_WIDTH, IDC_TEST_CARD_HEIGHT};

struct RegistrySettings {
    DWORD version = 1;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    wchar_t display[CCHDEVICENAME]{};
};

class PhysicalDpiScope {
public:
    PhysicalDpiScope() : previous_(SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE)) {}
    ~PhysicalDpiScope() { if (previous_) SetThreadDpiAwarenessContext(previous_); }
    explicit operator bool() const { return previous_ != nullptr; }
private:
    DPI_AWARENESS_CONTEXT previous_;
};

struct State {
    TestCardSettings settings;
    std::vector<TestCardDisplay> displays;
    HWND window = nullptr;
    HWND dialog = nullptr;
    bool loaded = false;
    bool visible = false;
    bool syncing = false;
    bool dirty = false;
};
State state;

HRESULT window_error() {
    const DWORD error = GetLastError();
    return error ? HRESULT_FROM_WIN32(error) : E_FAIL;
}

void load_settings() {
    RegistrySettings data;
    DWORD size = sizeof(data);
    if (RegGetValueW(HKEY_CURRENT_USER, kSettingsKey, kSettingsValue, RRF_RT_REG_BINARY, nullptr, &data, &size) == ERROR_SUCCESS &&
        size == sizeof(data) && data.version == 1 && data.display[CCHDEVICENAME - 1] == L'\0') {
        state.settings = {data.display, {data.x, data.y, data.width, data.height}};
    }
    state.loaded = true;
}

bool save_settings() {
    if (!state.dirty) return true;
    const auto& rect = state.settings.rect;
    RegistrySettings data{1, rect.x, rect.y, rect.width, rect.height};
    if (wcscpy_s(data.display, state.settings.display.c_str()) != 0) return false;
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return false;
    const LSTATUS result = RegSetValueExW(key, kSettingsValue, 0, REG_BINARY, reinterpret_cast<const BYTE*>(&data), sizeof(data));
    RegCloseKey(key);
    state.dirty = result != ERROR_SUCCESS;
    return !state.dirty;
}

LRESULT CALLBACK card_proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    switch (message) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_DPICHANGED: return 0; // The configured rectangle is already in physical pixels.
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(window, &paint);
        RECT bounds{};
        GetClientRect(window, &bounds);
        const HGDIOBJ previous_brush = SelectObject(dc, GetStockObject(DC_BRUSH));
        for (std::size_t i = 0; i < kTestCardColors.size(); ++i) {
            const auto color = kTestCardColors[i];
            SetDCBrushColor(dc, RGB(color.red, color.green, color.blue));
            const int left = test_card_band_edge(bounds.right, i);
            const int right = test_card_band_edge(bounds.right, i + 1);
            PatBlt(dc, left, 0, right - left, bounds.bottom, PATCOPY);
        }
        SelectObject(dc, previous_brush);
        EndPaint(window, &paint);
        return 0;
    }
    }
    return DefWindowProcW(window, message, wp, lp);
}

HRESULT show_card(const TestCardDisplay* display) {
    if (!state.visible || !display) {
        if (state.window) ShowWindow(state.window, SW_HIDE);
        return S_OK;
    }
    PhysicalDpiScope dpi;
    if (!dpi) return window_error();
    const auto& rect = state.settings.rect;
    const int x = display->bounds.x + rect.x, y = display->bounds.y + rect.y;
    if (!state.window) {
        const auto instance = GetModuleHandleW(nullptr);
        WNDCLASSW cls{};
        cls.style = CS_HREDRAW | CS_VREDRAW;
        cls.lpfnWndProc = card_proc;
        cls.hInstance = instance;
        cls.lpszClassName = kClassName;
        if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return window_error();
        state.window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT,
            kClassName, L"", WS_POPUP, x, y, rect.width, rect.height, nullptr, nullptr, instance, nullptr);
        if (!state.window) return window_error();
        if (!SetLayeredWindowAttributes(state.window, 0, 255, LWA_ALPHA)) {
            const HRESULT hr = window_error();
            close_test_card();
            return hr;
        }
    }
    // Keep the settings reachable even when the card fills the same display.
    const HWND above = state.dialog ? state.dialog : HWND_TOPMOST;
    return SetWindowPos(state.window, above, x, y, rect.width, rect.height, SWP_NOACTIVATE | SWP_SHOWWINDOW)
        ? S_OK : window_error();
}

void clamp_settings(const TestCardDisplay& display, TestCardRect requested) {
    const auto clamped = clamp_test_card_rect(requested, display);
    const auto& old = state.settings.rect;
    state.dirty = state.dirty || state.settings.display != display.name || clamped.x != old.x ||
        clamped.y != old.y || clamped.width != old.width || clamped.height != old.height;
    state.settings = {display.name, clamped};
}

void update_card(const TestCardDisplay* display) {
    const bool saved = save_settings();
    const HRESULT hr = show_card(display);
    if (FAILED(hr)) {
        state.visible = false;
        if (state.window) ShowWindow(state.window, SW_HIDE);
    }
    if (!state.dialog) return;
    CheckDlgButton(state.dialog, IDC_TEST_CARD_VISIBLE, state.visible ? BST_CHECKED : BST_UNCHECKED);
    const wchar_t* message = !display ? L"No display is available." : FAILED(hr) ? L"The test card could not be shown." :
        !saved ? L"The test card settings could not be saved." : L"";
    SetDlgItemTextW(state.dialog, IDC_TEST_CARD_STATUS, localize_ui_text(message));
}

void sync_controls(const TestCardDisplay* display, bool rebuild_list) {
    if (!state.dialog) return;
    state.syncing = true;
    if (rebuild_list) {
        SendDlgItemMessageW(state.dialog, IDC_TEST_CARD_DISPLAY, CB_RESETCONTENT, 0, 0);
        for (const auto& item : state.displays) {
            wchar_t label[112]{};
            swprintf_s(label, L"%ls (%d × %d)%ls", item.name.c_str(), item.bounds.width, item.bounds.height,
                       item.primary ? localize_ui_text(L" - Primary") : L"");
            SendDlgItemMessageW(state.dialog, IDC_TEST_CARD_DISPLAY, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
        }
    }
    const auto index = display ? display - state.displays.data() : -1;
    SendDlgItemMessageW(state.dialog, IDC_TEST_CARD_DISPLAY, CB_SETCURSEL, index, 0);
    EnableWindow(GetDlgItem(state.dialog, IDC_TEST_CARD_DISPLAY), !state.displays.empty());
    EnableWindow(GetDlgItem(state.dialog, IDC_TEST_CARD_VISIBLE), display != nullptr);
    const auto& rect = state.settings.rect;
    const int values[] = {rect.x, rect.y, rect.width, rect.height};
    for (std::size_t i = 0; i < std::size(kGeometryFields); ++i) {
        EnableWindow(GetDlgItem(state.dialog, kGeometryFields[i]), display != nullptr);
        SetDlgItemInt(state.dialog, kGeometryFields[i], values[i], TRUE);
    }
    state.syncing = false;
}

bool read_geometry(HWND dialog, TestCardRect& rect) {
    int* fields[] = {&rect.x, &rect.y, &rect.width, &rect.height};
    for (std::size_t i = 0; i < std::size(kGeometryFields); ++i) {
        wchar_t text[16]{};
        GetDlgItemTextW(dialog, kGeometryFields[i], text, static_cast<int>(std::size(text)));
        wchar_t* end = nullptr;
        errno = 0;
        const long value = std::wcstol(text, &end, 10);
        if (end == text || *end || errno == ERANGE || value < (std::numeric_limits<int>::min)() ||
            value > (std::numeric_limits<int>::max)()) return false;
        *fields[i] = static_cast<int>(value);
    }
    return true;
}

INT_PTR CALLBACK settings_proc(HWND dialog, UINT message, WPARAM wp, LPARAM) {
    try {
        auto* display = match_test_card_display(state.displays, state.settings.display);
        if (message == WM_INITDIALOG) {
            state.dialog = dialog;
            for (const int id : kGeometryFields) SendDlgItemMessageW(dialog, id, EM_SETLIMITTEXT, 11, 0);
            sync_controls(display, true);
            update_card(display);
            return TRUE;
        }
        if (message == WM_NCDESTROY) state.dialog = nullptr;
        if (message != WM_COMMAND || state.syncing) return FALSE;
        const auto id = LOWORD(wp), event = HIWORD(wp);
        if (id == IDCANCEL) {
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        }
        if (id == IDC_TEST_CARD_VISIBLE && event == BN_CLICKED) {
            state.visible = IsDlgButtonChecked(dialog, id) == BST_CHECKED;
            update_card(display);
            return TRUE;
        }
        if (id == IDC_TEST_CARD_DISPLAY && event == CBN_SELCHANGE) {
            const auto index = SendDlgItemMessageW(dialog, id, CB_GETCURSEL, 0, 0);
            if (index < 0 || static_cast<std::size_t>(index) >= state.displays.size()) return TRUE;
            display = select_test_card_display(state.displays, state.displays[static_cast<std::size_t>(index)].name);
            if (display) clamp_settings(*display, state.settings.rect);
            sync_controls(display, false);
            update_card(display);
            return TRUE;
        }
        for (const int field : kGeometryFields) {
            if (id != field || !display) continue;
            if (event == EN_CHANGE) {
                TestCardRect requested{};
                if (read_geometry(dialog, requested)) {
                    clamp_settings(*display, requested);
                    update_card(display);
                } else SetDlgItemTextW(dialog, IDC_TEST_CARD_STATUS, localize_ui_text(L"Enter an integer in each position and size field."));
                return TRUE;
            }
            if (event == EN_KILLFOCUS) {
                sync_controls(display, false);
                update_card(display);
                return TRUE;
            }
        }
    } catch (const std::bad_alloc&) {
        SetDlgItemTextW(dialog, IDC_TEST_CARD_STATUS, localize_ui_text(L"The test card settings could not be updated."));
        return TRUE;
    }
    return FALSE;
}

void refresh_displays() {
    std::vector<Display> raw;
    {
        PhysicalDpiScope dpi;
        if (!dpi || FAILED(enumerate_displays(raw))) return;
    }
    std::vector<TestCardDisplay> displays;
    displays.reserve(raw.size());
    for (auto& item : raw) {
        const RECT& r = item.bounds;
        if (r.right - r.left < static_cast<LONG>(kTestCardColors.size()) || r.bottom <= r.top) continue;
        displays.push_back({std::move(item.name), {r.left, r.top, r.right - r.left, r.bottom - r.top}, item.primary});
    }
    const auto* previous = match_test_card_display(state.displays, state.settings.display);
    const auto* selected = select_test_card_display(displays, state.settings.display, previous);
    if (selected) clamp_settings(*selected, state.settings.rect);
    state.displays.swap(displays);
    sync_controls(selected, true);
    update_card(selected);
}
}

HRESULT show_test_card_settings(HWND owner) {
    try {
        if (!state.loaded) load_settings();
        refresh_displays();
        const auto result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_TEST_CARD), owner, settings_proc, 0);
        return result == -1 ? window_error() : S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

void refresh_test_card_displays() {
    if (!state.loaded) return;
    try { refresh_displays(); }
    catch (const std::bad_alloc&) {
        if (state.dialog) SetDlgItemTextW(state.dialog, IDC_TEST_CARD_STATUS, localize_ui_text(L"The test card settings could not be updated."));
    }
}

void close_test_card() {
    if (state.window) DestroyWindow(state.window);
    state.window = nullptr;
    state.visible = false;
}
}
