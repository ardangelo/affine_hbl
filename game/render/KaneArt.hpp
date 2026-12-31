// Called only while the actor overlay owns IWRAM.
#ifdef SYS_GBA
__attribute__((section(".iwram9.partner"),noinline))
#endif
GBA_OPTIMIZE("Os")
static void drawKane(uint32_t* dst,const uint16_t* upper,const uint16_t* lower,
                     const uint8_t* top,const uint8_t* bottom,int start,int cols,int rows) {
    for (int col=start;col<start+cols;++col) {
        uint32_t edges[65]{};
        for (int k=0;k<8;++k) {
            const int u=8*col+k;
            if (top[u]>=bottom[u]) continue;
            const unsigned bit=15u<<(4*k);
            edges[top[u]]|=bit;
            edges[bottom[u]]|=bit;
        }
        unsigned mask=0;
        for (int row=0;row<rows;row+=8) {
            const int index=row+col;
            const unsigned key=row<32 ? upper[index] : lower[index-32];
            auto* block=dst+8*(col-start)+row*cols;
            if (!key) {
                for (int i=0;i<8;++i) mask^=edges[row+i];
                __builtin_memset(block,0,32);
                continue;
            }
            const auto* tile=runner64::direct+16*key;
            for (int i=0;i<8;++i) {
                mask^=edges[row+i];
                uint32_t ink;
                __builtin_memcpy(&ink,tile+2*i,4);
                block[i]=ink&mask;
            }
        }
    }
}

// The two tile maps and the 32-byte tile dictionary live in ROM.
// Run the clear-region copy in the same overlay as its clipped sibling.
#ifdef SYS_GBA
__attribute__((section(".iwram9.partner"),target("thumb"),noinline))
#endif
GBA_OPTIMIZE("O2")
static void copyKane(uint32_t* dst,const uint16_t* upper,const uint16_t* lower,
                     int start,int cols,int rows) {
    for (int row=0;row<rows;row+=8) {
        const auto* keys=row<32 ? upper+row : lower+(row-32);
        for (int col=start;col<start+cols;++col) {
            const unsigned key=keys[col];
            if (key) __builtin_memcpy(dst,__builtin_assume_aligned(runner64::direct+16*key,4),32);
            else {
#pragma GCC unroll 8
                for (int j=0;j<8;++j) dst[j]=0;
            }
            dst+=8;
        }
    }
}

// A central 32x64 region holds all the ink in most quarter views.
// Stream those four tile columns at the same scale as a full cell.
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
GBA_COLD_CODE GBA_OPTIMIZE("Os")
Result addKane(Writer& w,int x,int y,int a,int d,bool narrow,int wing,bool low,int turn) {
    const bool large=a<256 || d<256;
    const int h=large ? 128 : 64;
    const int width=narrow ? h/2 : h;
    const int cost=objCycles(width);
    const int top=y-h/2;
    if (w.out.entryCount+bool(wing)>=MaxObjEntries) return Result::Entries;
    if (!w.charge(top,h,cost)) return Result::Line;
    const int b=(-d*turn+128)>>8, c=(a*turn+128)>>8;
    const auto id=internMatrix(w.out,{int16_t(a),int16_t(b),int16_t(c),int16_t(d)});
    if (id==MaxObjAffineMatrices) {
        w.uncharge(top,h,cost);
        return Result::Matrices;
    }
    // The crouched rifle uses the lower half of its cell.
    // Anchor the adjacent strip on the same source boundary.
    const int gunTop=wing ? y-32+(low ? 1 : -1)*sdiv(4096+d/2,d) : 0;
    const bool small=__builtin_abs(wing)==1;
    const int gunWidth=small ? 16 : 32;
    if (wing && !w.charge(gunTop,64,objCycles(gunWidth))) {
        w.uncharge(top,h,cost);
        return Result::Line;
    }
    auto& o=w.out.oam[w.out.actorCount++];
    ++w.out.entryCount;
    o.attr0=(top&255) | (large ? 0x300 : 0x100) | (narrow ? 0x8000 : 0);
    o.attr1=((x-width/2)&511) | (id<<9) | (3u<<14);
    o.attr2=w.nextTile() | (w.palette<<12) | 0x400;
    if (wing) {
        auto& gun=w.out.oam[w.out.actorCount++];
        ++w.out.entryCount;
        const int reach=sdiv((small ? 20 : 24)*256+a/2,a);
        const int left=x+(wing<0 ? -reach : reach)-gunWidth/2;
        gun.attr0=(gunTop&255)|0x8300;
        gun.attr1=(left&511) | (id<<9) | ((small ? 1u : 2u)<<14);
        gun.attr2=o.attr2+32;
    }
    return Result::Ok;
}

// At the 2x zoom limit, a few visible rows of 16px regular objects
// cost much less on a scanline than a 128px affine box. Duplicate the
// original texels exactly. Skip empty tiles and offscreen rows.
#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
GBA_COLD_CODE GBA_OPTIMIZE("O2")
Result zoomKane(Writer& w,int x,int y,const uint16_t* upper,const uint16_t* lower) {
    for (int row=0;row<8;++row) {
        const int top=y-64+16*row;
        if (top>=160) break;
        if (top<=-16) continue;
        int count=0;
        const auto* keys=(row<4 ? upper : lower)+8*(row&3);
        for (int col=0;col<8;++col) {
            const int left=x-64+16*col;
            const unsigned key=keys[col];
            if (!key || left>=240 || left<=-16) continue;
            if (w.out.fragmentWords+32u>ActorFragmentWords) return Result::Tiles;
            if (w.out.entryCount+count>=MaxObjEntries) return Result::Entries;
            auto& o=w.out.oam[w.out.actorCount+count++];
            o.attr0=top&255;
            o.attr1=(left&511) | (1<<14);
            o.attr2=w.nextTile() | (w.palette<<12) | 0x400;
            auto* dst=w.dst();
            // Expand only visible tiles. The four 8x8 quadrants of
            // the 16x16 OBJ each read four source groups vertically.
            if (key<=sizeof(runner64::zoomStill)/64) {
                const auto* src=runner64::zoomStill+64*(key-1);
#pragma GCC unroll 16
                for (int i=0;i<16;++i) {
                    unsigned v;
                    __builtin_memcpy(&v,src+4*i,4);
                    dst[2*i]=dst[2*i+1]=v;
                }
            } else {
                const auto* tile=runner64::direct+16*key;
                for (int j=0;j<16;++j) {
                    const auto v=runner64::doublePixels(tile[(j&8)+((j&4)>>2)+2*(j&3)]);
                    dst[2*j]=dst[2*j+1]=v;
                }
            }
            w.out.fragmentWords+=32;
        }
        if (count && !w.charge(top,16,count*16)) return Result::Line;
        w.out.actorCount+=count;
        w.out.entryCount+=count;
    }
    return Result::Ok;
}

// Included by the folded actor pass after Writer. Kane shares the
// Armature decoder but uses page-owned DMA fragments for his 64x64 OBJ.
// The per-ray visibility walk runs while the actor overlay is live.
#ifdef SYS_GBA
__attribute__((target("thumb"),section(".iwram9.partner"),noinline))
#endif
GBA_OPTIMIZE("Os") static bool clipPartner(const ObjFrame& page,int depth,int edge,
        int x,int y,int a,int d,int left,int right,int head,int foot,
        const uint8_t* box,uint8_t* top,uint8_t* bottom,bool& cut) {
    bool visible=false;
    for (int sx=left;sx<right;) {
        const int next=min(right,(sx|1)+1);
        const auto span=turns::elbow::opening(page,sx/2,depth,edge);
        if ((!span.top || span.top*2<=head) && (span.bottom==80 || span.bottom*2>foot)) {
            visible=true;
            sx=next;
            continue;
        }
        cut=true;
        const int lo=span.top ? min(64,max(0,33+(((span.top*2-1-y)*d)>>8))) : 0;
        const int hi=span.bottom==80 ? 64 : min(64,max(0,32+(((span.bottom*2-y)*d)>>8)));
        visible|=lo<box[3] && hi>box[1] && lo<hi;
        for (;sx<next;++sx) {
            const int u=32+(((sx-x)*a)>>8);
            if (unsigned(u)>=64) continue;
            top[u]=max(top[u],lo);
            bottom[u]=min(bottom[u],hi);
        }
    }
    return visible;
}

#ifdef SYS_GBA
__attribute__((target("thumb")))
#endif
GBA_COLD_CODE GBA_OPTIMIZE("O2")
Result emitKane(Writer& w,const Candidate& c,const SpritePlan& plan) {
    const int a=max(128,2*c.transform.pa), d=max(128,2*c.transform.pd);
    int x=c.cx;
    // Keep the projected feet planted when an extreme close-up reaches
    // the 2x limit of a doubled affine OBJ.
    const int y=c.cy+(d==2*c.transform.pd ? 0 :
                      sdiv(16*256,c.transform.pd)-64);
    unsigned cell=8*plan.kaneAction+plan.kaneView;
    int turn=0;
    if (plan.partnerSight) {
        // The other actor is the companion. Each has two standing stages.
        const unsigned first=18*(!plan.playingKane)+9*(plan.kaneAction==6);
        const bool flip=plan.partnerAimX<x;
        runner64::Sight ray{__builtin_abs(plan.partnerAimX-x)*a,(plan.partnerAimY-y)*d};
        const unsigned key=ray.closest(runner64::eyes[first+4]);
        // Leave room between the muzzle and a nearby target. Measure
        // distance from the glove in source texels, including diagonals.
        const int u=__builtin_abs(ray.x-runner64::Sight::u(runner64::sockets[first+key]));
        const int v=__builtin_abs(ray.y-runner64::Sight::v(runner64::sockets[first+key]));
        const int distance=max(u,v)+(min(u,v)*3>>3);
        const int reach=distance<14*256 ? 2 : distance<19*256 ? 1 : 0;
        if (!reach) {
            // The full rifle uses the same eye and bore as the player.
            const unsigned start=108+9*(plan.kaneAction==6);
            ray.align(runner64::aimOrigins[start+key],runner64::muzzles[start+key]);
        } else ray.align(runner64::eyes[first+key],runner64::sockets[first+key]);
        turn=flip ? -ray.turn : ray.turn;
        cell=80+36*reach+18*(plan.kaneAction==6)+2*key+flip;
    }
    if (plan.playingKane) cell+=runner64::supportLayout[0];
    const int offset=int8_t(runner64::supportOffset[cell]);
    if (offset) x+=sdiv(offset*256+(offset<0 ? -a/2 : a/2),a);
    const auto* box=runner64::kaneBounds+4*cell;
    const int left=max(0,x+sdiv((box[0]-32)*256,a));
    const int right=min(240,x+sdiv((box[2]-32)*256,a)+1);
    const int head=y+sdiv((box[1]-32)*256,d);
    const int foot=y+sdiv((box[3]-32)*256,d);
    if (left>=right || foot<0 || head>=160) return Result::Ok;

    // Project the openings at Kane's depth. An edge through a source
    // texel clears that texel, even if the opposite edge is visible.
    uint8_t top[64]{}, bottom[64];
    __builtin_memset(bottom,64,sizeof(bottom));
    bool cut=false;
    const int edge=plan.counterEdges[KaneSlot];
    const bool visible=clipPartner(w.out,c.z,edge,x,y,a,d,left,right,head,foot,box,top,bottom,cut);
    if (!visible) return Result::Ok;
    // The shared packer promotes these half maps and tiles to native
    // storage. Read the two maps directly, applying the scenery cut
    // while writing the DMA page. A tile with no ink is still explicit.
    const unsigned base=2*cell;
    const unsigned bank=runner64::supportLayout[1]+base;
    const auto* upper=runner64::entries+32*runner64::starts[bank];
    const auto* lower=runner64::entries+32*runner64::starts[bank+1];
    const bool narrow=box[0]>=16 && box[2]<=48;
    // At 2x, shift by whole tiles if the entire visible portion
    // (including the weapon) fits in four columns at a screen edge.
    int shift=0;
    if (plan.kaneAction==9 && !narrow && box[0]>=8 && box[2]<=40) shift=-1;
    else if (plan.kaneAction==9 && !narrow && box[0]>=24 && box[2]<=56) shift=1;
    else if (!narrow) {
        if (x>=240) shift=-2;
        else if ((x-240)*a>=-2048 && box[0]>=8) shift=-1;
        else if (x<=0) shift=2;
        else if (x*a<=2048 && box[2]<=56) shift=1;
    }
    // A rotated OBJ must own the complete silhouette. Cutouts retain
    // axis-aligned source columns for the same reason as finishRunner.
    if (cut || shift || (a==128 && d==128)) turn=0;
    if (!turn && !cut && a==128 && d==128 && (y>=160 || (!narrow && !shift))) {
        const int first=w.out.actorCount;
        const auto result=zoomKane(w,x,y,upper,lower);
        if (result!=Result::Ok || first==w.out.actorCount) return result;
    } else {
        const bool split=!turn && !narrow && !shift && a<256 && d<256 && runner64::supportSplit[cell];
        const int wing=!split ? 0 : box[0]<8 ? -2 : box[0]<16 ? -1 : box[2]>56 ? 2 : 1;
        const bool tall=(!turn && narrow) || shift || split;
        const int extra=__builtin_abs(wing);
        const unsigned words=tall ? 256+32*extra : 512;
        if (w.out.fragmentWords+words>ActorFragmentWords) return Result::Tiles;
        const int offset=shift && a!=128 ? shift*sdiv(2048+a/2,a) : 16*shift;
        const auto result=addKane(w,x+offset,y,a,d,tall,wing,plan.kaneAction==9,turn);
        if (result!=Result::Ok) return result;
        auto stream=[&](uint32_t* dst,int start,int cols,int rows) {
            const bool low=rows==32 && plan.kaneAction==9;
            if (cut) {
                if (low) {
                    for (int i=start*8;i<(start+cols)*8;++i) {
                        top[i]=max(0,top[i]-32);
                        bottom[i]=max(0,bottom[i]-32);
                    }
                }
                drawKane(dst,low ? lower : upper,lower,top,bottom,start,cols,rows);
                return;
            }
            copyKane(dst,low ? lower : upper,lower,start,cols,rows);
        };
        stream(w.dst(),tall ? 2+shift : 0,tall ? 4 : 8,64);
        if (wing) stream(w.dst()+256,wing<0 ? 2-extra : 6,extra,32);
        w.out.fragmentWords+=words;
    }
    // Keep the marker at the same depth as the actor. Its tile uses
    // the unlit HUD bank and gets its own scanline and entry charge.
    // Writer already includes the HUD reservation in entryCount.
    x=c.cx;
    if (unsigned(x)<240 && head>=10) {
        const auto span=turns::elbow::opening(w.out,x/2,c.z,edge);
        if (head>=span.top*2+10 && head<span.bottom*2) {
            w.palette=0;
            w.add(x-4,head-10,8,false,KaneMarker,{256,0,0,256});
        }
    }
    return Result::Ok;
}
