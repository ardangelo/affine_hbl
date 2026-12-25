#pragma once
#include "Turn.hpp"
#include "game/level/Level.hpp"

#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
namespace turns::elbow {
// The authored Z remains distance along the route for simulation. In the
// local XZ chart the Arcade runs north and the Gallery runs east. The
// same jamb therefore has one position from either side of the bend.
inline constexpr auto& path = level::cameraPath::paths[0];
inline constexpr auto& gate = level::openings[0];
constexpr int center = path.start + reach;
constexpr int wall = gate.z - path.end + reach;
constexpr int endWall = level::cameraPath::endWall;
constexpr int nearJamb = center - gate.right, farJamb = center - gate.left;
constexpr int half = -level::layers[0].xOffset;
struct Point { int x,z; };
struct View {
    int x,z,cosine,sine;
    int y,focal,horizon;
    Point relative(Point p) const {
        const int dx=p.x-x, dz=p.z-z;
        return {(cosine*dx-sine*dz+2048)>>12,(sine*dx+cosine*dz+2048)>>12};
    }
};

inline int advance(int q) {
    if (q<=0) return 0;
    if (q>=steps*64) return reach+q-steps*64;
    const int i=q>>6;
    return bend[i]+(((bend[i+1]-bend[i])*(q&63)+32)>>6);
}

inline Point position(int x,int z) {
    // Ease wide lanes inward on the approaches. A full shoulder offset on
    // the inside of a tight turn would take the feet through the jamb.
    const int u=z-path.start, v=path.end-z;
    if (u<=-3*256) return {x,z};
    if (v<=-3*256) return {wall+z-gate.z,center-x};
    const int a=u<0 ? 256-u : (v>0 ? v/4 : 0);
    const int b=v<0 ? 256-v : (u>0 ? u/4 : 0);
    return {advance(u)+((x*a+512)>>10), center-advance(v)-((x*b+512)>>10)};
}

SpritePlan::Cut opening(int x,bool gallery);
void prepare();
void draw(const View&, ObjFrame&);
}
#endif
