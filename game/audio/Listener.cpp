#ifdef SHOP_AUDIO
#include "Listener.hpp"
#include "Spatial.hpp"
#include "game/shop/Corner.hpp"
#include "system/Audio.hpp"
#include "system/Optimize.hpp"

namespace audio {
namespace {
struct Previous {
    int gait, tick;
    unsigned pending;
    uint8_t step[4];
};
Previous last;

// Title audition. Leave the game's actual input and combat rules intact.
EWRAM_BSS unsigned held, serial;
EWRAM_BSS unsigned preview;
GBA_COLD_CODE void audition(unsigned keys) {
    const unsigned pressed=keys&~held;
    held=keys;
    if ((pressed&4) && ++preview==3) preview=0;
    const unsigned music=preview==0 ? Menu : preview==1 ? Caught : WorldMusic;
    unsigned event=0;
    if (pressed&32) event=3;
    if (pressed&64) event=9;
    if (pressed&16) event=10;
    if (pressed&128) event=keys&256 ? 11 : 6;
    if (pressed&1) event=keys&256 ? 8 : 7;
    radioCommand=(0x66u<<20)|music|((++serial&3)<<16)|(event<<8)|((keys&512) ? 32 : 0);
}
// One stereo update per tic. Attacks publish the new owner's gain
// immediately. Rotate held sounds with three of four turns for guards.
struct Rotation {
    uint8_t owner[4][16]{};
    constexpr Rotation() {
        for (unsigned t=0;t<4;++t) for (unsigned mask=1;mask<16;++mask) {
            if (!t && (mask&1)) continue;
            if ((mask&14)==12) { owner[t][mask]=2+(t&1); continue; }
            for (unsigned j=0;j<3;++j) {
                const unsigned i=1+((t+j)%3);
                if (mask&(1<<i)) { owner[t][mask]=i; break; }
            }
        }
    }
};
constexpr Rotation rotate{};
struct Station {
    unsigned mix, phase;
    int range;
};
Station station;
// Separating the spatial calculations from event selection reduces Thumb
// register spills. A player-only mask already selects owner zero on every tic.
__attribute__((noinline)) unsigned spatialMix(World& world,unsigned cue,int tic) {
    const unsigned active=activeOwner;
    const int leg=world.heading.leg;
    if (!leg || room::bank) {
        station.phase=station.mix=0;
        if (!(cue || active)) return 0;
    }
    const auto& eye=shop::displayed;
    const auto& p=world.actor(shop::playerSlot);
    const auto ears=room::position(leg,p.x.raw(),p.z.raw());
    if (cue || active) {
        const unsigned owner=cue ? (cue>>18)&3 : rotate.owner[tic&3][active];
        unsigned pair;
        if (owner) {
            const auto& g=world.actor(owner-1);
            const auto source=room::position(g.sector,g.x.raw(),g.z.raw());
            pair=effect(eye,ears,source);
        } else {
            // Even at maximum extension 30% of the boom is in the
            // first range band. The shoulder still sets the pan.
            pair=gain(lateral(eye,ears),0);
        }
        // On a contact the lower owner field is sufficient. Carry the
        // sample index in the nibble used to steer sustained sounds.
        unsigned select=owner;
        if ((cue&0xf00)==0x100) {
            // Advance on contacts, not ticks. Guards keep independent
            // phases. Walk and sprint share the firm plant at index 2.
            static constexpr uint8_t takes[5][8]={
                {0,1,2,0,2,1,0,1},
                {5,6,7,6,5,7,5,6},
                {6,7,5,6,5,7,6,5},
                {7,5,6,7,6,5,7,6},
                {3,4,2,3,2,4,3,4}
            };
            select=takes[owner+((cue&16)>>2)][last.step[owner]++ & 7];
        }
        return (select<<28)|(pair<<20)|station.mix;
    }
    // Share the station's path and stereo calculations across quiet tics.
    if (station.phase==0) {
        station.range=path(ears,p.y.raw()+shop::viewConfig.normal.eye);
        station.phase=1;
    } else if (station.phase==1) {
        station.range=blend(station.range,path({eye.x,eye.z},eye.y));
        station.phase=2;
    } else {
        const unsigned mix=radioAt(eye,station.range);
        station.mix=((mix&0xf0)<<8)|(mix&15);
        station.phase=0;
    }
    return station.mix;
}

__attribute__((always_inline)) inline unsigned eventAt(World& world,const shop::Status& s,int foot,unsigned contact) {
    const auto* g=s.enemies;
    bool hurt=s.hurt==10;
#ifdef SHOP_TEAM
    const auto& peer=s.teammate;
    if (peer.actor.active && peer.hurt==(s.independent ? 10 : 12)) hurt=true;
#endif
    if (hurt || s.block==9) {
        // A burst opener resets to 22. Use the visible firing clock to
        // locate it, retaining the countdown fallback for other damage cues.
        int owner=g[0].untilShot==shop::cycle ? 1 : g[1].untilShot==shop::cycle ? 2 : 3;
#ifdef SHOP_TEAM
        for (int i=0;i<3;++i)
            if (s.tactics[i].discharge==shop::dischargeTicks) { owner=i+1; break; }
#endif
        const unsigned attack=(owner<<18)|((hurt ? 5 : 6)<<8);
        if (s.recoil!=4 && !contact) return attack;
        last.pending=attack;
    }
    if (s.recoil==4) {
        constexpr uint8_t cue[shop::WeaponCount]={0,3,9,10,11};
        return cue[s.weapon]<<8;
    }
    if (contact) {
        // The low owner field remains zero. As with footsteps, the high
        // nibble selects one clip, four contacts for each of four weapons.
        const unsigned take=4*(s.weapon-1)+contact-1;
        return (take<<28)|(4<<8);
    }
#ifdef SHOP_TEAM
    if (peer.actor.active && peer.recoil==(s.independent ? 4 : 5)) return 10<<8;
#endif
    if ((last.gait&3)==play::Vault && s.runner.motion!=play::Vault) return 2<<8;
    if (s.runner.motion>=play::Walk && ((foot^last.gait)&512)) return (1<<8)|(s.runner.motion==play::Run ? 16 : 0);
    if (s.ticks==9) return (1<<18)|(7<<8);
    if (g[1].untilShot==62 && g[1].health && (s.phase==shop::Gallery || s.phase==shop::Crossing)) return (2<<18)|(8<<8);
    // Patrols advance 32 Q8 per tic. Offset the Gallery guards by
    // one tic so their two-unit steps can overlap.
    static constexpr uint8_t steps[]={0,0,0,0,1,0,0,0,2,3,0,0,0,0,0,0};
    if (const unsigned owner=steps[s.ticks&15]) {
        const auto& actor=world.actor(owner-1);
        if (world.heading.leg==actor.sector && actor.active &&
            (actor.velocityX.raw() || s.tactics[owner-1].moving))
            return (owner<<18)|(1<<8);
    }
    return 0;
}
} // namespace

// Cartridge prefetch is faster for this Thumb loop than EWRAM fetches.
// Keep the multiboot copy in the audited cold section.
#ifndef SHOP_CARTRIDGE
GBA_COLD_CODE
#endif
GBA_OPTIMIZE("O3") void listen(World& world,const shop::Session& session,unsigned keys) {
    if (session.mode==shop::Ready) {
        audition(keys);
        return;
    }
    if (session.mode==shop::Inspect || session.mode==shop::Paused) {
        // Inspect the full arrangement at the center of the stereo field.
        radioCommand=session.mode==shop::Inspect ? 0x5005u : Silent;
        return;
    }
    const auto& s=session.viewed();
    const int gait=(s.runner.stride&512)|s.runner.motion;
    // One event fits the word. Preserve the other shooter on a tie.
    unsigned cue;
    // Preserve the frame of every weapon contact, even when a delayed
    // guard shot is waiting for the player to stop firing.
    const unsigned contact=s.reload ? shop::reloadCue(s.weapon,s.reload) : 0;
    if (last.pending && !(s.ticks>last.tick && (s.recoil==4 || contact))) {
        cue=s.ticks>=last.tick ? last.pending : 0;
        last.pending=0;
    } else {
        cue=s.ticks>last.tick ? eventAt(world,s,gait,contact) : 0;
    }
    last.gait=gait;
    last.tick=s.ticks;
    const unsigned word=((unsigned(s.ticks)&3)<<16)|cue;
    // Once the arrival song takes over there is no station to track.
    // Keep panning a held player sound directly from the rendered eye.
    if (s.arrived && !cue) {
        const unsigned active=activeOwner;
        if (!(active&14)) {
            unsigned mix=0;
            if (active) {
                const auto& p=world.actor(shop::playerSlot);
                const auto pos=room::position(world.heading.leg,p.x.raw(),p.z.raw());
                mix=gain(lateral(shop::displayed,pos),0)<<20;
            }
            radioCommand=word|mix|Caught;
            return;
        }
    }
    radioCommand=word|spatialMix(world,cue,s.ticks)|(s.arrived ? Caught : WorldMusic);
}
} // namespace audio
#endif
