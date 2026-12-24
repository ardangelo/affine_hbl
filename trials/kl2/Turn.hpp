#pragma once
#include "Track.hpp"
#include "game/render/Turn.hpp"

#if KL2_CHAIN != defined(TURN_CACHE_PADDING)
#error "Cached routes require a turn profile"
#endif
