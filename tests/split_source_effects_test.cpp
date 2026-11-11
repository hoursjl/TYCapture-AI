#include "split_source_effects.h"
#include "split_compositor.h"
#include <cassert>
int main() {
    tycapture::VideoFrame a{}; a.width=4; a.height=2; a.stride=12; a.sequence=19;
    a.pixels={1,0,0,2,0,0,3,0,0,4,0,0,5,0,0,6,0,0,7,0,0,8,0,0};
    assert(SUCCEEDED(tycapture::apply_split_source_effects(a,100,true)));
    assert(a.pixels[0]==4 && a.pixels[9]==1 && a.pixels[12]==8 && a.sequence==19);
    assert(SUCCEEDED(tycapture::apply_split_source_effects(a,100,true)) && a.pixels[0]==1 && a.pixels[9]==4);
    assert(SUCCEEDED(tycapture::apply_split_source_effects(a,200,true)) && a.pixels[0]==3 && a.pixels[9]==2);
    assert(FAILED(tycapture::apply_split_source_effects(a,401,false)));
    tycapture::VideoFrame left{}, right{}, before{}, after{};
    left.width=right.width=4; left.height=right.height=2; left.stride=right.stride=12;
    left.pixels={1,0,0,2,0,0,3,0,0,4,0,0,5,0,0,6,0,0,7,0,0,8,0,0};
    right.pixels=left.pixels;
    assert(SUCCEEDED(tycapture::compose_split_frame({&left,&right},2,8,4,before)));
    assert(SUCCEEDED(tycapture::apply_split_source_effects(left,100,true)));
    assert(SUCCEEDED(tycapture::compose_split_frame({&left,&right},2,8,4,after)));
    assert(before.pixels[before.stride]==1 && after.pixels[after.stride]==4);
    for(int y=0;y<4;++y) for(int x=4;x<8;++x) for(int c=0;c<3;++c)
        assert(before.pixels[y*before.stride+x*3+c]==after.pixels[y*after.stride+x*3+c]);
}
