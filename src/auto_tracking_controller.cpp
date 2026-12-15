#include "auto_tracking_controller.h"
#include <algorithm>
#include <limits>
#include <mutex>
namespace tycapture {
namespace {
constexpr auto kMismatch=HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
std::mutex lease_mutex;
std::weak_ptr<const AutoTrackLease> global_encode;
bool domain(const VideoFrameSource& a,const VideoFrameSource& b){return a.session==b.session&&a.source_id==b.source_id&&a.slot==b.slot&&a.view_revision==b.view_revision&&a.width==b.width&&a.height==b.height&&EqualRect(&a.image_rect,&b.image_rect);}
bool exact(const VideoFrameSource& a,const VideoFrameSource& b){return domain(a,b)&&a.sequence==b.sequence&&a.received_tick==b.received_tick&&a.received_utc==b.received_utc;}
bool fresh(std::uint64_t tick,std::uint64_t now){return tick<=now&&now-tick<=300;}
bool paired(const AutoTrackSnapshot& t,const VideoFrame& frame){if(t.frame_width!=frame.width||t.frame_height!=frame.height)return false;for(unsigned i=0;i<frame.source_count;++i)if(exact(t.source,frame.sources[i]))return true;return false;}
}
AutoTrackingController::AutoTrackingController(AutoTrackingBackendFactory factory,AutoTrackingClock clock):worker_(std::move(factory),std::move(clock)){}
AutoTrackingController::~AutoTrackingController(){request_close();}
HRESULT AutoTrackingController::start(){
 if(closed_)return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);if(enabled())return S_FALSE;
 if(activation_==UINT64_MAX||generation_==UINT64_MAX)return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
 const auto hr=core_.start(activation_+1);if(FAILED(hr))return last_error_=hr;
 ++activation_;++generation_;last_error_=S_OK;return S_OK;
}
void AutoTrackingController::stop(){worker_.cancel();core_.stop();packet_.reset();presentation_.reset();submitted_={};width_=height_=0;last_frame_sequence_=0;}
void AutoTrackingController::invalidate_sources(const char* reason){
 (void)reason;worker_.cancel();core_.invalidate_sources();packet_.reset();presentation_.reset();submitted_={};width_=height_=0;last_frame_sequence_=0;
 if(generation_!=UINT64_MAX)++generation_;else last_error_=HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
}
HRESULT AutoTrackingController::submit_exclusive(std::unique_ptr<VideoFrame> input,std::uint64_t now){
 if(!enabled()||closed_)return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
 if(!input||!input->sequence||input->width<=0||input->height<=0||input->width>16384||input->height>16384||input->source_count>4||input->stride<=0||std::uint64_t(input->width)*3>std::uint64_t(input->stride)||std::uint64_t(input->stride)*input->height>256ULL*1024*1024||std::uint64_t(input->stride)*input->height>input->pixels.size()||input->source_canvas_width!=input->width||input->source_canvas_height!=input->height)return E_INVALIDARG;
 try {
  auto sources=input->sources;bool changed=width_&&(width_!=input->width||height_!=input->height);bool advanced=false;
  for(unsigned i=0;i<4;++i){const auto& source=sources[i];const auto& old=submitted_[i];if(old.sequence&&(!source.sequence||!domain(old,source)))changed=true;if(source.sequence&&(!old.sequence||!domain(old,source)||source.sequence>old.sequence))advanced=true;}
  if(changed)invalidate_sources("source_domain_changed");
  if(!advanced&&!changed)return S_FALSE;
  if(generation_==UINT64_MAX&&FAILED(last_error_))return last_error_;
  const auto sequence=input->sequence;const auto w=input->width,h=input->height;
  std::shared_ptr<const VideoFrame> frame(std::move(input));const auto hr=worker_.submit(generation_,std::move(frame));
  if(SUCCEEDED(hr)){submitted_.swap(sources);width_=w;height_=h;last_frame_sequence_=sequence;core_.expire(now);}else last_error_=hr;
  return hr;
 }catch(const std::bad_alloc&){return last_error_=E_OUTOFMEMORY;}
}
void AutoTrackingController::poll(std::uint64_t now){
 if(!enabled()||closed_)return;core_.expire(now);AutoTrackingWork work;
 if(!worker_.poll(work))return;
 if(work.generation!=generation_||!work.frame){if(work.frame)worker_.acknowledge(work.generation,work.frame->sequence,false);return;}
 bool accepted=false;
 try {
  auto hr=work.status;
  if(SUCCEEDED(hr)) {
   MultiTargetTracker staged=core_;hr=staged.update_selected(*work.frame,work.batches,now);
   if(SUCCEEDED(hr)) {
    auto packet=std::make_shared<AutoTrackingFrame>();packet->frame=work.frame;packet->mode_generation=activation_;packet->work_generation=generation_;packet->completed_tick=work.completed_tick;
    hr=staged.snapshot(now,packet->tracks);
    if(SUCCEEDED(hr)){
     // No allocation or callback is allowed between the core and packet swaps.
     const bool visible=std::any_of(packet->tracks.begin(),packet->tracks.end(),[](const AutoTrackSnapshot& t){return t.state==AutoTrackState::Visible;});
     const bool fresh_result=std::any_of(work.batches.begin(),work.batches.end(),[&](const DetectionBatch& b){return fresh(b.source.received_tick,now);});
     core_.swap(staged);packet_=std::move(packet);accepted=true;
     if(visible)presentation_=packet_;
     else if(fresh_result)presentation_.reset(); // A fresh negative result clears history immediately.
    }
   }
  }
  last_error_=hr;
 }catch(const std::bad_alloc&){last_error_=E_OUTOFMEMORY;}catch(...){last_error_=E_FAIL;}
 worker_.acknowledge(work.generation,work.frame->sequence,accepted);
}
void AutoTrackingController::request_close(){if(!closed_){stop();closed_=true;worker_.request_close();}}
std::shared_ptr<const AutoTrackingFrame> AutoTrackingController::presentation_frame(std::uint64_t now)const{
 if(!enabled()||!presentation_)return {};
 for(const auto& t:presentation_->tracks)if(t.state==AutoTrackState::Visible&&t.source.received_tick<=now&&now-t.source.received_tick<=600)return presentation_;
 return {};
}
HRESULT AutoTrackingController::list(std::uint64_t now,std::vector<AutoTrackSnapshot>& tracks)const{return core_.snapshot(now,tracks);}
HRESULT AutoTrackingController::acquire_target(std::uint64_t id,std::uint64_t now,std::shared_ptr<const AutoTrackLease>& output){
 if(!enabled()||!packet_)return kMismatch;
 try{
  std::lock_guard<std::mutex> lock(lease_mutex);if(!global_encode.expired())return HRESULT_FROM_WIN32(ERROR_BUSY);
  const auto it=std::find_if(packet_->tracks.begin(),packet_->tracks.end(),[&](const AutoTrackSnapshot& t){return t.track_id==id;});if(it==packet_->tracks.end())return kMismatch;
  auto lease=std::make_shared<AutoTrackLease>();lease->packet=packet_;lease->track=*it;const auto hr=validate_target(*lease,now);if(FAILED(hr))return hr;
  global_encode=lease;encode_=lease;output=std::move(lease);return S_OK;
 }catch(const std::bad_alloc&){return E_OUTOFMEMORY;}
}
HRESULT AutoTrackingController::validate_target(const AutoTrackLease& lease,std::uint64_t now)const{
 if(!enabled()||!lease.packet||!lease.packet->frame||lease.packet->mode_generation!=activation_||lease.packet->work_generation!=generation_||lease.track.mode_generation!=activation_||lease.track.state!=AutoTrackState::Visible||!fresh(lease.track.source.received_tick,now)||!paired(lease.track,*lease.packet->frame))return kMismatch;
 const auto captured=std::find_if(lease.packet->tracks.begin(),lease.packet->tracks.end(),[&](const AutoTrackSnapshot& t){return t.track_id==lease.track.track_id;});
 if(captured==lease.packet->tracks.end()||captured->position_revision!=lease.track.position_revision||captured->visibility_revision!=lease.track.visibility_revision||captured->mode_generation!=lease.track.mode_generation||!exact(captured->source,lease.track.source)||!EqualRect(&captured->roi,&lease.track.roi))return kMismatch;
 std::vector<AutoTrackSnapshot> current;const auto hr=core_.snapshot(now,current);if(FAILED(hr))return hr;
 for(const auto& t:current)if(t.track_id==lease.track.track_id&&t.state==AutoTrackState::Visible&&t.mode_generation==lease.track.mode_generation&&t.visibility_revision==lease.track.visibility_revision&&domain(t.source,lease.track.source)&&t.frame_width==lease.track.frame_width&&t.frame_height==lease.track.frame_height&&fresh(t.source.received_tick,now))return S_OK;
 return kMismatch;
}
}
