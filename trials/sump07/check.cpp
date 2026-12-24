#include "host.cpp"
#include "station.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace {
int count;
Mobj& player() { return world->actor(playerSlot); }
void capture(const char* name) {
    char path[192];
    std::snprintf(path,sizeof path,"build/sump07/%s.rgba",name);
    auto f=std::fopen(path,"wb");
    assert(f && std::fwrite(pixels,sizeof pixels,1,f)==1);
    std::fclose(f);
}
void checkFrame() {
    paint();
    ++count;
    if (status.drops || status.rejects || status.conflicts) {
        auto& d=world->spriteDiagnostics;
        std::printf("tic %d (%d,%d) eye %d %d pose %d line %d tile %d row %d rejected %d conflicts %d\n",
                    status.ticks,player().x.raw(),player().z.raw(),world->camera.x.raw(),world->camera.z.raw(),
                    player().state,d.lineDrops,d.tileDrops,d.peakCycles,status.rejects,status.conflicts);
        std::fflush(stdout);
    }
    assert(!status.drops && !status.rejects && !status.conflicts);
    assert(world->spriteDiagnostics.peakCycles<=ObjScanlineCycles);
    assert(objects.entryCount+hudEntries<=MaxObjEntries);
    assert(player().active && player().z.raw()-world->camera.z.raw()>=768);
    assert(player().sector==(player().z.raw()>=station::gate.z));
    assert(spatial::fits({player().x.raw(),player().y.raw(),player().z.raw(),player().sector},
                         movement.body));
}
void playFor(unsigned keys,int n) {
    for (int i=0;i<n;++i) { advance(keys); checkFrame(); }
}
int visible(int slot) {
    uint32_t before[240*160];
    std::memcpy(before,pixels,sizeof pixels);
    world->actor(slot).active=false;
    paint();
    int changed=0;
    for (unsigned i=0;i<240*160;++i) changed+=before[i]!=pixels[i];
    world->actor(slot).active=true;
    checkFrame();
    return changed;
}
void sample(const char* name) {
    const int n=visible(playerSlot);
    std::printf("%s tic %d player %d pixels at %d %d HP %d lock %d\n",name,status.ticks,n,
                player().x.raw(),player().z.raw(),status.health,status.lock);
    std::fflush(stdout);
    assert(n>50);
    capture(name);
}
// Include the exact portal plane, both jambs, the rear stop and every
// intermediate zoom. Isolate the subject to catch silent geometry culling.
void sweep() {
    restart();
    auto& p=player();
    unsigned views=0;
    for (int z=832;z<=6784;z+=64) {
        const bsp::SectorId room=z>=station::gate.z;
        if (spatial::sample(z-128>=station::gate.z,z-128,z-128).floor!=status.runner.ground ||
            spatial::sample(z+128>=station::gate.z,z+128,z+128).floor!=status.runner.ground)
            continue;
        for (int x=-2944;x<=2944;x+=128) {
            if (z>=station::gate.z-128 && z<=station::gate.z+768 && __builtin_abs(x)>1408)
                continue;
            p.z=MapCoord::fromRaw(z);
            p.x=WorldX::fromRaw(x);
            p.sector=room;
            status.phase=z<=2752 ? Intake : Crossing;
            for (int zoom=0;zoom<=zoomTicks;++zoom) {
                world->actor(0).active=status.phase==Intake;
                status.runner.zoom=zoom;
                status.runner.aiming=zoom>0;
                status.runner.crouch=0;
                assert(status.camera.update(*world,status.runner,movement,viewConfig,true));
                status.animate(*world);
                world->Render(frame,lights,depth,&objects);
                assert(!world->spriteDiagnostics.droppedObjects && !world->diagnostics.rejectedHits &&
                       !world->diagnostics.compositionConflicts);
                for (int j=0;j<3;++j) world->actor(j).active=0;
                world->Render(frame,lights,depth,&objects);
                assert(world->spriteDiagnostics.admittedObjects==1);
                ++views;
            }
        }
    }
    assert(views==29754);
    std::printf("%u camera views with the player admitted\n",views);
}
void movingCamera() {
    for (int x : {-1408,1408}) {
        restart();
        auto& p=player();
        status.phase=Crossing;
        world->actor(0).active=false;
        p.x=WorldX::fromRaw(x);
        for (int i=0;i<80;++i) {
            int z=station::gate.z-320+(i<40 ? i : 79-i)*40;
            p.z=MapCoord::fromRaw(z);
            p.sector=z>=station::gate.z;
            auto& runner=status.runner;
            runner.zoom=i%16<=8 ? i%16 : 16-i%16;
            runner.aiming=runner.zoom!=0;
            runner.crouch=0;
            assert(status.camera.update(*world,runner,movement,viewConfig,i==0));
            status.animate(*world);
            checkFrame();
            assert(visible(playerSlot)>50);
        }
        assert(world->diagnostics.stackTransitions>=2);
    }
}
void designerFrames() {
    World editor;
    auto view=[&](int x,int z,const char* name) {
        editor.SetView(WorldX::fromRaw(x*256),MapCoord{},MapCoord::fromRaw(z*256),SignedAngle{},angle60);
        editor.Render(frame,lights,depth,&objects);
        buildLightingOutput(lights,palette);
        renderSoftwareFrame(frame,palette,objects,pixels);
        capture(name);
    };
    view(0,3,"editor-spawn");
    view(-3,3,"editor-aligned");
    view(0,17,"editor-portal");
    view(0,20,"editor-second");
}
}

int main() {
    designerFrames();
    sweep();
    movingCamera();
    restart();
    // A very low desired eye behind the rail needs a shorter unobstructed boom.
    player().z=MapCoord::fromInteger(9);
    auto low=viewConfig;
    low.normal.eye=128;
    low.targetHeight=128;
    assert(status.camera.update(*world,status.runner,movement,low,true));
    assert(world->camera.z.raw()>8*256 && world->camera.z<player().z);
    assert(status.camera.update(*world,status.runner,movement,viewConfig,true));
    assert(world->camera.z.raw()==3*256);
    restart();
    checkFrame();
    sample("spawn");
    assert(status.runner.cover && status.runner.canVault && status.runner.crouch==rise);
    playFor(Left,12);
    playFor(0,44);
    assert(status.block && status.health==3);
    sample("blocked");
    playFor(Aim,1);
    assert(status.obstructed && status.lock<0);
    playFor(Aim,3);
    sample("raise");
    playFor(Aim,4);
    assert(status.runner.zoom==zoomTicks && status.runner.close && status.lock==0 && visible(0)>100);
    sample("aligned");
    playFor(Aim|Action,1);
    sample("fire");
    playFor(Aim|Action,10);
    assert(status.phase==Clear && status.ammo==1);
    playFor(Action,4);
    assert(!status.runner.travel && status.shots==2);
    playFor(Aim|Reload,10);
    sample("reload");
    playFor(Right,25);
    playFor(0,2);
    assert(status.ammo==3);
    playFor(Action,10);
    sample("vault");
    playFor(0,10);
    assert(!status.runner.travel && player().y.raw()==status.runner.ground);
    playFor(Push,4);
    sample("walk");
    playFor(Push|Sprint,8);
    sample("run");
    playFor(Push|Sprint,13);
    assert(player().sector==1 && world->diagnostics.currentSector==0);
    sample("portal");
    playFor(Push|Sprint,12);
    playFor(0,14);
    assert(status.phase==Turbines && status.block && status.health==3);
    sample("second");
    playFor(Aim,8);
    assert(status.lock==1 && visible(1)>100);
    playFor(Aim|Action,11);
    assert(!status.enemies[1].health);
    playFor(Left,24);
    playFor(Reload,40);
    assert(status.ammo==3 && status.health==3);
    playFor(Aim,8);
    assert(status.lock==2 && visible(2)>100);
    playFor(Aim|Action,21);
    assert(status.phase==Won && status.health==3 && status.shots==7);
    restart();
    world->actor(0).z=MapCoord::fromInteger(10);
    playFor(Action,1);
    assert(!status.runner.travel && !status.runner.canVault && !status.shots);
    restart();
    playFor(Back|Sprint,10);
    sample("rear");
    playFor(Action,1);
    assert(!status.shots && !status.runner.travel);
    playFor(Aim|Action,1);
    assert(status.shots==1 && status.lock<0);
    playFor(0,270);
    assert(status.phase==Lost);
    restart();
    playFor(Push|Right,1);
    assert(player().x.raw()==45 && player().z.raw()==1664+45);
    playFor(Push|Right|Sprint,40);
    assert(player().z.raw()+128<=station::firstRail && player().x.raw()<=3072-128);
    playFor(0,20);
    const int rest=world->camera.z.raw();
    playFor(0,10);
    assert(world->camera.z.raw()==rest);
    restart();
    playFor(Action,20);
    playFor(0,1);
    assert(!status.runner.cover && status.runner.canVault);
    playFor(Action,20);
    assert(player().z.raw()==1664);
    restart();
    playFor(Left,12);
    world->SetView(WorldX{},MapCoord{},MapCoord::fromRaw(20*256),SignedAngle{},angle30);
    playFor(Aim|Action,14);
    assert(status.phase==Clear && player().sector==0);
    playFor(0,8);
    playFor(Action,20);
    playFor(Push,6);
    playFor(0,44);
    assert(status.health==2 && status.hurt);
    // Walk into the solid part of the gate, slide into the aperture,
    // vault the second rail and return to its protected side.
    restart();
    playFor(Left,12);
    playFor(Aim|Action,14);
    playFor(0,8);
    playFor(Action,20);
    playFor(Left|Sprint,18);
    playFor(Push|Sprint,26);
    assert(player().z.raw()<station::gate.z && player().sector==0);
    playFor(Right|Push|Sprint,22);
    assert(player().sector==1);
    playFor(Push|Sprint,12);
    assert(status.runner.cover && status.runner.canVault);
    playFor(Action,20);
    assert(player().z.raw()>station::secondExit);
    playFor(0,1);
    playFor(Action,20);
    playFor(0,rise);
    assert(status.runner.cover && status.runner.crouch==rise);
    std::printf("%d frames free of drops, rejections and conflicts\n",count);
}
