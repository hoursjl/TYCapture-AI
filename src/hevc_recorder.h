#pragma once

#include "hevc_writer.h"
#include "recording_queue.h"
#include <atomic>
#include <thread>

namespace tycapture {

class HevcRecorder {
public:
    HevcRecorder() = default;
    HevcRecorder(const HevcRecorder&) = delete;
    HevcRecorder& operator=(const HevcRecorder&) = delete;
    ~HevcRecorder();
    HRESULT start(const std::wstring& path, int width, int height, std::int64_t interval, unsigned int bitrate, const PcmAudioFormat* audio, bool bottom_up = true);
    HRESULT submit(RecordingStream stream, std::int64_t timestamp, const unsigned char* data, std::size_t size);
    HRESULT stop();
    HRESULT status() const { return status_.load(); }
    void report_error(HRESULT error) { if (FAILED(error)) fail(error); }

private:
    void fail(HRESULT error);
    RecordingQueue queue_{64, 128 * 1024 * 1024};
    std::thread worker_;
    std::atomic<HRESULT> status_{S_OK};
    std::atomic<bool> accepting_{false};
    bool started_ = false;
};

}
