#include "still_event_queue.h"
#include <cassert>

int main() {
    tycapture::StillEventQueue queue(2, 5);
    tycapture::CapturedFrame frame;
    assert(queue.pop(frame) == HRESULT_FROM_WIN32(ERROR_NO_DATA));
    const unsigned char first[] = {1, 2, 3}, second[] = {4, 5}, third[] = {6};
    assert(queue.push(first, sizeof(first), 10, 20) == S_OK);
    assert(queue.push(second, sizeof(second), 11, 21) == S_OK);
    assert(queue.push(third, sizeof(third), 12, 22) == HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER));
    assert(queue.pop(frame) == S_OK && frame.sequence == 1 && frame.received_tick == 10 && frame.received_utc == 20 && frame.pixels[0] == 1);
    assert(queue.pop(frame) == S_OK && frame.sequence == 2 && frame.pixels[0] == 4);
    assert(queue.pop(frame) == HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER));
    queue.clear();
    assert(queue.pop(frame) == HRESULT_FROM_WIN32(ERROR_NO_DATA));
    assert(queue.push(third, sizeof(third), 13, 23) == S_OK);
    assert(queue.pop(frame) == S_OK && frame.sequence == 3 && frame.pixels[0] == 6);
    assert(queue.push(nullptr, 1, 0, 0) == E_INVALIDARG);
}
