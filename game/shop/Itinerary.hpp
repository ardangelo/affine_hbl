#pragma once
#include "Encounter.hpp"
#include "system/Optimize.hpp"

#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
namespace shop {
// Districts name landmarks within a leg. They never move the camera, load
// another map or change the player's physical sector.
enum District : uint8_t { Roofs, Laundry, Landing, Cafe, Market, Steps, Video, MiddleHall, Produce, Butchers, Center, Fish, MarketEnd, GlassHall, BigStreet, Court };
enum LaneHint : uint8_t { OnCourse, GoLeft, GoRight };

GBA_OPTIMIZE("Os") inline void updateRoute(Status& s,World& w) {
    const auto& p=w.actor(playerSlot);
    const int z=p.z.raw(), x=p.x.raw();
    const auto next=x<turns::elbow::p08 && z<turns::elbow::eastAt(36) ? Landing :
                    z>=turns::elbow::p10 || x<turns::elbow::northAt(60) ? MarketEnd :
                    z>=turns::elbow::p09 || x>20*256 ? Produce : z>=turns::elbow::p07 ? MiddleHall : Video;
    if (s.locationTicks) --s.locationTicks;
    if (s.district!=next) { s.district=next; s.locationTicks=30; }
    if (x<=turns::elbow::p11 && !s.arrived) { s.arrived=true; s.locationTicks=60; }
    // Blend across each doorway in both directions, independently of
    // the HUD district. Eight increments cover 3.2 metres of travel.
    const int a=z-turns::elbow::p07,b=turns::elbow::p09-z;
    const int spill=4+((a<b ? a : b)>>8);
    s.lamps=spill<0 ? 5 : spill>8 ? 13 : 5+spill;
    const auto& h=w.heading;
    s.routeHint=OnCourse;
    if (next==Landing && !h.sideways && !h.backward && z>=-33*256) s.turnHint=TurnRight;
    if (next==MarketEnd && !h.sideways && !h.backward) s.turnHint=TurnLeft;
    if (x<=turns::elbow::p11 && h.sideways && h.backward) s.turnHint=AboutFace;
    if (h.orbit || s.runner.aiming || s.cover.attached) return;
    if (next==Produce) {
        if (!h.sideways && !h.backward && x<24*256 &&
            ((z>=61*256 && z<66*256) || (z>=79*256 && z<84*256))) s.turnHint=TurnRight;
        if (h.sideways && !h.backward && x>=27*256) s.turnHint=TurnLeft;
        if (!h.sideways && !h.backward && x>21*256 && z>=100*256) s.turnHint=TurnLeft;
        if (h.sideways && h.backward && x<=-28*256) s.turnHint=TurnRight;
    }
    if (h.sideways && !h.backward && x>=-7*256 && x<=-3*256 && z<-26*256)
        s.turnHint=TurnLeft;
    if (!h.sideways && !h.backward && z>=12*256 && z<turns::elbow::p07 && x>-3*256) s.routeHint=GoLeft;
    if (h.sideways && h.backward && z>=12*256 && z<turns::elbow::p07 && x>=-7*256 && x<=-3*256)
        s.turnHint=TurnRight;
}
} // namespace shop
#endif
