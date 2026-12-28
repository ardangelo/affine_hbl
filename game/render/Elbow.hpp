#pragma once
#include "Turn.hpp"
#include "game/level/Level.hpp"
#if defined(SHOP_ELBOW) && defined(SHOP_GAME)
#include "game/shop/Folded.hpp"

namespace turns::elbow {
// Both pixels of a peripheral pair share the same scenery ray and visibility.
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
    uint8_t cutaway=0;
    uint8_t cutRoom=0;
    uint16_t endInset=0;
    uint8_t rayEdge=0;
    bool climbing=false;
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
// The GBA can share ray storage when there is no portal tile upload.
// Each ray records its solid stop and up to five low intersections.
// The Hall and Street shutters close off the earlier rails and displays,
// so their nearest low solid reuses the same hit space. A lintel only limits
// the top if the billboard is on its far side.
struct Sight {
    uint32_t lintel[2];
};
extern Sight sight[120];
constexpr int stride=6;
static_assert(120*stride*sizeof(uint32_t)<=sizeof(PortalFrame::words));
__attribute__((always_inline)) inline Span opening(const ObjFrame& page,int i,int depth,int edge) {
    const auto* ray=page.portal.words+i*stride;
    const unsigned stop=*ray;
    if (int(stop&65535)<depth) return {};
    int top=0, bottom=80;
    for (unsigned j=0;j<(stop>>24);++j) {
        const auto hit=sight[i].lintel[j];
        if (int(hit&65535)<depth) top=hit>>16;
    }
    for (unsigned j=(stop>>16)&255;j;--j) {
        const auto hit=ray[j];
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
                  const Mobj* foreground, const Mobj& player);
void draw(const View&, int subjectDepth, ObjFrame&, RenderFrame&, LightingFrame&, MapDepthFrame&,
          bool vendorHiding=false);
}
#endif
