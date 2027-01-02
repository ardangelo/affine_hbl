// Clip each portal or fixture to a half-open horizontal interval.
// Spectrum retains display pixels until SalesFloor records both ends.
// Exposure quantizes at the crossing. Longplay tests its packed rays.
#ifdef SHOP_LONGPLAY
struct Bearing { int16_t dx,dz; };
EWRAM_SCRATCH Bearing bearings[120];
struct Projector {
    const View& eye;
    int inv;
    Ray first,last;
    // Compute the two boundary rays once using the same ARM helper
    // for partitions and exposed opening edges.
#ifdef SYS_GBA
    __attribute__((section(".iwram6"),target("arm"),noinline))
#endif
    GBA_OPTIMIZE("Os") void init() {
        first=ray(0);
        last=ray(119);

        if (eye.rayEdge!=60 || (eye.sine && eye.cosine)) {
            const int step=eye.rayEdge==60 ? 2 : 1;
            for (int j=step;j<120-step;j+=step) {
                const auto r=ray(j);
                bearings[j]={int16_t(r.dx),int16_t(r.dz)};
            }
        }
    }
    __attribute__((always_inline)) Ray ray(int i) const {
        const int sample=paired(i,eye.rayEdge) ? 2*(i&~1)+1 : 2*i;
        const int q=((sample-119)*inv)>>8;
        return {(eye.sine*256+eye.cosine*q)>>12,(eye.cosine*256-eye.sine*q)>>12};
    }
    // Test the actual quantized raster rays. Each edge defines a half
    // space with at most one transition over this field of view.
    static int cross(Ray ray,Point p) { return ray.dx*p.z-ray.dz*p.x; }

#ifdef SYS_GBA
    __attribute__((section(".iwram6"),target("arm"),noinline)) GBA_OPTIMIZE("O2")
#endif
    bool clip(Point p,int& lo,int& hi) const {
        const bool left=cross(first,p)>=0;
        if (left==(cross(last,p)>=0)) return left;
        const int step=eye.rayEdge==60 ? 2 : 1;
        int a=0,b=120-step;

        if (step==2 && (!eye.sine || !eye.cosine)) {
            int gain=eye.sine ? p.x : p.z,offset=eye.sine ? p.z : -p.x;
            if (eye.sine+eye.cosine<0) { gain=-gain; offset=-offset; }
            while (b-a>2) {
                const int mid=((a+b)>>1)&~1;
                const int q=((2*mid-118)*inv)>>8;
                if (left==(gain*q+256*offset>=0)) a=mid;
                else b=mid;
            }
        } else while (b-a>step) {
            const int mid=((a+b)>>1)&-step;
            const auto r=bearings[mid];
            if (left==(r.dx*p.z>=r.dz*p.x)) a=mid;
            else b=mid;
        }
        if (left) hi=limit(hi,b);
        else if (lo<b) lo=b;
        return lo<hi;
    }
};

#else
#ifdef SHOP_EXPOSURE
// All focus layouts have a single central interval of unpaired
// columns. The ordinary turn also uses the outermost two per side.
struct Sampling {
    struct Range { uint8_t start,width; };
    Range strip[256]{};
    constexpr Sampling() {
        for (int mode=0;mode<256;++mode) {
            int a=mode<60 ? 2 : 0,b=120-a;
            while (a<b && paired(a,mode)) ++a;
            while (b>a && paired(b-1,mode)) --b;
            strip[mode]={uint8_t(a),uint8_t(b-a)};
        }
    }
};
constexpr Sampling samplingPlan{};
static_assert([] {
    for (int mode=0;mode<256;++mode) {
        if (mode!=46 && mode!=54 && mode!=60) continue;
        const auto strip=samplingPlan.strip[mode];
        for (int i=0;i<120;++i) {
            const bool pair=unsigned(i-strip.start)>=strip.width && (mode>=60 || unsigned(i-2)<116);
            if (pair!=paired(i,mode)) return false;
        }
    }
    return true;
}());
#endif
struct Projector {
    const View& eye;
    int compactInv=0;
    // Evaluate a homogeneous screen-space boundary in Q12 chart units.
    // Forward depth sets the direction of the inequality. A point behind
    // the eye can still clip rays when a fixture crosses the near plane.
#ifdef SYS_GBA
    __attribute__((section(".iwram6"),target("arm"),noinline)) GBA_OPTIMIZE("O2")
#endif
    bool clip(Point p,int& lo,int& hi) const {
        const int depth=(eye.cosine*p.z+eye.sine*p.x)>>8;
        const int right=(eye.cosine*p.x-eye.sine*p.z)>>8;
        const int x=right*eye.focal;
        const bool left=-119*depth>=x;
        if (left==(119*depth>=x)) return left;
        // First possible transition among the native sample centres,
        // including the midpoints of pairs. Give an exact tie to the
        // closed half-space. No projection through the Q8 texture ray.
        const int d=__builtin_abs(depth);
        int excess=120*d+(left ? -x : x)-!left;
        int k=1;
#pragma GCC unroll 8
        for (int j=7;j>=0;--j) {
            if (excess>=(d<<j)) { excess-=d<<j; k+=1<<j; }
        }
#ifdef SHOP_EXPOSURE
        if (unsigned(eye.rayEdge-60)<=9)
        {
            int edge=((k+1)>>2)*2;
            if (compactInv) {
                if (edge<120 && (depth*(((2*edge-118)*compactInv)>>8)>=right*256)==left) edge+=2;
                else if (edge && (depth*(((2*edge-122)*compactInv)>>8)>=right*256)!=left) edge-=2;
            }
            if (left) hi=limit(hi,edge);
            else if (lo<edge) lo=edge;
            return lo<hi;
        }
        int edge=k>>1;
        const auto strip=samplingPlan.strip[eye.rayEdge];
        auto pair=[&](int i) __attribute__((always_inline)) {
            return unsigned(i-strip.start)>=strip.width && (eye.rayEdge>=60 || unsigned(i-2)<116);
        };
        if (pair(edge)) edge=((k+1)>>2)*2;
        // A jamb can hide the last visible sliver of a guard. On the
        // forward aisle snap only the two neighbours of the projected
        // crossing to the common combat mask bearing.
        if (compactInv) {
            auto before=[&](int i) {
                int pixel=pair(i) ? 2*(i&~1)-118 : 2*i-119;
                return (depth*((pixel*compactInv)>>8)>=right*256)==left;
            };
            if (edge<120 && before(edge)) edge+=1+pair(edge);
            else if (edge && !before(edge-1)) edge-=1+pair(edge-1);
        }
        if (left) hi=limit(hi,edge);
        else if (lo<edge) lo=edge;
#else
        // Retain the native edge through all portal intersections.
        if (left) hi=limit(hi,k);
        else if (lo<k) lo=k;
#endif
        return lo<hi;
    }
};
#endif
