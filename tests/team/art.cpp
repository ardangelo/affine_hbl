#include "game/shop/Encounter.hpp"
#include "game/shop/Corner.hpp"
#include "game/render/RunnerArt.hpp"
#include "game/render/SoftwareRenderer.hpp"
#include "system/Hud.hpp"
#include <cassert>
#include <cstdio>

namespace {
World world;
shop::Status status;
RenderFrame frame;
LightingFrame lights;
MapDepthFrame depth;
ObjFrame page;
PaletteFrame palette;
uint32_t pixels[240*160];

// Check the final image, including the OBJ bounds, matrix and tile stride.
// Hiding the body must change pixels all the way down to its boot row.
void checkFeet() {
    const auto& plan=world.spritePlan;
    const int cell=8*plan.kaneAction+plan.kaneView;
    const int bottom=runner64::kaneBounds[cell*4+3];
    for (unsigned i=0;i<page.entryCount;++i) {
        auto& obj=page.oam[i];
        const unsigned tile=obj.attr2&1023;
        if ((obj.attr1>>14)!=3 || tile<FirstStreamTile+page.wallWordCount/8 ||
            tile>=FirstStreamTile+generated::assets::streamTiles) continue;
        assert((obj.attr0&0x300)==0x300);
        const int top=obj.attr0&255;
        const int y=top+64-(top>128 ? 256 : 0);
        const int d=page.oam[4*((obj.attr1>>9)&31)+3].affine;
        const int boot=y+((bottom-32)*256-1)/d;
        assert(boot>=y+32 && boot<160);
        static uint32_t without[240*160];
        const auto saved=obj.attr0;
        obj.attr0=0x200;
        renderSoftwareFrame(frame,palette,page,without);
        obj.attr0=saved;
        unsigned visible=0;
        for (int j=240*(boot-1);j<240*(boot+1);++j)
            visible+=pixels[j]!=without[j];
        assert(visible);
        return;
    }
    assert(false && "missing close teammate");
}

void capture(int tic) {
    world.Render(frame,lights,depth,&page);
    status.project(world);
    hud::effects(page,status);
    buildLightingOutput(lights,palette);
    renderSoftwareFrame(frame,palette,page,pixels);
    unsigned green=0;
    for (const auto pixel:pixels)
        green+=pixel==0xff41ff31;
    if (tic==0 || tic==16 || tic<0) {
        assert(green);
        checkFeet();
    }
    if (tic<0) return;
    std::printf("tic %d action %d green %u drops %u cycles %u\n",tic,
        status.teammate.action,green,world.spriteDiagnostics.droppedObjects,
        world.spriteDiagnostics.peakCycles);
    assert(!world.spriteDiagnostics.droppedObjects);
    assert(world.spriteDiagnostics.peakCycles<=ObjScanlineCycles);
    char name[80];
    std::snprintf(name,sizeof(name),"frame-%d.raw",tic);
    auto* file=std::fopen(name,"wb");
    assert(file);
    std::fwrite(pixels,sizeof(pixels),1,file);
    std::fclose(file);
}
}

int main() {
    auto* raw=std::fopen("decoded.raw","wb");
    assert(raw);
    for (unsigned i=1;i<=2*runner64::supportLayout[0];++i) {
        const unsigned bank=i>runner64::supportLayout[0] ? runner64::supportLayout[1] : 0;
        const runner64::Pose pose((unsigned(runner64::kane[0]+bank)<<16)|runner64::kane[i]);
        unsigned n=0;
        for (const auto key:pose.tile) {
            uint16_t tile[16];
            runner64::unpack(key,tile);
            std::fwrite(tile,sizeof(tile),1,raw);
            const unsigned half=(runner64::kane[i]>>(n>=32 ? 8 : 0))&255;
            const unsigned index=runner64::kaneZoomMap[32*(bank+half)+(n++&31)];
            assert(bool(index)==bool(key));
            if (!index) continue;
            const auto* zoom=runner64::kaneZoom+64*(index-1);
            for (int v=0;v<8;++v) for (int u=0;u<8;++u) {
                const int ink=(tile[2*v+u/4]>>(4*(u%4)))&15;
                assert(zoom[32*(v/4)+16*(u/4)+4*(v%4)+u%4]==17*ink);
            }
        }
    }
    std::fclose(raw);
    // Exercise the public selector for both characters, including the
    // view-dependent crops, rather than indexing the generated table.
    auto* aim=std::fopen("aim.raw","wb");
    assert(aim);
    constexpr int dx[]={100,98,93,84,72,57,41,22,3};
    constexpr int dy[]={0,19,37,54,69,82,91,97,100};
    for (int actor=0;actor<2;++actor) {
        for (unsigned i=0;i<273;++i) {
            SpritePlan p{};
            p.playingKane=actor;
            p.weapon=1+i/91;
            p.raise=8;
            const int key=i%91, view=key/18;
            constexpr int pose[]={0,0,26,2,9,25};
            p.coverPose=pose[view];
            p.actionBeat=key/9%2;
            const auto mid=runner64::eyes[view==5 ? i : i-key%9+4];
            runner64::Sight ray{runner64::Sight::u(mid)+dx[key%9]*256,
                                runner64::Sight::v(mid)-dy[key%9]*256};
            uint16_t grip=0;
            const runner64::Pose art(runner64::select(view ? 0 : 14,p,&grip,&ray));
            assert(grip==runner64::sockets[i]);
            for (auto id:art.tile) {
                uint16_t tile[16];
                runner64::unpack(id,tile);
                std::fwrite(tile,sizeof(tile),1,aim);
            }
        }
    }
    std::fclose(aim);

    shop::prepareCorner();
    status.reset(world,true);
    capture(0);
    // Sweep the walking, aim, fire and reload poses at the same
    // unobstructed camera position, independent of combat timing.
    for (int action=1;action<=7;++action) {
        world.spritePlan.kaneAction=action;
        capture(-action);
    }
    world.spritePlan.kaneAction=0;
    for (int i=1;i<=70;++i) {
        status.advance(world,i==1 ? shop::Aim : i>40 ? shop::Push : 0);
        if (i==1 || i==16 || i==26 || i==36 || i==46 || i==60 || i==70) capture(i);
    }
    // Set up a settled sight with Kane between Lynch and a live guard.
    status.reset(world,true);
    status.ceaseFire=255;
    world.actor(shop::playerSlot).z=MapCoord::fromRaw(2560);
    status.teammate.actor.x=world.actor(0).x=WorldX::fromRaw(56);
    status.teammate.actor.z=MapCoord::fromRaw(3648);
    world.actor(0).z=MapCoord::fromRaw(4608);
    for (int i=0;i<13;++i) {
        status.enemies[0].untilShot=26;
        status.advance(world,shop::Aim|(i==12 ? shop::Action : 0));
    }
    assert(status.obstructed && status.lock<0 && !status.shots);
    capture(90);
}
