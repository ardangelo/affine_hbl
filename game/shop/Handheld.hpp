#pragma once
#include "game/play/CameraMotion.hpp"

namespace shop {
// Event envelopes and eight-tic aim transition belong to this encounter.
struct Handheld {
    play::CameraMotion gait{};
    int landing{}, hitSide{};

    void apply(play::FollowConfig& view, const play::Player& p, int tic,
               int recoil, int hurt, int reload, int rearSpace = 256, int tracking = 256) {
        constexpr int8_t drop[] = {-34,-78,-94,-55,-12,18,28,16,4};
        constexpr int8_t kick[] = {0,-13,12,69,108};
        constexpr int8_t impact[] = {0,2,5,4,-3,-11,-14,-3,18,30,19};

        auto offset = gait.advance(play::Motion(p.motion),tic,p.stride);
        if (p.motion==play::Vault && !p.travel) landing = sizeof drop;
        if (landing) {
            const int d = drop[sizeof drop-landing--];
            offset.y += d/5;
            offset.pitch += d*2;
        }
        int gain=256-31*p.zoom;
        if (tracking<256) gain=(gain*tracking)>>8;
        offset.attenuate(gain,rearSpace);
        offset.x += hitSide*impact[hurt];
        offset.pitch += kick[recoil] - impact[hurt]*5;
        if (reload>24) offset.pitch -= 2*(36-reload)*(reload-24);
        offset.apply(view);
    }
};
} // namespace shop
