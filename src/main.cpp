#include "device_catalog.h"
#include "device_settings.h"
#include "preview.h"
#include "image_encode.h"
#include "clipboard_image.h"
#include "numbered_snapshot.h"
#include "snapshot_worker.h"
#include "snapshot_timestamp.h"
#include "snapshot_settings.h"
#include "still_settings.h"
#include "paused_render.h"
#include "crosshair.h"
#include "image_controls.h"
#include "auto_tune_session.h"
#include "recording_progress.h"
#include "recording_settings.h"
#include "recording_target.h"
#include "startup_options.h"
#include "capture_folder.h"
#include "display_catalog.h"
#include "test_card_window.h"
#include "view_settings.h"
#include "video_layout.h"
#include "split_capture.h"
#include "split_zoom.h"
#include "split_hevc_recording.h"
#include "split_audio_capture.h"
#include "pipe_server.h"
#include "resource.h"
#include "version.h"
#include "ui_localization.h"
#include "zoom_ratio.h"
#include "minimal_window.h"
#include "embedded_help.h"
#include "focus_selection.h"
#include "candidate_selection.h"
#include "focus_candidate_worker.h"
#include "tracking_controller.h"
#include "auto_tracking_controller.h"
#include "online_update.h"

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <dbt.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <pathcch.h>
#include <mferror.h>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace tycapture {
inline BOOL set_localized_window_text(HWND hwnd, LPCWSTR text) {
    return ::SetWindowTextW(hwnd, localize_ui_text(text));
}

inline int show_localized_message(HWND hwnd, LPCWSTR text, LPCWSTR title, UINT type) {
    return ::MessageBoxW(hwnd, localize_ui_text(text), localize_ui_text(title), type);
}
}

#define SetWindowTextW(hwnd, text) tycapture::set_localized_window_text((hwnd), (text))
#define MessageBoxW(hwnd, text, title, type) tycapture::show_localized_message((hwnd), (text), (title), (type))
#define AppendMenuW(menu, flags, id, text) AppendMenuW((menu), (flags), (id), tycapture::localize_ui_text((text)))

namespace {
constexpr INT_PTR kDeviceList = 100;
constexpr INT_PTR kRefresh = 101;
constexpr INT_PTR kPreview = 102;
constexpr INT_PTR kStop = 103;
constexpr INT_PTR kProperties = 104;
constexpr INT_PTR kSnapshot = 105;
constexpr INT_PTR kRecord = 106;
constexpr INT_PTR kEndRecord = 107;
constexpr INT_PTR kAudioList = 108;
constexpr INT_PTR kFormatList = 117;
constexpr INT_PTR kVideoSurface = 113;
constexpr INT_PTR kExitFullscreen = 114;
constexpr INT_PTR kShowTitle = 115;
constexpr INT_PTR kRecordingInfo = 116;
constexpr INT_PTR kRecordIndicator = 118;
constexpr UINT kViewFullscreen = 200;
constexpr UINT kViewTopmost = 201;
constexpr UINT kViewAspect = 202;
constexpr UINT kExitFullscreenKey = 203;
constexpr UINT kViewChrome = 204;
constexpr UINT kClipboardMode = 205;
constexpr UINT kTimedStart = 206;
constexpr UINT kTimedStop = 207;
constexpr UINT kSnapshotSetup = 208;
constexpr UINT kViewPause = 209;
constexpr UINT kImageControls = 210;
constexpr UINT kRecordLimit = 211;
constexpr UINT kAudioProperties = 212;
constexpr UINT kAudioFormat = 213;
constexpr UINT kAudioMonitor = 214;
constexpr UINT kMonitorDown = 215;
constexpr UINT kMonitorUp = 216;
constexpr UINT kMonitorMute = 217;
constexpr UINT kAudioCodecProperties = 218;
constexpr UINT kHevcBitrate = 219;
constexpr UINT kOpenVideoFolder = 220;
constexpr UINT kOpenSnapshotFolder = 221;
constexpr UINT kViewZoom = 222;
constexpr UINT kAspectSource = 223;
constexpr UINT kAspect4x3 = 224;
constexpr UINT kAspect16x9 = 225;
constexpr UINT kAspect16x10 = 226;
constexpr UINT kAspectSquare = 227;
constexpr UINT kRestorePreviewSize = 228;
constexpr UINT kDeviceMirror = 229;
constexpr UINT kDeviceFlip = 230;
constexpr UINT kAviMasterNone = 231;
constexpr UINT kAviMasterVideo = 232;
constexpr UINT kAviMasterAudio = 233;
constexpr UINT kStillSnapshot = 234;
constexpr UINT kStillFormat = 235;
constexpr UINT kStillDuringRecord = 236;
constexpr UINT kTimedStill = 237;
constexpr UINT kExternalStill = 238;
constexpr UINT kViewMinimal = 239;
constexpr UINT kExternalDuringRecord = 240;
constexpr UINT kWindowlessPreview = 241;
constexpr UINT kCrosshair = 242;
constexpr UINT kHelpContents = 243;
constexpr UINT kFocusSelect = 269;
constexpr UINT kFocusClear = 270;
constexpr UINT kFocusCandidates = 271;
constexpr UINT kFocusTrackStart = 272;
constexpr UINT kFocusTrackStop = 273;
constexpr UINT kPreviewTone = 274;
constexpr UINT kCheckForUpdate = 275;
constexpr UINT kTestCard = 276;
constexpr UINT kCancelAutoTune = 277;
constexpr UINT kToggleAutoTune = 278;
constexpr UINT kHelpAbout = 244;
constexpr UINT kRememberControls = 246;
constexpr UINT kSnapshotTimestamp = 247;
constexpr UINT kSplitPreview2 = 251;
constexpr UINT kSplitPreview4 = 252;
constexpr UINT kSplitSetup = 253;
constexpr UINT kSoftwareMirror = 254;
constexpr UINT kSplitMirrorBase = 255;
constexpr UINT kMonitorDefault = 299;
constexpr UINT kMonitorBase = 300;
constexpr size_t kMonitorLimit = 256;
constexpr UINT kAudioMixerBase = 30000;
constexpr UINT kAudioCodecBase = 40000;
constexpr UINT kVideoCodecBase = 50000;
constexpr UINT kVideoCodecProperties = 245;
constexpr UINT_PTR kPipeTimer = 1;
constexpr UINT_PTR kSnapshotTimer = 2;
constexpr UINT_PTR kRecordTimer = 3;
constexpr UINT_PTR kStartupTimer = 4;
constexpr UINT_PTR kStillTimer = 5;
constexpr UINT_PTR kExternalTimer = 6;
constexpr UINT_PTR kRecordIndicatorTimer = 7;
constexpr UINT_PTR kUpdateTimer = 8;
constexpr UINT kStartupCommand = WM_APP + 1;
HWND list, audio_list, format_list, display, status, exit_fullscreen, show_title, recording_info;
HWND record_indicator = nullptr;
bool record_indicator_active = false;
bool record_indicator_on = false;
HBRUSH record_red_brush = nullptr;
HMENU main_menu, file_menu, view_menu, aspect_menu, monitor_menu, flip_menu, renderer_menu, capture_menu, audio_mixer_menu, audio_codec_menu, video_codec_menu, avi_master_menu, help_menu;
WINDOWPLACEMENT window_placement{sizeof(WINDOWPLACEMENT)};
LONG_PTR window_style = 0;
LONG_PTR chrome_bits = 0;
bool fullscreen = false;
bool chrome_hidden = false;
bool always_on_top = false;
bool minimal_mode = false;
int minimal_pointer_hit = HTNOWHERE;
POINT minimal_pointer_start{};
RECT minimal_pointer_window{};
WINDOWPLACEMENT minimal_placement{sizeof(WINDOWPLACEMENT)};
LONG_PTR minimal_style = 0;
std::vector<HWND> minimal_hidden_controls;
long minimal_aspect_w = 16;
long minimal_aspect_h = 9;
unsigned int aspect_choice = 0;
bool clipboard_mode = false;
bool snapshot_timestamp = false;
bool shown_paused = false;
bool timed_running = false;
bool timed_clipboard = false;
std::uint64_t timed_session = 0;
std::uint64_t timed_generation = 0;
std::wstring timed_path;
tycapture::ImageFormat timed_format = tycapture::ImageFormat::Png;
std::wstring snapshot_path;
tycapture::ImageFormat snapshot_format = tycapture::ImageFormat::Png;
bool snapshot_settings_saved = true;
unsigned int record_limit_seconds = 0;
unsigned int hevc_bitrate_mbps = 0;
tycapture::AviMaster avi_master = tycapture::AviMaster::None;
std::uint64_t record_started_ms = 0;
std::uint64_t record_last_status_ms = 0;
std::wstring recording_path;
tycapture::RecordingTarget recording_target;
bool has_recording_target = false;
bool recording_target_saved = true;
tycapture::RecordingFormat recording_format = tycapture::RecordingFormat::Avi;
tycapture::RecordingFormat selected_format = tycapture::RecordingFormat::HevcMp4;
bool record_starting = false;
bool record_stopping = false;
bool record_auto_stopping = false;
bool monitor_transition = false;
bool still_pending = false;
bool still_encoding = false;
bool manual_snapshot_encoding = false;
bool manual_snapshot_settings_saved = true;
bool still_during_recording = false;
bool timed_still = false;
bool timed_shared_external = false;
bool still_from_timed = false;
bool external_listening = false, external_encoding = false, external_clipboard = false;
bool external_during_recording = false, external_drain = false;
std::uint64_t external_session = 0, external_sequence = 0;
std::wstring external_path;
tycapture::ImageFormat external_format = tycapture::ImageFormat::Png;
bool still_clipboard = false;
std::uint64_t still_session = 0, still_deadline = 0;
std::wstring still_path;
tycapture::ImageFormat still_format = tycapture::ImageFormat::Png;
tycapture::StartupOptions startup_options;
std::uint64_t startup_tick = 0, startup_due = 0, startup_deadline = 0;
bool automatic_recording = false;
bool event_monitor_ready = false;
int application_exit_code = 0;
long last_monitor_volume = -1000;
std::vector<HWND> hidden_controls;
std::vector<tycapture::VideoDevice> devices;
std::vector<tycapture::VideoDevice> audio_devices;
std::vector<tycapture::VideoDevice> compressors;
std::vector<tycapture::VideoDevice> audio_compressors;
std::vector<tycapture::Display> menu_displays;
std::wstring selected_display;
std::uint64_t flip_menu_session = 0;
long flip_menu_mode = 0;
tycapture::DeviceSettings preferred_devices;
std::wstring selected_audio_compressor;
std::vector<tycapture::AudioInput> audio_mixer_inputs;
std::wstring audio_mixer_device;
std::uint64_t audio_mixer_session = 0;
LRESULT active_device = CB_ERR;
LRESULT active_audio = 0;
LRESULT active_compressor = 0;
tycapture::Preview preview;
tycapture::FocusTarget focus_target;
std::unique_ptr<tycapture::TrackingController> tracking_controller;
std::unique_ptr<tycapture::AutoTrackingController> auto_tracking_controller;
std::uint64_t auto_input_sequence=0,auto_source_session=0,auto_view_revision=0;
bool auto_source_split=false,auto_source_paused=false;
bool automatic_tracking_enabled() { return auto_tracking_controller && auto_tracking_controller->enabled(); }
std::shared_ptr<const tycapture::TrackingAnalyzedResult> tracking_render;
tycapture::VideoFrame tracking_initial_frame;
tycapture::VideoFrame tracking_scaled_frame;
std::uint64_t tracking_scaled_generation=0, tracking_scaled_sequence=0, tracking_scaled_tick=0;
tycapture::VideoFrameSource tracking_requested_source;
bool tracking_requested = false;
std::uint64_t tracking_input_sequence = 0;

bool tracking_live() {
    const auto state=focus_target.snapshot().tracking_state;
    return state==tycapture::TrackingState::Initializing || state==tycapture::TrackingState::Tracking ||
        state==tycapture::TrackingState::Suspect;
}

void cancel_focus_tracking(const char* reason) {
    if (tracking_controller && (tracking_requested || tracking_live())) tracking_controller->cancel(reason);
    tracking_requested=false; tracking_render.reset(); tracking_initial_frame={}; tracking_input_sequence=0;
    tracking_scaled_frame={}; tracking_scaled_sequence=0;
}
tycapture::FocusSelection focus_selection;
tycapture::CandidateSelection candidate_selection;
std::unique_ptr<tycapture::FocusCandidateWorker> candidate_worker;
std::wstring candidate_previous_status, candidate_progress_text;
tycapture::FocusTargetSnapshot focus_selection_base;
tycapture::SplitCapture split_capture;
tycapture::AutoTuneSession auto_tune(preview, split_capture, focus_target);
tycapture::SplitHevcRecording split_recorder;
tycapture::SplitAudioCapture split_audio_capture;
tycapture::VideoFrame split_frame;
bool split_preview_active = false;
bool split_recording = false;
std::uint64_t split_record_sequence = 0;
std::int64_t split_record_origin = 0;
// Agent pipe diagnostics: connection resets and transfer failures are appended here.
std::wstring agent_pipe_log_path() {
    PWSTR folder = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder)) || !folder) return std::wstring();
    std::wstring path = folder;
    CoTaskMemFree(folder);
    path += L"\\TYcapture-AI";
    CreateDirectoryW(path.c_str(), nullptr);
    path += L"\\agent-pipe.log";
    return path;
}
tycapture::PipeServer::Options agent_pipe_options() {
    tycapture::PipeServer::Options options;
    options.log_path = agent_pipe_log_path();
    return options;
}
tycapture::PipeServer agent_pipe({}, agent_pipe_options());
tycapture::SnapshotWorker snapshot_worker;
tycapture::PreviewTone preview_tone;
std::array<unsigned char, 256> preview_tone_curve{};
std::shared_ptr<tycapture::UpdateTask> update_task, ready_update;
const UINT setup_close_message = RegisterWindowMessageW(tycapture::kSetupCloseMessageName);
bool downloading_update = false;
unsigned int last_download_percent = 0;
struct SplitSetupResult { unsigned int slots = 2; std::vector<std::wstring> ids; };
SplitSetupResult last_split_setup;
INT_PTR CALLBACK split_setup_dialog(HWND dialog, UINT message, WPARAM wp, LPARAM lp);
void cancel_focus_selection(HWND hwnd);
void cancel_focus_candidates(HWND hwnd);
void sync_focus_target(HWND hwnd);
bool focus_pointer_message(HWND hwnd, const MSG& message);

void show_auto_tune_error(HRESULT hr) {
    if (hr == VFW_E_NOT_CONNECTED || hr == VFW_E_WRONG_STATE) {
        SetWindowTextW(status, L"Start or resume preview first.");
    } else if (hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) {
        SetWindowTextW(status, L"Select a focus target first.");
    } else {
        wchar_t message[128]{};
        swprintf_s(message, tycapture::localize_ui_text(L"Auto tune operation failed (0x%08lX)"), static_cast<unsigned long>(hr));
        SetWindowTextW(status, message);
    }
}

std::wstring auto_tune_status_summary(const tycapture::AutoTuneRequest& request) {
    if (FAILED(request.status)) return tycapture::auto_tune_result_text(request);
    const auto text = tycapture::localize_ui_text;
    const auto& result = request.result;
    const bool generic = result.classification.mode == tycapture::TuneMode::Generic;
    wchar_t summary[256]{};
    swprintf_s(summary, text(L"Auto tune complete (%ls)  Score %.2f → %.2f. Uncheck Auto tune to restore the original settings."),
        text(generic ? L"Generic mode" : result.classification.mode == tycapture::TuneMode::LedScreen ?
             L"Full-screen LED mode" : L"Test card mode"), result.before_score, result.after_score);
    std::wstring message(summary);
    if (FAILED(request.save_status)) message += std::wstring(L" ") + text(L"Camera settings could not be saved.");
    if (generic) message += std::wstring(L" ") + text(L"Use the test card for more accurate color calibration.");
    return message;
}

void load_preview_tone() {
    DWORD packed = 0, size = sizeof(packed);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", L"PreviewTone", RRF_RT_REG_DWORD,
                     nullptr, &packed, &size) != ERROR_SUCCESS) return;
    const tycapture::PreviewTone tone{static_cast<int>(LOWORD(packed)), static_cast<int>(HIWORD(packed))};
    if (!tone.valid()) return;
    preview_tone = tone;
    preview_tone_curve = tone.lookup();
}

void change_preview_tone(HWND hwnd, tycapture::PreviewTone tone) {
    if (!tone.valid() || (tone.gamma == preview_tone.gamma && tone.white == preview_tone.white)) return;
    preview_tone = tone;
    preview_tone_curve = tone.lookup();
    sync_focus_target(hwnd);
    InvalidateRect(display, nullptr, FALSE);
}

LSTATUS save_preview_tone() {
    const DWORD packed = MAKELONG(preview_tone.gamma, preview_tone.white);
    return RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", L"PreviewTone", REG_DWORD,
                           &packed, sizeof(packed));
}

void stop_split_preview(HWND hwnd) {
    (void)hwnd;
    if (!split_preview_active) return;
    auto_tune.cancel();
    cancel_focus_tracking("source_stopped");
    if (split_recording) { split_audio_capture.stop(); split_recorder.stop(); split_recording = false; }
    split_capture.stop();
    split_frame = {};
    split_preview_active = false;
    InvalidateRect(display, nullptr, TRUE);
    SetWindowTextW(status, L"Split preview stopped");
}

bool preview_reconfiguration_busy() {
    return auto_tune.busy() || preview.recording() || split_recording || record_starting || record_stopping || monitor_transition ||
        timed_running || still_pending || still_encoding || external_listening || external_encoding ||
        snapshot_worker.busy();
}

void offer_update_install(HWND hwnd) {
    if (preview_reconfiguration_busy()) {
        MessageBoxW(hwnd, L"新版已下载。请结束录像或截图任务，然后从帮助菜单安装更新。", L"在线更新", MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (MessageBoxW(hwnd, L"新版已通过校验。打开安装向导？安装向导会提示关闭正在运行的 TYcapture-AI。", L"在线更新",
                    MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES) return;
    // The confirmation dialog pumps messages, so recheck the capture state before closing.
    if (preview_reconfiguration_busy()) {
        SetWindowTextW(status, L"采集任务进行中，请稍后安装更新");
        return;
    }
    if (tycapture::launch_update(*ready_update)) {
        ready_update.reset();
        SetWindowTextW(status, L"更新安装向导已打开");
    } else {
        SetWindowTextW(status, L"无法打开安装向导，可从帮助菜单重试");
    }
}

void start_update_check(HWND hwnd) {
    if (ready_update) {
        offer_update_install(hwnd);
        return;
    }
    if (update_task) return;
    if (SetTimer(hwnd, kUpdateTimer, 200, nullptr)) update_task = tycapture::check_for_update();
    if (!update_task) {
        KillTimer(hwnd, kUpdateTimer);
        SetWindowTextW(status, L"无法启动更新检查");
        return;
    }
    EnableMenuItem(help_menu, kCheckForUpdate, MF_BYCOMMAND | MF_GRAYED);
    SetWindowTextW(status, L"正在检查 GitHub 上的更新…");
}

void poll_update(HWND hwnd) {
    if (!update_task) return;
    if (!update_task->completed.load(std::memory_order_acquire)) {
        const auto percent = update_task->percent.load(std::memory_order_relaxed);
        if (downloading_update && percent != last_download_percent) {
            last_download_percent = percent;
            const auto progress = std::wstring(L"正在下载更新… ") + std::to_wstring(percent) + L"%";
            SetWindowTextW(status, progress.c_str());
        }
        return;
    }

    KillTimer(hwnd, kUpdateTimer);
    auto completed = std::move(update_task);
    const bool downloaded = std::exchange(downloading_update, false);
    EnableMenuItem(help_menu, kCheckForUpdate, MF_BYCOMMAND | MF_ENABLED);
    if (FAILED(completed->result)) {
        wchar_t error[160];
        if (!downloaded && completed->result == HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) {
            SetWindowTextW(status, L"GitHub 暂无可在线安装的正式版本");
        } else {
            swprintf_s(error, L"%ls失败（0x%08lX）", downloaded ? L"下载或校验更新" : L"检查更新",
                       static_cast<unsigned long>(completed->result));
            SetWindowTextW(status, error);
        }
        return;
    }
    if (completed->result == S_FALSE) {
        SetWindowTextW(status, L"当前已是最新版本");
        return;
    }
    if (downloaded) {
        ready_update = std::move(completed);
        SetWindowTextW(status, L"更新已下载，可从帮助菜单安装");
        offer_update_install(hwnd);
        return;
    }
    const auto& version = completed->release.version;
    const auto prompt = L"发现 TYcapture-AI " + std::wstring(version.begin(), version.end()) + L"，现在下载？";
    SetWindowTextW(status, L"发现新版");
    EnableMenuItem(help_menu, kCheckForUpdate, MF_BYCOMMAND | MF_GRAYED);
    if (MessageBoxW(hwnd, prompt.c_str(), L"在线更新", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDYES &&
        SetTimer(hwnd, kUpdateTimer, 200, nullptr)) {
        update_task = tycapture::download_update(std::move(completed->release));
        if (update_task) {
            last_download_percent = 0;
            downloading_update = true;
            SetWindowTextW(status, L"正在下载更新…");
            return;
        }
        KillTimer(hwnd, kUpdateTimer);
        SetWindowTextW(status, L"无法启动更新下载");
    }
    EnableMenuItem(help_menu, kCheckForUpdate, MF_BYCOMMAND | MF_ENABLED);
}

HRESULT start_selected_preview() {
    const LRESULT selected = SendMessageW(list, CB_GETCURSEL, 0, 0);
    if (selected < 0 || static_cast<size_t>(selected) >= devices.size()) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    const HRESULT hr = preview.start(devices[static_cast<size_t>(selected)].id, display);
    active_device = SUCCEEDED(hr) ? selected : CB_ERR;
    return hr;
}

// Return whether any recording-related state is currently active.
static bool recording_indicator_state_active() {
    return preview.recording() || split_recording || record_starting || record_stopping;
}

// Keep the blinking REC dot synchronized with the recorder state machine.
static void sync_record_indicator(HWND hwnd) {
    const bool active = recording_indicator_state_active();
    if (active) {
        if (!record_indicator_active) {
            record_indicator_active = true;
            record_indicator_on = true;
            InvalidateRect(record_indicator, nullptr, TRUE);
            SetTimer(hwnd, kRecordIndicatorTimer, 500, nullptr);
        }
    } else if (record_indicator_active) {
        record_indicator_active = false;
        KillTimer(hwnd, kRecordIndicatorTimer);
    }
    // Keep video-only modes clear and reconcile visibility after their controls restore.
    const bool visible = active && !fullscreen && !minimal_mode;
    const bool shown = (GetWindowLongPtrW(record_indicator, GWL_STYLE) & WS_VISIBLE) != 0;
    if (visible != shown) ShowWindow(record_indicator, visible ? SW_SHOWNOACTIVATE : SW_HIDE);
}

HRESULT launch_split_preview(const std::vector<std::wstring>& ids, unsigned int slots) {
    if (preview.running() || preview.recording() || split_recording || record_starting || record_stopping || monitor_transition) return VFW_E_WRONG_STATE;
    if (ids.size() != slots || devices.size() < slots) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    const HRESULT hr = split_capture.start(ids, slots, 1280, 720, display);
    if (FAILED(hr)) return hr;
    split_preview_active = true;
    split_frame = {};
    wchar_t text[96]; swprintf_s(text, L"分屏预览已启动（%u 路）", slots);
    SetWindowTextW(status, text);
    InvalidateRect(display, nullptr, TRUE);
    return S_OK;
}

// Restore the previous source if the requested capture graph cannot start.
HRESULT switch_to_split_preview(HWND hwnd, const std::vector<std::wstring>& ids, unsigned int slots) {
    if (preview_reconfiguration_busy()) return VFW_E_WRONG_STATE;
    const std::wstring prior_single = preview.running() ? preview.device_id() : L"";
    const std::wstring prior_monitor = preview.audio_monitoring() ? preview.monitor_audio_id() : L"";
    std::vector<std::wstring> prior_split;
    const unsigned int prior_slots = split_preview_active ? split_capture.slots() : 0;
    for (unsigned int slot = 0; slot < prior_slots; ++slot) {
        tycapture::SplitSlotStatus source{};
        if (!split_capture.slot_status(slot, source)) return E_FAIL;
        prior_split.push_back(source.device_id);
    }
    if (prior_slots == slots && prior_split == ids) return S_FALSE;
    if (split_preview_active) stop_split_preview(hwnd);
    else if (preview.running()) preview.stop();
    const HRESULT hr = launch_split_preview(ids, slots);
    if (FAILED(hr)) {
        if (prior_slots) launch_split_preview(prior_split, prior_slots);
        else if (!prior_single.empty()) {
            HRESULT restored = preview.start(prior_single, display);
            if (SUCCEEDED(restored) && !prior_monitor.empty()) restored = preview.set_audio_monitor(prior_monitor, preview.session_id());
            active_device = SUCCEEDED(restored) ? SendMessageW(list, CB_GETCURSEL, 0, 0) : CB_ERR;
        }
    } else if (!prior_monitor.empty()) {
        SetWindowTextW(status, L"分屏预览已启动；音频监听已停止");
    }
    if (SUCCEEDED(hr)) last_split_setup = {slots, ids};
    return hr;
}

HRESULT switch_to_single_preview(HWND hwnd) {
    if (preview_reconfiguration_busy()) return VFW_E_WRONG_STATE;
    if (!split_preview_active && preview.running()) return S_FALSE;
    std::vector<std::wstring> prior_split;
    const unsigned int prior_slots = split_preview_active ? split_capture.slots() : 0;
    for (unsigned int slot = 0; slot < prior_slots; ++slot) {
        tycapture::SplitSlotStatus source{};
        if (!split_capture.slot_status(slot, source)) return E_FAIL;
        prior_split.push_back(source.device_id);
    }
    if (split_preview_active) stop_split_preview(hwnd);
    const HRESULT hr = start_selected_preview();
    if (FAILED(hr) && prior_slots) launch_split_preview(prior_split, prior_slots);
    return hr;
}

HRESULT start_split_preview(HWND hwnd, unsigned int slots) {
    if (devices.size() < slots) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    if (split_preview_active && split_capture.slots() == slots) return S_FALSE;
    std::vector<std::wstring> ids;
    ids.reserve(slots);
    if (last_split_setup.slots == slots && last_split_setup.ids.size() == slots &&
        std::all_of(last_split_setup.ids.begin(), last_split_setup.ids.end(), [](const std::wstring& id) {
            return std::any_of(devices.begin(), devices.end(), [&](const tycapture::VideoDevice& device) { return device.id == id; });
        })) ids = last_split_setup.ids;
    else {
        const LRESULT selected = SendMessageW(list, CB_GETCURSEL, 0, 0);
        if (selected >= 0 && static_cast<size_t>(selected) < devices.size()) ids.push_back(devices[static_cast<size_t>(selected)].id);
        for (const auto& device : devices) if (ids.size() < slots && std::find(ids.begin(), ids.end(), device.id) == ids.end()) ids.push_back(device.id);
    }
    return switch_to_split_preview(hwnd, ids, slots);
}

HRESULT configure_split_preview(HWND hwnd) {
    if (devices.size() < 2) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    SplitSetupResult result = last_split_setup;
    if (result.slots > devices.size()) result = {2, {}};
    if (split_preview_active) {
        result.slots = split_capture.slots();
        for (unsigned int slot = 0; slot < result.slots; ++slot) {
            tycapture::SplitSlotStatus source{};
            if (!split_capture.slot_status(slot, source)) return E_FAIL;
            result.ids.push_back(source.device_id);
        }
    }
    if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_SPLIT_SETUP), hwnd, split_setup_dialog, reinterpret_cast<LPARAM>(&result)) != IDOK) return HRESULT_FROM_WIN32(ERROR_CANCELLED);
    return switch_to_split_preview(hwnd, result.ids, result.slots);
}

void sync_pause_display() {
    const bool paused = preview.preview_paused();
    CheckMenuItem(view_menu, kViewZoom, MF_BYCOMMAND | (preview.preview_zoomed() ? MF_CHECKED : MF_UNCHECKED));
    if (shown_paused == paused) return;
    shown_paused = paused;
    CheckMenuItem(view_menu, kViewPause, MF_BYCOMMAND | (paused ? MF_CHECKED : MF_UNCHECKED));
    InvalidateRect(display, nullptr, TRUE);
}

void show_zoom_status(bool driver, unsigned int percent) {
    wchar_t text[96];
    tycapture::VideoControl control{};
    if (driver && SUCCEEDED(preview.get_camera_control(CameraControl_Zoom, control))) {
        double ratio = 0;
        if (tycapture::driver_zoom_ratio(control.value, control.minimum, control.maximum, ratio))
            swprintf_s(text, L"驱动缩放：%ld（相对最小值约 %.2f 倍）  软件：%u%%", control.value, ratio, percent);
        else
            swprintf_s(text, L"驱动缩放值：%ld（范围 %ld–%ld）  软件：%u%%", control.value, control.minimum, control.maximum, percent);
    } else
        swprintf_s(text, L"缩放：%u%%（软件）", percent);
    SetWindowTextW(status, text);
}

// Keep gestures on the parent so DirectShow child windows cannot swallow a drag.
void finish_minimal_pointer(HWND hwnd) {
    minimal_pointer_hit = HTNOWHERE;
    if (GetCapture() == hwnd) ReleaseCapture();
}

LPCWSTR minimal_pointer_cursor(int hit) {
    switch (hit) {
    case HTLEFT: case HTRIGHT: return IDC_SIZEWE;
    case HTTOP: case HTBOTTOM: return IDC_SIZENS;
    case HTTOPLEFT: case HTBOTTOMRIGHT: return IDC_SIZENWSE;
    case HTTOPRIGHT: case HTBOTTOMLEFT: return IDC_SIZENESW;
    default: return IDC_ARROW;
    }
}

bool minimal_pointer_message(HWND hwnd, const MSG& message) {
    if (!minimal_mode || fullscreen || !display) return false;
    if (message.message == WM_KEYDOWN && message.wParam == VK_ESCAPE && minimal_pointer_hit != HTNOWHERE) {
        finish_minimal_pointer(hwnd);
        return false;
    }
    if (message.message != WM_LBUTTONDOWN && message.message != WM_MOUSEMOVE && message.message != WM_LBUTTONUP) return false;
    if (message.hwnd != hwnd && message.hwnd != display && !IsChild(display, message.hwnd)) return false;
    POINT point{GET_X_LPARAM(message.lParam), GET_Y_LPARAM(message.lParam)};
    if (!ClientToScreen(message.hwnd, &point)) return false;
    RECT rect{};
    if (!GetWindowRect(hwnd, &rect)) return false;
    if (message.message == WM_LBUTTONDOWN) {
        const int hit = tycapture::minimal_window_hit(rect, point);
        if (hit == HTNOWHERE) return false;
        minimal_pointer_start = point;
        minimal_pointer_window = rect;
        SetCapture(hwnd);
        if (GetCapture() != hwnd) return false;
        minimal_pointer_hit = hit;
        SetCursor(LoadCursorW(nullptr, minimal_pointer_cursor(hit)));
        return true;
    }
    if (minimal_pointer_hit != HTNOWHERE) {
        if (message.message == WM_LBUTTONUP || !(message.wParam & MK_LBUTTON) || GetCapture() != hwnd) {
            finish_minimal_pointer(hwnd);
            return true;
        }
        const RECT target = tycapture::minimal_window_bounds(minimal_pointer_window,
            POINT{point.x - minimal_pointer_start.x, point.y - minimal_pointer_start.y},
            minimal_pointer_hit, preview.preserve_aspect(), minimal_aspect_w, minimal_aspect_h);
        // Suppress zoom-focus changes while moving the window, and preserve its z-order.
        SetWindowPos(hwnd, nullptr, target.left, target.top, target.right - target.left, target.bottom - target.top,
                     SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
        return true;
    }
    if (message.message == WM_MOUSEMOVE) SetCursor(LoadCursorW(nullptr, minimal_pointer_cursor(tycapture::minimal_window_hit(rect, point))));
    return false;
}

// Keep split hit testing and the composition grid on identical pixel boundaries.
RECT split_display_rect(const RECT& bounds, const tycapture::VideoFrame& frame, const RECT& image) {
    if (frame.width <= 0 || frame.height <= 0) return {};
    const std::int64_t width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
    return {bounds.left + static_cast<LONG>(image.left * width / frame.width),
            bounds.top + static_cast<LONG>(image.top * height / frame.height),
            bounds.left + static_cast<LONG>(image.right * width / frame.width),
            bounds.top + static_cast<LONG>(image.bottom * height / frame.height)};
}

struct ZoomView {
    RECT video{};
    int slot = -1;
    unsigned int percent = 100;
    double x = 0.5, y = 0.5;
    bool mirrored = false;
    std::uint64_t session = 0;
};

bool zoom_view_at(POINT point, ZoomView& view) {
    RECT bounds{};
    if (!GetClientRect(display, &bounds) || focus_selection.armed() || candidate_selection.active()) return false;
    if (split_preview_active) {
        view.slot = tycapture::split_slot_at(bounds, split_capture.slots(), point.x, point.y);
        if (view.slot < 0 || !split_capture.zoom_view(view.slot, view.percent, view.x, view.y)) return false;
        view.video = split_display_rect(bounds, split_frame, split_capture.image_rect(view.slot));
        view.mirrored = split_capture.mirror(view.slot);
        view.session = split_capture.session_id();
    } else {
        if (!preview.running()) return false;
        view.video = preview.display_rect(bounds.right, bounds.bottom);
        view.percent = preview.preview_zoom_percent();
        view.x = preview.zoom_focus_x();
        view.y = preview.zoom_focus_y();
        view.mirrored = preview.software_mirror();
        view.session = preview.session_id();
    }
    return PtInRect(&view.video, point) != FALSE;
}

ZoomView pan_view;
POINT pan_start{};
bool panning = false;

void finish_preview_pan() {
    if (!panning) return;
    panning = false;
    if (GetCapture() == display) ReleaseCapture();
}

bool begin_preview_pan(POINT point) {
    ZoomView view;
    if (minimal_mode || !zoom_view_at(point, view) || view.percent <= 100) return false;
    SetCapture(display);
    if (GetCapture() != display) return false;
    pan_view = view;
    pan_start = point;
    panning = true;
    return true;
}

std::uint64_t zoom_revision() {
    return split_preview_active ? split_capture.geometry_revision() : preview.geometry_revision();
}

void sync_zoom_change(std::uint64_t previous) {
    // Rejected and clamped gestures leave ROI and tracking bindings valid.
    if (zoom_revision() == previous) return;
    cancel_focus_tracking("view_changed");
    sync_focus_target(GetParent(display));
}

// Compose the frame and guides offscreen before updating the visible surface.
class VideoPaintBuffer {
public:
    VideoPaintBuffer(HDC destination, const RECT& bounds) : destination_(destination), bounds_(bounds) {
        const int width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
        if (!destination || width <= 0 || height <= 0) return;
        memory_ = CreateCompatibleDC(destination);
        if (!memory_) return;
        if (preview_tone.active()) {
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = width;
            info.bmiHeader.biHeight = -height;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            bitmap_ = CreateDIBSection(memory_, &info, DIB_RGB_COLORS, &pixels_, nullptr, 0);
        } else {
            bitmap_ = CreateCompatibleBitmap(destination, width, height);
        }
        if (!bitmap_) return;
        original_ = SelectObject(memory_, bitmap_);
        if (!original_ || original_ == HGDI_ERROR) return;
        ready_ = SetWindowOrgEx(memory_, bounds.left, bounds.top, nullptr) != FALSE;
    }
    ~VideoPaintBuffer() {
        if (ready_) BitBlt(destination_, bounds_.left, bounds_.top, bounds_.right - bounds_.left,
                           bounds_.bottom - bounds_.top, memory_, bounds_.left, bounds_.top, SRCCOPY);
        if (original_ && original_ != HGDI_ERROR) SelectObject(memory_, original_);
        if (bitmap_) DeleteObject(bitmap_);
        if (memory_) DeleteDC(memory_);
    }
    VideoPaintBuffer(const VideoPaintBuffer&) = delete;
    VideoPaintBuffer& operator=(const VideoPaintBuffer&) = delete;
    HDC dc() const { return ready_ ? memory_ : nullptr; }
    void discard() { ready_=false; }
    void apply_tone(const RECT& video) {
        if (!pixels_) return;
        RECT clipped{};
        if (!IntersectRect(&clipped, &bounds_, &video)) return;
        // Flush GDI before writing to the DIB and before drawing annotations over it.
        GdiFlush();
        const size_t stride = static_cast<size_t>(bounds_.right - bounds_.left) * 4;
        for (long y = clipped.top; y < clipped.bottom; ++y) {
            auto* pixel = static_cast<unsigned char*>(pixels_) + static_cast<size_t>(y - bounds_.top) * stride +
                          static_cast<size_t>(clipped.left - bounds_.left) * 4;
            for (long x = clipped.left; x < clipped.right; ++x, pixel += 4) {
                pixel[0] = preview_tone_curve[pixel[0]];
                pixel[1] = preview_tone_curve[pixel[1]];
                pixel[2] = preview_tone_curve[pixel[2]];
            }
        }
    }
private:
    HDC destination_ = nullptr, memory_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ original_ = nullptr;
    void* pixels_ = nullptr;
    RECT bounds_{};
    bool ready_ = false;
};

bool draw_tracking_frame(HDC dc,const RECT& bounds,const RECT& rect,const tycapture::VideoFrame* frame,std::uint64_t generation=0) {
    if (!frame) return tycapture::draw_paused_frame(dc,bounds,rect,nullptr,false);
    const long width=rect.right-rect.left,height=rect.bottom-rect.top;
    if (width<=0 || height<=0 || frame->width<=0 || frame->height<=0) return false;
    if (!generation) generation=focus_target.snapshot().tracking_generation;
    try {
        auto& scaled=tracking_scaled_frame;
        if (scaled.width!=width || scaled.height!=height || tracking_scaled_generation!=generation ||
            tracking_scaled_sequence!=frame->sequence || tracking_scaled_tick!=frame->received_tick) {
            const long stride=(width*3+3)&~3L;
            // Bilinear preview resampling leaves inference and Agent source pixels intact.
            struct HorizontalSample { long first,second,weight; };
            std::vector<HorizontalSample> horizontal(static_cast<size_t>(width));
            // Reuse each horizontal coordinate across every output row.
            for(long x=0;x<width;++x) {
                const auto sx=(std::max)(0LL,(static_cast<long long>(2*x+1)*frame->width*128/width)-128);
                const long first=(std::min)(frame->width-1,static_cast<long>(sx/256));
                horizontal[x]={first*3,(std::min)(frame->width-1,first+1)*3,static_cast<long>(sx%256)};
            }
            // Allocate the plan first so an OOM cannot invalidate the previous cache.
            scaled.pixels.resize(static_cast<size_t>(stride)*height);
            for (long y=0;y<height;++y) {
                const auto sy=(std::max)(0LL,(static_cast<long long>(2*y+1)*frame->height*128/height)-128);
                const long y0=(std::min)(frame->height-1,static_cast<long>(sy/256));
                const long y1=(std::min)(frame->height-1,y0+1),fy=static_cast<long>(sy%256);
                const auto* row0=frame->pixels.data()+static_cast<size_t>(frame->bottom_up ? frame->height-1-y0 : y0)*frame->stride;
                const auto* row1=frame->pixels.data()+static_cast<size_t>(frame->bottom_up ? frame->height-1-y1 : y1)*frame->stride;
                auto* output=scaled.pixels.data()+static_cast<size_t>(y)*stride;
                for (long x=0;x<width;++x) {
                    const auto& sample=horizontal[x];
                    const long x0=sample.first,x1=sample.second,fx=sample.weight;
                    for (long c=0;c<3;++c) {
                        const long top=row0[x0+c]*(256-fx)+row0[x1+c]*fx;
                        const long bottom=row1[x0+c]*(256-fx)+row1[x1+c]*fx;
                        output[x*3+c]=static_cast<unsigned char>((top*(256-fy)+bottom*fy+32768)/65536);
                    }
                }
            }
            scaled.width=width;scaled.height=height;scaled.stride=stride;scaled.bottom_up=false;
            tracking_scaled_generation=generation;tracking_scaled_sequence=frame->sequence;tracking_scaled_tick=frame->received_tick;
        }
        FillRect(dc,&bounds,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=width;
        info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=24;info.bmiHeader.biCompression=BI_RGB;
        return SetDIBitsToDevice(dc,rect.left,rect.top,width,height,0,0,0,height,scaled.pixels.data(),&info,DIB_RGB_COLORS)!=0;
    } catch (const std::bad_alloc&) { return tycapture::draw_paused_frame(dc,bounds,rect,frame,false); }
}

LRESULT CALLBACK display_subclass_proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    // Owner drawing replaces the entire surface; a separate erase would flash.
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_CAPTURECHANGED) panning = false;
    if (message == WM_CANCELMODE || message == WM_NCDESTROY || message == WM_LBUTTONUP) finish_preview_pan();
    if (message == WM_LBUTTONDOWN && begin_preview_pan({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)})) return 0;
    if (message == WM_MOUSEMOVE && panning) {
        const bool split = pan_view.slot >= 0;
        if (!(wp & MK_LBUTTON) || GetCapture() != hwnd || split != split_preview_active ||
            focus_selection.armed() || candidate_selection.active() ||
            pan_view.session != (split ? split_capture.session_id() : preview.session_id())) {
            finish_preview_pan();
            return 0;
        }
        // Keep the grabbed point and slot even when crossing a cell boundary.
        const RECT& video = pan_view.video;
        const double scale = 100.0 / (pan_view.percent - 100);
        const double dx = (GET_X_LPARAM(lp) - pan_start.x) * scale / (video.right - video.left);
        const double dy = (GET_Y_LPARAM(lp) - pan_start.y) * scale / (video.bottom - video.top);
        const double x = std::clamp(pan_view.x + (pan_view.mirrored ? dx : -dx), 0.0, 1.0);
        const double y = std::clamp(pan_view.y - dy, 0.0, 1.0);
        const auto previous = zoom_revision();
        if (split) split_capture.set_zoom_focus(pan_view.slot, x, y);
        else preview.set_zoom_focus(x, y);
        sync_zoom_change(previous);
        return 0;
    }
    if (message == WM_MOUSEWHEEL) {
        finish_preview_pan();
        const int delta = GET_WHEEL_DELTA_WPARAM(wp);
        POINT point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (!delta || !ScreenToClient(hwnd, &point)) return 0;
        if (!split_preview_active && !preview.running()) {
            SetWindowTextW(status, L"请先启动预览");
            return 0;
        }
        ZoomView view;
        if (!zoom_view_at(point, view)) return 0;
        const RECT& video = view.video;
        double x = static_cast<double>(point.x - video.left) / (video.right - video.left);
        const double y = static_cast<double>(point.y - video.top) / (video.bottom - video.top);
        if (view.mirrored) x = 1.0 - x;
        const int direction = delta > 0 ? 1 : -1;
        const auto previous = zoom_revision();
        if (split_preview_active) {
            const int slot = view.slot;
            bool driver = false;
            unsigned int percent = 100;
            tycapture::VideoControl control{};
            const HRESULT hr = split_capture.adjust_zoom(slot, direction, x, y, driver, percent, control);
            sync_zoom_change(previous);
            wchar_t text[160];
            double ratio = 0;
            if (FAILED(hr)) swprintf_s(text, L"摄像头 %d 缩放不可用（0x%08lX）", slot + 1, static_cast<unsigned long>(hr));
            else if (driver && tycapture::driver_zoom_ratio(control.value, control.minimum, control.maximum, ratio))
                swprintf_s(text, L"摄像头 %d 驱动缩放：%ld（相对最小值约 %.2f 倍）  软件：%u%%", slot + 1, control.value, ratio, percent);
            else if (driver) swprintf_s(text, L"摄像头 %d 驱动缩放值：%ld（范围 %ld–%ld）  软件：%u%%", slot + 1, control.value, control.minimum, control.maximum, percent);
            else swprintf_s(text, L"摄像头 %d 缩放：%u%%（软件）", slot + 1, percent);
            SetWindowTextW(status, text);
            return 0;
        }
        bool driver = false;
        unsigned int percent = preview.preview_zoom_percent();
        const HRESULT hr = preview.adjust_zoom(direction, x, y, driver, percent);
        sync_zoom_change(previous);
        if (FAILED(hr)) {
            wchar_t error[96];
            swprintf_s(error, L"缩放不可用（0x%08lX）", static_cast<unsigned long>(hr));
            SetWindowTextW(status, error);
        } else {
            CheckMenuItem(view_menu, kViewZoom, MF_BYCOMMAND | (percent > 100 ? MF_CHECKED : MF_UNCHECKED));
            show_zoom_status(driver, percent);
        }
        return 0;
    }
    if (message == WM_NCDESTROY) RemoveWindowSubclass(hwnd, display_subclass_proc, 1);
    return DefSubclassProc(hwnd, message, wp, lp);
}

HRESULT load_user_snapshot_settings() {
    HKEY key = nullptr;
    const LSTATUS error = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, KEY_QUERY_VALUE, &key);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    const HRESULT hr = tycapture::load_snapshot_settings(key, snapshot_path, snapshot_format);
    RegCloseKey(key);
    return hr;
}

HRESULT save_user_snapshot_settings() {
    HKEY key = nullptr;
    const LSTATUS error = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    const HRESULT hr = tycapture::save_snapshot_settings(key, snapshot_path, snapshot_format);
    RegCloseKey(key);
    return hr;
}

HRESULT load_user_still_settings() {
    HKEY key = nullptr;
    const LSTATUS error = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, KEY_QUERY_VALUE, &key);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    tycapture::StillSettings settings{still_during_recording, timed_still};
    const HRESULT hr = tycapture::load_still_settings(key, settings);
    const HRESULT external_hr = tycapture::load_external_still_setting(key, external_during_recording);
    RegCloseKey(key);
    if (hr == S_OK) { still_during_recording = settings.during_recording; timed_still = settings.timed; }
    return FAILED(hr) ? hr : external_hr;
}

HRESULT save_user_still_settings() {
    HKEY key = nullptr;
    const LSTATUS error = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    const HRESULT hr = tycapture::save_still_settings(key, {still_during_recording, timed_still});
    RegCloseKey(key);
    return hr;
}

HRESULT save_user_external_still_setting() {
    HKEY key = nullptr;
    const LSTATUS error = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    const HRESULT hr = tycapture::save_external_still_setting(key, external_during_recording);
    RegCloseKey(key);
    return hr;
}

HRESULT load_user_recording_settings() {
    HKEY key = nullptr;
    const LSTATUS error = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, KEY_QUERY_VALUE, &key);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    tycapture::RecordingSettings settings{record_limit_seconds, hevc_bitrate_mbps, avi_master};
    const HRESULT hr = tycapture::load_recording_settings(key, settings);
    RegCloseKey(key);
    if (hr == S_OK) { record_limit_seconds = settings.limit_seconds; hevc_bitrate_mbps = settings.hevc_mbps; avi_master = settings.avi_master; }
    return hr;
}

HRESULT save_user_recording_settings() {
    HKEY key = nullptr;
    const LSTATUS error = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    const HRESULT hr = tycapture::save_recording_settings(key, {record_limit_seconds, hevc_bitrate_mbps, avi_master});
    RegCloseKey(key);
    return hr;
}

HRESULT load_user_recording_target() {
    HKEY key = nullptr;
    const LSTATUS error = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, KEY_QUERY_VALUE, &key);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    const HRESULT hr = tycapture::load_recording_target(key, recording_target);
    RegCloseKey(key);
    if (hr == S_OK) has_recording_target = true;
    return hr;
}

HRESULT save_user_recording_target() {
    HKEY key = nullptr;
    const LSTATUS error = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    const HRESULT hr = tycapture::save_recording_target(key, recording_target);
    RegCloseKey(key);
    return hr;
}

HRESULT load_user_device_settings() {
    HKEY key = nullptr;
    const LSTATUS error = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, KEY_QUERY_VALUE, &key);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    const HRESULT hr = tycapture::load_device_settings(key, preferred_devices);
    RegCloseKey(key);
    return hr;
}

HRESULT save_user_device_settings() {
    HKEY key = nullptr;
    const LSTATUS error = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    const HRESULT hr = tycapture::save_device_settings(key, preferred_devices);
    RegCloseKey(key);
    return hr;
}

HRESULT save_user_view_settings() {
    HKEY key = nullptr;
    const LSTATUS error = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    const HRESULT hr = tycapture::save_view_settings(key, {aspect_choice, preview.preserve_aspect(), always_on_top, selected_display});
    RegCloseKey(key);
    return hr;
}

HRESULT save_user_renderer_settings() {
    HKEY key = nullptr;
    const LSTATUS error = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    const HRESULT hr = tycapture::save_renderer_settings(key, {preview.windowless_preview_requested(), preview.crosshair_enabled()});
    RegCloseKey(key);
    return hr;
}

HRESULT load_user_renderer_settings() {
    HKEY key = nullptr;
    const LSTATUS error = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, KEY_QUERY_VALUE, &key);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    tycapture::RendererSettings settings;
    HRESULT hr = tycapture::load_renderer_settings(key, settings);
    RegCloseKey(key);
    if (hr != S_OK) return hr;
    hr = preview.set_windowless_preview(settings.windowless);
    if (SUCCEEDED(hr)) hr = preview.set_crosshair(settings.crosshair);
    if (SUCCEEDED(hr)) {
        CheckMenuItem(renderer_menu, kWindowlessPreview, MF_BYCOMMAND | (settings.windowless ? MF_CHECKED : MF_UNCHECKED));
        CheckMenuItem(view_menu, kCrosshair, MF_BYCOMMAND | (settings.crosshair ? MF_CHECKED : MF_UNCHECKED));
    }
    return hr;
}

// A renderer change rebuilds only the preview graph and keeps its audio monitor.
HRESULT switch_renderer(bool windowless, bool crosshair) {
    if (preview_reconfiguration_busy() || split_preview_active) return VFW_E_WRONG_STATE;
    const bool old_windowless = preview.windowless_preview_requested();
    const bool old_crosshair = preview.crosshair_enabled();
    if (windowless == old_windowless) return preview.set_crosshair(crosshair);
    const std::wstring device = preview.running() ? preview.device_id() : L"";
    const std::wstring monitor = preview.audio_monitoring() ? preview.monitor_audio_id() : L"";
    if (!device.empty()) preview.stop();
    HRESULT hr = preview.set_windowless_preview(windowless);
    if (SUCCEEDED(hr)) hr = preview.set_crosshair(crosshair);
    if (SUCCEEDED(hr) && !device.empty()) hr = preview.start(device, display);
    if (SUCCEEDED(hr) && !monitor.empty()) hr = preview.set_audio_monitor(monitor, preview.session_id());
    if (FAILED(hr)) {
        preview.stop();
        preview.set_windowless_preview(old_windowless);
        preview.set_crosshair(old_crosshair);
        if (!device.empty()) {
            HRESULT restored = preview.start(device, display);
            if (SUCCEEDED(restored) && !monitor.empty()) restored = preview.set_audio_monitor(monitor, preview.session_id());
            if (FAILED(restored)) active_device = CB_ERR;
        }
    }
    return hr;
}

HRESULT set_user_control_memory(bool enabled) {
    HKEY key = nullptr;
    const LSTATUS open = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (open != ERROR_SUCCESS) return HRESULT_FROM_WIN32(open);
    const DWORD value = enabled ? 1 : 0;
    const LSTATUS error = RegSetValueExW(key, L"RememberCameraControls", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
    RegCloseKey(key);
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    preview.configure_control_memory(L"Software\\TYcapture-AI", enabled);
    return S_OK;
}

HRESULT load_user_control_memory() {
    preview.configure_control_memory(L"Software\\TYcapture-AI", false);
    HKEY key = nullptr;
    const LSTATUS open = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, KEY_QUERY_VALUE, &key);
    if (open == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (open != ERROR_SUCCESS) return HRESULT_FROM_WIN32(open);
    DWORD value = 0, type = 0, size = sizeof(value);
    const LSTATUS error = RegQueryValueExW(key, L"RememberCameraControls", nullptr, &type, reinterpret_cast<BYTE*>(&value), &size);
    RegCloseKey(key);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    if (type != REG_DWORD || size != sizeof(value) || value > 1) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    preview.configure_control_memory(L"Software\\TYcapture-AI", value != 0);
    CheckMenuItem(view_menu, kRememberControls, MF_BYCOMMAND | (value ? MF_CHECKED : MF_UNCHECKED));
    return S_OK;
}

HRESULT set_user_snapshot_timestamp(bool enabled) {
    HKEY key = nullptr;
    const LSTATUS open = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (open != ERROR_SUCCESS) return HRESULT_FROM_WIN32(open);
    const DWORD value = enabled ? 1 : 0;
    const LSTATUS error = RegSetValueExW(key, L"SnapshotTimestamp", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
    RegCloseKey(key);
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    snapshot_timestamp = enabled;
    return S_OK;
}

HRESULT load_user_snapshot_timestamp() {
    HKEY key = nullptr;
    const LSTATUS open = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, KEY_QUERY_VALUE, &key);
    if (open == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (open != ERROR_SUCCESS) return HRESULT_FROM_WIN32(open);
    DWORD value = 0, type = 0, size = sizeof(value);
    const LSTATUS error = RegQueryValueExW(key, L"SnapshotTimestamp", nullptr, &type, reinterpret_cast<BYTE*>(&value), &size);
    RegCloseKey(key);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    if (type != REG_DWORD || size != sizeof(value) || value > 1) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    snapshot_timestamp = value != 0;
    CheckMenuItem(capture_menu, kSnapshotTimestamp, MF_BYCOMMAND | (snapshot_timestamp ? MF_CHECKED : MF_UNCHECKED));
    return S_OK;
}

void apply_aspect_choice(unsigned int choice) {
    const long widths[] = {0, 4, 16, 16, 1};
    const long heights[] = {0, 3, 9, 10, 1};
    preview.set_aspect_ratio(widths[choice], heights[choice]);
    aspect_choice = choice;
    CheckMenuRadioItem(aspect_menu, kAspectSource, kAspectSquare, kAspectSource + choice, MF_BYCOMMAND);
}

HRESULT load_user_view_settings(HWND hwnd) {
    HKEY key = nullptr;
    const LSTATUS error = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\TYcapture-AI", 0, KEY_QUERY_VALUE, &key);
    if (error == ERROR_FILE_NOT_FOUND) return S_FALSE;
    if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
    tycapture::ViewSettings settings;
    const HRESULT hr = tycapture::load_view_settings(key, settings);
    RegCloseKey(key);
    if (hr != S_OK) return hr;
    apply_aspect_choice(settings.aspect);
    preview.set_preserve_aspect(settings.keep_aspect);
    CheckMenuItem(view_menu, kViewAspect, MF_BYCOMMAND | (settings.keep_aspect ? MF_CHECKED : MF_UNCHECKED));
    selected_display = std::move(settings.display);
    if (settings.topmost && !SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE)) return E_FAIL;
    always_on_top = settings.topmost;
    CheckMenuItem(view_menu, kViewTopmost, MF_BYCOMMAND | (always_on_top ? MF_CHECKED : MF_UNCHECKED));
    return S_OK;
}

void finish_startup(HWND hwnd, HRESULT hr) {
    KillTimer(hwnd, kStartupTimer);
    if (FAILED(hr)) {
        wchar_t text[96];
        swprintf_s(text, L"自动采集失败（0x%08lX）", static_cast<unsigned long>(hr));
        SetWindowTextW(status, text);
    }
    if (startup_options.close) {
        application_exit_code = FAILED(hr) ? 1 : 0;
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
    }
}

void stop_timed_snapshots(HWND hwnd) {
    KillTimer(hwnd, kSnapshotTimer);
    if (still_pending && still_from_timed) {
        KillTimer(hwnd, kStillTimer);
        still_pending = false;
        if (preview.running() && preview.session_id() == still_session) {
            monitor_transition = true;
            preview.close_still(still_session);
            monitor_transition = false;
        }
    }
    timed_running = false;
    timed_shared_external = false;
    timed_session = 0;
    ++timed_generation;
    EnableMenuItem(capture_menu, kTimedStart, MF_BYCOMMAND | MF_ENABLED);
    EnableMenuItem(capture_menu, kTimedStop, MF_BYCOMMAND | MF_GRAYED);
}

HRESULT stop_external_still(HWND hwnd) {
    if (timed_running && timed_shared_external) stop_timed_snapshots(hwnd);
    external_listening = false;
    CheckMenuItem(capture_menu, kExternalStill, MF_BYCOMMAND | MF_UNCHECKED);
    if (external_drain && preview.recording() && preview.session_id() == external_session) return S_OK;
    KillTimer(hwnd, kExternalTimer);
    external_drain = false;
    if (!preview.running() || preview.session_id() != external_session) return S_OK;
    monitor_transition = true;
    const HRESULT hr = preview.close_still(external_session);
    monitor_transition = false;
    return hr;
}

HRESULT begin_still_snapshot(HWND hwnd, bool clipboard, const std::wstring& path, tycapture::ImageFormat format, bool timed) {
    const auto session = preview.session_id();
    monitor_transition = true;
    HRESULT hr = preview.prepare_still(session);
    monitor_transition = false;
    if (FAILED(hr)) return hr;
    still_session = preview.session_id();
    still_clipboard = clipboard; still_path = path; still_format = format; still_from_timed = timed;
    still_deadline = GetTickCount64() + 5000;
    if (!SetTimer(hwnd, kStillTimer, 50, nullptr)) hr = E_FAIL;
    if (SUCCEEDED(hr)) {
        still_pending = true;
        monitor_transition = true;
        hr = preview.trigger_still(still_session);
        monitor_transition = false;
    }
    if (FAILED(hr)) {
        KillTimer(hwnd, kStillTimer); still_pending = false;
        if (preview.running() && preview.session_id() == still_session) {
            monitor_transition = true; preview.close_still(still_session); monitor_transition = false;
        }
    }
    return hr;
}

INT_PTR CALLBACK about_dialog(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_INITDIALOG) {
        SetDlgItemTextW(dialog, IDC_ABOUT_VERSION, L"版本：" TYCAPTURE_VERSION_W);
        return TRUE;
    }
    if (message == WM_DRAWITEM && wp == IDC_ABOUT_FEEDBACK) {
        const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
        FillRect(item->hDC, &item->rcItem, GetSysColorBrush(COLOR_3DFACE));
        LOGFONTW font{};
        const auto base = reinterpret_cast<HFONT>(SendMessageW(item->hwndItem, WM_GETFONT, 0, 0));
        GetObjectW(base ? base : reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT)), sizeof(font), &font);
        font.lfUnderline = TRUE;
        const HFONT link_font = CreateFontIndirectW(&font);
        const HGDIOBJ old = link_font ? SelectObject(item->hDC, link_font) : nullptr;
        SetBkMode(item->hDC, TRANSPARENT);
        SetTextColor(item->hDC, RGB(0, 102, 204));
        RECT text = item->rcItem;
        DrawTextW(item->hDC, L"13417122@qq.com", -1, &text, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        if (item->itemState & ODS_FOCUS) DrawFocusRect(item->hDC, &item->rcItem);
        if (old) SelectObject(item->hDC, old);
        if (link_font) DeleteObject(link_font);
        return TRUE;
    }
    if (message == WM_SETCURSOR && reinterpret_cast<HWND>(wp) == GetDlgItem(dialog, IDC_ABOUT_FEEDBACK)) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return TRUE;
    }
    if (message == WM_COMMAND && LOWORD(wp) == IDC_ABOUT_FEEDBACK) {
        // Open a draft in the user's mail client; never send mail automatically.
        const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(dialog, L"open", L"mailto:13417122@qq.com", nullptr, nullptr, SW_SHOWNORMAL));
        if (result <= 32) MessageBoxW(dialog, L"无法打开邮件客户端，请发送邮件至 13417122@qq.com。", L"意见反馈", MB_OK | MB_ICONINFORMATION);
        return TRUE;
    }
    if ((message == WM_COMMAND && LOWORD(wp) == IDCANCEL) || message == WM_CLOSE) {
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

INT_PTR CALLBACK record_limit_dialog(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(dialog, DWLP_USER, lp);
        SetDlgItemInt(dialog, IDC_RECORD_LIMIT, *reinterpret_cast<UINT*>(lp), FALSE);
        return TRUE;
    }
    if (message == WM_COMMAND && LOWORD(wp) == IDOK) {
        BOOL valid = FALSE;
        const UINT seconds = GetDlgItemInt(dialog, IDC_RECORD_LIMIT, &valid, FALSE);
        if (!valid || seconds > 86400) {
            MessageBoxW(dialog, L"Enter a value between 0 and 86400 seconds.", L"Recording time limit", MB_OK | MB_ICONWARNING);
            return TRUE;
        }
        *reinterpret_cast<UINT*>(GetWindowLongPtrW(dialog, DWLP_USER)) = seconds;
        EndDialog(dialog, IDOK);
        return TRUE;
    }
    if ((message == WM_COMMAND && LOWORD(wp) == IDCANCEL) || message == WM_CLOSE) { EndDialog(dialog, IDCANCEL); return TRUE; }
    return FALSE;
}

INT_PTR CALLBACK hevc_bitrate_dialog(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(dialog, DWLP_USER, lp);
        SetDlgItemInt(dialog, IDC_HEVC_BITRATE, *reinterpret_cast<UINT*>(lp), FALSE);
        return TRUE;
    }
    if (message == WM_COMMAND && LOWORD(wp) == IDOK) {
        BOOL valid = FALSE;
        const UINT mbps = GetDlgItemInt(dialog, IDC_HEVC_BITRATE, &valid, FALSE);
        if (!valid || mbps > 100) {
            MessageBoxW(dialog, L"Enter a value between 0 and 100 Mbps.", L"H.265 video bitrate", MB_OK | MB_ICONWARNING);
            return TRUE;
        }
        *reinterpret_cast<UINT*>(GetWindowLongPtrW(dialog, DWLP_USER)) = mbps;
        EndDialog(dialog, IDOK);
        return TRUE;
    }
    if ((message == WM_COMMAND && LOWORD(wp) == IDCANCEL) || message == WM_CLOSE) { EndDialog(dialog, IDCANCEL); return TRUE; }
    return FALSE;
}

INT_PTR CALLBACK interval_dialog(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(dialog, DWLP_USER, lp);
        SetDlgItemInt(dialog, IDC_INTERVAL, 5, FALSE);
        return TRUE;
    }
    if (message == WM_COMMAND && LOWORD(wp) == IDOK) {
        BOOL valid = FALSE;
        const UINT seconds = GetDlgItemInt(dialog, IDC_INTERVAL, &valid, FALSE);
        if (!valid || seconds == 0 || seconds > 86400) {
            MessageBoxW(dialog, L"Enter an interval between 1 and 86400 seconds.", L"Timed snapshots", MB_OK | MB_ICONWARNING);
            return TRUE;
        }
        *reinterpret_cast<UINT*>(GetWindowLongPtrW(dialog, DWLP_USER)) = seconds;
        EndDialog(dialog, IDOK);
        return TRUE;
    }
    if (message == WM_COMMAND && LOWORD(wp) == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
    if (message == WM_CLOSE) { EndDialog(dialog, IDCANCEL); return TRUE; }
    return FALSE;
}

INT_PTR CALLBACK split_setup_dialog(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    auto* result = reinterpret_cast<SplitSetupResult*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (message == WM_INITDIALOG) {
        result = reinterpret_cast<SplitSetupResult*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
        for (size_t i = 0; i < devices.size(); ++i) {
            for (int id : {IDC_SPLIT_SLOT1, IDC_SPLIT_SLOT2, IDC_SPLIT_SLOT3, IDC_SPLIT_SLOT4}) SendDlgItemMessageW(dialog, id, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(devices[i].name.c_str()));
        }
        for (unsigned int slot = 0; slot < 4; ++slot) {
            const auto match = slot < result->ids.size() ?
                std::find_if(devices.begin(), devices.end(), [&](const tycapture::VideoDevice& item) { return item.id == result->ids[slot]; }) : devices.end();
            const LRESULT selected = match == devices.end() ? static_cast<LRESULT>((std::min)(static_cast<size_t>(slot), devices.size() - 1)) : match - devices.begin();
            SendDlgItemMessageW(dialog, IDC_SPLIT_SLOT1 + slot, CB_SETCURSEL, selected, 0);
        }
        CheckRadioButton(dialog, IDC_SPLIT_LAYOUT2, IDC_SPLIT_LAYOUT4, result->slots == 4 ? IDC_SPLIT_LAYOUT4 : IDC_SPLIT_LAYOUT2);
        EnableWindow(GetDlgItem(dialog, IDC_SPLIT_LAYOUT4), devices.size() >= 4);
        EnableWindow(GetDlgItem(dialog, IDC_SPLIT_SLOT3), result->slots == 4); EnableWindow(GetDlgItem(dialog, IDC_SPLIT_SLOT4), result->slots == 4);
        return TRUE;
    }
    if (message == WM_COMMAND && (LOWORD(wp) == IDC_SPLIT_LAYOUT2 || LOWORD(wp) == IDC_SPLIT_LAYOUT4)) {
        const bool four = LOWORD(wp) == IDC_SPLIT_LAYOUT4; CheckRadioButton(dialog, IDC_SPLIT_LAYOUT2, IDC_SPLIT_LAYOUT4, four ? IDC_SPLIT_LAYOUT4 : IDC_SPLIT_LAYOUT2);
        EnableWindow(GetDlgItem(dialog, IDC_SPLIT_SLOT3), four); EnableWindow(GetDlgItem(dialog, IDC_SPLIT_SLOT4), four); return TRUE;
    }
    if (message == WM_COMMAND && LOWORD(wp) == IDOK) {
        const unsigned int slots = IsDlgButtonChecked(dialog, IDC_SPLIT_LAYOUT4) ? 4u : 2u;
        std::vector<std::wstring> ids;
        for (unsigned int i = 0; i < slots; ++i) {
            const int control = static_cast<int>(IDC_SPLIT_SLOT1 + i); const LRESULT selected = SendDlgItemMessageW(dialog, control, CB_GETCURSEL, 0, 0);
            if (selected < 0 || static_cast<size_t>(selected) >= devices.size()) { MessageBoxW(dialog, L"Select a camera for every slot.", L"Split preview", MB_OK | MB_ICONWARNING); return TRUE; }
            for (const auto& id : ids) if (id == devices[static_cast<size_t>(selected)].id) { MessageBoxW(dialog, L"Each slot must use a different camera.", L"Split preview", MB_OK | MB_ICONWARNING); return TRUE; }
            ids.push_back(devices[static_cast<size_t>(selected)].id);
        }
        result->slots = slots; result->ids = std::move(ids); EndDialog(dialog, IDOK); return TRUE;
    }
    if ((message == WM_COMMAND && LOWORD(wp) == IDCANCEL) || message == WM_CLOSE) { EndDialog(dialog, IDCANCEL); return TRUE; }
    return FALSE;
}

HRESULT choose_snapshot_path(HWND hwnd, std::wstring& path, tycapture::ImageFormat& format) {
    Microsoft::WRL::ComPtr<IFileSaveDialog> dialog;
    HRESULT hr = CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
    const COMDLG_FILTERSPEC formats[] = {{tycapture::localize_ui_text(L"PNG image"), L"*.png"}, {tycapture::localize_ui_text(L"JPEG image"), L"*.jpg;*.jpeg"}, {tycapture::localize_ui_text(L"Bitmap image"), L"*.bmp"}};
    if (SUCCEEDED(hr)) hr = dialog->SetFileTypes(3, formats);
    if (SUCCEEDED(hr)) hr = dialog->SetTitle(tycapture::localize_ui_text(L"Choose snapshot file name"));
    if (SUCCEEDED(hr)) hr = dialog->SetOptions(FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    if (SUCCEEDED(hr)) hr = dialog->Show(hwnd);
    UINT index = 0;
    if (SUCCEEDED(hr)) hr = dialog->GetFileTypeIndex(&index);
    Microsoft::WRL::ComPtr<IShellItem> item;
    if (SUCCEEDED(hr)) hr = dialog->GetResult(&item);
    PWSTR raw = nullptr;
    if (SUCCEEDED(hr)) hr = item->GetDisplayName(SIGDN_FILESYSPATH, &raw);
    if (SUCCEEDED(hr)) {
        path = raw;
        const size_t separator = path.find_last_of(L"\\/");
        const size_t dot = path.find_last_of(L'.');
        if (dot != std::wstring::npos && (separator == std::wstring::npos || dot > separator)) path.resize(dot);
        format = index == 2 ? tycapture::ImageFormat::Jpeg : index == 3 ? tycapture::ImageFormat::Bmp : tycapture::ImageFormat::Png;
        path += index == 2 ? L".jpg" : index == 3 ? L".bmp" : L".png";
    }
    CoTaskMemFree(raw);
    return hr;
}

HRESULT open_capture_folder(HWND hwnd, const std::wstring& path) {
    Microsoft::WRL::ComPtr<IShellItem> folder;
    HRESULT hr = tycapture::capture_folder(path, &folder);
    PIDLIST_ABSOLUTE id = nullptr;
    if (SUCCEEDED(hr)) hr = SHGetIDListFromObject(folder.Get(), &id);
    if (SUCCEEDED(hr)) {
        SHELLEXECUTEINFOW info{sizeof(info)};
        info.fMask = SEE_MASK_IDLIST | SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC;
        info.hwnd = hwnd;
        info.lpVerb = L"open";
        info.lpIDList = id;
        info.nShow = SW_SHOWNORMAL;
        if (!ShellExecuteExW(&info)) {
            const DWORD error = GetLastError();
            hr = error ? HRESULT_FROM_WIN32(error) : E_FAIL;
        }
    }
    CoTaskMemFree(id);
    return hr;
}

void toggle_chrome(HWND hwnd) {
    chrome_hidden = !chrome_hidden;
    if (fullscreen) {
        window_style = chrome_hidden ? window_style & ~static_cast<LONG_PTR>(WS_CAPTION | WS_SYSMENU) : window_style | chrome_bits;
        return;
    }
    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    SetWindowLongPtrW(hwnd, GWL_STYLE, chrome_hidden ? style & ~static_cast<LONG_PTR>(WS_CAPTION | WS_SYSMENU) : style | chrome_bits);
    SetMenu(hwnd, chrome_hidden ? nullptr : main_menu);
    ShowWindow(show_title, chrome_hidden ? SW_SHOWNOACTIVATE : SW_HIDE);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
}

void toggle_fullscreen(HWND hwnd) {
    finish_preview_pan();
    if (!fullscreen) {
        if (minimal_mode) { SetWindowTextW(status, L"请先退出最小模式"); return; }
        MONITORINFO monitor{sizeof(MONITORINFO)};
        if (!GetWindowPlacement(hwnd, &window_placement) || !GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor)) return;
        if (!selected_display.empty()) {
            std::vector<tycapture::Display> displays;
            RECT selected{};
            if (SUCCEEDED(tycapture::enumerate_displays(displays)) && tycapture::find_display(displays, selected_display, selected)) monitor.rcMonitor = selected;
            else SetWindowTextW(status, L"Selected display unavailable; using current display");
        }
        window_style = GetWindowLongPtrW(hwnd, GWL_STYLE);
        hidden_controls.clear();
        for (HWND child = GetWindow(hwnd, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
            if (child != display && child != exit_fullscreen && (GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE)) {
                hidden_controls.push_back(child);
                ShowWindow(child, SW_HIDE);
            }
        }
        fullscreen = true;
        SetMenu(hwnd, nullptr);
        SetWindowLongPtrW(hwnd, GWL_STYLE, window_style & ~static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW));
        if (!SetWindowPos(hwnd, nullptr, monitor.rcMonitor.left, monitor.rcMonitor.top,
                          monitor.rcMonitor.right - monitor.rcMonitor.left, monitor.rcMonitor.bottom - monitor.rcMonitor.top,
                          SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED)) {
            toggle_fullscreen(hwnd);
            return;
        }
        ShowWindow(exit_fullscreen, SW_SHOWNOACTIVATE);
        SetWindowPos(exit_fullscreen, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    } else {
        fullscreen = false;
        ShowWindow(exit_fullscreen, SW_HIDE);
        SetWindowLongPtrW(hwnd, GWL_STYLE, window_style);
        SetMenu(hwnd, chrome_hidden ? nullptr : main_menu);
        for (HWND child : hidden_controls) if (IsWindow(child)) ShowWindow(child, SW_SHOWNOACTIVATE);
        hidden_controls.clear();
        ShowWindow(show_title, chrome_hidden ? SW_SHOWNOACTIVATE : SW_HIDE);
        SetWindowPlacement(hwnd, &window_placement);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    CheckMenuItem(view_menu, kViewFullscreen, MF_BYCOMMAND | (fullscreen ? MF_CHECKED : MF_UNCHECKED));
}

// Resolve the effective video aspect (width / height) used by the video-only window.
void current_video_aspect(long& aspect_w, long& aspect_h) {
    static const long widths[5] = {0, 4, 16, 16, 1};
    static const long heights[5] = {0, 3, 9, 10, 1};
    if (aspect_choice > 0 && aspect_choice <= 4) {
        aspect_w = widths[aspect_choice];
        aspect_h = heights[aspect_choice];
        return;
    }
    if (split_preview_active && split_frame.width > 0 && split_frame.height > 0) {
        aspect_w = split_frame.width;
        aspect_h = split_frame.height;
        return;
    }
    long native_w = 0, native_h = 0;
    if (SUCCEEDED(preview.get_preview_size(native_w, native_h)) && native_w > 0 && native_h > 0) {
        aspect_w = native_w;
        aspect_h = native_h;
        return;
    }
    aspect_w = 16;
    aspect_h = 9;
}

// Build a work-area-clamped window rect that matches the video aspect without black bars.
RECT minimal_window_rect(HWND hwnd, long aspect_w, long aspect_h) {
    RECT win{};
    GetWindowRect(hwnd, &win);
    HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(MONITORINFO)};
    GetMonitorInfoW(monitor, &info);
    const RECT work = info.rcWork;
    const long center_x = (win.left + win.right) / 2;
    const long center_y = (win.top + win.bottom) / 2;
    long w = win.right - win.left;
    long h = win.bottom - win.top;
    if (w <= 0) w = 960;
    const long max_w = work.right - work.left;
    const long max_h = work.bottom - work.top;
    // Reduce the aspect ratio and snap to exact multiples so the integer-fit
    // video rect fills every client pixel without a one-pixel black edge.
    long aw = aspect_w, ah = aspect_h;
    long gcd_a = aw, gcd_b = ah;
    while (gcd_b) { const long t = gcd_a % gcd_b; gcd_a = gcd_b; gcd_b = t; }
    if (gcd_a > 0) { aw /= gcd_a; ah /= gcd_a; }
    if (w > max_w) w = max_w;
    w = (w / aw) * aw;
    if (w < aw) w = aw;
    h = w * ah / aw;
    if (h > max_h) {
        h = (max_h / ah) * ah;
        if (h < ah) h = ah;
        w = h * aw / ah;
    }
    RECT rect{center_x - w / 2, center_y - h / 2, center_x - w / 2 + w, center_y - h / 2 + h};
    if (rect.left < work.left) OffsetRect(&rect, work.left - rect.left, 0);
    if (rect.right > work.right) OffsetRect(&rect, work.right - rect.right, 0);
    if (rect.top < work.top) OffsetRect(&rect, 0, work.top - rect.top);
    if (rect.bottom > work.bottom) OffsetRect(&rect, 0, work.bottom - rect.bottom);
    return rect;
}

// Picture-only windowed mode: no caption, border or menu; video fills the whole client.
void toggle_minimal(HWND hwnd) {
    finish_preview_pan();
    finish_minimal_pointer(hwnd);
    if (fullscreen) { SetWindowTextW(status, L"请先退出全屏"); return; }
    if (!minimal_mode) {
        // An iconic window has no usable rect; restore before snapping to video aspect.
        if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
        if (!GetWindowPlacement(hwnd, &minimal_placement)) return;
        minimal_style = GetWindowLongPtrW(hwnd, GWL_STYLE);
        minimal_hidden_controls.clear();
        for (HWND child = GetWindow(hwnd, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
            if (child != display && (GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE)) {
                minimal_hidden_controls.push_back(child);
                ShowWindow(child, SW_HIDE);
            }
        }
        minimal_mode = true;
        SetMenu(hwnd, nullptr);
        current_video_aspect(minimal_aspect_w, minimal_aspect_h);
        RECT target{};
        if (preview.preserve_aspect()) target = minimal_window_rect(hwnd, minimal_aspect_w, minimal_aspect_h);
        else GetWindowRect(hwnd, &target);
        SetWindowLongPtrW(hwnd, GWL_STYLE, (minimal_style & WS_VISIBLE) | WS_POPUP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS);
        SetWindowPos(hwnd, always_on_top ? HWND_TOPMOST : HWND_NOTOPMOST, target.left, target.top,
                     target.right - target.left, target.bottom - target.top,
                     SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
        RECT client{};
        GetClientRect(hwnd, &client);
        MoveWindow(display, 0, 0, client.right, client.bottom, TRUE);
        preview.resize(client.right, client.bottom);
    } else {
        minimal_mode = false;
        SetWindowLongPtrW(hwnd, GWL_STYLE, minimal_style);
        SetMenu(hwnd, chrome_hidden ? nullptr : main_menu);
        SetWindowPlacement(hwnd, &minimal_placement);
        for (HWND child : minimal_hidden_controls) if (IsWindow(child)) ShowWindow(child, SW_SHOWNOACTIVATE);
        minimal_hidden_controls.clear();
        ShowWindow(show_title, chrome_hidden ? SW_SHOWNOACTIVATE : SW_HIDE);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    CheckMenuItem(view_menu, kViewMinimal, MF_BYCOMMAND | (minimal_mode ? MF_CHECKED : MF_UNCHECKED));
}

HRESULT restore_preview_size(HWND hwnd) {
    if (fullscreen) return VFW_E_WRONG_STATE;
    long video_width = 0, video_height = 0;
    HRESULT hr = preview.get_preview_size(video_width, video_height);
    if (FAILED(hr)) return hr;
    if (IsZoomed(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    RECT window{}, client{};
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetWindowRect(hwnd, &window) || !GetClientRect(hwnd, &client) ||
        !GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor)) return E_FAIL;
    const int border_width = (window.right - window.left) - (client.right - client.left);
    const int border_height = (window.bottom - window.top) - (client.bottom - client.top);
    const int max_width = monitor.rcWork.right - monitor.rcWork.left - border_width;
    const int max_height = monitor.rcWork.bottom - monitor.rcWork.top - border_height;
    SIZE size{};
    if (!tycapture::native_preview_client_size(video_width, video_height, max_width, max_height,
                                           (std::max)(1, 820 - border_width), 132, size)) return E_FAIL;
    const int width = size.cx + border_width, height = size.cy + border_height;
    const int x = (std::clamp)(static_cast<int>(window.left), static_cast<int>(monitor.rcWork.left), static_cast<int>(monitor.rcWork.right) - width);
    const int y = (std::clamp)(static_cast<int>(window.top), static_cast<int>(monitor.rcWork.top), static_cast<int>(monitor.rcWork.bottom) - height);
    if (!SetWindowPos(hwnd, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE)) return E_FAIL;
    return S_OK;
}

bool selected_audio_id(LRESULT selected, std::wstring& id) {
    if (selected < 0 || static_cast<size_t>(selected) > audio_devices.size() + 1) return false;
    id = selected == 0 ? std::wstring{} : static_cast<size_t>(selected) == audio_devices.size() + 1
        ? tycapture::kVideoSourceAudioId : audio_devices[static_cast<size_t>(selected - 1)].id;
    return true;
}

void refresh_audio_mixer_menu() {
    while (GetMenuItemCount(audio_mixer_menu) > 0) DeleteMenu(audio_mixer_menu, 0, MF_BYPOSITION);
    audio_mixer_inputs.clear();
    audio_mixer_device.clear();
    audio_mixer_session = preview.session_id();
    const LRESULT selected = SendMessageW(audio_list, CB_GETCURSEL, 0, 0);
    std::wstring id;
    HRESULT hr = E_INVALIDARG;
    if (!record_starting && !record_stopping && !monitor_transition && selected_audio_id(selected, id) && !id.empty()) {
        monitor_transition = true;
        hr = preview.get_audio_inputs(id, audio_mixer_inputs);
        monitor_transition = false;
    }
    if (FAILED(hr) || audio_mixer_inputs.empty() || audio_mixer_session != preview.session_id() ||
        selected != SendMessageW(audio_list, CB_GETCURSEL, 0, 0)) {
        audio_mixer_inputs.clear();
        AppendMenuW(audio_mixer_menu, MF_STRING | MF_GRAYED, 0, L"Audio inputs unavailable");
        return;
    }
    audio_mixer_device = std::move(id);
    for (size_t i = 0; i < audio_mixer_inputs.size(); ++i) {
        const auto& input = audio_mixer_inputs[i];
        const UINT flags = MF_STRING | (input.enabled ? MF_CHECKED : 0) |
            (FAILED(input.status) || preview.recording() ? MF_GRAYED : 0);
        AppendMenuW(audio_mixer_menu, flags, kAudioMixerBase + static_cast<UINT>(i), input.name.c_str());
    }
}

void finish_recording_tracking_window(std::uint64_t generation,std::uint64_t revision,std::uint64_t source_tick) {
    const auto now=GetTickCount64();
    const auto& target=focus_target.snapshot();
    if (!generation || target.tracking_generation!=generation || target.target_revision!=revision ||
        target.source_received_tick!=source_tick || now<source_tick || now-source_tick<300) return;
    // Attribute only the unchanged generation that expired during this recording start.
    focus_target.expire(now);
    if (focus_target.snapshot().tracking_state==tycapture::TrackingState::Lost && focus_target.snapshot().reason=="tracking_timeout") {
        tracking_render.reset(); tracking_initial_frame={}; tracking_scaled_frame={}; tracking_scaled_sequence=0;
        SetWindowTextW(status,L"录制启动期间跟踪已超时，请重新框选；建议先录制再启动跟踪");
        InvalidateRect(display,nullptr,FALSE);
    }
}

HRESULT start_recording_path(HWND hwnd, const std::wstring& path, tycapture::RecordingFormat format) {
    if (record_starting || record_stopping || monitor_transition) return VFW_E_WRONG_STATE;
    if (!preview.running() && !split_preview_active) return VFW_E_NOT_CONNECTED;
    if (preview.recording()) return VFW_E_WRONG_STATE;
    const auto recording_begin=GetTickCount64();
    const auto tracking_tick=focus_target.snapshot().source_received_tick;
    const auto tracking_generation=tracking_live() && tracking_tick<=recording_begin && recording_begin-tracking_tick<300 ?
        focus_target.snapshot().tracking_generation : 0;
    const auto tracking_revision=focus_target.snapshot().target_revision;
    const LRESULT selected = SendMessageW(audio_list, CB_GETCURSEL, 0, 0);
    std::wstring audio;
    if (!selected_audio_id(selected, audio)) return E_INVALIDARG;
    if (active_compressor == CB_ERR || active_compressor < 0 || static_cast<size_t>(active_compressor) > compressors.size()) return E_INVALIDARG;
    const std::wstring compressor = active_compressor == 0 ? std::wstring{} : compressors[static_cast<size_t>(active_compressor - 1)].id;
    if (format != tycapture::RecordingFormat::Avi && (!compressor.empty() || !selected_audio_compressor.empty())) return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    if (split_preview_active) {
        if (format != tycapture::RecordingFormat::HevcMp4 || !compressor.empty() || !selected_audio_compressor.empty()) return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
        recording_path = path;
        record_starting = true;
        split_record_origin = static_cast<std::int64_t>(GetTickCount64()) * 10000;
        HRESULT split_hr = audio.empty() ? S_OK : split_audio_capture.prepare(audio);
        const tycapture::PcmAudioFormat* split_audio_format = SUCCEEDED(split_hr) && !audio.empty() ? &split_audio_capture.format() : nullptr;
        if (SUCCEEDED(split_hr)) split_hr = split_recorder.start(path, 1280, 720, 333333, hevc_bitrate_mbps ? hevc_bitrate_mbps * 1000000 : 8000000,
                                                                   split_audio_format, split_capture.session_id(), split_record_origin);
        if (SUCCEEDED(split_hr) && split_audio_format) split_hr = split_audio_capture.start(split_recorder, split_capture.session_id(), split_record_origin);
        if (SUCCEEDED(split_hr)) {
            split_recording = true;
            split_record_sequence = 0;
            recording_format = format;
            active_audio = selected;
            record_started_ms = GetTickCount64();
            record_last_status_ms = record_started_ms;
            SetWindowTextW(recording_info, L"REC 00:00:00");
            // Poll the shared composite at the same cadence as preview refresh.
            if (!SetTimer(hwnd, kRecordTimer, 20, nullptr)) {
                split_recorder.stop(); split_recording = false; split_hr = E_FAIL;
            }
        }
        if (FAILED(split_hr)) {
            split_audio_capture.stop();
            if (split_recorder.status() != VFW_E_NOT_CONNECTED) split_recorder.stop();
            recording_path.clear();
        }
        record_starting = false;
        finish_recording_tracking_window(tracking_generation,tracking_revision,tracking_tick);
        return split_hr;
    }
    recording_path = path;
    record_starting = true;
    HRESULT hr = SetTimer(hwnd, kRecordTimer, 250, nullptr) ? S_OK : E_FAIL;
    if (SUCCEEDED(hr) && external_during_recording && !SetTimer(hwnd, kExternalTimer, 50, nullptr)) hr = E_FAIL;
    if (SUCCEEDED(hr)) hr = preview.start_recording(path, audio, compressor, selected_audio_compressor, format, hevc_bitrate_mbps, avi_master, still_during_recording || external_during_recording, external_during_recording);
    if (SUCCEEDED(hr)) {
        if (external_during_recording) { external_drain = true; external_session = preview.session_id(); external_sequence = 0; }
        recording_format = format;
        active_audio = selected;
        record_started_ms = GetTickCount64();
        record_last_status_ms = record_started_ms;
        SetWindowTextW(recording_info, L"REC 00:00:00");
    } else {
        KillTimer(hwnd, kRecordTimer);
        if (external_during_recording) KillTimer(hwnd, kExternalTimer);
        recording_path.clear();
    }
    record_starting = false;
    finish_recording_tracking_window(tracking_generation,tracking_revision,tracking_tick);
    return hr;
}

HRESULT start_recording(HWND hwnd) {
    if (record_starting || record_stopping || monitor_transition) return VFW_E_WRONG_STATE;
    if (!preview.running() && !split_preview_active) return VFW_E_NOT_CONNECTED;
    if (preview.recording()) return VFW_E_WRONG_STATE;
    Microsoft::WRL::ComPtr<IFileSaveDialog> dialog;
    HRESULT hr = CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
    const COMDLG_FILTERSPEC formats[] = {{tycapture::localize_ui_text(L"AVI video"), L"*.avi"}, {tycapture::localize_ui_text(L"Windows Media Video"), L"*.wmv"}, {tycapture::localize_ui_text(L"H.265 MP4 video"), L"*.mp4"}};
    if (SUCCEEDED(hr)) hr = dialog->SetFileTypes(3, formats);
    const UINT default_file_type = selected_format == tycapture::RecordingFormat::HevcMp4 ? 3 : selected_format == tycapture::RecordingFormat::Wmv9 ? 2 : 1;
    if (SUCCEEDED(hr)) hr = dialog->SetFileTypeIndex(default_file_type);
    if (SUCCEEDED(hr)) hr = dialog->SetTitle(tycapture::localize_ui_text(L"Save recording"));
    if (SUCCEEDED(hr)) hr = dialog->SetOptions(FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    if (SUCCEEDED(hr)) hr = dialog->Show(hwnd);
    UINT format_index = 0;
    if (SUCCEEDED(hr)) hr = dialog->GetFileTypeIndex(&format_index);
    if (SUCCEEDED(hr) && (format_index < 1 || format_index > 3)) hr = E_INVALIDARG;
    Microsoft::WRL::ComPtr<IShellItem> item;
    if (SUCCEEDED(hr)) hr = dialog->GetResult(&item);
    PWSTR path = nullptr;
    if (SUCCEEDED(hr)) hr = item->GetDisplayName(SIGDN_FILESYSPATH, &path);
    if (SUCCEEDED(hr)) {
        const auto format = format_index == 3 ? tycapture::RecordingFormat::HevcMp4 : format_index == 2 ? tycapture::RecordingFormat::Wmv9 : tycapture::RecordingFormat::Avi;
        std::wstring full_path = path;
        const wchar_t* ext = PathFindExtensionW(full_path.c_str());
        const wchar_t* required = format == tycapture::RecordingFormat::HevcMp4 ? L".mp4" : format == tycapture::RecordingFormat::Wmv9 ? L".wmv" : L".avi";
        if (!*ext) full_path += required;
        else if (_wcsicmp(ext, required) != 0) hr = E_INVALIDARG;
        if (SUCCEEDED(hr)) hr = start_recording_path(hwnd, full_path, format);
        if (SUCCEEDED(hr)) {
            recording_target = {full_path, format};
            has_recording_target = true;
            recording_target_saved = SUCCEEDED(save_user_recording_target());
        }
    }
    CoTaskMemFree(path);
    return hr;
}

// Current capture session: split session in split mode, preview session otherwise.
std::uint64_t current_capture_session() {
    if (split_preview_active) return split_capture.running() ? split_capture.session_id() : 0;
    return preview.running() ? preview.session_id() : 0;
}

// Frame shown on screen: the composite frame in split mode, otherwise the single preview frame.
HRESULT acquire_output_frame(tycapture::VideoFrame& frame) {
    if (split_preview_active) {
        if (!split_capture.running()) return VFW_E_NOT_CONNECTED;
        const auto session = split_capture.session_id();
        return split_capture.get_frame(session, 2000, 0, frame);
    }
    return preview.get_frame(frame);
}

RECT focus_display_rect() {
    RECT client{}; GetClientRect(display,&client);
    return split_preview_active ? client : preview.display_rect(client.right,client.bottom);
}

void draw_preview_grid(HDC dc, const RECT& bounds, const tycapture::VideoFrame* frame) {
    if (!preview.crosshair_enabled() || !frame) return;
    if (!split_preview_active) {
        tycapture::draw_composition_grid(dc, bounds);
        return;
    }
    // Map each source image rect from composite pixels into the display area.
    if (frame->width <= 0 || frame->height <= 0 || frame->source_count > frame->sources.size()) return;
    for (unsigned int i = 0; i < frame->source_count; ++i) {
        const auto& source = frame->sources[i];
        if (!source.sequence || IsRectEmpty(&source.image_rect)) continue;
        const RECT image = split_display_rect(bounds, *frame, source.image_rect);
        tycapture::draw_composition_grid(dc, image);
    }
}

void cancel_focus_selection(HWND hwnd) {
    if (!focus_selection.armed()) return;
    focus_selection.cancel();
    if (GetCapture()==hwnd) ReleaseCapture();
    if (preview.running()) preview.set_software_presentation(preview_tone.active() || candidate_selection.active() || focus_target.snapshot().active || preview.crosshair_enabled());
    InvalidateRect(display,nullptr,FALSE);
}

void cancel_focus_candidates(HWND) {
    if (!candidate_selection.active()) return;
    candidate_selection.cancel();
    if (candidate_worker) candidate_worker->cancel();
    SetWindowTextW(status,candidate_previous_status.c_str());
    candidate_previous_status.clear();
    candidate_progress_text.clear();
    if (preview.running()) preview.set_software_presentation(preview_tone.active() || focus_selection.armed() || focus_target.snapshot().active || preview.crosshair_enabled());
    InvalidateRect(display,nullptr,FALSE);
}

// Validate current geometry without copying a live video frame on each message.
bool focus_candidates_current() {
    if (!candidate_selection.matches(split_preview_active,current_capture_session(),
        split_preview_active ? split_capture.geometry_revision() : preview.geometry_revision())) return false;
    long width=0,height=0;
    if (split_preview_active) {
        if (split_capture.published_geometry_revision()!=split_capture.geometry_revision()) return false;
        width=split_frame.width; height=split_frame.height;
    } else if (preview.preview_paused() || FAILED(preview.get_preview_size(width,height))) return false;
    const auto& frame=candidate_selection.input().frame;
    return frame && width==frame->width && height==frame->height;
}

void update_focus_candidate_progress() {
    if (!candidate_worker || !candidate_selection.pending()) return;
    tycapture::CandidateProgress progress;
    if (!candidate_worker->progress(progress) || progress.generation!=candidate_selection.input().generation ||
        !progress.total_regions) return;
    const unsigned source=(std::min)(progress.completed_regions+1,progress.total_regions);
    wchar_t text[128];
    swprintf_s(text,L"正在分析主体候选：来源 %u/%u；Esc 取消",source,progress.total_regions);
    // Update only the current generation and only when the displayed source changes.
    if (candidate_progress_text==text) return;
    candidate_progress_text=text;
    SetWindowTextW(status,text);
    InvalidateRect(display,nullptr,FALSE);
}

HRESULT begin_focus_candidates(HWND hwnd) {
    if (tracking_controller && tracking_controller->blocks_candidate_analysis()) return HRESULT_FROM_WIN32(ERROR_BUSY);
    if (!preview.running() && !split_preview_active) return VFW_E_NOT_CONNECTED;
    if (!split_preview_active && preview.preview_paused()) return VFW_E_WRONG_STATE;
    finish_minimal_pointer(hwnd);
    cancel_focus_candidates(hwnd);
    cancel_focus_selection(hwnd);
    wchar_t previous_status[1024]{};
    GetWindowTextW(status,previous_status,static_cast<int>(std::size(previous_status)));
    candidate_previous_status=previous_status;
    try {
        if (split_preview_active) {
            const HRESULT hr=split_capture.refresh(split_capture.session_id(),2000);
            if (FAILED(hr) && hr!=E_PENDING) return hr;
            if (split_capture.published_geometry_revision()!=split_capture.geometry_revision()) return HRESULT_FROM_WIN32(ERROR_BUSY);
        }
        tycapture::VideoFrame frame;
        HRESULT hr=acquire_output_frame(frame);
        if (FAILED(hr)) return hr;
        std::vector<tycapture::FocusTargetSnapshot> regions;
        const unsigned int count=split_preview_active ? split_capture.slots() : 1;
        for (unsigned int i=0;i<count;++i) {
            tycapture::FocusTargetSnapshot source{};
            source.split=split_preview_active; source.session=current_capture_session();
            source.view_revision=split_preview_active ? split_capture.geometry_revision() : preview.geometry_revision();
            source.frame_width=frame.width; source.frame_height=frame.height;
            source.selection_sequence=frame.sequence; source.selection_received_utc=frame.received_utc;
            source.roi=split_preview_active ? split_capture.image_rect(i) : RECT{0,0,frame.width,frame.height};
            if (source.roi.right<=source.roi.left || source.roi.bottom<=source.roi.top) continue;
            if (split_preview_active) {
                tycapture::SplitSlotStatus slot;
                if (!split_capture.slot_status(i,slot)) continue;
                source.slot=static_cast<int>(i); source.source_id=slot.device_id;
                source.zoom_percent=slot.zoom_percent; source.mirror=slot.mirror;
                source.focus_x=slot.focus_x; source.focus_y=slot.focus_y;
            } else {
                source.source_id=preview.device_id(); source.zoom_percent=preview.preview_zoom_percent();
                source.mirror=preview.software_mirror(); source.focus_x=preview.zoom_focus_x(); source.focus_y=preview.zoom_focus_y();
            }
            regions.push_back(std::move(source));
        }
        // State and worker share the same immutable effective-image snapshot.
        hr=candidate_selection.begin(std::make_shared<const tycapture::VideoFrame>(std::move(frame)),std::move(regions));
        if (FAILED(hr)) return hr;
        if (!split_preview_active) hr=preview.set_software_presentation(true);
        if (SUCCEEDED(hr)) {
            if (!candidate_worker) candidate_worker=std::make_unique<tycapture::FocusCandidateWorker>();
            hr=candidate_worker->submit(candidate_selection.input());
        }
        if (FAILED(hr)) { cancel_focus_candidates(hwnd); return hr; }
    } catch (const std::bad_alloc&) { cancel_focus_candidates(hwnd); return E_OUTOFMEMORY; }
      catch (...) { cancel_focus_candidates(hwnd); return E_FAIL; }
    SetFocus(hwnd);
    update_focus_candidate_progress();
    InvalidateRect(display,nullptr,FALSE);
    return S_OK;
}

void poll_focus_candidates(HWND hwnd) {
    if (!candidate_worker) return;
    tycapture::CandidateResult result;
    if (!candidate_worker->poll(result)) { update_focus_candidate_progress(); return; }
    if (!candidate_selection.active() || result.generation!=candidate_selection.input().generation) return;
    if (!focus_candidates_current()) { sync_focus_target(hwnd); cancel_focus_candidates(hwnd); return; }
    if (!candidate_selection.accept(std::move(result))) return;
    const HRESULT hr=candidate_selection.result().hr;
    if (FAILED(hr)) {
        cancel_focus_candidates(hwnd);
        wchar_t text[128];
        swprintf_s(text,hr==HRESULT_FROM_WIN32(ERROR_TIMEOUT) ?
            L"主体候选分析超时（0x%08lX）；可按 Ctrl+R 手动框选" :
            L"主体候选分析不可用（0x%08lX）；可按 Ctrl+R 手动框选",static_cast<unsigned long>(hr));
        SetWindowTextW(status,text);
    } else if (candidate_selection.result().candidates.empty()) {
        cancel_focus_candidates(hwnd);
        SetWindowTextW(status,L"未找到可信主体候选；可按 Ctrl+R 手动框选");
    } else {
        SetWindowTextW(status,L"候选可能有误，请确认；点击或按 1/2/3，Enter 首项，Esc 取消");
        InvalidateRect(display,nullptr,FALSE);
    }
}

void choose_focus_candidate(HWND hwnd,size_t index) {
    if (!focus_candidates_current()) { sync_focus_target(hwnd); cancel_focus_candidates(hwnd); return; }
    tycapture::FocusTargetSnapshot selected;
    if (!candidate_selection.choose(index,selected)) return;
    const HRESULT hr=focus_target.select(std::move(selected));
    cancel_focus_candidates(hwnd);
    sync_focus_target(hwnd);
    SetWindowTextW(status,SUCCEEDED(hr) ? L"候选区域已固定，Agent 可读取裁剪帧；目标移动需重新选择" : L"候选区域无效，请重新查找或手动框选");
}

bool candidate_pointer_message(HWND hwnd,const MSG& message) {
    if (!candidate_selection.active()) return false;
    if (message.message==WM_KEYDOWN) {
        if (message.wParam==VK_ESCAPE) {
            cancel_focus_candidates(hwnd);
            SetWindowTextW(status,focus_target.snapshot().active ?
                L"已取消主体候选选择，原焦点目标保持有效" : L"已取消主体候选选择");
            return true;
        }
        if (message.wParam==VK_RETURN || (message.wParam>='1' && message.wParam<='3') ||
            (message.wParam>=VK_NUMPAD1 && message.wParam<=VK_NUMPAD3)) {
            const size_t index=message.wParam==VK_RETURN ? 0 : message.wParam>=VK_NUMPAD1 ? message.wParam-VK_NUMPAD1 : message.wParam-'1';
            choose_focus_candidate(hwnd,index); return true;
        }
    }
    if (message.message!=WM_LBUTTONDOWN && message.message!=WM_LBUTTONUP && message.message!=WM_LBUTTONDBLCLK &&
        message.message!=WM_MOUSEMOVE && message.message!=WM_MOUSEWHEEL) return false;
    if (message.hwnd!=hwnd && message.hwnd!=display && !IsChild(display,message.hwnd)) return false;
    if (message.message==WM_LBUTTONDOWN) {
        POINT point{GET_X_LPARAM(message.lParam),GET_Y_LPARAM(message.lParam)};
        if (ClientToScreen(message.hwnd,&point) && ScreenToClient(display,&point)) {
            const int index=candidate_selection.hit_test(point,focus_display_rect());
            if (index>=0) choose_focus_candidate(hwnd,static_cast<size_t>(index));
        }
    }
    // Selection gestures precede minimal-window dragging and snapshot accelerators.
    return true;
}

void sync_focus_target(HWND hwnd) {
    const auto session=current_capture_session();
    const auto geometry=split_preview_active ? split_capture.geometry_revision() : preview.geometry_revision();
    const bool paused=!split_preview_active && preview.preview_paused();
    if (automatic_tracking_enabled() && (auto_source_session!=session || auto_view_revision!=geometry ||
        auto_source_split!=split_preview_active || auto_source_paused!=paused)) {
        auto_tracking_controller->invalidate_sources("ui_source_changed");
        auto_input_sequence=0;tracking_scaled_sequence=0;
        InvalidateRect(display,nullptr,FALSE);
    }
    auto_source_session=session;auto_view_revision=geometry;auto_source_split=split_preview_active;auto_source_paused=paused;
    const bool was_active=focus_target.snapshot().active;
    if (candidate_selection.active() && !focus_candidates_current()) {
        long width=0,height=0;
        const bool have_size=split_preview_active ?
            (width=split_frame.width,height=split_frame.height,width>0 && height>0) :
            SUCCEEDED(preview.get_preview_size(width,height));
        const auto& target=focus_target.snapshot();
        if (target.active && have_size && (width!=target.frame_width || height!=target.frame_height))
            focus_target.invalidate("frame_size_changed");
        cancel_focus_candidates(hwnd);
        SetWindowTextW(status,L"候选区域已取消：画面几何或采集会话已改变");
    }
    focus_target.synchronize(split_preview_active,session,geometry);
    if ((!split_preview_active && preview.preview_paused()) || !session) cancel_focus_tracking("source_stopped");
    if (tracking_requested && focus_target.snapshot().tracking_state==tycapture::TrackingState::Invalidated)
        cancel_focus_tracking("tracking_invalidated");
    if (focus_selection.armed() && (focus_selection_base.session!=session ||
        focus_selection_base.split!=split_preview_active || focus_selection_base.view_revision!=geometry))
        cancel_focus_selection(hwnd);
    if (preview.running()) preview.set_software_presentation(preview_tone.active() || candidate_selection.active() || focus_selection.armed() ||
        focus_target.snapshot().active || tracking_requested || tracking_live() || automatic_tracking_enabled() || preview.crosshair_enabled());
    if (was_active && !focus_target.snapshot().active) {
        SetWindowTextW(status,L"焦点目标已失效，请重新框选");
        InvalidateRect(display,nullptr,FALSE);
    }
}

const tycapture::VideoFrameSource* tracking_source(const tycapture::VideoFrame& frame) {
    const auto& target=focus_target.snapshot();
    const tycapture::VideoFrameSource* selected=nullptr;
    if (frame.source_count>frame.sources.size()) return nullptr;
    for (unsigned i=0;i<frame.source_count;++i) if (frame.sources[i].sequence && frame.sources[i].slot==target.slot) {
        if (selected) return nullptr;
        selected=&frame.sources[i];
    }
    return selected;
}

HRESULT acquire_tracking_frame(tycapture::VideoFrame& frame, std::uint64_t after=0) {
    // Composite age remains legacy metadata; target freshness uses its own source.
    return split_preview_active ? split_capture.get_frame(split_capture.session_id(),MAXUINT64,after,frame) :
        preview.get_frame(frame,300,after);
}

void poll_automatic_tracking(HWND hwnd) {
    if (!automatic_tracking_enabled()) return;
    const auto now=GetTickCount64();
    const auto previous=auto_tracking_controller->latest_frame();
    auto_tracking_controller->poll(now);
    // Keep the last composite visible, but never submit it under a new crop.
    const bool ready = split_preview_active ? split_capture.published_geometry_revision() == split_capture.geometry_revision() :
        preview.running() && !preview.preview_paused();
    if (ready && !focus_selection.armed() && !candidate_selection.active()) {
        tycapture::VideoFrame frame;
        if (SUCCEEDED(acquire_tracking_frame(frame,auto_input_sequence))) {
            try {
                const auto sequence=frame.sequence;
                const HRESULT hr=auto_tracking_controller->submit_exclusive(std::make_unique<tycapture::VideoFrame>(std::move(frame)),now);
                if (SUCCEEDED(hr)) auto_input_sequence=sequence;
            } catch(const std::bad_alloc&) { /* Preserve enabled mode for the next fresh frame. */ }
        }
    }
    if (previous!=auto_tracking_controller->latest_frame()) InvalidateRect(display,nullptr,FALSE);
    // Expiry must remove boxes even when no source callback arrives.
    if (auto_tracking_controller->latest_frame()) InvalidateRect(display,nullptr,FALSE);
    (void)hwnd;
}

HRESULT toggle_automatic_tracking(HWND hwnd) {
    if (automatic_tracking_enabled()) {
        auto_tracking_controller->stop();auto_input_sequence=0;tracking_scaled_sequence=0;
        SetWindowTextW(status,L"自动目标跟踪已关闭");
    } else {
        cancel_focus_candidates(hwnd);cancel_focus_selection(hwnd);cancel_focus_tracking("automatic_mode");
        try {
            if(!auto_tracking_controller) auto_tracking_controller=std::make_unique<tycapture::AutoTrackingController>();
            auto_tracking_controller->set_completion_window(hwnd,tycapture::kAutoTrackingReadyMessage);
            const HRESULT hr=auto_tracking_controller->start();if(FAILED(hr))return hr;
        } catch(const std::bad_alloc&) { return E_OUTOFMEMORY; }
        auto_input_sequence=0;tracking_scaled_sequence=0;
        SetWindowTextW(status,L"自动目标跟踪已开启；目标离开后继续搜索，返回自动恢复");
    }
    sync_focus_target(hwnd);InvalidateRect(display,nullptr,FALSE);return S_OK;
}

HRESULT begin_focus_tracking(HWND hwnd) {
    sync_focus_target(hwnd);
    if (candidate_selection.active() || (candidate_worker && candidate_worker->busy())) return HRESULT_FROM_WIN32(ERROR_BUSY);
    if (!focus_target.snapshot().active || focus_target.snapshot().tracking_state!=tycapture::TrackingState::FixedRoi ||
        (!split_preview_active && preview.preview_paused())) return VFW_E_WRONG_STATE;
    cancel_focus_selection(hwnd);
    tycapture::VideoFrame frame;
    HRESULT hr=acquire_tracking_frame(frame);
    if (FAILED(hr)) return hr;
    const auto* source=tracking_source(frame);
    const auto now=GetTickCount64();
    if (!source || source->received_tick>now || now-source->received_tick>=300) return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    try {
        if (!tracking_controller) tracking_controller=std::make_unique<tycapture::TrackingController>(focus_target);
        tracking_controller->set_completion_window(hwnd,tycapture::kTrackingFrameReadyMessage);
        tracking_requested_source=*source;
        hr=tracking_controller->prepare(*source);
        if (SUCCEEDED(hr)) {
            tracking_requested=true; tracking_input_sequence=0; tracking_render.reset(); tracking_initial_frame={};
            SetWindowTextW(status,L"正在准备跟踪，当前焦点仍固定");
        }
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
      catch (...) { return E_FAIL; }
    return hr;
}

void poll_focus_tracking(HWND hwnd) {
    if (!tracking_controller) return;
    const auto before=focus_target.snapshot().tracking_state;
    const auto now=GetTickCount64();
    tracking_controller->poll(now);
    if (tracking_requested || tracking_live()) {
        tycapture::VideoFrame frame;
        const HRESULT frame_hr=acquire_tracking_frame(frame,tracking_input_sequence);
        if (SUCCEEDED(frame_hr)) {
            const auto* source=tracking_source(frame);
            const auto& expected=tracking_requested_source;
            if (!source || source->session!=expected.session || source->source_id!=expected.source_id ||
                source->slot!=expected.slot || source->view_revision!=expected.view_revision ||
                source->width!=expected.width || source->height!=expected.height || !EqualRect(&source->image_rect,&expected.image_rect)) {
                cancel_focus_tracking("source_changed"); focus_target.invalidate("source_changed");
            } else {
                focus_target.synchronize_source(*source);
                if (tracking_controller->ready()) {
                    const HRESULT hr=tracking_controller->begin(frame,now);
                    if (hr==S_OK) {
                        tracking_input_sequence=frame.sequence;
                        // Freeze initialization input until the first analyzed pair arrives.
                        tracking_initial_frame=std::move(frame);
                        InvalidateRect(display,nullptr,FALSE);
                    } else if (FAILED(hr) && hr!=HRESULT_FROM_WIN32(ERROR_TIMEOUT)) {
                        cancel_focus_tracking("initialization_failed");
                        SetWindowTextW(status,L"无法开始跟踪，请检查区域纹理和大小后重试");
                    }
                } else if (tracking_live()) {
                    const auto sequence=frame.sequence;
                    try {
                        // get_frame created this local vector; no mutable alias escapes UI.
                        const HRESULT hr=tracking_controller->submit_exclusive(std::make_unique<tycapture::VideoFrame>(std::move(frame)),now);
                        if (SUCCEEDED(hr)) tracking_input_sequence=sequence;
                    } catch (const std::bad_alloc&) { cancel_focus_tracking("out_of_memory"); }
                }
            }
        }
    }
    const auto state=focus_target.snapshot().tracking_state;
    if (tracking_live()) {
        auto analyzed=tracking_controller->latest_preview();
        if (analyzed && (!tracking_render || analyzed->frame->sequence>tracking_render->frame->sequence)) {
            tracking_render=std::move(analyzed); tracking_initial_frame={};
            InvalidateRect(display,nullptr,FALSE);
        }
    } else { tracking_render.reset(); tracking_initial_frame={}; tracking_scaled_frame={}; tracking_scaled_sequence=0; }
    if (before!=state) {
        const wchar_t* text=state==tycapture::TrackingState::Initializing ? L"正在初始化跟踪，暂不提供有效裁剪" :
            state==tycapture::TrackingState::Tracking ? L"正在跟踪所选目标" :
            state==tycapture::TrackingState::Suspect ? L"目标校验中，暂不提供有效裁剪" :
            state==tycapture::TrackingState::Lost ? L"目标已丢失，请重新框选" :
            state==tycapture::TrackingState::FixedRoi ? L"跟踪初始化失败，已恢复固定焦点" : L"跟踪已失效，请重新框选";
        SetWindowTextW(status,text); InvalidateRect(display,nullptr,FALSE);
    }
    if (tracking_requested && !tracking_controller->blocks_candidate_analysis() && !tracking_live()) {
        tracking_requested=false;
        if (FAILED(tracking_controller->last_error()) && state==tycapture::TrackingState::FixedRoi)
            SetWindowTextW(status,L"跟踪准备或初始化失败，当前焦点仍固定；请检查纹理后重试");
    }
    sync_focus_target(hwnd);
}

HRESULT begin_focus_selection(HWND hwnd) {
    cancel_focus_tracking("reselected");
    cancel_focus_candidates(hwnd);
    if (!preview.running() && !split_preview_active) return VFW_E_NOT_CONNECTED;
    if (!split_preview_active && preview.preview_paused()) return VFW_E_WRONG_STATE;
    finish_minimal_pointer(hwnd);
    cancel_focus_selection(hwnd);
    if (split_preview_active) {
        const HRESULT hr=split_capture.refresh(split_capture.session_id(),2000);
        if (FAILED(hr) && hr!=E_PENDING) return hr;
        if (split_capture.published_geometry_revision()!=split_capture.geometry_revision()) return HRESULT_FROM_WIN32(ERROR_BUSY);
    }
    tycapture::VideoFrame frame;
    HRESULT hr=acquire_output_frame(frame);
    if (FAILED(hr)) return hr;
    if (!split_preview_active) {
        hr=preview.set_software_presentation(true);
        if (FAILED(hr)) return hr;
    }
    focus_selection_base={};
    focus_selection_base.split=split_preview_active;
    focus_selection_base.session=current_capture_session();
    focus_selection_base.view_revision=split_preview_active ? split_capture.geometry_revision() : preview.geometry_revision();
    focus_selection_base.frame_width=frame.width; focus_selection_base.frame_height=frame.height;
    focus_selection_base.selection_sequence=frame.sequence;
    focus_selection_base.selection_received_utc=frame.received_utc;
    std::array<RECT,4> regions{};
    const unsigned int count=split_preview_active ? split_capture.slots() : 1;
    for (unsigned int i=0;i<count;++i) regions[i]=split_preview_active ? split_capture.image_rect(i) : RECT{0,0,frame.width,frame.height};
    focus_selection.arm(std::move(frame),regions,count);
    SetFocus(hwnd);
    SetWindowTextW(status,L"拖动框选焦点区域；Esc 取消；当前仅固定区域，不跟踪移动物体");
    InvalidateRect(display,nullptr,FALSE);
    return S_OK;
}

bool focus_pointer_message(HWND hwnd, const MSG& message) {
    if (!focus_selection.armed()) return false;
    if (message.message==WM_KEYDOWN && message.wParam==VK_ESCAPE) {
        cancel_focus_selection(hwnd); SetWindowTextW(status,L"已取消框选"); return true;
    }
    if (message.message!=WM_LBUTTONDOWN && message.message!=WM_MOUSEMOVE && message.message!=WM_LBUTTONUP &&
        message.message!=WM_MOUSEWHEEL) return false;
    if (message.hwnd!=hwnd && message.hwnd!=display && !IsChild(display,message.hwnd)) return false;
    if (message.message==WM_MOUSEWHEEL) return true;
    POINT point{GET_X_LPARAM(message.lParam),GET_Y_LPARAM(message.lParam)};
    if (!ClientToScreen(message.hwnd,&point) || !ScreenToClient(display,&point)) return false;
    SetCursor(LoadCursorW(nullptr,IDC_CROSS));
    if (message.message==WM_LBUTTONDOWN) {
        if (focus_selection.begin_drag(point,focus_display_rect())) {
            SetCapture(hwnd);
            if (GetCapture()!=hwnd) cancel_focus_selection(hwnd);
        }
        return true;
    }
    if (!focus_selection.dragging()) return true;
    if (GetCapture()!=hwnd) { cancel_focus_selection(hwnd); return true; }
    focus_selection.move(point);
    if (message.message==WM_LBUTTONUP) {
        RECT roi{};
        const bool valid=focus_selection.bounds(focus_display_rect(),roi);
        const int slot=focus_selection.slot();
        auto selected=focus_selection_base;
        selected.roi=roi;
        if (valid && split_preview_active) {
            tycapture::SplitSlotStatus source;
            if (!split_capture.slot_status(static_cast<unsigned int>(slot),source)) { cancel_focus_selection(hwnd); return true; }
            selected.slot=slot; selected.source_id=source.device_id;
            selected.zoom_percent=source.zoom_percent; selected.mirror=source.mirror;
            selected.focus_x=source.focus_x; selected.focus_y=source.focus_y;
        } else if (valid) {
            selected.source_id=preview.device_id(); selected.zoom_percent=preview.preview_zoom_percent();
            selected.mirror=preview.software_mirror(); selected.focus_x=preview.zoom_focus_x(); selected.focus_y=preview.zoom_focus_y();
        }
        const HRESULT hr=valid ? focus_target.select(std::move(selected)) : E_INVALIDARG;
        cancel_focus_selection(hwnd);
        SetWindowTextW(status,SUCCEEDED(hr) ? L"焦点区域已固定，Agent 可读取裁剪帧；目标移动需重新框选" : L"框选无效，请在同一路画面内选择至少 2×2 像素区域");
        sync_focus_target(hwnd);
    } else if (!(message.wParam & MK_LBUTTON)) cancel_focus_selection(hwnd);
    InvalidateRect(display,nullptr,FALSE);
    return true;
}

HRESULT save_snapshot(HWND hwnd) {
    if (!preview.running() && !split_preview_active) return VFW_E_NOT_CONNECTED;
    if (snapshot_worker.busy()) return HRESULT_FROM_WIN32(ERROR_BUSY);
    HRESULT hr = S_OK;
    if (snapshot_path.empty()) {
        hr = choose_snapshot_path(hwnd, snapshot_path, snapshot_format);
        if (SUCCEEDED(hr)) snapshot_settings_saved = SUCCEEDED(save_user_snapshot_settings());
    }
    if (FAILED(hr)) return hr;
    tycapture::VideoFrame frame{};
    hr = acquire_output_frame(frame);
    if (SUCCEEDED(hr)) hr = snapshot_worker.start(std::move(frame), snapshot_format, snapshot_path, 0, snapshot_timestamp);
    if (SUCCEEDED(hr)) {
        manual_snapshot_encoding = true;
        manual_snapshot_settings_saved = snapshot_settings_saved;
    }
    return hr;
}

HRESULT copy_snapshot(HWND hwnd, tycapture::VideoFrame& frame) {
    const HRESULT hr = snapshot_timestamp ? tycapture::stamp_snapshot_time(frame) : S_OK;
    return FAILED(hr) ? hr : tycapture::copy_frame_to_clipboard(hwnd, frame);
}

HRESULT open_help(HWND hwnd) {
    try {
        std::wstring path;
        const HRESULT exported = tycapture::embedded_help_path(path);
        if (FAILED(exported)) return exported;
        SHELLEXECUTEINFOW info{};
        info.cbSize = sizeof(info); info.hwnd = hwnd; info.lpVerb = L"open";
        info.lpFile = path.c_str(); info.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&info)) return S_OK;
        const DWORD error = GetLastError();
        return error ? HRESULT_FROM_WIN32(error) : E_FAIL;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

void refresh() {
    if (record_starting || record_stopping || monitor_transition) { SetWindowTextW(status, L"Capture state change in progress"); return; }
    if (preview.recording()) { SetWindowTextW(status, L"End recording before refreshing devices"); return; }
    preview.stop();
    preview.clear_compressor();
    preview.clear_audio();
    preview.clear_audio_compressor();
    selected_audio_compressor.clear();
    active_device = CB_ERR;
    SendMessageW(list, CB_RESETCONTENT, 0, 0);
    SendMessageW(audio_list, CB_RESETCONTENT, 0, 0);
    SendMessageW(audio_list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(tycapture::localize_ui_text(L"None")));
    SendMessageW(audio_list, CB_SETCURSEL, 0, 0);
    active_audio = 0;
    SendMessageW(format_list, CB_RESETCONTENT, 0, 0);
    SendMessageW(format_list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(tycapture::localize_ui_text(L"H.265 MP4 (recommended)")));
    SendMessageW(format_list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(tycapture::localize_ui_text(L"Windows Media Video")));
    SendMessageW(format_list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(tycapture::localize_ui_text(L"AVI video")));
    SendMessageW(format_list, CB_SETCURSEL, 0, 0);
    selected_format = tycapture::RecordingFormat::HevcMp4;
    active_compressor = 0;
    bool saved_video_missing = false, saved_audio_missing = false;
    try {
        devices = tycapture::enumerate_video_devices();
        for (const auto& device : devices) SendMessageW(list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(device.name.c_str()));
        if (preferred_devices.video_id.empty()) {
            if (!devices.empty()) SendMessageW(list, CB_SETCURSEL, 0, 0);
        } else {
            const auto match = std::find_if(devices.begin(), devices.end(), [](const tycapture::VideoDevice& device) { return device.id == preferred_devices.video_id; });
            if (match != devices.end()) SendMessageW(list, CB_SETCURSEL, static_cast<WPARAM>(match - devices.begin()), 0);
            else { saved_video_missing = true; if (!devices.empty()) SendMessageW(list, CB_SETCURSEL, 0, 0); }
        }
        SetWindowTextW(status, devices.empty() ? L"未检测到或无法枚举摄像头，请检查连接并刷新" : L"正在启动预览…");
    } catch (...) {
        devices.clear();
        SetWindowTextW(status, L"Unable to enumerate video devices");
    }
    try {
        audio_devices = tycapture::enumerate_audio_devices();
        for (const auto& device : audio_devices) SendMessageW(audio_list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(device.name.c_str()));
        if (!preferred_devices.audio_id.empty() && preferred_devices.audio_id != tycapture::kVideoSourceAudioId) {
            const auto match = std::find_if(audio_devices.begin(), audio_devices.end(), [](const tycapture::VideoDevice& device) { return device.id == preferred_devices.audio_id; });
            if (match != audio_devices.end()) {
                active_audio = static_cast<LRESULT>(match - audio_devices.begin()) + 1;
                SendMessageW(audio_list, CB_SETCURSEL, active_audio, 0);
            } else {
                saved_audio_missing = true;
                active_audio = CB_ERR;
                SendMessageW(audio_list, CB_SETCURSEL, static_cast<WPARAM>(-1), 0);
            }
        }
    } catch (...) {
        audio_devices.clear();
        SetWindowTextW(status, L"Audio devices unavailable");
    }
    SendMessageW(audio_list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(tycapture::localize_ui_text(L"Audio from video device")));
    if (preferred_devices.audio_id == tycapture::kVideoSourceAudioId) {
        active_audio = static_cast<LRESULT>(audio_devices.size()) + 1;
        SendMessageW(audio_list, CB_SETCURSEL, active_audio, 0);
    }
    try {
        compressors = tycapture::enumerate_video_compressors();
    } catch (...) {
        compressors.clear();
        SetWindowTextW(status, L"Video compressors unavailable");
    }
    try { audio_compressors = tycapture::enumerate_audio_compressors(); }
    catch (...) { audio_compressors.clear(); SetWindowTextW(status, L"Audio compressors unavailable"); }
    if (saved_video_missing || saved_audio_missing) SetWindowTextW(status,
        saved_video_missing && saved_audio_missing ? L"Saved video and audio devices unavailable" :
        saved_video_missing ? L"Saved video device unavailable" : L"Saved audio device unavailable");
    if (devices.empty()) SetWindowTextW(status, L"未检测到或无法枚举摄像头，请检查连接并刷新");
}

LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp) {
    if (setup_close_message && message == setup_close_message) {
        if (!IsWindowEnabled(hwnd) || preview_reconfiguration_busy()) return tycapture::kSetupCloseBusy;
        // Recheck capture state on the posted message, even if a recording starts after the reply.
        if (wp == 1) {
            DestroyWindow(hwnd);
            return tycapture::kSetupCloseAccepted;
        }
        return PostMessageW(hwnd, setup_close_message, 1, 0) ? tycapture::kSetupCloseAccepted : tycapture::kSetupCloseBusy;
    }
    switch (message) {
    case WM_CANCELMODE:
        finish_preview_pan();
        cancel_focus_candidates(hwnd);
        cancel_focus_selection(hwnd);
        finish_minimal_pointer(hwnd);
        return 0;
    case WM_CAPTURECHANGED:
        if (reinterpret_cast<HWND>(lp) != hwnd) { cancel_focus_candidates(hwnd); cancel_focus_selection(hwnd); }
        if (reinterpret_cast<HWND>(lp) != hwnd) minimal_pointer_hit = HTNOWHERE;
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) { finish_preview_pan(); cancel_focus_candidates(hwnd); cancel_focus_selection(hwnd); finish_minimal_pointer(hwnd); }
        break;
    case WM_GETMINMAXINFO:
        if (!fullscreen) reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = minimal_mode ? POINT{160, 90} : POINT{820, 230};
        return 0;
    case WM_CREATE:
        main_menu = CreateMenu();
        file_menu = CreatePopupMenu();
        view_menu = CreatePopupMenu();
        aspect_menu = CreatePopupMenu();
        monitor_menu = CreatePopupMenu();
        flip_menu = CreatePopupMenu();
        renderer_menu = CreatePopupMenu();
        capture_menu = CreatePopupMenu();
        audio_mixer_menu = CreatePopupMenu();
        audio_codec_menu = CreatePopupMenu();
        video_codec_menu = CreatePopupMenu();
        avi_master_menu = CreatePopupMenu();
        help_menu = CreatePopupMenu();
        if (!main_menu || !file_menu || !view_menu || !aspect_menu || !monitor_menu || !flip_menu || !renderer_menu || !capture_menu || !audio_mixer_menu || !audio_codec_menu || !video_codec_menu || !avi_master_menu || !help_menu) {
            if (main_menu) DestroyMenu(main_menu);
            if (file_menu) DestroyMenu(file_menu);
            if (view_menu) DestroyMenu(view_menu);
            if (aspect_menu) DestroyMenu(aspect_menu);
            if (monitor_menu) DestroyMenu(monitor_menu);
            if (flip_menu) DestroyMenu(flip_menu);
            if (renderer_menu) DestroyMenu(renderer_menu);
            if (capture_menu) DestroyMenu(capture_menu);
            if (audio_mixer_menu) DestroyMenu(audio_mixer_menu);
            if (audio_codec_menu) DestroyMenu(audio_codec_menu);
            if (video_codec_menu) DestroyMenu(video_codec_menu);
            if (avi_master_menu) DestroyMenu(avi_master_menu);
            if (help_menu) DestroyMenu(help_menu);
            main_menu = nullptr;
            view_menu = nullptr;
            return -1;
        }
        if (main_menu && view_menu) {
            AppendMenuW(file_menu, MF_STRING, kOpenVideoFolder, L"Open video folder");
            AppendMenuW(file_menu, MF_STRING, kOpenSnapshotFolder, L"Open snapshot folder");
            AppendMenuW(main_menu, MF_POPUP, reinterpret_cast<UINT_PTR>(file_menu), L"File");
            AppendMenuW(view_menu, MF_STRING | MF_CHECKED, kViewAspect, L"Keep aspect ratio");
            AppendMenuW(aspect_menu, MF_STRING | MF_CHECKED, kAspectSource, L"Source");
            AppendMenuW(aspect_menu, MF_STRING, kAspect4x3, L"4:3");
            AppendMenuW(aspect_menu, MF_STRING, kAspect16x9, L"16:9");
            AppendMenuW(aspect_menu, MF_STRING, kAspect16x10, L"16:10");
            AppendMenuW(aspect_menu, MF_STRING, kAspectSquare, L"1:1");
            AppendMenuW(view_menu, MF_POPUP, reinterpret_cast<UINT_PTR>(aspect_menu), L"Aspect ratio");
            AppendMenuW(monitor_menu, MF_STRING | MF_CHECKED, kMonitorDefault, L"Current display");
            AppendMenuW(view_menu, MF_POPUP, reinterpret_cast<UINT_PTR>(monitor_menu), L"Full screen display");
            AppendMenuW(flip_menu, MF_STRING | MF_GRAYED, kDeviceMirror, L"Device mirror");
            AppendMenuW(flip_menu, MF_STRING | MF_GRAYED, kDeviceFlip, L"Device vertical flip");
            AppendMenuW(flip_menu, MF_STRING | MF_GRAYED, kSoftwareMirror, L"软件水平镜像");
            AppendMenuW(flip_menu, MF_SEPARATOR, 0, nullptr);
            for (unsigned int slot = 0; slot < 4; ++slot) {
                wchar_t label[48];
                swprintf_s(label, L"分屏摄像头 %u 水平镜像", slot + 1);
                AppendMenuW(flip_menu, MF_STRING | MF_GRAYED, kSplitMirrorBase + slot, label);
            }
            AppendMenuW(view_menu, MF_POPUP, reinterpret_cast<UINT_PTR>(flip_menu), L"Device orientation");
            AppendMenuW(view_menu, MF_STRING, kViewPause, L"Pause preview\tSpace");
            AppendMenuW(view_menu, MF_STRING, kFocusCandidates, L"查找焦点候选\tCtrl+Shift+R");
            AppendMenuW(view_menu, MF_STRING, kFocusSelect, L"框选焦点目标\tCtrl+R");
            AppendMenuW(view_menu, MF_STRING, kFocusClear, L"清除焦点目标");
            AppendMenuW(view_menu, MF_STRING, kFocusTrackStart, L"自动目标跟踪");
            AppendMenuW(view_menu, MF_STRING, kViewZoom, L"Zoom preview\tCtrl+Z");
            AppendMenuW(view_menu, MF_STRING, kPreview, L"Single-camera preview");
            AppendMenuW(view_menu, MF_STRING | MF_GRAYED, kSplitPreview2, L"Start 2-camera split preview");
            AppendMenuW(view_menu, MF_STRING | MF_GRAYED, kSplitPreview4, L"Start 4-camera split preview");
            AppendMenuW(view_menu, MF_STRING | MF_GRAYED, kSplitSetup, L"Configure split cameras...");
            AppendMenuW(view_menu, MF_STRING, kCrosshair, L"Composition grid");
            AppendMenuW(renderer_menu, MF_STRING, kWindowlessPreview, L"VMR9 windowless preview");
            AppendMenuW(view_menu, MF_POPUP, reinterpret_cast<UINT_PTR>(renderer_menu), L"Renderer compatibility");
            AppendMenuW(view_menu, MF_STRING, kImageControls, L"Image controls...");
            AppendMenuW(view_menu, MF_STRING | MF_GRAYED, kCancelAutoTune, L"Cancel auto tune");
            AppendMenuW(view_menu, MF_STRING, kPreviewTone, L"预览明暗...");
            AppendMenuW(view_menu, MF_STRING, kTestCard, L"LED test card...");
            AppendMenuW(view_menu, MF_STRING, kRememberControls, L"Remember camera controls");
            AppendMenuW(view_menu, MF_STRING, kViewTopmost, L"Always on top");
            AppendMenuW(view_menu, MF_STRING, kRestorePreviewSize, L"Restore preview size");
            AppendMenuW(view_menu, MF_STRING, kViewFullscreen, L"Full screen");
            AppendMenuW(view_menu, MF_STRING, kViewChrome, L"Hide title and menu");
            AppendMenuW(view_menu, MF_STRING, kViewMinimal, L"Minimal mode (video only)	Ctrl+M");
            AppendMenuW(main_menu, MF_POPUP, reinterpret_cast<UINT_PTR>(view_menu), L"View");
            AppendMenuW(capture_menu, MF_STRING, kClipboardMode, L"Copy snapshots to clipboard");
            AppendMenuW(capture_menu, MF_STRING, kSnapshotTimestamp, L"Add timestamp to snapshots");
            AppendMenuW(capture_menu, MF_STRING, kSnapshotSetup, L"Configure snapshot file...");
            AppendMenuW(capture_menu, MF_STRING, kStillSnapshot, L"Still pin snapshot");
            AppendMenuW(capture_menu, MF_STRING, kStillFormat, L"Still pin format...");
            AppendMenuW(capture_menu, MF_STRING, kStillDuringRecord, L"Enable still snapshots during recording");
            AppendMenuW(capture_menu, MF_STRING, kTimedStill, L"Use still pin for timed snapshots");
            AppendMenuW(capture_menu, MF_STRING, kExternalStill, L"Listen for camera snapshot button");
            AppendMenuW(capture_menu, MF_STRING, kExternalDuringRecord, L"Enable camera button during recording");
            AppendMenuW(capture_menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(capture_menu, MF_STRING, kTimedStart, L"Start timed snapshots...");
            AppendMenuW(capture_menu, MF_STRING | MF_GRAYED, kTimedStop, L"Stop timed snapshots");
            AppendMenuW(capture_menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(capture_menu, MF_STRING, kRecordLimit, L"Recording time limit...");
            AppendMenuW(capture_menu, MF_STRING, kHevcBitrate, L"H.265 bitrate...");
            AppendMenuW(avi_master_menu, MF_STRING | MF_CHECKED, kAviMasterNone, L"None");
            AppendMenuW(avi_master_menu, MF_STRING, kAviMasterVideo, L"Video");
            AppendMenuW(avi_master_menu, MF_STRING, kAviMasterAudio, L"Audio");
            AppendMenuW(capture_menu, MF_POPUP, reinterpret_cast<UINT_PTR>(avi_master_menu), L"AVI master stream");
            AppendMenuW(capture_menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(capture_menu, MF_STRING, kAudioProperties, L"Audio device properties...");
            AppendMenuW(capture_menu, MF_STRING, kAudioFormat, L"Audio capture format...");
            AppendMenuW(audio_codec_menu, MF_STRING | MF_CHECKED, kAudioCodecBase, L"Uncompressed");
            AppendMenuW(capture_menu, MF_POPUP, reinterpret_cast<UINT_PTR>(audio_codec_menu), L"Audio compressor");
            AppendMenuW(video_codec_menu, MF_STRING | MF_CHECKED, kVideoCodecBase, L"Source format (no compression)");
            AppendMenuW(capture_menu, MF_POPUP, reinterpret_cast<UINT_PTR>(video_codec_menu), L"AVI video compressor");
            AppendMenuW(capture_menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(capture_menu, MF_STRING, kAudioMonitor, L"Monitor audio");
            AppendMenuW(capture_menu, MF_STRING, kMonitorMute, L"Mute monitor");
            AppendMenuW(capture_menu, MF_STRING, kMonitorDown, L"Monitor volume down\tF9");
            AppendMenuW(capture_menu, MF_STRING, kMonitorUp, L"Monitor volume up\tF10");
            AppendMenuW(main_menu, MF_POPUP, reinterpret_cast<UINT_PTR>(capture_menu), L"Capture");
            AppendMenuW(audio_mixer_menu, MF_STRING | MF_GRAYED, 0, L"Audio inputs unavailable");
            AppendMenuW(main_menu, MF_POPUP, reinterpret_cast<UINT_PTR>(audio_mixer_menu), L"Audio source inputs");
            AppendMenuW(help_menu, MF_STRING, kHelpContents, L"User guide\tF1");
            AppendMenuW(help_menu, MF_STRING, kCheckForUpdate, L"检查更新...");
            AppendMenuW(help_menu, MF_STRING, kHelpAbout, L"About TYcapture-AI");
            AppendMenuW(main_menu, MF_POPUP, reinterpret_cast<UINT_PTR>(help_menu), L"Help");
            SetMenu(hwnd, main_menu);
        }
        chrome_bits = GetWindowLongPtrW(hwnd, GWL_STYLE) & (WS_CAPTION | WS_SYSMENU);
        list = CreateWindowW(L"COMBOBOX", nullptr, WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                             8, 8, 300, 300, hwnd, reinterpret_cast<HMENU>(kDeviceList), nullptr, nullptr);
         CreateWindowW(L"BUTTON", tycapture::localize_ui_text(L"Refresh"), WS_CHILD | WS_VISIBLE, 316, 8, 76, 25, hwnd, reinterpret_cast<HMENU>(kRefresh), nullptr, nullptr);
         CreateWindowW(L"BUTTON", tycapture::localize_ui_text(L"Properties"), WS_CHILD | WS_VISIBLE, 400, 8, 96, 25, hwnd, reinterpret_cast<HMENU>(kProperties), nullptr, nullptr);
         CreateWindowW(L"BUTTON", tycapture::localize_ui_text(L"Snapshot"), WS_CHILD | WS_VISIBLE, 504, 8, 88, 25, hwnd, reinterpret_cast<HMENU>(kSnapshot), nullptr, nullptr);
         CreateWindowW(L"BUTTON", tycapture::localize_ui_text(L"Record..."), WS_CHILD | WS_VISIBLE, 8, 40, 100, 25, hwnd, reinterpret_cast<HMENU>(kRecord), nullptr, nullptr);
         CreateWindowW(L"BUTTON", tycapture::localize_ui_text(L"End recording"), WS_CHILD | WS_VISIBLE, 116, 40, 112, 25, hwnd, reinterpret_cast<HMENU>(kEndRecord), nullptr, nullptr);
         CreateWindowW(L"STATIC", tycapture::localize_ui_text(L"Audio:"), WS_CHILD | WS_VISIBLE, 240, 44, 48, 20, hwnd, nullptr, nullptr, nullptr);
        audio_list = CreateWindowW(L"COMBOBOX", nullptr, WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                                   292, 40, 350, 260, hwnd, reinterpret_cast<HMENU>(kAudioList), nullptr, nullptr);
         show_title = CreateWindowW(L"BUTTON", tycapture::localize_ui_text(L"Show menu"), WS_CHILD, 650, 40, 110, 25, hwnd, reinterpret_cast<HMENU>(kShowTitle), nullptr, nullptr);
         CreateWindowW(L"STATIC", tycapture::localize_ui_text(L"Recording format:"), WS_CHILD | WS_VISIBLE, 8, 76, 82, 20, hwnd, nullptr, nullptr, nullptr);
        format_list = CreateWindowW(L"COMBOBOX", nullptr, WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                                        96, 72, 240, 260, hwnd, reinterpret_cast<HMENU>(kFormatList), nullptr, nullptr);
         display = CreateWindowW(L"STATIC", nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | SS_OWNERDRAW, 0, 104, 1, 1, hwnd, reinterpret_cast<HMENU>(kVideoSurface), nullptr, nullptr);
         SetWindowSubclass(display, display_subclass_proc, 1, 0);
        status = CreateWindowW(L"STATIC", nullptr, WS_CHILD | WS_VISIBLE, 8, 0, 1, 20, hwnd, nullptr, nullptr, nullptr);
        recording_info = CreateWindowW(L"STATIC", nullptr, WS_CHILD | WS_VISIBLE | SS_RIGHT, 0, 0, 1, 20, hwnd, reinterpret_cast<HMENU>(kRecordingInfo), nullptr, nullptr);
        record_indicator = CreateWindowW(L"STATIC", nullptr, WS_CHILD | SS_OWNERDRAW, 0, 0, 12, 12, hwnd, reinterpret_cast<HMENU>(kRecordIndicator), nullptr, nullptr);
        record_red_brush = CreateSolidBrush(RGB(0xE5, 0x26, 0x26));
         exit_fullscreen = CreateWindowW(L"BUTTON", tycapture::localize_ui_text(L"Exit full screen"), WS_CHILD, 0, 0, 130, 25, hwnd, reinterpret_cast<HMENU>(kExitFullscreen), nullptr, nullptr);
        {
            const HRESULT device_settings = load_user_device_settings();
            refresh();
            if (FAILED(device_settings)) SetWindowTextW(status, L"Device settings could not be loaded");
        }
        if (FAILED(load_user_snapshot_settings())) SetWindowTextW(status, L"Snapshot settings could not be loaded");
        if (FAILED(load_user_snapshot_timestamp())) SetWindowTextW(status, L"Snapshot timestamp setting could not be loaded");
        if (FAILED(load_user_recording_settings())) SetWindowTextW(status, L"Recording settings could not be loaded");
        if (FAILED(load_user_still_settings())) SetWindowTextW(status, L"Still settings could not be loaded");
        CheckMenuRadioItem(avi_master_menu, kAviMasterNone, kAviMasterAudio, kAviMasterNone + static_cast<UINT>(avi_master), MF_BYCOMMAND);
        CheckMenuItem(capture_menu, kStillDuringRecord, MF_BYCOMMAND | (still_during_recording ? MF_CHECKED : MF_UNCHECKED));
        CheckMenuItem(capture_menu, kTimedStill, MF_BYCOMMAND | (timed_still ? MF_CHECKED : MF_UNCHECKED));
        CheckMenuItem(capture_menu, kExternalDuringRecord, MF_BYCOMMAND | (external_during_recording ? MF_CHECKED : MF_UNCHECKED));
        if (FAILED(load_user_recording_target())) SetWindowTextW(status, L"Recording target could not be loaded");
        if (FAILED(load_user_view_settings(hwnd))) SetWindowTextW(status, L"View settings could not be loaded");
        if (FAILED(load_user_renderer_settings())) SetWindowTextW(status, L"Renderer settings could not be loaded");
        load_preview_tone();
        if (FAILED(load_user_control_memory())) SetWindowTextW(status, L"Camera control memory could not be loaded");
        if (FAILED(agent_pipe.start(L"\\\\.\\pipe\\TYcapture-AI-v1-" + std::to_wstring(GetCurrentProcessId()))))
            SetWindowTextW(status, L"Agent interface unavailable");
        if (!SetTimer(hwnd, kPipeTimer, 20, nullptr)) {
            agent_pipe.stop();
            SetWindowTextW(status, L"Capture event monitoring unavailable");
         } else event_monitor_ready = true;
         if (devices.empty()) SetWindowTextW(status, L"未检测到或无法枚举摄像头，请检查连接并刷新");
         if (!startup_options.has_video_device && !startup_options.snapshot && !startup_options.capture && !devices.empty())
             PostMessageW(hwnd, WM_COMMAND, kPreview, 0);
        if (startup_options.has_video_device || startup_options.snapshot || startup_options.capture) PostMessageW(hwnd, kStartupCommand, 0, 0);
        return 0;
    case kStartupCommand: {
        if (startup_options.has_video_device) {
            if (startup_options.video_device >= devices.size()) { finish_startup(hwnd, HRESULT_FROM_WIN32(ERROR_NOT_FOUND)); return 0; }
            SendMessageW(list, CB_SETCURSEL, startup_options.video_device, 0);
        }
        if (!startup_options.snapshot && !startup_options.capture) {
            if (startup_options.has_video_device) PostMessageW(hwnd, WM_COMMAND, kPreview, 0);
            return 0;
        }
        if (!event_monitor_ready) { finish_startup(hwnd, E_FAIL); return 0; }
        const LRESULT selected = SendMessageW(list, CB_GETCURSEL, 0, 0);
        if (selected == CB_ERR || selected < 0 || static_cast<size_t>(selected) >= devices.size()) { finish_startup(hwnd, HRESULT_FROM_WIN32(ERROR_NOT_FOUND)); return 0; }
        if ((startup_options.snapshot && snapshot_path.empty()) || (startup_options.capture && !has_recording_target)) {
            finish_startup(hwnd, HRESULT_FROM_WIN32(ERROR_NOT_FOUND));
            return 0;
        }
        if (startup_options.capture && SendMessageW(audio_list, CB_GETCURSEL, 0, 0) == CB_ERR) { finish_startup(hwnd, HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED)); return 0; }
        HRESULT hr = preview.start(devices[static_cast<size_t>(selected)].id, display);
        if (FAILED(hr)) { finish_startup(hwnd, hr); return 0; }
        active_device = selected;
        if (startup_options.snapshot) {
            startup_due = startup_tick + startup_options.snapshot_delay_ms;
            startup_deadline = (std::max)(startup_due, GetTickCount64()) + 10000;
            if (!SetTimer(hwnd, kStartupTimer, 100, nullptr)) { finish_startup(hwnd, E_FAIL); return 0; }
            SetWindowTextW(status, L"Waiting for automatic snapshot");
            return 0;
        }
        std::wstring path;
        for (unsigned int attempt = 0; attempt < 32; ++attempt) {
            hr = tycapture::next_recording_path(recording_target, path);
            if (FAILED(hr)) break;
            hr = start_recording_path(hwnd, path, recording_target.format);
            if (hr != HRESULT_FROM_WIN32(ERROR_FILE_EXISTS) && hr != HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS)) break;
        }
        if (FAILED(hr)) { finish_startup(hwnd, hr); return 0; }
        automatic_recording = true;
        SetWindowTextW(status, L"Automatic recording started");
        return 0;
    }
    case WM_TIMER:
        if (wp == kUpdateTimer) { poll_update(hwnd); return 0; }
        if (wp == kRecordIndicatorTimer) {
            record_indicator_on = !record_indicator_on;
            InvalidateRect(record_indicator, nullptr, FALSE);
            return 0;
        }
        if (wp == kExternalTimer) {
            if (!external_listening && !external_drain) return 0;
            if (!preview.running() || preview.session_id() != external_session) {
                stop_external_still(hwnd);
                SetWindowTextW(status, L"Camera button listener stopped: capture session changed");
                return 0;
            }
            if (external_listening && !external_clipboard && snapshot_worker.busy()) return 0;
            tycapture::VideoFrame frame{};
            HRESULT hr = preview.get_still_event(frame, external_session, external_sequence);
            if (hr == HRESULT_FROM_WIN32(ERROR_NO_DATA) || hr == E_PENDING) return 0;
            if (SUCCEEDED(hr)) {
                external_sequence = frame.sequence;
                if (!external_listening) return 0;
                if (external_clipboard) hr = copy_snapshot(hwnd, frame);
                else {
                    hr = snapshot_worker.start(std::move(frame), external_format, external_path, 0, snapshot_timestamp);
                    external_encoding = SUCCEEDED(hr);
                }
            }
            if (FAILED(hr)) {
                external_drain = false;
                const HRESULT close_hr = stop_external_still(hwnd);
                wchar_t error[112]; swprintf_s(error, L"相机按钮监听已停止（0x%08lX）", static_cast<unsigned long>(FAILED(close_hr) ? close_hr : hr));
                SetWindowTextW(status, error);
            } else if (external_clipboard) SetWindowTextW(status, L"Camera snapshot copied");
            return 0;
        }
        if (wp == kStillTimer) {
            if (!still_pending) return 0;
            tycapture::VideoFrame frame{};
            HRESULT hr = preview.get_still_frame(frame, still_session);
            if ((hr == HRESULT_FROM_WIN32(ERROR_NO_DATA) || hr == E_PENDING) && GetTickCount64() < still_deadline) return 0;
            if (hr == HRESULT_FROM_WIN32(ERROR_NO_DATA) || hr == E_PENDING) hr = HRESULT_FROM_WIN32(ERROR_TIMEOUT);
            KillTimer(hwnd, kStillTimer);
            still_pending = false;
            HRESULT closed = S_OK;
            if (preview.running() && preview.session_id() == still_session) {
                monitor_transition = true;
                closed = preview.close_still(still_session, SUCCEEDED(hr));
                monitor_transition = false;
            }
            if (SUCCEEDED(hr) && FAILED(closed)) hr = closed;
            if (still_from_timed && timed_running && preview.running() && SUCCEEDED(closed)) timed_session = preview.session_id();
            if (SUCCEEDED(hr)) {
                if (still_clipboard) hr = copy_snapshot(hwnd, frame);
                else {
                    hr = snapshot_worker.start(std::move(frame), still_format, still_path, still_from_timed ? timed_generation : 0, snapshot_timestamp);
                    still_encoding = SUCCEEDED(hr) && !still_from_timed;
                }
            }
            if (FAILED(hr)) {
                if (still_from_timed && timed_running) stop_timed_snapshots(hwnd);
                wchar_t error[96]; swprintf_s(error, L"静态引脚截图失败（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            } else if (!still_from_timed || still_clipboard) SetWindowTextW(status, still_clipboard ? L"Still snapshot copied" : L"Saving still snapshot");
            return 0;
        }
        if (wp == kStartupTimer) {
            if (!preview.running()) { finish_startup(hwnd, VFW_E_NOT_CONNECTED); return 0; }
            const std::uint64_t now = GetTickCount64();
            if (now < startup_due) return 0;
            tycapture::VideoFrame frame{};
            HRESULT hr = preview.get_frame(frame);
            if ((hr == HRESULT_FROM_WIN32(ERROR_NO_DATA) || hr == HRESULT_FROM_WIN32(ERROR_TIMEOUT)) && now < startup_deadline) return 0;
            std::wstring saved;
            if (SUCCEEDED(hr) && snapshot_timestamp) hr = tycapture::stamp_snapshot_time(frame);
            if (SUCCEEDED(hr)) hr = tycapture::save_numbered_snapshot(frame, snapshot_format, snapshot_path, saved);
            if (SUCCEEDED(hr)) SetWindowTextW(status, saved.c_str());
            finish_startup(hwnd, hr);
            return 0;
        }
        if (wp == kRecordTimer) {
            sync_record_indicator(hwnd);
            if (record_starting || record_stopping) return 0;
            if (split_recording) {
                if (!split_preview_active || !split_capture.running()) {
                    KillTimer(hwnd, kRecordTimer);
                    SendMessageW(hwnd, WM_COMMAND, kEndRecord, 0);
                    return 0;
                }
                const auto session = split_capture.session_id();
                tycapture::VideoFrame frame;
                const HRESULT frame_hr = split_capture.get_frame(session, 2000, split_record_sequence, frame);
                if (frame_hr == E_PENDING || frame_hr == HRESULT_FROM_WIN32(ERROR_NO_DATA) || frame_hr == HRESULT_FROM_WIN32(ERROR_TIMEOUT)) return 0;
                if (FAILED(frame_hr)) {
                    KillTimer(hwnd, kRecordTimer);
                    SendMessageW(hwnd, WM_COMMAND, kEndRecord, 0);
                    return 0;
                }
                const HRESULT submit_hr = split_recorder.video(session, static_cast<std::int64_t>(GetTickCount64()) * 10000, frame);
                if (SUCCEEDED(submit_hr)) split_record_sequence = frame.sequence;
                else if (FAILED(submit_hr)) {
                    KillTimer(hwnd, kRecordTimer);
                    SendMessageW(hwnd, WM_COMMAND, kEndRecord, 0);
                    return 0;
                }
                const std::uint64_t now = GetTickCount64();
                if (tycapture::recording_time_reached(record_started_ms, now, record_limit_seconds)) {
                    KillTimer(hwnd, kRecordTimer);
                    record_auto_stopping = true;
                    SendMessageW(hwnd, WM_COMMAND, kEndRecord, 0);
                    record_auto_stopping = false;
                    return 0;
                }
                if (now >= record_last_status_ms && now - record_last_status_ms >= 1000) {
                    WIN32_FILE_ATTRIBUTE_DATA data{};
                    const bool known = GetFileAttributesExW(recording_path.c_str(), GetFileExInfoStandard, &data) != FALSE;
                    const std::uint64_t bytes = (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
                    SetWindowTextW(recording_info, tycapture::format_recording_progress(now - record_started_ms, known, bytes).c_str());
                    record_last_status_ms = now;
                }
                return 0;
            }
            if (!preview.recording()) {
                KillTimer(hwnd, kRecordTimer);
                recording_path.clear();
                SetWindowTextW(recording_info, L"");
                return 0;
            }
            if (FAILED(preview.recording_error())) {
                KillTimer(hwnd, kRecordTimer);
                SendMessageW(hwnd, WM_TIMER, kPipeTimer, 0);
                return 0;
            }
            const std::uint64_t now = GetTickCount64();
            if (tycapture::recording_time_reached(record_started_ms, now, record_limit_seconds)) {
                KillTimer(hwnd, kRecordTimer);
                record_auto_stopping = true;
                SendMessageW(hwnd, WM_COMMAND, kEndRecord, 0);
                record_auto_stopping = false;
                return 0;
            }
            if (now >= record_last_status_ms && now - record_last_status_ms >= 1000) {
                WIN32_FILE_ATTRIBUTE_DATA data{};
                const bool known = GetFileAttributesExW(recording_path.c_str(), GetFileExInfoStandard, &data) != FALSE;
                const std::uint64_t bytes = (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
                const auto text = tycapture::format_recording_progress(now - record_started_ms, known, bytes);
                SetWindowTextW(recording_info, text.c_str());
                record_last_status_ms = now;
            }
            return 0;
        }
        if (wp == kSnapshotTimer) {
            if (!timed_running) return 0;
            const std::uint64_t capture_session = current_capture_session();
            if (!capture_session || capture_session != timed_session) {
                stop_timed_snapshots(hwnd);
                SetWindowTextW(status, L"定时截图已停止：采集会话已改变");
                return 0;
            }
            if (still_pending || (!timed_clipboard && snapshot_worker.busy())) return 0;
            if (timed_shared_external) {
                HRESULT hr = external_listening && external_session == timed_session
                    ? preview.trigger_still(external_session) : VFW_E_WRONG_STATE;
                if (FAILED(hr)) {
                    stop_timed_snapshots(hwnd);
                    wchar_t error[96]; swprintf_s(error, L"定时静态引脚截图失败（0x%08lX）", static_cast<unsigned long>(hr));
                    SetWindowTextW(status, error);
                }
                return 0;
            }
            if (timed_still) {
                const HRESULT hr = begin_still_snapshot(hwnd, timed_clipboard, timed_path, timed_format, true);
                if (SUCCEEDED(hr)) timed_session = still_session;
                else {
                    stop_timed_snapshots(hwnd);
                    wchar_t error[96]; swprintf_s(error, L"定时静态引脚截图失败（0x%08lX）", static_cast<unsigned long>(hr));
                    SetWindowTextW(status, error);
                }
                return 0;
            }
            tycapture::VideoFrame frame{};
            HRESULT hr = acquire_output_frame(frame);
            if (SUCCEEDED(hr)) hr = timed_clipboard ? copy_snapshot(hwnd, frame)
                : snapshot_worker.start(std::move(frame), timed_format, timed_path, timed_generation, snapshot_timestamp);
            if (FAILED(hr)) {
                stop_timed_snapshots(hwnd);
                wchar_t error[96];
                swprintf_s(error, L"定时截图已停止（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            } else if (timed_clipboard) SetWindowTextW(status, L"Timed snapshot copied");
            return 0;
        }
        if (wp == kPipeTimer) {
            sync_focus_target(hwnd);
            sync_record_indicator(hwnd);
            sync_pause_display();
            if (!candidate_selection.active() && !tracking_live() && preview.running() && (preview.software_mirror() || preview.software_presentation()) && !preview.preview_paused()) {
                static ULONGLONG last_mirror_redraw = 0;
                const ULONGLONG now = GetTickCount64();
                if (now - last_mirror_redraw >= 33) { last_mirror_redraw = now; InvalidateRect(display, nullptr, FALSE); }
            }
            if (split_preview_active) {
                const auto session = split_capture.session_id();
                const HRESULT refresh_hr = split_capture.refresh(session, 2000);
                if (SUCCEEDED(refresh_hr) || refresh_hr == E_PENDING || refresh_hr == HRESULT_FROM_WIN32(ERROR_NO_DATA) || refresh_hr == HRESULT_FROM_WIN32(ERROR_TIMEOUT)) {
                    const HRESULT frame_hr = split_capture.get_frame(session, 2000, split_frame.sequence, split_frame);
                    if (FAILED(frame_hr) && frame_hr != E_PENDING && frame_hr != HRESULT_FROM_WIN32(ERROR_NO_DATA) && frame_hr != HRESULT_FROM_WIN32(ERROR_TIMEOUT)) {
                        stop_split_preview(hwnd);
                        SetWindowTextW(status, L"Split preview stopped: frame unavailable");
                    } else if (SUCCEEDED(frame_hr) && !candidate_selection.active() && !tracking_live()) InvalidateRect(display, nullptr, FALSE);
                } else {
                    stop_split_preview(hwnd);
                    SetWindowTextW(status, L"Split preview stopped: camera error");
                }
            }
            poll_focus_tracking(hwnd);
            poll_automatic_tracking(hwnd);
            poll_focus_candidates(hwnd);
            tycapture::SnapshotResult snapshot_result{};
            if (snapshot_worker.poll(snapshot_result)) {
                if (external_encoding) {
                    external_encoding = false;
                    if (FAILED(snapshot_result.hr)) {
                        const HRESULT close_hr = external_listening ? stop_external_still(hwnd) : S_OK;
                        wchar_t error[112]; swprintf_s(error, L"相机按钮截图保存失败（0x%08lX）", static_cast<unsigned long>(FAILED(close_hr) ? close_hr : snapshot_result.hr));
                        SetWindowTextW(status, error);
                    } else SetWindowTextW(status, snapshot_result.path.c_str());
                } else if (manual_snapshot_encoding) {
                    manual_snapshot_encoding = false;
                    if (FAILED(snapshot_result.hr)) {
                        wchar_t error[96]; swprintf_s(error, L"截图保存失败（0x%08lX）", static_cast<unsigned long>(snapshot_result.hr));
                        SetWindowTextW(status, error);
                    } else SetWindowTextW(status, manual_snapshot_settings_saved ? snapshot_result.path.c_str() : L"Snapshot saved; settings could not be saved");
                } else if (still_encoding) {
                    still_encoding = false;
                    if (FAILED(snapshot_result.hr)) {
                        wchar_t error[96]; swprintf_s(error, L"静态引脚截图保存失败（0x%08lX）", static_cast<unsigned long>(snapshot_result.hr));
                        SetWindowTextW(status, error);
                    } else SetWindowTextW(status, snapshot_result.path.c_str());
                } else if (timed_running && snapshot_result.generation == timed_generation && FAILED(snapshot_result.hr)) {
                    stop_timed_snapshots(hwnd);
                    wchar_t error[96];
                    swprintf_s(error, L"定时截图已停止（0x%08lX）", static_cast<unsigned long>(snapshot_result.hr));
                    SetWindowTextW(status, error);
                } else if (timed_running && snapshot_result.generation == timed_generation) SetWindowTextW(status, snapshot_result.path.c_str());
            }
            tycapture::GraphFault fault{};
            if (preview.poll_graph_fault(fault)) {
                active_device = CB_ERR;
                KillTimer(hwnd, kRecordTimer);
                recording_path.clear();
                SetWindowTextW(recording_info, L"");
                wchar_t error[160];
                swprintf_s(error, fault.during_recording ? L"录像中断，文件可能不完整（0x%08lX）" : L"预览中断（0x%08lX）", static_cast<unsigned long>(fault.reason));
                SetWindowTextW(status, error);
                if (automatic_recording && fault.during_recording) {
                    automatic_recording = false;
                    if (startup_options.close) { application_exit_code = 1; PostMessageW(hwnd, WM_CLOSE, 0, 0); }
                }
            }
            auto_tune.tick();
            static std::wstring last_tune_status;
            static std::uint64_t reported_tune = 0;
            const auto* tune_result = auto_tune.last_result();
            std::wstring tune_status;
            const auto text = tycapture::localize_ui_text;
            if (auto_tune.busy()) {
                const auto& result = auto_tune.live_result();
                const bool generic = result.classification.mode == tycapture::TuneMode::Generic;
                tune_status = text(generic ? L"Generic mode" : L"Test card mode");
                tune_status += L"  ·  ";
                tune_status += auto_tune.stage() == tycapture::TuneStage::Manual && generic ? text(L"Testing manual exposure") :
                    tycapture::auto_tune_progress(auto_tune.stage());
                if (auto_tune.stage() != tycapture::TuneStage::Baseline) {
                    wchar_t value[24]{};
                    swprintf_s(value, L"  %.2f", result.after_score);
                    tune_status += value;
                }
            } else if (tune_result && tune_result->status != E_PENDING && reported_tune != tune_result->sequence) {
                reported_tune = tune_result->sequence;
                SetWindowTextW(status, auto_tune_status_summary(*tune_result).c_str());
                last_tune_status.clear();
            } else if (auto_tune.ambient_changed()) tune_status = text(L"Ambient light changed. Run auto tune again.");
            if (last_tune_status != tune_status) {
                if (!tune_status.empty()) SetWindowTextW(status, tune_status.c_str());
                else {
                    wchar_t current[256]{};
                    GetWindowTextW(status, current, static_cast<int>(std::size(current)));
                    if (last_tune_status == current) SetWindowTextW(status, current_capture_session() ? text(L"Preview running") : text(L"Preview stopped"));
                }
                last_tune_status = std::move(tune_status);
            }
            const bool was_running = preview.running();
            agent_pipe.tick(preview, display, split_preview_active ? &split_capture : nullptr, &focus_target, tracking_controller.get(),auto_tracking_controller.get(), &auto_tune);
            sync_focus_target(hwnd);
            if (timed_running && current_capture_session() != timed_session) {
                stop_timed_snapshots(hwnd);
                SetWindowTextW(status, L"定时截图已停止：采集会话已改变");
            }
            if (!was_running && preview.running()) {
                active_device = CB_ERR;
                try {
                    devices = tycapture::enumerate_video_devices();
                    SendMessageW(list, CB_RESETCONTENT, 0, 0);
                    for (size_t i = 0; i < devices.size(); ++i) {
                        SendMessageW(list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(devices[i].name.c_str()));
                        if (devices[i].id == preview.device_id()) active_device = static_cast<LRESULT>(i);
                    }
                    if (active_device != CB_ERR) SendMessageW(list, CB_SETCURSEL, active_device, 0);
                } catch (...) { active_device = CB_ERR; }
                SetWindowTextW(status, FAILED(preview.control_memory_status()) ? L"Preview running; camera control restore failed" :
                    active_device == CB_ERR ? L"Preview running; device list unavailable" : L"Preview running");
            } else if (was_running && !preview.running()) {
                active_device = CB_ERR;
                SetWindowTextW(status, FAILED(preview.control_memory_status()) ? L"Preview stopped; camera controls could not be saved" :
                    preview.control_memory_enabled() && preview.control_memory_status() == S_FALSE ? L"Preview stopped; some camera controls were not saved" : L"Preview stopped");
            }
        }
        return 0;
    case WM_DRAWITEM: {
        auto* item = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if (!item) break;
        if (item->CtlID == kRecordIndicator) {
            RECT rc = item->rcItem;
            FillRect(item->hDC, &rc, GetSysColorBrush(COLOR_WINDOW));
            if (record_indicator_on && record_red_brush) {
                HGDIOBJ old_brush = SelectObject(item->hDC, record_red_brush);
                HGDIOBJ old_pen = SelectObject(item->hDC, GetStockObject(NULL_PEN));
                Ellipse(item->hDC, rc.left + 1, rc.top + 1, rc.right - 1, rc.bottom - 1);
                SelectObject(item->hDC, old_pen);
                SelectObject(item->hDC, old_brush);
            }
            return TRUE;
        }
        if (item->CtlID != kVideoSurface) break;
        VideoPaintBuffer paint(item->hDC, item->rcItem);
        if (!paint.dc()) return TRUE;
        DRAWITEMSTRUCT buffered = *item;
        buffered.hDC = paint.dc();
        item = &buffered;
        const int width = item->rcItem.right - item->rcItem.left;
        const int height = item->rcItem.bottom - item->rcItem.top;
        if (candidate_selection.active()) {
            const RECT rect=focus_display_rect();
            const auto& frame=candidate_selection.input().frame;
            if (tycapture::draw_paused_frame(item->hDC,item->rcItem,rect,frame.get(),false)) paint.apply_tone(rect);
            draw_preview_grid(item->hDC, rect, frame.get());
            SetBkMode(item->hDC,TRANSPARENT); SetTextColor(item->hDC,RGB(60,220,190));
            const auto& candidates=candidate_selection.result().candidates;
            for (size_t i=0;i<candidates.size();++i) {
                const auto& roi=candidates[i].target.roi;
                tycapture::draw_focus_rect(item->hDC,rect,frame->width,frame->height,roi);
                const int x=rect.left+static_cast<int>(static_cast<std::int64_t>(roi.left)*(rect.right-rect.left)/frame->width);
                const int y=rect.top+static_cast<int>(static_cast<std::int64_t>(roi.top)*(rect.bottom-rect.top)/frame->height);
                wchar_t number[4]; swprintf_s(number,L"%u",static_cast<unsigned int>(i+1));
                TextOutW(item->hDC,x+4,y+4,number,1);
            }
            const wchar_t* hint=candidate_selection.pending() ? candidate_progress_text.c_str() : L"候选可能有误 / 点击或按 1/2/3 / Enter 首项 / Esc 取消";
            TextOutW(item->hDC,rect.left+8,rect.top+8,hint,lstrlenW(hint));
            return TRUE;
        }
        if (focus_selection.armed()) {
            const RECT rect=focus_display_rect();
            const auto* frame=focus_selection.frame();
            if (tycapture::draw_paused_frame(item->hDC,item->rcItem,rect,frame,false)) paint.apply_tone(rect);
            draw_preview_grid(item->hDC, rect, frame);
            RECT roi{};
            if (focus_selection.bounds(rect,roi)) tycapture::draw_focus_rect(item->hDC,rect,frame->width,frame->height,roi);
            SetBkMode(item->hDC,TRANSPARENT); SetTextColor(item->hDC,RGB(60,220,190));
            const wchar_t hint[]=L"拖动框选 / Esc 取消";
            TextOutW(item->hDC,rect.left+8,rect.top+8,hint,static_cast<int>(std::size(hint)-1));
            return TRUE;
        }
        focus_target.expire(GetTickCount64());
        const bool automatic = automatic_tracking_enabled();
        if (automatic) sync_focus_target(hwnd);
        // Frozen frames are uncropped. Use the regular paused draw path below.
        if (automatic && (split_preview_active || !preview.preview_paused())) {
            const auto now=GetTickCount64();
            const auto packet=auto_tracking_controller->presentation_frame(now);
            std::vector<tycapture::AutoTrackSnapshot> tracks;
            bool visible=false,waiting=false;
            if (packet) {
                try { tracks=packet->tracks; }
                catch(const std::bad_alloc&) {paint.discard();if(display)InvalidateRect(display,nullptr,FALSE);return TRUE;}
                for (auto& t:tracks) {
                    const auto tick=t.source.received_tick;
                    if(tick>now||now-tick>600)t.state=tycapture::AutoTrackState::Searching;
                    if(t.state==tycapture::AutoTrackState::Visible){visible=true;waiting=waiting||now-tick>300;}
                }
            }
            const RECT rect=split_preview_active ? item->rcItem : preview.display_rect(width,height);
            tycapture::VideoFrame raw;
            const auto* frame=visible && packet ? packet->frame.get() :
                SUCCEEDED(acquire_tracking_frame(raw)) ? &raw : nullptr;
            if(!draw_tracking_frame(item->hDC,item->rcItem,rect,frame,packet ? packet->work_generation : 0)) {
                // A failed base draw cannot publish its annotations independently.
                paint.discard();
                if(display)InvalidateRect(display,nullptr,FALSE);
                return TRUE;
            }
            paint.apply_tone(rect);
            if (visible && packet && frame) {
                SetBkMode(item->hDC,TRANSPARENT);SetTextColor(item->hDC,RGB(60,220,190));
                try {
                    for (const auto& t:tracks) if(t.state==tycapture::AutoTrackState::Visible) {
                        // Render every label only on its immutable analyzed canvas.
                        const auto found=std::find_if(packet->tracks.begin(),packet->tracks.end(),[&](const auto& p){return p.track_id==t.track_id && p.position_revision==t.position_revision && p.visibility_revision==t.visibility_revision;});
                        if(found==packet->tracks.end())continue;
                        tycapture::draw_focus_rect(item->hDC,rect,frame->width,frame->height,t.roi);
                        const auto label=std::wstring(tycapture::ObjectDetector::class_name_wide(t.class_id))+std::to_wstring(t.class_ordinal);
                        const int x=rect.left+static_cast<int>(static_cast<std::int64_t>(t.roi.left)*(rect.right-rect.left)/frame->width);
                        const int y=rect.top+static_cast<int>(static_cast<std::int64_t>(t.roi.top)*(rect.bottom-rect.top)/frame->height);
                        TextOutW(item->hDC,x+4,y+4,label.c_str(),static_cast<int>(label.size()));
                    }
                } catch (const std::bad_alloc&) {
                    // Label allocation failure aborts the entire buffered batch.
                    paint.discard();
                    if(display)InvalidateRect(display,nullptr,FALSE);
                    return TRUE;
                }
                // History is display-only and stays on its original analyzed canvas.
                if(waiting){const wchar_t hint[]=L"上一分析帧 / 等待新结果";TextOutW(item->hDC,rect.left+8,rect.top+8,hint,static_cast<int>(std::size(hint)-1));}
                const auto end=GetTickCount64();
                for(const auto& t:tracks) if(t.state==tycapture::AutoTrackState::Visible && (t.source.received_tick>end || end-t.source.received_tick>600)) {paint.discard();InvalidateRect(display,nullptr,FALSE);break;}
            } else {
                SetBkMode(item->hDC,TRANSPARENT);SetTextColor(item->hDC,RGB(60,220,190));
                const wchar_t hint[]=L"自动目标跟踪：正在搜索";
                TextOutW(item->hDC,rect.left+8,rect.top+8,hint,static_cast<int>(std::size(hint)-1));
            }
            const auto& fixed=focus_target.snapshot();
            if(frame && fixed.active && fixed.tracking_state==tycapture::TrackingState::FixedRoi && fixed.frame_width==frame->width && fixed.frame_height==frame->height)
                tycapture::draw_focus_rect(item->hDC,rect,frame->width,frame->height,fixed.roi);
            draw_preview_grid(item->hDC, rect, frame);
            return TRUE;
        }
        if (tracking_live()) {
            const auto* frame=tracking_render ? tracking_render->frame.get() :
                tracking_initial_frame.sequence ? &tracking_initial_frame : nullptr;
            const RECT rect=split_preview_active ? item->rcItem : preview.display_rect(width,height);
            if (draw_tracking_frame(item->hDC,item->rcItem,rect,frame)) paint.apply_tone(rect);
            const auto& target=focus_target.snapshot();
            if (tracking_render && target.active && target.tracking_state==tycapture::TrackingState::Tracking &&
                tracking_render->source.sequence==target.source_sequence)
                tycapture::draw_focus_rect(item->hDC,rect,frame->width,frame->height,tracking_render->observation.roi);
            draw_preview_grid(item->hDC, rect, frame);
            // Drawing itself can cross the hard source-age bound; never present it late.
            focus_target.expire(GetTickCount64());
            if (!tracking_live()) { paint.discard(); InvalidateRect(display,nullptr,FALSE); }
            return TRUE;
        }
        if (split_preview_active) {
            if (tycapture::draw_paused_frame(item->hDC, item->rcItem, item->rcItem, split_frame.sequence ? &split_frame : nullptr, false))
                paint.apply_tone(item->rcItem);
            const auto& target=focus_target.snapshot();
            draw_preview_grid(item->hDC, item->rcItem, split_frame.sequence ? &split_frame : nullptr);
            if (target.active) tycapture::draw_focus_rect(item->hDC,item->rcItem,target.frame_width,target.frame_height,target.roi);
            return TRUE;
        }
        const RECT rect = preview.display_rect(width, height);
        tycapture::VideoFrame live_frame{};
        const auto& target=focus_target.snapshot();
        if (target.active && !preview.preview_paused()) {
            if (SUCCEEDED(preview.get_frame(live_frame))) {
                if (live_frame.width!=target.frame_width || live_frame.height!=target.frame_height) focus_target.invalidate("frame_size_changed");
                if (tycapture::draw_paused_frame(item->hDC,item->rcItem,rect,&live_frame,false)) paint.apply_tone(rect);
                draw_preview_grid(item->hDC, rect, &live_frame);
                if (target.active) tycapture::draw_focus_rect(item->hDC,rect,target.frame_width,target.frame_height,target.roi);
            } else tycapture::draw_paused_frame(item->hDC,item->rcItem,rect,nullptr,false);
            return TRUE;
        }
        const tycapture::VideoFrame* frame = preview.paused_frame();
        if (!frame && (preview.software_mirror() || preview.software_presentation()) && SUCCEEDED(preview.get_frame(live_frame, 2000, 0, false))) frame = &live_frame;
        // Software and paused frames are already mirrored before this crop.
        const double focus_x = preview.software_mirror() ? 1.0 - preview.zoom_focus_x() : preview.zoom_focus_x();
        if (tycapture::draw_paused_frame(item->hDC, item->rcItem, rect, frame, preview.preview_zoom_percent(), focus_x, preview.zoom_focus_y()))
            paint.apply_tone(rect);
        if (frame && preview.windowless_preview_active() && preview.picture_overlay()) tycapture::draw_paused_picture(item->hDC, rect, frame->width, frame->height, *preview.picture_overlay(), preview.picture_opacity());
        draw_preview_grid(item->hDC, rect, frame);
        if (target.active) tycapture::draw_focus_rect(item->hDC,rect,target.frame_width,target.frame_height,target.roi);
        return TRUE;
    }
    case WM_CONTEXTMENU: {
        finish_preview_pan();
        cancel_focus_candidates(hwnd);
        cancel_focus_selection(hwnd);
        finish_minimal_pointer(hwnd);
        const POINT screen{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        HMENU popup = CreatePopupMenu();
        if (!popup) return 0;
        const auto tune_session = auto_tune.session_id();
        const bool tune_busy = auto_tune.busy();
        const bool tune_checked = tune_busy || auto_tune.applied();
        const HRESULT tune_ready = tune_checked ? S_OK : auto_tune.ready(tune_session);
        const UINT preview_state = tune_busy ? MF_GRAYED : MF_ENABLED;
        if (minimal_mode) {
            AppendMenuW(popup, MF_STRING | preview_state, kViewMinimal, L"Exit minimal mode\tEsc");
            AppendMenuW(popup, MF_STRING | preview_state | (preview.preserve_aspect() ? MF_CHECKED : MF_UNCHECKED), kViewAspect, L"保持比例");
        }
        AppendMenuW(popup, MF_STRING | (always_on_top ? MF_CHECKED : MF_UNCHECKED), kViewTopmost, L"Always on top");
        AppendMenuW(popup, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(popup, MF_STRING | preview_state, kViewPause, L"Pause preview\tSpace");
        AppendMenuW(popup, MF_STRING, preview.recording() || split_recording ? kEndRecord : kRecord,
                    preview.recording() || split_recording ? L"End recording" : L"Record...");
        AppendMenuW(popup, MF_STRING, kSnapshot, L"Snapshot");
        AppendMenuW(popup, MF_STRING | preview_state, kFocusCandidates, L"查找焦点候选\tCtrl+Shift+R");
        AppendMenuW(popup, MF_STRING | preview_state, kFocusSelect, L"框选焦点目标\tCtrl+R");
        const bool can_clear_focus = !tune_busy && (focus_target.snapshot().active || tracking_live() || tracking_requested);
        AppendMenuW(popup, MF_STRING | (can_clear_focus ? MF_ENABLED : MF_GRAYED), kFocusClear, L"清除焦点目标");
        AppendMenuW(popup, MF_STRING | (tune_checked ? MF_CHECKED : MF_UNCHECKED) |
            (SUCCEEDED(tune_ready) ? MF_ENABLED : MF_GRAYED), kToggleAutoTune, L"Auto tune");
        AppendMenuW(popup, MF_STRING | preview_state | (automatic_tracking_enabled() ? MF_CHECKED : MF_UNCHECKED), kFocusTrackStart, L"自动目标跟踪");
        if (!minimal_mode) AppendMenuW(popup, MF_STRING | preview_state, kViewMinimal, L"Minimal mode (video only)");
        if (FAILED(tune_ready)) show_auto_tune_error(tune_ready);
        const UINT command = TrackPopupMenu(popup, TPM_RIGHTBUTTON | TPM_RETURNCMD, screen.x, screen.y, 0, hwnd, nullptr);
        DestroyMenu(popup);
        // Preserve the displayed action if tuning settles while the popup is open.
        if (command == kToggleAutoTune && auto_tune.session_id() != tune_session) {
            show_auto_tune_error(VFW_E_NOT_CONNECTED);
            return 0;
        }
        if (command) SendMessageW(hwnd, WM_COMMAND, command, command == kToggleAutoTune && tune_checked);
        return 0;
    }
    case WM_SIZE: {
        finish_preview_pan();
        cancel_focus_candidates(hwnd);
        cancel_focus_selection(hwnd);
        const int width = LOWORD(lp), height = HIWORD(lp);
        const bool video_only = fullscreen || minimal_mode;
        const int display_height = video_only ? height : (height > 132 ? height - 132 : 0);
        MoveWindow(display, 0, video_only ? 0 : 104, width, display_height, TRUE);
        if (fullscreen) MoveWindow(exit_fullscreen, width > 138 ? width - 138 : 0, 8, 130, 25, TRUE);
        else if (!minimal_mode) {
            MoveWindow(status, 8, height > 24 ? height - 24 : 0, width > 250 ? width - 250 : 0, 20, TRUE);
            // Reserve a fixed slot for the REC dot while keeping recording_info right-aligned.
            MoveWindow(recording_info, width > 220 ? width - 220 : 0, height > 24 ? height - 24 : 0, width > 220 ? 212 : width, 20, TRUE);
            MoveWindow(record_indicator, width > 238 ? width - 238 : 0, height > 20 ? height - 20 : 0, 12, 12, TRUE);
        }
        preview.resize(width, display_height);
        return 0;
    }
    case WM_INITMENUPOPUP:
        if (reinterpret_cast<HMENU>(wp) == view_menu) {
            EnableMenuItem(view_menu,kFocusCandidates,MF_BYCOMMAND | ((split_preview_active || (preview.running() && !preview.preview_paused())) &&
                (!tracking_controller || !tracking_controller->blocks_candidate_analysis()) ? MF_ENABLED : MF_GRAYED));
            EnableMenuItem(view_menu,kFocusSelect,MF_BYCOMMAND | ((split_preview_active || (preview.running() && !preview.preview_paused())) ? MF_ENABLED : MF_GRAYED));
            EnableMenuItem(view_menu,kFocusClear,MF_BYCOMMAND | (focus_target.snapshot().active || tracking_live() || tracking_requested ? MF_ENABLED : MF_GRAYED));
            CheckMenuItem(view_menu,kFocusTrackStart,MF_BYCOMMAND | (automatic_tracking_enabled() ? MF_CHECKED : MF_UNCHECKED));
            const bool switch_allowed = !preview_reconfiguration_busy();
            EnableMenuItem(view_menu, kCancelAutoTune, MF_BYCOMMAND | (auto_tune.busy() ? MF_ENABLED : MF_GRAYED));
            EnableMenuItem(view_menu, kPreview, MF_BYCOMMAND | (switch_allowed && !devices.empty() ? MF_ENABLED : MF_GRAYED));
            EnableMenuItem(view_menu, kSplitPreview2, MF_BYCOMMAND | (switch_allowed && devices.size() >= 2 ? MF_ENABLED : MF_GRAYED));
            EnableMenuItem(view_menu, kSplitPreview4, MF_BYCOMMAND | (switch_allowed && devices.size() >= 4 ? MF_ENABLED : MF_GRAYED));
            EnableMenuItem(view_menu, kSplitSetup, MF_BYCOMMAND | (switch_allowed && devices.size() >= 2 ? MF_ENABLED : MF_GRAYED));
            CheckMenuItem(view_menu, kPreview, MF_BYCOMMAND | (preview.running() && !split_preview_active ? MF_CHECKED : MF_UNCHECKED));
            CheckMenuItem(view_menu, kSplitPreview2, MF_BYCOMMAND | (split_preview_active && split_capture.slots() == 2 ? MF_CHECKED : MF_UNCHECKED));
            CheckMenuItem(view_menu, kSplitPreview4, MF_BYCOMMAND | (split_preview_active && split_capture.slots() == 4 ? MF_CHECKED : MF_UNCHECKED));
            EnableMenuItem(view_menu, kCrosshair, MF_BYCOMMAND | MF_ENABLED);
            CheckMenuItem(view_menu, kCrosshair, MF_BYCOMMAND | (preview.crosshair_enabled() ? MF_CHECKED : MF_UNCHECKED));
            EnableMenuItem(renderer_menu, kWindowlessPreview, MF_BYCOMMAND | (switch_allowed && !split_preview_active ? MF_ENABLED : MF_GRAYED));
            CheckMenuItem(renderer_menu, kWindowlessPreview, MF_BYCOMMAND | (preview.windowless_preview_requested() ? MF_CHECKED : MF_UNCHECKED));
        } else if (reinterpret_cast<HMENU>(wp) == flip_menu) {
            EnableMenuItem(flip_menu, kSoftwareMirror, MF_BYCOMMAND | (preview.running() && !split_preview_active ? MF_ENABLED : MF_GRAYED));
            CheckMenuItem(flip_menu, kSoftwareMirror, MF_BYCOMMAND | (preview.software_mirror() ? MF_CHECKED : MF_UNCHECKED));
            for (unsigned int slot = 0; slot < 4; ++slot) {
                EnableMenuItem(flip_menu, kSplitMirrorBase + slot, MF_BYCOMMAND | (split_preview_active && split_capture.has_source(slot) ? MF_ENABLED : MF_GRAYED));
                CheckMenuItem(flip_menu, kSplitMirrorBase + slot, MF_BYCOMMAND | (split_capture.mirror(slot) ? MF_CHECKED : MF_UNCHECKED));
            }
            const auto session = preview.session_id();
            long caps = 0, mode = 0;
            const HRESULT hr = preview.get_device_flip(caps, mode);
            const bool available = SUCCEEDED(hr) && preview.running() && session == preview.session_id() && !preview.recording() &&
                !record_starting && !record_stopping && !monitor_transition && !(mode & (VideoControlFlag_ExternalTriggerEnable | VideoControlFlag_Trigger));
            flip_menu_session = available ? session : 0;
            flip_menu_mode = mode;
            for (const auto& item : {std::pair<UINT, long>{kDeviceMirror, VideoControlFlag_FlipHorizontal}, {kDeviceFlip, VideoControlFlag_FlipVertical}}) {
                EnableMenuItem(flip_menu, item.first, MF_BYCOMMAND | (available && (caps & item.second) ? MF_ENABLED : MF_GRAYED));
                CheckMenuItem(flip_menu, item.first, MF_BYCOMMAND | (SUCCEEDED(hr) && (mode & item.second) ? MF_CHECKED : MF_UNCHECKED));
            }
        } else if (reinterpret_cast<HMENU>(wp) == monitor_menu) {
            while (GetMenuItemCount(monitor_menu) > 0) DeleteMenu(monitor_menu, 0, MF_BYPOSITION);
            menu_displays.clear();
            AppendMenuW(monitor_menu, MF_STRING | (selected_display.empty() ? MF_CHECKED : 0), kMonitorDefault, L"Current display");
            if (FAILED(tycapture::enumerate_displays(menu_displays))) {
                AppendMenuW(monitor_menu, MF_STRING | MF_GRAYED, 0, L"Displays unavailable");
            } else {
                RECT unused{};
                if (!selected_display.empty() && !tycapture::find_display(menu_displays, selected_display, unused))
                    AppendMenuW(monitor_menu, MF_STRING | MF_GRAYED | MF_CHECKED, 0, L"Selected display unavailable");
                const size_t count = (std::min)(menu_displays.size(), kMonitorLimit);
                for (size_t i = 0; i < count; ++i) {
                    const auto& item = menu_displays[i];
                    const std::wstring label = item.name + (item.primary ? L" (Primary)" : L"");
                    AppendMenuW(monitor_menu, MF_STRING | (_wcsicmp(item.name.c_str(), selected_display.c_str()) == 0 ? MF_CHECKED : 0), kMonitorBase + i, label.c_str());
                }
            }
        } else if (reinterpret_cast<HMENU>(wp) == audio_mixer_menu) refresh_audio_mixer_menu();
        else if (reinterpret_cast<HMENU>(wp) == audio_codec_menu) {
            while (GetMenuItemCount(audio_codec_menu) > 0) DeleteMenu(audio_codec_menu, 0, MF_BYPOSITION);
            const UINT disabled = preview.recording() || record_starting || record_stopping ? MF_GRAYED : 0;
            AppendMenuW(audio_codec_menu, MF_STRING | disabled | (selected_audio_compressor.empty() ? MF_CHECKED : 0), kAudioCodecBase, L"Uncompressed");
            const size_t count = (std::min)(audio_compressors.size(), static_cast<size_t>(512));
            for (size_t i = 0; i < count; ++i)
                AppendMenuW(audio_codec_menu, MF_STRING | disabled | (audio_compressors[i].id == selected_audio_compressor ? MF_CHECKED : 0), kAudioCodecBase + 1 + i, audio_compressors[i].name.c_str());
            AppendMenuW(audio_codec_menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(audio_codec_menu, MF_STRING | (selected_audio_compressor.empty() ? MF_GRAYED : disabled), kAudioCodecProperties, L"Codec properties...");
        }
        else if (reinterpret_cast<HMENU>(wp) == video_codec_menu) {
            while (GetMenuItemCount(video_codec_menu) > 0) DeleteMenu(video_codec_menu, 0, MF_BYPOSITION);
            const UINT vdisabled = preview.recording() || record_starting || record_stopping ? MF_GRAYED : 0;
            AppendMenuW(video_codec_menu, MF_STRING | vdisabled | (active_compressor == 0 ? MF_CHECKED : 0), kVideoCodecBase, L"Source format (no compression)");
            const size_t vcount = (std::min)(compressors.size(), static_cast<size_t>(512));
            for (size_t i = 0; i < vcount; ++i)
                AppendMenuW(video_codec_menu, MF_STRING | vdisabled | (active_compressor == static_cast<LRESULT>(i + 1) ? MF_CHECKED : 0), kVideoCodecBase + 1 + i, compressors[i].name.c_str());
            AppendMenuW(video_codec_menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(video_codec_menu, MF_STRING | (active_compressor == 0 ? MF_GRAYED : vdisabled), kVideoCodecProperties, L"Codec properties...");
        }
        else if (reinterpret_cast<HMENU>(wp) == capture_menu) {
            CheckMenuItem(capture_menu, kAudioMonitor, MF_BYCOMMAND | (preview.audio_monitoring() ? MF_CHECKED : MF_UNCHECKED));
            CheckMenuItem(capture_menu, kMonitorMute, MF_BYCOMMAND | (preview.monitor_volume() == -10000 ? MF_CHECKED : MF_UNCHECKED));
            EnableMenuItem(capture_menu, kAudioMonitor, MF_BYCOMMAND | (preview.running() && !preview.recording() ? MF_ENABLED : MF_GRAYED));
            for (const UINT id : {kAudioProperties, kAudioFormat}) EnableMenuItem(capture_menu, id, MF_BYCOMMAND | (!preview.audio_monitoring() && !preview.recording() ? MF_ENABLED : MF_GRAYED));
            for (const UINT id : {kMonitorMute, kMonitorDown, kMonitorUp}) EnableMenuItem(capture_menu, id, MF_BYCOMMAND | (preview.audio_monitoring() ? MF_ENABLED : MF_GRAYED));
        }
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == kCancelAutoTune) { auto_tune.cancel(); return 0; }
        if (auto_tune.busy()) {
            switch (LOWORD(wp)) {
            case kPreview: case kRefresh: case kDeviceList: case kViewPause: case kSplitPreview2: case kSplitPreview4:
            case kSplitSetup: case kWindowlessPreview: case kDeviceMirror: case kDeviceFlip: case kAudioMonitor:
            case kViewAspect: case kFocusCandidates: case kFocusSelect: case kFocusClear: case kFocusTrackStart: case kViewMinimal:
                if (LOWORD(wp) == kDeviceList) SendMessageW(list, CB_SETCURSEL, active_device, 0);
                SetWindowTextW(status, L"Auto tune is running. Cancel it before changing the camera.");
                return 0;
            case kStop: auto_tune.cancel(); break;
            }
        }
        finish_preview_pan();
        switch (LOWORD(wp)) {
        case kPreview: case kStop: case kRefresh: case kProperties: case kDeviceList:
        case kViewPause: case kSoftwareMirror: case kDeviceMirror: case kDeviceFlip:
        case kSplitPreview2: case kSplitPreview4: case kSplitSetup: case kWindowlessPreview: case kImageControls:
        case kSplitMirrorBase: case kSplitMirrorBase+1: case kSplitMirrorBase+2: case kSplitMirrorBase+3:
            cancel_focus_tracking("view_changed"); break;
        }
        // Geometry/view commands cancel proposals; ordinary capture keeps running.
        if (candidate_selection.active() && LOWORD(wp)!=kFocusCandidates && LOWORD(wp)!=kSnapshot &&
            LOWORD(wp)!=kRecord && LOWORD(wp)!=kEndRecord && LOWORD(wp)!=kTimedStart && LOWORD(wp)!=kTimedStop &&
            LOWORD(wp)!=kStillSnapshot && LOWORD(wp)!=kTimedStill) cancel_focus_candidates(hwnd);
        if (focus_selection.armed() && LOWORD(wp)!=kFocusSelect) cancel_focus_selection(hwnd);
        if (LOWORD(wp) == kExternalDuringRecord) {
            if (preview.recording() || record_starting || record_stopping || monitor_transition || external_listening) { SetWindowTextW(status, L"Stop recording or listener before changing camera button mode"); return 0; }
            external_during_recording = !external_during_recording;
            CheckMenuItem(capture_menu, kExternalDuringRecord, MF_BYCOMMAND | (external_during_recording ? MF_CHECKED : MF_UNCHECKED));
            SetWindowTextW(status, FAILED(save_user_external_still_setting()) ? L"Camera button setting could not be saved" : external_during_recording ? L"Camera button enabled for recording" : L"Camera button disabled for recording");
            return 0;
        }
        if (LOWORD(wp) == kExternalStill) {
            if (external_listening) {
                const HRESULT hr = stop_external_still(hwnd);
                if (FAILED(hr)) { wchar_t error[96]; swprintf_s(error, L"停止相机按钮监听失败（0x%08lX）", static_cast<unsigned long>(hr)); SetWindowTextW(status, error); }
                else SetWindowTextW(status, L"Camera button listener stopped");
                return 0;
            }
            if (!preview.running() || (preview.recording() && !external_drain) || record_starting || record_stopping || monitor_transition || timed_running || still_pending || still_encoding || external_encoding || snapshot_worker.busy() || !event_monitor_ready) {
                SetWindowTextW(status, L"Camera button listener unavailable in current state"); return 0;
            }
            const auto session = preview.session_id();
            HRESULT hr = S_OK;
            if (!clipboard_mode && snapshot_path.empty()) {
                hr = choose_snapshot_path(hwnd, snapshot_path, snapshot_format);
                if (SUCCEEDED(hr)) snapshot_settings_saved = SUCCEEDED(save_user_snapshot_settings());
            }
            if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return 0;
            if (SUCCEEDED(hr) && (!preview.running() || preview.session_id() != session)) hr = HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
            if (SUCCEEDED(hr)) {
                monitor_transition = true;
                hr = preview.prepare_still(session, true);
                monitor_transition = false;
            }
            if (SUCCEEDED(hr)) {
                external_session = preview.session_id(); if (!external_drain) external_sequence = 0;
                external_clipboard = clipboard_mode; external_path = snapshot_path; external_format = snapshot_format;
                if (!SetTimer(hwnd, kExternalTimer, 50, nullptr)) hr = E_FAIL;
                else { external_listening = true; CheckMenuItem(capture_menu, kExternalStill, MF_BYCOMMAND | MF_CHECKED); }
                if (FAILED(hr)) stop_external_still(hwnd);
            }
            if (FAILED(hr)) { wchar_t error[112]; swprintf_s(error, L"相机按钮监听不可用（0x%08lX）", static_cast<unsigned long>(hr)); SetWindowTextW(status, error); }
            else SetWindowTextW(status, L"Camera button listener active");
            return 0;
        }
        if (LOWORD(wp) == kTimedStill) {
            if (timed_running || still_pending || monitor_transition) { SetWindowTextW(status, L"Stop snapshots before changing source"); return 0; }
            timed_still = !timed_still;
            CheckMenuItem(capture_menu, kTimedStill, MF_BYCOMMAND | (timed_still ? MF_CHECKED : MF_UNCHECKED));
            SetWindowTextW(status, FAILED(save_user_still_settings()) ? L"Still settings could not be saved" : timed_still ? L"Timed snapshots use still pin" : L"Timed snapshots use video frames");
            return 0;
        }
        if (LOWORD(wp) == kStillDuringRecord) {
            if (preview.recording() || record_starting || record_stopping || monitor_transition || still_pending) { SetWindowTextW(status, L"End recording before changing still capture"); return 0; }
            still_during_recording = !still_during_recording;
            CheckMenuItem(capture_menu, kStillDuringRecord, MF_BYCOMMAND | (still_during_recording ? MF_CHECKED : MF_UNCHECKED));
            SetWindowTextW(status, FAILED(save_user_still_settings()) ? L"Still settings could not be saved" : still_during_recording ? L"Still capture enabled for recording" : L"Still capture disabled for recording");
            return 0;
        }
        if (LOWORD(wp) >= kAviMasterNone && LOWORD(wp) <= kAviMasterAudio) {
            if (preview.recording() || record_starting || record_stopping || monitor_transition) { SetWindowTextW(status, L"End recording before changing AVI master stream"); return 0; }
            avi_master = LOWORD(wp) == kAviMasterAudio ? tycapture::AviMaster::Audio : LOWORD(wp) == kAviMasterVideo ? tycapture::AviMaster::Video : tycapture::AviMaster::None;
            CheckMenuRadioItem(avi_master_menu, kAviMasterNone, kAviMasterAudio, LOWORD(wp), MF_BYCOMMAND);
            SetWindowTextW(status, FAILED(save_user_recording_settings()) ? L"AVI master selected; settings could not be saved" : L"AVI master stream selected");
            return 0;
        }
        if (LOWORD(wp) == kMonitorDefault) {
            selected_display.clear();
            SetWindowTextW(status, FAILED(save_user_view_settings()) ? L"Display selected; view settings could not be saved" : L"Full screen uses current display");
            return 0;
        }
        if (LOWORD(wp) >= kMonitorBase && LOWORD(wp) < kMonitorBase + kMonitorLimit) {
            const size_t index = LOWORD(wp) - kMonitorBase;
            if (index >= menu_displays.size()) return 0;
            std::vector<tycapture::Display> displays;
            RECT bounds{};
            if (FAILED(tycapture::enumerate_displays(displays)) || !tycapture::find_display(displays, menu_displays[index].name, bounds))
                SetWindowTextW(status, L"Selected display is no longer available");
            else {
                selected_display = menu_displays[index].name;
                SetWindowTextW(status, FAILED(save_user_view_settings()) ? L"Display selected; view settings could not be saved" : L"Full screen display selected");
            }
            return 0;
        }
        if (LOWORD(wp) >= kVideoCodecBase && LOWORD(wp) <= kVideoCodecBase + 512) {
            if (preview.recording() || record_starting || record_stopping || monitor_transition) { SetWindowTextW(status, L"End recording before changing codec"); return 0; }
            const size_t vindex = LOWORD(wp) - kVideoCodecBase;
            if (vindex > compressors.size()) return 0;
            active_compressor = static_cast<LRESULT>(vindex);
            preview.clear_compressor();
            SetWindowTextW(status, vindex == 0 ? L"Source format" : L"Video compressor selected");
            return 0;
        }
        if (LOWORD(wp) >= kAudioCodecBase && LOWORD(wp) <= kAudioCodecBase + 512) {
            if (preview.recording() || record_starting || record_stopping || monitor_transition) { SetWindowTextW(status, L"End recording before changing audio codec"); return 0; }
            const size_t index = LOWORD(wp) - kAudioCodecBase;
            if (index == 0) selected_audio_compressor.clear();
            else if (index <= audio_compressors.size()) selected_audio_compressor = audio_compressors[index - 1].id;
            else return 0;
            preview.clear_audio_compressor();
            SetWindowTextW(status, index == 0 ? L"Audio compression off" : L"Audio compressor selected");
            return 0;
        }
        if (LOWORD(wp) >= kAudioMixerBase && static_cast<size_t>(LOWORD(wp) - kAudioMixerBase) < audio_mixer_inputs.size()) {
            const auto input = audio_mixer_inputs[LOWORD(wp) - kAudioMixerBase];
            std::wstring id;
            const bool valid = selected_audio_id(SendMessageW(audio_list, CB_GETCURSEL, 0, 0), id) && id == audio_mixer_device &&
                SUCCEEDED(input.status) && !record_starting && !record_stopping && !monitor_transition;
            HRESULT hr = HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
            if (valid) {
                monitor_transition = true;
                hr = preview.set_audio_input_enabled(id, input.id, input.enabled, !input.enabled, audio_mixer_session);
                monitor_transition = false;
            }
            audio_mixer_inputs.clear();
            if (FAILED(hr)) {
                wchar_t error[96];
                swprintf_s(error, L"切换音频输入失败（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            } else SetWindowTextW(status, L"Audio input updated");
            return 0;
        }
        if (LOWORD(wp) == kFormatList && HIWORD(wp) == CBN_SELCHANGE) {
            if (preview.recording() || split_recording || record_starting || record_stopping) {
                const LRESULT restore = selected_format == tycapture::RecordingFormat::Wmv9 ? 1 : selected_format == tycapture::RecordingFormat::Avi ? 2 : 0;
                SendMessageW(format_list, CB_SETCURSEL, restore, 0);
                SetWindowTextW(status, L"End recording before changing codec");
                return 0;
            }
            const LRESULT format_sel = SendMessageW(format_list, CB_GETCURSEL, 0, 0);
            selected_format = format_sel == 1 ? tycapture::RecordingFormat::Wmv9 : format_sel == 2 ? tycapture::RecordingFormat::Avi : tycapture::RecordingFormat::HevcMp4;
            if (selected_format != tycapture::RecordingFormat::Avi) active_compressor = 0;
            return 0;
        }
        if (LOWORD(wp) == kAudioList && HIWORD(wp) == CBN_SELCHANGE) {
            if (preview.recording() || record_starting || record_stopping || monitor_transition || preview.audio_monitoring()) {
                SendMessageW(audio_list, CB_SETCURSEL, active_audio, 0);
                SetWindowTextW(status, preview.audio_monitoring() ? L"Turn off audio monitoring before changing audio" : L"End recording before changing audio");
            } else {
                preview.clear_audio();
                active_audio = SendMessageW(audio_list, CB_GETCURSEL, 0, 0);
                if (selected_audio_id(active_audio, preferred_devices.audio_id)) {
                    if (FAILED(save_user_device_settings())) SetWindowTextW(status, L"Device settings could not be saved");
                }
            }
            return 0;
        }
        if (LOWORD(wp) == kDeviceList && HIWORD(wp) == CBN_SELCHANGE) {
            if (preview.recording() || record_starting || record_stopping || monitor_transition) {
                SendMessageW(list, CB_SETCURSEL, active_device, 0);
                SetWindowTextW(status, L"End recording before changing devices");
                return 0;
            }
            preview.stop();
            active_device = CB_ERR;
            {
                const LRESULT selected = SendMessageW(list, CB_GETCURSEL, 0, 0);
                if (selected >= 0 && static_cast<size_t>(selected) < devices.size()) {
                    preferred_devices.video_id = devices[static_cast<size_t>(selected)].id;
                    if (FAILED(save_user_device_settings())) SetWindowTextW(status, L"Device settings could not be saved");
                }
            }
            // Restart preview automatically for the new device unless split mode owns the graph.
            if (!split_preview_active) {
                SetWindowTextW(status, L"正在切换摄像头…");
                PostMessageW(hwnd, WM_COMMAND, kPreview, 0);
            }
            return 0;
        }
        switch (LOWORD(wp)) {
        case kSplitMirrorBase: case kSplitMirrorBase + 1: case kSplitMirrorBase + 2: case kSplitMirrorBase + 3: {
            const unsigned int slot = LOWORD(wp) - kSplitMirrorBase;
            const bool enabled = !split_capture.mirror(slot);
            const HRESULT hr = split_capture.set_mirror(slot, enabled);
            wchar_t text[96];
            if (FAILED(hr)) swprintf_s(text, L"摄像头 %u 镜像不可用（0x%08lX）", slot + 1, static_cast<unsigned long>(hr));
            else swprintf_s(text, enabled ? L"摄像头 %u 水平镜像已开启" : L"摄像头 %u 水平镜像已关闭", slot + 1);
            SetWindowTextW(status, text);
            break;
        }
        case kSoftwareMirror: {
            const HRESULT hr = preview.set_software_mirror(!preview.software_mirror());
            if (FAILED(hr)) SetWindowTextW(status, L"软件镜像不可用");
            else SetWindowTextW(status, preview.software_mirror() ? L"软件水平镜像已开启" : L"软件水平镜像已关闭");
            break;
        }
        case kDeviceMirror: case kDeviceFlip: {
            const long flag = LOWORD(wp) == kDeviceMirror ? VideoControlFlag_FlipHorizontal : VideoControlFlag_FlipVertical;
            const HRESULT hr = flip_menu_session ? preview.set_device_flip(flag, !(flip_menu_mode & flag), flip_menu_session) : VFW_E_WRONG_STATE;
            flip_menu_session = 0;
            if (FAILED(hr)) {
                wchar_t error[96];
                swprintf_s(error, L"设备方向设置不可用（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            } else SetWindowTextW(status, L"Device orientation changed");
            break;
        }
        case kOpenVideoFolder:
        case kOpenSnapshotFolder: {
            const bool video = LOWORD(wp) == kOpenVideoFolder;
            const std::wstring& path = video ? recording_target.path : snapshot_path;
            if (path.empty()) { SetWindowTextW(status, video ? L"Video folder not configured" : L"Snapshot folder not configured"); break; }
            const HRESULT hr = open_capture_folder(hwnd, path);
            if (FAILED(hr)) {
                wchar_t error[96];
                swprintf_s(error, L"无法打开文件夹（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            }
            break;
        }
        case kToggleAutoTune: {
            const auto session = auto_tune.session_id();
            if (!lp) {
                const HRESULT hr = auto_tune.start(session);
                if (FAILED(hr)) show_auto_tune_error(hr);
                break;
            }
            tycapture::AutoTuneUndoSummary summary;
            const HRESULT hr = auto_tune.undo(session, &summary);
            const auto text = tycapture::localize_ui_text;
            if (SUCCEEDED(hr)) {
                SetWindowTextW(status, L"Original settings restored.");
            } else if (summary.failed) {
                wchar_t restore_status[128]{};
                swprintf_s(restore_status, text(L"Original settings: %u restored, %u failed"), summary.restored, summary.failed);
                std::wstring feedback(restore_status);
                if (FAILED(summary.save_status)) feedback += std::wstring(L" ") + text(L"Camera settings could not be saved.");
                SetWindowTextW(status, feedback.c_str());
            } else if (FAILED(summary.save_status)) {
                SetWindowTextW(status, L"Original settings restored but could not be saved.");
            } else {
                wchar_t restore_status[128]{};
                swprintf_s(restore_status, text(L"Could not restore original settings (0x%08lX)"), static_cast<unsigned long>(hr));
                SetWindowTextW(status, restore_status);
            }
            break;
        }
        case kFocusCandidates: {
            const HRESULT hr=begin_focus_candidates(hwnd);
            if (FAILED(hr)) {
                wchar_t error[128]; swprintf_s(error,L"无法查找候选区域（0x%08lX），请先停止跟踪并恢复实时预览后重试",static_cast<unsigned long>(hr));
                SetWindowTextW(status,error);
            }
            break;
        }
        case kFocusSelect: {
            const HRESULT hr=begin_focus_selection(hwnd);
            if (FAILED(hr)) {
                wchar_t error[128];
                swprintf_s(error,L"无法框选（0x%08lX），请恢复实时预览后重试",static_cast<unsigned long>(hr));
                SetWindowTextW(status,error);
            }
            break;
        }
        case kFocusClear:
            cancel_focus_tracking("cleared"); cancel_focus_selection(hwnd); focus_target.clear(); sync_focus_target(hwnd);
            SetWindowTextW(status,L"已清除焦点目标"); InvalidateRect(display,nullptr,FALSE); break;
        case kFocusTrackStart: {
            const HRESULT hr=toggle_automatic_tracking(hwnd);
            if (FAILED(hr)) {
                wchar_t text[128]; swprintf_s(text,L"无法开启自动目标跟踪（0x%08lX）",static_cast<unsigned long>(hr));
                SetWindowTextW(status,text);
            }
            break;
        }
        case kFocusTrackStop: {
            const HRESULT hr=tracking_controller ? tracking_controller->stop_and_fix(GetTickCount64()) : VFW_E_WRONG_STATE;
            if (SUCCEEDED(hr)) { tracking_requested=false; tracking_render.reset(); tracking_initial_frame={}; }
            SetWindowTextW(status,SUCCEEDED(hr) ? L"已停止跟踪并固定当前框" : L"当前没有新鲜有效跟踪框，请重新框选");
            sync_focus_target(hwnd); InvalidateRect(display,nullptr,FALSE); break;
        }
        case kViewFullscreen: case kExitFullscreen: cancel_focus_selection(hwnd); toggle_fullscreen(hwnd); break;
        case kHelpContents: {
            const HRESULT hr = open_help(hwnd);
            if (FAILED(hr)) {
                wchar_t error[96]; swprintf_s(error, L"无法打开用户指南（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            }
            break;
        }
        case kHelpAbout:
            DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_ABOUT), hwnd, about_dialog, 0);
            break;
        case kCheckForUpdate:
            start_update_check(hwnd);
            break;
        case kWindowlessPreview: {
            const bool enabled = !preview.windowless_preview_requested();
            const HRESULT hr = switch_renderer(enabled, enabled && preview.crosshair_enabled());
            if (FAILED(hr)) {
                wchar_t error[96]; swprintf_s(error, L"渲染器切换失败（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            }
            else {
                sync_focus_target(hwnd);
                CheckMenuItem(renderer_menu, kWindowlessPreview, MF_BYCOMMAND | (enabled ? MF_CHECKED : MF_UNCHECKED));
                CheckMenuItem(view_menu, kCrosshair, MF_BYCOMMAND | (preview.crosshair_enabled() ? MF_CHECKED : MF_UNCHECKED));
                const HRESULT saved = save_user_renderer_settings();
                SetWindowTextW(status, FAILED(saved) ? L"Renderer setting could not be saved" : enabled ? L"VMR9 windowless selected" : L"Default renderer selected");
            }
            break;
        }
        case kSplitPreview2:
        case kSplitPreview4: {
            const HRESULT hr = start_split_preview(hwnd, LOWORD(wp) == kSplitPreview4 ? 4u : 2u);
            if (FAILED(hr)) {
                wchar_t error[96];
                swprintf_s(error, L"分屏预览不可用（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            }
            break;
        }
        case kSplitSetup: {
            const HRESULT hr = configure_split_preview(hwnd);
            if (FAILED(hr) && hr != HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
                wchar_t error[96]; swprintf_s(error, L"分屏配置不可用（0x%08lX）", static_cast<unsigned long>(hr)); SetWindowTextW(status, error);
            }
            break;
        }
        case kCrosshair: {
            const bool enabled = !preview.crosshair_enabled();
            const HRESULT hr = preview.set_crosshair(enabled);
            if (FAILED(hr)) {
                wchar_t error[96]; swprintf_s(error, L"构图网格不可用（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            } else {
                sync_focus_target(hwnd);
                CheckMenuItem(view_menu, kCrosshair, MF_BYCOMMAND | (preview.crosshair_enabled() ? MF_CHECKED : MF_UNCHECKED));
                CheckMenuItem(renderer_menu, kWindowlessPreview, MF_BYCOMMAND | (preview.windowless_preview_requested() ? MF_CHECKED : MF_UNCHECKED));
                SetWindowTextW(status, FAILED(save_user_renderer_settings()) ? L"Grid setting could not be saved" : preview.crosshair_enabled() ? L"Grid on" : L"Grid off");
            }
            break;
        }
        case kRestorePreviewSize: {
            const HRESULT hr = restore_preview_size(hwnd);
            if (FAILED(hr)) {
                wchar_t error[96];
                swprintf_s(error, L"预览尺寸不可用（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            } else SetWindowTextW(status, L"Preview window sized to video");
            break;
        }
        case kViewZoom: {
            const auto previous = zoom_revision();
            const HRESULT hr = preview.set_preview_zoomed(!preview.preview_zoomed());
            sync_zoom_change(previous);
            sync_pause_display();
            if (FAILED(hr)) {
                wchar_t error[96];
                swprintf_s(error, L"预览缩放不可用（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            } else show_zoom_status(false, preview.preview_zoom_percent());
            break;
        }
        case kTestCard:
            if (FAILED(tycapture::show_test_card_settings(hwnd))) SetWindowTextW(status, L"The test card settings could not be opened.");
            break;
        case kPreviewTone:
        case kProperties:
        case kImageControls: {
            const auto previous = preview_tone;
            const HRESULT hr = LOWORD(wp) == kPreviewTone ? tycapture::show_preview_tone(hwnd, preview_tone, change_preview_tone) :
                tycapture::show_image_controls(hwnd, preview.running() ? &preview : nullptr, preview_tone, change_preview_tone, auto_tune);
            if (FAILED(hr)) SetWindowTextW(status, L"无法打开设备属性或预览明暗设置");
            else if ((previous.gamma != preview_tone.gamma || previous.white != preview_tone.white) && save_preview_tone() != ERROR_SUCCESS)
                SetWindowTextW(status, L"无法保存预览明暗设置");
            else if (preview.running() && !split_preview_active && preview_tone.active() && !preview.software_presentation())
                SetWindowTextW(status, L"当前预览渲染器不支持软件明暗调整");
            break;
        }
        case kRememberControls: {
            const bool enabled = !preview.control_memory_enabled();
            const HRESULT hr = set_user_control_memory(enabled);
            if (FAILED(hr)) SetWindowTextW(status, L"Camera control memory could not be saved");
            else {
                CheckMenuItem(view_menu, kRememberControls, MF_BYCOMMAND | (enabled ? MF_CHECKED : MF_UNCHECKED));
                SetWindowTextW(status, enabled ? L"Camera control memory on" : L"Camera control memory off");
            }
            break;
        }
        case kViewPause: {
            const HRESULT hr = preview.set_preview_paused(!preview.preview_paused());
            sync_pause_display();
            if (FAILED(hr)) {
                wchar_t error[96];
                swprintf_s(error, L"预览暂停不可用（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            } else SetWindowTextW(status, preview.preview_paused() ? L"Preview paused" : L"Preview running");
            break;
        }
        case kViewChrome: case kShowTitle: toggle_chrome(hwnd); break;
        case kViewMinimal: cancel_focus_selection(hwnd); toggle_minimal(hwnd); break;
        case kClipboardMode:
            clipboard_mode = !clipboard_mode;
            CheckMenuItem(capture_menu, kClipboardMode, MF_BYCOMMAND | (clipboard_mode ? MF_CHECKED : MF_UNCHECKED));
            break;
        case kSnapshotTimestamp: {
            const bool enabled = !snapshot_timestamp;
            const HRESULT hr = set_user_snapshot_timestamp(enabled);
            if (FAILED(hr)) SetWindowTextW(status, L"Snapshot timestamp setting could not be saved");
            else {
                CheckMenuItem(capture_menu, kSnapshotTimestamp, MF_BYCOMMAND | (enabled ? MF_CHECKED : MF_UNCHECKED));
                SetWindowTextW(status, enabled ? L"Snapshot timestamp on" : L"Snapshot timestamp off");
            }
            break;
        }
        case kRecordLimit: {
            if (preview.recording() || record_starting || record_stopping || monitor_transition) { SetWindowTextW(status, L"End recording before changing the time limit"); break; }
            UINT seconds = record_limit_seconds;
            const INT_PTR result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_RECORD_LIMIT), hwnd, record_limit_dialog, reinterpret_cast<LPARAM>(&seconds));
            if (result == IDOK) {
                record_limit_seconds = seconds;
                if (FAILED(save_user_recording_settings())) SetWindowTextW(status, L"Recording settings could not be saved");
            }
            else if (result == -1) SetWindowTextW(status, L"Recording time limit unavailable");
            break;
        }
        case kHevcBitrate: {
            if (preview.recording() || record_starting || record_stopping || monitor_transition) { SetWindowTextW(status, L"End recording before changing the bitrate"); break; }
            UINT mbps = hevc_bitrate_mbps;
            const INT_PTR result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_HEVC_BITRATE), hwnd, hevc_bitrate_dialog, reinterpret_cast<LPARAM>(&mbps));
            if (result == IDOK) {
                hevc_bitrate_mbps = mbps;
                if (FAILED(save_user_recording_settings())) SetWindowTextW(status, L"Recording settings could not be saved");
            }
            else if (result == -1) SetWindowTextW(status, L"H.265 bitrate unavailable");
            break;
        }
        case kAudioProperties:
        case kAudioFormat: {
            if (record_starting || record_stopping || monitor_transition) { SetWindowTextW(status, L"Capture state change in progress"); break; }
            const LRESULT selected = SendMessageW(audio_list, CB_GETCURSEL, 0, 0);
            HRESULT hr = E_INVALIDARG;
            std::wstring id;
            if (selected_audio_id(selected, id) && !id.empty())
                hr = preview.show_audio_properties(id, LOWORD(wp) == kAudioFormat, hwnd);
            if (FAILED(hr)) {
                wchar_t error[96];
                swprintf_s(error, L"音频属性不可用（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            }
            break;
        }
        case kAudioCodecProperties: {
            if (record_starting || record_stopping || monitor_transition) { SetWindowTextW(status, L"Capture state change in progress"); break; }
            const HRESULT hr = selected_audio_compressor.empty() ? E_INVALIDARG : preview.show_audio_compressor_properties(selected_audio_compressor, hwnd);
            if (FAILED(hr)) {
                wchar_t error[96];
                swprintf_s(error, L"音频编码器属性不可用（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            }
            break;
        }
        case kAudioMonitor: {
            if (record_starting || record_stopping || monitor_transition) { SetWindowTextW(status, L"Recording state change in progress"); break; }
            std::wstring id;
            const LRESULT selected = SendMessageW(audio_list, CB_GETCURSEL, 0, 0);
            if (!preview.audio_monitoring()) {
                if (!selected_audio_id(selected, id) || id.empty()) { SetWindowTextW(status, L"Select an audio device first"); break; }
            }
            monitor_transition = true;
            const HRESULT hr = preview.set_audio_monitor(id, preview.session_id());
            monitor_transition = false;
            if (SUCCEEDED(hr) && preview.audio_monitoring()) active_audio = selected;
            CheckMenuItem(capture_menu, kAudioMonitor, MF_BYCOMMAND | (preview.audio_monitoring() ? MF_CHECKED : MF_UNCHECKED));
            if (FAILED(hr)) {
                wchar_t error[96];
                if (id == tycapture::kVideoSourceAudioId && hr == VFW_E_NOT_FOUND) swprintf_s(error, L"视频设备音频流不可用");
                else swprintf_s(error, L"音频监听不可用（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            } else SetWindowTextW(status, preview.audio_monitoring() ? L"Audio monitoring on" : L"Audio monitoring off");
            break;
        }
        case kMonitorMute:
        case kMonitorDown:
        case kMonitorUp: {
            if (!preview.audio_monitoring()) { SetWindowTextW(status, L"Audio monitoring is off"); break; }
            const long current = preview.monitor_volume();
            long volume = current;
            if (LOWORD(wp) == kMonitorMute) {
                if (current == -10000) volume = last_monitor_volume;
                else { last_monitor_volume = current; volume = -10000; }
            } else if (LOWORD(wp) == kMonitorDown) volume = current <= -9500 ? -10000 : current - 500;
            else volume = current >= -500 ? 0 : current + 500;
            const HRESULT hr = preview.set_monitor_volume(volume);
            if (FAILED(hr)) SetWindowTextW(status, L"Monitor volume unavailable");
            else {
                if (volume > -10000) last_monitor_volume = volume;
                wchar_t text[64]{};
                if (volume == -10000) swprintf_s(text, L"音频监听已静音");
                else swprintf_s(text, L"音频监听：%ld.%02ld dB", volume / 100, -(volume % 100));
                SetWindowTextW(status, text);
            }
            break;
        }
        case kSnapshotSetup: {
            std::wstring path;
            tycapture::ImageFormat format = tycapture::ImageFormat::Png;
            const HRESULT hr = choose_snapshot_path(hwnd, path, format);
            if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) break;
            if (FAILED(hr)) {
                wchar_t error[96];
                swprintf_s(error, L"截图设置失败（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            } else {
                snapshot_path = std::move(path);
                snapshot_format = format;
                snapshot_settings_saved = SUCCEEDED(save_user_snapshot_settings());
                SetWindowTextW(status, snapshot_settings_saved ? L"Snapshot file configured" : L"Snapshot configured; settings could not be saved");
            }
            break;
        }
        case kTimedStart: {
            const bool shared_external = external_listening && timed_still;
            if (preview.recording() && external_drain && timed_still && !shared_external) { SetWindowTextW(status, L"Start camera button listener before timed still snapshots"); break; }
            if (still_pending || still_encoding || (external_listening && !shared_external) || (external_encoding && !shared_external)) { SetWindowTextW(status, L"Still snapshot in progress"); break; }
            if (timed_running || !preview.running()) {
                SetWindowTextW(status, timed_running ? L"Timed snapshots already running" : L"Start preview before timed snapshots");
                break;
            }
            const std::uint64_t session = current_capture_session();
            UINT seconds = 0;
            if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_TIMED_SNAPSHOT), hwnd, interval_dialog, reinterpret_cast<LPARAM>(&seconds)) != IDOK) break;
            const bool use_clipboard = shared_external ? external_clipboard : clipboard_mode;
            std::wstring path = shared_external ? external_path : L"";
            tycapture::ImageFormat format = shared_external ? external_format : tycapture::ImageFormat::Png;
            HRESULT hr = (shared_external || use_clipboard) ? S_OK : choose_snapshot_path(hwnd, path, format);
            if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) break;
            if (SUCCEEDED(hr) && !session) hr = VFW_E_NOT_CONNECTED;
            if (SUCCEEDED(hr) && shared_external && (!external_listening || external_session != session)) hr = VFW_E_WRONG_STATE;
            if (SUCCEEDED(hr) && !SetTimer(hwnd, kSnapshotTimer, seconds * 1000, nullptr)) hr = E_FAIL;
            if (FAILED(hr)) {
                wchar_t error[96];
                swprintf_s(error, L"定时截图不可用（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
                break;
            }
            timed_running = true;
            timed_shared_external = shared_external;
            ++timed_generation;
            timed_clipboard = use_clipboard;
            timed_session = session;
            timed_path = path;
            timed_format = format;
            EnableMenuItem(capture_menu, kTimedStart, MF_BYCOMMAND | MF_GRAYED);
            EnableMenuItem(capture_menu, kTimedStop, MF_BYCOMMAND | MF_ENABLED);
            SetWindowTextW(status, L"定时截图已启动");
            break;
        }
        case kTimedStop:
            if (timed_running) { stop_timed_snapshots(hwnd); SetWindowTextW(status, snapshot_worker.busy() ? L"Timed snapshots stopped; finishing current file" : L"Timed snapshots stopped"); }
            break;
        case kExitFullscreenKey:
            if (preview.recording()) SendMessageW(hwnd, WM_COMMAND, kEndRecord, 0);
            else if (fullscreen) toggle_fullscreen(hwnd);
            else if (minimal_mode) toggle_minimal(hwnd);
            break;
        case kViewTopmost:
            if (SetWindowPos(hwnd, !always_on_top ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE)) {
                always_on_top = !always_on_top;
                if (FAILED(save_user_view_settings())) SetWindowTextW(status, L"View settings could not be saved");
            } else SetWindowTextW(status, L"Always on top could not be changed");
            CheckMenuItem(view_menu, kViewTopmost, MF_BYCOMMAND | (always_on_top ? MF_CHECKED : MF_UNCHECKED));
            break;
        case kViewAspect:
            preview.set_preserve_aspect(!preview.preserve_aspect());
            if (minimal_mode && preview.preserve_aspect()) {
                const RECT target = minimal_window_rect(hwnd, minimal_aspect_w, minimal_aspect_h);
                SetWindowPos(hwnd, nullptr, target.left, target.top, target.right - target.left, target.bottom - target.top,
                             SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
            }
            CheckMenuItem(view_menu, kViewAspect, MF_BYCOMMAND | (preview.preserve_aspect() ? MF_CHECKED : MF_UNCHECKED));
            InvalidateRect(display, nullptr, TRUE);
            if (FAILED(save_user_view_settings())) SetWindowTextW(status, L"View settings could not be saved");
            break;
        case kAspectSource: case kAspect4x3: case kAspect16x9: case kAspect16x10: case kAspectSquare: {
            const UINT id = LOWORD(wp);
            apply_aspect_choice(id - kAspectSource);
            preview.set_preserve_aspect(true);
            CheckMenuItem(view_menu, kViewAspect, MF_BYCOMMAND | MF_CHECKED);
            InvalidateRect(display, nullptr, TRUE);
            if (FAILED(save_user_view_settings())) SetWindowTextW(status, L"View settings could not be saved");
            break;
        }
        case kRefresh:
            refresh();
            // Auto-start preview after a manual refresh when a camera is available and split mode is inactive.
            if (!split_preview_active && !preview.recording() && !devices.empty())
                PostMessageW(hwnd, WM_COMMAND, kPreview, 0);
            break;
        case kStop: {
            if (split_recording) { SendMessageW(hwnd, WM_COMMAND, kEndRecord, 0); return 0; }
            if (split_preview_active) { stop_split_preview(hwnd); break; }
            if (record_starting || record_stopping || monitor_transition) { SetWindowTextW(status, L"Recording state change in progress"); break; }
            const bool was_recording = preview.recording();
            KillTimer(hwnd, kRecordTimer);
            recording_path.clear();
            SetWindowTextW(recording_info, L"");
            preview.stop();
            automatic_recording = false;
            active_device = CB_ERR;
            if (FAILED(preview.control_memory_status())) SetWindowTextW(status, L"Preview stopped; camera controls could not be saved");
            else if (preview.control_memory_enabled() && preview.control_memory_status() == S_FALSE) SetWindowTextW(status, L"Preview stopped; some camera controls were not saved");
            else SetWindowTextW(status, was_recording ? L"Recording ended; preview stopped" : L"Preview stopped");
            break;
        }
        case kRecord: {
            if (still_pending || external_listening) { SetWindowTextW(status, L"Still snapshot in progress"); break; }
            if (preview.running() && SendMessageW(audio_list, CB_GETCURSEL, 0, 0) == CB_ERR) {
                SetWindowTextW(status, L"Select an audio device or None before recording");
                break;
            }
            const HRESULT hr = start_recording(hwnd);
            if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) break;
            if (FAILED(hr)) {
                wchar_t error[96];
                if (hr == HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)) swprintf_s(error, L"WMV 和 H.265 需要选择源视频及未压缩音频");
                else if (hr == MF_E_TOPO_CODEC_NOT_FOUND) swprintf_s(error, L"编码器不可用，请选择其他录像格式");
                else if (hr == VFW_E_NOT_FOUND) swprintf_s(error, L"采集或 AVI 主流不可用，文件可能保留");
                else swprintf_s(error, L"录像失败（0x%08lX），文件可能保留", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            } else if (!recording_target_saved) SetWindowTextW(status, L"Recording started; target could not be saved");
            else SetWindowTextW(status, recording_format == tycapture::RecordingFormat::HevcMp4
                ? (active_audio == 0 ? L"Recording H.265 MP4 (video only)" : L"Recording H.265 MP4 (video and audio)")
                : recording_format == tycapture::RecordingFormat::Wmv9
                ? (active_audio == 0 ? L"Recording WMV (video only)" : L"Recording WMV (video and audio)")
                : (active_audio == 0 ? L"Recording AVI (video only)" : L"Recording AVI (video and audio)"));
            break;
        }
        case kEndRecord: {
            if (record_stopping || record_starting) break;
            record_stopping = true;
            KillTimer(hwnd, kRecordTimer);
            const bool was_split_recording = split_recording;
            // Stop the audio producer before closing the shared recording queue.
            if (was_split_recording) split_audio_capture.stop();
            const HRESULT hr = was_split_recording ? split_recorder.stop() : preview.stop_recording();
            if (was_split_recording) split_recording = false;
            record_stopping = false;
            sync_record_indicator(hwnd);
            if (external_drain || external_listening) stop_external_still(hwnd);
            recording_path.clear();
            SetWindowTextW(recording_info, L"");
            if (FAILED(hr)) {
                wchar_t error[128];
                swprintf_s(error, recording_format == tycapture::RecordingFormat::HevcMp4
                    ? L"Recording or preview restart failed; file may be incomplete (0x%08lX)"
                    : L"End recording or preview restart failed (0x%08lX)", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            } else SetWindowTextW(status, record_auto_stopping ? L"Recording time limit reached; saved" : L"Recording saved; preview running");
            if (automatic_recording) {
                automatic_recording = false;
                if (startup_options.close && (record_auto_stopping || FAILED(hr))) {
                    application_exit_code = FAILED(hr) ? 1 : 0;
                    PostMessageW(hwnd, WM_CLOSE, 0, 0);
                }
            }
            break;
        }
        case kSnapshot: {
            HRESULT hr = S_OK;
            if (clipboard_mode) {
                tycapture::VideoFrame frame{};
                hr = acquire_output_frame(frame);
                if (SUCCEEDED(hr)) hr = copy_snapshot(hwnd, frame);
            } else hr = save_snapshot(hwnd);
            if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) break;
            if (FAILED(hr)) {
                wchar_t error[96];
                swprintf_s(error, L"截图失败（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            } else if (clipboard_mode) SetWindowTextW(status, split_preview_active ? L"分屏画面已复制到剪贴板" : L"截图已复制到剪贴板");
            else SetWindowTextW(status, split_preview_active ? L"正在保存分屏截图" : L"正在保存截图");
            break;
        }
        case kStillSnapshot: {
            if (external_listening) {
                monitor_transition = true;
                const HRESULT hr = preview.trigger_still(external_session);
                monitor_transition = false;
                if (FAILED(hr)) { wchar_t error[96]; swprintf_s(error, L"静态引脚截图不可用（0x%08lX）", static_cast<unsigned long>(hr)); SetWindowTextW(status, error); }
                else SetWindowTextW(status, L"Capturing still snapshot");
                break;
            }
            if (preview.recording() && external_drain) { SetWindowTextW(status, L"Still pin is reserved for camera button events"); break; }
            if (!preview.running() || (preview.recording() && !still_during_recording) || record_starting || record_stopping || monitor_transition || timed_running || still_pending || still_encoding || external_listening || external_encoding || snapshot_worker.busy()) {
                SetWindowTextW(status, L"Still snapshot unavailable in current state"); break;
            }
            const auto original_session = preview.session_id();
            HRESULT hr = S_OK;
            if (!clipboard_mode && snapshot_path.empty()) {
                hr = choose_snapshot_path(hwnd, snapshot_path, snapshot_format);
                if (SUCCEEDED(hr)) snapshot_settings_saved = SUCCEEDED(save_user_snapshot_settings());
            }
            if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) break;
            if (SUCCEEDED(hr) && (!preview.running() || preview.session_id() != original_session)) hr = HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
            if (SUCCEEDED(hr)) hr = begin_still_snapshot(hwnd, clipboard_mode, snapshot_path, snapshot_format, false);
            if (FAILED(hr)) { wchar_t error[96]; swprintf_s(error, L"静态引脚截图不可用（0x%08lX）", static_cast<unsigned long>(hr)); SetWindowTextW(status, error); }
            else SetWindowTextW(status, L"Capturing still snapshot");
            break;
        }
        case kVideoCodecProperties: {
            HRESULT hr = E_INVALIDARG;
            if (active_compressor > 0 && static_cast<size_t>(active_compressor) <= compressors.size())
                hr = preview.show_compressor_properties(compressors[static_cast<size_t>(active_compressor - 1)].id, hwnd);
            if (FAILED(hr)) {
                wchar_t error[96];
                swprintf_s(error, L"编码器属性不可用（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            }
            break;
        }
        case kStillFormat: {
            if (record_starting || record_stopping || monitor_transition || still_pending) { SetWindowTextW(status, L"Capture state change in progress"); break; }
            const GUID& category = PIN_CATEGORY_STILL;
            const HRESULT hr = preview.show_stream_properties(category, hwnd);
            if (FAILED(hr)) {
                wchar_t error[96];
                swprintf_s(error, L"格式属性不可用（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            } else SetWindowTextW(status, L"Preview running");
            break;
        }
        case kPreview: {
            if (record_starting || record_stopping || monitor_transition) { SetWindowTextW(status, L"Capture state change in progress"); break; }
            if (preview_reconfiguration_busy()) { SetWindowTextW(status, L"End capture before changing preview mode"); break; }
            const LRESULT selected = SendMessageW(list, CB_GETCURSEL, 0, 0);
            if (selected == CB_ERR || static_cast<size_t>(selected) >= devices.size()) break;
            const HRESULT hr = switch_to_single_preview(hwnd);
            if (FAILED(hr)) {
                active_device = CB_ERR;
                wchar_t error[96];
                swprintf_s(error, L"预览失败（0x%08lX）", static_cast<unsigned long>(hr));
                SetWindowTextW(status, error);
            } else {
                active_device = selected;
                SetWindowTextW(status, FAILED(preview.control_memory_status()) ? L"Preview running; camera control restore failed" : L"Preview running");
                if (preferred_devices.video_id != devices[static_cast<size_t>(selected)].id) {
                    preferred_devices.video_id = devices[static_cast<size_t>(selected)].id;
                    if (FAILED(save_user_device_settings())) SetWindowTextW(status, L"Device settings could not be saved");
                }
            }
            break;
        }
        }
        return 0;
    case tycapture::kTrackingFrameReadyMessage:
        sync_focus_target(hwnd);
        poll_focus_tracking(hwnd);
        return 0;
    case tycapture::kAutoTrackingReadyMessage:
        sync_focus_target(hwnd);poll_automatic_tracking(hwnd);
        return 0;
    case tycapture::kAgentFrameReadyMessage:
        sync_focus_target(hwnd);
        agent_pipe.tick(preview,display,split_preview_active ? &split_capture : nullptr,&focus_target,tracking_controller.get(),auto_tracking_controller.get(), &auto_tune);
        return 0;
    case WM_DISPLAYCHANGE:
        tycapture::refresh_test_card_displays();
        break;
    case WM_DEVICECHANGE:
        if (wp == DBT_DEVNODES_CHANGED) tycapture::refresh_test_card_displays();
        break;
    case WM_DESTROY:
        auto_tune.cancel();
        tycapture::close_test_card();
        KillTimer(hwnd, kUpdateTimer);
        update_task.reset();
        ready_update.reset();
        if(auto_tracking_controller)auto_tracking_controller->request_close();
        cancel_focus_tracking("tracking_closed");
        if (tracking_controller) tracking_controller->request_close();
        cancel_focus_candidates(hwnd);
        candidate_worker.reset();
        finish_minimal_pointer(hwnd);
        KillTimer(hwnd, kRecordIndicatorTimer);
        if (record_red_brush) DeleteObject(record_red_brush);
        KillTimer(hwnd, kRecordTimer); KillTimer(hwnd, kSnapshotTimer); KillTimer(hwnd, kPipeTimer); KillTimer(hwnd, kStartupTimer); KillTimer(hwnd, kStillTimer); KillTimer(hwnd, kExternalTimer); agent_pipe.stop(); stop_split_preview(hwnd); preview.stop(); preview.clear_compressor(); preview.clear_audio(); preview.clear_audio_compressor();
        if (main_menu && GetMenu(hwnd) != main_menu) { DestroyMenu(main_menu); main_menu = nullptr; }
        PostQuitMessage(application_exit_code);
        return 0;
    case WM_QUERYENDSESSION:
        if (lp & ENDSESSION_CLOSEAPP) return IsWindowEnabled(hwnd) && !preview_reconfiguration_busy();
        break;
    case WM_ENDSESSION:
        if (wp && (lp & ENDSESSION_CLOSEAPP)) {
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    case WM_CLOSE:
        if (record_starting || record_stopping || monitor_transition) { SetWindowTextW(status, L"Recording state change in progress"); return 0; }
        break;
    }
    return DefWindowProcW(hwnd, message, wp, lp);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    int count = 0;
    LPWSTR* raw_arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!raw_arguments) return 2;
    bool valid_arguments = false;
    try {
        std::vector<std::wstring> arguments;
        for (int i = 1; i < count; ++i) arguments.emplace_back(raw_arguments[i]);
        valid_arguments = tycapture::parse_startup_options(arguments, startup_options);
    } catch (...) { valid_arguments = false; }
    LocalFree(raw_arguments);
    if (!valid_arguments) return 2;
    startup_tick = GetTickCount64();
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(init)) return 1;
    preview.set_debug_registration(startup_options.debug);
    WNDCLASSEXW cls{};
    cls.cbSize = sizeof(cls);
    cls.lpfnWndProc = window_proc;
    cls.hInstance = instance;
    // Use the selected multi-size icon for both shell and window surfaces.
    cls.hIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED));
    cls.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    cls.lpszClassName = L"TYcaptureAIWindow";
    if (!RegisterClassExW(&cls)) { CoUninitialize(); return 1; }
    HWND hwnd = CreateWindowW(cls.lpszClassName, L"TYcapture-AI " TYCAPTURE_VERSION_W, WS_OVERLAPPEDWINDOW,
                              CW_USEDEFAULT, CW_USEDEFAULT, 900, 650, nullptr, nullptr, instance, nullptr);
    if (!hwnd) { CoUninitialize(); return 1; }
    ShowWindow(hwnd, show);
    ACCEL keys[] = {{FVIRTKEY | FALT, VK_RETURN, kViewFullscreen}, {FVIRTKEY, VK_F11, kViewChrome},
                    {FVIRTKEY | FCONTROL | FSHIFT, 'R', kFocusCandidates},
                    {FVIRTKEY | FCONTROL, 'R', kFocusSelect},
                    {FVIRTKEY | FCONTROL, 'M', kViewMinimal},
                    {FVIRTKEY, VK_F12, kViewTopmost}, {FVIRTKEY, VK_ESCAPE, kExitFullscreenKey},
                    {FVIRTKEY, VK_F1, kHelpContents},
                    {FVIRTKEY | FCONTROL, 'L', kSnapshot}, {FVIRTKEY | FCONTROL, 'C', kRecord}, {FVIRTKEY | FCONTROL, 'Z', kViewZoom},
                    {FVIRTKEY, VK_RETURN, kSnapshot}, {FVIRTKEY, VK_SPACE, kViewPause},
                    {FVIRTKEY, VK_F9, kMonitorDown}, {FVIRTKEY, VK_F10, kMonitorUp}};
    HACCEL accelerators = CreateAcceleratorTableW(keys, static_cast<int>(sizeof(keys) / sizeof(keys[0])));
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        sync_focus_target(hwnd);
        if (candidate_pointer_message(hwnd,message)) continue;
        if (focus_pointer_message(hwnd,message)) continue;
        if (minimal_pointer_message(hwnd, message)) continue;
        if (message.message == WM_MOUSEWHEEL && display) {
            POINT point{GET_X_LPARAM(message.lParam), GET_Y_LPARAM(message.lParam)};
            RECT bounds{};
            if (GetWindowRect(display, &bounds) && PtInRect(&bounds, point)) {
                SendMessageW(display, WM_MOUSEWHEEL, message.wParam, message.lParam);
                continue;
            }
        }
        // A renderer child can receive the press. Capture routes the rest to display.
        if (message.message == WM_LBUTTONDOWN && display && message.hwnd != display &&
            (message.hwnd == hwnd || IsChild(display, message.hwnd))) {
            POINT point{GET_X_LPARAM(message.lParam), GET_Y_LPARAM(message.lParam)};
            if (ClientToScreen(message.hwnd, &point) && ScreenToClient(display, &point) && begin_preview_pan(point)) continue;
        }
        if (message.message == WM_SYSKEYDOWN && message.wParam == VK_RETURN && (message.lParam & (1LL << 29))) {
            SendMessageW(hwnd, WM_COMMAND, kViewFullscreen, 0);
            continue;
        }
        wchar_t focus_class[32]{};
        if (GetFocus()) GetClassNameW(GetFocus(), focus_class, 32);
        const bool enter_in_control = message.message == WM_KEYDOWN && message.wParam == VK_RETURN &&
            (wcscmp(focus_class, L"Button") == 0 || SendMessageW(list, CB_GETDROPPEDSTATE, 0, 0) ||
             SendMessageW(audio_list, CB_GETDROPPEDSTATE, 0, 0) || SendMessageW(format_list, CB_GETDROPPEDSTATE, 0, 0));
        const bool space_in_control = message.message == WM_KEYDOWN && message.wParam == VK_SPACE &&
            (wcscmp(focus_class, L"Button") == 0 || wcscmp(focus_class, L"ComboBox") == 0 || wcscmp(focus_class, L"Edit") == 0 || wcscmp(focus_class, L"ListBox") == 0);
        if (enter_in_control || space_in_control || !accelerators || !TranslateAcceleratorW(hwnd, accelerators, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (accelerators) DestroyAcceleratorTable(accelerators);
    CoUninitialize();
    return static_cast<int>(message.wParam);
}
