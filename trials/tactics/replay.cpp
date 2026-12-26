// Linked against the same gameplay, compositor and sampler as tools/play.
#include "tools/play/host.cpp"
#include "system/Hud.hpp"
#include <cassert>
#include <cstdio>

using namespace shop;
namespace {
namespace room=turns::elbow;
int lastShot;
void playFor(unsigned keys,int count) {
    for (int k=0;k<count;++k) {
        room::Point previous[3]{};
        for (int i=0;i<3;++i) {
            auto& a=world->actor(i);
            previous[i]=room::position(a.sector,a.x.raw(),a.z.raw());
        }
        advance(keys|HandCam);
        paint();
        assert(!status.drops && !status.rejects && !status.conflicts);
        for (int i=0;i<3;++i) {
            auto& a=world->actor(i);
            assert(bool(a.active)==bool(status.enemies[i].health));
            if (!a.active) continue;
            const auto q=room::position(a.sector,a.x.raw(),a.z.raw());
            assert(__builtin_abs(q.x-previous[i].x)<=64 && __builtin_abs(q.z-previous[i].z)<=64);
            if (status.enemies[i].untilShot==cycle) {
                assert(status.ticks-lastShot>=42 && world->heading.leg==a.sector);
                assert(!status.tactics[i].duck && !status.tactics[i].vault);
                lastShot=status.ticks;
            }
        }
    }
}
void begin() {
    restart();
    lastShot=-42;
    assert(!status.cover.attached && status.cover.near==Rail);
}
void shot(const char* name) {
    Session session{};
    session.status=status;
    session.mode=Running;
    hud::draw(objects,session);
    renderSoftwareFrame(frame,palette,objects,pixels);
    char file[120];
    std::snprintf(file,sizeof file,"build/tactics/%s.rgba",name);
    auto* out=std::fopen(file,"wb");
    assert(out && std::fwrite(pixels,sizeof pixels,1,out)==1);
    std::fclose(out);
}
void attach() {
    const int shots=status.shots;
    playFor(Action,1);
    assert(status.cover.attached==Rail && !status.runner.travel && status.shots==shots);
}
void vault() {
    assert(status.cover.attached==Rail);
    playFor(Push|Action,1);
    assert(status.runner.travel && !status.cover.attached);
    playFor(0,19);
    assert(!status.runner.travel);
}
void crossRail() {
    attach();
    playFor(0,1);
    vault();
}
void walkOut() {
    crossRail();
    playFor(Push,64);
    assert(world->heading.leg==1);
    crossRail();
    playFor(Push,205);
    assert(world->heading.leg==2);
}
void recover() {
    assert(status.cover.down && status.health==healthFloor);
    playFor(Action,1);
    assert(!status.cover.down && status.cover.rising);
    playFor(0,7);
    assert(!status.cover.rising && status.health==healthFloor);
}
void entry() {
    begin();
    playFor(Left,12);
    attach();
    playFor(0,6);
    assert(status.tactics[0].duck==rise && status.enemies[0].x==-256);
    shot("duck");
    playFor(0,20);
    assert(!status.tactics[0].duck && status.enemies[0].untilShot==13);
    shot("peek");
    playFor(0,17);
    assert(status.incoming[0].blocked && status.block && status.health==3);
    shot("blocked");
    playFor(Aim,8);
    playFor(Aim|Action,11);
    playFor(Action,4);
    playFor(Aim|Reload,1);
    playFor(Aim,9);
    assert(!world->actor(0).active && status.reload);
    playFor(Right,25);
    playFor(0,3);
    vault();
    playFor(0,7);
    playFor(Push,4);
    playFor(Push|Sprint,22);
    playFor(0,6);
    playFor(Push|Sprint,12);
}
} // namespace

int main() {
    // Safe staging after an early brake. The Gallery squad has not
    // seen a crossing and no shot was fired in their room.
    begin();
    playFor(Left,12);
    playFor(Aim|Action,14);
    playFor(0,1);
    attach();
    playFor(0,6);
    vault();
    playFor(Push|Sprint,17);
    playFor(0,180);
    assert(status.health==3 && !status.alerted && status.enemies[1].untilShot==68);
    entry();
    playFor(Right,13);
    attach();
    playFor(0,36);
    assert(status.block && status.health==3 && status.incoming[1].blocked);
    playFor(Aim,8);
    playFor(Aim|Action,11);
    playFor(Left,24);
    playFor(Reload,1);
    playFor(0,45);
    playFor(Aim,8);
    playFor(Aim|Action,21);
    assert(status.ticks==356 && status.health==3 && status.phase==Won && status.shots==7);
    shot("clear");
    Session session{};
    session.mode=Running;
    session.status=status;
    auto press=[&](event::Key key) {
        session.input(*world,event::mask(key),event::mask(key));
    };
    press(event::Key::Select);
    assert(session.mode==Paused && session.status.ticks==356);
    press(event::Key::Right);
    assert(session.status.weapon==Rifle && session.status.ticks==356);
    press(event::Key::Select);
    press(event::Key::Left);
    assert(session.mode==Running && session.status.ticks==357 && session.status.phase==Won);
    press(event::Key::Start);
    assert(!session.status.ticks && !session.status.shots && session.status.phase==Arcade);
    for (int i=0;i<3;++i) assert(world->actor(i).active && session.status.enemies[i].health);

    entry();
    attach();
    playFor(0,151);
    assert(status.tactics[2].vault && !status.tactics[1].vault);
    shot("flank");
    playFor(0,27);
    assert(world->actor(2).z<world->actor(playerSlot).z && world->actor(1).z>world->actor(playerSlot).z);
    playFor(Reload|Back,1);
    playFor(0,20);
    assert(world->heading.backward && status.enemies[2].x!=-256);
    shot("behind");

    begin();
    crossRail();
    playFor(Push|Sprint,41);
    crossRail();
    playFor(Push|Sprint,75);
    assert(world->heading.leg==2 && world->actor(0).sector==1);
    playFor(Reload|Back,1);
    playFor(0,100);
    assert(status.health && !status.shots && world->heading.backward);
    for (int i=0;i<3;++i)
        assert(world->actor(i).sector==2 && status.enemies[i].x>=0 && status.enemies[i].x<240);
    assert(world->actor(1).x.raw()-world->actor(2).x.raw()>8*256);
    shot("spread");
    playFor(0,120);
    assert(status.health==healthFloor && status.phase==Gallery);
    const auto x=world->actor(1).x;
    playFor(Left,12);
    playFor(0,36);
    assert(status.health==healthFloor && world->actor(1).x!=x);
    // After a knockdown in the Stockroom, face back towards the Arcade.
    begin();
    playFor(0,11);
    walkOut();
    playFor(0,55);
    recover();
    playFor(Reload|Back,1);
    playFor(0,11);
    playFor(Push|Sprint,102);
    assert(world->heading.backward && world->heading.leg==1);
    crossRail();
    playFor(Push|Sprint,38);
    assert(world->heading.leg==0);
    crossRail();
    playFor(Push|Sprint,38);
    // Healing on the return keeps the runner on foot for the next pass.
    assert(!status.cover.down && status.health==healthFloor);
    playFor(Reload|Back,1);
    playFor(0,11);
    assert(!world->heading.backward);
    playFor(Push,15);
    walkOut();
    playFor(0,90);
    assert(status.cover.down && status.health==healthFloor && !status.shots && status.phase==Gallery);
    std::puts("Passed staging, cover, peek, clear, flank and two-door pursuit.");
}
