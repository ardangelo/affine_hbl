#include "tools/play/host.cpp"
#include "game/shop/Corner.cpp"
#include <cstdio>

#include <cassert>
int main(int argc,char**) {
    using namespace shop;
    restart();
    bool reverse=false;
    int low=0,hit=0;
    for (int i=0;i<360;++i) {
        auto& p=world->actor(playerSlot);
        bool flip=!reverse && p.z.raw()>60*256;
        if (flip) reverse=true;
        const bool vault=status.runner.canVault && (status.runner.landing<p.z.raw())==reverse;
        ::advance((flip ? Reload|Back : Push|Sprint) | (argc>1 ? HandCam : 0) | (vault ? Action : 0));
        paint();
        auto& v=displayed;
        if(v.phase) {
            ++low;
            hit+=v.focal==turns::elbow::lens;
            int missed=0;
            for(int y=0;y<160;++y)
                for(int x=0;x<240;++x)
                    missed+=pixels[240*y+x]!=pixels[240*(y&~1)+(x&~1)];
            fprintf(stderr,"tic=%d phase=%d f=%d bad=%d\n",i,v.phase,v.focal,missed);
            assert(!missed);
        }
        fwrite(pixels,1,sizeof pixels,stdout);
    }
    fprintf(stderr,"lens matches %d of %d\n",hit,low);
    assert(low==18);
}
