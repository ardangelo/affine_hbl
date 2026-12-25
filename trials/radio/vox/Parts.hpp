// Included inside pearl, after the hardware writers.
struct Singer {
    unsigned wave, delay;
#ifndef PEARL_SPEECH
    unsigned shout, left;
#endif
    bool solo;
    uint8_t pass;
};
Singer singer;

GBA_COLD_CODE GBA_OPTIMIZE("Os") void sing(unsigned index) {
    const unsigned current=unit[index], note=tone[index];
    if (!current) {
        port<0x72>.writeRaw(0);
        if (note) {
            constexpr uint8_t color[]={0,0x41,0x23,0x31,0x12,0x44,0x32,0x34};
            hiss(color[note],note==1 ? 0x3100 : 0x6100);
        }
    } else {
        const bool change=current!=singer.wave;
        if (change) shape(vowel+8*(current-1));
        port<0x72>.writeRaw(note&0x6000);
        port<0x74>.writeRaw((note&2047)|(change ? 0x8000 : 0));
    }
    singer.wave=current;
}

GBA_COLD_CODE GBA_OPTIMIZE("Os") void effects(unsigned event, unsigned cmd) {
    switch (event) {
    case 1:
        if (t.mix<9 && !voice.priority) play(cmd&16 ? heel : boot,1);
        else if (t.mix<9) hiss(0x55,0x1100);
        break;
    case 2: play(rail,4); hiss(0x42,0x4100); break;
    case 4: play(rim,4); hiss(0x2b,0x5100); break;
    case 5: singer.pass=0; play(rifle,5); hiss(0x13,0x8100); break;
    case 6:
        play(flyby,5);
        if (voice.priority==5) {
            singer.pass=3;
            port<0x82>.writeRaw(0x2001); // Enter on the left.
        }
        hiss(0x22,0x8100);
        break;
    case 7: case 8:
#ifdef PEARL_SPEECH
        if (voice.priority<4) {
            play(event==7 ? halt : hurry,4);
            ++radioInfo[5];
        }
#else
        if (t.mix<3) {
            singer.shout=event==7 ? halt : hurry;
            singer.left=16;
            singer.wave=0;
            ++radioInfo[5];
        }
#endif
        break;
    case 3: case 9: case 10:
        play(event==3 ? shot : event==9 ? rifle : scatter,6);
        hiss(event==3 ? 0x34 : event==9 ? 0x13 : 0x56, event==10 ? 0xa200 : 0x9100);
        singer.delay=cmd&32 ? 19 : 0;
        ++radioInfo[4];
        break;
    }
}

GBA_COLD_CODE GBA_OPTIMIZE("Os") void chant(unsigned clock) {
#ifndef PEARL_SPEECH
    if (singer.left) {
        sing(singer.shout++);
        if (!--singer.left) {
            shape(hollow);
            bass(26,2);
            singer.wave=0;
        }
    } else
#endif
    if (singer.solo) {
        sing((((t.row-1u)&127)*4)+((clock>>1)&3));
    }
}

GBA_COLD_CODE GBA_OPTIMIZE("Os") void chorus(const Row& r, unsigned clock) {
    if (!singer.solo) {
        singer.solo=true;
        singer.wave=0;
        t.pitch=0;
        first(0,0);
        second(0,0);
    }
    if (r.bass) first(pulse[r.bass],0x5583);
    if (r.pick) second(pulse[r.pick],0x3200);
    if (r.flags&4) hiss(0x14,(clock&16) ? 0x2100 : 0x1100);
    if (r.flags&3) play(r.flags&3,3);
}
