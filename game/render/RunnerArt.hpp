#pragma once
#include "game/generated/runner_art.gen.hpp"
#include "system/Optimize.hpp"
#include "Sprites.hpp"
#include "math/division.hpp"

#if defined(SYS_GBA) && defined(SHOP_CARTRIDGE) && defined(SHOP_ELBOW)
#define RUNNER_CODE __attribute__((section(".iwram5")))
#else
#define RUNNER_CODE TURN_CODE
#endif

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
    __attribute__((always_inline)) void align(unsigned eye,unsigned grip) {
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

#ifdef SHOP_LONGPLAY
GBA_COLD_CODE GBA_OPTIMIZE("Os")
static unsigned aimPose(unsigned base,const SpritePlan& plan,uint16_t* gripUV,Sight* sight) {
    constexpr unsigned count=5*2*9+1;
    static_assert(sizeof(aimed)/sizeof(*aimed)==count+1);
    static_assert(sizeof(sockets)/sizeof(*sockets)==count);
    static_assert(sizeof(eyes)==sizeof(sockets));
    const unsigned pose=plan.coverPose;
    const bool rail=pose>=25 && pose<=30;
    const unsigned side=pose && plan.mirrorAim() ? pose-(rail ? 3 : 12) : pose;
    const bool close=base==14 || base==15;
    const unsigned view=close ? 0 : rail ? 2 : side==2 || side==3 ? 3 : side==9 || side==10 ? 4 : 1;
    const unsigned first=18*view+9*plan.actionBeat;
    const unsigned slot=first;
    const unsigned angle=sight ? sight->closest(eyes[slot+4]) : 4;
    const unsigned index=!close && side==25 ? count-1 : first+angle;
    const auto* bank=aimed;
    const unsigned cell=index;
    if (gripUV) *gripUV=sockets[cell];
    if (sight) sight->align(eyes[cell],sockets[cell]);
    return (bank[0]<<16) | bank[1+index];
}

#else
inline static unsigned gaitPose(unsigned base, const SpritePlan& plan) {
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
#endif

#ifdef SHOP_TEAM
// Cells are complete exposures. The consecutive map entries contain
// the top and bottom 32 rows, always from the same exposure.
GBA_COLD_CODE GBA_OPTIMIZE("Os")
static unsigned illustration(unsigned base,const SpritePlan& plan,uint16_t* point,Sight* ray) {
    constexpr unsigned rowWidth=13, steps=72*rowWidth, body=steps+76;
    constexpr unsigned aims=2*6*9, stride=body+aims+9;
    static_assert(sizeof(aimOrigins)/sizeof(*aimOrigins)==4*aims);
    const unsigned kit=plan.weapon-1;
    static_assert(sizeof(sceneEye)/sizeof(*sceneEye)==4*SpritePlan::sceneCount);
    const unsigned firstMap=bodyBase[plan.playingKane ? 2 : 0];
    unsigned cell;
    if (plan.scene) {
        unsigned id=plan.sceneIndex();
        if (plan.raise && plan.actionBeat<2) {
            // Aim is keyed level first. The taller angles of each lean
            // follow the three cardinal views. Ground keys are contiguous.
            const unsigned frame=plan.scene-1;
            if (ray && frame>=SpritePlan::shelterCount+54 && plan.scene<SpritePlan::vaultLoad)
                id+=ray->closest(sceneEye[id+4]);
            else if (ray && (frame-18<3 || frame-105<3)) {
                const unsigned stage=frame-(frame<87 ? 18 : 105);
                const unsigned higher=id+45+7*stage;
                const unsigned angle=ray->closest(sceneEye[higher+3]);
                if (angle) id=higher+angle-1;
            }
            if (point) *point=0x8000u | sceneEmitter[id];
            if (ray) ray->align(sceneEye[id],sceneMuzzle[id]);
        }
        return ((firstMap+2*(4*stride+id))<<16) | 0x0100;
    }
    if (base==16 && plan.bodyKey && plan.bodyKey<=9) {
        cell=body+aims+plan.bodyKey-1;
    } else if ((plan.raise || plan.sightKey>=4 || base==14 || base==15) && plan.actionBeat<2) {
        const unsigned stage=plan.sightKey+6*(base==14 || base==15);
        const unsigned first=kit*aims+9*stage;
        const unsigned angle=ray ? ray->closest(aimOrigins[first+4]) : 0;
        const unsigned id=first+angle;
        // Tag the socket so the HUD only projects the laser. The barrel
        // and flash are already depth-tested against the hands and coat.
        if (point) *point=0x8000u | emitters[id];
        if (ray && plan.sightKey<4) ray->align(aimOrigins[id],muzzles[id]);
        cell=body+9*stage+angle;
    } else {
        const unsigned view=plan.runnerView;
        const int slope=plan.gait<4 ? plan.inclineCell(plan.sprinting ? 5 : 1) : -1;
        unsigned row;
        if (slope>=0) {
            const unsigned index=unsigned(slope)-(plan.sprinting ? 32 : 0);
            row=(plan.sprinting ? 108 : 40)+(plan.incline-1)*(plan.sprinting ? 20 : 16)
                +4*(index/8)+plan.gait;
        } else if (plan.sprinting) row=72+view*4+plan.gait;
        else row=5*(view==3 ? 0 : view-(view>=4))+plan.gait;
        // A sprint has only the carry drawing for each view and step.
        cell=plan.sprinting ? steps+(row-72) : rowWidth*row+plan.bodyKey;
    }
    return ((firstMap+2*(stride*kit+cell))<<16) | 0x0100;
}
#endif

#ifdef SHOP_LONGPLAY
GBA_COLD_CODE GBA_OPTIMIZE("Os")
static unsigned smallPose(unsigned base,const SpritePlan& p) {
    static_assert(smallBase[0]==2*91 && sizeof(starts)/sizeof(*starts)==2*(91+5*80));
    constexpr uint8_t view[]={0,0,1,4,2,3,3,2,1};
    constexpr uint8_t crawl[]={0,0,1,2,3,3,2,1};
    unsigned v=view[p.runnerView], i;
    const unsigned c=p.coverPose;
    const bool load=p.actionBeat>=2;
    if (c>=31) i=57+2*crawl[(c-31)/4]+((c-31)>>1&1);
    else if (c) {
        const unsigned k=c>=28 ? c-3 : c>=13 && c<=24 ? c-12 : c;
        if (k>=6 && k<=10) i=load ? 65+p.actionBeat-2 : k==8 ? 55 : 54;
        else if (k==11) i=53;
        else if (k==4) i=46;
        else if (k==5) i=48;
        else i=k>=12 ? 47 : 45;
    } else if (base==11 || base==12) i=49+p.gait;
    else if (load || base==13 || base>16) {
        if (v==4) v=0;
        const unsigned beat=load ? p.actionBeat-2 : 3;
        const unsigned top=v ? 68+(v-1)*4+beat : 40+beat;
        return ((smallBase[0]+160*p.weapon)<<16)|(2*top)|((2*(5*v+p.gait)+1)<<8);
    }
    else if (base==9 || base==10) i=47;
    else if (base==5 || base==6) i=20+4*v+p.gait;
    else i=5*(v==4 ? 0 : v)+(base ? p.gait : 4);
    return ((smallBase[0]+2*(80*p.weapon+i))<<16)|256;
}
#endif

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
#ifdef SHOP_LONGPLAY
    if (plan.raise && plan.weapon && plan.actionBeat<2) return aimPose(base,plan,gripUV,sight);
    return smallPose(base,plan);
#else
    (void)gripUV; (void)sight;
    const unsigned beat=plan.actionBeat;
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
#endif
}

#undef RUNNER_TABLE

#ifdef SHOP_TEAM
inline unsigned select(unsigned base,const SpritePlan& plan,uint16_t* gripUV=nullptr,Sight* sight=nullptr) {
    if (plan.fullBody && plan.weapon)
        return illustration(base,plan,gripUV,sight);
    const unsigned pose=selectLocal(base,plan,gripUV,sight);
    return plan.playingKane ? pose+(unsigned(partnerBase[0])<<16) : pose;
}
#endif

#ifdef RUNNER_DUAL_ART
inline unsigned doublePixels(unsigned group) {
    return zoomPairs[group&255] | (unsigned(zoomPairs[group>>8])<<16);
}

// Expand while the runner overlay is resident. The mask visits each
// occupied tile in scan order without waiting for external code fetches.
#if defined(SYS_GBA) && defined(TURN_CODE)
RUNNER_CODE __attribute__((noinline)) GBA_OPTIMIZE("O2")
#endif
static inline void expandBody(uint16_t* tile,unsigned bank) {
    for (unsigned half=0;half<2;++half) {
        const auto* map=bodyMaps+2*starts[bank+half];
        const auto* src=bodyKeys+map[0];
        unsigned mask=map[1];
        for (unsigned i=0;i<32;++i,mask>>=1)
            tile[32*half+i]=(mask&1) ? *src++ : 0;
    }
}

// A cartridge can keep both characters' distinct tiles in ROM. Native
// indices are stable across a handoff, including both OBJ cache pages.
struct Pose {
    uint16_t tile[64];
    unsigned key(unsigned i) const { return tile[i]; }
    explicit Pose(unsigned pair) {
        const unsigned bank=pair>>16;
        if (bank<bodyBase[0]) {
            for (unsigned half=0;half<2;++half,pair>>=8)
                __builtin_memcpy(tile+32*half,entries+32*starts[bank+(pair&255)],64);
            return;
        }
        expandBody(tile,bank);
    }
};

#if defined(SYS_GBA) && defined(TURN_CODE)
RUNNER_CODE __attribute__((noinline))
#endif
GBA_OPTIMIZE("O2") static inline void unpack(unsigned key,volatile uint16_t* dest) {
    constexpr unsigned raw=sizeof(direct)/32;
    if (key>=raw) {
        key-=raw;
        auto* src=tileBytes+tilePages[key>>10]+tileOffsets[key];
        for (unsigned y=0;y<8;++y) {
            unsigned k=*src++;
            if (k==255) {
                dest[2*y]=src[0]|(src[1]<<8);
                dest[2*y+1]=src[2]|(src[3]<<8);
                src+=4;
            } else {
                if (k>=223) k=223+(k-223)*256+*src++;
                const auto row=tileRows[k];
                dest[2*y]=row;
                dest[2*y+1]=row>>16;
            }
        }
        return;
    }
    if (!key) {
#pragma GCC unroll 16
        for (unsigned i=0;i<16;++i) dest[i]=0;
        return;
    }
    const auto* src=direct+16*key;
#pragma GCC unroll 4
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
    unsigned key(unsigned i) const { return tile[i]; }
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
RUNNER_CODE __attribute__((noinline))
#else
GBA_COLD_CODE
#endif
GBA_OPTIMIZE("Os") static void reflect(unsigned offset,volatile uint16_t* dest);

#ifdef SYS_GBA
RUNNER_CODE __attribute__((noinline,target("thumb")))
#endif
GBA_OPTIMIZE("Os") static void unpack(unsigned offset,volatile uint16_t* dest) {
#ifdef SHOP_LONGPLAY
    if (offset&32768) return reflect(offset&32767,dest);
    if (offset>=0x4800) {
        const auto* src=dense+2*(offset-0x4800);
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
