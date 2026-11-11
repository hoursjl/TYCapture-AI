#pragma once

#include "preview.h"
#include <cstdint>

namespace tycapture {
// Access is serialized by the capture owner thread.
class SplitFrameHub {
public:
    HRESULT start(std::uint64_t session);
    void stop();
    HRESULT publish(std::uint64_t session, const VideoFrame& frame);
    HRESULT copy(std::uint64_t session, std::uint64_t now, std::uint64_t max_age_ms,
                 std::uint64_t after_sequence, VideoFrame& output) const;
private:
    std::uint64_t session_ = 0;
    VideoFrame frame_;
};
}
