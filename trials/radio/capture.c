// Read actual emulator channels and frames. Input durations are refreshes.
#include <mgba/core/core.h>
#include <mgba/core/blip_buf.h>
#include <stdio.h>
#include <stdlib.h>

#include <mgba/internal/arm/arm.h>
#include <mgba/internal/gba/gba.h>
#include <mgba/core/timing.h>

// Count elapsed emulated cycles, including stalls. The libgba dispatcher
// switches to SYS for the callback and back to IRQ for BIOS return.
static unsigned refill, tick, cueBegin, cueEnd, voice;
static unsigned secondVoice;
static int depth(const struct GBAAudioFIFO* fifo) {
    return ((fifo->fifoWrite-fifo->fifoRead+8)%8)*4+fifo->internalRemaining;
}
static unsigned irqStart, isAudio, tickStart, tickEnd, cueStart;
static void stepFrame(struct mCore* c) {
    struct ARMCore* cpu=c->cpu;
    unsigned frame=c->frameCounter(c);
    unsigned irqs=0, longest=0, total=0, update=0, cue=0;
    do {
        unsigned pc=cpu->gprs[ARM_PC]-(cpu->executionMode==MODE_THUMB ? 2 : 4);
        int bios=cpu->privilegeMode==MODE_IRQ && pc<0x4000;
        unsigned now=mTimingCurrentTime(c->timing);
        if (bios && !irqStart) irqStart=now;
        if (pc==refill) {
            isAudio=1;
            struct GBA* gba=c->board;
            if (secondVoice) {
                printf("FIFO %u %d %u %d %u\n",frame,
                       depth(&gba->audio.chA),!!c->busRead32(c,voice),
                       depth(&gba->audio.chB),!!c->busRead32(c,secondVoice));
            } else {
                printf("FIFO %u %d %u\n",frame,depth(&gba->audio.chB),!!c->busRead32(c,voice));
            }
        }
        if (pc==tick) {
            tickEnd=cpu->gprs[ARM_LR]&~1u;
            tickStart=now;
        }
        if (tickEnd && pc==tickEnd) {
            update=now-tickStart;
            tickEnd=0;
        }
        if (pc==cueBegin) cueStart=now;
        if (pc==cueEnd && cueStart) {
            cue=now-cueStart;
            cueStart=0;
        }
        c->step(c);
        if (bios && cpu->privilegeMode!=MODE_IRQ) {
            if (isAudio) {
                unsigned cost=mTimingCurrentTime(c->timing)-irqStart;
                total+=cost;
                if (cost>longest) longest=cost;
                irqs++;
            }
            isAudio=irqStart=0;
        }
    } while(c->frameCounter(c)==frame);
    printf("COST %u %u %u %u %u %u\n",frame,irqs,longest,total,update,cue);
}

static color_t pixels[160*240];
static short pcm[8192];

int main(int argc, char **argv) {
    if (argc!=6 && argc!=11 && argc!=12) return 1;
    if (argc>=11) {
        refill=strtoul(argv[6],0,16);
        tick=strtoul(argv[7],0,16);
        cueBegin=strtoul(argv[8],0,16);
        cueEnd=strtoul(argv[9],0,16);
        voice=strtoul(argv[10],0,16);
        if (argc==12) {
            secondVoice=strtoul(argv[11],0,16);
            if (!secondVoice) return 5;
        }
        if (!(refill && tick && cueBegin && cueEnd && voice)) return 5;
    }
    const unsigned info=strtoul(argv[2],0,16), cmd=strtoul(argv[3],0,16);
    FILE *audio=fopen(argv[4],"wb"), *video=fopen(argv[5],"wb");
    struct mCore* c=mCoreFind(argv[1]);
    if (!c || !audio || !video || !c->init(c)) return 2;
    mCoreInitConfig(c, "pearl");
    c->setVideoBuffer(c,pixels,240);
    c->setAudioBufferSize(c,4096);
    if (!mCoreLoadFile(c,argv[1])) return 3;
    c->reset(c);
    for (int i=0;i<2;i++) blip_set_rates(c->getAudioChannel(c,i),16777216,32768);
    int frame=0,keys,count;
    while (scanf("%d %d",&keys,&count)==2) {
        c->setKeys(c,keys);
        for (int i=0;i<count;i++,frame++) {
            if (refill) stepFrame(c);
            else c->runFrame(c);
            int n=blip_read_samples(c->getAudioChannel(c,0),pcm,4096,1);
            int m=blip_read_samples(c->getAudioChannel(c,1),pcm+1,4096,1);
            if (m!=n) return 4;
            fwrite(pcm,4,n,audio);
            if (!(frame&1)) fwrite(pixels,sizeof(pixels),1,video);
            printf("%d %d %u",frame,keys,c->busRead32(c,cmd));
            for (int j=0;j<8;j++) printf(" %u",c->busRead16(c,info+2*j));
            printf("\n");
        }
    }
    c->unloadROM(c);
    mCoreConfigDeinit(&c->config);
    c->deinit(c);
    fclose(audio);
    fclose(video);
    return 0;
}
