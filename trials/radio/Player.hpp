#pragma once
#include "system/GBA.hpp"
#include "system/Optimize.hpp"
#include "bank.hpp"

// One aligned command per simulation. Only VBlank owns musical time.
extern "C" {
EWRAM_BSS volatile uint32_t radioCommand;
EWRAM_BSS volatile uint16_t radioInfo[8];
}
namespace pearl {
using namespace bank;
template<unsigned offset>
inline constexpr reg::Register<tonc::RegisterSpec<0x04000000 + offset>> port{};
constexpr reg::Register<tonc::RegisterSpec<0x040000a4, reg::write_only, uint32_t>> fifo{};
constexpr unsigned divider = 2926;
static_assert(divider*96 == 280896);

struct Voice {
    const uint32_t* pos;
    const uint32_t* end;
    unsigned priority;
};
Voice voice;

IWRAM_CODE void stop() {
    GBA::timer0Control.writeRaw(0);
    GBA::timer1Control.writeRaw(0);
    port<0x82>.writeRaw(0x8001);
    GBA::irqFlags.ack(1u<<4);
    voice.priority = 0;
}

// 24 samples per IRQ. Keep a 4-sample cushion. Never read past a hit.
IWRAM_CODE __attribute__((target("arm"))) void refill() {
    const uint32_t* p = voice.pos;
    if (!p) {
        stop();
        return;
    }
    fifo.writeRaw(p[0]);
    fifo.writeRaw(p[1]);
    fifo.writeRaw(p[2]);
    fifo.writeRaw(p[3]);
    fifo.writeRaw(p[4]);
    // Each sample is 48*N or 96*N bytes. After priming 28, the last batch has 20.
    if (p+5 == voice.end) {
        voice.pos = nullptr;
    } else {
        fifo.writeRaw(p[5]);
        voice.pos = p+6;
    }
}

IWRAM_CODE void play(unsigned id, unsigned priority) {
    if (priority < voice.priority) return;
    if (voice.priority) stop();
    const auto* p = pcm+offset[id];
    voice = {p+7, p+size[id], priority};
    port<0x82>.writeRaw(0xb001);
    for (int i=0; i<7; ++i) fifo.writeRaw(p[i]);
    GBA::timer0Data.writeRaw(uint16_t(id<=rim ? -2*divider : -divider));
    GBA::timer1Data.writeRaw(uint16_t(-24));
    GBA::timer1Control.writeRaw(0xc4);
    GBA::timer0Control.writeRaw(0x80);
    ++radioInfo[3];
}

struct Transport {
    unsigned time;
    uint32_t last;
    uint8_t mix, row, pitch, age;
    bool bright, active;
};
Transport t;

inline void shape(const uint16_t* p) {
    port<0x70>.writeRaw(0x40);
    port<0x90>.writeRaw(p[0]); port<0x92>.writeRaw(p[1]);
    port<0x94>.writeRaw(p[2]); port<0x96>.writeRaw(p[3]);
    port<0x98>.writeRaw(p[4]); port<0x9a>.writeRaw(p[5]);
    port<0x9c>.writeRaw(p[6]); port<0x9e>.writeRaw(p[7]);
    port<0x70>.writeRaw(0x80);
}
inline void bass(unsigned note, unsigned volume) {
    port<0x72>.writeRaw(volume<<13);
    port<0x74>.writeRaw(0x8000 | wave[note]);
}
inline void first(unsigned period, unsigned env) {
    port<0x62>.writeRaw(env);
    port<0x64>.writeRaw(0x8000 | period);
}
inline void second(unsigned period, unsigned env) {
    port<0x68>.writeRaw(env);
    port<0x6c>.writeRaw(0x8000 | period);
}
inline void hiss(unsigned freq, unsigned env) {
    port<0x78>.writeRaw(env);
    port<0x7c>.writeRaw(0x8000 | freq);
}

#ifdef PEARL_VOX
#include "vox/Parts.hpp"
#endif

// The two low oscillators drift apart, then lock again under the distant lead.
GBA_OPTIMIZE("Os") void ambience(unsigned clock, unsigned mix) {
    const unsigned phase = clock & 511;
    if (!(phase&127)) {
        const unsigned n = phase==128 ? 34 : phase==384 ? 33 : 26;
        bass(n, mix>5 ? 3 : 2);
        if (mix<3) first(pulse[38],0x2080);
        second(pulse[38]+5,mix<6 ? 0x2080 : 0x1080);
    }
    port<0x74>.writeRaw(wave[phase<128 || (phase>=256 && phase<384) ? 26 :
                            phase<256 ? 34 : 33]+(drift[(clock>>2)&63]>>2));
    port<0x6c>.writeRaw(pulse[38]+6+(drift[(clock>>1)&63]>>1));
    if (mix<3 && !(phase&63)) {
        if (phase==64 || phase==320) first(pulse[phase==64 ? 63 : 69],0x2500);
        else first(pulse[38],0x2080);
    }
    if (mix<4 && (phase==8 || phase==262)) play(swell,2);
    if (phase==176 && mix<6) play(chime,2);
    if (phase==402) hiss(0x67,0x1600);
}

GBA_COLD_CODE GBA_OPTIMIZE("Os") void phrase(unsigned clock, unsigned mix) {
    const Row& r = song[t.row++];
#ifdef PEARL_VOX
    // Bars 3–8 of the first cycle introduce the singer. The second
    // half repeats the hook from its first line with a complete final line.
    if (mix>=12 && ((t.row-1u)&255)>=32) {
        chorus(r,clock);
        return;
    }
    if (singer.solo) {
        singer.solo=false;
        shape(t.bright ? round : hollow);
        bass(t.bright ? 38 : 26,2);
        first(0,0);
    }
#endif
    if (r.lead) {
        t.pitch = r.lead&127;
        t.age=0;
        const unsigned level = (mix+1)/2 + ((r.flags&8)!=0);
        first(pulse[t.pitch-((r.lead>>7)*2)], (level<<12)|0x43);
    }
    if (mix>=8) {
        if (r.pick) second(pulse[r.pick], ((mix/3)<<12)|0x01);
        if (r.bass) bass(r.bass, mix<12 ? 2 : 1);
        if (mix>=10 && (r.flags&4)) hiss(0x14, (clock&16) ? 0x3100 : 0x1100);
        const unsigned drum = r.flags&3;
        if (mix>=12 && drum) play(drum, 3);
    }
}
GBA_COLD_CODE void ornament(unsigned clock) {
    if (t.pitch) {
        ++t.age;
        if (t.age==3 || t.age>9)
            port<0x64>.writeRaw(pulse[t.pitch]+(t.age>9 ? drift[(clock*6)&63]>>3 : 0));
    }
}

GBA_COLD_CODE void activate(unsigned cmd) {
    if (cmd&0x80) {
        if (t.active) {
            port<0x80>.writeRaw(0);
            if (voice.priority) stop();
            t.active=false;
        }
        return;
    }
    if (!t.active) {
        t = {};
#ifdef PEARL_VOX
        singer = {};
#endif
        t.active=true;
        port<0x84>.writeRaw(0x80);
        port<0x82>.writeRaw(0x8001);
        port<0x60>.writeRaw(0);
        port<0x80>.writeRaw(0xff77);
        shape(hollow);
    }
}

GBA_COLD_CODE void mixRow(unsigned cmd) {
    const unsigned target = cmd&15;
    if (t.mix<target) ++t.mix;
    if (t.mix>target) --t.mix;
    if (t.mix==3 && !t.pitch) t.row=0;
    if ((t.mix>=8)!=t.bright) {
        t.bright=!t.bright;
        shape(t.bright ? round : hollow);
        if (t.bright) {
            second(0,0);
            bass(38,2);
        } else {
            second(pulse[38],0x1080);
            bass(26,3);
        }
    }
    if (t.mix<3 && t.pitch) {
        t.pitch=0;
        first(pulse[38],0x2080);
    }
    radioInfo[0]=t.mix;
}

#ifdef PEARL_VOX
GBA_COLD_CODE void dispatch(unsigned event, unsigned cmd) {
    if (singer.delay && !--singer.delay && !voice.priority) play(echo,3);
    if (singer.pass && voice.priority==5)
        port<0x82>.writeRaw(--singer.pass ? 0x3001 : 0x1001);
    if (event) effects(event,cmd);
}
#else
GBA_COLD_CODE void dispatch(unsigned event, unsigned) {
    switch (event) {
    case 1: // Shoe
        if (t.mix<9 && !voice.priority) play(boot,1);
        else if (t.mix<9) hiss(0x55,0x1100);
        break;
    case 2: play(rail,4); hiss(0x42,0x4100); break;
    case 3: play(shot,6); hiss(0x36,0xc200); ++radioInfo[4]; break;
    case 4: play(rim,4); hiss(0x2b,0x5100); break;
    case 5: play(rail,5); hiss(0x53,0x9200); break;
    case 6: play(shot,5); hiss(0x64,0x6200); break;
    }
}
#endif

// Keep the common path short. Infrequent row and effect work runs from EWRAM.
IWRAM_CODE GBA_OPTIMIZE("Os") void update() {
    const unsigned cmd = radioCommand;
    if (!t.active || (cmd&128)) {
        activate(cmd);
        if (cmd&128) return;
    }
    const unsigned clock=t.time++;
    if (!(clock&7) && t.mix!=(cmd&15)) mixRow(cmd);
#if defined(PEARL_VOX) && !defined(PEARL_SPEECH)
    // A guard temporarily owns the wavetable. Leave its frequency alone.
    if (t.mix<8 && !singer.left) ambience(clock,t.mix);
#else
    if (t.mix<8) ambience(clock,t.mix);
#endif
    if (t.mix>=3) {
        if (!(clock&7)) phrase(clock,t.mix);
        if (t.pitch) ornament(clock);
    }

    const unsigned event=cmd!=t.last ? (cmd>>8)&255 : 0;
    t.last=cmd;
#ifdef PEARL_VOX
    if (event || singer.delay || singer.pass) dispatch(event,cmd);
#ifdef PEARL_SPEECH
    if (!(clock&1) && singer.solo) chant(clock);
#else
    if (!(clock&1) && (singer.solo || singer.left)) chant(clock);
#endif
#else
    if (event) dispatch(event,cmd);
#endif
}

IWRAM_CODE void tick() {
    GBA::timer3Control.writeRaw(0x80);
    const auto start=GBA::timer3Data.read();
    update();
    const uint16_t cycles=GBA::timer3Data.read()-start;
    radioInfo[1]=cycles;
    if (cycles>radioInfo[2]) radioInfo[2]=cycles;
}
}
