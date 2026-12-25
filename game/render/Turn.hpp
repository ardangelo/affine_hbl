#pragma once
#include "Renderer.hpp"
#include "TurnTrack.hpp"

#ifdef SHOP_GAME
#define TURN_CACHE_PADDING 40
#endif

namespace turns {
constexpr unsigned bank = generated::profile::actorBase - 1;
#ifdef TURN_CACHE_PADDING
constexpr int padding = TURN_CACHE_PADDING;
constexpr int storedPadding = 0;
#else
// Direct sampling from live layers for uncached comparisons.
constexpr int padding = 32;
constexpr int storedPadding = padding;
#endif
static_assert(padding > 0 && padding % 4 == 0);
constexpr unsigned imageRows = 80;
constexpr unsigned complete = 1 + imageRows + storedPadding;
void initialize();
struct Layers {
    const RenderFrame& frame;
    const LightingFrame& light;
    const ObjFrame& page;
};
#ifndef SHOP_GAME
extern unsigned progress[2];
#ifdef TURN_CACHE_PADDING
extern unsigned activeBuilds;
#endif
inline bool ready() { return progress[0] == complete && progress[1] == complete; }
void request(const Camera&, MapCoord front, MapCoord back, unsigned slot = 0);
// Repeat while needsGeometry(side). A staged graph profile runs one
// geometry phase per call. A true return means success, not completion.
bool buildGeometry(const Camera&, unsigned side);
bool needsGeometry(unsigned side);
Layers layers(unsigned side);
void beginSampling();
#ifdef TURN_CACHE_PADDING
// After the active pair completes, predict into the opposite slot.
// A request for that slot resumes a matching partial raster.
bool predict(const Camera&, const Elbow&);
bool predicting();
void cancelPrediction();
void predictRow();
#endif
void sample(unsigned side, const Layers&);

void refresh(bool side, const ObjFrame&, const uint32_t*);
bool compose(Turn, const Camera&, const Camera&, ObjFrame&, uint32_t*);
#else
// Publish the opaque turn into the wall stream. The foreground retains
// its own full-resolution actor tiles, fragment stream and HUD prefix.
bool prepareImage(unsigned image, const Camera&);
bool capturePose(unsigned image, unsigned slot, const Camera&, const Mobj (&)[MaxMobjs]);
void showPoses(unsigned image, unsigned nearPose, unsigned farPose);
bool locate(const CurveView&, bool outgoing, const Camera& reference, const ProjectedPoint&, int& x, int& y);
void clearBackdrop(RenderFrame&,LightingFrame&,MapDepthFrame&);
void beginBackdrop(ObjFrame&);
void backdrop(const CurveView&, const Camera& reference, ObjFrame&);
#endif
}
