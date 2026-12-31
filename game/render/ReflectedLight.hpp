#pragma once
#include "game/generated/demo_assets.gen.hpp"

#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
namespace reflected {
// Only the cloth highlights and steel rims change temperature. Actor distance
// banks remain separate. Apply the injury wash after the room transition.
inline constexpr uint8_t inks[] = {4,5,13,14};
struct Accents {
    uint16_t colors[9][5][4]{};
    constexpr Accents() {
        for (int b=0;b<5;++b) for (int i=0;i<4;++i) {
            const unsigned src=generated::assets::roomPalette[(b+1)*16+inks[i]];
            const int r=src&31,g=(src>>5)&31,t=src>>10;
            const int l=(r+2*g+t+2)/4;
            // The brightest steel line reflects the light source. The broad
            // fabric transition retains more of the jacket's original blue.
            const int key=i<2 ? 3 : 6;
            for (int lamp=5;lamp<=13;++lamp) {
                const int green=lamp-5;
                int out=0;
                for (int c=0;c<3;++c) {
                    const int shop=c==0 ? l+key+2 : c==1 ? l : l-key;
                    const int hall=c==0 ? l-key : c==1 ? l+key+2 : l+1;
                    const int value=(shop*(8-green)+hall*green+4)>>3;
                    out|=(value<0 ? 0 : value>31 ? 31 : value)<<(5*c);
                }
                colors[lamp-5][b][i]=out;
            }
        }
    }
};
inline constexpr Accents accents{};
constexpr uint16_t actor(int lamp,int bank,int ink) {
    if (lamp>=5) for (int k=0;k<4;++k)
        if (ink==inks[k]) return accents.colors[lamp-5][bank-11][k];
    return generated::assets::roomPalette[(bank-10)*16+ink];
}
}
#endif
