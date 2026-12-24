#pragma once

// Product binding. A build links exactly one compiled profile and its atlas.
#include "game/generated/doorway_map.gen.hpp"
#include "game/generated/profile.gen.hpp"

namespace level = generated::doorway;
namespace profile = generated::profile;
static_assert(level::profileHash == profile::hash, "regenerate the map and profile together");
static_assert(level::runtime.sectors.count == profile::rooms);
static_assert(level::runtime.openings.count == profile::gates);
