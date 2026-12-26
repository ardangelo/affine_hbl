#pragma once
#include "game/shop/Encounter.hpp"

namespace hud {
void load();
void draw(ObjFrame&, const shop::Session&);
#ifndef SYS_GBA
void injury(ObjFrame&,const shop::Status&);
uint16_t sample(unsigned word, unsigned shift);
#endif
}
