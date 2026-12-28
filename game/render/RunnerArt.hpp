#pragma once
#include "game/generated/runner_art.gen.hpp"
#include "system/Optimize.hpp"
#include "Sprites.hpp"
#include "math/division.hpp"

namespace runner64 {
// The two characters use identical logical pose indices, but their part
// banks and sparse sets of shared leg tiles need not have the same order.
#ifdef SHOP_TEAM
#define RUNNER_TABLE(name, other) (plan.playingKane ? other : name)
#else
#define RUNNER_TABLE(name, other) name
#endif

// The projected hit expressed in the unrotated, unmirrored 64px aim
// cell, relative to its center in Q8. turn is the residual tangent in Q8.
struct Sight {
    int x,y;
    int turn{};
    static constexpr int u(int uv) { return ((uv&255)*2-63)*128; }
    static constexpr int v(int uv) { return ((uv>>8)*2-63)*128; }
    unsigned closest(unsigned eye) const {
        // Bisectors for nine elevation keys at 11 degree intervals.
        // Compare slopes directly, including vertical and level rays.
        const int dx=x-u(eye), up=(v(eye)-y)*256;
        if (dx<=0) return 8;
        if (up<dx*204) return up<dx*76 ? unsigned(up>=dx*25) : 2+unsigned(up>=dx*133);
        if (up<dx*453) return 4+unsigned(up>=dx*300);
        return up<dx*765 ? 6 : 7+unsigned(up>=dx*1945);
    }
    void align(unsigned eye,unsigned grip) {
        // The OBJ transform maps screen pixels back into the source.
        // Turn the target into the eye/grip line. The common scale
        // factor cancels, leaving a cross product and a dot product.
        const int gx=u(grip), gy=v(grip);
        const int dx=(gx-u(eye))>>8, dy=(gy-v(eye))>>8;
        const int dot=dx*x+dy*y;
        if (dot<=256) return;
        const int error=dy*(x-gx)-dx*(y-gy);
        const int angle=(fixedRatioQ16(error,dot)+128)>>8;
        turn=angle<-48 ? -48 : angle>48 ? 48 : angle;
    }
};

GBA_COLD_CODE GBA_OPTIMIZE("Os")
static unsigned aimPose(unsigned base,const SpritePlan& plan,uint16_t* gripUV,Sight* sight) {
#ifdef SHOP_LONGPLAY
    constexpr unsigned kit=0, banks=1;
#else
    constexpr unsigned banks=3;
    const unsigned kit=plan.weapon-1;
#endif
    constexpr unsigned count=5*2*9+1;
    static_assert(sizeof(aimed)/sizeof(aimed[0])==banks*(count+1));
    static_assert(sizeof(sockets)/sizeof(sockets[0])==banks*count);
    static_assert(sizeof(eyes)==sizeof(sockets));
    const unsigned pose=plan.coverPose;
    const bool rail=pose>=25 && pose<=30;
    const unsigned side=pose && plan.mirrorAim() ? pose-(rail ? 3 : 12) : pose;
    const bool close=base==14 || base==15;
    const unsigned view=close ? 0 : rail ? 2 : side==2 || side==3 ? 3 : side==9 || side==10 ? 4 : 1;
    const unsigned first=18*view+9*plan.actionBeat;
    const unsigned slot=kit*count+first;
    const unsigned angle=sight ? sight->closest(eyes[slot+4]) : 4;
    const unsigned index=!close && side==25 ? count-1 : first+angle;
    const auto* bank=RUNNER_TABLE(aimed, partnerAimed)+kit*(count+1);
    const unsigned cell=kit*count+index;
    if (gripUV) *gripUV=sockets[cell];
    if (sight) sight->align(eyes[cell],sockets[cell]);
    return (bank[0]<<16) | bank[1+index];
}

#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
GBA_COLD_CODE GBA_OPTIMIZE("Os") __attribute__((target("thumb")))
#else
inline
#endif
static unsigned gaitPose(unsigned base, const SpritePlan& plan) {
#ifndef SHOP_LONGPLAY
    if (const int cell=plan.inclineCell(base); cell>=0) {
        static_assert(sizeof(incline)==32+5*4*8);
        if (base<5)
            return (4*plan.runnerView+plan.weapon) | (RUNNER_TABLE(incline, partnerIncline)[cell]<<8);
        const unsigned row=(cell-32)/8;
        const auto* bank=RUNNER_TABLE(sprint, partnerSprint)+17*plan.runnerView;
        const unsigned upper=bank[1+4*plan.weapon+plan.gait]&255;
        return (bank[0]<<16) | upper | (RUNNER_TABLE(incline, partnerIncline)[cell+24*row+8*plan.weapon]<<8);
    }
#endif
    if (base<5 || base==7 || base==8) {
        const unsigned step=base ? 1+plan.gait : 0;
        return (4*plan.runnerView+plan.weapon) | (RUNNER_TABLE(legs, partnerLegs)[5*plan.runnerView+step]<<8);
    }
    if (base>=9) {
        static_assert(sizeof(actions)/sizeof(*actions)==4*18);
        const unsigned beat=plan.actionBeat;
        unsigned offset;
        if (base==11 || base==12) offset=plan.gait;
        else if (base<11) offset=base-5;
        else if (base==16 && beat>=3) offset=9+beat;
        else if (base==13 && beat) offset=13+beat;
        else offset=base-7;
        return RUNNER_TABLE(actions, partnerActions)[18*plan.weapon+offset];
    }
    static_assert(sizeof(sprint)/sizeof(*sprint)==9*17);
    const auto* bank=RUNNER_TABLE(sprint, partnerSprint)+17*plan.runnerView;
    return (bank[0]<<16) | bank[1+4*plan.weapon+plan.gait];
}

// The OAM marker contains only the original patch or aim crop (0..18).
// Keep the larger upper/lower combination out of the hardware tile field.
#ifdef SHOP_TEAM
// Keep this helper local to the overlay that calls it. A shared COMDAT
// would force the entire selection path into resident IWRAM.
static unsigned selectLocal(
#else
inline unsigned select(
#endif
    unsigned base, const SpritePlan& plan,uint16_t* gripUV=nullptr,Sight* sight=nullptr) {
    const unsigned beat=plan.actionBeat;
    if (plan.raise && plan.weapon && beat<2) return aimPose(base,plan,gripUV,sight);
    if (plan.coverPose) {
        // Each weapon has a part-bank base, 62 full poses, five left
        // shoulder poses and three left standing reloads.
        constexpr unsigned stride=1+62+5+3;
        static_assert(sizeof(cover)/sizeof(cover[0])==4*stride);
        const auto* bank=RUNNER_TABLE(cover, partnerCover)+plan.weapon*stride;
        unsigned pose=plan.coverPose;
        // Right-facing rail poses reuse the standard shoulder crops
        // and standing reloads. Their reflections follow the full poses.
        const bool close=base>=14 && base<=16;
        const bool load=base==13 && beat>=2;
        if (pose<25 || pose>30 || (!close && !load))
            return (bank[0]<<16) | bank[pose];
        if (pose>=28) {
            const unsigned crop=base==16 && beat>=3 ? beat : base-14;
            return (bank[0]<<16) | bank[close ? 63+crop : 68+beat-2];
        }
    }
    return gaitPose(base,plan);
}

#undef RUNNER_TABLE

#ifdef SHOP_TEAM
inline unsigned select(unsigned base,const SpritePlan& plan,uint16_t* gripUV=nullptr,Sight* sight=nullptr) {
    const unsigned pose=selectLocal(base,plan,gripUV,sight);
    return plan.playingKane ? pose+(unsigned(partnerBase[0])<<16) : pose;
}
#endif

#ifdef RUNNER_DUAL_ART
// A cartridge can keep both characters' distinct tiles in ROM. Native
// indices are stable across a handoff, including both OBJ cache pages.
struct Pose {
    uint16_t tile[64];
    explicit Pose(unsigned pair) {
        const unsigned bank=pair>>16;
        for (unsigned half=0;half<2;++half,pair>>=8)
            __builtin_memcpy(tile+32*half,entries+32*starts[bank+(pair&255)],64);
    }
};

#if defined(SYS_GBA) && defined(TURN_CODE)
TURN_CODE __attribute__((noinline,target("thumb")))
#endif
GBA_OPTIMIZE("Os") static inline void unpack(unsigned key,volatile uint16_t* dest) {
    const auto* src=direct+16*key;
    for (unsigned i=0;i<16;i+=4) {
        dest[i]=src[i];
        dest[i+1]=src[i+1];
        dest[i+2]=src[i+2];
        dest[i+3]=src[i+3];
    }
}
#else
#ifdef SHOP_LONGPLAY
#ifdef SYS_GBA
GBA_COLD_CODE GBA_OPTIMIZE("Os") __attribute__((target("thumb")))
#endif
static void mirrorHalf(uint16_t* dst) {
    for (unsigned i=0;i<32;++i) if (!(i&4)) {
        const unsigned a=dst[i], b=dst[i^7];
        dst[i]=b ? b^32768 : 0;
        dst[i^7]=a ? a^32768 : 0;
    }
}
#endif

// Maps and tiles both use at most one patch over a plain base. A pose
// can be selected in any order without reference to prior animation.
struct Pose {
    uint16_t tile[64];
    explicit Pose(unsigned pair) {
        const unsigned bank=pair>>16;
        for (unsigned half=0;half<2;++half,pair>>=8) {
            unsigned start=starts[bank+(pair&255)];
#ifdef SHOP_LONGPLAY
            const bool mirrored=start>=0xc000;
            if (mirrored) start=starts[start&16383];
#endif
            if (start&16384) {
                const auto* dense=entries+32*(start&16383);
                __builtin_memcpy(tile+32*half,dense,64);
                continue;
            }
            const auto* patch=entries+(start&32767);
            const auto* src=start&32768 ? entries+*patch++ : patch;
            unsigned mask=src[0] | (unsigned(src[1])<<16);
            src+=2;
            auto* dst=tile+32*half;
            for (unsigned i=0;i<32;++i,mask>>=1)
                dst[i]=(mask&1) ? *src++ : 0;
            if (start&32768) {
                mask=patch[0] | (unsigned(patch[1])<<16);
                patch+=2;
                for (unsigned i=0;mask;++i,mask>>=1)
                    if (mask&1) dst[i]=*patch++;
            }
#ifdef SHOP_LONGPLAY
            if (mirrored) mirrorHalf(dst);
#endif
        }
    }
};

// Reflect in scratch memory to avoid reading the inactive OBJ bank.
// A mirrored key can only point back to a normal, unreflected tile.
#if defined(SHOP_LONGPLAY) && defined(SYS_GBA)
TURN_CODE __attribute__((noinline))
#else
GBA_COLD_CODE
#endif
GBA_OPTIMIZE("Os") static void reflect(unsigned offset,volatile uint16_t* dest);

#ifdef SYS_GBA
TURN_CODE __attribute__((noinline,target("thumb")))
#endif
GBA_OPTIMIZE("Os") static void unpack(unsigned offset,volatile uint16_t* dest) {
#ifdef SHOP_LONGPLAY
    if (offset&32768) return reflect(offset&32767,dest);
    if (offset>=0x5000) {
        const auto* src=dense+2*(offset-0x5000);
        for (unsigned i=0;i<16;i+=4) {
            dest[i]=groups[src[i]];
            dest[i+1]=groups[src[i+1]];
            dest[i+2]=groups[src[i+2]];
            dest[i+3]=groups[src[i+3]];
        }
        return;
    }
    const auto* src=stream+offset;
    unsigned mask=src[0] | (src[1]<<8);
    src+=2;
    for (unsigned i=0;i<16;++i,mask>>=1)
        dest[i]=(mask&1) ? groups[*src++] : 0;
#else
    constexpr unsigned mirror=49152;
    if (offset>=mirror) return reflect(offset-mirror,dest);
    if (offset>=45056) {
        const auto* native=direct+16*(offset-45056);
        for (unsigned i=0;i<16;i+=4) {
            dest[i]=native[i];
            dest[i+1]=native[i+1];
            dest[i+2]=native[i+2];
            dest[i+3]=native[i+3];
        }
        return;
    }
    const auto* src=stream+2*offset;
    const unsigned code=*src++;
    unsigned mask=code&127;
    if (mask==127) {
        mask=src[0] | (src[1]<<8);
        src+=2;
    } else mask=masks[mask];
    if (code&128) {
        unpack(src[0] | (src[1]<<8),dest);
        src+=2;
    }
    for (unsigned i=0;i<16;++i,mask>>=1) {
        unsigned word=0;
        if (mask&1) {
            const unsigned group=*src++;
            if (group<224) word=groups[group];
            else {
                const unsigned hi=group==255 ? *src++ : prefixes[group-224];
                word=(hi<<8)|*src++;
            }
        } else if (code&128) continue;
        dest[i]=word;
    }
#endif
}

#if defined(SYS_GBA) && defined(SHOP_LONGPLAY)
__attribute__((target("thumb"),optimize("Os","no-unroll-loops")))
#elif defined(SYS_GBA)
__attribute__((target("thumb")))
#endif
static void reflect(unsigned offset,volatile uint16_t* dest) {
    uint16_t tile[16];
    unpack(offset,tile);
    for (unsigned i=0;i<16;++i) {
        unsigned word=tile[i^1];
        word=((word&0x0f0f)<<4)|((word&0xf0f0)>>4);
        dest[i]=(word>>8)|(word<<8);
    }
}
#endif
}
