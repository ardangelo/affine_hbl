#pragma once
#include "game/shop/Encounter.hpp"

namespace hud {
void load();
inline constexpr unsigned beamInk=9;
inline constexpr uint16_t beamRed=0x089d;
void draw(ObjFrame&, const shop::Session&);
#ifndef SYS_GBA
void effects(ObjFrame&,const shop::Status&);
uint16_t sample(unsigned word, unsigned shift);
#endif
}
