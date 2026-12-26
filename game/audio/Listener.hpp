#pragma once

#include "game/shop/Encounter.hpp"

namespace audio {
// Publish after rendering so the eye includes clipping and shoulder motion.
void listen(World& world, const shop::Session& session, unsigned keys);
}
