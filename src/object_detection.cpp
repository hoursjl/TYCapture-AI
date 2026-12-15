#include "object_detection.h"
#include "ai_runtime.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>

namespace tycapture {
namespace {
constexpr int kSide=416, kRows=3598, kColumns=112;
constexpr size_t kMaximumCandidatesPerClass=128, kMaximumObjects=128;
const char* const kNames[] = {"person","bicycle","car","motorcycle","airplane","bus","train","truck","boat","traffic light","fire hydrant","stop sign","parking meter","bench","bird","cat","dog","horse","sheep","cow","elephant","bear","zebra","giraffe","backpack","umbrella","handbag","tie","suitcase","frisbee","skis","snowboard","sports ball","kite","baseball bat","baseball glove","skateboard","surfboard","tennis racket","bottle","wine glass","cup","fork","knife","spoon","bowl","banana","apple","sandwich","orange","broccoli","carrot","hot dog","pizza","donut","cake","chair","couch","potted plant","bed","dining table","toilet","tv","laptop","mouse","remote","keyboard","cell phone","microwave","oven","toaster","sink","refrigerator","book","clock","vase","scissors","teddy bear","hair drier","toothbrush"};
const wchar_t* const kWideNames[] = {L"人物",L"自行车",L"汽车",L"摩托车",L"飞机",L"公交车",L"火车",L"卡车",L"船",L"交通灯",L"消防栓",L"停车标志",L"停车计时器",L"长椅",L"鸟",L"猫",L"狗",L"马",L"羊",L"牛",L"大象",L"熊",L"斑马",L"长颈鹿",L"背包",L"雨伞",L"手提包",L"领带",L"行李箱",L"飞盘",L"滑雪板",L"单板滑雪板",L"球",L"风筝",L"棒球棒",L"棒球手套",L"滑板",L"冲浪板",L"网球拍",L"瓶子",L"酒杯",L"杯子",L"叉子",L"刀",L"勺子",L"碗",L"香蕉",L"苹果",L"三明治",L"橙子",L"西兰花",L"胡萝卜",L"热狗",L"披萨",L"甜甜圈",L"蛋糕",L"椅子",L"沙发",L"盆栽",L"床",L"餐桌",L"马桶",L"电视",L"笔记本电脑",L"鼠标",L"遥控器",L"键盘",L"手机",L"微波炉",L"烤箱",L"烤面包机",L"水槽",L"冰箱",L"书",L"时钟",L"花瓶",L"剪刀",L"泰迪熊",L"吹风机",L"牙刷"};
static_assert(std::size(kNames)==80 && std::size(kWideNames)==80);
void check_cancel(CandidateCancellation& cancellation) {const HRESULT hr=cancellation.status();if(FAILED(hr))throw AiFailure{hr};}
bool valid_rect(const RECT& r,const VideoFrame& f){return r.left>=0 && r.top>=0 && r.right>r.left && r.bottom>r.top && r.right<=f.width && r.bottom<=f.height;}
bool same_source(const VideoFrameSource& a,const VideoFrameSource& b){return a.session==b.session && a.sequence==b.sequence && a.received_tick==b.received_tick && a.received_utc==b.received_utc && a.view_revision==b.view_revision && a.source_id==b.source_id && a.slot==b.slot && a.width==b.width && a.height==b.height && EqualRect(&a.image_rect,&b.image_rect);}
bool valid_input(const VideoFrame& f,const VideoFrameSource& s){
 if(f.width<=0 || f.height<=0 || f.width>16384 || f.height>16384 || f.stride<static_cast<int64_t>(f.width)*3 || static_cast<uint64_t>(f.stride)*f.height>f.pixels.size() || f.source_count==0 || f.source_count>f.sources.size() || f.source_canvas_width!=f.width || f.source_canvas_height!=f.height || !f.sequence || !s.session || !s.sequence || s.source_id.empty() || s.width<=0 || s.height<=0 || !valid_rect(s.image_rect,f))return false;
 const int index=s.slot<0?0:s.slot;
 if(s.slot< -1 || index>=static_cast<int>(f.source_count) || (s.slot==-1 && f.source_count!=1) || !same_source(s,f.sources[index]))return false;
 return s.slot!=-1 || (s.sequence==f.sequence && s.received_tick==f.received_tick && s.received_utc==f.received_utc);
}
double overlap(const RECT& a,const RECT& b){
 const double intersection=static_cast<double>((std::max)(0L,(std::min)(a.right,b.right)-(std::max)(a.left,b.left)))*(std::max)(0L,(std::min)(a.bottom,b.bottom)-(std::max)(a.top,b.top));
 const double area=static_cast<double>(a.right-a.left)*(a.bottom-a.top)+static_cast<double>(b.right-b.left)*(b.bottom-b.top)-intersection;
 return area>0?intersection/area:0;
}
}
const char* ObjectDetector::class_name_utf8(int id){return id>=0 && id<80?kNames[id]:"unknown";}
const wchar_t* ObjectDetector::class_name_wide(int id){return id>=0 && id<80?kWideNames[id]:L"目标";}
namespace detection_detail {
HRESULT postprocess(const float* values,size_t count,const std::vector<int64_t>& shape,const RECT& source,float score_threshold,float nms_threshold,std::vector<Detection>& out){
 out.clear();
 if(!values || count!=static_cast<size_t>(kRows)*kColumns || (shape.size()!=3 || shape[0]!=1 || shape[1]!=kRows || shape[2]!=kColumns) || source.left<0 || source.top<0 || source.right<=source.left || source.bottom<=source.top || !std::isfinite(score_threshold) || score_threshold<=0 || score_threshold>1 || !std::isfinite(nms_threshold) || nms_threshold<0 || nms_threshold>1)return E_INVALIDARG;
 try {
  for(size_t i=0;i<count;++i)if(!std::isfinite(values[i]))return E_FAIL;
  std::array<std::vector<Detection>,80> candidates;
  const double scale_x=double(source.right-source.left)/kSide,scale_y=double(source.bottom-source.top)/kSide;
  size_t row=0;
  for(int stride:{8,16,32,64})for(int y=0;y<(kSide+stride-1)/stride;++y)for(int x=0;x<(kSide+stride-1)/stride;++x,++row){
   const float* p=values+row*kColumns;int cls=0;
   for(int i=0;i<80;++i){if(p[i]<0 || p[i]>1)return E_FAIL;if(p[i]>p[cls])cls=i;}
   if(p[cls]<score_threshold)continue;
   std::array<double,4> distance{};
   // Stable DFL expectation over the eight bins, in left/top/right/bottom order.
   for(int side=0;side<4;++side){const float* logits=p+80+side*8;const double maximum=*std::max_element(logits,logits+8);double sum=0,weighted=0;for(int bin=0;bin<8;++bin){const double value=std::exp(double(logits[bin])-maximum);sum+=value;weighted+=bin*value;}distance[side]=weighted/sum*stride;}
   const double cx=x*stride,cy=y*stride;
   const auto clip=[](double value,long lo,long hi){return (std::clamp)(value,double(lo),double(hi));};
   RECT roi{static_cast<long>(std::floor(clip(source.left+(cx-distance[0])*scale_x,source.left,source.right))),static_cast<long>(std::floor(clip(source.top+(cy-distance[1])*scale_y,source.top,source.bottom))),static_cast<long>(std::ceil(clip(source.left+(cx+distance[2])*scale_x,source.left,source.right))),static_cast<long>(std::ceil(clip(source.top+(cy+distance[3])*scale_y,source.top,source.bottom)))};
   if(roi.right<=roi.left || roi.bottom<=roi.top)continue;
   candidates[cls].push_back({roi,cls,p[cls]});
  }
  std::vector<Detection> accepted;
  for(auto& group:candidates){
   const auto higher=[](const Detection& a,const Detection& b){return a.score>b.score;};
   // Bound worst-case NMS work independently of the number of active tracks.
   if(group.size()>kMaximumCandidatesPerClass){std::partial_sort(group.begin(),group.begin()+kMaximumCandidatesPerClass,group.end(),higher);group.resize(kMaximumCandidatesPerClass);}else std::stable_sort(group.begin(),group.end(),higher);
   std::vector<Detection> kept;
   for(const auto& candidate:group){bool suppressed=false;for(const auto& prior:kept)if(overlap(candidate.roi,prior.roi)>nms_threshold){suppressed=true;break;}if(!suppressed)kept.push_back(candidate);}
   accepted.insert(accepted.end(),kept.begin(),kept.end());
  }
  std::stable_sort(accepted.begin(),accepted.end(),[](const Detection& a,const Detection& b){return a.score>b.score;});if(accepted.size()>kMaximumObjects)accepted.resize(kMaximumObjects);out=std::move(accepted);return S_OK;
 }catch(const std::bad_alloc&){return E_OUTOFMEMORY;}catch(...){return E_FAIL;}
}
HRESULT preprocess(const VideoFrame& f,const VideoFrameSource& source,std::vector<float>& out,CandidateCancellation& cancellation){
 out.clear();if(FAILED(cancellation.status()))return cancellation.status();if(!valid_input(f,source))return E_INVALIDARG;
 try {
  const RECT& r=source.image_rect;const int width=r.right-r.left,height=r.bottom-r.top;
  out.resize(kSide*kSide*3);const size_t plane=kSide*kSide;
  constexpr double mean[]={103.53,116.28,123.675},inverse_deviation[]={1/57.375,1/57.12,1/58.395};
  struct Axis {int index, fraction;};std::array<Axis,kSide> columns;
  for(int x=0;x<kSide;++x){const int fixed=static_cast<int>(std::floor(double(x)*width/kSide*32+.5));columns[x]={fixed/32,fixed%32};}
  const unsigned char zero[4]{};
  // Quantized bilinear weights match the pinned origin-aligned warp and zero borders.
  for(int y=0;y<kSide;++y){
   check_cancel(cancellation);const int fixed=static_cast<int>(std::floor(double(y)*height/kSide*32+.5)),iy=fixed/32,fy=fixed%32;
   const auto row=[&](int at)->const unsigned char*{if(at<0 || at>=height)return nullptr;at+=r.top;if(f.bottom_up)at=f.height-1-at;return f.pixels.data()+static_cast<size_t>(at)*f.stride;};
   const auto* top=row(iy);const auto* bottom=row(iy+1);
   for(int x=0;x<kSide;++x){
    const auto column=columns[x];const int ix=column.index,fx=column.fraction;
    const auto get=[&](const unsigned char* line,int at){return line && at>=0 && at<width?line+static_cast<size_t>(r.left+at)*3:zero;};
    const auto *a=get(top,ix),*b=get(top,ix+1),*c=get(bottom,ix),*d=get(bottom,ix+1);
    const int wa=(32-fx)*(32-fy),wb=fx*(32-fy),wc=(32-fx)*fy,wd=fx*fy;
    for(int channel=0;channel<3;++channel){const int pixel=(a[channel]*wa+b[channel]*wb+c[channel]*wc+d[channel]*wd+512)/1024;out[channel*plane+static_cast<size_t>(y)*kSide+x]=static_cast<float>((pixel-mean[channel])*inverse_deviation[channel]);}
   }
  }
  check_cancel(cancellation);return S_OK;
 }catch(const AiFailure& e){out.clear();return e.hr;}catch(const std::bad_alloc&){out.clear();return E_OUTOFMEMORY;}catch(...){out.clear();return E_FAIL;}
}
}
}

namespace tycapture {
namespace {
void verify_detector_session(AiRuntime& rt, OrtSession* session) {
    OrtAllocator* allocator=nullptr;
    rt.check(rt.api->GetAllocatorWithDefaultOptions(&allocator));
    for(int output=0;output<2;++output) {
        size_t count=0;
        rt.check(output?rt.api->SessionGetOutputCount(session,&count):rt.api->SessionGetInputCount(session,&count));
        ai_require(count==1);
        char* name=nullptr;
        rt.check(output?rt.api->SessionGetOutputName(session,0,allocator,&name):rt.api->SessionGetInputName(session,0,allocator,&name));
        const bool matches=name && std::string(name)==(output?"output":"data");
        allocator->Free(allocator,name);
        ai_require(matches);
        OrtTypeInfo* info=nullptr;
        rt.check(output?rt.api->SessionGetOutputTypeInfo(session,0,&info):rt.api->SessionGetInputTypeInfo(session,0,&info));
        struct Release { AiRuntime& rt; OrtTypeInfo* info; ~Release(){rt.api->ReleaseTypeInfo(info);} } release{rt,info};
        const OrtTensorTypeAndShapeInfo* tensor=nullptr;
        rt.check(rt.api->CastTypeInfoToTensorInfo(info,&tensor));ai_require(tensor!=nullptr);
        ONNXTensorElementDataType type;size_t dimensions=0;
        rt.check(rt.api->GetTensorElementType(tensor,&type));ai_require(type==ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT);
        rt.check(rt.api->GetDimensionsCount(tensor,&dimensions));
        const std::vector<int64_t> expected=output?std::vector<int64_t>{1,kRows,kColumns}:std::vector<int64_t>{1,3,kSide,kSide};
        ai_require(dimensions==expected.size());
        std::vector<int64_t> shape(dimensions);rt.check(rt.api->GetDimensions(tensor,shape.data(),shape.size()));ai_require(shape==expected);
    }
}
}
struct ObjectDetector::Impl {
    std::shared_ptr<AiRuntime> runtime;
    std::unique_ptr<AiSession> session;
};
ObjectDetector::ObjectDetector() = default;
ObjectDetector::~ObjectDetector() = default;
HRESULT ObjectDetector::prepare(CandidateCancellation& cancellation) {
    if(FAILED(cancellation.status()))return cancellation.status();
    if(impl_)return S_OK;
    try {
        AiAssets assets;const HRESULT hr=load_ai_assets(assets);if(FAILED(hr))return hr;
        check_cancel(cancellation);ai_require(assets.detection_model.data && assets.detection_model.size);
        auto next=std::make_unique<Impl>();next->runtime=acquire_ai_runtime(assets);
        next->session=std::make_unique<AiSession>(*next->runtime);
        // The detector always runs at 416x416; reuse only its bounded activation buffers.
        auto& rt=*next->runtime; OrtSessionOptions* fixed_options=nullptr;
        rt.check(rt.api->CloneSessionOptions(rt.options,&fixed_options));
        struct ReleaseOptions {AiRuntime& rt; OrtSessionOptions* value; ~ReleaseOptions(){rt.api->ReleaseSessionOptions(value);}} release{rt,fixed_options};
        rt.check(rt.api->EnableCpuMemArena(fixed_options));
        rt.check(rt.api->EnableMemPattern(fixed_options));
        rt.check(rt.api->CreateSessionFromArray(rt.env,assets.detection_model.data,assets.detection_model.size,fixed_options,&next->session->value));
        check_cancel(cancellation);verify_detector_session(*next->runtime,next->session->value);
        check_cancel(cancellation);impl_=std::move(next);return S_OK;
    }catch(const AiFailure& e){return FAILED(cancellation.status())?cancellation.status():e.hr;}
    catch(const std::bad_alloc&){return E_OUTOFMEMORY;}catch(...){return E_FAIL;}
}
HRESULT ObjectDetector::detect(const VideoFrame& frame,const VideoFrameSource& source,
                               DetectionBatch& out,CandidateCancellation& cancellation) {
    out={};if(FAILED(cancellation.status()))return cancellation.status();
    if(!impl_)return HRESULT_FROM_WIN32(ERROR_NOT_READY);
    try {
        std::vector<float> pixels;HRESULT hr=detection_detail::preprocess(frame,source,pixels,cancellation);if(FAILED(hr))return hr;
        auto& rt=*impl_->runtime;AiValue input(rt);input.tensor(pixels.data(),pixels.size(),{1,3,kSide,kSide});
        AiValue output(rt);AiRun run(rt,cancellation);check_cancel(cancellation);
        const char* input_name="data";const char* output_name="output";
        rt.check(rt.api->Run(impl_->session->value,run.options,&input_name,&input.value,1,&output_name,1,&output.value));
        check_cancel(cancellation);float* values=output.data({1,kRows,kColumns});
        DetectionBatch batch;batch.source=source;
        hr=detection_detail::postprocess(values,static_cast<size_t>(kRows)*kColumns,{1,kRows,kColumns},source.image_rect,.3f,.45f,batch.objects);
        if(FAILED(hr))return hr;
        // Publish the exact captured source only after all native work and cancellation checks.
        check_cancel(cancellation);out=std::move(batch);return S_OK;
    }catch(const AiFailure& e){return FAILED(cancellation.status())?cancellation.status():e.hr;}
    catch(const std::bad_alloc&){return E_OUTOFMEMORY;}catch(...){return E_FAIL;}
}
}
