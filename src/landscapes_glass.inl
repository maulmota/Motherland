// Glass Reach. A violet sea of salt divided by smoked heliostats. Gold
// traces on the deck continue through the instrumentation of each mirror.
namespace solar {
constexpr C blackGlass=ink(0x171327),rain=ink(0x614d83),ultraviolet=ink(0xb174fa);
constexpr C gilt=ink(0xd2a351), plum=ink(0x47314c), pearl=ink(0xe2dede);

void shards(Shop& a,const Frame& f,float spread,float h,int count) {
    // Cleaved crystals with oblique terminations, chips and internal gold
    // seams. A cluster leans into the same wind as the nearby dunes.
    const float lean=a.n.range(-.32f,.16f);
    for(int j=0;j<count;++j) {
        const float angle=float(j)*2.39996f;
        const float d=spread*std::sqrt(float(j)/count);
        Frame q=f.shift({d*std::cos(angle),-.061f,d*std::sin(angle)})
                 .roll(lean+a.n.range(-.47f,.29f)).pitch(a.n.range(-.19f,.32f));
        const float up=h*(j==0?1.f:a.n.range(.29f,.87f));
        const float r=std::min(.27f*h,a.n.range(.109f,.247f)*spread);
        const float spin=a.n.u()*tau;
        const Vector3 apex=q.at({r*.42f,up,-r*.05f});
        const bool bright=a.n.rolls(.24f);
        for(int k=0;k<5;++k) {
            auto v=[&](int index,bool upper) {
                const float th=spin+index*tau/5;
                const float u=std::cos(th),w=std::sin(th);
                const float scale=upper?.96f:1.16f;
                return q.at({r*u*scale,upper?up*(.746f+.121f*u):-.12f,r*w*scale});
            };
            auto b0=v(k,false),b1=v(k+1,false),a0=v(k,true),a1=v(k+1,true);
            const Mat base=glass(blackGlass,.039f);
            const Mat face=glass(k==1?rain:k==3?plum:ink(0x332951),bright?.18f:.07f);
            a.geo.quad(b0,a0,a1,b1,base,face,face,base);
            a.geo.tri(a0,apex,a1,face,glass(k==2?gold:orchid,bright?.86f:.39f),face);
            if(k==1 && bright) a.geo.tube(b0,a0,.011f,.007f,glow(gold,1.02f),4,false);
        }
    }
}

void deck(Shop& a,const Frame& f,int x,int z,Tile k) {
    auto q=f.pitch(-quarter);
    if(k!=Tile::Sand) {
        float off=x%2==0?-.47f:.47f;
        if(z%3==0) {
            a.plaque(q,{0,.463f,.003f},.999f,.061f,glass(blackGlass));
            a.plaque(q,{0,.452f,.005f},.999f,.016f,alloy(gilt));
        }
        if(x%3==0) {
            a.plaque(q,{off,0,.006f},.026f,.985f,alloy(dusk));
            if(z%3==0) {
                const auto gem=q.shift({off,.46f,.009f}).roll(.5f*quarter);
                a.plaque(gem,{0,0,0},.129f,.129f,alloy(brass));
                a.plaque(gem,{0,0,.003f},.078f,.079f,glass(blackGlass));
            }
        }
    }
    if(a.n.rolls(k==Tile::Sand?.106f:.042f)) {
        const auto field=f.shift({a.n.range(-.12f,.12f),.009f,a.n.range(-.21f,.17f)});
        for(int i=0;i<4;++i) {
            float width=a.n.range(.021f,.174f);
            Frame g=field.shift({a.n.range(-.24f,.26f),.011f,a.n.range(-.22f,.29f)}).yawed(a.n.range(-.12f,.37f));
            shard(a,g,width,.032f,.62f*width,glass(i?plum:gilt,.069f));
        }
    }
}

void shore(Shop& a,const Frame& f,const Map& m,int x,int z,float y,float distance) {
    if(distance>9.f)return;
    const Frame q=f.shift({0,y,0}).yawed(a.n.range(.3f,1.11f));
    bool front=false;
    constexpr int neighbors[][2]={{0,1},{1,0},{0,-1},{-1,0}};
    for(int i=0;i<4;++i) {
        if(!isFloor(m.tile(x+neighbors[i][0],z+neighbors[i][1])))continue;
        front=true;
        auto ledge=f.yawed(i*quarter);
        a.box(ledge,{0,.018f,.374f},{.981f,.266f,.18f},alloy(dusk));
        a.plaque(ledge.pitch(-quarter),{0,-.412f,.162f},.96f,.082f,alloy(gilt));
        if(a.n.rolls(.19f)) {
            a.hull(ledge,{0,.126f,.28f},{.31f,.389f,.21f},.045f,alloy(ceramic));
            a.box(ledge,{0,.333f,.324f},{.19f,.037f,.16f},glow(gold,1.53f));
        }
    }
    const float seam=grainAt(x*.14f,z*.14f,m.seed^0x25a1u);
    if(front) {
        if(a.n.rolls(.19f+.36f*seam)) {
            shards(a,q,.41f,a.n.range(.39f,.91f),seam>.61f?5:2);
        } else if(a.n.rolls(.33f)) {
            auto fallen=q.roll(a.n.range(-.17f,.24f)).pitch(a.n.range(-.23f,.13f));
            a.hull(fallen,{0,.102f,0},{.976f,.189f,.629f},.11f,alloy(dusk));
            a.box(fallen,{0,.21f,0},{.81f,.027f,.49f},glass(blackGlass,.086f));
            a.box(fallen,{0,.226f,.227f},{.79f,.012f,.02f},alloy(gilt));
        }
    } else if(a.n.rolls(seam>.61f?.115f:.022f)) {
        shards(a,q,.61f,a.n.range(.57f,1.47f),seam>.61f?5:2);
    } else if(a.n.rolls(.063f)) {
        boulder(a,q,a.n.range(.22f,.598f),a.n.range(.136f,.43f),dusk);
    }
}

// A segmented aperture tracks the six-fold form of the solar courts.
// Keep the central axis clear and break each stroke at its maintenance joint.
void court(Shop& a,const Frame& f,int room,int plan) {
    float r=room==4?6.61f:room==2?5.67f:4.65f;
    if(plan==1)r*=.91f;
    const Frame plane=f.roll(room*tau/36.f+plan*tau/18.f);
    for(int i=0;i<6;++i) {
        Frame q=plane.roll(i*tau/6.f).shift({0,r,0});
        const float x=r*.535f;
        if(plan==2) {
            // A partly closed aperture. Each stepped leaf tucks underneath
            // its neighbour, exposing a comb of smoked glass at one end.
            a.geo.quad(q.at({-x,-.16f,0}),q.at({x,-.16f,0}),q.at({x*.43f,.758f,0}),
                       q.at({-x,.27f,0}),glass(blackGlass,.033f));
            a.line(q.shift({0,0,.004f}),{{-x,.27f},{x*.43f,.758f},{x,-.16f}},.048f,alloy(gilt));
            for(int j=0;j<6;++j) {
                float u=(.369f-.092f*j)*x;
                a.bar(q.shift({0,0,.006f}),{u,.226f},{u-.29f,.538f-.02f*j},.071f,alloy(rain));
            }
        } else {
            a.plaque(q,{0,0,0},x*2,.29f,alloy(blackGlass));
            a.plaque(q,{0,.09f,.003f},x*2,.041f,alloy(gilt));
            if(plan==1)for(float s:{-1.f,1.f}) {
                auto tip=q.shift({s*x*.58f,.23f,.004f});
                a.line(tip,{{-.33f,0},{0,.57f},{.33f,0}},.046f,alloy(gilt));
                a.plaque(tip,{0,.154f,.003f},.059f,.32f,alloy(ceramic));
            }
        }
        a.plaque(q,{0,-.12f,.004f},x*1.81f,.023f,alloy(ceramic));
        for(int j=-5;j<=5;++j) {
            auto p=q.shift({j*x*.176f,0,.006f});
            if(j==0) {
                a.plaque(p,{0,0,0},.59f,.46f,alloy(dusk));
                mark(a,p.shift({0,0,.005f}),Theme::Glass,.192f,glow(gold,.54f));
            } else {
                a.plaque(p,{0,0,0},.106f,.063f,alloy(rain));
                if((i+j+room)%3==0)a.plaque(p,{0,-.033f,.003f},.209f,.052f,glow(orchid,.62f));
            }
        }
        auto joint=q.shift({.57735f*r,0,0}).roll(-tau/12);
        a.plaque(joint,{0,0,.001f},.34f,.55f,alloy(blackGlass));
        a.plaque(joint,{0,0,.006f},.118f,.429f,glow(gold,.57f));
        if(room==2||room==4) {
            a.arc(plane.roll(i*tau/6).shift({0,0,.002f}),r*.585f,.066f,.17f,.72f,alloy(plum),9);
            a.arc(plane.roll(i*tau/6).shift({0,0,.004f}),r*.601f,.031f,.18f,.49f,alloy(gilt),7);
        }
    }
    if(plan==1 || (plan==0 && (room==1||room==3||room==4))) {
        for(int i=0;i<12;++i) {
            auto petal=plane.roll(i*tau/12.f);
            a.arc(petal,r+.72f,.211f,.03f,.419f,glass(plum,.037f),6);
            a.arc(petal.shift({0,0,.008f}),r+.82f,.048f,.06f,.308f,alloy(gilt),5);
            for(int j=0;j<6;++j) {
                Frame tick=petal.roll(.073f*j);
                a.plaque(tick,{r+1.08f,0,.002f},j==0?.27f:.113f,.027f,alloy(ceramic));
            }
        }
    }
    if(room!=4) {
        auto emblem=f.shift({0,-2.95f,.001f});
        mark(a,emblem,Theme::Glass,.877f,alloy(tint(gilt,.77f)));
        a.number(emblem.shift({1.028f,-.31f,.004f}),room+1,.53f,alloy(rain));
    }
}

// Smoked glass cells carry the reflection of a pale violet sky. A thin foil
// gradient varies continuously across the array instead of per-cell noise.
void mirror(Shop& a,Frame f,float w,float h,bool broken) {
    a.hull(f,{0,0,0},{w,h,.121f},.04f,alloy(ceramic));
    a.plaque(f,{0,0,.063f},w*.954f,h*.919f,alloy(plum));
    const float pixel=w*.882f/5.f;
    const float pitch=h*.86f/3.f;
    float offset=a.n.range(-.27f,.41f);
    auto film=[&](float x,float y) {
        const float shine=std::clamp(.66f*(x/w)+.94f*(y/h)+offset,0.f,1.f);
        return glass(mixInk(blackGlass,ink(0x9869c8),shine),.127f+.49f*shine);
    };
    for(int i=-2;i<=2;++i)for(int j=-1;j<=1;++j) {
        if(broken&&i==2&&j>=0)continue;
        const float x=pixel*i,y=pitch*j;
        const float xa=x-.477f*pixel,xb=x+.477f*pixel;
        const float ya=y-.471f*pitch,yb=y+.471f*pitch;
        a.geo.quad(f.at({xa,ya,.068f}),f.at({xb,ya,.068f}),f.at({xb,yb,.068f}),f.at({xa,yb,.068f}),
                   film(xa,ya),film(xb,ya),film(xb,yb),film(xa,yb));
        a.plaque(f,{x,y,.071f},.88f*pixel,.008f,alloy(dusk));
    }
    for(float s:{-1.f,1.f}) {
        a.plaque(f,{0,s*.463f*h,.068f},.938f*w,.016f,alloy(gilt));
        a.plaque(f,{s*.469f*w,0,.069f},.023f,h*.893f,glow(gold,1.47f));
        a.box(f,{s*.282f*w,-.496f*h,0},{.101f,.104f,.17f},alloy(gilt));
    }
    if(broken) {
        a.line(f.shift({0,0,.074f}),{{.311f*w,.32f*h},{.181f*w,.04f*h},{.27f*w,-.09f*h},{.104f*w,-.41f*h}},.034f,alloy(graphite));
        a.line(f.shift({0,0,.079f}),{{.188f*w,.03f*h},{.06f*w,.13f*h},{-.11f*w,.11f*h}},.012f,alloy(ceramic));
    } else {
        a.line(f.shift({0,0,.074f}),{{-.267f*w,-.418f*h},{-.114f*w,-.04f*h},{.086f*w,.419f*h}},.015f,glass(rain,.43f));
    }
}

void tracker(Shop& a,const Frame& f,float span,float h,bool broken) {
    const float rise=std::min(h*.69f,span*.79f);
    a.hull(f,{0,.105f,0},{span*.71f,.236f,.71f*span},.126f,alloy(dusk));
    a.cone(f,{0,.168f,0},{0,rise,0},.124f*span,.057f*span,alloy(ceramic),7);
    a.rod(f,{0,rise*.477f,0},{0,rise*.688f,0},.116f*span,alloy(gilt),7);
    auto top=f.shift({0,rise,0});
    a.rod(top,{-.31f*span,0,0},{.31f*span,0,0},.084f,alloy(steel),7);
    for(float s:{-1.f,1.f}) {
        a.rod(top,{s*.238f*span,0,0},{s*.054f*span,-rise*.47f,0},.047f,alloy(gilt),5);
    }
    const float pitch=std::min(.53f*span,.85f*h);
    const float tilt=broken?-1.15f:a.n.range(-.926f,-.41f);
    auto face=top.pitch(tilt).roll(broken?.136f:.0f).shift({0,0,.126f});
    mirror(a,face,span,pitch,broken);
    if(!broken) {
        beacon(a,f.shift({0,.226f,.339f*span}),span*.31f,orchid);
        a.spill(f,{0,.55f,.481f*span},orchid,4.97f,3.73f);
    }
}

void needle(Shop& a,const Frame& f,float height,float r) {
    a.cone(f,{0,-.09f,0},{0,height*.69f,0},r,r*.47f,alloy(ceramic),6);
    a.cone(f,{0,height*.675f,0},{0,height*.79f,0},r*.525f,r*.47f,alloy(gilt),6);
    a.cone(f,{0,height*.79f,0},{0,height,0},r*.47f,.023f,glass(rain,.53f),6);
    a.rod(f,{0,height*.787f,0},{0,height*.822f,0},r*.515f,glow(gold,2.46f),6);
    for(float s:{-1.f,1.f}) {
        a.rod(f,{s*r*.39f,height*.77f,0},{s*r*.79f,.13f,0},.022f,alloy(gilt),5);
    }
}

// The azimuth drive circles a matte-black target. The individual mirrors
// are on actual hinges so their crowns pick up different glints.
void eclipseDrive(Shop& a,const Frame& f,float r,int room) {
    a.rod(f,{0,0,-.219f},{0,0,.02f},.522f*r,alloy(gilt),24);
    a.disc(f.shift({0,0,.053f}),.451f*r,glow(gold,2.51f),32);
    a.rod(f,{.036f*r,.008f*r,.054f},{.036f*r,.008f*r,.12f},.401f*r,glass(blackGlass,.08f),32);
    for(int j=0;j<12;++j) {
        auto q=f.roll(j*tau/12);
        const float outer=j%2==0?1.f:.87f;
        const bool missing=room==3&&(j==2||j==11);
        a.rod(q,{.27f*r,0,-.16f},{r*outer,0,-.16f},.036f,alloy(gilt),5);
        if(missing) continue;
        const float tilt=.12f+.22f*std::sin(float(j)*1.19f);
        const Frame blade=q.shift({0,0,-.04f}).pitch(tilt);
        const float d=r*outer;
        const V v0=blade.at({.536f*r,-.096f*r,0});
        const V v1=blade.at({d,-.143f*r,.16f});
        const V v2=blade.at({d,.143f*r,.16f});
        const V v3=blade.at({.536f*r,.096f*r,0});
        const auto high=glass(j%2?rain:plum,.57f);
        a.geo.quad(v0,v1,v2,v3,glass(blackGlass,.071f),high,high,glass(blackGlass,.071f));
        a.geo.tube(v0,v1,.019f,.019f,alloy(ceramic),5,false);
        a.geo.tube(v2,v3,.019f,.019f,alloy(ceramic),5,false);
        a.geo.tube(v1,v2,.032f,.032f,glow(j%2?orchid:gold,1.56f),5,true);
    }
    a.arc(f.shift({0,0,-.16f}),r*1.109f,.049f,.31f,tau-.53f,alloy(gilt),46);
    a.spill(f,{0,0,.702f},gold,5.71f,4.83f);
}

void receiver(Shop& a,const Frame& f,Vec2 center,int room) {
    const auto g=towardsCamera(center);
    a.hull(f,{0,.161f,0},{1.86f,.364f,.87f},.167f,alloy(plum));
    for(float s:{-1.f,1.f})needle(a,f.shift({s*.692f,0,0}),s>0?.76f:.91f,.144f);
    a.rod(g,{0,.272f,0},{0,.741f,0},.119f,alloy(gilt),8);
    eclipseDrive(a,g.shift({0,.701f,.035f}).pitch(-.659f),.466f,room);
}

// One downed receiver has shattered into flakes of black quartz and foil.
// The surviving power cable and bent instrument arm cross the sand behind it.
void crown(Shop& a,const Frame& f,float w,float d,float h) {
    a.hull(f,{0,.106f,0},{w*.814f,.248f,d*.764f},.239f,alloy(plum));
    shards(a,f.shift({-.14f*w,.177f,.013f}),.386f*d,std::min(1.86f,h*.98f),9);
    auto q=f.shift({w*.211f,.281f,0}).pitch(-1.237f).roll(.37f);
    a.arc(q,.539f,.087f,-.54f,4.71f,alloy(ceramic),23);
    a.arc(q.shift({0,0,.053f}),.571f,.041f,-.34f,2.97f,glow(gold,1.88f),18);
    a.rod(f,{w*.406f,.097f,-d*.214f},{w*.257f,.82f,.168f},.056f,alloy(gilt));
    loop(a,f,{w*.257f,.82f,.168f},{-w*.201f,.621f,d*.297f},.332f,ceramic);
    a.spill(f,{-.193f*w,.626f,.169f},orchid,3.96f,3.58f);
}

// A deep, scalloped reflector assembled from bent mirror wedges. The
// cut-outs expose eccentric struts and an amber receiver at the focus.
void crucible(Shop& a,const Frame& f,float r,bool shattered) {
    constexpr int count=12;
    auto at=[&](float angle,float radius,float depth) {
        return f.at({std::cos(angle)*radius*r,std::sin(angle)*radius*r,depth*r});
    };
    for(int i=0;i<count;++i) {
        const float th=i*tau/count,lo=th+.027f,hi=th+tau/count-.027f;
        const bool broken=shattered && (i==2||i==8||i==9);
        const float reach=broken?.59f:i%2?.947f:1.f;
        const float lip=broken?.113f:.316f;
        V inner=at(lo,.127f,0),centre=at(lo,.533f,.08f),upper=at(hi,.533f,.08f);
        V p=at(lo,reach,lip),q=at(hi,reach,lip);
        const Mat near=glass(blackGlass,.064f),mid=glass(i%2?plum:rain,.22f);
        const Mat bright=glass(i%3?ultraviolet:pearl,i%3?.38f:.25f);
        a.geo.quad(inner,centre,upper,at(hi,.127f,0),near,mid,mid,near);
        a.geo.quad(centre,p,q,upper,mid,bright,mid,mid);
        a.geo.tube(inner,p,.021f,.017f,alloy(gilt),4,false);
        a.geo.tube(p,q,.037f,.037f,broken?alloy(gilt):alloy(ceramic),5,false);
        if(i%4==0)a.geo.tube(p,at(0,0,.537f),.023f,.019f,alloy(brass),4,false);
    }
    a.rod(f,{0,0,-r*.157f},{0,0,r*.229f},r*.17f,alloy(gilt),9);
    a.cone(f,{0,0,.169f*r},{0,0,.594f*r},.107f*r,.061f*r,alloy(ceramic),7);
    a.rod(f,{0,0,.497f*r},{0,0,.598f*r},r*.128f,glow(gold,1.97f),8);
    a.arc(f.shift({0,0,.169f*r}),.758f*r,.029f*r,-.97f,4.28f,glow(gold,1.03f),24);
}

// A set of three independently cranked prisms. One broad face turns
// violet, the opposite face nearly black. The narrow edge catches the sun.
void spectrometer(Shop& a,const Frame& f,float w,float depth,float h,bool broken) {
    const float span=w*.306f;
    const float bore=std::min(w*.128f,depth*.284f);
    a.hull(f,{0,.071f,0},{w*.861f,.182f,bore*2.24f},.126f,alloy(blackGlass));
    a.plaque(f,{0,.086f,bore*1.13f},w*.68f,.043f,alloy(gilt));
    for(int i=-1;i<=1;++i) {
        const float up=h*(i==0?.878f:i<0?.667f:broken?.364f:.793f);
        const float r=(i?.846f:1.f)*bore;
        const Frame foot=f.shift({i*span,0,0});
        a.cone(foot,{0,.125f,0},{0,.219f,0},r*1.14f,r*.76f,alloy(dusk),8);
        a.rod(foot,{0,.215f,0},{0,.256f,0},.674f*r,alloy(gilt),8);
        const Frame shaft=foot.shift({0,.242f,0}).roll(-i*.061f).yawed(.147f+.43f*i);
        const V bottom=shaft.at({0,0,0}),tip=shaft.at({-.38f*r,up,0});
        auto facet=[&](int k) {
            const float angle=k*tau/5.f;
            return shaft.at({r*std::cos(angle),up*(.54f+.136f*std::cos(angle)),r*.739f*std::sin(angle)});
        };
        for(int j=0;j<5;++j) {
            const V l=facet(j),u=facet(j+1);
            const Mat edge=glass(j==1?rain:plum,j==1?.23f:.129f);
            const Mat cut=glass(j==2?plum:ultraviolet,.224f);
            a.geo.tri(bottom,l,u,glass(blackGlass,.05f),edge,cut);
            a.geo.tri(l,tip,u,edge,glass(j%2?orchid:pearl,.34f),cut);
            a.geo.tube(l,u,.031f,.031f,alloy(gilt),4,false);
            if(j==1 || j==3) {
                a.geo.tube(bottom,l,.029f,.021f,alloy(ceramic),4,false);
                a.geo.tube(l,tip,.022f,.012f,glow(gold,1.29f),4,false);
            }
        }
        // A rigid yoke holds both ends. This should read as a focusing
        // machine even from a distance, distinct from a floating pickup.
        const V axle=shaft.at({-.38f*r,up+.079f,0});
        for(float s:{-1.f,1.f}) {
            const V hinge=shaft.at({s*1.26f*r,.541f*up,0});
            a.geo.tube(foot.at({.51f*r*s,.147f,0}),hinge,.049f,.034f,alloy(ceramic),5,false);
            a.geo.tube(hinge,axle,.034f,.047f,alloy(gilt),5,false);
            a.rod(Frame{hinge},{0,0,-.067f},{0,0,.041f},.082f,alloy(gilt),6);
        }
        a.geo.tube(tip,axle,.072f,.087f,alloy(gilt),7);
    }
    auto dial=f.shift({0,.022f,0}).pitch(-quarter);
    dial.y=mul(dial.y,std::min(1.f,depth/w));
    for(float s:{-1.f,1.f})a.arc(dial,.394f*w,.057f,s>0?.29f:3.37f,2.59f,alloy(gilt),15);
    a.spill(f,{0,.273f*h,.169f*w},orchid,4.89f,4.17f);
}

void focusingTable(Shop& a,const Frame& f,bool broken) {
    salvagers::padCorners(a,f,gilt);
    const Frame seat=f.shift({0,.21f,0});
    if(broken) {
        spectrometer(a,seat,2.52f,2.16f,1.02f,true);
        shards(a,seat.shift({.146f,.026f,.879f}),.314f,.389f,5);
    } else {
        a.cone(seat,{0,0,0},{0,.421f,0},.674f,.187f,alloy(ceramic),8);
        crucible(a,seat.shift({0,.409f,0}).pitch(-1.139f).roll(.27f),1.097f,true);
        a.spill(seat,{.26f,.852f,.624f},orchid,3.26f,2.61f);
    }
}

void object(Shop& a,const Frame& f,const Prop& p,float w,float d,float h,int room,bool landmark,int plan) {
    const Frame face=towardsCamera(p.center);
    if(landmark) {
        float r=std::min({w*.411f,d*.476f,h*.455f});
        float lift=std::min(h*.58f,r*1.21f);
        a.hull(f,{0,.137f,0},{w*.93f,.357f,d*.871f},.18f,alloy(plum));
        if(plan==2) {
            spectrometer(a,f.shift({0,.318f,0}),w*.895f,d*.88f,std::min(h-.329f,d*1.55f),room==3);
            return;
        }
        needle(a,face,lift+.11f,.25f*r);
        const auto head=face.shift({0,lift,0}).pitch(-.498f);
        if(plan==1) {
            crucible(a,head.roll(a.n.range(-.26f,.27f)),r,room==2||room==3);
            a.spill(head,{0,0,.69f},gold,4.71f,3.84f);
        } else eclipseDrive(a,head,r,room);
        for(float s:{-1.f,1.f}) {
            auto axis=f.shift({s*.409f*w,0,-.263f*d});
            needle(a,axis,std::min(h,.89f*w),.247f);
            a.spill(axis,{0,.557f,.25f},orchid,3.61f,2.69f);
        }
        return;
    }
    if(p.kind==PropKind::Pylon || p.kind==PropKind::Kiosk) {
        const float spread=std::min(w*.84f,d*1.03f);
        if(p.seed%5==3 && w>=2.f) {
            a.hull(f,{0,.129f,0},{w*.931f,.272f,d*.906f},.146f,alloy(dusk));
            const float up=std::min(h*.481f,d*.547f);
            a.cone(f,{0,.231f,0},{0,up,0},.276f,.121f,alloy(gilt),6);
            crucible(a,face.shift({0,up,0}).pitch(h>1.71f?-.69f:-1.238f),.413f*d,true);
            a.spill(face,{0,up,.34f*d},orchid,3.75f,2.96f);
        } else if(p.seed%5==0 && h>1.7f) {
            a.hull(face,{0,.155f,0},{w*.62f,.317f,d*.58f},.16f,alloy(dusk));
            for(int j=-1;j<=1;++j)needle(a,face.shift({j*.246f*spread,0,0}),std::min(h,(j==0?1.48f:.789f)*spread),.087f*spread);
            a.spill(face,{0,.438f,.561f},gold,3.78f,3.66f);
        } else tracker(a,face.yawed(a.n.range(-.48f,.55f)),spread,std::min(h,w*1.046f),(p.seed%4)==1);
    } else {
        a.hull(f,{0,.126f,0},{w*.881f,.321f,d*.775f},.23f,alloy(dusk));
        shards(a,f.shift({.24f*w,.149f,0}),.63f,std::min(h*.87f,1.491f),7);
        mirror(a,f.shift({-.17f*w,.341f,0}).pitch(-1.29f).roll(.286f),w*.541f,d*.661f,true);
        a.spill(f,{.28f*w,.512f,.45f*d},orchid,3.31f,3.42f);
    }
}

void horizon(Shop& a,const Frame& f,float w,float h) {
    if(a.n.rolls(.23f)) {
        a.hull(f,{0,-.143f,0},{.917f*w,.376f,.76f*w},.24f,alloy(dusk));
        spectrometer(a,f,w*.871f,w*.78f,h,a.n.rolls(.47f));
    } else if(a.n.rolls(.71f)) {
        auto q=f.yawed(a.n.range(-.45f,.19f));
        tracker(a,q,w,h,false);
        if(h>3.4f&&a.n.rolls(.32f))needle(a,q.shift({-.41f*w,0,-.29f*w}),h*.91f,.391f);
    } else {
        needle(a,f,h,w*.164f);
        for(int i:{-1,1}) {
            auto wing=f.shift({i*.312f*w,0,0});
            needle(a,wing,h*.56f,w*.071f);
            loop(a,f,{0,h*.68f,0},{i*.312f*w,h*.41f,0},.49f,brass);
        }
    }
}
} // namespace solar
