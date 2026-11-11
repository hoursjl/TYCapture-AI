#include "recording_queue.h"
#include <new>
#include <utility>

namespace tycapture {

RecordingQueue::RecordingQueue(std::size_t max_samples, std::size_t max_bytes)
    : max_samples_(max_samples), max_bytes_(max_bytes) {}

bool RecordingQueue::set_limits(std::size_t max_samples, std::size_t max_bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (closed_ || used_ || !max_samples || !max_bytes) return false;
    max_samples_ = max_samples;
    max_bytes_ = max_bytes;
    return true;
}

QueueResult RecordingQueue::push(RecordingStream stream, std::int64_t timestamp, const std::vector<unsigned char>& data) {
    return push(stream, timestamp, data.data(), data.size());
}

QueueResult RecordingQueue::push(RecordingStream stream, std::int64_t timestamp, const unsigned char* data, std::size_t size) {
    if (!data || !size) return QueueResult::Invalid;
    std::lock_guard<std::mutex> lock(mutex_);
    if (closed_) return QueueResult::Closed;
    if (samples_.size() >= max_samples_ || size > max_bytes_ - bytes_) return QueueResult::Full;
    try { samples_.push_back({stream, timestamp, std::vector<unsigned char>(data, data + size)}); }
    catch (const std::bad_alloc&) { return QueueResult::OutOfMemory; }
    used_ = true;
    bytes_ += size;
    available_.notify_one();
    return QueueResult::Accepted;
}

bool RecordingQueue::pop(RecordingSample& sample) {
    std::unique_lock<std::mutex> lock(mutex_);
    available_.wait(lock, [this] { return closed_ || !samples_.empty(); });
    if (samples_.empty()) return false;
    bytes_ -= samples_.front().data.size();
    sample = std::move(samples_.front());
    samples_.pop_front();
    return true;
}

void RecordingQueue::close() {
    std::lock_guard<std::mutex> lock(mutex_);
    closed_ = true;
    available_.notify_all();
}

}
