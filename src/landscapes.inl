// Included by district.cpp to share the static mesh builder. Local +Z
// faces the viewer except on a deck frame, where it points out of the ground.
namespace landscape {
constexpr C tide=ink(0x22e6cd), pump=ink(0x26666a), kelp=ink(0x23474c);
constexpr C ceramic=ink(0xd7c9bf), dusk=ink(0x513d61), orchid=ink(0xb883ff);
constexpr C acid=ink(0xd2f642), cutBlue=ink(0x81d6ff), vermilion=ink(0xb24628);
constexpr C welding=ink(0x503735), graphite=ink(0x23222b);

constexpr C accent(Theme t) {
    switch(t) {
    case Theme::Brine:return tide;
    case Theme::Glass:return gold;
    case Theme::Frost:return heater;
    case Theme::Rain:return floodLamp;
    default:return acid;
    }
}

// Rim strip and segmented maintenance blocks on a wheel, intake or dial.
void rim(Shop& a,Frame f,float r,int count,C paint,C lamp) {
    const float pitch=tau/float(count);
    a.arc(f,r,r*.101f,0,tau,alloy(steelBlue),36);
    for(int j=0;j<count;++j) {
        const auto q=f.roll(j*pitch);
        a.arc(q.shift({0,0,.005f}),r,.075f*r,.04f*pitch,.82f*pitch,alloy(j%3?paint:zinc),4);
        if(j%3==0)a.plaque(q,{r,0,.013f},.044f*r,.12f*r,glow(lamp,1.36f));
    }
}

// A narrow cable in a long catenary. The heavier chain has a second short
// span and an insulated loop, useful where a machine hangs from a crossbar.
void loop(Shop& a,const Frame& f,V from,V to,float sag,C c) {
    a.lead(f,from,to,sag,.026f,alloy(rubber),11);
    a.lead(f,sub(from,{0,.078f,0}),sub(to,{0,.058f,0}),sag*1.17f,.014f,alloy(c),10);
}

void rail(Shop& a,const Frame& f,float span,C c) {
    a.rod(f,{-.5f*span,.58f,0},{.5f*span,.58f,0},.041f,alloy(c),5);
    a.rod(f,{-.5f*span,.25f,0},{.5f*span,.25f,0},.019f,alloy(steel),4);
    for(int i=-1;i<=1;++i) {
        float x=i*.48f*span;
        a.rod(f,{x,-.055f,0},{x,.6f,0},.031f,alloy(zinc),5);
        a.box(f,{x,.041f,0},{.115f,.078f,.103f},alloy(steelBlue));
    }
}

// The warning paint around a real power outlet should be legible at combat
// zoom. A soft spill is reserved for the few strips where there is a lamp.
void beacon(Shop& a,const Frame& f,float w,C c,bool bright=true) {
    a.hull(f,{0,0,0},{w+.14f,.18f,.21f},.06f,alloy(rubber));
    a.plaque(f,{0,0,.109f},w,.097f,glow(c,bright?2.08f:.74f));
    a.plaque(f,{0,.019f,.112f},w*.78f,.019f,glow(mixInk(c,WHITE,.53f),bright?2.57f:1.f));
    for(float s:{-1.f,1.f}) a.box(f,{s*.36f*w,0,.104f},{.034f,.15f,.042f},alloy(zinc));
}

// A distinct civic stamp for each works. Also used on large floor stencils.
// Keep paint values below the intense hostile tell and skill colours.
void mark(Shop& a,const Frame& f,Theme t,float r,Mat m) {
    const float w=.103f*r;
    if(t==Theme::Brine) {
        // Three cutting waves with a raised float on the left.
        for(int i=0;i<3;++i) {
            float y=(-.62f+.38f*i)*r;
            a.line(f,{{-.93f*r,y},{-.33f*r,y+.137f*r},{.38f*r,y-.04f*r},{.9f*r,y+.13f*r}},w,m);
        }
        a.bar(f,{-.47f*r,.46f*r},{-.47f*r,.91f*r},1.1f*w,m);
        a.bar(f,{-.71f*r,.67f*r},{.12f*r,.67f*r},w,m);
    } else if(t==Theme::Glass) {
        for(int j=0;j<3;++j) {
            auto q=f.roll(j*tau/3);
            a.line(q,{{-.66f*r,.14f*r},{0,.92f*r},{.21f*r,.53f*r}},.92f*w,m);
        }
        a.arc(f,.217f*r,.75f*w,0,tau,m,16);
    } else if(t==Theme::Frost) {
        // Six receiving arms around an empty hexagonal aperture.
        for(int j=0;j<6;++j) {
            auto q=f.roll(j*tau/6.f);
            a.bar(q,{.22f*r,0},{.91f*r,0},w,m);
            a.line(q,{{.71f*r,-.205f*r},{.51f*r,0},{.71f*r,.205f*r}},.84f*w,m);
        }
        a.arc(f,.223f*r,w,0,tau,m,6);
    } else if(t==Theme::Rain) {
        // Raindrop above a stepped spillway. Open at the waterline.
        a.line(f,{{-.48f*r,-.17f*r},{-.58f*r,.054f*r},{0,.91f*r},
                  {.58f*r,.054f*r},{.48f*r,-.17f*r}},1.2f*w,m);
        a.line(f,{{-.91f*r,-.36f*r},{-.24f*r,-.36f*r},{.017f*r,-.58f*r},
                  {.87f*r,-.58f*r}},1.16f*w,m);
        a.bar(f,{-.89f*r,-.73f*r},{-.32f*r,-.73f*r},w,m);
        a.bar(f,{.16f*r,-.27f*r},{.91f*r,-.27f*r},w,m);
    } else {
        // Interlocking forked clamps.
        for(int j:{0,1}) {
            auto q=f.roll(float(j)*2*quarter);
            a.line(q,{{.11f*r,.7f*r},{.59f*r,.62f*r},{.86f*r,.04f*r},{.62f*r,-.57f*r},
                       {.32f*r,-.61f*r}},w,m);
            a.bar(q,{.18f*r,.05f*r},{.8f*r,.05f*r},w,m);
        }
        a.bar(f,{-.26f*r,-.55f*r},{.26f*r,.55f*r},w,m);
    }
}

// Readouts face the tactical camera. All physical feet stay inside the
// supplied footprint, even when the source props turn through a quarter.
void post(Shop& a,const Frame& f,Theme t,float height,int room) {
    const C c=accent(t);
    const bool shortPost=height<1.34f;
    const bool narrow=t==Theme::Frost || t==Theme::Rain;
    float rise=std::min(height,2.62f);
    a.hull(f,{0,.122f,0},{.91f,.266f,.6f},.099f,alloy(steelBlue));

    float h=std::min(rise*.82f,1.88f);
    const Frame q=f.shift({0,rise-.5f*h,narrow?0.f:.08f}).pitch(shortPost?(narrow?-.78f:-.96f):-.35f);
    a.geo.tube(f.at({0,.16f,0}),q.at({0,0,-.092f}),.112f,.084f,alloy(rust),8);
    a.hull(q,{0,0,0},{.86f,h,.19f},.055f,alloy(t==Theme::Glass?ceramic:zinc));
    if(t==Theme::Frost) {
        a.hull(q,{0,.5f*h+.022f,0},{.89f,.087f,.23f},.057f,Mat(ink(0xdceefa),0,Surface::Sand));
        for(float x:{-.33f,-.201f,.297f})
            a.cone(q,{x,h*.5f,.113f},{x,h*.5f-a.n.range(.104f,.213f),.13f},.033f,0,glass(signalIce),5);
    }
    a.rod(f,{-.31f,.181f,0},{-.31f,.353f,0},.072f,alloy(steel),6);
    a.rod(f,{.31f,.181f,0},{.31f,.353f,0},.072f,alloy(steel),6);
    a.geo.tube(f.at({-.31f,.344f,0}),q.at({-.31f,-h*.25f,-.104f}),.032f,.032f,alloy(brass),5);
    a.geo.tube(f.at({.31f,.344f,0}),q.at({.31f,-h*.25f,-.104f}),.032f,.032f,alloy(brass),5);
    for(float s:{-1.f,1.f}) {
        a.box(q,{s*.407f,h*.248f,.094f},{.063f,h*.31f,.052f},alloy(t==Theme::Glass?brass:rust));
        a.box(q,{s*.342f,-.46f*h,.101f},{.133f,.031f,.019f},alloy(brass));
    }
    a.plaque(q,{0,0,.1f},.774f,h*.955f,glass(cavity));
    if(!shortPost) {
        a.number(q.shift({-.32f,-h*.27f,.126f}),0,.484f,glow(c,1.43f));
        a.number(q.shift({.048f,-h*.27f,.126f}),room+1,.484f,glow(c,1.43f));
        for(int j=0;j<7;++j)
            a.plaque(q,{float(j-3)*.082f,-.39f*h,.127f},.045f,.066f,j<room+2?glow(c,2):alloy(slate));
    }
    mark(a,q.shift({0,shortPost?0.f:h*.231f,.119f}),t,std::min(.33f,.33f*h),glow(c,2.9f));
    if(!shortPost) {
        a.box(q,{-.425f,0,.114f},{.029f,.86f*h,.037f},glow(c,2));
        a.spill(q,{0,0,.51f},c,3.8f,3.1f);
    }
    a.spill(q,{0,-h*.24f,.14f},c,2.3f,1.58f);
}

// Each district uses the same immutable prop footprints.
#include "landscapes_brine.inl"
#include "landscapes_glass.inl"
#include "landscapes_iron.inl"
#include "landscapes_frost.inl"
#include "landscapes_rain.inl"

void terrain(Builder& b,Theme t) {
    const Map& m=b.m;
    RoadEdges edges;
    for(int z=-pad;z<MapSize+pad;++z) for(int x=-pad;x<MapSize+pad;++x) {
        const float distance=b.terrain.d(x,z);
        if(distance>14.f)continue;
        const Tile k=m.tile(x,z);
        const Vec2 pos{x+.5f,z+.5f};
        const Frame f{lifted(pos)};
        Shop a=b.at(pos,std::uint32_t(Terrain::index(x,z)));
        if(isFloor(k)) {
            roadSurface(a.geo,m,x,z,edges);
            if(t==Theme::Brine) brine::deck(a,f,x,z,k);
            else if(t==Theme::Glass)solar::deck(a,f,x,z,k);
            else if(t==Theme::Frost)rime::deck(a,f,x,z,k);
            else if(t==Theme::Rain)flood::deck(a,f,x,z,k);
            else iron::deck(a,f,x,z,k);
            continue;
        }
        if(t==Theme::Brine) {
            brine::shore(a,f,m,x,z,k,distance);
            continue;
        }
        if(t==Theme::Rain) {
            flood::shore(a,f,m,x,z,k,distance);
            continue;
        }
        if(k==Tile::Block) {
            // A machine has a shaped plinth. Let the same swept sediment
            // continue underneath it instead of painting the tile bounds.
            roadSurface(a.geo,m,x,z,edges);
            continue;
        }
        if(k==Tile::Pit) {
            if(t==Theme::Frost) {
                rime::crevasse(a,f,m,x,z);
                continue;
            }
            pit(a,f,m,x,z);
            if(t==Theme::Glass && a.n.rolls(.23f))
                solar::shards(a,f.shift({0,-2.04f,0}),.57f,1.57f,3);
            continue;
        }
        Corner corners[]{corner(m,b.terrain,x,z),corner(m,b.terrain,x,z+1),
                         corner(m,b.terrain,x+1,z+1),corner(m,b.terrain,x+1,z)};
        for(auto& v:corners) {
            const float grain=grainAt(v.v.x*.213f,v.v.z*.24f,m.seed);
            if(t==Theme::Glass) {
                v.v.y*=1.53f;
                const float s=std::sin(v.v.x*.66f+v.v.z*.41f+grain*2.1f);
                v.c=mixInk(ink(0x694d74),ink(0xc2acc6),std::clamp(.14f+.66f*grain+.20f*s+.082f*v.v.y,0.f,1.f));
            } else if(t==Theme::Frost) {
                v.v.y*=1.23f;
                v.c=mixInk(ink(0x7195b2),ink(0xe5f6ff),std::clamp(.085f+.91f*grain+.068f*v.v.y,0.f,1.f));
            } else {
                v.c=mixInk(ink(0x55372d),ink(0x946543),grain);
            }
        }
        auto mat=[&](int i){return Mat(corners[i].c,0,finish(k));};
        a.geo.quad(corners[0].v,corners[1].v,corners[2].v,corners[3].v,mat(0),mat(1),mat(2),mat(3));
        const float y=(corners[0].v.y+corners[2].v.y)*.5f;
        if(t==Theme::Glass)solar::shore(a,f,m,x,z,y,distance);
        else if(t==Theme::Frost)rime::shore(a,f,m,x,z,y,distance);
        else iron::shore(a,f,m,x,z,y,distance);
    }
}

// The sides of a dogleg have different lengths. Match adjacent mitres at
// each junction and space the fixtures along each edge independently.
void guideway(Builder& b,int r,Theme t) {
    const float width=railOffset(b.m,r,t==Theme::Brine?2.27f:t==Theme::Glass?2.1f:
                                  t==Theme::Rain?2.36f:t==Theme::Frost?1.25f:1.43f,
                                  t==Theme::Graveyard?.56f:.24f);
    const float nearBay=t==Theme::Glass?6.42f:7.8f;
    const float farBay=r==RoomCount-2 && t!=Theme::Glass ? 8.8f : nearBay;
    const auto& lane=b.m.roads[r];
    auto mitre=[&](size_t i) {
        const Vec2 u=i ? normalized(lane[i]-lane[i-1]) : normalized(lane[1]-lane[0]);
        const Vec2 v=i+1<lane.size() ? normalized(lane[i+1]-lane[i]) : u;
        return Vec2{-u.z-v.z,u.x+v.x}/std::max(.61f,1.f+dot(u,v));
    };
    for(float sign:{-1.f,1.f})for(size_t j=1;j<lane.size();++j) {
        const Vec2 left=mitre(j-1),right=mitre(j);
        const Vec2 start=lane[j-1]+left*(sign*width),end=lane[j]+right*(sign*width);
        const int count=std::max(1,int(std::round(dist(start,end))));
        const Vec2 step=(end-start)/float(count);
        const Vec2 along=normalized(step),acrossLane{-along.z,along.x};
        for(int k=0;k<count;++k) {
            const float lo=float(k)/count,hi=float(k+1)/count,mid=(lo+hi)*.5f;
            const Vec2 p=start+(end-start)*mid;
            if(dist(p,lane.front())<nearBay || dist(p,lane.back())<farBay || !isFloor(surface(b.m,p)))continue;
            Shop a=b.at(p,std::uint32_t(3571*r+103*j+k));
            auto band=[&](float offset,float w,float y,Mat mat) {
                auto at=[&](float x,float t) {
                    return lifted((start+left*x)*(1-t)+(end+right*x)*t,.014f+y);
                };
                float x0=offset-w*.5f,x1=offset+w*.5f;
                a.geo.quad(at(x0,lo),at(x1,lo),at(x1,hi),at(x0,hi),mat);
            };
            Frame q{lifted(p,.014f),lifted(acrossLane),lifted(step),{0,1,0}};
            if(t==Theme::Graveyard) {
                band(0,.64f,0,alloy(iron::coal));
                band(0,.459f,.002f,alloy(welding));
                for(float s:{-1.f,1.f})band(s*.227f,.053f,.005f,alloy(zinc));
                if(k==0 || k+1==count) q.x=lifted(left*(1-mid)+right*mid);
                iron::cleats(a,q,sign,k);
            } else if(t==Theme::Brine) {
                band(0,.22f,0,alloy(tar));
                band(0,.091f,.004f,alloy(zinc));
                if(k%4==1)a.plaque(q,{0,0,.007f},.057f,.37f,glow(tide,.76f));
                if(k%5==2 && k+1<count)grating(a,q.shift({-.36f*sign,0,.001f}),.37f,.85f);
            } else if(t==Theme::Frost) {
                // Paired snowcat tracks. The cleats disappear under windrows.
                band(0,.414f,0,alloy(ink(0x34485b)));
                band(-.166f*sign,.045f,.002f,alloy(zinc));
                for(int l=-1;l<=1;++l) {
                    auto track=q.shift({0,l*.32f,.004f});
                    a.line(track,{{-.164f,-.034f},{0,.032f},{.164f,-.034f}},.069f,alloy(steelBlue));
                }
                if(k%5==1) {
                    a.plaque(q,{sign*.379f,0,.005f},.126f,.67f,alloy(polarPaint));
                    a.plaque(q,{sign*.379f,.23f,.007f},.088f,.139f,glow(heater,.87f));
                    if(k%15==(sign>0?1:6))a.spill(q,{sign*.379f,.23f,.281f},heater,2.67f,1.21f);
                }
            } else if(t==Theme::Rain) {
                band(0,.146f,0,alloy(ink(0x905934)));
                band(-.16f*sign,.038f,.002f,alloy(ferryPaint));
                if(k%4==0) {
                    grating(a,q.shift({.341f*sign,0,0}),.36f,.83f);
                    a.plaque(q,{0,0,.006f},.083f,.283f,glow(floodLamp,.94f));
                    if(k%12==(sign>0?0:4))a.spill(q,{0,0,.284f},floodLamp,2.89f,1.62f);
                }
            } else if(k%3!=0) {
                a.plaque(q,{0,0,.002f},.043f,.947f,alloy(brass));
            } else {
                const auto jewel=q.roll(.5f*quarter);
                a.plaque(jewel,{0,0,.004f},.31f,.31f,alloy(dusk));
                a.plaque(jewel,{0,0,.006f},.18f,.18f,glow(gold,.61f));
            }
        }
    }
}

// Stencils are confined to the deck. Behind the visual story the path
// always follows the generated route, down to the final bend of each lane.
void markings(Builder& b,Theme t) {
    const Map& m=b.m;
    for(int r=0;r<RoomCount-1;++r) {
        const auto& lane=m.roads[r];
        guideway(b,r,t);
        for(size_t j=1;j<lane.size();++j) {
            const Vec2 edge=lane[j]-lane[j-1];
            const Vec2 along=normalized(edge),right{-along.z,along.x};
            for(int k=2;k+.5f<length(edge);k+=7) {
                Vec2 p=lane[j-1]+along*(k+.5f);
                if(dist(p,m.rooms[r].center)<6.25f || dist(p,m.rooms[r+1].center)<6.25f)continue;
                Shop a=b.at(p,std::uint32_t(3571*r+103*j+k));
                Frame road{lifted(p,.014f),lifted(right),lifted(along),{0,1,0}};
                for(int l=0;l<2;++l) {
                    auto q=road.shift({0,-.19f+.36f*l,.009f});
                    a.line(q,{{-.32f,-.14f},{0,.03f},{.32f,-.14f}},.094f,stone(tint(accent(t),.54f)));
                }
            }
        }
    }
    for(int r=0;r<RoomCount;++r) {
        const auto center=m.rooms[r].center;
        Shop a=b.at(center,30371U+std::uint32_t(r));
        const Frame floor=towardsCamera(center,.018f).pitch(-quarter);
        for(float sign:{-1.f,1.f}) {
            auto q=streetVent(m,r,sign);
            drain(a,q,1.64f,.55f,accent(t),true);
            const Frame lamp=q.shift({.91f,0,.006f});
            a.plaque(lamp,{0,0,0},.146f,.55f,alloy(steelBlue));
            a.plaque(lamp,{0,0,.003f},.037f,.47f,glow(accent(t),1.4f));
            a.spill(lamp,{0,0,.38f},accent(t),2.23f,1.14f);
        }
        if(t==Theme::Brine)brine::court(a,floor,r,worksPlan(m,r));
        else if(t==Theme::Glass)solar::court(a,floor,r,worksPlan(m,r));
        else if(t==Theme::Frost)rime::court(a,floor,r,worksPlan(m,r));
        else if(t==Theme::Rain)flood::court(a,floor,r,worksPlan(m,r));
        else iron::court(a,floor,r,worksPlan(m,r));
    }
}

void build(Builder& b,Theme t) {
    terrain(b,t);
    markings(b,t);
    const auto& map=b.m;
    std::array<unsigned,RoomCount> signs{},ruins{};
    salvagers::Corners corners;
    for(size_t i=0;i<map.props.size();++i) {
        const auto& p=map.props[i];
        Shop a=b.at(p.center,p.seed);
        int room=p.room>=0?p.room:nearestRoom(map,p.center);
        const bool landmark=i<RoomCount && p.room==int(i);
        float w=2*std::max(p.half.x,p.half.z),d=2*std::min(p.half.x,p.half.z);
        float h=headroom(map,p.center,std::max(.61f*w,.71f*d));
        // At the back of an arena the outer service strip may run between
        // a landmark and the skyline. Preserve a low landmark in front of
        // that strip. Front props stay below head level along a player lane.
        const Vec2 offset=p.center-map.rooms[room].center;
        const bool behind=offset.x+offset.z<-1.3f;
        h=std::max(h,landmark?3.24f:behind?2.27f:1.16f);
        const Frame f=Frame{lifted(p.center)}.yawed(p.half.z>p.half.x?quarter:0);
        const int corner=landmark?-1:corners.plan(map,p);
        if(!landmark && salvagers::camp(a,map,p,f,w,d,corner))continue;
        if(corner>=0) {
            if(t==Theme::Brine)brine::capstan(a,f,corner==2);
            else if(t==Theme::Glass)solar::focusingTable(a,f,corner==2);
            else if(t==Theme::Frost)rime::sled(a,f,w,d,corner==2);
            else if(t==Theme::Rain)flood::skiff(a,f,w,d,corner==2);
            else iron::mill(a,f,corner==2);
            continue;
        }
        // Each room has two service islands, placed independently by the
        // route generator. Use the first for wayfinding, the second for a
        // different piece of live machinery. A straight-on helmet shot
        // should never find two identical signs flanking the diver.
        if(!landmark && p.kind==PropKind::Sign) {
            if((signs[room]++%2)==0) {
                // Keep the tilted glass and its lower fasteners on the long
                // axis of narrow ploughed and wet safety islands.
                const auto face=t==Theme::Frost || t==Theme::Rain?f:
                                towardsCamera(p.center).yawed(a.n.range(-.17f,.19f));
                post(a,face,t,h,room);
            }
            else if(t==Theme::Brine)brine::meter(a,f);
            else if(t==Theme::Glass)solar::receiver(a,f,p.center,room);
            else if(t==Theme::Frost)rime::heaterBank(a,f,w,d,.96f);
            else if(t==Theme::Rain)flood::turnstile(a,f);
            else iron::weldingSet(a,f);
            continue;
        }
        if(!landmark && (p.kind==PropKind::Rubble || p.kind==PropKind::Rock) && (ruins[room]++%2)==1) {
            if(t==Theme::Glass) {solar::crown(a,f,w,d,h);continue;}
            if(t==Theme::Graveyard) {iron::hand(a,f,w,d,h);continue;}
        }
        const int plan=worksPlan(map,room);
        if(t==Theme::Brine)brine::object(a,f,p,w,d,h,room,landmark,plan);
        else if(t==Theme::Glass)solar::object(a,f,p,w,d,h,room,landmark,plan);
        else if(t==Theme::Frost)rime::object(a,f,p,w,d,h,room,landmark,plan);
        else if(t==Theme::Rain)flood::object(a,f,p,w,d,h,room,landmark,plan);
        else iron::object(a,f,p,w,d,h,room,landmark,plan);
    }
    // Off-road silhouettes use the same view corridor test as the city.
    // Leave water, dune crests and mounds of old steel visible between them.
    for(int z=-4;z<MapSize+6;z+=5)for(int x=-4;x<MapSize+6;x+=5) {
        const Vec2 p{x+.5f,z+.5f};
        Shop a=b.at(p,428173U+std::uint32_t(Terrain::index(x,z)));
        const float clearance=b.terrain.d(x,z);
        if(clearance<2.74f || clearance>10.74f || a.n.rolls(t==Theme::Graveyard?.15f:.36f))continue;
        float w=std::min(clearance*1.07f,a.n.range(2.75f,4.31f));
        const float ground=t==Theme::Brine?-.375f:t==Theme::Rain?FloodWaterY:
                           b.terrain.height(x,z)*(t==Theme::Glass?1.49f:t==Theme::Frost?1.11f:.89f)-.12f;
        float h=std::min(headroom(map,p,w*.76f)-ground,a.n.range(3.5f,8.9f));
        const auto f=towardsCamera(p,ground);
        if(h<1.63f)continue;
        if(t==Theme::Brine)brine::horizon(a,f,w,h);
        else if(t==Theme::Glass)solar::horizon(a,f,w,h);
        else if(t==Theme::Frost)rime::horizon(a,f,w,h);
        else if(t==Theme::Rain)flood::horizon(a,f,w,h);
        else iron::horizon(a,f,w,h);
    }
}
} // namespace landscape
