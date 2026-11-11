#include "frame_buffer.h"

namespace tycapture {

bool FrameBuffer::store(const unsigned char* data, size_t length, std::uint64_t tick, std::uint64_t utc) {
    if (!data || !length || length > 256u * 1024 * 1024) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    latest_.pixels.assign(data, data + length);
    latest_.received_tick = tick;
    latest_.received_utc = utc;
    ++latest_.sequence;
    return true;
}

HRESULT FrameBuffer::copy(std::uint64_t now, std::uint64_t max_age_ms, CapturedFrame& output, std::uint64_t after_sequence) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (latest_.pixels.empty()) return HRESULT_FROM_WIN32(ERROR_NO_DATA);
    if (latest_.sequence <= after_sequence) return E_PENDING;
    if (now < latest_.received_tick || now - latest_.received_tick > max_age_ms) return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    output = latest_;
    return S_OK;
}

void FrameBuffer::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    latest_.pixels.clear();
    latest_.received_tick = 0;
    latest_.received_utc = 0;
}

}
