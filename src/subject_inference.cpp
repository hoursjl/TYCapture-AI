#include "subject_inference.h"
#include "subject_mask.h"
#include "ai_assets.h"
#include "ai_runtime.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <memory>
#include <stdexcept>
#include <thread>

namespace tycapture {
namespace {
constexpr HRESULT kCancelled = HRESULT_FROM_WIN32(ERROR_CANCELLED);
using Failure = AiFailure;
void require(bool value) { if (!value) throw Failure{E_FAIL}; }
CandidateCancelled serialize_external_cancelled(const CandidateCancelled& predicate, const std::shared_ptr<CandidateJobControl>& job) {
    if (!predicate) return {};
    struct State {
        std::mutex mutex;
        CandidateCancelled predicate;
        explicit State(const CandidateCancelled& value) : predicate(value) {}
    };
    const auto state = std::make_shared<State>(predicate);
    return [state, job] {
        bool stop = false; HRESULT failure = S_OK;
        {
            // Only caller code runs under this lock; native/job locks are acquired afterward.
            std::lock_guard<std::mutex> lock(state->mutex);
            try { stop = state->predicate(); }
            catch (const std::bad_alloc&) { failure = E_OUTOFMEMORY; }
            catch (...) { failure = E_FAIL; }
        }
        if (FAILED(failure)) { job->cancellation.cancel(failure); return true; }
        return stop;
    };
}
struct Deadline {
    std::mutex mutex; std::condition_variable wake; bool done = false; std::thread thread;
    Deadline(const std::shared_ptr<CandidateJobControl>& job, CandidateCancelled cancelled) {
        thread = std::thread([this, job, cancelled] {
            const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(20);
            std::unique_lock<std::mutex> lock(mutex);
            while (!done) {
                if (std::chrono::steady_clock::now() >= end) { job->cancellation.cancel(HRESULT_FROM_WIN32(ERROR_TIMEOUT)); return; }
                bool stop = false;
                try { stop = cancelled && cancelled(); } catch (...) { stop = true; }
                if (stop) { job->cancellation.cancel(); return; }
                wake.wait_until(lock, (std::min)(end, std::chrono::steady_clock::now()+std::chrono::milliseconds(5)), [this] { return done; });
            }
        });
    }
    ~Deadline() { { std::lock_guard<std::mutex> lock(mutex); done = true; } wake.notify_one(); thread.join(); }
};
using Runtime = AiRuntime;
using Value = AiValue;
using Run = AiRun;
void verify_session(Runtime& rt, OrtSession* session, bool encoder) {
    const std::vector<const char*> inputs = encoder ? std::vector<const char*>{"input_image"} :
        std::vector<const char*>{"image_embeddings","point_coords","point_labels","mask_input","has_mask_input","orig_im_size"};
    const std::vector<std::vector<int64_t>> shapes = encoder ? std::vector<std::vector<int64_t>>{{-1,-1,3}} :
        std::vector<std::vector<int64_t>>{{1,256,64,64},{1,-1,2},{1,-1},{1,1,256,256},{1},{2}};
    const std::vector<const char*> outputs = encoder ? std::vector<const char*>{"image_embeddings"} : std::vector<const char*>{"masks","iou_predictions","low_res_masks"};
    const std::vector<std::vector<int64_t>> outshapes = encoder ? std::vector<std::vector<int64_t>>{{1,256,64,64}} : std::vector<std::vector<int64_t>>{{-1,-1,-1,-1},{-1,4},{-1,-1,-1,-1}};
    OrtAllocator* allocator=nullptr; rt.check(rt.api->GetAllocatorWithDefaultOptions(&allocator));
    for(int output=0;output<2;++output) {
        const auto& names=output?outputs:inputs; const auto& wanted=output?outshapes:shapes;
        size_t count=0;rt.check(output?rt.api->SessionGetOutputCount(session,&count):rt.api->SessionGetInputCount(session,&count)); require(count==names.size());
        for(size_t i=0;i<count;++i){
            char* name=nullptr; rt.check(output?rt.api->SessionGetOutputName(session,i,allocator,&name):rt.api->SessionGetInputName(session,i,allocator,&name));
            const bool match=name && std::string(name)==names[i]; allocator->Free(allocator,name);require(match);
            OrtTypeInfo* info=nullptr;rt.check(output?rt.api->SessionGetOutputTypeInfo(session,i,&info):rt.api->SessionGetInputTypeInfo(session,i,&info));
            struct Release{Runtime& rt;OrtTypeInfo* p;~Release(){rt.api->ReleaseTypeInfo(p);}} release{rt,info};
            const OrtTensorTypeAndShapeInfo* tensor=nullptr;rt.check(rt.api->CastTypeInfoToTensorInfo(info,&tensor)); require(tensor!=nullptr);
            ONNXTensorElementDataType type; size_t dims=0;rt.check(rt.api->GetTensorElementType(tensor,&type));require(type==ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT);
            rt.check(rt.api->GetDimensionsCount(tensor,&dims));require(dims==wanted[i].size());std::vector<int64_t> shape(dims);rt.check(rt.api->GetDimensions(tensor,shape.data(),dims));require(shape==wanted[i]);
        }
    }
}
void check_cancel(const std::shared_ptr<CandidateJobControl>& job,const CandidateCancelled& cancelled) {
    if(cancelled && cancelled()) job->cancellation.cancel();
    if(FAILED(job->cancellation.status())) throw Failure{job->cancellation.status()};
}
}
bool valid_subject_candidate_input(const CandidateInput& input) {
    if (!input.frame || input.regions.empty() || input.regions.size() > 4) return false;
    const auto& f = *input.frame;
    if (f.width <= 0 || f.height <= 0 || f.width > 16384 || f.height > 16384 ||
        f.stride <= 0 || static_cast<std::uint64_t>(f.width) * 3 > static_cast<std::uint64_t>(f.stride)) return false;
    const auto bytes = static_cast<std::uint64_t>(f.stride) * f.height;
    if (bytes > 256ULL * 1024 * 1024 || bytes > f.pixels.size()) return false;
    for (const auto& s : input.regions) {
        const auto& r = s.roi;
        if (s.frame_width != f.width || s.frame_height != f.height || r.left < 0 || r.top < 0 ||
            r.right > f.width || r.bottom > f.height || r.right <= r.left || r.bottom <= r.top) return false;
    }
    return true;
}

HRESULT prepare_subject_pixels(const VideoFrame& frame, const FocusTargetSnapshot& source, SubjectPixels& output, const CandidateCancelled& cancelled) {
    output = {};
    const auto& r = source.roi;
    if (frame.width <= 0 || frame.height <= 0 || frame.width > 16384 || frame.height > 16384 ||
        frame.stride <= 0 || static_cast<std::uint64_t>(frame.width)*3 > static_cast<std::uint64_t>(frame.stride) ||
        static_cast<std::uint64_t>(frame.stride)*frame.height > 256ULL*1024*1024 ||
        static_cast<std::uint64_t>(frame.stride)*frame.height > frame.pixels.size() ||
        r.left < 0 || r.top < 0 || r.right > frame.width || r.bottom > frame.height || r.right <= r.left || r.bottom <= r.top) return E_INVALIDARG;
    const int sw = r.right-r.left, sh = r.bottom-r.top;
    const double scale = 1024.0/(std::max)(sw,sh), analysis = 512.0/(std::max)(sw,sh);
    output.width = (std::max)(1,static_cast<int>(sw*scale+.5)); output.height = (std::max)(1,static_cast<int>(sh*scale+.5));
    output.analysis_width = (std::max)(1,static_cast<int>(sw*analysis+.5)); output.analysis_height = (std::max)(1,static_cast<int>(sh*analysis+.5));
    struct Filter { int first = 0; std::vector<int> weights; };
    // Widen the triangle during reduction; quantize each RGB pass to eight bits.
    const auto filters = [](int from, int to) {
        std::vector<Filter> result(static_cast<size_t>(to));
        const double ratio = static_cast<double>(from)/to, support = (std::max)(1.,ratio);
        for (int i=0;i<to;++i) {
            const double center=(i+.5)*ratio;
            auto& filter=result[i]; filter.first=(std::max)(0,static_cast<int>(center-support+.5));
            const int end=(std::min)(from,static_cast<int>(center+support+.5));
            std::vector<double> weights; double total=0;
            for (int j=filter.first;j<end;++j) { const double value=(std::max)(0.,1-std::abs((j-center+.5)/support)); weights.push_back(value); total+=value; }
            for (const auto weight:weights) filter.weights.push_back(static_cast<int>(weight/total*(1<<22)+.5));
        }
        return result;
    };
    const auto horizontal=filters(sw,output.width), vertical=filters(sh,output.height);
    std::vector<unsigned char> intermediate(static_cast<size_t>(output.width)*sh*3);
    for (int y=0;y<sh;++y) {
        if (cancelled&&cancelled()) { output={};return kCancelled; }
        const int row=frame.bottom_up?frame.height-1-(r.top+y):r.top+y;
        for (int x=0;x<output.width;++x) for (int c=0;c<3;++c) {
            const auto& filter=horizontal[x]; int sum=1<<21;
            for (size_t i=0;i<filter.weights.size();++i) sum+=frame.pixels[static_cast<size_t>(row)*frame.stride+(r.left+filter.first+i)*3+2-c]*filter.weights[i];
            intermediate[(static_cast<size_t>(y)*output.width+x)*3+c]=static_cast<unsigned char>((std::clamp)(sum>>22,0,255));
        }
    }
    output.rgb.resize(static_cast<size_t>(output.width)*output.height*3);
    for (int y=0;y<output.height;++y) {
        if (cancelled&&cancelled()) { output={};return kCancelled; }
        const auto& filter=vertical[y];
        for (int x=0;x<output.width;++x) for (int c=0;c<3;++c) {
            int sum=1<<21;
            for (size_t i=0;i<filter.weights.size();++i) sum+=intermediate[((filter.first+i)*output.width+x)*3+c]*filter.weights[i];
            output.rgb[(static_cast<size_t>(y)*output.width+x)*3+c]=static_cast<float>((std::clamp)(sum>>22,0,255));
        }
    }
    return S_OK;
}
std::array<float,4> subject_grid_point(const SubjectPixels& pixels,unsigned point) {
    return {pixels.width*(2*(point%3)+1)/6.f,pixels.height*(2*(point/3)+1)/6.f,0,0};
}
struct SubjectInference::Impl {
    bool auxiliary=false;
    std::shared_ptr<AiRuntime> runtime;
    std::unique_ptr<AiSession> encoder,decoder;
};
SubjectInference::SubjectInference(bool auxiliary):impl_(std::make_unique<Impl>()){impl_->auxiliary=auxiliary;}
SubjectInference::~SubjectInference()=default;
CandidateResult infer_subject_candidates(const CandidateInput& input,const CandidateCancelled& cancelled) {
    try { SubjectInference inference;return inference.infer(input,cancelled); }
    catch(const std::bad_alloc&) {CandidateResult r;r.hr=E_OUTOFMEMORY;return r;}
    catch(...) {CandidateResult r;r.hr=E_FAIL;return r;}
}
CandidateResult SubjectInference::infer(const CandidateInput& input,const CandidateCancelled& cancelled,unsigned max_candidates) {
    CandidateResult result;result.generation=input.generation;
    if (!valid_subject_candidate_input(input)) { result.hr=E_INVALIDARG; return result; }
    auto job=input.job?input.job:std::make_shared<CandidateJobControl>();
    job->total_regions.store(static_cast<unsigned>(input.regions.size())); job->completed_regions.store(0);
    const auto external = serialize_external_cancelled(cancelled,job);
    Deadline deadline(job,external);
    const CandidateCancelled stop=[&]{return FAILED(job->cancellation.status())||(external&&external());};
    try {
        check_cancel(job,external); AiAssets assets;const auto loaded=load_ai_assets(assets);if(FAILED(loaded))throw Failure{loaded};
        check_cancel(job,external);
        if(!impl_->runtime) {
            auto runtime=impl_->auxiliary?acquire_aux_ai_runtime(assets):acquire_ai_runtime(assets);auto encoder=std::make_unique<AiSession>(*runtime),decoder=std::make_unique<AiSession>(*runtime);
            runtime->load_session(assets.encoder,&encoder->value);check_cancel(job,external);verify_session(*runtime,encoder->value,true);
            runtime->load_session(assets.decoder,&decoder->value);check_cancel(job,external);verify_session(*runtime,decoder->value,false);
            impl_->runtime=std::move(runtime);impl_->encoder=std::move(encoder);impl_->decoder=std::move(decoder);
        }
        Runtime& rt=*impl_->runtime;auto& encoder=*impl_->encoder;auto& decoder=*impl_->decoder;

        std::vector<SubjectProposal> proposals;proposals.reserve(input.regions.size()*36);
        for(const auto& source:input.regions){
            check_cancel(job,external);SubjectPixels pixels;auto hr=prepare_subject_pixels(*input.frame,source,pixels,stop);if(FAILED(hr))throw Failure{hr};
            Value image(rt),embedding(rt);image.tensor(pixels.rgb.data(),pixels.rgb.size(),{pixels.height,pixels.width,3});
            {Run run(rt,job->cancellation);check_cancel(job,external);const char* in="input_image";const char* out="image_embeddings";rt.check(rt.api->Run(encoder.value,run.options,&in,&image.value,1,&out,1,&embedding.value));}
            check_cancel(job,external);embedding.data({1,256,64,64});pixels.rgb.clear();pixels.rgb.shrink_to_fit();
            std::vector<float> zero(256*256);float labels[]={1,-1},hasmask=0,size[]={static_cast<float>(pixels.analysis_height),static_cast<float>(pixels.analysis_width)};
            for(unsigned point=0;point<9;++point){
                check_cancel(job,external);auto coords=subject_grid_point(pixels,point);
                Value points(rt),label(rt),mask(rt),has(rt),original(rt),masks(rt),quality(rt);
                points.tensor(coords.data(),4,{1,2,2});label.tensor(labels,2,{1,2});mask.tensor(zero.data(),zero.size(),{1,1,256,256});has.tensor(&hasmask,1,{1});original.tensor(size,2,{2});
                const char* names[]={"image_embeddings","point_coords","point_labels","mask_input","has_mask_input","orig_im_size"};
                const OrtValue* inputs[]={embedding.value,points.value,label.value,mask.value,has.value,original.value};const char* outputs[]={"masks","iou_predictions"};OrtValue* values[]={nullptr,nullptr};
                {Run run(rt,job->cancellation);check_cancel(job,external);const auto status=rt.api->Run(decoder.value,run.options,names,inputs,6,outputs,2,values);masks.value=values[0];quality.value=values[1];rt.check(status);}
                check_cancel(job,external);const auto data=masks.data({1,4,pixels.analysis_height,pixels.analysis_width});const auto scores=quality.data({1,4});const size_t count=static_cast<size_t>(pixels.analysis_width)*pixels.analysis_height;
                for(int i=0;i<4;++i){SubjectRegion region;hr=make_subject_region({pixels.analysis_width,pixels.analysis_height,data+count*i,count,scores[i]},region,stop);if(FAILED(hr))throw Failure{hr};if(!region.mask.empty())proposals.push_back({source,std::move(region)});}
            }
            job->completed_regions.fetch_add(1);
        }
        check_cancel(job,external);result.hr=rank_subject_regions(proposals,result.candidates,stop,max_candidates);check_cancel(job,external);
    }catch(const Failure& failure){result.hr=FAILED(job->cancellation.status())?job->cancellation.status():failure.hr;}
     catch(const std::bad_alloc&){result.hr=E_OUTOFMEMORY;}catch(...){result.hr=E_FAIL;}
    if(FAILED(result.hr))result.candidates.clear();return result;
}
}





