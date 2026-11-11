#pragma once

#include <windows.h>
#include <dshow.h>
#include <evcode.h>

namespace tycapture {

enum class GraphFaultKind { DeviceLost, StreamEnded, StreamError, MonitorError };

struct GraphFault {
    GraphFaultKind kind = GraphFaultKind::StreamError;
    HRESULT reason = E_FAIL;
    bool during_recording = false;
};

bool classify_graph_event(long code, LONG_PTR param1, LONG_PTR param2, GraphFault& result);
HRESULT read_graph_fault(IMediaEvent* events, GraphFault& result);

}
