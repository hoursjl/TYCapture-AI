#include "auto_tracking_worker.h"
#include "subject_inference.h"
#include "tracking_inference.h"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>
#include <cmath>
#include <limits>
namespace tycapture {
namespace {
constexpr auto kCanceled=HRESULT_FROM_WIN32(ERROR_CANCELLED);
bool domain(const VideoFrameSource& a,const VideoFrameSource& b) {
 return a.source_id==b.source_id&&a.session==b.session&&a.view_revision==b.view_revision&&a.slot==b.slot&&a.width==b.width&&a.height==b.height&&EqualRect(&a.image_rect,&b.image_rect);
}
bool exact(const VideoFrameSource& a,const VideoFrameSource& b) {return domain(a,b)&&a.sequence==b.sequence&&a.received_tick==b.received_tick&&a.received_utc==b.received_utc;}
double area(const RECT& r){return double(r.right-r.left)*(r.bottom-r.top);}
double overlap(const RECT& a,const RECT& b){RECT r{};if(!IntersectRect(&r,&a,&b))return 0;const auto x=area(r);return x/(area(a)+area(b)-x);}
bool detector_covers_generic(const RECT& roi,const DetectionBatch& batch) {
 unsigned contained_subjects=0;
 for(const auto& detection:batch.objects)if(detection.class_id>=0&&detection.score>=.50f){
  RECT intersection{};if(!IntersectRect(&intersection,&roi,&detection.roi))continue;
  const auto smaller_area=(std::min)(area(roi),area(detection.roi)),larger_area=(std::max)(area(roi),area(detection.roi));
  if(area(intersection)/smaller_area<.80)continue;
  // Exclude duplicate subjects/fragments, preserving small independent objects.
  if(smaller_area/larger_area>=.25)return true;
  if(area(roi)>area(detection.roi)&&++contained_subjects>=2)return true;
 }
 return false;
}
int fresh_discovery_source(const VideoFrame& frame,unsigned& next,std::uint64_t now) {
 for(unsigned n=0;n<frame.source_count;++n){const auto i=(next+n)%frame.source_count;const auto& source=frame.sources[i];
  if(source.sequence&&source.received_tick<=now&&now-source.received_tick<=300){next=(i+1)%frame.source_count;return static_cast<int>(i);}
 }
 return -1;
}
std::atomic<std::uint64_t> g_last_visual_tracking_id{0};
HRESULT reserve_visual_tracking_id(std::uint64_t& id) noexcept {
 auto previous=g_last_visual_tracking_id.load();
 do{if(previous==UINT64_MAX)return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);}
 while(!g_last_visual_tracking_id.compare_exchange_weak(previous,previous+1));
 id=previous+1;return S_OK;
}
// Merge only an unambiguous complete detector counterpart; do not promote low class scores.
void merge_visual_observation(DetectionBatch& batch,const TrackingObservation& observation,std::uint64_t token) {
 if(!observation.quality_passed||!token)return;
 Detection* best=nullptr;double maximum=.65,runner_up=0;
 for(auto& detection:batch.objects)if(detection.score>=.50f){const double value=overlap(detection.roi,observation.roi);
  if(value>=maximum){runner_up=maximum==.65&&!best?0:maximum;maximum=value;best=&detection;}else runner_up=(std::max)(runner_up,value);
 }
 // Independent class detections keep their own association, never a fragment token.
 if(best){if(best->class_id<0&&maximum-runner_up>=.08&&!best->visual_tracking_id)best->visual_tracking_id=token;return;}
 batch.objects.push_back({observation.roi,-1,static_cast<float>(observation.score),token});
}
struct GenericTarget {VideoFrameSource source;std::unique_ptr<TrackingInference> engine;RECT roi{};std::uint64_t token=0;};
// This owner never calls UI code. Its independent token cannot replace a primary Run callback.
class GenericDiscovery {
 mutable std::mutex mutex_;std::condition_variable wake_;bool closing_=false;unsigned completed_=0;std::uint64_t last_elapsed_=0;
 std::shared_ptr<const VideoFrame> pending_;std::vector<GenericTarget> result_;
 std::shared_ptr<CandidateJobControl> job_;std::shared_ptr<CandidateCancellation> mode_cancel_;std::thread thread_;
 unsigned next_source_=0;
 void run() noexcept {
  // Keep background discovery from competing with frame presentation and detection.
  SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
  std::unique_ptr<SubjectInference> sam;std::unique_ptr<TrackingInference> templates;
  
  for(;;){std::shared_ptr<const VideoFrame> frame;std::shared_ptr<CandidateJobControl> job;
   {std::unique_lock<std::mutex> l(mutex_);wake_.wait(l,[&]{return closing_||pending_;});if(closing_)return;frame=std::move(pending_);job=job_;}
   const auto started=GetTickCount64();
   struct Registration {std::shared_ptr<CandidateCancellation> mode;~Registration(){if(mode)mode->unregister_run();}} registration{mode_cancel_};
   try {
    if(!sam)sam=std::make_unique<SubjectInference>(true);if(!templates)templates=std::make_unique<TrackingInference>(true);
    if(registration.mode)registration.mode->register_run([job]{job->cancellation.cancel();});
    CandidateInput input;input.frame=frame;input.job=job;
    // Rotate sources so a continuously busy first slot cannot starve another slot.
    const auto selected=fresh_discovery_source(*frame,next_source_,started);
    if(selected>=0){const auto& s=frame->sources[static_cast<unsigned>(selected)];
     FocusTargetSnapshot region;region.active=true;region.split=s.slot>=0;region.session=s.session;region.view_revision=s.view_revision;region.target_revision=1;
     region.frame_width=frame->width;region.frame_height=frame->height;region.roi=s.image_rect;region.slot=s.slot;region.source_id=s.source_id;input.regions.push_back(std::move(region));
    }
    std::vector<GenericTarget> found;
    if(!input.regions.empty()) {
     auto candidates=sam->infer(input,{},32);
     if(SUCCEEDED(candidates.hr)&&SUCCEEDED(templates->prepare(job->cancellation))){
      std::stable_sort(candidates.candidates.begin(),candidates.candidates.end(),[](const FocusCandidate& a,const FocusCandidate& b){return area(a.target.roi)*a.score>area(b.target.roi)*b.score;});
      for(const auto& candidate:candidates.candidates){if(found.size()==8||FAILED(job->cancellation.status()))break;
       const auto& t=candidate.target;const auto it=std::find_if(frame->sources.begin(),frame->sources.begin()+frame->source_count,[&](const VideoFrameSource& s){return s.slot==t.slot;});if(it==frame->sources.begin()+frame->source_count)continue;
       TrackingBinding binding;binding.split=it->slot>=0;binding.slot=it->slot;binding.session=it->session;binding.target_revision=1;binding.view_revision=it->view_revision;
       binding.frame_width=frame->width;binding.frame_height=frame->height;binding.source_id=it->source_id;binding.source_session=it->session;binding.source_view_revision=it->view_revision;binding.source_image_rect=it->image_rect;binding.source_width=it->width;binding.source_height=it->height;binding.initial_roi=t.roi;
       auto engine=templates->share_sessions();TrackingObservation initial;
       if(SUCCEEDED(engine->initialize(*frame,binding,initial,job->cancellation))){
        std::uint64_t token=0;if(SUCCEEDED(reserve_visual_tracking_id(token)))found.push_back({*it,std::move(engine),t.roi,token});
       }
      }
     }
    }
    {std::lock_guard<std::mutex> l(mutex_);if(!closing_&&job_==job&&SUCCEEDED(job->cancellation.status()))result_=std::move(found);}
   }catch(...){}
   {std::lock_guard<std::mutex> l(mutex_);if(job_==job){job_.reset();++completed_;last_elapsed_=GetTickCount64()-started;}}
  }
 }
public:
 AutoTrackingAuxStats stats()const noexcept{std::lock_guard<std::mutex> l(mutex_);return {job_!=nullptr,completed_,last_elapsed_};}
 GenericDiscovery():thread_([this]{run();}){}
 void set_mode_cancel(std::shared_ptr<CandidateCancellation> c){std::lock_guard<std::mutex> l(mutex_);if(!mode_cancel_)mode_cancel_=std::move(c);}
 ~GenericDiscovery(){cancel();if(thread_.joinable())thread_.join();}
 void cancel() noexcept {std::shared_ptr<CandidateJobControl> job;{std::lock_guard<std::mutex> l(mutex_);closing_=true;pending_.reset();job=job_;}if(job)job->cancellation.cancel();wake_.notify_all();}
 void offer(std::shared_ptr<const VideoFrame> f){auto job=std::make_shared<CandidateJobControl>();std::lock_guard<std::mutex> l(mutex_);if(!closing_&&!job_&&result_.empty()){job_=std::move(job);pending_=std::move(f);wake_.notify_one();}}
 std::vector<GenericTarget> take(){std::lock_guard<std::mutex> l(mutex_);return std::move(result_);}
};
class NativeAutoBackend final:public AutoTrackingBackend {
 ObjectDetector detector_;bool prepared_=false;
 GenericDiscovery discovery_;
 std::vector<GenericTarget> generic_;
 std::vector<std::pair<size_t,TrackingObservation>> pending_accept_;
 std::vector<DetectionBatch> accepted_,pending_;
 std::uint64_t discovery_tick_=0;
 // The primary worker gives this owner the exact immutable in-flight frame.
 std::shared_ptr<const VideoFrame> frame_;
public:
 void set_frame(std::shared_ptr<const VideoFrame> f,std::shared_ptr<CandidateCancellation> aux){discovery_.set_mode_cancel(std::move(aux));frame_=std::move(f);}
 void cancel() noexcept override {discovery_.cancel();}
 AutoTrackingAuxStats auxiliary_stats()const noexcept override {return discovery_.stats();}
 HRESULT analyze(const VideoFrame& frame,std::vector<DetectionBatch>& output,CandidateCancellation& cancel) override {
  if(!prepared_){const auto hr=detector_.prepare(cancel);if(FAILED(hr))return hr;prepared_=true;}
  pending_accept_.clear();pending_.clear();
  auto proposals=discovery_.take();
  // Keep old accepted templates first; a new whole subject can replace a failed one.
  for(auto& proposal:proposals){
   bool duplicate=false;for(const auto& old:generic_)if(domain(old.source,proposal.source)&&overlap(old.roi,proposal.roi)>.65){duplicate=true;break;}
   if(!duplicate)generic_.push_back(std::move(proposal));
  }
  std::stable_sort(generic_.begin(),generic_.end(),[](const GenericTarget& a,const GenericTarget& b){return area(a.roi)/area(a.source.image_rect)>area(b.roi)/area(b.source.image_rect);});
  if(generic_.size()>8)generic_.resize(8);
  for(unsigned i=0;i<frame.source_count;++i){const auto& source=frame.sources[i];if(!source.sequence)continue;
   DetectionBatch batch;batch.source=source;
   const auto old=std::find_if(accepted_.begin(),accepted_.end(),[&](const DetectionBatch& b){return exact(source,b.source);});
   if(old!=accepted_.end()){batch.objects=old->objects;output.push_back(std::move(batch));continue;}
   const auto now=GetTickCount64();
   if(source.received_tick>now||now-source.received_tick>300){output.push_back(std::move(batch));continue;}
   const auto hr=detector_.detect(frame,source,batch,cancel);if(FAILED(hr))return hr;
   for(size_t n=0;n<generic_.size();++n){auto& target=generic_[n];if(!target.engine||!domain(source,target.source)||source.sequence<=target.source.sequence)continue;
    // A typed detector already observed this subject on the exact current frame.
    if(detector_covers_generic(target.roi,batch)){target.engine.reset();continue;}
    TrackingObservation observation;const auto result=target.engine->evaluate(frame,observation,cancel);
    if(SUCCEEDED(result)&&observation.quality_passed){
     // A moving template can re-enter a typed subject after the initial overlap check.
     if(detector_covers_generic(observation.roi,batch)){target.engine.reset();continue;}
     merge_visual_observation(batch,observation,target.token);
     pending_accept_.push_back({n,std::move(observation)});
    }else if(FAILED(cancel.status()))return cancel.status();else target.engine.reset();
   }
   output.push_back(std::move(batch));
  }
  const auto scheduling_now=GetTickCount64();
  // A frozen composite clock must not starve discovery on another fresh slot.
  if(frame_&&(!discovery_tick_||scheduling_now-discovery_tick_>=1500)){discovery_.offer(frame_);discovery_tick_=scheduling_now;}
  pending_=output;return S_OK;
 }
 void acknowledge(bool accepted) noexcept override {
  if(accepted){for(auto& entry:pending_accept_)if(entry.first<generic_.size()&&generic_[entry.first].engine){generic_[entry.first].engine->accept(entry.second);for(const auto& batch:pending_)if(domain(generic_[entry.first].source,batch.source)){auto& target=generic_[entry.first];target.source.sequence=batch.source.sequence;target.source.received_tick=batch.source.received_tick;target.source.received_utc=batch.source.received_utc;target.roi=entry.second.roi;}}
   accepted_.swap(pending_);
  }
  pending_accept_.clear();pending_.clear();frame_.reset();
  generic_.erase(std::remove_if(generic_.begin(),generic_.end(),[](const GenericTarget& t){return !t.engine;}),generic_.end());
 }
};
}
void select_auto_candidates(std::vector<DetectionBatch>& batches,const std::vector<DetectionBatch>& incumbents) {
 struct Entry{size_t batch,index;double priority;};std::vector<Entry> order;
 for(size_t b=0;b<batches.size();++b)for(size_t i=0;i<batches[b].objects.size();++i){const auto& d=batches[b].objects[i];bool eligible=d.score>=.50f;
  // A low-confidence observation retains an existing visual candidate but cannot steal birth capacity.
  if(d.score>=.30f&&!eligible)for(const auto& old:incumbents)if(domain(old.source,batches[b].source))for(const auto& prior:old.objects)if((d.class_id<0||prior.class_id<0||d.class_id==prior.class_id)&&overlap(d.roi,prior.roi)>=.30)eligible=true;
  if(eligible)order.push_back({b,i,area(d.roi)/area(batches[b].source.image_rect)*(.5+.5*d.score)});}
 std::stable_sort(order.begin(),order.end(),[](const Entry& a,const Entry& b){return a.priority>b.priority;});if(order.size()>8)order.resize(8);
 for(size_t b=0;b<batches.size();++b){std::vector<Detection> kept;for(const auto& e:order)if(e.batch==b)kept.push_back(batches[b].objects[e.index]);batches[b].objects.swap(kept);}
}
struct AutoTrackingWorker::Thread{std::thread value;};
struct AutoTrackingWorker::State {
 struct Job{std::uint64_t generation=0;std::shared_ptr<const VideoFrame> frame;std::shared_ptr<CandidateCancellation> cancel,aux_cancel;};
 mutable std::mutex mutex;std::condition_variable wake;
 AutoTrackingBackendFactory factory;AutoTrackingClock clock;
 std::optional<Job> pending;std::optional<AutoTrackingWork> event;
 std::optional<bool> ack;std::shared_ptr<CandidateCancellation> cancellation,aux_cancellation;
 std::uint64_t generation=0,awaiting_sequence=0;bool closing=false,done=false,busy=false,awaiting=false;
 AutoTrackingAuxStats auxiliary;
 HWND window=nullptr;UINT message=0;
 static void run(std::shared_ptr<State> s) noexcept {
  std::unique_ptr<AutoTrackingBackend> backend;std::uint64_t backend_generation=0;std::vector<DetectionBatch> accepted_meta;
  for(;;){Job job;
   {std::unique_lock<std::mutex> l(s->mutex);s->wake.wait(l,[&]{return s->closing||s->pending.has_value();});if(s->closing)break;job=std::move(*s->pending);s->pending.reset();s->busy=true;}
   std::vector<DetectionBatch> selected;AutoTrackingWork work;work.generation=job.generation;work.frame=job.frame;
   try {
    if(backend_generation!=job.generation){backend.reset();backend=s->factory();backend_generation=job.generation;accepted_meta.clear();}
    if(!backend)work.status=E_OUTOFMEMORY;
    else if(FAILED(job.cancel->status()))work.status=job.cancel->status();
    else {
     if(auto native=dynamic_cast<NativeAutoBackend*>(backend.get()))native->set_frame(job.frame,job.aux_cancel);
     work.status=backend->analyze(*job.frame,work.batches,*job.cancel);
     if(SUCCEEDED(work.status)){
      const auto now=s->clock?s->clock->load():GetTickCount64();
      // Stale cached slots cannot occupy capacity needed by another fresh source.
      for(auto& batch:work.batches)if(batch.source.received_tick>now||now-batch.source.received_tick>300)batch.objects.clear();
      select_auto_candidates(work.batches,accepted_meta);selected=work.batches;
     }
    }
   }catch(const std::bad_alloc&){work.status=E_OUTOFMEMORY;}catch(...){work.status=E_FAIL;}
   if(FAILED(job.cancel->status()))work.status=job.cancel->status();
   work.completed_tick=s->clock?s->clock->load():GetTickCount64();bool accepted=false;
   {std::unique_lock<std::mutex> l(s->mutex);
    if(!s->closing&&s->generation==job.generation){s->auxiliary=backend?backend->auxiliary_stats():AutoTrackingAuxStats{};s->event=std::move(work);s->awaiting=true;s->awaiting_sequence=job.frame->sequence;auto window=s->window;auto message=s->message;l.unlock();if(window&&message)PostMessageW(window,message,0,0);l.lock();
     s->wake.wait(l,[&]{return s->closing||s->generation!=job.generation||s->ack.has_value();});
     accepted=!s->closing&&s->generation==job.generation&&s->ack&&*s->ack;s->ack.reset();s->awaiting=false;s->awaiting_sequence=0;
    }
   }
   if(backend)backend->acknowledge(accepted);if(accepted)accepted_meta.swap(selected);
   {std::lock_guard<std::mutex> l(s->mutex);s->busy=false;}s->wake.notify_all();
  }
  if(backend)backend->cancel();backend.reset();
  {std::lock_guard<std::mutex> l(s->mutex);s->pending.reset();s->event.reset();s->busy=false;s->done=true;}s->wake.notify_all();
 }
};
AutoTrackingWorker::AutoTrackingWorker(AutoTrackingBackendFactory factory,AutoTrackingClock clock):state_(std::make_shared<State>()),thread_(std::make_unique<Thread>()) {
 state_->factory=factory?std::move(factory):[]{return std::make_unique<NativeAutoBackend>();};state_->clock=std::move(clock);thread_->value=std::thread(&State::run,state_);
}
AutoTrackingWorker::~AutoTrackingWorker(){request_close();if(thread_->value.joinable()){if(finished())thread_->value.join();else thread_->value.detach();}}
HRESULT AutoTrackingWorker::submit(std::uint64_t generation,std::shared_ptr<const VideoFrame> frame) {
 if(!generation||!frame)return E_INVALIDARG;
 try {auto fresh=std::make_shared<CandidateCancellation>();auto aux=std::make_shared<CandidateCancellation>();std::lock_guard<std::mutex> l(state_->mutex);if(state_->closing)return kCanceled;if(state_->generation&&state_->generation!=generation)return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
  if(!state_->generation){state_->generation=generation;state_->cancellation=std::move(fresh);state_->aux_cancellation=std::move(aux);}state_->pending=State::Job{generation,std::move(frame),state_->cancellation,state_->aux_cancellation};state_->wake.notify_all();return S_OK;
 }catch(const std::bad_alloc&){return E_OUTOFMEMORY;}
}
bool AutoTrackingWorker::poll(AutoTrackingWork& out){std::lock_guard<std::mutex> l(state_->mutex);if(!state_->event)return false;out=std::move(*state_->event);state_->event.reset();return true;}
HRESULT AutoTrackingWorker::acknowledge(std::uint64_t generation,std::uint64_t sequence,bool accepted){std::lock_guard<std::mutex> l(state_->mutex);if(state_->generation!=generation||!state_->awaiting||state_->awaiting_sequence!=sequence||state_->ack)return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);state_->ack=accepted;state_->wake.notify_all();return S_OK;}
void AutoTrackingWorker::cancel(){std::shared_ptr<CandidateCancellation> c,aux;{std::lock_guard<std::mutex> l(state_->mutex);c=std::move(state_->cancellation);aux=std::move(state_->aux_cancellation);state_->generation=0;state_->pending.reset();state_->event.reset();state_->ack.reset();}if(c)c->cancel();if(aux)aux->cancel();state_->wake.notify_all();}
void AutoTrackingWorker::request_close(){{std::lock_guard<std::mutex> l(state_->mutex);state_->closing=true;state_->window=nullptr;state_->message=0;}cancel();}
bool AutoTrackingWorker::finished()const{std::lock_guard<std::mutex> l(state_->mutex);return state_->done;}
bool AutoTrackingWorker::join_for(unsigned ms){std::unique_lock<std::mutex> l(state_->mutex);if(!state_->wake.wait_for(l,std::chrono::milliseconds(ms),[&]{return state_->done;}))return false;l.unlock();if(thread_->value.joinable())thread_->value.join();return true;}
AutoTrackingWorkerStats AutoTrackingWorker::stats()const{std::lock_guard<std::mutex> l(state_->mutex);return {state_->busy,state_->awaiting,state_->done,state_->pending?1U:0U,state_->busy?1U:0U,state_->awaiting?1U:0U,state_->auxiliary};}
void AutoTrackingWorker::set_completion_window(HWND w,UINT m){std::lock_guard<std::mutex> l(state_->mutex);if(!state_->closing){state_->window=w;state_->message=m;}}
}
