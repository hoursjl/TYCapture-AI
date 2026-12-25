#include "image_controls.h"
#include "agent_dispatch.h"
#include "camera_control_settings.h"
#include "ui_localization.h"
#include "resource.h"
#include <commctrl.h>
#include <limits>

namespace tycapture {
namespace {
struct Property { const wchar_t* name; long id; ControlKind kind; };
constexpr Property properties[] = {
    {L"Brightness", VideoProcAmp_Brightness, ControlKind::VideoProcAmp},
    {L"Contrast", VideoProcAmp_Contrast, ControlKind::VideoProcAmp},
    {L"Hue", VideoProcAmp_Hue, ControlKind::VideoProcAmp},
    {L"Saturation", VideoProcAmp_Saturation, ControlKind::VideoProcAmp},
    {L"Sharpness", VideoProcAmp_Sharpness, ControlKind::VideoProcAmp},
    {L"Gamma", VideoProcAmp_Gamma, ControlKind::VideoProcAmp},
    {L"Color enable", VideoProcAmp_ColorEnable, ControlKind::VideoProcAmp},
    {L"White balance", VideoProcAmp_WhiteBalance, ControlKind::VideoProcAmp},
    {L"Backlight compensation", VideoProcAmp_BacklightCompensation, ControlKind::VideoProcAmp},
    {L"Gain", VideoProcAmp_Gain, ControlKind::VideoProcAmp},
    {L"Pan", CameraControl_Pan, ControlKind::Camera}, {L"Tilt", CameraControl_Tilt, ControlKind::Camera},
    {L"Roll", CameraControl_Roll, ControlKind::Camera}, {L"Zoom", CameraControl_Zoom, ControlKind::Camera},
    {L"Exposure", CameraControl_Exposure, ControlKind::Camera}, {L"Iris", CameraControl_Iris, ControlKind::Camera},
    {L"Focus", CameraControl_Focus, ControlKind::Camera}
};
struct ToneDialog {
    HWND owner;
    PreviewTone tone;
    PreviewToneChanged changed;
};
struct Context {
    Preview* preview;
    std::uint64_t session;
    ToneDialog tone;
    VideoControl control{};
    bool available = false;
    bool dragging = false;
};

HRESULT command(Context& context, HWND dialog, AgentCommandKind kind, long value, long flags, AgentResponse& response) {
    if (!context.preview) return VFW_E_NOT_CONNECTED;
    const LRESULT selected = SendDlgItemMessageW(dialog, IDC_IMAGE_PROPERTY, CB_GETCURSEL, 0, 0);
    if (selected < 0 || static_cast<size_t>(selected) >= sizeof(properties) / sizeof(properties[0])) return E_INVALIDARG;
    AgentCommand request{};
    request.kind = kind;
    request.expected_session = context.session;
    request.control_kind = properties[selected].kind;
    request.property = properties[selected].id;
    request.value = value;
    request.flags = flags;
    return execute_agent_command(*context.preview, request, response);
}

void display_tone(HWND dialog, PreviewTone tone) {
    SendDlgItemMessageW(dialog, IDC_PREVIEW_GAMMA, TBM_SETPOS, TRUE, tone.gamma);
    SendDlgItemMessageW(dialog, IDC_PREVIEW_WHITE, TBM_SETPOS, TRUE, tone.white);
    wchar_t value[16];
    swprintf_s(value, L"%d.%02d", tone.gamma / 100, tone.gamma % 100);
    SetDlgItemTextW(dialog, IDC_PREVIEW_GAMMA_VALUE, value);
    swprintf_s(value, L"%d%%", tone.white);
    SetDlgItemTextW(dialog, IDC_PREVIEW_WHITE_VALUE, value);
}

void initialize_tone(HWND dialog, PreviewTone tone) {
    SendDlgItemMessageW(dialog, IDC_PREVIEW_GAMMA, TBM_SETRANGE, TRUE,
                        MAKELPARAM(PreviewTone::min_gamma, PreviewTone::max_gamma));
    SendDlgItemMessageW(dialog, IDC_PREVIEW_WHITE, TBM_SETRANGE, TRUE,
                        MAKELPARAM(PreviewTone::min_white, PreviewTone::max_white));
    display_tone(dialog, tone);
}

bool handle_tone(HWND dialog, ToneDialog& context, UINT message, WPARAM wp, LPARAM lp) {
    const bool reset = message == WM_COMMAND && LOWORD(wp) == IDC_PREVIEW_TONE_RESET;
    const auto slider = reinterpret_cast<HWND>(lp);
    const bool adjust = message == WM_HSCROLL && slider &&
        (slider == GetDlgItem(dialog, IDC_PREVIEW_GAMMA) || slider == GetDlgItem(dialog, IDC_PREVIEW_WHITE));
    if (!reset && !adjust) return false;
    const PreviewTone tone = reset ? PreviewTone{} : PreviewTone{
        static_cast<int>(SendDlgItemMessageW(dialog, IDC_PREVIEW_GAMMA, TBM_GETPOS, 0, 0)),
        static_cast<int>(SendDlgItemMessageW(dialog, IDC_PREVIEW_WHITE, TBM_GETPOS, 0, 0))};
    display_tone(dialog, tone);
    context.changed(context.owner, tone);
    return true;
}

void refresh(HWND dialog, Context& context) {
    AgentResponse response{};
    const HRESULT hr = command(context, dialog, AgentCommandKind::GetControl, 0, 0, response);
    context.available = SUCCEEDED(hr);
    if (FAILED(hr)) {
        EnableWindow(GetDlgItem(dialog, IDC_IMAGE_SLIDER), FALSE);
        EnableWindow(GetDlgItem(dialog, IDC_IMAGE_AUTO), FALSE);
        EnableWindow(GetDlgItem(dialog, IDC_IMAGE_RESET), FALSE);
        SetDlgItemTextW(dialog, IDC_IMAGE_VALUE, L"");
        wchar_t message[100]{};
        if (hr == VFW_E_NOT_CONNECTED) wcscpy_s(message, L"当前没有可调节的单路摄像头。");
        else swprintf_s(message, L"属性不可用（0x%08lX）", static_cast<unsigned long>(hr));
        SetDlgItemTextW(dialog, IDC_IMAGE_STATUS, localize_ui_text(message));
        return;
    }
    context.control = response.control;
    const auto& control = context.control;
    EnableWindow(GetDlgItem(dialog, IDC_IMAGE_RESET), default_control_mode(control) != 0);
    const long long span = static_cast<long long>(control.maximum) - control.minimum;
    const long long steps = control.step > 0 && span >= 0 ? span / control.step : -1;
    const bool valid_range = steps >= 0 && steps <= (std::numeric_limits<int>::max)() &&
        control.value >= control.minimum && control.value <= control.maximum;
    const bool manual = (control.flags & VideoProcAmp_Flags_Manual) != 0;
    SendDlgItemMessageW(dialog, IDC_IMAGE_SLIDER, TBM_SETRANGEMIN, FALSE, 0);
    SendDlgItemMessageW(dialog, IDC_IMAGE_SLIDER, TBM_SETRANGEMAX, TRUE, valid_range ? static_cast<LPARAM>(steps) : 0);
    SendDlgItemMessageW(dialog, IDC_IMAGE_SLIDER, TBM_SETPOS, TRUE, valid_range ? static_cast<LPARAM>((static_cast<long long>(control.value) - control.minimum) / control.step) : 0);
    EnableWindow(GetDlgItem(dialog, IDC_IMAGE_SLIDER), valid_range && manual && (control.capabilities & VideoProcAmp_Flags_Manual));
    CheckDlgButton(dialog, IDC_IMAGE_AUTO, (control.flags & VideoProcAmp_Flags_Auto) ? BST_CHECKED : BST_UNCHECKED);
    EnableWindow(GetDlgItem(dialog, IDC_IMAGE_AUTO), (control.capabilities & VideoProcAmp_Flags_Auto) && (control.capabilities & VideoProcAmp_Flags_Manual));
    wchar_t value[128]{};
    swprintf_s(value, L"值：%ld    范围：%ld 至 %ld", control.value, control.minimum, control.maximum);
    SetDlgItemTextW(dialog, IDC_IMAGE_VALUE, value);
    SetDlgItemTextW(dialog, IDC_IMAGE_STATUS, valid_range ? L"" : L"手动范围不可用");
}

void apply(HWND dialog, Context& context, long value, long flags, AgentCommandKind kind = AgentCommandKind::SetControl) {
    AgentResponse response{};
    const HRESULT hr = command(context, dialog, kind, value, flags, response);
    refresh(dialog, context);
    if (FAILED(hr)) {
        wchar_t message[100]{};
        swprintf_s(message, L"设置被拒绝（0x%08lX）", static_cast<unsigned long>(hr));
        SetDlgItemTextW(dialog, IDC_IMAGE_STATUS, localize_ui_text(message));
    } else if (FAILED(response.control_save_status)) {
        MessageBoxW(dialog, localize_ui_text(L"The camera default was applied but could not be saved."),
                    localize_ui_text(L"Restore default"), MB_OK | MB_ICONWARNING);
    }
}

INT_PTR CALLBACK dialog_proc(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    auto* context = reinterpret_cast<Context*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (message == WM_INITDIALOG) {
        context = reinterpret_cast<Context*>(lp);
        SetWindowLongPtrW(dialog, DWLP_USER, lp);
        initialize_tone(dialog, context->tone.tone);
        SetDlgItemTextW(dialog, IDC_IMAGE_RESET, localize_ui_text(L"Restore default"));
        for (const auto& property : properties) SendDlgItemMessageW(dialog, IDC_IMAGE_PROPERTY, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(localize_ui_text(property.name)));
        SendDlgItemMessageW(dialog, IDC_IMAGE_PROPERTY, CB_SETCURSEL, 0, 0);
        EnableWindow(GetDlgItem(dialog, IDC_IMAGE_PROPERTY), context->preview != nullptr);
        EnableWindow(GetDlgItem(dialog, IDC_IMAGE_REFRESH), context->preview != nullptr);
        EnableWindow(GetDlgItem(dialog, IDC_IMAGE_DRIVER_PROPERTIES), context->preview != nullptr);
        refresh(dialog, *context);
        if (context->preview) SetTimer(dialog, 1, 1000, nullptr);
        return TRUE;
    }
    if (!context) return FALSE;
    if (handle_tone(dialog, context->tone, message, wp, lp)) return TRUE;
    if (message == WM_TIMER && wp == 1) { if (!context->dragging) refresh(dialog, *context); return TRUE; }
    if (message == WM_HSCROLL && reinterpret_cast<HWND>(lp) == GetDlgItem(dialog, IDC_IMAGE_SLIDER) && context->available) {
        const UINT action = LOWORD(wp);
        if (action == TB_THUMBTRACK) { context->dragging = true; return TRUE; }
        if (action == TB_ENDTRACK || action == TB_LINEUP || action == TB_LINEDOWN || action == TB_PAGEUP || action == TB_PAGEDOWN || action == TB_TOP || action == TB_BOTTOM) {
            context->dragging = false;
            const long long position = SendDlgItemMessageW(dialog, IDC_IMAGE_SLIDER, TBM_GETPOS, 0, 0);
            const long long value = static_cast<long long>(context->control.minimum) + position * context->control.step;
            if (value >= (std::numeric_limits<long>::min)() && value <= (std::numeric_limits<long>::max)()) apply(dialog, *context, static_cast<long>(value), VideoProcAmp_Flags_Manual);
        }
        return TRUE;
    }
    if (message == WM_COMMAND) {
        if (LOWORD(wp) == IDC_IMAGE_DRIVER_PROPERTIES && context->preview) {
            // Pause polling while the driver's native modal pages are open.
            KillTimer(dialog, 1);
            const HRESULT hr = context->preview->show_device_properties(dialog);
            refresh(dialog, *context);
            if (FAILED(hr)) {
                wchar_t error[96];
                swprintf_s(error, L"驱动属性不可用（0x%08lX）", static_cast<unsigned long>(hr));
                SetDlgItemTextW(dialog, IDC_IMAGE_STATUS, error);
            }
            SetTimer(dialog, 1, 1000, nullptr);
            return TRUE;
        }
        if (LOWORD(wp) == IDC_IMAGE_PROPERTY && HIWORD(wp) == CBN_SELCHANGE) { context->dragging = false; refresh(dialog, *context); return TRUE; }
        if (LOWORD(wp) == IDC_IMAGE_REFRESH) { refresh(dialog, *context); return TRUE; }
        if (LOWORD(wp) == IDC_IMAGE_RESET && HIWORD(wp) == BN_CLICKED && context->available) {
            apply(dialog, *context, 0, 0, AgentCommandKind::ResetControl);
            return TRUE;
        }
        if (LOWORD(wp) == IDC_IMAGE_AUTO && context->available) {
            apply(dialog, *context, context->control.value, IsDlgButtonChecked(dialog, IDC_IMAGE_AUTO) == BST_CHECKED ? VideoProcAmp_Flags_Auto : VideoProcAmp_Flags_Manual);
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
    }
    if (message == WM_CLOSE) { EndDialog(dialog, IDCANCEL); return TRUE; }
    return FALSE;
}

INT_PTR CALLBACK tone_dialog_proc(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    auto* context = reinterpret_cast<ToneDialog*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (message == WM_INITDIALOG) {
        context = reinterpret_cast<ToneDialog*>(lp);
        SetWindowLongPtrW(dialog, DWLP_USER, lp);
        initialize_tone(dialog, context->tone);
        return TRUE;
    }
    if (!context) return FALSE;
    if (message == WM_COMMAND && LOWORD(wp) == IDCANCEL) {
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    }
    return handle_tone(dialog, *context, message, wp, lp);
}
}

HRESULT show_image_controls(HWND owner, Preview* preview, PreviewTone tone, PreviewToneChanged changed) {
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_BAR_CLASSES};
    if (!InitCommonControlsEx(&controls)) return E_FAIL;
    Context context{preview, preview ? preview->session_id() : 0, {owner, tone, changed}};
    if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_IMAGE_CONTROLS), owner, dialog_proc, reinterpret_cast<LPARAM>(&context)) != -1) return S_OK;
    const DWORD error = GetLastError();
    return error ? HRESULT_FROM_WIN32(error) : E_FAIL;
}

HRESULT show_preview_tone(HWND owner, PreviewTone tone, PreviewToneChanged changed) {
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_BAR_CLASSES};
    if (!InitCommonControlsEx(&controls)) return E_FAIL;
    ToneDialog context{owner, tone, changed};
    return DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_PREVIEW_TONE), owner,
                           tone_dialog_proc, reinterpret_cast<LPARAM>(&context)) == -1 ? E_FAIL : S_OK;
}
}
