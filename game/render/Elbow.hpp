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
// Where the folded side walls cut into the unfolded BSP lanes.
constexpr bool inLane(int x,int z,int radius) {
    if (z<=path.start && x>wall-radius) return false;
    if (z>=gate.z && z<=left.start && x<center-north+radius) return false;
    return true;
}
struct Point { int x,z; };
struct View {
    int x,z,cosine,sine;
    int y,focal,horizon;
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

inline Point position(int x,int z) {
    // Ease wide lanes inward on the approaches. A full shoulder offset on
    // the inside of a tight turn would take the feet through the jamb.
    const bool second=z>=left.start-3*256;
    const auto& turn=second ? left : path;
    const int u=z-turn.start, v=turn.end-z;
    if (u<=-3*256 && !second) return {x,z};
    if (v<=-3*256) return second ? Point{shutterCenter+x,north+z-shutter.z}
                                 : Point{wall+z-gate.z,center-x};
    const int a=u<0 ? 256-u : (v>0 ? v/4 : 0);
    const int b=v<0 ? 256-v : (u>0 ? u/4 : 0);
    const int in=(x*a+512)>>10, out=(x*b+512)>>10;
    if (second) return {shutterCenter-advance(v)+out, center+advance(u)-in};
    return {advance(u)+in, center-advance(v)-out};
}

SpritePlan::Cut opening(int x,bool gallery);
void prepare();
void draw(const View&, ObjFrame&, RenderFrame&, LightingFrame&, MapDepthFrame&);
}
#endif
