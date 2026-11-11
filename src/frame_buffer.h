#pragma once

#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

namespace tycapture {

struct CapturedFrame {
    std::vector<unsigned char> pixels;
    std::uint64_t sequence = 0;
    std::uint64_t received_tick = 0;
    std::uint64_t received_utc = 0;
};

class FrameBuffer {
public:
    bool store(const unsigned char* data, size_t length, std::uint64_t tick, std::uint64_t utc);
    void clear();
    HRESULT copy(std::uint64_t now, std::uint64_t max_age_ms, CapturedFrame& output, std::uint64_t after_sequence = 0) const;
private:
    mutable std::mutex mutex_;
    CapturedFrame latest_;
};

}
