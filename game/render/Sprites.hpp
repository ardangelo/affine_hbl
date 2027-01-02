#pragma once

#include "game/generated/diagnostics.gen.hpp"
#include "Frame.hpp"
#include "Objects.hpp"
#include "game/play/Mobj.hpp"
#ifdef SHOP_GAME
#include "game/level/Level.hpp"
#endif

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

// Same 64-pixel pose coordinates as the controlled character.
// Fits the existing padding after GuardArt::mirror on both targets.
struct GuardSupport { int8_t x; uint8_t rx, ry; };

#ifdef SHOP_LONGPLAY
// Reduced drawings already occupy immutable OBJ slots after video boot.
struct GuardArt {
    const bsp::SpritePatch* patch;
    bool mirror;
    GuardSupport support{0,8,3};
};
#elif defined(SHOP_TEAM)
// The patch supplies bounds, pivot and mask. Pixels are a complete 32x32
// 4bpp image in OBJ tile order, in ROM through the lifetime of the page.
struct GuardArt {
    const bsp::SpritePatch* patch;
    const uint16_t* pixels;
    bool mirror;
    GuardSupport support{0,8,3};
};

// The fourth actor is the controlled player. The fifth shows the other
// character, without displacing a guard from the working set.
inline constexpr MobjId KaneSlot=4;
inline constexpr unsigned KaneMarker=FirstStreamTile+generated::assets::streamTiles+36;
static_assert(KaneSlot<MaxMobjs);
#endif

// Reserve space for a presentation overlay. Subject and focus get first
// choice of resources, but still participate in normal depth ordering.
struct SpritePlan {
#ifdef SHOP_TEAM
    int16_t partnerX{}, partnerY{}, partnerZ{};
    int16_t partnerAimX{}, partnerAimY{};
    bool partnerSight{};
    uint8_t kaneAction{}, kaneView{};
    bool playingKane{};
    bool fullBody{};
#ifndef SHOP_EXPOSURE
    bool independent{}; // Two live player simulations share the frame budget.
#endif
    // One-based environmental exposure. Zero uses the free movement bank.
    static constexpr unsigned shelterCount=246, sceneCount=shelterCount+83;
    // Load and land follow the downed poses to preserve all existing pose numbers.
    static constexpr unsigned vaultLoad=sceneCount-1, vaultLand=sceneCount;
    static constexpr unsigned vaultPlant=shelterCount+1;
    uint16_t scene{};
    uint8_t vaultTic{};
    bool reflected{};
    unsigned sceneIndex() const { return (weapon-1)*sceneCount+scene-1; }
#endif
    MobjId subject = InvalidMobjId, focus = InvalidMobjId;
    uint8_t overlayEntries = 0;
    uint16_t overlayCycles = 0;
#ifdef SHOP_GAME
    const uint8_t* roomBanks=nullptr;
    bool contacts=false, doubleContacts=false;
    int16_t airborneLiftQ8=0;
    const uint8_t* counterEdges = nullptr;
#ifdef SHOP_TEAM
    uint16_t guardDrop[KaneSlot+1]{};
    uint8_t guardReaction[GuardStream::slots]{}, guardCollapse[GuardStream::slots]{};
    uint8_t guardBeat[GuardStream::slots]{};
    uint8_t guardBodies{}; // Render-only actors, including settled bodies.
    bool surfaceImpact{};
    GuardArt guardArt[GuardStream::slots]{};
#else
    uint16_t guardDrop[3]{};
#ifdef SHOP_LONGPLAY
    uint8_t guardBeat[3]{}, guardBodies{};
    bool surfaceImpact{};
    GuardArt guardArt[3]{};
#endif
#endif
    uint8_t zoom = 0, runnerView = 0;
    int16_t yaw{}, pitch{};
    uint8_t raise{};
    int8_t aimBlend{4};
    int16_t shoulderQ8{}; // Framing correction for a planted shoulder change.
    // The illustrated bearing stays planted through breathing.
    int16_t hitX{}, hitY{}, hitZ{};
    bool sightActive{};
    int16_t sightX{-256}, sightY{-256};
    bool mirrorAim() const {
        if (!raise || !weapon || actionBeat>=2) return false;
        if (!coverPose) return aimBlend<0;
        return (coverPose>=13 && coverPose<=24) || (coverPose>=28 && coverPose<=30);
    }
    uint8_t weapon = 1, gait = 0, actionBeat = 0, coverPose = 0;
#ifndef SHOP_LONGPLAY
    enum Grade : uint8_t { Level, Uphill, Downhill };
    Grade incline = Level;
    // Shared key for the rendered legs and their support on the ground.
    // Four walk views and five sprint views each have two four-phase cycles.
    int inclineCell(unsigned base) const {
        if (!incline || !base || base>6) return -1;
        constexpr int8_t row[]={0,1,-1,4,-1,2,3,-1,-1};
        const int view=row[runnerView];
        if (view<0 || (view==4 && base<5)) return -1;
        return (base<5 ? 0 : 32)+8*view+4*(incline-1)+gait;
    }
#endif
    bool foreground = false; // Opaque turn has already resolved room visibility.
#ifdef SHOP_TEAM
    uint8_t bodyKey{}, sightKey{}; // Carry, nine reloads and three discharge poses.
    bool sprinting{};
#endif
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
                bool shadows = true, const SpritePlan& plan = {});

#ifdef SHOP_GAME
// Before the next draw, report the actors that survived clipping and OBJ admission.
uint32_t admittedActors(const SpriteDiagnostics&);
bool chargeContact(int top,int height,int cycles);
// Health, ammo and full-width prompts retain their complete row
// allowance. The HUD compositor checks actual usage on each middle
// row before reclaiming slots lent to the teammate and edge repairs.
constexpr int HudStart=16, HudEnd=132;
#ifdef SHOP_TEAM
constexpr int EdgeAllowance=8*8;
#else
constexpr int EdgeAllowance=5*8;
#endif
void chargeHudEdges(uint8_t* rows, int extraCycles);
// After admission, keep the row budget live for split player texels.
// Edge tiles are ordinary 8x8 screen-space OBJ fragments.
bool reserveRunnerEdge(ObjFrame&, int x, int y, unsigned reserved);
void publishRunnerEdges(ObjFrame&, SpriteDiagnostics&, unsigned runner, unsigned previous);
#endif
