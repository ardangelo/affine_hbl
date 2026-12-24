#pragma once
#include "game/World.hpp"
#include "Turn.hpp"

namespace shop {
struct Route {
#if KL2_CHAIN
    // Overscan both lenses with a common horizontal eye and level pitch.
    Camera reference;
    static constexpr int liftLimit = 6*64; // Q8 displacement from spawn
#endif
    int position, index;
    const Elbow& corner() const { return elbows[KL2_CHAIN ? index : 0]; }
    int z() const { return corner().source(position,outgoing); }
    bool outgoing, entering, wide, primed, left;
    uint16_t spawnFov;
    bool backwards, redirect;
    bool turning() const { return position > corner().start && position < corner().stop(); }
    bool atEndpoint() const { return position == corner().start || position == corner().stop(); }
    Turn turn() const { return {position - corner().start, outgoing, entering, left}; }

    const Camera& source([[maybe_unused]] const Camera& live) const {
#if KL2_CHAIN
        return reference;
#else
        return live;
#endif
    }

    void target(World& world) {
        request(source(world.camera), MapCoord::fromRaw(corner().inZ), MapCoord::fromRaw(corner().outZ), index & 1);
    }

    void reset(World& world) {
        TicCommand cmd{};
        cmd.reset = true;
        world.Tick(cmd);
        position = index = 0;
        backwards = redirect = outgoing = entering = primed = left = false;
        spawnFov = world.camera.projection.verticalFov.raw();
        world.SetView(wide ? WorldX::fromRaw(128) : world.camera.x, world.camera.y,
                      MapCoord::fromRaw(z()),
                      wide ? SignedAngle{1092} : world.camera.projection.pitch,
                      wide ? Angle{14200} : Angle{spawnFov});
#if KL2_CHAIN
        reference = world.camera;
        reference.x = WorldX::fromRaw(0);
        reference.projection.setPitch(SignedAngle{0});
        reference.projection.setVerticalFov(Angle{14564}); // 80 degrees
#endif
        target(world);
        if constexpr (!KL2_CHAIN) world.actor(0).velocityX = WorldX::fromRaw(-16);
    }

    // Hold A to shift the track laterally or pitch the camera. Select
    // switches the lens and example pose without restarting simulation.
    void advance(World& world, int direction, int strafe = 0, int tilt = 0, bool select = false, bool chooseLeft = false,
                 [[maybe_unused]] int lift = 0) {
        if (KL2_CHAIN || !turning()) {
            const auto& c = world.camera;
            int x = c.x.raw(), pitch = c.projection.pitch.raw();
            Angle fov = c.projection.verticalFov;
            if (select) {
                wide = !wide;
                x = wide ? 128 : 0;
                pitch = wide ? 1092 : 0;
                fov = wide ? Angle{14200} : Angle{spawnFov};
            }
            x += strafe * 64;
            pitch += tilt * 364;
            if (x > 128) x = 128;
            if (x < -128) x = -128;
            if (pitch > 1092) pitch = 1092;
            if (pitch < -1092) pitch = -1092;
            int y = c.y.raw();
#if KL2_CHAIN
            const int base = reference.y.raw();
            y += lift * 64;
            if (y > base + liftLimit) y = base + liftLimit;
            if (y < base - liftLimit) y = base - liftLimit;
#endif
            if (x != c.x.raw() || y != c.y.raw() || pitch != c.projection.pitch.raw() ||
                fov != c.projection.verticalFov)
                world.SetView(WorldX::fromRaw(x), MapCoord::fromRaw(y), c.z, SignedAngle{int16_t(pitch)}, fov);
            if constexpr (!KL2_CHAIN) target(world);
        }
        const bool previous = turning();
        const int next = position + direction;
        // Reject only travel into a stale turn. Backing out, changing
        // the pose again and ticking actors remain possible at the line.
        const bool blocked = !previous && next > corner().start && next < corner().stop() &&
                             (!ready() || (!KL2_CHAIN && position == corner().stop() && !primed));
        if (!blocked && next >= 0 && next <= end) position = next;
        // Start the next job two steps past an elbow. On an about-face
        // restore the cached pair one step before reaching its boundary.
        if constexpr (KL2_CHAIN) {
            const int prior = index;
            if (index+1<count && position>corner().stop() &&
                (position>=elbows[index+1].start-1 ||
                 (direction>0 && position==corner().stop()+2))) ++index;
            else if (index && position<corner().start &&
                     (position<=elbows[index-1].stop()+1 ||
                      (direction<0 && position==corner().start-2))) --index;
            left = corner().left;
            if (prior != index) target(world);
        }
        primed = false;
        entering = turning() && !previous;
        if constexpr (KL2_CHAIN) {
            // The other slot may now belong to a different neighbour.
            redirect = entering || (turning() && direction && backwards != (direction < 0));
            if (redirect) backwards = direction < 0;
        }
        // Latch only on successful forward entry. Reverse traversal and
        // mid-turn holds keep the same elbow even after B is released.
        if (KL2_SINGLE && !KL2_CHAIN && entering && next == corner().start+1) left = chooseLeft;
        // The build buffers alternate. Each gets a stable camera during the turn.
        if (!KL2_CHAIN || !entering) outgoing = turning() ? !outgoing : position >= corner().stop();
        world.Tick();
        const int z = this->z();
        if (world.camera.z.raw() != z)
            world.SetView(world.camera.x, world.camera.y, MapCoord::fromRaw(z),
                          world.camera.projection.pitch, world.camera.projection.verticalFov);
    }

    // Single-elbow builds can borrow the actors from the live endpoint.
    // The chain needs a fresh actor pass at its wider reference FOV.
    void beforeRender(const ObjFrame& last, const uint32_t* fragments) const {
        if (!KL2_CHAIN && entering && outgoing) refresh(false, last, fragments);
    }

    bool finish(const Camera& camera, ObjFrame& page, uint32_t* fragments) {
        if (turning()) return compose(turn(), camera, source(camera), page, fragments);
        if (!KL2_CHAIN && position == corner().stop() && ready()) {
            refresh(true, page, fragments);
            primed = true;
        }
        return true;
    }

    // The forward aperture would otherwise show the gallery guards twice.
    // Mask only during projection, so all actors continue ticking.
    template<class Render>
    void render(World& world, Render draw) const {
        // Chain entry starts on the nearer side. The other page joins
        // on the following tic and both then reuse their geometry.
        if (entering || KL2_CHAIN) {
            // A portal is also visible down the unfolded map. Only admit
            // actors from the source sector, without reviving inactive ones.
            const auto room = index + int(outgoing);
            uint8_t active[MaxMobjs];
            for (unsigned i = 0; i < MaxMobjs; ++i) {
                auto& actor = world.actor(i);
                active[i] = actor.active;
                if ((!KL2_CHAIN && entering) || actor.sector != room) actor.active = false;
            }
#if KL2_CHAIN
            // Actors must be drawn in the same coordinates as the static
            // pixels. Only the final warp uses the player's live projection.
            if (turning()) {
                const Camera live = world.camera;
                world.camera = reference;
                world.camera.z = live.z;
                draw();
                world.camera = live;
            } else {
                draw();
            }
#else
            draw();
#endif
            for (unsigned i = 0; i < MaxMobjs; ++i) world.actor(i).active = active[i];
            return;
        }
        if (outgoing) return draw();
        const auto a = world.actor(0).active, b = world.actor(1).active;
        world.actor(0).active = world.actor(1).active = false;
        draw();
        world.actor(0).active = a;
        world.actor(1).active = b;
    }
};
}
