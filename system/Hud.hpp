#pragma once
#include "game/shop/Encounter.hpp"

namespace hud {
void load();
inline constexpr unsigned beamInk=9;
inline constexpr uint16_t beamRamp[]={0x0c78,0x0c73,0x0c6f,0x0c6b};
void draw(ObjFrame&, const shop::Session&);
#ifndef SYS_GBA
void effects(ObjFrame&,const shop::Status&);
uint16_t sample(unsigned word, unsigned shift);
#endif
}
