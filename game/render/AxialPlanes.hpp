// Spectrum on GBA only. Match PlaneProjection for cardinal headings.
// The Thumb driver splits rows into runs and computes the admissible
// page bounds. ARM writes one run bottom-up, fusing projection and
// lighting with page selection. The turn overlay only needs the suffix
// of IWRAM6 that contains this kernel when the camera is on axis.
// The axial overlay fuses planes and nearFloor for cardinal headings.
// Each run has one height and one atlas origin. Descending from the
// nearest row keeps the two map choices tied to the same world point.
struct AxisRows {
    int16_t* frame;
    MapDepthLine* depth;
    LayerLighting* lights;
    const uint16_t* inv;
    int height,focal;
    int slope,bias,move,base,minimum;
    unsigned middle,close;
    const uint8_t* shade;
    const AffineRegisters* cut;
    int centre,vertical,wide;
    const AffineRegisters* end;
    int floorOrigin,span;
    int fine,contactOrigin;
    int wideOffset,wideBase,fineOffset;
};
static_assert(alignof(LightingLine)==4 && offsetof(LightingLine,back)==2 &&
              offsetof(AffineRegisters,bg3Pa)==16 && sizeof(MapDepthLine)==8);
static_assert(sizeof(AxisRows)==104 && offsetof(AxisRows,slope)==24 &&
    offsetof(AxisRows,middle)==44 && offsetof(AxisRows,cut)==56 &&
    offsetof(AxisRows,end)==72 && offsetof(AxisRows,fine)==84 &&
    offsetof(AxisRows,wideOffset)==92);
__attribute__((section(".iwram6.grades"),noinline))
static void axialRows(const AxisRows& input) {
    // Descending rows. Keep all three page pointers, the reciprocal
    // cursor and both projection scales live for the whole span.
    asm volatile(
        "ldmia %[p],{r1-r6}\n"
        "1:\n"
        "ldrh r7,[r4],#-2\n"
        "cmp r7,#1\n"
        "moveq r7,#65536\n"
        "mul r8,r7,r5\n"
        "add r8,r8,#128\n"
        "mov r7,r8,asr #8\n"
        "movlo r7,#131072\n"
        "cmp r7,#131072\n"
        "movgt r7,#131072\n"
        "mul r8,r7,r6\n"
        "mov r8,r8,asr #8\n"
        "mov r9,r8,lsl #8\n"
        // The lighting cursor selects a halfword. Its low bit pair
        // also selects the matching depth word for the second deck.
        "tst r3,#2\n"
        "mov r10,#0\n"
        "stmeqdb r2!,{r9,r10}\n"
        "strne r9,[r2,#-4]\n"
        "subne r2,r2,#8\n"
        // r7 holds stride, r8 holds distance. Compose the same light key as planes.
        "add r9,r8,#64\n"
        "cmp r9,#8192\n"
        "movhs r9,#8192\n"
        "add r10,%[p],#44\n"
        "ldmia r10,{r10-r12}\n"
        "ldrb r9,[r12,r9,lsr #7]\n"
        "cmp r7,#5888\n"
        "movlt r10,r11\n"
        "cmp r7,#8192\n"
        "bicge r10,r10,#12\n"
        "orr r9,r10,r9,lsl #8\n"
        "tst r3,#2\n"
        "streq r9,[r3],#-4\n"
        "strneh r9,[r3],#-4\n"
        // r9 is the screen step, r10 is the world coordinate that varies with depth.
        "add r10,%[p],#24\n"
        "ldmia r10,{r9-r12,lr}\n"
        "mla r9,r7,r9,r10\n"
        "mla r10,r8,r11,r12\n"
        "mov r9,r9,asr #11\n"
        "mov r10,r10,asr #3\n"
        "cmp r10,lr\n"
        "movlt r10,lr\n"
        // A row must fit the 2x map before the 4x contact map is eligible.
        "add r8,%[p],#56\n"
        "ldmia r8,{r8,r11,r12,lr}\n"
        "cmp r1,r8\n"
        "cmphs lr,r7\n"
        "blo 3f\n"
        "ldr r8,[%[p],#76]\n"
        "ldr lr,[%[p],#80]\n"
        "sub r8,r10,r8\n"
        "cmp r8,lr\n"
        "bhs 3f\n"
        "ldr lr,[%[p],#84]\n"
        "cmp r7,lr\n"
        "bgt 2f\n"
        "ldr lr,[%[p],#88]\n"
        "sub lr,r10,lr\n"
        "cmp lr,#4096\n"
        "bhs 2f\n"
        "ldr r11,[%[p],#100]\n"
        "mov r12,#1\n"
        "mov r9,r9,lsl #2\n"
        "mov r10,lr,lsl #2\n"
        "add r10,r10,#114688\n"
        "b 3f\n"
        "2:\n"
        "add lr,%[p],#92\n"
        "ldmia lr,{r11,lr}\n"
        "mov r9,r9,lsl #1\n"
        "add r10,lr,r8,lsl #1\n"
        // Centre the span and publish the front layer. Only one step is nonzero.
        "3:\n"
        "sub lr,r9,r9,lsl #4\n"
        "add r11,r11,lr,lsl #3\n"
        "cmp r12,#0\n"
        "mov r8,#0\n"
        "strneh r8,[r1]\n"
        "strneh r9,[r1,#4]\n"
        "strne r10,[r1,#8]\n"
        "strne r11,[r1,#12]\n"
        "streqh r9,[r1]\n"
        "streqh r8,[r1,#4]\n"
        "streq r11,[r1,#8]\n"
        "streq r10,[r1,#12]\n"
        "ldr lr,[%[p],#72]\n"
        "sub r1,r1,#32\n"
        "cmp r1,lr\n"
        "bhs 1b\n"
        : : [p] "r"(&input) : "r1","r2","r3","r4","r5","r6","r7","r8","r9","r10","r11","r12","lr","cc","memory");
}
// Limit the stride once per run. Endpoint distances are 120 and 119
// pixels. Invert the rounded signed texture step to recover the largest
// admissible stride, capped at the last value in lighting bank one.
__attribute__((section(".iwram6.grades")))
GBA_OPTIMIZE("O2") __attribute__((noinline))
static int allowance(int lo,int width,int sign) {
    int hi=width*256-1-lo;
    if (lo<0 || hi<0) return 0;
    if (sign<0) { int temp=lo;lo=hi;hi=temp; }
    return limit(5887,(limit(lo/120,hi/119)*2048+(sign>0 ? 1023 : 1031))/13);
}
// One coordinate moves with depth. The other coordinate stays centred
// and has to fit both ends of the screen. Reverse the left/right bounds
// when the ray step runs backwards.
__attribute__((section(".iwram6.grades"),target("thumb")))
GBA_OPTIMIZE("Os") __attribute__((noinline))
void axialPlanes(const View& v,RenderFrame& frame,LightingFrame& lights,MapDepthFrame& depth,ObjFrame& page,Paving& patch,LandingSplit* back) {
#include "PlaneAtlas.hpp"
    const int h=v.horizon,focal=v.focal;
    const bool across=v.sine!=0;
    const int dir=(across ? v.sine : v.cosine)>>12;
    const int sign=across ? -dir : dir;
    const int slope=sign*13;
    // A negative step rounds after texel() has truncated three bits.
    // Restore those bits in the bias before folding the shifts together.
    const int bias=1024+7*(sign<0);
    const int move=dir*13;
    const int fixedX=left+texel(v.x);
    constexpr int edge=320*256+192;
    const int minimum=across ? -0x40000000 : edge;
    int patchX=0,patchZ=0,detailX=0,detailZ=0;
    const int first=back && h>=0 ? h+1 : 0;
    bool detail=true;
    if (back) {
        const int last=back->edge+back->step*(159-first);
        // Match nearFloor: an absent back layer on the bottom row
        // has no contiguous bank-one run to refine.
        detail=back->right ? last<240*256-128 : last>=128;
    }
    for (int stop=160;stop>first;) {
        const bool ceiling=stop<=h;
        const bool raised=stop<=split;
        int start=back ? first : ceiling || h<0 ? 0 : h;
        if (!raised && split>start) start=split;
        const int height=ceiling ? planeTop-v.y : v.y-(raised ? apron : base);
        const int u=ceiling*65536+left;
        const int w=(ceiling ? roofOrigin : raised ? beyond : origin)+512;
        const int axisBase=across ? u*8+13*v.x : edge*8+13*w;
        const int centre=across ? edge+texel(w<0 ? 0 : w) : fixedX+ceiling*65536;
        constexpr unsigned far=16u|(InvalidLightingGroup<<16);
        const unsigned middle=far|(unsigned(2-ceiling)<<2);
        const unsigned close=far|(unsigned(1+ceiling)<<2);
        // Mirror around the horizon to walk the reciprocal table in
        // one direction. Zero marks the horizon and one encodes 65536.
        static constexpr int bound=384;
        static constexpr auto inverse=[] {
            struct Reciprocals { uint16_t r[2*bound+1]{}; } values;
            for (int i=1;i<=bound;++i) values.r[bound-i]=values.r[bound+i]=i==1 ? 1 : table.inverse(i);
            return values;
        }();
        const auto strideAt=[&](int y) {
            const int inv=inverse.r[bound+y-h];
            return inv ? limit(131072,(height*(inv==1 ? 65536 : inv)+128)>>8) : 131072;
        };
        if (stop==160 && !back) {
            const int lastStride=strideAt(159);
            const int lastD=(lastStride*focal)>>8;
            const int sweep=(axisBase+move*lastD)>>3;
            const int last=sweep<minimum ? minimum : sweep;
            patch=Paving(page,(across ? last : centre)>>8,(across ? centre : last)>>8,!across && ((lastStride*slope+bias)>>11)!=0);
        }
        patchX=patch.x; patchZ=patch.z; detailX=patch.detailX; detailZ=patch.detailZ;
        const int wide=!detail ? -1 : allowance(centre-(across ? patchZ : patchX),across ? 64 : 112,sign);
        const int fine=!detail ? -1 : allowance(centre-(across ? detailZ : detailX),28,sign);
        const int floorOrigin=across ? patchX : patchZ;
        const int contactOrigin=across ? detailX : detailZ;
        const int span=(across ? 112 : 64)*256;
        const int wideOffset=(across ? 64 : 288)*256+2*(centre-(across ? patchZ : patchX));
        const int fineOffset=192*256+4*(centre-(across ? detailZ : detailX));
        auto& a=frame.affine[stop-1];
        auto& l=lights.rows[stop-1];
        const AxisRows rows={back ? &a.bg3Pa : &a.bg2Pa,depth.rows+stop,back ? &l.back : &l.front,inverse.r+bound+stop-1-h,
                height,focal,
                slope,bias,move,axisBase,minimum,middle,close,planeShade.level,frame.affine+(detail && !ceiling ? 96 : 160),centre,across,wide,frame.affine+start,
                floorOrigin,span,fine,contactOrigin,wideOffset,(across ? 288 : 64)*256,fineOffset};
        axialRows(rows);
        if (start<96 || strideAt(start)>=5888) detail=false;
        stop=start;
    }
    if (back) {
        int e=back->edge+128;
        for (int y=first;y<160;++y,e+=back->step) {
            const unsigned cut=clamp(e>>8,241);
            const unsigned other=(cut<<8)|240;
            auto& w=frame.window[y];
            w.win0H=back->right ? other : cut;
            w.win1H=back->right ? cut : other;
            w.win0V=160;
            w.winIn=0x3438;
            if (w.win0H==240) lights.rows[y].front.group=InvalidLightingGroup;
            if (w.win1H==240) lights.rows[y].back={InvalidLightingGroup,0,0,0};
            frame.flags[y]=3;
        }
        return;
    }
    lights.rows[160]={{InvalidLightingGroup,0,0,0},{InvalidLightingGroup,0,0,0}};
    frame.affine[160]={};
    frame.window[160]={};
    frame.flags[160]=0;
}
