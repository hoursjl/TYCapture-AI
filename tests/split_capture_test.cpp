#include "split_capture.h"
#include <cassert>

int main() {
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    HWND host = CreateWindowW(L"STATIC", L"", WS_OVERLAPPED, 0, 0, 64, 64, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    assert(host);
    tycapture::SplitCapture capture;
    tycapture::VideoFrame output;
    assert(capture.get_frame(1, 2000, 0, output) == VFW_E_NOT_CONNECTED);
    assert(capture.refresh(1, 2000) == VFW_E_NOT_CONNECTED);
    assert(capture.start({L"a", L"a"}, 2, 640, 480, host) == E_INVALIDARG);
    assert(capture.start({L"", L""}, 2, 640, 480, host) == E_INVALIDARG);
    assert(capture.start({L"a"}, 2, 640, 480, host) == E_INVALIDARG);
    assert(capture.start({L"a"}, 1, 0, 480, host) == E_INVALIDARG);
    assert(capture.start({L"a"}, 1, 640, 480, nullptr) == E_INVALIDARG);
    assert(capture.start({L"TYcapture-AI-nonexistent-device"}, 1, 640, 480, host) == HRESULT_FROM_WIN32(ERROR_NOT_FOUND));
    tycapture::SplitSlotStatus status{};
    assert(!capture.slot_status(0, status));
    assert(!capture.running() && capture.session_id() == 0);
    capture.stop();
    DestroyWindow(host);
    CoUninitialize();
}
