#pragma once
#include "Turn.hpp"
#include "game/level/Level.hpp"
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
#include "game/shop/Folded.hpp"

namespace turns::elbow {
// Exposure pairs peripheral columns. Spectrum always shares the colour ray
// between two columns and resolves geometry and visibility separately.
#ifdef SHOP_LONGPLAY
constexpr int outerRays=42;
#else
constexpr int outerRays=46;
#endif
__attribute__((always_inline)) constexpr bool paired(int column, int edge=outerRays) {
    // The outermost pair can straddle a jamb or the edge of a rail.
    return edge==60 || (column>=2 && column<118 && unsigned(column-edge)>=unsigned(120-2*edge));
}
struct View {
    int x,z,cosine,sine;
    int y,focal,horizon;
    bool doubled=false;
    unsigned cutaway=0,extraCut[2]{};
    uint8_t cutRoom=0;
    uint16_t endInset=0;
    uint8_t rayEdge=0;
    bool climbing=false;
    bool fastStock=false,header=false;
    int deck=0,apron=0,split=0,roof=0;
    Point relative(Point p) const {
        const int dx=p.x-x, dz=p.z-z;
        return {(cosine*dx-sine*dz+2048)>>12,(sine*dx+cosine*dz+2048)>>12};
    }
};

#ifdef STAGE_CAMERA
// Editor-only ownership buffer, before actor composition. Zero means
// that the transparent wall layer exposes the affine plane.
namespace audit {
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

// Visible, half-open range of doubled rows at the billboard plane.
struct Span { uint8_t top,bottom; };
// Visible top surfaces in the packed scenery, in the same half-resolution
// grid as the ray. An empty span never receives ink.
struct alignas(4) RaySpan { uint8_t top,bottom; Span surface; };
extern RaySpan runner[120];
// Reuse each span bucket after consuming it for that column. Up to
// three additional hits fit without changing the frame/portal layout.
struct Sight { unsigned extra[3]; };
extern Sight sight[121];
#ifdef SHOP_EXPOSURE
extern bool fullPairs;
#endif
constexpr int stride=6;
static_assert(120*stride*sizeof(uint32_t)<=sizeof(PortalFrame::words));
__attribute__((always_inline)) inline Span opening(const ObjFrame& page,int i,int depth,int edge) {
    const auto* ray=page.portal.words+i*stride;
    const unsigned stop=*ray;
    if (int(stop&65535)<depth) return {};
    int top=0, bottom=80;
    for (unsigned j=(stop>>16)&255;j;--j) {
        const auto hit=j<stride ? ray[j] : sight[i].extra[j-stride];
        if (int(hit&65535)>=depth) continue;
        const int back=hit>>16;
        if (back<bottom) bottom=back;
    }
    // Treads all have the same height. Clamping the far edge to
    // the actor plane handles a billboard standing over a tread.
    return {uint8_t(top),uint8_t(bottom<edge ? edge : bottom)};
}
// Draw-time only, like the actor clip spans. The GBA ray array survives
// until HUD composition. Host builds reuse the portal page for Runner art.
struct LaserView {
    const MapDepthFrame* planes;
    const RenderFrame* frame;
    int hand, count, railScale;
    struct Layer { int16_t z; uint8_t end, id; } layers[MaxMobjs];
#ifndef SYS_GBA
    uint32_t rays[120*stride];
#endif
};
extern LaserView laserView;
int counterEdge(const View&, int depth);
void finishRunner(ObjFrame&, SpriteDiagnostics&, const SpritePlan&);
void finishActors(ObjFrame&, SpriteDiagnostics&, const SpritePlan&, const View&,
                  const Mobj* foreground, const Mobj& player,
                  const RenderFrame&, const MapDepthFrame&);
void draw(const View&, int subjectDepth, ObjFrame&, RenderFrame&, LightingFrame&, MapDepthFrame&);
}
#endif
