// Replay raw GBA buttons through the same session and HUD as the ROM.
#include "tools/play/host.cpp"
#include "system/Hud.hpp"
#include <cstdio>

#ifdef MGBA_SCREENSHOT
#include <cassert>

// The shop has one BG plane. Two extra renders isolate its uncovered and
// shadowed pixels without reimplementing OBJ priority or texture sampling.
// Check the native 5-bit result, then predict the 32-bit mGBA screenshot.
static void screenshot() {
    static uint32_t uncovered[240*160], shadowed[240*160];
    auto probe=palette;
    for (auto& row : probe.effects.rows) row={0,0,0};
    renderSoftwareFrame(frame,probe,objects,uncovered);
    for (auto& row : probe.effects.rows) row={0xcc4,16<<8,16};
    renderSoftwareFrame(frame,probe,objects,shadowed);
    for (int i=0;i<240*160;++i) {
        if (uncovered[i]==shadowed[i]) {
            assert(pixels[i]==uncovered[i]);
            continue;
        }
        const bool contact=(uncovered[i]&0xffffff)==0;
        const auto source=contact ? shadowed[i] : uncovered[i];
        const auto& row=palette.effects.rows[i/240];
        const int loss=(row.blendControl&4) ? row.blendY : 0;
        const int weight=row.blendAlpha>>8;
        unsigned result=0xff000000;
        for (int shift=0;shift<24;shift+=8) {
            const int v=(source>>(shift+3))&31;
            int native=contact ? v*weight/16 : v-v*loss/16;
            assert(int((pixels[i]>>(shift+3))&31)==native);
            // mGBA 0.10.5 expands the palette before BLDY. It subtracts
            // the loss on packed lanes, then mixes the shaded BG under OBJ.
            const int c=(v<<3)|(v>>2);
            int out=shift ? c*(16-loss)/16 : c-c*loss/16;
            if (contact) out=out*weight/16;
            result|=unsigned(out)<<shift;
        }
        pixels[i]=result;
    }
}
#endif

int main(int argc, char**) {
    unsigned handheld, keys, previous=0;
    if (std::scanf("%u",&handheld)!=1) return 1;
    restart(1);
    shop::Session session{};
    session.handheld=handheld;
    const unsigned start=argc>1 ? 264 : 8;
    session.input(*world,start,start);
    while (std::scanf("%u",&keys)==1) {
        session.input(*world,keys,keys&~previous);
        previous=keys;
        world->Render(frame,lights,depth,&objects);
        session.status.project(*world);
        hud::draw(objects,session);
        buildLightingOutput(lights,palette);
        renderSoftwareFrame(frame,palette,objects,pixels);
#ifdef MGBA_SCREENSHOT
        screenshot();
#endif
        std::putchar(world->heading.elapsed);
        if (std::fwrite(pixels,sizeof pixels,1,stdout)!=1) return 1;
    }
}
