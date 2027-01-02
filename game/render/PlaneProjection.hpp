// Affine projection for every heading and build. BG2 owns the first
// pass. When the landing crosses a row, BG3 owns the far deck behind
// the window. A final, non-visible row terminates the HBlank stream.
// WIN1 normally owns the full width. Restore just the old split rows
// that the next pass will not overwrite. Row zero marks the page for DMA.
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
GBA_COLD_CODE GBA_OPTIMIZE("Os")
void floorWindows(RenderFrame& frame,int first) {
    auto& head=frame.window[0];
    if (!head.win0V && head.winIn==0x3400) return;
    const bool previous=head.winIn==0x3438;
    for (int y=previous ? first-1 : 159;y>=0;--y) {
        auto& w=frame.window[y];
        if (previous && !w.win0V) break;
        w={0,240,0,160,0x3400};
        frame.flags[y]=1;
    }
    if (previous && first) { head={0,240,0,160,0x3400}; frame.flags[0]=1; }
}

struct PlaneShade {
    uint8_t level[65]{};
    constexpr PlaneShade() {
        for (int i=0;i<65;++i) level[i]=(31*light::gain[i]+64)>>7;
    }
};
#ifdef SYS_GBA
__attribute__((section(".iwram")))
#endif
inline constexpr PlaneShade planeShade{};

// The two landings can share a scanline when looking across a
// flight. The upper lip projects to a line. Its horizontal position
// advances by a fixed amount for each row below the horizon.
struct LandingSplit {
    int edge,step,low,high;
    bool right;
};
// Transparent wall samples reveal a full-resolution affine floor or
// ceiling. Transform each scanline once, using the same rays as the OBJ
// pass. Address the two baked regions in folded world coordinates.
#if defined(SYS_GBA) && !defined(SHOP_LONGPLAY)
__attribute__((section(".iwram6.planes")))
#else
TURN_CODE
#endif
#ifdef SHOP_LONGPLAY
GBA_OPTIMIZE("Os")
#else
GBA_OPTIMIZE("O2")
#endif
__attribute__((noinline)) void planes(const View& v,RenderFrame& frame,
                                              LightingFrame& lights,MapDepthFrame& depth,LandingSplit* back) {
#include "PlaneAtlas.hpp"
    for(int y=back ? (v.horizon<0 ? 0 : v.horizon+1) : 0;y<160;++y) {
        const int dy=y-v.horizon;
        const bool roof=dy<0;
        const int height=roof ? planeTop-v.y : v.y-(y<split ? apron : base);
        const int r=__builtin_abs(dy);
        // Q16 units per pixel. Bound only the singularity inside
        // the wall silhouettes, well beyond the longest sight line.
        constexpr int maxStride=512*256;
        const int stride=r ? limit(maxStride,(height*table.inverse(r)+128)>>8) : maxStride;
        const int d=(stride*v.focal)>>8;
        // Use square texels in every direction, including mid-turn.
        const int x=left+texel(v.x+((v.sine*d)>>12));
#ifdef SHOP_EXPOSURE
        const int w=(y<split ? beyond : origin)+((v.cosine*d)>>12);
#else
        const int w=(roof ? roofOrigin : y<split ? beyond : origin)+((v.cosine*d)>>12);
#endif
        const bool far=stride>=32*256;
        const int pitch=texel(stride);
        const int pa=(pitch*v.cosine+524288)>>20;
        const int pc=(524288-pitch*v.sine)>>20;
        auto& a=frame.affine[y];

        // Looking back up the long descents can expose a horizon
        // sample behind the first atlas row. Extend its edge texel.
        // The map moved by 48.75 texels. Six whole tile rows are
        // rotated by the packer. Apply the remaining fraction here.
        const int z=320*256+192+texel(w < -512 ? 0 : 512+w);
        const int u=roof*65536+x-120*pa, t=z-120*pc;
        const int bank=far ? 0 : stride>=23*256 ? 2-roof : 1+roof;
        const unsigned index=unsigned(d+64)>>7;
        const int shade=planeShade.level[index<64 ? index : 64];
        const uint32_t key=16u|(unsigned(bank)<<2)|(unsigned(shade)<<8);
        if (!back) {
            a.bg2Pa=pa;
            a.bg2Pc=pc;
            a.bg2X=u;
            a.bg2Y=t;
            lights.rows[y]=__builtin_bit_cast(LightingLine,key|(InvalidLightingGroup<<16));
            depth.rows[y]={d*256,0};
            continue;
        }
        a.bg3Pa=pa;
        a.bg3Pc=pc;
        a.bg3X=u;
        a.bg3Y=t;
        depth.rows[y].backQ16=d*256;
        const int cut=clamp((back->edge+128)>>8,241);
        back->edge+=back->step;
        auto& window=frame.window[y];
        const unsigned left=cut,right=(cut<<8)|240;
        window.win0H=back->right ? right : left;
        window.win1H=back->right ? left : right;
        window.win0V=160;
        window.winIn=0x3438;
        if (window.win0H==240) lights.rows[y].front.group=InvalidLightingGroup;
        if (window.win1H!=240) lights.rows[y].back=__builtin_bit_cast(LayerLighting,uint16_t(key));
        frame.flags[y]=3;
    }
#ifndef SHOP_LONGPLAY
    lights.rows[160]={{InvalidLightingGroup,0,0,0},{InvalidLightingGroup,0,0,0}};
#endif
    frame.affine[160]={};
    frame.window[160]={};
    frame.flags[160]=0;
}

#ifndef SHOP_LONGPLAY
// Choose a world-aligned page using the centre of the projected ground
// under the camera. Both landings share one map. A row outside its bounds
// retains its regular affine transform, including at a split or a turn.
struct Paving {
    Paving()=default;
    int x,z,detailX,detailZ;
    bool transpose;
    __attribute__((always_inline)) Paving(ObjFrame& page,int u,int v,bool transposed) {
        const int col=u<88 ? 0 : u<136 ? 1 : u<176 ? 2 : 3;
        const int band=clamp((v-336)>>5,5);
        page.paving.floorMap=band*4+col;
        x=(col==0 ? 0 : col==1 ? 64 : col==2 ? 96 : 144)*256;
        z=(320+32*band)*256;
        transpose=transposed;
        if (transpose) {
            const int j=clamp((v-348)>>3,10);
            page.paving.contactMap=24+j;
            detailX=128*256;
            detailZ=(344+8*j)*256;
        } else {
            const int i=clamp((u-132)>>3,3), j=clamp((v-350)>>3,8);
            page.paving.contactMap=j*3+i;
            detailX=(128+8*i)*256;
            detailZ=(340+8*j)*256;
        }
    }
};
static_assert(sizeof(generated::assets::floorMaps)==20*448 && sizeof(generated::assets::contactMaps)==34*112);
#ifdef SYS_GBA
__attribute__((section(".iwram6.detail"),noinline))
#endif
GBA_OPTIMIZE("O2") static void nearFloor(RenderFrame& frame,const LightingFrame& lights,
                                         bool back,const Paving& patch,int first) {
    for (int y=159;y>=first;--y) {
        const auto l=back ? lights.rows[y].back : lights.rows[y].front;
        if (l.bank!=1) break;
        auto& a=frame.affine[y];
        auto& x=back ? a.bg3X : a.bg2X;
        auto& z=back ? a.bg3Y : a.bg2Y;
        auto& pa=back ? a.bg3Pa : a.bg2Pa;
        auto& pc=back ? a.bg3Pc : a.bg2Pc;
        const int dx=239*pa, dz=239*pc;
        const int u=x-patch.x, v=z-patch.z;
        if (unsigned(u)>=112*256 || unsigned(u+dx)>=112*256 ||
            unsigned(v)>=64*256 || unsigned(v+dz)>=64*256) continue;
        const int du=x-patch.detailX, dv=z-patch.detailZ;
        if (patch.transpose && unsigned(du)<28*256 && unsigned(du+dx)<28*256 &&
            unsigned(dv)<16*256 && unsigned(dv+dz)<16*256) {
            const auto step=pa;
            pa=pc*4; pc=step*4;
            x=448*256+4*dv;
            z=192*256+4*du;
        } else if (!patch.transpose && unsigned(du)<16*256 && unsigned(du+dx)<16*256 &&
                   unsigned(dv)<28*256 && unsigned(dv+dz)<28*256) {
            pa*=4; pc*=4;
            x=448*256+4*du;
            z=192*256+4*dv;
        } else {
            pa*=2; pc*=2;
            x=288*256+2*u;
            z=64*256+2*v;
        }
    }
}
#endif
