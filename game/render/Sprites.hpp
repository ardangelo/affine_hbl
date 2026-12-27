#pragma once

#include "game/generated/diagnostics.gen.hpp"
#include "Frame.hpp"
#include "Objects.hpp"
#include "game/play/Mobj.hpp"

#if __has_include("turn_profile.hpp")
#include "turn_profile.hpp"
#endif
#ifdef TURN_CROWD
// Owned by the view, never by the alternating graphics pages.
static_assert(MaxMobjs <= 32);
struct CrowdHistory {
    uint32_t admitted; // One bit per actor slot.
    uint32_t denied, previousDenied;
    bsp::SectorId root;
};
#endif

struct Camera;

// Reserve space for a presentation overlay. These two slots get first
// choice of resources, but still participate in normal depth ordering.
struct SpritePlan {
    MobjId subject = InvalidMobjId, focus = InvalidMobjId;
    uint8_t overlayEntries = 0;
    uint16_t overlayCycles = 0;
#ifdef SHOP_GAME
    const uint8_t* roomBanks=nullptr;
    bool contacts=false, doubleContacts=false;
    int16_t airborneLiftQ8=0;
    const uint8_t* counterEdges = nullptr;
    uint16_t guardDrop[3]{};
    uint8_t zoom = 0, runnerView = 0;
    int16_t yaw{}, pitch{};
    int8_t swayX{}, swayY{};
    uint8_t raise{};
    int8_t aimBlend{4};
    // The weapon, beam and HUD use a single projection of the traced hit.
    int16_t hitX{}, hitY{}, hitZ{};
    bool sightActive{};
    bool vendorHiding{};
    int16_t sightX{-256}, sightY{-256};
    bool mirrorAim() const {
        if (!raise || !weapon || actionBeat>=2) return false;
        if (!coverPose) return aimBlend<0;
        return (coverPose>=13 && coverPose<=24) || (coverPose>=28 && coverPose<=30);
    }
    uint8_t weapon = 1, gait = 0, actionBeat = 0, coverPose = 0;
    int8_t lateral = 0;
    bool foreground = false; // Opaque turn has already resolved room visibility.
#endif
    int16_t subjectLiftQ8 = 0; // Bottom of a cropped pose relative to the feet.
#ifdef TURN_CROWD
    bool turning = false;
    uint8_t workBudget = 16;
    CrowdHistory* history = nullptr;
#endif
};

inline constexpr int32_t ObjNearDepthQ8 = 64;

struct ProjectedPoint {
    int32_t xQ8;
    int32_t yQ8;
    int32_t depthQ8;
};

bool projectWorldPoint(const Camera&, WorldX x, MapCoord y, MapCoord z, ProjectedPoint&);
uint8_t billboardRotation(const Camera&, const Mobj&);
void emitActors(const bsp::MapData&, const Camera&, const Mobj (&)[MaxMobjs], const RenderFrame&,
                const LightingFrame&, const MapDepthFrame&, ObjFrame&, SpriteDiagnostics&,
                bool shadows = true, SpritePlan plan = {});

#ifdef SHOP_GAME
// Before the next draw, report the actors that survived clipping and OBJ admission.
uint32_t admittedActors(const SpriteDiagnostics&);
bool chargeContact(int top,int height,int cycles);
// Health, ammo and full-width prompts retain their complete row
// allowance. Up to five middle-row HUD slots may repair split texels.
constexpr int HudStart=16, HudEnd=132, EdgeAllowance=5*8;
void chargeHudEdges(uint8_t* rows, int extraCycles);
// After admission, keep the row budget live for split player texels.
// Edge tiles are ordinary 8x8 screen-space OBJ fragments.
bool reserveRunnerEdge(ObjFrame&, int x, int y, unsigned reserved);
void publishRunnerEdges(ObjFrame&, SpriteDiagnostics&, unsigned runner, unsigned previous);
#endif
