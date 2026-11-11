#include "recording_queue.h"
#include <cassert>
#include <future>

int main() {
    tycapture::RecordingQueue queue(2, 6);
    assert(queue.set_limits(2, 6));
    assert(queue.push(tycapture::RecordingStream::Video, 100, {1, 2, 3}) == tycapture::QueueResult::Accepted);
    assert(!queue.set_limits(10, 100));
    assert(queue.push(tycapture::RecordingStream::Audio, 200, {4, 5, 6}) == tycapture::QueueResult::Accepted);
    assert(queue.push(tycapture::RecordingStream::Video, 300, {7}) == tycapture::QueueResult::Full);
    tycapture::RecordingSample sample;
    assert(queue.pop(sample));
    assert(sample.stream == tycapture::RecordingStream::Video && sample.timestamp == 100 && sample.data == std::vector<unsigned char>({1, 2, 3}));
    assert(queue.push(tycapture::RecordingStream::Video, 300, {7, 8, 9, 10}) == tycapture::QueueResult::Full);
    assert(queue.push(tycapture::RecordingStream::Video, 300, {7, 8}) == tycapture::QueueResult::Accepted);
    queue.close();
    assert(!queue.set_limits(10, 100));
    assert(queue.push(tycapture::RecordingStream::Video, 400, {1}) == tycapture::QueueResult::Closed);
    assert(queue.pop(sample) && sample.stream == tycapture::RecordingStream::Audio && sample.timestamp == 200);
    assert(queue.pop(sample) && sample.stream == tycapture::RecordingStream::Video && sample.timestamp == 300);
    assert(!queue.pop(sample));

    tycapture::RecordingQueue waiting(1, 4);
    auto result = std::async(std::launch::async, [&waiting] { tycapture::RecordingSample item; return waiting.pop(item); });
    waiting.close();
    assert(result.wait_for(std::chrono::seconds(2)) == std::future_status::ready);
    assert(!result.get());

    tycapture::RecordingQueue raw(1, 4);
    unsigned char bytes[] = {1, 2, 3, 4};
    assert(raw.push(tycapture::RecordingStream::Video, 10, nullptr, 4) == tycapture::QueueResult::Invalid);
    assert(raw.push(tycapture::RecordingStream::Video, 10, bytes, sizeof(bytes)) == tycapture::QueueResult::Accepted);
    bytes[0] = 9;
    assert(raw.pop(sample) && sample.data[0] == 1 && sample.data.size() == sizeof(bytes));
    raw.close();
}
