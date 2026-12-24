#include "SurfaceTextures.hpp"
#include "TileStream.hpp"
#include "game/generated/demo_assets.gen.hpp"
#include "system/Optimize.hpp"
#include <cstddef>

EWRAM_BSS uint16_t textures::storage[textures::bytes / 2];
static_assert(textures::jamb == generated::assets::softwareBytes);

// At boot the sidewall cache is still empty. Use it as scratch for a
// character block and the map, then replace it with the eight elevations.
void textures::load() {
    static bool loaded;
    if (loaded) return;
    loaded = true;
    using namespace generated::assets;
    static_assert(16384 + sizeof(tilemap) <= jamb);
    auto* data = reinterpret_cast<uint8_t*>(storage);
    const auto* map = data + 16384;
    unpackTiles(storage + 8192, packedMap);
    const auto extract = [&](unsigned dst, unsigned u, unsigned v, unsigned width,
                             bool transpose, bool reverse) {
        for (unsigned y = 0; y < 64; ++y) {
            for (unsigned x = 0; x < width; ++x) {
                const unsigned t = reverse ? 63 - y : y;
                const unsigned id = map[((v + t) / 8) * affineMapSize + (u + x) / 8];
                const unsigned at = transpose ? x * 64 + y : y * width + x;
                const unsigned index = data[id * 64 + (t & 7) * 8 + (x & 7)] & 15;
                data[dst + at] = transpose ? jambIndices[index] : index;
            }
        }
    };
    unpackTiles(storage, packedBG0);
    extract(jamb, 256, 0, 128, true, true);
    extract(spillway, 128, 0, 64, false, false);
    extract(throne, 384, 0, 128, false, false);
    unpackTiles(storage, packedBG2);
    extract(spillway + 4096, 0, 128, 64, false, false);
    extract(spillway + 8192, 64, 128, 64, false, true);
    extract(throne + 8192, 128, 128, 128, false, false);
    extract(throne + 16384, 256, 128, 128, false, true);
    unpackTiles(storage, packedSoftware);
}
