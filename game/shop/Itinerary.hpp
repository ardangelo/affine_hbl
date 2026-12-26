#pragma once
#include "Encounter.hpp"
#include "system/Optimize.hpp"

#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
namespace shop {
// Districts name landmarks within a leg. They never move the camera, load
// another map or change the player's physical sector.
enum District : uint8_t { Roofs, Laundry, Landing, Cafe, Market, Steps, Video, MiddleHall, Produce, Butchers, Center, Fish, MarketEnd, GlassHall, BigStreet, Court };
enum LaneHint : uint8_t { OnCourse, GoLeft, GoRight };

inline District landmark(int leg,int z) {
    using namespace level::cameraPath;
    if (turns::elbow::bank==turns::elbow::Street)
        return z<street[1].z1 ? GlassHall : z<street[4].z1 ? BigStreet : Court;
    if (turns::elbow::bank)
        return z<market[0].z1 ? MiddleHall : z<market[2].z1 ? Produce :
               z<market[3].z1 ? Butchers : z<market[4].z1 ? Center :
               z<market[6].z1 ? Fish : MarketEnd;
    return leg==0 ? Roofs : leg==1 ? Laundry :
           z<grades[1].z1 ? Landing : z<partitions[2].z1 ? Cafe :
           z<grades[2].z0 ? Market : z<partitions[5].z1 ? Steps : Video;
}

// Show the nearest open edge of the first blocking face, in screen space.
// Do not ask for a lane change before the player clears the preceding row.
inline LaneHint laneHint(int x,int z,bool back) {
    using turns::elbow::panels;
    constexpr int r=movement.body.radius;
    namespace e=turns::elbow;
    if ((!back && e::bank!=e::Street && z>=panels()[6].z1+r) ||
        (back && e::bank && z<=panels()[0].z0-r)) {
        if (__builtin_abs(x)>e::doorClearance) return (x>0)!=back ? GoLeft : GoRight;
        return OnCourse;
    }
    constexpr int count=sizeof(panels())/sizeof(*panels());
    for (int i=0;i<count;++i) {
        const auto& b=panels()[back ? count-1-i : i];
        const int d=back ? z-b.z1 : b.z0-z;
        if (d<r) {
            if (back ? z>b.z0-r : z<b.z1+r) break;
            continue;
        }
        if (d>10*256 || x<=b.x0-r || x>=b.x1+r) break;
        const bool left=b.x1+r>turns::elbow::half-r ||
            (b.x0-r>=r-turns::elbow::half && x*2<b.x0+b.x1);
        return left!=back ? GoLeft : GoRight;
    }
    return OnCourse;
}

GBA_OPTIMIZE("Os") inline void updateRoute(Status& s,World& w) {
    const auto& h=w.heading;
    const auto& p=w.actor(playerSlot);
    const int z=p.z.raw();
    const auto next=landmark(h.leg,z);
    const int unit=z>>8;
    // Four interpolated shades on approach to the street stalls and cold room.
    const auto mix=[](int k) { return k<0 ? 0 : k>4 ? 4 : k; };
    s.lamps=turns::elbow::bank==turns::elbow::Street ?
            13-mix((unit-64)>>1)-mix((unit-72)>>1)-mix((unit-80)>>1)+mix((unit-100)>>1) :
            turns::elbow::bank ? 9+mix((unit-92)>>1) :
            h.leg==2 ? 1+mix((unit-50)>>1)-mix((unit-82)>>1) : 1;
    if (s.locationTicks) --s.locationTicks;
    if (next!=s.district) {
        s.locationTicks=24;
        s.district=next;
    }
    s.routeHint=OnCourse;
    if (h.orbit || h.elapsed) return;
    namespace e=turns::elbow;
    if (p.sector<2) {
        // The camera chart can change before the body clears the jamb.
        // Prompt only while a straight run after the turn fits the opening.
        const int i=p.sector;
        const int offset=h.leg==i ? z-e::approach(i) : p.x.raw();
        if (s.bearing==i && __builtin_abs(offset)<=level::openings[i].right-movement.body.radius &&
            !s.runner.aiming && !s.cover.attached)
            s.turnHint=i ? TurnLeft : TurnRight;
        return;
    }
    const int x=__builtin_abs(p.x.raw());
    bool& reached=e::bank==e::Street ? s.arrived : s.delivered;
    if (e::bank && !reached && z>=profile::lastZ-4*256 && x<=3*256) {
        reached=true;
        s.locationTicks=60;
    }
    if (h.sideways) return;
    s.routeHint=laneHint(p.x.raw(),z,h.backward);
    if (e::bank==e::Street && !s.arrived && !h.backward && z>=e::panels()[6].z1+movement.body.radius && x>3*256)
        s.routeHint=p.x.raw()>0 ? GoLeft : GoRight;
    if (s.routeHint && !h.backward && z>=stockFocus)
        s.turnHint=0;
}
} // namespace shop
#endif
