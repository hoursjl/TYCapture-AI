#include "agent_frame_worker.h"
#include <wrl/client.h>
#include <new>
#include <system_error>
#include <utility>

namespace tycapture {
namespace {
HRESULT encode_frame(const VideoFrame& frame, ImageFormat format, std::vector<unsigned char>& image) {
    Microsoft::WRL::ComPtr<IStream> stream;
    HRESULT hr = CreateStreamOnHGlobal(nullptr, TRUE, &stream);
    if (SUCCEEDED(hr)) hr = encode_image(frame, format, stream.Get());
    STATSTG stat{};
    if (SUCCEEDED(hr)) hr = stream->Stat(&stat, STATFLAG_NONAME);
    if (SUCCEEDED(hr) && stat.cbSize.QuadPart > 256ULL * 1024 * 1024) hr = E_OUTOFMEMORY;
    LARGE_INTEGER zero{};
    if (SUCCEEDED(hr)) hr = stream->Seek(zero, STREAM_SEEK_SET, nullptr);
    if (SUCCEEDED(hr)) {
        image.resize(static_cast<size_t>(stat.cbSize.QuadPart));
        ULONG read = 0;
        hr = stream->Read(image.data(), static_cast<ULONG>(image.size()), &read);
        if (SUCCEEDED(hr) && read != image.size()) hr = STG_E_READFAULT;
    }
    return hr;
}
}

AgentFrameWorker::AgentFrameWorker(Encode encode) : encode_(encode ? std::move(encode) : Encode(encode_frame)) {}
AgentFrameWorker::~AgentFrameWorker() { if (thread_.joinable()) thread_.join(); }

HRESULT AgentFrameWorker::start(VideoFrame frame, ImageFormat format, std::uint64_t session, std::wstring device_id,
                                HWND completion_window, UINT completion_message) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (outstanding_) return HRESULT_FROM_WIN32(ERROR_BUSY);
    outstanding_ = true;
    completed_ = false;
    try {
        thread_ = std::thread([this, frame = std::move(frame), format, session, device_id = std::move(device_id),completion_window,completion_message]() mutable {
            AgentFrameResult result{};
            result.width = frame.width; result.height = frame.height;
            result.sequence = frame.sequence; result.received_utc = frame.received_utc;
            result.session = session; result.device_id = std::move(device_id);
            result.hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            if (SUCCEEDED(result.hr)) {
                try { result.hr = encode_(frame, format, result.image); }
                catch (const std::bad_alloc&) { result.hr = E_OUTOFMEMORY; }
                catch (...) { result.hr = E_FAIL; }
                CoUninitialize();
            }
            {
                std::lock_guard<std::mutex> guard(mutex_);
                result_ = std::move(result);
                completed_ = true;
            }
            // The message owns no object pointer; a closed/replaced endpoint may ignore it.
            if (completion_window && completion_message) PostMessageW(completion_window,completion_message,0,0);
        });
    } catch (const std::system_error&) { outstanding_ = false; return E_FAIL; }
      catch (const std::bad_alloc&) { outstanding_ = false; return E_OUTOFMEMORY; }
    return S_OK;
}

bool AgentFrameWorker::poll(AgentFrameResult& result) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!completed_) return false;
        result = std::move(result_);
        completed_ = false;
    }
    thread_.join();
    std::lock_guard<std::mutex> lock(mutex_);
    outstanding_ = false;
    return true;
}
}
