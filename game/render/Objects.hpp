#pragma once

#include <cstddef>
#include "game/level/Map.hpp"
#ifdef SHOP_GAME
#include "game/level/Level.hpp"
#endif
#include "game/generated/profile.gen.hpp"
#include "game/generated/demo_assets.gen.hpp"

inline constexpr uint8_t MaxObjEntries = 128;
inline constexpr uint8_t MaxObjAffineMatrices = 32;
inline constexpr uint16_t ObjScanlineCycles = 1210;
// A full strip uses three abutting squares. One intersects each row.
#ifdef SHOP_GAME
inline constexpr unsigned WallWordCapacity = generated::assets::shopWallTiles * 8;
#else
inline constexpr unsigned WallWordCapacity = 4 * 3 * 128;
#endif
inline constexpr unsigned FragmentWords = 1536;
inline constexpr uint16_t WallShadowColor = generated::profile::backdropRGB555;

// Two groups of two strips per side, with up to five entries per strip.
inline constexpr unsigned MaxWallStrips = 8;
inline constexpr unsigned MaxWallEntries = MaxWallStrips * 5;
static_assert(MaxWallEntries <= MaxObjEntries && MaxWallStrips <= MaxObjAffineMatrices);
// The first two 64-square banks of player art are reserved in gameplay.
// Before upload the tile number in this range carries the requested pose.
inline constexpr unsigned RunnerTile = 256;
inline constexpr unsigned FirstStreamTile = sizeof(generated::assets::objTiles) / 32;
constexpr int objCycles(int width, bool affine = true) {
    return affine ? 10 + 2 * width : width;
}

struct ObjAffine {
    int16_t pa, pb, pc, pd;
};

struct OamEntry {
    uint16_t attr0, attr1, attr2;
    int16_t affine;
};

// One writable BG tile page. Concurrent apertures occupy disjoint
// ranges. Stage it alongside the OBJ data for the same frame in EWRAM.
struct PortalFrame {
    // Equal-sized holes can have different locations and occlusion semantics.
    enum View : uint16_t { Empty, Full, Reduced, Terminal, Graph, Runner };
    uint16_t firstTile;
    View view;
#if defined(SYS_GBA) && defined(SHOP_GAME) && defined(SHOP_SHARED_RAYS)
    // No portal pixels reach DMA in this profile. The scenery pass writes
    // one stop and up to five counters per ray, consumed by actor admission.
    // Keep the view and cache metadata on each page.
    static_assert(!generated::profile::compact && generated::profile::pageTiles == 0);
    static constexpr unsigned capacity = 0;
    static uint32_t words[120 * 6];
#else
    static constexpr unsigned capacity = 48;
    uint32_t words[capacity * 16];
#endif
    const generated::profile::Layout& aperture() const {
        namespace p = generated::profile;
        return view == Full ? p::full : view == Terminal ? p::terminal : p::reduced;
    }
    unsigned tileCount() const {
        namespace p = generated::profile;
        if constexpr (!p::compact) return view == Graph ? p::pageTiles : 0;
        return view == Full ? p::full.tiles() : view == Reduced ? p::reduced.tiles()
             : view == Terminal ? p::terminal.tiles() : 0;
    }
    static_assert(generated::profile::pageTiles <= capacity &&
                  generated::profile::full.tiles() <= capacity &&
                  generated::profile::terminal.tiles() <= capacity);
};

#ifdef SHOP_TEAM
// Each folded guard owns one 32-square destination in the old guard bank.
// Keep immutable sources with the OAM page until publication. Null means
// this slot has no direct OBJ on the page (clipped fragments carry pixels).
struct GuardStream {
    static constexpr unsigned slots=3, tiles=16, halfwords=tiles*16;
    const uint16_t* source[slots];
    static_assert(slots*tiles<=RunnerTile);
};
#endif

// Pitch and field of view change the BG3 lookup, not the software
// rays through a fixed gate. Track completed rows on each build page.
struct GraphPage : PortalFrame {
    struct Mask { uint32_t bits[2]; };
#ifdef SHOP_TEAM
    // This profile never draws graph pages. Reuse its row mask reservation.
    static_assert(!generated::profile::compact && generated::profile::pageTiles==0);
    union {
        GuardStream guards{};
        Mask rows[generated::profile::gates];
    };
#ifdef SYS_GBA
    static_assert(sizeof(guards)<=sizeof(rows));
#endif
#else
    Mask rows[generated::profile::gates ? generated::profile::gates : 1];
#endif
    int x, y, z;
    bsp::SectorId root;
    bool valid{};
};

struct ObjFrame {
    OamEntry oam[MaxObjEntries];
    uint8_t actorCount, entryCount, matrixCount, cycleTick;
    uint16_t wallCycles; // Each abutting strip charges every row once.
    uint16_t wallWordCount, fragmentWords;
#ifdef SHOP_GAME
    uint8_t wash;
    uint8_t roomLighting; // Published with the OAM page, in existing alignment padding.
#endif
#ifdef SYS_GBA
    uint32_t words[WallWordCapacity];
#else
    // Software presentation can read any finished page, even after
    // a subsequent build. Keep that page's actor pixels beside its walls.
    uint32_t words[WallWordCapacity + FragmentWords];
#endif
    // One row interval per opening in the compiled chain.
    struct Entrance {
        uint8_t first, end;
        enum Route : uint8_t { Closed, Full, Front, Joined, Vista } route;
    } entrances[generated::profile::gates ? generated::profile::gates : 1];
    bsp::SectorId root;
#if defined(SHOP_GAME) && defined(SHOP_PAVING)
    // Index the resident ground graphics from the displayed camera.
    struct Paving { uint8_t floorMap, contactMap; } paving;
#endif
    // Seam construction and folded gameplay occupy disjoint render paths.
    // Bit 15 selects a baked emitter. Otherwise the socket is a glove.
    union { int jambRatio; uint16_t gripUV; };
    int jambStep;
    std::conditional_t<generated::profile::compact, PortalFrame, GraphPage> portal;
};

// GBA matrices are interleaved with attributes, independently of
// the order in which objects are selected on a scanline.
__attribute__((always_inline)) inline unsigned internMatrix(ObjFrame& frame, ObjAffine m) {
    for (unsigned i = 0; i < frame.matrixCount; ++i) {
        const auto* p = frame.oam + 4 * i;
        if (p[0].affine == m.pa && p[1].affine == m.pb && p[2].affine == m.pc &&
            p[3].affine == m.pd)
            return i;
    }
    if (frame.matrixCount == MaxObjAffineMatrices) return MaxObjAffineMatrices;
    const unsigned id = frame.matrixCount++;
    auto* p = frame.oam + 4 * id;
    p[0].affine = m.pa;
    p[1].affine = m.pb;
    p[2].affine = m.pc;
    p[3].affine = m.pd;
    return id;
}

template<class Copy>
inline void uploadOam(volatile uint16_t* dst, const ObjFrame& frame, unsigned previous, Copy copy) {
    const auto* src = reinterpret_cast<const uint16_t*>(frame.oam);
    const unsigned end = 4u * frame.entryCount;
    if (end) copy(dst,src,end);
    for (unsigned h = end + 3; h < 16u * frame.matrixCount; h += 4)
        dst[h] = src[h];
    for (unsigned i = frame.entryCount; i < previous; ++i)
        dst[i * 4] = 0x0200;
}

inline void uploadOam(volatile uint16_t* dst, const ObjFrame& frame, unsigned previous) {
    uploadOam(dst,frame,previous,[](volatile uint16_t* to,const uint16_t* from,unsigned count) {
        for (unsigned h=0;h<count;++h) to[h]=from[h];
    });
}

static_assert(sizeof(OamEntry) == 8);
static_assert(offsetof(OamEntry, affine) == 6);
static_assert(sizeof(ObjAffine) == 8);
static_assert(FirstStreamTile + (WallWordCapacity + FragmentWords) / 8 <= 1024);
