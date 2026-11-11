#include "agent_frame_worker.h"
#include <windows.h>
#include <algorithm>
#include <cassert>

int main() {
    HANDLE gate = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE entered = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    assert(gate && entered);
    {
        tycapture::AgentFrameWorker worker([&](const tycapture::VideoFrame&, tycapture::ImageFormat, std::vector<unsigned char>& result) {
            SetEvent(entered);
            if (WaitForSingleObject(gate, 5000) != WAIT_OBJECT_0) return E_FAIL;
            result = {1, 2, 3};
            return S_OK;
        });
        tycapture::VideoFrame frame{}; frame.width = 2; frame.height = 3; frame.sequence = 7; frame.received_utc = 123;
        assert(SUCCEEDED(worker.start(frame, tycapture::ImageFormat::Png, 42, L"device")));
        assert(WaitForSingleObject(entered, 2000) == WAIT_OBJECT_0);
        assert(worker.start(frame, tycapture::ImageFormat::Png, 42, L"device") == HRESULT_FROM_WIN32(ERROR_BUSY));
        tycapture::AgentFrameResult result{};
        assert(!worker.poll(result));
        SetEvent(gate);
        const auto deadline = GetTickCount64() + 5000;
        bool completed = false;
        while (!completed && GetTickCount64() < deadline) { completed = worker.poll(result); if (!completed) Sleep(5); }
        assert(completed && result.hr == S_OK && result.session == 42 && result.device_id == L"device");
        assert(result.width == 2 && result.height == 3 && result.sequence == 7 && result.received_utc == 123);
        assert(result.image == std::vector<unsigned char>({1, 2, 3}));
    }
    {
        tycapture::AgentFrameWorker worker;
        tycapture::VideoFrame frame{}; frame.width = 2; frame.height = 2; frame.stride = 8;
        frame.pixels.assign(16, 128);
        assert(SUCCEEDED(worker.start(std::move(frame), tycapture::ImageFormat::Png, 1, L"device")));
        tycapture::AgentFrameResult result{};
        const auto deadline = GetTickCount64() + 5000;
        bool completed = false;
        while (!completed && GetTickCount64() < deadline) { completed = worker.poll(result); if (!completed) Sleep(5); }
        assert(completed && SUCCEEDED(result.hr) && result.image.size() > 8);
        const unsigned char signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
        assert(std::equal(signature, signature + 8, result.image.begin()));
    }
    CloseHandle(entered); CloseHandle(gate);
}
