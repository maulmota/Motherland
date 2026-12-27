#include "aftermath.hpp"
#include "district.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace ml;

namespace {
void fail(const char* test,int line) {
    std::fprintf(stderr,"Aftermath test failed at line %d: %s\n",line,test);
    std::exit(1);
}
#define CHECK(expr) do { if(!(expr)) fail(#expr,__LINE__); } while(false)

struct Geometry {
    Geo armor,embers,decals;
    void draw(const Aftermath& fx,Vec2 focus,float clock=1.25f) {
        armor.clear(); embers.clear(); decals.clear();
        fx.draw(armor,embers,decals,{focus.x,1,focus.z},clock);
    }
    std::size_t total() const {
        return armor.vertices.size()+embers.vertices.size()+decals.vertices.size();
    }
    void check() const {
        for(auto g:{&armor,&embers,&decals}) {
            CHECK(g->vertices.size()%3==0);
            for(const auto& v:g->vertices) {
                CHECK(std::isfinite(v.pos.x) && std::isfinite(v.pos.y) && std::isfinite(v.pos.z));
                CHECK(std::isfinite(v.emission) && v.emission>=0);
                CHECK(std::abs(Vector3Length(v.normal)-1)<.001f);
            }
        }
    }
};

bool same(const Geo& a,const Geo& b) {
    if(a.vertices.size()!=b.vertices.size()) return false;
    for(std::size_t i=0;i<a.vertices.size();++i) {
        const Vertex& x=a.vertices[i],&y=b.vertices[i];
        if(Vector3DistanceSqr(x.pos,y.pos)>1.e-10f || x.color.r!=y.color.r ||
           x.color.g!=y.color.g || x.color.b!=y.color.b || x.color.a!=y.color.a ||
           x.emission!=y.emission) return false;
    }
    return true;
}

State strike(const Map& m,Vec2 p,EventKind kind,Element element=Element::Fire) {
    State state{};
    state.seed=m.seed; state.tick=33; state.eventCount=1;
    const float amount=(kind==EventKind::Cast || kind==EventKind::Blast) ? 4.2f : 56.f;
    state.events[0]={kind,element,p-Vec2{3,0},p,amount,0,23};
    return state;
}

void lifecycle(const Map& m) {
    Aftermath fx;
    Geometry g;
    const Vec2 p=m.rooms[0].center;
    State s=strike(m,p,EventKind::Kill);
    g.draw(fx,p); CHECK(g.total()==0);
    fx.update(s,m,0.f);
    g.draw(fx,p); g.check();
    CHECK(!g.armor.vertices.empty() && !g.decals.vertices.empty());
    const auto initial=g.total();
    const auto launchVertices=g.armor.vertices.size();
    fx.update(s,m,0.f);
    g.draw(fx,p); CHECK(g.total()==initial);
    g.draw(fx,{-50,-50}); CHECK(!g.total());
    s.eventCount=0;
    ++s.tick;
    fx.update(s,m,.27f);
    g.draw(fx,p); g.check();
    float x=0;
    for(auto& v:g.armor.vertices) x+=v.pos.x;
    CHECK(x/g.armor.vertices.size()>p.x+.1f);
    // The cable must follow its plate throughout the arc and settle. A wire
    // spawned fully formed on contact would change topology on the last hop.
    for(int i=0;i<120;++i) {
        fx.update(s,m,TickDt); g.draw(fx,p);
        CHECK(g.armor.vertices.size()==launchVertices);
    }
    fx.update(s,m,3.73f);
    g.draw(fx,p); g.check();
    const Geo resting=g.armor;
    CHECK(!resting.vertices.empty());
    for(const auto& v:resting.vertices) CHECK(v.pos.y<.27f);
    fx.update(s,m,7.f);
    g.draw(fx,p);
    CHECK(same(resting,g.armor) && g.embers.vertices.empty());
    fx.update(s,m,7.f);
    g.draw(fx,p); CHECK(g.total()>0);
    fx.update(s,m,10.f);
    g.draw(fx,p); CHECK(g.total()==0);
}

void priorities(const Map& m) {
    const Vec2 p=m.spawn;
    for(EventKind main:{EventKind::Kill,EventKind::Cast}) {
        Aftermath once,paired;
        State s=strike(m,p,main);
        once.update(s,m,0);
        s.eventCount=2; s.events[1]=s.events[0];
        s.events[0].kind=main==EventKind::Kill ? EventKind::Hit : EventKind::Blast;
        paired.update(s,m,0);
        Geometry a,b;
        a.draw(once,p); b.draw(paired,p);
        CHECK(same(a.armor,b.armor) && same(a.embers,b.embers) && same(a.decals,b.decals));
    }

    State s=strike(m,p,EventKind::Hit,Element::Arc);
    Aftermath fx;
    Geometry g;
    s.events[0].value=22;
    fx.update(s,m,0);
    g.draw(fx,p); CHECK(!g.total());
    s.events[0].value=52; ++s.tick;
    fx.update(s,m,0);
    g.draw(fx,p); CHECK(g.total()>0);
    --s.tick; s.eventCount=0;
    fx.update(s,m,.1f);
    g.draw(fx,p); CHECK(!g.total());
    fx.reset();
    s=strike(m,p,EventKind::Kill);
    fx.update(s,m,0);
    ++s.seed; s.eventCount=0;
    fx.update(s,m,.1f);
    g.draw(fx,p); CHECK(!g.total());
    s=strike(m,p,EventKind::Kill);
    s.events[0].to.x=std::numeric_limits<float>::quiet_NaN();
    fx.update(s,m,.1f);
    g.draw(fx,p); CHECK(!g.total());
}

void elementsAndPressure(const Map& m) {
    const Vec2 p=m.spawn;
    for(Element e:{Element::Arc,Element::Fire,Element::Corruption}) {
        Aftermath fx;
        Geometry g;
        State s=strike(m,p,EventKind::Cast,e);
        fx.update(s,m,0);
        s.eventCount=0; ++s.tick;
        fx.update(s,m,.58f);
        g.draw(fx,p); g.check();
        CHECK(!g.embers.vertices.empty() && !g.decals.vertices.empty());
        const Color c=g.embers.vertices.front().color;
        if(e==Element::Arc) CHECK(c.b>c.r);
        if(e==Element::Fire) CHECK(c.r>c.b);
        if(e==Element::Corruption) CHECK(c.b>c.g && c.r>c.g);
    }
    Aftermath fx;
    State s=strike(m,p,EventKind::Kill);
    fx.update(s,m,0);
    ++s.tick; s.eventCount=0;
    fx.update(s,m,4);
    Geometry before;
    before.draw(fx,p);
    CHECK(before.armor.vertices.size()>=12);
    Vec2 landed{};
    for(int i=0;i<12;++i) {
        const auto& point=before.armor.vertices[i].pos;
        landed+=Vec2{point.x,point.z}/12;
    }
    s=strike(m,landed,EventKind::Cast);
    s.tick=53;
    fx.update(s,m,0);
    s.eventCount=0;
    fx.update(s,m,.09f);
    Geometry g;
    g.draw(fx,p);
    bool thrown=false;
    CHECK(g.armor.vertices.size()>=12);
    for(int i=0;i<12;++i) if(g.armor.vertices[i].pos.y>.09f) thrown=true;
    CHECK(thrown);
}

void obstacles() {
    Map m;
    m.tiles.fill(Tile::Sand);
    m.rooms[0].center={10,10};
    for(int z=0;z<MapSize;++z) m.tiles[z*MapSize+58]=Tile::Block;
    const Vec2 p{57.46f,54.f};
    Aftermath fx;
    Geometry g;
    State s=strike(m,p,EventKind::Kill);
    fx.update(s,m,0);
    ++s.tick;
    s.eventCount=0;
    for(int i=0;i<180;++i) {
        fx.update(s,m,TickDt); g.draw(fx,p);
        for(auto& v:g.armor.vertices) CHECK(v.pos.x<58.001f);
        for(auto& v:g.decals.vertices) CHECK(v.pos.x<58.02f);
    }
    for(const auto& v:g.armor.vertices) {
        const Vec2 projected{v.pos.x,v.pos.z};
        const float ground=roadVertexHeight(m,projected);
        CHECK(v.pos.y>=ground-.05f && v.pos.y<ground+.17f);
    }
}

void crowded(const Map& m) {
    Aftermath fx;
    State s=strike(m,m.spawn,EventKind::Kill);
    s.eventCount=MaxEvents;
    for(int i=0;i<MaxEvents;++i) {
        const Vec2 where=m.rooms[0].center+dir(i*2.4f)*(1.f+.32f*(i%14));
        s.events[i]={i%9==0 ? EventKind::Cast : EventKind::Kill,Element(i%3),
                     where-Vec2{.9f,1.f},where,i%9==0 ? 4.7f : 54.f,0,std::uint32_t(i+1)};
    }
    Geometry g;
    for(int wave=0;wave<3;++wave) {
        ++s.tick;
        fx.update(s,m,.15f);
        g.draw(fx,m.spawn);
        CHECK(g.total()>6000 && g.total()<60000);
        g.check();
    }
    s.eventCount=0;
    const auto start=std::chrono::steady_clock::now();
    for(int i=0;i<180;++i) {
        ++s.tick;
        fx.update(s,m,TickDt);
        g.draw(fx,m.spawn,i*TickDt);
        CHECK(g.total()<60000);
    }
    const auto micros=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
    std::printf("Aftermath steady load %zu triangles, %.1f us per update + draw on this machine\n",
                g.total()/3,micros/180);
    fx.reset();
    g.draw(fx,m.spawn);
    CHECK(g.total()==0);
}

} // namespace

int main() {
    const auto m=generateMap(24017);
    lifecycle(m);
    priorities(m);
    elementsAndPressure(m);
    obstacles();
    crowded(m);
    std::puts("Aftermath OK. One-shot events, cool-down, motion, barriers, geometry and caps.");
}
