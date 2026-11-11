#include "graph_registration.h"
#include <windows.h>
#include <dshow.h>
#include <wrl/client.h>
#include <cassert>
#include <string>

int main() {
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    {
        Microsoft::WRL::ComPtr<IGraphBuilder> graph;
        assert(SUCCEEDED(CoCreateInstance(CLSID_FilterGraph, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&graph))));
        tycapture::GraphRegistration registration;
        assert(registration.register_graph(nullptr) == E_POINTER);
        assert(SUCCEEDED(registration.register_graph(graph.Get())));
        Microsoft::WRL::ComPtr<IRunningObjectTable> rot;
        Microsoft::WRL::ComPtr<IEnumMoniker> list;
        assert(SUCCEEDED(GetRunningObjectTable(0, &rot)));
        assert(SUCCEEDED(rot->EnumRunning(&list)));
        bool found = false;
        Microsoft::WRL::ComPtr<IMoniker> moniker;
        while (list->Next(1, &moniker, nullptr) == S_OK) {
            Microsoft::WRL::ComPtr<IBindCtx> context;
            assert(SUCCEEDED(CreateBindCtx(0, &context)));
            LPOLESTR display = nullptr;
            if (SUCCEEDED(moniker->GetDisplayName(context.Get(), nullptr, &display))) {
                wchar_t expected[32]{}; swprintf_s(expected, L"pid %08x", GetCurrentProcessId());
                if (wcsstr(display, L"FilterGraph ") && wcsstr(display, expected)) {
                    Microsoft::WRL::ComPtr<IUnknown> object;
                    found = SUCCEEDED(rot->GetObject(moniker.Get(), &object));
                }
                CoTaskMemFree(display);
            }
            if (found) break;
            moniker.Reset();
        }
        assert(found);
        registration.reset();
        assert(rot->IsRunning(moniker.Get()) == S_FALSE);
    }
    CoUninitialize();
}
