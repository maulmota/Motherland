#pragma once
#include "geo.hpp"
#include "themes.hpp"
#include <algorithm>
#include <cmath>

namespace ml {
// Scene-linear radiance. The sky key and the depth map always share a direction.
// No grade is applied to the final frame, keeping elemental colors and UI stable.
struct Atmosphere {
    Theme theme;
    Vector3 sun, key, sky, bounce, farDust;
    Vector3 airShadow, airLight;
    Vector2 wind;
};
constexpr Atmosphere atmosphereFor(Theme theme){
    switch(theme){
    case Theme::Brine:
        return {theme,
            {.31f,.738f,-.60f}, {.135f,.279f,.334f}, {.029f,.073f,.102f},
            {.102f,.041f,.011f}, {.010f,.038f,.052f},
            {.00053f,.0023f,.0036f}, {.0029f,.0069f,.0080f}, {1.86f,-.75f}};
    case Theme::Glass:
        return {theme,
            {.62f,.509f,-.595f}, {.489f,.285f,.156f}, {.093f,.058f,.167f},
            {.096f,.035f,.083f}, {.053f,.028f,.066f},
            {.0026f,.0010f,.0043f}, {.0095f,.0055f,.0028f}, {-.36f,.68f}};
    case Theme::Graveyard:
        return {theme,
            {-.733f,.624f,.269f}, {.174f,.223f,.346f}, {.045f,.053f,.074f},
            {.166f,.067f,.018f}, {.048f,.035f,.017f},
            {.0015f,.0014f,.0016f}, {.0078f,.0052f,.0018f}, {-.84f,-.22f}};
    default:
        return {Theme::Salt,
            {-.469f,.805f,-.363f}, {.19f,.244f,.292f}, {.040f,.059f,.085f},
            {.075f,.028f,.013f}, {.028f,.020f,.016f},
            {.00094f,.0015f,.00235f}, {.006f,.0036f,.0022f}, {.72f,-.29f}};
    }
}

// Shared with the procedural material and air paths in world.frag and salt.frag.
static_assert(int(Theme::Salt)==0 && int(Theme::Brine)==1 &&
              int(Theme::Glass)==2 && int(Theme::Graveyard)==3);

// One repeating 35 m world cell follows the camera. Particles fade before
// crossing its edges. No emitter history, random state or simulation events.
inline void drawWeather(Geo& traces,Geo& smoke,const Atmosphere& air,
                        Vector3 center,Vector3 right,Vector3 up,float seconds){
    auto rand01=[](int v){
        uint32_t x=uint32_t(v); x^=x>>16; x*=0x7feb352dU;x^=x>>15;x*=0x846ca68bU;x^=x>>16;
        return float(x&0xffff)/65535.f;
    };
    auto wrap=[](float x){return x-std::floor(x/35.f+.5f)*35.f;};
    for(int i=0;i<340;i++){
        const float speed=rand01(i+716);
        const float offset=rand01(11*i)*20.f;
        const float t=seconds*(.42f+.65f*speed)+offset;
        const float slide=air.theme==Theme::Salt?.74f*t:air.wind.x*t;
        const float drift=air.theme==Theme::Salt?-.3f*t:air.wind.y*t;
        const float x=wrap(35*rand01(29*i)-center.x+slide);
        const float z=wrap(35*rand01(113*i)-center.z+drift+.16f*std::cos(t));
        const float k=std::clamp((17.4f-std::max(std::abs(x),std::abs(z)))*.5f,0.f,1.f);
        const float y=.22f+5.f*rand01(i+187)+.23f*std::sin(t);
        Vector3 p={center.x+x,y,center.z+z};
        if(air.theme==Theme::Salt){
            const Vector3 dx=right*(.009f+.013f*speed),dy=up*.0085f;
            Mat m{i%6?Color{142,194,205,139}:Color{255,137,53,240},k*(.15f+.72f*speed)*(1.1f+.4f*std::sin(t*2.3f)),Surface::Unlit};
            traces.quad(p-dx-dy,p+dx-dy,p+dx+dy,p-dx+dy,m);
            continue;
        }
        if(k<=0.f)continue;
        if(air.theme==Theme::Glass){
            // Sunlight catches only the leading edge of wind-blown mica.
            const float glitter=std::max(0.f,std::cos(3.5f*t+offset));
            const float pulse=glitter*glitter*glitter*glitter;
            const Vector3 dx=right*(.007f+speed*.013f+pulse*.018f),dy=up*(.008f+.009f*pulse);
            Mat m{i%3?Color{255,203,122,142}:Color{186,160,240,165},
                  .11f+1.4f*pulse*pulse,Surface::Unlit};
            m.color.a=static_cast<unsigned char>(m.color.a*k);
            traces.quad(p-dx,p+dy,p+dx,p-dy,m);
            continue;
        }
        // A falling curtain of rain over the canals. At the foundry the same
        // bounded budget is split between rising iron sparks and tumbling ash.
        const bool rain=air.theme==Theme::Brine;
        const bool flake=!rain && i%3!=0;
        const float age=seconds*(rain?1.68f+.69f*speed:flake?.21f:.43f)*(.72f+.34f*speed)+offset;
        const float u=age-std::floor(age);
        const float life=k*std::min(1.f,6.f*std::min(u,1.f-u));
        p.y=.16f+5.65f*((rain || flake)?1.f-u:u);
        const auto fade=[&](int alpha){return static_cast<unsigned char>(float(alpha)*life);};
        if(flake){
            const Vector3 dx=(right*std::cos(t*2.f)+up*std::sin(t*2.f))*(.012f+.019f*speed);
            const Vector3 dy=(up*std::cos(t*2.f)-right*std::sin(t*2.f))*(.005f+.008f*std::abs(std::sin(t)));
            Mat ash{{146,137,128,fade(111)},.21f,Surface::Unlit};
            smoke.quad(p-dx-dy,p+dx-dy,p+dx+dy,p-dx+dy,ash);
        }else{
            const Vector3 dx=right*(rain?.0088f:.009f);
            const Vector3 tail=rain?Vector3{-.044f,.176f+.12f*speed,.025f}:
                                    Vector3{.016f,-.023f-.042f*speed,.014f};
            Mat head{rain?Color{156,222,244,fade(87)}:Color{255,154,63,fade(225)},
                     rain?.23f+.27f*speed:.64f+1.46f*speed,Surface::Unlit};
            Mat end=head;end.color.a=0;
            traces.quad(p-dx,p+dx,p+tail+dx,p+tail-dx,head,head,end,end);
        }
    }
}
} // namespace ml
