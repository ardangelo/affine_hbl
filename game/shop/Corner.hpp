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
