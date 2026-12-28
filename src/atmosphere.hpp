#pragma once
#include "geo.hpp"
#include "map.hpp"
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
    case Theme::Frost:
        return {theme,
            {-.761f,.596f,-.256f}, {.331f,.426f,.554f}, {.088f,.127f,.192f},
            {.106f,.056f,.031f}, {.051f,.094f,.152f},
            {.0011f,.0020f,.0033f}, {.0042f,.0067f,.0101f}, {1.68f,-.77f}};
    case Theme::Rain:
        return {theme,
            {.232f,.779f,-.583f}, {.144f,.161f,.304f}, {.043f,.054f,.112f},
            {.139f,.043f,.081f}, {.025f,.035f,.084f},
            {.00125f,.0016f,.0038f}, {.0037f,.0053f,.010f}, {3.63f,-1.84f}};
    default:
        return {Theme::Salt,
            {-.469f,.805f,-.363f}, {.19f,.244f,.292f}, {.040f,.059f,.085f},
            {.075f,.028f,.013f}, {.028f,.020f,.016f},
            {.00094f,.0015f,.00235f}, {.006f,.0036f,.0022f}, {.72f,-.29f}};
    }
}

// Shared with the procedural material and air paths in world.frag and salt.frag.
static_assert(int(Theme::Salt)==0 && int(Theme::Brine)==1 &&
              int(Theme::Glass)==2 && int(Theme::Graveyard)==3 &&
              int(Theme::Frost)==4 && int(Theme::Rain)==5);

// Also identified by height in world.frag. A flooded street and the deeper
// water behind a kerb receive the same shower, 285 mm apart.
inline constexpr float FloodWaterY=-.285f;

namespace precipitation {
inline float sample(std::uint32_t x) {
    x^=x>>16; x*=0x7feb352dU; x^=x>>15; x*=0x846ca68bU; x^=x>>16;
    return float(x>>8)*(1.f/16777216.f);
}
inline float wrap(float x) {return x-std::floor(x/40.f+.5f)*40.f;}
inline float fade(float x,float z) {
    return std::clamp((20.f-std::max(std::abs(x),std::abs(z)))*.36f,0.f,1.f);
}
inline unsigned char opacity(float strength) {
    return static_cast<unsigned char>(std::clamp(strength,0.f,255.f));
}

// Drift continuously in world space. Fine powder and the larger tumbling
// flakes have different terminal velocities but share the same gust front.
inline void snow(Geo& traces,Geo& smoke,const Atmosphere& air,Vector3 center,
                 Vector3 right,Vector3 up,float seconds,bool high) {
    const float gust=.81f*std::sin(.84f*seconds)+.32f*std::sin(1.57f*seconds);
    const int flakes=high?1360:704;
    for(int i=0;i<flakes;++i) {
        const auto seed=std::uint32_t(i)*571u;
        const float speed=sample(seed+17),phase=sample(seed+35)*2.f*PI;
        const float t=seconds*(.66f+.52f*speed);
        const float age=seconds*(.119f+.138f*speed)+sample(seed+47);
        const float u=age-std::floor(age);
        const float twist=std::sin(1.96f*t+phase);
        const float x=wrap(40.f*sample(seed+21)-center.x+air.wind.x*(t+gust)+.32f*twist);
        const float z=wrap(40.f*sample(seed+31)-center.z+air.wind.y*(t+gust)+.39f*std::cos(t+phase));
        const float life=fade(x,z)*std::min(1.f,8.f*std::min(u,1.f-u));
        const float height=.08f+7.6f*(1.f-u)+.087f*twist;
        const Vector3 p{center.x+x,height,center.z+z};
        const float size=.011f+.031f*speed*speed;
        const Vector3 dx=right*size;
        const Vector3 dy=up*(size*(.66f+.47f*std::abs(twist)));
        const Color c={218,239,255,opacity(life*(115.f+98.f*speed))};
        if(i%5==0) {
            // Needle ice catches the blue key for a fraction of a revolution.
            const Mat glint{c,.22f+.78f*twist*twist,Surface::Unlit};
            traces.quad(p-dx,p+dy,p+dx,p-dy,glint);
        } else {
            const Mat snowflake{c,.49f+.16f*speed,Surface::Unlit};
            const auto tilt=dx+dy*(.57f*twist);
            smoke.quad(p-tilt,p+dy,p+tilt,p-dy,snowflake);
        }
    }
    // Scouring spindrift stays low. A two-sided feather on each short ribbon
    // gives it a soft crest without sprites, texture lookups or particle state.
    for(int i=0;i<(high?92:42);++i) {
        const float t=seconds*(.47f+.22f*sample(43*i+7))+sample(117*i+3);
        const float u=t-std::floor(t);
        const float shift=seconds*(1.26f+.44f*sample(18*i+9))+gust;
        const float x=wrap(40.f*sample(31*i+4)-center.x+air.wind.x*shift);
        const float z=wrap(40.f*sample(57*i+8)-center.z+air.wind.y*shift);
        const float pulse=std::sin(PI*u);
        const Vector3 p={center.x+x,.108f+.157f*pulse,center.z+z};
        const Vector3 d=Vector3{air.wind.x,0,air.wind.y}*(.26f+.49f*sample(17*i+91));
        const Vector3 h={0,.038f+.069f*pulse,0};
        const Mat white{{175,212,243,opacity(fade(x,z)*pulse*33.f)},.49f,Surface::Unlit};
        const Mat clear{{175,212,243,0},.53f,Surface::Unlit};
        for(float s:{-1.f,1.f}) {
            smoke.tri(p-d,p,p+h*s,clear,white,clear);
            smoke.tri(p,p+d,p+h*s,white,clear,clear);
        }
    }
}

// Each short exposure ends at a fixed point on the street. A new hash for
// each fall prevents rain tracing the same lines over and over. Use the
// renderer's cached tile mask only for splash height, never simulation RNG.
inline void monsoon(Geo& traces,const Atmosphere& air,Vector3 center,Vector3 right,
                    Vector3 up,float seconds,const Map* map,bool high) {
    const float gust=1.f+.22f*std::sin(1.13f*seconds)+.12f*std::sin(.59f*seconds);
    const Vector3 wind{air.wind.x*gust,0,air.wind.y*gust};
    const int drops=high?2064:1096;
    for(int i=0;i<drops;++i) {
        const auto id=std::uint32_t(i)*0x9e3779b9u;
        const float speed=sample(id+421);
        const float rate=1.66f+.94f*speed;
        const float t=rate*seconds+sample(id+137);
        const float cycle=std::floor(t),u=t-cycle;
        const auto seed=id+std::uint32_t(int(cycle))*8179u;
        const float x=wrap(40.f*sample(seed+13)-center.x);
        const float z=wrap(40.f*sample(seed+73)-center.z);
        const float edge=fade(x,z);
        Vector3 hit={center.x+x,.011f,center.z+z};
        if(map) {
            const auto tile=map->tile(int(std::floor(hit.x)),int(std::floor(hit.z)));
            if(tile==Tile::Block && u>=.85f)continue;
            if(!isFloor(tile) && tile!=Tile::Block)hit.y+=FloodWaterY;
        }
        if(u<.85f) {
            const Vector3 velocity=wind-Vector3{0,8.4f*rate,0};
            const Vector3 p=hit-velocity*((.85f-u)/rate);
            const Vector3 tail=velocity*(-.020f-.011f*speed);
            const float skew=Vector3DotProduct(tail,right)/std::max(.14f,Vector3DotProduct(tail,up));
            const auto dx=(right-up*skew)*(.006f+.0045f*speed);
            const float alpha=edge*std::min(1.f,12.f*u)*(52.f+62.f*speed);
            const Mat head{{174,209,255,opacity(alpha)},.28f+.29f*speed,Surface::Unlit};
            const Mat end{{132,183,252,0},.22f,Surface::Unlit};
            traces.quad(p-dx,p+dx,p+tail+dx*.48f,p+tail-dx*.48f,head,head,end,end);
        } else if(map && i%3==0) {
            // A crown of spray kicks back from the impact point. Broad
            // expanding wavelets are shaded directly in the water material.
            const float age=(u-.85f)/.15f;
            const float arc=4.f*age*(1.f-age);
            const Mat glint{{185,227,255,opacity(edge*arc*151.f)},.49f,Surface::Unlit};
            const Mat clear{{143,201,255,0},.24f,Surface::Unlit};
            for(float s:{-1.f,1.f}) {
                const auto tip=hit+right*(s*(.016f+.071f*age))+Vector3{0,(.047f+.083f*speed)*arc,0};
                traces.tri(hit,tip-right*.013f,tip+right*.013f,clear,glint,glint);
            }
        }
    }
}
} // namespace precipitation

// One repeating 35 m world cell follows the camera. Particles fade before
// crossing its edges. No emitter history, random state or simulation events.
inline void drawWeather(Geo& traces,Geo& smoke,const Atmosphere& air,
                        Vector3 center,Vector3 right,Vector3 up,float seconds,
                        const Map* map=nullptr,bool high=true){
    if(air.theme==Theme::Frost)return precipitation::snow(traces,smoke,air,center,right,up,seconds,high);
    if(air.theme==Theme::Rain)return precipitation::monsoon(traces,air,center,right,up,seconds,map,high);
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
