#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

namespace tycapture {

enum class RecordingStream { Video, Audio };
enum class QueueResult { Accepted, Full, Closed, OutOfMemory, Invalid };

struct RecordingSample {
    RecordingStream stream = RecordingStream::Video;
    std::int64_t timestamp = 0;
    std::vector<unsigned char> data;
};

class RecordingQueue {
public:
    RecordingQueue(std::size_t max_samples, std::size_t max_bytes);
    bool set_limits(std::size_t max_samples, std::size_t max_bytes);
    QueueResult push(RecordingStream stream, std::int64_t timestamp, const std::vector<unsigned char>& data);
    QueueResult push(RecordingStream stream, std::int64_t timestamp, const unsigned char* data, std::size_t size);
    bool pop(RecordingSample& sample);
    void close();

private:
    std::size_t max_samples_;
    std::size_t max_bytes_;
    std::size_t bytes_ = 0;
    bool closed_ = false;
    bool used_ = false;
    std::mutex mutex_;
    std::condition_variable available_;
    std::deque<RecordingSample> samples_;
};

}
