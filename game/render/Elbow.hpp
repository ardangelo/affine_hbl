#pragma once
#include "Turn.hpp"
#include "game/level/Level.hpp"
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
#include "game/shop/Layout.hpp"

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
static_assert(north >= farJamb && shutterCenter+shutter.right < east);
// The two orthogonal coordinates describe the same floor in the
// connector. Changing chart is a rigid quarter turn about this point.
constexpr int pivot = gate.z-wall;
constexpr int counterX = level::cameraPath::counterX, counterZ = level::cameraPath::counterZ;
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
constexpr bool inLane(int leg,int x,int z,int radius) {
    if (!leg) return x<=wall-radius && z<=farJamb-radius &&
        (z<=counterZ-radius || x>=counterX+radius);
    if (leg==1) {
        if (z<gate.z) return z>=pivot+counterX+radius && x>=gate.left+radius && x<=gate.right-radius;
        return x>=center-north+radius && (z<shop::secondExit || x<=center-south-radius) &&
               z<=approach(1)+eastCounter-shutterCenter-radius;
    }
    if (leg==2 && z<shutter.z) {
        // The Gallery rail and end wall bound the return landing.
        return x>=shop::secondExit+radius-approach(1) && x<=eastCounter-shutterCenter-radius &&
               z>=departure(1)+south-center+radius;
    }
    return true;
}
struct View {
    int x,z,cosine,sine;
    int y,focal,horizon;
    bool doubled=false;
    Point relative(Point p) const {
        const int dx=p.x-x, dz=p.z-z;
        return {(cosine*dx-sine*dz+2048)>>12,(sine*dx+cosine*dz+2048)>>12};
    }
};

#ifdef STAGE_CAMERA
// Editor-only ownership buffer, before actor composition. Zero means
// that the transparent wall layer exposes the affine plane.
namespace trace {
enum Surface { Plane, ArcadeWall, GalleryWall, StockWall, Arch, Door, LowRail, HighRail };
inline View eye{};
struct Contact { int x,y,shear; bool valid; };
inline Contact subject{};
inline bool wrongPanel{};
inline uint8_t owner[80][120];
inline int distance[80][120];
inline void mark(int x,int lo,int hi,int id,int depth) {
    for (int y=lo;y<hi;++y) {
        owner[y][x]=id;
        distance[y][x]=depth;
    }
}
}
#endif

constexpr Point position(int leg,int x,int z) {
    if (!leg) return {x,z};
    if (leg==1) return {z-pivot,center-x};
    return {shutterCenter+x,north+z-shutter.z};
}

SpritePlan::Cut opening(int x,bool gallery);
// Visible, half-open range of doubled rows at the billboard plane.
struct Span { uint8_t top,bottom; };
extern Span runner[120];
void finishRunner(ObjFrame&, SpriteDiagnostics&, unsigned reserved);
void draw(const View&, int subjectDepth, ObjFrame&, RenderFrame&, LightingFrame&, MapDepthFrame&);
}
#endif
