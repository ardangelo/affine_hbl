// Build with -DSHOP_GAME, game/core.sources, SoftwareRenderer.cpp and Hud.cpp.
#include "game/render/Elbow.hpp"
#include "game/render/Renderer.hpp"
#include "game/render/SoftwareRenderer.hpp"
#include "game/shop/Encounter.hpp"
#include "build/guard_art.hpp"
#include <cassert>
#include <cstring>

namespace {
RenderFrame frame{};
PaletteFrame palette{};
LightingFrame light{};
MapDepthFrame depth{};
ObjFrame display{}, build{};
Mobj actors[MaxMobjs]{};
uint32_t original[240*160], sampled[240*160];
uint8_t edges[3]{};
SpritePlan plan{};

void emit(ObjFrame& page, unsigned cut=120, int rail=0) {
    page={};
    for (unsigned i=0;i<cut;++i) page.portal.words[i*turns::elbow::stride]=65535;
    if (rail) {
        for (int i=0;i<120;++i) {
            auto* ray=page.portal.words+i*turns::elbow::stride;
            ray[0]=65535|(1u<<16);
            ray[1]=1|((rail+(i/8)%3)<<16);
        }
    }
    SpriteDiagnostics stats{};
    emitActors(level::runtime,Camera{},actors,frame,light,depth,page,stats,false,plan);
    assert(!stats.droppedObjects);
}

GuardArt drawing(unsigned patch) {
    const auto& art=level::spritePatches[patch];
    return {&art,generated::assets::objTiles+16*art.tileIndex,false};
}
}

int main() {
    plan.foreground=true;
    plan.overlayCycles=EdgeAllowance;
    plan.counterEdges=edges;
    for (int i=0;i<3;++i) {
        auto& m=actors[i];
        m.active=1;
        m.z=MapCoord::fromRaw(2560);
        m.y=MapCoord::fromRaw(-512);
        m.x=WorldX::fromRaw((i-1)*1920);
        plan.guardArt[i]=drawing(8+i);
    }
    emit(display);
    assert(display.actorCount==3);
    renderSoftwareFrame(frame,palette,display,original);
    // A direct read of the original poses must produce identical pixels.
    build=display;
    build.portal.guards={};
    for (int i=0;i<3;++i) {
        assert((display.oam[i].attr2&1023)==16*i);
        assert(display.portal.guards.source[i]==drawing(8+i).pixels);
        build.oam[i].attr2+=8*16;
    }
    renderSoftwareFrame(frame,palette,build,sampled);
    assert(!std::memcmp(original,sampled,sizeof(original)));
    for (int i=0;i<3;++i) plan.guardArt[i]=drawing(13+i);
    emit(build);
    renderSoftwareFrame(frame,palette,build,sampled);
    assert(std::memcmp(original,sampled,sizeof(original)));
    renderSoftwareFrame(frame,palette,display,sampled);
    assert(!std::memcmp(original,sampled,sizeof(original)));

    // Clip the middle actor on a hard vertical seam. Preserve the drawing
    // on the retained side even if the new pose differs from resident art.
    emit(display,60);
    assert(display.fragmentWords);
    renderSoftwareFrame(frame,palette,display,original);
    renderSoftwareFrame(frame,palette,build,sampled);
    for (int y=0;y<160;++y)
        for (int x=0;x<120;++x)
            assert(original[240*y+x]==sampled[240*y+x]);

    // A fully occluded or rejected guard must not leave a pending upload.
    emit(build,0);
    assert(!build.actorCount && !build.fragmentWords);
    for (auto* src:build.portal.guards.source) assert(!src);
    plan.overlayEntries=MaxObjEntries;
    build={};
    for (int i=0;i<120;++i) build.portal.words[i*turns::elbow::stride]=65535;
    SpriteDiagnostics stats{};
    emitActors(level::runtime,Camera{},actors,frame,light,depth,build,stats,false,plan);
    assert(stats.droppedObjects==3 && stats.entryDrops==3);
    for (auto* src:build.portal.guards.source) assert(!src);
    plan.overlayEntries=0;

    // Without replacement art a hit selects the reload silhouette, and
    // collapse selects a standing pose without changing the world actor.
    actors[0].active=actors[2].active=0;
    actors[1].facing=Angle{32768};
    plan.guardArt[1]={};
    plan.guardReaction[1]=1;
    emit(build);
    assert(build.portal.guards.source[1]==drawing(5).pixels);
    plan.guardCollapse[1]=1;
    emit(build);
    assert(build.portal.guards.source[1]==drawing(0).pixels);
    assert(!actors[1].state);

    // At depth 2.5 the default lens projects 32 screen pixels per
    // world unit. Slide a wide body off both edges. Every retained
    // sample must agree with the unclipped image, including seams.
    actors[1].active=0;
    auto& body=actors[0];
    body.active=1;
    body.z=MapCoord::fromRaw(640);
    body.y=MapCoord::fromRaw(-400);
    plan.guardBodies=1;
    for (int mirror=0;mirror<2;++mirror) {
        plan.guardArt[0]=enemyArt::drawing(false,1,unsigned(shop::GuardBeat::Back2),mirror);
        body.x=WorldX::fromRaw(0);
        emit(display);
        assert(display.actorCount>1);
        for (int i=0;i<display.actorCount;++i) {
            const auto& obj=display.oam[i];
            const auto* m=display.oam+4*((obj.attr1>>9)&31);
            assert((obj.attr0&256) && m[3].affine==56);
            assert(m[0].affine==(mirror ? -56 : 56));
        }
        renderSoftwareFrame(frame,palette,display,original);
        // A stepped rail cuts through magnified texels. Compare both
        // the retained and hidden pixels against the clear frame.
        for (int rail=48;rail<=64;rail+=2) {
            emit(build,120,rail);
            renderSoftwareFrame(frame,palette,build,sampled);
            for (int y=0;y<160;++y)
                for (int x=0;x<240;++x)
                    assert(sampled[240*y+x]==(y<2*(rail+(x/16)%3) ?
                           original[240*y+x] : original[0]));
        }
        for (int dx=-120;dx<=120;dx+=240) {
            body.x=WorldX::fromRaw(dx*8);
            emit(build);
            renderSoftwareFrame(frame,palette,build,sampled);
            for (int y=0;y<160;++y)
                for (int x=0;x<240;++x)
                    if (unsigned(x+dx)<240)
                        assert(original[240*y+x]==sampled[240*y+x+dx]);
        }
    }

    // Return to inspection after replacement. All three overwritten poses
    // must be restored, including slots with no current actor.
    for (auto& m:actors) m.active=0;
    plan={};
    emit(build);
    for (int i=0;i<3;++i) assert(build.portal.guards.source[i]==drawing(i).pixels);
}
