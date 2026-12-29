#include "tools/play/host.cpp"
#include "game/shop/Itinerary.hpp"
#include "game/shop/Layout.hpp"
#include "game/shop/Spread.hpp"
#include "game/render/Elbow.hpp"
#include "game/render/RoomLighting.hpp"
#include "game/play/PlayerAnimation.hpp"
#include "game/render/RunnerArt.hpp"
#include "game/render/VistaPalette.hpp"
#include "game/render/ReflectedLight.hpp"
#include "system/Hud.hpp"
#include "system/TurnTiles.hpp"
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
// An actor outside the aperture may also leave the field of view.
// Never allow a missing runner in an unobstructed follow shot.
bool behindJamb() {
    const auto& p=player();
    const auto& eye=world->camera;
    for (const auto& g : level::openings) {
        if ((eye.z.raw()<g.z)==(p.z.raw()<g.z)) continue;
        const int dz=__builtin_abs(eye.z.raw()-p.z.raw());
        const int cross=eye.x.raw()*dz+(p.x.raw()-eye.x.raw())*__builtin_abs(eye.z.raw()-g.z);
        if (cross<g.left*dz || cross>=g.right*dz) return true;
        // At grazing incidence the pivot can leave the screen before
        // the eye clears the opening, even when a ray fits the jamb.
        if ((p.x.raw()<g.left || p.x.raw()>g.right) &&
            __builtin_abs(eye.x.raw()-p.x.raw())*eye.projection.focalDistance>120*256*dz) return true;
    }
    return false;
}
unsigned railAction() {
    const auto& p=status.runner;
    return p.canVault && !status.cover.held &&
           (p.landing<player().z.raw())==world->heading.backward ? Action : 0;
}
void chromaticWalls() {
    // Give every sample a known opaque index. Exercise both transposed
    // tile rows and the clipped, interleaved bottom four objects.
    ObjFrame scene{};
    turns::beginBackdrop(scene);
    assert(scene.entryCount==12 && scene.matrixCount==1 && scene.wallCycles==552);
    constexpr auto swatch=[](int x,int y) { return 32+48*((x+2*y)%3)+(x+7*y)%25; };
    for (int x=0;x<120;++x) {
        alignas(4) uint32_t src[20];
        for (int y=0;y<80;++y) reinterpret_cast<uint8_t*>(src)[y]=swatch(x,y);
        const auto& upper=scene.oam[x/32];
        const auto& lower=scene.oam[8+x/32];
        assert((upper.attr0&0x2300)==0x2300 && (lower.attr0&0x2300)==0x2300);
        const int base=(upper.attr2&1023)-FirstStreamTile;
        const int delta=(lower.attr2&1023)-FirstStreamTile-base;
        const int row=8*base+(x%32/8)*64+(x%8)*2;
        turns::packColumn(src,scene.words+row,delta*8,false);
    }
    RenderFrame blank{};
    PaletteFrame neutral{};
    for (int lamp:{1,5,9,13}) for (int wash:{0,8,13}) {
        scene.roomLighting=lamp;
        scene.wash=wash;
        renderSoftwareFrame(blank,neutral,scene,pixels);
        for (int y=0;y<160;++y) for (int x=0;x<240;++x) {
            const auto index=swatch(x/2,y/2)-ShopLamps::first;
            const unsigned color=washed(shopLamps.ramp[lamp][0][index],wash);
            const auto pixel=pixels[y*240+x];
            for (int k=0;k<3;++k) assert(((pixel>>(8*k))&255)==((color>>(5*k))&31)*255/31);
        }
    }
    for (int lamp=1;lamp<=13;++lamp) {
        const auto* ramp=shopLamps.ramp[lamp][0];
        assert((ramp[48+12]>>10)>(ramp[96+12]>>10));
        assert((ramp[48+12]&31)<(ramp[96+12]&31));
        // Lamp cores and guide signs keep their identity on all faces.
        for (int j=25;j<47;++j) assert(ramp[j]==ramp[48+j] && ramp[j]==ramp[96+j]);
    }
}
void foldedLighting() {
    for (int b=11;b<=15;++b) {
        const int warm=reflected::actor(5,b,13);
        assert((warm&31)>(warm>>10));
        for (int i=0;i<16;++i) {
            const auto base=generated::assets::roomPalette[(b-10)*16+i];
            assert(reflected::actor(1,b,i)==base);
            for (int lamp=1;lamp<14;++lamp) {
                const auto tone=reflected::actor(lamp,b,i);
                if (i!=4 && i!=5 && i!=13 && i!=14) assert(tone==base);
                const auto gray=washed(tone,8);
                assert((gray&31)==(gray>>10) && (gray&31)==((gray>>5)&31));
            }
        }
    }
    restart();
    // Bank 7 must follow the same desaturation path on both mirrors.
    for (int i=1;i<=14;++i) {
        const auto c=backgroundColor(112+i);
        assert(c && c==generated::assets::shopPalette[i]);
        const auto gray=washed(c,8);
        assert((gray&31)==((gray>>5)&31) && (gray&31)==(gray>>10));
    }
    bool shaded=false, multiple=false;
    int previous=0;
    for (int tic=0;tic<190;++tic) {
        advance(Push|Sprint|HandCam|railAction());
        world->Render(frame,lights,depth,&objects);
        buildLightingOutput(lights,palette);
        assert(objects.roomLighting);
        for (int y=0;y<160;++y) shaded |= palette.effects.rows[y].blendY!=0;
        const int count=world->spriteDiagnostics.shadows;
        const int first=objects.entryCount-count;
        assert(first==objects.actorCount+12);
        for (int i=first;i<objects.entryCount;++i) {
            const auto& o=objects.oam[i];
            assert((o.attr0&0xec00)==0x4400);
            assert((o.attr2&1023)==generated::assets::shadowTile+((o.attr1>>14)==2?2:0));
        }
        for (int i=0;i<objects.actorCount && objects.portal.view==PortalFrame::Runner;++i) {
            const auto& o=objects.oam[i];
            if ((o.attr2&1023)!=objects.portal.firstTile) continue;
            const int bank=o.attr2>>12;
            assert(bank>=11 && bank<=15);
            // Moderate should step down one bank at a time through both doors.
            if (previous && level::sectors[0].lightLevel==28 && level::sectors[1].lightLevel==24 &&
                level::sectors[2].lightLevel==20)
                assert(bank==previous || bank==previous-1);
            previous=bank;
        }
        if (count) {
            multiple |= count>1;
            world->Render(frame,lights,depth,&objects,nullptr,false);
            assert(!world->spriteDiagnostics.shadows && objects.entryCount==first);
        }
    }
    assert(shaded && multiple && previous);
}
void checkFrame() {
    paint();
    ++count;
    assert(!objects.portal.tileCount());
    const bool culled=objects.portal.view!=PortalFrame::Runner;
    if (culled) assert(behindJamb());
    int runnerEntries=0;
    for (int i=0;i<objects.actorCount;++i) {
        const auto& o=objects.oam[i];
        if (culled || (o.attr2&1023)!=objects.portal.firstTile) continue;
        ++runnerEntries;
        assert((o.attr0&0xc300)==0x300 && o.attr1>>14==3);
        assert(bool(o.attr0&0x1000)==bool(world->heading.elapsed || world->heading.orbit));
    }
    assert(runnerEntries==!culled);
    // Both straights and bends must keep the same doubled wall grid
    // and the native-resolution BG2 plane, including either gate plane.
    assert(objects.wallWordCount==WallWordCapacity && objects.wallCycles==4*objCycles(64));
    assert(objects.oam[1].affine==128 && objects.oam[2].affine==128);
    for (int y=0;y<160;++y)
        assert(frame.flags[y]==1 && frame.window[y].win1H==240);
    if (status.drops || status.rejects || status.conflicts) {
        auto& d=world->spriteDiagnostics;
        std::printf("tic %d (%d,%d) eye %d %d pose %d line %d tile %d entries %d matrices %d total %d row %d rejected %d conflicts %d\n",
                    status.ticks,player().x.raw(),player().z.raw(),world->camera.x.raw(),world->camera.z.raw(),
                    player().state,d.lineDrops,d.tileDrops,d.entryDrops,d.matrixDrops,objects.entryCount,d.peakCycles,status.rejects,status.conflicts);
        std::fflush(stdout);
    }
    assert(!status.drops && !status.rejects && !status.conflicts);
    assert(world->spriteDiagnostics.peakCycles<=ObjScanlineCycles);
    assert(objects.entryCount+hudEntries<=MaxObjEntries);
    const auto& h=world->heading;
    const int gap=h.ahead(player().x.raw()-world->camera.x.raw(),player().z.raw()-world->camera.z.raw());
    assert(player().active && gap > ObjNearDepthQ8);
    assert(world->spriteDiagnostics.admittedObjects || culled);
    const auto& span = spatial::bounds(player().sector);
    assert(span.start <= player().z.raw() && player().z.raw() <= span.end);
    assert(level::cameraPath::routes[world->cameraRoute].rooms & (1u<<player().sector));
    assert(spatial::fits({player().x.raw(),player().y.raw(),player().z.raw(),player().sector},
                         movement.body));
}
// Compare every unoccluded pixel against the same affine object with
// the complete pose restored. A leakage-only test misses over-clipping.
void checkVisibleTexels() {
    if (objects.portal.view!=PortalFrame::Runner) return;
    const auto& map=level::runtime;
    const auto& art=map.spriteFrames[map.spriteStates[player().state].frame];
    unsigned pose=(map.spritePatches[art.patches[0]].tileIndex-RunnerTile)/16;
    auto plan=world->spritePlan;
    plan.runnerView=shop::runnerView(*world);
    ObjFrame uncut=objects;
    runner64::Sight sight{};
    for (int i=0;i<objects.actorCount;++i) {
        const auto& o=objects.oam[i];
        if ((o.attr2&1023)!=objects.portal.firstTile) continue;
        const auto* m=objects.oam+4*((o.attr1>>9)&31);
        const int d=m[3].affine;
        const int x=o.attr1&511,y=o.attr0&255;
        sight.x=m[0].affine*(plan.sightX-x-64+(x>=256 ? 512 : 0));
        sight.y=d*(plan.sightY-y-64+(y>128 ? 256 : 0));
        if (pose==13 && !plan.actionBeat && !plan.coverPose && !plan.raise) pose=d<=96 ? 18 : d<=104 ? 17 : 13;
        break;
    }
    const runner64::Pose source(runner64::select(pose,plan,nullptr,plan.sightX==-256 ? nullptr : &sight));
    for (unsigned i=0;i<64;++i) {
        uint16_t tile[16];
        runner64::unpack(source.key(i),tile);
        std::memcpy(uncut.portal.words+8*i,tile,32);
    }
    uint32_t full[240*160];
    renderSoftwareFrame(frame,palette,uncut,full);
    for (int x=0;x<240;++x) {
        const auto span=turns::elbow::runner[x/2];
        for (int y=2*span.top;y<2*span.bottom;++y)
            assert(pixels[y*240+x]==full[y*240+x]);
    }
}
void playFor(unsigned keys,int n,bool checkEdges=false) {
    for (int i=0;i<n;++i) {
        advance(keys|cameraMode);
        checkFrame();
        if (checkEdges) checkVisibleTexels();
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
constexpr int quarterTicks=8;
void quarterTurn(unsigned side,bool checkEdges=false) {
    const int bearing=status.bearing;
    playFor(Reload|side,1,checkEdges);
    playFor(0,quarterTicks-1,checkEdges);
    assert(!world->heading.orbit && status.bearing==((bearing+(side==Right ? 1 : 3))&3));
}
int visible(int slot, int* lastRow=nullptr, bool checkClip=false) {
    uint32_t before[240*160];
    std::memcpy(before,pixels,sizeof pixels);
    world->actor(slot).active=false;
    paint();
    int changed=0;
    for (unsigned i=0;i<240*160;++i) if (before[i]!=pixels[i]) {
        if (checkClip) {
            const auto span=turns::elbow::runner[i%240/2];
            assert(i/240>=2u*span.top && i/240<2u*span.bottom);
        }
        ++changed;
        if (lastRow) *lastRow=i/240;
    }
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
        for (int x=-2944;x<=2944;x+=64) {
            if (!turns::elbow::inLane(z>turns::elbow::center,x,z,movement.body.radius)) continue;
            if (__builtin_abs(z-gate.z)<movement.body.radius && __builtin_abs(x)>gate.right-movement.body.radius)
                continue;
            p.z=MapCoord::fromRaw(z);
            p.x=WorldX::fromRaw(x);
            p.sector=room;
            world->heading.leg = z>turns::elbow::center;
            world->camera.passage = z>turns::elbow::center ? 0 : profile::gates;
            status.phase=z<=turns::elbow::center ? Arcade : Crossing;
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
                assert(world->spriteDiagnostics.admittedObjects==1 || behindJamb());
                ++views;
            }
        }
    }
    assert(views==36747);
    std::printf("%u camera views including occluded lanes\n",views);
}
// Exercise the actual follow policy in both directions, including a flip
// on the exact portal plane and a short boom outside either jamb.
void facingSweep() {
    restart();
    auto& p=player();
    unsigned views=0;
    for (int leg : {0,1,2}) {
        const int start=leg ? level::cameraPath::paths[leg-1].start : 832;
        const int end=leg==2 ? stockContact : level::cameraPath::paths[leg].end;
        for (int z=start; z<=end; z+=64) {
            p.sector=(z>=level::openings[0].z)+(z>=level::openings[1].z);
            const int support=p.sector==2 ? turns::elbow::groundAt(z) : spatial::sample(p.sector,z-128,z+128).floor;
            if (p.sector!=2 && support!=status.runner.ground) continue;
            p.y=MapCoord::fromRaw(support);
            status.runner.ground=support;
            for (int x : {-2944,-1536,-832,-384,0,384,832,1536,2944}) {
                if (!turns::elbow::inLane(leg,x,z,movement.body.radius)) continue;
                if (leg && __builtin_abs(z-level::openings[leg-1].z)<movement.body.radius &&
                    __builtin_abs(x)>level::openings[leg-1].right-movement.body.radius) continue;
                p.x=WorldX::fromRaw(x);
                p.z=MapCoord::fromRaw(z);
                if (p.sector==2) {
                    status.runner.ground=turns::elbow::groundAt(x,z);
                    p.y=MapCoord::fromRaw(status.runner.ground);
                }
                for (bool back : {false,true}) {
                    world->heading.leg=leg;
                    world->heading.backward=back;
                    status.controls(*world,0);
                    for (int zoom : {0,4,8}) {
                        status.runner.zoom=zoom;
                        status.runner.aiming=zoom>0;
                        assert(status.follow(*world,0,true));
                        status.animate(*world);
                        world->Render(frame,lights,depth,&objects);
                        assert(!world->spriteDiagnostics.droppedObjects && !world->diagnostics.rejectedHits &&
                               !world->diagnostics.compositionConflicts && (world->spriteDiagnostics.admittedObjects || behindJamb()));
                        ++views;
                    }
                }
            }
        }
    }
    assert(views==19818);
    std::printf("%u two-way follow views\n",views);
}
void operatorMotion() {
    for (bool sprint : {false,true}) {
        Handheld motion{};
        play::Player runner{};
        runner.motion=sprint ? play::Run : play::Walk;
        int x=0,y=0,z=0,fov=0;
        auto offset=[&](int tic) {
            auto view=viewConfig;
            motion.apply(view,runner,tic,{},0,0);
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
        long long power=0, change=0, lateral=0, vertical=0, forward=0, lensPower=0;
        int last=0;
        for (int t=1;t<=period;++t) {
            runner.stride=t*(sprint ? movement.sprint : movement.walk)&1023;
            const int v=offset(t);
            lateral+=x*x;
            vertical+=y*y;
            forward+=z*z;
            assert(__builtin_abs(x)<=(sprint ? 160 : 52));
            assert(__builtin_abs(y)<=(sprint ? 104 : 26));
            assert(__builtin_abs(z)<=(sprint ? 48 : 0));
            assert(__builtin_abs(fov)<=(sprint ? 896 : 416));
            lensPower+=fov*fov;
            power+=v*v;
            change+=(v-last)*(v-last);
            last=v;
        }
        // Stronger long arcs without a return to a stride-driven nod.
        assert(power/period>(sprint ? 265*265 : 120*120));
        assert(power/period<(sprint ? 400*400 : 180*180));
        assert(change<(sprint ? power/14 : power/26));
        assert(lensPower/period>(sprint ? 340*340 : 160*160));
        assert(lateral/period>(sprint ? 42*42 : 18*18));
        assert(vertical/period>(sprint ? 26*26 : 10*10));
        if (sprint) assert(forward>period*10*10);
        runner.motion=play::Stand;
        for (int t=1;t<=8;++t) offset(t);
        assert(offset(9)==0 && !motion.gait.gain && !x && !y && !z && !fov);
    }
    // Check a world contact after final framing. A positive pitch alone
    // can be swallowed entirely by the foot limit in this aimed view.
    for (int mode : {0,int(HandCam)}) {
        restart();
        auto sight=[&](int keys,int tics) {
            for (int i=0;i<tics;++i) advance(keys|mode);
            checkFrame();
            assert(status.lock==0);
            return status.enemies[0].y;
        };
        for (int i=0;i<12;++i) advance(Left|mode);
        for (int i=0;i<44;++i) advance(mode);
        const int rest=sight(Aim,8);
        const int attack=sight(Aim|Action,1)-rest;
        assert(mode ? attack>=7 && attack<=14 : !attack);
        const int bounce=sight(Aim,2)-rest;
        assert(mode ? bounce<0 && bounce>=-5 : !bounce);
        assert(sight(Aim,2)==rest);
    }
    // The fixed-point chase responds to changes, then settles even
    // when a constant velocity or a blocked direction persists.
    Handheld op{};
    auto coast=[&](int x,int z,int n) {
        for (int i=0;i<n;++i) op.chase(x,z);
    };
    auto quiet=[&]() {
        for (auto axis : {op.side,op.forward,op.effort})
            assert(!axis.offset && !axis.velocity);
    };
    coast(0,64,4);
    assert(op.forward.offset>35 && op.effort.offset>35);
    coast(0,64,24);
    quiet();
    coast(0,112,4);
    assert(op.forward.offset>25 && op.effort.offset>60);
    coast(0,112,24);
    quiet();
    coast(0,0,4);
    assert(op.forward.offset<-70 && op.effort.offset<-100);
    coast(0,0,24);
    quiet();
    op.resetLag(true);
    coast(112,0,1);
    quiet();
    coast(-112,0,4);
    assert(op.side.offset<-100 && !op.effort.offset);
    coast(-112,0,24);
    quiet();

    restart();
    for (int t=0;t<4;++t) advance(Left|Sprint|HandCam);
    assert(status.handicam.side.offset<0);
    advance(Left|Sprint);
    assert(!status.handicam.side.offset && !status.handicam.side.filtered);
    for (int t=0;t<60;++t) advance(Left|Sprint|HandCam);
    assert(status.runner.motion==play::Stand && !status.handicam.side.offset &&
           !status.handicam.effort.offset);
    restart();
    advance(Reload|Back|HandCam);
    for (int t=1;t<2*orbitHalf;++t) advance(HandCam);
    assert(world->heading.backward && !status.handicam.forward.offset);
    advance(HandCam);
    for (int t=0;t<4;++t) advance(Right|HandCam);
    assert(status.handicam.side.offset>0);

    // Both bends lean into the new heading and correct once. With a
    // stationary test subject the pan retains its entry intensity.
    for (int pace : {15,32}) {
        Handheld base{}, left{}, right{};
        base.gait.gain=left.gait.gain=right.gait.gain=pace;
        play::Player standing{};
        for (int t=1;t<=18;++t) {
            auto c=viewConfig,l=c,r=c;
            const int pan=t>=10 ? 0 : t;
            base.apply(c,standing,t,{},0,0);
            left.apply(l,standing,t,{},0,0,256,256,-pan);
            right.apply(r,standing,t,{},0,0,256,256,pan);
            assert(l.normal.fov==r.normal.fov);
            const int drift=c.normal.shoulder-r.normal.shoulder;
            assert(drift==l.normal.shoulder-c.normal.shoulder);
            if (t==4) assert(drift>=(pace==15 ? 50 : 100));
            if (t==5) assert(r.normal.fov-c.normal.fov>=(pace==15 ? 400 : 800));
            if (t==8) assert(drift<0);
            if (t==10) assert(drift<0 && r.normal.fov>c.normal.fov);
            if (t==13) assert(drift>0);
            if (t==18) assert(!drift && r.normal.eye==c.normal.eye &&
                r.normal.pitch==c.normal.pitch && r.normal.fov==c.normal.fov);
        }
    }
    // Sprint straight past the old trigger, stop and resume. None of
    // these inputs may start an orbit or steer the handheld camera.
    restart();
    for (int i=0;i<54;++i) {
        advance(HandCam|(i>=34 && i<42 ? 0 : Push|Sprint|railAction()));
        assert(!status.handicam.approach && !status.handicam.carry);
        assert(!world->heading.elapsed && !world->heading.orbit && status.bearing==0);
    }
    assert(player().z.raw()>turns::elbow::center);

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
    for (int x : {gate.left+movement.body.radius,gate.right-movement.body.radius}) {
        restart();
        auto& p=player();
        status.phase=Crossing;
        world->heading.leg=1; world->camera.passage=0;
        world->actor(0).active=false;
        p.x=WorldX::fromRaw(x);
        for (int i=0;i<80;++i) {
            constexpr int start=shop::gate.z-320;
            constexpr int stop=shop::tread("Gallery-bed1",false)-movement.body.radius;
            int z=start+(i<40 ? i : 79-i)*(stop-start)/39;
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
        p.z=MapCoord::fromRaw(shop::secondExit+movement.body.radius+448);
        p.sector=1;
        status.runner.zoom=0;
        assert(status.follow(*world,cameraMode,true));
        assert(world->camera.z.raw()>shop::gate.z+128);
        checkFrame();
    }
}
// Zooming from an off-center approach used to exhaust OBJ rows when
// both Gallery guards shared the line with the raised weapon.
void galleryZoom() {
    restart();
    cameraMode=HandCam;
    playFor(Left,12);
    playFor(Action,1);
    playFor(0,6);
    playFor(Aim|Action,4); playFor(Aim,9); playFor(Aim|Action,1);
    playFor(0,8);
    playFor(Action|Push,1);
    playFor(0,27);
    playFor(Push|Right,29);
    playFor(Push|Sprint,5);
    quarterTurn(Right);
    playFor(Push|Sprint,17);
    playFor(Aim,8);
    assert(world->spriteDiagnostics.admittedObjects==3);
    cameraMode=0;
}
// Press A on the approach side of each rail, including on the return trip.
void crossRails(unsigned keys,int tics,bool checkEdges=false) {
    for (int i=0;i<tics;++i) {
        playFor(keys|railAction(),1,checkEdges);
    }
}
void freeAim() {
    for (unsigned mode:{0u,unsigned(HandCam)}) {
        cameraMode=mode;
        restart();
        const auto x=player().x;
        const auto z=player().z;
        playFor(Aim,3);
        assert(status.laser && status.lock<0);
        const int low=status.aimY;
        assert(objects.gripUV);
        const auto h=world->heading.leg;
        const auto bearing=status.bearing;
        playFor(Aim,9);
        assert(status.aimY<low-25 && status.raise==12);
        const auto rest=status.aim;
        playFor(Aim,8);
        assert(status.aim.x!=rest.x || status.aim.y!=rest.y);
        playFor(Aim|Left,1);
        const int step=-status.yaw;
        for (int i=0;i<32 && status.lock<0;++i) playFor(Aim|Left,1);
        assert(status.lock==0 && step>0);
        const int aligned=status.yaw;
        playFor(Aim|Left,1);
        assert(status.yaw<aligned && aligned-status.yaw<step);
        playFor(Aim|Action,1);
        assert(status.enemies[0].health==1 && status.ammo==14);
        playFor(Aim|Left|Push,32);
        assert(status.lock<0 && status.pitch>0 && status.yaw<0);
        assert(world->spritePlan.mirrorAim() && status.aimBlend==-4);
        playFor(Aim|Right|Back,72);
        assert(status.lock<0 && status.pitch<0 && status.yaw>0);
        assert(!world->spritePlan.mirrorAim() && status.aimBlend==4);
        assert(player().x==x && player().z==z && !world->heading.elapsed);
        assert(world->heading.leg==h && status.bearing==bearing && !world->heading.orbit);
        assert(world->spritePlan.raise==status.raise);
        playFor(Left,8);
        assert(!status.laser && !status.yaw && !status.pitch && player().x<x);
    }
    cameraMode=0;
}
void directionalGait() {
    for (int reverse=0;reverse<=1;++reverse) {
        restart();
        for (auto& guard:status.enemies) guard.untilShot=4096; // Isolate the gait from knockdowns.
        for (auto& r:status.reserve) r.guard.untilShot=4096;
        crossRails(Push|Sprint,38);
        quarterTurn(Right);
        crossRails(Push|Sprint,66);
        quarterTurn(Left);
        playFor(Push|Sprint,36);
        assert(player().sector==2);
        // Use the clear floor behind the final rack for the full eight-way gait.
        player().z=MapCoord::fromRaw(stockContact-4*256);
        status.runner.ground=turns::elbow::groundAt(player().z.raw());
        player().y=MapCoord::fromRaw(status.runner.ground);
        assert(status.follow(*world,0,true));
        if (reverse) {
            playFor(Reload|Back,1);
            playFor(0,2*orbitHalf-1);
        }
        auto& h=world->heading;
        assert(h.backward==reverse);
        for (int pace : {0,int(Sprint)}) {
            const int start=h.body;
            int longSteps=0;
            playFor(0,1);
            assert(h.body==start);
            // Equal displacement in opposing directions returns to center.
            const int signs[]={Right,Left,Back,Push,Right|Push,Left|Back,Left|Push,Right|Back};
            const int headings[]={4,12,8,0,2,10,14,6};
            for (unsigned j=0;j<8;++j) {
                for (int k=0;k<8;++k) {
                    const int before=h.body, stride=h.spin ? h.gait : status.runner.stride;
                    playFor(signs[j]|pace,1,true);
                    if (pace && j<2 && world->spriteDiagnostics.shadows) {
                        const auto& o=objects.oam[objects.entryCount-world->spriteDiagnostics.shadows];
                        if ((o.attr0&0x300)==0x300) {
                            const int id=(o.attr1>>9)&31;
                            assert(id<objects.matrixCount);
                            const auto* m=objects.oam+4*id;
                            if (m[0].affine<200 && m[3].affine>300) ++longSteps;
                        }
                    }
                    const int delta=((h.body-before+8)&15)-8;
                    assert(__builtin_abs(delta)<=(pace ? 2 : 1));
                    assert(((h.gait-stride)&1023)>=(pace ? 108 : 61));
                    if (!pace) {
                        constexpr bsp::SpriteStateId steps[]={play::stateNamed("stepL"),play::stateNamed("passL"),
                                                        play::stateNamed("stepR"),play::stateNamed("passR")};
                        assert(player().state==steps[world->spritePlan.gait]);
                        if (j<2) assert(world->spritePlan.gait==h.gait>>8);
                    }
                    if (pace) assert(player().state==play::stateNamed("runL") ||
                                     player().state==play::stateNamed("runR"));
                }
                assert(h.body==headings[j]);
                const auto view=runnerView(*world);
                if (j==0) assert(view==2 || view==4);
                if (j==1) assert(view==8 || view==7);
                if (j==2) assert(view==5 || view==6);
                const int gait=h.gait, spin=h.spin;
                playFor(0,20,true);
                assert(player().state==play::stateNamed("idle"));
                assert(h.body==headings[j] && h.gait==gait && h.spin==spin);
                const auto rest=runnerView(*world);
                auto plan=world->spritePlan;
                plan.runnerView=rest;
                assert(plan.fullBody && plan.gait==4 && !plan.bodyKey);
                const auto row=5*(rest-(rest>=4))+4;
                assert((runner64::select(0,plan)>>16)==runner64::bodyBase[0]+26*row);
            }
            if (pace) assert(longSteps);
            // Stop partway through the turn and resume in the same sense.
            playFor(Push|pace,1,true);
            const int midway=h.body;
            assert(midway==6-(pace ? 2 : 1));
            playFor(0,12,true);
            assert(h.body==midway);
            playFor(Push|pace,1,true);
            assert(h.body==midway-(pace ? 2 : 1));
            playFor(0,3,true);
            playFor(Aim|Sprint|Right,8,true);
            assert(!h.spin && !h.body && !runnerView(*world) && status.runner.aiming);
            playFor(Left,7,true);
            assert(!h.spin && !h.body && !runnerView(*world) && status.runner.zoom==1);
            playFor(Left,1,true);
            assert(h.spin && h.body);
        }
        restart();
        for (auto& guard:status.enemies) guard.untilShot=4096; // Isolate the gait from knockdowns.
        for (auto& r:status.reserve) r.guard.untilShot=4096;
        assert(!world->heading.body && !world->heading.spin);
    }
}

void movingLanes() {
    namespace e=turns::elbow;
    auto feet=[] { return e::position(world->heading.leg,player().x.raw(),player().z.raw()); };
    // Release a quarter-turn on every possible tic. A held chord
    // cannot cause a second turn. Movement and firing stay suppressed.
    for (unsigned side : {Left,Right}) {
        for (int release=1;release<=quarterTicks;++release) {
            restart();
            playFor(side,19);
            crossRails(Push|Sprint,38);
            const auto start=feet();
            const int bearing=side==Right ? 1 : 3;
            assert(!status.bearing && !world->heading.orbit);
            for (int t=1;t<=quarterTicks;++t) {
                playFor(t<=release ? Reload|side : Push|Sprint|Aim|Action,1);
                assert(feet().x==start.x && feet().z==start.z && !status.shots && !status.runner.aiming);
                assert(world->heading.orbit==t%quarterTicks && !world->heading.elapsed);
                assert(status.bearing==(t<quarterTicks/2 ? 0 : bearing));
                assert(displayed.doubled==bool(world->heading.orbit));
                if (world->heading.orbit) {
                    for (int y=0;y<160;y+=2) for (int u=0;u<240;u+=2) {
                        const auto* pixel=pixels+240*y+u;
                        assert(pixel[0]==pixel[1] && pixel[0]==pixel[240] && pixel[0]==pixel[241]);
                    }
                }
            }
            if (release==quarterTicks) playFor(Reload|side,quarterTicks);
            assert(!world->heading.orbit && !world->heading.pending && status.bearing==bearing);
            playFor(Back,1);
            assert(feet().x==start.x+(side==Right ? -movement.walk : movement.walk) && feet().z==start.z);
        }
    }
    // Strafe across the rear stop and through guard admission changes.
    restart();
    playFor(Back,18);
    playFor(Left,48);
    for (int tic=0;tic<72;++tic) {
        playFor(Right,1);
        for (unsigned i=0;i<objects.actorCount;++i) {
            const auto& actor=objects.oam[i];
            if (actor.attr0 & 0x100) {
                const unsigned matrix=(actor.attr1>>9)&31;
                assert(objects.oam[4*matrix+1].affine==0);
            }
        }
    }
}
void sceneClipping() {
    namespace e=turns::elbow;
    restart();
    // During a reversal behind the shelves an outward ray must reach
    // the side wall and still sample the Stockroom floor.
    const e::View cutaway{e::shutterCenter+1007,e::stockEnd+305,-1468,-3824,488,109,22,true};
    turns::beginBackdrop(objects);
    e::draw(cutaway,1095,objects,frame,lights,depth);
    assert((objects.portal.words[118*e::stride]&65535)>3000);
    const auto& row=frame.affine[158];
    const int v=(row.bg2Y+236*row.bg2Pc)>>8;
    assert(v>=320 && v<512);
    // The eye starts east of the Gallery display but enters through
    // the shutter to its west. The display cannot mask the runner.
    const e::View shutter{e::shutterCenter+1429,e::north+2048,-3741,-1665,480,83,15,true};
    turns::beginBackdrop(objects);
    e::draw(shutter,768,objects,frame,lights,depth);
    assert((objects.portal.words[70*e::stride]>>24)==1);
    assert(e::opening(objects,70,4*256,0).bottom==80);
    // Look down the long axis of each rail from above its footprint.
    // The last screen row is on the cap even when neither face is visible.
    for (int offset:{-64,0,64}) {
        for (auto eye:{e::View{-608,e::northRail+e::northWidth/2+offset,0,4096,384,135,29},
                       e::View{e::eastRail+e::eastWidth/2+offset,e::center,4096,0,384,135,29}}) {
            turns::beginBackdrop(objects);
            e::draw(eye,1600,objects,frame,lights,depth);
            for (int i:{59,60}) {
                const auto& o=objects.oam[8+i/32];
                const int tile=(o.attr2&1023)-FirstStreamTile+2*((i%32/8)*4+1);
                const auto word=objects.words[tile*8+2*(i%8)+1];
                // At this height row 159 falls inside the full-gain plateau.
                const unsigned room=eye.x<e::wall ? 0 : 1;
                const unsigned ink=((level::sectors[room].lightLevel+1)*4+1)>>4;
                const unsigned cap=32+3*(ink ? ink-1 : 0);
                assert((word>>24)==cap && e::runner[i].bottom<80);
            }
        }
    }
    // Compare a full billboard with the composed result at its depth.
    // Offset the jamb past the pivot to expose only one shoulder.
    for (bool jamb:{false,true}) for (int d:{1952,2304,3040,3920}) {
        e::View eye=jamb ? e::View{0,e::nearJamb-18,0,4096,384,148,54} :
                           e::View{0,e::northRail-1280,4096,0,0,148,54};
        Camera camera{};
        camera.y=MapCoord::fromRaw(eye.y);
        camera.projection.forwardY=0;
        camera.projection.forwardZ=1<<18;
        camera.projection.focalDistance=eye.focal*256;
        camera.projection.horizon=eye.horizon;
        Mobj actors[MaxMobjs]{};
        auto& guard=actors[0];
        guard=world->actor(0);
        guard.x=WorldX{};
        guard.z=MapCoord::fromRaw(d);
        guard.active=true;
        SpritePlan plan{};
        plan.foreground=true;
        const uint8_t edges[]={uint8_t(e::counterEdge(eye,d))};
        plan.counterEdges=edges;
        turns::beginBackdrop(objects);
        objects.root=0;
        e::draw(eye,d,objects,frame,lights,depth);
        buildLightingOutput(lights,palette);
        uint32_t empty[240*160], full[240*160];
        renderSoftwareFrame(frame,palette,objects,empty);
        ObjFrame uncut=objects;
        for (int i=0;i<120;++i) {
            const auto span=e::opening(objects,i,d,edges[0]);
            assert(span.bottom==e::runner[i].bottom && (!span.bottom || span.top==e::runner[i].top));
            uncut.portal.words[i*e::stride]=65535;
        }
        if (jamb) assert(!e::runner[60].bottom);
        SpriteDiagnostics diag{};
        for (auto page:{&uncut,&objects}) {
            emitActors(level::runtime,camera,actors,frame,lights,depth,*page,diag,false,plan);
            assert(!diag.droppedObjects);
            renderSoftwareFrame(frame,palette,*page,page==&objects ? pixels : full);
        }
        int kept=0, hidden=0;
        for (int i=0;i<240*160;++i) {
            const auto span=e::runner[i%240/2];
            const bool show=i/240>=2*span.top && i/240<2*span.bottom;
            assert(pixels[i]==(show ? full[i] : empty[i]));
            if (full[i]!=empty[i]) ++(show ? kept : hidden);
        }
        assert(kept && hidden);
    }
}

void coverTrial() {
    namespace e=turns::elbow;
    restart();
    playFor(Back,1);
    assert(!status.cover.attached && status.cover.near==Rail);
    playFor(Action,10,true);
    assert(status.cover.attached==Rail && !status.shots && !status.runner.travel);
    playFor(0,1);
    playFor(Action,4,true);
    assert(status.shots==1 && status.ammo==14 && world->spritePlan.coverPose==HighShot);
    playFor(0,12);
    playFor(Action|Push,1);
    assert(status.runner.travel && status.ammo==14);
    restart();
    playFor(Left,12);
    playFor(Action,1);
    playFor(0,6);
    playFor(Aim|Action,4); playFor(Aim,9); playFor(Aim|Action,1);
    playFor(0,8);
    playFor(Push|Action,1);
    assert(status.runner.travel);
    playFor(0,20);
    playFor(Push,29);
    quarterTurn(Right);
    playFor(Push,30);
    playFor(Left,12);
    playFor(Action,1);
    playFor(0,12,true);
    assert(status.cover.attached==LeftJamb && world->spritePlan.coverPose==Tucked);
    assert(player().z.raw()==gate.z-movement.body.radius);
    status.alerted=true;
    for (auto side:{LeftJamb,RightJamb}) {
        if (side==RightJamb) {
            playFor(Right,3);
            assert(!status.cover.crossing && status.cover.attached==LeftJamb);
            playFor(Right|Action,1);
            assert(status.cover.crossing);
            playFor(0,30,true);
            assert(!status.cover.crossing && status.cover.attached==side);
            assert(e::center-player().x.raw()>=e::northRail+e::northWidth+movement.body.radius);
        }
        for (int i:{1,2}) {
            status.ceaseFire=0;
            status.tactics[i].aimX=player().x.raw();
            status.tactics[i].aimZ=player().z.raw();
            status.enemies[i].untilShot=1;
            playFor(0,1);
        }
        assert(status.incoming[1].blocked && status.incoming[2].blocked && status.health==3);
        playFor(Aim,8,true);
        assert(status.lock==(side==LeftJamb ? 2 : 1));
        playFor(0,1);
    }
    status.ceaseFire=0;
    status.enemies[1].untilShot=1;
    playFor(Aim,1);
    assert(status.health==2);
    restart();
    status.health=1;
    status.tactics[0].aimZ=player().z.raw();
    status.enemies[0].untilShot=10;
    playFor(Aim|Action,10);
    assert(status.cover.down && world->spritePlan.coverPose==Fall);
    playFor(Action,10,true);
    assert(status.cover.down && status.health==1);
    playFor(Aim|Action,1);
    assert(status.obstructed && status.shots==1);
    const int x=player().x.raw();
    playFor(Left,7,true);
    assert(player().x.raw()==x-7*24);
    playFor(Action,1);
    assert(status.cover.rising && status.health==1 && status.cover.attached==Rail);
    playFor(0,129,true);
    assert(status.health==3);
    restart();
    playFor(Back,12);
    status.health=1;
    status.tactics[0].aimZ=player().z.raw();
    status.enemies[0].untilShot=1;
    playFor(0,1);
    assert(status.cover.down);
    status.tactics[0].aimZ=player().z.raw();
    status.enemies[0].untilShot=1;
    playFor(0,1);
    assert(status.health==1 && status.phase!=Lost);
}

void combatGeometry() {
    namespace e=turns::elbow;
    e::Contact impact;
    // Check every parking bay from the front. A clear shot above
    // the hood can still hit the cabin.
    const auto saved=e::bank;
    e::bank=e::Street;
    for (int i=0;i<e::carCount;++i) {
        const auto& b=e::streetBays[i];
        const int x=(b.x0+b.x1)/2;
        assert(!e::inLane(2,x,b.z0,128));
        auto hit=[&](int lane,int h) {
            return e::blocked(e::contact(2,lane,e::parkingY+h,b.z0-256),
                              e::contact(2,lane,e::parkingY+h,b.z1+256),impact);
        };
        assert(hit(x,896));
        assert(!hit(x,1600));
        for (int end : {b.x0+256,b.x1-256}) {
            assert(hit(end,512));
            assert(!hit(end,896));
        }
    }
    e::bank=e::Hall;
    const auto& stand=e::produce;
    const int lip=e::counterY+e::counterHeight;
    for (bool alongX:{false,true}) for (int dy:{-1,0,1}) {
        const int x=(stand.x0+stand.x1)/2, z=(stand.z0+stand.z1)/2;
        const auto a=e::contact(2,alongX ? stand.x0-256 : x,lip+dy,alongX ? z : stand.z0-256);
        const auto b=e::contact(2,alongX ? stand.x1+256 : x,lip+dy,alongX ? z : stand.z1+256);
        assert(e::blocked(a,b,impact)==(dy<=0));
        assert(e::blocked(b,a,impact)==(dy<=0));
    }
    e::bank=saved;
    // Every authored counter blocks shots at its side and top. The
    // return and both side displays are absent from the unfolded BSP.
    for (const auto& box:e::counters) {
        const int x=(box.x0+box.x1)/2,z=(box.z0+box.z1)/2;
        assert(e::blocked({x,e::railY+64,z},{x,e::railY-64,z},impact));
        assert(impact.y==e::railY);
        assert(!e::blocked({x,e::railY+64,z},{x,e::railY+1,z},impact));
    }
    const int low=e::railY-32;
    assert(e::blocked({0,0,e::center},{0,e::ceilingY+64,e::center},impact) && impact.y==e::ceilingY);
    assert(e::blocked({0,0,e::center},{0,e::floorY-64,e::center},impact) && impact.y==e::floorY);
    assert(e::blocked({0,low,e::center},{-e::half,low,e::center},impact) && impact.x==e::counterX);
    assert(e::blocked({e::shutterCenter,low,e::center},{e::east,low,e::center},impact) &&
           impact.x==e::eastCounter);
    assert(e::blocked({e::shutterCenter,low,e::center},{e::shutterCenter,low,e::southWall},impact)
           && impact.z==e::south);
    for (int sign:{-1,1}) {
        const int a=e::wall-sign*256,b=e::wall+sign*256;
        assert(!e::blocked({a,0,e::center},{b,0,e::center},impact));
        assert(e::blocked({a,0,e::nearJamb-32},{b,0,e::nearJamb-32},impact) && impact.x==e::wall);
        assert(e::blocked({a,gate.top+1,e::center},{b,gate.top+1,e::center},impact));
        const int c=e::north-sign*256,d=e::north+sign*256;
        assert(!e::blocked({e::shutterCenter,0,c},{e::shutterCenter,0,d},impact));
        assert(e::blocked({e::doorL-20,0,c},{e::doorL-20,0,d},impact) && impact.z==e::north);
    }
    for (unsigned mode:{0u,unsigned(HandCam)}) {
        cameraMode=mode;
        restart();
        playFor(Left,12);
        playFor(Action,1);
        playFor(0,43);
        const auto& stop=status.incoming[0];
        assert(status.block && stop.blocked && stop.point.y==e::railY &&
               stop.point.z>=e::northRail && stop.point.z<=e::northRail+e::northWidth);
        int x,y;
        assert(projectContact(stop.point,x,y) && x==stop.x && y==stop.y);
        playFor(Aim|Action,1);
        assert(status.runner.crouch>=4 && !status.shots && status.ammo==weapons[Pistol].capacity);
        playFor(Aim,7);
        playFor(Aim|Action,1); playFor(Aim,9); playFor(Aim|Action,1);
        playFor(Action,4);
        playFor(Aim|Reload,1);
        playFor(Aim,9);
        playFor(Right,40);
        playFor(0,2);
        playFor(Action|Push,10);
        playFor(0,10);
        playFor(Push,4);
        playFor(Push|Sprint,14);
        quarterTurn(Right);
        playFor(Push|Sprint,1);
        assert(!world->heading.elapsed && !status.alerted);
        playFor(Right,7);
        playFor(Action,1);
        playFor(0,4);
        playFor(Aim,8);
        assert(player().z.raw()<gate.z && status.lock==1 && !status.engaged(1));
        int px,py;
        assert(status.enemies[1].untilShot==68 && projectContact(status.aim,px,py));
        assert(status.aimX==px && status.aimY==py);
        playFor(Aim|Action,1);
        assert(status.ticks==199 && status.alerted && status.engaged(1) &&
               status.enemies[1].health==1 && status.enemies[1].untilShot==67);
        playFor(Aim,11);
        playFor(Aim|Right,6);
        assert(status.cover.attached==RightJamb && player().z.raw()<gate.z && status.lock==1);
        playFor(Aim|Action,1);
        assert(!status.enemies[1].health && status.health==3);
    }
    cameraMode=0;
}

void deepPlanes() {
    namespace e=turns::elbow;
    restart();
    // The outdoor shots share the same horizon as the affine floor.
    // Retain a view inside the landing for the physical ceiling test.
    for (auto eye : {e::View{2092,1760,0,4096,384,135,29},
                     e::View{2668,1760,0,4096,384,135,29},
                     e::View{5911,3039,4096,0,384,135,29},
                     e::View{5911,e::north+512,4096,0,384,135,29}}) {
        turns::beginBackdrop(objects);
        e::draw(eye,0,objects,frame,lights,depth);
        const int rows=eye.z<e::north ? 160 : eye.horizon;
        for (int row=0;row<rows;++row) {
            const int dy=row-eye.horizon;
            if (dy<0 && eye.z<e::north) {
                const auto& a=frame.affine[row];
                const int center=(a.bg2X+120*a.bg2Pa)>>8;
                assert(center==(eye.sine ? 224 : 96));
                assert(a.bg2Pa>0 && !a.bg2Pc);
                assert(a.bg2X>=0 && a.bg2X+239*a.bg2Pa<448*256);
                assert(a.bg2Y>=192*256 && a.bg2Y<248*256);
                assert(lights.rows[row].front.bank==(a.bg2Y<224*256 ? 1 : 2));
                assert(depth.rows[row].frontQ16==32767*256);
                continue;
            }
            if (__builtin_abs(dy)<16) continue;
            const int height=dy<0 ? e::gate.bottom+2560-eye.y : eye.y-e::gate.bottom;
            int d=height*eye.focal/__builtin_abs(dy);
            if (dy>0 && eye.cosine) {
                // March the center ray against the authored profile, independently
                // of the raster's inverse projection and step boundaries.
                d=0;
                while (d*dy<(eye.y-e::physicalGroundAt(eye.z+d))*eye.focal) ++d;
            }
            const auto& a=frame.affine[row];
            assert(__builtin_abs((depth.rows[row].frontQ16>>8)-d)<8);
            if (!a.bg2Pa && !a.bg2Pc) {
                // The ramp lip uses one constant atlas texel across the row.
                // Its distance must still match the ray above.
                assert(eye.cosine && dy>0 && a.bg2Y==320*256);
                bool boundary=false;
                for (const auto& g:level::cameraPath::grades) {
                    for (int edge : {int(g.z0),int(g.z1)}) {
                        const int span=e::position(2,0,edge).z-eye.z;
                        const int projected=(eye.y-e::groundAt(edge))*eye.focal;
                        boundary|=(dy-1)*span<projected && dy*span>=projected;
                    }
                }
                assert(boundary);
                continue;
            }
            // The center sample stays fixed across filter changes. One unit
            // past the eye moves 13/8 texels, independent of bearing.
            int u=a.bg2X+120*a.bg2Pa, v=a.bg2Y+120*a.bg2Pc;
            const int x=eye.x+(eye.sine ? d : 0), z=eye.z+(eye.cosine ? d : 0);
            const int base=148*256+(dy<0 ? 65536 : 0);
            int step=eye.sine ? -a.bg2Pc : a.bg2Pa;
            if (v<192*256) {
                assert(row>=128 && lights.rows[row].front.bank==1);
                assert(u>=288*256 && u<400*256 && v>=64*256);
                const bool zinc=v<128*256;
                u=(u-288*256)/2+(zinc ? 72 : 120)*256;
                v=(v-(zinc ? 64 : 128)*256)/2+336*256;
                const int expected=320*256+((2*256+z)*13>>3);
                v+=((expected-v+16*256)>>13)*32*256;
                assert(!(step&1));
                step/=2;
            }
            assert(__builtin_abs(u-base-((x-e::shutterCenter)*13>>3))<20);
            assert(__builtin_abs(v-320*256-((2*256+z)*13>>3))<20);
            assert(__builtin_abs(8*step*eye.focal-13*d)<=4*eye.focal+64);
            assert(eye.sine ? !a.bg2Pa : !a.bg2Pc);
        }
    }
}
void shutterLanes() {
    namespace e=turns::elbow;
    auto feet=[] { return e::position(world->heading.leg,player().x.raw(),player().z.raw()); };
    for (bool back : {false,true}) for (int sign : {-1,1}) {
        for (int release=1;release<=quarterTicks;++release) {
            restart();
            auto& h=world->heading;
            h.leg=back ? 2 : 1;
            h.backward=back;
            auto& p=player();
            p.x=WorldX::fromRaw(sign*(back ? 384 : 1280));
            p.z=MapCoord::fromRaw(e::trigger(1,back)+(back ? 896 : -896));
            p.sector=1;
            status.controls(*world,0);
            assert(status.follow(*world,0,true));
            playFor(Push|Sprint,8);
            assert(!h.elapsed && !h.orbit && (back ? feet().z==e::center : feet().x==e::shutterCenter));
            const auto before=feet();
            for (int tic=1;tic<=quarterTicks;++tic) {
                playFor(tic<=release ? Reload|(back ? Right : Left) : Left|Back,1);
                assert(h.orbit==tic%quarterTicks);
                assert(feet().x==before.x && feet().z==before.z);
                if (h.orbit) {
                    for (int y=0;y<160;y+=2)
                        assert(!std::memcmp(pixels+y*240,pixels+(y+1)*240,240*sizeof(*pixels)));
                }
            }
            assert(status.bearing==(back ? 3 : 0));
            playFor(Push|Sprint,1);
            assert(feet().x==before.x-(back ? movement.sprint : 0));
            assert(feet().z==before.z+(back ? 0 : movement.sprint));
        }
    }
    // Off-center approach to the shutter with real strafe input.
    restart();
    crossRails(Push|Sprint,38);
    quarterTurn(Right);
    crossRails(Push|Sprint,43);
    playFor(Left,10);
    assert(player().x.raw()==44-640);
    playFor(Push|Sprint,23);
    quarterTurn(Left);
    playFor(Push|Sprint,20);
    assert(player().sector==2 && player().x.raw()==-28);
}
void cameraCurve() {
    restart();
    playFor(0,3);
    assert(!world->heading.elapsed && !status.reload && player().x.raw()==0);
    const auto planted=player().z;
    for (int t=1;t<=2*orbitHalf;++t) {
        playFor(t==1 ? Reload|Back : Right|Push|Aim|Action,1);
        assert(!player().x.raw() && player().z==planted && !status.shots && !status.runner.aiming);
        assert(world->heading.backward==(t>=orbitHalf));
        assert(world->heading.orbit==t%(2*orbitHalf));
    }
    playFor(Right,1);
    assert(player().x.raw()==-movement.walk && world->camera.z>player().z);
    playFor(Reload|Back,1);
    playFor(0,2*orbitHalf-1);
    assert(!world->heading.backward && player().x.raw()==-movement.walk);
    playFor(Action,1);
    playFor(0,1);
    playFor(Push|Action,5);
    assert(status.runner.travel);
    playFor(Reload|Back,1);
    assert(!world->heading.backward && world->heading.pendingFlip && status.runner.travel);
    playFor(0,20+2*orbitHalf);
    assert(world->heading.backward && !world->heading.pendingFlip);
    assert(!status.runner.travel && player().y.raw()==status.runner.ground);
    restart();
    // The same side opening is visible before yaw, not on the terminal wall.
    namespace elbow = turns::elbow;
    crossRails(Push|Sprint,35);
    assert(status.turnHint==TurnRight && !world->heading.elapsed && player().z.raw()<elbow::center);
    // Rebuild the scenery in isolation before the runner upload
    // reclaims portal scratch. Only the side rays enter the Gallery.
    auto approachView=elbow::View{world->camera.x.raw(),world->camera.z.raw(),4096,0,
        world->camera.y.raw(),(world->camera.projection.focalDistance+128)>>8,world->camera.projection.horizon};
    ObjFrame scene{};
    elbow::draw(approachView,1280,scene,frame,lights,depth);
    assert((scene.portal.words[92*elbow::stride]>>24) && !(scene.portal.words[60*elbow::stride]>>24));
    capture("approach");
    playFor(Push|Sprint,3);
    auto feet=[] {return elbow::position(world->heading.leg,player().x.raw(),player().z.raw());};
    const auto start=feet();
    for (int i=1;i<=quarterTicks;++i) {
        playFor(i==1 ? Reload|Right : 0,1);
        assert(world->heading.orbit==i%quarterTicks && !world->heading.elapsed);
        assert(world->diagnostics.reserved==i%quarterTicks);
        assert(feet().x==start.x && feet().z==start.z);
        if (i<quarterTicks/2) assert(!visible(1) && !visible(2));
        if (i==quarterTicks/2) {
            assert(shop::runnerView(*world)==1);
            assert(frame.affine[130].bg2Pa>0 && frame.affine[130].bg2Pc<0);
            capture("turn");
            assert(!visible(1) && visible(2)>0); // Only the far guard clears the jamb.
        }
    }
    assert(visible(1)+visible(2)>0);
    assert(status.bearing==1 && world->heading.sideways);
    assert(frame.affine[130].bg2Pa==0 && frame.affine[130].bg2Pc<0);
    // Cross the local chart boundary in both directions. No snap in
    // physical position or compass bearing is allowed on either side.
    for (bool back : {false,true}) {
        for (int i=0;i<16;++i) {
            const auto prev=feet();
            playFor(Push,1);
            assert(feet().x==prev.x+(back ? -movement.walk : movement.walk) && feet().z==prev.z);
            assert(status.bearing==(back ? 3 : 1) && !world->heading.orbit);
        }
        assert(world->heading.leg==!back);
        if (!back) {
            playFor(Reload|Back,1);
            playFor(0,2*orbitHalf-1);
        }
    }
    // A second command waits for the first orbit to finish.
    playFor(Reload|Left,1);
    playFor(0,1);
    playFor(Reload|Back,1);
    playFor(0,quarterTicks-3);
    assert(!world->heading.orbit && status.bearing==2 && world->heading.pendingFlip);
    playFor(0,1);
    assert(world->heading.orbit==1 && !world->heading.elapsed);
    playFor(0,2*orbitHalf-1);
    assert(!world->heading.elapsed && !world->heading.backward && status.bearing==0);
    assert(feet().x==start.x && feet().z==start.z);
    restart();
    status.ammo=1;
    playFor(Reload,2);
    playFor(Reload|Back,2*orbitHalf);
    assert(!status.reload && world->heading.backward);
    playFor(0,1);
    playFor(Reload,1);
    playFor(0,1);
    assert(!status.reload);
    playFor(Aim|Reload,1);
    assert(status.reload==reloadTime(status.weapon));
}

void hudRowBudget() {
    // Eleven top-line glyphs, a CRITICAL tag, then the compass and two guards.
    // The clipped final group only shares row 5 with the first guard.
    Session session{};
    session.mode=Running;
    auto& s=session.status;
    s.phase=Gallery;
    s.alerted=true;
    s.lock=-1;
    s.ammo=weapons[Pistol].capacity;
    s.health=1;
    s.enemies[1]={80,28,3,50};
    s.enemies[2]={120,21,3,50};
    ObjFrame page{};
    hud::draw(page,session);
    int counts[160]{};
    for (unsigned i=0; i<page.entryCount; ++i) {
        const int y=page.oam[i].attr0 & 255;
        for (int j=0; j<8; ++j) {
            const int row=(y+j)&255;
            if (row<160) ++counts[row];
        }
    }
    assert(counts[5]==hudCycles/8 && counts[6]==15);
    assert(counts[0]==1 && counts[19]==9);
    assert(page.entryCount==25 && page.actorCount==page.entryCount);
}

void injuryTests() {
    restart();
    auto tick=[](unsigned keys,int n) { while (n--) advance(keys); };
    tick(Aim,52);
    paint();
    assert(status.health==2 && objects.wash==4 && status.hurt==10);
    assert(status.lateral<0 && status.forward>0);
    const int side=status.lateral,front=status.forward;
    tick(Reload|Back,1);
    tick(0,11);
    paint();
    assert(status.lateral==-side && status.forward==-front);
    capture("threat");
    tick(Reload|Back,1);
    tick(0,11);
    tick(Aim,cycle-24);
    paint();
    assert(status.health==1 && objects.wash==8 && status.recovery==Status::recoveryDelay);
    // HUD red survives the full monochrome pass. Check the world alone
    // after the marker expires, including actors and the moving palette.
    int red=0;
    for (auto px:pixels)
        if ((px&255)>200 && ((px>>8)&255)<60) ++red;
    assert(red>60);
    capture("critical");
    tick(Action,1);
    tick(0,Status::arcLife-1);
    paint();
    for (auto px:pixels)
        assert((px&255)==((px>>8)&255) && (px&255)==((px>>16)&255));
    tick(0,cycle-Status::arcLife);
    assert(status.block==9 && status.health==1 && status.recovery==Status::recoveryStep);
    tick(0,Status::recoveryStep);
    paint();
    assert(status.health==2 && objects.wash==4);
    tick(0,Status::recoveryStep);
    paint();
    assert(status.health==3 && !status.recovery && !objects.wash);
    capture("recovered");
    restart();
    tick(Aim,267);
    assert(status.health==1 && status.phase==Arcade);
    tick(Aim,1);
    assert(status.phase==Arcade && status.ticks==268 && status.health==1 && status.cover.down);
    tick(0,200);
    assert(status.phase==Arcade && status.ticks==468 && status.health==1 && status.cover.down);
    restart();
    paint();
    assert(status.health==3 && !status.recovery && !objects.wash);
}

void firingTests() {
    // Holding the trigger well past the mechanical reset still spends
    // just one round. A fresh press after the reset fires again.
    for (auto kit:{Pistol,Shotgun}) {
        restart();
        if (kit==Shotgun) { status.cycleGun(*world); status.cycleGun(*world); }
        playFor(Aim|Action,32);
        assert(status.shots==1 && !status.hit);
        playFor(Aim,1);
        playFor(Aim|Action,1);
        assert(status.shots==2);
    }
    restart();
    playFor(Left,12);
    playFor(Aim,12);
    playFor(Aim|Action,1);
    assert(status.hit==8 && status.marks[0].life==8);
    assert(status.marks[0].x==status.aimX && status.marks[0].y==status.aimY);
    const int beforeKick=status.aimY;
    playFor(Aim,1);
    assert(status.kick.y>70 && status.aimY<beforeKick && status.marks[0].y!=status.aimY);
    playFor(Aim,7);
    assert(!status.marks[0].life && !status.hit);
    restart();
    playFor(Left,12);
    playFor(Action|Sprint,1);
    assert(status.shots==1 && !status.laser && status.lock==-1 && !status.cover.attached);
    const auto point=status.aim;
    playFor(0,8);
    playFor(Action|Sprint,1);
    assert(status.shots==2 && (status.aim.x!=point.x || status.aim.y!=point.y));
    restart();
    status.cycleGun(*world);
    playFor(Action,10);
    assert(!status.shots && status.cover.attached==Rail);
    playFor(0,1);
    playFor(Action,13);
    assert(status.shots==3 && !status.laser && status.lock==-1);

    // Separate angular dispersion of pellets from common stance error.
    // A 10-yard pattern should usually fit inside a 10-inch circle.
    for (unsigned shot=0;shot<128;++shot) {
        Spread pattern(shot+317);
        const int phase=pattern.sample();
        int outer=0;
        for (int i=0;i<9;++i) {
            const auto d=pattern.pellet(i,phase);
            const int r2=d.x*d.x+d.y*d.y;
            assert(r2<=15*15);
            if (!i) assert(r2<=9);
            else if (r2>=16) ++outer;
        }
        assert(outer==8);
    }
    // An aligned shell kills with one round. A shell aimed at the
    // counter cannot damage a guard behind it.
    for (bool low:{true,false}) {
        restart();
        status.cycleGun(*world);
        status.cycleGun(*world);
        playFor(Left,12);
        playFor(Aim,12);
        assert(status.lock==0);
        if (low) playFor(Aim|Back,80);
        playFor(Aim|Action,1);
        assert(status.ammo==4 && status.enemies[0].health==(low ? 2 : 0));
        assert(bool(status.hit)==!low);
        playFor(Aim,3);
        assert(status.kick.y>195);
    }
}

void equipmentTests() {
    // Only the unarmed character uses the old split banks. For the four
    // illustrated weapons verify both costumes, every view and all four
    // steps through the production selector, including both stair grades.
    for (bool kane:{false,true}) for (unsigned gun=Pistol;gun<=Subgun;++gun)
        for (unsigned v=0;v<9;++v) for (bool run:{false,true}) {
            if (!run && v==3) continue;
            SpritePlan p{};
            p.fullBody=true; p.playingKane=kane; p.weapon=gun;
            p.runnerView=v; p.sprinting=run;
            unsigned keys[4]{};
            for (p.gait=0;p.gait<4;++p.gait) {
                const unsigned pose=run ? 5 : 1;
                const unsigned key=runner64::select(pose,p);
                keys[p.gait]=key;
                for (unsigned i=0;i<p.gait;++i) assert(key!=keys[i]);
                for (auto grade:{SpritePlan::Uphill,SpritePlan::Downhill}) {
                    auto slope=p;
                    slope.incline=grade;
                    const unsigned adjusted=runner64::select(pose,slope);
                    assert((adjusted!=key)==(slope.inclineCell(pose)>=0));
                    const runner64::Pose map(adjusted);
                    unsigned ink=0;
                    for (unsigned i=0;i<64;++i) ink+=map.key(i)!=0;
                    assert(ink>5);
                }
            }
        }
    for (int view=0;view<9;++view) {
        constexpr int kit=0;
        SpritePlan plan{};
        plan.runnerView=view;
        plan.weapon=kit;
        unsigned steps[4]{}, strides[4]{};
        for (plan.gait=0;plan.gait<4;++plan.gait) {
            const unsigned phase=plan.gait;
            // Only the lower half ID may change on a grade. Both the
            // equipment bank and the upper eight pixels of the lower
            // half contain hand and weapon pixels.
            for (int pose:{0,1,5,7,11,12,13}) {
                const unsigned flat=runner64::select(pose,plan);
                const runner64::Pose flatMap(flat);
                for (auto grade:{SpritePlan::Uphill,SpritePlan::Downhill}) {
                    auto slope=plan;
                    slope.incline=grade;
                    const unsigned key=runner64::select(pose,slope);
                    const bool quarter=view<2 || view==5 || view==6;
                    const bool adapts=(pose==1 && quarter) || (pose==5 && (quarter || view==3));
                    assert((key!=flat)==adapts);
                    assert((key&~0xff00u)==(flat&~0xff00u));
                    const runner64::Pose slopeMap(key);
                    assert(!std::memcmp(flatMap.tile,slopeMap.tile,40*sizeof(uint16_t)));
                }
            }
            steps[phase]=runner64::select(1,plan);
            assert((steps[phase]&255)==unsigned(4*view+kit));
            strides[phase]=runner64::select(5,plan);
            assert(strides[phase]==runner64::select(6,plan));
            const auto* bank=runner64::sprint+17*view;
            assert(strides[phase]==((unsigned(bank[0])<<16)|bank[1+4*kit+phase]));
            for (unsigned j=0;j<phase;++j) {
                assert(steps[j]!=steps[phase]);
                assert((strides[j]>>8)!=(strides[phase]>>8));
            }
        }
        // Opposing contact poses have different upper bodies.
        assert((strides[0]&255)!=(strides[2]&255));
    }
    restart();
    status.equip(*world,-1);
    playFor(Aim|Action,12,true);
    playFor(Reload,1);
    playFor(0,1);
    assert(status.weapon==Unarmed && !status.ammo && !status.shots && !status.runner.zoom);
    assert(!status.reload && status.lock<0);
    for (int kit=Pistol;kit<=Subgun;++kit) {
        restart();
        status.enemies[0].untilShot=600; // Isolate reload from knockdown.
        for (int i=Pistol;i<kit;++i) status.cycleGun(*world);
        const int capacity=kit==Pistol ? 15 : kit==Shotgun ? 5 : 30;
        assert(status.ammo==capacity);
        playFor(Aim,12,true);
        // Check every shot boundary, including adjacent subgun tics.
        for (int t=0;t<200 && status.ammo;++t) {
            const bool automatic=kit==Rifle || kit==Subgun;
            const int gap=kit==Pistol ? 5 : kit==Shotgun ? 12 : 6;
            playFor(Aim | (automatic || t%gap!=gap-1 ? Action : 0),1);
            const int expected=1+(kit==Subgun ? 2*t/3 : t/gap);
            assert(status.shots==expected && status.ammo==capacity-expected);
            if (!t) assert(world->spritePlan.actionBeat==1);
        }
        playFor(Aim|Action,15);
        assert(status.shots==capacity && !status.ammo && !world->spritePlan.actionBeat);
        playFor(Aim,32);
        assert(!status.kick.active && !status.kick.x && !status.kick.y);
        playFor(Aim|Reload,1,true);
        constexpr int duration[]={0,50,71,60,41};
        const auto gun=status.weapon;
        assert(reloadTime(gun)==duration[kit]);
        assert(status.reload==duration[kit] && world->spritePlan.actionBeat==2);
        const int now=status.ticks;
        status.equip(*world,1);
        status.equip(*world,-1);
        assert(status.ticks==now && !status.reload && !status.ammo && status.weapon==kit);
        playFor(Aim|Reload,1,true);
        // Exercise each hold, including the one-tic subgun release.
        // Mechanical sounds fire once at the start of their poses.
        constexpr unsigned cue[]={0,0,1,0,0,0,2,0,3,4,0,0};
        for (unsigned frame=0;frame<12;++frame) {
            const auto* keys=reloadKeys[gun];
            assert(keys[frame]<keys[frame+1]);
            for (int tick=keys[frame];tick<keys[frame+1];++tick) {
                assert(!status.ammo && !status.laser && status.reload==duration[kit]-tick);
                assert(reloadFrame(gun,status.reload)==frame && world->spritePlan.actionBeat>=2);
                assert(reloadCue(gun,status.reload)==(tick==keys[frame] ? cue[frame] : 0));
                const auto& plan=world->spritePlan;
                assert(plan.fullBody && plan.bodyKey && plan.bodyKey<=9 && plan.weapon==gun);
                playFor(0,1,true);
            }
        }
        assert(!reloadCue(gun,0));
        assert(status.ammo==capacity && !status.reload && !world->spritePlan.actionBeat);
    }
}

void aimPoseTests() {
    SpritePlan plan{};
    plan.raise=12;
    plan.fullBody=true;
    using runner64::Sight;
    auto socket=[&](int base,Sight& target) {
        uint16_t uv=0;
        const runner64::Pose source(runner64::select(base,plan,&uv,&target));
        assert(uv&32768);
        const int x=uv&255,y=(uv>>8)&127;
        assert(x<64 && y<64);
        uint16_t tile[16];
        runner64::unpack(source.key((y/8)*8+x/8),tile);
        const int ink=(tile[(y%8)*2+(x%8)/4]>>((x%4)*4))&15;
        bool nearby=ink;
        for (int v=y-2;!nearby && v<=y+2;++v) for (int u=x-2;u<=x+2;++u) {
            if (unsigned(u)>=64 || unsigned(v)>=64) continue;
            runner64::unpack(source.key((v/8)*8+u/8),tile);
            nearby|=((tile[(v%8)*2+(u%8)/4]>>(4*(u%4)))&15)!=0;
        }
        assert(nearby);
        return uv&32767;
    };
    for (int kit=Pistol;kit<=Subgun;++kit) for (int fire : {0,1}) {
        plan.weapon=kit;
        plan.actionBeat=fire;
        plan.sightKey=fire;
        unsigned seen=0;
        // Exercise each angular bin plus intermediate directions over
        // both shoulders. The input is already in unmirrored coordinates.
        for (int j=0;j<=96;++j) {
            const Sight ray{(96-j)*256,-j*256};
            const auto first=108*(kit-1)+54+9*fire;
            const auto bin=ray.closest(runner64::aimOrigins[first+4]);
            assert(bin<9);
            seen|=1u<<bin;
            const auto eye=runner64::aimOrigins[first+bin];
            auto target=ray;
            plan.coverPose=Ordinary;
            plan.aimBlend=4;
            assert(!plan.mirrorAim());
            const auto grip=socket(14+fire,target);
            assert(grip==runner64::emitters[first+bin]);
            const auto muzzle=runner64::muzzles[first+bin];
            // Inverse-rotate the target just as the hardware does and
            // measure the sight line at the grip, to one source pixel.
            const int dx=(Sight::u(muzzle)-Sight::u(eye))/256;
            const int dy=(Sight::v(muzzle)-Sight::v(eye))/256;
            const int tx=ray.x-(ray.y*target.turn>>8)-Sight::u(eye);
            const int ty=ray.y+(ray.x*target.turn>>8)-Sight::v(eye);
            assert(tx*dx+ty*dy>0);
            assert(__builtin_abs(tx*dy-ty*dx)<=__builtin_abs(tx)+__builtin_abs(ty));
            plan.aimBlend=-4;
            auto reflected=ray;
            assert(plan.mirrorAim() && socket(14+fire,reflected)==grip);
            assert(target.turn==reflected.turn);
            for (int pose : {int(RailAim)+fire,int(Lean)+fire,int(GroundAim)+fire,int(RailRise)}) {
                plan.scene=1+(pose==RailRise ? 105 : pose==GroundAim+fire ? 300+fire*9 :
                            pose==RailAim+fire ? 105+fire : 18+fire);
                plan.coverPose=pose;
                auto right=ray,left=ray;
                assert(!plan.mirrorAim());
                const auto uv=socket(13,right);
                plan.coverPose=pose+(pose>=RailRise ? 3 : Mirrored);
                assert(plan.mirrorAim() && socket(13,left)==uv);
                assert(left.turn==right.turn);
                plan.scene=0;
            }
        }
        assert(seen==511);
    }
}

void sessionTests() {
    restart();
    Session session{};
    session.status.reset(*world);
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
    assert(pixels[8*240 + 23] != 0xff624affu); // Health appears on Start.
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
    assert(changed == 0); // The neon arch is behind the first bend.
    press(Key::Start);
    for (auto gun:{Rifle,Shotgun,Subgun,Pistol}) {
        press(Key::Select);
        assert(session.mode==Running && session.status.weapon==gun);
        session.input(*world,event::mask(Key::Select),0);
        assert(session.status.weapon==gun);
    }
    session.mode=Ready;
    press(Key::B);
    assert(!session.handheld);
    press(Key::Start);
    assert(session.mode == Running && render() == 0);
    session.input(*world,event::mask(Key::Left),0);
    assert(session.status.ticks == 1 && render() == 1);
    session.input(*world,event::mask(Key::Select)|event::mask(Key::B),event::mask(Key::Select));
    press(Key::B);
    press(Key::A);
    assert(session.mode == Paused && session.handheld && session.hideHud && render() == 1);
    session.input(*world,event::mask(Key::Select)|event::mask(Key::B),event::mask(Key::Select));
    assert(session.mode == Running && render() == 1);
    assert(objects.entryCount == world->spriteDiagnostics.entries);
    session.input(*world,event::mask(Key::Select) | event::mask(Key::Start),event::mask(Key::Start));
    assert(session.mode == Inspect && world->camera.z.raw() == 3*256);
    press(Key::Start);
    assert(session.mode == Running && !session.status.ticks && !session.hideHud);
    // A held B chord cannot rearm on a different direction or reload
    // on release. Start clears both the active pan and any queued turn.
    const auto left=event::mask(Key::B)|event::mask(Key::Left);
    const auto right=event::mask(Key::B)|event::mask(Key::Right);
    session.status.ammo=1;
    session.input(*world,left,left);
    for (int i=1;i<quarterTicks;++i) session.input(*world,right,0);
    session.input(*world,0,0);
    assert(session.status.bearing==3 && !session.status.reload && session.status.ammo==1);
    assert(!world->heading.orbit && !world->heading.pending);
    session.input(*world,right,right);
    session.input(*world,0,0);
    session.input(*world,left,left);
    assert(world->heading.orbit==3 && world->heading.pending==-1);
    press(Key::Start);
    assert(!session.status.bearing && !world->heading.sideways && !world->heading.orbit && !world->heading.pending);
    const auto chord=event::mask(Key::B)|event::mask(Key::Down);
    session.input(*world,chord,chord);
    assert(world->heading.orbit==1);
    session.input(*world,event::mask(Key::Select)|event::mask(Key::B),event::mask(Key::Select));
    session.input(*world,0,0);
    assert(render()==1 && world->heading.orbit==1);
    session.input(*world,event::mask(Key::Select)|event::mask(Key::B),event::mask(Key::Select));
    session.input(*world,0,0);
    session.input(*world,chord,chord);
    assert(world->heading.pendingFlip);
    session.input(*world,event::mask(Key::R) | event::mask(Key::Start),event::mask(Key::Start));
    assert(!world->heading.orbit && !world->heading.pendingFlip && !world->heading.backward);
    assert(session.status.health==3 && !session.status.ticks);
    render();
    assert(pixels[8*240 + 23] == 0xff624affu);
    for (int i=0;i<52;++i) session.input(*world,event::mask(Key::R),0);
    session.input(*world,event::mask(Key::Select)|event::mask(Key::B),event::mask(Key::Select));
    for (int i=0;i<150;++i) session.input(*world,0,0);
    render();
    assert(session.mode==Paused && session.status.health==2 && objects.wash==4);
    assert(session.status.recovery==Status::recoveryDelay);
}

// Render both settings at the same tic. Scenery ink may change only
// on an exposed top, never on a riser, cheek, wall or transparent hole.
int shadedSamples() {
    world->Render(frame,lights,depth,&objects,nullptr,false);
    assert(!world->spriteDiagnostics.shadows);
    static uint32_t before[WallWordCapacity];
    std::memcpy(before,objects.words,sizeof before);
    const auto actors=objects.actorCount;
    paint();
    assert(objects.actorCount==actors);
    int changes=0;
    for (int i=0;i<120;++i) for (int y=0;y<80;++y) {
        const int at=turns::columnOffset(i)+turns::bandOffset(y,turns::lowerOffset(i));
        const int old=reinterpret_cast<const uint8_t*>(before+at)[y&7];
        const int ink=reinterpret_cast<const uint8_t*>(objects.words+at)[y&7];
        if (old==ink) continue;
        const auto span=turns::elbow::runner[i].surface;
        assert(y>=span.top && y<span.bottom && ink>=32 && ink<old);
        ++changes;
    }
    return changes;
}

void vaultClipping() {
    // Compare the composited runner with the rail actually rasterized
    // down the centre ray. Neither pose bounds nor world Z alone suffice.
    for (int leg : {0,1}) for (bool back : {false,true}) {
        restart();
        const int rail=leg ? secondExit-192 : firstRail;
        auto& p=player();
        p.z=MapCoord::fromRaw(back ? rail+384 : rail-192);
        p.sector=leg;
        world->heading.leg=leg;
        world->heading.backward=back;
        status.controls(*world,0);
        assert(status.follow(*world,0,true));
        playFor(0,8,true);
        int last=-1;
        assert(visible(playerSlot,&last)>50 && last>140);
        playFor(Action,1,true);
        playFor(0,1,true);
        playFor(Push|Action,1,true);
        assert(status.runner.travel);
        int caps=0,launch=0;
        for (int t=0;t<play::VaultTicks;++t) {
            if (t) playFor(0,1,true);
            assert(world->spritePlan.gait==t/5);
            const auto& plan=world->spritePlan;
            constexpr int frames[]={328,328,247,247,247,248,248,248,248,249,
                                    249,249,249,250,250,250,250,250,329,329};
            assert(plan.scene==unsigned(frames[t]));
            assert((runner64::select(11,plan)>>16)==runner64::bodyBase[0]+2*(4516+plan.sceneIndex()));
            const int shaded=shadedSamples();
            if (shaded) {
                assert(p.y.raw()>=turns::elbow::railY);
                ++caps;
            }
            const int first=objects.entryCount-world->spriteDiagnostics.shadows;
            if (t<6 && first<objects.entryCount && (objects.oam[first].attr0&0x100)) ++launch;
            if (t==play::VaultTicks/2-1) assert(shaded>=64); // Full tread even with a second counter behind it.
        }
        assert(caps>=3 && launch==6);
        playFor(0,9,true);
        assert(!shadedSamples());
        assert(p.z.raw()==(back ? rail-192 : rail+384));
        const int edge=2*turns::elbow::runner[60].bottom;
        assert(edge>80 && edge<130);
        assert(visible(playerSlot,&last)>50 && last<edge && last>=edge-4);
        playFor(Push,13,true);
        playFor(0,8,true);
        assert(visible(playerSlot,&last)>50 && last>140);
    }
}

void doorwayClipping() {
    namespace e=turns::elbow;
    // Two diagonal pairs land exactly on the centerline. This lets us
    // test clipping at the jamb and the side display to the pixel.
    auto lineUp=[] {
        crossRails(Push|Sprint,35,true);
        playFor(Push,1,true);
        playFor(Push|Left|Sprint,2,true);
        playFor(Push|Right|Sprint,2,true);
        assert(player().z.raw()==e::center);
        quarterTurn(Right,true);
    };
    // Walk a real input path through the arch. Stop inside the old
    // three-unit camera exclusion zone and slide all the way to the wall.
    restart();
    lineUp();
    playFor(Push|Sprint,14,true);
    auto& p=player();
    const int z=p.z.raw();
    assert(p.sector==1 && z>=gate.z+movement.body.radius && z<gate.z+viewConfig.minimum);
    const int clear=visible(playerSlot,nullptr,true);
    assert(clear>2000);
    playFor(Right,gate.right/movement.walk,true);
    const int partial=visible(playerSlot,nullptr,true);
    assert(partial>0 && partial<clear && p.x.raw()==gate.right);
    playFor(Right,6,true);
    assert(!visible(playerSlot,nullptr,true) && behindJamb());
    playFor(Right,44-gate.right/movement.walk,true);
    assert(p.x.raw()==spatial::bounds(p.sector).right-movement.body.radius && p.z.raw()==z);
    playFor(Back,14,true);
    assert(p.z.raw()>=gate.z+movement.body.radius && p.z.raw()<gate.z+movement.body.radius+32);
    assert(!visible(playerSlot,nullptr,true));
    playFor(Left,46,true);
    assert(!p.x.raw() && visible(playerSlot,nullptr,true)>2000);
    playFor(Back,6,true);
    assert(p.sector==0);

    // The lengthwise display hides only the side of the runner that
    // reaches over it. Pixels above its top and beside it stay visible.
    restart();
    lineUp();
    crossRails(Push|Sprint,48,true);
    playFor(Right,40,true);
    playFor(0,8,true);
    assert(p.x.raw()==e::center-e::south-movement.body.radius);
    int last=0;
    const int near=visible(playerSlot,&last,true);
    assert(last>140 && near>0);
    playFor(Left,16,true);
    playFor(0,8,true);
    // The same settled pose in the open must recover substantial area.
    assert(visible(playerSlot,nullptr,true)*4>near*5);
}
void runToDVD() {
    restart();
    auto vault=[] {
        playFor(Action,1);
        playFor(0,1);
        playFor(Push|Action,1);
        playFor(0,19);
    };
    vault();
    playFor(Push|Sprint,16);
    quarterTurn(Right);
    playFor(Push|Sprint,22);
    vault();
    playFor(Push|Sprint,25);
    quarterTurn(Left);
    playFor(Push|Sprint,19);
    playFor(Push|Right|Sprint,15);
    playFor(Push|Sprint,49);
    playFor(Left|Sprint,21);
    playFor(Push|Sprint,31);
    playFor(Right|Sprint,10);
    playFor(Push|Sprint,42);
    playFor(Right|Sprint,10);
    playFor(Push|Sprint,30);
}

void marketCombat() {
    namespace e=turns::elbow;
    // Eliminate one guard at the counter, transfer
    // to his display, then double back to check both sets of occupants.
    runToDVD();
    playFor(Left|Sprint,10);
    playFor(Push|Sprint,15);
    assert(e::bank && objects.wash==15);
    playFor(Right|Sprint,9);
    assert(!status.shade);
    playFor(Push|Sprint,26);
    playFor(Left|Sprint,5);
    playFor(0,4);
    playFor(Aim|Action,4); playFor(Aim,9); playFor(Aim|Action,3);
    assert(status.shots==2 && status.ammo==13 && status.defeated()==1);
    assert(!world->actor(0).active && !status.enemies[0].health);
    playFor(0,10);
    playFor(Push|Sprint,4);
    playFor(Action,1);
    playFor(0,14);
    assert(status.cover.panel==2 && status.cover.inward() && !status.cover.crossing);
    playFor(Aim,8);
    assert(status.laser && status.runner.aiming);
    capture("lean");
    playFor(0,6);
    playFor(Back,3);
    playFor(Right|Sprint,11);
    playFor(Reload|Back,1);
    playFor(0,11);
    assert(world->heading.backward);
    playFor(Push|Sprint,22);
    playFor(Right|Sprint,9);
    playFor(Push|Sprint,12);
    playFor(0,10);
    assert(!e::bank && status.defeated()==1 && world->actor(0).active);
    playFor(Reload|Back,1);
    playFor(0,11);
    playFor(Push|Sprint,5);
    playFor(0,10);
    assert(e::bank && !status.shade && status.ammo==13 && !status.delivered);
    assert(status.defeated()==1 && !world->actor(0).active && !status.enemies[0].health);
    assert(world->actor(1).active && world->actor(2).active);
    restart();
    assert(!e::bank && !status.defeated() && status.ammo==weapons[Pistol].capacity);
}

// Use the same assigned post at different positions along its rear face.
// Nothing in tactics should assume one height per panel (or per bank).
void panelDefense() {
    namespace e=turns::elbow;
    auto check=[](e::Bank bank,int slot,bool end,bool low) {
        restart();
        e::bank=bank;
        const auto& b=e::panels()[1+2*slot];
        const int x=end ? b.x1-192 : (b.x0+b.x1)/2, z=b.z0-3*256;
        player().sector=world->heading.leg=2;
        player().x=WorldX::fromRaw(x);
        player().z=MapCoord::fromRaw(z);
        player().y=MapCoord::fromRaw(e::groundAt(z));
        status.alerted=true;
        for (auto& g:status.enemies) g.health=0;
        auto& g=status.enemies[slot];
        auto& guard=world->actor(slot);
        const auto& post=status.relief[bank-1][slot];
        guard=post.actor;
        g=post.guard;
        guard.x=player().x;
        assert(guard.z.raw()==b.z1+movement.body.radius);
        const int ground=guard.y.raw();
        auto shot=[&](int height) {
            e::Contact hit,targets[3]{};
            const int gx=guard.x.raw(), gz=guard.z.raw();
            targets[slot]=e::contact(2,gx,ground-world->spritePlan.guardDrop[slot],gz);
            return e::trace(e::contact(2,x,player().y.raw()+muzzleHeight,z),
                            e::contact(2,gx,ground+height,gz),hit,targets);
        };
        assert(shot(768)==(low ? slot : -1));
        g.untilShot=27;
        status.counterattack(*world);
        assert(g.untilShot==(low ? 26 : 27));

        g.untilShot=cycle;
        auto move=[&] {
            for (int i=0;i<rise;++i) {
                status.maneuver(*world);
                assert(e::inLane(2,guard.x.raw(),guard.z.raw(),movement.body.radius));
                assert(world->spritePlan.guardDrop[slot]==status.tactics[slot].duck*duckStep);
            }
        };
        move();
        assert(status.tactics[slot].duck==(low ? rise : 0));
        assert(shot(768)!=slot && shot(432)==-1);
        const int tucked=guard.x.raw();
        g.untilShot=cycle-28;
        move();
        assert(!status.tactics[slot].duck && guard.x.raw()!=tucked);
        if (!low) {
            if (bank==e::Hall) {
                // Only the runner's right shoulder clears the corner.
                guard.x=WorldX::fromRaw(b.x1+256);
                player().x=WorldX::fromRaw(b.x1-208);
                const auto from=e::contact(2,guard.x.raw(),ground+targetHeight,guard.z.raw());
                auto hidden=[&](int side) {
                    return e::screened(from,e::contact(2,player().x.raw()+side,ground+832,z));
                };
                assert(hidden(0) && !hidden(movement.body.radius));
                g.untilShot=27;
                status.counterattack(*world);
                assert(g.untilShot==26);
            }
            return;
        }

        // A hidden runner prevents windup. Once committed, dropping
        // behind the same surface must catch the round on its top.
        guard.x=player().x;
        status.runner.crouch=rise;
        g.untilShot=27;
        status.counterattack(*world);
        assert(g.untilShot==27);
        for (bool dip:{true,false}) {
            status.ceaseFire=0;
            status.runner.crouch=0;
            g.untilShot=13;
            status.counterattack(*world);
            assert(g.untilShot==12);
            if (dip) status.runner.crouch=rise;
            for (int k=0;k<12;++k) status.counterattack(*world);
            const auto& impact=status.incoming[slot];
            assert(g.untilShot==cycle && impact.blocked==dip);
            assert(status.health==(dip ? 3 : 2));
            const int top=bank==e::Hall ? e::counterHeight : e::hoodHeight;
            if (dip) assert(status.block==9 && impact.point.y==ground+top);
        }
        player().z=MapCoord::fromRaw(guard.z.raw()+7*256);
        move();
        assert(!status.tactics[slot].duck);
    };
    check(e::Hall,0,false,true);    // metal lip
    check(e::Hall,1,false,false);   // full wall
    for (int slot:{0,1}) {
        check(e::Street,slot,false,false); // cabin
        check(e::Street,slot,true,true);   // hood
    }
    restart();
}

// A pursuer rounding a row shares its approach with a posted defender.
// Hold a separate firing position until the defender goes down.
void sharedPost() {
    namespace e=turns::elbow;
    restart();
    const auto& b=e::partitions[1];
    status.alerted=true;
    status.enemies[1].health=0;
    status.swapPost(*world,0,status.reserve[0],true);
    const auto& post=world->actor(0);
    auto& pursuer=world->actor(2);
    pursuer.sector=player().sector=world->heading.leg=2;
    player().x=post.x-WorldX::fromRaw(4*256);
    player().z=MapCoord::fromRaw(b.z1+5*256);
    pursuer.z=post.z;
    pursuer.x=WorldX::fromRaw(b.x1+movement.body.radius);
    for (int i=0;i<16;++i) {
        status.maneuver(*world);
        assert(pursuer.x.raw()-post.x.raw()>=2*movement.body.radius);
        assert(e::inLane(2,pursuer.x.raw(),pursuer.z.raw(),movement.body.radius));
    }
    status.enemies[0].health=0;
    for (int i=0;i<24;++i) status.maneuver(*world);
    assert(pursuer.x<post.x);
    restart();
}

// Straight and quarter-turn views use different partition sweeps.
// Both must clip the runner and guards to the far edge of the solid top.
void produceVisibility() {
    namespace e=turns::elbow;
    const auto saved=e::bank;
    e::bank=e::Hall;
    constexpr auto b=e::produce;
    constexpr int d=4*256;
    for (bool end:{false,true}) for (bool back:{false,true}) {
        const int x=end ? (back ? b.x1+d : b.x0-d) : (b.x0+b.x1)/2;
        const int z=end ? (b.z0+b.z1)/2 : (back ? b.z1+d : b.z0-d);
        const int axis=back ? -4096 : 4096;
        e::View v{e::shutterCenter+x,e::north-e::shutter.z+z,end ? 0 : axis,end ? axis : 0,
                  e::counterY+1024,112,24};
        const int far=d+(end ? b.x1-b.x0 : b.z1-b.z0);
        const int top=(v.horizon+((1024-e::counterHeight)*v.focal+far/2)/far)/2;
        turns::beginBackdrop(objects);
        e::draw(v,far+1,objects,frame,lights,depth);
        const int hitZ=end ? z : back ? b.z1 : b.z0;
        const int level=e::light::local(2,v.x,e::north-e::shutter.z+hitZ);
        const int seam=(v.horizon+(1024-e::counterHeight)*v.focal/d)/2;
        const int overhead=e::light::local(2,v.x,e::north-e::shutter.z+(b.z0+b.z1)/2);
        for (int i:{59,60}) {
            assert(e::opening(objects,i,d-1,0).bottom==80);
            assert(e::opening(objects,i,d+1,0).bottom==top);
            assert(e::runner[i].bottom==top);
            bool darker=false;
            for (int y=top;y<68;++y) {
                const int word=turns::columnOffset(i)+turns::bandOffset(y,turns::lowerOffset(i));
                // End panels use the same two directional palette banks as
                // the walls. Looking along an end must leave the cap neutral.
                const int ink=reinterpret_cast<const uint8_t*>(objects.words+word)[y&7];
                const int tint=end && y>=seam ? (back ? 48 : 96) : 0;
                const int depthQ8=y<seam ? (1024-e::counterHeight)*v.focal/(2*y+1-v.horizon) : d;
                const auto* ramp=e::light::ramp(y<seam ? overhead : level,e::light::fade(depthQ8));
                bool matched=false;
                for (int k=1;k<16;++k) matched|=ink==ramp[k]+tint;
                assert(matched);
                if (y<seam && ramp<e::light::ramp(overhead,e::light::fade(d))) darker=true;
            }
            assert(darker);
        }
        v.cutaway=1u<<e::counterSlot;
        turns::beginBackdrop(objects);
        e::draw(v,d+1,objects,frame,lights,depth);
        assert(e::opening(objects,60,d+1,0).bottom==80);
    }
    e::bank=saved;
}

// Count actual occupied stripes at each authored car depth, before
// actor composition reuses the shared buffer. A guard behind the roof
// must clip exactly where the paint starts, even on paired columns.
void carVisibility() {
    namespace e=turns::elbow;
    const auto& eye=displayed;
    assert(e::bank==e::Street && eye.cosine==4096);
    turns::beginBackdrop(objects);
    e::draw(eye,1280,objects,frame,lights,depth);
    int visible[e::carCount]{};
    for (int i=0;i<120;++i) {
        const auto* ray=objects.portal.words+i*e::stride;
        if (!((ray[0]>>16)&255)) continue;
        const int d=ray[1]&65535, top=ray[1]>>16;
        assert(e::opening(objects,i,d+1,0).bottom==top);
        assert(e::opening(objects,i,d-1,0).bottom==80);
        for (int j=0;j<e::carCount;++j)
            if (d==e::streetBays[j].z0-e::shutter.z+e::north-eye.z)
                ++visible[j];
    }
    for (int n:visible) assert(n>=2);
}

// Look down the length of a car from either bumper. Check the filled
// surfaces in the packed wall tiles, independently of the actor mask.
void carDecks() {
    namespace e=turns::elbow;
    for (bool front:{false,true}) {
        const auto& b=e::streetBays[front ? 1 : 2];
        const int d=6*256;
        const int inset=front ? e::hood : e::trunk;
        const int far=d+b.x1-b.x0-(front ? e::trunk : e::hood);
        const e::View v{e::shutterCenter+(front ? b.x1+d : b.x0-d),
                        e::north-e::shutter.z+(b.z0+b.z1)/2,0,front ? -4096 : 4096,
                        e::parkingY+1280,112,42};
        turns::beginBackdrop(objects);
        e::draw(v,d+256,objects,frame,lights,depth);
        const auto row=[&](int height,int distance) {
            return (v.horizon+((1280-height)*v.focal+distance/2)/distance)/2;
        };
        const int top=row(e::sedanHeight,far);
        const int glass=row(e::sedanHeight,d+inset);
        const int seam=row(e::hoodHeight,d+inset);
        const int deck=row(e::hoodHeight,d);
        // Columns 60 and 61 share a ray two pixels right of center.
        const int hitZ=v.z+(front ? 1 : -1)*2*d/v.focal;
        const auto* paint=e::light::ramp(e::light::local(2,v.x,hitZ),e::light::fade(d));
        for (int i:{60,61}) {
            const auto ink=[&](int y) {
                const int word=turns::columnOffset(i)+turns::bandOffset(y,turns::lowerOffset(i));
                return reinterpret_cast<const uint8_t*>(objects.words+word)[y&7];
            };
            assert(e::opening(objects,i,d+256,0).bottom==top);
            assert(e::runner[i].bottom==top);
            for (int y=top;y<glass;++y) assert(ink(y)==paint[10]);
            assert(ink(seam)==paint[8]);
            for (int y=seam+1;y<deck;++y) assert(ink(y)==paint[9]);
            for (int y=deck;y<row(0,d);++y) {
                bool matched=false;
                for (int k=1;k<16;++k) matched|=ink(y)==paint[k]+(front ? 48 : 96);
                assert(matched);
            }
            for (int y=top;y<row(0,d);++y) assert(ink(y));
        }
    }
}

// Follow one ray just beyond the front pillar. Moving a sixteenth
// of a unit must not discard the whole pillar at once.
void carTransition() {
    namespace e=turns::elbow;
    const auto& b=e::streetBays[0];
    int previous=0, first=0;
    for (int d=14*256;d>=9*256;d-=16) {
        const e::View v{e::shutterCenter+b.x1-e::hood,e::north-e::shutter.z+b.z0-d,
                        4096,0,e::parkingY+1280,116,42};
        turns::beginBackdrop(objects);
        e::draw(v,d+256,objects,frame,lights,depth);
        const int top=e::opening(objects,60,d+256,0).bottom;
        assert(top==e::runner[60].bottom && top<80);
        if (previous) assert(__builtin_abs(top-previous)<=1);
        else first=top;
        previous=top;
    }
    assert(previous>=first+4);
}

// Look diagonally at the first bay. Only the long face should be
// present at distance. The end grows from its corner over four units.
void carEndPanel() {
    namespace e=turns::elbow;
    const auto& b=e::streetBays[0];
    const auto extent=[&](int distance) {
        const int d=distance-(b.z1-b.z0)/2;
        const e::View v{e::shutterCenter-7*256,e::north-e::shutter.z+b.z0-d,
                        4096,0,e::parkingY+1280,116,42};
        turns::beginBackdrop(objects);
        e::draw(v,d+4*256,objects,frame,lights,depth);
        int end=0, face=0;
        for (int i=0;i<120;i+=2) {
            const auto* ray=objects.portal.words+i*e::stride;
            if (!((ray[0]>>16)&255)) continue;
            const int hit=ray[1]&65535;
            if (hit==d) ++face;
            if (hit>d && hit<=d+b.z1-b.z0) {
                ++end;
                assert(e::opening(objects,i,hit+1,0).bottom==int(ray[1]>>16));
            }
        }
        assert(face>0);
        return end;
    };
    const int far=extent(18*256), mid=extent(16*256), near=extent(14*256);
    assert(far==0 && mid>0 && mid<near);
}

void streetCombat() {
    namespace e=turns::elbow;
    runToDVD();
    // trials/wayfinding/lean.json, counting Start as tic zero.
    const int moves[][2]={
        {Left,10},{Push,18},{Right,9},{Push,46},{Left,13},{Push,21},
        {Right,4},{Push,20},{Left,11},{Push,41},{Right,16},{Push,26},
        {Left,5},{Push,20}
    };
    for (const auto& m:moves) playFor(m[0]|Sprint,m[1]);
    assert(status.enemies[0].x!=-256 && status.enemies[1].x!=-256);
    carVisibility();
    carDecks();
    carTransition();
    carEndPanel();
    playFor(Push|Sprint,16);
    playFor(Left|Sprint,2);
    assert(e::bank==e::Street && status.delivered && !status.arrived);
    // The ticket guard is visible. The other two guards are behind
    // solid partitions and must have no floating HUD markers.
    assert(status.enemies[0].x!=-256);
    assert(status.enemies[1].x==-256 && status.enemies[2].x==-256);
    playFor(0,3);
    playFor(Aim|Action,4); playFor(Aim,9); playFor(Aim|Action,3);
    assert(status.ammo==13 && status.defeated()==1 && !world->actor(0).active);
    playFor(0,10);
    playFor(Left|Sprint,6);
    playFor(Push|Sprint,10);
    playFor(Action,1);
    playFor(0,14);
    assert(status.cover.inward() && status.cover.panel==2);
    playFor(Aim,8);
    assert(status.laser);
    playFor(0,10);
    playFor(Back,4);
    playFor(Right|Sprint,8);
    playFor(Back|Sprint,34);
    playFor(0,12);
    assert(e::bank==e::Hall && world->actor(0).active && status.defeated()==1);
    playFor(Push|Sprint,6);
    playFor(0,12);
    assert(e::bank==e::Street && !world->actor(0).active && status.defeated()==1);
    assert(status.ammo==13 && !status.shade);
    restart();
    assert(e::bank==e::Stock && !status.arrived && !status.defeated());
}

void marketWalk() {
    namespace e=turns::elbow;
    runToDVD();
    auto step=[](unsigned keys) {
        playFor(keys|Sprint,1);
        assert(!status.cover.down);
        assert(e::inLane(2,player().x.raw(),player().z.raw(),movement.body.radius));
        for (int i=0;i<3;++i) {
            const auto& g=world->actor(i);
            if (g.sector==2) assert(e::inLane(2,g.x.raw(),g.z.raw(),movement.body.radius));
        }
    };
    auto lane=[&](int target) {
        for (int i=0;i<60;++i) {
            const int dx=target*256-player().x.raw();
            if (__builtin_abs(dx)<64) return;
            step(dx>0 ? Right : Left);
        }
        assert(false);
    };
    lane(0);
    capture("door");
    const int ammo=status.ammo, hp=status.health;
    for (int i=0;i<24 && !e::bank;++i) step(Push);
    assert(e::bank && !status.delivered && !status.defeated());
    assert(status.ammo==ammo && status.health==hp);
    assert(objects.wash==15);
    const int slots[]={4,4,-2,0,-5,-5,2};
    constexpr const char* views[]={"hall-entry","fruit","butcher","center","steps","fish","ice"};
    auto travel=[&](int target,bool back) {
        for (int i=0;i<64;++i) {
            if (back ? player().z.raw()<=target : player().z.raw()>=target) return;
            step(back ? Back : Push);
        }
        assert(false);
    };
    for (int i=0;i<7;++i) {
        lane(slots[i]);
        if (!i) capture("hall");
        capture(views[i]);
        if (i==5) {
            // Compare both poses from the same eye. Only the wall layer
            // changes. Neither seller pose consumes another actor slot.
            assert(!status.vendorHiding && !world->spritePlan.vendorHiding);
            const auto standing=objects;
            world->spritePlan.vendorHiding=true;
            world->Render(frame,lights,depth,&objects);
            assert(standing.actorCount==objects.actorCount);
            // Sample the visible strips only. Movement must stay within
            // the seller's 12 x 24 footprint and use valid wall inks.
            int l=120,t=80,r=-1,b=-1;
            for (int x=0;x<120;++x) for (int y=0;y<80;++y) {
                const int word=turns::columnOffset(x)+turns::bandOffset(y,turns::lowerOffset(x));
                const auto ink=[&](const ObjFrame& page) {
                    return reinterpret_cast<const uint8_t*>(page.words+word)[y&7];
                };
                if (ink(standing)==ink(objects)) continue;
                for (auto c:{ink(standing),ink(objects)})
                    assert(!c || c-ShopLamps::first<ShopLamps::count);
                if (x<l) l=x;
                if (y<t) t=y;
                if (x>r) r=x;
                if (y>b) b=y;
            }
            assert(r>=l && r-l<12 && b>=t && b-t<24);
            world->spritePlan.vendorHiding=false;
        }
        travel(e::panels()[i].z1+256,false);
        if (i==5) assert(status.vendorHiding && world->spritePlan.vendorHiding);
    }
    travel(stockContact,false);
    capture("market-end");
    assert(e::bank==e::Hall && status.delivered && !status.defeated());
    // The old passage route ends off center. The new door starts only
    // after returning to the aperture and pushing through it.
    assert(!status.arrived && status.routeHint==GoLeft);
    lane(0);
    step(Push);
    assert(e::bank==e::Street && player().z.raw()==e::marketEntry+256);
    for (const auto& g:status.enemies) assert(g.x==-256);
    const int streetLanes[]={0,0,-4,5,5,-4,0};
    for (int i=0;i<7;++i) {
        lane(streetLanes[i]);
        travel(e::panels()[i].z1+256,false);
    }
    travel(stockContact,false);
    assert(status.arrived && status.district==Court);
    for (int i=6;i>=0;--i) {
        lane(streetLanes[i]);
        travel(e::panels()[i].z0-256,true);
    }
    for (int i=0;i<32 && e::bank==e::Street;++i) step(Back);
    assert(e::bank==e::Hall && status.arrived && status.delivered);
    assert(status.vendorHiding && world->spritePlan.vendorHiding);
    for (int i=6;i>=0;--i) {
        lane(slots[i]);
        travel(e::panels()[i].z0-256,true);
    }
    lane(0);
    for (int i=0;i<32 && e::bank;++i) step(Back);
    assert(!e::bank && player().z.raw()>118*256);
    assert(status.reserve[0].deployed && status.reserve[1].deployed && status.delivered);
    restart();
    assert(!e::bank && !status.delivered && !status.defeated());
    assert(!status.vendorHiding && !world->spritePlan.vendorHiding);
}

void stockroomApproach() {
    constexpr int parked=stockFocus-5*256;
    for (unsigned pace : {0u,unsigned(Sprint)}) {
        runToDVD();
        assert(player().z.raw()>113*256);
        // Running past the entire first group must not suppress either
        // ambush. The original Lookout and Mechanic are still alive.
        assert(!status.defeated() && status.reserve[0].deployed && status.reserve[1].deployed);
        assert(status.reserve[0].actor.sector<2);
        assert(status.reserve[1].actor.z.raw()<turns::elbow::partitions[0].z0);
        for (int i:{0,1,2}) assert(world->actor(i).active);
        assert(world->heading.leg==2 && player().z.raw()<easeStart);
        const int speed=pace ? movement.sprint : movement.walk;
        // The runner keeps full stride. The steady eye slows independently
        // and picks up progressively even if Back is held at full speed.
        for (bool leaving : {false,true}) {
            int intermediate=0, previous=leaving ? 0 : speed;
            for (int i=0;i<80;++i) {
                const int z=player().z.raw(), eye=world->camera.z.raw();
                playFor((leaving ? Back : Push)|pace,1);
                const int delta=(world->camera.z.raw()-eye)*(leaving ? -1 : 1);
                if (z<easeStart && !leaving) continue;
                assert(delta>=0 && delta<=speed && __builtin_abs(delta-previous)<=speed/4);
                previous=delta;
                if (delta>0 && delta<speed) ++intermediate;
                if (leaving) {
                    assert(player().z.raw()==z-speed);
                    if (delta==speed) break;
                } else {
                    if (z+speed<stockContact) assert(player().z.raw()==z+speed);
                    assert(world->camera.z.raw()<=parked);
                    if (z==stockContact && !delta) break;
                }
            }
            assert(intermediate>=6 && previous==(leaving ? speed : 0));
            if (!leaving) {
                assert(player().z.raw()==profile::lastZ-movement.body.radius && status.routeHint);
                assert(world->camera.z.raw()==parked);
            }
        }
        playFor(Push|pace|HandCam,40);
        assert(player().z.raw()==stockContact && world->camera.z.raw()==parked);
        playFor(Aim,zoomTicks);
        assert(world->camera.z.raw()==stockFocus-viewConfig.aim.distance);
        playFor(0,zoomTicks);
        playFor(Reload|Back,1);
        playFor(Back,2*orbitHalf-1);
        assert(world->heading.backward && player().z.raw()==stockContact);
        assert(world->camera.z.raw()<profile::lastZ);
        playFor(Reload|Back,1);
        playFor(0,2*orbitHalf-1);
        assert(!world->heading.backward && world->camera.z.raw()==parked);
    }
}

void traversalTests() {
    restart();
    const int start=player().z.raw();
    playFor(Push|Sprint,6);
    assert(status.runner.canVault && !status.runner.travel && player().z.raw()<shop::firstRail);
    assert(player().z.raw()>=start);
    restart();
    playFor(Aim|HandCam,280);
    assert(status.health==1 && !status.shots && status.ticks==280);
    // No steering on approach. The west counter blocks the outside
    // lane until the player deliberately strafes out from behind it.
    restart();
    playFor(Left|Sprint,30);
    const auto blocked=player().x;
    crossRails(Push|Sprint,60);
    assert(player().x==blocked && player().z.raw()<=turns::elbow::counterZ-movement.body.radius);
    playFor(Right|Sprint,22);
    crossRails(Push|Sprint,10);
    quarterTurn(Right);
    crossRails(Push|Sprint,80);
    assert(player().sector>=1);
    for (unsigned pace : {0u,unsigned(Sprint)}) {
        restart();
        for (bool back : {false,true}) {
            const int first=pace ? (back ? 33 : 38) : (back ? 58 : 51);
            const int second=first+quarterTicks+(pace ? 66 : 101);
            for (int i=0;i<280;++i) {
                const int t=i-(i<second ? first : second);
                if (t>=0 && t<quarterTicks) {
                    playFor(HandCam|(t ? 0 : Reload|(i==first ? Right : Left)),1);
                    assert(world->heading.orbit==(t+1)%quarterTicks);
                } else if (status.cover.down && !status.cover.falling && !status.cover.held) playFor(Action|HandCam,1);
                else crossRails(Push|pace|HandCam,1);
                const int across=i>=first+quarterTicks/2-1 && i<second+quarterTicks/2-1;
                assert(!world->heading.elapsed && status.bearing==2*back+across);
            }
            if (!back) {
                // Going straight reaches the solid service block at the landing.
                const int stop=level::cameraPath::partitions[0].z0-movement.body.radius;
                assert(player().sector==2 && player().z.raw()<=stop && player().z.raw()>stop-32);
                if (pace) capture("stockroom");
                const auto z=player().z;
                playFor(Reload|Back,1);
                playFor(0,orbitHalf-1);
                assert(world->heading.backward && player().z==z && world->heading.orbit==orbitHalf);
                if (pace) capture("broadside");
                playFor(0,orbitHalf);
                assert(!world->heading.orbit && world->heading.body==8 && player().z==z);
                assert(runnerView(*world)==5 || runnerView(*world)==6);
                if (pace) capture("reverse");
                playFor(0,1);
            }
        }
        assert(player().z.raw()<shop::firstRail && world->heading.backward && status.health>=1);
    }
}

void wallHistory() {
    World editor;
    frame.window[0].win0V=0;
    frame.affine[130].bg2Pc=-32;
    static uint32_t first[240*160];
    auto check=[&](int x,int y,int z,int pitch,Angle fov) {
        editor.SetView(WorldX::fromRaw(x),MapCoord::fromRaw(y),MapCoord::fromRaw(z),
                       SignedAngle{int16_t(pitch)},fov);
        for (int pass=0;pass<2;++pass) {
            std::memset(objects.words,pass ? 0x11 : 0,sizeof(objects.words));
            editor.Render(frame,lights,depth,&objects);
            for (int y=0;y<160;++y) assert(frame.affine[y].bg2Pc==0);
            buildLightingOutput(lights,palette);
            renderSoftwareFrame(frame,palette,objects,pass ? pixels : first);
        }
        assert(!std::memcmp(pixels,first,sizeof first));
    };
    check(-447,-705,1228,195,angle60);
    check(1504,-768,211,620,angle90);
}
#include "tests/stockroom_geometry.inc"
#include "tests/wall_stairs.inc"
#include "tests/illustrations.inc"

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
    if (argc==2 && !std::strcmp(argv[1],"illustrations")) { illustrationsTests(); return 0; }
    if (argc==2 && !std::strcmp(argv[1],"kick")) {
        firingTests();
        equipmentTests();
        sessionTests();
        std::printf("Weapons passed %d frames\n",count);
        return 0;
    }
    if (argc==1 || !std::strcmp(argv[1],"market")) {
        marketWalk();
        marketCombat();
        panelDefense();
        wallStairs();
        cameraEnvelope();
        sharedPost();
        produceVisibility();
        streetCombat();
        if (argc==2) return 0;
    }
    if (argc==2 && !std::strcmp(argv[1],"cover")) {
        coverTrial();
        std::printf("Cover passed %d frames\n",count);
        return 0;
    }
    if (argc==1) { chromaticWalls(); foldedLighting(); coverTrial(); partitionTests(); ambushTests(); }
    hudRowBudget();
    injuryTests();
    freeAim();
    firingTests();
    equipmentTests();
    aimPoseTests();
    sessionTests();
    vaultClipping();
    doorwayClipping();
    stockroomApproach();
    traversalTests();
    galleryZoom();
    directionalGait();
    movingLanes();
    deepPlanes();
    sceneClipping();
    combatGeometry();
    shutterLanes();
    cameraCurve();
    operatorMotion();
    if (argc>1) {
        assert(argc==2 && (!std::strcmp(argv[1],"steady") || !std::strcmp(argv[1],"handheld")));
        cameraMode=!std::strcmp(argv[1],"handheld") ? HandCam : 0;
    }
    if (!cameraMode) {
        designerFrames();
        wallHistory();
        sweep();
        facingSweep();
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
    assert(!status.cover.attached && status.runner.cover && status.runner.canVault);
    playFor(Left,12);
    playFor(Action,1);
    playFor(0,43);
    assert(status.block && status.health==3);
    assert(world->actor(0).state==play::stateNamed("reload"));
    sample("blocked");
    playFor(Aim,1);
    assert(status.runner.crouch>=4 && !status.shots);
    playFor(Aim,3);
    sample("raise");
    playFor(Aim,4);
    assert(status.runner.zoom==zoomTicks && status.runner.close && status.lock==0 && visible(0)>100);
    sample("aligned");
    playFor(Aim|Action,1);
    sample("fire");
    playFor(Aim,9); playFor(Aim|Action,1);
    assert(status.phase==Clear && status.ammo==13);
    playFor(Action,4);
    assert(!status.runner.travel && status.shots==2);
    playFor(Aim|Reload,1);
    playFor(Aim,9);
    sample("reload");
    playFor(Right,40);
    playFor(0,2);
    assert(status.ammo==15);
    playFor(Action|Push,10);
    sample("vault");
    // The shifted top piece must never sample an unwritten tile row.
    uint32_t vault[240*160];
    std::memcpy(vault,pixels,sizeof vault);
    std::memset(objects.words,0x77,sizeof objects.words);
    checkFrame();
    assert(!std::memcmp(vault,pixels,sizeof vault));
    playFor(0,10);
    assert(!status.runner.travel && player().y.raw()==status.runner.ground);
    playFor(Push,4);
    sample("walk");
    playFor(Push|Sprint,6);
    sample("run");
    playFor(Push|Sprint,8);
    quarterTurn(Right);
    playFor(Push|Sprint,6);
    playFor(0,7);
    assert(player().sector==1 && world->diagnostics.currentSector==0);
    sample("portal");
    playFor(Push|Sprint,12);
    playFor(Right,13);
    playFor(Action,1);
    playFor(0,36);
    assert(status.phase==Gallery && status.block && status.health==3);
    // Both guards are in the same view. A shot must keep the right
    // costume through the reload and the return to the ready pose.
    assert(world->actor(1).state==play::stateNamed("electroReload"));
    assert(world->actor(2).state==play::stateNamed("watch"));
    assert(visible(playerSlot,nullptr,true)>1000);
    sample("second");
    playFor(Aim,8);
    assert(status.lock==1 && visible(1)>100);
    playFor(Aim|Action,1); playFor(Aim,9); playFor(Aim|Action,1);
    assert(!status.enemies[1].health);
    playFor(Left,24);
    playFor(Aim|Reload,1);
    playFor(0,51);
    assert(status.ammo==15 && status.health==3);
    playFor(Aim,8);
    assert(world->actor(2).state==play::stateNamed("watch"));
    assert(status.lock==2 && visible(2)>100);
    playFor(Aim|Action,1); playFor(Aim,9); playFor(Aim|Action,1);
    playFor(Aim,9); playFor(Aim|Action,1);
    assert(status.phase==Won && status.health==3 && status.shots==7);
    if (trace) {
        assert(status.ticks==376);
        std::fclose(trace);
        std::fclose(framesOut);
        trace=nullptr;
    }
    const auto clearX=player().x;
    playFor(Right,6);
    assert(status.phase==Won && status.ticks==382 && player().x>clearX);
    for (int i=0;i<3;++i) assert(!status.enemies[i].health && !world->actor(i).active);
    restart();
    world->actor(0).z=MapCoord::fromInteger(10);
    playFor(Action|Push,4);
    assert(!status.runner.travel && !status.shots && status.cover.attached==Rail);
    playFor(Push,1);
    playFor(Push|Action,1);
    assert(status.runner.travel && !status.shots && world->actor(0).active);
    restart();
    playFor(Back|Sprint,10);
    sample("rear");
    playFor(Action,1);
    assert(status.shots==1 && !status.laser && !status.runner.travel);
    playFor(Aim|Action,1);
    assert(status.shots==1);
    playFor(Aim,7);
    playFor(Aim|Action,1);
    assert(status.shots==2);
    playFor(0,270);
    assert(status.health==1 && status.phase==Arcade);
    // A hit at the floor still drives feedback, and movement remains live.
    playFor(0,status.enemies[0].untilShot);
    assert(status.health==1 && status.hurt==10);
    const auto xBefore=player().x;
    playFor(Right,1);
    assert(player().x>xBefore && status.hurt==9);
    restart();
    playFor(Back,1);
    playFor(Push,1);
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
    assert(status.runner.cover && status.runner.canVault);
    playFor(Action,20);
    assert(player().z.raw()==1664);
    restart();
    playFor(Left,12);
    playFor(Action,1);
    playFor(0,6);
    world->SetView(WorldX{},MapCoord{},MapCoord::fromRaw(20*256),SignedAngle{},angle30);
    playFor(Aim|Action,4); playFor(Aim,9); playFor(Aim|Action,1);
    assert(status.phase==Clear && player().sector==0);
    playFor(0,8);
    playFor(Action|Push,20);
    playFor(Push,29);
    quarterTurn(Right);
    playFor(0,44);
    assert(status.health==3 && !status.hurt && !status.turnHint && status.bearing==1);
    // Walk into the solid part of the gate, slide into the aperture,
    // vault the second rail and return to its protected side.
    restart();
    playFor(Left,12);
    playFor(Action,1);
    playFor(0,6);
    playFor(Aim|Action,4); playFor(Aim,9); playFor(Aim|Action,1);
    playFor(0,8);
    playFor(Action|Push,20);
    playFor(Push,29);
    quarterTurn(Right);
    playFor(Left|Sprint,18);
    playFor(Left|Push|Sprint,26);
    assert(player().z.raw()<shop::gate.z && player().sector==0);
    playFor(Right|Push|Sprint,30);
    assert(player().sector==1);
    playFor(Push|Sprint,12);
    assert(status.runner.cover && status.runner.canVault);
    playFor(Action,1);
    playFor(0,1);
    playFor(Action,1);
    playFor(0,1);
    playFor(Action|Push,20);
    assert(player().z.raw()>shop::secondExit);
    playFor(0,1);
    playFor(Action,1);
    playFor(0,1);
    playFor(Action|Push,20);
    playFor(0,1);
    playFor(Action,1);
    playFor(0,rise);
    assert(status.runner.cover && status.runner.crouch==rise);
    std::printf("%d frames free of drops, rejections and conflicts\n",count);
}
