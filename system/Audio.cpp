#ifdef SYS_GBA
#include "system/System.hpp"
#include "system/Audio.hpp"
#include "system/GBA.hpp"
#include "system/Optimize.hpp"
#include "bank.hpp"

// One aligned command per simulation. Only VBlank owns musical time.
extern "C" {
EWRAM_DATA volatile uint32_t radioCommand=audio::Menu;
EWRAM_BSS volatile uint16_t radioInfo[8];
volatile unsigned activeOwner;
}
namespace pearl {
using namespace bank;
template<unsigned offset>
inline constexpr reg::Register<tonc::RegisterSpec<0x04000000 + offset>> port{};
template<unsigned channel>
inline constexpr reg::Register<tonc::RegisterSpec<0x040000a0 + channel*4, reg::write_only, uint32_t>> fifo{};

struct Voice {
    const uint32_t* pos;
    const uint32_t* end;
    unsigned owner, priority, left, right;
};
Voice voice[2];

GBA_COLD_CODE void stop() {
    // Let the last two samples drain while the refill timer is off.
    GBA::timer1Control.writeRaw(0);
    port<0x82>.writeRaw(0x120d);
    GBA::irqFlags.ack(1u<<4);
    voice[0].priority=voice[1].priority=activeOwner=0;
    voice[0].pos=voice[1].pos=nullptr;
}

// One ARM multiply scales four adjacent signed coefficients at a time.
// Keep the small multiplier last on ARM7, including the second ear.
// FIFO A is left and FIFO B is right. Each IRQ writes seven 32-bit
// words per ear. The two-source branch loads pairs with LDMIA, then
// uses MLA to add the second contribution before the paired FIFO store.
static_assert(sizeof(Voice)==24 && __builtin_offsetof(Voice,left)==16);
using FifoPair = tonc::RegisterSpec<0x040000a0, reg::write_only, uint32_t>;
using DirectMix = tonc::RegisterSpec<0x04000082>;
IWRAM_CODE __attribute__((target("arm"), naked)) void refill() {
    asm volatile(
        "push {r4-r11,lr}\n"
        "ldr r0, =_ZN5pearl5voiceE\n"
        "ldr r1,[r0]\n"
        "ldr r2,[r0,#24]\n"
        // Promote the survivor when the first voice has finished.
        "cmp r1,#0\n"
        "bne 1f\n"
        "cmp r2,#0\n"
        "popeq {r4-r11,lr}\n"
        "beq _ZN5pearl4stopEv\n"
        "add r3,r0,#24\n"
        "ldm r3,{r1,r3-r7}\n"
        "stm r0,{r1,r3-r7}\n"
        "mov r2,#0\n"
        "str r2,[r0,#24]\n"
        // Load each gain pair together and dispatch on the second cursor once.
        "1: add r12,r0,#16\n"
        "ldm r12,{r3,r4}\n"
        "ldr r7,=%c0\n"
        "cmp r2,#0\n"
        "beq 2f\n"
        "add r12,r0,#40\n"
        "ldm r12,{r5,r6}\n"
        // Slot 5 is the quiet room texture. Halve both FIFOs while
        // present and compensate the actor in the other slot.
        "ldr r8,[r0,#8]\n"
        "ldr r9,[r0,#32]\n"
        "mov r10,#0x1200\n"
        "cmp r8,#5\n"
        "lsleq r5,r5,#1\n"
        "lsleq r6,r6,#1\n"
        "cmp r9,#5\n"
        "lsleq r3,r3,#1\n"
        "lsleq r4,r4,#1\n"
        "cmpne r8,#5\n"
        "addeq r10,r10,#1\n"
        "addne r10,r10,#13\n"
        "strh r10,[r7,#-%c1]\n"
        // First word, then three pairs, with the counter in r0.
        "ldr r9,[r1],#4\n"
        "ldr r11,[r2],#4\n"
        "mov r0,#4\n"
        "b 6f\n"
        "3: ldmia r1!,{r8,r9}\n"
        "ldmia r2!,{r10,r11}\n"
        "mul r12,r8,r3\n"
        "mul lr,r8,r4\n"
        "mla r12,r10,r5,r12\n"
        "mla lr,r10,r6,lr\n"
        "stm r7,{r12,lr}\n"
        "6: mul r12,r9,r3\n"
        "mul lr,r9,r4\n"
        "mla r12,r11,r5,r12\n"
        "mla lr,r11,r6,lr\n"
        "subs r0,r0,#1\n"
        "stm r7,{r12,lr}\n"
        "bne 3b\n"
        "ldr r0, =_ZN5pearl5voiceE\n"
        "ldr r3,[r0,#28]\n"
        "cmp r2,r3\n"
        "moveq r2,#0\n"
        "str r2,[r0,#24]\n"
        "b 5f\n"
        // Single voice. Retire an exhausted second voice only once.
        "2: ldr r8,[r0,#8]\n"
        "mov r9,#0x1200\n"
        "cmp r8,#5\n"
        "addeq r9,r9,#1\n"
        "addne r9,r9,#13\n"
        "strh r9,[r7,#-%c1]\n"
        "ldr r5,[r0,#36]\n"
        "cmp r5,#0\n"
        "beq 8f\n"
        "mov r6,#1\n"
        "mov r5,r6,lsl r8\n"
        "and r5,r5,#15\n"
        "ldr r6,=activeOwner\n"
        "str r5,[r6]\n"
        "str r2,[r0,#36]\n"
        // First word, then two groups of three.
        "8: mov r8,#3\n"
        "ldr r9,[r1],#4\n"
        "b 7f\n"
        "4: ldmia r1!,{r5,r6,r9}\n"
        ".irp src,r5,r6\n"
        "mul r10,\\src,r3\n"
        "mul r11,\\src,r4\n"
        "stm r7,{r10,r11}\n"
        ".endr\n"
        "7: mul r10,r9,r3\n"
        "mul r11,r9,r4\n"
        "stm r7,{r10,r11}\n"
        "subs r8,r8,#1\n"
        "bne 4b\n"
        "5: ldr r2,[r0,#4]\n"
        "cmp r1,r2\n"
        "moveq r1,#0\n"
        "str r1,[r0]\n"
        "pop {r4-r11,lr}\n"
        "bx lr\n"
        ".ltorg\n" :: "i"(FifoPair::address), "i"(FifoPair::address-DirectMix::address) : "memory");
}

// Use register-indirect calls from IWRAM to avoid a separate linker
// veneer for each helper in ROM or EWRAM.
#ifndef SHOP_CARTRIDGE
GBA_COLD_CODE
#endif
__attribute__((noinline,long_call)) void prime() {
    // Prime 28 silent samples. First IRQ after 26 samples, then
    // every 28. The first silent period lasts three clocks so each
    // IRQ falls on the same half-refresh cadence from the start.
    GBA::timer0Control.writeRaw(0);
    port<0x82>.writeRaw(0x9a0d);
#pragma GCC unroll 7
    for (int i=0;i<7;i++) {
        fifo<0>.writeRaw(0);
        fifo<1>.writeRaw(0);
    }
    reg::Register<tonc::RegisterSpec<0x04000104,reg::write_only,uint32_t>>{}.writeRaw(
        (0xc4u<<16) | uint16_t(-26));
    GBA::timer1Data.writeRaw(uint16_t(-28));
    reg::Register<tonc::RegisterSpec<0x04000100,reg::write_only,uint32_t>>{}.writeRaw(
        (0x80u<<16) | uint16_t(-15048));
    GBA::timer0Data.writeRaw(uint16_t(-5016));
}

IWRAM_CODE void play(unsigned id, unsigned priority, unsigned owner=4, unsigned gain=0x11) {
    auto* v=voice;
    // Start the silent lead-in before filling the first voice. VBlank
    // owns this update and the first refill is 26 sample clocks away.
    if (!v->priority) prime();
    else if (v->owner==5) {
        if (owner!=5 && (!voice[1].priority || voice[1].owner==owner)) ++v;
    } else if (v->owner!=owner && v->owner!=4 &&
             (voice[1].owner==owner || voice[1].priority<=v->priority)) ++v;
    if (v->priority>priority) return;
    unsigned mask=activeOwner;
    if (v->priority) mask&=~(1u<<v->owner);
    const auto* p=pcm+offset[id];
    *v={p, p+size[id], owner, priority, gain>>4, gain&15};
    activeOwner=(mask|(1u<<owner))&15;
    ++radioInfo[3];
}

static_assert(menuLength<=65535 && radioLength<=65535 && caughtLength<=65535);
struct Cursor {
    const uint16_t* next;
    unsigned wait;
};
struct Transport {
    Cursor score, bed;
    unsigned bedBass;
    uint8_t bedWave;
    bool restoreWave;
    unsigned frame, last, mode, mix;
    uint16_t length;
    uint8_t pass, delay; // Effect countdowns, at most 4 and 19 frames.
};
Transport t;

inline void hiss(unsigned freq, unsigned env) {
    port<0x78>.writeRaw(env);
    port<0x7c>.writeRaw(0x8000 | freq);
}

// Each event points to one precomputed set of register values. No division,
// sample synthesis or mixing runs on the device.
#ifndef SHOP_CARTRIDGE
GBA_COLD_CODE
#endif
GBA_OPTIMIZE("O2","no-jump-tables") __attribute__((long_call)) void phrase(Cursor& cursor,unsigned event) {
    const auto* next=cursor.next;
    if (!t.mix && &cursor==&t.score) {
        while (!(*++next >> 11)) {}
        cursor={next,unsigned(*next)>>11};
        return;
    }
    // The next delay and command index share a halfword. Carry it
    // across zero-delay commands instead of reading the index again.
    unsigned entry=*next;
    do {
        const unsigned key=entry & 2047;
        unsigned word=commands[key];
        if (&cursor==&t.bed) {
            // Retain the patch through the radio break. The next bend
            // restarts the current colour at its scheduled pitch and level.
            if ((word>>27)==1) t.bedBass=word;
            if ((word>>27)==5) {
                t.bedWave=word&255;
                t.restoreWave=false;
            } else if ((word>>27)==7 && t.restoreWave) {
                word=(word&0x07ffe000)|(5u<<27)|t.bedWave;
                t.restoreWave=false;
            }
        }
        const unsigned period=(word>>16)&2047;
        switch (word>>27) {
        case 1:
            port<0x62>.writeRaw(word);
            port<0x64>.writeRaw(0x8000|period);
            break;
        case 2:
            port<0x68>.writeRaw(word);
            port<0x6c>.writeRaw(0x8000|period);
            break;
        case 3:
            hiss(period,word);
            break;
        case 4:
            if (&cursor==&t.bed) {
                if (!t.delay && (!voice[1].priority || voice[0].owner==5 || voice[1].owner==5))
                    play(word&255,1,5);
            } else if (!event && !voice[0].priority && (t.mix>>4)+(t.mix&15)>=6)
                play(word&255,1,4,(word&255)==rim ? 0x22 : 0x11);
            break;
        case 5: {
            const uint32_t* p=waves+4*(word&255);
            port<0x70>.writeRaw(0x40);
            // Copy the complete inactive wave bank in one sequential burst.
            using WaveRAM = tonc::RegisterSpec<0x04000090,reg::write_only,uint32_t>;
            auto dst=WaveRAM::address;
            asm volatile("ldmia %0!,{r0-r3}\n"
                         "stmia %1!,{r0-r3}"
                         : "+&l"(p), "+l"(dst) :: "r0","r1","r2","r3","memory");
            if (&cursor==&t.bed) {
                port<0x70>.writeRaw(0);
                dst=WaveRAM::address;
                asm volatile("ldmia %0!,{r0-r3}\n"
                             "stmia %1!,{r0-r3}"
                             : "+&l"(p), "+l"(dst) :: "r0","r1","r2","r3","memory");
                port<0x70>.writeRaw(0xa0);
            } else port<0x70>.writeRaw(0x80);
            port<0x72>.writeRaw(word&0xe000);
            port<0x74>.writeRaw(0x8000|period);
            break;
        }
        case 6:
            port<0x72>.writeRaw(0);
            break;
        case 7:
            port<0x72>.writeRaw(word);
            port<0x74>.writeRaw(period);
            break;
        }
        entry=*++next;
    } while (!(entry>>11));
    cursor={next,entry>>11};
}

// Use cartridge prefetch for the effect dispatcher as for phrase().
#ifndef SHOP_CARTRIDGE
GBA_COLD_CODE
#endif
__attribute__((noinline,long_call)) void effects(unsigned event, unsigned cmd) {
    const unsigned owner=(cmd>>18)&3;
    const unsigned gain=(cmd>>20)&255;
    if (t.delay && !--t.delay && !event && !voice[0].priority)
        play(echo,3,0,0x44);
    if (t.pass) {
        --t.pass;
        if (t.pass==1) {
            voice[0].left=1;
            voice[0].right=8;
        }
    }
    switch (event) {
    case 2: play(rail,4,owner,gain); break;
    case 4:
        static_assert(subgun_close-shot_out==15);
        play(shot_out+(cmd>>28),6,owner,gain);
        break;
    case 5: play(rifle,5,owner,gain); break;
    case 6:
        play(flyby,5,owner,t.mode==audio::Menu ? 0x81 : gain);
        if (t.mode==audio::Menu) t.pass=4;
        break;
    case 7: case 8:
        play(event==7 ? halt : hurry,4,owner,gain);
        ++radioInfo[5];
        break;
    case 3: case 9: case 10: case 11:
        play(event==3 ? shot : event==9 ? rifle : event==10 ? scatter : subgun,6,owner,gain);
        t.delay=cmd&32 ? 19 : 0;
        ++radioInfo[4];
        break;
    }
}

// Mode changes reset the hardware. A loop only rewinds the score.
GBA_COLD_CODE __attribute__((long_call)) void activate(unsigned mode) {
    if (t.mode!=mode) {
        stop();
        port<0x84>.writeRaw(0);
        port<0x84>.writeRaw(0x80);
        port<0x82>.writeRaw(0x9a0d);
        port<0x60>.writeRaw(0);
        t.delay=t.pass=0;
        t.mix=mode==audio::Menu ? 0x88 : mode==audio::Caught ? 0x55 : 0;
        t.mode=mode;
        t.frame=0;
        radioInfo[6]=0;
        t.length=mode==audio::Menu ? menuLength : mode==audio::Caught ? caughtLength : radioLength;
        t.bed={l01,unsigned(*l01)>>11};
        t.bedBass=0;
        t.restoreWave=false;
        port<0x80>.writeRaw(t.mix ? 0xff00|(t.mix-0x11) : 0xff00);
        radioInfo[0]=t.mix;
        if (mode==audio::Silent) return;
    }
    const auto* first=mode==audio::Menu ? menu : mode==audio::Caught ? bank::caught : radio;
    t.score={first,unsigned(*first)>>11};
    ++radioInfo[7];
}

// The room and station share the PSG. Clear held oscillators when handing
// it over, without touching either PCM voice or the station's playhead.
// Weapons stay on their independently routed PCM channel.
GBA_COLD_CODE __attribute__((long_call)) void fade(unsigned target) {
    auto step=[](int a,int b) { return a+(a<b)-(a>b); };
    // Bring both ears down to 1/8 before disconnecting them together.
    if (!target && t.mix!=0x11) target=0x11;
    const unsigned mix=16*step(t.mix>>4,target>>4)+step(t.mix&15,target&15);
    if (!mix || !t.mix) {
        port<0x62>.writeRaw(0);
        port<0x68>.writeRaw(0);
        port<0x70>.writeRaw(0);
        port<0x72>.writeRaw(0);
        port<0x78>.writeRaw(0);
    }
    if (!mix) {
        t.restoreWave=true;
        if (t.bedBass&0xf000) {
            port<0x62>.writeRaw(t.bedBass);
            port<0x64>.writeRaw(0x8000|((t.bedBass>>16)&2047));
        }
    }
    // End the room sample on the next refill when the radio takes over.
    if (mix && !t.mix) {
        for (auto& v: voice) if (v.owner==5 && v.pos) v.end=v.pos+7;
    }
    t.mix=mix;
    port<0x80>.writeRaw(mix ? 0xff00 | (mix-0x11) : 0xff00);
    radioInfo[0]=t.mix;
}

GBA_COLD_CODE __attribute__((long_call)) void room() {
    if (t.bed.next==l01+sizeof(l01)/sizeof(*l01)-1) t.bed.next=l01;
    phrase(t.bed,0);
}

__attribute__((always_inline)) inline void advanceBed() {
    // The compiler reserves one command per room update. Most oscillator
    // updates only bend the current wave. Skip the multi-command decoder
    // when the radio has not interrupted the patch.
    const unsigned word=commands[*t.bed.next & 2047];
    if ((word>>27)==7 && !t.restoreWave) {
        port<0x72>.writeRaw(word);
        port<0x74>.writeRaw((word>>16)&2047);
        ++t.bed.next;
        t.bed.wait=*t.bed.next>>11;
    } else room();
}

// The release stepper measures tick entry to return, including any
// calls. Keep radioInfo slots 1 and 2 reserved for the capture ABI.
IWRAM_CODE void tick() {
    const unsigned cmd=radioCommand;
    const unsigned mode=cmd&audio::MusicMask;
    if (t.mode!=mode || (!t.frame && mode!=audio::Silent)) activate(mode);
    if (mode==audio::Silent) return;
    unsigned frame=t.frame;
    if (mode==audio::WorldMusic && !(frame&3)) {
        const unsigned target=((cmd>>8)&0xf0)|(cmd&15);
        if (t.mix!=target) fade(target);
    }
    if (!t.mix) {
        if (!t.bed.wait) advanceBed();
        --t.bed.wait;
    }
    // The station keeps playing even when the listener walks away.
    const unsigned event=cmd!=t.last ? (cmd>>8)&15 : 0;
    if (!t.score.wait) phrase(t.score,event);
    --t.score.wait;
    radioInfo[6]=frame;
    t.frame=frame+1==t.length ? 0 : frame+1;
    if (event==1) play(walk1+(cmd>>28),1,cmd>>18&3,cmd>>20&255);
    else if (event || t.delay || t.pass) effects(event,cmd);
    else if (cmd!=t.last && activeOwner && mode!=audio::Menu) {
        const unsigned selected=cmd>>28;
        auto& v=voice[voice[0].owner!=selected];
        if (v.owner==selected) {
            v.left=cmd>>24&15;
            v.right=cmd>>20&15;
        }
    }
    t.last=cmd;
}
}
#endif
