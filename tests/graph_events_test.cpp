#include "graph_events.h"
#include <wrl/client.h>
#include <cassert>

using Microsoft::WRL::ComPtr;

int main() {
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    {
        tycapture::GraphFault fault{};
        assert(!tycapture::classify_graph_event(EC_DEVICE_LOST, 0, 1, fault));
        assert(tycapture::classify_graph_event(EC_DEVICE_LOST, 0, 0, fault));
        assert(fault.kind == tycapture::GraphFaultKind::DeviceLost && fault.reason == HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED));
        assert(tycapture::classify_graph_event(EC_STREAM_ERROR_STOPPED, E_ACCESSDENIED, 0, fault));
        assert(fault.kind == tycapture::GraphFaultKind::StreamError && fault.reason == E_ACCESSDENIED);
        assert(tycapture::classify_graph_event(EC_ERROR_STILLPLAYING, E_FAIL, 0, fault));
        assert(fault.kind == tycapture::GraphFaultKind::StreamError && fault.reason == E_FAIL);
        assert(tycapture::classify_graph_event(EC_COMPLETE, S_OK, 0, fault));
        assert(fault.kind == tycapture::GraphFaultKind::StreamEnded);

        ComPtr<IGraphBuilder> graph;
        assert(SUCCEEDED(CoCreateInstance(CLSID_FilterGraph, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&graph))));
        ComPtr<IMediaEvent> events;
        ComPtr<IMediaEventSink> sink;
        assert(SUCCEEDED(graph.As(&events)) && SUCCEEDED(graph.As(&sink)));
        assert(tycapture::read_graph_fault(events.Get(), fault) == S_FALSE);
        assert(SUCCEEDED(sink->Notify(EC_ERRORABORT, E_ACCESSDENIED, 0)));
        assert(tycapture::read_graph_fault(events.Get(), fault) == S_OK);
        assert(fault.kind == tycapture::GraphFaultKind::StreamError && fault.reason == E_ACCESSDENIED);
        assert(tycapture::read_graph_fault(events.Get(), fault) == S_FALSE);
    }
    CoUninitialize();
}
