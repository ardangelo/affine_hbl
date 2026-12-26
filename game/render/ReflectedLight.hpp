#pragma once
#include "game/generated/demo_assets.gen.hpp"

#if defined(SHOP_GAME) && defined(SHOP_ELBOW)
namespace reflected {
// Only the cloth highlights and steel rims change temperature. Actor distance
// banks remain separate. Apply the injury wash after the room transition.
inline constexpr uint8_t inks[] = {4,5,13,14};
struct Accents {
    uint16_t colors[14][5][4]{};
    constexpr Accents() {
        for (int b=0;b<5;++b) for (int i=0;i<4;++i) {
            const unsigned src=generated::assets::roomPalette[(b+1)*16+inks[i]];
            const int r=src&31,g=(src>>5)&31,t=src>>10;
            const int l=(r+2*g+t+2)/4;
            // The brightest steel line reflects the light source. The broad
            // fabric transition retains more of the jacket's original blue.
            const int key=i<2 ? 3 : 6;
            for (int lamp=0;lamp<14;++lamp) {
                const int warm=lamp<2 ? 0 : lamp<6 ? lamp-1 : lamp<9 ? 9-lamp : 0;
                const int green=lamp<6 ? 0 : lamp<10 ? lamp-5 : 13-lamp;
                int out=0;
                for (int c=0;c<3;++c) {
                    const int base=(src>>(5*c))&31;
                    const int cafe=c==0 ? l+key+2 : c==1 ? l : l-key;
                    const int hall=c==0 ? l-3 : c==1 ? l+2 : l;
                    const int value=(base*(4-warm-green)+cafe*warm+hall*green+2)>>2;
                    out|=(value<0 ? 0 : value>31 ? 31 : value)<<(5*c);
                }
                colors[lamp][b][i]=out;
            }
        }
    }
};
inline constexpr Accents accents{};
constexpr uint16_t actor(int lamp,int bank,int ink) {
    for (int k=0;k<4;++k)
        if (ink==inks[k]) return accents.colors[lamp][bank-11][k];
    return generated::assets::roomPalette[(bank-10)*16+ink];
}
}
#endif
