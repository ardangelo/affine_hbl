#pragma once

// Native visibility test only. Keep both the storage and the writes out
// of all production targets, including the timing ROMs.
#ifdef SHOP_VISIBILITY_TRACE
#include "game/play/Mobj.hpp"

namespace visibility {
struct Slot {
    const char* actor="inactive";
    const char* shadow="none";
    int x{}, z{};                         // camera coordinates, Q8
    int left{}, top{}, right{}, bottom{}; // projected screen bounds
    int cx{}, cy{}, width{}, height{};    // contact center and diameters
    bool masked{};
};
inline Slot slots[MaxMobjs];
}
#endif
