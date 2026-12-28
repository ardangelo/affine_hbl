#include "Player.hpp"
#include "game/World.hpp"
#include "game/level/Level.hpp"

void World::Tick(play::Player& player, const play::Movement& config, play::PlayerCommand cmd) {
    if (!player.bound || player.slot >= MaxMobjs || !mobjs_[player.slot].active) return;
#ifdef SHOP_TEAM
    // The session advances a shared guard exactly once after both players move.
    if (!cmd.sharedActors)
#endif
    {
        for (unsigned i = 0; i < MaxMobjs; ++i)
            if (i != player.slot && mobjs_[i].active) play::TickMobj(level::runtime,mobjs_[i]);
    }
    animatePalette();
    player.move(mobjs_[player.slot],config,cmd);
}

namespace play {
namespace {
int clamp(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }

bool allowed(PlayerCommand cmd, int x, int z) {
#ifdef SHOP_GAME
    if (z < cmd.rearLimit) return false;
#endif
    return z <= cmd.forwardLimit && (!cmd.allowed || cmd.allowed(x,z));
}

void approach(Player& p, spatial::Point feet, const Movement& cfg, PlayerCommand cmd) {
    p.cover = p.canVault = 0;
    int best = 65536;
    const int radius = cfg.body.radius;
    for (auto& use : level::covers) {
        const auto& line = level::runtime.linedefs[use.tread];
        if (line.frontSector != feet.sector) continue;
        const auto a = level::runtime.vertices[line.v0], b = level::runtime.vertices[line.v1];
        bool near = feet.z < a.z;
        int distance = near ? a.z - feet.z : feet.z - b.z;
        if (distance < radius || distance > use.approach || a.y <= feet.y) continue;
        int side = near ? 1 : 2;
        if (use.coverSides & side) p.cover = 1;
        if (cmd.busy || cmd.aim || !(use.vaultSides & side) || distance >= best ||
            a.y - feet.y > cfg.maxVault || use.landing < radius) continue;
        int dest = near ? b.z + use.landing : a.z - use.landing;
        const auto& r = spatial::bounds(feet.sector);
        if (dest - radius < r.start || dest + radius > r.end ||
            !allowed(cmd,feet.x,dest)) continue;
        // Rise vertically, cross entirely above the tread, then descend
        // vertically. Bound the whole swept volume, including between tics.
        auto path = spatial::sample(feet.sector, (near ? feet.z : dest) - radius,
                                    (near ? dest : feet.z) + radius);
        if (path.floor > a.y || path.ceiling < a.y + 100 + cfg.body.height ||
            spatial::sample(feet.sector,dest-radius,dest+radius).floor != feet.y) continue;
        best = distance;
        p.canVault = 1;
        p.launch = feet.z;
        p.landing = dest;
        p.lift = a.y - feet.y;
    }
}

void sweep(spatial::Point& p, spatial::Body body, int dx, int dz, PlayerCommand cmd) {
    auto next = p;
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
    // A diagonal or sprint can leave less than a substep to the bend.
    if (dz>0 && p.z<cmd.forwardLimit && p.z+dz>cmd.forwardLimit) dz=cmd.forwardLimit-p.z;
    if (dz<0 && p.z>cmd.rearLimit && p.z+dz<cmd.rearLimit) dz=cmd.rearLimit-p.z;
#endif
    if (!allowed(cmd,p.x+dx,p.z+dz)) return;
#ifdef SHOP_GAME
    if constexpr (profile::forks) {
        if (cmd.previewRooms) {
            if (spatial::previewStep(next,body,dx,dz,cmd.previewRooms)) p = next;
            return;
        }
    }
#endif
    if (spatial::step(next,body,dx,dz)) p = next;
}
} // namespace

bool Player::bind(World& w, uint16_t id, const Movement& cfg) {
    *this = {};
    if (id >= level::runtime.mapThings.count || cfg.body.radius <= 0 || cfg.body.height <= 0 ||
        cfg.body.step < 0 || cfg.body.drop < 0 || cfg.riseTicks <= 0 || cfg.zoomTicks <= 0)
        return false;
    auto& m = w.actor(id);
    spatial::Point feet{m.x.raw(),m.y.raw(),m.z.raw(),m.sector};
    if (!m.active || feet.sector >= profile::rooms || feet.z < spatial::bounds(feet.sector).start ||
        feet.z > spatial::bounds(feet.sector).end || !spatial::step(feet,cfg.body,0,0) || feet.y != m.y.raw()) return false;
    bound = true;
    slot = MobjId(id);
    ground = feet.y;
    move(m,cfg,{});
    crouch = cover ? cfg.riseTicks : 0;
    return true;
}

void Player::move(Mobj& m, const Movement& cfg, PlayerCommand cmd) {
    int x = m.x.raw(), z = m.z.raw();
    spatial::Point p{x,ground,z,m.sector};
    if (!travel) {
        int dx = clamp(cmd.strafe,-1,1), dz = clamp(cmd.forward,-1,1);
        bool run = cmd.sprint && !cmd.aim;
        int speed = cmd.aim ? cfg.aim : run ? cfg.sprint : cfg.walk;
        if (dx && dz) speed = (speed*181 + 128) >> 8;
        const int increment = cfg.body.radius < 32 ? cfg.body.radius : 32;
        for (int left = speed; left > 0 && (dx || dz); left -= increment) {
            int d = left < increment ? left : increment;
            if (dx) sweep(p,cfg.body,dx*d,0,cmd);
            if (dz) sweep(p,cfg.body,0,dz*d,cmd);
        }
        ground = p.y;
        side = (p.x > x) - (p.x < x);
#ifdef SHOP_GAME
        if (cmd.backward) side = -side;
#endif
        motion = p.x == x && p.z == z ? Stand : run ? Run : Walk;
        bool retreat = p.z < z;
#ifdef SHOP_GAME
        if (cmd.backward) retreat = p.z > z;
#endif
        if (motion != Stand) stride = (stride + (retreat ? -speed : speed)) & 1023;
        approach(*this,p,cfg,cmd);
        if (canVault && cmd.action && !held) travel = 1;
    }
    if (travel) {
        motion = Vault;
        int k = travel <= 10 ? travel : VaultTicks - travel;
        p.z = launch + (landing-launch)*clamp(travel-5,0,10)/10;
        p.y += k < 5 ? lift*k*(10-k)/25 : lift+(k-5)*(15-k)*4;
        cover = canVault = 0;
        if (++travel > VaultTicks) travel = 0;
    }
    m.x = WorldX::fromRaw(p.x);
    m.y = MapCoord::fromRaw(p.y);
    m.z = MapCoord::fromRaw(p.z);
    m.sector = p.sector;
    aiming = cmd.aim && motion != Vault;
    zoom = clamp(zoom + (aiming ? 1 : -1),0,cfg.zoomTicks);
    bool duck = cover && !aiming;
#ifdef SHOP_GAME
    duck = duck && cmd.autoDuck;
#endif
    crouch = motion == Vault ? 0 : clamp(crouch + (duck ? 1 : -1),0,cfg.riseTicks);
    held = cmd.action;
}
} // namespace play
