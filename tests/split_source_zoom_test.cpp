#include "frame_zoom.h"
#include "split_compositor.h"
#include <cassert>
int main() {
    tycapture::VideoFrame a{},b{},baseline{},zoomed{};
    a.width=b.width=4; a.height=b.height=4; a.stride=b.stride=12;
    a.pixels.resize(48); b.pixels.resize(48);
    for (int y=0;y<4;++y) for(int x=0;x<4;++x) {
        a.pixels[y*12+x*3]=static_cast<unsigned char>(y*4+x);
        b.pixels[y*12+x*3]=static_cast<unsigned char>(100+y*4+x);
    }
    assert(SUCCEEDED(tycapture::compose_split_frame({&a,&b},2,8,4,baseline)));
    assert(SUCCEEDED(tycapture::zoom_frame(a,200)));
    assert(SUCCEEDED(tycapture::compose_split_frame({&a,&b},2,8,4,zoomed)));
    assert(zoomed.pixels[0]==5 && baseline.pixels[0]==0);
    for(int y=0;y<4;++y) for(int x=4;x<8;++x) for(int c=0;c<3;++c)
        assert(zoomed.pixels[y*zoomed.stride+x*3+c]==baseline.pixels[y*baseline.stride+x*3+c]);

    // A four-cell layout must alter only the selected source.
    tycapture::VideoFrame sources[4];
    for(int slot=0;slot<4;++slot) {
        sources[slot].width=4; sources[slot].height=4; sources[slot].stride=12;
        sources[slot].pixels.resize(48);
        for(int y=0;y<4;++y) for(int x=0;x<4;++x)
            sources[slot].pixels[y*12+x*3]=static_cast<unsigned char>(slot*40+y*4+x);
    }
    assert(SUCCEEDED(tycapture::compose_split_frame({&sources[0],&sources[1],&sources[2],&sources[3]},4,8,8,baseline)));
    assert(SUCCEEDED(tycapture::zoom_frame(sources[2],200)));
    assert(SUCCEEDED(tycapture::compose_split_frame({&sources[0],&sources[1],&sources[2],&sources[3]},4,8,8,zoomed)));
    assert(baseline.pixels[4*baseline.stride]==80 && zoomed.pixels[4*zoomed.stride]==85);
    for(int y=0;y<8;++y) for(int x=0;x<8;++x) {
        if(y>=4 && x<4) continue;
        for(int c=0;c<3;++c) assert(zoomed.pixels[y*zoomed.stride+x*3+c]==baseline.pixels[y*baseline.stride+x*3+c]);
    }
}
