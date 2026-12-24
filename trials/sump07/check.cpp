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
// A blank buffer isolates the exact opaque silhouette, including pixels
// whose color happens to match the guard. Count guards and shadows together.
void checkOverlap(const char* post, int keys=Left, int views=37) {
    unsigned blocked=0, visible=0, peak=0;
    for (int i=0; i<views; ++i) {
        checkFrame();
        uint32_t scene[240*160], background[240*160];
        std::memcpy(scene,pixels,sizeof pixels);
        bool active[3];
        for (int j=0; j<3; ++j) {
            active[j] = world->actor(j).active;
            world->actor(j).active = false;
        }
        paint();
        for (int j=0; j<3; ++j) world->actor(j).active = active[j];
        std::memcpy(background,pixels,sizeof pixels);
        std::memset(pixels,0,sizeof pixels);
        composePlayer();
        unsigned overlap=0;
        for (unsigned j=0; j<240*160; ++j) {
            if (scene[j]==background[j]) continue;
            ++visible;
            if (pixels[j]) ++overlap;
        }
        if (overlap>peak) peak=overlap;
        blocked += overlap;
        advance(keys);
    }
    std::printf("%s overlap %u / %u actor pixels, peak %u per view\n",post,blocked,visible,peak);
    assert(visible && !blocked);
}

void visibility(int actor, const char* name) {
    checkFrame();
    capture(name);
    composePlayer();
    char composed[60];
    std::snprintf(composed,sizeof composed,"%s-player",name);
    capture(composed);
    paint();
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
    composePlayer();
    capture("blocked-player");
    playFor(0,6);
    visibility(0,"reload");
    playFor(Fire,11);
    assert(status.phase==Clear && status.ammo==1);
    playFor(Reload,40);
    assert(status.ammo==3);
    playFor(Push,10);
    capture("vault");
    composePlayer();
    capture("vault-player");
    playFor(Push,46);
    capture("portal");
    composePlayer();
    capture("portal-player");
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
    restart();
    playFor(Right,18);
    checkOverlap("Intake");
    restart();
    playFor(Left,12);
    playFor(Fire,11);
    playFor(Push,68);
    playFor(Right,18);
    checkOverlap("Turbines");
    restart();
    playFor(Left,12);
    playFor(Fire,11);
    playFor(Push,1);
    playFor(0,vaultTicks-1);
    assert(status.motion==Vault && world->camera.z.raw()==8*256);
    playFor(0,10);
    assert(status.motion==Stand && status.travel==20);
    playFor(Push|Right,13);
    assert(status.motion==Walk && status.travel==33);
    playFor(Sprint|Fire,3);
    capture("run");
    composePlayer();
    capture("run-player");
    playFor(Sprint|Fire,14);
    assert(status.motion==Run && status.travel==67 && status.shots==2);
    playFor(Sprint,1);
    assert(status.phase==Turbines && status.lock==1 && world->camera.z.raw()==secondPost);
    // Stop after the vault, move to either extreme, then resume through the gate.
    for (int side : {Left,Right}) {
        restart();
        playFor(Left,12);
        playFor(Fire,11);
        playFor(Push,vaultTicks);
        playFor(side,18);
        assert(status.lane==(side==Left ? -9 : 9));
        checkOverlap(side==Left ? "Left approach" : "Right approach",Push,48);
        assert(status.phase==Turbines && world->camera.z.raw()==secondPost);
    }
    std::printf("%u frames free of drops, rejections and conflicts\n",count);
}
