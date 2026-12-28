#pragma once
#include "hero.hpp"
#include "presentation.hpp"
#include <rlgl.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace ml::targeting {
// Controls samples this plane. All screen coordinates, including the stroke
// widths below, are logical pixels. The scene buffer may be at a different DPI.
constexpr float plane=.52f;
struct View {
    Camera3D camera;
    int width,height;
    float scale() const { return std::clamp(height/900.f,.86f,2.4f); }
    Vector2 project(Vector3 at) const { return GetWorldToScreenEx(at,camera,width,height); }
    Vector2 floor(Vec2 at,float y=plane) const { return project({at.x,y,at.z}); }
    Vec2 pointer(Vector2 mouse,Vec2 fallback) const {
        const Ray ray=GetScreenToWorldRayEx(mouse,camera,width,height);
        if(std::abs(ray.direction.y)<.001f)return fallback;
        const auto at=ray.position+ray.direction*((plane-ray.position.y)/ray.direction.y);
        return {at.x,at.z};
    }
    // Intersect the projected stick ray with the usable viewport. Clamping
    // X and Y independently would change the bearing at high wheel zoom.
    Vector2 tether(Vec2 origin,Vec2 axis,float reach) const {
        const auto a=floor(origin),d=floor(origin+axis*reach)-a;
        float t=1.f;
        auto trim=[&](float x,float delta,float lo,float hi){
            if(delta>.001f)t=std::min(t,(hi-x)/delta);
            if(delta<-.001f)t=std::min(t,(lo-x)/delta);
        };
        // The boss camera can briefly place the diver inside the usual
        // HUD inset. Spend the remaining margin before losing the bearing.
        const float margin=23.f*scale();
        trim(a.x,d.x,std::max(margin,std::min(.06f*width,a.x-3*margin)),
                     std::min(width-margin,std::max(.94f*width,a.x+3*margin)));
        trim(a.y,d.y,std::max(margin,std::min(.14f*height,a.y-3*margin)),
                     std::min(height-margin,std::max(.76f*height,a.y+3*margin)));
        return a+d*std::max(0.f,t);
    }
};

inline bool visible(const State& s,int slot){
    if(slot<0||slot>=MaxPlayers||(s.phase!=RunPhase::Combat&&s.phase!=RunPhase::Travel))return false;
    const Player& p=s.players[slot];
    return (p.active&&p.hp>0&&!p.choosing&&p.action!=Action::Down) || droneActive(s,slot);
}

inline bool channeling(const Player& p){
    return p.diver==Diver::Mote && p.action==Action::Cast && p.castingUltimate && p.phase<moteChannelEnd;
}

// Capture the simulation yaw before the display eases a reversal. Keep real
// releases briefly, since the input can already be pointing somewhere else
// and a struck body may have moved or disappeared before the next draw.
struct Feedback {
    int owner{-1};
    Diver diver{};
    float yaw{},hit{},release{};
    float castPhase{-1.f},castCd{};
    bool ultimate{};
    std::array<Event,3> fired{};
    int count{};
    void update(const State& s,int slot,float dt){
        if(!visible(s,slot)||!combatActive(s)){ *this={};return; }
        const Player& p=s.players[slot];
        if(owner!=slot||diver!=p.diver)*this={};
        diver=p.diver;
        // State includes the windup type, even on a client's first snapshot.
        const bool winding=p.action==Action::Cast&&p.phase<diverCastPhase(p.diver);
        if(winding&&(castPhase<0.f||p.phase<castPhase||p.castCd>castCd+.01f))release=0;
        ultimate=(winding&&p.castingUltimate)||channeling(p);
        castPhase=winding?p.phase:-1.f;castCd=p.castCd;
        owner=slot;
        yaw=p.yaw;
        hit=std::max(0.f,hit-dt/.14f);
        release=std::max(0.f,release-dt);
        if(release<=0)count=0;
        int fresh=0;
        bool radial=false;
        for(int i=0;i<s.eventCount;++i){
            const auto& e=s.events[i];
            if(e.slot!=slot)continue;
            if(e.kind==EventKind::Hit)hit=1.f;
            if(e.kind==EventKind::Spell && p.diver==Diver::Mote){
                // A Trident volley starts in the centre. Splits, shatters,
                // freezes and satellite bursts are contacts, never new aim.
                const bool beam=e.value==4.f;
                if(!beam&&e.value!=0.f&&e.value!=1.f)continue;
                if(beam||!p.alternate||fresh==3||
                   (fresh&&(fired[0].kind!=e.kind||fired[0].from!=e.from)))fresh=0;
                if(!beam||e.from!=e.to)fired[fresh++]=e;
                count=fresh;
                release=.087f;
                continue;
            }
            if(e.kind==EventKind::Ultimate){
                ultimate=channeling(p);
                release=.126f;
                count=fresh=0;
                // Self-centred blasts already have a full field effect.
                // Do not turn a twelve-way volley into three arbitrary rays.
                radial=e.from==e.to;
                if(radial||p.diver!=Diver::Vesper)continue;
            }else if(e.kind!=EventKind::Rail&&e.kind!=EventKind::Cast&&e.kind!=EventKind::Quake)continue;
            if(e.kind==EventKind::Cast)fresh=0;
            if(radial&&e.kind==EventKind::Rail)continue;
            // A guest can receive several events together. The most recent
            // ray (the centre pellet in a scatter volley) comes first.
            fresh=std::min(fresh+1,3);
            for(int j=fresh-1;j>0;--j)fired[j]=fired[j-1];
            fired[0]=e;
            count=fresh;
            release=e.kind==EventKind::Rail&&e.value>=2.f?.126f:.087f;
        }
    }
};

struct Lane {
    Vec2 from{},to{};
    bool wall{},body{};
};
struct Guide {
    std::array<Lane,3> lanes{};
    int count{};
    std::array<int,4> contacts{};
    int marked{};
    float reach{},tether{},fieldRadius{};
    bool power{},committed{},sweeping{},released{};
    Vector3 base{},tip{};
    void mark(int index) {
        if(marked>=int(contacts.size()))return;
        for(int i=0;i<marked;++i)if(contacts[i]==index)return;
        contacts[marked++]=index;
    }
};

// Match the cast's ground slide and nearest clear body around the intended
// centre. The cast is the one weapon that can move off its original line.
inline Lane castLane(const State& s,const Map& map,Vec2 from,Vec2 forward) {
    const Vec2 goal=from+forward*3.8f;
    Vec2 at=map.move(from,forward*3.8f,.2f);
    bool wall=dist(at,goal)>.001f;
    float best=2.4f*2.4f;
    for(int i=0;i<s.enemyCount;++i){
        const Enemy& e=s.enemies[i];
        const float d=lengthSq(e.pos-goal);
        if(e.hp<=0||d>=best||!map.clearSegment(from,e.pos))continue;
        best=d;at=e.pos;wall=false;
    }
    return {from,at,wall};
}

inline Guide guide(const State& s,const Map& map,int slot,float aim,float seconds,const Feedback& fx) {
    Guide g;
    if(!visible(s,slot))return g;
    const Player& p=s.players[slot];
    if(droneActive(s,slot)){
        const int row=droneAim(s,map,p.pos,aim);
        g.reach=g.tether=droneRange;
        const float reach=shotLength(map,p.pos,dir(aim),droneRange);
        const Vec2 end=row>=0?s.enemies[row].pos:p.pos+dir(aim)*reach;
        g.lanes[g.count++]={p.pos,end,row<0 && reach<droneRange-.01f};
        if(row>=0)g.mark(row);
        return g;
    }
    const bool rail=p.diver==Diver::Sable,rook=p.diver==Diver::Rook,staff=p.diver==Diver::Mote;
    g.power=(p.action==Action::Cast&&p.phase<diverCastPhase(p.diver))||channeling(p);
    const bool scatter=rail&&p.alternate&&!g.power;
    g.tether=rail&&p.alternate?p.reach-4.f:p.reach;
    g.reach=rail&&g.power?p.reach+2.f:g.tether;
    if(staff){
        g.tether=g.reach=channeling(p)?(p.altUltimate()?moteNovaRadius:moteBeamReach)
                                      :moteReach(p.reach,p.alternate&&!g.power);
    }
    if(p.action==Action::Dash||!combatActive(s))return g;
    const bool attack=p.action==Action::Attack&&p.phase<diverAttackEnd(p.diver,p.combo);
    if(fx.owner==slot&&fx.release>0&&!g.power&&!attack){
        g.released=true;
        for(int i=0;i<fx.count;++i){
            const auto& e=fx.fired[i];
            g.lanes[g.count++]={e.from,e.to,false,(e.kind==EventKind::Rail||e.kind==EventKind::Spell)&&e.id!=0};
        }
        return g;
    }
    const bool ultimate=staff?channeling(p):g.power&&fx.owner==slot&&fx.ultimate;
    const bool radial=p.diver==Diver::Vesper?!p.altUltimate():p.altUltimate();
    if(ultimate&&radial)return g;
    const auto weapon=heroBlade(p,seconds);
    g.base=weapon.base;
    g.tip=weapon.tip;
    if(staff){
        const Vec2 axis=dir(aim);
        if(ultimate){
            // The beam can be swept between pulses, including after the
            // first release or when joining an already active channel.
            const float reach=shotLength(map,p.pos,axis,g.reach);
            g.lanes[g.count++]={p.pos,p.pos+axis*reach,reach+.001f<g.reach};
            for(int i=0;i<s.enemyCount;++i){
                const auto& e=s.enemies[i];
                const Vec2 delta=e.pos-p.pos;
                const float along=dot(delta,axis);
                const Vec2 point=p.pos+axis*std::clamp(along,0.f,reach);
                if(e.hp>0&&e.action!=EnemyAction::Dead&&along>=0&&dist(point,e.pos)<=moteBeamWidth+e.radius&&
                   map.clearSegment(point,e.pos)&&map.clearSegment(p.pos,e.pos))g.mark(i);
            }
            return g;
        }
        Player bolt=p;
        bolt.reach=g.reach;
        for(int lane:{0,-1,1}){
            bolt.yaw=moteHeading(aim,lane);
            const auto ray=traceRail(s,map,bolt,false,false,0);
            Vec2 end=ray.target;
            float reach=g.reach;
            if(ray.count){
                const int first=ray.line[0].index;
                end=s.enemies[first].pos;
                g.mark(first);
            }else if(g.power){
                reach=5.f;
                end=p.pos+axis*shotLength(map,p.pos,axis,reach);
            }
            g.lanes[g.count++]={p.pos,end,!ray.count&&dist(p.pos,end)+.001f<reach,ray.count>0};
            if(g.power){
                g.fieldRadius=moteCastRadius(p.charge);
                for(int i=0;i<s.enemyCount;++i){
                    const auto& e=s.enemies[i];
                    if(e.hp>0&&dist(end,e.pos)<=g.fieldRadius+e.radius&&map.clearSegment(end,e.pos))g.mark(i);
                }
                break;
            }
            if(!p.alternate)break;
        }
        return g;
    }
    if(rail){
        // Sable tracks the input until release, even while the rendered
        // hips turn. Trace every pellet with the same contact ordering,
        // screening, cover and charged-width tests used by the host.
        Player shot=p;
        shot.yaw=aim;
        const float heading=scatter?scatterHeading(s,map,shot):aim;
        if(scatter)shot.reach=g.reach;
        if(ultimate){
            g.reach=16.f+(p.reach-diverReach(p.diver));
            shot.reach=g.reach-2.f; // traceRail extends powered shots by 2 m.
            shot.charge=2;
        }
        for(int side:{0,-1,1}){
            if(ultimate){
                const auto axis=dir(aim);
                shot.pos=p.pos+Vec2{-axis.z,axis.x}*(float(side)*1.65f);
                if(side&&!map.clearSegment(p.pos,shot.pos))continue;
            }else shot.yaw=heading+float(side)*12.f*DEG2RAD;
            const auto sight=railSight(s,map,shot);
            const auto& ray=sight.trace;
            const bool body=ray.count&&!sight.pierce;
            g.lanes[g.count++]={shot.pos,ray.target,!body&&dist(shot.pos,ray.target)+.001f<g.reach,body};
            const int n=sight.pierce?ray.count:std::min(ray.count,1);
            for(int j=0;j<n;++j){
                const int index=ray.line[j].index;
                if(!ultimate||!side||map.clearSegment(p.pos,s.enemies[index].pos))g.mark(index);
            }
            if(!scatter&&!ultimate)break;
        }
        return g;
    }
    g.committed=attack||g.power;
    Vec2 axis=dir(g.committed?(fx.owner==slot?fx.yaw:p.yaw):aim);
    g.count=1;
    if(!rook&&g.power&&!ultimate){
        g.reach=3.8f;
        g.lanes[0]=castLane(s,map,p.pos,axis);
        return g;
    }
    const bool piston=rook&&(g.power||(attack?p.combo==1:
        (p.action==Action::Attack||p.chain>0.f)&&p.combo==0));
    if(ultimate)g.reach=rook?8.f:2.6f;
    else if(piston)g.reach=2.05f;
    else if(attack&&p.phase>=diverAttackPhase(p.diver,p.combo)){
        // The visible tip includes contact hold, the moving root and the
        // Longwave extension. Never draw through intervening scenery.
        g.sweeping=true;
        axis=normalized(Vec2{g.tip.x,g.tip.z}-p.pos);
    }
    const float extent=shotLength(map,p.pos,axis,g.reach);
    g.lanes[0]={p.pos,p.pos+axis*extent,extent+.001f<g.reach};
    return g;
}

// The aperture belongs to the input. The guide belongs to the weapon.
// One can move freely while the other stays on a committed attack.
struct Cursor {
    Vector2 at{};
    bool blocked{},out{},held{};
};
inline Cursor cursor(const View& view,const Guide& g,Vec2 origin,float aim,bool stick,Vector2 mouse) {
    const auto axis=dir(aim);
    Cursor c;
    c.at=stick?view.tether(origin,axis,g.tether):mouse;
    if(!g.count){c.held=true;return c;}
    const Lane& lane=g.lanes[0];
    const Vec2 delta=view.pointer(c.at,origin)-origin;
    const float d=length(delta);
    const bool separated=dot(normalized(lane.to-lane.from),axis)<.97f;
    c.held=g.released||(g.committed&&separated)||d*d<.03f;
    c.blocked=!c.held&&lane.wall&&(stick||d>dist(lane.from,lane.to)+.01f);
    c.out=!stick&&!c.held&&!c.blocked&&d>g.reach+.01f;
    return c;
}

constexpr Color ink{4,10,16,255},ceramic{255,251,234,255},caution{255,183,64,255};
constexpr Color circuit(Element e) {
    return e==Element::Fire?Color{255,147,64,255}:e==Element::Arc?Color{95,247,237,255}:Color{224,156,255,255};
}
constexpr Color school(Element e) {
    return e==Element::Fire?Color{202,138,255,255}:e==Element::Arc?Color{140,234,255,255}:Color{255,206,88,255};
}

// A one-pixel feather and a near-black keyline keep fine strokes stable
// without MSAA, a separate shader or a render target tied to one DPI.
struct Pen {
    float k;
    static void point(Vector2 p,Color c){
        rlColor4ub(c.r,c.g,c.b,c.a);
        rlVertex2f(p.x,p.y);
    }
    static void band(Vector2 a,Vector2 b,Vector2 n,Vector2 m,float width,Color color){
        auto strip=[&](float lo,float hi,Color left,Color right){
            point(a+n*lo,left);point(a+n*hi,right);
            point(b+m*hi,right);point(b+m*lo,left);
        };
        const Color clear{color.r,color.g,color.b,0};
        const float inner=std::max(0.f,width*.5f-.5f),outer=width*.5f+.5f;
        strip(-outer,-inner,clear,color);
        if(inner>0)strip(-inner,inner,color,color);
        strip(inner,outer,color,clear);
    }
    void line(Vector2 a,Vector2 b,float w,Color color,float opacity=1.f) const {
        const auto d=Vector2Normalize(b-a);
        const Vector2 n{-d.y,d.x};
        band(a-d*k,b+d*k,n,n,(w+2.2f)*k,Fade(ink,opacity*.9f));
        band(a,b,n,n,w*k,Fade(color,opacity));
    }
    void chevron(Vector2 tip,Vector2 base,Vector2 half,float w,Color color,float opacity) const {
        // Share the miter so the ink on one arm never breaks the other.
        const auto a=base-half,b=base+half;
        const auto r=Vector2Normalize(tip-a),s=Vector2Normalize(b-tip);
        const Vector2 n{-r.y,r.x},m{-s.y,s.x};
        const auto join=(n+m)/(1.f+Vector2DotProduct(n,m));
        for(bool shadow:{true,false}){
            const float pad=shadow?k:0.f;
            const float width=w*k+2.2f*pad;
            const auto c=shadow?Fade(ink,opacity*.9f):Fade(color,opacity);
            band(a-r*pad,tip,n,join,width,c);
            band(tip,b+s*pad,join,m,width,c);
        }
    }
    void arc(Vector2 centre,float radius,float angle,float half,float w,Color color,float opacity) const {
        auto unit=[](float t){return Vector2{std::cos(t),std::sin(t)};};
        for(bool shadow:{true,false}){
            const float span=half+(shadow?.09f:0.f);
            auto last=unit(angle+span);
            const auto fill=shadow?Fade(ink,opacity*.92f):Fade(color,opacity);
            for(int j=1;j<=9;++j){
                const auto edge=unit(angle+span*(1.f-2.f*j/9.f));
                band(centre+last*radius,centre+edge*radius,last,edge,(w+(shadow?2.3f:0.f))*k,fill);
                last=edge;
            }
        }
    }
    void aperture(Cursor c,Color tint,float radius,float hit,bool motion) const {
        const float r=radius-(motion?1.7f*hit:0.f);
        const Color flag=c.blocked?caution:tint;
        for(int i=0;i<4;++i)
            arc(c.at,r*k,(i+.5f)*PI*.5f,.51f,2.15f+hit*.55f,ceramic,c.held?.83f:1.f);
        // Keep a clean centre over the silhouette. The horizontal jaws
        // retract beyond reach. A stop across the top means solid cover.
        for(float side:{-1.f,1.f}){
            const Vector2 x{k*side,0},y{0,k*side};
            line(c.at+x*(r-(c.out||c.held?.6f:5.3f)),c.at+x*(r+5.6f),
                2.55f,ColorLerp(flag,ceramic,hit),c.held?.79f:1.f);
            if(side<0&&c.blocked)
                line(c.at+y*(r+.4f)-x*4.4f,c.at+y*(r+.4f)+x*4.4f,2.6f,caution);
            else line(c.at+y*(r-3.6f),c.at+y*(r+3.4f),1.8f,ceramic,.96f);
            if(hit>0)for(float vertical:{-1.f,1.f}){
                const auto v=Vector2{side,vertical}*(k*.70710678f);
                line(c.at+v*(radius+3.f),c.at+v*(radius+8.f),2.1f,tint,hit);
            }
        }
        line(c.at-Vector2{1.6f*k,0},c.at+Vector2{1.6f*k,0},3.2f,ceramic);
    }
};

// Omit auxiliary ticks over projected bodies. The pointer itself has a
// transparent centre and never jumps sideways to make room for a target.
struct Masks {
    struct Body { Vector2 floor;float top,radius; };
    std::array<Body,MaxPlayers+MaxEnemies> bodies{};
    int n{};
    Masks(const View& view,const State& s){
        const float ppm=view.height/view.camera.fovy;
        auto add=[&](Vec2 at,float height,float radius){
            bodies[n++]={view.floor(at,.25f),view.floor(at,height).y,ppm*radius};
        };
        for(const auto& p:s.players)if(p.active)add(p.pos,p.hp>0?1.8f:.5f,.5f);
        for(int i=0;i<s.enemyCount;++i){
            const Enemy& e=s.enemies[i];
            if(e.hp>0)add(e.pos,std::max(1.5f,2.f*e.radius),e.radius);
        }
    }
    bool clear(Vector2 at,float pad) const {
        for(int i=0;i<n;++i){
            const auto& b=bodies[i];
            const float r=b.radius+pad;
            if(std::abs(at.x-b.floor.x)<r&&at.y>b.top-r&&at.y<b.floor.y+r)return false;
        }
        return true;
    }
};

// A fixed distance from the feet can still put dashes on a raised muzzle
// or a foreshortened blade. Reserve the actual projected weapon instead.
struct WeaponMask {
    Vector2 base,span;
    float radius;
    WeaponMask(const View& view,const Guide& g):base(view.project(g.base)),span(view.project(g.tip)-base),
        radius(.17f*view.height/view.camera.fovy+5.f*view.scale()){}
    bool clear(Vector2 at) const {
        const float t=Vector2DotProduct(at-base,span)/std::max(.001f,Vector2LengthSqr(span));
        return Vector2DistanceSqr(at,base+span*std::clamp(t,0.f,1.f))>radius*radius;
    }
};

inline void drawGuide(const View& view,const State& s,const Guide& g,Cursor cursor,Color tint){
    const Pen pen{view.scale()};
    const float k=pen.k;
    const Masks masks(view,s);
    const WeaponMask weapon(view,g);
    auto clear=[&](Vector2 at,float room){
        return Vector2Distance(at,cursor.at)>(23.f+room)*k&&masks.clear(at,room*k);
    };
    // Show Starfall's charged footprint during the windup. Leave the
    // validated body marks, cursor and weapon clear of the perimeter.
    if(g.fieldRadius>0.f)for(int i=0;i<32;++i){
        const float angle=2.f*PI*i/32.f;
        const auto at=view.floor(g.lanes[0].to+dir(angle)*g.fieldRadius,.06f);
        if(!clear(at,6.f)||!weapon.clear(at))continue;
        const auto tangent=Vector2Normalize(view.floor(g.lanes[0].to+dir(angle+.01f)*g.fieldRadius,.06f)-at);
        pen.line(at-tangent*(3.6f*k),at+tangent*(3.6f*k),1.7f,tint,.75f);
    }
    for(int i=0;i<g.count;++i){
        const auto& lane=g.lanes[i];
        const auto a=view.floor(lane.from);
        const auto b=g.sweeping&&!lane.wall?view.project(g.tip):view.floor(lane.to);
        const float length=Vector2Distance(a,b);
        if(length<1.f)continue;
        const Vector2 axis=(b-a)/length,across={-axis.y,axis.x};
        // A forward sample every few dozen pixels. Scale up the spacing on
        // long shots so the rail stays a guide even at the closest zoom.
        const float step=std::max((i?39.f:26.f)*k,length/(i?8.f:16.f));
        const float start=std::max(36.f*k,std::min(.44f*length,view.height/view.camera.fovy*1.32f));
        if(!g.sweeping&&!g.released)for(float d=start;d+17.f*k<length;d+=step){
            const auto pos=a+axis*d;
            if(!clear(pos,5.f)||!weapon.clear(pos))continue;
            const auto half=axis*((i?3.f:4.35f)*k);
            pen.line(pos-half,pos+half,i?1.55f:1.85f,tint,i?.56f:g.power?.9f:.75f);
        }
        if(lane.body||!clear(b,8.f))continue;
        if(lane.wall){
            for(float offset:{0.f,4.f}){
                const auto at=b-axis*(offset*k);
                pen.line(at-across*(5.8f*k),at+across*(5.8f*k),1.7f,caution,i?.64f:.94f);
            }
        }else if(i){
            pen.line(b-across*(3.6f*k),b+across*(3.6f*k),1.45f,tint,.59f);
        }else{
            const float opacity=g.released?.53f:g.committed?.94f:.82f;
            const auto tip=b+axis*(g.sweeping?6.f*k:0.f);
            pen.chevron(tip,tip-axis*(4.8f*k),across*(7.6f*k),2.25f,tint,opacity);
        }
    }
    // Cap the whole volley at four unique contacts. Flank the hull instead
    // of placing a second dot or crosshair on the enemy.
    for(int i=g.marked-1;i>=0;--i){
        const Enemy& e=s.enemies[g.contacts[i]];
        const auto at=view.floor(e.pos);
        const float r=e.radius*view.height/view.camera.fovy+10.f*k;
        for(float side:{-1.f,1.f}){
            const auto apex=at+Vector2{side*r,0};
            if(!clear(apex,8.f))continue;
            pen.chevron(apex,apex+Vector2{side*5.5f*k,0},Vector2{0,7.2f*k},i?1.8f:2.3f,tint,i?.73f:.98f);
        }
    }
}
} // namespace ml::targeting

namespace ml {
struct Targeting {
private:
    struct Aperture {
        targeting::Cursor cursor;
        Color color;
        float scale,radius,hit;
        bool motion;
    };
    std::optional<Aperture> deferred;
public:
    targeting::Feedback feedback{};
    void clear(){deferred.reset();feedback={};}
    void update(const State& s,int slot,float dt){
        deferred.reset();
        feedback.update(s,slot,dt);
    }
    // The HUD can shade the field almost black at the window edges. Keep
    // just the input ring above it. No second trace or second mouse sample.
    void aperture(){
        if(!deferred)return;
        const auto& a=*deferred;
        rlSetTexture(rlGetTextureIdDefault());
        rlBegin(RL_QUADS);
        targeting::Pen{a.scale}.aperture(a.cursor,a.color,a.radius,a.hit,a.motion);
        rlEnd();
        rlSetTexture(0);
        deferred.reset();
    }
    void draw(const Camera3D& camera,const State& s,const Map& map,int slot,float aim,bool stick,
              Vector2 mouse,float seconds,bool motion,bool deferAperture=false) {
        deferred.reset();
        if(!targeting::visible(s,slot))return;
        const targeting::View view{camera,GetScreenWidth(),GetScreenHeight()};
        if(view.width<=0||view.height<=0||camera.fovy<=0)return;
        const auto& p=s.players[slot];
        if(!std::isfinite(aim))aim=p.yaw;
        const auto guide=targeting::guide(s,map,slot,aim,seconds,feedback);
        const auto cursor=targeting::cursor(view,guide,p.pos,aim,stick,mouse);
        const auto color=droneActive(s,slot)?targeting::circuit(Element::Arc):
                         p.diver==Diver::Mote?targeting::school(p.element):targeting::circuit(p.element);
        if(guide.count){
            rlSetTexture(rlGetTextureIdDefault());
            rlBegin(RL_QUADS);
            targeting::drawGuide(view,s,guide,cursor,color);
            rlEnd();
            rlSetTexture(0);
        }
        const float radius=combatActive(s)?15.f:12.6f;
        deferred=Aperture{cursor,color,view.scale(),radius,feedback.owner==slot?feedback.hit:0.f,motion};
        if(!deferAperture)aperture();
    }
};
} // namespace ml
