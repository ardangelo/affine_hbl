#pragma once
#include <stdint.h>

namespace shop {
enum class Role : uint8_t { Defender, Aggressor, Support };
constexpr Role role(int post) {
    return post==0 || post==3 ? Role::Defender :
           post==1 || post==5 ? Role::Aggressor : Role::Support;
}

// Kept with the post through actor swaps and transfers of control.
enum class Order : uint8_t { Patrol, Withdraw, Peek, Flank, Cover, Recover };
}
