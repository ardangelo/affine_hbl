#pragma once
#include "game/level/Level.hpp"
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
#include "game/render/TurnTrack.hpp"
#include "Layout.hpp"
#include "Grade.hpp"

namespace turns::elbow {
// The authored Z remains distance along the route for simulation. In the
// local XZ chart the Arcade runs north, the Gallery runs east and the
// Stockroom runs north. Each jamb has one position from either side.
inline constexpr auto& path = level::cameraPath::paths[0];
inline constexpr auto& gate = level::openings[0];
constexpr int center = path.start + reach;
constexpr int wall = gate.z - path.end + reach;
constexpr int endWall = level::cameraPath::endWall;
constexpr int nearJamb = center - gate.right, farJamb = center - gate.left;
// The return lands in the Arcade chart. Its forward extent ends at
// the unfolded sector boundary even when the turn lane extends farther.
constexpr int arcadeLimit = gate.z < center-path.lane[0] ? gate.z : center-path.lane[0];
constexpr int half = -level::layers[0].xOffset;
inline constexpr auto& left = level::cameraPath::paths[1];
inline constexpr auto& shutter = level::openings[1];
constexpr int shutterCenter = wall + left.start - gate.z + reach;
constexpr int north = center + reach + shutter.z - left.end;
constexpr int east = shutterCenter + half;
constexpr int eastCounter = shutterCenter + level::cameraPath::eastPocket;
constexpr int south = center - level::cameraPath::southPocket;
// The open aisle ends at the collision layer. Behind the vault the
// display fills a deeper recess that also clears the turning camera.
constexpr int aisle = center-half;
constexpr int recess = wall+shop::secondExit-gate.z;
constexpr int southWall = south-6*256;
constexpr int stockEnd = north + exitEdge - shutter.z;
constexpr int physicalGroundAt(int z) { return groundAt(shutter.z + z - north); }
static_assert(north >= farJamb && shutterCenter+shutter.right < east);
// The two orthogonal coordinates describe the same floor in the
// connector. Changing chart is a rigid quarter turn about this point.
constexpr int pivot = gate.z-wall;
constexpr int counterX = level::cameraPath::counterX, counterZ = level::cameraPath::counterZ;
// The two vaultable treads come from the same sector profiles as
// movement. Side displays and the return continue to the outer walls.
constexpr int floorY=gate.bottom, stockBase=groundAt(profile::lastZ);
constexpr int northRail=shop::firstRail, northWidth=shop::tread("Arcade-bed1",true)-northRail;
constexpr int eastWidth=shop::secondExit-shop::tread("Gallery-bed1",false), eastRail=recess-eastWidth;
constexpr int surfaceY(const char* name) {
    return level::vertices[level::linedefs[play::findNamed(level::runtime.linedefs,name)].v0].y;
}
constexpr int ceilingY=surfaceY("Arcade-lid");
constexpr int highRoof=ceilingY+20*treadRise;
constexpr int parapetY=544, lintelY=1112, shutterY=1312;
constexpr int railY=surfaceY("Arcade-bed1");
static_assert(railY==surfaceY("Gallery-bed1") && northWidth>0 && eastWidth>0);
struct Point { int x,z; };
// Entry and exit planes through the same pivot in adjacent charts.
constexpr int approach(int index) { return (index ? left : path).start+reach; }
constexpr int departure(int index) { return (index ? left : path).end-reach; }
constexpr int trigger(int index,bool returning) {
    return returning ? departure(index) : approach(index);
}
constexpr Point rebase(int index,int x,int z,bool returning) {
    const int sign=level::cameraPath::paths[index].mirror ? -1 : 1;
    const int axis=returning ? -sign : sign;
    return {axis*(trigger(index,returning)-z),trigger(index,!returning)+axis*x};
}
using level::cameraPath::partitions;
// Chart for the current pass. Independent play selects each body's bank
// before movement and combat, then restores the bank of the displayed view.
enum Bank : uint8_t { Stock, Hall, Street };
inline Bank bank{};
inline constexpr auto& panels() { return level::cameraPath::sales; }
constexpr int leftEdge=-127*256, rightEdge=50*256;
constexpr int lidY=floorY+640;
// The four parking bays are on the flat between the ramp and stairs.
// The rear faces west. Shots use a low deck and a taller inset cabin.
inline constexpr auto& streetBays=level::cameraPath::street;
using level::cameraPath::carCount;
using level::cameraPath::counterSlot;
using level::cameraPath::deliverySlot;
using level::cameraPath::iceSlot;
constexpr int panelCount=sizeof(panels())/sizeof(*panels());
constexpr int fixture(int i) { return level::cameraPath::fixture[i]; }
constexpr bool lowPanel(int i) { return fixture(i)&1; }
constexpr int lid(int i) { return lidY+(i>=54 ? 5*treadRise : 0); }
constexpr int regionStart(int z) { return z>p09 ? 33 : z>p07 ? 16 : 0; }
constexpr int regionEnd(int z) { return z<p07 ? 16 : z<eastAt(62) ? 32 : z<p09 ? 34 : panelCount; }
// Broad phase for body and cover queries. Buckets include every
// panel touching a four-unit strip plus the largest probe margin.
struct Strip {
    uint8_t ids[17]{};
    uint8_t n{};
};
struct Strips {
    Strip bins[49]{};
    constexpr Strips() {
        for (int j=0;j<49;++j) {
            int z=rearEdge+j*1024;
            auto& bin=bins[j];
            for (int i=0;i<panelCount;++i) {
                const auto& b=panels()[i];
                if (b.z1>=z-768 && b.z0<=z+1792) bin.ids[bin.n++]=i;
            }
        }
    }
};
inline constexpr Strips strips{};
inline const Strip& strip(int z) {
    int i=(z-rearEdge)>>10;
    return strips.bins[i<0 ? 0 : i>48 ? 48 : i];
}
constexpr int lowerX(int) { return leftEdge; }
constexpr int upperX(int) { return rightEdge; }
inline constexpr auto& produce=level::cameraPath::market[counterSlot];
constexpr int counterY=groundAt(produce.z1), counterHeight=level::cameraPath::marketHeights[counterSlot];
static_assert(produce.x1-produce.x0==6*256 && produce.z1-produce.z0==5*256 &&
              groundAt(produce.z1)==counterY);
constexpr int parkingY=groundAt(streetBays[0].z0);
inline constexpr int marketEntry=49*256;
// The fish seller stands against the stall inside the half-unit strip
// that no actor center can enter. These coordinates are in route space.
inline constexpr Point fishSeller{level::cameraPath::market[6].x1-704,
                                  level::cameraPath::market[6].z0-96};
constexpr Point position(int leg,int x,int z) {
    if (!leg) return {x,z};
    if (leg==1) return {z-pivot,center-x};
    return {shutterCenter+x,north+z-shutter.z};
}

// The flat stock alcove extends west of the top stair beside the
// apron. Rays into it never cross the five risers in Middle Hall.
// The stockroom floor continues behind its west wall for a cutaway
// camera. The physical aisle starts at 62 m. The camera can extend
// past it while framing the same level from the other direction.
constexpr bool stockCutaway(int x,int z) {
    return x>20*256 && z>=eastAt(60);
}
constexpr bool onDeck(int x,int z) {
    return z>=landing-treadRun/2 || (x>20*256 && z>=eastAt(62));
}
// A 30 cm run occupies 192 Q8 units. Round to the nearest nose.
constexpr int steps(int travel,int n) {
    return travel<96 ? 0 : travel>=192*n-96 ? n : ((travel+96)*2731)>>19;
}
constexpr int groundAt(int x,int z) {
    if (z<eastAt(36) && x<p08) {
        if (x>northAt(55)) return lidY-steps(x-northAt(54)+320,5)*treadRise;
        return lidY+(15-steps(z-p12,15))*treadRise;
    }
    if (x<northAt(87) && z>eastAt(85))
        return lidY+steps(northAt(88)-x,10)*treadRise;
    return onDeck(x,z) ? lidY : groundAt(z);
}
// The eye follows the line through the tread centres. The actor,
// contacts and shots still use the individual flat steps.
inline int cameraGrade(int x,int z,int support) {
    if (x>=northAt(59) || z>=eastAt(24)) return support;
    const int run=z-p12;
    return lidY+(run<=0 ? 15*treadRise : run>=15*treadRun ? 0 :
                 (15*treadRun-run)*2/3);
}
inline constexpr int doorClearance=shutter.right-play::Movement{}.body.radius;
constexpr int panelInset=48, sideClearance=576;
bool inLane(int leg,int x,int z,int radius);
Point constrainBoom(Point runner,Point eye,int clearance,int sightY,int approach=0);

// Shared bounds in the physical XZ chart. The raster walks rooms, the
// editor intersects individual panels and combat clips a finite segment.
struct Box { int16_t x0,x1,z0,z1,y0,y1; };
constexpr int doorL=shutterCenter+shutter.left, doorR=shutterCenter+shutter.right;
struct Contact { int x,y,z; };
constexpr Contact contact(int leg,int x,int y,int z) {
    const auto pt=position(leg,x,z);
    return {pt.x,y,pt.z};
}
constexpr int guardHead=970;
// Tactical sightlines stop at the first obstruction in the same shot volumes.
bool screened(Contact from,Contact to);
// Return the nearest obstruction, including a muzzle starting in cover.
bool blocked(Contact from,Contact to,Contact& impact);
// Shared broad phase for pellets in the flat rooms. Saturation or
// intersection with other geometry falls back to the complete room trace.
struct Fan {
    const Box* boxes[6];
    unsigned count=0;
    bool prepare(Contact from,Contact to,int pad);
    int trace(Contact from,Contact to,Contact& impact,const Contact* targets) const;
};
// As for blocked(), with live actors competing for the same first contact.
// A zero contact in targets is inactive. The room wins coplanar ties.
int trace(Contact from,Contact to,Contact& impact,const Contact* targets
#ifdef SHOP_TEAM
          ,int count=3
#endif
          );
}
#endif
