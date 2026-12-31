#pragma once
#include "game/World.hpp"
#include "Kick.hpp"
#include "Handheld.hpp"
#include "Folded.hpp"
#include "Cover.hpp"
#include "game/level/Level.hpp"

#ifdef SHOP_TEAM
#include "Kane.hpp"
#endif

namespace shop {
enum Keys { Left=1, Right=2, Back=4, Action=8, Reload=16, Push=32, Sprint=64, Aim=128, HandCam=256 };
// Simulation runs at nominal 30 Hz. A subgun interval is three half-tics.
struct WeaponSpec { uint8_t capacity, halfTics, hipWidth, hipHeight; bool automatic; };
inline constexpr WeaponSpec weapons[WeaponCount]={
    {}, {15,10,138,90,false}, {30,12,92,65,true},
    {5,24,158,106,false}, {30,3,191,120,true}
};
enum TurnHint { TurnRight=1, AboutFace=2, TurnLeft=3 };
// Reserve four doubled backdrop strips and up to four simultaneous actor boxes.
constexpr int elbowHudCycles = (ObjScanlineCycles-8*objCycles(64)) & ~7;
// A hit at the floor causes knockdown and leaves the encounter live.
inline constexpr int healthFloor = 1;
#ifdef SHOP_ELBOW
inline constexpr int reactionTicks=6, collapseTicks=18, dischargeTicks=6;
// Column order of the two guard sheets. The original reaction cells keep
// their indices, including the kneeling contact and the prone hold.
enum class GuardBeat : uint8_t {
    Flinch, Kneel, Fall, Low, Lift, Aim, Fire, Recoil, Reload1, Reload2, Reload3,
    Dip, Crouch, Peek, Walk0, Walk1, Walk2, Walk3, Run0, Run1, Run2, Run3,
    Stagger, Buckle, Back1, Back2, Slump1, Slump2
};
enum class GuardDeath : uint8_t { Standing, Advancing, Covered };
// Both angles are measured from world +Z towards +X. Front is column
// zero and the unreflected profile looks to the right.
constexpr unsigned guardDirection(Angle facing,Angle toEye) {
    return ((unsigned(toEye.raw())-facing.raw()+4096)>>13)&7;
}
#endif
enum Phase { Arcade, Clear, Crossing, Gallery, Won, Lost };
inline constexpr play::Movement movement{};
using play::Vault;
using play::Run;
constexpr int zoomTicks = movement.zoomTicks;
constexpr int rise = movement.riseTicks, cycle = 108;
constexpr int muzzleHeight=800, duckStep=84;
constexpr int playerSlot = play::findNamed(level::runtime.mapThings,"Runner"), hudEntries = 64, hudCycles = 128;
// The zero-tic ready state holds until a shot selects its reload frame.
constexpr bsp::SpriteStateId guardPose(const Mobj& actor, bool reloading) {
    const auto ready = level::runtime.thingTypes[actor.type].spawnState;
    return reloading ? level::runtime.spriteStates[ready].next : ready;
}

struct Guard {
    int x, y, health, untilShot;
};
inline constexpr play::FollowConfig viewConfig{};
#ifdef SHOP_ELBOW
inline constexpr int orbitHalf=6;
inline constexpr int stockContact=turns::elbow::exitEdge-movement.body.radius;
// Keep the old framing at rest. Over four units the tracking rate falls
// linearly from full speed to zero. Integrate it for a reversible position
// curve with matching slopes at both ends (all distances in Q8).
inline constexpr int stockFocus=turns::elbow::exitEdge-viewConfig.minimum-viewConfig.margin;
inline constexpr int easeStart=stockFocus-512, easeEnd=stockFocus+512;
static_assert(easeEnd<stockContact);
constexpr int stockOverrun(int z) {
    if (z<=easeStart) return 0;
    if (z>=easeEnd) return z-stockFocus;
    const int t=z-easeStart;
    return (t*t+1024)>>11;
}
#else
inline constexpr int stockContact=profile::lastZ-viewConfig.minimum-viewConfig.margin;
#endif

// The first 36 signed words are also read by the browser and emulator replay.
struct Status {
    int phase, health, ammo, obstructed, reload, recoil, hurt, hit, lock, shots, ticks;
    int drops, rejects, conflicts, block;
    Guard enemies[3];
    int cooldown;
    play::Player runner;
    play::Follow camera;
    Handheld handicam;
    Weapon weapon = Pistol;
    uint8_t rounds[WeaponCount]={0,weapons[Pistol].capacity,weapons[Rifle].capacity,
                                 weapons[Shotgun].capacity,weapons[Subgun].capacity};
    Kick kick{};
    bool press{}, triggerHeld{}, waiting{}, halfTic{};
    void equip(World&, int direction);
    void cycleGun(World& w) { equip(w,weapon==Subgun ? 2 : 1); }
    // Turn prompt, heading in quarter turns, and input edge latches.
    int turnHint{}, bearing{};
    bool bHeld{}, chord{}, flipped{};
    Cover cover{};
#ifdef SHOP_ELBOW
    // Keep the replay prefix stable. World contacts survive camera motion.
    struct Impact {
        turns::elbow::Contact point;
        int x,y;
        bool blocked, surface;
        unsigned inv;
    } incoming[3];
    Impact outgoing{};
    uint8_t surfaceLife{}, surfaceLeg{};
    bool aimSurface{};
    turns::elbow::Contact aim, poseAim;
    bool resumeSight{}, planted{};
    int aimX,aimY;
    // Slopes in Q10, positive right and up relative to the current aisle.
    int16_t yaw{}, pitch{};
    uint8_t raise{};
    bool laser{};
    bool aimLeft{};
    int8_t aimBlend{4};
    struct Line {
        int x,y,z,dx,dy;
        unsigned body{}; // Hip fire follows the displayed body in sixteenths of a turn.
        void horizontal(int length,int& side,int& ahead) const;
        int cast(World&,const Status&,turns::elbow::Contact&,
                 const turns::elbow::Fan* fan=nullptr) const;
    };
    struct Mark {
        turns::elbow::Contact point;
        int16_t x,y;
        uint8_t life;
        bool lethal;
    } marks[3]{};
    void sight(World&,unsigned keys,Line&);
    void looseAim(World&,Line&,bool blind);
    void discharge(World&,Line,bool loose);
    bool alerted;
    // Visual travel in Q8. Zero means the ray has no visible receiver.
    uint16_t beamRange{};
    struct Tactic {
        int16_t aimX, aimZ;
        uint8_t duck, vault, rush, bursts;
        bool moving, underCover;
#ifdef SHOP_TEAM
        // Relative to the player in AI mode, absolute in independent play.
        bool aimKane;
#endif
        int16_t aimY;
        uint8_t reaction, collapse, discharge;
        GuardDeath death;
        uint16_t stride;
        bool running;
        uint8_t pressure, immunity, memory, order;
        int16_t lastX, lastZ;
        GuardBeat beat(int untilShot) const;
        void age() {
            moving=running=false;
            if (pressure) --pressure;
            if (immunity) --immunity;
            if (memory) --memory;
            if (discharge) --discharge;
            if (reaction) --reaction;
            if (collapse) --collapse;
        }
    } tactics[3];
    uint8_t ceaseFire;
    void maneuver(World&);
    void counterattack(World&);
    bool damageGuard(World&,int slot,int damage);

#endif
    // A single countdown drives the hit arc, color ramp and healing.
    // Each guard can fire again before the first HP is restored.
    static constexpr int recoveryStep=20, recoveryDelay=cycle+recoveryStep, arcLife=40;
    uint8_t recovery{};
    unsigned desaturation() const {
        if (health==3) return 0;
        if (!health) return 8;
        return 4*(2-health)+(recovery>=recoveryStep ? 4 : (recovery+4)/5);
    }
#ifdef SHOP_ELBOW
    uint8_t fallTicks{}, plantTicks{};
    turns::elbow::Point source{};
    int16_t lateral{}, forward{};
    // One shared post per defender in two-controller play.
    struct Reserve {
        Mobj actor;
        Guard guard;
        Tactic tactic;
        Impact impact;
    };
    static constexpr int slots=3, rosterSize=6;
    // One dormant counterpart per live actor. Keep the original
    // simulation prefix layout for cartridge and multiboot.
    void selectPosts(World&,const Reserve* posts=nullptr);
    int postId(int i) const { return i+((eastMask>>i)&1)*slots; }
    int defeated() const;
    uint8_t district{}, locationTicks{}, routeHint{}, lamps{1};
    bool delivered{}, arrived{};
    uint8_t shade{}, emerge{};
#endif
    unsigned controls(World&,unsigned keys);

    bool engaged(int i) const;
    void project(World& world);
    void reset(World& world);
    void advance(World& world, unsigned keys);
    bool follow(World&,unsigned keys,bool snap=false);
    void move(World&, unsigned keys);
    void animate(World&);
#ifdef SHOP_TEAM
    bool teamEnabled{}, independent{};
    Kane teammate{};
    bool playingKane{}, handoff{};
    Weapon partnerWeapon=Rifle;
    uint8_t partnerRounds[WeaponCount]={0,15,30,5,30};
    uint8_t partnerReload{}, partnerRecoil{}, partnerCooldown{};
    bool swapRoles(World&);

    void reset(World&,bool withAI);
    // Independent players map their local guard slots to shared spawn IDs.
    turns::elbow::Bank bank{};
    uint8_t owners{7}, casualties{}, danger{};
    unsigned stick{}, command{};
    void travel(World&,unsigned keys,const Reserve* posts=nullptr);
    void shoot(World&);
    bool cameraSkipped{};
    void finish(World&,bool visible=true);
#endif
#ifdef SHOP_ELBOW
    uint8_t eastMask{};
    Reserve dormant[slots]{};
#endif
};
static_assert(offsetof(Status,runner)+offsetof(play::Player,crouch)==35*sizeof(int32_t));


enum Mode { Ready, Running, Paused, Inspect };
struct Session {
    Status status{};
    Mode mode = Ready;
    bool handheld = true, hideHud = false;
    void input(World&, unsigned held, unsigned pressed);
#ifdef SHOP_TEAM
    Status kane{};
    World second;
    Status::Reserve posts[Status::rosterSize]{};
    bool showKane{};
    Status& viewed() { return showKane ? kane : status; }
    const Status& viewed() const { return showKane ? kane : status; }
    World& view(World& first) { return showKane ? second : first; }
    void reset(World&,bool patrol=false);
    void step(World&,unsigned lynchKeys,unsigned kaneKeys);
#else
    Status& viewed() { return status; }
    const Status& viewed() const { return status; }
    World& view(World& first) { return first; }
#endif
};
} // namespace shop
