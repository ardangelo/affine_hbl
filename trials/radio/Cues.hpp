// Called after simulation in the trial's private copy of main.cpp.
extern "C" volatile uint32_t radioCommand;
namespace {
struct Previous {
    int motion, foot, tick;
};
EWRAM_BSS Previous last;
#ifdef PEARL_VOX
// Title audition. Leave the game's actual input and combat rules intact.
EWRAM_BSS unsigned held, serial, weapon;
GBA_COLD_CODE void audition() {
    const unsigned keys=(~GBA::keyInput.read())&1023;
    const unsigned pressed=keys&~held;
    held=keys;
    unsigned event=0;
    if (pressed&32) weapon=event=3;
    if (pressed&64) weapon=event=9;
    if (pressed&16) weapon=event=10;
    if (pressed&128) event=6;
    if (pressed&1) event=keys&256 ? 8 : 7;
    radioCommand=(++serial<<16)|(event<<8)|((keys&512) ? 32 : 0);
}
#endif
IWRAM_CODE GBA_OPTIMIZE("Os") __attribute__((noipa)) void listen(Game& game) {
    const auto& session=game.session;
    const auto& s=session.status;
#ifdef PEARL_VOX
    if (session.mode==shop::Ready) {
        audition();
        return;
    }
#endif
    if (session.mode==shop::Inspect || session.mode==shop::Paused) {
        // Inspection doubles as a full-band stress test.
        radioCommand=session.mode==shop::Inspect ? 15 : 128;
        return;
    }
    const auto& p=game.world.actor(shop::playerSlot);
    // Folded shop travel is monotonic along Z. The radio sits against the end wall.
    const int range=profile::lastZ-p.z.raw()+(__builtin_abs(p.x.raw()-1440)>>1);
    const unsigned gain=range<8*256 ? 15 : range>=38*256 ? 0 : (38*256-range)>>9;
    const int foot=s.runner.stride>>9;
    unsigned event=0;
    if (s.ticks>last.tick) {
        if (s.recoil==4) event=3;
        else if (s.hurt==10) event=5;
        else if (s.block==9) event=6;
        else if (s.reload==shop::reloadTime || s.reload==12) event=4;
        else if (last.motion==play::Vault && s.runner.motion!=play::Vault) event=2;
        else if (s.runner.motion>=play::Walk && foot!=last.foot) event=1;
    }
#ifdef PEARL_VOX
    if (event==3 && weapon) event=weapon;
    if (!s.freeRun && s.ticks>last.tick && !event) {
        if (s.ticks==9) event=7;
        if (s.enemies[1].untilShot==62) event=8;
    }
    const unsigned flags=(foot&1)<<4;
#else
    constexpr unsigned flags=0;
#endif
    last={s.runner.motion,foot,s.ticks};
    radioCommand=(unsigned(s.ticks)<<16)|(event<<8)|gain|flags;
}
}
