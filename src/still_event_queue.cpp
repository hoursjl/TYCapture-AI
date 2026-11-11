#include "still_event_queue.h"
#include <limits>
#include <new>
#include <utility>

namespace tycapture {
StillEventQueue::StillEventQueue(std::size_t max_frames, std::size_t max_bytes)
    : max_frames_(max_frames), max_bytes_(max_bytes) {}

HRESULT StillEventQueue::push(const unsigned char* data, std::size_t size, std::uint64_t tick, std::uint64_t utc) {
    if (!data || !size) return E_INVALIDARG;
    std::lock_guard<std::mutex> lock(mutex_);
    if (FAILED(error_)) return error_;
    if (frames_.size() >= max_frames_ || size > max_bytes_ - bytes_ || sequence_ == (std::numeric_limits<std::uint64_t>::max)())
        return error_ = HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    try {
        CapturedFrame frame;
        frame.pixels.assign(data, data + size);
        frame.sequence = sequence_ + 1; frame.received_tick = tick; frame.received_utc = utc;
        frames_.push_back(std::move(frame));
    } catch (const std::bad_alloc&) { return error_ = E_OUTOFMEMORY; }
    ++sequence_; bytes_ += size;
    return S_OK;
}

HRESULT StillEventQueue::pop(CapturedFrame& frame) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (frames_.empty()) return FAILED(error_) ? error_ : HRESULT_FROM_WIN32(ERROR_NO_DATA);
    bytes_ -= frames_.front().pixels.size();
    frame = std::move(frames_.front());
    frames_.pop_front();
    return S_OK;
}

void StillEventQueue::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    frames_.clear(); bytes_ = 0; error_ = S_OK;
}
}
