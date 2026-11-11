#include "split_frame_assembler.h"
#include <cassert>

int main() {
    tycapture::SplitFrameAssembler assembler;
    tycapture::VideoFrame first{}, second{}, output{};
    first.width = second.width = 1; first.height = second.height = 1;
    first.stride = second.stride = 4;
    first.pixels = {1, 2, 3, 0}; second.pixels = {4, 5, 6, 0};
    first.sequence = 4; second.sequence = 7;
    first.received_tick = 100; second.received_tick = 110;
    first.received_utc = 1000; second.received_utc = 1100;
    assert(assembler.start(0, 2, 4, 2) == E_INVALIDARG);
    assert(SUCCEEDED(assembler.start(11, 2, 4, 2)));
    assert(assembler.compose({&first, &second}, 10, 120, 100, 0, output) == HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
    assert(SUCCEEDED(assembler.compose({&first, &second}, 11, 120, 100, 0, output)));
    assert(output.sequence == 1 && output.received_tick == 100 && output.received_utc == 1000);
    assert(assembler.compose({&first, &second}, 11, 120, 100, 1, output) == E_PENDING);
    second.sequence++; second.received_tick = 120; second.received_utc = 1200;
    assert(SUCCEEDED(assembler.compose({&first, &second}, 11, 125, 100, 1, output)) && output.sequence == 2);
    assert(assembler.compose({&first, &second}, 11, 250, 100, 0, output) == HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    first.sequence = 3;
    assert(assembler.compose({&first, &second}, 11, 125, 100, 0, output) == HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
    assembler.stop();
    assert(assembler.compose({&first, &second}, 11, 125, 100, 0, output) == VFW_E_NOT_CONNECTED);
    assert(SUCCEEDED(assembler.start(12, 4, 4, 4)));
    first.sequence = 4;
    assert(SUCCEEDED(assembler.compose({&first, nullptr, nullptr, &second}, 12, 125, 100, 0, output)) && output.sequence == 1);
    assert(assembler.compose({&first, &second, nullptr, &second}, 12, 125, 100, 0, output) == HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
    assert(assembler.compose({nullptr, nullptr, nullptr, nullptr}, 12, 125, 100, 0, output) == HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
    assembler.stop();
    assert(SUCCEEDED(assembler.start(13, 4, 4, 4)));
    assert(assembler.compose({nullptr, nullptr, nullptr, nullptr}, 13, 125, 100, 0, output) == HRESULT_FROM_WIN32(ERROR_NO_DATA));
}
