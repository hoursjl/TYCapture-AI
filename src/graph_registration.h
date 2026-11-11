#pragma once
#include <windows.h>
#include <objbase.h>
#include <wrl/client.h>
#include <cwchar>

namespace tycapture {
class GraphRegistration {
public:
    ~GraphRegistration() { reset(); }
    GraphRegistration() = default;
    GraphRegistration(const GraphRegistration&) = delete;
    GraphRegistration& operator=(const GraphRegistration&) = delete;

    HRESULT register_graph(IUnknown* graph) {
        if (!graph) return E_POINTER;
        if (cookie_) return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
        Microsoft::WRL::ComPtr<IRunningObjectTable> table;
        Microsoft::WRL::ComPtr<IMoniker> moniker;
        HRESULT hr = GetRunningObjectTable(0, &table);
        wchar_t name[80]{};
        swprintf_s(name, L"FilterGraph %p pid %08x", static_cast<void*>(graph), GetCurrentProcessId());
        if (SUCCEEDED(hr)) hr = CreateItemMoniker(L"!", name, &moniker);
        if (SUCCEEDED(hr)) hr = table->Register(ROTFLAGS_REGISTRATIONKEEPSALIVE, graph, moniker.Get(), &cookie_);
        if (SUCCEEDED(hr)) table_ = table;
        return hr;
    }
    void reset() {
        if (table_ && cookie_) table_->Revoke(cookie_);
        cookie_ = 0;
        table_.Reset();
    }
private:
    Microsoft::WRL::ComPtr<IRunningObjectTable> table_;
    DWORD cookie_ = 0;
};
}
