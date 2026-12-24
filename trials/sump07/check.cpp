#include "host.cpp"
#include <cassert>
#include <cstdio>
#include <cstring>

// Run from the checkout root. Probe the actual framebuffer, including the cover cut.
namespace {
unsigned count;
void capture(const char* name) {
    char filename[192];
    std::snprintf(filename, sizeof filename, "build/sump07/%s.rgba", name);
    auto file = std::fopen(filename,"wb");
    assert(file && std::fwrite(pixels,sizeof pixels,1,file)==1);
    std::fclose(file);
}
void checkFrame() {
    paint();
    ++count;
    assert(!status.drops && !status.rejects && !status.conflicts);
}
void playFor(unsigned keys, int n) {
    for (int i=0;i<n;i++) {
        advance(keys);
        checkFrame();
    }
}
void visibility(int actor, const char* name) {
    checkFrame();
    capture(name);
    uint32_t before[240*160];
    std::memcpy(before,pixels,sizeof pixels);
    auto& target = world->actor(actor);
    target.active = false;
    checkFrame();
    target.active = true;
    int changed=0, contrast=0;
    auto luma = [](unsigned c) { return (54*(c&255)+183*((c>>8)&255)+19*((c>>16)&255))>>8; };
    for (unsigned i=0;i<240*160;++i) {
        if (before[i]==pixels[i]) continue;
        ++changed;
        contrast += __builtin_abs(luma(before[i])-luma(pixels[i])) >= 32;
    }
    std::printf("%s: %d changed pixels, %d with luma delta >=32\n",name,changed,contrast);
    assert(changed>0);
}
}
int main(){
    restart();
    visibility(0,"spawn");
    visibility(2,"far");
    playFor(Fire,1);
    assert(status.ammo == 2 && !status.hit);
    playFor(0,270);
    assert(status.phase == Lost && !status.health);
    restart();
    playFor(Left,12);
    assert(status.lock==0);
    visibility(0,"aligned");
    playFor(Duck,40);
    assert(status.block && status.health==3);
    capture("blocked");
    playFor(0,6);
    visibility(0,"reload");
    playFor(Fire,11);
    assert(status.phase==Clear && status.ammo==1);
    playFor(Reload,40);
    assert(status.ammo==3);
    playFor(Push,56);
    capture("portal");
    playFor(Push,12);
    assert(status.phase==Turbines);
    visibility(1,"second");
    playFor(Right,13);
    playFor(Fire,11);
    assert(!status.enemies[1].health);
    playFor(Duck|Left,24);
    playFor(Duck|Reload,42);
    assert(status.ammo==3 && status.health==3);
    playFor(Duck,12);
    assert(status.block && status.health==3);
    playFor(0,6);
    playFor(Fire,21);
    assert(status.phase==Won && status.health==3 && status.shots==7);
    restart();
    playFor(Right,40);
    for(int pass=0;pass<2;pass++) {
        playFor(Left,36);
        playFor(Duck|Right,36);
    }
    std::printf("%u frames free of drops, rejections and conflicts\n",count);
}
