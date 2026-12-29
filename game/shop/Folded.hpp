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
constexpr int stockEnd = north + profile::lastZ - shutter.z;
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
inline const auto& panels() {
    return bank==Street ? level::cameraPath::street : bank==Hall ? level::cameraPath::market : partitions;
}
// The four parking bays are on the flat between the ramp and stairs.
// The rear faces west. Shots use a low deck and a taller inset cabin.
inline constexpr auto& streetBays=level::cameraPath::street;
using level::cameraPath::carCount;
using level::cameraPath::counterSlot;
constexpr unsigned streetMask=(1u<<carCount)-1;
inline unsigned lowMask() {
    return bank==Street ? streetMask : bank==Hall ? 1u<<counterSlot : 0;
}
inline constexpr auto& produce=level::cameraPath::market[counterSlot];
constexpr int counterY=groundAt(produce.z0), counterHeight=640;
static_assert(produce.x1-produce.x0==6*256 && produce.z1-produce.z0==5*256 &&
              groundAt(produce.z1)==counterY);
constexpr int parkingY=groundAt(streetBays[0].z0);
constexpr int sedanHeight=1024, hoodHeight=640, trunk=2*256, hood=3*256;
constexpr int carLength=9*256, carWidth=4*256;
static_assert([] {
    for (int i=0;i<carCount;++i) {
        const auto& b=streetBays[i];
        if (b.x1-b.x0!=(i ? carLength : 2048) || b.z1-b.z0!=(i ? carWidth : 768) ||
            groundAt(b.z0)!=parkingY || groundAt(b.z1)!=parkingY) return false;
    }
    return true;
}());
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

// The Kitchen flight rises along +X from the aisle. Its recess is cut
// into the Stock partition only. The other two banks keep their own rows.
namespace kitchen {
constexpr int slot=2;
constexpr auto host=partitions[slot];
constexpr auto corner=position(2,host.x0,host.z0);
constexpr int base=groundAt(host.z0);
constexpr int pitch=192, run=8*pitch, end=run+384, width=3*256, rise=run/2;
static_assert(host.x0+end<=host.x1 && host.z0+width<=host.z1 &&
              base==groundAt(host.z0+width));
constexpr bool inside(int x,int z) {
    return unsigned(x-host.x0)<end && unsigned(z-host.z0)<width;
}
// Local X follows the painted slope continuously onto the flat landing.
constexpr int height(int x) {
    return x<0 ? 0 : x>=run ? rise : x/2;
}
inline int lift(int x,int z) {
    return bank==Stock && inside(x,z) ? height(x-host.x0) : 0;
}
}
inline int groundAt(int x,int z) {
    return groundAt(z)+kitchen::lift(x,z);
}

inline constexpr int doorClearance=shutter.right-play::Movement{}.body.radius;
inline bool inLane(int leg,int x,int z,int radius) {
    if (!leg) return x<=wall-radius && z<=arcadeLimit-radius &&
        (z<=counterZ-radius || x>=counterX+radius);
    if (leg==1) {
        if (z<gate.z) {
            // The approach retains its full turn lane. Only a body that
            // overlaps the gate plane must fit between its jambs.
            if (z>gate.z-radius) return x>=gate.left+radius && x<=gate.right-radius;
            const int lo=z>=gate.z-512 ? path.lane[0] : center-arcadeLimit;
            return z>=pivot+counterX+radius && x>=lo+radius && x<=path.lane[1]-radius;
        }
        return x>=center-north+radius && (z<shop::secondExit || x<=center-south-radius) &&
               z<=approach(1)+eastCounter-shutterCenter-radius;
    }
    if (leg==2 && z<shutter.z) {
        // The Gallery rail and end wall bound the return landing.
        return x>=shop::secondExit+radius-approach(1) && x<=eastCounter-shutterCenter-radius &&
               z>=departure(1)+south-center+radius;
    }
    // Successive rows have disjoint depth ranges. After the first
    // overlap no later panel can touch the half-unit body.
    if (leg==2 && z+radius>panels()[0].z0) {
        for (const auto& b:panels()) {
            if (z+radius<=b.z0) break;
            if (z-radius<b.z1)
                return x+radius<=b.x0 || x-radius>=b.x1 ||
                    (&b==partitions+kitchen::slot && x+radius<=b.x0+kitchen::end &&
                     z-radius>=b.z0 && z+radius<=b.z0+kitchen::width);
        }
    }
    return true;
}
// In route coordinates. Keep both the shoulder and boom clear of
// solid partitions, including the rotating eye during an about-face.
constexpr int panelInset=48;
constexpr int sideClearance=576;
// Axial follow uses zero clearance for the forward framing cone.
// Side and orbit views supply the inset on the long face of a recess.
Point constrainBoom(Point runner,Point eye,int clearance,int sightY,int approach=0);

// Shared bounds in the physical XZ chart. The raster walks rooms, the
// editor intersects individual panels and combat clips a finite segment.
struct Box { int16_t x0,x1,z0,z1,y0,y1; };
inline constexpr Box counters[] = {
    {-half,wall,northRail,northRail+northWidth,floorY,railY},
    {-half,counterX,counterZ,endWall,floorY,railY},
    {eastRail,recess,aisle,north,floorY,railY},
    {recess,east,southWall,south,floorY,railY},
    {eastCounter,east,southWall,north,floorY,railY},
};
constexpr int doorL=shutterCenter+shutter.left, doorR=shutterCenter+shutter.right;
constexpr int westEnd=aisle<0 ? aisle : 0, westTop=north>endWall ? north : endWall;
inline constexpr Box walls[] = {
    {-half,-half,0,endWall,floorY,ceilingY},
    {-half,wall,0,0,floorY,ceilingY},
    {-half,wall,endWall,endWall,floorY,ceilingY},
    {wall,wall,westEnd,nearJamb,floorY,ceilingY},
    {wall,wall,farJamb,westTop,floorY,ceilingY},
    {wall,wall,nearJamb,farJamb,gate.top,ceilingY},
    {wall,recess,aisle,aisle,floorY,ceilingY},
    {recess,recess,southWall,aisle,floorY,ceilingY},
    {recess,east,southWall,southWall,floorY,ceilingY},
    {east,east,southWall,north,floorY,ceilingY},
    {wall,doorL,north,north,floorY,ceilingY},
    {doorR,east,north,north,floorY,ceilingY},
    {doorL,doorR,north,north,shutter.top,ceilingY},
    {shutterCenter-half,shutterCenter-half,north,stockEnd,stockBase,ceilingY},
    {east,east,north,stockEnd,stockBase,ceilingY},
    {shutterCenter-half,east,stockEnd,stockEnd,stockBase,ceilingY},
};
static_assert(shutter.bottom==floorY && shutter.top==gate.top);
struct Contact { int x,y,z; };
constexpr Contact contact(int leg,int x,int y,int z) {
    const auto pt=position(leg,x,z);
    return {pt.x,y,pt.z};
}
constexpr int guardHead=970;
// Tactical line of sight within an aisle. Test the same panel volumes
// as a shot, without tracing the enclosure or computing an impact point.
bool screened(Contact from,Contact to);
// Return the nearest obstruction, including a muzzle starting in cover.
bool blocked(Contact from,Contact to,Contact& impact);
#ifdef SHOP_TEAM
// Shared broad phase for pellets in the flat rooms. Saturation or
// intersection with other geometry falls back to the complete room trace.
struct Fan {
    const Box* boxes[6];
    unsigned count=0;
    bool prepare(Contact from,Contact to,int pad);
    int trace(Contact from,Contact to,Contact& impact,const Contact* targets) const;
};
#endif
// As for blocked(), with live actors competing for the same first contact.
// A zero contact in targets is inactive. The room wins coplanar ties.
int trace(Contact from,Contact to,Contact& impact,const Contact* targets
#ifdef SHOP_TEAM
          ,int count=3
#endif
          );
}
#endif
