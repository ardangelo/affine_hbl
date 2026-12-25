// Replay raw GBA buttons through the same session and HUD as the ROM.
#include "tools/play/host.cpp"
#include "system/Hud.hpp"
#include <cstdio>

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
        std::putchar(world->heading.elapsed);
        if (std::fwrite(pixels,sizeof pixels,1,stdout)!=1) return 1;
    }
}
