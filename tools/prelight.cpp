// Host-only. Bake exactly the indexed Spectrum ramps into ROM columns.
// The original SDL/Wasm sampler provides an independent pixel oracle.
#include <array>
#include <cstdio>
#include <map>
#include <vector>
#include <initializer_list>
#define SHOP_RASTER
#include "game/generated/demo_assets.gen.hpp"
using namespace generated::assets::walls;
using namespace generated::assets::rooms;
int main() {
    for (auto ramp : {+ink,+sideInk,sideInk+sizeof(ink),+rentalInk})
        for (unsigned grade=0;grade<sizeof(ink);grade+=16)
            for (int shift:{0,4}) {
                for (auto v:facadeInk) std::putchar(ramp[grade+((v>>shift)&15)]);
                for (auto v:hallInk) std::putchar(ramp[grade+((v>>shift)&15)]);
            }
    for (unsigned grade=0;grade<sizeof(ink);grade+=16) {
        for (auto v:shopArtCases) std::putchar(ink[grade+v]);
        for (auto v:caseInk) std::putchar(ink[grade+v]);
        for (auto v:rackInk) std::putchar(ink[grade+v]);
    }
    // All elevation columns have 128 samples. Share byte-identical
    // lit columns across materials, distances, and MIP levels.
    using Column=std::array<uint8_t,128>;
    std::map<Column,unsigned> index;
    std::vector<Column> pool;
    for (const auto& material:elevations) {
        for (unsigned grade=0;grade<sizeof(ink);grade+=16) {
            int shift=1;
            for (const auto& mip:material) {
                if (int(mip.shift)!=shift++) return 1;
                for (int x=0;x<(256>>mip.shift);++x) {
                    Column column;
                    for (int y=0;y<128;++y) column[y]=ink[grade+mip.column[x*128+y]];
                    auto [it,fresh]=index.emplace(column,pool.size());
                    if (fresh) pool.push_back(column);
                    if (it->second>65535) return 1;
                    std::putchar(it->second&255);
                    std::putchar(it->second>>8);
                }
            }
        }
    }
    for (const auto& col:pool)
        if (std::fwrite(col.data(),1,col.size(),stdout)!=col.size()) return 1;
    return std::fflush(stdout)!=0 || std::ferror(stdout);
}
