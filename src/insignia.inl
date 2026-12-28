// Drawn on a 100-unit die. At map scale the edge, tool and rank silhouette
// do the work. Etched lines and the secondary facets appear at larger sizes.
struct InsigniaDie {
    const Canvas& c;
    float x,y,k;
    using V = Vector2;
    V at(V a)const {return c.xy(x+k*a.x,y+k*a.y);}
    void tri(Color color,V a,V b,V d)const {
        if((b.x-a.x)*(d.y-a.y)>(b.y-a.y)*(d.x-a.x))std::swap(b,d);
        DrawTriangle(at(a),at(b),at(d),color);
    }
    void poly(Color color,std::initializer_list<V> vertices)const {
        const auto p=vertices.begin();
        for(std::size_t n=2;n<vertices.size();++n)tri(color,p[0],p[n-1],p[n]);
    }
    void line(Color color,V a,V b,float width)const {
        c.line(x+k*a.x,y+k*a.y,x+k*b.x,y+k*b.y,k*width,color);
    }
    void gem(Color color,float u,float v,float w,float h)const {
        poly(color,{{u-w,v},{u,v-h},{u+w,v},{u,v+h}});
    }
    // Faceted edge with a hard upper-left light. Each outline is convex and
    // winds clockwise in screen space from the top of the die.
    void plate(std::initializer_list<V> border,Color metal,Color shine,Color shade,
               Color field,Color core)const {
        auto scale=[](V a,float t){return V{a.x*t,a.y*t};};
        auto a=*(border.end()-1);
        for(auto b:border) {
            auto slope=(b.x-a.x)-(b.y-a.y);
            auto facet=slope>13?shine:slope<-18?shade:metal;
            constexpr float bevel=.81f;
            tri(ink,{0,0},scale(a,1.09f),scale(b,1.09f));
            poly(facet,{a,b,scale(b,bevel),scale(a,bevel)});
            tri(ink,{0,0},scale(a,bevel),scale(b,bevel));
            tri(slope>0?core:field,{0,0},scale(a,.73f),scale(b,.73f));
            poly(metal,{scale(a,.87f),scale(b,.87f),scale(b,bevel),scale(a,bevel)});
            a=b;
        }
    }
};

void drawInsignia(const Canvas& c,Diver diver,std::uint64_t rank,float x,float y,float size) {
    if(size<=0)return;
    const auto tier=std::clamp<std::uint64_t>(rank,1,5);
    const bool small=size*c.s<40, etched=size*c.s>=51;
    const InsigniaDie p{c,x,y,size*.01f};
    const Color accent=kit(diver).accent;
    constexpr Color brass{232,154,61,255}, copper{196,128,87,255}, alloy{182,210,221,255};
    const Color metal=tier==1?copper:tier==2?alloy:tier==3?amber:tier==4?accent:brass;
    const Color shine=tier==1?Color{243,186,135,255}:tier==2?ivory:
                      tier==4?Color{222,247,242,255}:Color{255,224,137,255};
    const Color shade=tier==1?Color{139,81,58,255}:tier==2?Color{94,129,151,255}:
                      tier==4?alloy:Color{164,96,32,255};
    const Color field{12,21,30,255};
    const Color core=diver==Diver::Rook?Color{61,31,27,255}:
                     diver==Diver::Mote?Color{29,33,68,255}:
                     diver==Diver::Sable?Color{46,28,61,255}:Color{16,51,55,255};
    const Color inlay=tier>=4?accent:ivory;

    // At 26 px a sword guard, piston cap, star or reticle has only two or
    // three physical pixels each. Cut those silhouettes on a simpler die.
    if(small){
        const bool tiny=size*c.s<18;
        auto rim=tier==1?copper:tier==2?alloy:tier==3?amber:tier==4?accent:shine;
        if(tiny){
            // A 640x360 map has room for just a ten-pixel stamp. Snap its
            // segments to the pixel grid so a fractional center cannot cut
            // the hammer shaft or make one side of the lens disappear.
            const float pixels=std::floor(size*c.s);
            const float l=std::round(x*c.s-pixels*.5f),t=std::round(y*c.s-pixels*.5f);
            auto block=[&](int u,int v,int w,int h,Color tone){
                auto edge=[&](int a){return std::round(float(a)*pixels*.1f);};
                float a=edge(u),b=edge(v);
                c.box((l+a)/c.s,(t+b)/c.s,(edge(u+w)-a)/c.s,(edge(v+h)-b)/c.s,tone);
            };
            block(1,1,8,8,rim);
            block(2,2,6,6,field);
            if(tier>=2)block(3,9,4,1,rim);
            if(tier>=3){block(0,3,1,4,rim);block(9,3,1,4,rim);}
            if(tier>=4){block(0,0,1,4,accent);block(9,0,1,4,accent);}
            if(tier==5)block(3,0,4,2,amber);
            if(diver==Diver::Vesper){
                for(int i=0;i<4;++i)block(6-i,2+i,2,2,ivory);
                block(2,4,2,2,accent);block(4,6,2,2,accent);
            }else if(diver==Diver::Rook){
                block(2,3,6,2,ivory);block(4,5,2,3,ivory);
            }else if(diver==Diver::Mote){
                block(4,2,2,6,ivory);block(2,4,6,2,ivory);block(4,4,2,2,accent);
            }else{
                block(3,3,4,4,ivory);block(4,4,2,2,field);
            }
            return;
        }
        auto hex=[&](float a,float b,Color color){
            p.poly(color,{{0,-b},{a,-b*.55f},{a,b*.5f},{0,b},{-a,b*.5f},{-a,-b*.55f}});
        };
        if(tier==1){
            p.poly(ink,{{-23,-40},{23,-40},{39,-24},{39,24},{23,40},{-23,40},{-39,24},{-39,-24}});
            p.poly(rim,{{-22,-36},{22,-36},{35,-23},{35,23},{22,36},{-22,36},{-35,23},{-35,-23}});
            p.poly(field,{{-16,-29},{16,-29},{28,-17},{28,17},{16,29},{-16,29},{-28,17},{-28,-17}});
        }else{
            for(float s:{-1.f,1.f}){
                if(tier==2)p.line(rim,{0,46},{35*s,24},8);
                if(tier==3)p.poly(amber,{{27*s,-11},{45*s,-20},{45*s,3},{27*s,17}});
                if(tier>=4){
                    p.poly(tier==5?amber:rim,{{24*s,-10},{49*s,-40},{47*s,-7},{25*s,11}});
                    p.poly(accent,{{24*s,14},{47*s,-1},{42*s,19},{20*s,33}});
                }
            }
            hex(37,44,ink);hex(33,39,rim);hex(26,31,field);
            if(tier==5){
                p.gem(ink,0,-34,17,16);
                p.gem(amber,0,-34,12,14);
                p.gem(accent,0,-34,7,8);
            }
        }
        if(diver==Diver::Vesper){
            p.line(ivory,{-16,17},{14,-14},10);
            p.tri(ivory,{7,-13},{18,-18},{14,-6});
            p.line(accent,{-16,-1},{1,16},7);
        }else if(diver==Diver::Rook){
            p.poly(ivory,{{-19,-14},{19,-14},{19,2},{-19,2}});
            p.line(ivory,{0,-2},{0,20},11);
            p.line(accent,{0,-13},{0,0},8);
        }else if(diver==Diver::Mote){
            p.gem(ivory,0,0,22,9);
            p.gem(ivory,0,0,9,24);
            p.gem(accent,0,0,5,7);
        }else{
            DrawRing(p.at({0,0}),p.k*c.s*10,p.k*c.s*19,0,360,20,ivory);
            p.gem(accent,0,0,6,6);
        }
        return;
    }

    // Rank silhouette. The steel chevron, gold flanges, fins and jeweled
    // crest survive even when the player looks away from their rank label.
    for(float side:{-1.f,1.f}) {
        auto v=[&](float u,float w){return Vector2{u*side,w};};
        if(tier==2){
            p.poly(ink,{v(0,47),v(37,22),v(37,7),v(0,29)});
            p.poly(metal,{v(0,44),v(34,21),v(34,13),v(0,36)});
        }
        if(tier==3){
            p.poly(ink,{v(17,-22),v(45,-25),v(39,14),v(14,34)});
            p.poly(shine,{v(19,-19),v(42,-22),v(38,-9),v(22,6)});
            p.poly(metal,{v(24,9),v(39,-5),v(36,10),v(21,22)});
            p.poly(shade,{v(25,22),v(37,13),v(32,23),v(14,34)});
        }
        if(tier>=4){
            // Each diver gets a different silhouette at the two highest ranks.
            if(diver==Diver::Rook){
                p.poly(ink,{v(16,-20),v(35,-36),v(47,-22),v(47,11),v(18,31)});
                p.poly(shine,{v(24,-21),v(35,-32),v(44,-21),v(30,-14)});
                p.poly(metal,{v(25,-10),v(44,-17),v(44,3),v(25,16)});
                p.line(ink,v(34,-4),v(44,-9),3);
                p.poly(accent,{v(20,25),v(44,6),v(40,16),v(10,38)});
            } else if(diver==Diver::Mote) {
                // Two satellites hang above the arms of the orrery.
                p.poly(ink,{v(21,4),v(48,-11),v(44,14),v(15,35)});
                p.poly(metal,{v(23,10),v(45,-7),v(40,11),v(20,27)});
                p.tri(shine,v(23,10),v(45,-7),v(40,3));
                p.gem(ink,39*side,-20,11,13);
                p.gem(accent,39*side,-20,8,10);
                p.gem(ivory,39*side,-22,4,5);
            } else {
                const float tip=diver==Diver::Vesper?-42.f:-29.f;
                p.poly(ink,{v(20,-15),v(50,tip-4),v(43,11),v(12,35)});
                p.poly(shine,{v(17,-10),v(47,tip),v(40,-10),v(24,2)});
                p.poly(metal,{v(18,7),v(43,-8),v(37,9),v(14,24)});
                p.poly(accent,{v(17,23),v(39,11),v(33,23),v(7,38)});
                p.tri(shade,v(27,-7),v(47,tip),v(40,-10));
            }
        }
        if(tier==5){
            p.poly(ink,{v(0,-45),v(30,-41),v(19,-15),v(0,-9)});
            p.poly(amber,{v(0,-37),v(26,-37),v(18,-21),v(0,-19)});
            p.tri(shine,v(26,-37),v(19,-25),v(13,-31));
            p.poly(ink,{v(0,49),v(21,34),v(19,20),v(0,21)});
            p.poly(amber,{v(0,46),v(19,32),v(16,24),v(0,33)});
        }
    }
    auto border=[&](std::initializer_list<Vector2> shape){
        p.plate(shape,metal,shine,shade,field,tier<3?field:core);
    };
    if(tier==1)border({{-18,-34},{18,-34},{32,-20},{32,19},{17,33},{-17,33},{-32,19},{-32,-20}});
    if(tier==2)border({{0,-40},{32,-23},{32,14},{0,35},{-32,14},{-32,-23}});
    if(tier==3)border({{0,-42},{28,-27},{32,-14},{27,18},{0,42},{-27,18},{-32,-14},{-28,-27}});
    if(tier==4)border({{0,-40},{30,-25},{29,15},{0,39},{-29,15},{-30,-25}});
    if(tier==5)border({{0,-37},{31,-20},{27,17},{0,36},{-27,17},{-31,-20}});

    const float toolScale=diver==Diver::Vesper?.79f:diver==Diver::Rook?.93f:.88f;
    const InsigniaDie weapon{c,x,y,p.k*toolScale};
    if(diver==Diver::Vesper) {
        if(tier>=4) {
            weapon.poly(accent,{{-20,-19},{-9,-14},{16,13},{10,18},{-17,-9}});
            weapon.line(ink,{-11,13},{8,-12},17);
        }
        // One sword, with a second reverse bevel at Ronin and Eclipse.
        weapon.poly(shine,{{-14,5},{5,-17},{18,-21},{14,-7},{-4,12}});
        weapon.poly(inlay,{{-14,5},{5,-17},{18,-21},{-8,10}});
        weapon.line(ink,{-19,-1},{2,20},10);
        weapon.line(ivory,{-10,7},{-19,18},6);
        weapon.line(accent,{-19,-1},{2,19},5);
        if(etched){
            weapon.gem(ink,-9,9,5,5);
            weapon.gem(shine,-9,9,3,3);
            weapon.line(ivory,{-6,4},{13,-17},1.6f);
        }
    } else if(diver==Diver::Rook) {
        weapon.line(inlay,{0,-6},{0,21},8);
        weapon.poly(shine,{{-7,15},{7,15},{7,20},{-7,20}});
        weapon.poly(inlay,{{-19,-14},{19,-14},{19,-1},{10,4},{-10,4},{-19,-1}});
        weapon.poly(shine,{{-17,-14},{-10,-19},{10,-19},{17,-14}});
        for(float side:{-1.f,1.f}){
            float u=side*13;
            weapon.line(ink,{u,-15},{u,2},2.5f);
            if(etched)weapon.line(shine,{u+4*side,-12},{u+4*side,-2},2);
        }
        weapon.gem(ink,0,-7,8,8);
        weapon.gem(tier>=4?ivory:accent,0,-7,5,5);
        if(etched)weapon.line(ink,{-5,10},{5,7},2.4f);
    } else if(diver==Diver::Mote) {
        // Facet each arm separately and leave the corners open.
        for(float u:{-1.f,1.f})for(float v:{-1.f,1.f}) {
            weapon.tri(u<0?shine:inlay,{0,0},{0,25*v},{8*u,8*v});
            weapon.tri(v<0?ivory:inlay,{0,0},{23*u,0},{8*u,8*v});
        }
        weapon.gem(ink,0,0,7,9);
        weapon.gem(tier>=4?ivory:accent,0,0,4,6);
        if(etched)for(float side:{-1.f,1.f})weapon.gem(shine,14*side,-14*side,3,4);
    } else {
        // A split gun sight. Keep the four outer ticks detached from the lens.
        for(int i=0;i<4;++i){
            float angle=float(i*90);
            DrawRing(weapon.at({0,0}),weapon.k*c.s*10,weapon.k*c.s*17,angle+12,angle+78,8,inlay);
        }
        for(float side:{-1.f,1.f}){
            weapon.line(shine,{14*side,0},{23*side,0},4);
            weapon.line(shine,{0,14*side},{0,23*side},4);
        }
        weapon.gem(tier>=4?ivory:accent,0,0,7,7);
        if(etched)weapon.gem(ink,0,0,2.8f,2.8f);
    }
    if(tier==5) {
        p.gem(ink,0,-35,14,15);
        p.gem(amber,0,-35,11,13);
        p.gem(accent,0,-35,7.5f,9.5f);
        p.tri(ivory,{0,-44},{0,-35},{-6,-35});
        p.gem(ink,0,33,8,9);
        p.gem(accent,0,33,5.5f,6.5f);
    } else if(etched && tier>1) {
        p.gem(ink,0,30,6,6);
        p.gem(accent,0,30,3.6f,4.5f);
    }
}
