#pragma once
#include "renderer.hpp"
#include <algorithm>
#include <cmath>
namespace ml {
struct FollowCamera {
    Vec2 target{},sightLead{};
    float height{12.55f}, goal{12.55f}, angle{PI*.25f};
    bool ready{};
    void reset(){ready=false;sightLead={};}
    void zoom(float wheel) {
        goal=std::clamp(goal*std::exp(-wheel*.105f),4.35f,18.3f);
    }
    Camera3D update(const Player& p,float dt,float kick,float seconds,float motionScale=1.f){
        Vec2 lead=p.vel*.052f;
        if(lengthSq(lead)>.28f)lead=normalized(lead)*.53f;
        const bool rifle=p.diver==Diver::Sable;
        // Let longer shots read at the upper and lower edges. Settle gently
        // when the gun turns. Reduced motion keeps the focus on the feet.
        const auto aim=rifle && p.hp>0 && p.action!=Action::Dash ? dir(p.yaw)*1.06f : Vec2{};
        sightLead+=(aim-sightLead)*(1.f-std::exp(-dt*5.4f));
        Vec2 goalPos=p.pos+(lead+sightLead)*motionScale;
        if(!ready||dist(target,goalPos)>7.f){target=goalPos;height=goal;ready=true;}
        target+=(goalPos-target)*(1.f-std::exp(-dt*13.2f));
        height+=(goal-height)*(1.f-std::exp(-dt*10.f));
        float k=std::clamp(kick,0.f,1.f)*motionScale;
        Vec2 shake={std::cos(seconds*103.f)+.5f*std::sin(seconds*77.f),std::sin(seconds*141.f)};
        float aspect=float(GetScreenWidth())/std::max(GetScreenHeight(),1);
        float size=height*std::max(1.f,1.49f/std::max(.5f,aspect));
        if(rifle)size*=1.f+.105f*std::clamp((height-5.f)/5.f,0.f,1.f)*std::clamp((18.3f-height)/3.f,0.f,1.f);
        return isometricCamera(target+shake*(.066f*k),size*(1.f-.008f*k),1.07f,angle);
    }
};
} // namespace ml
