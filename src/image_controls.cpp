#include "image_controls.h"
#include "auto_tune_session.h"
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
    AutoTuneSession& tune;
    std::wstring tune_status, tune_report, tune_error;
    bool tune_was_busy = false;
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

void tune_feedback(HWND dialog, Context& context) {
    auto& tune = context.tune;
    const auto busy = tune.busy();
    const auto text = localize_ui_text;
    if (busy != context.tune_was_busy) {
        for (const auto id : {IDC_IMAGE_PROPERTY, IDC_IMAGE_REFRESH, IDC_IMAGE_DRIVER_PROPERTIES, IDC_IMAGE_SLIDER,
                              IDC_IMAGE_AUTO, IDC_IMAGE_RESET, IDC_PREVIEW_GAMMA, IDC_PREVIEW_WHITE, IDC_PREVIEW_TONE_RESET}) {
            EnableWindow(GetDlgItem(dialog, id), !busy && (context.preview || id == IDC_PREVIEW_GAMMA ||
                id == IDC_PREVIEW_WHITE || id == IDC_PREVIEW_TONE_RESET));
        }
        if (!busy) refresh(dialog, context);
    }
    context.tune_was_busy = busy;
    const auto ready = tune.ready(tune.session_id());
    EnableWindow(GetDlgItem(dialog, IDC_TUNE_START), !busy && SUCCEEDED(ready));
    EnableWindow(GetDlgItem(dialog, IDC_TUNE_UNDO), tune.can_undo());
    EnableWindow(GetDlgItem(dialog, IDC_TUNE_CANCEL), busy);
    std::wstring status;
    std::wstring report;
    if (busy) {
        const auto& result = tune.live_result();
        const bool generic = result.classification.mode == TuneMode::Generic;
        status = text(generic ? L"Generic mode" : L"Test card mode");
        status += L"  ·  ";
        status += tune.stage() == TuneStage::Manual && generic ? text(L"Testing manual exposure") : auto_tune_progress(tune.stage());
        if (tune.stage() != TuneStage::Baseline) {
            wchar_t value[24]{};
            swprintf_s(value, L"  %.2f", result.after_score);
            status += value;
        }
        if (generic) status += std::wstring(L"\r\n")+text(L"Use the test card for more accurate color calibration.");
    } else {
        if (!context.tune_error.empty()) status = context.tune_error;
        else if (ready == VFW_E_NOT_CONNECTED || ready == VFW_E_WRONG_STATE) status = text(L"Start or resume preview first.");
        else if (FAILED(ready)) status = text(L"Select an LED region first.");
        else if (const auto* last = tune.last_result()) status = text(SUCCEEDED(last->status) ? L"Auto tune complete" : L"See auto tune details");
        if (const auto* last = tune.last_result()) report = auto_tune_result_text(*last);
    }
    if (context.tune_status != status) {
        context.tune_status = std::move(status);
        SetDlgItemTextW(dialog, IDC_TUNE_STATUS, context.tune_status.c_str());
    }
    if (context.tune_report != report) {
        context.tune_report = std::move(report);
        SetDlgItemTextW(dialog, IDC_TUNE_REPORT, context.tune_report.c_str());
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
        SetDlgItemTextW(dialog, IDC_TUNE_START, localize_ui_text(L"Auto tune"));
        SetDlgItemTextW(dialog, IDC_TUNE_UNDO, localize_ui_text(L"Undo auto tune"));
        SetDlgItemTextW(dialog, IDC_TUNE_CANCEL, localize_ui_text(L"Cancel"));
        SetDlgItemTextW(dialog, IDC_TUNE_MONITOR, localize_ui_text(L"Monitor ambient light"));
        CheckDlgButton(dialog, IDC_TUNE_MONITOR, context->tune.monitor() ? BST_CHECKED : BST_UNCHECKED);
        tune_feedback(dialog, *context);
        SetTimer(dialog, 2, 120, nullptr);
        if (context->preview) SetTimer(dialog, 1, 1000, nullptr);
        return TRUE;
    }
    if (!context) return FALSE;
    if (message == WM_CLOSE || (message == WM_COMMAND && LOWORD(wp) == IDCANCEL)) {
        context->tune.cancel();
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    }
    if (message == WM_TIMER && wp == 2) { tune_feedback(dialog, *context); return TRUE; }
    if (message == WM_COMMAND) {
        const auto id = LOWORD(wp);
        const auto session = context->tune.session_id();
        if (id == IDC_TUNE_START || id == IDC_TUNE_UNDO) {
            const HRESULT hr = id == IDC_TUNE_START ? context->tune.start(session) : context->tune.undo(session);
            context->tune_error.clear();
            if (FAILED(hr)) {
                wchar_t code[24]{};
                swprintf_s(code, L" (0x%08lX)", static_cast<unsigned long>(hr));
                context->tune_error = std::wstring(localize_ui_text(L"Auto tune operation failed"))+code;
            } else if (id == IDC_TUNE_UNDO) context->tune_error = localize_ui_text(L"Original settings restored.");
            tune_feedback(dialog, *context);
            return TRUE;
        }
        if (id == IDC_TUNE_CANCEL) { context->tune.cancel(); tune_feedback(dialog, *context); return TRUE; }
        if (id == IDC_TUNE_MONITOR) {
            context->tune.set_monitor(IsDlgButtonChecked(dialog, id) == BST_CHECKED);
            return TRUE;
        }
    }
    if (context->tune.busy() && (message == WM_COMMAND || message == WM_HSCROLL || message == WM_TIMER)) return TRUE;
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
            context->tune.set_driver_dialog(true);
            const HRESULT hr = context->preview->show_device_properties(dialog);
            context->tune.set_driver_dialog(false);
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
    }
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

HRESULT show_image_controls(HWND owner, Preview* preview, PreviewTone tone, PreviewToneChanged changed, AutoTuneSession& tune) {
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_BAR_CLASSES};
    if (!InitCommonControlsEx(&controls)) return E_FAIL;
    Context context{preview, preview ? preview->session_id() : 0, {owner, tone, changed}, tune, {}, {}, {}};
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
