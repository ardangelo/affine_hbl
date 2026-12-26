#pragma once
#include "Encounter.hpp"
#include "system/Optimize.hpp"

#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
namespace shop {
// Districts name landmarks within a leg. They never move the camera, load
// another map or change the player's physical sector.
enum District : uint8_t { Roofs, Laundry, Landing, Cafe, Market, Steps, Video };
enum LaneHint : uint8_t { OnCourse, GoLeft, GoRight };

constexpr District landmark(int leg,int z) {
    using namespace level::cameraPath;
    return leg==0 ? Roofs : leg==1 ? Laundry :
           z<grades[1].z1 ? Landing : z<partitions[2].z1 ? Cafe :
           z<grades[2].z0 ? Market : z<partitions[5].z1 ? Steps : Video;
}

// Show the nearest open edge of the first blocking face, in screen space.
// Do not ask for a lane change before the player clears the preceding row.
constexpr LaneHint laneHint(int x,int z,bool back) {
    using turns::elbow::partitions;
    constexpr int r=movement.body.radius;
    constexpr int count=sizeof(partitions)/sizeof(*partitions);
    for (int i=0;i<count;++i) {
        const auto& b=partitions[back ? count-1-i : i];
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
    if (s.locationTicks) --s.locationTicks;
    if (next!=s.district) {
        s.locationTicks=24;
        s.district=next;
    }
    s.routeHint=OnCourse;
    if (h.leg!=2 || h.orbit || h.elapsed) return;
    if (!s.delivered && z>=profile::lastZ-4*256) {
        s.delivered=true;
        s.locationTicks=60;
    }
    s.routeHint=laneHint(p.x.raw(),z,h.backward);
}
} // namespace shop
#endif
