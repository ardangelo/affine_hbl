// Link as for enemies_combat.cpp. No rendering clock or input replay required.
#include "game/shop/Encounter.hpp"
#include "game/shop/Corner.hpp"
#include "game/render/Elbow.hpp"
#include "math/trig.hpp"
#include "system/Hud.hpp"
#include "build/guard_art.hpp"
#include <cassert>
#include <cstdio>

namespace {
using namespace shop;
using B=GuardBeat;
namespace room=turns::elbow;
constexpr int q=256;
void place(Mobj& a,int x,int z) {
    a.sector=2;
    a.x=WorldX::fromRaw(x);
    a.y=MapCoord::fromRaw(room::groundAt(x,z));
    a.z=MapCoord::fromRaw(z);
}

void guardTravel(World& w) {
    Status s;
    s.reset(w);
    s.alerted=true;
    auto& p=w.actor(playerSlot);
    place(p,-5*q,-9*q);
    unsigned masks[2]{};
    for (int tic=0;tic<22;++tic) {
        const Mobj old[]={w.actor(0),w.actor(1)};
        const int prior[]={s.tactics[0].stride,s.tactics[1].stride};
        s.maneuver(w);
        s.animate(w);
        for (int i=0;i<2;++i) {
            const auto& a=w.actor(i);
            const auto& t=s.tactics[i];
            const int dx=a.x.raw()-old[i].x.raw(),dz=a.z.raw()-old[i].z.raw();
            assert(t.moving==bool(dx || dz));
            if (!t.moving) {
                assert(t.stride==prior[i]);
                continue;
            }
            const int distance=(t.stride-prior[i])&1023;
            assert(__builtin_abs(distance-int(usqrt(dx*dx+dz*dz)))<=2);
            assert(a.facing==cordicAtan2(dx,dz));
            assert(t.running==!i);
            const int phase=w.spritePlan.guardBeat[i]-int(i ? B::Walk0 : B::Run0);
            assert(phase==t.stride>>8);
            masks[i]|=1u<<phase;
        }
    }
    assert(masks[0]==15 && masks[1]==15);
    const auto old=s.tactics[1].stride;
    place(p,11*q,80*q);
    s.selectPosts(w);
    assert(!s.tactics[1].stride && s.dormant[1].tactic.stride==old);
    place(p,-5*q,-9*q);
    s.selectPosts(w);
    assert(s.tactics[1].stride==old);
}

void shots(World& w) {
    Status s;
    s.reset(w,true);
    s.alerted=true;
    s.ceaseFire=0;
    s.cover={};
    auto& p=w.actor(playerSlot);
    place(p,-7*q,-12*q);
    auto& k=s.teammate.actor;
    place(k,-5*q,-10*q);
    auto& a=w.actor(0);
    place(a,-5*q,-4*q);
    auto& t=s.tactics[0];
    auto& g=s.enemies[0];
    g.untilShot=13;
    s.counterattack(w);
    assert(t.aimKane && g.untilShot==12 && a.facing==angle180);
    place(k,-7*q,-10*q);
    for (int n=12;n;--n) {
        s.maneuver(w);
        assert(a.facing==angle180 && t.beat(n)==(n>8 ? B::Lift : B::Aim));
        s.counterattack(w);
    }
    assert(g.untilShot==22 && s.incoming[0].blocked && s.incoming[0].surface);
    for (int n=0;n<dischargeTicks;++n) {
        s.maneuver(w);
        assert(a.facing==angle180);
        assert(t.beat(g.untilShot)==(n<2 ? B::Fire : B::Recoil));
        t.age();
    }
    assert(!t.discharge && t.beat(g.untilShot)==B::Peek);
    t.bursts=2;
    assert(t.beat(cycle-8)==B::Reload1 && t.beat(cycle-20)==B::Reload2);
    assert(t.beat(cycle-32)==B::Reload3 && t.beat(cycle-40)==B::Low);
}

void coverAndDefeat(World& w) {
    for (int i=0;i<3;++i) {
        Status s;
        s.reset(w);
        s.alerted=true;
        place(w.actor(playerSlot),-5*q,-9*q);
        auto& t=s.tactics[0];
        auto& g=s.enemies[0];
        if (i==1) s.maneuver(w);
        if (i==2) {
            g.untilShot=cycle;
            t.bursts=2;
            for (int d=1;d<=rise;++d) {
                s.maneuver(w);
                assert(t.duck==d && w.spritePlan.guardDrop[0]==d*duckStep);
                assert(t.beat(g.untilShot)==(d==rise ? B::Crouch : B::Dip));
            }
            g.untilShot=cycle-40;
            s.maneuver(w);
            assert(t.beat(g.untilShot)==B::Peek);
        }
        assert(s.damageGuard(w,0,2));
        constexpr B keys[][3]={{B::Flinch,B::Back1,B::Back2},
                               {B::Stagger,B::Buckle,B::Fall},
                               {B::Kneel,B::Slump1,B::Slump2}};
        for (int n=0;n<collapseTicks;++n) {
            s.animate(w);
            assert(!w.actor(0).active && w.spritePlan.guardCollapse[0]==collapseTicks-n);
            if (n%6==0) assert(w.spritePlan.guardBeat[0]==unsigned(keys[i][n/6]));
            t.age();
        }
        s.animate(w);
        assert(!w.spritePlan.guardCollapse[0] && !w.actor(0).active);
        assert((w.spritePlan.guardBodies&1) && w.spritePlan.guardBeat[0]==unsigned(keys[i][2]));
    }
}

// The same front-facing post in a clear aisle must publish the exact
// requested cell on the OBJ page. Rotate the actor around the grounded
// pivot, then verify a collision drop cannot also lower the illustration.
void drawings(World& w) {
    Status s;
    s.reset(w);
    s.alerted=true;
    auto& p=w.actor(playerSlot);
    place(p,-5*q,-12*q);
    s.runner.ground=p.y.raw();
    s.cover={};
    s.cover.probe(w,s);
    s.follow(w,0,true);
    auto& a=w.actor(0);
    place(a,-5*q,-4*q);
    s.animate(w);
    RenderFrame frame{};
    LightingFrame lights{};
    MapDepthFrame depth{};
    ObjFrame page{};
    auto draw=[&](unsigned beat,unsigned view) {
        w.spritePlan.guardBeat[0]=beat;
        a.facing=angle180-Angle{uint16_t(view*8192)};
        w.Render(frame,lights,depth,&page);
        const unsigned row=view>4 ? 8-view : view;
        assert(page.portal.guards.source[0]==enemyArt::drawing(false,row,beat,view>4).pixels);
        for (unsigned i=0;i<page.actorCount;++i)
            if (!(page.oam[i].attr2&1023)) {
                if (beat==unsigned(B::Fire)) assert((page.oam[i].attr2>>12)==15);
                return int(page.oam[i].attr0&255);
            }
        return -1;
    };
    for (unsigned beat=0;beat<=unsigned(B::Slump2);++beat) assert(draw(beat,0)>=0);
    for (unsigned view=1;view<8;++view) assert(draw(unsigned(B::Aim),view)>=0);
    const int y=draw(unsigned(B::Crouch),0);
    w.spritePlan.guardDrop[0]=rise*duckStep;
    assert(y==draw(unsigned(B::Crouch),0));
    w.spritePlan.guardDrop[0]=0;
    assert(s.damageGuard(w,0,2));
    for (int n=0;n<120;++n) s.tactics[0].age();
    s.animate(w);
    assert(w.spritePlan.guardBeat[0]==unsigned(B::Back2));
    assert(draw(w.spritePlan.guardBeat[0],0)>=0 && !a.active);

    // Straddle a view boundary. The two eye positions would choose
    // different weapon sides if the corpse still faced the orbit eye.
    a.facing=angle180-Angle{4096};
    const auto center=w.camera.x;
    const uint16_t* settled=nullptr;
    for (int side=-1;side<=1;side+=2) {
        w.camera.x=center+WorldX::fromRaw(side*q);
        w.Render(frame,lights,depth,&page);
        auto* pixels=page.portal.guards.source[0];
        assert(pixels && (!settled || settled==pixels));
        settled=pixels;
    }
    w.camera.x=center;
}

// Effects must survive a hidden HUD, respect the ray buffer and sort
// behind nearer actors even when two different shots land together.
void impacts() {
    Status s{};
    RenderFrame frame{};
    MapDepthFrame depth{};
    ObjFrame page{};
    auto& scene=room::laserView;
    scene={};
    scene.frame=&frame;
    scene.planes=&depth;
    auto& ray=scene.rays[60*room::stride];
    auto& row=depth.rows[80];
    row.frontQ16=row.backQ16=8192*256;
    scene.count=1;
    scene.layers[0]={1600,1,0};
    s.tactics[0].discharge=6;
    auto& hit=s.incoming[0];
    hit.surface=true;
    hit.x=120;
    hit.y=80;
    hit.inv=(1u<<22)/2048;
    ray=1024;
    hud::effects(page,s);
    assert(!page.entryCount);
    ray=2048;
    hit.surface=false;
    hud::effects(page,s);
    assert(!page.entryCount);
    hit.surface=true;
    s.outgoing=hit;
    s.outgoing.inv=(1u<<22)/1024;
    s.surfaceLife=3;
    page.actorCount=page.entryCount=1;
    page.oam[0].attr2=17;
    hud::effects(page,s);
    const unsigned base=FirstStreamTile+generated::assets::streamTiles;
    assert(page.entryCount==3 && page.oam[1].attr2==17);
    assert((page.oam[0].attr2&1023)==base+43);
    assert((page.oam[2].attr2&1023)==base+42);
    scene={};
}

void projection(World& w) {
    for (unsigned i=0;i<8;++i) {
        Angle turn{uint16_t(i*8192)};
        assert(guardDirection(turn,turn)==0);
        assert(guardDirection(turn,turn+angle90)==2);
        assert(guardDirection(turn,turn-angle90)==6);
        assert(guardDirection(turn,turn+angle180)==4);
    }
    Status s;
    s.reset(w);
    s.tactics[0].discharge=1;
    auto& end=s.incoming[0];
    end.surface=true;
    end.point={0,0,8*q};
    displayed={0,0,4096,0,0,128,80};
    s.animate(w);
    w.spriteDiagnostics={};
    s.project(w);
    assert(w.spritePlan.surfaceImpact && s.enemies[0].x==-256);
    assert(end.x==120 && end.y==80 && end.inv==(1u<<22)/(8*q));
    s.tactics[0].age();
    s.animate(w);
    s.project(w);
    assert(!w.spritePlan.surfaceImpact && end.x==-256 && end.y==-256 && !end.inv);
}
}

int main() {
    shop::prepareCorner();
    World w;
    guardTravel(w);
    shots(w);
    coverAndDefeat(w);
    drawings(w);
    projection(w);
    impacts();
    std::puts("Guard travel, facing, shot timing, cover, defeat and impact projection passed.");
}
