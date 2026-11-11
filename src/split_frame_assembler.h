#pragma once

#include "split_compositor.h"
#include <cstdint>
#include <vector>

namespace tycapture {
class SplitFrameAssembler {
public:
    HRESULT start(std::uint64_t session, unsigned int slots, unsigned int width, unsigned int height);
    void stop();
    HRESULT compose(const std::vector<const VideoFrame*>& frames, std::uint64_t session,
                    std::uint64_t now, std::uint64_t max_age_ms, std::uint64_t after_sequence,
                    VideoFrame& output);
private:
    std::uint64_t session_ = 0, sequence_ = 0;
    unsigned int slots_ = 0, width_ = 0, height_ = 0;
    std::vector<std::uint64_t> source_sequences_;
};
}
