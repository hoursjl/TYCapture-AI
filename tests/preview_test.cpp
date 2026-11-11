#include "preview.h"
#include "device_catalog.h"

#include <windows.h>
#include <cassert>

int wmain() {
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    assert(SUCCEEDED(init));
    {
        tycapture::Preview preview;
        assert(!preview.running());
        assert(!preview.crosshair_enabled());
        assert(preview.set_picture_overlay({1, 1, {0, 0, 255, 128}}) == VFW_E_WRONG_STATE);
        assert(SUCCEEDED(preview.set_windowless_preview(true)));
        assert(preview.set_picture_overlay({1, 1, {0}}) == E_INVALIDARG);
        assert(SUCCEEDED(preview.set_picture_overlay({1, 1, {0, 0, 255, 128}})));
        assert(preview.picture_overlay() && preview.picture_opacity() == 128);
        assert(SUCCEEDED(preview.set_picture_opacity(200)) && preview.picture_opacity() == 200);
        assert(SUCCEEDED(preview.clear_picture_overlay()) && !preview.picture_overlay());
        assert(preview.clear_picture_overlay() == S_FALSE);
        assert(SUCCEEDED(preview.set_windowless_preview(false)));
        assert(preview.set_crosshair(true) == VFW_E_NOT_CONNECTED);
        assert(!preview.crosshair_enabled());
        long still_caps = -1;
        assert(preview.get_still_capabilities(still_caps) == VFW_E_NOT_CONNECTED);
        assert(still_caps == -1);
        tycapture::VideoFrame still_frame{};
        assert(preview.prepare_still(1) == VFW_E_NOT_CONNECTED);
        assert(preview.prepare_still(1, true) == VFW_E_NOT_CONNECTED);
        assert(preview.trigger_still(1) == VFW_E_NOT_CONNECTED);
        assert(preview.get_still_frame(still_frame, 1) == VFW_E_NOT_CONNECTED);
        assert(preview.get_still_event(still_frame, 1, 0) == VFW_E_NOT_CONNECTED);
        assert(preview.close_still(1) == VFW_E_NOT_CONNECTED);
        std::vector<tycapture::AudioInput> audio_inputs;
        assert(preview.get_audio_inputs(L"device", audio_inputs) == VFW_E_NOT_CONNECTED);
        assert(preview.set_audio_input_enabled(L"device", L"pin", true, false, 1) == VFW_E_NOT_CONNECTED);
        long flip_caps = 0, flip_mode = 0;
        assert(preview.get_device_flip(flip_caps, flip_mode) == VFW_E_NOT_CONNECTED);
        assert(preview.set_device_flip(VideoControlFlag_FlipHorizontal, true, 1) == VFW_E_NOT_CONNECTED);
        long native_width = 0, native_height = 0;
        assert(preview.get_preview_size(native_width, native_height) == VFW_E_NOT_CONNECTED);
        assert(!preview.recording());
        assert(!preview.audio_monitoring());
        assert(preview.set_audio_monitor(L"device", 1) == VFW_E_NOT_CONNECTED);
        assert(preview.set_monitor_volume(-1000) == VFW_E_NOT_CONNECTED);
        assert(!preview.preview_paused());
        assert(!preview.preview_zoomed());
        assert(preview.set_preview_zoomed(true) == VFW_E_NOT_CONNECTED);
        assert(preview.set_aspect_ratio(4, 3) == S_OK);
        RECT ratio_rect = preview.display_rect(1000, 1000);
        assert(ratio_rect.left == 0 && ratio_rect.top == 125 && ratio_rect.right == 1000 && ratio_rect.bottom == 875);
        assert(preview.set_aspect_ratio(0, 3) == E_INVALIDARG);
        ratio_rect = preview.display_rect(1000, 1000);
        assert(ratio_rect.top == 125 && ratio_rect.bottom == 875);
        assert(preview.set_aspect_ratio(0, 0) == S_OK);
        assert(preview.set_preview_paused(true) == VFW_E_NOT_CONNECTED);
        assert(preview.paused_frame() == nullptr);
        tycapture::GraphFault fault{};
        assert(!preview.poll_graph_fault(fault));
        assert(!preview.has_graph_fault());
        assert(preview.start_recording(L"test.avi") == VFW_E_NOT_CONNECTED);
        assert(preview.start_recording(L"test.mp4", L"", L"", L"", tycapture::RecordingFormat::HevcMp4) == VFW_E_NOT_CONNECTED);
        assert(preview.start_recording(L"test.mp4", L"", L"", L"", tycapture::RecordingFormat::HevcMp4, 0, tycapture::AviMaster::None, true) == VFW_E_NOT_CONNECTED);
        assert(preview.start_recording(L"test.mp4", L"", L"", L"", tycapture::RecordingFormat::HevcMp4, 0, tycapture::AviMaster::None, true, true) == VFW_E_NOT_CONNECTED);
        assert(preview.start_recording(L"test.avi", L"missing audio") == VFW_E_NOT_CONNECTED);
        assert(preview.start_recording(L"test.avi", L"", L"missing compressor") == VFW_E_NOT_CONNECTED);
        assert(preview.stop_recording() == VFW_E_NOT_CONNECTED);
        assert(preview.device_id().empty() && preview.session_id() == 0);
        tycapture::VideoControl control{};
        tycapture::VideoFrame frame{};
        assert(preview.get_frame(frame) == VFW_E_NOT_CONNECTED);
        assert(preview.get_video_control(VideoProcAmp_Brightness, control) == VFW_E_NOT_CONNECTED);
        assert(preview.set_video_control(VideoProcAmp_Brightness, 0, VideoProcAmp_Flags_Manual) == VFW_E_NOT_CONNECTED);
        assert(preview.show_device_properties(nullptr) == VFW_E_NOT_CONNECTED);
        assert(preview.show_stream_properties(PIN_CATEGORY_CAPTURE, nullptr) == VFW_E_NOT_CONNECTED);
        assert(preview.show_stream_properties(PIN_CATEGORY_PREVIEW, nullptr) == VFW_E_NOT_CONNECTED);
        std::vector<tycapture::StreamFormat> formats;
        assert(preview.get_stream_formats(PIN_CATEGORY_CAPTURE, formats) == VFW_E_NOT_CONNECTED);
        assert(formats.empty());
        assert(preview.show_compressor_properties(L"", nullptr) == E_INVALIDARG);
        assert(preview.show_audio_properties(L"", false, nullptr) == E_INVALIDARG);
        Microsoft::WRL::ComPtr<IBaseFilter> audio;
        assert(preview.prepare_audio(tycapture::kVideoSourceAudioId, &audio) == VFW_E_NOT_CONNECTED);
        assert(preview.prepare_audio(L"device", nullptr) == E_POINTER);
        assert(preview.prepare_audio(L"", &audio) == E_INVALIDARG);
        assert(preview.prepare_audio(L"TYcapture-AI: nonexistent audio device", &audio) == HRESULT_FROM_WIN32(ERROR_NOT_FOUND));
        assert(preview.show_audio_properties(L"TYcapture-AI: nonexistent audio device", true, nullptr) == HRESULT_FROM_WIN32(ERROR_NOT_FOUND));
        Microsoft::WRL::ComPtr<IBaseFilter> audio_codec;
        assert(preview.prepare_audio_compressor(L"", &audio_codec) == E_INVALIDARG);
        assert(preview.prepare_audio_compressor(L"TYcapture-AI: nonexistent audio codec", &audio_codec) == HRESULT_FROM_WIN32(ERROR_NOT_FOUND));
        assert(preview.show_audio_compressor_properties(L"", nullptr) == E_INVALIDARG);
        assert(preview.start_recording(L"test.avi", L"", L"", L"codec") == VFW_E_NOT_CONNECTED);
        assert(preview.start_recording(L"test.wmv", L"", L"", L"", tycapture::RecordingFormat::Wmv9) == VFW_E_NOT_CONNECTED);
        const auto audio_devices = tycapture::enumerate_audio_devices();
        if (!audio_devices.empty()) {
            assert(SUCCEEDED(preview.prepare_audio(audio_devices.front().id, &audio)));
            Microsoft::WRL::ComPtr<IBaseFilter> same;
            assert(SUCCEEDED(preview.prepare_audio(audio_devices.front().id, &same)) && audio.Get() == same.Get());
        }
        Microsoft::WRL::ComPtr<IBaseFilter> compressor;
        assert(preview.prepare_compressor(L"TYcapture-AI: nonexistent compressor", &compressor) == HRESULT_FROM_WIN32(ERROR_NOT_FOUND));
        const auto compressors = tycapture::enumerate_video_compressors();
        if (!compressors.empty()) {
            assert(SUCCEEDED(preview.prepare_compressor(compressors.front().id, &compressor)));
            Microsoft::WRL::ComPtr<IBaseFilter> same;
            assert(SUCCEEDED(preview.prepare_compressor(compressors.front().id, &same)));
            assert(compressor.Get() == same.Get());
        }
        assert(FAILED(preview.start(L"", nullptr)));
        HWND host = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED,
                                   0, 0, 100, 100, nullptr, nullptr,
                                   GetModuleHandleW(nullptr), nullptr);
        assert(host);
        assert(preview.start(L"TYcapture-AI: nonexistent device", host) == HRESULT_FROM_WIN32(ERROR_NOT_FOUND));
        DestroyWindow(host);
        assert(!preview.running());
        preview.resize(640, 480);
        preview.stop();
        preview.stop();
        assert(!preview.running());
    }
    CoUninitialize();
}
