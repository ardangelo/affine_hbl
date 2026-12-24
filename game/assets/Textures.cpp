#include "SurfaceTextures.hpp"
#include "TileStream.hpp"
#include "game/generated/demo_assets.gen.hpp"
#include "system/Optimize.hpp"
#include <cstddef>
#ifdef SYS_GBA
#include "game/render/Buffers.hpp"
#endif

EWRAM_BSS uint16_t textures::storage[textures::bytes / 2];

namespace {
const generated::assets::BootGraphics& source() {
#ifdef SYS_GBA
    return frames::storage.boot;
#else
    return generated::assets::boot;
#endif
}

// Emit a straight-line unpack sequence. No copy descriptors need to be
// read from EWRAM, and each used character block is decompressed once.
template <int I = 0, class Extract>
inline __attribute__((always_inline)) void loadCopies(Extract extract) {
    namespace p = generated::profile;
    using namespace generated::assets;
    if constexpr (I < p::copyCount) {
        constexpr auto c = p::copies[I];
        if constexpr (!I || c.block != p::copies[I - 1].block) {
            if constexpr (c.block == 0) unpackTiles(textures::storage, source().packedBG0);
            if constexpr (c.block == 1) unpackTiles(textures::storage, source().packedBG1);
            if constexpr (c.block == 2) unpackTiles(textures::storage, source().packedBG2);
        }
        extract(c.offset, c.u, c.v, c.width, c.transpose, c.reverse);
        loadCopies<I + 1>(extract);
    }
}
} // namespace

// At boot the sidewall cache is still empty. Use it as scratch for a
// character block and the map, then replace it with the compiled elevations.
void textures::load() {
    static bool loaded;
    if (loaded) return;
    loaded = true;
    using namespace generated::assets;
    namespace p = generated::profile;
    static_assert(profileHash == p::hash, "regenerate the profile and atlas together");
    static_assert(!p::copyCount || 16384 + sizeof(tilemap) <= softwareBytes);
    if constexpr (p::copyCount > 0) {
        auto* data = reinterpret_cast<uint8_t*>(storage);
        const auto* map = data + 16384;
        unpackTiles(storage + 8192, source().packedMap);
        const auto extract = [&](unsigned dst, unsigned u, unsigned v, unsigned width, bool transpose,
                                 bool reverse) {
            // Flat destinations start in zero-filled storage beyond boot scratch.
            const bool cFlat = v != 0 && !transpose;
            for (unsigned y = 0; y < 64; ++y) {
                for (unsigned x = 0; x < width; ++x) {
                    const unsigned t = reverse ? 63 - y : y;
                    const unsigned id = map[((v + t) / 8) * affineMapSize + (u + x) / 8];
                    const unsigned at = transpose ? x * 64 + y : y * width + x;
                    const unsigned index = data[id * 64 + (t & 7) * 8 + (x & 7)] & 15;
                    if (p::packedFlats && cFlat && reverse)
                        data[dst + at] |= index << 4;
                    else if (p::packedFlats && cFlat)
                        data[dst + at] |= index;
                    else
                        data[dst + at] = transpose ? jambIndices[index] : index;
                }
            }
        };
        loadCopies(extract);
    }
    unpackTiles(storage, source().packedSoftware);
}
