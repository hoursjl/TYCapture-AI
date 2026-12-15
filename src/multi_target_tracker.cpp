#include "multi_target_tracker.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <limits>
#include <new>
#include <utility>

namespace tycapture {
namespace {
constexpr std::size_t kVisibleLimit = 8, kMemoryLimit = 64;
constexpr std::uint64_t kFreshMs = 300;
constexpr float kHighScore = .50f, kLowScore = .30f;
std::atomic<std::uint64_t> g_last_track_id{0};
constexpr auto kMax = (std::numeric_limits<std::uint64_t>::max)();
struct Appearance { std::array<float, 48> histogram{}; bool valid = false; };
bool rect_equal(const RECT& a, const RECT& b) noexcept {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}
double area(const RECT& r) noexcept { return double(r.right - r.left) * (r.bottom - r.top); }
double intersection(const RECT& a, const RECT& b) noexcept {
    return double((std::max)(0L, (std::min)(a.right,b.right)-(std::max)(a.left,b.left))) *
        (std::max)(0L, (std::min)(a.bottom,b.bottom)-(std::max)(a.top,b.top));
}
double iou(const RECT& a, const RECT& b) noexcept {
    const double x=intersection(a,b); return x/(area(a)+area(b)-x);
}
bool domain(const VideoFrameSource& a, const VideoFrameSource& b) noexcept {
    return a.session==b.session && a.view_revision==b.view_revision && a.source_id==b.source_id &&
        a.slot==b.slot && a.width==b.width && a.height==b.height && rect_equal(a.image_rect,b.image_rect);
}
bool exact(const VideoFrameSource& a, const VideoFrameSource& b) noexcept {
    return domain(a,b) && a.sequence==b.sequence && a.received_tick==b.received_tick && a.received_utc==b.received_utc;
}
bool fresh(std::uint64_t tick, std::uint64_t now) noexcept { return tick<=now && now-tick<=kFreshMs; }
bool valid_rect(const RECT& r, const RECT& bounds) noexcept {
    return r.left>=bounds.left && r.top>=bounds.top && r.right<=bounds.right && r.bottom<=bounds.bottom && r.right>r.left && r.bottom>r.top;
}
Appearance describe(const VideoFrame& f, const RECT& r) noexcept {
    Appearance a;
    if(f.stride<=0 || std::uint64_t(f.stride)<std::uint64_t(f.width)*3 ||
       std::uint64_t(f.stride)*f.height>f.pixels.size()) return a;
    // Fixed sparse RGB histogram: bounded memory, no retained source pixels.
    for(int y=0;y<12;++y) for(int x=0;x<12;++x) {
        const long px=r.left+long((std::int64_t(r.right-r.left)*(2*x+1))/24);
        long py=r.top+long((std::int64_t(r.bottom-r.top)*(2*y+1))/24);
        if(f.bottom_up) py=f.height-1-py;
        const auto* p=f.pixels.data()+std::size_t(py)*f.stride+std::size_t(px)*3;
        for(int c=0;c<3;++c) a.histogram[std::size_t(c)*16+p[c]/16]+=1.f/432.f;
    }
    a.valid=true;return a;
}
double distance(const Appearance& a, const Appearance& b) noexcept {
    if(!a.valid || !b.valid) return 1;
    double sum=0;for(std::size_t i=0;i<a.histogram.size();++i)sum+=std::abs(a.histogram[i]-b.histogram[i]);return sum*.5;
}
bool reserve_ids(std::size_t count, std::uint64_t& first) noexcept {
    auto old=g_last_track_id.load(std::memory_order_relaxed);
    if(!count){first=0;return true;}
    do {if(count>kMax-old)return false;first=old+1;}
    while(!g_last_track_id.compare_exchange_weak(old,old+count,std::memory_order_relaxed));
    return true;
}
struct Candidate { Detection detection; Appearance appearance; bool used=false; };
}
struct MultiTargetTracker::Impl {
    struct Track {
        AutoTrackSnapshot value;
        Appearance appearance;
        int pending_class=-1;
        unsigned int confirmations=0;
        bool retired=false;
        bool age_expired=false;
        std::uint64_t visual_tracking_id=0;
        // Cached-pair evidence may be token zero while template continuity remains remembered.
        std::uint64_t last_observation_token=0;
    };
    struct Source {VideoFrameSource value;long canvas_width=0,canvas_height=0;bool active=false;};
    bool on=false;
    std::uint64_t generation=0, last_now=0;
    std::array<std::uint64_t,81> ordinals{};
    std::array<Source,4> sources{};
    std::vector<Track> tracks;
    static bool searching(Track& t,bool age_expired=false) noexcept {
        if(!age_expired)t.age_expired=false;
        if(t.value.state==AutoTrackState::Searching)return true;
        if(t.value.visibility_revision==kMax){t.retired=true;return false;}
        ++t.value.visibility_revision;t.value.state=AutoTrackState::Searching;t.age_expired=age_expired;return true;
    }
    void expire(std::uint64_t now) noexcept {
        for(auto& t:tracks)if(!fresh(t.value.last_seen_tick,now))searching(t,true);
        tracks.erase(std::remove_if(tracks.begin(),tracks.end(),[](const Track& t){return t.retired;}),tracks.end());
    }
    bool confirm(Track& t,int cls,float score) noexcept {
        if(score<kHighScore)return true;
        if(cls<0){t.pending_class=-1;t.confirmations=0;return true;}
        if(t.pending_class!=cls){t.pending_class=cls;t.confirmations=1;}
        else if(t.confirmations<3)++t.confirmations;
        if(t.confirmations<3 || t.value.class_id==cls)return true;
        auto& ordinal=ordinals[std::size_t(cls)];
        if(ordinal==kMax){t.retired=true;return false;}
        t.value.class_id=cls;t.value.class_ordinal=++ordinal;return true;
    }
    std::size_t visible_count() const noexcept {
        return std::count_if(tracks.begin(),tracks.end(),[](const Track& t){return !t.retired && t.value.state==AutoTrackState::Visible;});
    }
    bool observe(Track& t,const Candidate& c,const VideoFrameSource& source) {
        if(t.value.position_revision==kMax || (t.value.state==AutoTrackState::Searching && t.value.visibility_revision==kMax)) {t.retired=true;return false;}
        if(t.value.state==AutoTrackState::Searching)++t.value.visibility_revision;
        ++t.value.position_revision;t.value.state=AutoTrackState::Visible;t.age_expired=false;t.value.roi=c.detection.roi;
        t.value.source=source;t.value.last_seen_tick=source.received_tick;
        if(c.detection.visual_tracking_id)t.visual_tracking_id=c.detection.visual_tracking_id;
        t.last_observation_token=c.detection.visual_tracking_id;
        if(c.appearance.valid)t.appearance=c.appearance;
        return confirm(t,c.detection.class_id,c.detection.score);
    }
};
MultiTargetTracker::MultiTargetTracker() : impl_(std::make_unique<Impl>()) {}
MultiTargetTracker::~MultiTargetTracker()=default;
MultiTargetTracker::MultiTargetTracker(const MultiTargetTracker& o) : impl_(o.impl_?std::make_unique<Impl>(*o.impl_):nullptr) {}
MultiTargetTracker& MultiTargetTracker::operator=(const MultiTargetTracker& o) {if(this!=&o){MultiTargetTracker copy(o);swap(copy);}return *this;}
MultiTargetTracker::MultiTargetTracker(MultiTargetTracker&&) noexcept=default;
MultiTargetTracker& MultiTargetTracker::operator=(MultiTargetTracker&&) noexcept=default;
void MultiTargetTracker::swap(MultiTargetTracker& o) noexcept {impl_.swap(o.impl_);}
bool MultiTargetTracker::enabled() const noexcept {return impl_ && impl_->on;}
HRESULT MultiTargetTracker::start(std::uint64_t generation) {
    if(!generation)return E_INVALIDARG;
    if(enabled())return S_FALSE;
    try {auto next=std::make_unique<Impl>();next->on=true;next->generation=generation;next->tracks.reserve(kMemoryLimit);impl_.swap(next);return S_OK;}
    catch(const std::bad_alloc&){return E_OUTOFMEMORY;}
}
void MultiTargetTracker::stop() noexcept {if(impl_){impl_->on=false;impl_->tracks.clear();}}
void MultiTargetTracker::invalidate_sources() noexcept {
    if(impl_){impl_->tracks.clear();for(auto& s:impl_->sources)s={};}
}
void MultiTargetTracker::expire(std::uint64_t now) noexcept {if(enabled()){impl_->last_now=(std::max)(impl_->last_now,now);impl_->expire(impl_->last_now);}}
HRESULT MultiTargetTracker::update(const VideoFrame& frame,const std::vector<DetectionBatch>& batches,std::uint64_t now) {
    return update_impl(frame,batches,now,false);
}
HRESULT MultiTargetTracker::update_selected(const VideoFrame& frame,const std::vector<DetectionBatch>& batches,std::uint64_t now) {
    return update_impl(frame,batches,now,true);
}
HRESULT MultiTargetTracker::update_impl(const VideoFrame& frame,const std::vector<DetectionBatch>& batches,std::uint64_t now,bool selected) {
    if(!enabled())return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
    if(!frame.sequence || frame.width<=0 || frame.height<=0 || frame.width>16384 || frame.height>16384 ||
       frame.source_count>4 || batches.size()>4 || frame.source_canvas_width!=frame.width || frame.source_canvas_height!=frame.height ||
       now<impl_->last_now)return E_INVALIDARG;
    const RECT bounds{0,0,frame.width,frame.height};
    std::array<bool,4> slots{},seen_batches{};
    for(unsigned int i=0;i<frame.source_count;++i){const auto& s=frame.sources[i];if(!s.sequence)continue;
        if(s.slot< -1 || s.slot>3 || (s.slot==-1 && (frame.source_count!=1 || s.sequence!=frame.sequence || s.received_tick!=frame.received_tick || s.received_utc!=frame.received_utc)) || slots[(std::max)(0,s.slot)] || !s.session || s.source_id.empty() || s.source_id.size()>32768 ||
           s.width<=0 || s.height<=0 || !valid_rect(s.image_rect,bounds))return E_INVALIDARG;
        slots[(std::max)(0,s.slot)]=true;
    }
    std::size_t selected_count=0;
    for(const auto& b:batches){const auto& s=b.source;bool found=false;
        selected_count+=b.objects.size();if(selected && selected_count>kVisibleLimit)return E_INVALIDARG;
        for(unsigned int i=0;i<frame.source_count;++i)if(exact(s,frame.sources[i])){found=true;break;}
        if(!found || s.slot< -1 || s.slot>3 || !slots[(std::max)(0,s.slot)] || seen_batches[(std::max)(0,s.slot)] || b.objects.size()>128)return E_INVALIDARG;
        seen_batches[(std::max)(0,s.slot)]=true;
        for(const auto& d:b.objects)if(!valid_rect(d.roi,s.image_rect) || d.class_id< -1 || d.class_id>79 || !std::isfinite(d.score) || d.score<0 || d.score>1)return E_INVALIDARG;
    }
    // A trusted template token is unique across this input and remembered domains.
    // Conflicting evidence is rejected transactionally rather than assigned by order.
    for(const auto& batch:batches)for(const auto& d:batch.objects)if(d.visual_tracking_id){
        unsigned observations=0;
        for(const auto& other:batches)for(const auto& candidate:other.objects)
            if(candidate.visual_tracking_id==d.visual_tracking_id)++observations;
        if(observations!=1)return E_INVALIDARG;
        unsigned identities=0;
        for(const auto& t:impl_->tracks)if(!t.retired&&t.visual_tracking_id==d.visual_tracking_id){
            ++identities;const int expected=t.value.class_id<0?t.pending_class:t.value.class_id;
            if(!domain(t.value.source,batch.source)||t.value.frame_width!=frame.width||t.value.frame_height!=frame.height||
               (expected>=0&&d.class_id>=0&&expected!=d.class_id))return E_INVALIDARG;
        }
        if(identities>1)return E_INVALIDARG;
    }
    try {
        Impl next=*impl_;next.tracks.reserve(kMemoryLimit);next.last_now=now;next.expire(now);
        // Missing slots invalidate visibility immediately; identity memory remains bounded.
        for(auto& t:next.tracks)if(!slots[(std::max)(0,t.value.source.slot)])Impl::searching(t);
        // Domain metadata invalidates old leases even when new observations are stale.
        for(unsigned int i=0;i<frame.source_count;++i){const auto& s=frame.sources[i];if(!s.sequence)continue;
            auto& old=next.sources[(std::max)(0,s.slot)];
            if(old.active && (!domain(old.value,s) || old.canvas_width!=frame.width || old.canvas_height!=frame.height)) {
                next.tracks.erase(std::remove_if(next.tracks.begin(),next.tracks.end(),[&](const Impl::Track& t){return (std::max)(0,t.value.source.slot)==(std::max)(0,s.slot);}),next.tracks.end());old.active=false;
            }
        }
        std::array<std::uint64_t,kVisibleLimit> supported{};std::size_t support_count=0;
        struct DeferredBirths {const VideoFrameSource* source=nullptr;std::vector<Candidate> candidates;};
        std::array<DeferredBirths,4> deferred;std::size_t deferred_count=0;
        // Both entrypoints share birth policy; selected admission waits for all revocations.
        auto admit=[&](const std::vector<Candidate>& candidates,const VideoFrameSource& s) {
            for(const auto& c:candidates){if(c.used || c.detection.score<kHighScore || next.visible_count()>=kVisibleLimit)continue;
                if(next.tracks.size()==kMemoryLimit){auto oldest=next.tracks.end();for(auto it=next.tracks.begin();it!=next.tracks.end();++it)
                    if(it->value.state==AutoTrackState::Searching && (oldest==next.tracks.end() || it->value.last_seen_tick<oldest->value.last_seen_tick))oldest=it;
                    if(oldest==next.tracks.end())continue;next.tracks.erase(oldest);
                }
                if(next.ordinals[80]==kMax)continue;
                Impl::Track t;t.value.mode_generation=next.generation;t.value.source=s;t.value.roi=c.detection.roi;t.value.state=AutoTrackState::Visible;
                t.value.frame_width=frame.width;t.value.frame_height=frame.height;
                t.value.class_ordinal=++next.ordinals[80];t.value.position_revision=1;t.value.visibility_revision=1;t.value.last_seen_tick=s.received_tick;
                t.appearance=c.appearance;t.visual_tracking_id=c.detection.visual_tracking_id;t.last_observation_token=c.detection.visual_tracking_id;t.pending_class=c.detection.class_id;t.confirmations=c.detection.class_id<0?0:1;next.tracks.push_back(std::move(t));
            }
        };
        for(const auto& b:batches) {
            const auto& s=b.source;auto& previous=next.sources[(std::max)(0,s.slot)];
            if(!fresh(s.received_tick,now))continue;
            const bool frozen=selected && previous.active && exact(previous.value,s);
            if(previous.active && domain(previous.value,s) && s.sequence<=previous.value.sequence && !frozen)continue;
            if(previous.active && s.received_tick<previous.value.received_tick)continue;
            std::vector<Candidate> candidates;candidates.reserve(b.objects.size());
            // Suppress only strong same-class duplicates or contained local fragments.
            for(std::size_t i=0;i<b.objects.size();++i){const auto& d=b.objects[i];if(d.score<kLowScore)continue;bool duplicate=false;
                for(std::size_t j=0;j<b.objects.size();++j){if(i==j)continue;const auto& other=b.objects[j];if(other.class_id!=d.class_id || other.score<kLowScore)continue;
                    const double ratio=area(d.roi)/area(other.roi);
                    const bool preferred=other.score>d.score || (other.score==d.score && (area(other.roi)>area(d.roi) || (area(other.roi)==area(d.roi) && j<i)));
                    if((preferred && iou(d.roi,other.roi)>=.65) ||
                       (ratio<=.65 && intersection(d.roi,other.roi)/area(d.roi)>=.90 && other.score>=kHighScore && d.score<=other.score+.10f)){duplicate=true;break;}
                }
                if(!duplicate)candidates.push_back({d,describe(frame,d.roi),false});
            }
            std::stable_sort(candidates.begin(),candidates.end(),[](const Candidate& a,const Candidate& b){return a.detection.score>b.detection.score;});
            std::array<bool,kMemoryLimit> matched{};
            const auto original_count=next.tracks.size();
            // High candidates associate first; low candidates only retain a recent visible identity.
            for(int stage=0;stage<2;++stage) {
                std::array<std::array<double,128>,kMemoryLimit> costs{};
                for(auto& row:costs)row.fill(2);
                for(std::size_t ti=0;ti<original_count;++ti){const auto& t=next.tracks[ti];if(t.retired || matched[ti] || !domain(t.value.source,s) || (frozen && (t.value.state!=AutoTrackState::Visible || !exact(t.value.source,s))))continue;
                    for(std::size_t ci=0;ci<candidates.size();++ci){const auto& c=candidates[ci];if(c.used || (c.detection.score>=kHighScore)!=(stage==0))continue;
                        // Replayed pixels can retain only their original visible pair, never observe anew.
                        if(frozen && (!rect_equal(t.value.roi,c.detection.roi) || t.last_observation_token!=c.detection.visual_tracking_id))continue;
                        const double overlap=iou(t.value.roi,c.detection.roi), app=distance(t.appearance,c.appearance);
                        const int expected=t.value.class_id<0?t.pending_class:t.value.class_id;
                        const bool compatible=expected<0 || c.detection.class_id<0 || expected==c.detection.class_id;
                        const bool recent=t.value.state==AutoTrackState::Visible && fresh(t.value.last_seen_tick,now);
                        // A fresh weak observation may bridge age expiry, never explicit absence.
                        const bool age_bridge=t.age_expired && t.value.last_seen_tick<=now && now-t.value.last_seen_tick<=1000 &&
                            t.appearance.valid && c.appearance.valid && app<=.12 && overlap>=.70;
                        // A strong class observation can bridge a brief scheduling gap with normal appearance tolerance.
                        const bool strong_age_bridge=stage==0&&expected>=0&&expected==c.detection.class_id&&t.age_expired&&
                            t.value.last_seen_tick<=now&&now-t.value.last_seen_tick<=1000&&t.appearance.valid&&c.appearance.valid&&app<=.38&&overlap>=.50;
                        if(stage==1 && (!(recent||age_bridge) || !compatible || overlap<.30))continue;
                        bool allowed=false;double cost=2;
                        // Only an exact, unique high-score fresh template can bypass sparse histograms.
                        if(stage==0&&compatible&&c.detection.visual_tracking_id&&
                           c.detection.visual_tracking_id==t.visual_tracking_id){allowed=true;cost=-1;}
                        else if((recent||age_bridge||strong_age_bridge) && overlap>=.30 && (compatible || overlap>=.70) && (!t.appearance.valid || !c.appearance.valid || app<=.38)) {allowed=true;cost=.60*(1-overlap)+.40*(t.appearance.valid&&c.appearance.valid?app:0);}
                        // Full-domain recovery requires visual evidence and a unique bidirectional match.
                        else if(stage==0 && compatible && t.appearance.valid && c.appearance.valid && app<=.12 &&
                                (std::min)(area(t.value.roi),area(c.detection.roi))/(std::max)(area(t.value.roi),area(c.detection.roi))>=.50) {allowed=true;cost=.40+app;}
                        if(allowed)costs[ti][ci]=cost+(compatible?0:.20);
                    }
                }
                if(stage==0){
                    // Keep a plausible confirmed class match ahead of overlapping generic memories.
                    for(std::size_t ci=0;ci<candidates.size();++ci){const auto cls=candidates[ci].detection.class_id;if(cls<0)continue;
                        bool typed=false;for(std::size_t ti=0;ti<original_count;++ti)if(next.tracks[ti].value.class_id==cls&&costs[ti][ci]<2){typed=true;break;}
                        if(typed)for(std::size_t ti=0;ti<original_count;++ti)if(next.tracks[ti].value.class_id!=cls)costs[ti][ci]=2;
                    }
                    for(std::size_t ti=0;ti<original_count;++ti){const auto cls=next.tracks[ti].value.class_id;if(cls<0)continue;
                        bool typed=false;for(std::size_t ci=0;ci<candidates.size();++ci)if(candidates[ci].detection.class_id==cls&&costs[ti][ci]<2){typed=true;break;}
                        if(typed)for(std::size_t ci=0;ci<candidates.size();++ci)if(candidates[ci].detection.class_id!=cls)costs[ti][ci]=2;
                    }
                }
                // Mutual best plus margin avoids greedy ordering and ambiguous identity claims.
                for(std::size_t ti=0;ti<original_count;++ti){if(matched[ti] || next.tracks[ti].retired)continue;std::size_t best=candidates.size();double a=2,best_other=2;
                    for(std::size_t ci=0;ci<candidates.size();++ci){const auto v=costs[ti][ci];if(v<a){best_other=a;a=v;best=ci;}else best_other=(std::min)(best_other,v);}
                    if(best==candidates.size() || a>=2 || best_other-a<.08)continue;
                    double competitor=2;for(std::size_t j=0;j<original_count;++j)if(j!=ti)competitor=(std::min)(competitor,costs[j][best]);
                    if(competitor-a<.08)continue;
                    if(!selected && next.tracks[ti].value.state==AutoTrackState::Searching && next.visible_count()>=kVisibleLimit)continue;
                    if(frozen || next.observe(next.tracks[ti],candidates[best],s)){
                        matched[ti]=true;candidates[best].used=true;
                        if(selected)supported[support_count++]=next.tracks[ti].value.track_id;
                    }
                }
            }
            for(std::size_t i=0;i<original_count;++i)if(!matched[i] && domain(next.tracks[i].value.source,s))Impl::searching(next.tracks[i]);
            next.tracks.erase(std::remove_if(next.tracks.begin(),next.tracks.end(),[](const Impl::Track& t){return t.retired;}),next.tracks.end());
            if(selected && !frozen){deferred[deferred_count++]={&s,std::move(candidates)};}
            else if(!selected)admit(candidates,s);
            if(frozen)continue;
            previous.value=s;previous.active=true;previous.canvas_width=frame.width;previous.canvas_height=frame.height;
        }
        if(selected){
            // Preserve age-only expiry when stale work supplied no fresh negative observation.
            for(auto& t:next.tracks)if(std::find(supported.begin(),supported.begin()+support_count,t.value.track_id)==supported.begin()+support_count)Impl::searching(t,t.age_expired);
            for(std::size_t i=0;i<deferred_count;++i)admit(deferred[i].candidates,*deferred[i].source);
        }
        next.tracks.erase(std::remove_if(next.tracks.begin(),next.tracks.end(),[](const Impl::Track& t){return t.retired;}),next.tracks.end());
        std::size_t births=0;for(const auto& t:next.tracks)if(!t.value.track_id)++births;
        // All allocations finish before reserving IDs or mutating live state.
        auto committed=std::make_unique<Impl>(std::move(next));
        std::uint64_t first=0;if(!reserve_ids(births,first))return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        for(auto& t:committed->tracks)if(!t.value.track_id){t.value.track_id=first;if(first!=kMax)++first;}
        impl_.swap(committed);return S_OK;
    }catch(const std::bad_alloc&){return E_OUTOFMEMORY;}
}
std::vector<AutoTrackSnapshot> MultiTargetTracker::snapshot(std::uint64_t now) const {
    std::vector<AutoTrackSnapshot> result;if(!enabled())return result;result.reserve(impl_->tracks.size());
    now=(std::max)(now,impl_->last_now);
    for(const auto& t:impl_->tracks){auto value=t.value;
        if(!fresh(value.last_seen_tick,now) && value.state==AutoTrackState::Visible){if(value.visibility_revision==kMax)continue;value.state=AutoTrackState::Searching;++value.visibility_revision;}
        result.push_back(std::move(value));
    }return result;
}
HRESULT MultiTargetTracker::snapshot(std::uint64_t now,std::vector<AutoTrackSnapshot>& output) const {
    try{auto result=snapshot(now);output.swap(result);return S_OK;}catch(const std::bad_alloc&){return E_OUTOFMEMORY;}
}
}


