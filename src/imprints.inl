// Included in ui.cpp after Canvas, Controls and Row. Art is cached once per
// native UI context. Each card follows the same logical canvas scale as
// the input rectangles and always uses the host's three offered imprints.
enum class StatGlyph : unsigned char {
    Damage, Range, Wave, Arc, Fire, Siphon, Life, DashTime, PowerTime,
    Power, DashHit, Heal, Speed, Rate, Exposure, ReducedHeal, AllDamage, Radius,
    Blast, Mine, Revival, Shield, Ultimate, Pull, Finish, Energy, Repeat,
    BloodCost, Backfire, Blackout, Renown
};
namespace imprint {
struct Print {
    const char* type;
    Color pigment;
    StatGlyph stat;
    const char *amount, *metric, *detail;
};
constexpr Color red{255,125,112,255}, mint{101,249,179,255},
    cyan{91,221,255,255}, plum{211,156,255,255}, gold{255,206,94,255},
    apricot{255,153,88,255}, coal{9,15,24,255}, sky{179,209,221,255};

// An icon belongs to a measured stat, not to a card's position or rarity.
// The smaller second line is the condition or a second stat, never lore.
constexpr auto prints=std::to_array<Print>({
    {"WEAPON",   apricot, StatGlyph::Damage,   "+25%",  "Weapon damage",  "Applies to every primary hit."},
    {"WEAPON",   apricot, StatGlyph::Range,    "+0.9 m","Weapon reach",   "Extends your primary attack."},
    {"WEAPON",   apricot, StatGlyph::Wave,     "43%",   "Shockwave damage","Echoes your combo finisher."},
    {"ARC",      aqua,    StatGlyph::Arc,      "+2",    "Chain targets",  "Arc jumps to four enemies."},
    {"FIRE",     apricot, StatGlyph::Fire,     "3.8 m", "Ignition radius","Burning kills spread fire."},
    {"CORRUPTION",plum,   StatGlyph::Siphon,   "2x",    "Life steal",     "Heal on Corruption hits."},
    {"VITALS",   mint,    StatGlyph::Life,     "+35",   "Max life",       "Fully restores your life."},
    {"MOBILITY", cyan,    StatGlyph::DashTime, "-35%",  "Dash cooldown",  "Dash again sooner."},
    {"POWER",    gold,    StatGlyph::PowerTime,"-30%",  "Power cooldown", "Use your power more often."},
    {"POWER",    gold,    StatGlyph::Power,    "+45%",  "Power damage",   "Hits harder on every cast."},
    {"MOBILITY", cyan,    StatGlyph::DashHit,  "+33",   "Dash damage",    "Hit each enemy you dash through."},
    {"WEAPON",   apricot, StatGlyph::AllDamage,"+30%",  "All damage",         "Against burning or cursed foes."},
    {"VITALS",   mint,    StatGlyph::Heal,     "+4",    "Life per kill",  "Recover life on every kill."},
    {"MOBILITY", cyan,    StatGlyph::Damage,   "+65%",  "Weapon damage",  "First attack after a dash."},
    {"MOBILITY", cyan,    StatGlyph::Speed,    "+20%",  "Move speed",     ""},
    {"ON KILL",  apricot, StatGlyph::Blast,    "65",    "Blast damage",   "Every fifth kill erupts in fire."},
    {"MOBILITY", cyan,    StatGlyph::Mine,     "52",    "Arc damage",     "Dash drops a mine with a 0.65 s fuse."},
    {"VITALS",   mint,    StatGlyph::Revival,  "35%",   "Life on revival","Survive a fatal hit once per district."},
    {"POWER",    gold,    StatGlyph::Shield,   "+18",   "Shield per power","Stacks up to 50 shield."},
    {"DODGE",    plum,    StatGlyph::Ultimate, "+15%",  "Ultimate charge","Perfect dodges reset power too."},
    {"POWER",    gold,    StatGlyph::Pull,     "6 m",   "Pull radius",    "Power pulls light foes in front."},
    {"FINISHER", apricot, StatGlyph::Finish,   "<15%",  "Enemy life",     "Kill non-boss enemies on hit."},
    {"MOBILITY", cyan,    StatGlyph::Energy,   "+12",   "Energy per debuff","Dash clears all afflictions."},
    {"WEAPON",   apricot, StatGlyph::Repeat,   "45%",   "Repeat damage",  "Every third primary hits twice."},
});
static_assert(prints.size()==boonCount);

constexpr Color between(Color a,Color b,float t) {
    auto mix=[t](float m,float n){ return static_cast<unsigned char>(m+(n-m)*t); };
    return {mix(a.r,b.r),mix(a.g,b.g),mix(a.b,b.b),255};
}

// Coordinates are on a 100-unit square. Faces are convex and wind in either
// direction so mirrored teeth, chevrons and armour keep their filled side.
struct Etch {
    const Canvas& c;
    float cx,cy,scale;
    Vector2 at(float u,float v) const {return c.xy(cx+(u-50)*scale,cy+(v-50)*scale);}
    void face(Color color,std::initializer_list<Vector2> points) const {
        auto it=points.begin();
        if(points.size()<3) return;
        const auto a=at(it->x,it->y);
        ++it;
        auto b=at(it->x,it->y);
        while(++it!=points.end()) {
            const auto d=at(it->x,it->y);
            if((b.x-a.x)*(d.y-a.y)>(b.y-a.y)*(d.x-a.x)) DrawTriangle(a,d,b,color);
            else DrawTriangle(a,b,d,color);
            b=d;
        }
    }
    void line(Color color,float width,float x,float y,float u,float v) const {
        DrawLineEx(at(x,y),at(u,v),std::max(1.f,c.s*scale*width),color);
    }
    void linework(Color color,float width,std::initializer_list<Vector2> points) const {
        if(points.size()<2) return;
        const auto* v=points.begin();
        for(auto n=v+1;n!=points.end();++v,++n) {
            line(color,width,v->x,v->y,n->x,n->y);
            if(v!=points.begin()) disk(color,v->x,v->y,width*.5f);
        }
    }
    void disk(Color color,float u,float v,float r) const { DrawCircleV(at(u,v),r*scale*c.s,color); }
    void arc(Color color,float width,float u,float v,float r,float a=0,float b=360) const {
        float m=c.s*scale;
        DrawRing(at(u,v),(r-width*.5f)*m,(r+width*.5f)*m,a,b,40,color);
    }
    void glint(Color color,float u,float v,float r) const {
        face(color,{{u-r,v},{u,v-r*.18f},{u+r,v},{u,v+r*.18f}});
        face(color,{{u-r*.18f,v},{u,v-r*1.26f},{u+r*.18f,v},{u,v+r*1.26f}});
    }
};
} // namespace imprint

// Inline gameplay-size stat vocabulary. Centered, measured in logical pixels.
void statGlyph(const Canvas& c,StatGlyph id,float x,float y,float size,Color color) {
    using G=StatGlyph;
    const imprint::Etch z{c,x,y,size*.01f};
    switch(id) {
        case G::Damage: c.icon(Mark::Strike,x,y,size,color); break;
        case G::Range:
            z.line(color,15,1,50,24,50);z.line(color,14,22,16,22,84);
            z.face(color,{{24,31},{54,31},{72,50},{54,69},{24,69}});
            z.linework(color,13,{{67,21},{93,50},{67,79}});break;
        case G::Wave:
            z.face(color,{{34,3},{66,3},{63,36},{50,61},{37,36}});
            z.face(color,{{3,27},{33,45},{37,65},{12,56}});
            z.face(color,{{97,27},{67,45},{63,65},{88,56}});
            z.face(color,{{1,81},{50,68},{99,81},{50,95}});break;
        case G::Arc: c.icon(Mark::Arc,x,y,size,color); break;
        case G::Fire:
            z.face(color,{{4,36},{29,54},{42,92},{19,82}});
            z.face(color,{{36,46},{59,4},{71,42},{49,86}});
            z.face(color,{{60,93},{74,57},{96,27},{88,75}}); break;
        case G::Siphon:
            z.face(color,{{50,2},{84,57},{16,57}}); z.disk(color,50,58,34);
            z.line(imprint::coal,9,31,59,69,59);z.line(imprint::coal,9,50,40,50,78); break;
        case G::Life:
            z.face(color,{{7,44},{93,44},{50,92}});z.disk(color,29,36,24);z.disk(color,71,36,24);break;
        case G::DashTime: case G::PowerTime:
            z.arc(color,11,50,51,39,-114,184);
            z.face(color,{{8,15},{8,52},{41,48}});
            c.icon(id==G::DashTime?Mark::Dash:Mark::Power,x+size*.015f,y+size*.01f,size*.52f,color);break;
        case G::Power: c.icon(Mark::Power,x,y,size,color); break;
        case G::DashHit:
            c.icon(Mark::Dash,x,y,size*.86f,color);
            z.line(color,10,79,6,29,95);break;
        case G::Heal:
            z.line(color,26,9,50,91,50); z.line(color,26,50,9,50,91); break;
        case G::Speed: c.icon(Mark::Dash,x,y,size,color); break;
        case G::Rate:
            c.icon(Mark::Strike,x+size*.06f,y-size*.03f,size*.92f,color);
            z.line(color,9,8,34,34,8); z.line(color,9,65,90,91,64); break;
        case G::Exposure:
            z.face(color,{{6,21},{56,3},{30,49},{14,62}});
            z.face(color,{{11,46},{51,46},{35,85},{14,64}});
            z.face(color,{{70,9},{94,22},{86,58},{50,39}});
            z.face(color,{{62,43},{87,52},{81,71},{44,96}});break;
        case G::ReducedHeal:
            z.line(color,25,9,50,91,50); z.line(color,25,50,9,50,91);
            z.line(imprint::coal,27,13,87,87,13);
            z.line(color,12,9,91,91,9); break;
        case G::AllDamage:
            // A burst denotes every source of damage. The blade is reserved
            // for stats that affect primary attacks alone.
            z.face(color,{{50,2},{72,48},{50,98},{28,48}});
            z.face(color,{{2,50},{48,28},{98,50},{48,72}});
            z.face(color,{{11,11},{69,31},{89,89},{31,69}});
            z.face(color,{{11,89},{31,31},{89,11},{69,69}});
            z.face(imprint::coal,{{24,50},{50,43},{76,50},{50,57}});
            z.face(imprint::coal,{{42,50},{50,22},{58,50},{50,78}});break;
        case G::Radius:
            z.arc(color,11,47,53,38,5,265);
            z.disk(color,47,53,11);
            z.line(color,11,47,53,86,14);
            z.face(color,{{57,13},{94,6},{87,43}});break;
        case G::Blast:
            z.face(color,{{7,14},{44,41},{33,86}});
            z.face(color,{{27,53},{49,2},{68,57},{50,95}});
            z.face(color,{{92,13},{86,65},{59,91},{58,44}});
            z.face(color,{{3,64},{41,76},{50,95},{15,83}});
            z.face(color,{{97,65},{84,87},{50,95},{59,75}});
            z.face(imprint::coal,{{34,83},{50,48},{66,83},{50,70}});break;
        case G::Mine:
            z.line(color,11,50,4,50,25);
            z.line(color,11,11,12,26,29);
            z.line(color,11,89,12,74,29);
            z.face(color,{{6,61},{27,39},{73,39},{94,61}});
            z.face(color,{{6,70},{94,70},{89,88},{11,88}});break;
        case G::Revival:
            z.arc(color,12,50,51,38,-132,148);
            z.face(color,{{16,37},{4,2},{43,16}});
            z.line(color,15,26,51,74,51);z.line(color,15,50,27,50,75);break;
        case G::Shield:
            z.face(color,{{7,18},{50,4},{93,18},{86,64},{50,96},{14,64}});
            z.face(imprint::coal,{{50,19},{78,28},{73,57},{50,77}});break;
        case G::Ultimate:
            z.face(color,{{5,59},{50,4},{95,59},{50,35}});
            z.face(color,{{50,45},{73,69},{50,94},{27,69}});break;
        case G::Pull:
            z.linework(color,12,{{8,26},{26,50},{8,74}});
            z.linework(color,12,{{92,26},{74,50},{92,74}});
            z.disk(color,50,50,15);
            z.face(color,{{35,4},{65,4},{50,25}});
            z.face(color,{{35,96},{65,96},{50,75}});break;
        case G::Finish:
            z.face(color,{{19,6},{81,6},{81,32},{19,70}});
            z.line(color,12,14,88,86,88);
            z.face(color,{{49,55},{92,55},{71,78}});break;
        case G::Energy: case G::Blackout:
            z.line(color,13,36,12,64,12);
            z.face(color,{{14,16},{86,16},{86,93},{14,93}});
            z.face(imprint::coal,{{47,26},{67,26},{50,52},{31,52}});
            z.face(imprint::coal,{{47,44},{68,44},{36,83}});
            if(id==G::Blackout) {
                z.line(imprint::coal,23,12,84,88,12);
                z.line(color,10,8,88,92,8);
            }
            break;
        case G::Repeat:
            for(float u:{4.f,32.f,60.f})z.face(color,{{u,81},{u+18,16},{u+38,8},{u+15,73},{u-3,92}});
            break;
        case G::BloodCost:
            z.face(color,{{50,2},{84,57},{16,57}}); z.disk(color,50,58,34);
            z.line(imprint::coal,12,29,60,71,60); break;
        case G::Backfire:
            z.face(color,{{2,90},{50,5},{98,90}});
            z.line(imprint::coal,12,50,36,50,60);
            z.disk(imprint::coal,50,73,6);break;
        case G::Renown:
            z.linework(color,10,{{23,18},{8,18},{13,41},{32,55}});
            z.linework(color,10,{{77,18},{92,18},{87,41},{68,55}});
            z.face(color,{{18,5},{82,5},{76,48},{50,72},{24,48}});
            z.line(color,15,50,58,50,88);
            z.line(color,12,21,91,79,91);
            z.face(imprint::coal,{{50,12},{65,53},{50,44}});
            z.face(imprint::coal,{{50,12},{50,44},{35,53}});
            z.face(imprint::coal,{{27,27},{73,27},{50,44}});break;
    }
}
namespace imprint {
// A two-ink illustration with a lit bevel, a cool shadow and a silhouette
// distinctive enough to survive the 640 px window. Never rotates with focus.
void emblem(const Canvas& c,Boon b,float cx,float cy,float size,Color t) {
    const Etch z{c,cx,cy,size*.01f};
    const Color edge=between(t,WHITE,.84f), lit=between(t,WHITE,.44f),
        shade=between(coal,t,.50f), shade2=between(coal,t,.27f);
    const auto tooth=[&](float a,float reach,float phase) {
        return Vector2{50.f+std::cos(a+phase)*reach,50.f+std::sin(a+phase)*reach};
    };
    const auto sword=[&](float a) {
        z.face(shade,{{a+23,63},{a+67,16},{a+88,8},{a+79,32},{a+39,76}});
        z.face(t,{{a+24,61},{a+67,16},{a+88,8},{a+32,69}});
        z.face(edge,{{a+24,61},{a+67,16},{a+88,8},{a+34,55}});
        z.face(lit,{{a+88,8},{a+80,30},{a+44,65}});
        z.line(coal,3,a+34,65,a+76,22);
        z.line(t,8,a+11,89,a+31,68);
        z.line(lit,3,a+8,86,a+27,67);
        z.face(t,{{a+8,49},{a+21,51},{a+49,79},{a+50,89},{a+12,62}});
        z.face(lit,{{a+8,49},{a+21,51},{a+35,65},{a+27,68}});
        z.disk(edge,a+31,68,4);
    };
    const auto plus=[&](float u,float v,float half,Color light) {
        z.line(light,half*.68f,u-half,v,u+half,v);
        z.line(light,half*.68f,u,v-half,u,v+half);
    };
    switch(b) {
        case Boon::Teeth:
            for(int i=0;i<10;++i) {
                const float a=i*(2*PI/10)-.52f;
                auto root=tooth(a,31,-.17f), tip=tooth(a,46,.38f);
                z.face(t,{root,tooth(a,32,.42f),tip,tooth(a,41,-.02f)});
                z.face(edge,{root,tip,tooth(a,41,-.02f)});
                z.face(shade,{root,tooth(a,32,.42f),tip});
            }
            z.arc(t,8,50,50,29);z.disk(coal,50,50,25);
            z.arc(shade,3,50,50,20);z.arc(edge,3,50,50,20,-138,-40);
            for(float i:{-9.f,0.f,9.f}) z.face(i==0?edge:t,{{40+i,61},{52+i,38},{58+i,38},{45+i,61}});
            break;
        case Boon::Longwave:
            z.arc(shade,3.5f,47,54,38,2,69); z.arc(shade,3.5f,47,54,38,201,268);
            z.arc(t,3,47,54,46,2,53);z.arc(t,3,47,54,46,217,268);
            sword(0);z.glint(edge,80,18,10);
            break;
        case Boon::Aftershock:
            z.face(t,{{29,10},{71,10},{65,35},{50,62},{35,35}});
            z.face(shade,{{71,10},{65,35},{50,62},{50,18}});
            z.face(edge,{{29,10},{50,18},{50,62},{39,30}});
            z.face(lit,{{29,10},{71,10},{50,20}});
            for(float s:{1.f,-1.f}){
                auto x=[=](float u){return 50+s*u;};
                z.face(t,{{x(9),57},{x(31),46},{x(45),29},{x(40),52}});
                z.face(edge,{{x(6),64},{x(30),58},{x(44),65},{x(32),67}});
                z.face(shade,{{x(33),38},{x(21),21},{x(28),40}});
                z.face(lit,{{x(5),70},{x(21),72},{x(36),82},{x(24),80}});
            }
            z.glint(edge,50,65,15);
            z.face(t,{{38,80},{52,78},{62,82},{50,94}});break;
        case Boon::LightningRod:
            for(float s:{1.f,-1.f}){
                auto x=[=](float u){return 50+s*u;};
                z.linework(shade,8,{{50,78},{x(10),57},{x(33),43},{x(28),25}});
                z.linework(edge,3,{{50,78},{x(10),55},{x(33),41},{x(28),25}});
                z.face(t,{{x(29),8},{x(39),27},{x(26),23},{x(17),27}});
                z.face(lit,{{x(29),8},{x(26),23},{x(17),27}});
            }
            z.face(shade,{{39,38},{60,38},{55,88},{50,94},{45,88}});
            z.face(t,{{44,42},{56,42},{50,94}});
            z.face(edge,{{50,6},{61,30},{50,48},{39,30}});
            z.face(t,{{50,6},{61,30},{50,48}});break;
        case Boon::Brushfire:
            z.face(shade,{{14,46},{31,62},{36,90},{21,79},{12,63}});
            z.face(lit,{{14,46},{31,62},{36,90},{20,64}});
            z.face(t,{{63,4},{71,41},{47,86},{34,70},{28,44}});
            z.face(edge,{{63,4},{47,42},{28,56},{28,44}});
            z.face(shade,{{43,47},{63,4},{71,41},{45,84}});
            z.face(t,{{57,90},{61,60},{86,31},{85,64},{74,81}});
            z.face(lit,{{64,76},{86,31},{85,64},{74,81}});
            z.face(edge,{{51,39},{58,65},{49,94},{38,73}});
            z.face(lit,{{16,29},{23,12},{22,32}});
            break;
        case Boon::BloodRoot:
            z.face(t,{{50,4},{69,32},{69,47},{50,61},{31,47},{31,32}});
            z.face(shade,{{50,4},{69,32},{69,47},{50,61}});
            z.face(lit,{{50,4},{39,37},{31,47},{31,32}});
            plus(50,38,11,edge);
            for(float s:{1.f,-1.f}){
                auto x=[=](float u){return 50+s*u;};
                z.face(t,{{x(3),62},{x(23),53},{x(39),31},{x(31),58}});
                z.face(lit,{{x(3),63},{x(31),58},{x(45),77},{x(26),66}});
                z.face(shade,{{x(2),67},{x(21),71},{x(26),86},{x(15),76}});
                z.face(edge,{{50,61},{x(4),67},{50,95}});
            }break;
        case Boon::Carapace:
            z.face(shade,{{50,5},{90,20},{84,61},{50,95},{16,61},{10,20}});
            z.face(t,{{50,5},{50,95},{16,61},{10,20}});
            z.face(edge,{{10,20},{50,5},{90,20},{50,14}});
            z.face(coal,{{50,18},{79,28},{74,56},{50,80},{26,56},{21,28}});
            z.face(shade2,{{50,18},{79,28},{74,56},{50,80}});
            z.face(lit,{{50,25},{68,33},{64,53},{50,70},{36,53},{32,33}});
            z.face(t,{{50,25},{68,33},{64,53},{50,70}});
            plus(50,45,11,coal); break;
        case Boon::Slipstream:
            for(int i=0;i<3;++i) {
                const float a=5.f+i*22.f;
                const float s=13.f-i*6;
                z.face(i==2?edge:t,{{a,9+s},{a+17,9+s},{a+44-s,50},{a+26-s,50}});
                z.face(i==2?t:shade,{{a+26-s,50},{a+44-s,50},{a+17,91-s},{a,91-s}});
            }
            z.face(edge,{{33,46},{38,52},{4,49}});
            z.face(t,{{28,60},{23,66},{8,65}});break;
        case Boon::HeatSink:
            for(int j=0;j<6;++j) {
                const float a=j*(PI/3)-PI/2;
                auto start=tooth(a,12,0),end=tooth(a,45,0),left=tooth(a,34,-.39f),right=tooth(a,34,.39f);
                z.face(shade,{start,right,end});z.face(lit,{start,left,end});
                z.face(t,{start,tooth(a,24,-.4f),end});
            }
            z.disk(coal,50,50,15); z.arc(edge,4,50,50,14);
            z.linework(t,4,{{50,40},{50,50},{58,55}});break;
        case Boon::HighVoltage:
            z.arc(t,5,49,51,34,-54,58);z.arc(t,5,49,51,34,126,238);
            z.arc(shade,3,49,51,42,10,70);z.arc(shade,3,49,51,42,190,250);
            z.face(t,{{51,6},{78,6},{49,48},{22,54}});
            z.face(edge,{{51,6},{67,6},{22,54}});
            z.face(lit,{{22,54},{50,41},{77,41},{66,54}});
            z.face(t,{{46,49},{77,41},{30,95}});
            z.face(edge,{{62,46},{77,41},{30,95}});
            z.glint(edge,50,47,8); break;
        case Boon::GhostBlade:
            z.face(shade,{{10,44},{29,11},{52,8}});
            z.face(t,{{20,45},{40,24},{58,17}});
            z.face(shade,{{51,88},{86,52},{78,75}});
            z.face(t,{{48,77},{68,55},{82,47}});
            sword(1);
            z.line(coal,3,42,43,63,46);z.line(coal,3,48,37,71,40);break;
        case Boon::OpenCircuit:
            z.arc(t,9,50,49,35,-43,223);
            z.arc(edge,3,50,49,40,-43,135);
            z.arc(shade,4,50,49,24,35,146);
            for(float u:{23.f,77.f}){
                z.disk(lit,u,25,8); z.disk(coal,u,25,4);
            }
            z.face(lit,{{50,4},{61,23},{50,63},{39,23}});
            z.face(t,{{50,4},{61,23},{50,63}});z.glint(edge,50,52,10); break;
        case Boon::Reclaim:
            z.arc(t,5,50,50,38,-46,117); z.arc(lit,5,50,50,38,134,297);
            z.face(lit,{{17,78},{38,74},{34,94}});z.face(t,{{83,22},{62,26},{66,6}});
            plus(50,51,23,t);z.face(edge,{{42,28},{58,28},{50,46},{42,46}});
            z.face(shade,{{42,58},{58,51},{58,74},{42,74}});
            z.glint(edge,50,50,8); break;
        case Boon::Counterpulse:
            z.arc(shade,6,50,50,37,25,156);z.arc(shade,6,50,50,37,205,336);
            z.linework(t,10,{{5,52},{27,52},{43,17},{55,84},{70,49},{95,49}});
            z.linework(edge,3,{{5,48},{24,48},{43,13},{55,80},{68,45},{95,45}});
            z.glint(edge,42,17,10);z.glint(edge,55,84,8); break;
        case Boon::Adrenaline:
            z.line(t,3,10,91,30,71);
            z.line(lit,8,24,77,32,69);
            z.face(t,{{16,57},{55,18},{82,45},{43,84}});
            z.face(shade,{{29,70},{68,31},{82,45},{43,84}});
            z.face(coal,{{24,57},{55,26},{74,45},{43,76}});
            z.face(t,{{29,56},{45,40},{63,50},{43,70}});
            z.face(lit,{{29,56},{45,40},{50,43},{34,61}});
            z.line(lit,5,47,12,88,53);z.line(edge,4,61,6,95,40);
            z.line(t,12,69,31,79,21);
            for(float i:{0.f,7.f,14.f}) z.line(edge,2,44+i,32-i,51+i,39-i);
            break;
        case Boon::Detonator:
            // Five ignition spikes frame a split-face death mask.
            for(int j=-2;j<=2;++j) {
                const float a=j*.62f-PI*.5f;
                auto tip=tooth(a,j%2?42.f:47.f,0), base=tooth(a,26,0);
                z.face(t,{base,tooth(a,31,-.18f),tip});
                z.face(lit,{base,tooth(a,31,.18f),tip});
            }
            z.face(t,{{23,51},{32,34},{50,28},{68,34},{77,51},{73,68},{50,79},{27,68}});
            z.face(shade,{{50,28},{68,34},{77,51},{73,68},{50,79}});
            z.face(edge,{{23,51},{32,34},{50,28},{37,42}});
            for(float s:{-1.f,1.f}) {
                auto x=[=](float u){return 50+s*u;};
                z.face(coal,{{x(4),55},{x(23),47},{x(18),60},{x(8),62}});
                z.face(lit,{{x(4),72},{x(15),69},{x(13),87},{x(4),91}});
                z.face(t,{{x(25),72},{x(42),76},{x(22),79}});
            }
            z.face(coal,{{50,59},{56,71},{44,71}});
            z.line(edge,4,50,75,50,94);
            z.glint(edge,63,54,8); break;
        case Boon::Slipmine:
            z.face(shade,{{6,61},{50,49},{94,61},{90,76},{50,90},{10,76}});
            z.face(t,{{6,61},{50,71},{50,90},{10,76}});
            z.face(coal,{{6,61},{25,41},{75,41},{94,61},{50,79}});
            for(float s:{-1.f,1.f}){
                auto x=[=](float u){return 50+s*u;};
                z.face(t,{{x(44),60},{x(25),41},{x(13),46},{x(24),64}});
                z.face(edge,{{x(44),60},{x(24),64},{x(25),69}});
                z.face(shade,{{x(23),68},{x(10),52},{50,55},{50,76}});
                z.line(lit,4,x(35),80,x(22),85);
                z.linework(t,3,{{x(19),37},{x(29),28},{x(26),23},{x(39),14}});
            }
            z.face(lit,{{50,37},{69,49},{50,59},{31,49}});
            z.face(edge,{{54,5},{35,31},{50,29}});
            z.face(t,{{35,31},{65,24},{45,49},{50,32}});
            z.glint(edge,50,49,12);break;
        case Boon::Lifeline:
            for(float s:{-1.f,1.f}){
                auto x=[=](float u){return 50+s*u;};
                z.face(t,{{x(3),39},{x(12),29},{x(22),31},{x(29),46},{50,78},{50,41}});
                z.face(shade,{{x(29),46},{50,78},{50,67},{x(16),49}});
                z.face(edge,{{x(3),39},{x(12),29},{x(22),31},{x(15),35}});
                z.face(lit,{{x(31),41},{x(46),15},{x(43),38},{x(33),52}});
                z.face(t,{{x(29),58},{x(44),43},{x(39),59},{x(18),71}});
                z.face(shade,{{x(15),75},{x(32),69},{x(20),83},{x(8),83}});
            }
            plus(50,51,13,coal); plus(50,51,10,edge);
            z.glint(edge,50,19,10); z.glint(t,50,88,6);break;
        case Boon::FluxShield:
            z.face(shade2,{{50,5},{84,20},{80,64},{50,95},{20,64},{16,20}});
            z.face(shade,{{16,20},{50,5},{50,95},{20,64}});
            for(float s:{-1.f,1.f}) {
                auto x=[=](float u){return 50+s*u;};
                z.face(t,{{50,5},{x(34),20},{x(26),26},{50,15}});
                z.face(lit,{{x(34),20},{x(30),64},{x(21),60},{x(26),26}});
                z.face(t,{{x(30),64},{50,95},{50,81},{x(21),60}});
                z.face(edge,{{x(34),20},{x(30),64},{x(29),39}});
                z.line(t,3,x(42),32,x(40),56);
            }
            z.face(edge,{{57,17},{32,52},{50,47}});
            z.face(t,{{32,52},{69,41},{43,77},{49,56}});
            z.glint(edge,63,44,9); break;
        case Boon::Feedback:
            for(float s:{-1.f,1.f}) {
                auto x=[=](float u){return 50+s*u;};
                float phase=s<0?0.f:180.f;
                z.arc(shade,9,50,50,37,phase+3,phase+131);
                z.arc(t,5,50,50,40,phase+49,phase+127);
                z.arc(lit,2,50,50,43,phase+68,phase+123);
                z.face(t,{{x(10),x(-44)},{x(39),x(-36)},{x(20),x(-14)}});
                z.face(edge,{{x(10),x(-44)},{x(39),x(-36)},{x(24),x(-32)}});
            }
            z.face(t,{{50,22},{71,51},{50,78},{29,51}});
            z.face(lit,{{50,22},{29,51},{50,48}});
            z.face(shade,{{50,78},{71,51},{50,48}});
            z.glint(edge,50,50,15);break;
        case Boon::GravityWell:
            for(int j=0;j<4;++j) {
                const float a=j*.5f*PI+.29f;
                auto tip=tooth(a,46,0),knee=tooth(a,36,.85f),in=tooth(a,15,1.27f);
                z.face(t,{tip,knee,in});
                z.face(lit,{tip,tooth(a,35,.38f),knee});
                z.face(shade,{tip,tooth(a,25,.59f),in});
                z.face(edge,{tip,tooth(a,37,.34f),tooth(a,41,.36f)});
                z.face(t,{tooth(a,39,1.12f),tooth(a,46,1.f),tooth(a,42,1.28f)});
            }
            z.disk(coal,50,50,20);z.arc(t,5,50,50,18);
            z.arc(edge,3,50,50,17,121,264);
            z.glint(edge,34,43,10);break;
        case Boon::Execute:
            z.linework(shade,6,{{15,83},{15,11},{85,11},{85,83}});
            z.linework(t,3,{{12,78},{12,9},{88,9},{88,78}});
            z.face(t,{{24,19},{76,19},{76,42},{24,70}});
            z.face(shade,{{24,19},{76,19},{76,30},{24,58}});
            z.face(lit,{{24,19},{53,19},{24,47}});
            z.face(edge,{{24,63},{76,35},{76,42},{24,70}});
            z.face(shade,{{8,81},{92,81},{86,92},{14,92}});
            z.line(lit,3,9,82,91,82);
            z.line(t,5,59,57,59,71);
            z.face(t,{{45,63},{73,63},{59,77}});
            z.glint(edge,25,68,10);break;
        case Boon::Purge:
            // Jagged residue flies off both sides of the cleansing sweep.
            for(float s:{-1.f,1.f}) {
                auto x=[=](float u){return 50+s*u;};
                z.face(shade,{{x(13),58},{x(41),26},{x(34),57},{x(6),73}});
                z.face(t,{{50,76},{x(34),57},{x(18),75},{50,81}});
                z.face(lit,{{x(6),67},{x(26),37},{x(23),55}});
                z.face(t,{{x(33),66},{x(46),55},{x(44),70}});
                z.face(edge,{{x(25),23},{x(32),12},{x(32),29}});
            }
            z.face(shade,{{50,10},{70,42},{50,65},{30,42}});
            z.face(t,{{50,10},{50,65},{30,42}});
            z.glint(edge,50,39,17);
            z.face(t,{{24,83},{50,86},{76,83},{50,94}});break;
        case Boon::Echo:
            for(int j=0;j<3;++j){
                float x=7.f+j*22.f, y=13.f;
                Color blade=j==0?between(shade,t,.42f):j==1?t:lit;
                z.face(blade,{{x,y+54},{x+24,y+14},{x+43,y},{x+34,y+24},{x+8,y+60}});
                z.face(j==0?t:edge,{{x,y+54},{x+24,y+14},{x+43,y},{x+17,y+35}});
                z.face(shade2,{{x+8,y+60},{x+34,y+24},{x+43,y},{x+16,y+43}});
                z.line(blade,5,x+4,y+55,x-2,y+68);
                z.line(blade,4,x-2,y+51,x+11,y+60);
            }
            z.glint(edge,75,38,10);break;
        default: break;
    }
}


} // namespace imprint

// Give the 24 illustrations four full rows and wrap the stat cuts below.
// At 312 px each, emblems still have over 2x the largest logical card size.
// The inset separates neighbours when sampling lower mip levels.
struct ImprintAtlas {
    static constexpr int columns=6, pitch=336, inset=12, artSize=pitch-2*inset;
    static constexpr int symbolPitch=106, glyphSize=96;
    static constexpr int width=2048, footer=((boonCount+columns-1)/columns)*pitch;
    static constexpr int symbolColumns=width/symbolPitch;
    static constexpr int symbolRows=int(StatGlyph::Renown)/symbolColumns+1;
    static constexpr int height=footer+symbolRows*symbolPitch;
    static_assert(columns*pitch<=width && height<=2048);
    RenderTexture2D sheet{};
    static Rectangle region(int i) {
        return {float(i%columns*pitch+inset),float(i/columns*pitch+inset),artSize,artSize};
    }
    static Rectangle glyph(StatGlyph g) {
        constexpr int pad=(symbolPitch-glyphSize)/2;
        return {float(int(g)%symbolColumns*symbolPitch+pad),
                float(footer+int(g)/symbolColumns*symbolPitch+pad),glyphSize,glyphSize};
    }
    explicit ImprintAtlas(const Art& art) {
        if(!IsWindowReady() || !art.atlas.id) return;
        sheet=LoadRenderTexture(width,height);
        if(!IsRenderTextureValid(sheet)) return;
        Canvas scratch(art);
        scratch.s=1;
        BeginTextureMode(sheet);
        ClearBackground(BLANK);
        for(int i=0;i<boonCount;++i) {
            auto r=region(i);
            imprint::emblem(scratch,Boon(i),r.x+artSize*.5f,r.y+artSize*.5f,artSize,imprint::prints[i].pigment);
        }
        for(int i=0;i<=int(StatGlyph::Renown);++i) {
            auto r=glyph(StatGlyph(i));
            statGlyph(scratch,StatGlyph(i),r.x+glyphSize*.5f,r.y+glyphSize*.5f,glyphSize,WHITE);
        }
        EndTextureMode();
        GenTextureMipmaps(&sheet.texture);
        SetTextureFilter(sheet.texture,TEXTURE_FILTER_TRILINEAR);
    }
    ImprintAtlas(const ImprintAtlas&)=delete;
    ImprintAtlas& operator=(const ImprintAtlas&)=delete;
    ~ImprintAtlas() {
        if(sheet.id && IsWindowReady()) UnloadRenderTexture(sheet);
    }
    void stamp(const Canvas& c,Rectangle r,float x,float y,float size,Color color) const {
        r.y=sheet.texture.height-r.y-r.height;
        r.height=-r.height;
        DrawTexturePro(sheet.texture,r,{(x-size*.5f)*c.s,(y-size*.5f)*c.s,size*c.s,size*c.s},{},0,color);
    }
};

namespace imprint {
void symbol(const Canvas& c,StatGlyph glyph,float x,float y,float size,Color color,const ImprintAtlas* atlas) {
    if(atlas && IsRenderTextureValid(atlas->sheet)) atlas->stamp(c,ImprintAtlas::glyph(glyph),x,y,size,color);
    else statGlyph(c,glyph,x,y,size,color);
}

constexpr auto downsides=std::to_array<StatGlyph>({
    StatGlyph::Exposure,StatGlyph::DashTime,StatGlyph::ReducedHeal,
    StatGlyph::BloodCost,StatGlyph::Backfire,StatGlyph::Blackout});
static_assert(downsides.size()==contractCount);

// The same short penalty fits both a card preview and the in-combat HUD.
constexpr const char* compactRiskText(int risk) {
    switch(risk) {
        case 3: return "-8 life per power";
        case 4: return "Dash leaves a blast";
        default: return riskText(risk);
    }
}

Rectangle control(const Canvas& c,float shift=0) { return {c.w*.5f-645+shift,c.mid+193,1290,68}; }
Rectangle redrawControl(const Canvas& c,float shift=0) { return {c.w*.5f+391+shift,c.mid-439,254,67}; }

std::string redrawTip(const Player& p,bool pending) {
    if(pending)return "DEALING NEW HAND";
    if(p.redrawn)return "NEXT DISTRICT";
    const int restore=imprintPreview(p).restoreIndex;
    return restore<0?"FREE   /   1 PER DISTRICT":format("CARD %d WON'T RETURN",restore+1);
}
void redrawButton(const Canvas& c,bool pad,const Player& p,bool pending,float shift) {
    const auto r=redrawControl(c,shift);
    const bool used=p.redrawn;
    const bool hot=!used && !pending && !pad && CheckCollisionPointRec(c.mouse(),r);
    const Color tone=used?silver:hot?ivory:amber;
    c.box(r.x,r.y,r.width,r.height,tint(coal,.97f));
    c.fadeH(r.x,r.y,r.width,r.height,tint(tone,hot?.24f:used?.06f:.12f),tint(tone,0));
    c.box(r.x,r.y,4,r.height,tone);
    if(!used && !pending)c.key(pad?"X":"F",r.x+32,r.y+21,tone);
    const float center=r.x+r.width*.5f;
    c.tag(pending?"REDRAWING...":used?"REDRAW USED":"REDRAW HAND",
          center+(used || pending?0:22),r.y+21,23,tone,.7f,.5f,189);
    c.tag(redrawTip(p,pending),center,r.y+49,19,used?silver:ivory,.4f,.5f,225);
}
void toggleBar(const Canvas& c,const UiFrame& f,const Player& p,bool pad,bool armed,const ImprintAtlas* atlas) {
    const auto r=control(c,tradeShift(f));
    const bool set=p.risk>=0, hot=!set && !pad && CheckCollisionPointRec(c.mouse(),r);
    const float x=r.x,y=r.y+r.height*.5f;
    const Color button=set||armed?red:hot?ivory:silver;
    const int risk=std::clamp(p.risk,0,int(downsides.size())-1);
    const bool boss=roomOf(f.world)+1==RoomCount-1;
    const auto normal=sectorReward(f.world.depth,boss,-1,f.world.difficulty);
    const auto boosted=sectorReward(f.world.depth,boss,risk,f.world.difficulty);
    c.box(x,r.y,r.width,r.height,tint(coal,.97f));
    c.fadeH(x,r.y,r.width*.7f,r.height,tint(button,hot?.23f:set||armed?.16f:.08f),tint(button,0));
    c.box(x,r.y,4,r.height,hot?amber:button);
    if(set) {
        symbol(c,downsides[risk],x+43,y,39,button,atlas);
        c.text("REDLINE ACTIVE",x+75,y,27,button,.5f);
        c.box(x+285,y-16,102,32,tint(red,.23f));
        c.tag("LOCKED",x+336,y,22,red,1,.5f);
        c.tag(capitals(riskName(risk))+"   /   UNTIL EXIT",x+409,y-15,20,button,.5f,0,359);
        c.text(riskText(risk),x+409,y+13,26,ivory,0,0,false,359);
    } else {
        if(c.s<.5f) {
            c.box(x+21,y-21,42,42,ink);
            c.line(x+21,y+21,x+63,y+21,4,button);
            c.tag(pad?"Y":"R",x+42,y-1,32,button,.5f,.5f);
        } else c.key(pad?"Y":"R",x+42,y,button);
        c.text("REDLINE",x+78,y,30,button,1);
        const Color rim=hot?amber:button;
        c.box(x+218,y-19,106,38,rim);
        c.box(x+220,y-17,102,34,coal);
        c.tag(armed?"ON":"OFF",x+(armed?252:289),y,23,rim,1,.5f);
        const float knob=x+(armed?289:224);
        c.box(knob,y-13,29,26,armed?red:rim);
        if(!armed) c.box(knob+3,y-10,23,20,hot?between(coal,amber,.28f):coal);
        c.text(armed?"Accept the penalty until district exit.":"Take a penalty for extra renown.",
               x+349,y,25,ivory,0,0,false,420);
    }
    c.line(x+792,y-19,x+792,y+19,2,tint(button,.29f));
    symbol(c,StatGlyph::Renown,x+833,y,37,gold,atlas);
    c.text("+50% renown",x+863,y,28,gold,.12f,0,false,164);
    c.line(x+1052,y-19,x+1052,y+19,2,tint(button,.29f));
    if(boosted<1000) {
        c.tag(boss?"BOSS":"NEXT",x+1076,y,22,silver,1.1f);
        c.text(std::to_string(normal),x+1175,y,27,silver,0,1,false,41);
        c.icon(Mark::Dash,x+1198,y,21,gold);
        c.text(std::to_string(boosted),x+1219,y,30,gold,0,0,false,58);
    } else {
        c.tag(boss?"BOSS":"NEXT SECTOR",x+1171,y-17,20,silver,1,.5f);
        c.text(std::to_string(normal),x+1156,y+14,25,silver,0,1,false,91);
        c.icon(Mark::Dash,x+1171,y+14,18,gold);
        c.text(std::to_string(boosted),x+1186,y+14,25,gold,0,0,false,92);
    }
    if(hot) {
        c.line(x,r.y,x+r.width,r.y,2,tint(amber,.63f));
        c.line(x,r.y+r.height,x+r.width,r.y+r.height,2,tint(amber,.63f));
    }
}

void bonus(const Canvas& c,const ImprintAtlas* atlas,float x,float y,StatGlyph glyph,Color accent,
           std::string_view amount,float size,float limit=0) {
    if(limit>11) size*=std::min(1.f,(limit-11)/(c.measure(amount,size,.25f)+size*.95f));
    const float number=c.measure(amount,size,.25f);
    const float icon=size*.95f;
    symbol(c,glyph,x-(number+11)*.5f,y,icon,accent,atlas);
    c.text(amount,x+(icon-number+11)*.5f,y,size,accent,.25f);
}

void warning(const Canvas& c,const ImprintAtlas* atlas,const Rectangle& r,int risk,bool armed,bool compact) {
    const float x=r.x,y=r.y+308,w=r.width;
    if(armed) {
        // One common reward is shown in the switch below. Reserve this
        // space for the exact price of each individual contract.
        c.box(x+6,y,w-12,87,tint(red,.12f));
        c.box(x+6,y,4,87,tint(red,.8f));
        symbol(c,downsides[risk],x+48,y+43,45,red,atlas);
        c.tag(capitals(riskName(risk)),x+87,y+25,compact?26.f:21.f,red,1.4f,0,w-108);
        c.text(risk==4?"Dodge your own dash blast":riskText(risk),x+87,y+59,compact?28.f:26.f,ivory,.2f,0,false,w-100);
    } else {
        const Color note=compact?silver:dim;
        c.box(x+6,y+11,w-12,66,tint(note,.075f));
        c.tag("IF REDLINE",x+16,y+44,compact?22.f:20.f,note,.3f,0,122);
        symbol(c,downsides[risk],x+161,y+44,compact?35.f:31.f,note,atlas);
        c.text(compactRiskText(risk),x+188,y+44,compact?27.f:24.f,silver,0,0,false,w-202);
    }
}

void film(const Canvas& c,float cx,float y,float w,Color t,bool hot,float scale) {
    const float x=cx-.5f*w;
    c.fadeV(x,y,w,155*scale,tint(t,.13f),tint(t,0));
    const float cy=y+66*scale;
    const auto glow=c.xy(cx,cy);
    DrawCircleGradient(int(glow.x),int(glow.y),66*scale*c.s,tint(t,hot?.57f:.45f),tint(t,0));
    for(int i=0;i<3;++i) {
        const float skip=float(i)*27;
        c.line(x+6+skip,y+126*scale,x+105+skip,y+13,2,tint(t,.12f));
        c.line(cx+48+skip,y+127*scale,x+w-61+skip,y+40,2,tint(t,.13f));
    }
    const Etch foil{c,cx,cy,1.22f*scale};
    for(float a:{-76.f,104.f}) {
        foil.arc(tint(t,.38f),1.2f,50,50,48,a,a+69);
        foil.arc(tint(t,.19f),1,50,50,52,a+5,a+52);
        foil.arc(tint(t,.25f),1.7f,50,50,48,a+96,a+125);
    }
    for(float sign:{-1.f,1.f}) {
        const float offset=sign*88;
        c.diamond(cx+offset,cy,6,t);
        c.fadeH(cx+offset+std::min(0.f,offset)+sign*10,cy-1,88,2,
                tint(t,sign<0?0:.5f),tint(t,sign<0?.5f:0));
        c.diamond(cx+sign*81,cy+sign*37,6.2f,tint(t,.73f));
        c.diamond(cx+sign*111,cy-sign*30,3.7f,tint(t,.45f));
    }
}
// The host removes the outgoing imprint as it deals a hand. Until then
// the listed link still works, even while another diver is choosing.
std::string expiryDetail(const ImprintPreview& change,bool choosing,bool pending=false) {
    if(change.outgoing==Boon::Count)return {};
    if(change.partner==Boon::Count)return "Unlinked imprints expire first.";
    const char* partner=boonName(change.partner);
    if(!choosing)return format("All paired. Your link with %s will break.",partner);
    if(change.restoreIndex>=0 && !pending)return format("Card %d restores the link with %s.",change.restoreIndex+1,partner);
    return format("Link with %s lost.",partner);
}
void expiryNotice(const Canvas& c,const Player& p,float x,float y,bool pending=false) {
    const auto change=imprintPreview(p);
    if(change.outgoing==Boon::Count)return;
    c.fadeH(x,y-21,511,69,tint(ink,.92f),tint(ink,0));
    c.box(x,y-19,4,64,amber);
    c.tag(p.choosing?"EXPIRED":"NEXT OUT",x+17,y,21,amber,1,0,108);
    c.text(boonName(change.outgoing),x+142,y,25,ivory,.25f,0,false,292);
    c.text(expiryDetail(change,p.choosing,pending),x+17,y+30,22,ivory,.1f,0,false,447);
}
std::string receipt(const Player& p,int seconds,bool pending=false) {
    const auto change=imprintPreview(p);
    std::string text=change.outgoing==Boon::Count?
        format("Keep up to %d across districts. Unlinked imprints expire first.",imprintCapacity):
        format("%s expired. ",boonName(change.outgoing))+expiryDetail(change,true,pending);
    if(seconds>0) {
        text+=format("   /   Card 1 installs safely in %d s.",seconds);
        if(!p.redrawn && !pending)text+=" Redrawing won't pause it.";
    }
    return text;
}
std::string installedCount(const Player& p) {
    return format("INSTALLED IMPRINTS    %d / %d",std::popcount(p.boons),imprintCapacity);
}
} // namespace imprint
#include "deal_ui.inl"

bool imprintRedraw(const Canvas& c,const UiFrame& f,const Controls& k) {
    const auto* p=player(f);
    return p && !p->redrawn && (IsKeyPressed(KEY_F) || k.x ||
        (k.click && CheckCollisionPointRec(c.mouse(),imprint::redrawControl(c,tradeShift(f)))));
}
bool imprintToggle(const Canvas& c,const UiFrame& f,const Controls& k) {
    const auto* p=player(f);
    return p && p->risk<0 && (IsKeyPressed(KEY_R) || k.y ||
        (k.click && CheckCollisionPointRec(c.mouse(),imprint::control(c,tradeShift(f)))));
}

void imprintScreen(const Canvas& c,const UiFrame& f,bool pad,bool redline,const ImprintAtlas* atlas=nullptr,
                   int focus=0,float sweep=1,bool pending=false,std::uint8_t deal=0) {
    const auto* p=player(f);
    if(!p) return;
    const bool compact=c.s<.5f,armed=p->risk<0 && redline;
    const float shift=tradeShift(f),cx=c.w*.5f+shift,y=c.mid-27;
    c.box(0,0,c.w,c.h,tint(ink,.73f));
    c.fadeV(0,0,c.w,y-247,tint(ink,.75f),tint(ink,0));
    c.fadeV(0,y+160,c.w,c.h-y-160,tint(ink,0),tint(ink,.93f));
    const auto title=format("DISTRICT %02u  /  SECTOR %02d CLEARED",
                            static_cast<unsigned>(f.world.depth),roomOf(f.world)+1);
    const float left=cx-645,top=c.mid-439;
    c.tag(title,left,top+13,21,amber,.65f,0,340);
    c.text("Choose an imprint",left,top+48,43,ivory,.4f,0,false,340);
    const int index=std::clamp(focus,0,2);
    const auto selected=p->choices[index];
    if(const auto* pair=pairFor(selected); pair && !pending){
        const Boon other=pair->other(selected);
        const bool ready=has(*p,other);
        const bool restore=imprintPreview(*p).restoreIndex==index;
        const std::string first=std::string(restore?"RESTORE LINK   /   ":ready?"LINK READY   /   ":"PAIR WITH   ")+capitals(boonName(other));
        const Color hue=ready?imprint::mint:amber;
        c.tag(first,left+588,top+17,22,hue,.55f,.5f,446);
        c.text(pair->benefit,left+588,top+49,23,ivory,.1f,.5f,false,446);
    }
    if(f.career && !f.simulated){
        const auto& stats=profileFor(f);
        const auto diver=p->diver;
        const float x=left+838;
        drawInsignia(c,diver,stats.rank(diver),x+14,top+15,31);
        c.tag(capitals(diverName(diver))+"  /  "+std::to_string(stats.rank(diver)),
              x+38,top+15,21,silver,.45f,0,141);
        c.box(x+38,top+30,141,3,tint(silver,.2f));
        c.box(x+38,top+30,141*rankProgress(stats,diver),3,amber);
        imprint::symbol(c,StatGlyph::Renown,x+14,top+51,25,imprint::gold,atlas);
        c.tag(std::to_string(p->renown)+" RENOWN",x+38,top+51,20,imprint::gold,.15f,0,141);
    }
    imprint::redrawButton(c,pad,*p,pending,shift);
    dealUi::draw(c,f,*p,pad,pending,deal);
    imprint::toggleBar(c,f,*p,pad,armed,atlas);
    if(armed && sweep<1.f) {
        const auto r=imprint::control(c,shift);
        const float travel=std::max(0.f,sweep)*(r.width-142.f);
        c.fadeH(r.x+travel,r.y,142,r.height,tint(imprint::red,0),tint(imprint::red,.23f*(1.f-sweep)));
        c.box(r.x+travel+141,r.y,2,r.height,tint(ivory,.6f*(1.f-sweep)));
    }
    gridUi::preview(c,f.world,cx-645,c.mid+273);
    const bool coop=f.multiplayer && humanCount(f.world)>1;
    const auto leftSeconds=(int(f.world.grid.choiceTicks)+59)/60;
    c.text(imprint::receipt(*p,coop?leftSeconds:0,pending),cx,c.mid+424,compact?27.f:23.f,
           coop || p->retired<Boon::Count?amber:silver,.15f,.5f,false,1280);
    const char* hint=pad?(armed?"D-PAD   SELECT     A   ACCEPT RISK":"D-PAD   SELECT     A   INSTALL"):
        armed?"1 / 2 / 3   SELECT     ENTER OR CLICK TO ACCEPT RISK":"1 / 2 / 3   INSTALL     OR CLICK A CARD";
    if(!pending && deal && dealUi::offer(f.world,*p)==dealUi::Offer::Market &&
       canTrade(deal,p->scrap,p->reactor,p->fused)) {
        const auto& item=tradeSpec(deal);
        const auto tone=dealUi::pigment(deal);
        const std::string bind=armed?(pad?"A   ACCEPT RISK":"ENTER   ACCEPT RISK"):
            pad?"A   INSTALL":"1 / 2 / 3   INSTALL";
        c.tag(bind+"  +  "+capitals(item.name),cx-640,c.mid+391,23,tone,.6f,0,512);
        c.text(item.hint,cx+640,c.mid+391,23,ivory,.1f,1,false,743);
    } else c.tag(pending?"WAITING FOR NEW CARDS":hint,cx,c.mid+391,compact?25.f:22.f,silver,1,.5f,1260);
}

void boonChoice(const Canvas& c,const UiFrame& f,const Row& row,bool hot,bool pad,bool redline,
                const ImprintAtlas* atlas=nullptr,float lift=0,bool pending=false) {
    const auto* p=player(f);
    if(!p) return;
    const int index=choiceOf(row.id);
    if(index<0 || index>2) return;
    const auto b=p->choices[index];
    if(b>=Boon::Count) return;
    const auto& info=imprint::prints[static_cast<unsigned>(b)];
    const Color family=info.pigment;
    const bool compact=c.s<.5f, active=p->risk>=0, armed=redline && !active;
    const auto* pair=pairFor(b);
    const bool ready=!pending && pair && has(*p,pair->other(b));
    const bool restore=ready && imprintPreview(*p).restoreIndex==index;
    auto r=row.r;
    // Keep the button's lower edge and its logical hit rectangle fixed.
    r.y-=lift*8.f;r.height+=lift*8.f;
    const float x=r.x,y=r.y,w=r.width,h=r.height,cx=x+w*.5f;
    const float border=hot?(compact?5.f:3.f):(compact?2.5f:1.5f);
    c.box(x-3,y-3,w+6,h+8,tint(ink,.62f));
    c.box(x,y,w,h,hot?amber:imprint::between(imprint::coal,family,.34f));
    c.box(x+border,y+border,w-2*border,h-2*border,imprint::coal);
    const float scale=active?1.20f:compact?.89f:1.f;
    imprint::film(c,cx,y+5,w-10,family,hot,scale);
    const Color cap=hot?amber:imprint::between(imprint::coal,family,.27f);
    c.shard(x+border,y+border,64,42,15,cap);
    c.tag(std::to_string(index+1),x+27,y+23,compact?32.f:26.f,hot?ink:ivory,0,.5f);
    if(ready){
        c.shard(x+w-150,y+10,140,31,9,restore?imprint::mint:tint(imprint::mint,.17f));
        c.tag(restore?"RESTORE LINK":"LINK READY",x+w-84,y+26,21,restore?ink:imprint::mint,.65f,.5f,119);
    }else if(!compact) c.tag(info.type,x+w-20,y+26,19,family,1.7f,1,124);
    const float cy=y+5+66*scale,size=(115.f+5.f*lift)*scale;
    if(atlas && IsRenderTextureValid(atlas->sheet)) atlas->stamp(c,ImprintAtlas::region(int(b)),cx,cy,size,WHITE);
    else imprint::emblem(c,b,cx,cy,size,family);
    c.text(boonName(b),cx,y+(active?185:compact?132:146),compact?45.f:40.f,ivory,.1f,.5f,false,w-34);
    const float sy=y+(active?255:compact?194:204);
    const bool pistonReach=b==Boon::Longwave && p->diver==Diver::Rook;
    if(b==Boon::Adrenaline || pistonReach) {
        c.line(cx,sy-20,cx,sy+61,1.5f,tint(family,.32f));
        const float height=compact?46.f:43.f;
        imprint::bonus(c,atlas,cx-101,sy+9,info.stat,family,info.amount,height,181);
        imprint::bonus(c,atlas,cx+101,sy+9,pistonReach?StatGlyph::Radius:StatGlyph::Rate,
                       family,pistonReach?"+0.45 m":"+15%",height,181);
        c.text(pistonReach?"Sweep reach":info.metric,cx-101,sy+56,compact?30.f:27.f,ivory,0,.5f,false,181);
        c.text(pistonReach?"Slam radius":"Attack speed",cx+101,sy+56,compact?30.f:27.f,ivory,0,.5f,false,181);
    } else {
        const bool drought=b==Boon::Reclaim && p->risk==2;
        // Scatter's pulse uses the 49 base damage of a single rail even
        // when all three pellets connect. 0.43 * 49 / (3 * 26) = 27.01%.
        const bool scatter=b==Boon::Aftershock && p->diver==Diver::Sable && p->alternate;
        const char* amount=drought?"+2":scatter?"27%":info.amount;
        imprint::bonus(c,atlas,cx,sy,info.stat,family,amount,compact?60.f:55.f);
        c.text(info.metric,cx,sy+(active?57:46),compact?35.f:31.f,ivory,.1f,.5f,false,w-22);
        std::string detail=info.detail;
        if(b==Boon::HeatSink || b==Boon::Slipstream) {
            const bool dash=b==Boon::Slipstream;
            const float seconds=dash?diverDashCd(p->diver)*(p->risk==1?1.35f:1.f):diverCastCd(p->diver);
            detail=format("%.2f s to %.2f s",seconds,seconds*(dash?.65f:.70f));
        } else if(drought) detail="Restores 4 after Drought ends.";
        else if(scatter) detail="Based on a full three-shot finisher.";
        c.text(detail,cx,sy+(active?98:81),compact?28.f:24.f,silver,0,.5f,false,w-28);
    }
    if(!active) imprint::warning(c,atlas,r,ml::cardRisk(p->choices,index),armed,compact);
    if(hot) {
        c.box(x,y+h-49,w,49,amber);
        c.tag(armed?(pad?"A   INSTALL WITH RISK":"ENTER   INSTALL WITH RISK"):
                    (pad?"A   INSTALL":"ENTER   INSTALL"),cx,y+h-25,compact?26.f:22.f,ink,1.1f,.5f,w-26);
    } else if(pair && !pending) {
        c.tag(std::string(restore?"RELINK WITH   ":ready?"LINK WITH   ":"PAIR WITH   ")+capitals(boonName(pair->other(b))),cx,y+h-24,
              compact?24.f:20.f,ready?imprint::mint:silver,.7f,.5f,w-28);
    }
}

// Available to guests as well as hosts while the map is open. Only show a
// pair once. The map occupies the opposite third of the virtual canvas.
void installedImprints(const Canvas& c,const UiFrame& f,const ImprintAtlas& atlas) {
    const auto* p=player(f);
    if(!p)return;
    const float x=47;
    dealUi::survey(c,*p,x,c.mid-189);
    if(!p->boons)return;
    float y=c.mid-(p->pact?64:94);
    std::uint32_t shown=0;
    constexpr float single=39,paired=58;
    float height=36+single*std::popcount(p->boons);
    for(const auto& pair:imprintPairs)if(pair.active(p->boons))height-=2*single-paired;
    if(p->retired<Boon::Count)height+=65;
    c.box(0,y-49,493,height,tint(ink,.83f));
    c.fadeH(493,y-49,167,height,tint(ink,.83f),tint(ink,0));
    c.tag(imprint::installedCount(*p),x,y-30,21,amber,1.1f);
    auto mark=[&](Boon b,float left){
        if(IsRenderTextureValid(atlas.sheet))atlas.stamp(c,ImprintAtlas::region(int(b)),left,y,35,WHITE);
        else c.icon(sigil(b),left,y,30,amber);
    };
    for(int i=0;i<boonCount;++i) {
        const auto b=Boon(i);
        if(!has(*p,b) || (shown&(1u<<i)))continue;
        mark(b,x+17);
        if(linked(p->boons,b)){
            const auto& pair=*pairFor(b);
            const Boon other=pair.other(b);
            shown|=1u<<unsigned(other);
            mark(other,x+55);
            c.text(std::string(boonName(b))+"  +  "+boonName(other),x+85,y-7,23,imprint::mint,.2f,0,false,334);
            c.text(pair.benefit,x+85,y+18,21,ivory,0,0,false,365);
            y+=paired;
        }else{
            c.text(boonName(b),x+44,y,24,ivory,.2f,0,false,170);
            const auto& info=imprint::prints[i];
            const auto amount=b==Boon::Reclaim && p->risk==2 ? "+2" :
                              b==Boon::Aftershock && p->diver==Diver::Sable && p->alternate ? "27%" : info.amount;
            c.text(std::string(amount)+"  "+info.metric,x+230,y,20,silver,0,0,false,211);
            y+=single;
        }
    }
    imprint::expiryNotice(c,*p,x,y+2);
}
