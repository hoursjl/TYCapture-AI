#include "graph_events.h"

namespace tycapture {

bool classify_graph_event(long code, LONG_PTR param1, LONG_PTR param2, GraphFault& result) {
    GraphFault fault{};
    switch (code) {
    case EC_DEVICE_LOST:
        if (param2 != 0) return false;
        fault.kind = GraphFaultKind::DeviceLost;
        fault.reason = HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED);
        break;
    case EC_COMPLETE:
        fault.kind = GraphFaultKind::StreamEnded;
        fault.reason = HRESULT_FROM_WIN32(ERROR_HANDLE_EOF);
        break;
    case EC_ERRORABORT:
    case EC_STREAM_ERROR_STOPPED:
    case EC_ERROR_STILLPLAYING:
        fault.kind = GraphFaultKind::StreamError;
        fault.reason = static_cast<HRESULT>(param1);
        if (SUCCEEDED(fault.reason)) fault.reason = E_FAIL;
        break;
    default: return false;
    }
    result = fault;
    return true;
}

HRESULT read_graph_fault(IMediaEvent* events, GraphFault& result) {
    if (!events) return E_POINTER;
    for (int i = 0; i < 64; ++i) {
        long code = 0;
        LONG_PTR param1 = 0, param2 = 0;
        const HRESULT hr = events->GetEvent(&code, &param1, &param2, 0);
        if (hr == E_ABORT) return S_FALSE;
        if (FAILED(hr)) return hr;
        GraphFault fault{};
        const bool found = classify_graph_event(code, param1, param2, fault);
        const HRESULT freed = events->FreeEventParams(code, param1, param2);
        if (FAILED(freed)) return freed;
        if (found) { result = fault; return S_OK; }
    }
    return S_FALSE;
}

}
