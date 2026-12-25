#pragma once
#include <cstdint>

// Linear route in an unfolded YZ profile. Time is in quarter-unit tics,
// anchors in Q8. The two anchors of one bend can be independent.
namespace turns {
constexpr int steps = 16;

// Integrate 64*sin(pi/2*smoothstep(t/16)) in Q8. The complementary
// coordinate follows by symmetry. Holds and reversals never accumulate error.
inline constexpr int16_t bend[] = {
    0, 0, 3, 10, 22, 41, 68, 102, 144, 192, 246, 304, 365, 428, 492, 556, 620
};
static_assert(sizeof(bend)/sizeof(bend[0]) == steps+1);
constexpr int reach = bend[steps];
struct Offset { int right, forward; };
constexpr Offset turnEye(int step) {
    return {bend[step], -bend[steps-step]};
}

struct Elbow {
    int start, inZ, outZ;
    bool left;
    constexpr int stop() const { return start + steps; }
    constexpr int source(int position, bool outgoing) const {
        if (position < start) return inZ + (position-start)*64;
        if (position > stop()) return outZ + (position-stop())*64;
        return outgoing ? outZ : inZ;
    }
};

template<unsigned N>
constexpr bool continuous(const Elbow (&elbows)[N]) {
    // The two one-tic restoration zones must never overlap.
    for (unsigned i=1; i<N; ++i)
        if (elbows[i].start < elbows[i-1].stop()+3 ||
            elbows[i-1].source(elbows[i].start,true) != elbows[i].inZ) return false;
    return elbows[0].start >= 0;
}

// Switch jobs two tics into a straight. On reversal restore the previous
// job one tic before its boundary. The two slots alternate by route index.
template<unsigned N>
constexpr int targetIndex(const Elbow (&elbows)[N], int index, int position, int direction) {
    const auto& current = elbows[index];
    if (unsigned(index+1)<N && position>current.stop() &&
        (position>=elbows[index+1].start-1 ||
         (direction>0 && position==current.stop()+2))) return index+1;
    if (index && position<current.start &&
        (position<=elbows[index-1].stop()+1 ||
         (direction<0 && position==current.start-2))) return index-1;
    return index;
}

#ifdef SHOP_GAME
struct CurveView {
    int right, forward, cosine, sine;
    int lateral, height, focal, horizon;
    bool left;
    unsigned index, image, exitImage;
};
#endif

struct Turn {
    int step;
    bool outgoing, entering, left;
#ifdef SHOP_GAME
    const CurveView* curve = nullptr;
#endif
};

// Holds still alternate the source page so both actor layers stay live.
// No camera state or actor/sector numbering is implied by a track.
template<const auto& elbows, int end>
struct Cursor {
    static_assert(continuous(elbows));
    static_assert(end >= elbows[sizeof(elbows)/sizeof(elbows[0])-1].stop());
    int position, index;
    bool outgoing, entering, left, backwards, redirect;
    const Elbow& corner() const { return elbows[index]; }
    int z() const { return corner().source(position,outgoing); }
    bool turning() const { return position > corner().start && position < corner().stop(); }
    bool atEndpoint() const { return position == corner().start || position == corner().stop(); }
    Turn turn() const { return {position - corner().start, outgoing, entering, left}; }

    void rewind() {
        position = index = 0;
        outgoing = entering = backwards = redirect = false;
        left = corner().left;
    }

    // One signed tic. A cold pair blocks only entry, in either direction.
    // Return true when the caller should request a different pair.
    bool move(int direction, bool prepared) {
        const bool previous = turning();
        const int next = position + direction;
        const bool blocked = !previous && !prepared && next > corner().start && next < corner().stop();
        if (!blocked && next >= 0 && next <= end) position = next;
        const int prior = index;
        index = targetIndex(elbows,index,position,direction);
        if (prior != index) left = corner().left;
        entering = turning() && !previous;
        redirect = entering || (turning() && direction && backwards != (direction < 0));
        if (redirect) backwards = direction < 0;
        if (!entering) outgoing = turning() ? !outgoing : position >= corner().stop();
        return prior != index;
    }
};
} // namespace turns
