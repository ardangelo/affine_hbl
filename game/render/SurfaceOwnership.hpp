// Spectrum resolves two 2-pixel openings for each 4-pixel colour ray.
// An inner half always faces the centre of the screen. First correct
// case and wall boundaries in the packed page. Then transfer corners,
// keeping the winning half's colour, portal record and runner together.
//
// The three ARM routines below live in the resident text of Turn.iwram.
// Reloading them with the optional overlays costs cycles on every move.
// Adjacent halves occupy consecutive eight-byte rows of the same OBJ
// tile. The common colour sample is immutable throughout the edge pass.
struct StripeOffsets {
    uint16_t byte[4][80]{};
    constexpr StripeOffsets() {
        for (int strip=0;strip<4;++strip)
            for (int y=0;y<80;++y)
                byte[strip][y]=4*bandOffset(y,lowerOffset(strip*32))+(y&7);
    }
};
constexpr StripeOffsets offsets{};
struct HalfStripe {
    uint8_t* data;
    const uint16_t* address;
    __attribute__((always_inline)) void fill(int a,int b,unsigned ink) const {
        while (a<b) data[address[a++]]=ink;
    }
};

// Front-to-back order ensures that every receding lip exposes the
// rear fixture only down to its own independently clipped foot.
#ifdef SYS_GBA
__attribute__((noinline,target("arm"))) GBA_OPTIMIZE("Os")
#endif
static void splitCases(Column& c,uint32_t* dst) {
    const auto* ink=c.data();
    const auto* address=offsets.byte[c.column>>5];
    const auto* edge=c.profile;
    for (int k=0;k<c.split;++k,++edge) {
        const int a=edge->top,b=edge->bottom;
        for (int j=0;j<2;++j) {
            HalfStripe stripe{reinterpret_cast<uint8_t*>(dst+2*(j^(c.position<0))),address};
            const int lo=j ? edge->outer : edge->inner;
            const int hi=j ? edge->footOut : edge->footIn;
            if (lo<a) stripe.fill(lo,limit(a,hi),ink[a]);
            if (lo>a) stripe.fill(a,limit(b,lo),0);
            if (hi<b) stripe.fill(hi,limit(b,j ? edge->clipOut : edge->clipIn),0);
            if (hi>b) stripe.fill(b<lo ? lo : b,hi,ink[b-1]);
        }
    }
}

// Re-evaluate only the two boundaries of the winning wall. Both
// half-stripes share a reciprocal slope and may have different clips.
#ifdef SYS_GBA
__attribute__((noinline,target("arm"))) GBA_OPTIMIZE("Os")
#endif
static void splitWall(Column& c,uint32_t* dst,int slope,int first,int end,int deck) {
    const auto& v=c.eye;
    const int px=__builtin_abs(c.position);
    const int centre=px*slope+128;
    const int inner=(centre-slope)>>8,outer=(centre+slope)>>8;
    const int side=c.position<0;
    const auto* address=offsets.byte[c.column>>5];
    HalfStripe in{reinterpret_cast<uint8_t*>(dst+2*side),address};
    HalfStripe out{reinterpret_cast<uint8_t*>(dst+2*(side^1)),address};
    const auto* ink=c.data();
    const int clipIn=c.split ? c.limitY[0] : c.bottom;
    const int clipOut=c.split ? c.limitY[1] : c.bottom;
    // The ceiling can only recede on the inner side of the ray.
    // The deck can also be clipped by a fixture or a crossing landing.
    if (slope && first<end && v.y<=v.roof) {
        const int near=c.projectY(v.roof,inner);
        const int far=c.projectY(v.roof,outer);
        if (near>first) in.fill(first,limit(near,clipIn),0);
        if (far<first) out.fill(far,limit(first,clipOut),ink[first]);
    }
    // A wall may stop on two different treads. Its colour sample
    // supplies the wall extension, never a replacement for stair ink.
    if (c.step.first>=0) {
        const int a=c.step.first;
        if (a>end && end>first) out.fill(end,limit(a,clipOut),ink[end-1]);
        if (c.step.color>=0) out.fill(a,limit(clipOut,c.step.last),c.step.color);
        else {
            int i=a,hi=c.step.last;
            while (i<hi && (i&3)) { out.data[address[i]]=c.step.ink[i]; ++i; }
            for (;i+4<=hi;i+=4)
                __builtin_memcpy(__builtin_assume_aligned(out.data+address[i],4),
                                 __builtin_assume_aligned(c.step.ink+i,4),4);
            while (i<hi) { out.data[address[i]]=c.step.ink[i]; ++i; }
        }
        return;
    }
    const int plane=end==limit(deck,c.bottom) ? v.deck : v.apron;
    int a=slope ? c.projectY(plane,inner) : deck;
    int b=slope ? c.projectY(plane,outer) : deck;
    a=limit(clipIn,a);
    b=limit(clipOut,b);
    if (a<end) in.fill(a,limit(end,clipIn),0);
    if (a>end) in.fill(end,a,ink[end-1]);
    if (b<end) out.fill(b,limit(end,clipOut),0);
    if (b>end) out.fill(end,b,ink[end-1]);
}

// At a change of visible face the nearer silhouette owns the edge.
// Move only the two-pixel half that lies across that edge. Both its
// packed scenery and its complete actor opening follow the same ray.
#ifdef SYS_GBA
__attribute__((noinline,target("arm"))) GBA_OPTIMIZE("Os")
#endif
static void corner(ObjFrame& page,int i,unsigned left,unsigned right) {
    // Midpoints are 2*i-2 and 2*i+2. The intervening centres belong
    // to different owners unless the crossing is outside both of them.
    const int k=left<right ? endpoints[left&255].hi : endpoints[right&255].lo;
    if (k==2*i+2 || k==2*i-1) {
        const int x=i-(k<2*i),other=i-(x==i);
        auto* dst=page.words+columnOffset(x);
        const auto* src=page.words+columnOffset(other);
        const int dl=lowerOffset(x),sl=lowerOffset(other);
        for (int j=0;j<64;j+=16) {
            dst[j]=src[j];
            dst[j+1]=src[j+1];
            dst[960+j]=src[960+j];
            dst[961+j]=src[961+j];
        }
        dst[dl]=src[sl];
        dst[dl+1]=src[sl+1];
        dst[dl+16]=src[sl+16];
        dst[dl+17]=src[sl+17];
        auto* h=page.portal.words+x*stride;
        const auto* from=page.portal.words+other*stride;
        h[0]=from[0];
        if (h[0]>>16) {
            for (int j=1;j<=limit(stride-1,h[0]>>16);++j) h[j]=from[j];
            if ((h[0]>>16)>=stride) sight[x]=sight[other];
        }
        runner[x]=runner[other];
#ifdef STAGE_CAMERA
        for (int y=0;y<80;++y) {
            audit::owner[y][x]=audit::owner[y][other];
            audit::distance[y][x]=audit::distance[y][other];
        }
#endif
    }
}
