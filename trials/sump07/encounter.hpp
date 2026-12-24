#pragma once
#include "game/World.hpp"

enum Keys { Left=1, Right=2, Duck=4, Fire=8, Reload=16, Push=32 };
enum Phase { Intake, Clear, Crossing, Turbines, Won, Lost };
constexpr int secondPost = 20 * 256;
constexpr int rise = 6, magazine = 3, cycle = 108, reloadTime = 36;
struct Guard {
    int x, y, health, untilShot;
};
// Plain signed words shared with the HUD and replay test.
struct Status {
    int phase, health, ammo, crouch, reload, recoil, hurt, hit, lock, shots, ticks;
    int drops, rejects, conflicts, block;
    Guard enemies[3];
    int cooldown, aim, framing;

    bool engaged(int i) const;
    void project(World& world);
    void reset(World& world);
    void advance(World& world, unsigned keys);
};
static_assert(sizeof(Status) == 30 * sizeof(int32_t));
