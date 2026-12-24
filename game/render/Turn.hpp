#pragma once
#include "Renderer.hpp"
#include "TurnTrack.hpp"

// Opt in per compiled map, in its private include root. Builds without
// this header allocate no turn storage and require no additional overlay.
#if __has_include("turn_profile.hpp")
#include "turn_profile.hpp"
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
extern unsigned progress[2];
#ifdef TURN_CACHE_PADDING
extern unsigned activeBuilds;
#endif
inline bool ready() { return progress[0] == complete && progress[1] == complete; }
void request(const Camera&, MapCoord front, MapCoord back, unsigned slot = 0);
bool buildGeometry(const Camera&, unsigned side);
struct Layers {
    const RenderFrame& frame;
    const LightingFrame& light;
    const ObjFrame& page;
};
void initialize();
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
}
