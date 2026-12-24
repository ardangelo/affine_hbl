#pragma once
#include "game/World.hpp"

enum Keys { Left=1, Right=2, Back=4, Action=8, Reload=16, Push=32, Sprint=64, Aim=128 };
enum Phase { Intake, Clear, Crossing, Turbines, Won, Lost };
enum Motion { Stand, Vault, Walk, Run };
constexpr int vaultTicks = 20, zoomTicks = 8;
constexpr int rise = 6, magazine = 3, cycle = 108, reloadTime = 36;
constexpr int playerSlot = 3, hudEntries = 64, hudCycles = 128;
struct Guard {
    int x, y, health, untilShot;
};
struct Follow {
    int x, y, z, vx, vy, vz;
    void update(World&, int zoom, int ground, bool snap);
};

// The first 36 signed words are also read by the browser and emulator replay.
struct Status {
    int phase, health, ammo, crouch, reload, recoil, hurt, hit, lock, shots, ticks;
    int drops, rejects, conflicts, block;
    Guard enemies[3];
    int cooldown, zoom, aiming, motion, travel, stride, cover, canVault, obstructed;
    int previous, launch, landing, ground, side, close;
    Follow camera;

    bool engaged(int i) const;
    void project(World& world);
    void reset(World& world);
    void advance(World& world, unsigned keys);
    void move(World&, unsigned keys);
    void animate(World&);
};
static_assert(offsetof(Status,previous)==36*sizeof(int32_t));
