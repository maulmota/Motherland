#include "ui.hpp"
#include "internet_invite.hpp"
#include "preview.hpp"
#include "career.hpp"
#include "expedition_records.hpp"
#include "expedition.hpp"
#include "run_clock.hpp"
#include "modifiers.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <initializer_list>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>

namespace ml {
namespace {

constexpr Color ink{5,10,15,255}, ivory{247,243,225,255}, amber{255,188,59,255};
constexpr Color orange{255,109,47,255}, silver{185,200,204,255}, dim{136,151,157,255};
constexpr Color life{255,78,68,255}, aqua{87,247,229,255}, violet{218,141,255,255};
constexpr Color elemColor[]{aqua, orange, violet};
constexpr const char* elemName[]{"ARC", "FIRE", "CORRUPTION"};

// Match the renderer's three partner coats, skipping only the local slot.
// Vacant slots keep their place so an existing teammate never changes color.
constexpr Color diverMark(int local,int slot) {
    constexpr Color coats[]{{64,194,250,255},{255,103,156,255},{183,237,85,255}};
    static_assert(std::size(coats)==MaxPlayers-1);
    if(local==slot || local<0 || local>=MaxPlayers || slot<0 || slot>=MaxPlayers) return ivory;
    return coats[slot-(slot>local)];
}

Color tint(Color c, float alpha) {
    c.a = static_cast<unsigned char>(255.0f*std::clamp(alpha,0.0f,1.0f));
    return c;
}
float fraction(float x, float total) { return total > 0 ? std::clamp(x/total,0.0f,1.0f) : 0; }
float pulse(float rate = 3) { return .5f + .5f*std::sin(static_cast<float>(GetTime())*rate); }
template<typename... T>
std::string format(const char* fmt, T... args) {
    char text[256]{};
    std::snprintf(text,sizeof(text),fmt,args...);
    return text;
}
std::string openingRange(std::uint32_t depth,Difficulty tier,int players,int bots,int bonus=0) {
    const int base=baseWave(depth,tier)+bonus;
    const int low=partyWave(base,tier,players,bots);
    const int high=partyWave(base+waveSpread,tier,players,bots);
    return low==high ? std::to_string(low) : format("%d-%d",low,high);
}
std::string clockTime(uint32_t ticks) {
    auto t = ticks/60;
    return format("%02u:%02u",t/60,t%60);
}
const Player* player(const UiFrame& f) {
    return f.localSlot>=0 && f.localSlot<MaxPlayers ? &f.world.players[f.localSlot] : nullptr;
}
int roomOf(const State& state) { return std::clamp(state.room,0,RoomCount-1); }
int roster(const State& state) {
    return static_cast<int>(std::count_if(state.players.begin(),state.players.end(),[](const Player& p){ return p.active; }));
}
bool aiSeat(const State& s,int i) {
    return unsigned(i)<MaxPlayers && s.players[i].active && (s.bots&(1u<<i));
}
int aiCount(const State& s) {
    int n=0;
    for(int i=0;i<MaxPlayers;++i)if(aiSeat(s,i))++n;
    return n;
}
// The connection and vote counts follow human seats. The health list and
// expedition records still include the entire active fighting party.
int humanCount(const State& s) { return roster(s)-aiCount(s); }
bool aiRescuer(const State& s) {
    for(int i=0;i<MaxPlayers;++i)if(aiSeat(s,i) && s.players[i].hp>0 && s.players[i].action!=Action::Down)return true;
    return false;
}
bool showAllyBar(const State& s,int i) {
    const auto& p=s.players[i];
    return !aiSeat(s,i) || p.hp<=0 || p.hp<p.maxHp;
}
std::string seatLabel(int i,bool ai) { return format(ai?"AI%d":"P%d",i+1); }
bool has(const Player& p, Boon b) { return (p.boons & (1u<<static_cast<int>(b))) != 0; }

// The wordmark, equipment and imprints are drawn once into a supersampled
// white mask. The scene behind the ink, including the counters, stays live.
enum class Mark {
    Seal, Strike, Host, Join, Exit, Seed, Play, Again, Home, Edit, Paste,
    Arc, Fire, Corrupt, Dash, Power, Heart, Cache, Aim, Check, Cross,
    Hammer, Carbine, Rupture, Lance,
    Teeth, Longwave, Aftershock, LightningRod, Brushfire, BloodRoot,
    Carapace, Slipstream, HeatSink, HighVoltage, GhostBlade, OpenCircuit,
    Reclaim, Counterpulse, Adrenaline, Orrery, Starfall, Frost, Gravity, Prism, Count
};
static_assert(static_cast<int>(Mark::Orrery)<=40); // 10 x 4 atlas below the wordmark.
// The menu and every in-run prompt use the same vocabulary. Numbers and
// weapon names come directly from the simulation's diver definitions.
struct Kit {
    Mark weapon,cast;
    const char *attack,*power,*resource;
    const char *style,*tactic;
    Color accent;
};
constexpr Kit kit(Diver diver) {
    switch(diver) {
        case Diver::Mote:
            return {Mark::Orrery,Mark::Starfall,"BOLT","STARFALL","STARLIGHT",
                "Freeze, pull or split your bolts.",
                "Build three stars on hit, then spend them on Starfall.",aqua};
        case Diver::Rook:
            return {Mark::Hammer,Mark::Rupture,"SMASH","RUPTURE","PRESSURE",
                "Sweep the crowd, then slam the ground.",
                "Land strikes to build pressure. Spend it to widen the rupture.",orange};
        case Diver::Sable:
            return {Mark::Carbine,Mark::Lance,"SHOOT","LANCE","CHARGE",
                "Strafe while firing. Every third shot pierces.",
                "Charge the rail with hits, then line up a piercing lance.",violet};
        default:
            return {Mark::Strike,Mark::Power,"STRIKE","POWER","",
                "Cut through a pack with a three-hit combo.",
                "Hit with all three elements in one combo to trigger a burst.",aqua};
    }
}
std::string capitals(std::string_view text) {
    std::string out(text);
    for(auto& c:out) if(c>='a' && c<='z') c-='a'-'A';
    return out;
}
Diver localDiver(const UiFrame& f) {
    if(auto p=player(f)) return p->diver;
    return Diver::Vesper;
}

struct Pen {
    float x,y,k;
    float slope{};
    Vector2 at(float u,float v) const { return {x+k*(u-v*slope),y+k*v}; }
    void tri(float ax,float ay,float bx,float by,float cx,float cy) const {
        auto a=at(ax,ay), b=at(bx,by), c=at(cx,cy);
        if((bx-ax)*(cy-ay)>(by-ay)*(cx-ax)) std::swap(b,c);
        DrawTriangle(a,b,c,WHITE);
    }
    void quad(float ax,float ay,float bx,float by,float cx,float cy,float dx,float dy) const {
        tri(ax,ay,bx,by,cx,cy);
        tri(ax,ay,cx,cy,dx,dy);
    }
    void rect(float x1,float y1,float x2,float y2) const { quad(x1,y1,x2,y1,x2,y2,x1,y2); }
    void diamond(float u,float v,float w,float h) const { quad(u-w,v,u,v-h,u+w,v,u,v+h); }
    void line(float ax,float ay,float bx,float by,float w=7) const {
        DrawLineEx(at(ax,ay),at(bx,by),w*k,WHITE);
    }
    void path(std::initializer_list<Vector2> points,float w=7) const {
        auto a=points.begin();
        for(auto b=a+1;b!=points.end();++a,++b) {
            line(a->x,a->y,b->x,b->y,w);
            if (a!=points.begin()) DrawCircleV(at(a->x,a->y),k*w*.5f,WHITE);
        }
    }
    void arc(float u,float v,float r,float first=0,float last=360,float w=8) const {
        DrawRing(at(u,v),(r-w*.5f)*k,(r+w*.5f)*k,first,last,48,WHITE);
    }
};

// Custom cut-steel capitals. All contours use a 100 unit cap height.
void wordmark() {
    Pen p{26,12,1.96f,.07f};
    auto next=[&](float w){ p.x+=(w+8)*p.k; };
    // M
    p.rect(0,0,24,100); p.rect(86,0,110,100);
    p.quad(16,0,31,0,60,44,55,73); p.quad(79,0,94,0,55,73,48,49);
    next(110);
    // O
    p.quad(0,17,17,0,29,21,25,25); p.quad(17,0,79,0,67,21,29,21);
    p.quad(79,0,96,17,71,25,67,21); p.quad(96,17,96,83,71,75,71,25);
    p.quad(96,83,79,100,67,79,71,75); p.quad(79,100,17,100,29,79,67,79);
    p.quad(17,100,0,83,25,75,29,79); p.quad(0,83,0,17,25,25,25,75);
    next(96);
    // T
    p.quad(0,0,94,0,94,23,0,23); p.quad(34,18,60,18,60,91,34,100);
    next(94);
    // H
    p.rect(0,0,25,100); p.rect(68,0,93,100); p.rect(23,38,69,60);
    next(93);
    // E
    p.rect(0,0,25,100); p.quad(22,0,87,0,76,21,22,21);
    p.rect(22,39,72,59); p.quad(22,79,82,79,82,100,22,100);
    next(82);
    // R
    p.rect(0,0,25,100); p.rect(21,0,75,21);
    p.quad(66,0,75,0,93,18,68,25); p.rect(68,17,93,48);
    p.quad(93,48,76,65,22,65,22,45); p.quad(45,62,74,60,97,100,67,100);
    next(96);
    // L
    p.rect(0,0,25,100); p.quad(22,78,78,78,70,100,22,100);
    next(72);
    // A
    p.quad(0,100,36,0,60,0,26,100); p.quad(47,0,69,0,105,100,78,100);
    p.quad(24,64,77,64,82,84,19,84);
    next(105);
    // N
    p.rect(0,0,24,100); p.rect(73,0,97,100);
    p.quad(16,0,28,0,85,70,82,100); p.tri(16,0,82,100,69,100);
    next(97);
    // D
    p.rect(0,0,25,100); p.rect(20,0,73,21); p.rect(20,79,73,100);
    p.quad(64,0,73,0,97,24,72,30); p.rect(72,23,97,77);
    p.quad(72,70,97,76,73,100,64,100);
}

namespace kitArt { void weapon(Pen,Diver,bool); void starfall(Pen); }
void mark(Pen p, Mark id) {
    auto bolt=[&] {
        p.quad(53,4,82,4,54,41,20,52);
        p.quad(20,52,53,38,82,38,78,47);
        p.quad(43,42,78,47,25,97,43,53);
    };
    auto blade=[&] {
        p.quad(30,56,73,13,94,6,45,64);
        p.tri(94,6,85,31,45,64);
        p.line(14,46,54,86,9); p.line(36,65,11,90,11);
    };
    auto plus=[&] {p.rect(43,25,57,75); p.rect(25,43,75,57);};
    auto down=[&](float a) {p.path({{14,a},{50,a+21},{86,a}},10);};
    auto hex=[&](float w) { p.path({{50,6},{88,28},{88,72},{50,94},{12,72},{12,28},{50,6}},w); };
    switch(id) {
        case Mark::Orrery: kitArt::weapon(p,Diver::Mote,false); break;
        case Mark::Starfall: kitArt::starfall(p); break;
        case Mark::Frost:
            for(int i=0;i<6;++i) {
                const float a=i*1.04719755f,dx=std::sin(a),dy=std::cos(a);
                p.line(50,50,50+dx*46,50+dy*46,8);
                for(int k:{-1,1})p.line(50+dx*24,50+dy*24,50+dx*34+dy*13*k,50+dy*34-dx*13*k,6);
            }
            break;
        case Mark::Gravity:
            p.arc(50,50,15,0,360,19);
            p.arc(50,50,39,34,163,9);p.arc(50,50,39,214,343,9);
            p.tri(5,42,8,71,28,53);p.tri(95,58,92,29,72,47);break;
        case Mark::Prism:
            p.path({{15,78},{50,13},{85,78},{15,78}},8);
            p.line(2,34,43,53,8);p.line(43,53,87,20,6);
            p.line(43,53,97,49,6);p.line(43,53,96,84,6);break;
        case Mark::Seal:
            p.arc(50,45,38,154,386,8); p.diamond(50,20,5,9);
            p.quad(3,75,33,28,43,43,21,75); p.quad(97,75,67,28,57,43,79,75);
            p.tri(29,75,50,41,71,75); p.quad(24,82,76,82,66,91,34,91);
            break;
        case Mark::Strike: blade(); break;
        case Mark::Hammer:
            p.line(14,86,58,42,12); p.line(8,78,22,92,8);
            p.quad(32,22,48,6,94,52,78,68); p.line(24,28,72,76,10);
            p.line(52,4,68,20,7); p.line(27,46,47,66,7); break;
        case Mark::Carbine:
            p.quad(5,71,13,63,31,81,23,89); p.line(17,76,35,58,13);
            p.quad(22,53,61,14,79,32,40,71); p.line(66,29,88,7,8);
            p.line(78,15,88,25,7); p.line(19,42,44,17,8);
            p.line(29,65,43,88,10); p.line(54,50,72,66,13); break;
        case Mark::Rupture:
            p.quad(36,6,64,6,61,35,50,51); p.tri(36,6,50,51,39,35);
            p.path({{9,37},{26,59},{7,67},{33,76}},8);
            p.path({{91,37},{74,59},{93,67},{67,76}},8);
            p.path({{52,54},{42,71},{57,71},{47,93}},8); break;
        case Mark::Lance:
            p.line(10,90,84,16,10); p.tri(56,19,95,5,81,44);
            p.line(12,68,44,36,6); p.line(32,88,64,56,6);
            p.arc(46,54,31,0,50,6); p.arc(46,54,31,180,230,6); break;
        case Mark::Host:
            p.diamond(50,52,10,11);
            for(int k=0;k<2;++k) { p.arc(50,52,24.f+18*k,131,229); p.arc(50,52,24.f+18*k,-49,49); }
            break;
        case Mark::Join:
            p.path({{42,13},{77,13},{87,23},{87,87},{42,87}},9);
            p.line(7,50,63,50,9); p.path({{38,26},{62,50},{38,74}},9);
            break;
        case Mark::Exit: p.arc(50,53,38,-59,239,10); p.rect(44,4,56,54); break;
        case Mark::Seed:
            hex(8); p.diamond(50,50,12,14); p.diamond(31,32,6,7); p.diamond(69,68,6,7); break;
        case Mark::Play: p.tri(23,8,89,50,23,92); break;
        case Mark::Again: p.arc(50,52,37,-134,178,10); p.tri(8,8,8,41,41,41); break;
        case Mark::Home: p.path({{5,46},{50,10},{95,46}},10); p.path({{19,39},{19,85},{81,85},{81,39}},9); p.rect(42,54,58,85); break;
        case Mark::Edit: p.quad(14,68,68,14,86,32,32,86); p.tri(7,93,11,73,27,89); p.line(76,7,93,24,9); break;
        case Mark::Paste:
            p.path({{27,19},{15,19},{15,91},{85,91},{85,19},{73,19}},8);
            p.rect(33,7,67,26); p.line(50,36,50,73,8); p.path({{31,55},{50,74},{69,55}},8); break;
        case Mark::Arc: bolt(); break;
        case Mark::Fire:
            p.quad(48,4,72,36,33,83,16,53); p.tri(48,4,16,53,45,41); p.tri(17,54,37,68,43,95);
            p.quad(59,93,72,36,87,60,81,79); p.tri(42,64,60,48,54,81); break;
        case Mark::Corrupt:
            p.diamond(50,43,10,24); p.path({{8,14},{29,30},{29,55},{50,83},{71,55},{71,30},{92,14}},9);
            p.path({{7,43},{10,65},{33,87}},7); p.path({{93,43},{90,65},{67,87}},7); break;
        case Mark::Dash:
            for(float x:{5.f,42.f}) {p.quad(x,15,x+18,15,x+48,50,x+30,50); p.quad(x+30,50,x+48,50,x+18,85,x,85);} break;
        case Mark::Power:
            p.diamond(50,50,16,23);
            for(int i=0;i<4;i++) p.arc(50,50,38,9.f+90*i,81.f+90*i,8); break;
        case Mark::Heart: p.rect(17,40,83,60); p.rect(40,17,60,83); break;
        case Mark::Cache: hex(8); p.path({{12,28},{50,51},{88,28}},8); p.line(50,51,50,94,8); break;
        case Mark::Aim: p.diamond(50,50,12,14); p.arc(50,50,33,0,360,7); p.line(50,3,50,26); p.line(50,74,50,97); break;
        case Mark::Check: p.path({{6,49},{37,79},{94,19}},13); break;
        case Mark::Cross: p.line(18,18,82,82,12); p.line(82,18,18,82,12); break;
        case Mark::Teeth:
            for(float y:{10.f,35.f,60.f}) p.tri(11,y,86,y+1,60,y+26); break;
        case Mark::Longwave:
            blade(); p.line(8,32,32,8); p.line(48,93,92,49); break;
        case Mark::Aftershock: p.diamond(50,32,12,25); down(47); down(68); break;
        case Mark::LightningRod:
            p.path({{50,92},{50,49},{18,31},{18,4}},10);
            p.path({{50,49},{82,31},{82,4}},10); p.diamond(50,22,8,19); break;
        case Mark::Brushfire:
            p.tri(8,80,18,33,37,80); p.tri(28,23,49,4,54,90); p.tri(63,81,71,45,89,22); break;
        case Mark::BloodRoot:
            p.diamond(50,30,16,29); down(40); p.line(50,60,50,97,8);
            p.path({{9,60},{31,73},{31,90}}); p.path({{91,60},{69,73},{69,90}}); break;
        case Mark::Carapace:
            p.path({{50,5},{88,22},{77,67},{50,94},{23,67},{12,22},{50,5}},8); p.diamond(50,47,15,28); break;
        case Mark::Slipstream:
            for(float x:{4.f,29.f,54.f}) p.quad(x,86,x+29,13,x+42,13,x+12,86); break;
        case Mark::HeatSink:
            p.line(50,4,50,90,10); p.line(10,26,90,68,9); p.line(10,68,90,26,9);
            p.path({{27,6},{50,23},{73,6}}); down(72); break;
        case Mark::HighVoltage: bolt(); p.line(8,29,22,8); p.line(72,87,92,66); break;
        case Mark::GhostBlade:
            blade(); p.line(26,39,54,11,6); p.line(63,72,90,45,6); p.line(61,89,83,67,6); break;
        case Mark::OpenCircuit:
            p.arc(50,51,36,-28,215,10); p.diamond(50,52,10,15); p.line(50,2,50,24,10); break;
        case Mark::Reclaim:
            plus(); p.arc(50,50,43,10,170,7); p.arc(50,50,43,190,350,7); break;
        case Mark::Counterpulse:
            p.path({{4,51},{28,51},{48,8},{56,92},{72,51},{96,51}},9); break;
        case Mark::Adrenaline: p.path({{9,81},{50,35},{91,81}},10); p.path({{16,46},{50,8},{84,46}},10); break;
        default: break;
    }
}

constexpr int stamp=176;
Rectangle area(Mark id) {
    if(id==Mark::Orrery)return {1470,1160,106,106};
    if(id==Mark::Starfall)return {1588,1160,106,106};
    if(id>=Mark::Frost && id<=Mark::Prism)return {1704.f+float(int(id)-int(Mark::Frost))*114,1160,102,102};
    int n=static_cast<int>(id);
    return {static_cast<float>(n%10*198+20),static_cast<float>(n/10*198+234),stamp,stamp};
}
void paintKitMarks();
void paintDriveMarks();
RenderTexture2D makeAtlas() {
    auto a=LoadRenderTexture(2048,1280);
    BeginTextureMode(a);
    ClearBackground({255,255,255,0});
    wordmark();
    paintKitMarks();
    paintDriveMarks();
    for(int i=0;i<static_cast<int>(Mark::Count);++i) {
        auto id=static_cast<Mark>(i);
        Rectangle r=area(id);
        mark({r.x,r.y,r.width/100},id);
    }
    EndTextureMode();
    GenTextureMipmaps(&a.texture);
    SetTextureFilter(a.texture,TEXTURE_FILTER_TRILINEAR);
    return a;
}
Font loadFace(const std::string& filename,int resolution) {
    Font f=LoadFontEx(filename.c_str(),resolution,nullptr,0);
    if(!f.texture.id || f.texture.id==GetFontDefault().texture.id) return GetFontDefault();
    GenTextureMipmaps(&f.texture);
    SetTextureFilter(f.texture,TEXTURE_FILTER_TRILINEAR);
    return f;
}

struct Art {
    std::string root;
    Font face{},mono{};
    RenderTexture2D atlas{};
    Shader clarity{};
    explicit Art(const std::string& path) : root(path) {
        // Input, menus and validation can also run without a graphics context.
        if(!IsWindowReady()) return;
        face=loadFace(path+"/fonts/ChakraPetch-SemiBold.ttf",94);
        mono=loadFace(path+"/fonts/IBMPlexMono-Medium.ttf",64);
        atlas=makeAtlas();
        // Correct the soft alpha of downsampled atlas strokes in one UI pass.
        // Solid surfaces retain their vertex opacity and the art stays RGB.
        clarity=LoadShaderFromMemory(nullptr,R"GLSL(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 finalColor;
uniform sampler2D texture0;
void main() {
    vec4 c = texture(texture0, fragTexCoord, -0.18);
    c.a = mix(c.a, smoothstep(0.04, 0.91, c.a), 0.78);
    finalColor = c * fragColor;
}
)GLSL");
    }
    ~Art() {
        if(!IsWindowReady()) return;
        for(auto f:{face,mono}) if(f.texture.id!=GetFontDefault().texture.id) UnloadFont(f);
        if(atlas.id) UnloadRenderTexture(atlas);
        if(clarity.id) UnloadShader(clarity);
    }
    Art(const Art&)=delete;
    Art& operator=(const Art&)=delete;
};


// Logical canvas scales against the shorter axis. Outer HUD pieces stay fixed
// to the actual display edges on wider monitors.
struct Canvas {
    const Art& a;
    float s,w,h,mid,left;
    bool shadowText{};
    explicit Canvas(const Art& art) : a(art) {
        float width=static_cast<float>(std::max(1,GetScreenWidth()));
        float height=static_cast<float>(std::max(1,GetScreenHeight()));
        s=std::min(width/1600,height/900);
        w=width/s; h=height/s; mid=h*.5f; left=.066f*w;
    }
    Vector2 xy(float x,float y) const { return {x*s,y*s}; }
    Vector2 mouse() const { auto m=GetMousePosition(); return {m.x/s,m.y/s}; }
    void box(float x,float y,float width,float height,Color color) const {
        DrawRectangleRec({x*s,y*s,width*s,height*s},color);
    }
    void line(float x,float y,float u,float v,float size,Color c) const {
        DrawLineEx(xy(x,y),xy(u,v),std::max(1.f,size*s),c);
    }
    void fadeH(float x,float y,float width,float height,Color from,Color to) const {
        DrawRectangleGradientEx({x*s,y*s,width*s,height*s},from,from,to,to);
    }
    void fadeV(float x,float y,float width,float height,Color from,Color to) const {
        DrawRectangleGradientEx({x*s,y*s,width*s,height*s},from,to,to,from);
    }
    void diamond(float x,float y,float size,Color c) const {
        DrawRectanglePro({x*s,y*s,size*s,size*s},xy(size/2,size/2),45,c);
    }
    void shard(float x,float y,float width,float height,float cut,Color c) const {
        box(x,y,width-cut,height,c);
        DrawTriangle(xy(x+width-cut,y),xy(x+width-cut,y+height),xy(x+width,y),c);
    }
    float measure(std::string_view t,float size,float spacing=0,bool mono=false) const {
        return MeasureTextEx(mono?a.mono:a.face,std::string(t).c_str(),size,spacing).x;
    }
    // y denotes visual cap center, rather than the font-specific ascender.
    void text(std::string_view t,float x,float y,float size,Color c,float space=0,
              float align=0,bool mono=false,float maxWidth=0) const {
        if(t.empty() || !c.a) return;
        Font f=mono?a.mono:a.face;
        std::string copy(t);
        float width=MeasureTextEx(f,copy.c_str(),size,space).x;
        if(maxWidth>0 && width>maxWidth) {
            float fit=maxWidth/width;
            size*=fit; space*=fit; width=maxWidth;
        }
        int glyph=GetGlyphIndex(f,'H');
        float cap=(f.glyphs[glyph].offsetY+f.recs[glyph].height*.5f)/f.baseSize;
        Vector2 origin=xy(x-width*align,y-size*cap);
        Vector2 pos{std::round(origin.x),std::round(origin.y)};
        if(shadowText)
            DrawTextEx(f,copy.c_str(),{pos.x,pos.y+std::max(1.f,1.65f*s)},size*s,space*s,tint(ink,.87f));
        DrawTextEx(f,copy.c_str(),pos,size*s,space*s,c);
    }
    void tag(std::string_view t,float x,float y,float size,Color c,float space=1,
             float align=0,float maxWidth=0) const {
        text(t,x,y,size,c,space,align,true,maxWidth);
    }
    void paragraph(std::string_view t,float x,float y,float width,float size,Color c,float align=0) const {
        // Word wrap rather than shrinking small body text to one line.
        while(!t.empty()) {
            auto end=t.size();
            while(measure(t.substr(0,end),size)>width) {
                auto next=t.rfind(' ',end-1);
                if(next==std::string_view::npos || !next) break;
                end=next;
            }
            text(t.substr(0,end),x,y,size,c,0,align,false,width);
            t.remove_prefix(std::min(t.size(),end+1));
            y+=size*1.1f;
        }
    }
    void stampRegion(Rectangle r,float x,float y,float width,float height,Color c) const {
        r.y=static_cast<float>(a.atlas.texture.height)-r.y-r.height;
        r.height=-r.height;
        DrawTexturePro(a.atlas.texture,r,{x*s,y*s,width*s,height*s},{},0,c);
    }
    void icon(Mark id,float x,float y,float size,Color c) const {
        stampRegion(area(id),x-size*.5f,y-size*.5f,size,size,c);
    }
    void logo(float x,float y,float width,Color c) const {
        stampRegion({6,6,2016,208},x,y,width,width*208/2016,c);
    }
    void key(std::string_view t,float cx,float y,Color c=ivory) const {
        // Match the D-pad above the circuit keys. Text "DOWN" also reads
        // like a teammate in need of rescue during an ultimate link.
        if(t=="DOWN") {
            box(cx-16,y-15,32,30,tint(ink,.88f));
            box(cx-12,y-4,24,8,tint(silver,.56f));
            box(cx-4,y-12,8,24,tint(silver,.56f));
            box(cx-5,y+4,10,9,c);
            return;
        }
        float width=std::max(25.f,measure(t,19,.8f,true)+13);
        float x=cx-width/2;
        box(x,y-12,width,24,tint(ink,.78f));
        line(x,y+12,x+width,y+12,2,tint(c,.65f));
        tag(t,cx,y-1,19,c,.8f,.5f);
    }
    void shade(bool both=false) const {
        box(0,0,w,h,tint(ink,both?.62f:.13f));
        fadeH(0,0,w*.68f,h,tint(ink,.96f),tint(ink,0));
        fadeH(0,0,w*.43f,h,tint(ink,.7f),tint(ink,0));
        fadeV(0,h-147,w,147,tint(ink,0),tint(ink,.9f));
    }
};

// AI seats keep their crew colour, but swap the human diamond for a
// hollow visor. Its square eyes stay at least 2 px wide at 960x540.
void aiVisor(const Canvas& c,float x,float y,Color tone) {
    c.shard(x-11,y-8,23,16,4,tone);
    c.shard(x-8,y-5,16,10,2,ink);
    c.box(x-6,y-2,4,4,tone);
    c.box(x+1,y-2,4,4,tone);
}

enum class View { Title, Gallery, Host, Join, Play, Pause, Connecting, Choice, Waiting, Victory, Defeat };
View viewOf(UiScreen screen,const UiFrame& f) {
    switch(screen) {
        case UiScreen::Title: return View::Title;
        case UiScreen::Gallery: return View::Gallery;
        case UiScreen::Host: return View::Host;
        case UiScreen::Join: return View::Join;
        case UiScreen::Pause: return View::Pause;
        default: break;
    }
    auto p=player(f);
    if(!p) return View::Connecting;
    switch(f.world.phase) {
        case RunPhase::Choice: return p->choosing ? View::Choice : View::Waiting;
        case RunPhase::Victory: return View::Victory;
        case RunPhase::Defeat: return View::Defeat;
        default: return View::Play;
    }
}

enum class Item { None, Solo, Host, Join, Quit, Seed, HostPort, HostKey, Address, Port, JoinKey, Create,
                  Connect, PasteInvite, Back, Resume, Retry, Menu, Copy, Boon0, Boon1, Boon2, Sound, Screen, Proceed, Assault, Launch, Rejoin, Returning,
                  Manual, Internet, Preparing, RetryInternet, RetryInvite, RunHistory, Changelog };
bool field(Item id) { return id>=Item::Seed && id<=Item::JoinKey; }
bool portField(Item id) { return id==Item::Port || id==Item::HostPort; }
bool numeric(Item id) { return id==Item::Seed || portField(id); }
constexpr Item choice(int index) { return static_cast<Item>(static_cast<int>(Item::Boon0)+index); }
int choiceOf(Item id) { return static_cast<int>(id)-static_cast<int>(Item::Boon0); }
bool result(View v) { return v==View::Victory || v==View::Defeat; }
// A failed bridge restart can drop its handle while the local host stays
// alive. Never fall back to offering the loopback invite in that state.
bool internetSession(const UiFrame& f) { return f.internet || f.internetFailed; }
bool internetHost(const UiFrame& f) { return internetAvailable() && internetSession(f) && f.host && !f.dedicated; }
bool inviteReady(const UiFrame& f) {
    return internetHost(f) && !f.internetFailed && validInternetInvite(f.internetInvite);
}

struct Row { Item id{}; Rectangle r{}; const char* caption{}; Mark mark{}; bool inviteButton{}; };
struct Rows {
    std::array<Row,12> list{};
    int n{},nav{};
    Row& add(Item id,float x,float y,float width,float height,const char* caption="",Mark markId=Mark::Strike) {
        return list[n++]={id,{x,y,width,height},caption,markId};
    }
    int hit(Vector2 p) const {
        for(int i=0;i<n;++i) if(CheckCollisionPointRec(p,list[i].r)) return i;
        return -1;
    }
    int find(Item id) const {
        for(int i=0;i<n;++i) if(list[i].id==id) return i;
        return -1;
    }
};
// The gallery is a single 16:9 composition, also on ultrawide and 4:3
// displays. Pointer and pad navigation share all positions with the artwork.
struct GalleryLayout {
    float x,y;
    explicit GalleryLayout(const Canvas& c):x(c.w*.5f-800),y(c.mid-450){}
    Rectangle diver(int i)const {return {x+74,y+205+98*i,333,90};}
    Rectangle kit()const {return {x+1042,y+304,484,91};}
    Rectangle level(int i)const {
        // Separate the three horde tiers so the Roman numerals remain
        // legible at 960x540. Each whole cell is a pointer target.
        constexpr float edges[]{0,86,205,341,488};
        constexpr float hard[]{0,151,315,488};
        static_assert(std::size(edges)+std::size(hard)==difficultyCount+2);
        const bool lower=i>=int(Difficulty::Insane);
        const auto* row=lower ? hard : edges;
        const int n=lower ? i-int(Difficulty::Insane) : i;
        return {x+1042+row[n],y+(lower?496.f:446.f),row[n+1]-row[n]-4,46};
    }
    Rectangle crew(int i)const {return {x+1234+74*i,y+600,70,54};}
    Rectangle district()const {return {x+422,y+767,319,69};}
    Rectangle seed()const {return {x+750,y+767,278,69};}
    Rectangle cycle(int side)const {return {x+360+side*24,y+130,45,46};}
    Rectangle preview(Diver d)const {
        // Frame the full sweep of the idle motion. The rail points left
        // while both melee weapons extend to the right of their owners.
        if(d==Diver::Mote)return {x+335,y+108,756,590};
        if(d==Diver::Rook)return {x+343,y+108,756,590};
        if(d==Diver::Sable)return {x+382,y+108,768,590};
        return {x+318,y+137,744,541};
    }
};
// Every sector keeps the same three targets. Optional purchases and the
// route preview must never move an imprint out from under the pointer.
struct HandLayout {
    float x,y;
    explicit HandLayout(const Canvas& c):x(c.w*.5f-645),y(c.mid-450){}
    Rectangle card(int i)const {return {x+438*i,y+168,414,403};}
    Rectangle redraw()const {return {x+752,y+58,229,75};}
    Rectangle risk()const {return {x+999,y+58,291,75};}
    Rectangle strip()const {return {x,y+665,1290,82};}
    Rectangle details()const {return {x,y+780,256,72};}
    Rectangle confirm()const {return {x+825,y+780,465,72};}
};
Rows buildRows(const Canvas& c,View v,const UiFrame& f,bool retry=false,Item mode=Item::Solo,bool manual=false) {
    Rows rows;
    float x=c.left,y=c.mid;
    auto btn=[&](Item id,float dy,const char* label,Mark idMark){
        rows.add(id,x,y+dy,382,57,label,idMark);
    };
    auto setting=[&](Item id,float dy,const char* label){
        rows.add(id,x,y+dy,541,65,label);
    };
    auto setupFooter=[&] {
        if(internetAvailable()) {
            rows.add(Item::Internet,x,y+185,293,57,"INTERNET",Mark::Host);
            rows.add(Item::Back,x+311,y+185,230,57,"BACK",Mark::Again);
        } else btn(Item::Back,185,"BACK",Mark::Again);
    };
    // Dedicated clients have no server controls, including the diver in slot zero.
    bool hostOrSolo=!f.dedicated && (!f.multiplayer || f.host);
    switch(v) {
        case View::Title:
            btn(Item::Solo,-29,"SOLO RUN",Mark::Strike);
            btn(Item::Host,36,"HOST CO-OP",Mark::Host);
            btn(Item::Join,101,"JOIN CO-OP",Mark::Join);
            btn(Item::Changelog,166,"CHANGELOG",Mark::Paste);
            btn(Item::Quit,231,"QUIT",Mark::Exit);
            break;
        case View::Gallery: {
            GalleryLayout g(c);
            rows.add(Item::Launch,g.x+1042,g.y+767,484,69,
                     mode==Item::Solo?"START RUN":mode==Item::Host?"HOST SETUP":"JOIN SETUP",Mark::Play);
            if(mode!=Item::Join) {
                const auto r=g.seed();
                rows.add(Item::Seed,r.x,r.y,r.width,r.height,"SEED");
            }
            rows.add(Item::Back,g.x+74,g.y+767,234,69,"BACK",Mark::Again);
            break;
        }
        case View::Host: case View::Join:
            if(internetAvailable() && !manual) {
                if(v==View::Host) rows.add(Item::Create,x,y-64,541,80,"START HOST",Mark::Host).inviteButton=true;
                else {
                    if(retry) rows.add(Item::RetryInvite,x,y-137,541,73,"RETRY JOIN",Mark::Again).inviteButton=true;
                    rows.add(Item::PasteInvite,x,y+(retry?-54.f:-137.f),541,retry?73.f:80.f,"PASTE INVITE",Mark::Paste).inviteButton=true;
                }
                rows.add(Item::Manual,x,y+146,541,57,v==View::Host?"MANUAL / LAN HOST":"MANUAL / LAN OR SERVER",Mark::Edit);
                btn(Item::Back,211,"BACK",Mark::Again);
                break;
            }
            if(v==View::Host) {
                setting(Item::HostPort,-79,"UDP PORT");
                setting(Item::HostKey,0,"INVITE KEY");
                btn(Item::Create,120,"START HOST",Mark::Host);
            } else {
                setting(Item::Address,-158,"ADDRESS");
                setting(Item::Port,-79,"UDP PORT");
                setting(Item::JoinKey,0,"INVITE KEY");
                rows.add(Item::Connect,x,y+120,293,57,retry?"RETRY":"CONNECT",retry?Mark::Again:Mark::Join);
                rows.add(Item::PasteInvite,x+311,y+120,230,57,"PASTE INVITE");
            }
            setupFooter();
            break;
        case View::Connecting: btn(Item::Menu,53,"CANCEL",Mark::Cross); break;
        case View::Pause:
            if(internetHost(f)) {
                // Reserve the same first row while the bridge starts. Becoming
                // ready must never move Resume or steal the player's focus.
                auto& action=rows.add(Item::Preparing,x,y-94,601,80,"PREPARING INVITE",Mark::Host);
                action.inviteButton=true;
                if(f.internetFailed && humanCount(f.world)>1) {
                    action.caption="GUESTS CONNECTED";
                } else if(f.internetFailed) {
                    action.id=Item::RetryInternet; action.caption="RETRY INTERNET"; action.mark=Mark::Again;
                } else if(inviteReady(f)) {
                    action.id=Item::Copy; action.caption="COPY INVITE";
                }
                btn(Item::Resume,95,"RESUME",Mark::Play);
                btn(Item::Retry,160,"NEW RUN",Mark::Again);
                btn(Item::Menu,225,"MAIN MENU",Mark::Home);
                break;
            }
            btn(Item::Resume,-80,"RESUME",Mark::Play);
            if(hostOrSolo) btn(Item::Retry,-15,"NEW RUN",Mark::Again);
            btn(Item::Menu,hostOrSolo?50.f:-15.f,"MAIN MENU",Mark::Home);
            if(hostOrSolo && f.host && !internetSession(f) && !f.invite.empty()) rows.add(Item::Copy,x,y+133,603,94);
            break;
        case View::Victory:
            // Blackout is a complete run. Let solo divers walk away with
            // their record. In co-op never preselect dissolving the party.
            if((blackoutWon(f.world) || f.world.siege) && !f.serverClosed && !f.rejoining) {
                const char* next=f.world.siege?"CONTINUE":"PUSH DEEPER";
                if(hostOrSolo && !f.multiplayer) {
                    btn(Item::Menu,89,"WALK OUT",Mark::Home);
                    btn(Item::Proceed,154,next,Mark::Play);
                    if(!f.world.siege)btn(Item::Retry,219,"NEW RUN",Mark::Again);
                }else{
                    if(f.host || f.dedicated)btn(Item::Proceed,89,next,Mark::Play);
                    btn(Item::Menu,89+65.f*rows.n,f.host?"END PARTY":"WALK OUT",Mark::Home);
                }
                // Keep the usual actions and their focus order. Only a seat
                // that may continue can opt into the additional fight.
                if(!f.world.siege && rows.find(Item::Proceed)>=0)
                    rows.add(Item::Assault,x,y+103+65.f*rows.n,537,57,"ASSAULT MOTHERLAND",Mark::Seal);
                break;
            }
            if(f.rejoining)
                btn(Item::Returning,89,"REJOINING...",Mark::Host);
            else if(f.serverClosed && f.canRejoin)
                btn(Item::Rejoin,89,"REJOIN PARTY",Mark::Again);
            else if(hostOrSolo || (f.dedicated && !f.serverClosed))
                btn(Item::Proceed,89,"PUSH DEEPER",Mark::Play);
            if(hostOrSolo)btn(Item::Retry,154,"NEW RUN",Mark::Again);
            btn(Item::Menu,89+65.f*rows.n,"MAIN MENU",Mark::Home);
            break;
        case View::Defeat:
            if(hostOrSolo) btn(Item::Retry,91,"NEW RUN",Mark::Again);
            btn(Item::Menu,hostOrSolo?156.f:91.f,"MAIN MENU",Mark::Home);
            break;
        case View::Choice:
            for(int i=0;i<3;++i) {
                const auto r=HandLayout(c).card(i);
                rows.add(choice(i),r.x,r.y,r.width,r.height);
            }
            break;
        default: break;
    }
    rows.nav=rows.n;
    if(v==View::Pause || v==View::Title) {
        const bool left=v==View::Title && c.w>c.h*2.0f;
        const float footer=left?x:c.w-482;
        rows.add(Item::Sound,footer,c.h-80,173,55,f.muted?"UNMUTE":"MUTE");
        rows.add(Item::Screen,footer+188,c.h-80,249,55,f.fullscreen?"WINDOWED":"FULLSCREEN");
        rows.add(Item::RunHistory,left?footer+452:footer-329,c.h-80,314,55,f.runHistory?"ON":"OFF");
    }
    return rows;
}

struct Controls {
    int dx=0,dy=0;
    bool ok{},cancel{},pause{},click{},moved{},tab{},gamepad{},x{},y{},lb{},rb{};
};
struct Navigation {
    bool usePad{};
    int held{};
    double repeat{};
    Controls poll() {
        Controls k;
        bool pad=IsGamepadAvailable(0);
        auto button=[=](int id){ return pad && IsGamepadButtonPressed(0,id); };
        k.click=IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        auto delta=GetMouseDelta();
        k.moved=std::abs(delta.x)+std::abs(delta.y)>.3f;
        k.tab=IsKeyPressed(KEY_TAB);
        k.x=button(GAMEPAD_BUTTON_RIGHT_FACE_LEFT);
        k.y=button(GAMEPAD_BUTTON_RIGHT_FACE_UP);
        k.lb=button(GAMEPAD_BUTTON_LEFT_TRIGGER_1);
        k.rb=button(GAMEPAD_BUTTON_RIGHT_TRIGGER_1);
        bool a=button(GAMEPAD_BUTTON_RIGHT_FACE_DOWN), b=button(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT);
        bool start=button(GAMEPAD_BUTTON_MIDDLE_RIGHT);
        k.ok=a || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER);
        k.cancel=b || IsKeyPressed(KEY_ESCAPE);
        k.pause=start || IsKeyPressed(KEY_ESCAPE);
        int d=0;
        if(pad) {
            auto down=[](int bId) { return IsGamepadButtonDown(0,bId); };
            float ax=GetGamepadAxisMovement(0,GAMEPAD_AXIS_LEFT_X);
            float ay=GetGamepadAxisMovement(0,GAMEPAD_AXIS_LEFT_Y);
            if(std::abs(ax)>.58f && std::abs(ax)>std::abs(ay)) d=ax<0?-1:1;
            else if(std::abs(ay)>.58f) d=ay<0?-2:2;
            if(down(GAMEPAD_BUTTON_LEFT_FACE_LEFT)) d=-1;
            if(down(GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) d=1;
            if(down(GAMEPAD_BUTTON_LEFT_FACE_UP)) d=-2;
            if(down(GAMEPAD_BUTTON_LEFT_FACE_DOWN)) d=2;
            if(a||b||k.x||k.y||k.lb||k.rb||start||d||GetGamepadButtonPressed()>0||
               GetGamepadAxisMovement(0,GAMEPAD_AXIS_RIGHT_TRIGGER)>.10f||
               std::abs(GetGamepadAxisMovement(0,GAMEPAD_AXIS_RIGHT_X))>.35f||
               std::abs(GetGamepadAxisMovement(0,GAMEPAD_AXIS_RIGHT_Y))>.35f) usePad=true;
        } else usePad=false;
        if(d && (d!=held || GetTime()>=repeat)) {
            repeat=GetTime()+(d==held?.105:.38);
            if(std::abs(d)==1) k.dx=d;
            else k.dy=d/2;
        }
        held=d;
        auto press=[](int key){return IsKeyPressed(key) || IsKeyPressedRepeat(key);};
        int dx=press(KEY_RIGHT)-press(KEY_LEFT),dy=press(KEY_DOWN)-press(KEY_UP);
        if(dx) k.dx=dx;
        if(dy) k.dy=dy;
        if(k.click || k.moved || dx || dy || k.tab || IsKeyPressed(KEY_ESCAPE) ||
           IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_W) || IsKeyPressed(KEY_A) ||
           IsKeyPressed(KEY_S) || IsKeyPressed(KEY_D) || IsKeyPressed(KEY_C) || IsKeyPressed(KEY_SPACE) ||
           IsKeyPressed(KEY_T) || IsKeyPressed(KEY_R) || IsKeyPressed(KEY_F) || IsKeyPressed(KEY_E) ||
           IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_G) || IsKeyPressed(KEY_I) ||
           IsKeyPressed(KEY_LEFT_BRACKET) || IsKeyPressed(KEY_RIGHT_BRACKET) ||
           IsKeyPressed(KEY_ONE) || IsKeyPressed(KEY_TWO) || IsKeyPressed(KEY_THREE) || IsKeyPressed(KEY_FOUR) || IsKeyPressed(KEY_FIVE) ||
           IsKeyPressed(KEY_SIX) || IsKeyPressed(KEY_SEVEN) || IsKeyPressed(KEY_B)) usePad=false;
        k.gamepad=usePad;
        return k;
    }
};

bool keyHeld(int key) { return IsKeyPressed(key) || IsKeyPressedRepeat(key); }
bool parseNumber(const std::string& s,uint32_t& value) {
    if(s.empty()) return false;
    const char* end=s.data()+s.size();
    auto result=std::from_chars(s.data(),end,value);
    return result.ec==std::errc{} && result.ptr==end;
}
bool keyCharacter(char c) {
    return (c>='A' && c<='Z') || (c>='a' && c<='z') || (c>='0' && c<='9') || c=='-';
}
bool validAddress(std::string_view s) {
    if(s.empty() || s.size()>253 || s.front()=='.' || s.back()=='.') return false;
    // The clipboard may bypass the per-keystroke editor. Check the whole value
    // locally and leave address resolution and connectivity to Net.
    for(char c:s) if(!(keyCharacter(c) || c=='.')) return false;
    for(;;) {
        auto dot=s.find('.');
        auto label=s.substr(0,dot);
        if(label.empty() || label.size()>63 || label.front()=='-' || label.back()=='-') return false;
        if(dot==std::string_view::npos) return true;
        s.remove_prefix(dot+1);
    }
}
std::string_view trim(std::string_view text) {
    constexpr std::string_view spaces=" \r\n\t";
    auto start=text.find_first_not_of(spaces);
    if(start==std::string_view::npos) return {};
    return text.substr(start,text.find_last_not_of(spaces)-start+1);
}
std::string_view readClipboard() {
    const char* raw=GetClipboardText();
    if(!raw) return {};
    size_t n=0;
    while(n<=512 && raw[n]) ++n;
    return n>512?std::string_view{}:trim({raw,n});
}
// Don't echo an invite even if it turns up in a transport error or a
// partial clipboard paste into a manual address field.
bool containsInviteToken(std::string_view text) {
    if(text.find("ML1-")!=text.npos) return true;
    size_t run=0;
    for(char ch:text) {
        if(keyCharacter(ch) || ch=='_') {
            if(++run>=InternetTokenLength) return true;
        } else run=0;
    }
    return false;
}
std::string_view internetNote(std::string_view text,std::string_view fallback) {
    text=trim(text);
    if(text.empty() || containsInviteToken(text) || text.find_first_of("\r\n")!=text.npos) return fallback;
    if(text.starts_with("Invite key")) return "This invite is no longer valid.";
    if(text.starts_with("Could not resolve") || text.find("UDP port")!=text.npos) return fallback;
    return text;
}
bool hasAddress(const UiFrame& f) {
    return !internetSession(f) && f.port && validAddress(f.localAddress) && f.localAddress!="0.0.0.0" &&
           !f.localAddress.starts_with("127.");
}
std::string invitation(const UiFrame& f) {
    if(internetSession(f)) return inviteReady(f)?cleanInternetInvite(f.internetInvite):std::string{};
    if(!hasAddress(f)) return std::string(f.invite);
    return "Motherland "+std::string(f.localAddress)+":"+std::to_string(f.port)+" "+std::string(f.invite);
}
bool waitingForHost(const UiFrame& f) {
    return f.multiplayer && !f.host && f.localSlot>=0 && f.snapshotAge>.55f;
}
bool inLobby(const UiFrame& f) {
    // Only a fresh, occupied slot in the initial snapshot can offer a start.
    auto p=player(f);
    return f.multiplayer && !f.world.tick && f.world.phase==RunPhase::Combat &&
           p && p->active && !waitingForHost(f);
}
bool pausedAlone(const UiFrame& f) {
    return !f.multiplayer || (f.host && humanCount(f.world)<=1);
}
std::string_view pauseHint(const UiFrame& f) {
    if(inLobby(f)) {
        if(f.dedicated) {
            if(humanCount(f.world)<f.startParty) return "Waiting for the rest of the party.";
            return diverRanged(localDiver(f))?"Any player can move or shoot to begin.":"Any player can move or strike to begin.";
        }
        return f.host?"Resume and move to begin.":"Waiting for the host to move.";
    }
    if(!f.multiplayer || !f.world.tick || waitingForHost(f)) return {};
    return pausedAlone(f)?"Paused until you resume or a guest joins.":"Online play continues while this menu is open.";
}
std::string partyHint(const UiFrame& f) {
    const int here=humanCount(f.world);
    const int wanted=std::clamp(f.startParty,1,MaxPlayers);
    if(here<wanted) return format("%d of %d required players connected",here,wanted);
    return here==1?"Ready for your first move.":"Any player can start.";
}
constexpr std::string_view joinHint(std::string_view error) {
    if(error.starts_with("No reply") || error.starts_with("Timed out") || error.starts_with("Could not resolve"))
        return "A copied invite may use a local address. Join the same LAN or VPN, or replace Address with a reachable public IPv4 address or DNS name.";
    if(error.starts_with("Invite key")) return "Check the key or paste the latest invite.";
    if(error.starts_with("The host closed")) return "Check that the session is still open. Dedicated servers close after one run.";
    return "Check the server address, UDP port and key. You can edit them or paste another invite.";
}
struct SessionForm {
    // Keep a guest's last invitation intact even if they also try hosting.
    std::string seed,port{"42963"},hostPort{"42963"},hostKey,joinKey,address;
    std::string& value(Item id) {
        switch(id) {
            case Item::Address:return address;
            case Item::HostKey:return hostKey;
            case Item::JoinKey:return joinKey;
            case Item::HostPort:return hostPort;
            case Item::Port:return port;
            default:return seed;
        }
    }
    static const char* empty(Item id) {
        switch(id) {
            case Item::Address:return "IP or hostname";
            case Item::HostKey:return "Auto-generate";
            case Item::JoinKey:return "Enter key";
            case Item::HostPort:case Item::Port:return "42963";
            default:return "Random";
        }
    }
    // A direct invitation fills the form for review before connecting.
    // Leave the previous form intact on every failure.
    bool fillInvite(std::string_view source) {
        auto text=trim(source);
        constexpr std::string_view prefix="Motherland ";
        if(!text.starts_with(prefix)) return false;
        text.remove_prefix(prefix.size());
        const auto colon=text.find(':');
        if(colon==std::string_view::npos || !validAddress(text.substr(0,colon))) return false;
        const auto space=text.find(' ',colon+1);
        if(space==std::string_view::npos || space<=colon+1 || space>colon+6) return false;
        auto udp=text.substr(colon+1,space-colon-1);
        unsigned n{};
        auto number=std::from_chars(udp.data(),udp.data()+udp.size(),n);
        if(number.ec!=std::errc{} || number.ptr!=udp.data()+udp.size() || !n || n>65535) return false;
        auto key=text.substr(space+1);
        if(key.size()<4 || key.size()>24 || !std::all_of(key.begin(),key.end(),keyCharacter)) return false;
        address=text.substr(0,colon);
        port=std::to_string(n);
        joinKey=key;
        for(char& c:joinKey) if(c>='a' && c<='z') c+='A'-'a';
        return true;
    }
    // The result is only dispatched after every relevant field is valid.
    std::string_view submit(Item id,UiCommand& out,bool internet=false) const {
        bool host=id==Item::Create, join=id==Item::Connect;
        uint32_t n{};
        if(!join && !seed.empty()) {
            if(!parseNumber(seed,n)) return "Seed must be between 0 and 4294967295.";
            out.seed=n;
        }
        if(host && internet) out.internet=true;
        else if(host || join) {
            if(join && !validAddress(address)) return "Enter a host name or IPv4 address without a port.";
            const auto& udp=host?hostPort:port;
            if(!udp.empty()) {
                if(!parseNumber(udp,n) || !n || n>65535) return "Enter a port from 1 to 65535.";
                out.port=static_cast<uint16_t>(n);
            }
            out.key=join?joinKey:hostKey;
            if((join || !out.key.empty()) && (out.key.size()<4 || out.key.size()>24 ||
                !std::all_of(out.key.begin(),out.key.end(),keyCharacter)))
                return "Use 4 to 24 letters, numbers or hyphens for the invite key.";
            if(join) out.address=address;
        }
        out.action=host?UiAction::Host:join?UiAction::Join:UiAction::Solo;
        return {};
    }
};

constexpr std::string_view keyGrid="1234567890ABCDEFGHIJKLMNOPQRSTUVWXYZ.-";
std::string_view keysFor(Item id) {
    if(numeric(id)) return keyGrid.substr(0,10);
    if(id==Item::Address) return keyGrid;
    return "1234567890ABCDEFGHIJKLMNOPQRSTUVWXYZ-";
}
Rectangle keyboardPos(const Canvas& c,int i) {
    return {c.w*.5f-311+(i%10)*63.f,c.mid-84+(i/10)*58.f,55,50};
}
struct Editor {
    Item id{};
    std::string draft;
    size_t cursor{};
    bool select{},panel{};
    int keyIndex{};

    void start(Item fieldId,SessionForm& form,bool pad) {
        id=fieldId;
        draft=form.value(id);
        cursor=draft.size();
        select=!draft.empty();
        panel=pad;
        keyIndex=0;
    }
    void finish(SessionForm& data,bool save) {
        if(save && id!=Item::None) data.value(id)=draft;
        *this={};
    }
    void clearSelection() {
        if(select) { draft.clear(); cursor=0; select=false; }
    }
    bool append(int ch) {
        if(ch<32 || ch>126) return false;
        bool number=ch>='0' && ch<='9';
        bool letter=(ch>='A' && ch<='Z') || (ch>='a' && ch<='z');
        if(!number && (numeric(id) || !(letter || ch=='-' || (ch=='.' && id==Item::Address)))) return false;
        if((id==Item::HostKey||id==Item::JoinKey) && ch>='a' && ch<='z') ch+='A'-'a';
        size_t limit=id==Item::Seed?10:portField(id)?5:id==Item::Address?253:24;
        clearSelection();
        if(draft.size()>=limit) return false;
        draft.insert(cursor++,1,static_cast<char>(ch));
        return true;
    }
    void erase() {
        if(select) clearSelection();
        else if(cursor>0) draft.erase(--cursor,1);
    }
    bool paste(std::string_view t=readClipboard()) {
        if(t.empty()) return false;
        auto previous=*this;
        for(char ch:t) if(!append(ch)) {
            *this=std::move(previous);
            return false;
        }
        return true;
    }
    void read() {
        if(keyHeld(KEY_LEFT)) {cursor=select?0:(cursor>0?cursor-1:0); select=false;}
        if(keyHeld(KEY_RIGHT)) {cursor=select?draft.size():std::min(cursor+1,draft.size()); select=false;}
        if(IsKeyPressed(KEY_HOME)) { cursor=0; select=false; }
        if(IsKeyPressed(KEY_END)) { cursor=draft.size(); select=false; }
        if(keyHeld(KEY_BACKSPACE)) erase();
        if(keyHeld(KEY_DELETE)) {
            if(select) clearSelection();
            else if(cursor<draft.size()) draft.erase(cursor,1);
        }
        for(int ch=GetCharPressed();ch;ch=GetCharPressed()) append(ch);
    }
    bool padInput(const Controls& k,const Canvas& c) {
        if(k.y || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) return true;
        auto grid=keysFor(id);
        int count=static_cast<int>(grid.size());
        int row=keyIndex/10, col=keyIndex%10;
        int rowCount=(count+9)/10;
        row=(row+k.dy+rowCount)%rowCount;
        int n=std::min(10,count-10*row);
        col=(std::min(n-1,col)+k.dx+n)%n;
        keyIndex=10*row+col;
        bool enter=k.ok;
        if(k.moved || k.click) for(int i=0;i<count;++i) {
            if(CheckCollisionPointRec(c.mouse(),keyboardPos(c,i))) { keyIndex=i; enter|=k.click; }
        }
        if(k.x) erase();
        if(enter) append(grid[keyIndex]);
        return false;
    }
    void valueText(const Canvas& c,float x,float y,float width) const {
        float glyphStep=c.measure("X",24,0,true)+.8f;
        size_t limit=static_cast<size_t>(std::max(1.0f,(width-6)/glyphStep));
        size_t start=cursor>limit?cursor-limit:0;
        auto visible=std::string_view(draft).substr(start,limit);
        if(select) c.box(x-3,y-16,c.measure(visible,24,.8f,true)+6,32,tint(amber,.24f));
        c.tag(visible,x,y,24,ivory,.8f);
        if(!select && pulse(7)>.27f) {
            float cx=x+(cursor-start)*glyphStep;
            c.line(cx,y-14,cx,y+14,2,amber);
        }
    }
    void drawPanel(const Canvas& c) const {
        c.box(0,0,c.w,c.h,tint(ink,.88f));
        float x=c.w*.5f, y=c.mid;
        c.tag(id==Item::Seed?"SEED":portField(id)?"PORT":id==Item::Address?"ADDRESS":"INVITE KEY",x-310,y-209,24,amber,1.5f);
        valueText(c,x-310,y-146,620);
        c.line(x-310,y-117,x+310,y-117,2,dim);
        auto grid=keysFor(id);
        for(int i=0;i<static_cast<int>(grid.size());++i) {
            auto r=keyboardPos(c,i);
            bool hot=i==keyIndex;
            c.box(r.x,r.y,r.width,r.height,hot?amber:tint(silver,.12f));
            c.tag(grid.substr(i,1),r.x+r.width/2,r.y+r.height/2,29,hot?ink:ivory,0,.5f);
        }
        c.tag("A  TYPE     X  ERASE     Y  DONE     B  CANCEL",x,y+201,22,ivory,.5f,.5f);
    }
};

#include "grid_ui.inl"

// The map derives its orientation from the active camera. A cached 112 x 112
// footprint and a handful of route segments keep the overlay inexpensive.
struct Survey {
    Texture2D texture{};
    uint32_t seed{};
    float angle{};
    Vec2 center{},extent{};
    ~Survey() { if(texture.id) UnloadTexture(texture); }
    void rebuild(const Map& m,float bearing) {
        if(texture.id && seed==m.seed && std::abs(angle-bearing)<.0001f) return;
        if(texture.id) UnloadTexture(texture);
        angle=bearing;
        const float cs=std::cos(angle),sn=std::sin(angle);
        Vec2 low{256,256},high{-256,-256};
        auto image=GenImageColor(MapSize,MapSize,BLANK);
        for(int z=0;z<MapSize;z++) for(int x=0;x<MapSize;x++) {
            if(!isFloor(m.tile(x,z))) continue;
            bool edge=!isFloor(m.tile(x+1,z)) || !isFloor(m.tile(x-1,z)) ||
                      !isFloor(m.tile(x,z+1)) || !isFloor(m.tile(x,z-1));
            ImageDrawPixel(&image,x,z,edge?Color{127,152,154,235}:Color{49,71,77,217});
            if(!edge)continue;
            const float u=x+.5f-MapSize*.5f,v=z+.5f-MapSize*.5f;
            const Vec2 point{u*cs-v*sn,u*sn+v*cs};
            low={std::min(low.x,point.x),std::min(low.z,point.z)};
            high={std::max(high.x,point.x),std::max(high.z,point.z)};
        }
        center=(low+high)*.5f;
        extent=high-low+Vec2{2,2};
        texture=LoadTextureFromImage(image);
        UnloadImage(image);
        seed=m.seed;
    }
    void draw(const Canvas& c,const UiFrame& f,float x,float y,float height) {
        rebuild(f.map,std::atan2(f.camera.position.x-f.camera.target.x,f.camera.position.z-f.camera.target.z));
        // Fit the rotated floor (not the transparent texture corners) to keep
        // outer branches clear of the survey heading and the reward list.
        const float k=std::min(562/std::max(1.f,extent.x),height/std::max(1.f,extent.z));
        const float cs=std::cos(angle),sn=std::sin(angle),width=k*MapSize;
        x-=center.x*k; y-=center.z*k;
        auto project=[=](Vec2 p){
            Vec2 a=p-Vec2{MapSize*.5f,MapSize*.5f};
            return Vector2{x+k*(a.x*cs-a.z*sn),y+k*(a.x*sn+a.z*cs)};
        };
        DrawTexturePro(texture,{0,0,MapSize,MapSize},{x*c.s,y*c.s,width*c.s,width*c.s},
                       c.xy(width/2,width/2),angle*RAD2DEG,WHITE);
        int room=roomOf(f.world);
        const int cleared=room-f.world.skipped;
        for(int i=0;i<RoomCount-1;i++) {
            if(f.map.sites[i].radius<=0)continue;
            const auto site=gridUi::status(f.world,i);
            const bool live=site==gridUi::Site::Open || site==gridUi::Site::Raid;
            const auto a=project(f.map.sites[i].center);
            for(int j:{i,i+1})gridUi::dashed(c,project(f.map.rooms[j].center),a,
                tint(gridUi::siteInk(site),live?.97f:.58f),live);
        }
        for(int i=0;i<RoomCount-1;i++) {
            auto a=project(f.map.rooms[i].center);
            auto link=[&](Vec2 p) {
                auto b=project(p);
                c.line(a.x,a.y,b.x,b.y,3,i==room-1 && !f.world.skipped?amber:i<cleared?tint(aqua,.6f):tint(ivory,.45f));
                a=b;
            };
            for(auto p:f.map.roads[i]) link(p);
            link(f.map.rooms[i+1].center);
        }
        for(int i=0;i<RoomCount;i++) {
            auto a=project(f.map.rooms[i].center);
            Color color=i==room?amber:i<cleared?aqua:i<room?dim:silver;
            c.diamond(a.x,a.y,27,color);
            c.diamond(a.x,a.y,23,ink);
            c.tag(std::to_string(i+1),a.x,a.y,21,color,0,.5f);
        }
        for(int i=0;i<f.world.pickupCount;i++) if(f.world.pickups[i].kind==PickupKind::Cache) {
            auto a=project(f.world.pickups[i].pos);
            c.icon(Mark::Cache,a.x,a.y,18,amber);
        }
        for(int i=0;i<RoomCount-1;++i) if(f.map.sites[i].radius>0)
            gridUi::terminal(c,project(f.map.sites[i].center),i,gridUi::status(f.world,i),overdriveUi::vault(f.world,i));
        for(int i=0;i<f.world.enemyCount;i++) if(f.world.enemies[i].hp>0) {
            auto a=project(f.world.enemies[i].pos);
            c.diamond(a.x,a.y,6,life);
        }
        overdriveUi::surveyTargets(c,f.world,project);
        // Draw the local marker last when the party spawns in one cluster.
        for(int offset=1;offset<=MaxPlayers;++offset) {
            int i=(std::max(f.localSlot,0)+offset)%MaxPlayers;
            if(!f.world.players[i].active) continue;
            auto a=project(f.world.players[i].pos);
            if(aiSeat(f.world,i)) {
                c.shard(a.x-13,a.y-10,27,20,5,ink);
                aiVisor(c,a.x,a.y,diverMark(f.localSlot,i));
            } else {
                c.diamond(a.x,a.y,14,ink);
                c.diamond(a.x,a.y,9,diverMark(f.localSlot,i));
            }
            if(i==f.localSlot) {
                const float r=11+(f.motion?4*pulse():2.f);
                DrawRing(c.xy(a.x,a.y),r*c.s,(r+2)*c.s,0,360,28,ivory);
            }
        }
    }
};


struct Backdrop {
    Texture2D plate{};
    explicit Backdrop(const std::string& root) {
        if(!IsWindowReady()) return;
        plate=LoadTexture((root+"/ui/SaltDivide.png").c_str());
        if(plate.id) {
            GenTextureMipmaps(&plate);
            SetTextureFilter(plate,TEXTURE_FILTER_TRILINEAR);
        }
    }
    ~Backdrop() { if(plate.id) UnloadTexture(plate); }
    void draw(const Canvas& c,bool form,bool gallery=false) const {
        if(!plate.id) { c.box(0,0,c.w,c.h,ink); return; }
        // Keep the skyline for the gallery, cropping out the lone painted diver.
        float span=gallery?.69f:1.f;
        float scale=std::max(c.w/(span*plate.width),c.h/plate.height);
        float w=scale*plate.width,h=scale*plate.height;
        float left=gallery?(c.w-w*span)*.5f:(c.w-w)*.84f;
        float top=(c.h-h)*(gallery?.052f:.41f);
        DrawTexturePro(plate,{0,0,static_cast<float>(plate.width),static_cast<float>(plate.height)},
            {left*c.s,top*c.s,w*c.s,h*c.s},{},0,WHITE);
        auto point=[=](float u,float v){return Vector2{left+w*u,top+h*v};};
        auto glint=[&](Vector2 pos,float radius,Color color){
            DrawCircleGradient(static_cast<int>(pos.x*c.s),static_cast<int>(pos.y*c.s),radius*c.s,color,tint(color,0));
        };
        auto unit=[](int i) { return std::fmod(i*0.61803399f+.323f,1.0f); };
        float time=static_cast<float>(GetTime());
        auto pointOfImpact=gallery?Vector2{c.w*.5f-79,c.mid+202}:point(.921f,.826f);
        BeginBlendMode(BLEND_ADDITIVE);
        glint(point(.358f,.083f),h*.14f,tint(orange,.13f+.12f*pulse(2)));
        if(!gallery) glint(point(.874f,.736f),h*.067f,tint(aqua,.11f+.13f*pulse(11)));
        glint(pointOfImpact,h*.05f,tint(orange,.14f+.18f*pulse(18)));
        // One deterministic wind field and short ballistic ricochets. Neither
        // consumes the simulation RNG or moves the painted world underneath.
        for(int i=0;i<98;i++) {
            float d=unit(i*83+5);
            float progress=std::fmod(unit(i*23)+time*(.013f+d*.047f),1.f);
            float x=c.w*(1-progress);
            float y=c.h*(.16f+unit(i*61+9)*.84f) + 26*std::sin(progress*8+i) - progress*56;
            float a=std::sin(progress*PI)*(.28f+.64f*unit(i*19+2));
            c.line(x,y,x+1+d*d*6,y+.3f+2*d,1.1f+d,tint(i%4?Color{252,165,73,255}:ivory,a));
        }
        for(int i=0;i<25;i++) {
            float t=std::fmod(time*(.75f+.81f*unit(i*13))+unit(i*47),1.f);
            float vx=(unit(i*11)-.46f)*200,vy=-(unit(i*37)*99+14);
            float x=pointOfImpact.x+vx*t,y=pointOfImpact.y+t*(vy+110*t);
            if(y<pointOfImpact.y+5) c.line(x,y,x+vx*.025f,y+(vy+220*t)*.025f,1.8f,tint(amber,1-t*t));
        }
        EndBlendMode();
        c.fadeH(0,0,c.w*.61f,c.h,tint(ink,form?.87f:.65f),tint(ink,0));
        auto edge=tint(ink,form?.68f:.50f),air=tint(ink,0);
        DrawRectangleGradientEx({0,0,c.w*c.s*.61f,c.mid*c.s},air,edge,air,air);
        DrawRectangleGradientEx({0,c.mid*c.s,c.w*c.s*.61f,c.mid*c.s},edge,air,air,air);
        c.fadeV(0,c.h-122,c.w,122,tint(ink,0),tint(ink,.95f));
    }
};

#include "insignia.inl"
#include "kit_marks.inl"
#include "loadouts.inl"
#include "changelog.inl"

void title(const Canvas& c) {
    float x=c.left,y=c.mid;
    c.icon(Mark::Seal,x+26,y-231,57,amber);
    c.tag(format("OVERDRIVE   /   %s",updates[0].version),x+72,y-230,23,ivory,4);
    c.logo(x+2,y-170,801,tint(ink,.6f));
    c.logo(x,y-174,801,ivory);
}

void menuHeading(const Canvas& c,std::string_view caption,std::string_view heading,float y,Color accent=amber) {
    c.icon(Mark::Seal,c.left+19,y,43,accent);
    c.tag(caption,c.left+56,y,23,accent,2.3f);
    c.text(heading,c.left,y+74,86,ivory,0,0,false,690);
}
void button(const Canvas& c,const Row& row,bool hot) {
    auto r=row.r;
    float x=r.x, y=r.y+r.height/2;
    if(hot) {
        c.shard(x,r.y,r.width-22,r.height,24,amber);
        auto end=x+r.width-20;
        for(int i=0;i<3;i++) {
            auto off=8.f*i;
            c.line(end+off-23,r.y+r.height,end+off+1,r.y,4,tint(amber,.92f-i*.22f));
        }
        float arrow=x+r.width-77+3*pulse(4);
        c.line(arrow,y-7,arrow+7,y,2.5f,ink);
        c.line(arrow,y+7,arrow+7,y,2.5f,ink);
    }
    if(row.id==Item::Changelog){
        c.tag(updates[0].version,x+271,y,20,hot?ink:amber,.5f,.5f);
    }
    const bool assault=row.id==Item::Assault;
    if(assault && !hot) {
        c.shard(r.x,r.y,r.width-22,r.height,24,tint(amber,.13f));
        c.box(r.x,r.y,4,r.height,amber);
    }
    Color fg=hot?ink:assault?amber:ivory;
    if(row.id==Item::Changelog){
        const auto color=hot?ink:silver;
        for(float offset:{-9.f,0.f,9.f}){
            c.diamond(x+20,y+offset,4,color);
            c.box(x+27,y+offset-1.3f,offset==9.f?13.f:19.f,2.6f,color);
        }
    }else c.icon(row.mark,x+31,y,29,hot?ink:assault?amber:silver);
    c.text(row.caption,x+66,y,31,fg,1.5f,0,false,assault?r.width-157:0);
}
void fieldRow(const Canvas& c,const Row& row,bool hot,SessionForm& form,const Editor& editor,View v) {
    auto r=row.r;
    float x=r.x, cy=r.y+r.height/2;
    bool editing=editor.id==row.id;
    bool compact=v==View::Gallery;
    float align=compact?98.f:184.f;
    if(!compact || hot || editing) {
        c.box(x,r.y,r.width,r.height,tint(ink,hot?.79f:.59f));
        c.line(x,r.y+r.height,x+r.width,r.y+r.height,hot?3.f:1.f,hot?amber:dim);
    }
    if(compact && !hot && !editing) c.box(x,r.y,r.width,r.height,tint(silver,.06f));
    c.tag(row.caption,x+17,cy,21,hot?amber:silver,1.3f);
    float length=r.width-align-49;
    if(editing) editor.valueText(c,x+align,cy,length);
    else {
        auto& value=form.value(row.id);
        auto label=value.empty()?std::string(SessionForm::empty(row.id)):value;
        if(label.size()>22) label=label.substr(0,19)+"...";
        c.tag(label,x+align,cy,24,ivory,.6f,0,length);
    }
    c.icon(Mark::Edit,x+r.width-23,cy,18,hot?amber:dim);
}
void settings(const Canvas& c,const Row& row,bool hot,bool pad,const UiFrame& f) {
    const float x=row.r.x+27,y=row.r.y+row.r.height/2;
    const Color fg=hot?amber:ivory;
    if(row.id==Item::RunHistory) {
        const Color status=f.runHistory?aqua:silver;
        const auto r=row.r;
        c.box(r.x,r.y,r.width,r.height,tint(ink,hot?.82f:.57f));
        c.key("F8",x,y,fg);
        c.tag("RUN HISTORY",x+30,y-11,20,fg,1.3f);
        c.box(x+194,y-22,56,22,tint(status,.17f));
        c.tag(row.caption,x+222,y-11,19,status,.8f,.5f);
        c.text("Stats stay on this device",x+30,y+13,21,silver,0,0,false,240);
        return;
    }
    const bool audio=row.id==Item::Sound;
    c.key(audio?(pad?"X":"M"):(pad?"Y":"F11"),x,y,fg);
    c.tag(row.caption,x+(audio?25:35),y,20,fg,1.3f);
}

void inviteAction(const Canvas& c,const Row& row,bool hot,bool pad,bool copied,bool motion) {
    const auto r=row.r;
    const float y=r.y+r.height*.5f;
    const bool preparing=row.id==Item::Preparing;
    const Color accent=copied || preparing?aqua:amber;
    const bool filled=hot && !preparing;
    c.shard(r.x,r.y,r.width-9,r.height,23,filled?accent:tint(ink,.88f));
    if(!filled) {
        c.fadeH(r.x,r.y,r.width-32,r.height,tint(accent,hot?.18f:.11f),tint(accent,0));
        c.box(r.x,r.y,4,r.height,accent);
    }
    c.line(r.x+r.width-25,r.y+r.height,r.x+r.width-2,r.y,4,tint(accent,hot?.9f:.48f));
    c.icon(copied?Mark::Check:row.mark,r.x+39,y,36,filled?ink:accent);
    c.text(copied?"INVITE COPIED":row.caption,r.x+78,y,36,filled?ink:ivory,1,0,false,r.width-214);
    if(preparing) {
        for(int i=0;i<3;++i) {
            const float light=motion?.35f+.65f*(.5f+.5f*std::sin(float(GetTime())*4-i*1.4f)):1.f;
            c.diamond(r.x+r.width-103+18*i,y,8,tint(aqua,light));
        }
    } else if(hot || (!pad && row.id==Item::PasteInvite)) {
#ifdef __APPLE__
        constexpr auto paste="CMD+V";
#else
        constexpr auto paste="CTRL+V";
#endif
        c.key(pad?"A":row.id==Item::PasteInvite?paste:"ENTER",r.x+r.width-83,y,ivory);
    }
}
void clipboardControl(const Canvas& c,const Row& row,bool hot,const UiFrame& f) {
    bool copying=row.id==Item::Copy, full=hasAddress(f);
    auto r=row.r;
    Color text=hot?ink:ivory;
    float left=r.x,mid=r.y+r.height*.5f;
    if(copying) {
        c.box(left,r.y,r.width,r.height,tint(ink,.88f));
        c.line(left,r.y,left+r.width,r.y,1.5f,tint(silver,.51f));
        c.line(left,r.y+r.height,left+r.width,r.y+r.height,1.5f,tint(silver,.3f));
        c.tag("LOCAL",left+15,mid-18,20,dim,.6f);
        c.tag(full?f.localAddress:"Unavailable",left+87,mid-18,22,ivory,.3f,0,183);
        c.tag("UDP "+std::to_string(f.port),left+284,mid-18,21,silver,.4f);
        c.tag("KEY",left+15,mid+18,20,dim,.6f);
        c.tag(f.invite,left+87,mid+18,24,amber,1,0,293);
        left+=398;
    }
    float width=r.x+r.width-left;
    c.box(left,r.y,width,r.height,hot?amber:tint(ink,.75f));
    if(!hot) {
        c.box(left,r.y,3,r.height,amber);
        c.fadeH(left,r.y,width,r.height,tint(amber,.1f),tint(amber,.015f));
    }
    c.icon(copying?Mark::Host:Mark::Paste,left+29,mid,25,hot?ink:amber);
    c.text(copying?(full?"COPY INVITE":"COPY KEY"):"PASTE INVITE",left+52,mid,24,text,.75f,0,false,width-66);
}

void details(const Canvas& c,const UiFrame& f) {
    float x=c.left,y=c.mid;
    int room=roomOf(f.world);
    c.tag("RUN SEED    "+std::to_string(f.world.runSeed)+"   /   DISTRICT "+std::to_string(f.world.depth)+"   /   "+capitals(difficultyName(f.world.difficulty)),x,y-190,20,silver,1,0,666);
    c.tag(format("%02d   /   %02d",room+1,RoomCount),x,y-148,21,amber,1.5f);
    c.text(overdriveUi::sectorTitle(f.world,room),x+145,y-148,31,ivory);
}

void siegeEnding(const Canvas& c,const State& s) {
    const auto story=siegeEpilogue(s.trophies);
    const int count=std::popcount(unsigned(s.trophies)&63u);
    const Color signal=count==6?amber:count>=3?aqua:silver;
    const float x=c.w-731,top=c.mid-380,w=644;
    c.shard(x-32,top,w+78,297,16,tint(ink,.93f));
    c.fadeH(x-32,top,w+36,297,tint(signal,.11f),tint(signal,0));
    c.box(x-32,top,4,297,signal);
    c.icon(Mark::Host,x+16,top+45,36,signal);
    c.tag("CREW EPILOGUE",x+48,top+45,22,signal,2);
    c.text(story.title,x,top+110,60,ivory,1,0,false,w);
    c.text(story.line,x,top+173,25,ivory,.1f,0,false,w);
    c.line(x,top+212,x+w,top+212,1,tint(signal,.4f));
    overdriveUi::trophies(c,s,x+w*.5f,top+251,580);
}

const char* siegeChoices(const UiFrame& f) {
    if(f.host)return "Continue together or end the party for everyone.";
    if(f.dedicated)return "Anyone can continue. Walk Out leaves the party.";
    if(f.multiplayer)return "Walk Out to leave or stay with the host.";
    if(f.simulated)return "Continue to carry your build into the next district.";
    return "Leave with your Renown or carry your build onward.";
}

void results(const Canvas& c,const UiFrame& f,View view,bool pad) {
    const bool won=view==View::Victory;
    const auto& s=f.world;
    const auto d=localDiver(f);
    const auto* p=player(f);
    const auto& stats=profileFor(f);
    const auto theme=themeFor(s.seed);
    const bool siege=won && s.siege;
    const bool finish=siege || blackoutWon(s);
    const auto total=f.records && !f.simulated?f.records->runTicks():0u;
    const bool live=won && !f.serverClosed;
    const bool waiting=live && f.multiplayer && !f.host && !f.dedicated;
    const auto caption="DISTRICT "+std::to_string(s.depth)+"   /   "+capitals(themeName(theme))+"   /   "+capitals(difficultyName(s.difficulty));
    float x=c.left,y=c.mid;
    c.fadeH(0,0,973,c.h,tint(ink,.69f),tint(ink,0));
    if(siege) {
        menuHeading(c,caption,"MOTHERLAND FELL",y-348,amber);
        siegeEnding(c,s);
    }else if(finish){
        const auto circuit=format("CIRCUIT %02u   /   D%u   /   ",s.depth/4,s.depth)+capitals(difficultyName(s.difficulty));
        menuHeading(c,circuit,"BLACKOUT",y-348,gridUi::relay);
        for(int i=0;i<2;++i) {
            const float off=x+369+float(i)*22;
            c.line(off,y-245,off+24,y-305,9,i?amber:gridUi::relay);
        }
    }else menuHeading(c,caption,won?"DISTRICT CLEAR":capitals(diverName(d))+" FELL",y-348,won?aqua:life);
    c.tag(s.depth>1?format("D%u KILLS",s.depth):"KILLS",x,y-187,20,silver,.6f,0,138);
    c.tag(total?"RUN TIME":format("D%u TIME",s.depth),x+155,y-187,20,silver,.6f,0,171);
    c.tag("RUN RENOWN",x+345,y-187,20,amber);
    c.text(std::to_string(s.kills),x,y-146,39,ivory);
    c.text(clockTime(total?total:s.grid.ticks),x+155,y-146,39,ivory,0,0,false,165);
    c.text("+"+std::to_string(p?p->renown:0),x+345,y-146,39,amber,0,0,false,224);
    c.line(x,y-101,x+601,y-101,1,tint(silver,.31f));
    if(won && !siege && blackoutContract(s))gridUi::blackoutResult(c,s,c.w-558,y-62);
    if(live) {
        const auto next=s.depth+1;
        const auto name=capitals(themeName(themeFor(districtSeed(s.runSeed,next))));
        c.tag((finish && !siege?"NEXT CIRCUIT   /   ":"NEXT   /   ")+format("D%u   /   ",next)+name,x,y-62,24,aqua,1.4f,0,594);
        c.tag("WAVE 1   "+openingRange(clockRank(s),s.difficulty,roster(s),aiCount(s),gearBudget(s)),x,y-21,22,ivory,.3f,0,164);
        c.tag(format("FOE HP %d%%   DMG %d%%",threatLife(s),threatDamage(s)),
              x+178,y-21,22,ivory,.3f,0,244);
        c.tag(format("RENOWN %u%%",renownPercent(next,s.difficulty)),x+439,y-21,22,amber,.3f,0,173);
        if(siege) {
            c.text(format("Arcology Siege complete. +%u Renown earned.",arcologyReward),
                   x,y+19,23,ivory,.2f,0,false,609);
            c.text(siegeChoices(f),x,y+49,23,silver,.2f,0,false,609);
        }else if(finish) {
            c.text(f.simulated?"Circuit complete. Both relays are dark.":"Circuit complete. All earned Renown is yours.",
                   x,y+19,23,ivory,.2f,0,false,609);
            c.text(format(waiting?"The host can launch the siege for +%u Renown.":
                          "Assault Motherland. Win the siege for +%u Renown.",arcologyReward),
                   x,y+49,23,silver,.2f,0,false,609);
        }else{
            c.text("Keep your items, imprints and ranks. The clock carries on.",
                   x,y+19,23,silver,.2f,0,false,609);
            c.text("Restore full health. Reset Trace and Redline.",x,y+49,23,silver,.2f,0,false,609);
        }
        const auto carry=gridUi::lastDrive(s);
        if(carry!=Drive::None) {
            const float left=c.w-558;
            c.fadeH(left-24,y+4,517,86,tint(ink,.83f),tint(ink,.15f));
            gridUi::mark(c,carry,left+20,y+45,44,gridUi::jade);
            c.tag("NEXT DISTRICT   /   TEAM DRIVE",left+58,y+29,20,gridUi::jade,.6f);
            c.text(capitals(driveSpec(carry).name),left+58,y+60,30,ivory,.8f);
        }
    } else {
        c.tag(capitals(overdriveUi::sectorTitle(s,roomOf(s)))+"    /    SECTOR "+std::to_string(roomOf(s)+1),x,y-62,23,won?aqua:life,1.4f);
        c.text(f.rejoining?"Reconnecting to your party...":
              f.canRejoin?"Signal lost. Rejoin to keep playing.":
              f.serverClosed?"This session has ended.":f.dedicated?"Join another server to begin a new expedition.":
              f.multiplayer && !f.host?"Waiting for the host to start a new run.":"Your diver keeps all earned Renown.",
              x,y-12,25,silver,0,0,false,610);
    }
    if(waiting)c.text("Waiting for the host to continue.",x,y+191,25,amber);
    float l=c.w-558,r=c.w-87,ty=y+191;
    c.box(l-32,ty-48,r-l+61,196,tint(ink,.88f));
    c.box(l-32,ty-48,4,196,amber);
    if(f.simulated) {
        c.tag("PILOT RUN",l,ty,24,amber,2);
        c.text("Demo rewards stay in this expedition.",l,ty+52,24,ivory,.2f,0,false,r-l);
        c.tag("RUN SEED    "+std::to_string(s.runSeed)+format("    /    HOLD %s    %d ITEMS",pad?"RS":"I",p?itemTotal(*p):0),x,c.h-55,20,silver,1,0,592);
        return;
    }
    drawInsignia(c,d,stats.rank(d),l+28,ty+10,57);
    c.tag(capitals(diverName(d))+"  /  RANK "+std::to_string(stats.rank(d)),l+70,ty,21,amber,1.1f,0,232);
    c.tag(capitals(stats.title(d)),r,ty,20,ivory,.3f,1,158);
    c.tag(std::to_string(stats.earned(d))+" / "+std::to_string(stats.nextGoal(d))+" RENOWN",l+70,ty+38,20,ivory,.4f,0,r-l-70);
    c.box(l,ty+66,r-l,5,tint(dim,.42f));
    c.box(l,ty+66,(r-l)*rankProgress(stats,d),5,amber);
    std::string note=(f.unlockedSwaps&2)?"ULTIMATE SWAP UNLOCKED   /   LOADOUT":
        (f.unlockedSwaps&1)?"MOBILITY SWAP UNLOCKED   /   LOADOUT":
        f.justUnlocked?capitals(kitFor(d,true).name)+" UNLOCKED   /   MAIN MENU > LOADOUT":
        !stats.unlocked(d)?capitals(kitFor(d,true).name)+" KIT AT 100 RENOWN":
        stats.rank(d)==2?"NEXT   /   MOBILITY SWAP AT 250":
        stats.rank(d)==3?"NEXT   /   ULTIMATE SWAP AT 500":
        "BEST DEPTH  "+std::to_string(stats.bestDepth(d))+"    /    CLEARS  "+std::to_string(stats.clears(d));
    if(f.justUnlocked || f.unlockedSwaps) {
        const int abilityIndex=f.unlockedSwaps&2?2:f.unlockedSwaps?1:0;
        c.fadeH(l-11,ty+81,r-l+18,52,tint(aqua,.14f),tint(aqua,0));
        kitMark(c,d,true,abilityIndex,l+19,ty+107,39,aqua);
        c.text(note,l+51,ty+106,23,aqua,.2f,0,false,r-l-48);
    } else c.tag(note,l,ty+106,20,silver,.15f,0,r-l);
    c.tag("RUN SEED    "+std::to_string(s.runSeed)+format("    /    HOLD %s    %d ITEMS",pad?"RS":"I",p?itemTotal(*p):0),x,c.h-55,20,silver,1,0,592);
}

#include "imprints.inl"
#include "gallery.inl"
#include "circuit_ui.inl"

constexpr float partyRow=28;
#include "focus_ui.inl"

// A split crew can leave three diver arrows at exactly the same bearing.
// Keep the road fixed, then slide each seat along its own screen edge.
struct Bearings {
    // Three remote seats plus the two relays in a Blackout fight.
    std::array<Vector2,MaxPlayers+1> occupied{};
    int count{};
    bool focusRow{};
    Vector2 place(Vector2 home,float w,float h) {
        if(count>=int(occupied.size()))return home;
        const bool side=home.x<88 || home.x>w-88;
        for(int i:{0,1,-1,2,-2,3,-3,4,-4,5,-5,6,-6}) {
            auto a=home;
            if(side)a.y+=i*37;
            else a.x+=i*61;
            if(a.x<60 || a.x>w-60 || a.y<205 || a.y>h-205)continue;
            if(focusRow && a.x>w-383 && a.y<251)continue;
            bool clear=true;
            for(int j=0;j<count;++j)
                if(std::abs(a.x-occupied[j].x)<59 && std::abs(a.y-occupied[j].y)<35)clear=false;
            if(clear){occupied[count++]=a;return a;}
        }
        return home;
    }
};
float beaconTop(const State& s) {
    // A street objective and a radio call can share the top edge. Keep the
    // entire radio icon (42 px above its anchor) clear of the second band.
    return overdriveUi::onStreet(s) && s.call.phase!=CallPhase::Quiet?205.f:143.f;
}
void beacon(const Canvas& c,const State& s,Vector2 p,Color color,bool small=false,int slot=-1,Bearings* crew=nullptr,bool relay=false) {
    // Clamp in normalized screen coordinates so chevrons respect the HUD margins.
    float dx=p.x-c.w*.5f,dy=p.y-c.mid;
    float margin=crew || dy>0?222.f:beaconTop(s);
    float f=std::max(std::abs(dx)/(c.w*.5f-76),std::abs(dy)/(c.mid-margin));
    if(f<1) return;
    float radius=std::sqrt(dx*dx+dy*dy);
    float ux=dx/radius,uy=dy/radius;
    float x=c.w*.5f+dx/f+ux*pulse(5)*6,y=c.mid+dy/f+uy*pulse(5)*6;
    if(crew) {
        const auto at=crew->place({x,y},c.w,c.h);
        x=at.x;y=at.y;
    }
    float size=small?11.f:17.f;
    auto wing=[&](float sign,Color fg,float thickness) {
        c.line(x,y,x-size*(ux+sign*uy*.66f),y-size*(uy-sign*ux*.66f),thickness,fg);
    };
    wing(1,ink,7); wing(-1,ink,7);
    wing(1,color,3.5f); wing(-1,color,3.5f);
    if(slot>=0) {
        const bool ai=aiSeat(s,slot);
        const float cx=x-ux*36,cy=y-uy*36;
        if(ai) {
            c.box(cx-30,cy-11,60,22,tint(ink,.91f));
            aiVisor(c,cx-17,cy,color);
        }else c.box(cx-15,cy-11,30,22,tint(ink,.85f));
        c.tag(seatLabel(slot,ai),cx+(ai?11:0),cy,19,ivory,.6f,.5f,33);
    }
    else if(relay) {
        const auto center=c.xy(x-ux*32,y-uy*32);
        DrawCircleV(center,13*c.s,tint(ink,.93f));
        DrawRing(center,7*c.s,10*c.s,0,360,24,color);
    } else if(!small) c.diamond(x-ux*26,y-uy*26,8,color);
}
void bar(const Canvas& c,float x,float y,float width,float height,float amt,Color color,float trail=0) {
    c.box(x-2,y-2,width+4,height+4,tint(ink,.86f));
    c.box(x,y,width,height,tint(silver,.15f));
    if(trail>amt) c.box(x,y,width*trail,height,ivory);
    if(amt>0) c.box(x,y,width*amt,height,color);
}

struct AllyPlate {
    Vector2 home{},head{},at{};
    bool active{},visible{},revive{};
    Rectangle bounds(Vector2 a) const {
        const float half=revive?61.f:36.f;
        return {a.x-half,a.y-27,half*2,revive?62.f:34.f};
    }
};

// Work in logical HUD pixels. Remember displacements, never absolute screen
// coordinates, so camera motion does not introduce any tracking lag.
struct AllyLayout {
    std::array<Vector2,MaxPlayers> offset{};
    void place(std::array<AllyPlate,MaxPlayers>& plates,float width,float height,bool boss,bool charge=false,
               bool offer=false,Rectangle prompt={},Rectangle teamHint={}) {
        std::array<Rectangle,2*MaxPlayers+7> blocked{};
        int count=0;
        if(prompt.width>0)blocked[count++]=prompt;
        if(teamHint.width>0)blocked[count++]=teamHint;
        blocked[count++]={0,0,446,163};
        blocked[count++]={width-352,0,352,240};
        blocked[count++]={width-509,0,157,101};
        if(charge) blocked[count++]={width-365,height-214,365,42};
        if(offer)blocked[count++]={width*.5f-282,0,564,120};
        else if(boss)blocked[count++]={width*.5f-350,0,700,165};
        for(auto& t:plates) if(t.active) {
            float r=std::clamp((t.head.y-t.home.y)*.42f,10.f,30.f);
            blocked[count++]={t.head.x-r,t.head.y-r,2*r,2*r};
        }
        // Fixed seat priority avoids swaps as divers cross each other. At each
        // height, the nearest free position is either home or an obstacle edge.
        for(int i=0;i<MaxPlayers;i++) {
            auto& t=plates[i];
            auto& last=offset[i];
            if(!t.visible) { last={}; continue; }
            auto box=t.bounds({});
            float best=1e20f;
            auto row=[&](float y) {
                y=std::clamp(y,42.f,height-172-(box.y+box.height));
                auto tryAt=[&](float x) {
                    x=std::clamp(x,14-box.x,width-14+box.x);
                    float dx=x-t.home.x,dy=y-t.home.y;
                    float sx=dx-last.x,sy=dy-last.y;
                    // Prefer going sideways. Use the last offset to break near
                    // ties, but restore an unobstructed original anchor at once.
                    float cost=dx*dx+4*dy*dy;
                    if(cost>0) cost+=.38f*(sx*sx+4*sy*sy);
                    if(cost>=best) return;
                    auto rect=t.bounds({x,y});
                    for(int n=0;n<count;++n) if(CheckCollisionRecs(rect,blocked[n])) return;
                    best=cost;
                    t.at={x,y};
                };
                tryAt(t.home.x);
                for(int n=0;n<count;++n) {
                    auto b=blocked[n];
                    if(y+box.y>=b.y+b.height || y+box.y+box.height<=b.y) continue;
                    tryAt(b.x+box.x-1);
                    tryAt(b.x+b.width-box.x+1);
                }
            };
            row(t.home.y);
            for(int n=0;n<count && best>0;++n) {
                auto b=blocked[n];
                row(b.y-box.y-box.height-1);
                row(b.y+b.height-box.y+1);
            }
            last={t.at.x-t.home.x,t.at.y-t.home.y};
            auto b=t.bounds(t.at);
            blocked[count++]={b.x-7,b.y-7,b.width+14,b.height+14};
        }
    }
};

std::string guardianOpening(const State& s,const Enemy& e) {
    return guardianVulnerable(s,e)?format("OPEN +%d%%",guardianRecoveryBonus):std::string{};
}

void guardianBar(Canvas c,const State& s,const Enemy& e) {
    const float x=c.w*.5f;
    const auto name=overdriveUi::bossTitle(s);
    const int count=waveMultiplier(s.difficulty);
    if(count>1) {
        // The array is compacted when bodies fade. Sort by stable spawn ID
        // so the gauges follow the same order on the host and every guest.
        std::array<const Enemy*,maxGuardians> live{};
        int n=0;
        for(int i=0;i<s.enemyCount && n<count;++i) {
            const auto& b=s.enemies[i];
            if(b.kind!=EnemyKind::Boss || b.hp<=0)continue;
            int j=n++;
            while(j>0 && live[j-1]->id>b.id){live[j]=live[j-1];--j;}
            live[j]=&b;
        }
        c.text(name,x-73,44,31,ivory,1.8f,.5f,false,353);
        c.shard(x+118,26,134,36,10,life);
        c.tag(format("%d / %d LIVE",n,count),x+185,44,22,ink,.7f,.5f,119);
        const float stride=516.f/float(count), width=stride-10.f;
        for(int j=0;j<count;++j) {
            const auto* b=live[j];
            const bool open=b && guardianVulnerable(s,*b);
            const float left=x-253+stride*j;
            bar(c,left,71,width,10,b?fraction(b->hp,b->maxHp):0.f,open?amber:life);
            if(open)c.diamond(left+.5f*width,76,13,ivory);
        }
        return;
    }
    const auto opening=guardianOpening(s,e);
    if(opening.empty()) {
        c.text(name,x,44,33,ivory,3.8f,.5f,false,505);
    } else {
        // Keep the health and break marks stationary. The opening occupies
        // only the name row, leaving the Blackout objective below it clear.
        c.text(name,x-93,44,32,ivory,1.7f,.5f,false,320);
        c.shard(x+80,24,177,39,12,amber);
        c.shadowText=false;
        c.tag(opening,x+164,44,27,ink,.8f,.5f,150);
    }
    bar(c,x-253,71,506,9,fraction(e.hp,e.maxHp),life);
    c.diamond(x-264,75,10,life);
    c.diamond(x+264,75,10,life);
    for(int stage=1;stage<3;stage++) c.box(x-253+stage*(506.f/3)-1,70,3,11,ink);
}

Rectangle teamPrompt(const Canvas& c,const Player& p,int link) {
    if(p.hp<=0)return overdriveUi::rescueArea(c);
    if(link>=0)return {c.w-430,c.h-275,394,49};
    return {};
}
constexpr Color statusHue(Affix);
void statusGlyph(const Canvas&,Affix,float,float,float,Color);
void worldBars(const Canvas& c,const UiFrame& f,bool pad,AllyLayout& allies,bool survey,float holdEstimate,int link) {
    const auto& s=f.world;
    auto p=player(f);
    if(!p || f.camera.fovy<=0) return;
    auto project=[&](Vec2 pos,float h) {
        auto a=GetWorldToScreen({pos.x,h,pos.z},f.camera);
        return Vector2{a.x/c.s,a.y/c.s};
    };
    auto visible=[&](Vector2 a){return a.x>18 && a.y>70 && a.x<c.w-18 && a.y<c.h-97;};
    const auto hint=gridUi::interaction(f);
    Bearings bearings;
    bearings.focusRow=!survey && focusUi::available(f);
    Rectangle prompt{};
    if(!survey && s.phase==RunPhase::Travel) {
        auto point=project(s.objective,.42f);
        beacon(c,s,point,amber,false,-1,&bearings);
        gridUi::guide(c,f,hint);
        if(siteOpen(s) && (hint.showHold() || hint.stop))
            prompt=gridUi::panelHint(c,s,hint,project(f.map.sites[s.room-1].center,.1f),pad,holdEstimate);
    }
    if(!survey && s.grid.raidTicks && s.room>0 && s.room<RoomCount) {
        const auto& site=f.map.sites[s.room-1];
        const bool live=raidOccupied(s,f.map);
        const Color rim=live?aqua:amber;
        // Match the exact authority radius. Breaks keep this ring distinct
        // from filled enemy telegraphs on the same floor.
        constexpr float stride=6.2831853f/64.f;
        for(int i=0;i<64;++i) {
            const auto a=project(site.center+dir(i*stride)*raidReach(site),.07f);
            const auto b=project(site.center+dir((i+.71f)*stride)*raidReach(site),.07f);
            c.line(a.x,a.y,b.x,b.y,4,tint(ink,.52f));
            c.line(a.x,a.y,b.x,b.y,2,tint(rim,live?.65f:.95f));
        }
        if(!live) {
            const auto center=project(site.center,.25f);
            if(visible(center)) {
                c.diamond(center.x,center.y,22,ink);
                c.diamond(center.x,center.y,14,amber);
            } else beacon(c,s,center,amber,false,-1,&bearings);
        }
    }
    if(!survey && blackoutLive(s)) {
        gridUi::blackoutPrompt(c,s,f.map);
        for(int i=0;i<2;++i)if(!(s.grid.relays&(1u<<i)))
            beacon(c,s,project(relayPoint(f.map,i),.1f),
                   relayThreatened(s,f.map,i)?ivory:gridUi::relay,false,-1,&bearings,true);
    }
    const auto body=DiverBounds::project(f.camera,*p);
    bool bossBar=false;
    for(int i=0;i<s.enemyCount;i++) {
        const auto& e=s.enemies[i];
        if(e.hp<=0 || e.action==EnemyAction::Dead) continue;
        bool boss=e.kind==EnemyKind::Boss;
        if(boss && !bossBar) {
            bossBar=true;
            guardianBar(c,s,e);
        }
        bool elite=e.kind==EnemyKind::Elite;
        const bool radio=s.call.marks(e.id);
        const float height=healthBarY(e.kind);
        auto obj=project(e.pos,height);
        const bool captain=s.grid.raidTarget && s.grid.raidTarget==e.id;
        const bool important=radio || captain || elite || boss || (p->focus==e.id && p->trait>0);
        const float lifted=body.strip(obj,captain?112.f:important?65.f:25.f,c.s,important?45.f:0.f);
        if(!important && lifted!=obj.y)continue;
        obj.y=lifted;
        if((radio || captain) && (obj.y<beaconTop(s) || obj.y>c.h-222 || obj.x<76 || obj.x>c.w-76)) {
            beacon(c,s,obj,amber);
            continue;
        }
        if(!visible(obj)) {
            if(boss || elite || s.remaining<=3) beacon(c,s,project(e.pos,.5f),boss||elite?orange:life,true);
            continue;
        }
        if(captain) {
            const bool marked=e.affix!=Affix::None;
            const float x=std::clamp(obj.x,121.f,c.w-121);
            const float left=x-(marked?112.f:54.f);
            c.shard(left,obj.y-37,marked?224.f:108.f,27,6,tint(ink,.94f));
            c.shard(left,obj.y-37,108,27,5,amber);
            c.tag("CAPTAIN",left+54,obj.y-23,19,ink,.8f,.5f,97);
            if(marked) {
                const auto hue=statusHue(e.affix);
                statusGlyph(c,e.affix,x+12,obj.y-23,7.7f,hue);
                c.tag(affixName(e.affix),x+26,obj.y-23,18,hue,.6f,0,78);
            }
            c.diamond(obj.x,obj.y-10,10,amber);
            bar(c,obj.x-62,obj.y,124,7,fraction(e.hp,e.maxHp),amber);
            continue;
        }
        if(radio){
            c.shard(obj.x-18,obj.y-42,36,34,8,tint(ink,.91f));
            c.icon(Mark::Host,obj.x,obj.y-25,28,amber);
            c.diamond(obj.x,obj.y-7,9,amber);
            bar(c,obj.x-44,obj.y,88,6,fraction(e.hp,e.maxHp),amber);
            continue;
        }
        if(boss && waveMultiplier(s.difficulty)>1) {
            const bool open=guardianVulnerable(s,e);
            bar(c,obj.x-55,obj.y,110,7,fraction(e.hp,e.maxHp),open?amber:life);
            if(open)c.tag(guardianOpening(s,e),obj.x,obj.y-16,19,amber,.4f,.5f,126);
            continue;
        }
        if(boss || (!elite && e.hp>=e.maxHp && e.hurt<=0)) continue;
        float w=elite?91.f:47.f;
        Color color=elite?amber:e.corrupted>0?violet:e.burning>0?orange:life;
        bar(c,obj.x-w/2,obj.y,w,elite?6.f:4.f,fraction(e.hp,e.maxHp),color);
        if(elite) c.diamond(obj.x-w/2-9,obj.y+3,7,amber);
    }
    // The survey shows every diver on the map. A second set of world
    // labels here would run through the Trace clock and the inventory.
    if(survey)return;
    if(bearings.focusRow)prompt=focusUi::draw(c,f,pad,project);
    std::array<AllyPlate,MaxPlayers> plates{};
    for(int i=0;i<MaxPlayers;++i) if(s.players[i].active) {
        auto& other=s.players[i];
        auto& t=plates[i];
        bool down=other.hp<=0;
        t.active=true;
        t.home=project(other.pos,down?1.4f:2.39f);
        t.head=project(other.pos,down?.73f:1.87f);
        if(i==f.localSlot) continue;
        t.revive=(hint.rescues&(1u<<i))!=0;
        t.visible=visible(t.home);
        if(!t.visible)beacon(c,s,t.home,down?life:diverMark(f.localSlot,i),false,i,&bearings);
    }
    allies.place(plates,c.w,c.h,bossBar || overdriveUi::centerBusy(s),*kit(p->diver).resource!=0,
                 s.phase==RunPhase::Travel,prompt,teamPrompt(c,*p,link));
    // Leaders go underneath all nameplates. Isolated labels keep the original silhouette.
    for(int i=0;i<MaxPlayers;++i) if(plates[i].visible) {
        auto& t=plates[i];
        auto d=allies.offset[i];
        if(d.x*d.x+d.y*d.y<100) continue;
        float x=std::clamp(t.head.x,t.at.x-31,t.at.x+31),y=t.at.y+6;
        float target=t.head.y-7;
        c.line(x,y,t.head.x,target,3,tint(ink,.64f));
        c.line(x,y,t.head.x,target,1.3f,tint(diverMark(f.localSlot,i),.83f));
    }
    for(int i=0;i<MaxPlayers;++i) if(plates[i].visible) {
        auto& other=s.players[i];
        bool down=other.hp<=0;
        auto obj=plates[i].at;
        Color coat=diverMark(f.localSlot,i);
        const bool ai=aiSeat(s,i);
        if(showAllyBar(s,i))
            bar(c,obj.x-34,obj.y,68,5,down?fraction(other.revive,1):fraction(other.hp,other.maxHp),down?amber:aqua);
        if(ai) {
            c.shard(obj.x-35,obj.y-27,70,22,6,tint(ink,.91f));
            aiVisor(c,obj.x-20,obj.y-16,coat);
        }else{
            c.box(obj.x-23,obj.y-27,46,21,tint(ink,.68f));
            c.diamond(obj.x-15,obj.y-16,7,coat);
        }
        c.tag(seatLabel(i,ai),obj.x+(ai?10:7),obj.y-16,19,ivory,.6f,.5f,33);
        if(plates[i].revive) {
            c.box(obj.x-61,obj.y+13,122,22,tint(ink,.82f));
            c.tag(pad?"B   REVIVE":"E   REVIVE",obj.x,obj.y+24,21,amber,1.2f,.5f);
        }
    }
    if(hint.cache>=0) {
        const auto& item=s.pickups[hint.cache];
        auto where=project(item.pos,1.45f);
        c.box(where.x-93,where.y-17,186,34,tint(ink,.88f));
        c.tag(pad?"B   OPEN CACHE":"E   OPEN CACHE",where.x,where.y,21,amber,.7f,.5f);
    }
    gridUi::offer(c,s,hint);
    if(f.multiplayer && siteOpen(s) && humanCount(s)>1)gridUi::calls(c,f,pad);
}

Rectangle partyBackdrop(const UiFrame& f,float width) {
    if(!f.multiplayer && !aiCount(f.world)) return {};
    auto me=player(f);
    int rows=roster(f.world)-(me && me->active?1:0);
    // Keep the edge steady across ping changes and expand for the timeout icon.
    float left=rows?352.f:waitingForHost(f)?335.f:f.dedicated?317.f:275.f;
    return {width-left,76,left-34,rows?36+partyRow*rows:32.f};
}

// The last defender falls before the clear resolves. Show the deployment
// gap and the clear as distinct states, including on the road to the boss.
std::string combatObjective(const State& s) {
    const int room=roomOf(s);
    const int count=s.remaining+s.reinforcements;
    if(s.grid.raid && room>0) {
        if(s.grid.raidTicks)return format("Hold the pad   /   0:%02d left",(s.grid.raidTicks+59)/60);
        if(s.grid.raidTarget)return "Kill the marked captain";
        const auto prize=driveSpec(routeDrive(s,room-1)).name;
        if(s.remaining<=0)return s.reinforcements>0?"More guards inbound":format("Extracting %s",prize);
        return format("Kill %d to steal %s",count,prize);
    }
    if(blackoutLive(s))return gridUi::severed(s)==2?"Blackout   2/2   /   Shield down":
        format("Blackout   %d/2   /   Boss shield %d%%",gridUi::severed(s),int((1-guardianDamageScale(s))*100));
    if(count<=0) {
        if(s.wave<=0)return "Clear the sector";
        return s.wave<s.waveTotal?"Next wave incoming":"Securing sector";
    }
    if(s.remaining<=0)return format("Wave %d / %d    %d inbound",std::max(1,s.wave),s.waveTotal,s.reinforcements);
    auto label=format("Wave %d / %d    %d left",std::max(1,s.wave),s.waveTotal,count);
    if(s.reinforcements>0)label+=format("   (%d inbound)",s.reinforcements);
    return label;
}

void mission(const Canvas& c,const UiFrame& f,bool pad,const ImprintAtlas* atlas,bool survey,int link) {
    auto& s=f.world;
    float x=46;
    int room=roomOf(s);
    const bool raid=s.grid.raid && room>0;
    const bool blackout=gridUi::blackoutRoad(s,room-1);
    const auto goal=blackoutLive(s) || (blackout && raid)?gridUi::relay:raid?gridUi::copper:amber;
    c.tag(raid?format("%c",'A'+room-1):format("%02d",room+1),x,52,26,goal,1);
    c.line(x+38,41,x+32,63,2,dim);
    const auto raidName=s.grid.raidTicks?"Survival":s.grid.raidTarget?"Bounty":
                        s.vaultRoad==room?"Vault raid":blackout?"Blackout raid":"Sweep";
    c.text(raid?raidName:overdriveUi::sectorTitle(s,room),x+52,52,34,ivory,.7f);
    c.tag("D"+std::to_string(s.depth)+"  /  "+capitals(themeName(themeFor(s.seed)))+"  /  "+capitals(difficultyName(s.difficulty)),x,21,18,silver,.55f,0,388);
    const bool paused=s.grid.raidTicks && !raidOccupied(s,f.map);
    if(s.grid.raidTicks) {
        const auto timeColor=paused?amber:aqua;
        bar(c,x,76,300,7,float(s.grid.raidTicks)/raidDuration,timeColor);
        for(int i:{1,2})c.box(x+100*i-1,75,3,9,ink);
    } else for(int i=0;i<RoomCount;i++) c.shard(x+49*i,77,45,4,3,i<room-s.skipped?aqua:i==room?goal:tint(dim,.42f));
    std::string objective;
    if(s.phase==RunPhase::Travel && s.grid.rallyTicks) {
        if(s.grid.rallyTicks==1 && s.grid.hold)objective="Gate ready. Finish the hold!";
        else objective=format("Fight in %.1fs   /   Gather to start now",((s.grid.rallyTicks+5)/6)*.1f);
    }
    else if(s.phase==RunPhase::Travel) {
        const char* route=siteOpen(s)?(blackout?"Gold skips Blackout":"Gold skips raid"):"Gold to advance";
        if(s.grid.hold)objective="Hold to start the raid";
        else if(s.remaining)objective=format("Hunt %d   /   %s",s.remaining,route);
        else objective=format("Patrol in %ds   /   %s",std::max(1,(s.patrolTicks+59)/60),route);
    }
    else if(s.phase==RunPhase::Choice) objective="Sector cleared";
    else if(paused)objective=format("Return to pad   /   0:%02d paused",(s.grid.raidTicks+59)/60);
    else objective=combatObjective(s);
    const Color objectiveColor=s.grid.raidTicks?(paused?amber:aqua):
        (raid || blackoutLive(s) || s.phase==RunPhase::Travel?goal:silver);
    if(!f.multiplayer || s.tick)c.text(objective,x,107,24,objectiveColor,.4f,0,false,395);
    if(auto self=player(f);self && !survey && !inLobby(f) && !waitingForHost(f)) {
        c.key(pad?"RS":"I",x+14,141,aqua);
        c.tag(format("ITEMS %d",itemTotal(*self)),x+41,141,20,aqua,.4f,0,112);
        if(s.room==RoomCount-1 && s.phase==RunPhase::Combat)
            c.tag(format("+%d PER BOSS",bossLoot(s.difficulty,s.runTicks)),x+163,141,20,amber,.55f,0,211);
        else if(canSummon(s)) {
            bool local=leaderSlot(s)==f.localSlot;
            auto prompt=s.summonTicks?(s.room==RoomCount-1?"CALLING BOSS":"SKIP SECTORS"):local?(pad?"HOLD LB + LS   CALL BOSS":"HOLD B   CALL BOSS"):"LEADER CAN CALL BOSS";
            c.tag(prompt,x+160,141,20,s.summonTicks?orange:local?amber:silver,.45f,0,231);
            if(s.summonTicks)bar(c,x+160,154,210,4,float(s.summonTicks)/summonDuration,orange);
        }
    }
    if(auto self=player(f);self && self->risk>=0) {
        const float riskY=survey?141.f:178.f;
        imprint::symbol(c,imprint::downsides[std::clamp(self->risk,0,contractCount-1)],x+14,riskY,26,imprint::red,atlas);
        c.text(imprint::compactRiskText(self->risk),x+36,riskY,22,ivory,.1f,0,false,202);
        imprint::symbol(c,StatGlyph::Renown,x+264,riskY,25,imprint::gold,atlas);
        c.tag("+50%",x+284,riskY,21,imprint::gold,.3f,0,67);
    }
    if(survey)return;
    gridUi::clock(c,s,c.w-497,45,inLobby(f)||waitingForHost(f)||s.phase==RunPhase::Choice);
    c.key(pad?"VIEW":"TAB",c.w-125,50,silver);
    c.tag("MAP",c.w-48,50,21,silver,1.2f,1);
    const int bots=aiCount(s);
    if(f.multiplayer || bots) {
        if(waitingForHost(f)) {
            float age=std::min(99.9f,f.snapshotAge);
            c.icon(Mark::Host,c.w-315,92,22,tint(amber,.62f+.38f*pulse()));
            c.tag(format("WAITING FOR %s   %.1f s",f.dedicated?"SERVER":"HOST",age),c.w-48,92,20,amber,.4f,1,247);
        } else {
            const auto* role=f.dedicated?"DEDICATED":f.host?"HOST":"CO-OP";
            const auto info=!f.multiplayer?format("SOLO   +   %d AI",bots):
                bots?format("%s   %dP + %d AI   %d ms",role,humanCount(s),bots,f.ping):
                     format("%s   %d/4    %d ms",role,humanCount(s),f.ping);
            c.tag(info,c.w-48,92,20,aqua,.6f,1,260);
        }
        float dy=127;
        for(int i=0;i<MaxPlayers;++i) if(i!=f.localSlot && s.players[i].active) {
            auto& mate=s.players[i];
            const bool ai=aiSeat(s,i);
            if(i==link) {
                c.fadeH(c.w-340,dy-12,181,24,tint(amber,.22f),tint(amber,0));
                c.icon(Mark::Power,c.w-323,dy,22,amber);
            }
            if(ai)aiVisor(c,c.w-295,dy,diverMark(f.localSlot,i));
            else c.icon(kit(mate.diver).weapon,c.w-295,dy,23,diverMark(f.localSlot,i));
            c.tag(seatLabel(i,ai),c.w-274,dy,20,i==link?amber:silver,.5f,0,36);
            c.text(capitals(diverName(mate.diver)),c.w-233,dy,19,ivory,.6f,0,false,74);
            bar(c,c.w-151,dy-3,103,6,fraction(mate.hp,mate.maxHp),mate.hp>0?aqua:life);
            if(mate.hp<=0) c.icon(Mark::Heart,c.w-115,dy,24,life);
            dy+=partyRow;
        }
    }
}
void ability(const Canvas& c,float x,float y,Mark markId,Color color,const char* binding,
             std::string_view name,float remaining,float total,float needed=0,const Player* diver=nullptr) {
    bool enough=needed<=0;
    bool ready=remaining<=0 && enough;
    Color accent=ready?color:dim;
    c.diamond(x,y,54,tint(ink,.87f));
    c.diamond(x,y,49,tint(accent,.62f));
    c.diamond(x,y,46,ink);
    const auto pigment=ready?color:tint(dim,.29f);
    if(diver) {
        const bool dash=markId==Mark::Dash;
        kitMark(c,diver->diver,dash?diver->altMobility():diver->alternate,dash?1:0,x,y,39,pigment);
    }else c.icon(markId,x,y,39,pigment);
    if(remaining>0) {
        c.tag(format("%.1f",std::ceil(remaining*10)/10),x,y,24,ivory,0,.5f);
        float progress=4*(1-fraction(remaining,total));
        constexpr float radius=35;
        Vector2 tips[]={{x,y-radius},{x+radius,y},{x,y+radius},{x-radius,y},{x,y-radius}};
        for(int i=0;i<4 && i<progress;++i) {
            auto a=tips[i],b=tips[i+1];
            float t=std::min(1.f,progress-i);
            c.line(a.x,a.y,a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,3,color);
        }
    } else if(!enough) c.tag(format("%.0f",needed),x,y,24,aqua,0,.5f);
    c.text(name,x,y-54,21,silver,1.1f,.5f,false,96);
    c.key(binding,x,y+54,accent);
}
void loadout(const Canvas& c,const UiFrame& f,const Player& p,bool pad,float trail,bool survey=false) {
    float x=48,y=c.h-89;
    int element=std::clamp(static_cast<int>(p.element),0,2);
    const bool mage=p.diver==Diver::Mote;
    constexpr Color schools[]={{114,227,255,255},violet,amber};
    constexpr const char* names[]={"FROST","GRAVITY","PRISM"};
    Color color=mage?schools[element]:elemColor[element];
    auto info=kit(p.diver);
    float cost=diverCastCost(p.diver);
    kitMark(c,p.diver,p.alternate,0,x+18,y-36,39,amber);
    c.text(capitals(diverName(p.diver)),x+48,y-36,29,ivory,1.6f);
    c.tag(format("LV %02d",p.level),x+183,y-36,20,amber,.8f);
    c.tag(format("%.0f / %.0f",std::ceil(std::max(0.f,p.hp)),p.maxHp),x+360,y-36,23,ivory,0,1);
    bar(c,x,y,360,15,fraction(p.hp,p.maxHp),life,trail);
    for(float k=25;k<p.maxHp && k<1000;k+=25) c.box(x+360*k/p.maxHp,y,2,15,tint(ink,.68f));
    bar(c,x,y+26,291,8,fraction(p.energy,p.maxEnergy),aqua);
    for(float k=cost;cost>0 && k<p.maxEnergy && k<1000;k+=cost) c.box(x+291*k/p.maxEnergy,y+26,2,8,ink);
    c.tag(format("%.0f",p.energy),x+360,y+30,21,aqua,.5f,1);
    if(survey)return;
    if(p.hp<=0) {
        const float top=overdriveUi::rescueArea(c).y;
        c.shard(c.w*.5f-116,top+3,232,43,10,tint(ink,.86f));
        c.text("DOWNED",c.w*.5f,top+26,45,life,2,.5f);
        overdriveUi::downedPrompt(c,f,pad);
        bar(c,c.w*.5f-119,top+87,238,8,fraction(p.revive,1),amber);
        return;
    }
    // Element selector and actions, separated by a single baseline.
    float start=c.w-685;
    c.tag(mage?names[element]:elemName[element],start+89,y-62,23,color,1.1f,.5f);
    for(int i=0;i<3;++i) {
        float xx=start+25+i*64;
        Color fg=i==element?color:silver;
        auto id=static_cast<Mark>(static_cast<int>(mage?Mark::Frost:Mark::Arc)+i);
        if(i==element) {
            c.diamond(xx,y-12,42,tint(fg,.33f));
            c.diamond(xx,y-12,39,ink);
        }
        c.icon(id,xx,y-12,i==element?39.f:29.f,fg);
        if(pad) {
            c.box(xx-9,y+29,18,6,tint(dim,.66f));
            c.box(xx-3,y+23,6,18,tint(dim,.66f));
            c.box(xx-3+(i-1)*6,y+29-(i==1?6.f:0.f),6,6,fg);
        } else c.tag(std::to_string(i+1),xx,y+32,19,fg,0,.5f);
    }
    c.line(start+205,y-62,start+205,y+40,1,tint(dim,.48f));
    if(p.diver==Diver::Mote) {
        const auto tip=p.element==Element::Arc?"CHILL   /   FREEZE   /   SHATTER":
                       p.element==Element::Fire?"PULL FOES INTO STARFALL":"SPLIT BOLTS BETWEEN FOES";
        c.tag(tip,start+368,y-103,20,p.element==Element::Fire?violet:p.element==Element::Arc?aqua:amber,.55f,.5f,318);
    } else if(*info.resource) {
        // Pressure and rail cells augment a power. Empty chambers must not
        // gray it out when the diver still has enough energy for a base cast.
        int charge=std::min<int>(p.charge,3);
        Color glow=charge==3?info.accent:silver;
        c.tag(info.resource,start+229,y-103,20,glow,.7f);
        for(int i=0;i<3;i++) {
            float xx=start+345+i*40;
            c.shard(xx,y-110,37,13,6,tint(silver,.37f));
            if(i<charge) c.shard(xx,y-110,37,13,6,info.accent);
            if(charge==3) c.line(xx,y-110,xx+35,y-110,2,ivory);
        }
        c.tag(format("%d/3",charge),start+513,y-103,20,glow,.5f,1);
    }
    ability(c,start+270,y-11,info.weapon,ivory,pad?"RT":"LMB",info.attack,0,1,0,&p);
    ability(c,start+372,y-11,info.cast,color,pad?"LT":"RMB",info.power,p.castCd,
            powerCooldown(p),p.energy<cost?cost:0);
    ability(c,start+474,y-11,Mark::Dash,ivory,pad?"A":"SPACE",capitals(kitFor(p.diver,p.altMobility()).mobility),p.dashCd,
            dashCooldown(p),0,&p);
    const float ultX=start+590,ultY=y-11;
    const bool ready=p.ultimate>=100.f;
    const Color tone=ready?amber:dim;
    c.line(start+529,y-62,start+529,y+40,1,tint(dim,.48f));
    if(ready)c.diamond(ultX,ultY,64,tint(amber,.18f));
    c.diamond(ultX,ultY,55,tint(ink,.93f));
    c.diamond(ultX,ultY,50,tint(tone,.73f));
    c.diamond(ultX,ultY,46,ink);
    if(ready)kitMark(c,p.diver,p.altUltimate(),2,ultX,ultY,41,amber);
    else c.tag(format("%d%%",int(p.ultimate)),ultX,ultY,22,ivory,0,.5f);
    const Vector2 v[]={{0,-35},{35,0},{0,35},{-35,0},{0,-35}};
    for(int i=0;i<4;++i) {
        float t=std::clamp(.04f*p.ultimate-i,0.f,1.f);
        if(t>0)c.line(ultX+v[i].x,ultY+v[i].y,ultX+v[i].x+(v[i+1].x-v[i].x)*t,ultY+v[i].y+(v[i+1].y-v[i].y)*t,3,amber);
    }
    c.text(capitals(kitFor(p.diver,p.altUltimate()).ultimate),ultX,ultY-54,21,ready?amber:silver,.6f,.5f,false,112);
    c.key(pad?"DOWN":"R",ultX,ultY+54,tone);
    // The lobby uses the usual control-hint space, below transient notices.
    // Draw from the snapshot each frame so joins and reconnects cannot queue prompts.
    if(inLobby(f)) {
        float mid=(408+start)*.5f;
        if(f.dedicated) {
            if(humanCount(f.world)<f.startParty){
                c.text("Waiting for the party",mid,y-15,30,ivory,0,.5f);
            } else {
                c.key(pad?"LS":"WASD",mid-147,y-15,amber);
                c.text(diverRanged(p.diver)?"Move or shoot to begin":"Move or strike to begin",mid+36,y-15,30,ivory,0,.5f);
            }
            c.text(partyHint(f),mid,y+25,23,silver,0,.5f,false,410);
        } else if(f.host) {
            c.key(pad?"LS":"WASD",mid-170,y,amber);
            c.text("Move to begin",mid-131,y,31,ivory);
            c.line(mid+54,y-12,mid+48,y+12,2,dim);
            c.key(pad?"START":"ESC",mid+99,y,amber);
            c.text("Invite",mid+142,y,29,ivory);
        } else {
            c.icon(Mark::Host,mid-165,y,31,aqua);
            c.text("Waiting for the host to move",mid+22,y,30,ivory,0,.5f);
        }
    } else if((!f.multiplayer || f.world.tick) && f.world.tick<570 && p.hp>0) {
        c.tag(pad?"LS  MOVE    RS  AIM    LB  CYCLE":"WASD  MOVE    MOUSE  AIM    Q  CYCLE",
              (408+start)*.5f,c.h-54,20,silver,.5f,.5f,439);
    }
}

#include "combat_status.inl"
#include "salvage_ui.inl"

void hud(Canvas c,const UiFrame& f,bool pad,float trail,AllyLayout& allies,const ImprintAtlas* atlas=nullptr,
         bool survey=false,float holdEstimate=0,const gridUi::DriveLights& lights={}) {
    auto p=player(f);
    if(!p) return;
    c.shadowText=true;
    Color air=tint(ink,0);
    c.fadeV(0,0,c.w,146,tint(ink,.7f),air);
    c.fadeV(0,c.h-244,c.w,244,air,tint(ink,.92f));
    DrawRectangleGradientEx({0,0,626*c.s,294*c.s},tint(ink,.91f),air,air,air);
    if(p->risk>=0)c.fadeH(0,survey?123.f:160.f,514,36,tint(ink,.85f),air);
    if(f.world.remaining>18){
        const float busy=std::min(1.f,(f.world.remaining-18.f)/46.f);
        c.fadeV(0,c.h-222,438,198,air,tint(ink,.38f*busy));
        c.fadeV(c.w-489,c.h-250,489,226,air,tint(ink,.42f*busy));
    }
    // Extend the gradients only at the perimeter, keeping effects in the
    // middle of the scene untouched even on an exceptionally bright strike.
    DrawRectangleGradientEx({0,0,490*c.s,209*c.s},tint(ink,.9f),air,air,air);
    DrawRectangleGradientEx({(c.w-476)*c.s,0,476*c.s,236*c.s},air,air,air,tint(ink,.72f));
    DrawRectangleGradientEx({0,(c.h-284)*c.s,608*c.s,284*c.s},air,tint(ink,.93f),air,air);
    c.fadeH(0,c.h-163,493,138,tint(ink,.75f),air);
    DrawRectangleGradientEx({(c.w-874)*c.s,(c.h-336)*c.s,874*c.s,336*c.s},air,air,tint(ink,.96f),air);
    if(p->hurt>0 || (p->hp>0 && p->hp<p->maxHp*.25f)) {
        float amount=p->hurt>0?.27f:.07f+.13f*pulse(5);
        c.fadeH(0,0,143,c.h,tint(life,amount),tint(life,0));
        c.fadeH(c.w-143,0,143,c.h,tint(life,0),tint(life,amount));
    }
    // Feather only behind the occupied roster. Draw before world markers so
    // offscreen beacons retain their original brightness over bright signs.
    auto party=partyBackdrop(f,c.w);
    if(party.height>0) {
        float feather=waitingForHost(f)?14.f:42.f;
        Color shade=tint(ink,.66f);
        c.fadeH(party.x,party.y,feather,party.height,air,shade);
        c.fadeH(party.x+feather,party.y,party.width-feather,party.height,shade,tint(ink,.74f));
    }
    const int link=survey?-1:overdriveUi::linkSeat(f);
    worldBars(c,f,pad,allies,survey,holdEstimate,link);
    mission(c,f,pad,atlas,survey,link);
    loadout(c,f,*p,pad,trail,survey);
    drawCombatStatus(c,f,survey,pad,link);
    if(!survey)salvageUi::drop(c,f,pad);
    if(!survey && !inLobby(f))gridUi::installed(c,f,lights);
}

void surveyPanel(const Canvas& c,const UiFrame& f,Survey& survey,bool pad,bool pause) {
    const auto& s=f.world;
    const float x=pause?c.w*.69f:c.w-352, y=pause?c.mid-32:c.mid;
    if(!pause) {
        c.fadeH(x-481,0,181,c.h,tint(ink,0),tint(ink,.86f));
        c.fadeH(x-300,0,652,c.h,tint(ink,.86f),tint(ink,.97f));
        c.fadeH(0,164,650,78,tint(ink,.92f),tint(ink,0));
        gridUi::clock(c,s,46,186,inLobby(f)||waitingForHost(f)||s.phase==RunPhase::Choice);
        c.text("New foes grow stronger with time and gear.",46,225,22,ivory,0,0,false,578);
        if(canSummon(s))c.tag(pad?"LB + LS   SKIP TO BOSS":"B   SKIP TO BOSS",392,187,21,amber,.5f,0,222);
        else if(s.skipped)c.tag(format("%d SECTORS SKIPPED",int(s.skipped)),392,187,21,dim,.5f,0,222);
    }
    c.tag("DISTRICT "+std::to_string(s.depth)+"   /   "+capitals(themeName(themeFor(s.seed))),
          x,y-(pause?316:407),21,amber,2,.5f,591);
    survey.draw(c,f,x,y-(pause?68:207),pause?409.f:329.f);
    if(pause) {
        gridUi::legend(c,s,x,y+181);
        auto info=kit(localDiver(f));
        struct Binding { const char* key; const char* label; };
        Binding controls[]{
            {pad?"LS":"WASD","MOVE"},{pad?"RS":"MOUSE","AIM"},{pad?"LB":"Q","CYCLE"},
            {pad?"RT":"LMB",info.attack},{pad?"LT":"RMB",info.power},{pad?"A":"SPACE","DASH"},
            {pad?"B":"E","USE / REVIVE"},{pad?"DOWN":"R","ULTIMATE"},{pad?"VIEW":"TAB","MAP"},
            {pad?"RS":"I","VIEW ITEMS"},{pad?"LB+LS":"B","CALL BOSS"},{"F2","QUALITY"},
            {"F3","LOW MOTION"},{"F4","DAMAGE TEXT"}
        };
        c.line(x-310,y+212,x+310,y+212,1,tint(silver,.42f));
        for(int i=0;i<int(std::size(controls));i++) {
            float col=x-308+(i%3)*224,row=y+241+(i/3)*34;
            if(pad && i==7)c.key(controls[i].key,col+14,row,amber);
            else c.tag(controls[i].key,col,row,20,amber,.5f);
            c.tag(controls[i].label,col+67,row,20,ivory,.4f);
        }
    } else {
        gridUi::legend(c,s,x,y-10);
        c.line(x-289,y+16,x+289,y+16,1,tint(silver,.36f));
        gridUi::table(c,f,x,y+45,pad);
        c.text("Two slots. Only the last drive stolen here carries over.",x,y+329,22,gridUi::jade,0,.5f,false,584);
        if(blackoutLive(s))c.text(gridUi::blackoutGoal(s),x,y+358,22,gridUi::relay,0,.5f,false,584);
        else overdriveUi::trophies(c,s,x,y+358);
        const auto d=localDiver(f);
        const auto& stats=profileFor(f);
        drawInsignia(c,d,stats.rank(d),x-274,y+394,26);
        c.tag("RANK "+std::to_string(stats.rank(d))+"  /  "+capitals(stats.title(d)),x-245,y+394,20,amber,.4f,0,290);
        c.tag(std::to_string(stats.earned(d))+" / "+std::to_string(stats.nextGoal(d))+" RENOWN",x+289,y+394,19,ivory,.7f,1,225);
    }
}

} // namespace


struct Ui::Impl {
    Art art;
    ImprintAtlas imprintAtlas{art};
    LoadoutPanel loadouts;
    // A redraw leaves the picker open. Tie input and risk to the actual
    // hand instead of a local timeout, including across a pause or a slow host.
    struct Draft {
        std::uint32_t seed,depth;
        int room,slot;
        std::array<Boon,3> cards;
        bool redrawn;
        bool operator==(const Draft&)const=default;
    };
    static Draft draft(const UiFrame& f) {
        const auto& s=f.world;
        const auto& p=s.players[f.localSlot]; // Choice requires a valid local player
        return {s.seed,s.depth,s.room,f.localSlot,p.choices,p.redrawn};
    }
    std::optional<Draft> hand;
    std::uint8_t deal{};
    dealUi::Extras extras;
    bool redline{},redrawing{};
    std::array<float,3> cardLift{};
    double armedAt{-1};
    Gallery gallery;
    Backdrop backdrop;
    Survey map;
    AllyLayout allies;
    gridUi::GuestHold guestHold;
    gridUi::DriveLights driveLights;
    Navigation navigation;
    Changelog changelog;
    SessionForm form;
    Editor editor;
    bool manual{};
    double copiedUntil{};
    std::string retryInvite;
    View previous{View::Title};
    int focus{},hover{-1};
    bool gate{},showSurvey{},showBag{},previewLive{};
    Diver selectedDiver{Diver::Vesper};
    float trail{};
    double entered{-2},messageUntil{},chosenUntil{};
    std::string message,joinError;

    explicit Impl(const std::string& root) : art(root),backdrop(root) {}

    void notify(std::string_view text) {
        message=std::string(text.substr(0,256));
        messageUntil=GetTime()+4.4;
    }
    void resetCards() {
        extras={};
        redline=false;cardLift={};armedAt=-1;
        focus=0;hover=-1;
    }
    void switchView(View next,int row=0) {
        previous=next;
        manual=false;
        copiedUntil=0;
        if(next==View::Gallery || next==View::Host) retryInvite.clear();
        entered=GetTime();
        chosenUntil=0;
        if(next!=View::Choice && next!=View::Pause){hand.reset();redrawing=false;deal=0;}
        guestHold={};
        resetCards();
        loadouts.open=false;
        gallery.collection.open=false;
        changelog={};
        focus=row;
        hover=-1;
        editor={};
        showSurvey=showBag=false;
        messageUntil=0;
        joinError.clear();
    }
    void joinFailure(std::string_view error) {
        // Session switches directly from Title to Join on a disconnect. Enter
        // that view now so the next update cannot erase the failure notice.
        gallery.mode=Item::Join;
        if(!retryInvite.empty()) {
            switchView(View::Join);
            joinError.assign(internetNote(error,"Could not reach the host.").substr(0,160));
            return;
        }
        UiCommand candidate;
        bool complete=form.submit(Item::Connect,candidate).empty();
        switchView(View::Join,complete?3:0);
        manual=true;
        joinError.assign(error.substr(0,160));
    }
    void go(UiScreen& screen,UiScreen next,const UiFrame& frame,int row=0) {
        screen=next;
        switchView(viewOf(screen,frame),row);
        gate=screen==UiScreen::Playing;
    }
    void back(UiScreen& screen,const UiFrame& f) {
        if(screen==UiScreen::Gallery)
            go(screen,UiScreen::Title,f,int(gallery.mode)-int(Item::Solo));
        else go(screen,UiScreen::Gallery,f);
    }
    bool heldActivation() const {
        return IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT) ||
            (IsGamepadAvailable(0) && IsGamepadButtonDown(0,GAMEPAD_BUTTON_RIGHT_FACE_DOWN));
    }
    void joinInternet(UiCommand& out) {
        out.action=UiAction::Join;
        out.internet=true;
        out.internetInvite=retryInvite;
    }
    void pasteInvite(std::string_view text,UiCommand& out) {
        if(validInternetInvite(text)) {
            if(!internetAvailable()) {
                notify("This build only supports LAN and direct connections.");
                return;
            }
            retryInvite=cleanInternetInvite(text);
            switchView(View::Join);
            joinInternet(out);
            return;
        }
        if(!form.fillInvite(text)) {
            notify(internetAvailable()?"Copy the entire Motherland invite and paste it again.":
                                       "Paste the full invite, including the address, port and key.");
            return;
        }
        retryInvite.clear();
        switchView(View::Join,3); // Connect, even when pasted on the internet screen.
        manual=true;
        notify("Invite filled. Check the address and UDP port, then select Connect.");
    }
    // While editing, M is a letter and gamepad X deletes a character. Swallow
    // navigation and shortcut presses until focus leaves the active field.
    static bool controlHeld() {
        return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL) ||
               IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER);
    }
    bool edit(const Controls& k,const Canvas& c,const Rows& rows) {
        if(editor.id==Item::None) return false;
        const int launch=rows.find(Item::Launch);
        if(k.cancel) { editor.finish(form,false); return true; }
        if(editor.panel) {
            if(editor.padInput(k,c)) {
                editor.finish(form,true);
                if(launch>=0)focus=launch;
            }
            return true;
        }
        if(k.click) {
            int i=rows.hit(c.mouse());
            if(i>=0 && rows.list[i].id==editor.id) return true;
            editor.finish(form,true);
            // Portraits, tier buttons and the loadout are independent of the
            // footer rows. A click on one commits the seed and acts immediately.
            if(launch>=0)focus=launch;
            return i<0 && launch<0;
        }
        if(k.tab || k.dy || k.ok) {
            editor.finish(form,true);
            int direction=k.dy?k.dy:k.tab && (IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT))?-1:1;
            focus=k.ok && launch>=0?launch:(focus+rows.nav+direction)%rows.nav;
            if(k.tab && field(rows.list[focus].id)) editor.start(rows.list[focus].id,form,k.gamepad);
            return true;
        }
        if(controlHeld()) {
            if(IsKeyPressed(KEY_A)) editor.select=true;
            if(IsKeyPressed(KEY_V) && !editor.paste()) notify("Paste a valid value for this field.");
            if(IsKeyPressed(KEY_C) && editor.select) SetClipboardText(editor.draft.c_str());
        } else editor.read();
        return true;
    }

    UiCommand update(UiScreen& screen,const UiFrame& f) {
        UiCommand out;
        out.difficulty=gallery.difficulty;
        out.diver=selectedDiver;
        out.alternate=loadouts.alternate(f,selectedDiver);
        out.tune=loadouts.tuning(f,selectedDiver);
        Canvas c(art);
        auto v=viewOf(screen,f);
        if(v!=previous) {
            if(v==View::Join || v==View::Host)gallery.mode=v==View::Join?Item::Join:Item::Host;
            switchView(v,v==View::Host && !internetAvailable()?2:0);
        }
        // A disconnect passes through toTitle() and notify() between frames.
        // Discard the guest token when the player actually visits the title.
        if(v==View::Title) retryInvite.clear();
        if(copiedUntil && !inviteReady(f)) copiedUntil=0;
        auto k=navigation.poll();
        showBag=(v==View::Play || result(v)) && !inLobby(f) && player(f) &&
                (IsKeyDown(KEY_I) || (IsGamepadAvailable(0) && IsGamepadButtonDown(0,GAMEPAD_BUTTON_RIGHT_THUMB)));
        if(showBag){
            if(v==View::Play) {
                constexpr int keys[]{KEY_Q,KEY_ONE,KEY_TWO,KEY_THREE};
                constexpr int buttons[]{GAMEPAD_BUTTON_LEFT_FACE_DOWN,GAMEPAD_BUTTON_LEFT_FACE_LEFT,
                                        GAMEPAD_BUTTON_LEFT_FACE_UP,GAMEPAD_BUTTON_LEFT_FACE_RIGHT};
                for(int i=0;i<4;++i)if(IsKeyPressed(keys[i]) ||
                        (IsGamepadAvailable(0) && IsGamepadButtonPressed(0,buttons[i])))
                    out.lootFocus=std::int8_t(i);
            }
            return out;
        }
        double now=GetTime();
        if(v==View::Title){
            if(changelog.open){
                changelog.update(c,k);
                return out;
            }
            if(k.click && now<changelog.blockClickUntil)return out;
            if(IsKeyPressed(KEY_N) && !controlHeld()){
                navigation.usePad=false;
                messageUntil=0;
                changelog.show();
                return out;
            }
        }
        if(v==View::Choice && hand!=draft(f)) {
            // A redraw changes the cards, not the separate weapon selection.
            if(!hand || hand->seed!=f.world.seed || hand->depth!=f.world.depth ||
               hand->room!=f.world.room || hand->slot!=f.localSlot)deal=0;
            hand=draft(f);
            redrawing=false;
            resetCards();
            entered=now;
        }
        if(gate && !heldActivation()) gate=false;
        if(auto p=player(f)) {
            float hp=fraction(p->hp,p->maxHp);
            trail=std::max(hp,trail-std::min(.25f,GetFrameTime())*.51f);
        }
        auto rows=buildRows(c,v,f,!joinError.empty(),gallery.mode,manual);
        const bool joinGallery=v==View::Gallery && gallery.mode==Item::Join && internetAvailable() &&
                               !loadouts.open && !gallery.collection.open;
        if((v==View::Join || joinGallery) && controlHeld() && IsKeyPressed(KEY_V)) {
            navigation.usePad=false;
            if(joinGallery) go(screen,UiScreen::Join,f);
            auto text=readClipboard();
            if(editor.id==Item::None || text.starts_with("Motherland ") ||
               (text.size()>=InternetTokenLength && containsInviteToken(text)))
                pasteInvite(text,out);
            else if(!editor.paste(text)) notify("Paste a valid value for this field.");
            return out;
        }
        if(edit(k,c,rows)) return out;
        if(v==View::Gallery) {
            const bool collectionKey=k.x || (IsKeyPressed(KEY_C) && !controlHeld());
            if(!loadouts.open && gallery.collection.update(c,k,collectionKey))return out;
            if(loadouts.update(c,f,selectedDiver,k))return out;
            if(gallery.update(c,k,form.seed,selectedDiver)) {
                out.diver=selectedDiver;
                out.difficulty=gallery.difficulty;
                out.alternate=loadouts.alternate(f,selectedDiver);
                out.tune=loadouts.tuning(f,selectedDiver);
                focus=0;
                hover=-1;
                return out;
            }
        }
        bool settingsEnabled=v==View::Title || v==View::Pause;
        if(IsKeyPressed(KEY_F11) || (settingsEnabled && k.y)) { out.action=UiAction::Fullscreen; return out; }
        if(IsKeyPressed(KEY_M) || (settingsEnabled && k.x)) { out.action=UiAction::Mute; return out; }
        if(settingsEnabled && IsKeyPressed(KEY_F8)) { out.action=UiAction::RunHistory; return out; }
        if(v==View::Choice && extras.page!=dealUi::Page::Cards && (!k.pause || k.cancel)){
            // A modal owns the entire input frame, including the event
            // that closes it. Esc goes back to the hand before pausing.
            extras.update(c,f,k,deal);
            // An offer row can sit directly over an imprint. Absorb a
            // double-click on that row so it cannot make a purchase.
            if(k.click && extras.page==dealUi::Page::Cards)extras.clickAfter=now+.20;
            return out;
        }
        if((v==View::Play || v==View::Waiting || v==View::Choice) && k.pause) {
            go(screen,UiScreen::Pause,f);
            return out;
        }
        if(v==View::Play || v==View::Waiting) {
            showSurvey=IsKeyDown(KEY_TAB) || (IsGamepadAvailable(0) && IsGamepadButtonDown(0,GAMEPAD_BUTTON_MIDDLE_LEFT));
            const bool held=IsKeyDown(KEY_E) || (IsGamepadAvailable(0) && IsGamepadButtonDown(0,GAMEPAD_BUTTON_RIGHT_FACE_RIGHT));
            guestHold.update(f,!gate && held,GetFrameTime());
            return out;
        }
        if(v==View::Pause && (k.cancel || k.pause)) { go(screen,UiScreen::Playing,f); return out; }
        if(k.cancel) {
            if(v==View::Join || v==View::Host || v==View::Gallery) back(screen,f);
            else if(result(v) || v==View::Connecting) out.action=UiAction::Title;
            else if(v==View::Title) focus=rows.find(Item::Quit); // Quit always takes an explicit confirmation.
            return out;
        }
        if(!rows.nav || (v==View::Choice && (redrawing || (k.click && now<extras.clickAfter))))return out;
        int m=rows.hit(c.mouse());
        if(k.moved || k.click) {
            hover=m;
            if(m>=0 && m<rows.nav) focus=m;
        }
        int direction=k.dy?k.dy:k.dx;
        if(k.tab) direction=(IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT))?-1:1;
        if(direction) { focus=(focus+rows.nav+direction)%rows.nav; hover=-1; }
        focus=std::clamp(focus,0,rows.nav-1);
        int selected=k.click?m:k.ok?focus:-1;
        if(v==View::Choice) {
            for(int i=0;i<3;i++) if(IsKeyPressed(KEY_ONE+i) || IsKeyPressed(KEY_KP_1+i)) {
                if(redline){focus=i;hover=-1;selected=-1;}else selected=i;
            }
        }
        // Never let a final swing or a held confirm choose a reward, retry or
        // quit on the same frame the menu opens. The caller suppresses gameplay
        // until the click that dismissed the menu has been released.
        if((v==View::Choice || result(v) || (v==View::Join && !joinError.empty())) &&
           (now-entered<.24 || now<chosenUntil)) return out;
        if(v==View::Choice && imprintRedraw(c,f,k)) {
            out.action=UiAction::Choose;
            out.choice=redrawChoice;
            resetCards();
            redrawing=true;
            return out;
        }
        if(v==View::Choice && imprintToggle(c,f,k)){
            redline=!redline;armedAt=now;
            return out;
        }
        if(v==View::Choice) {
            if(extras.update(c,f,k,deal))return out;
            if(k.click && CheckCollisionPointRec(c.mouse(),HandLayout(c).confirm()))selected=focus;
        }
        if(selected<0 || selected>=rows.n) return out;
        if(selected<rows.nav) focus=selected;
        auto item=rows.list[selected].id;
        if(field(item)) {
            messageUntil=0;
            joinError.clear();
            editor.start(item,form,k.gamepad);
            return out;
        }
        switch(item) {
            case Item::Solo: case Item::Host: case Item::Join:
                gallery.mode=item;
                go(screen,UiScreen::Gallery,f);
                break;
            case Item::Launch:
                if(gallery.mode==Item::Join) {go(screen,UiScreen::Join,f);break;}
                if(gallery.mode==Item::Host) {
                    // The seed lives in the gallery. Validate it before leaving.
                    UiCommand check;
                    if(auto error=form.submit(Item::Solo,check);!error.empty()) notify(error);
                    else go(screen,UiScreen::Host,f,internetAvailable()?0:2);
                    break;
                }
                [[fallthrough]];
            case Item::Create: case Item::Connect:
                out.theme=item==Item::Connect?-1:gallery.opener;
                if(auto error=form.submit(item,out,internetAvailable() && !manual);!error.empty()) notify(error);
                else if(item!=Item::Connect) {
                    out.bots=gallery.bots;
                    out.partnerIndex=out.bots==1?gallery.partnerIndex:0;
                }
                break;
            case Item::Changelog:messageUntil=0;changelog.show();break;
            case Item::Quit: out.action=UiAction::Quit; break;
            case Item::Back: back(screen,f); break;
            case Item::Resume: go(screen,UiScreen::Playing,f); break;
            case Item::Assault: case Item::Proceed:
                // A dedicated crossing is a one-shot command. Keep it local
                // until the server can accept the siege continuation.
                if(f.dedicated && f.world.siege && now-entered<.5)return out;
                if(f.multiplayer && blackoutWon(f.world) && now-entered<4.0) {
                    notify("Give your crew a moment to see the result.");
                    return out;
                }
                out.deal=item==Item::Assault?1:0;
                out.action=UiAction::Proceed;chosenUntil=now+.45;gate=true;break;
            case Item::Rejoin: out.action=UiAction::Rejoin;chosenUntil=now+.45;gate=true;break;
            case Item::Retry:
                out.action=UiAction::Restart;
                if(auto p=player(f)) out.diver=p->diver;
                break;
            case Item::Menu: out.action=UiAction::Title; break;
            case Item::Manual: case Item::Internet:
                retryInvite.clear();
                switchView(v,item==Item::Manual && v==View::Host?2:0);
                manual=item==Item::Manual;
                break;
            case Item::PasteInvite: pasteInvite(readClipboard(),out); break;
            case Item::RetryInvite: joinInternet(out); break;
            case Item::RetryInternet: out.action=UiAction::RetryInternet; out.internet=true; break;
            case Item::Copy:
                if(inviteReady(f)) {
                    const auto text=invitation(f);
                    SetClipboardText(text.c_str());
                    if(readClipboard()==text) {
                        copiedUntil=now+4.4;
                        messageUntil=0;
                    } else {
                        copiedUntil=0;
                        notify("Couldn't copy the invite. Try Copy Invite again.");
                    }
                } else if(!internetSession(f) && !f.invite.empty()) {
                    SetClipboardText(invitation(f).c_str());
                    notify(hasAddress(f)?"Local invite copied. Share it privately.":"Key copied. Share your reachable address and UDP port separately.");
                }
                break;
            case Item::Boon0: case Item::Boon1: case Item::Boon2:
                out.action=UiAction::Choose;
                out.choice=choiceOf(item)+(redline && player(f) && player(f)->risk<0?3:0);
                out.deal=deal;
                chosenUntil=now+.32;
                gate=true;
                break;
            case Item::Sound: out.action=UiAction::Mute; break;
            case Item::Screen: out.action=UiAction::Fullscreen; break;
            case Item::RunHistory: out.action=UiAction::RunHistory; break;
            default: break;
        }
        return out;
    }

    void draw(UiScreen screen,const UiFrame& f) {
        Canvas c(art);
        auto v=viewOf(screen,f);
        auto rows=buildRows(c,v,f,!joinError.empty(),gallery.mode,manual);
        bool pad=navigation.usePad;
        if(showBag && (v==View::Play || result(v))) {
            salvageUi::inventory(c,f,pad);
            return;
        }
        const bool sameHand=v==View::Choice && previous==v && hand==draft(f);
        const bool armed=sameHand && redline;
        const bool pending=sameHand && redrawing;
        float x=c.left,y=c.mid;
        bool host=v==View::Host;
        switch(v) {
            case View::Title:
                backdrop.draw(c,false);
                if(changelog.open){changelog.draw(c,pad);return;}
                title(c);
                break;
            case View::Gallery:
                previewLive=true;
                if(loadouts.open){loadouts.draw(c,f,selectedDiver,pad,backdrop);return;}
                if(gallery.collection.open){
                    gallery.collection.draw(c,f,selectedDiver,loadouts.alternate(f,selectedDiver),pad,backdrop,imprintAtlas);
                    return;
                }
                gallery.draw(c,f,selectedDiver,loadouts,backdrop,pad,editor.id!=Item::None,form.seed);
                break;
            case View::Host: case View::Join:
                backdrop.draw(c,true);
                gallery.summary(c,selectedDiver,host,form.seed);
                if(internetAvailable() && !manual) {
                    menuHeading(c,"INTERNET CO-OP",host?"HOST A RUN":"JOIN A RUN",y-341);
                    if(host) {
                        c.text("Copy your private invite in the lobby.",x,y+56,28,ivory);
                        c.text("Your friend can paste it in Join Co-op.",x,y+92,25,silver);
                    } else if(!joinError.empty()) {
                        c.text(joinError,x,y+55,26,amber,0,0,false,541);
                        c.text("Retry uses the last invite you pasted.",x,y+91,25,ivory);
                    } else {
                        c.text("Paste your friend's invite to join now.",x,y-13,28,ivory);
                        c.text("LAN and server invites open for review.",x,y+23,25,silver);
                    }
                    c.line(x,y+126,x+541,y+126,1,tint(silver,.42f));
                    break;
                }
                menuHeading(c,"DIRECT CO-OP",host?"HOST A RUN":"JOIN A RUN",y-341);
                if(!host && !joinError.empty()) {
                    c.text(joinError,x,y+284,25,amber,0,0,false,604);
                    c.paragraph(joinHint(joinError),x,y+328,604,23,ivory);
                    break;
                }
                c.paragraph(host?"Open the lobby menu to copy an invite. Friends need your key and a host address they can reach on this UDP port. Use a shared LAN, VPN or public address.":
                                 "Paste an invite from a host or dedicated server. You need an IPv4 address or DNS name, UDP port and key. Private addresses need a shared LAN or VPN.",
                            x,y+283,604,23,ivory);
                c.tag("NO MATCHMAKING OR RELAY",x,y+395,20,silver,1.3f);
                break;
            case View::Pause: {
                bool lobby=inLobby(f);
                c.shade(true);
                menuHeading(c,f.dedicated?"DEDICATED SERVER":internetSession(f)?"INTERNET CO-OP":capitals(themeName(themeFor(f.world.seed))),lobby?"CO-OP LOBBY":pausedAlone(f)?"PAUSED":"RUN MENU",y-317);
                details(c,f);
                if(lobby) {
                    const int bots=aiCount(f.world),humans=humanCount(f.world);
                    c.tag(bots?format("%d CONNECTED + %d AI",humans,bots):format("%d / %d CONNECTED",humans,MaxPlayers),
                          x+368,y-148,21,aqua,1,0,295);
                }
                if(internetHost(f)) {
                    const bool ready=inviteReady(f);
                    const auto fallback=f.internetFailed?"Internet connection failed.":ready?"Invite ready.":"";
                    const auto status=internetNote(f.internetStatus,fallback);
                    const bool showStatus=!status.empty() && (f.internetFailed || ready || !status.starts_with("Preparing"));
                    if(showStatus) {
                        const auto color=f.internetFailed?orange:ready?aqua:silver;
                        c.diamond(x+9,y+19,10,color);
                        c.text(status,x+30,y+19,25,color,.2f,0,false,571);
                    }
                    c.text(f.internetFailed && humanCount(f.world)>1?"Retry becomes available once guests disconnect.":
                           f.internetFailed?"Retry to create a new invite for this run.":
                           ready?"Send the invite privately. Your friend pastes it in Join Co-op.":
                                 "You can resume and copy the invite here later.",
                           x,y+(showStatus?54:33),24,ivory,0,0,false,601);
                    c.text(pauseHint(f),x,y+348,24,amber,.2f,0,false,601);
                } else if(lobby && !f.host) {
                    c.icon(Mark::Host,x+16,y+106,32,aqua);
                    c.text(pauseHint(f),x+48,y+106,29,ivory);
                    if(f.dedicated) c.text(partyHint(f),x+48,y+150,24,silver);
                } else if(f.multiplayer) {
                    if(!internetSession(f) && f.host && !f.invite.empty()) {
                        c.paragraph(hasAddress(f)?
                            "This invite uses your local address. For other networks, share a reachable VPN or public address and UDP port.":
                            "Share your reachable IPv4 address or DNS name and UDP port separately. The key alone cannot connect friends.",
                            x,y+269,601,23,ivory);
                    } else {
                        auto waiting=f.dedicated?"Waiting for server...":"Waiting for host...";
                        const auto status=internetSession(f)?internetNote(f.internetStatus,"Connected to host."):f.status;
                        c.text(waitingForHost(f)?waiting:status,x,y+228,25,silver,.4f,0,false,544);
                    }
                    c.text(pauseHint(f),x,y+348,24,amber,.2f,0,false,601);
                }
                if(!f.multiplayer && !internetHost(f)) {
                    auto current=player(f);
                    if(current && current->boons) {
                        c.tag(imprint::installedCount(*current),x,y+168,21,amber,1.4f);
                        imprint::rackGrid(c,imprintAtlas,*current,{x,y+193,510,150});
                    } else {
                        c.tag("COMBAT NOTES",x,y+168,21,amber,1.4f);
                        auto info=kit(localDiver(f));
                        c.paragraph(std::string(info.tactic)+" Dash through a hit to recover energy and shorten your cooldowns.",
                                    x,y+214,505,24,ivory);
                    }
                }
                surveyPanel(c,f,map,pad,true);
                break;
            }
            case View::Connecting:
                backdrop.draw(c,true);
                menuHeading(c,internetSession(f)?"INTERNET CO-OP":"DIRECT CO-OP","CONNECTING",y-153);
                c.text(internetSession(f)?internetNote(f.internetStatus,"Reaching the host..."):f.status,
                       x,y-8,26,ivory,.4f,0,false,565);
                break;
            case View::Play: case View::Waiting:
                hud(c,f,pad,trail,allies,&imprintAtlas,showSurvey,guestHold.estimate,driveLights);
                if(showSurvey) {
                    surveyPanel(c,f,map,pad,false);
                    installedImprints(c,f,imprintAtlas);
                }
                if(v==View::Waiting && humanCount(f.world)>1) {
                    c.box(c.w*.5f-239,y+155,478,49,tint(ink,.84f));
                    c.tag("WAITING FOR YOUR CREW",c.w*.5f,y+180,22,amber,1.6f,.5f);
                }
                break;
            case View::Choice:
                imprintScreen(c,f,pad,armed,imprintAtlas,sameHand?focus:0,
                              f.motion?float((GetTime()-armedAt)/.26):1.f,pending,sameHand?deal:0,
                              sameHand?extras:dealUi::Extras{});
                if(sameHand && extras.page!=dealUi::Page::Cards)return;
                break;
            case View::Victory: case View::Defeat:
                c.shade(v==View::Defeat);
                results(c,f,v,pad);
                if(v==View::Victory && !f.world.siege && blackoutWon(f.world))circuitLedger(c,f,imprintAtlas);
                break;
        }
        for(int i=0;i<rows.n;++i) {
            auto& r=rows.list[i];
            bool hot=i==(v==previous?focus:0);
            if(field(r.id)) fieldRow(c,r,hot,form,editor,v);
            else if(v==View::Gallery) gallery.button(c,r,hot,pad);
            else if(i>=rows.nav) settings(c,r,i==hover,pad,f);
            else if(v==View::Choice){
                auto& offset=cardLift[choiceOf(r.id)];
                const float step=std::clamp(GetFrameTime(),0.f,.05f)/.13f;
                offset=f.motion ? std::clamp(offset+(hot?step:-step),0.f,1.f) : 0.f;
                boonChoice(c,f,r,hot && !pending,armed,imprintAtlas,offset*offset*(3.f-2.f*offset),pending);
            }
            else if(r.inviteButton) inviteAction(c,r,hot,pad,r.id==Item::Copy && GetTime()<copiedUntil,f.motion);
            else if(r.id==Item::Copy || r.id==Item::PasteInvite) clipboardControl(c,r,hot,f);
            else if((r.id==Item::Proceed || r.id==Item::Assault) && f.multiplayer && blackoutWon(f.world) && GetTime()-entered<4.) {
                const float t=std::clamp(float((GetTime()-entered)*.25),0.f,1.f);
                const auto& box=r.r;
                const float left=box.x+15, cy=box.y+.5f*box.height;
                const float span=box.width-51;
                c.tag(r.id==Item::Assault?"ASSAULT AVAILABLE IN":"CREW READY IN",left,cy,23,hot?amber:silver,.5f);
                c.tag(format("%d",std::max(1,int(std::ceil(4.f*(1-t))))),left+span-24,cy,24,ivory);
                c.box(left,cy+21,span,3,tint(silver,.35f));
                c.box(left,cy+21,t*span,3,hot?amber:gridUi::relay);
            }
            else button(c,r,hot);
        }
        if(editor.panel) editor.drawPanel(c);
        if(GetTime()<messageUntil && !message.empty()) {
            float width=std::min(c.w*.76f,c.measure(message,25,.5f)+69);
            float yy=(v==View::Play || v==View::Waiting)?c.h-201:55;
            if((v==View::Play || v==View::Waiting) && !showSurvey && player(f) && player(f)->hp<=0)
                yy=overdriveUi::rescueArea(c).y-34;
            c.box((c.w-width)*.5f,yy-26,width,52,tint(ink,.95f));
            c.box((c.w-width)*.5f,yy-26,4,52,amber);
            c.text(message,c.w*.5f,yy,25,ivory,.5f,.5f,false,width-34);
        }
    }
};

Ui::Ui(std::string root) : impl(std::make_unique<Impl>(root)) {}
Ui::~Ui() {
    if(impl->previewLive && IsWindowReady()) releaseDiverPreview();
}
void Ui::setDiver(Diver diver) { impl->selectedDiver=validDiver(diver)?diver:Diver::Vesper; }
void Ui::setDifficulty(Difficulty d){impl->gallery.difficulty=validDifficulty(d)?d:Difficulty::Standard;}
Difficulty Ui::difficulty() const{return impl->gallery.difficulty;}
void Ui::setPresets(unsigned bits){impl->loadouts.equipped=bits&0xfffffu;}
unsigned Ui::presets() const{return impl->loadouts.equipped;}
Diver Ui::diver() const { return impl->selectedDiver; }
UiCommand Ui::update(const UiFrame& f) { return impl->update(screen,f); }
void Ui::events(const State& s) { impl->driveLights.events(s); }
void Ui::draw(const UiFrame& f) {
    if(!IsWindowReady()) return;
    if(impl->art.clarity.id) BeginShaderMode(impl->art.clarity);
    impl->draw(screen,f);
    if(impl->art.clarity.id) EndShaderMode();
}
void Ui::notify(std::string_view message) {
    if(containsInviteToken(message)) message="Check your invite and try again.";
    if(screen==UiScreen::Join) impl->joinFailure(message);
    else impl->notify(message);
}
bool Ui::capturesInput(const UiFrame& f) const { return viewOf(screen,f)!=View::Play || impl->gate || impl->showBag; }
bool Ui::inventoryOpen() const { return impl->showBag; }
void Ui::startPlay() {
    screen=UiScreen::Playing;
    impl->switchView(View::Play);
    impl->trail=0;
    impl->allies={};
    impl->driveLights={};
    impl->gate=impl->heldActivation();
}
void Ui::toTitle() {
    screen=UiScreen::Title;
    impl->switchView(View::Title);
    impl->gate=false;
}
} // namespace ml
