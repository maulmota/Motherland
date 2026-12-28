#pragma once
#include "camera.hpp"
#include "locomotion.hpp"
#include "ui.hpp"
#include "rail.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
namespace ml {
inline void localObjective(State& state,const Map& map,int slot) {
    if(slot>=0 && slot<MaxPlayers && state.phase==RunPhase::Travel && state.players[slot].active) {
        auto dest=map.rooms[std::clamp(state.room,0,RoomCount-1)].center;
        state.objective=map.pathWaypoint(state.players[slot].pos,dest);
    }
}
inline Vec2 screenVector(float x,float y,const Camera3D& view) {
    const Vec2 down=normalized({view.position.x-view.target.x,view.position.z-view.target.z});
    return Vec2{down.z,-down.x}*x+down*y;
}
// Sample devices at display rate and hold short edges until exactly one simulation tick sees them.
class Controls {
    Input next{};
    float aim{};
    bool stick{},trigger{};
public:
    void clear(){ next={};trigger=IsGamepadAvailable(0)&&GetGamepadAxisMovement(0,GAMEPAD_AXIS_LEFT_TRIGGER)>.1f; }
    void choose(int value){ next.choice=static_cast<int8_t>(value); }
    bool usingPad()const{return stick;}
    float heading()const{return aim;}
    void poll(const Player& p,const Camera3D& camera){
        const Vector2 m=GetMouseDelta();
        const bool pad=IsGamepadAvailable(0);
        auto axis=[&](int n){return pad?GetGamepadAxisMovement(0,n):0.f;};
        auto down=[&](int n){return pad && IsGamepadButtonDown(0,n);};
        auto press=[&](int n){return pad && IsGamepadButtonPressed(0,n);};
        const float x=float(IsKeyDown(KEY_D))-float(IsKeyDown(KEY_A));
        const float y=float(IsKeyDown(KEY_S))-float(IsKeyDown(KEY_W));
        auto padMove=screenVector(axis(GAMEPAD_AXIS_LEFT_X),axis(GAMEPAD_AXIS_LEFT_Y),camera);
        auto padAim=screenVector(axis(GAMEPAD_AXIS_RIGHT_X),axis(GAMEPAD_AXIS_RIGHT_Y),camera);
        const bool strike=down(GAMEPAD_BUTTON_RIGHT_FACE_LEFT)||axis(GAMEPAD_AXIS_RIGHT_TRIGGER)>.10f;
        const bool power=axis(GAMEPAD_AXIS_LEFT_TRIGGER)>.10f;
        const bool padEdge=press(GAMEPAD_BUTTON_LEFT_THUMB)||press(GAMEPAD_BUTTON_RIGHT_FACE_DOWN)||press(GAMEPAD_BUTTON_RIGHT_FACE_UP)||
            press(GAMEPAD_BUTTON_RIGHT_TRIGGER_1)||press(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT)||
            press(GAMEPAD_BUTTON_LEFT_TRIGGER_1)||press(GAMEPAD_BUTTON_LEFT_FACE_LEFT)||
            press(GAMEPAD_BUTTON_LEFT_FACE_UP)||press(GAMEPAD_BUTTON_LEFT_FACE_RIGHT)||press(GAMEPAD_BUTTON_LEFT_FACE_DOWN);
        if(pad&&(lengthSq(padMove)>.065f||lengthSq(padAim)>.08f||strike||power||padEdge))stick=true;
        if(!pad||m.x*m.x+m.y*m.y>2||x||y||IsMouseButtonPressed(MOUSE_BUTTON_LEFT)||IsMouseButtonPressed(MOUSE_BUTTON_RIGHT))stick=false;
        auto move=screenVector(x,y,camera);
        if(stick && lengthSq(padMove)>.055f)move=normalized(padMove)*std::min(1.f,(length(padMove)-.22f)*1.35f);
        if(lengthSq(move)>1.f)move=normalized(move);
        if(stick){
            if(lengthSq(padAim)>.11f)aim=yaw(padAim);
            else if(lengthSq(move)>.025f)aim=yaw(move);
            else aim=p.yaw;
        } else {
            auto ray=GetScreenToWorldRay(GetMousePosition(),camera);
            if(std::abs(ray.direction.y)>.001f){
                const auto at=ray.position+ray.direction*((.52f-ray.position.y)/ray.direction.y);
                Vec2 desired{at.x-p.pos.x,at.z-p.pos.z};
                if(lengthSq(desired)>.03f)aim=yaw(desired);
            }
        }
        next.move=move; next.aim=aim;
        next.attack|=IsMouseButtonDown(MOUSE_BUTTON_LEFT)||strike||IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        next.cast|=IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)||press(GAMEPAD_BUTTON_RIGHT_FACE_UP)||(power&&!trigger);
        next.interact|=IsKeyDown(KEY_E)||down(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT);
        next.dash|=IsKeyPressed(KEY_SPACE)||press(GAMEPAD_BUTTON_RIGHT_FACE_DOWN)||press(GAMEPAD_BUTTON_RIGHT_TRIGGER_1);
        next.summon=IsKeyDown(KEY_B)||(down(GAMEPAD_BUTTON_LEFT_TRIGGER_1)&&down(GAMEPAD_BUTTON_LEFT_THUMB));
        next.callRoute|=IsKeyPressed(KEY_G)||(!next.summon&&press(GAMEPAD_BUTTON_LEFT_THUMB));
        next.ultimate|=IsKeyPressed(KEY_R)||press(GAMEPAD_BUTTON_LEFT_FACE_DOWN);
        next.cycle|=IsKeyPressed(KEY_Q)||(!next.summon&&press(GAMEPAD_BUTTON_LEFT_TRIGGER_1));
        constexpr int buttons[]={GAMEPAD_BUTTON_LEFT_FACE_LEFT,GAMEPAD_BUTTON_LEFT_FACE_UP,GAMEPAD_BUTTON_LEFT_FACE_RIGHT};
        for(int i=0;i<3;i++)if(IsKeyPressed(KEY_ONE+i)||IsKeyPressed(KEY_KP_1+i)||press(buttons[i]))next.element=int8_t(i);
        trigger=power;
    }
    Input take(){
        const auto input=next;
        next.cast=next.dash=next.cycle=next.ultimate=next.proceed=next.callRoute=false;
        next.choice=-1;next.element=-1;
        return input;
    }
    void finishFrame(){next.attack=false;next.interact=false;}
};
// A sight projects the local facing into the same map and target volumes as
// the shot. It follows the visible bodies without claiming any future hit.
struct Sight {
    RailTrace trace{};
    bool pierce{},power{};
};
inline Sight railSight(const State& s,const Map& map,const Player& p){
    const bool power=p.action==Action::Cast && p.phase<diverCastPhase(p.diver);
    const bool firing=p.action==Action::Attack && p.phase<diverAttackPhase(p.diver,p.combo);
    const bool next=(p.action==Action::Attack || p.chain>0.f) && p.combo==1;
    const bool pierce=!power && (firing?p.combo==2:next);
    return {traceRail(s,map,p,power,pierce,p.charge),pierce||power,power};
}

class DamageText {
    struct Number{
        Vec2 pos;float age,amount,drift;Element element;bool hurt;float height,lift;
        std::uint32_t target;
    };
    std::array<Number,56> numbers{};
    size_t index{};
    Font digits{};
public:
    DamageText(){
        digits=LoadFontEx("assets/fonts/IBMPlexMono-Medium.ttf",54,nullptr,0);
        if(digits.texture.id)SetTextureFilter(digits.texture,TEXTURE_FILTER_BILINEAR);
    }
    ~DamageText(){ if(digits.texture.id&&digits.texture.id!=GetFontDefault().texture.id)UnloadFont(digits); }
    void clear(){numbers={};index=0;}
    void update(const State& state,float dt,int slot) {
        for(auto& n:numbers)n.age+=dt;
        int written=0;
        for(int i=0;i<state.eventCount && written<13;i++){
            auto& e=state.events[i];
            // A Chain is a visual connection. The paired Hit owns the amount,
            // including the target's armour or damage modifier.
            if(e.slot!=slot || (e.kind!=EventKind::Hit && e.kind!=EventKind::Hurt) || e.value<1.f)continue;
            // Scatter pellets and multi-contact strikes read as one amount
            // at their victim. Individual incoming hits stay separate. Don't
            // restart the lifetime, which could pin a number above a boss.
            if(e.kind==EventKind::Hit && e.id) {
                auto n=std::find_if(numbers.begin(),numbers.end(),[&](const auto& q){
                    return !q.hurt && q.target==e.id && q.element==e.element && q.age<.095f;
                });
                if(n!=numbers.end()){n->amount+=e.value;continue;}
            }
            float anchor=1.25f;
            if(e.kind==EventKind::Hit)for(int j=0;j<state.enemyCount;j++) {
                const auto& enemy=state.enemies[j];
                if(enemy.id==e.id && enemy.kind!=EnemyKind::Boss && enemy.hp>0){
                    anchor=healthBarY(enemy.kind);break;
                }
            }
            // One identical area hit can cover a tight pile. Keep a single
            // local value in each cluster so numbers do not paint over the
            // impact or imply that the same target was struck several times.
            bool duplicate=false;
            if(e.kind==EventKind::Hit && e.value>68.f){
                for(int j=1;j<=written;j++){
                    const auto& other=numbers[(index+numbers.size()-j)%numbers.size()];
                    if(!other.hurt && other.element==e.element && std::abs(other.amount-e.value)<.1f &&
                       dist(other.pos,e.to)<1.23f){duplicate=true;break;}
                }
            }
            if(duplicate)continue;
            float side=float((e.id*1103515245u+state.tick)%100)/100.f-.5f;
            numbers[index++%numbers.size()]={e.to,0,e.value,side,e.element,e.kind==EventKind::Hurt,anchor,0.f,e.id};written++;
        }
    }
    void draw(const Camera3D& view,const State& state,int slot){
        if(slot<0 || slot>=MaxPlayers)return;
        const auto& owner=state.players[slot];
        const auto body=DiverBounds::project(view,owner);
        const float hud=std::min(GetScreenWidth()/1600.f,GetScreenHeight()/900.f);
        if(hud<=0.f)return;
        // Keep the amount above any health strip it crosses. Preserve that
        // upward displacement for the rest of its short life to prevent jitter.
        std::array<Rectangle,MaxEnemies+1> occupied{};
        int total=0;
        if(body.box.width>0)occupied[total++]=body.box;
        for(int j=0;j<state.enemyCount;j++){
            const auto& e=state.enemies[j];
            if(e.hp<=0 || e.action==EnemyAction::Dead)continue;
            if(e.kind==EnemyKind::Boss){
                occupied[total++]={GetScreenWidth()*.5f-289*hud,20*hud,578*hud,65*hud};
                continue;
            }
            const bool elite=e.kind==EnemyKind::Elite;
            const bool radio=state.call.marks(e.id);
            if(!elite && !radio && e.hp>=e.maxHp && e.hurt<=0.f)continue;
            const auto at=GetWorldToScreen({e.pos.x,healthBarY(e.kind),e.pos.z},view);
            const float radius=hud*((elite||radio)?59.f:27.f);
            const float top=radio?45.f:elite?34.f:4.f;
            const bool captain=e.id==state.grid.raidTarget;
            const bool key=radio || elite || captain || (owner.focus==e.id && owner.trait>0);
            const float y=body.strip({at.x/hud,at.y/hud},captain?112.f:key?65.f:25.f,hud,key?45.f:0.f);
            occupied[total++]={at.x-radius,(y-top)*hud,2*radius,(top+11.f)*hud};
        }
        std::sort(occupied.begin(),occupied.begin()+total,[](Rectangle a,Rectangle b){return a.y>b.y;});
        const float scale=std::clamp(GetScreenHeight()/1000.f,.79f,2.5f);
        std::array<Rectangle,56> labels{};
        int shown=0;
        // Newer contacts get first choice. Suppress overlapping old values
        // instead of letting them climb toward unrelated distant targets.
        for(size_t i=0;i<numbers.size();++i){
            auto& n=numbers[(index+numbers.size()-1-i)%numbers.size()];
            if(n.amount<=0 || n.age>.52f)continue;
            const float t=n.age/.52f;
            Vector2 p=GetWorldToScreen({n.pos.x,n.height+.56f*t,n.pos.z},view);
            if(p.x<0 || p.x>GetScreenWidth() || p.y<0 || p.y>GetScreenHeight())continue;
            float weight=n.amount>=125.f?1.46f:n.amount>52.f?1.16f:1.f;
            float size=std::round(scale*(n.hurt?23:19)*weight*(1+.27f*std::exp(-17*t)));
            Color color=n.hurt?Color{255,99,80,255}:n.element==Element::Arc?Color{168,239,255,255}:
                n.element==Element::Fire?Color{255,211,151,255}:Color{216,185,255,255};
            if(!n.hurt && owner.diver==Diver::Mote)
                color=n.element==Element::Arc?Color{163,241,255,255}:
                      n.element==Element::Fire?Color{214,181,255,255}:Color{255,220,140,255};
            float opacity=std::min(1.f,(1-t)*2.5f);
            char msg[16];std::snprintf(msg,sizeof(msg),"%d",int(std::round(n.amount)));
            const float width=MeasureTextEx(digits,msg,size,0).x;
            p.x=std::round(p.x+scale*n.drift*(30*t+12)-width*.5f);
            const float start=p.y-(t*27+5)*scale-size;
            p.y=start-n.lift;
            for(int j=0;j<total;j++) {
                const auto& bar=occupied[j];
                if(p.x>bar.x+bar.width || p.x+width<bar.x)continue;
                if(p.y<bar.y+bar.height && p.y+size>bar.y)
                    p.y=bar.y-size-2.f;
            }
            n.lift=std::max(n.lift,start-p.y);
            if(!n.hurt && n.lift>scale*54.f)continue;
            p.y=std::round(p.y);
            const Rectangle box{p.x-2.f,p.y-1.f,width+4.f,size+2.f};
            if(!n.hurt && std::any_of(labels.begin(),labels.begin()+shown,
                    [&](Rectangle other){return CheckCollisionRecs(box,other);})){
                n.age=.53f;
                continue;
            }
            labels[shown++]=box;
            if(n.amount>=125.f){
                DrawTextEx(digits,msg,{p.x-1,p.y-1},size,0,Fade(BLACK,.72f*opacity));
                DrawTextEx(digits,msg,{p.x+1,p.y+2},size,0,Fade(BLACK,.83f*opacity));
            }
            DrawTextEx(digits,msg,{p.x+1,p.y+1},size,0,Fade(BLACK,.84f*opacity));
            DrawTextEx(digits,msg,p,size,0,Fade(color,.91f*opacity));
        }
    }
};
// Draw the fraction after the latest 60 Hz boundary. Velocity comes from the
// resolved step. The maximum lookahead is one tick, never a new action or hit.
inline void advancePose(State& s,const Map& map,float elapsed) {
    s.eventCount=0;
    if(s.tick==0 || (s.phase!=RunPhase::Combat && s.phase!=RunPhase::Travel))return;
    const float dt=std::clamp(elapsed,0.f,TickDt);
    const auto phase=[dt](float f,float duration){
        return duration>.0001f?std::min(1.f,f+dt/duration):f;
    };
    const auto offset=[dt](Vec2 speed,float limit){
        const Vec2 d=speed*dt;
        return lengthSq(d)>limit*limit ? normalized(d)*limit : d;
    };
    for(auto& p:s.players){
        if(!p.active||p.hp<=0.f)continue;
        const bool dash=p.action==Action::Dash;
        const Vec2 from=p.pos;
        if(p.action!=Action::Idle){
            Vec2 d=offset(p.vel,dash?.72f:.21f);
            if(dash && p.diver==Diver::Mote)d={};
            else if(dash && p.duration>.001f){
                // The dash covers a quadratic distance. Derive the next
                // segment from the previous one, including time to touchdown.
                const float a=std::max(0.f,1.f-p.phase);
                d=d*(std::max(0.f,2.f*a-dt/p.duration)/(2.f*a+TickDt/p.duration));
            }
            p.pos=map.move(from,d);
            if(!dash)p.stride=std::fmod(p.stride+dist(from,p.pos),3.2f);
        }
        p.phase=phase(p.phase,p.duration);
        p.chain=std::max(0.f,p.chain-dt);
    }
    for(int i=0;i<s.enemyCount;i++) {
        auto& e=s.enemies[i];
        if(e.action!=EnemyAction::Chase)e.phase=phase(e.phase,e.duration);
        if(e.action==EnemyAction::Dead||lengthSq(e.vel)<.0001f)continue;
        const Vec2 from=e.pos;
        e.pos=map.move(from,offset(e.vel,e.action==EnemyAction::Strike?.54f:.18f),e.radius);
        e.stride=std::fmod(e.stride+dist(from,e.pos),25.6f);
    }
    for(int i=0;i<s.hazardCount;i++){
        auto& h=s.hazards[i];
        h.phase=phase(h.phase,h.duration);
        if(h.kind==HazardKind::Bolt){
            const auto end=h.pos+offset(h.vel,.42f);
            if(map.clearSegment(h.pos,end))h.pos=end;
        }
    }
}

// Give overlapping partners a shoulder's width without pushing the person
// holding the controls. Only the displayed copy, its pose and its world labels
// move. The host and guest still use the real positions for all interactions.
struct PartySpacing {
    std::array<Vec2,MaxPlayers> offset{};
    void clear(){offset={};}
    void update(State& s,const Map& map,int local,float dt) {
        if(local<0 || local>=MaxPlayers || !s.players[local].active){clear();return;}
        constexpr float shoulder=.84f,limit=.86f;
        auto bound=[](Vec2 v,float radius){
            const float n=lengthSq(v);
            return n>radius*radius?v*(radius/std::sqrt(n)):v;
        };
        // One partner to each side, one behind. Only used at a near-exact
        // tie. Otherwise preserve the relative order of approaching bodies.
        constexpr std::array<Vec2,4> home{{{}, {-.85f,.53f}, {-.707f,-.707f}, {.53f,-.85f}}};
        auto seat=[&](int i){return i==local?0:1+i-int(i>local);};
        std::array<Vec2,MaxPlayers> goal{};
        std::array<bool,MaxPlayers> alive{};
        int count=0;
        for(int i=0;i<MaxPlayers;i++){
            const auto& p=s.players[i];
            alive[i]=p.active && p.hp>0 && p.action!=Action::Down;
            count+=alive[i];
            if(i==local || !alive[i] || (p.diver==Diver::Mote && p.action==Action::Dash))offset[i]={};
            if(p.action!=Action::Dash)goal[i]=offset[i]*.68f;
        }
        if(count<2){clear();return;}
        // Project the six possible pair constraints. A crossing or dash can
        // briefly overlap. Never flip sides in a single display frame.
        for(int pass=0;pass<4;pass++)for(int i=0;i<MaxPlayers;i++)for(int j=0;j<i;j++){
            if(!alive[i]||!alive[j])continue;
            const auto& a=s.players[i];const auto& b=s.players[j];
            if(a.action==Action::Dash || b.action==Action::Dash)continue;
            const auto d=(a.pos-b.pos)+(goal[i]-goal[j]);
            const float gap=length(d);
            if(gap>=shoulder)continue;
            const auto axis=gap>.055f?d/gap:normalized(home[seat(i)]-home[seat(j)]);
            const auto push=axis*((shoulder-gap)*((i==local||j==local)?1.f:.5f));
            if(i!=local)goal[i]=bound(goal[i]+push,limit);
            if(j!=local)goal[j]=bound(goal[j]-push,limit);
        }
        const bool finished=s.phase==RunPhase::Victory||s.phase==RunPhase::Defeat;
        const float step=finished?0.f:std::clamp(dt,0.f,.05f);
        const float ease=1.f-std::exp(-32.f*step);
        for(int i=0;i<MaxPlayers;i++){
            if(i==local||!alive[i])continue;
            auto& p=s.players[i];
            Vec2 correction=offset[i]+bound((goal[i]-offset[i])*ease,step*5.25f);
            if(lengthSq(correction)<1e-7f){offset[i]={};continue;}
            // Avoid pulling the rendered boots through a solid boss or
            // through a corner. Give up the offset before moving the map.
            if(bossFight(s))for(int n=0;n<s.enemyCount;n++){
                const auto& e=s.enemies[n];
                if(e.kind!=EnemyKind::Boss || e.hp<=0)continue;
                auto out=p.pos-e.pos;
                const float r=length(out);
                if(r<.001f){correction={};break;}
                out/=r;
                const float room=std::max(0.f,r-e.radius-.52f);
                correction-=out*std::min(0.f,dot(correction,out)+room);
            }
            const auto q=map.move(p.pos,correction);
            const auto shift=q-p.pos;
            if(lengthSq(shift)>limit*limit+.0001f || !map.clearSegment(p.pos,q,.38f)){
                offset[i]={};continue;
            }
            offset[i]=shift;
            // Only body-bound events follow a nudged actor. A chain can be
            // credited to this player while both ends belong to enemies.
            for(int n=0;n<s.eventCount;n++){
                auto& e=s.events[n];
                if(e.slot!=i)continue;
                // Move a staff launch with its owner. Leave split rays and
                // impact-only spells at their confirmed world positions.
                const bool spell=e.kind==EventKind::Spell && (e.value<=1.f || e.value==4.f);
                if(p.diver==Diver::Mote && (spell || e.kind==EventKind::Cast || e.kind==EventKind::Ultimate)
                   && lengthSq(e.from-p.pos)<.25f){
                    if(e.from==e.to)e.to+=shift;
                    e.from+=shift;
                }
                if((e.kind==EventKind::Hit||e.kind==EventKind::Kill||e.kind==EventKind::Rail||e.kind==EventKind::Quake)
                   && lengthSq(e.from-p.pos)<.25f)
                    e.from+=shift;
                if(e.kind==EventKind::Dash && lengthSq(e.from-p.pos)<.36f){
                    e.from+=shift;e.to+=shift;
                }
                if((e.kind==EventKind::Hurt||e.kind==EventKind::Pickup) && lengthSq(e.to-p.pos)<.25f)
                    e.to+=shift;
            }
            p.pos=q;
        }
    }
};

// Ease toward the front of a dense pack. Ignore far-away mobs, keep the
// same input axes, and return smoothly when a large blast empties the lane.
struct CrowdFrame {
    Vec2 lead{};
    float wide{};
    void clear(){*this={};}
    void update(Camera3D& camera,const State& s,int slot,float dt,bool motion){
        if(!motion || slot<0 || slot>=MaxPlayers || !s.players[slot].active ||
           bossFight(s) || s.phase==RunPhase::Defeat){clear();return;}
        const auto& self=s.players[slot];
        const float height=camera.fovy;
        const Vec2 down=normalized({camera.position.x-camera.target.x,camera.position.z-camera.target.z});
        Vec2 centre{};
        float weight=0.f;
        if(combatActive(s) && s.remaining>12) {
            for(int i=0;i<s.enemyCount;++i){
                const auto& e=s.enemies[i];
                if(e.hp<=0 || e.action==EnemyAction::Dead)continue;
                const Vec2 v=e.pos-self.pos;
                const float nearWeight=std::clamp((260.f-lengthSq(v))/180.f,0.f,1.f);
                const float w=nearWeight*(s.call.marks(e.id)?2.f:1.f);
                centre+=v*w;
                weight+=w;
            }
        }
        const auto ease=[](float t){t=std::clamp(t,0.f,1.f);return t*t*(3.f-2.f*t);};
        const float strength=ease((weight-12.f)/32.f)*ease((height-6.5f)/4.f);
        Vec2 wanted=centre*(.31f/std::max(1.f,weight));
        // The bottom contains two HUD groups. A little more room also helps
        // when the player retreats through a nearly symmetrical formation.
        wanted+=down*(.4f+.19f*std::max(0.f,dot(wanted,down)));
        wanted=wanted*(strength*std::min(1.f,height*.137f/std::max(.001f,length(wanted))));
        const float dtSafe=std::clamp(dt,0.f,.1f);
        Vec2 step=(wanted-lead)*(1.f-std::exp(-dtSafe*3.25f));
        const float cap=dtSafe*3.8f;
        lead+=step*std::min(1.f,cap/std::max(.00001f,length(step)));
        wide+=(strength-wide)*(1.f-std::exp(-dtSafe*(strength>wide?2.45f:1.45f)));
        const Vector3 shift{lead.x,0,lead.z};
        camera.position+=shift;
        camera.target+=shift;
        camera.fovy+=std::min(.185f*height,std::max(0.f,18.3f-height))*wide;
    }
};

// The arena is entered from a different side on each seed. Frame its centre
// during the approach, then hand the view back as the boss closes to melee.
struct DuelFrame {
    Vec2 lead{};
    float wide{},lift{},headroom{},multi{};
    void clear(){ *this={}; }
    void update(Camera3D& camera,const State& s,const Map& map,int slot,float dt,bool motion){
        if(!motion || slot<0 || slot>=MaxPlayers || !bossFight(s)){clear();return;}
        const auto& p=s.players[slot];
        Vec2 target=map.rooms.back().center,centroid{};
        int guards=0;
        bool present=s.phase==RunPhase::Travel,alive=false;
        for(int i=0;i<s.enemyCount;i++){
            const auto& e=s.enemies[i];
            if(e.kind==EnemyKind::Boss && e.hp>0){
                if(!guards)target=e.pos;
                centroid+=e.pos;++guards;
                present=alive=true;
            }
        }
        // Average the living group instead of swinging to an arbitrary
        // first boss. Ease the view back in as individual guardians fall.
        if(guards>1)target=centroid*(1.f/float(guards));
        const Vec2 v=target-p.pos;
        const float d=length(v);
        auto ease=[](float v){v=std::clamp(v,0.f,1.f);return v*v*(3.f-2.f*v);};
        const float visible=present?ease((d-2.6f)/4.4f)*ease((19.5f-d)/6.5f):0.f;
        const float w=1.f-std::exp(-dt*7.f);
        const float amount=std::min(.42f,camera.fovy*.30f/std::max(1.f,d));
        lead+=(v*(amount*visible)-lead)*w;
        wide+=(visible-wide)*w;
        const auto shift=Vector3{lead.x,0,lead.z};
        camera.target+=shift;
        camera.position+=shift;
        // Keep the two outside machines and their ground warnings clear
        // of both HUD strips. Scale with formation spread, not just count.
        float group=0.f;
        if(guards>1) {
            const auto eye=camera.position-camera.target;
            const auto horizontal=std::max(.001f,std::hypot(eye.x,eye.z));
            const float slope=eye.y/std::hypot(horizontal,eye.y);
            const float vertical=horizontal/std::hypot(horizontal,eye.y);
            float nearEdge=0,farEdge=0;
            for(int i=0;i<s.enemyCount;++i) {
                const auto& e=s.enemies[i];
                if(e.kind!=EnemyKind::Boss || e.hp<=0)continue;
                const float z=((e.pos.x-p.pos.x)*eye.x+(e.pos.z-p.pos.z)*eye.z)/horizontal;
                nearEdge=std::max(nearEdge,z+e.radius);
                farEdge=std::min(farEdge,z-e.radius);
            }
            const float fit=((nearEdge-farEdge)*slope+4.8f*vertical)/.66f;
            group=std::clamp(fit/std::max(camera.fovy,1.f)-1.f,.18f,.74f);
        }
        multi+=(group-multi)*(1.f-std::exp(-dt*(group>multi?5.6f:2.3f)));
        camera.fovy*=1.f+std::max(.17f*wide,multi);
        // When the crown comes between the camera and the diver, look
        // farther down at the floor. Keep the horizontal aim axes fixed.
        const auto arm=camera.position-camera.target;
        const float horizontal=std::hypot(arm.x,arm.z);
        if(horizontal>.01f){
            const float depth=(v.x*arm.x+v.z*arm.z)/horizontal;
            const float across=std::abs(v.x*arm.z-v.z*arm.x)/horizontal;
            const float risk=present?ease((depth+.3f)/1.9f)*ease((5.3f-depth)/2.5f)
                *ease((3.4f-across)/1.9f):0.f;
            lift+=(risk-lift)*(1.f-std::exp(-dt*(risk>lift?4.9f:2.8f)));
            const float turn=lift*.295f;
            const float side=std::cos(turn)-std::sin(turn)*arm.y/horizontal;
            camera.position=camera.target+Vector3{arm.x*side,arm.y*std::cos(turn)+horizontal*std::sin(turn),arm.z*side};

            // Reserve the top strip for the boss bar. Calculate the projected
            // crown and the player's feet in the pitched view, then ease along
            // the floor. A tight zoom can crop a crown, never chase it at the
            // expense of the player's landing spot or a dodge off the bottom.
            const auto view=camera.position-camera.target;
            const float mag=std::sqrt(view.x*view.x+view.y*view.y+view.z*view.z);
            const float slope=view.y/mag;
            if(slope>.1f){
                const float size=camera.fovy;
                auto up=[&](Vec2 point,float height){
                    const float depth=((point.x-camera.target.x)*arm.x+(point.z-camera.target.z)*arm.z)/horizontal;
                    return (height-camera.target.y)*(horizontal*side/mag)-depth*slope;
                };
                float top=up(target,5.9f)-size*.385f;
                if(guards>1)for(int i=0;i<s.enemyCount;++i) {
                    const auto& e=s.enemies[i];
                    if(e.kind==EnemyKind::Boss && e.hp>0)
                        top=std::max(top,up(e.pos,4.9f)-size*.38f);
                }
                const float floor=up(p.pos,0.f)+size*.215f;
                const float need=alive?std::max(0.f,std::min({top,floor,size*.112f})):0.f;
                headroom+=(need-headroom)*(1.f-std::exp(-dt*5.8f));
                const float slide=std::min(headroom,std::max(0.f,floor))/(slope*horizontal);
                const Vector3 offset{-arm.x*slide,0,-arm.z*slide};
                camera.position+=offset;
                camera.target+=offset;
            }
        }
    }
};

// Give the last contact a clear silhouette before opening the results. Only
// the presentation copy can complete a pose after the host has frozen time.
struct Finale {
    float elapsed{},victory{};
    bool clearing{},remembered{};
    Enemy remains{};
    static constexpr float Hold=.8f;
    void clear(){*this={};}
    bool hidden()const{return clearing && victory<Hold;}
    void update(State& s,float dt) {
        const bool won=s.phase==RunPhase::Victory;
        clearing=won || (s.phase==RunPhase::Combat && bossFight(s) &&
                         s.remaining==0 && s.wave>0 && s.tick>0);
        if(!clearing){clear();return;}
        // The body leaves authoritative state after 380 ms. Continue rendering
        // its buckling crown locally as the debris drops, including on a guest.
        // The first 80 ms still run at full speed to retain the visible recoil.
        int body=-1;
        for(int i=0;i<s.enemyCount;i++){
            const auto& e=s.enemies[i];
            if(e.kind==EnemyKind::Boss && e.action==EnemyAction::Dead) {
                body=i;
                if(!remembered){
                    remains=e;remembered=true;
                    elapsed=std::clamp(e.phase*.38f,0.f,.38f);
                }
                break;
            }
        }
        if(remembered && elapsed<1.06f){
            if(body<0 && s.enemyCount<MaxEnemies)body=s.enemyCount++;
            if(body>=0){
                auto& e=s.enemies[body];
                e=remains;
                const float t=std::max(0.f,(elapsed-.08f)/.98f);
                e.phase=elapsed<.08f?elapsed/.38f:.2105263f+.7894737f*std::pow(t,1.32f);
                e.hurt=std::max(0.f,remains.hurt-elapsed);
            }
        }
        elapsed=std::min(3.f,elapsed+dt);
        if(!won)return;
        victory=std::min(3.f,victory+dt);
        for(auto& p:s.players){
            if(!p.active || p.hp<=0)continue;
            p.vel={};
            if(p.duration>.001f)p.phase=std::min(1.f,p.phase+victory/p.duration);
            if(p.duration<=.001f || p.phase>=1.f){
                p.action=Action::Idle;
                p.phase=p.duration=0;
            }
        }
    }
    void frame(Camera3D& camera,bool motion)const{
        if(!motion || !clearing)return;
        auto ease=[](float t){
            const float a=std::clamp(t,0.f,1.f);
            return a*a*(3.f-2.f*a);
        };
        // Pull only inside a safe inspection range at the closest wheel zoom.
        const float amount=ease(elapsed/1.32f);
        camera.fovy-=std::min(camera.fovy*.255f,std::max(0.f,camera.fovy-4.35f))*amount;
        const Vector3 axis=camera.position-camera.target;
        const float angle=-.091f*amount;
        const Vector3 turn{axis.x*std::cos(angle)-axis.z*std::sin(angle),axis.y,
                           axis.x*std::sin(angle)+axis.z*std::cos(angle)};
        const auto right=Vector3Normalize(Vector3CrossProduct(camera.up,turn));
        // Leave room on the left for the score without cutting off the fighter.
        camera.target-=right*(.25f*camera.fovy*ease((victory-.21f)/1.22f));
        camera.position=camera.target+turn;
    }
};

// A contact freezes the visible grip for a short time. Repay that phase
// difference gradually instead of jumping forward to the current pose.
// This always operates on a fresh presentation copy, never on Sim::state.
struct Impact {
    struct Facing {
        bool ready{};
        float yaw{};
        Vec2 pos{};
        float runTime{};
        PoseSource pose{},from{};
        Diver diver{};
        float recoil{};
        Vec2 groundSpeed{};
    };
    std::array<Facing,MaxPlayers> facing{};
    Player hold{};
    float pause{},age{},cooldown{},accent{},previousPhase{};
    void clear(){*this={};}
    void update(State& s,int slot,float dt,bool motion) {
        cooldown=std::max(0.f,cooldown-dt);
        accent=std::max(0.f,accent-5.4f*dt);
        age+=dt;
        for(int i=0;i<MaxPlayers;++i){
            auto& p=s.players[i];
            auto& last=facing[i];
            if(!p.active){last={};continue;}
            // Bring in the rig's partial-speed gait instead of snapping from
            // guard to a full stride. Never slow the root or its stride clock.
            constexpr float gaitIn=.14f, release=.10f, catchUp=.22f;
            const bool continuous=last.ready && last.diver==p.diver && dist(last.pos,p.pos)<2.4f;
            const bool ranged=diverRanged(p.diver);
            const bool strafing=ranged && p.action!=Action::Dash &&
                p.action!=Action::Down && lengthSq(p.vel)>.0025f;
            // Velocity also drives knees, boot tracks and cloth. Use a
            // bounded vector change on the displayed copy so a corner, a
            // network correction or a late release can never flip the feet
            // in one frame. Keep the distance clock tied to the real root.
            const bool wasRunning=last.pose.action==Action::Run ||
                (ranged && last.runTime>0.f && lengthSq(last.pose.vel)>.0025f);
            const bool settling=continuous && wasRunning && p.action==Action::Idle && !strafing &&
                !p.choosing && (s.phase==RunPhase::Combat || s.phase==RunPhase::Travel);
            const bool running=(p.action==Action::Run || strafing || settling) && p.hp>0;
            const float runTime=!running ? 0.f : continuous ? std::min(catchUp,last.runTime+dt) : catchUp;
            if(running && runTime<gaitIn)p.vel=p.vel*(runTime/gaitIn);
            if(continuous && running && wasRunning){
                if(settling)p.vel={};
                const Vec2 diff=p.vel-last.groundSpeed;
                const float cap=diverWalk(p.diver)*(ranged?9.f:12.f)*std::max(0.f,dt);
                if(lengthSq(diff)>cap*cap)p.vel=last.groundSpeed+normalized(diff)*cap;
                if(settling && lengthSq(p.vel)>.0025f)p.action=Action::Run;
            }
            if(continuous && dt>0 && p.action!=Action::Dash && p.hp>0){
                const float gap=std::remainder(p.yaw-last.yaw,2.f*PI);
                const bool cutting=p.action==Action::Attack;
                const float contact=cutting?diverAttackPhase(p.diver,p.combo):diverCastPhase(p.diver);
                const float left=(contact-p.phase)*p.duration;
                const bool walking=p.action==Action::Run || p.action==Action::Idle;
                float limit=(walking ? (ranged?28.f:19.f) : 37.f)*dt;
                if(p.diver==Diver::Sable && p.action==Action::Cast && p.phase>=diverCastPhase(p.diver))
                    limit=18.f*dt;
                if(running && !ranged && last.runTime<release){
                    // Separate the guard release from the pivot, then finish a
                    // reversal at the normal run turn rate. Split at the time
                    // boundaries so fractional frames pay exactly the same yaw.
                    const float slow=std::clamp(release-last.runTime,0.f,dt);
                    limit=8.f*slow+19.f*(dt-slow);
                }
                // A new aim may be 180 degrees away. Complete the pivot in
                // the windup, with the blade aligned before the first hit.
                if((cutting||p.action==Action::Cast) && (!ranged || left>=0.f))
                    limit=std::max(limit,std::abs(gap)*dt/(dt+std::max(left,0.f)));
                if(walking)p.yaw=locomotion::face(last.yaw,p.yaw,dt,limit/dt);
                else p.yaw=std::remainder(last.yaw+std::clamp(gap,-limit,limit),2.f*PI);
            }
            // A melee diver steps into the turn. Tracking only velocity on a
            // reversal sends a boot across the other leg while the hips are
            // still side-on. Ranged heroes keep independent strafe tracks.
            const Vec2 groundSpeed=p.vel;
            if(p.action==Action::Run && !ranged)
                p.vel=p.vel*.40f+dir(p.yaw)*(.60f*length(p.vel));
            // A live rail leaves from the muzzle. Hold its release direction
            // through the white core, even when the next input pivots. Only
            // the displayed yaw is held, never the aim in the host step.
            float recoil=continuous?std::max(0.f,last.recoil-dt):0.f;
            if(p.diver==Diver::Sable && p.hp>0 && p.action!=Action::Dash){
                if(recoil>0)p.yaw=last.yaw;
                for(int j=0;j<s.eventCount;++j){
                    const auto& e=s.events[j];
                    if(e.kind!=EventKind::Rail || e.slot!=i || lengthSq(e.to-e.from)<.01f)continue;
                    p.yaw=yaw(e.to-e.from);
                    recoil=e.value>=2.f?.126f:.087f;
                }
            }else recoil=0;
            // Preserve the outgoing gait or cancelled follow-through. Finish
            // before the trail or first damage sample, even for fast cutters.
            p.from={};
            if(continuous && p.hp>0 && p.duration>0 &&
               (p.action==Action::Attack || p.action==Action::Cast)){
                const auto& old=last.pose;
                if(old.action==p.action && old.combo==p.combo && p.phase>=old.phase){
                    if(p.phase<last.from.end)p.from=last.from;
                }else if(old.action==Action::Run ||
                         (old.action==Action::Idle && old.chain>0 && (old.chain<.285f || p.action==Action::Cast)) ||
                         (old.action==Action::Attack && p.action==Action::Cast)){
                    const float begin=std::max(0.f,p.phase-dt/p.duration);
                    const float end=std::min(.15f,begin+(p.action==Action::Cast ? .145f : .125f));
                    if(p.phase<end && begin<.06f){
                        p.from=old;
                        p.from.begin=begin;p.from.end=end;
                    }
                }
            }
            last={true,p.yaw,p.pos,runTime,{p.vel,p.stride,p.phase,p.chain,0,0,p.action,p.element,p.combo},p.from,p.diver,recoil,groundSpeed};
        }
        if(!motion||slot<0||slot>=MaxPlayers||!combatActive(s)){pause=0;return;}
        auto& p=s.players[slot];
        for(int i=0;i<s.eventCount;i++) {
            const auto& e=s.events[i];
            if(e.slot!=slot)continue;
            if(e.kind==EventKind::Rail) {
                // Keep the gunner's feet responsive through the muzzle flash.
                accent=std::max(accent,e.value>=2?.82f:e.value>=1?.34f:.14f);
            }else if(e.kind==EventKind::Spell){
                if(e.value==3.f)accent=std::max(accent,.63f);
                else if(e.value<=1.f)accent=std::max(accent,e.value>0?.32f:.13f);
            }else if(e.kind==EventKind::Quake)accent=1.f;
            else if(e.kind==EventKind::Hit && p.action==Action::Attack && !diverRanged(p.diver)){
                const bool hammer=p.diver==Diver::Rook;
                const bool heavy=hammer?p.combo==1:p.combo==2;
                accent=std::max(accent,heavy?.9f:hammer?.63f:.39f);
                if(cooldown<=0){
                    pause=hammer?(heavy?.054f:.029f):(heavy?.043f:.018f);
                    cooldown=.17f;
                    hold=p;previousPhase=p.phase;age=0;
                }
            }else if(e.kind==EventKind::Ultimate)accent=1.3f;
            else if(e.kind==EventKind::Cast)accent=1.f;
        }
        if(pause<=0)return;
        if(p.hp<=0||p.diver!=hold.diver||p.action!=Action::Attack||p.combo!=hold.combo||p.phase<hold.phase||p.duration<=0.f){
            pause=0;return;
        }
        const float blend=std::clamp((age-pause)/(pause*2.75f),0.f,1.f);
        if(blend>=1){pause=0;return;}
        const float lag=std::min(age,pause)*(1.f-blend*blend*(3.f-2.f*blend));
        const float w=age>0?std::min(1.f,lag/age):1.f;
        p.pos+=(hold.pos-p.pos)*w;
        p.vel+=(hold.vel-p.vel)*w;
        p.phase=std::max(previousPhase,p.phase-lag/p.duration);
        previousPhase=p.phase;
        facing[slot].pose.phase=p.phase;
        float stride=p.stride+std::remainder(hold.stride-p.stride,3.2f)*w;
        p.stride=stride<0.f?stride+3.2f:std::fmod(stride,3.2f);
    }
};
} // namespace ml
