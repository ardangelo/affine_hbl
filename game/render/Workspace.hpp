#pragma once
#include <new>
#include "Objects.hpp"
#include "game/play/Mobj.hpp"

// Exactly one foreground pass owns this storage. Placement construction
// starts its lifetime without clearing it. No pointers escape to DMA, IRQ,
// persistent sector caches or a completed frame.
namespace workspace {
struct Portal {
    bsp::SectorId id;
    bsp::LinedefId line;
    uint8_t first, last;
};
struct Geometry {
    struct Windows {
        uint8_t left[160], right[160];
    } windows[2];
    Portal children[160];
};

struct Actors {
    // Sorted starts of constant-cost spans, followed by the row-160 sentinel.
    struct Run {
        uint16_t first, cost;
    } runs[161];
    int count;
    struct Row {
        uint8_t left, right;
    } rows[160];
    bool repair;
    uint32_t hidden[32], visible[32];
    struct Attr {
        uint16_t a, b, c;
    } walls[MaxWallEntries];
    MobjId ids[MaxMobjs];
    struct ActivePath {
        uint8_t first, end, index;
    } paths[generated::profile::compact ? 1 : generated::profile::rooms][2];
    struct Contact {
        MobjId id;
        uint8_t radius, end;
    } admitted[MaxMobjs];
};

struct SideColumn {
    const uint8_t* texels;
    int v, dv;
};
struct PortalColumns {
    SideColumn front[64], rear[64];
};
// The folded scenery pass finishes before actor classification begins.
struct Scenery {
    uint32_t opaque[2][120];
    uint8_t lids[4][80];
};
static_assert(sizeof(Scenery)<=sizeof(Geometry));
union Storage {
    Scenery scenery;
    uint32_t strip[384];
    PortalColumns portal;
    Geometry geometry;
    Actors actors;
};
static_assert(std::is_trivial_v<Storage>);
extern Storage storage;
} // namespace workspace
