#pragma once
#include "../encounter.hpp"

namespace hud {
enum Mode { Ready, Running, Paused };
void load();
void draw(ObjFrame& page, const Status& state, Mode mode, bool visible);
}
