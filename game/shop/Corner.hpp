#pragma once
#include "game/World.hpp"
#include "game/render/Turn.hpp"

namespace shop {
constexpr int targetHeight = 768;
void prepareCorner();
bool targetVisible(World&, int slot);
bool curveView(const Camera&, int runnerZ, turns::CurveView&);
bool renderCorner(World&, RenderFrame&, LightingFrame&, MapDepthFrame&, ObjFrame&);
bool guardPoint(World&, int slot, int& x, int& y);
}

#ifdef STAGE_CAMERA
#include "game/level/Level.hpp"
// Native editor only. The cached rooms still belong to the verified anchors.
// Only the rails and their bounds can be replaced between preview frames.
namespace shop::draft {
using level::cameraPath::Knot;
using level::cameraPath::anchors;
inline int start, end, lane[2], height[2], pitch[2], fov[2];
inline bool mirror;
inline Knot left[129], right[129]; // 16 units at 8 samples/unit plus the endpoint
}
#endif
