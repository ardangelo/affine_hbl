// Compare the optimized cartridge actor pass to direct scalar arithmetic.
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "game/render/Sprites.cpp"

namespace {
void projection() {
    // Both signs arise from mirrored art. Include fallback divisors,
    // exact multiples, and quotients on either side of a pixel boundary.
    for (int d=1;d<=2060;++d) {
        for (int x=-32;x<=32;++x) {
            const int n=256*x;
            assert(pixelRatio(n,d)==n/d);
            assert(pixelRatio(n,-d)==n/(-d));
            assert(artRatio(x,d)==fixedRatioQ16(x,d));
            assert(artRatio(n,d)==fixedRatioQ16(n,d));
            assert(artRatio(n,-d)==fixedRatioQ16(n,-d));
        }
        for (int n : {-65537,-32768,-32767,32767,32768,65537})
            assert(artRatio(n,d)==fixedRatioQ16(n,d));
        for (int r=-1;r<=1;++r) {
            const int n=1000000*d+r;
            assert(pixelRatio(n,d)==n/d);
            assert(pixelRatio(-n,d)==(-n)/d);
        }
    }
}

void clippedPartner() {
    static ObjFrame page;
    using namespace turns::elbow;
    uint8_t bottom[64];
    for (auto& v:bottom) v=64;
    // The partner overlaps a wall stop, a clear ray and a staircase
    // of openings whose first foreground hit is in the overflow list.
    for (int i=44;i<76;++i) {
        auto* ray=page.portal.words+i*stride;
        ray[0]=i==44 ? 0 : 2048;
        if (i==45) continue;
        ray[0]|=stride<<16;
        for (int j=1;j<stride;++j) ray[j]=2048;
        sight[i].extra[0]=512|((i-22)<<16);
    }
    bool cut=false;
    assert(clipPartner(page,1024,0,120,80,256,256,88,152,111,
                       runner64::kaneBounds,bottom,cut));
    assert(cut);
    for (int u=0;u<64;++u)
        assert(bottom[u]==(u<2 ? 0 : u<4 ? 64 : (u&~1)-4));

    const auto* start=runner64::starts+runner64::supportLayout[1];
    const auto* upper=runner64::entries+32*start[0];
    const auto* lower=runner64::entries+32*start[1];
    uint32_t full[512], cropped[512];
    copyKane(full,upper,lower,0,8,64);
    drawKane(cropped,upper,lower,bottom,0,8,64);
    for (int y=0;y<64;++y) for (int x=0;x<64;++x) {
        const int at=(y>>3)*64+(x>>3)*8+(y&7);
        const unsigned mask=15u<<(4*(x&7));
        assert((cropped[at]&mask)==(y<bottom[x] ? full[at]&mask : 0));
    }
}

void compareRows(const int (&rows)[160]) {
    assert(scratch.count>0 && scratch.count<=160);
    assert(scratch.runs[0].first==0 && scratch.runs[scratch.count].first==160);
    for (int i=0;i<scratch.count;++i) {
        const auto run=scratch.runs[i];
        const auto end=scratch.runs[i+1].first;
        assert(run.first<end);
        for (int y=run.first;y<end;++y) assert(run.cost==rows[y]);
    }
}

void admission(bool contacts) {
    static ObjFrame page;
    static Mobj actors[MaxMobjs];
    static RenderFrame frame;
    static LightingFrame light;
    static MapDepthFrame depth;
    SpriteDiagnostics diag{};
    SpritePlan plan{};
    uint8_t edges[KaneSlot+1]{};
    plan.counterEdges=edges;
    plan.roomBanks=edges;
    plan.contacts=contacts;
    plan.foreground=true;
    plan.overlayCycles=96;
    page.wallCycles=448;
    page.entryCount=12;
    int rows[160]{};
    for (int y=0;y<160;++y)
        rows[y]=page.wallCycles+plan.overlayCycles-(y>=HudStart && y<HudEnd ? EdgeAllowance : 0);
    emitActors(level::runtime,Camera{},actors,frame,light,depth,page,diag,false,plan);
    compareRows(rows);
    // Exercise insertion, splitting, rejection and rollback against a
    // dense model. A rejected charge cannot consume the contact margin.
    for (int k=0;k<480;++k) {
        const int first=(k*53)%228-40;
        const int end=first+(8<<(k%5));
        const int cost=k%3==0 ? objCycles(64) : 8;
        const int margin=k%4==0 ? 72 : 0;
        const int lo=max(first,0), hi=min(end,160);
        bool fits=true;
        for (int y=lo;y<hi;++y) fits&=rows[y]+cost+margin<=ObjScanlineCycles;
        assert(charge(first,end-first,cost,margin)==fits);
        if (fits) for (int y=lo;y<hi;++y) rows[y]+=cost;
        compareRows(rows);
        if (fits && k%3!=1) {
            uncharge(first,end-first,cost);
            for (int y=lo;y<hi;++y) rows[y]-=cost;
            compareRows(rows);
        }
    }
}
}

int main() {
    projection();
    clippedPartner();
    admission(false);
    admission(true);
    std::puts("Actor projection, partner clipping, admission and rollback passed");
}
