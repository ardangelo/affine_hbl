#include "SurfaceTextures.hpp"
#include "TileStream.hpp"
#include "system/BackgroundTiles.hpp"
#include "game/generated/demo_assets.gen.hpp"
#include "system/Optimize.hpp"
#include <cstddef>
#ifdef SHOP_GAME
#include "game/level/Level.hpp"
#endif
#ifdef SYS_GBA
#include "game/render/Buffers.hpp"
#endif

#ifdef SHOP_LONGPLAY
void textures::load() {
    static_assert(generated::assets::profileHash == generated::profile::hash);
    // The atlas owns a direct VRAM copy of the validated sprite metadata.
    static_assert([] {
        const auto* bytes=generated::assets::tiles+64;
        for (const auto& p : level::spritePatches) {
            if (p.tileIndex!=(bytes[0]|bytes[1]<<8) || p.size!=bytes[2] ||
                p.pivotX!=bytes[3] || p.pivotY!=bytes[4] || p.left!=bytes[5] ||
                p.top!=bytes[6] || p.right!=bytes[7] || p.bottom!=bytes[8]) return false;
            bytes+=12;
            for (auto row:p.rows) {
                for (int i=0;i<4;++i) if (*bytes++!=((row>>(8*i))&255)) return false;
            }
        }
        return bytes==generated::assets::tiles+64+4620;
    }());
}
#else
EWRAM_BSS uint16_t textures::storage[textures::bytes / 2];

#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
EWRAM_BSS uint16_t textures::columns[generated::assets::walls::bytes / 2];
#endif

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
#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
    // Decode before video initialization reuses the transmitted pages.
    unpackTiles(columns, source().packedColumns);
#endif
}

// A cache slot has one owner and 192 possible source rows. Changing owner
// invalidates the entire slot, including when its new row stride differs.
// Only a sampled row incurs VRAM reads. Arbitrary camera jumps are safe.
void textures::ensureRow(unsigned id, const uint8_t* row) {
    namespace p = generated::profile;
    if constexpr (p::streamSlots) {
        struct Slot { unsigned owner, mask[6]; };
        static_assert(sizeof(Slot) == 28);
        EWRAM_BSS static Slot cache[p::streamSlots ? p::streamSlots : 1];
        const auto& src = p::sources[id];
        auto& slot = cache[src.slot];
        if (slot.owner != id + 1) {
            slot = {};
            slot.owner = id + 1;
        }
        const auto& room = p::chambers[id];
        auto* base = reinterpret_cast<uint8_t*>(storage) + room.cache;
        const unsigned offset = row - base;
        // offset is an exact multiple of width and below 192 * 128.
        // A rounded-up Q16 reciprocal therefore recovers the exact row.
        const unsigned y = (offset * src.inverseWidth) >> 16;
        auto& mask = slot.mask[y >> 5];
        const unsigned bit = 1u << (y & 31);
        if (mask & bit) return;
        mask |= bit;
        const unsigned origin = src.cells[y >> 6];
        const unsigned v = y >= 128 ? 191 - y : y & 63;
        const unsigned cell = origin + (v / 8) * 64;
        const unsigned start = (origin / 512) * 16384 + (v & 7) * 8;
        for (int x = 0; x < room.width; x += 8)
            readTileRow(base + offset + x, start + backgroundTile(cell + x / 8) * 64);
    }
}
#endif
