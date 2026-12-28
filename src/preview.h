#pragma once

#include <windows.h>
#include <dshow.h>
#include <wrl/client.h>
#include <string>
#include <vector>
#include <memory>
#include <array>
#include "sample_grabber.h"
#include "frame_callback.h"
#include "graph_events.h"
#include "graph_registration.h"
#include "recording_callback.h"
#include "recording_file_guard.h"
#include "audio_input.h"
#include "avi_master.h"
#include "still_branch.h"
#include "camera_control_settings.h"
#include "windowless_renderer.h"

namespace tycapture {

inline constexpr wchar_t kVideoSourceAudioId[] = L"TYcapture-AI:video-source-audio";

struct VideoControl {
    long minimum = 0;
    long maximum = 0;
    long step = 0;
    long default_value = 0;
    long capabilities = 0;
    long value = 0;
    long flags = 0;
};

// Identity and timing belong to the original source, not the composite clock.
struct VideoFrameSource {
    std::uint64_t session = 0, sequence = 0, received_tick = 0, received_utc = 0;
    std::uint64_t view_revision = 0;
    std::wstring source_id;
    int slot = -1;
    long width = 0, height = 0;
    RECT image_rect{};
};

// Pixels are BGR24 with stride bytes per row; padding is not image data.
struct VideoFrame {
    long width = 0;
    long height = 0;
    long stride = 0;
    bool bottom_up = false;
    std::uint64_t sequence = 0;
    std::uint64_t received_tick = 0;
    std::uint64_t received_utc = 0;
    std::vector<unsigned char> pixels;
    std::array<VideoFrameSource, 4> sources{};
    // Slot table length; empty slots have sequence zero. Crops retain this canvas.
    unsigned int source_count = 0;
    long source_canvas_width = 0, source_canvas_height = 0;
};

struct StreamFormat {
    int index = 0;
    GUID subtype{};
    long width = 0;
    long height = 0;
    long long frame_interval_100ns = 0;
};

enum class RecordingFormat { Avi, Wmv9, HevcMp4 };

class Preview {
public:
    ~Preview();
    Preview() = default;
    Preview(const Preview&) = delete;
    Preview& operator=(const Preview&) = delete;
    HRESULT start(const std::wstring& device_id, HWND parent);
    void set_debug_registration(bool enabled) { debug_registration_ = enabled; }
    void configure_control_memory(const std::wstring& registry_path, bool enabled) { control_memory_path_ = registry_path; control_memory_enabled_ = enabled; }
    bool control_memory_enabled() const { return control_memory_enabled_; }
    HRESULT control_memory_status() const { return control_memory_status_; }
    HRESULT set_windowless_preview(bool enabled);
    bool windowless_preview_requested() const { return windowless_requested_; }
    bool windowless_preview_active() const { return windowless_renderer_.control() != nullptr; }
    HRESULT set_crosshair(bool enabled);
    bool crosshair_enabled() const { return crosshair_enabled_; }
    HRESULT set_picture_overlay(OverlayImage image);
    HRESULT clear_picture_overlay();
    HRESULT set_picture_opacity(unsigned char opacity);
    const OverlayImage* picture_overlay() const { return picture_overlay_.bgra.empty() ? nullptr : &picture_overlay_; }
    unsigned char picture_opacity() const { return picture_opacity_; }
    void resize(int width, int height);
    void set_preserve_aspect(bool enabled);
    HRESULT set_aspect_ratio(long width, long height);
    HRESULT get_preview_size(long& width, long& height) const;
    HRESULT set_preview_paused(bool paused);
    HRESULT set_preview_zoomed(bool zoomed);
    HRESULT set_preview_zoom_percent(unsigned int percent);
    HRESULT set_software_mirror(bool enabled);
    bool software_mirror() const { return software_mirror_; }
    HRESULT set_software_presentation(bool enabled);
    bool software_presentation() const { return software_presentation_; }
    std::uint64_t geometry_revision() const { return geometry_revision_; }
    HRESULT adjust_zoom(int direction, double pointer_x, double pointer_y, bool& driver_zoom, unsigned int& percent);
    // Normalized [0,1] focus point in source-frame coordinates used by wheel zoom.
    void set_zoom_focus(double focus_x, double focus_y);
    double zoom_focus_x() const { return zoom_focus_x_; }
    double zoom_focus_y() const { return zoom_focus_y_; }
    bool preview_zoomed() const { return preview_zoomed_; }
    unsigned int preview_zoom_percent() const { return zoom_percent_; }
    bool preview_zoom_is_driver() const { return zoom_driver_; }
    bool preview_paused() const { return preview_paused_; }
    const VideoFrame* paused_frame() const { return preview_paused_ ? &paused_frame_ : nullptr; }
    RECT display_rect(int width, int height) const;
    bool preserve_aspect() const { return preserve_aspect_; }
    void stop();
    HRESULT stop_session(std::uint64_t expected_session);
    bool poll_graph_fault(GraphFault& result);
    bool has_graph_fault() const { return has_graph_fault_; }
    const GraphFault& graph_fault() const { return graph_fault_; }
    HRESULT get_video_control(long property, VideoControl& result) const;
    HRESULT set_video_control(long property, long value, long flags);
    HRESULT get_camera_control(long property, VideoControl& result) const;
    CameraControlSaveOverrides& control_save_overrides() { return control_save_overrides_; }
    HRESULT remember_camera_controls(const SavedCameraControls& controls);
    HRESULT remember_camera_control(ControlKind kind, long property, long value, long flags);
    HRESULT set_camera_control(long property, long value, long flags);
    HRESULT get_device_flip(long& capabilities, long& mode) const;
    HRESULT get_still_capabilities(long& capabilities) const;
    HRESULT prepare_still(std::uint64_t expected_session, bool external_events = false);
    HRESULT trigger_still(std::uint64_t expected_session);
    HRESULT get_still_frame(VideoFrame& result, std::uint64_t expected_session) const;
    HRESULT get_still_event(VideoFrame& result, std::uint64_t expected_session, std::uint64_t after_sequence) const;
    HRESULT close_still(std::uint64_t expected_session, bool completed = false);
    HRESULT set_device_flip(long flag, bool enabled, std::uint64_t expected_session);
    HRESULT show_device_properties(HWND parent);
    HRESULT show_stream_properties(const GUID& category, HWND parent);
    HRESULT get_stream_formats(const GUID& category, std::vector<StreamFormat>& result) const;
    HRESULT get_stream_format(const GUID& category, StreamFormat& result) const;
    HRESULT set_stream_format(const GUID& category, int index, std::uint64_t expected_session);
    HRESULT prepare_compressor(const std::wstring& id, IBaseFilter** result);
    HRESULT show_compressor_properties(const std::wstring& id, HWND parent);
    void clear_compressor();
    HRESULT prepare_audio(const std::wstring& id, IBaseFilter** result);
    HRESULT show_audio_properties(const std::wstring& id, bool capture_pin, HWND parent);
    HRESULT get_audio_inputs(const std::wstring& id, std::vector<AudioInput>& inputs);
    HRESULT set_audio_input_enabled(const std::wstring& id, const std::wstring& pin_id, bool expected, bool enabled, std::uint64_t expected_session);
    void clear_audio();
    HRESULT prepare_audio_compressor(const std::wstring& id, IBaseFilter** result);
    HRESULT show_audio_compressor_properties(const std::wstring& id, HWND parent);
    void clear_audio_compressor();
    HRESULT set_audio_monitor(const std::wstring& id, std::uint64_t expected_session);
    HRESULT set_monitor_volume(long volume);
    bool audio_monitoring() const { return !monitor_audio_id_.empty(); }
    const std::wstring& monitor_audio_id() const { return monitor_audio_id_; }
    long monitor_volume() const { return monitor_volume_; }
    HRESULT start_recording(const std::wstring& path, const std::wstring& audio_id = {}, const std::wstring& compressor_id = {}, const std::wstring& audio_compressor_id = {}, RecordingFormat format = RecordingFormat::Avi, unsigned int hevc_mbps = 0, AviMaster avi_master = AviMaster::None, bool still_during_recording = false, bool external_still = false);
    HRESULT stop_recording();
    HRESULT recording_error() const;
    HRESULT get_frame(VideoFrame& result, std::uint64_t max_age_ms = 2000, std::uint64_t after_sequence = 0, bool apply_zoom = true) const;
    bool running() const { return running_; }
    bool recording() const { return recording_; }
    const std::wstring& device_id() const { return device_id_; }
    std::uint64_t session_id() const { return session_id_; }
private:
    void stop(bool keep_control_overrides);
    HRESULT write_remembered_controls(const SavedCameraControls& controls);
    HRESULT save_remembered_controls(bool include_live_controls);
    HRESULT restore_remembered_controls();
    HRESULT activate_source(Microsoft::WRL::ComPtr<IBaseFilter> source, const std::wstring& device_id, HWND parent, const std::wstring& monitor_id = {});
    HRESULT get_stream_config(const GUID& category, IAMStreamConfig** result) const;
    HRESULT get_video_control_pin(IAMVideoControl** control, IPin** pin) const;
    HRESULT start_hevc_recording(const std::wstring& path, IBaseFilter* audio, unsigned int hevc_mbps, bool still_during_recording, bool external_still);
    HRESULT attach_recording_still(ICaptureGraphBuilder2* builder, bool external_still);
    HRESULT get_still_sample(VideoFrame& result, std::uint64_t expected_session, bool event, std::uint64_t after_sequence) const;
    HRESULT finish_hevc_recording();
    HRESULT apply_preview_zoom(unsigned int percent, double focus_x, double focus_y);
    Microsoft::WRL::ComPtr<IGraphBuilder> graph_;
    GraphRegistration graph_registration_;
    bool debug_registration_ = false;
    std::wstring control_memory_path_;
    CameraControlSaveOverrides control_save_overrides_;
    bool control_memory_enabled_ = false;
    bool control_restore_failed_ = false;
    HRESULT control_memory_status_ = S_OK;
    Microsoft::WRL::ComPtr<IMediaControl> control_;
    Microsoft::WRL::ComPtr<IVideoWindow> window_;
    WindowlessRenderer windowless_renderer_;
    HWND windowless_host_ = nullptr;
    HWND video_input_drain_ = nullptr;
    bool windowless_requested_ = false;
    bool crosshair_enabled_ = false;
    OverlayImage picture_overlay_;
    unsigned char picture_opacity_ = 128;
    Microsoft::WRL::ComPtr<IBaseFilter> source_;
    Microsoft::WRL::ComPtr<SampleGrabber> grabber_;
    Microsoft::WRL::ComPtr<FrameCallback> callback_;
    std::shared_ptr<StillBranch> still_branch_;
    Microsoft::WRL::ComPtr<IBaseFilter> configured_compressor_;
    Microsoft::WRL::ComPtr<IBaseFilter> configured_audio_;
    Microsoft::WRL::ComPtr<IBaseFilter> configured_audio_compressor_;
    Microsoft::WRL::ComPtr<IBaseFilter> monitor_tee_;
    Microsoft::WRL::ComPtr<IBaseFilter> monitor_renderer_;
    Microsoft::WRL::ComPtr<SampleGrabber> hevc_video_grabber_, hevc_audio_grabber_;
    Microsoft::WRL::ComPtr<RecordingCallback> hevc_video_callback_, hevc_audio_callback_;
    std::unique_ptr<HevcRecorder> hevc_recorder_;
    RecordingFileGuard recording_file_guard_;
    bool running_ = false;
    bool recording_ = false;
    bool preserve_aspect_ = true;
    long aspect_width_ = 0;
    long aspect_height_ = 0;
    bool preview_paused_ = false;
    bool software_mirror_ = false;
    bool software_presentation_ = false;
    std::uint64_t geometry_revision_ = 1;
    bool preview_zoomed_ = false;
    bool zoom_driver_ = false;
    unsigned int zoom_percent_ = 100;
    double zoom_focus_x_ = 0.5;
    double zoom_focus_y_ = 0.5;
    VideoFrame paused_frame_;
    bool editing_stream_ = false;
    bool has_graph_fault_ = false;
    GraphFault graph_fault_{};
    HWND parent_ = nullptr;
    std::wstring device_id_;
    std::wstring configured_compressor_id_;
    std::wstring configured_audio_id_;
    std::wstring configured_audio_compressor_id_;
    std::wstring monitor_audio_id_;
    long monitor_volume_ = -1000;
    std::uint64_t session_id_ = 0;
    std::uint64_t session_counter_ = 0;
};

}
