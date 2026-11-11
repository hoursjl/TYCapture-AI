#include "split_frame_hub.h"
#include <new>
#include <utility>

namespace tycapture {
HRESULT SplitFrameHub::start(std::uint64_t session) {
    if (!session) return E_INVALIDARG;
    if (session_) return VFW_E_WRONG_STATE;
    session_ = session;
    return S_OK;
}

void SplitFrameHub::stop() { session_ = 0; frame_ = {}; }

HRESULT SplitFrameHub::publish(std::uint64_t session, const VideoFrame& frame) {
    if (!session_) return VFW_E_NOT_CONNECTED;
    if (session != session_) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (!frame.sequence || frame.width <= 0 || frame.height <= 0 || frame.stride <= 0 ||
        static_cast<unsigned long long>(frame.width) * 3 > static_cast<unsigned long long>(frame.stride) ||
        static_cast<unsigned long long>(frame.stride) * frame.height > frame.pixels.size()) return E_INVALIDARG;
    if (frame.sequence <= frame_.sequence || (frame_.sequence && frame.received_tick < frame_.received_tick))
        return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    try { VideoFrame copy = frame; frame_ = std::move(copy); return S_OK; }
    catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

HRESULT SplitFrameHub::copy(std::uint64_t session, std::uint64_t now, std::uint64_t max_age_ms,
                            std::uint64_t after_sequence, VideoFrame& output) const {
    if (!session_) return VFW_E_NOT_CONNECTED;
    if (session != session_) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (!frame_.sequence) return HRESULT_FROM_WIN32(ERROR_NO_DATA);
    if (frame_.sequence <= after_sequence) return E_PENDING;
    if (now < frame_.received_tick || now - frame_.received_tick > max_age_ms) return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    try { output = frame_; return S_OK; }
    catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}
}
