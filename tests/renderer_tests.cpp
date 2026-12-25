#include "tools/play/host.cpp"
#include "game/shop/Layout.hpp"
#include "system/Hud.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

using namespace shop;
namespace {
int count;
unsigned cameraMode;
FILE *trace, *framesOut;
Mobj& player() { return world->actor(playerSlot); }
void capture(const char* name) {
    char path[192];
    std::snprintf(path,sizeof path,"build/shop/%s.rgba",name);
    if (cameraMode) return; // Keep the ordinary Wasm comparison snapshots steady.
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
    // Descending from the Mezzanine can put the lintel between runner
    // and boom. Even with the shorter boom the runner must stay visible.
    const int gap = player().z.raw()-world->camera.z.raw();
    assert(player().active && gap > ObjNearDepthQ8);
    if (gap < viewConfig.minimum) {
        assert(world->diagnostics.reserved && player().sector==4 && world->cameraRoute==1);
        assert(world->spriteDiagnostics.admittedObjects==1);
    }
    const auto& span = spatial::bounds(player().sector);
    assert(span.start <= player().z.raw() && player().z.raw() <= span.end);
    assert(level::cameraPath::routes[world->cameraRoute].rooms & (1u<<player().sector));
    assert(spatial::fits({player().x.raw(),player().y.raw(),player().z.raw(),player().sector},
                         movement.body));
}
void playFor(unsigned keys,int n) {
    for (int i=0;i<n;++i) {
        advance(keys|cameraMode);
        checkFrame();
        if (!trace) continue;
        const auto& c=world->camera;
        const auto& p=player();
        const auto& s=status;
        const int row[]={s.ticks,int(keys),p.x.raw(),p.y.raw(),p.z.raw(),s.runner.zoom,
                         s.runner.motion,s.runner.stride,s.health,s.shots,s.lock,s.phase,s.reload,
                         s.recoil,s.hurt,c.x.raw(),c.y.raw(),c.z.raw(),c.projection.pitch.raw(),
                         c.projection.verticalFov.raw(),c.projection.horizon};
        for (int v:row) std::fprintf(trace,"%d,",v);
        std::fprintf(trace,"%d\n",s.lock<0 ? -1 : s.enemies[s.lock].y);
        assert(std::fwrite(pixels,sizeof pixels,1,framesOut)==1);
    }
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
        const bsp::SectorId room=z>=shop::gate.z;
        if (spatial::sample(z-128>=shop::gate.z,z-128,z-128).floor!=status.runner.ground ||
            spatial::sample(z+128>=shop::gate.z,z+128,z+128).floor!=status.runner.ground)
            continue;
        for (int x=-2944;x<=2944;x+=128) {
            if (z>=shop::gate.z-128 && z<=shop::gate.z+768 && __builtin_abs(x)>1408)
                continue;
            p.z=MapCoord::fromRaw(z);
            p.x=WorldX::fromRaw(x);
            p.sector=room;
            status.phase=z<=2752 ? Arcade : Crossing;
            for (int zoom=0;zoom<=zoomTicks;++zoom) {
                world->actor(0).active=status.phase==Arcade;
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
void operatorMotion() {
    for (bool sprint : {false,true}) {
        Handheld motion{};
        play::Player runner{};
        runner.motion=sprint ? play::Run : play::Walk;
        int x=0,y=0,z=0,fov=0;
        auto offset=[&](int tic) {
            auto view=viewConfig;
            motion.apply(view,runner,tic,0,0,0);
            int pitch=view.normal.pitch-viewConfig.normal.pitch;
            x=view.normal.shoulder-viewConfig.normal.shoulder;
            y=view.normal.eye-viewConfig.normal.eye;
            z=viewConfig.normal.distance-view.normal.distance;
            assert(view.aim.shoulder-viewConfig.aim.shoulder==x);
            assert(view.aim.eye-viewConfig.aim.eye==y);
            assert(viewConfig.aim.distance-view.aim.distance==z);
            assert(view.aim.pitch-viewConfig.aim.pitch==pitch);
            fov=view.normal.fov-viewConfig.normal.fov;
            assert(view.aim.fov-viewConfig.aim.fov==fov);
            return pitch;
        };
        // Include every relative phase of the tic and stride clocks.
        constexpr int period=16384;
        int power=0, change=0, last=0, lateral=0, vertical=0, forward=0;
        for (int t=1;t<=period;++t) {
            runner.stride=t*(sprint ? movement.sprint : movement.walk)&1023;
            const int v=offset(t);
            lateral+=x*x;
            vertical+=y*y;
            forward+=z*z;
            if (!sprint) assert(__builtin_abs(x)<=14 && __builtin_abs(y)<=3 && !z && !fov);
            else assert(__builtin_abs(x)<=82 && __builtin_abs(y)<=52 &&
                        __builtin_abs(z)<=48 && __builtin_abs(fov)<=30);
            power+=v*v;
            change+=(v-last)*(v-last);
            last=v;
        }
        // Walk ~0.34 degrees RMS, sprint ~0.67. Bound rapid oscillation
        // separately so the former stride-driven nod fails this check.
        assert(power/period>(sprint ? 115*115 : 57*57));
        assert(power/period<(sprint ? 130*130 : 65*65));
        assert(change<(sprint ? power/4 : power/32));
        if (sprint) {
            assert(lateral>period*18*18 && vertical>period*12*12);
            assert(forward>period*10*10);
        } else {
            assert(lateral>period && vertical>period);
        }
        runner.motion=play::Stand;
        for (int t=1;t<=8;++t) offset(t);
        assert(offset(9)==0 && !motion.gait.gain && !x && !y && !z && !fov);
    }
    // A sprint into the rear stop must leave the clearance lens alone.
    int lens[16];
    for (int mode : {0,int(HandCam)}) {
        restart();
        for (int t=0;t<16;++t) {
            advance(Back|Sprint|mode);
            const auto fov=world->camera.projection.verticalFov.raw();
            if (mode) assert(fov==lens[t]);
            else lens[t]=fov;
        }
    }
}
void movingCamera() {
    for (int x : {-1408,1408}) {
        restart();
        auto& p=player();
        status.phase=Crossing;
        world->actor(0).active=false;
        p.x=WorldX::fromRaw(x);
        for (int i=0;i<80;++i) {
            int z=shop::gate.z-320+(i<40 ? i : 79-i)*40;
            p.z=MapCoord::fromRaw(z);
            p.sector=z>=shop::gate.z;
            auto& runner=status.runner;
            runner.zoom=i%16<=8 ? i%16 : 16-i%16;
            runner.aiming=runner.zoom!=0;
            runner.crouch=0;
            runner.motion=Run;
            runner.stride=(i*movement.sprint)&1023;
            assert(status.follow(*world,cameraMode,i==0));
            const auto& eye=world->camera;
            int dz=eye.z.raw()-shop::gate.z;
            if (dz>=-256 && dz<=0)
                assert(eye.x.raw()>=shop::gate.left+320 && eye.x.raw()<=shop::gate.right-320);
            status.animate(*world);
            checkFrame();
            assert(visible(playerSlot)>50);
        }
        assert(world->diagnostics.stackTransitions>=2);
        p.z=MapCoord::fromRaw(shop::gate.z+1472);
        p.sector=1;
        status.runner.zoom=0;
        assert(status.follow(*world,cameraMode,true));
        assert(world->camera.z.raw()>shop::gate.z+128);
        checkFrame();
    }
}
void cameraCurve() {
    namespace path = level::cameraPath;
    restart();
    auto eye = world->camera;
    const auto& first = path::paths[0];
    const auto& second = path::paths[1];
    const int mid = (first.start+first.end)/2;
    turns::CurveView a{}, b{}, c{};
    assert(!curveView(eye,first.start,a) && !curveView(eye,second.end,a));
    eye.x = WorldX::fromInteger(-10);
    eye.y = MapCoord::fromInteger(6);
    assert(curveView(eye,mid,a) && a.lateral == first.lane[0] && a.height == first.height[1]);
    eye.x = WorldX::fromInteger(10);
    eye.y = MapCoord::fromInteger(0);
    assert(curveView(eye,mid,b) && b.lateral == first.lane[1] && b.height == first.height[0]);
    eye.x = WorldX{};
    assert(curveView(eye,mid,c) && a.right < c.right && c.right < b.right);
    eye.projection.setPitch(SignedAngle{0});
    eye.projection.setVerticalFov(angle90);
    assert(curveView(eye,mid,a));
    eye.projection.setPitch(SignedAngle{int16_t(first.pitch[1])});
    eye.projection.setVerticalFov(Angle{uint16_t(first.fov[1])});
    assert(curveView(eye,mid,b) && a.focal == b.focal && a.horizon == b.horizon);
    for (unsigned branch=0; branch<2; ++branch) {
        const auto& walk = path::routes[branch];
        for (unsigned i=0; i<walk.size; ++i) {
            const auto& path = level::cameraPath::paths[walk.indices[i]];
            int previous = 0;
            for (int z=path.start+1; z<path.end; ++z) {
                assert(curveView(eye,z,a,branch) && a.sine >= previous && a.image == path.image);
                previous = a.sine;
            }
        }
    }
    assert(curveView(eye,mid,b) && b.right == c.right && b.sine == c.sine);
    const int seam = second.start;
    assert(seam == first.end && curveView(eye,seam-1,a) && curveView(eye,seam,b));
    assert(!a.left && b.left && a.image+1 == b.image && !b.sine && b.cosine == 4096);
    eye.x = WorldX::fromInteger(7);
    assert(curveView(eye,seam-1,a) && curveView(eye,seam,b) && curveView(eye,seam+1,c));
    assert(a.lateral == second.lane[1] && a.lateral == b.lateral && b.lateral == c.lateral);

    auto& p = player();
    p.x = world->actor(1).x;
    world->actor(0).active = false;
    status.enemies[0].health = 0;
    status.runner.cover = status.runner.crouch = 0;
    auto place = [&](int z) {
        p.z = MapCoord::fromRaw(z);
        p.sector = z>=shop::gate.z;
        status.phase = p.sector ? Gallery : Crossing;
        assert(status.follow(*world,0,true));
        status.animate(*world);
        checkFrame();
        assert(world->diagnostics.reserved == z-first.start);
    };
    // Freeze the eye and compare actual output at the common anchor in
    // both directions, including the guard stamps and wide-lens edges.
    static uint32_t joined[240*160];
    place(seam);
    world->camera = eye;
    checkFrame();
    std::memcpy(joined,pixels,sizeof pixels);
    for (int delta : {-1, 1, 0, -1}) {
        p.z = MapCoord::fromRaw(seam+delta);
        checkFrame();
        assert(world->diagnostics.reserved && !std::memcmp(joined,pixels,sizeof pixels));
    }
    place(mid);
    assert(curveView(world->camera,mid,a));
    status.recoil = 4;
    assert(status.follow(*world,HandCam,true));
    assert(curveView(world->camera,mid,b) && b.horizon != a.horizon);
    status.recoil = 0;
    place(first.start+32);
    playFor(Aim,1);
    assert(status.lock < 0 && !targetVisible(*world,1));
    place(second.end-128);
    playFor(Aim,8);
    assert(status.lock == 1 && targetVisible(*world,1));
    const auto g = status.enemies[1];
    assert(g.x >= 0 && g.x < 240 && g.y >= 0 && g.y < 160);
    // Removing a guard must change pixels near the projected reticle.
    static uint32_t before[240*160];
    std::memcpy(before,pixels,sizeof pixels);
    world->actor(1).active = false;
    checkFrame();
    int changed = 0;
    for (int y=0; y<160; ++y)
        for (int x=0; x<240; ++x)
            if (__builtin_abs(x-g.x)<12 && __builtin_abs(y-g.y)<12)
                changed += pixels[y*240+x] != before[y*240+x];
    assert(changed>8);
    world->actor(1).active = true;
    checkFrame();
    assert(!std::memcmp(before,pixels,sizeof pixels));
    playFor(Aim|Action,1);
    assert(status.enemies[1].health == 1);
}

void sessionTests() {
    restart();
    Session session{};
    session.status.reset(*world,true);
    using event::Key;
    auto press = [&](Key key) {
        session.input(*world, event::mask(key), event::mask(key));
    };
    auto render = [&] {
        world->Render(frame, lights, depth, &objects);
        session.status.project(*world);
        hud::draw(objects, session);
        buildLightingOutput(lights, palette);
        renderSoftwareFrame(frame, palette, objects, pixels);
        assert(objects.entryCount <= MaxObjEntries);
        return objects.cycleTick;
    };
    assert(session.handheld && session.mode == Ready && render() == 0);
    assert(pixels[8*240 + 23] != 0xff624affu); // No player health in Free Run.
    static uint32_t first[240*160];
    std::memcpy(first,pixels,sizeof first);
    for (int i=0; i<5; ++i) session.input(*world,0,0);
    assert(render() == 5 && !session.status.ticks);
    int changed=0;
    for (int i=0; i<240*160; ++i) {
        if (first[i] == pixels[i]) continue;
        assert(i/240 < 35);
        ++changed;
    }
    assert(changed > 20);
    press(Key::B);
    assert(!session.handheld);
    press(Key::Start);
    assert(session.mode == Running && render() == 0);
    session.input(*world,event::mask(Key::Left),0);
    assert(session.status.ticks == 1 && render() == 1);
    press(Key::Select);
    press(Key::B);
    press(Key::A);
    assert(session.mode == Paused && session.handheld && session.hideHud && render() == 1);
    press(Key::Select);
    assert(session.mode == Running && render() == 1);
    assert(objects.entryCount == world->spriteDiagnostics.entries);
    session.input(*world,event::mask(Key::Select) | event::mask(Key::Start),event::mask(Key::Start));
    assert(session.mode == Inspect && world->camera.z.raw() == 3*256);
    press(Key::Start);
    assert(session.mode == Running && !session.status.ticks && !session.hideHud && session.status.freeRun);
    session.input(*world,event::mask(Key::R) | event::mask(Key::Start),event::mask(Key::Start));
    assert(!session.status.freeRun);
    render();
    assert(pixels[8*240 + 23] == 0xff624affu);
}

void freeRunTests() {
    restart(1);
    playFor(Aim|HandCam,280);
    assert(status.health == 3 && !status.hurt && !status.shots && !status.block);
    for (int pass=0; pass<2; ++pass) {
        restart(1);
        if (pass) playFor(Right|HandCam,3);
        auto backTo = [&](int z) {
            for (int i=0; i<180 && player().z.raw()>z*256; ++i)
                playFor(Back|Sprint|HandCam,1);
            assert(__builtin_abs(player().z.raw()-z*256)<128);
        };
        playFor(Push|Sprint|HandCam,105);
        capture(pass ? "mezzanine" : "stockroom");
        assert(player().sector==2+pass);
        playFor(Push|Sprint|HandCam,30);
        capture(pass ? "upper-merge" : "lower-merge");
        assert(player().sector==4 && world->cameraRoute==unsigned(pass));
        assert(status.phase==Gallery && player().z>world->actor(2).z && !status.shots);
        for (int i=0;i<3;++i) assert(!world->actor(i).active && status.enemies[i].health);
        backTo(39);
        assert(player().sector==2+pass);
        backTo(5);
        assert(status.phase==Arcade && player().z.raw()<shop::firstRail);
        assert(world->actor(0).active);
        for (const auto& guard : status.enemies) assert(guard.health);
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

int main(int argc,char** argv) {
    sessionTests();
    freeRunTests();
    cameraCurve();
    operatorMotion();
    if (argc>1) {
        assert(argc==2 && (!std::strcmp(argv[1],"steady") || !std::strcmp(argv[1],"handheld")));
        cameraMode=!std::strcmp(argv[1],"handheld") ? HandCam : 0;
    }
    if (!cameraMode) {
        designerFrames();
        sweep();
    }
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
    if (argc>1) {
        char path[128];
        std::snprintf(path,sizeof path,"build/shop/study/%s.csv",argv[1]);
        trace=std::fopen(path,"w");
        std::snprintf(path,sizeof path,"build/shop/study/%s.rgba",argv[1]);
        framesOut=std::fopen(path,"wb");
        assert(trace && framesOut);
        std::fprintf(trace,"tic,keys,px,py,pz,zoom,motion,stride,hp,shots,lock,phase,reload,"
                           "recoil,hurt,x,y,z,pitch,fov,horizon,lockY\n");
    }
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
    assert(status.phase==Gallery && status.block && status.health==3);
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
    if (trace) {
        assert(status.ticks==299);
        std::fclose(trace);
        std::fclose(framesOut);
        trace=nullptr;
    }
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
    assert(player().z.raw()+128<=shop::firstRail && player().x.raw()<=3072-128);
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
    assert(player().z.raw()<shop::gate.z && player().sector==0);
    playFor(Right|Push|Sprint,22);
    assert(player().sector==1);
    playFor(Push|Sprint,12);
    assert(status.runner.cover && status.runner.canVault);
    playFor(Action,20);
    assert(player().z.raw()>shop::secondExit);
    playFor(0,1);
    playFor(Action,20);
    playFor(0,rise);
    assert(status.runner.cover && status.runner.crouch==rise);
    std::printf("%d frames free of drops, rejections and conflicts\n",count);
}
