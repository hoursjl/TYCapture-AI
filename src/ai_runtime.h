#pragma once
#include "ai_assets.h"
#include "candidate_cancel.h"
#include "third_party/onnxruntime_c_api.h"
#include <cmath>
#include <memory>
#include <vector>

namespace tycapture {
struct AiFailure { HRESULT hr; };
inline void ai_require(bool value) { if (!value) throw AiFailure{E_FAIL}; }
// A process-wide environment and bounded global pool; sessions never own private pools.
struct AiRuntime {
    HMODULE dll = nullptr; const OrtApi* api = nullptr;
    OrtEnv* env = nullptr; OrtSessionOptions* options = nullptr; OrtMemoryInfo* memory = nullptr;
    OrtThreadingOptions* threading = nullptr;
    AiRuntime() = default;
    AiRuntime(const AiRuntime&) = delete;
    ~AiRuntime() {
        if (api) {
            if (memory) api->ReleaseMemoryInfo(memory);
            if (options) api->ReleaseSessionOptions(options);
            if (env) api->ReleaseEnv(env);
            if (threading) api->ReleaseThreadingOptions(threading);
        }
        if (dll) FreeLibrary(dll);
    }
    void check(OrtStatus* status) {
        if (status) { api->ReleaseStatus(status); throw AiFailure{E_FAIL}; }
    }
    void open(const AiAssets& assets, int intra_op_threads = 4) {
        dll = LoadLibraryExW(assets.runtime_path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!dll) throw AiFailure{HRESULT_FROM_WIN32(GetLastError())};
        const auto get = reinterpret_cast<const OrtApiBase*(ORT_API_CALL*)()>(GetProcAddress(dll, "OrtGetApiBase"));
        ai_require(get != nullptr); api = get()->GetApi(ORT_API_VERSION); ai_require(api != nullptr);
        // Sessions in this environment share one bounded inference thread pool.
        check(api->CreateThreadingOptions(&threading));
        check(api->SetGlobalIntraOpNumThreads(threading, intra_op_threads));
        check(api->SetGlobalInterOpNumThreads(threading, 1));
        check(api->SetGlobalSpinControl(threading, 0));
        check(api->CreateEnvWithGlobalThreadPools(ORT_LOGGING_LEVEL_ERROR, "TYcapture-AI", threading, &env));
        check(api->CreateSessionOptions(&options));
        check(api->DisablePerSessionThreads(options));
        check(api->SetSessionExecutionMode(options, ORT_SEQUENTIAL));
        check(api->SetSessionGraphOptimizationLevel(options, ORT_ENABLE_ALL));
        // Repeated sources must release temporary buffers instead of growing a retained arena.
        check(api->DisableCpuMemArena(options)); check(api->DisableMemPattern(options));
        check(api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &memory));
    }
    void load_session(AiAssetView bytes, OrtSession** session) { check(api->CreateSessionFromArray(env, bytes.data, bytes.size, options, session)); }
};
struct AiValue {
    AiRuntime& rt; OrtValue* value = nullptr;
    explicit AiValue(AiRuntime& r) : rt(r) {}
    ~AiValue() { if (value) rt.api->ReleaseValue(value); }
    AiValue(const AiValue&) = delete;
    void tensor(float* data, size_t count, std::initializer_list<int64_t> shape) {
        rt.check(rt.api->CreateTensorWithDataAsOrtValue(rt.memory, data, count*sizeof(float), shape.begin(), shape.size(), ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &value));
    }
    float* data(const std::vector<int64_t>& expected) {
        int tensor = 0; rt.check(rt.api->IsTensor(value, &tensor)); ai_require(tensor != 0);
        OrtTensorTypeAndShapeInfo* info = nullptr; rt.check(rt.api->GetTensorTypeAndShape(value, &info));
        struct Release { AiRuntime& rt; OrtTensorTypeAndShapeInfo* info; ~Release() { rt.api->ReleaseTensorTypeAndShapeInfo(info); } } release{rt,info};
        ONNXTensorElementDataType type; size_t dims = 0, count = 0;
        rt.check(rt.api->GetTensorElementType(info, &type)); ai_require(type == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT);
        rt.check(rt.api->GetDimensionsCount(info, &dims)); ai_require(dims == expected.size());
        std::vector<int64_t> shape(dims); rt.check(rt.api->GetDimensions(info, shape.data(), dims)); ai_require(shape == expected);
        rt.check(rt.api->GetTensorShapeElementCount(info,&count));
        size_t wanted=1; for(auto d:expected) wanted*=static_cast<size_t>(d); ai_require(count==wanted);
        float* data=nullptr; rt.check(rt.api->GetTensorMutableData(value,reinterpret_cast<void**>(&data))); ai_require(data != nullptr);
        for(size_t i=0;i<count;++i) ai_require(std::isfinite(data[i]));
        return data;
    }
};
struct AiRun {
    AiRuntime& rt; CandidateCancellation& cancellation; OrtRunOptions* options = nullptr; bool registered = false;
    AiRun(AiRuntime& r, CandidateCancellation& c) : rt(r), cancellation(c) {
        rt.check(rt.api->CreateRunOptions(&options));
        try {
            cancellation.register_run([this] { if(auto status=rt.api->RunOptionsSetTerminate(options)) rt.api->ReleaseStatus(status); });
            registered = true;
        } catch (...) { rt.api->ReleaseRunOptions(options); options=nullptr; throw; }
    }
    ~AiRun() { if (registered) cancellation.unregister_run(); if(options) rt.api->ReleaseRunOptions(options); }
    AiRun(const AiRun&) = delete;
};

struct AiSession {
    AiRuntime& rt; OrtSession* value = nullptr;
    explicit AiSession(AiRuntime& runtime) : rt(runtime) {}
    ~AiSession() { if (value) rt.api->ReleaseSession(value); }
    AiSession(const AiSession&) = delete;
};
std::shared_ptr<AiRuntime> acquire_ai_runtime(const AiAssets&);
// Automatic SAM has a separate one-thread budget; manual inference keeps the main pool.
std::shared_ptr<AiRuntime> acquire_aux_ai_runtime(const AiAssets&);
}
