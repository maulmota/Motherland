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
    Color pigment;
    StatGlyph stat;
    const char *metric, *detail;
};
constexpr Color red{255,125,112,255}, mint{101,249,179,255},
    cyan{91,221,255,255}, plum{211,156,255,255}, gold{255,206,94,255},
    apricot{255,153,88,255}, coal{9,15,24,255};

// Magnitudes come exclusively from the rank curves. Keep the conditions
// short enough to read on the three fixed targets with Redline enabled.
constexpr auto prints=std::to_array<Print>({
    {apricot, StatGlyph::Damage,    "Weapon damage",    "Applies to every primary hit."},
    {apricot, StatGlyph::Range,     "Weapon reach",     "Extends your primary attack."},
    {apricot, StatGlyph::Wave,      "Shockwave damage", "Echoes your combo finisher."},
    {aqua,    StatGlyph::Arc,       "Chain targets",    "Arc jumps to extra enemies."},
    {apricot, StatGlyph::Fire,      "Ignition radius",  "Burning kills spread fire."},
    {plum,    StatGlyph::Siphon,    "Life steal",       "Heal more on Corruption hits."},
    {mint,    StatGlyph::Life,      "Max life",         "Heal only the added life."},
    {cyan,    StatGlyph::DashTime,  "Dash cooldown",    ""},
    {gold,    StatGlyph::PowerTime, "Power cooldown",   ""},
    {gold,    StatGlyph::Power,     "Power damage",     "Boosts your regular power cast."},
    {cyan,    StatGlyph::DashHit,   "Dash damage",      "Cut through enemies as you dash."},
    {apricot, StatGlyph::AllDamage, "All damage",       "Against burning or cursed foes."},
    {mint,    StatGlyph::Heal,      "Life per kill",    "Heal at most once per second."},
    {cyan,    StatGlyph::Damage,    "Weapon damage",    "First strike after a dash."},
    {cyan,    StatGlyph::Speed,     "Move speed",       ""},
    {apricot, StatGlyph::Blast,     "Blast damage",     "Every fifth kill explodes."},
    {cyan,    StatGlyph::Mine,      "Mine damage",      "Dash drops a timed shock mine."},
    {mint,    StatGlyph::Revival,   "Life on revival",  "Survive one fatal hit per district."},
    {gold,    StatGlyph::Shield,    "Shield per power", "Stacks up to 32 shield."},
    {plum,    StatGlyph::Ultimate,  "Ultimate charge",  "Perfect dodge also halves power CD."},
    {gold,    StatGlyph::Pull,      "Pull radius",      "Power pulls light foes inward."},
    {apricot, StatGlyph::Finish,    "Enemy life",       "Finish non-bosses below this mark."},
    {cyan,    StatGlyph::Energy,    "Energy per curse", "Dash clears all afflictions."},
    {apricot, StatGlyph::Repeat,    "Repeat damage",    "Every third primary hits twice."},
    {apricot, StatGlyph::Damage,    "Bonus damage",     "Every fourth weapon hit on one foe."},
    {cyan,    StatGlyph::Shield,    "Shield on dodge",  "Perfect dodges only. Caps at 32."},
    {apricot, StatGlyph::Blast,     "Shard damage",     "Weapon kills hit a foe within 4 m."},
    {plum,    StatGlyph::Damage,    "Weapon damage",    "No other foes within 4 m of target."},
    {red,     StatGlyph::Wave,      "Wave damage",      "On life loss, at most once per 2 s."},
    {gold,    StatGlyph::Ultimate,  "Ultimate charge",  "From energy cells, once per 2 s."},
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
        case Boon::Rivet:
            // Four impact marks around a driven, split-face steel pin.
            for(float x:{15.f,29.f,71.f,85.f}) {
                float dy=x==15 || x==85?8.f:0.f;
                z.face(lit,{{x-5,6+dy},{x+5,6+dy},{x,21+dy}});
            }
            z.face(shade,{{35,35},{65,35},{60,79},{50,96},{40,79}});
            z.face(t,{{35,35},{50,35},{50,96},{40,79}});
            z.face(edge,{{38,45},{44,45},{44,81}});
            for(float y:{55.f,67.f})z.line(coal,4,37,y,63,y-6);
            z.face(t,{{12,35},{26,23},{74,23},{88,35},{80,45},{20,45}});
            z.face(edge,{{12,35},{26,23},{74,23},{63,32}});
            z.face(shade,{{63,32},{74,23},{88,35},{80,45},{63,45}});
            z.line(coal,3,20,45,80,45);
            z.glint(edge,26,31,10);break;
        case Boon::Slipguard:
            // Swept vanes trail a shield seen edge-on.
            for(int i=0;i<3;++i) {
                const float y=22.f+19*i;
                z.face(i? t:lit,{{4.f+5*i,y},{46,y},{42,y+11},{21.f+4*i,y+8}});
            }
            z.face(shade,{{50,18},{77,6},{95,25},{81,67},{48,94},{39,61}});
            z.face(t,{{50,18},{77,6},{66,57},{48,94},{39,61}});
            z.face(edge,{{50,18},{77,6},{75,17},{46,36}});
            z.face(lit,{{77,6},{95,25},{75,17}});
            z.face(coal,{{54,32},{75,21},{84,31},{74,57},{52,77},{48,54}});
            z.face(lit,{{54,36},{74,26},{65,54},{53,69}});
            z.glint(edge,81,21,10);break;
        case Boon::Shrapnel:
            // A broken casing fans out into three independent splinters.
            for(float side:{-1.f,1.f}) {
                auto x=[=](float u){return 50+side*u;};
                z.face(t,{{x(12),63},{x(20),35},{x(44),20},{x(35),48}});
                z.face(edge,{{x(12),63},{x(20),35},{x(44),20}});
                z.face(shade,{{x(18),72},{x(44),54},{x(37),70}});
                z.face(lit,{{x(18),23},{x(19),8},{x(28),16}});
            }
            z.face(lit,{{50,3},{62,29},{50,59},{38,29}});
            z.face(t,{{50,3},{62,29},{50,59}});
            z.face(shade,{{26,77},{39,69},{68,77},{61,93},{32,93}});
            z.face(t,{{26,77},{39,69},{48,72},{43,93},{32,93}});
            z.line(edge,4,30,85,64,85);z.glint(edge,49,69,12);break;
        case Boon::Isolation:
            // One suspended crystal framed by four open targeting jaws.
            for(int i=0;i<4;++i) {
                const float a=PI*.5f*i;
                z.arc(shade,8,50,50,36,90.f*i+14,90.f*i+76);
                z.arc(t,3,50,50,40,90.f*i+14,90.f*i+76);
                z.face(lit,{tooth(a,46,-.13f),tooth(a,46,.13f),tooth(a,28,0)});
            }
            z.face(t,{{50,25},{67,48},{50,76},{33,48}});
            z.face(edge,{{50,25},{50,49},{33,48}});
            z.face(shade,{{50,49},{67,48},{50,76}});
            z.glint(edge,50,48,9);break;
        case Boon::Backlash:
            // Compression at the centre, paired waves travelling outwards.
            for(float side:{-1.f,1.f}) {
                auto x=[=](float u){return 50+side*u;};
                const float angle=side>0?0.f:180.f;
                z.arc(shade,5,50,50,44,angle-32,angle+32);
                z.arc(t,8,50,50,34,angle-48,angle+48);
                z.arc(edge,3,50,50,38,angle-46,angle-4);
                z.face(t,{{50,49},{x(12),14},{x(4),41},{x(25),50}});
                z.face(shade,{{50,49},{x(25),50},{x(8),59},{x(15),81}});
            }
            z.face(lit,{{50,4},{59,50},{50,96},{41,50}});
            z.glint(edge,50,49,23);break;
        case Boon::Capacitor:
            // Twin terminals and a stack of insulated charge plates.
            for(float x:{34.f,66.f}) {
                z.line(shade,12,x,7,x,28);
                z.line(edge,4,x-3,7,x-3,23);
            }
            z.face(shade2,{{21,22},{79,22},{79,78},{68,92},{32,92},{21,78}});
            for(int i=0;i<3;++i) {
                const float y=22.f+i*22.f;
                z.face(t,{{13,y},{87,y},{81,y+15},{19,y+15}});
                z.face(edge,{{13,y},{87,y},{74,y+4},{16,y+4}});
                z.face(shade,{{56,y+4},{85,y+4},{81,y+15},{50,y+15}});
            }
            z.face(coal,{{57,21},{74,21},{51,63},{27,63}});
            z.face(coal,{{42,38},{72,38},{39,86},{31,86}});
            z.face(edge,{{58,25},{68,25},{48,56},{36,56}});
            z.face(lit,{{41,47},{64,44},{38,82},{49,55}});break;
        default: break;
    }
}


} // namespace imprint

// Wrap the stat cuts below the five rows of illustrations.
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

std::string redrawTip(const Player& p,bool pending) {
    if(pending)return "DEALING NEW HAND";
    if(p.redrawn)return "NEXT DISTRICT";
    return "ONCE PER DISTRICT";
}

void actions(const Canvas& c,const Player& p,bool pad,bool armed,bool pending,float sweep) {
    const HandLayout h(c);
    const auto redraw=h.redraw(),risk=h.risk();
    const bool used=p.redrawn || pending;
    const bool active=p.risk>=0;
    const bool hot=!pad && !used && CheckCollisionPointRec(c.mouse(),redraw);
    const bool toggle=!pad && !active && !pending && CheckCollisionPointRec(c.mouse(),risk);
    c.box(redraw.x,redraw.y,redraw.width,redraw.height,tint(silver,hot?.17f:.06f));
    if(!used)c.key(pad?"X":"F",redraw.x+36,redraw.y+27,amber);
    c.text(pending?"Redrawing...":used?"Redraw used":"Redraw",redraw.x+(used?18:65),redraw.y+27,
           30,used?silver:ivory);
    c.tag(redrawTip(p,pending),redraw.x+17,redraw.y+56,19,
          silver,.45f,0,redraw.width-33);

    const auto hue=armed||active?red:silver;
    c.box(risk.x,risk.y,risk.width,risk.height,tint(hue,toggle?.21f:armed||active?.14f:.06f));
    if(!active && !pending)c.key(pad?"Y":"R",risk.x+36,risk.y+27,armed?red:amber);
    c.text(active?"Redline active":armed?"Redline on":"Redline",risk.x+(active||pending?17:65),
           risk.y+27,30,active||armed?red:ivory);
    if(!active) {
        const float x=risk.x+risk.width-69,y=risk.y+15;
        c.box(x,y,51,24,tint(hue,.23f));
        c.box(x+(armed?29:4),y+4,18,16,hue);
    }
    c.tag(active?compactRiskText(p.risk):armed?"+50% RENOWN UNTIL EXIT":"+50% RENOWN WITH RISK",
          risk.x+17,risk.y+56,active?21.f:19.f,active?ivory:armed?red:silver,.45f,0,risk.width-33);
    if(armed || active) {
        c.box(risk.x,risk.y+risk.height-3,risk.width,3,red);
        if(sweep<1.f)c.box(risk.x,risk.y+risk.height-3,risk.width*std::max(0.f,sweep),3,ivory);
    }
}

// Keep one icon and one short, genuinely useful condition per imprint.
// Inactive Redline has no bearing on the reward being installed.
void seal(const Canvas& c,const ImprintAtlas* atlas,Boon b,float x,float y,float size) {
    if(b>=Boon::Count)return;
    if(atlas && IsRenderTextureValid(atlas->sheet))atlas->stamp(c,ImprintAtlas::region(int(b)),x,y,size,WHITE);
    else emblem(c,b,x,y,size,prints[int(b)].pigment);
}
void warning(const Canvas& c,const ImprintAtlas* atlas,const Rectangle& r,int risk) {
    const float x=r.x+16,y=r.y+r.height-88;
    c.box(x,y,r.width-32,72,tint(red,.115f));
    symbol(c,downsides[risk],x+32,y+36,38,red,atlas);
    c.tag(capitals(riskName(risk)),x+64,y+21,21,red,1);
    c.text(risk==4?"Dodge your own dash blast":riskText(risk),x+64,y+49,26,ivory,0,0,false,r.width-111);
}
void film(const Canvas& c,const Rectangle& r,float cy,float radius,Color accent,bool hot) {
    const float cx=r.x+r.width*.5f;
    c.fadeV(r.x+4,r.y+4,r.width-8,(cy-r.y)*2,tint(accent,hot?.11f:.06f),tint(accent,0));
    const auto glow=c.xy(cx,cy);
    DrawCircleGradient(int(glow.x),int(glow.y),radius*c.s,tint(accent,hot?.44f:.27f),tint(accent,0));
    const Etch foil{c,cx,cy,radius/50};
    for(float a:{-67.f,113.f}) {
        foil.arc(tint(accent,hot?.52f:.31f),1.25f,50,50,47,a,a+106);
        foil.arc(tint(accent,.22f),1,50,50,51,a+60,a+94);
    }
    for(float sign:{-1.f,1.f}) {
        const auto x=cx+sign*(radius+19);
        c.diamond(x,cy,5,accent);
        const Color line=tint(accent,.38f),air=tint(accent,0);
        c.fadeH(x+(sign<0?-62:9),cy-1,53,1.6f,sign<0?air:line,sign<0?line:air);
    }
}

std::string installedCount(const Player& p) {
    return format("IMPRINTS   %d / %d",std::popcount(p.boons),imprintCapacity);
}

// Display the cumulative curve, including the district's active modifiers.
// Half units occur for Reclaim under Drought and on Rook's slam radius.
std::string amountFor(Boon b,const Player& p,int rank,bool secondary=false) {
    const int n=boonValue(b,rank);
    switch(b) {
        case Boon::Longwave:
            if(secondary)return format("+%g cm",n*.5);
            return format("+%d cm",n);
        case Boon::Brushfire:return format("%g m",n*.01);
        case Boon::GravityWell:return format("%d m",n);
        case Boon::Reclaim:return format("+%g",p.risk==2?n*.5:double(n));
        case Boon::Execute:return format("<%d%%",n);
        case Boon::Slipstream:case Boon::HeatSink:return format("-%d%%",n);
        case Boon::Adrenaline:return format("+%d%%",secondary?attackSpeedBonus(rank):n);
        case Boon::Aftershock:case Boon::Lifeline:case Boon::Echo:return format("%d%%",n);
        case Boon::LightningRod:case Boon::Carapace:case Boon::FluxShield:
        case Boon::Purge:case Boon::Slipguard:return format("+%d",n);
        case Boon::GhostBlade:case Boon::Detonator:case Boon::Slipmine:
        case Boon::Rivet:case Boon::Shrapnel:case Boon::Backlash:return std::to_string(n);
        case Boon::Count:return {};
        default:return format("+%d%%",n);
    }
}
std::string installedEffect(Boon b,const Player& p) {
    if(b>=Boon::Count)return {};
    const int rank=std::max(1,boonRank(p,b));
    const auto amount=amountFor(b,p,rank);
    if(b==Boon::Adrenaline)return amount+" move, "+amountFor(b,p,rank,true)+" attack";
    if(b==Boon::Longwave && p.diver==Diver::Rook)
        return amount+" sweep, "+amountFor(b,p,rank,true)+" slam";
    if(b==Boon::LightningRod && rank==1)return amount+" Chain target";
    return amount+" "+prints[int(b)].metric;
}
} // namespace imprint

// Keep linked imprints together on the result strip, in the order used by the gallery.
struct FinishingRack {
    std::array<Boon,imprintCapacity> cards{};
    int count{},links{};
    explicit FinishingRack(std::uint32_t mask) {
        for(auto& link:imprintPairs) {
            if(!link.active(mask) || count+2>int(cards.size()))continue;
            cards[count++]=link.effect;
            cards[count++]=link.partner;
            ++links;
        }
        for(int i=0;i<boonCount && count<int(cards.size());++i)
            if((mask&(1u<<i)) && !linked(mask,Boon(i)))cards[count++]=Boon(i);
    }
};

namespace imprint {
// Pairs occupy adjacent cells and share a mint baseline. A dark rank plate
// keeps the number legible even over the brightest foil or at small scales.
void rackGrid(const Canvas& c,const ImprintAtlas& atlas,const Player& p,Rectangle bounds,int columns=10) {
    const FinishingRack rack(p.boons);
    if(!rack.count || columns<=0)return;
    const int rows=(rack.count+columns-1)/columns;
    const float dx=bounds.width/columns,dy=std::min(dx,bounds.height/rows);
    const float size=std::min(dx-5,dy-4);
    for(int i=0;i<rack.count;++i) {
        const auto b=rack.cards[i];
        const bool paired=i<2*rack.links;
        const float x=bounds.x+(i%columns)*dx,y=bounds.y+(i/columns)*dy;
        c.box(x,y,dx-4,dy-4,tint(paired?mint:silver,paired?.11f:.07f));
        seal(c,&atlas,b,x+dx*.41f,y+dy*.41f,size*.88f);
        c.box(x+dx-21,y+dy-23,17,19,coal);
        c.tag(std::to_string(boonRank(p,b)),x+dx-12.5f,y+dy-13,21,boonMaxed(p,b)?gold:ivory,0,.5f);
        if(paired)c.box(x,y+dy-3,dx-(i%2?5:0),2,mint);
    }
}
} // namespace imprint
#include "deal_ui.inl"

bool imprintRedraw(const Canvas& c,const UiFrame& f,const Controls& k) {
    const auto* p=player(f);
    return p && !p->redrawn && (IsKeyPressed(KEY_F) || k.x ||
        (k.click && CheckCollisionPointRec(c.mouse(),HandLayout(c).redraw())));
}
bool imprintToggle(const Canvas& c,const UiFrame& f,const Controls& k) {
    const auto* p=player(f);
    return p && p->risk<0 && (IsKeyPressed(KEY_R) || k.y ||
        (k.click && CheckCollisionPointRec(c.mouse(),HandLayout(c).risk())));
}

namespace imprint {
void link(const Canvas& c,const Player& p,int index,const ImprintAtlas& atlas) {
    const auto selected=p.choices[index];
    const auto* pair=pairFor(selected);
    if(!pair)return;
    const Boon other=pair->other(selected);
    const bool ready=has(p,other);
    const auto label=std::string(linked(p.boons,selected)?"Linked with ":ready?"Link with ":"Pairs with ")+boonName(other);
    const Color tone=ready?mint:silver;
    const float width=c.measure(label,26)+c.measure(pair->benefit,26)+92;
    const float x=(c.w-width)*.5f,y=HandLayout(c).y+618;
    seal(c,&atlas,other,x+21,y,42);
    c.text(label,x+53,y,26,tone);
    const float bar=x+72+c.measure(label,26);
    c.line(bar,y-12,bar,y+12,1.5f,tint(silver,.39f));
    c.text(pair->benefit,bar+20,y,26,ready?ivory:silver);
}
void countdown(const Canvas& c,const UiFrame& f,bool overlay) {
    if(!f.multiplayer || humanCount(f.world)<2)return;
    const int seconds=(int(f.world.grid.choiceTicks)+59)/60;
    const auto h=HandLayout(c);
    const auto x=h.x+(overlay?1290:718);
    const auto color=seconds<=5?red:amber;
    c.tag(format("CARD 1 IN %d s",seconds),x,h.y+55,23,color,.6f,1);
}
void detailsButton(const Canvas& c,bool pad,bool back) {
    const auto r=HandLayout(c).details();
    const bool hover=!pad && CheckCollisionPointRec(c.mouse(),r);
    c.shard(r.x,r.y,r.width,r.height,17,tint(silver,hover?.18f:.07f));
    c.key(back?(pad?"B":"ESC"):(pad?"VIEW":"I"),r.x+40,r.y+36,hover?ivory:amber);
    c.text(back?"Back":"Run details",r.x+80,r.y+36,27,hover?ivory:silver);
}
void details(const Canvas& c,const UiFrame& f,const Player& p,const ImprintAtlas& atlas) {
    const HandLayout h(c);
    const float x=h.x,y=h.y;
    const auto& stats=profileFor(f);
    c.tag(format("DISTRICT %02u    /    SECTOR %02d",unsigned(f.world.depth),roomOf(f.world)+1),x,y+54,22,amber,2);
    c.text("Run details",x,y+107,56,ivory);
    c.tag(capitals(diverName(p.diver))+"    /    "+capitals(kitFor(p.diver,p.alternate).name),x+1290,y+108,24,kit(p.diver).accent,.7f,1);
    c.line(x,y+149,x+1290,y+149,1,tint(silver,.28f));
    const FinishingRack rack(p.boons);
    const bool dense=rack.count>12;
    const float pitch=dense?303.f:335.f;
    // Even column breaks keep each link and its marker in the same column.
    const int rows=dense?10:rack.count>8?6:4;
    const float stride=dense?39.f:rows==6?63.f:75.f;
    c.tag(installedCount(p),x,y+185,22,amber,1);
    c.tag(format("%d LINK%s",rack.links,rack.links==1?"":"S"),x+268,y+185,21,mint,.5f);
    c.tag("MAX",x+(dense?3:2)*pitch-166,y+185,20,gold,.5f,1);
    c.tag("RANK / CAP",x+(dense?3:2)*pitch-21,y+185,20,silver,.5f,1);
    if(!p.boons)c.text("Choose your first imprint to start a build.",x,y+267,27,silver);
    for(int i=0;i<rack.count;++i) {
        const auto b=rack.cards[i];
        const bool paired=i<rack.links*2;
        const float u=x+(i/rows)*pitch,v=y+(dense?229:245)+stride*(i%rows);
        const float inset=dense?42.f:54.f;
        seal(c,&atlas,b,u+inset*.42f,v,dense?34.f:44.f);
        if(paired && i%2==0)c.box(u-6,v-10,2,stride+20,mint);
        c.text(boonName(b),u+inset,v-(dense?9:13),dense?22.f:27.f,paired?mint:ivory,.1f,0,false,pitch-inset-78);
        c.tag(format("%d/%d",boonRank(p,b),boonCap(b)),u+pitch-22,v-(dense?9:13),21,
              boonMaxed(p,b)?gold:silver,.2f,1);
        c.text(installedEffect(b,p),u+inset,v+(dense?10:15),dense?19.f:22.f,silver,0,0,false,pitch-inset-22);
    }
    const float body=x+(dense?934:690),width=x+1290-body;
    c.tag("WEAPON MOD",body,y+185,22,dealUi::ice,1.1f);
    c.text(p.fused?dealUi::bothMods(p):modSpec(p.mutation).name,body,y+231,36,ivory,0,0,false,width);
    c.paragraph(p.fused?"Both effects are active.":modSpec(p.mutation).hint,body,y+269,width,24,silver);
    c.text(format("%d scrap     /     Reactor %d  -  %s",int(p.scrap),int(p.reactor),reactorName(p.reactor)),
           body,y+345,26,ivory,0,0,false,width);
    c.text(p.reactor?"Every fourth kill   /   2.5 s cooldown":"Win a street job or spend 3 scrap.",
           body,y+381,22,dealUi::ice,.1f,0,false,width);
    if(p.reactor)c.text(reactorEffect(p.reactor),body,y+410,22,silver,0,0,false,width);
    c.tag("RENOWN",body,y+449,22,amber,1);
    const bool boss=roomOf(f.world)+1==RoomCount-1;
    const auto base=sectorReward(f.world.depth,boss,-1,f.world.difficulty);
    const auto boosted=sectorReward(f.world.depth,boss,0,f.world.difficulty);
    c.text(format("%s    %u base    /    %u with Redline",boss?"Boss":"Next sector",base,boosted),
           body,y+486,27,ivory,0,0,false,width);
    if(f.career && !f.simulated)
        c.text("Rank "+std::to_string(stats.rank(p.diver))+"    /    "+std::to_string(p.renown)+" this run",
               body,y+519,25,silver,0,0,false,width);
    c.tag(format("%d / %d RANKS",boonTotal(p),totalBoonRanks),body,y+557,21,amber,.5f);
    c.text("Imprints carry across districts.",body,y+579,24,silver,0,0,false,width);
    c.tag("NEXT ROUTE",x,y+628,22,gridUi::jade,1.2f);
    gridUi::preview(c,f.world,x,y+655);
}
void footer(const Canvas& c,const UiFrame& f,const Player& p,bool pad,bool armed,bool pending,int choice,int deal) {
    const HandLayout h(c);
    const auto r=h.confirm();
    c.line(h.x,h.y+764,h.x+1290,h.y+764,1,tint(silver,.24f));
    if(pending){
        c.text("Waiting for new imprints...",c.w*.5f,h.y+816,29,silver,0,.5f);
        return;
    }
    detailsButton(c,pad,false);
    const bool buying=deal && dealUi::offer(f.world,p)==dealUi::Offer::Market && dealUi::available(p,dealUi::Offer::Market,deal);
    const bool coop=f.multiplayer && humanCount(f.world)>1;
    const auto b=p.choices[choice];
    const bool salvage=boonMaxed(p,b);
    const float x=h.x+289,cy=h.y+816;
    if(coop) {
        c.text("Auto-pick skips purchases and new risks.",x,cy,24,silver,0,0,false,507);
    } else if(buying) {
        const auto after=deal==3?format("Pay with life and keep %d scrap",int(p.scrap)):
            format("%d scrap left after purchase",int(p.scrap)-tradeSpec(deal).cost);
        c.text(after,x,cy,26,dealUi::pigment(deal),.1f,0,false,500);
    } else if(armed) {
        c.text(pad?"D-pad to compare risks":"1 / 2 / 3 to compare risks",x,cy,26,silver);
    } else {
        c.tag(pad?"D-PAD   SELECT":"1 / 2 / 3   OR CLICK TO CHOOSE",x,cy,21,silver,.7f,0,507);
    }
    const bool hover=!pad && CheckCollisionPointRec(c.mouse(),r);
    c.shard(r.x,r.y,r.width,r.height,20,hover?ivory:armed?red:amber);
    c.key(pad?"A":"ENTER",r.x+61,cy,ivory);
    const auto verb=salvage?"Salvage ":has(p,b)?"Upgrade ":"Install ";
    const auto caption=armed?std::string(buying?"Buy and accept risk":"Accept risk"):
        buying?std::string(salvage?"Buy and salvage":has(p,b)?"Buy and upgrade":"Buy and install"):
        std::string(verb)+boonName(b);
    c.text(caption,r.x+118,cy,32,ink,.1f,0,false,r.width-153);
}
} // namespace imprint

void imprintScreen(const Canvas& c,const UiFrame& f,bool pad,bool armed,const ImprintAtlas& atlas,
                   int focus,float sweep,bool pending,int deal,dealUi::Extras extras) {
    const auto* p=player(f);
    if(!p)return;
    const HandLayout h(c);
    const bool overlay=extras.page!=dealUi::Page::Cards;
    c.box(0,0,c.w,c.h,tint(ink,overlay?.94f:.82f));
    c.fadeV(0,0,c.w,h.y+252,tint(ink,.62f),tint(ink,0));
    c.fadeV(0,h.y+498,c.w,c.h-h.y-498,tint(ink,0),tint(ink,.92f));
    if(overlay) {
        if(extras.page==dealUi::Page::Market)dealUi::market(c,*p,pad,deal,extras.cursor);
        else imprint::details(c,f,*p,atlas);
        imprint::detailsButton(c,pad,true);
    } else {
        const auto title=format("DISTRICT %02u    /    SECTOR %02d CLEARED",unsigned(f.world.depth),roomOf(f.world)+1);
        c.tag(title,h.x,h.y+54,22,amber,1.2f);
        c.text("Choose an imprint",h.x,h.y+107,57,ivory);
        imprint::actions(c,*p,pad,armed,pending,sweep);
        if(!pending)imprint::link(c,*p,focus,atlas);
        dealUi::draw(c,f.world,*p,pad,pending,deal);
        imprint::footer(c,f,*p,pad,armed,pending,focus,deal);
    }
    imprint::countdown(c,f,overlay);
}

void boonChoice(const Canvas& c,const UiFrame& f,const Row& row,bool hot,bool redline,
                const ImprintAtlas& atlas,float lift,bool pending) {
    const auto* p=player(f);
    const int index=choiceOf(row.id);
    if(!p || index<0 || index>2)return;
    const auto b=p->choices[index];
    if(b>=Boon::Count)return;
    const auto& info=imprint::prints[int(b)];
    const Color family=info.pigment;
    const bool armed=redline && p->risk<0;
    const auto* pair=pairFor(b);
    const bool ready=!pending && pair && has(*p,pair->other(b));
    const int rank=boonRank(*p,b),cap=boonCap(b);
    const bool salvage=boonMaxed(*p,b);
    const int next=std::min(rank+1,cap);
    const auto r=row.r;
    const float x=r.x,y=r.y,w=r.width,h=r.height,cx=x+w*.5f;
    const auto edge=hot?(armed?imprint::red:amber):imprint::between(imprint::coal,silver,.24f);
    const float border=hot?3.5f:1.5f;
    c.box(x,y,w,h,edge);
    c.box(x+border,y+border,w-2*border,h-2*border,imprint::coal);
    const float cy=y+(armed?84:108);
    const float radius=(armed?67:85)+lift*4;
    imprint::film(c,r,cy,radius,family,hot);
    imprint::seal(c,&atlas,b,cx,cy,radius*1.69f);
    // Device independent numbering also identifies the safe timeout pick.
    c.tag(format("%d",index+1),x+31,y+34,28,hot?edge:silver,0,.5f);
    if(hot)c.box(x+19,y+53,24,3,edge);
    const float right=x+w-19;
    c.tag(format(salvage?"MAX %d/%d":rank?"NEXT %d/%d":"RANK %d/%d",next,cap),right,y+31,21,
          salvage?imprint::gold:ivory,.3f,1,111);
    for(int i=0;i<cap;++i) {
        const float left=right-19*(cap-i);
        const auto tone=i<rank?family:i==rank?ivory:imprint::between(imprint::coal,silver,.25f);
        c.shard(left,y+48,17,5,3,tone);
    }
    if(ready)c.tag(rank?"LINKED":"LINK READY",x+19,y+72,19,imprint::mint,.3f,0,99);
    c.text(boonName(b),cx,y+(armed?167:219),armed?38.f:43.f,ivory,.1f,.5f,false,w-36);

    const bool piston=b==Boon::Longwave && p->diver==Diver::Rook;
    const bool speed=b==Boon::Adrenaline;
    const float sy=y+(armed?212:273);
    // Draw the arrow in geometry so the bundled ASCII fonts never substitute
    // a missing glyph. Current and next use identical units on every card.
    auto value=[&](float center,float width,float size,bool second) {
        const auto amount=imprint::amountFor(b,*p,next,second);
        if(!rank) {
            c.text(amount,center,sy,size,family,0,.5f,false,width);
            return;
        }
        const auto current=imprint::amountFor(b,*p,rank,second);
        const float left=c.measure(current,size*.8f),rightWidth=c.measure(amount,size);
        const float scale=std::min(1.f,(width-40)/(left+rightWidth));
        const float arrow=center+(left-rightWidth)*scale*.5f;
        c.text(current,arrow-20,sy,size*.8f*scale,silver,0,1);
        c.line(arrow-11,sy,arrow+9,sy,2.5f,ivory);
        c.line(arrow+2,sy-7,arrow+10,sy+1,2.5f,ivory);
        c.line(arrow+2,sy+7,arrow+10,sy-1,2.5f,ivory);
        c.text(amount,arrow+20,sy,size*scale,family);
    };
    if(salvage) {
        imprint::symbol(c,StatGlyph::Renown,cx-119,sy,36,imprint::gold,&atlas);
        c.text(format("+%u Renown",salvageReward),cx+20,sy,42,imprint::gold,0,.5f);
        c.tag("SALVAGE",cx,sy+37,22,ivory,1.4f,.5f);
        c.text("At max rank. Keep this imprint.",cx,sy+(armed?70:81),25,silver,0,.5f,false,w-38);
    }else if(speed || piston) {
        for(int i=0;i<2;++i) {
            const auto stat=i?(piston?"Slam radius":"Attack speed"):(piston?"Sweep reach":info.metric);
            const float col=cx+(i?97:-97);
            value(col,184,39,i!=0);
            c.text(stat,col,sy+43,26,ivory,.1f,.5f,false,180);
        }
        c.line(cx,sy-14,cx,sy+51,1.5f,tint(silver,.28f));
    }else {
        value(cx,w-48,armed?41.f:47.f,false);
        const char* metric=b==Boon::LightningRod && next==1?"Chain target":info.metric;
        c.text(metric,cx,sy+(armed?37:43),armed?27.f:30.f,ivory,.1f,.5f,false,w-40);
        std::string detail=info.detail;
        if(b==Boon::HeatSink || b==Boon::Slipstream) {
            Player upgraded=*p;
            upgraded.boons|=1u<<unsigned(b);
            upgraded.bonusRanks[unsigned(b)]=std::uint8_t(next-1);
            const auto cooldown=b==Boon::Slipstream?dashCooldown:powerCooldown;
            detail=format("%.2f s to %.2f s",cooldown(*p),cooldown(upgraded));
        }else if(b==Boon::Reclaim && p->risk==2)detail="Drought active. Once per second.";
        else if(b==Boon::Aftershock && p->diver==Diver::Sable && p->alternate)
            detail="Based on the rail finisher.";
        c.text(detail,cx,sy+(armed?72:85),25,silver,0,.5f,false,w-36);
    }
    if(armed)imprint::warning(c,&atlas,r,cardRisk(p->choices,index));
    if(hot) {
        c.box(cx-30,y+h-5,60,5,edge);
        DrawTriangle(c.xy(cx-9,y+h-3),c.xy(cx+9,y+h-3),c.xy(cx,y+h-13),edge);
    }
    if(pending)c.box(x,y,w,h,tint(ink,.63f));
}

// Leave the lower-left life and energy bars unobstructed. The largest rack
// fits in fifteen rows even with Blood Pact on a 900-unit canvas.
void installedImprints(const Canvas& c,const UiFrame& f,const ImprintAtlas& atlas) {
    const auto* p=player(f);
    if(!p)return;
    const float x=47;
    dealUi::survey(c,*p,x,c.mid-189);
    const FinishingRack rack(p->boons);
    if(!rack.count)return;
    const bool dense=rack.count>9;
    // Short builds have room for the actual link bonus beneath each pair.
    const int rows=dense?(rack.count+1)/2:rack.count-rack.links;
    const float bonusHeight=dense?0.f:25.f;
    const float top=c.mid-(p->pact?113:143);
    const float dy=std::min(dense?39.f:43.f,(c.h-197-top-bonusHeight*rack.links)/rows);
    const float width=dense?734.f:668.f;
    const float height=44+dy*rows+bonusHeight*rack.links;
    c.box(0,top,width+x,height,tint(ink,.91f));
    c.fadeH(width+x,top,110,height,tint(ink,.91f),tint(ink,0));
    c.tag(imprint::installedCount(*p),x,top+20,21,amber,.6f);
    c.tag(format("%d LINK%s",rack.links,rack.links==1?"":"S"),x+241,top+20,20,imprint::mint,.5f);
    c.tag("MAX",x+width-157,top+20,19,imprint::gold,.5f,1);
    c.tag("RANK / CAP",x+width-12,top+20,19,silver,.5f,1);
    for(int i=0;i<rack.count;++i) {
        const auto b=rack.cards[i];
        const bool paired=i<2*rack.links;
        const bool split=dense || paired;
        const float step=split?width*.5f:width;
        const int row=split?i/2:i-rack.links;
        const float u=x+(split?i%2:0)*step;
        const float v=top+40+(row+.5f)*dy+std::min(row,rack.links)*bonusHeight;
        if(paired && i%2==0) {
            c.box(x-6,v-dy*.5f,width,dy+bonusHeight-2,tint(imprint::mint,.055f));
            if(!dense)c.text(pairFor(b)->benefit,x+39,v+31,22,ivory,0,0,false,width-60);
        }
        imprint::seal(c,&atlas,b,u+16,v,std::min(35.f,dy));
        c.text(boonName(b),u+39,v,split?22.f:24.f,paired?imprint::mint:ivory,.1f,0,false,split?step-212:177);
        c.tag(format("%d/%d",boonRank(*p,b),boonCap(b)),u+step-12,v,21,
              boonMaxed(*p,b)?imprint::gold:silver,.2f,1);
        if(split) {
            const auto& info=imprint::prints[int(b)];
            imprint::symbol(c,info.stat,u+step-151,v,19,info.pigment,&atlas);
            c.text(imprint::amountFor(b,*p,boonRank(*p,b)),u+step-62,v,22,ivory,0,1,false,74);
        }
        else c.text(imprint::installedEffect(b,*p),u+227,v,22,silver,0,0,false,step-304);
    }
}
