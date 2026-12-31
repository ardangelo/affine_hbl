#pragma once

#include <cstdint>

class World;
struct SpritePlan;
namespace play { struct Movement; struct PlayerCommand; }

namespace shop {
struct Status;
enum Shelter : int8_t { Open, Rail, LeftJamb, RightJamb };
enum CoverPose : uint8_t {
    Ordinary, Tucked, Lean, LeanShot, ReachShot, HighShot, Ground,
    Drag, Prop, GroundAim, GroundShot, Fall, Kneel,
    RailRise=25, RailAim, RailShot, Crawl=31, Mirrored=12
};

struct Cover {
    Shelter near{}, attached{};
    bool crossing{}, held{}, blind{}, vault{}, down{};
    uint8_t blindRecoil{};
    bool left{}, consumed{};
    uint8_t crawlView{};
    // One-based panel indices. Zero retains the room's own doorway.
    uint8_t nearbyPanel{}, panel{};
    uint8_t falling{}, rising{};
#ifdef SHOP_TEAM
    // Body facing survives a stopped slide. The active weapon can lean
    // independently toward the open shoulder while aiming or reaching.
    enum Facing : uint8_t { Ahead, Toward, East, West };
    Facing facing{};
    uint8_t shift{};
    bool low{};
    void illustrate(const Status&, SpritePlan&) const;
#endif
    int inward() const { return attached==LeftJamb ? 1 : attached==RightJamb ? -1 : 0; }
    bool atEnd{};
    int lean() const { return atEnd ? inward()*320 : 0; }
    void probe(World&,const Status&);
    void input(World&,Status&,unsigned& keys);
    void movement(World&,play::Movement&,play::PlayerCommand&) const;
    void settle(World&,Status&,int dz);
    uint8_t pose(const Status&) const;
    void knockOut(World&,Status&);
};
}
