// Private to ElbowRaster. A Column owns the unpacked 80-row colour
// sample and projection state shared by walls, cases and stairs. Zero
// reveals the affine plane. Texture phases wrap unsigned in Q32.
// Compare logical column addresses in the editor even when two panels
// share their texels. Only resolve a byte offset when drawing a stripe.
using namespace generated::assets::walls;
#ifdef PRELIT_COLUMNS
// Store ramps in cartridge ROM only. Keep the same wrapped Q32 phase,
// sampling order and palette indices as the unpacked host renderer.
asm(".pushsection .rodata.prelit, \"a\"\n.balign 4\n.global prelit\nprelit:\n.incbin \"" PRELIT_COLUMNS "\"\n.popsection");
extern "C" const uint8_t prelit[];
constexpr int bankBytes=sizeof(facadeInk)+sizeof(hallInk);
constexpr auto* litCases=prelit+sizeof(light::ink)/16*8*bankBytes;
constexpr int caseBytes=sizeof(shopArtCases)+sizeof(caseInk)+sizeof(rackInk);
constexpr auto* shelves=litCases+sizeof(light::ink)/16*caseBytes;
constexpr int mipBytes=240*2;
constexpr auto* litPool=shelves+(sizeof(elevations)/sizeof(*elevations))*(sizeof(light::ink)/16*mipBytes);
template<int Shift>
__attribute__((always_inline)) inline void litRows(uint8_t* dst,const uint8_t* src,
                                                  unsigned v,unsigned dv,int count) {
    asm volatile(
        "rsb ip,%[n],#0\n"
        "and ip,ip,#3\n"
        "add ip,ip,ip,lsl #1\n"
        "add pc,pc,ip,lsl #2\n"
        "nop\n1:\n.rept 4\n"
        "ldrb ip,[%[src],%[v],lsr #%c[s]]\n"
        "add %[v],%[v],%[dv]\n"
        "strb ip,[%[dst]],#1\n"
        ".endr\nsubs %[n],%[n],#4\nbgt 1b"
        : [dst] "+&r"(dst), [v] "+&r"(v), [n] "+&r"(count)
        : [src] "r"(src), [dv] "r"(dv), [s] "i"(Shift) : "ip","cc","memory");
}
#endif
struct Tables {
    uint16_t scale[1537]{};
    constexpr Tables() {
        for (int i=4;i<=1536;++i) scale[i]=(131072+i/2)/i;
    }
    // scale[2*i] rounds to the same reciprocal. Only 1 exceeds a halfword.
#ifndef SHOP_LONGPLAY
    __attribute__((always_inline))
#endif
    constexpr int inverse(int i) const { return i==1 ? 65536 : scale[2*i]; }
};
#ifdef SHOP_LONGPLAY
// The affine units occupy both BG fetch slots on a split page.
// Publication restores the cached table if the last OBJ pass used it.
// Actors own it again only after all scenery projections are complete.
static_assert(sizeof(Tables)<=(FragmentWords-frames::scaleStart)*4);
const auto& table=*reinterpret_cast<const Tables*>(frames::scaleCache);
static_assert([] {
    constexpr Tables table{};
    constexpr unsigned scaleOffset=32768+133*64;
    for (unsigned i=0;i<1537;++i) {
        const auto* src=generated::assets::tiles+scaleOffset+2*i;
        if (table.scale[i]!=(src[0]|src[1]<<8)) return false;
    }
#else
constexpr Tables table{};
static_assert([] {
#endif
    if (table.inverse(0)!=0) return false;
    for (int i=1;i<=512;++i)
        if (table.inverse(i)!=(65536+i/2)/i) return false;
    return true;
}());
constexpr int limit(int a,int b) { return a<b ? a : b; }
inline int bound(int x) { return x<0 ? 0 : limit(x,80); }
__attribute__((always_inline)) inline int rayLength(int delta,int ray) {
    return ray ? (delta*table.inverse(__builtin_abs(ray))+128)>>8 : 65535;
}
struct Ray {
    int dx,dz;
    int xAt(int d) const { return (dx*d)>>8; }
    int zAt(int d) const { return (dz*d)>>8; }
};
// Unsigned Q32 phase wraps at the end of a whole column. Keep the
// row shift immediate in both the six- and seven-bit sampling kernels.
template<int Shift, int Nibble=-1>
__attribute__((always_inline)) inline void sampleRows(uint8_t* dst, const uint8_t* src,
                                                     unsigned v,unsigned dv,int count,const uint8_t* lut) {
#ifdef SYS_GBA
    // Limit the unroll to the available space in each overlay.
    constexpr int group=Shift==25 && Nibble>=0 ? 2 : 4;
    // Enter the unrolled group at its remainder. All samples, even a
    // single lintel texel, use the same phase lookup as the host loop.
    asm volatile(
        "rsb ip,%[count],#0\n"
        "and ip,ip,#%c[tail]\n"
        ".if %c[nibble] < 0\n"
        "add pc,pc,ip,lsl #4\n"
        ".else\n"
        "add ip,ip,ip,lsl #2\n"
        "add pc,pc,ip,lsl #2\n"
        ".endif\n"
        "nop\n"
        "1:\n"
        ".rept %c[group]\n"
        "ldrb ip,[%[src],%[v],lsr #%c[shift]]\n"
        ".if %c[nibble] == 0\n"
        "and ip,ip,#15\n"
        ".elseif %c[nibble] == 1\n"
        "mov ip,ip,lsr #4\n"
        ".endif\n"
        "ldrb ip,[%[lut],ip]\n"
        "add %[v],%[v],%[dv]\n"
        "strb ip,[%[dst]],#1\n"
        ".endr\n"
        "subs %[count],%[count],#%c[group]\n"
        "bgt 1b"
        : [dst] "+&r"(dst), [v] "+&r"(v), [count] "+&r"(count)
        : [lut] "r"(lut), [src] "r"(src), [dv] "r"(dv), [shift] "i"(Shift),
          [group] "i"(group), [tail] "i"(group-1), [nibble] "i"(Nibble) : "ip","cc","memory");
#else
    const auto sample=[&](unsigned phase) {
        const unsigned pair=src[phase>>Shift];
        if constexpr (Nibble==1) return pair>>4;
        if constexpr (Nibble==0) return pair&15;
        return pair;
    };
    while (count>=8) {
#pragma GCC unroll 8
        for (int j=0;j<8;++j,v+=dv) dst[j]=lut[sample(v)];
        dst+=8;
        count-=8;
    }
    for (int j=0;j<count;++j,v+=dv) dst[j]=lut[sample(v)];
#endif
}
#ifndef SHOP_LONGPLAY
TURN_CODE __attribute__((noinline)) void stripe(uint8_t* dst, const uint8_t* src,
                                               unsigned v,unsigned dv,int count,const uint8_t* lut) {
    sampleRows<26>(dst,src,v,dv,count,lut);
}
TURN_CODE __attribute__((noinline)) void wallStripe(uint8_t* dst,const uint8_t* src,
                                                   unsigned v,unsigned dv,int count,const uint8_t* lut) {
#ifdef PRELIT_COLUMNS
    unsigned short index;
    __builtin_memcpy(&index,__builtin_assume_aligned(src+(lut-light::ink)*(mipBytes/16),2),2);
    litRows<25>(dst,litPool+128*index,v,dv,count);
#else
    sampleRows<25>(dst,src,v,dv,count,lut);
#endif
}
#endif
// Select both the row shift and nibble once per visible span. A packed
// sample needs one extra ARM instruction, so its unrolled stride is 20 bytes.
// Keep the compact stripe decoder resident. Its relocated load image
// backs scratch RAM and the turn overlay has fewer bytes to copy.
#if !defined(SYS_GBA) || !defined(SHOP_LONGPLAY)
TURN_CODE
#endif
__attribute__((noinline)) void fineStripe(uint8_t* dst, unsigned offset,
                                                   unsigned v,unsigned dv,int count,const uint8_t* lut) {
#ifdef SHOP_LONGPLAY
    // The stock wall has identical packed and expanded samples. Keep
    // wide shots off the busy BG bus. Zoom uses the shorter byte loop.
    // Bit 15 selects hall art, bit 14 selects packed stock columns.
    if (!(offset&0xc000)) {
        const unsigned column=2*(offset&~3u)+32*(offset&2);
        return sampleRows<26>(dst,salesInk+column,v,dv,count,lut);
    }
    const auto* src=(offset&32768 ? hallInk : salesPacked)+(offset&0x3ffc);
#else
    const auto* src=offset&4 ? hallInk+(offset&~7u) : facadeInk+((offset&0xfff0u)<<2);
#endif
    if (offset&1) {
        if (offset&2) sampleRows<25,1>(dst,src,v,dv,count,lut);
        else sampleRows<25,0>(dst,src,v,dv,count,lut);
    } else {
        if (offset&2) sampleRows<26,1>(dst,src,v,dv,count,lut);
        else sampleRows<26,0>(dst,src,v,dv,count,lut);
    }
}
#ifndef SHOP_EXPOSURE
// Beyond the shutter light's last half-cell the Stockroom level is
// constant. Fold the existing gain and grade lookups together there.
struct StockLight {
    uint8_t offset[65]{};
    constexpr StockLight() {
        for (int i=0;i<=64;++i)
            offset[i]=light::grade[(light::ambient[2]*light::gain[i]+64)>>7];
    }
};
constexpr StockLight stockLight{};
#endif /* ! SHOP_EXPOSURE */
// Display lids sample the cool and warm pools at fixed strip positions.
// These lighting coordinates are independent of the physical case layout.
struct LidShades {
#ifdef SHOP_LONGPLAY
    uint8_t boxes[2][65]{};
#else
    uint16_t boxes[65]{};
#endif
    constexpr LidShades() {
        for (int lid=0;lid<2;++lid) {
            const int color=lid ? 14 : 10;
            const int level=light::aisles[0].levels[lid ? 84 : 66];
            for (int i=0;i<=64;++i) {
                const int grade=light::grade[(level*light::gain[i]+64)>>7]>>4;
#ifdef SHOP_LONGPLAY
                boxes[lid][i]=light::ink[grade*16+color];
#else
                boxes[i]|=unsigned(light::ink[grade*16+color])<<(lid*8);
#endif
            }
        }
    }
};
constexpr LidShades shades{};

struct Column {
    const View& eye;
    int recip;
    uint32_t samples[20];
    int subjectDepth,subjectEdge,visible;
    uint32_t* hits;
    int count;
    uint8_t* data() { return reinterpret_cast<uint8_t*>(samples); }
    // Scale is pixels per Q8 distance in Q12, before OBJ expansion.
    __attribute__((always_inline))
    int projectY(int y,int scale) const {
        return bound((eye.horizon+(((eye.y-y)*scale+2048)>>12))>>1);
    }
    __attribute__((always_inline))
    int scale(int d) const { return (eye.focal*table.scale[d<32 ? 4 : limit(1536,(d+4)>>3)])>>8; }
#ifdef SHOP_EXPOSURE
    int exposure=0;
#endif
    int room=0;
    int base=floorY;
    Ray ray{};
#ifndef SHOP_LONGPLAY
    int nx=0,nz=0;
#endif
    // The far edge of the centred chart can be over 128 units
    // away. A one-tick ray component needs the full unsigned product.
    int inverseX=0, inverseZ=0;
    // Both entry and exit use the reciprocals already computed by the
    // wall pass. The signed plane selects an X side or a Z front.
    __attribute__((always_inline)) int faceDepth(int plane) const {
        if (plane<0) return ray.dx ? (__builtin_abs(-plane-eye.x)*inverseX+128)>>8 : 65535;
        return ray.dz ? (__builtin_abs(plane-eye.z)*inverseZ+128)>>8 : 65535;
    }
    __attribute__((always_inline)) int boxRun(int x,int z,int width,int depth) const {
        const int tx=ray.dx ? ((ray.dx<0 ? x : width-x)*inverseX+128)>>8 : 65535;
        const int tz=ray.dz ? ((ray.dz<0 ? z : depth-z)*inverseZ+128)>>8 : 65535;
        return limit(tx,tz);
    }
    unsigned prepared=0;
    int column=0,bottom=80,front=80,farFloor=0;

#ifndef SHOP_EXPOSURE
    // Normal distance of the winning return. Reuse for the stock
    // courses and their casing, even with a paired visibility ray.
    unsigned returnGap=0;
    int position=0;
    struct StepPatch {
        int first, last, color;
        const uint8_t* ink;
    } step{};
    struct Profile {
        uint8_t top,bottom,inner,outer,footIn,footOut,clipIn,clipOut;
    };
    Profile profile[8]{};
    int limitY[2]{};
    int split=0,visibleRight=80;
    unsigned frontFace=0;
#endif /* ! SHOP_EXPOSURE */
    // Each lid material needs just one distance ramp per view.
#ifdef SYS_GBA
    __attribute__((target("thumb"),section(".iwram3")))
#endif
    GBA_OPTIMIZE("Os")
    __attribute__((noinline)) void prepare(int plane,int lid,uint8_t* row) {
#ifndef SHOP_LONGPLAY
        // Cool and warm lids at the same level share the depth ramp.
        const int base=2*(plane!=lidY);
        row=workspace::storage.scenery.lids[base];
        auto* warm=workspace::storage.scenery.lids[base+1];
        prepared|=3<<base;
        (void)lid;
#endif
        const int h=(eye.y-plane)*eye.focal>>8;
        for (int i=bound(eye.horizon>>1);i<80;++i) {
            const int dy=2*i+1-eye.horizon;
            const unsigned depth=dy>0 ? (h*table.inverse(dy)+16384)>>15 : 64;
            const int index=depth<64 ? depth : 64;
#ifdef SHOP_LONGPLAY
            row[i]=shades.boxes[lid][index];
#else
            const unsigned pair=shades.boxes[index];
            row[i]=pair;
            warm[i]=pair>>8;
#endif
        }
    }
    GBA_OPTIMIZE("O2")
    TURN_CODE __attribute__((noinline)) void face(unsigned offset,int d,int lo,int hi) {
        if (lo>=hi) return;
        const int step=(d*recip)>>8;
        int t=(ceilingY-eye.y+base-floorY)*102+(2*lo+1-eye.horizon)*step;
#ifndef SHOP_EXPOSURE
        const int z=eye.z+ray.zAt(d)+94*256;
        const uint8_t* lut;
        if (!bank && room==2 && z>=north+8*256-128)
            lut=light::ink+stockLight.offset[limit(64,(d+64)>>7)];
        else
            lut=light::ramp(light::local(room,eye.x+ray.xAt(d),z),light::fade(d));
#ifdef PRELIT_COLUMNS
        const unsigned base=(offset>>16)*sizeof(light::ink)+(lut-light::ink);
        const unsigned packed=offset&4 ? sizeof(facadeInk)+(offset&65528) : (offset&65520)<<2;
        const auto* src=prelit+packed+bankBytes*((base>>3)+((offset>>1)&1));
        if (offset&1) litRows<25>(data()+lo,src,unsigned(t)<<14,unsigned(step)<<15,hi-lo);
        else litRows<26>(data()+lo,src,unsigned(t)<<14,unsigned(step)<<15,hi-lo);
        return;
#else
        if (offset>>16) {
            const unsigned bank=offset>>16;
            const auto* base=bank==3 ? light::rentalInk : light::sideInk+(bank-1)*sizeof(light::ink);
            lut=base+(lut-light::ink);
            offset&=65535;
        }
#endif
#else
        // Preserve cross-door spill for the arch, shutter and terminal walls.
        const int level=exposure ? exposure : light::local(room,eye.x+ray.xAt(d),eye.z+ray.zAt(d));
        const auto* lut=light::ramp(level,light::fade(d));
#endif
        fineStripe(data()+lo,offset,unsigned(t)<<14,unsigned(step)<<15,hi-lo,lut);
    }
};
