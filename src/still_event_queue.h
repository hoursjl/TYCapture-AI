#pragma once
#include "frame_buffer.h"
#include <deque>
#include <mutex>

namespace tycapture {
class StillEventQueue {
public:
    StillEventQueue(std::size_t max_frames, std::size_t max_bytes);
    HRESULT push(const unsigned char* data, std::size_t size, std::uint64_t tick, std::uint64_t utc);
    HRESULT pop(CapturedFrame& frame);
    void clear();
private:
    const std::size_t max_frames_, max_bytes_;
    std::size_t bytes_ = 0;
    std::uint64_t sequence_ = 0;
    HRESULT error_ = S_OK;
    std::deque<CapturedFrame> frames_;
    std::mutex mutex_;
};
}
