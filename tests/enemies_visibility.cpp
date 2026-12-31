// Replay the production input path. The CSV preserves pre-rollback reasons
// that cannot be reconstructed from the surviving objects on a display page.
#include "game/shop/Encounter.hpp"
#include "game/shop/Corner.hpp"
#include "game/render/VisibilityTrace.hpp"
#include "system/Hud.hpp"
#include <cassert>
#include <cstdio>

namespace {
using namespace shop;
RenderFrame frame;
LightingFrame lights;
MapDepthFrame depth;
ObjFrame page;

void sample(const char* name,int tic,World& world,Status& status) {
    for (auto& slot:visibility::slots) slot={};
    world.Render(frame,lights,depth,&page);
    status.project(world);
    hud::effects(page,status);
    const auto& plan=world.spritePlan;
    const auto& d=world.spriteDiagnostics;
    assert(d.peakCycles<=ObjScanlineCycles && d.entries+hudEntries<=MaxObjEntries);
    for (int i=0;i<=KaneSlot;++i) {
        const auto& r=visibility::slots[i];
        const bool guard=i<Status::slots;
        std::printf("%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%s,%d,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
                    name,tic,i,world.heading.backward,guard && (plan.guardBodies&(1<<i)),
                    guard ? plan.guardBeat[i] : -1,plan.guardDrop[i],r.x,r.z,r.left,r.top,
                    r.right,r.bottom,r.actor,r.masked,r.shadow,r.cx,r.cy,r.width,r.height,
                    d.droppedObjects,d.peakCycles,d.entries,d.fragmentBytes,d.matrices);
    }
}

// A fatal hit while ducking leaves a nonzero targeting offset. The receiver
// in this open aisle stays at the same height throughout the collapse.
void coveredDeath() {
    World w;
    Status s;
    s.reset(w);
    s.alerted=true;
    auto place=[&](int i,int z) {
        auto& a=w.actor(i);
        a.sector=2;
        a.x=WorldX::fromRaw(-5*256);
        a.z=MapCoord::fromRaw(z*256);
        a.y=MapCoord::fromRaw(turns::elbow::groundAt(a.x.raw(),a.z.raw()));
    };
    place(playerSlot,-12);
    place(0,-4);
    s.runner.ground=w.actor(playerSlot).y.raw();
    s.cover={};
    s.cover.probe(w,s);
    s.follow(w,0,true);
    s.tactics[0].duck=rise;
    w.spritePlan.guardDrop[0]=rise*duckStep;
    s.animate(w);
    sample("covered",0,w,s);
    const bool killed=s.damageGuard(w,0,2);
    assert(killed && s.tactics[0].death==GuardDeath::Covered);
    for (int tic=1;tic<=collapseTicks+2;++tic) {
        s.animate(w);
        sample("covered",tic,w,s);
        assert(!w.actor(0).active && !s.enemies[0].health);
        s.tactics[0].age();
    }
}
}

int main() {
    shop::prepareCorner();
    std::puts("route,tic,slot,backward,dead,beat,duck,x,z,left,top,right,bottom,actor,masked,"
              "shadow,cx,cy,width,height,drops,peak,entries,bytes,matrices");
    coveredDeath();
    char name[96];
    int commands;
    while (std::scanf("%95s %d",name,&commands)==2) {
        World w;
        shop::Session game;
        unsigned previous=0;
        int tic=0;
        while (commands--) {
            unsigned keys,count;
            if (std::scanf("%u %u",&keys,&count)!=2) return 2;
            while (count--) {
                game.input(w,keys,keys&~previous);
                previous=keys;
                sample(name,tic++,game.view(w),game.viewed());
            }
        }
    }
}
