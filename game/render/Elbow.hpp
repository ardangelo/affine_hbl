#pragma once
#include "Turn.hpp"
#include "game/level/Level.hpp"

#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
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
constexpr int east = shutterCenter + endWall - center;
constexpr int stockEnd = north + profile::lastZ - shutter.z;
static_assert(north >= farJamb && shutterCenter+shutter.right < east);
// The two orthogonal coordinates describe the same floor in the
// connector. Changing chart is a rigid quarter turn about this point.
constexpr int pivot = gate.z-wall;
constexpr int counterX = level::cameraPath::counterX, counterZ = level::cameraPath::counterZ;
struct Point { int x,z; };
constexpr Point rebase(int x,int z,bool returning) {
    return returning ? Point{z-pivot,center-x} : Point{center-z,pivot+x};
}
constexpr bool inLane(int leg,int x,int z,int radius) {
    if (!leg) return x<=wall-radius && z<=farJamb-radius &&
        (z<=counterZ-radius || x>=counterX+radius);
    if (leg==1) {
        if (z<gate.z) return z>=pivot+counterX+radius && x>=gate.left+radius && x<=gate.right-radius;
        if (z<=left.start && x<center-north+radius) return false;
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

inline int advance(int q) {
    if (q<=0) return 0;
    if (q>=steps*64) return reach+q-steps*64;
    const int i=q>>6;
    return bend[i]+(((bend[i+1]-bend[i])*(q&63)+32)>>6);
}

inline Point position(int leg,int x,int z) {
    if (!leg) return {x,z};
    if (z<=left.start-3*256) return {z-pivot,center-x};
    // The Stockroom still uses its original moving bend.
    const int u=z-left.start, v=left.end-z;
    if (v<=-3*256) return {shutterCenter+x,north+z-shutter.z};
    const int a=u<0 ? 256-u : (v>0 ? v/4 : 0);
    const int b=v<0 ? 256-v : (u>0 ? u/4 : 0);
    return {shutterCenter-advance(v)+((x*b+512)>>10), center+advance(u)-((x*a+512)>>10)};
}

SpritePlan::Cut opening(int x,bool gallery);
void prepare();
void draw(const View&, ObjFrame&, RenderFrame&, LightingFrame&, MapDepthFrame&);
}
#endif
