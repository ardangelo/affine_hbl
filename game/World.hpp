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
    void reset();
    void moveCamera(TicCommand);

public:
#ifdef SHOP_GAME
    unsigned cameraRoute{};
    struct Heading {
        int leg{}, elapsed{}, duration{};
        bool backward{}, pendingFlip{};
        // Visual heading in sixteenths of a turn relative to the aisle.
        uint8_t body{};
        int8_t spin{};
        uint16_t gait{};
        // The half-turn is independent of the room-changing bend.
        uint8_t orbit{};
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
