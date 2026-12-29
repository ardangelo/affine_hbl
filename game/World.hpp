#pragma once
#include "Input.hpp"
#include "render/Renderer.hpp"
namespace play { struct Player; struct Movement; struct PlayerCommand; }

class World {
    bsp::SectorId currentSector_;
    uint16_t baselineStackHash_;
    int32_t renderProbeY_;
    int32_t renderProbeZ_;
    bsp::SectorId renderProbeCurrentSector_;
    bsp::SectorId renderSectorCache_;
    bool renderSectorCacheValid_;
    Mobj mobjs_[MaxMobjs];
    uint8_t cycleTick_{};
    void animatePalette() {
        using namespace generated::assets;
        if constexpr (cycleIndex)
            if (++cycleTick_ == sizeof(cycleColors)/sizeof(*cycleColors)) cycleTick_ = 0;
    }
#ifndef SHOP_LONGPLAY
    void renderInspection(RenderFrame&, LightingFrame&, MapDepthFrame&, ObjFrame*, GeometryReuse*, bool);
#endif
    void reset();
    void moveCamera(TicCommand);

public:
#ifdef SHOP_GAME
    unsigned cameraRoute{};
    struct Heading {
        int leg{}, elapsed{}, duration{};
        bool backward{}, pendingFlip{};
        // Visual heading in sixteenths of a turn relative to the aisle.
        static constexpr int16_t sine[]={0,98,181,237,256,237,181,98,0,-98,-181,-237,-256,-237,-181,-98};
        uint8_t body{};
        int8_t spin{};
        uint16_t gait{};
        // Aisle coordinates are independent of the cardinal view.
        uint8_t orbit{};
        bool sideways{};
        int8_t pan{}, pending{};
        int axis() const { return 2*backward+sideways; }
        void rotate(int quarter) {
            const int q=(axis()+quarter+4)&3;
            backward=q>=2;
            sideways=q&1;
        }
        int right(int x,int z) const {
            const int t=sideways ? -z : x;
            return backward ? -t : t;
        }
        int ahead(int x,int z) const { return right(z,-x); }
        int halfTime() const { return pan==2 || pan==-2 ? 6 : 4; }
    } heading;
#endif
    Camera camera;
    RendererDiagnostics diagnostics;
    SpriteDiagnostics spriteDiagnostics;
    SpritePlan spritePlan{};
#ifdef TURN_CROWD
    CrowdHistory crowd{};
#endif
#if __has_include("turn_profile.hpp")
    // The opaque turn overlay only needs actors from the reference sector.
    bool turnActorsOnly = false;
#else
    static constexpr bool turnActorsOnly = false;
#endif

#ifdef SHOP_GAME
    // Only wall displacement carries over. The live operator pose
    // and follow anchor are sampled afresh on every tic.
    struct Recovery {
        int16_t offset{}, velocity{};
        int advance();
        void contact(int displacement);
    } recoverX, recoverZ;
#endif
    World();
    void Tick(TicCommand cmd = {});
    void Tick(play::Player&, const play::Movement&, play::PlayerCommand);
    Mobj& actor(unsigned slot) { return mobjs_[slot]; }
    void SetView(WorldX x, MapCoord y, MapCoord z, SignedAngle pitch, Angle fov);
    void FollowView(WorldX, MapCoord, MapCoord, SignedAngle, Angle, bsp::SectorId);
    void Render(RenderFrame& frame, LightingFrame& lighting, MapDepthFrame& depth,
                ObjFrame* objects = nullptr, GeometryReuse* reuse = nullptr, bool shadows = true);
#ifdef RENDER_BENCHMARK
    auto& benchmarkObjects() { return mobjs_; }
#endif
};
