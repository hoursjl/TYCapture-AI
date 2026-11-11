#include "split_hevc_recording.h"
#include <new>

namespace tycapture {
SplitHevcRecording::~SplitHevcRecording() { stop(); }

HRESULT SplitHevcRecording::start(const std::wstring& path, int width, int height, std::int64_t interval,
                                  unsigned int bitrate, const PcmAudioFormat* audio, std::uint64_t session, std::int64_t origin) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (recorder_) return VFW_E_WRONG_STATE;
    if (!session || origin < 0) return E_INVALIDARG;
    try {
        auto recorder = std::make_unique<HevcRecorder>();
        const HRESULT hr = recorder->start(path, width, height, interval, bitrate, audio, false);
        if (FAILED(hr)) return hr;
        width_ = width; height_ = height; session_ = session; origin_ = origin;
        audio_alignment_ = audio ? audio->channels * (audio->bits_per_sample / 8) : 0;
        last_video_ = last_audio_ = -1;
        recorder_ = std::move(recorder);
        return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

HRESULT SplitHevcRecording::video(std::uint64_t session, std::int64_t time, const VideoFrame& frame) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!recorder_) return VFW_E_NOT_CONNECTED;
    if (session != session_) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    const auto stride = (static_cast<unsigned long long>(width_) * 3 + 3) & ~3ULL;
    if (time < origin_ || time - origin_ <= last_video_ || !frame.sequence || frame.bottom_up ||
        frame.width != width_ || frame.height != height_ || frame.stride != stride ||
        frame.pixels.size() != stride * height_) return E_INVALIDARG;
    const auto timestamp = time - origin_;
    const HRESULT hr = recorder_->submit(RecordingStream::Video, timestamp, frame.pixels.data(), frame.pixels.size());
    if (SUCCEEDED(hr)) last_video_ = timestamp;
    return hr;
}

HRESULT SplitHevcRecording::audio(std::uint64_t session, std::int64_t time, const unsigned char* data, std::size_t size) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!recorder_) return VFW_E_NOT_CONNECTED;
    if (session != session_) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (!audio_alignment_ || !data || !size || size % audio_alignment_ || time < origin_ || time - origin_ <= last_audio_) return E_INVALIDARG;
    const auto timestamp = time - origin_;
    const HRESULT hr = recorder_->submit(RecordingStream::Audio, timestamp, data, size);
    if (SUCCEEDED(hr)) last_audio_ = timestamp;
    return hr;
}

HRESULT SplitHevcRecording::status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return recorder_ ? recorder_->status() : VFW_E_NOT_CONNECTED;
}

HRESULT SplitHevcRecording::stop() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!recorder_) return VFW_E_NOT_CONNECTED;
    const HRESULT hr = recorder_->stop();
    recorder_.reset(); session_ = 0; audio_alignment_ = 0;
    return hr;
}
}
