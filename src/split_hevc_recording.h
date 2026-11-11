#pragma once

#include "hevc_recorder.h"
#include "preview.h"
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

namespace tycapture {
// Timestamps are absolute 100 ns values from a shared monotonic clock.
class SplitHevcRecording {
public:
    ~SplitHevcRecording();
    HRESULT start(const std::wstring& path, int width, int height, std::int64_t interval,
                  unsigned int bitrate, const PcmAudioFormat* audio, std::uint64_t session, std::int64_t origin);
    HRESULT video(std::uint64_t session, std::int64_t time, const VideoFrame& frame);
    HRESULT audio(std::uint64_t session, std::int64_t time, const unsigned char* data, std::size_t size);
    HRESULT status() const;
    HRESULT stop();
private:
    mutable std::mutex mutex_;
    std::unique_ptr<HevcRecorder> recorder_;
    std::uint64_t session_ = 0;
    std::int64_t origin_ = 0, last_video_ = -1, last_audio_ = -1;
    int width_ = 0, height_ = 0;
    unsigned int audio_alignment_ = 0;
};
}
