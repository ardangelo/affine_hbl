// Run the production host, including the software sampler and the HUD.
#include "tools/play/host.cpp"
#include "game/render/ReflectedLight.hpp"
#include "game/render/Elbow.hpp"
#include "system/Packed8.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>

namespace e = turns::elbow;
static int fullPages, transitions;
static bool contactAt96;
static void playKeys(unsigned keys,int n) {
    for (int i=0;i<n;++i) {
        advance(keys|shop::HandCam);
        const auto previous=objects.paving.floorMap;
        paint();
        const auto page=objects.paving;
        assert(page.floorMap<20 && page.contactMap<34);
        transitions+=previous!=page.floorMap;
        if (objects.wallWordCount) {
            assert(objects.wallWordCount==304*8);
            ++fullPages;
        }
        for (int y=96;y<160;++y) {
            const auto& a=frame.affine[y];
            if (a.bg2X>=448*256 && a.bg2Y>=192*256 && a.bg2Y<304*256) {
                assert(unsigned(a.bg2X+239*a.bg2Pa-448*256)<64*256);
                assert(unsigned(a.bg2Y+239*a.bg2Pc-192*256)<112*256);
                if (y==96) contactAt96=true;
            }
        }
        const auto& s=activeStatus();
        assert(!s.drops && !s.rejects && !s.conflicts);
        for (int id : {0,1,2,3}) {
            const auto& a=world->actor(id);
            if (a.active) assert(e::inLane(2,a.x.raw(),a.z.raw(),shop::movement.body.radius));
        }
    }
}

// Strafe across P08 with the camera looking east. A single plane fitted
// to the step under the eye would move both texture origins every 20 cm.
static void checkLandings() {
    using namespace shop;
    restart();
    playKeys(0,2);
    playKeys(Push|Sprint,80);
    playKeys(0,15);
    for (int direction : {Right,Left}) {
        int checked=0;
        for (int i=0;i<133;++i) {
            playKeys(direction,1);
            const auto& v=displayed;
            const int x=v.x-e::shutterCenter;
            if (x<e::northAt(55) || x>e::northAt(51)) continue;
            ++checked;
            assert(v.cosine==4096 && !v.sine);
            for (int y : {88,104,120}) {
                const int dy=y-v.horizon;
                const auto lo=renderLayer(frame,y,0), hi=renderLayer(frame,y,1);
                const int lip=e::northAt(53)-5*e::treadRun+e::treadRun/2;
                const int cut=120+(lip-x)*dy/(v.y-e::lidY);
                assert(frame.flags[y]==3 && frame.window[y].winIn==0x3438);
                assert(!hi.left && hi.right==lo.left && lo.right==240);
                assert(__builtin_abs(hi.right-(cut<0 ? 0 : cut))<=1);
                const auto check=[&](AffineLayerLine a,int elevation,int origin,int distance) {
                    const int inverse=(65536+dy/2)/dy;
                    const int stride=((v.y-elevation)*inverse+128)>>8;
                    const int d=(stride*v.focal)>>8;
                    assert(distance==d*256);
                    const int world=512+v.z+origin*256+d;
                    // Undo the selected page transform and retain the
                    // exact projection checks on both sides of the lip.
                    if (a.Y>=64*256 && a.Y<192*256 && a.X>=288*256) {
                        constexpr int start[]={0,64,96,144};
                        const int page=objects.paving.floorMap;
                        assert((a.X|a.Y|a.PA)%2==0);
                        a.X=(a.X-288*256)/2+start[page%4]*256;
                        a.Y=(a.Y-64*256)/2+(320+32*(page/4))*256;
                        a.PA/=2;
                    } else if (a.Y>=192*256 && a.Y<304*256 && a.X>=448*256) {
                        const int page=objects.paving.contactMap;
                        assert(page>=24 && !a.PA && (a.X|a.Y)%4==0);
                        const int z=(a.X-448*256)/4+(344+8*(page-24))*256;
                        a.X=(a.Y-192*256)/4+128*256;
                        a.Y=z;
                        a.PA=(elevation==e::floorY ? frame.affine[y].bg2Pc : frame.affine[y].bg3Pc)/4;
                    }
                    assert(a.Y==320*256+192+((13*world)>>3));
                    assert(a.PA==(((13*stride)>>3)+128)/256);
                    assert(a.X+120*a.PA==148*256-((13*e::shutterCenter)>>3)+((13*v.x)>>3));
                };
                check(lo,e::floorY,64,depth.rows[y].frontQ16);
                check(hi,e::lidY,104,depth.rows[y].backQ16);
            }
        }
        assert(checked>12);
        playKeys(0,15);
        for (int y=0;y<160;++y)
            assert(frame.flags[y]==1 && frame.window[y].win1H==240 && !frame.window[y].win0V);
    }
}

int main() {
    checkLandings();
    using namespace shop;
    constexpr int q=256;
    for (int b=11;b<16;++b) for (int k:reflected::inks) {
        const auto warm=reflected::actor(5,b,k),green=reflected::actor(13,b,k);
        assert((green&31)<(warm&31) && ((green>>5)&31)>((warm>>5)&31));
    }
    // Same longitude, different floors. The stock alcove is beside
    // the stairs and west-facing rays into it stay on the upper plane.
    constexpr int middle=e::stairStart+2*e::treadRun;
    static_assert(e::stockCutaway(26*q,e::eastAt(62)-768));
    static_assert(!e::stockCutaway(15*q,middle));
    static_assert(e::onDeck(26*q,middle) && !e::onDeck(15*q,middle));
    static_assert(e::groundAt(26*q,middle)==e::lidY);
    static_assert(e::groundAt(15*q,middle)==e::floorY+2*e::treadRise);
    static_assert(e::onDeck(15*q,e::landing-e::treadRun/2));
    static_assert(!e::onDeck(15*q,e::landing-e::treadRun/2-1));
    auto pt=[](int x,int z,int y=768) { return e::contact(2,x*q,e::floorY+y,(z-64)*q); };
    for (int z=-30;z<16;++z) {
        assert(e::inLane(2,-5*q,z*q,q/2));
        assert(e::inLane(2,11*q,z*q,q/2));
    }
    assert(!e::screened(pt(-5,34),pt(-5,80)));
    assert(!e::screened(pt(11,34),pt(11,80)));
    assert(e::screened(pt(11,54),pt(-5,54)));
    assert(e::screened(pt(-5,54),pt(11,54)));
    assert(!e::screened(pt(-5,80),pt(11,80)));
    // A crouched opponent disappears behind the glass. A standing
    // opponent at the same location can still be hit.
    assert(e::screened(pt(-5,48,420),pt(-12,48,420)));
    assert(!e::screened(pt(-5,48),pt(-12,48)));
    e::Contact hit{};
    assert(e::blocked(pt(11,54),pt(-5,54),hit));
    assert(hit.x==e::shutterCenter+15*q/2);
    auto checkFlight=[](int x,int z,int dx,int dz,int y) {
        const auto a=e::contact(2,x,y,z),b=e::contact(2,x+dx,y,z+dz);
        e::Contact impact{};
        assert(e::screened(a,b) && e::blocked(a,b,impact));
        // A riser belongs to both closed shot volumes. Probe one
        // fixed-point unit to either side of that vertical face.
        const int u=impact.x-e::shutterCenter,v=impact.z-e::north+e::shutter.z;
        assert(e::groundAt(u+(dx!=0),v+(dz!=0))<y);
        assert(e::groundAt(u-(dx!=0),v-(dz!=0))>=y);
    };
    checkFlight(e::northAt(62),e::eastAt(24),0,-12*q,e::lidY+640);
    checkFlight(e::northAt(52),e::eastAt(31),-7*q,0,e::floorY+384);
    checkFlight(e::northAt(87),e::eastAt(92),-12*q,0,e::lidY+512);
    restart();
    assert(world->actor(playerSlot).y.raw()==e::floorY+20*e::treadRise);
    playKeys(Push|Sprint,80);
    assert(world->actor(playerSlot).y.raw()==e::lidY);
    playKeys(Reload|Right,1);
    playKeys(0,8);
    playKeys(Push|Sprint,52);
    playKeys(Push,5);
    assert(world->actor(playerSlot).y.raw()==e::floorY);
    // The lower apron is already visible while the dolly is still
    // above the upper floor. Follow a fixed Z all the way through P08.
    for (int i=0;i<36;++i) {
        const auto& v=displayed;
        const int x=v.x-e::shutterCenter;
        if (x>e::northAt(55) && x<e::northAt(50)) {
            assert(!v.cosine && v.sine==4096);
            const auto& a=frame.affine[88];
            assert(a.bg2Y+120*a.bg2Pc==320*256+192+((13*(512+v.z+64*256))>>3));
        }
        playKeys(Push|Sprint,1);
    }
    playKeys(Reload|Left,1);
    playKeys(0,8);
    playKeys(Push|Sprint,33);
    playKeys(Reload|Right,1);
    playKeys(0,8);
    playKeys(Push,6);
    const int z=world->actor(playerSlot).z.raw();
    playKeys(Action,1);
    playKeys(0,10);
    assert(activeStatus().cover.panel==2 && activeStatus().cover.attached);
    assert(!activeStatus().cover.lean() && world->actor(playerSlot).z.raw()==z);
    playKeys(Left,12);
    assert(activeStatus().cover.lean());
    // The short shop endcap has a solid face, with no sight over it.
    restart();
    auto& actor=world->actor(playerSlot);
    actor.x=WorldX::fromRaw(q);
    actor.z=MapCoord::fromRaw(-27*q);
    world->heading.rotate(0);
    auto& cover=activeStatus().cover;
    cover.probe(*world,activeStatus());
    assert(cover.near && !e::lowPanel(cover.nearbyPanel-1));
    assert(e::screened(pt(1,37),pt(1,39)));
    // The bend separates both sightlines. An eye at the foot of
    // the flight can see the landing, but bullets must clear each nose.
    assert(e::screened(pt(-5,83),pt(15,117)));
    assert(e::screened(pt(15,117),pt(-5,83)));
    assert(!e::screened(pt(15,110),pt(15,117)));
    assert(e::screened(pt(15,110,256),pt(15,117,256)));
    for (int i=0;i<5;++i) {
        int nose=e::stairStart+e::treadRun/2+i*e::treadRun;
        assert(e::groundAt(nose-1)==e::floorY+i*128);
        assert(e::groundAt(nose)==e::floorY+(i+1)*128);
    }
    // Traverse both crosscuts and the north return at full body width.
    for (int x=11;x<=28;++x) {
        assert(e::inLane(2,x*q,63*q,q/2));
        assert(e::inLane(2,x*q,81*q,q/2));
    }
    for (int z=63;z<=102;++z) {
        if (z<=81) assert(e::inLane(2,11*q,z*q,q/2));
        assert(e::inLane(2,28*q,z*q,q/2));
    }
    for (int x=-30;x<=28;++x) assert(e::inLane(2,x*q,102*q,q/2));
    for (int z=102;z<=120;++z) assert(e::inLane(2,-30*q,z*q,q/2));
    assert(!e::inLane(2,-32*q,102*q,q/2));
    assert(!e::inLane(2,17*q,76*q,q/2));
    auto upper=[](int x,int z,int h) { return e::contact(2,x*q,e::lidY+h,z*q); };
    assert(e::screened(upper(17,71,450),upper(17,79,450)));
    assert(!e::screened(upper(17,71,800),upper(17,79,800)));
    assert(e::screened(upper(23,71,800),upper(23,79,800)));
    restart();
    auto& buyer=world->actor(playerSlot);
    buyer.x=WorldX::fromRaw(17*q);
    buyer.z=MapCoord::fromRaw(73*q);
    buyer.y=MapCoord::fromRaw(e::lidY);
    world->heading.rotate(0);
    auto& rack=activeStatus().cover;
    rack.probe(*world,activeStatus());
    assert(rack.near && rack.nearbyPanel==58);
    // Start a new session, switch roles twice and keep the same opponent state.
    restartTeam(1);
    playKeys(0,4);
    assert(!activeStatus().playingKane);
    switchFocus();
    advance(0);
    assert(activeStatus().playingKane);
    switchFocus();
    advance(0);
    assert(!activeStatus().playingKane && !activeStatus().defeated());
    // Under fire, Kane can reach a different shelter post, crouch
    // through the incoming shot and resume his formation.
    auto& s=activeStatus();
    auto& ally=s.teammate;
    auto& leader=world->actor(playerSlot);
    leader.y=ally.actor.y=MapCoord::fromRaw(e::floorY);
    leader.x=WorldX::fromRaw(-5*q);
    leader.z=MapCoord::fromRaw(-16*q);
    ally.actor.x=WorldX::fromRaw(-12*q);
    ally.actor.z=MapCoord::fromRaw(-16*q);
    ally.takeHit();
    for (int i=0;i<8;++i) ally.tick(s,*world);
    assert(ally.retreats==1 && ally.covers==1 && ally.action==9);
    for (int i=0;i<20;++i) ally.tick(s,*world);
    assert(!ally.hide && ally.action!=9);
    assert(fullPages && contactAt96 && transitions);
    std::puts("Sales floor geometry, combat occlusion, sliding cover and role switch passed");
}
