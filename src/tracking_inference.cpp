// NanoTrack V3 algorithm adaptation; see assets/ai/NanoTrack-NOTICE.txt (Apache-2.0).
// Base tracker attribution: Copyright (c) SenseTime. All Rights Reserved.
#include "tracking_inference.h"
#include "ai_assets.h"
#include "ai_runtime.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

namespace tycapture {
namespace {
using tracking_detail::Motion;
void check_cancel(CandidateCancellation& cancellation) {
    if (FAILED(cancellation.status())) throw AiFailure{cancellation.status()};
}
bool valid_pixels(const VideoFrame& f) {
    return f.width > 0 && f.height > 0 && f.width <= 16384 && f.height <= 16384 &&
        f.stride > 0 && static_cast<std::uint64_t>(f.width)*3 <= static_cast<std::uint64_t>(f.stride) &&
        static_cast<std::uint64_t>(f.stride)*f.height <= 256ULL*1024*1024 &&
        static_cast<std::uint64_t>(f.stride)*f.height <= f.pixels.size();
}
bool valid_rect(const RECT& r, const VideoFrame& f) {
    return r.left >= 0 && r.top >= 0 && r.right <= f.width && r.bottom <= f.height && r.right > r.left && r.bottom > r.top;
}
bool finite_motion(const Motion& m) {
    return std::isfinite(m.cx) && std::isfinite(m.cy) && std::isfinite(m.width) && std::isfinite(m.height) && m.width > 0 && m.height > 0;
}
unsigned char pixel(const VideoFrame& f, int x, int y, int c) {
    const int row = f.bottom_up ? f.height-1-y : y;
    return f.pixels[static_cast<size_t>(row)*f.stride+static_cast<size_t>(x)*3+c];
}
bool matches(const VideoFrame& f, const TrackingBinding& b) {
    if (!valid_pixels(f) || f.width != b.frame_width || f.height != b.frame_height ||
        f.source_canvas_width != f.width || f.source_canvas_height != f.height ||
        !f.sequence || !f.source_count || f.source_count > f.sources.size() ||
        !valid_rect(b.source_image_rect, f) || b.source_width <= 0 || b.source_height <= 0) return false;
    const int index = b.split ? b.slot : 0;
    if ((b.split && (b.slot < 0 || index >= static_cast<int>(f.source_count))) ||
        (!b.split && (b.slot != -1 || f.source_count != 1))) return false;
    const auto& s = f.sources[index];
    return s.sequence && s.session == b.source_session && s.session && !s.source_id.empty() &&
        s.slot == b.slot && s.source_id == b.source_id && s.view_revision == b.source_view_revision &&
        s.width == b.source_width && s.height == b.source_height && EqualRect(&s.image_rect,&b.source_image_rect) &&
        (b.split || (s.sequence == f.sequence && s.received_tick == f.received_tick && s.received_utc == f.received_utc));
}
Motion initial_motion(const RECT& r) {
    return {r.left+(r.right-r.left-1)/2.,r.top+(r.bottom-r.top-1)/2.,double(r.right-r.left),double(r.bottom-r.top)};
}
double context_size(const Motion& m) {
    const double pad=.5*(m.width+m.height);
    return std::sqrt((m.width+pad)*(m.height+pad));
}
struct Descriptor { std::array<double,32*32> values{}; double deviation=0; };
Descriptor descriptor(const VideoFrame& f, const RECT& r, CandidateCancellation& cancellation) {
    Descriptor result;double mean=0;
    // Area integration prevents high-frequency display pixels aliasing into the descriptor.
    for(int y=0;y<32;++y) {
        check_cancel(cancellation);
        const double top=r.top+y*(r.bottom-r.top)/32.,bottom=r.top+(y+1)*(r.bottom-r.top)/32.;
        for(int x=0;x<32;++x) {
            const double left=r.left+x*(r.right-r.left)/32.,right=r.left+(x+1)*(r.right-r.left)/32.;
            double sum=0;
            for(int iy=static_cast<int>(std::floor(top));iy<static_cast<int>(std::ceil(bottom));++iy) {
                check_cancel(cancellation);
                const double wy=(std::min)(bottom,double(iy+1))-(std::max)(top,double(iy));
                for(int ix=static_cast<int>(std::floor(left));ix<static_cast<int>(std::ceil(right));++ix) {
                    const double wx=(std::min)(right,double(ix+1))-(std::max)(left,double(ix));
                    sum+=wx*wy*(.114*pixel(f,ix,iy,0)+.587*pixel(f,ix,iy,1)+.299*pixel(f,ix,iy,2));
                }
            }
            const double gray=sum/((right-left)*(bottom-top));
            result.values[y*32+x]=gray;mean+=gray;
        }
    }
    mean/=result.values.size();double sum=0;
    for(auto& value:result.values){value-=mean;sum+=value*value;}
    result.deviation=std::sqrt(sum/result.values.size());return result;
}
double correlation(const Descriptor& a,const Descriptor& b) {
    if(a.deviation<=0 || b.deviation<=0)return 0;
    double sum=0;for(size_t i=0;i<a.values.size();++i)sum+=a.values[i]*b.values[i];
    return (std::clamp)(sum/(a.values.size()*a.deviation*b.deviation),-1.,1.);
}
struct StationaryPixels {
    std::array<double,16*16*3> values{};
    double mean=0,deviation=0,texture=0;
};
StationaryPixels stationary_pixels(const VideoFrame& f,const RECT& r,CandidateCancellation& cancellation) {
    StationaryPixels result;
    // Spatial cell averages bound work independently of the source resolution.
    for(int y=0;y<16;++y){check_cancel(cancellation);for(int x=0;x<16;++x)for(int c=0;c<3;++c){
        double sum=0;
        for(int sy=0;sy<4;++sy)for(int sx=0;sx<4;++sx){
            const int px=r.left+static_cast<int>((std::int64_t(r.right-r.left)*(8*x+2*sx+1))/128);
            const int py=r.top+static_cast<int>((std::int64_t(r.bottom-r.top)*(8*y+2*sy+1))/128);
            sum+=pixel(f,px,py,c);
        }
        auto& value=result.values[(y*16+x)*3+c];value=sum/16;result.mean+=value;
    }}
    result.mean/=result.values.size();double sum=0;
    for(const auto value:result.values)sum+=(value-result.mean)*(value-result.mean);
    result.deviation=std::sqrt(sum/result.values.size());double gray_sum=0,gray_squared=0;
    for(size_t i=0;i<256;++i){const auto gray=.114*result.values[i*3]+.587*result.values[i*3+1]+.299*result.values[i*3+2];gray_sum+=gray;gray_squared+=gray*gray;}
    result.texture=std::sqrt((std::max)(0.,gray_squared/256-(gray_sum/256)*(gray_sum/256)));return result;
}
bool stationary_match(const StationaryPixels& anchor,const StationaryPixels& current,double& similarity) {
    if(anchor.texture<8||current.texture<8)return false;
    double difference=0,product=0;
    for(size_t i=0;i<anchor.values.size();++i){
        difference+=std::abs(anchor.values[i]-current.values[i]);
        product+=(anchor.values[i]-anchor.mean)*(current.values[i]-current.mean);
    }
    similarity=product/(anchor.values.size()*anchor.deviation*current.deviation);
    return difference/anchor.values.size()<=2.5 && similarity>=.995;
}
void verify_model(AiRuntime& rt, OrtSession* session, bool backbone) {
    const std::vector<const char*> inputs=backbone?std::vector<const char*>{"input"}:std::vector<const char*>{"input1","input2"};
    const std::vector<std::vector<int64_t>> shapes=backbone?std::vector<std::vector<int64_t>>{{1,3,-1,-1}}:std::vector<std::vector<int64_t>>{{1,96,8,8},{1,96,16,16}};
    const std::vector<const char*> outputs=backbone?std::vector<const char*>{"output"}:std::vector<const char*>{"output1","output2"};
    const std::vector<std::vector<int64_t>> outshapes=backbone?std::vector<std::vector<int64_t>>{{1,96,-1,-1}}:std::vector<std::vector<int64_t>>{{1,2,15,15},{1,4,15,15}};
    OrtAllocator* allocator=nullptr;rt.check(rt.api->GetAllocatorWithDefaultOptions(&allocator));
    for(int output=0;output<2;++output) {
        const auto& names=output?outputs:inputs;const auto& wanted=output?outshapes:shapes;
        size_t count=0;rt.check(output?rt.api->SessionGetOutputCount(session,&count):rt.api->SessionGetInputCount(session,&count));ai_require(count==names.size());
        for(size_t i=0;i<count;++i) {
            char* name=nullptr;rt.check(output?rt.api->SessionGetOutputName(session,i,allocator,&name):rt.api->SessionGetInputName(session,i,allocator,&name));
            const bool match=name && std::string(name)==names[i];allocator->Free(allocator,name);ai_require(match);
            OrtTypeInfo* info=nullptr;rt.check(output?rt.api->SessionGetOutputTypeInfo(session,i,&info):rt.api->SessionGetInputTypeInfo(session,i,&info));
            struct Release{AiRuntime& rt;OrtTypeInfo* info;~Release(){rt.api->ReleaseTypeInfo(info);}} release{rt,info};
            const OrtTensorTypeAndShapeInfo* tensor=nullptr;rt.check(rt.api->CastTypeInfoToTensorInfo(info,&tensor));ai_require(tensor!=nullptr);
            ONNXTensorElementDataType type;size_t dims=0;rt.check(rt.api->GetTensorElementType(tensor,&type));ai_require(type==ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT);
            rt.check(rt.api->GetDimensionsCount(tensor,&dims));ai_require(dims==wanted[i].size());std::vector<int64_t> shape(dims);rt.check(rt.api->GetDimensions(tensor,shape.data(),dims));ai_require(shape==wanted[i]);
        }
    }
}
void backbone_run(AiRuntime& rt, OrtSession* session, std::vector<float>& pixels,int size,AiValue& output,CandidateCancellation& cancellation) {
    check_cancel(cancellation);AiValue input(rt);input.tensor(pixels.data(),pixels.size(),{1,3,size,size});
    AiRun run(rt,cancellation);check_cancel(cancellation);const char* in="input";const char* out="output";
    rt.check(rt.api->Run(session,run.options,&in,&input.value,1,&out,1,&output.value));check_cancel(cancellation);
    output.data({1,96,size==127?8:16,size==127?8:16});
}
bool same_observation(const TrackingObservation& a,const TrackingObservation& b) {
    return EqualRect(&a.roi,&b.roi) && a.score==b.score && a.ncc==b.ncc && a.gray_stddev==b.gray_stddev && a.quality_passed==b.quality_passed && a.reason==b.reason;
}
}
namespace tracking_detail {
HRESULT crop_tensor(const VideoFrame& f,const RECT& source,double cx,double cy,int size,int model_size,const std::array<unsigned char,3>& average,std::vector<float>& out,CandidateCancellation& cancellation) {
    out.clear();if(FAILED(cancellation.status()))return cancellation.status();
    if(!valid_pixels(f)||!valid_rect(source,f)||!std::isfinite(cx)||!std::isfinite(cy)||
        cx<source.left||cx>source.right||cy<source.top||cy>source.bottom||size<=0||size>131072||model_size<=0||model_size>255)return E_INVALIDARG;
    try {
        out.resize(static_cast<size_t>(model_size)*model_size*3);
        const int left=static_cast<int>(std::floor(cx-(size+1)/2.+.5));
        const int top=static_cast<int>(std::floor(cy-(size+1)/2.+.5));
        const size_t plane=static_cast<size_t>(model_size)*model_size;
        const auto sample=[&](int x,int y,int c)->double {
            x=left+(std::clamp)(x,0,size-1);y=top+(std::clamp)(y,0,size-1);
            return x>=source.left&&x<source.right&&y>=source.top&&y<source.bottom?pixel(f,x,y,c):average[c];
        };
        // Half-pixel bilinear resize, with padding confined to the selected source.
        for(int y=0;y<model_size;++y) {
            check_cancel(cancellation);const double sy=(y+.5)*size/model_size-.5;const int iy=static_cast<int>(std::floor(sy));const double fy=sy-iy;
            for(int x=0;x<model_size;++x) {
                const double sx=(x+.5)*size/model_size-.5;const int ix=static_cast<int>(std::floor(sx));const double fx=sx-ix;
                for(int c=0;c<3;++c) {
                    const double a=sample(ix,iy,c)*(1-fx)+sample(ix+1,iy,c)*fx;
                    const double b=sample(ix,iy+1,c)*(1-fx)+sample(ix+1,iy+1,c)*fx;
                    out[c*plane+static_cast<size_t>(y)*model_size+x]=static_cast<float>(std::floor(a*(1-fy)+b*fy+.5));
                }
            }
        }
        check_cancel(cancellation);return S_OK;
    }catch(const AiFailure& e){out.clear();return e.hr;}catch(const std::bad_alloc&){out.clear();return E_OUTOFMEMORY;}catch(...){out.clear();return E_FAIL;}
}
HRESULT decode(const float* scores,size_t score_count,const float* boxes,size_t box_count,const Motion& old,const RECT& source,Motion& next,double& score) {
    next={};score=0;
    if(!scores||!boxes||score_count!=450||box_count!=900||!finite_motion(old)||source.right<=source.left||source.bottom<=source.top)return E_INVALIDARG;
    for(size_t i=0;i<score_count;++i)if(!std::isfinite(scores[i]))return E_FAIL;
    for(size_t i=0;i<box_count;++i)if(!std::isfinite(boxes[i]))return E_FAIL;
    const double scale=127/context_size(old);
    const auto change=[](double value){return (std::max)(value,1/value);};
    const auto sz=[](double w,double h){const double pad=(w+h)*.5;return std::sqrt((w+pad)*(h+pad));};
    double best=-1,penalty_best=0,dx=0,dy=0,nw=0,nh=0;
    constexpr double pi=3.14159265358979323846;
    for(int i=0;i<225;++i) {
        const double left=boxes[i],top=boxes[i+225],right=boxes[i+450],bottom=boxes[i+675];
        const double w=left+right,h=top+bottom;if(w<=0||h<=0)continue;
        const double raw=1/(1+std::exp((std::clamp)(double(scores[i])-scores[i+225],-80.,80.)));
        const double penalty=std::exp(-(change(sz(w,h)/sz(old.width*scale,old.height*scale))*change((old.width/old.height)/(w/h))-1)*.138);
        const double window=(.5-.5*std::cos(2*pi*(i%15)/14))*(.5-.5*std::cos(2*pi*(i/15)/14));
        const double weighted=penalty*raw*(1-.455)+window*.455;
        if(weighted>best){best=weighted;score=raw;penalty_best=penalty;dx=(((i%15)-7)*16+(right-left)/2)/scale;dy=(((i/15)-7)*16+(bottom-top)/2)/scale;nw=w/scale;nh=h/scale;}
    }
    if(best<0)return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    const double rate=penalty_best*score*.348;
    next={(std::clamp)(old.cx+dx,double(source.left),double(source.right)),(std::clamp)(old.cy+dy,double(source.top),double(source.bottom)),
        (std::clamp)(old.width*(1-rate)+nw*rate,(std::min)(10.,double(source.right-source.left)),double(source.right-source.left)),
        (std::clamp)(old.height*(1-rate)+nh*rate,(std::min)(10.,double(source.bottom-source.top)),double(source.bottom-source.top))};
    return finite_motion(next)&&std::isfinite(score)?S_OK:E_FAIL;
}
}
struct TrackingInference::Impl {
    std::shared_ptr<AiRuntime> runtime;
    std::shared_ptr<AiSession> backbone,head;
    std::unique_ptr<AiValue> template_features;
    TrackingBinding binding;
    Descriptor anchor;
    StationaryPixels stationary,pending_stationary;
    std::array<unsigned char,3> average{};
    Motion motion,pending_motion;
    RECT accepted_roi{};
    TrackingObservation pending;
    bool initialized=false,has_pending=false;
};
TrackingInference::TrackingInference():TrackingInference(false){}
TrackingInference::TrackingInference(bool auxiliary):auxiliary_(auxiliary),impl_(std::make_unique<Impl>()){}
TrackingInference::~TrackingInference()=default;
std::unique_ptr<TrackingInference> TrackingInference::share_sessions() const {
    auto result=std::make_unique<TrackingInference>(auxiliary_);
    if(impl_){result->impl_->runtime=impl_->runtime;result->impl_->backbone=impl_->backbone;result->impl_->head=impl_->head;}
    return result;
}

HRESULT TrackingInference::prepare(CandidateCancellation& cancellation) {
    try {
        check_cancel(cancellation);
        if(impl_ && impl_->runtime && impl_->backbone && impl_->head) {
            impl_->initialized=false;impl_->has_pending=false;impl_->template_features.reset();
            impl_->binding={};impl_->anchor={};impl_->stationary={};impl_->pending_stationary={};impl_->average={};impl_->motion={};impl_->pending_motion={};impl_->accepted_roi={};impl_->pending={};
            check_cancel(cancellation);
            return S_OK;
        }
        impl_.reset();auto state=std::make_unique<Impl>();AiAssets assets;
        const auto loaded=load_ai_assets(assets);if(FAILED(loaded))throw AiFailure{loaded};check_cancel(cancellation);
        state->runtime=auxiliary_?acquire_aux_ai_runtime(assets):acquire_ai_runtime(assets);auto& rt=*state->runtime;check_cancel(cancellation);
        state->backbone=std::make_unique<AiSession>(rt);state->head=std::make_unique<AiSession>(rt);
        // ORT session creation has no load-terminate API; late preparation is discarded.
        rt.load_session(assets.tracking_backbone,&state->backbone->value);check_cancel(cancellation);verify_model(rt,state->backbone->value,true);
        rt.load_session(assets.tracking_head,&state->head->value);check_cancel(cancellation);verify_model(rt,state->head->value,false);
        check_cancel(cancellation);impl_=std::move(state);return S_OK;
    }catch(const AiFailure& e){impl_.reset();return FAILED(cancellation.status())?cancellation.status():e.hr;}catch(const std::bad_alloc&){impl_.reset();return E_OUTOFMEMORY;}catch(...){impl_.reset();return E_FAIL;}
}
HRESULT TrackingInference::initialize(const VideoFrame& f,const TrackingBinding& binding,TrackingObservation& initial,CandidateCancellation& cancellation) {
    initial={};if(impl_){impl_->initialized=false;impl_->has_pending=false;impl_->template_features.reset();}
    try {
        check_cancel(cancellation);
        if(!matches(f,binding)||!valid_rect(binding.initial_roi,f))return E_INVALIDARG;
        const RECT& r=binding.initial_roi;const RECT& source=binding.source_image_rect;
        if(r.left<source.left||r.top<source.top||r.right>source.right||r.bottom>source.bottom||
            double(r.right-r.left)*binding.source_width/(source.right-source.left)<16||
            double(r.bottom-r.top)*binding.source_height/(source.bottom-source.top)<16)return E_INVALIDARG;
        const auto anchor=descriptor(f,r,cancellation);
        if(anchor.deviation<3)return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
        const auto prepared=prepare(cancellation);if(FAILED(prepared))throw AiFailure{prepared};
        auto state=std::move(impl_);state->binding=binding;state->motion=initial_motion(r);state->accepted_roi=r;state->anchor=anchor;
        if(auxiliary_)state->stationary=stationary_pixels(f,r,cancellation);
        std::array<std::uint64_t,3> sum{};
        for(int y=source.top;y<source.bottom;++y){check_cancel(cancellation);for(int x=source.left;x<source.right;++x)for(int c=0;c<3;++c)sum[c]+=pixel(f,x,y,c);}
        const auto count=static_cast<std::uint64_t>(source.right-source.left)*(source.bottom-source.top);
        for(int c=0;c<3;++c)state->average[c]=static_cast<unsigned char>(sum[c]/count);
        auto& rt=*state->runtime;std::vector<float> pixels;
        const auto hr=tracking_detail::crop_tensor(f,source,state->motion.cx,state->motion.cy,static_cast<int>(std::nearbyint(context_size(state->motion))),127,state->average,pixels,cancellation);if(FAILED(hr))throw AiFailure{hr};
        state->template_features=std::make_unique<AiValue>(rt);backbone_run(rt,state->backbone->value,pixels,127,*state->template_features,cancellation);
        check_cancel(cancellation);state->initialized=true;initial.roi=r;initial.score=1;initial.ncc=1;initial.gray_stddev=state->anchor.deviation;initial.quality_passed=true;
        impl_=std::move(state);return S_OK;
    }catch(const AiFailure& e){return FAILED(cancellation.status())?cancellation.status():e.hr;}catch(const std::bad_alloc&){return E_OUTOFMEMORY;}catch(...){return E_FAIL;}
}
HRESULT TrackingInference::evaluate(const VideoFrame& f,TrackingObservation& observation,CandidateCancellation& cancellation) {
    observation={};if(impl_)impl_->has_pending=false;
    try {
        check_cancel(cancellation);if(!impl_||!impl_->initialized)return E_PENDING;auto& state=*impl_;
        if(!matches(f,state.binding))return E_INVALIDARG;
        if(auxiliary_){
            const auto current=stationary_pixels(f,state.accepted_roi,cancellation);double similarity=0;
            if(stationary_match(state.stationary,current,similarity)){
                // Fresh pixel evidence keeps a stationary ROI; it never extends an old frame's age.
                observation.roi=state.accepted_roi;observation.score=(std::min)(1.,similarity);
                observation.ncc=observation.score;observation.gray_stddev=current.texture;
                observation.quality_passed=true;observation.reason="stationary_pixels";
                state.pending_motion=state.motion;state.pending_stationary=state.stationary;
                state.pending=observation;state.has_pending=true;check_cancel(cancellation);return S_OK;
            }
        }
        const auto& source=state.binding.source_image_rect;auto& rt=*state.runtime;std::vector<float> pixels;
        auto hr=tracking_detail::crop_tensor(f,source,state.motion.cx,state.motion.cy,static_cast<int>(std::nearbyint(context_size(state.motion)*255/127)),255,state.average,pixels,cancellation);if(FAILED(hr))throw AiFailure{hr};
        AiValue features(rt),classification(rt),boxes(rt);backbone_run(rt,state.backbone->value,pixels,255,features,cancellation);
        const char* names[]={"input1","input2"};const OrtValue* inputs[]={state.template_features->value,features.value};const char* outputs[]={"output1","output2"};OrtValue* values[]={nullptr,nullptr};
        {AiRun run(rt,cancellation);check_cancel(cancellation);auto status=rt.api->Run(state.head->value,run.options,names,inputs,2,outputs,2,values);classification.value=values[0];boxes.value=values[1];rt.check(status);}
        check_cancel(cancellation);Motion candidate;double score=0;
        hr=tracking_detail::decode(classification.data({1,2,15,15}),450,boxes.data({1,4,15,15}),900,state.motion,source,candidate,score);if(FAILED(hr))throw AiFailure{hr};
        const double left=candidate.cx-candidate.width/2,top=candidate.cy-candidate.height/2,right=candidate.cx+candidate.width/2,bottom=candidate.cy+candidate.height/2;
        const double inside=(std::max)(0.,(std::min)(right,double(source.right))-(std::max)(left,double(source.left)))*(std::max)(0.,(std::min)(bottom,double(source.bottom))-(std::max)(top,double(source.top)));
        observation.roi={(std::max)(source.left,static_cast<LONG>(std::floor(left))),(std::max)(source.top,static_cast<LONG>(std::floor(top))),
                         (std::min)(source.right,static_cast<LONG>(std::ceil(right))),(std::min)(source.bottom,static_cast<LONG>(std::ceil(bottom)))};
        observation.score=score;const auto& r=observation.roi;const auto& previous=state.accepted_roi;
        const double w=r.right-r.left,h=r.bottom-r.top,pw=previous.right-previous.left,ph=previous.bottom-previous.top;
        const double jump=std::hypot((r.left+r.right-previous.left-previous.right)/2.,(r.top+r.bottom-previous.top-previous.bottom)/2.);
        if(!valid_rect(r,f)||inside/(candidate.width*candidate.height)<.8)observation.reason="source_boundary";
        else if(w/pw<.5||w/pw>2||h/ph<.5||h/ph>2)observation.reason="size_change";
        else if(jump>.5*std::hypot(pw,ph))observation.reason="center_jump";
        else if(score<.65)observation.reason="model_score";
        else {
            const auto appearance=descriptor(f,r,cancellation);observation.ncc=correlation(state.anchor,appearance);observation.gray_stddev=appearance.deviation;
            if(!std::isfinite(observation.ncc)||!std::isfinite(observation.gray_stddev))observation.reason="nonfinite_appearance";
            else if(appearance.deviation<(std::max)(3.,state.anchor.deviation*.15))observation.reason="low_texture";
            else if(observation.ncc<.45)observation.reason="appearance_mismatch";
            else observation.quality_passed=true;
        }
        if(auxiliary_&&observation.quality_passed)state.pending_stationary=stationary_pixels(f,observation.roi,cancellation);
        check_cancel(cancellation);state.pending_motion=candidate;state.pending=observation;state.has_pending=observation.quality_passed;return S_OK;
    }catch(const AiFailure& e){observation={};return FAILED(cancellation.status())?cancellation.status():e.hr;}catch(const std::bad_alloc&){observation={};return E_OUTOFMEMORY;}catch(...){observation={};return E_FAIL;}
}
HRESULT TrackingInference::accept(const TrackingObservation& observation) {
    if(!impl_||!impl_->initialized||!impl_->has_pending)return E_PENDING;
    if(!observation.quality_passed||!same_observation(impl_->pending,observation))return E_INVALIDARG;
    impl_->motion=impl_->pending_motion;impl_->accepted_roi=observation.roi;
    if(auxiliary_)impl_->stationary=impl_->pending_stationary;
    impl_->has_pending=false;return S_OK;
}
}
