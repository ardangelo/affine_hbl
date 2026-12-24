#pragma once
#include "game/render/Renderer.hpp"
#include "Track.hpp"

namespace shop {
constexpr unsigned bank = generated::profile::actorBase - 1;

// Each endpoint needs geometry, 80 sampled rows and 32 pairs of edge rows.
constexpr unsigned complete = 1 + 80 + 32;

extern unsigned progress[2];
#if KL2_CHAIN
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
bool predict(const Camera&, int index);
bool predicting();
void cancelPrediction();
void predictRow();
void sample(unsigned side, const Layers&);

// Alternate source pages once both views are complete.
// Set entering only on the first intermediate frame after a live endpoint.
struct Turn {
    int step;
    bool outgoing, entering, left;
};
void refresh(bool side, const ObjFrame&, const uint32_t*);
bool compose(Turn, const Camera&, const Camera&, ObjFrame&, uint32_t*);
}
