#include "split_frame_assembler.h"
#include <limits>
#include <new>
#include <utility>

namespace tycapture {
HRESULT SplitFrameAssembler::start(std::uint64_t session, unsigned int slots, unsigned int width, unsigned int height) {
    if (session_) return VFW_E_WRONG_STATE;
    const unsigned long long stride = (static_cast<unsigned long long>(width) * 3 + 3) & ~3ULL;
    if (!session || (slots != 1 && slots != 2 && slots != 4) || !width || !height || width > 16384 || height > 16384 ||
        (slots > 1 && width < 2) || (slots == 4 && height < 2) || stride * height > 256ULL * 1024 * 1024) return E_INVALIDARG;
    try { source_sequences_.assign(slots, 0); }
    catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
    session_ = session; slots_ = slots; width_ = width; height_ = height; sequence_ = 0;
    return S_OK;
}

void SplitFrameAssembler::stop() {
    session_ = sequence_ = 0; slots_ = width_ = height_ = 0; source_sequences_.clear();
}

HRESULT SplitFrameAssembler::compose(const std::vector<const VideoFrame*>& frames, std::uint64_t session,
                                     std::uint64_t now, std::uint64_t max_age_ms, std::uint64_t after_sequence,
                                     VideoFrame& output) {
    if (!session_) return VFW_E_NOT_CONNECTED;
    if (session != session_) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (frames.size() != slots_) return E_INVALIDARG;
    bool changed = false, present = false;
    std::uint64_t oldest_tick = (std::numeric_limits<std::uint64_t>::max)(), oldest_utc = 0;
    for (size_t i = 0; i < frames.size(); ++i) {
        const auto* frame = frames[i];
        if (!frame) {
            if (source_sequences_[i]) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
            continue;
        }
        if (!frame->sequence || (sequence_ && !source_sequences_[i]) || frame->sequence < source_sequences_[i]) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
        // Metadata-free frames remain compatible with existing composition callers.
        if (frame->source_count > 1) return E_INVALIDARG;
        if (frame->source_count == 1) {
            const auto& source = frame->sources[0];
            if (source.sequence != frame->sequence || source.received_tick != frame->received_tick ||
                source.received_utc != frame->received_utc || source.width != frame->width || source.height != frame->height ||
                frame->source_canvas_width != frame->width || frame->source_canvas_height != frame->height ||
                source.image_rect.left != 0 || source.image_rect.top != 0 || source.image_rect.right != frame->width ||
                source.image_rect.bottom != frame->height) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
        }
        if (frame->received_tick > now || now - frame->received_tick > max_age_ms) return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
        present = true;
        if (frame->sequence != source_sequences_[i]) changed = true;
        if (frame->received_tick < oldest_tick) { oldest_tick = frame->received_tick; oldest_utc = frame->received_utc; }
    }
    if (!present) return HRESULT_FROM_WIN32(ERROR_NO_DATA);
    if (!changed && sequence_ <= after_sequence) return E_PENDING;
    if (changed && sequence_ == (std::numeric_limits<std::uint64_t>::max)()) return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    VideoFrame result;
    const HRESULT hr = compose_split_frame(frames, slots_, width_, height_, result);
    if (FAILED(hr)) return hr;
    try {
        result.source_count = slots_;
        result.source_canvas_width = result.width; result.source_canvas_height = result.height;
        for (size_t i = 0; i < frames.size(); ++i) {
            if (!frames[i]) continue;
            const auto& input = *frames[i];
            auto& source = result.sources[i];
            if (input.source_count) source = input.sources[0];
            else {
                source.sequence = input.sequence; source.received_tick = input.received_tick; source.received_utc = input.received_utc;
                source.width = input.width; source.height = input.height;
            }
            source.slot = static_cast<int>(i);
            source.image_rect = split_image_rect(width_, height_, slots_, static_cast<unsigned int>(i), input.width, input.height);
        }
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
    if (changed) {
        ++sequence_;
        for (size_t i = 0; i < frames.size(); ++i) source_sequences_[i] = frames[i] ? frames[i]->sequence : 0;
    }
    if (sequence_ <= after_sequence) return E_PENDING;
    result.sequence = sequence_; result.received_tick = oldest_tick; result.received_utc = oldest_utc;
    output = std::move(result);
    return S_OK;
}
}
