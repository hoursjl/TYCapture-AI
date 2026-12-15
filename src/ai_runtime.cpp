#include "ai_runtime.h"
#include <mutex>
namespace tycapture {
std::shared_ptr<AiRuntime> acquire_ai_runtime(const AiAssets& assets) {
    static std::mutex mutex;
    static std::shared_ptr<AiRuntime> runtime;
    std::lock_guard<std::mutex> lock(mutex);
    if (!runtime) {
        auto created = std::make_shared<AiRuntime>();
        created->open(assets);
        runtime = std::move(created);
    }
    return runtime;
}
std::shared_ptr<AiRuntime> acquire_aux_ai_runtime(const AiAssets& assets) {
    static std::mutex mutex;
    static std::shared_ptr<AiRuntime> runtime;
    std::lock_guard<std::mutex> lock(mutex);
    if(!runtime){auto created=std::make_shared<AiRuntime>();created->open(assets,1);runtime=std::move(created);}
    return runtime;
}
}
