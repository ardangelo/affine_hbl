#include "Profile.hpp"
namespace mode1 {
EWRAM_BSS volatile uint16_t published[Count+2];
EWRAM_BSS volatile uint16_t sample[Count];
void finish(unsigned tick) {
    mark(End);
    for (int i=0;i<Count;++i) published[i]=sample[i];
    published[Count+1]=tick;
    ++published[Count];
}
void boundary() {
#ifndef POOLED
    // Start scenery at line 0. The next line 0 separates scenery and
    // actors. Leave VBlank at the end of the latter for upload and input.
    if (GBA::vcount.read()<160) GBA::VBlankIntrWait();
    while (GBA::vcount.read()>=160) {}
#endif
    mark(Split);
}
}
