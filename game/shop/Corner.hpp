#pragma once
#include "game/World.hpp"
#include "game/render/Turn.hpp"
#include "Folded.hpp"
#ifdef SHOP_AUDIO
namespace turns::elbow { struct View; }
#endif

namespace shop {
constexpr int targetHeight = 768;
void prepareCorner();
using Pool = Mobj[MaxMobjs];
Pool& reversedActors(World&);
Mobj reversed(Mobj);
Camera reversed(Camera);
bool targetVisible(World&, int slot);
bool curveView(const Camera&, int runnerZ, turns::CurveView&, unsigned branch=0, int floor=0);
bool curveView(World&, turns::CurveView&);
bool renderCorner(World&, RenderFrame&, LightingFrame&, MapDepthFrame&, ObjFrame&, bool contacts);
#ifdef SHOP_ELBOW
#ifdef SHOP_AUDIO
extern turns::elbow::View displayed;
#endif
// Direction of the last displayed Runner relative to the drawing eye.
unsigned runnerView(World&);
void threatDirection(World&,turns::elbow::Point source,int16_t& lateral,int16_t& forward);
bool projectContact(turns::elbow::Contact point,int& x,int& y);
#endif
bool guardPoint(World&, int slot, int& x, int& y);
}

#ifdef STAGE_CAMERA
#include "game/level/Level.hpp"
// Native editor only. The cached rooms still belong to the verified anchors.
// Only the rails and their bounds can be replaced between preview frames.
namespace shop::draft {
using level::cameraPath::Knot;
using level::cameraPath::count;
inline level::cameraPath::Path paths[count];
inline Knot rails[count][2][129]; // 16 units at 8 samples/unit plus the endpoint
}
#endif
