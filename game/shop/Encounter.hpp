#pragma once
#include "game/World.hpp"
#include "Handheld.hpp"
#include "game/level/Level.hpp"

namespace shop {
enum Keys { Left=1, Right=2, Back=4, Action=8, Reload=16, Push=32, Sprint=64, Aim=128, HandCam=256 };
enum TurnHint { AboutFace=2 };
// Reserve four doubled backdrop strips and up to four simultaneous actor boxes.
constexpr int elbowHudCycles = (ObjScanlineCycles-8*objCycles(64)) & ~7;
enum Phase { Arcade, Clear, Crossing, Gallery, Won, Lost };
inline constexpr play::Movement movement{};
using play::Vault;
using play::Run;
constexpr int zoomTicks = movement.zoomTicks;
constexpr int rise = movement.riseTicks, magazine = 3, cycle = 108, reloadTime = 36;
constexpr int playerSlot = play::findNamed(level::runtime.mapThings,"Runner"), hudEntries = 64, hudCycles = 128;
struct Guard {
    int x, y, health, untilShot;
};
inline constexpr play::FollowConfig viewConfig{};

// The first 36 signed words are also read by the browser and emulator replay.
struct Status {
    int phase, health, ammo, obstructed, reload, recoil, hurt, hit, lock, shots, ticks;
    int drops, rejects, conflicts, block;
    Guard enemies[3];
    int cooldown;
    play::Player runner;
    play::Follow camera;
    Handheld handicam;
    bool freeRun;
    // About-face prompt, heading in quarter turns, and input edge latches.
    int turnHint{}, bearing{};
    bool bHeld{}, chord{}, flipped{};
    unsigned controls(World&,unsigned keys);

    bool engaged(int i) const;
    void project(World& world);
    void reset(World& world, bool freeRun = false);
    void advance(World& world, unsigned keys);
    bool follow(World&,unsigned keys,bool snap=false);
    void move(World&, unsigned keys);
    void animate(World&);
};
static_assert(offsetof(Status,runner)+offsetof(play::Player,crouch)==35*sizeof(int32_t));


enum Mode { Ready, Running, Paused, Inspect };
struct Session {
    Status status{};
    Mode mode = Ready;
    bool handheld = true, hideHud = false;
    void input(World&, unsigned held, unsigned pressed);
};
} // namespace shop
