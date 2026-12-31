#pragma once
#include "game/play/Mobj.hpp"
#include "game/shop/Folded.hpp"

class World;

namespace shop {
struct Status;

struct Kane {
    static constexpr int lowChest=328, lowHead=lowChest+120;
    Mobj actor{};
    turns::elbow::Contact sight{};
    struct Navigation {
        int16_t x{}, z{};
        uint8_t vault{};
        uint8_t delay{}, review{};
        bool moving{};
        bool travelling{};
    } nav;
    uint16_t aimedAt{}, injuries{}, retreats{}, aimedLynch{};
    uint8_t health{3}, hurt{}, danger{}, down{}, recovery{};
    bool seekCover{};
    uint16_t gait{}, fired{}, hits{}, kills{}, covers{};
    uint8_t action{}, recoil{}, reload{}, aimTime{}, rounds{30};
    int8_t target{-1};
    uint8_t bank{}, watch{}, hide{}, rest{};
    int8_t post{-1};
    int16_t shelter{}, lane{}, edgeZ{};
    bool engaged{};
    uint8_t flank{},waypoint{};

    turns::elbow::Contact body() const {
        if (!actor.active) return {};
        return turns::elbow::contact(actor.sector,actor.x.raw(),actor.y.raw()-(action==9 ? turns::elbow::guardHead-lowHead : down ? 704 : 0),actor.z.raw());
    }

    void takeHit();
    void tick(Status&, World&);
};
}
