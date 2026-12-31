#include "game/shop/Encounter.hpp"
#include "system/Optimize.hpp"
#include <cassert>
#include <initializer_list>

// Simulate the exact listener with actor coordinates and an independent
// rendered camera pose. No rendering, hardware ports or audio IRQs needed.
Projection::Projection() = default;
World::World() = default;
struct Game { shop::Session session; World world; };
#include "game/audio/Spatial.hpp"
#include "game/audio/Listener.hpp"
#include "game/shop/Corner.hpp"
#include "system/Audio.hpp"
volatile uint32_t radioCommand;
volatile unsigned activeOwner;
turns::elbow::View shop::displayed{};

int main() {
    using namespace audio;
    static_assert(blend(10,20)==130 && blend(20,10)==170);
    static_assert(shelf.x-room::shutterCenter==1408 && shelf.z==room::stockEnd);
    static_assert(gain(87*256,100000)==gain(4*256,100000));
    static_assert(gain(-87*256,100000)==gain(-4*256,100000));
    static_assert(shelfY>room::groundAt(profile::lastZ) && shelfY<room::groundAt(profile::lastZ)+room::ceilingY-room::floorY);
    static Game game{};
    game.session.mode=shop::Running;
    auto& status=game.session.status;
    auto& player=game.world.actor(shop::playerSlot);
    auto& first=game.world.actor(0);
    player.z=MapCoord::fromRaw(1664);
    first.z=MapCoord::fromRaw(2688);
    first.x=WorldX::fromRaw(-768);
    first.active=1;
    first.velocityX=WorldX::fromRaw(32);
    shop::displayed={608,384,4096,0,384,128,80};

    auto tick=[&](int tic,unsigned event,unsigned owner) {
        status.ticks=tic;
        listen(game.world,game.session,0);
        assert(((radioCommand>>8)&15)==event);
        assert(((radioCommand>>18)&3)==owner);
        if (event==1) {
            const unsigned take=radioCommand>>28;
            assert(owner ? take>=5 && take<8 : take<5);
        } else if (event) assert((radioCommand>>28)==owner);
        return (radioCommand>>20)&255;
    };
    auto left=[](unsigned pair) { return (pair>>4)>(pair&15); };
    assert(left(tick(4,1,1)));
    assert(left(tick(9,7,1)));
    activeOwner=2;
    first.x=WorldX::fromRaw(960);
    assert(tick(10,0,0)==0x46);
    assert((radioCommand>>28)==1);
    status.recoil=4;
    assert(tick(11,3,0)==0x84);
    shop::displayed.x=0;
    shop::displayed.z=800;
    assert(tick(12,3,0)==0x66);
    status.weapon=shop::Rifle;
    tick(13,9,0);
    status.weapon=shop::Shotgun;
    tick(14,10,0);
    status.weapon=shop::Pistol;
    status.recoil=0;
    first.velocityX=WorldX{};
    // The rotation table must keep a lone player sound on the player
    // through all four update phases, including the guard turns.
    activeOwner=1;
    for (int i=0;i<4;++i) {
        assert(tick(15+i,0,0)==0x66);
        assert((radioCommand>>28)==0);
    }
    activeOwner=2;
    status.weapon=shop::Subgun;
    status.recoil=4;
    status.hurt=10;
    status.enemies[0].untilShot=shop::cycle;
    tick(19,11,0);
    status.hurt=0;
    tick(20,11,0); // Recoil can still be four when the next round lands.
    status.recoil=0;
    status.weapon=shop::Pistol;
    tick(20,5,1);
    status.hurt=10;
    status.enemies[0].untilShot=22;
    status.tactics[0].discharge=shop::dischargeTicks;
    assert(tick(21,5,1)==0x17);
    status.tactics[0].discharge=0;

    // Two moving guards take adjacent steps and continue to receive
    // independent updates while both sounds ring out.
    status.hurt=0;
    game.world.heading.leg=1;
    player.z=MapCoord::fromRaw(7040);
    first.active=0;
    auto& second=game.world.actor(1);
    auto& third=game.world.actor(2);
    second.x=WorldX::fromRaw(832);
    second.z=MapCoord::fromRaw(7936);
    third.x=WorldX::fromRaw(-704);
    third.z=MapCoord::fromRaw(8704);
    second.active=third.active=1;
    second.sector=third.sector=1;
    second.velocityX=third.velocityX=WorldX::fromRaw(32);
    shop::displayed={5600-room::pivot,room::center,0,4096,384,128,80};
    activeOwner=0;
    const auto rightStep=tick(24,1,2);
    activeOwner=4;
    const auto leftStep=tick(25,1,3);
    assert(!left(rightStep) && left(leftStep));
    activeOwner=12;
    assert(tick(26,0,0)==rightStep && (radioCommand>>28)==2);
    assert(tick(27,0,0)==leftStep && (radioCommand>>28)==3);
    status.phase=shop::Gallery;
    status.enemies[1].health=1;
    status.enemies[1].untilShot=62;
    assert(tick(29,8,2)==rightStep);
    status.enemies[0].untilShot=32;
    status.enemies[1].untilShot=48;
    status.enemies[2].untilShot=shop::cycle;
    status.block=9;
    assert(tick(30,6,3)==leftStep);
    status.block=0;
    status.reload=shop::reloadTime(status.weapon)-shop::reloadKeys[status.weapon][2];
    tick(31,4,0);
    status.reload=0;
    status.runner.motion=play::Walk;
    status.runner.stride=512;
    tick(32,1,0);
    assert((radioCommand>>28)<3);

    status.phase=shop::Clear;
    status.enemies[1].untilShot=62;
    tick(33,0,0);
    status.hurt=10;
    status.recoil=4;
    tick(34,3,0);
    tick(34,5,3);
    tick(34,0,0);
    status.recoil=status.hurt=0;
    // All phases, wraparound and switching gait at each contact.
    for (int mode : {0,1,2}) {
        unsigned previous=9, seen=0;
        for (int i=0;i<24;++i) {
            const bool sprint=mode==1 || (mode==2 && (i&1));
            status.runner.motion=sprint ? play::Run : play::Walk;
            status.runner.stride^=512;
            tick(35+mode*24+i,1,0);
            const unsigned take=radioCommand>>28;
            assert(take!=previous && (sprint ? take>=2 : take<3));
            previous=take;
            seen|=1u<<take;
        }
        if (mode<2) assert(seen==(mode ? 28u : 7u));
    }
    // Same camera and source. Moving only the player changes volume.
    constexpr room::View eye{0,0,4096,0,384,128,80};
    constexpr Point threat{256,12*256};
    static_assert(effect(eye,{0,0},threat)==0x35);
    static_assert(effect(eye,{0,5*256},threat)==0x46);
    constexpr room::View turn{0,0,-4096,0,384,128,80};
    static_assert(effect(turn,{0,5*256},threat)==0x64);
    constexpr unsigned expected[]={0x81,0x83,0x84,0x75,0x66,0x57,0x48,0x38,0x18};
    for (int pan=-4;pan<=4;++pan) {
        assert(gain(pan*256,0)==expected[pan+4]);
        for (unsigned r=1;r<7;++r) {
            const unsigned pair=gain(pan*256,r*8192);
            assert(pair && (pair>>4)<=8 && (pair&15)<=8);
            assert(gain(-pan*256,r*8192)==(pair>>4)+(pair&15)*16);
        }
    }
    for (unsigned i=1;i<=6;++i)
        assert(gain(0,i*8192)==(7-i)*17);
    for (unsigned mask=1;mask<16;++mask) {
        unsigned seen=0;
        activeOwner=mask;
        for (int i=30;i<34;++i) {
            tick(i,0,0);
            seen|=1u<<(radioCommand>>28);
        }
        assert(seen==mask);
    }
    // Holding the camera fixed, the radio changes gain as the player
    // approaches. Turning the camera swaps ears at the same gain.
    constexpr room::View near{shelf.x-768,shelf.z-12*256,4096,0,shelfY,128,80};
    constexpr room::View reversed{near.x,near.z,-4096,0,shelfY,128,80};
    static_assert(radio(near,{shelf.x,near.z},shelfY)==0x24);
    static_assert(radio(near,shelf,shelfY)==0x35);
    static_assert(radio(reversed,shelf,shelfY)==0x53);

    // The station advances its spatial calculations on idle effect tics.
    activeOwner=0;
    game.world.heading.leg=2;
    player.x=WorldX::fromRaw(shelf.x-room::shutterCenter);
    player.z=MapCoord::fromRaw(profile::lastZ-128);
    player.y=MapCoord::fromRaw(room::groundAt(profile::lastZ));
    status.runner.motion=play::Stand;
    shop::displayed=near;
    for (int i=108;i<=117;++i) tick(i,0,0);
    assert((radioCommand&0xf00f)==0x3005);
    shop::displayed=reversed;
    for (int i=118;i<=123;++i) tick(i,0,0);
    assert((radioCommand&0xf00f)==0x5003);

    // Keep emitting footsteps for a complete Stockroom approach at both
    // speeds. Hold the runner's PCM lane for two more tics after each hit.
    int tic=124;
    for (int speed : {shop::movement.walk,shop::movement.sprint}) {
        game.world.heading.leg=0;
        activeOwner=1;
        tick(tic++,0,0);
        assert(!(radioCommand&0xf00f));
        game.world.heading.leg=2;
        status.runner.motion=play::Walk;
        status.runner.stride=0;
        int ringing=0, steps=0;
        unsigned low=8, high=0;
        for (int z=room::shutter.z; z<shop::stockContact; z+=speed) {
            player.z=MapCoord::fromRaw(z);
            player.y=MapCoord::fromRaw(room::groundAt(z));
            shop::displayed={shelf.x,room::north+z-room::shutter.z-5*256,4096,0,
                             room::groundAt(z-5*256)+shop::viewConfig.normal.eye,128,80};
            activeOwner=ringing>0;
            status.runner.stride=(status.runner.stride+speed)&1023;
            status.ticks=tic++;
            listen(game.world,game.session,0);
            if (ringing) --ringing;
            if (((radioCommand>>8)&15)==1) { ++steps; ringing=2; }
            const unsigned volume=radioCommand&15;
            if (volume && volume<low) low=volume;
            if (volume>high) high=volume;
        }
        assert(steps>=10 && low<=2 && high>=4);
        status.runner.motion=play::Stand;
    }

    // Step through every key on each weapon, holding the frame through
    // pause and resume. No second trigger on a redraw of the same tic.
    activeOwner=0;
    game.world.heading.leg=0;
    status.phase=shop::Clear;
    for (unsigned w=1;w<shop::WeaponCount;++w) {
        status.weapon=shop::Weapon(w);
        unsigned heard=0;
        for (int left=shop::reloadTime(status.weapon);left>=0;--left) {
            status.reload=left;
            status.ticks=++tic;
            listen(game.world,game.session,0);
            const unsigned event=(radioCommand>>8)&15;
            const unsigned cue=shop::reloadCue(status.weapon,left);
            assert((event==4)==bool(cue));
            if (!cue) continue;
            assert(cue==++heard && (radioCommand>>28)==(w-1)*4+cue-1);
            assert(((radioCommand>>18)&3)==0);
            game.session.mode=shop::Paused;
            listen(game.world,game.session,0);
            assert(radioCommand==128);
            game.session.mode=shop::Running;
            listen(game.world,game.session,0);
            assert(!(radioCommand&0xf00));
        }
        assert(heard==4);
    }
    status.arrived=true;
    activeOwner=1;
    const auto pos=room::position(game.world.heading.leg,player.x.raw(),player.z.raw());
    shop::displayed={pos.x+1024,pos.z,4096,0,384,128,80};
    listen(game.world, game.session, 0);
    assert((radioCommand&MusicMask)==Caught);
    assert(((radioCommand>>20)&255)==0x81);
    shop::displayed.x=pos.x-1024;
    listen(game.world, game.session, 0);
    assert(((radioCommand>>20)&255)==0x18);
    activeOwner=0;
    listen(game.world, game.session, 0);
    assert(radioCommand==(Caught|((unsigned(status.ticks)&3)<<16)));
    status.arrived=false;
    listen(game.world, game.session, 0);
    assert((radioCommand&MusicMask)==WorldMusic);
    game.session.mode=shop::Ready;
    for (auto key : {4u,4u,0u}) {
        listen(game.world, game.session, key);
        assert((radioCommand&MusicMask)==Caught);
    }
    listen(game.world, game.session, 4);
    assert((radioCommand&(MusicMask|0xf00f))==WorldMusic);
    listen(game.world, game.session, 0);
    listen(game.world, game.session, 4);
    assert((radioCommand&MusicMask)==Menu);
}
