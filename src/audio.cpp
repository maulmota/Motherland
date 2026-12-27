#include "audio.hpp"
#include <raylib.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <string>
#include <utility>

namespace ml {
namespace {
enum Cue { Sweep, Back, Cut, Metal, Dash, Boss, Rot, Note, Hit, Arc, Flame,
           Piston, Quake, Rupture, Rail, Lance,
           Tempest, Undertow, FaultLine, Meltdown, Skywire, Crossfire, Fracture, Scatter,
           DrawBlade, Slash, Chamber, Volley, LockOn, Beam, WindUp, Crush,
           Brace, ShieldBash, HexCharge, HexCast, Skitter, Fang, Spark, Cinder, Spore,
           Crown, Scythe, Spinneret, Column, Stamp, Salvo, Wavefront,
           Rust, Bell, Prism, Press, Reap, Plow, Web, Rift, Spokes,
           FirstReaction, Count=FirstReaction+int(Reaction::Backfire)+1 };
constexpr Cue reactionCue(Reaction r){return Cue(FirstReaction+int(r));}
constexpr const char* names[]={"sweep","return","cut","metal","dash","choir","rot","signal","impact","arc","fire",
                               "piston","quake","rupture","rail","lance"};
static_assert(std::size(names)==Tempest); // Later cues are edited or synthesized at load.
constexpr Cue ultimates[]={Tempest,Undertow,FaultLine,Meltdown,Skywire,Crossfire};
static_assert(std::size(ultimates)==2*(unsigned(Diver::Sable)+1));
struct Threat { EnemyKind kind; Cue tell,release; float level; };
constexpr Threat threats[]={
    {EnemyKind::Raider,DrawBlade,Slash,.44f}, {EnemyKind::Gunner,Chamber,Volley,.51f},
    {EnemyKind::Drone,LockOn,Beam,.48f}, {EnemyKind::Breaker,WindUp,Crush,.57f},
    {EnemyKind::Warden,Brace,ShieldBash,.51f}, {EnemyKind::Hexer,HexCharge,HexCast,.47f}
};
const Threat* threat(const Enemy& e){
    static constexpr Threat brood{EnemyKind::Hound,Skitter,Fang,.30f};
    if(e.kind==EnemyKind::Hound&&e.bossForm==BossForm::Widow)return &brood;
    for(const auto& t:threats)if(t.kind==e.kind)return &t;
    return nullptr;
}
const Enemy* attacker(const State& s,uint32_t id){
    for(int i=0;i<s.enemyCount;++i)if(s.enemies[i].id==id)return &s.enemies[i];
    return nullptr;
}
constexpr const char* beds[]={"salt","divide","motherwell"};
constexpr std::size_t Polyphony=4;
constexpr std::size_t aliases(int cue){return cue>=Brace?2:Polyphony;}
constexpr float Master=.83f;
constexpr uint32_t InitialNoise=295512;
std::string soundPath(int i){return std::string("assets/audio/")+names[i]+".wav";}
std::string bedPath(int i){return std::string("assets/audio/")+beds[i]+".ogg";}
struct Bank{
    Sound original{};
    std::array<Sound,Polyphony> pool{};
    unsigned index{},queued{};
    double ready{},seconds{};
    bool remote{};
};
struct Track{ Music music{}; float level{}; bool active{}; };
using Tracks=std::array<Track,3>;
struct Trigger {
    Cue cue; float gain,rate,pan,interval;
};
// Each family admits one onset per short window and at most three tails.
// Keep local status changes independent of offensive procs and other seats.
enum Family { Warning, Attack, Pack, Contact, Rescue, Status, ActionProc, Guest, Families };
struct Group {
    std::array<double,3> ends{};
    double ready{};
    Trigger best{};
    float score{};
};

// Decode the packaged assets once. Raylib's Wave helpers work independently
// of InitAudioDevice and handle both the effects and the looping tracks.
constexpr int SampleRate=48000;
constexpr int BlockFrames=800;
static_assert(int(TickDt*SampleRate+.5f)==BlockFrames);
using Block=std::array<float,BlockFrames*2>;
struct Clip {
    Wave wave{};
    Clip()=default;
    Clip(const Clip&)=delete;
    Clip& operator=(const Clip&)=delete;
    ~Clip(){if(wave.data)UnloadWave(wave);}
    float* allocate(unsigned frames){
        auto* out=static_cast<float*>(MemAlloc(2*frames*unsigned(sizeof(float))));
        if(!out)return nullptr;
        wave={frames,SampleRate,32,2,out};
        std::fill_n(out,2*frames,0.f);
        return out;
    }
    void normalize(){
        // One gain preserves the transients and stereo image.
        auto* out=static_cast<float*>(wave.data);
        float peak=.15f;
        for(unsigned i=0;i<2*wave.frameCount;++i)peak=std::max(peak,std::abs(out[i]));
        for(unsigned i=0;i<2*wave.frameCount;++i)out[i]*=.87f/peak;
    }
    bool load(const std::string& path){
        wave=LoadWave(path.c_str());
        if(!wave.data||!wave.frameCount||!wave.channels||!wave.sampleRate)return false;
        WaveFormat(&wave,SampleRate,32,2);
        return wave.data&&wave.frameCount&&wave.sampleRate==SampleRate&&
               wave.sampleSize==32&&wave.channels==2;
    }
};
using Effects=std::array<Clip,Count>;

// Edit at load time. Each release occupies one voice with sample-accurate
// offsets, including when the renderer skips a frame or a guest catches up.
struct Slice {
    Cue source;
    unsigned at,first,last,duration; // start, source in/out (can reverse), output length, all in ms
    float gain,side{};               // negative leans left, positive right
};
bool compose(Effects& clips,Cue dest,std::initializer_list<Slice> layers){
    constexpr unsigned ms=SampleRate/1000;
    unsigned frames=0;
    for(auto l:layers){
        const Wave& w=clips[l.source].wave;
        if(!l.duration||!w.data||w.sampleSize!=32||w.channels!=2||w.sampleRate!=SampleRate||
           std::max(l.first,l.last)*ms+1>=w.frameCount)return false;
        frames=std::max(frames,(l.at+l.duration)*ms);
    }
    auto* out=clips[dest].allocate(frames);
    if(!out)return false;
    for(auto l:layers){
        const auto* in=static_cast<const float*>(clips[l.source].wave.data);
        const unsigned n=l.duration*ms;
        const double step=(double(l.last)-l.first)/l.duration;
        const float left=l.gain*std::min(1.f,1.f-l.side),right=l.gain*std::min(1.f,1.f+l.side);
        const float fade=float(n/3);
        for(unsigned i=0;i<n;++i){
            const double src=l.first*ms+step*i;
            const auto at=static_cast<unsigned>(src);
            const float f=float(src-at);
            const float env=std::min({1.f,float(i)/ms,float(n-i-1)/fade});
            const unsigned j=2*(l.at*ms+i);
            out[j]+=left*env*std::lerp(in[2*at],in[2*at+2],f);
            out[j+1]+=right*env*std::lerp(in[2*at+1],in[2*at+3],f);
        }
    }
    clips[dest].normalize();
    return true;
}

// A struck body with two inharmonic modes, mixed with a swept band of
// friction noise. The body settles faster than the surrounding scrape.
struct Stroke {
    unsigned at,ms;
    float fromHz,toHz,gain,noise{},riseMs{.5f};
};
bool synth(Effects& clips,Cue cue,unsigned tailMs,std::initializer_list<Stroke> strokes){
    constexpr unsigned ms=SampleRate/1000;
    constexpr float radians=6.2831853f/SampleRate;
    unsigned frames=0;
    for(auto s:strokes)frames=std::max(frames,(s.at+s.ms+tailMs)*ms);
    auto* out=clips[cue].allocate(frames);
    if(!out)return false;
    uint32_t seed=InitialNoise+uint32_t(cue); // Never advance gameplay pitch jitter.
    for(auto s:strokes){
        const unsigned n=s.ms*ms;
        const float rise=s.riseMs*ms;
        float phase=0,low=0,band=0;
        for(unsigned i=0;i<n;++i){
            const float t=float(i)/n,fall=1.f-t;
            const float bend=fall*fall*fall;
            const float sweep=s.fromHz>s.toHz?1.f-bend*bend:t;
            seed=seed*1664525u+1013904223u;
            const float white=float(seed>>8)/8388608.f-1.f;
            const float f=2.f*std::sin(.5f*radians*std::lerp(s.fromHz,s.toHz,sweep));
            band+=f*(white-low-.65f*band);
            low+=f*band;
            const float grit=.85f*band/std::sqrt(f)+.28f*white;
            const float drop=bend*bend*bend*bend;
            phase+=radians*std::lerp(s.fromHz,s.toHz,s.fromHz>s.toHz?1.f-drop*drop:t);
            const float ring=.76f*std::sin(phase)+fall*(.36f*std::sin(1.47f*phase)+
                                                        .24f*fall*std::sin(2.71f*phase));
            const float x=std::lerp(ring,grit,s.noise);
            const float decay=std::min(1.f,(n-1.f-i)/(n-rise));
            const float env=std::min(1.f,float(i)/rise)*decay*decay;
            out[2*(s.at*ms+i)]+=s.gain*env*x;
        }
    }
    // Diffuse early reflections inside the clip. Damped, unequal delays give
    // width without splitting the attack or leaving a live reverb bus ringing.
    float wall[2]{};
    for(unsigned i=0;i<frames;++i){
        const float dry=std::tanh(1.24f*out[2*i]);
        const float fade=std::min(1.f,float(frames-i-1)/(12*ms));
        for(unsigned ch=0;ch<2;++ch){
            const auto tap=[&](unsigned delay){return i<delay?0.f:out[2*(i-delay)+ch];};
            const float reflected=.22f*tap(ch?733:577)-.17f*tap(ch?1123:1327)+.13f*tap(ch?1969:1789);
            wall[ch]+=.41f*(reflected-wall[ch]);
            out[2*i+ch]=(dry+wall[ch])*fade;
        }
    }
    clips[cue].normalize();
    return true;
}

bool loadEffects(Effects& clips){
    bool ok=true;
    for(int i=0;i<Tempest;++i)if(!clips[i].load(soundPath(i)))ok=false;
    auto edit=[&](Cue dest,std::initializer_list<Slice> layers){
        if(!compose(clips,dest,layers))ok=false;
    };
    // Vesper: a staggered fork of electricity over rolling thunder, or
    // air sucked backwards into a tight, low collapse.
    edit(Tempest,{{Arc,0,19,610,510,.91f},{Rupture,36,12,960,1260,.47f},
                  {Arc,118,18,350,244,.65f,-.76f},{Arc,282,21,522,424,.72f,.8f},
                  {Arc,487,19,677,706,.55f,-.28f},{Arc,713,18,318,271,.32f,.56f}});
    edit(Undertow,{{Sweep,0,390,70,568,.59f},{Rot,0,312,1624,1640,.56f},
                   {Back,84,251,47,280,.51f,-.79f},{Dash,290,330,98,338,.54f,.78f},
                   {Hit,605,17,361,515,.82f},{Rot,620,2590,1740,955,.16f}});
    // Rook: a row of diminishing impacts, or an expanding double ignition.
    edit(FaultLine,{{Quake,0,22,603,670,.85f},{Piston,0,39,299,242,.65f},
                    {Rupture,48,11,931,1250,.78f}});
    edit(Fracture,{{Piston,0,45,174,106,.80f},{Hit,0,18,260,253,.54f},
                   {Quake,6,30,472,421,.72f}});
    edit(Meltdown,{{Hit,0,20,227,213,.81f},{Flame,8,55,770,683,.84f},
                   {Dash,51,129,374,375,.61f,-.46f},{Back,78,37,245,284,.48f,.46f},
                   {Flame,276,53,976,1190,.63f},{Rupture,310,145,740,840,.36f},
                   {Arc,416,93,420,556,.53f,-.25f}});
    // Sable's parallel beams sustain together. The radial burst alternates
    // sides, while all three pellets of a primary fit in one transient.
    edit(Skywire,{{Rail,0,14,409,366,.74f},{Lance,3,19,1230,1450,.89f},
                  {Lance,32,27,1010,922,.45f,-.8f},{Lance,61,31,1060,1040,.44f,.8f},
                  {Rail,52,16,189,137,.58f,-.79f},{Rail,107,16,241,154,.51f,.8f}});
    edit(Crossfire,{{Rail,0,14,393,396,.98f},{Piston,3,39,268,217,.47f},
                    {Rail,69,13,285,204,.76f,-.83f},{Rail,134,15,306,263,.80f,.83f},
                    {Rail,219,13,340,301,.67f,-.61f},{Rail,284,13,353,279,.69f,.61f},
                    {Rail,381,12,457,526,.96f},{Hit,392,18,264,298,.45f}});
    edit(Scatter,{{Rail,0,13,371,409,.86f},{Piston,0,42,253,237,.57f},
                  {Rail,8,15,190,131,.64f,-.72f},{Rail,18,14,238,175,.65f,.72f},
                  {Hit,10,20,250,229,.50f}});
    // Enemy preparation and release are separate. Interrupting a windup
    // must never play the strike, even during an offline recording.
    edit(DrawBlade,{{Metal,0,139,263,142,.73f},{Back,65,205,41,214,.62f}});
    edit(Slash,{{Cut,0,135,361,281,.9f},{Hit,17,19,238,173,.53f}});
    edit(Chamber,{{Piston,0,40,130,73,.84f},{Piston,121,47,275,174,.75f}});
    edit(Volley,{{Piston,0,41,220,170,.58f},{Rail,0,13,250,281,.78f},
                 {Rail,48,16,252,226,.70f,-.48f},{Rail,96,14,272,203,.67f,.48f}});
    edit(LockOn,{{Lance,0,1156,796,274,.7f},{Rail,217,162,25,107,.45f}});
    edit(Beam,{{Arc,0,20,236,204,.48f},{Lance,8,171,891,473,.87f}});
    edit(WindUp,{{Piston,0,42,247,308,.76f},{Sweep,84,70,412,368,.63f}});
    edit(Crush,{{Hit,0,21,258,282,.87f},{Quake,35,19,680,773,.74f},
                {Piston,139,43,331,427,.54f}});

    auto sound=[&](Cue c,std::initializer_list<Stroke> strokes,unsigned tail=75){
        if(!synth(clips,c,tail,strokes))ok=false;
    };
    auto reaction=[&](Reaction r,std::initializer_list<Stroke> strokes){
        sound(reactionCue(r),strokes);
    };
    // Diver mechanics: a blade flurry, a buckling steel shell and a relay
    // snapping shut. Keep the small, frequent contacts shorter than a swing.
    reaction(Reaction::Cadence,{{0,61,5100,1400,.9f,1},{24,80,3350,750,1,1},
                                 {8,132,2270,2210,.23f},{55,111,590,123,.76f,.3f},
                                 {55,58,6950,2600,.8f,1},{62,111,974,867,.27f}});
    reaction(Reaction::Bastion,{{0,47,3400,730,1,1},{0,210,360,68,1,.17f},
                                 {12,185,405,397,.46f},{32,99,1550,260,.7f,.8f},
                                 {32,181,1294,1216,.32f}});
    reaction(Reaction::LockOn,{{0,31,2280,1900,.7f},{35,32,2280,1900,.6f},
                                {55,28,5700,2850,1,1},{56,92,1000,340,.83f,.36f},
                                {56,132,780,741,.36f}});
    // Imprints. The mine arms on the dash. Any eventual blast arrives separately.
    reaction(Reaction::Detonator,{{0,34,4700,1020,1.2f,1},{2,228,275,47,1.3f,.15f},
                                   {4,182,1700,105,.91f,1},{42,125,3000,420,.6f,1},
                                   {59,177,421,72,.7f,.8f}});
    reaction(Reaction::Slipmine,{{0,45,1690,260,.83f,.57f},{39,24,4420,1800,1,1},
                                  {65,72,1520,1590,.48f}});
    reaction(Reaction::Lifeline,{{0,186,194,62,1,.16f},{0,167,2300,420,.85f,1},
                                  {109,273,813,846,.42f,.08f,26},{134,204,830,3570,.82f,1,69},
                                  {130,234,1191,1223,.35f,.1f,21},{116,175,1726,1764,.17f,.4f,29},
                                  {144,176,168,74,.86f,.22f}});
    reaction(Reaction::FluxShield,{{0,39,3460,1090,.86f,.9f},{0,188,176,215,.7f,.16f,8},
                                    {16,174,474,504,.4f,.07f,14},{37,159,931,975,.41f,.11f},
                                    {47,151,850,2450,.59f,1,18}});
    reaction(Reaction::Feedback,{{0,53,6700,2080,.8f,.91f},{0,110,2120,685,.7f,.35f},
                                  {34,72,1950,1820,.43f},{65,74,1970,1820,.35f},
                                  {58,144,698,4740,.77f,.96f,48}});
    reaction(Reaction::GravityWell,{{0,52,1420,130,.8f,.51f},{0,185,290,2500,.91f,1,135},
                                     {8,153,74,121,.58f,.26f,107},{141,178,434,51,1,.28f}});
    reaction(Reaction::Execute,{{0,29,6360,2020,1,1},{5,46,1054,774,.49f},
                                 {19,104,322,85,1,.27f},{25,91,2600,180,.72f,1}});
    reaction(Reaction::Purge,{{0,38,315,177,.72f,.26f},{5,198,870,7340,1,1,33},
                               {42,127,1700,1900,.28f},{69,104,2830,3130,.19f}});
    reaction(Reaction::Echo,{{0,64,990,227,.83f,.45f},{0,53,4800,1430,.67f,1},
                              {84,75,883,208,.53f,.46f},{84,49,4070,1200,.42f,1},
                              {157,64,730,161,.25f,.58f}});
    // Incoming curses drag down, catch or sputter. A Warden block rings
    // like the same plate heard in its windup.
    reaction(Reaction::Snare,{{0,72,1980,236,.84f,.83f},{38,94,1420,118,.81f,.74f},
                               {82,134,780,74,.93f,.51f},{99,103,2290,1980,.27f}});
    reaction(Reaction::Siphon,{{0,222,1260,161,.68f,.74f},{3,248,790,121,.63f,.75f},
                                {18,254,2740,316,.59f,1,94},{38,225,290,214,.5f,.23f,68}});
    reaction(Reaction::Static,{{0,39,7260,2110,.95f,1},{5,152,131,97,.51f,.37f},
                                {43,25,6100,3240,.89f,1},{64,52,3320,1790,.8f,.92f},
                                {131,60,7010,830,.65f,1}});
    reaction(Reaction::Rupture,{{0,65,2690,650,1,.95f},{0,143,312,54,.91f,.38f},
                                 {75,141,221,43,.9f,.25f},{83,93,3860,870,.77f,1}});
    reaction(Reaction::Block,{{0,32,5650,1950,1.3f,1},{0,79,401,164,.64f,.35f},
                               {1,189,940,918,.61f},{1,111,1627,1601,.38f}});
    reaction(Reaction::Backfire,{{0,34,2400,257,.95f,.84f},{0,94,260,89,.85f,.22f},
                                  {64,96,1760,678,.83f,.61f},{158,89,1160,462,.73f,.67f}});

    sound(Brace,{{0,69,3040,625,.9f,.86f},{0,203,925,918,.5f},{87,50,4190,885,1,1},
                 {87,168,482,301,.75f,.29f},{99,235,1590,620,.71f,1,97}});
    sound(ShieldBash,{{0,45,5480,1240,1.15f,1},{0,239,305,56,1.26f,.18f},
                      {2,205,945,918,.46f},{9,163,1627,1601,.3f},{43,187,1170,167,.93f,.91f}},115);
    sound(HexCharge,{{0,103,1770,326,.52f,.4f},{0,335,491,612,.57f,.23f,202},
                     {27,333,499,625,.56f,.2f,176},{55,295,970,5200,.81f,1,190},
                     {91,56,5870,1380,.51f,.93f},{167,48,4630,1360,.51f,.91f}});
    sound(HexCast,{{0,43,6720,1660,1,1},{0,181,1780,176,.7f,.42f},
                   {5,218,1645,142,.56f,.38f},{41,108,4020,2380,.62f,1},
                   {126,160,2310,375,.7f,.9f}},102);
    sound(Skitter,{{0,29,2940,1530,.83f,.77f},{26,31,5250,2470,1,1},
                   {69,44,2810,1090,.91f,.64f},{89,71,4300,820,.8f,.99f}},54);
    sound(Fang,{{0,56,4460,724,1,1},{9,94,831,206,.72f,.31f},
                {30,110,1640,181,.71f,.86f}},57);
    // Small hostile ground contacts leave space for the actual release.
    sound(Spark,{{0,39,6250,2720,.9f,1},{2,88,1360,260,.74f,.45f}},43);
    sound(Cinder,{{0,75,940,131,1,.84f},{0,111,213,71,.8f,.4f}},43);
    sound(Spore,{{0,84,750,103,.8f,.6f},{29,77,435,110,.57f,.4f}},43);

    // Give each boss a distinct material during preparation. Keep all of
    // the damaging beats on the separate release and contact cues.
    sound(Crown,{{0,250,481,119,.79f,.62f},{0,358,109,125,.67f,.2f,125},
                 {44,410,219,244,.55f,.32f,180},{111,310,860,3200,.75f,1,155}},110);
    sound(Scythe,{{0,116,4240,780,.8f,1},{0,287,708,631,.45f},
                  {69,210,1270,1118,.39f},{88,341,252,3980,1,1,215}},105);
    sound(Spinneret,{{0,95,1800,1641,.55f},{35,95,2320,1974,.51f},
                     {79,95,1770,1613,.49f},{107,291,1220,1300,.43f,.24f,163},
                     {109,355,1261,1310,.38f,.32f,183},{133,299,1900,4240,.81f,1,197}},115);
    sound(Column,{{0,214,261,63,.85f,.42f},{64,226,244,62,.62f,.31f},
                  {95,370,77,103,.83f,.3f,185},{128,349,398,870,.67f,.85f,200},
                  {195,197,344,314,.44f,.37f},{261,193,356,317,.44f,.37f}},112);
    sound(Stamp,{{0,67,3900,468,1.2f,1},{0,293,300,45,1.25f,.18f},
                 {13,316,1260,90,.97f,1},{51,325,197,57,.7f,.5f},
                 {102,168,3370,350,.52f,1}},148);
    sound(Salvo,{{0,149,2330,216,.95f,.88f},{0,197,344,78,.89f,.28f},
                 {47,149,1750,213,.9f,.79f},{103,116,3190,420,.85f,.94f},
                 {119,204,398,76,.77f,.5f},{156,153,2210,319,.82f,.81f}},115);
    sound(Wavefront,{{0,43,6280,1310,.88f,1},{0,314,283,50,.99f,.12f},
                     {15,348,200,960,.57f,.89f,106},{87,375,2800,177,.83f,1,77},
                     {93,264,760,110,.38f,.23f}},152);
    // Regional signatures: erupting pools, bell, fan of glass and falling presses.
    sound(Rust,{{0,125,1160,101,.86f,.76f},{0,293,350,53,.94f,.35f},
                {31,287,140,2250,.79f,1,85},{103,147,610,82,.68f,.36f},
                {154,218,523,68,.67f,.4f},{197,154,2290,203,.66f,1}},134);
    sound(Bell,{{0,65,3150,410,.97f,1},{0,415,203,56,.94f,.22f},
                {1,684,290,282,.64f},{2,553,462,454,.5f},{4,452,1114,1081,.4f},
                {62,334,720,181,.57f,.94f}},183);
    sound(Prism,{{0,99,4410,1370,.91f,1},{0,191,280,96,.98f,.29f},
                 {13,284,1280,1260,.52f,.19f},{38,244,2260,2221,.43f,.24f},
                 {66,315,3490,3450,.29f,.3f},{66,255,2730,6170,.64f,1,70}},135);
    sound(Press,{{0,85,3520,380,1.2f,1},{0,243,396,67,.94f,.28f},
                 {62,185,580,96,.79f,.69f},{114,243,286,45,1.22f,.14f},
                 {114,155,2030,264,1,1},{179,182,1310,142,.74f,.88f}},153);
    sound(Reap,{{0,221,5320,367,1.1f,1},{0,332,788,594,.51f,.15f},
                {7,153,384,89,.97f,.31f},{53,274,660,4810,.82f,1,111},
                {156,148,3320,175,.93f,1},{158,198,222,49,.82f,.37f}},134);
    sound(Plow,{{0,130,4170,649,1,1},{0,269,248,61,1,.25f},
                {37,385,219,72,.77f,.66f},{62,434,2510,490,.75f,.95f,114},
                {97,270,728,617,.39f},{139,283,628,533,.36f}},120);
    sound(Web,{{0,78,3720,1640,.8f,.88f},{1,190,1830,763,.48f,.11f},
               {26,113,3210,1180,.41f},{45,176,1490,615,.48f,.26f},
               {69,154,5690,1190,.82f,1},{84,292,332,67,.96f,.48f},
               {130,245,880,3190,.65f,.98f,82}},137);
    sound(Rift,{{0,76,3380,423,1,1},{0,450,176,44,1.16f,.2f},
                {1,345,450,98,.7f,.33f},{53,351,418,92,.57f,.19f},
                {98,341,3000,211,.86f,1},{168,345,196,42,.89f,.31f}},177);
    sound(Spokes,{{0,84,6530,915,1,1},{0,286,382,56,.93f,.24f},
                  {3,395,2820,381,.49f,.33f},{7,475,971,141,.64f,.17f},
                  {53,335,540,2890,.78f,.92f,96}},144);
    return ok;
}

struct Voice {
    double cursor{};
    float gain{},rate{},pan{.5f};
    void mix(Block& block,const Clip& clip,bool loop=false){
        if(!rate)return;
        // Match raylib's stereo pan law. Its pan parameter is the left weight.
        const auto weight=[](float x){return .5f*x*(3.f-x*x);};
        const float left=gain*weight(pan),right=gain*weight(1.f-pan);
        const auto* samples=static_cast<const float*>(clip.wave.data);
        const std::size_t frames=clip.wave.frameCount;
        for(std::size_t i=0;i<block.size();i+=2){
            if(cursor>=double(frames)){
                if(!loop){rate=0;break;}
                cursor-=double(frames);
            }
            const auto at=static_cast<std::size_t>(cursor);
            const auto next=at+1<frames?at+1:(loop?0:at);
            const float f=float(cursor-double(at));
            block[i]+=left*std::lerp(samples[at*2],samples[next*2],f);
            block[i+1]+=right*std::lerp(samples[at*2+1],samples[next*2+1],f);
            cursor+=rate;
        }
    }
};

// RIFF sizes and PCM data are always little-endian, including on a big-endian host.
void put16(char* dst,uint16_t x){
    dst[0]=char(x&255u); dst[1]=char(x>>8);
}
void put32(char* dst,uint32_t x){
    put16(dst,uint16_t(x)); put16(dst+2,uint16_t(x>>16));
}
struct Capture {
    Effects effects{};
    std::array<Clip,3> loops{};
    std::array<std::array<Voice,Polyphony>,Count> voices{};
    std::array<Voice,3> stems{};
    std::ofstream out;
    uint32_t bytes{};
    bool pending{},full{};

    void header(){
        // Canonical PCM header. The placeholder is patched after the final block.
        char data[44]{};
        std::copy_n("RIFF",4,data);
        std::copy_n("WAVEfmt ",8,data+8);
        std::copy_n("data",4,data+36);
        put32(data+4,36u+bytes); put32(data+16,16);
        put16(data+20,1); put16(data+22,2); put32(data+24,SampleRate);
        put32(data+28,SampleRate*4); put16(data+32,4); put16(data+34,16);
        put32(data+40,bytes);
        out.write(data,sizeof(data));
    }
    bool open(const std::filesystem::path& path){
        if(!loadEffects(effects))return false;
        for(int i=0;i<3;++i)if(!loops[i].load(bedPath(i)))return false;
        out.open(path,std::ios::binary|std::ios::trunc);
        if(!out)return false;
        header();
        return bool(out.flush());
    }
    void flush(const Tracks& tracks){
        if(!pending||!out||full)return;
        pending=false;
        constexpr uint32_t blockBytes=BlockFrames*4;
        if(bytes>std::numeric_limits<uint32_t>::max()-36u-blockBytes){
            // Keep the already-written portion playable and report truncation.
            full=true;
            return;
        }
        Block mix{};
        for(int i=0;i<Count;++i)
            for(auto& voice:voices[i])voice.mix(mix,effects[i]);
        for(int i=0;i<3;++i){
            auto& v=stems[i];
            if(!tracks[i].active){v={};continue;}
            v.gain=tracks[i].level;
            v.rate=1;
            v.mix(mix,loops[i],true);
        }
        std::array<char,blockBytes> pcm{};
        for(std::size_t i=0;i<mix.size();++i){
            const float value=std::clamp(mix[i]*Master,-1.f,1.f);
            const auto sample=static_cast<int16_t>(std::lround(value*32767.f));
            put16(pcm.data()+i*2,static_cast<uint16_t>(sample));
        }
        out.write(pcm.data(),std::streamsize(pcm.size()));
        if(out)bytes+=blockBytes;
    }
    bool finish(const Tracks& tracks){
        flush(tracks);
        if(out.seekp(0))header();
        out.close();
        return !full&&bool(out);
    }
};
}
struct Mixer::Impl {
    std::array<Bank,Count> bank{};
    std::array<Group,Families> groups{};
    std::array<Trigger,Count*Polyphony> starts{};
    std::size_t startCount{};
    float recentPower{};
    Tracks tracks{};
    std::unique_ptr<Capture> capture;
    bool enabled{}, muted{};
    double clock{};
    float previousStride{};
    int lastElement{-1};
    BanditCall lastCall{};
    std::array<uint32_t,MaxEnemies> winding{};
    int windingCount{};
    uint32_t noise{InitialNoise};
    float jitter(){
        noise=noise*1664525u+1013904223u;
        return (float(noise>>8)/16777216.f-.5f)*.155f;
    }
    explicit Impl(bool ready) {
        if(!ready)return;
        SetAudioStreamBufferSizeDefault(4096);
        InitAudioDevice();
        enabled=IsAudioDeviceReady();
        if(!enabled){TraceLog(LOG_WARNING,"Audio output unavailable. Continuing silently.");return;}
        Effects effects;
        if(!loadEffects(effects))TraceLog(LOG_WARNING,"Some combat sounds could not be loaded.");
        for(int i=0;i<Count;i++){
            auto& b=bank[i];
            b.seconds=double(effects[i].wave.frameCount)/SampleRate;
            b.original=LoadSoundFromWave(effects[i].wave);
            if(b.original.frameCount)for(std::size_t j=0;j<aliases(i);++j)
                b.pool[j]=LoadSoundAlias(b.original);
        }
        for(int i=0;i<3;i++){
            auto& t=tracks[i];
            t.music=LoadMusicStream(bedPath(i).c_str());
            if(!t.music.frameCount)continue;
            t.music.looping=true;
            SetMusicVolume(t.music,0);
        }
    }
    ~Impl(){
        endCapture();
        if(!enabled)return;
        for(auto& t:tracks)if(t.music.frameCount)UnloadMusicStream(t.music);
        for(auto& b:bank)if(b.original.frameCount){
            for(auto& s:b.pool)if(s.frameCount)UnloadSoundAlias(s);
            UnloadSound(b.original);
        }
        CloseAudioDevice();
    }
    bool beginCapture(const std::filesystem::path& output){
        if(enabled||capture||output.empty())return false;
        auto next=std::make_unique<Capture>();
        if(!next->open(output))return false;
        capture=std::move(next);
        bank={};groups={};tracks={};clock=0;noise=InitialNoise;recentPower=0;
        for(int i=0;i<Count;++i)bank[i].seconds=double(capture->effects[i].wave.frameCount)/SampleRate;
        previousStride=0;lastElement=-1;windingCount=0;muted=false;
        return true;
    }
    bool endCapture(){
        if(!capture)return true;
        const bool ok=capture->finish(tracks);
        capture.reset();
        return ok;
    }
    void reset(){
        if(!enabled&&!capture)return;
        if(capture){
            capture->flush(tracks);
            capture->voices={};
        }
        for(auto& b:bank){
            if(enabled)for(auto& s:b.pool)if(s.frameCount)StopSound(s);
            b.ready=0;b.remote=false;
        }
        groups={};recentPower=0;
        lastElement=-1;previousStride=0;windingCount=0;lastCall={};
    }
    void queue(Trigger cmd,bool priority=false){
        if((!enabled&&!capture)||muted||cmd.gain<.005f)return;
        auto& b=bank[cmd.cue];
        if((!capture&&!b.original.frameCount)||(!priority&&clock<b.ready)||b.queued>=aliases(cmd.cue))return;
        ++b.queued;
        b.ready=clock+cmd.interval;
        cmd.gain=std::clamp(cmd.gain,0.f,.85f);
        cmd.rate=std::clamp(cmd.rate,.36f,2.f);
        starts[startCount++]=cmd;
    }
    void launch(){
        if(!startCount)return;
        // Budget only accepted onsets, never raw event counts. Account for
        // recent impacts without changing the gain of beds or active tails.
        float power=0;
        for(std::size_t i=0;i<startCount;++i)power+=starts[i].gain*starts[i].gain;
        // A lone ultimate (.82 squared) still plays at its authored level.
        constexpr float headroom=.70f;
        const float trim=std::sqrt(headroom/std::max(headroom,power+recentPower));
        recentPower=std::min(2.f,recentPower+power*trim*trim);
        for(std::size_t i=0;i<startCount;++i){
            const auto& cmd=starts[i];
            auto& b=bank[cmd.cue];
            --b.queued;
            const auto index=b.index++%aliases(cmd.cue);
            if(capture){
                capture->voices[cmd.cue][index]={0.,cmd.gain*trim,cmd.rate,cmd.pan};
            }else if(const Sound sound=b.pool[index];sound.frameCount){
                SetSoundVolume(sound,cmd.gain*trim);
                SetSoundPitch(sound,cmd.rate);
                SetSoundPan(sound,cmd.pan);
                PlaySound(sound);
            }
        }
        startCount=0;
    }
    void offer(Family family,Trigger cmd,int priority=0){
        auto& g=groups[family];
        const auto& b=bank[cmd.cue];
        if(clock<g.ready||cmd.gain<.005f||(clock<b.ready&&(!b.remote||family==Guest)))return;
        const float score=float(priority)+cmd.gain;
        if(score>g.score||(score==g.score&&cmd.cue<g.best.cue)){
            g.best=cmd;
            g.score=score;
        }
    }
    void commit(Family family,float spacing){
        auto& g=groups[family];
        if(!g.score)return;
        g.score=0;
        auto& end=*std::min_element(g.ends.begin(),g.ends.end());
        auto& b=bank[g.best.cue];
        // The local choice is committed first. A matching remote sound can
        // neither double it now nor suppress it in a later guest snapshot.
        if(clock<end||(family==Guest&&clock<b.ready))return;
        queue(g.best,b.remote);
        b.remote=family==Guest;
        end=clock+b.seconds/g.best.rate;
        g.ready=clock+spacing;
    }
    void frame(float dt,bool playing,bool paused,bool boss,bool mute){
        if(!enabled&&!capture)return;
        if(capture){
            // Events for this step arrive after frame(). Commit the previous
            // step first, even when no events arrived after victory.
            capture->flush(tracks);
            capture->pending=true;
        }
        clock+=dt;
        recentPower*=std::exp(-3.2f*dt); // Account for the first ~300 ms of a hit.
        if(enabled&&muted!=mute){muted=mute;SetMasterVolume(muted?0.f:Master);}
        const float ambient=playing?.107f:.19f;
        const float gain=paused?.19f:1.f;
        const float levels[]={ambient,playing&&!boss?gain*.285f:.0f,boss&&playing?.34f*gain:0.f};
        for(int i=0;i<3;i++){
            auto& t=tracks[i]; auto& m=t.music;
            if(!capture&&!m.frameCount)continue;
            t.level+=(levels[i]-t.level)*(1.f-std::exp(-dt*(paused?7.f:2.65f)));
            t.active=t.level>.0005f||levels[i]>0;
            if(capture)continue;
            SetMusicVolume(m,t.level);
            if(t.active) {
                if(!IsMusicStreamPlaying(m))PlayMusicStream(m);
                UpdateMusicStream(m);
            }else if(IsMusicStreamPlaying(m))StopMusicStream(m);
        }
    }
    void hostile(const Threat& t,Vec2 d,bool preparing,uint32_t id){
        const float pan=std::clamp(.5f-(d.x-d.z)*.041f,.13f,.87f);
        const float gain=(preparing?(t.tell==Skitter?.17f:.25f):t.level)/(1.f+.011f*lengthSq(d));
        const float pitch=.964f+.012f*float(id%7);
        offer(preparing?Warning:Attack,{preparing?t.tell:t.release,gain,pitch,pan,preparing?.27f:.21f});
    }
    void bossAttack(const State& s,const Enemy& enemy,Vec2 d,bool preparing,float pattern){
        if(!(pattern>=0&&pattern<=3)||std::trunc(pattern)!=pattern)return;
        constexpr Cue charge[]={Crown,Scythe,Spinneret,Column};
        constexpr Cue district[]={Rust,Bell,Prism,Press};
        constexpr float pitch[]={1.f,.91f,1.16f,.86f};
        const unsigned form=unsigned(enemy.bossForm);
        if(form>=std::size(charge))return;
        // Match the four attacks in pursuit.inl and hunts.inl. Later stings,
        // teeth and rotating spokes only sound on their real Blast events.
        const Cue strikes[][4]={{Stamp,Salvo,Wavefront,district[unsigned(themeFor(s.seed))]},
                                {Reap,Salvo,Press,Plow},
                                {Stamp,Salvo,Rust,Web},
                                {Rift,Salvo,Wavefront,Spokes}};
        const Cue c=preparing?charge[form]:strikes[form][int(pattern)];
        const float rate=pitch[form]*(preparing?.96f+.052f*pattern:1.f);
        const float pan=std::clamp(.5f-(d.x-d.z)*.035f,.17f,.83f);
        const float level=(preparing?.36f:.58f)/(1.f+.005f*lengthSq(d));
        // One boss per district. The pack cannot spend its warning or release.
        queue({c,level,rate,pan,.43f});
    }
    void reaction(const Event& e,int local,float pan,float distanceSq){
        if(e.slot<0||e.slot>=MaxPlayers||!(e.value>=0&&e.value<=float(Reaction::Backfire))||
           std::trunc(e.value)!=e.value)return;
        const auto r=Reaction(int(e.value));
        const bool own=e.slot==local;
        const bool danger=(r>=Reaction::Snare&&r<=Reaction::Rupture)||r==Reaction::Backfire;
        const bool defensive=danger||r==Reaction::Bastion||r==Reaction::Feedback||
                             r==Reaction::Purge||r==Reaction::FluxShield;
        const float level=r==Reaction::Lifeline?.57f:danger?.41f:r==Reaction::Block?.29f:.34f;
        const float gain=level*(own?1.f:.39f)/(1.f+.015f*distanceSq);
        // Use a stable target inflection. A dropped or duplicate reaction must
        // not advance jitter for a subsequent weapon impact.
        const float rate=.98f+.01f*float(e.id%5);
        const Trigger cmd{reactionCue(r),gain,rate,pan,r==Reaction::Lifeline?1.f:.18f};
        if(own&&r==Reaction::Lifeline)return offer(Rescue,cmd);
        const int priority=danger||r==Reaction::Lifeline?2:
                           r==Reaction::Purge||r==Reaction::Feedback||r==Reaction::Block?1:0;
        offer(!own?Guest:defensive?Status:ActionProc,cmd,priority);
    }
    void warnings(const State& s,Vec2 listener){
        // Windup is a pose, not an event. Key the leading edge by stable
        // enemy ID across array compaction and repeated guest snapshots.
        std::array<uint32_t,MaxEnemies> next{};
        int count=0;
        for(int i=0;i<s.enemyCount;++i){
            const auto& e=s.enemies[i];
            if(e.action!=EnemyAction::Windup||e.phase>.3f)continue;
            const auto* t=threat(e);
            if(!t&&e.kind!=EnemyKind::Boss)continue;
            next[count++]=e.id;
            const auto end=winding.begin()+windingCount;
            if(std::find(winding.begin(),end,e.id)!=end)continue;
            if(t)hostile(*t,e.pos-listener,true,e.id);
            else bossAttack(s,e,e.pos-listener,true,float(e.pattern));
        }
        winding=next;
        windingCount=count;
    }
    void events(const State& s,int local){
        if((!enabled&&!capture)||muted||local<0||local>=MaxPlayers)return;
        auto& p=s.players[local];
        warnings(s,p.pos);
        // The current call is snapshot state. Packet duplicates, skipped
        // frames and an ordinary render loop must not retrigger its squelch.
        const auto& radio=s.call;
        const bool edge=radio.phase!=lastCall.phase || radio.target!=lastCall.target;
        if(radio.phase==CallPhase::Calling) {
            const bool urgent=radio.ticks<=90 && lastCall.ticks>90;
            if(edge || urgent) {
                const auto* operatorBody=attacker(s,radio.target);
                const auto d=operatorBody?operatorBody->pos-p.pos:Vec2{};
                const auto pan=std::clamp(.5f-(d.x-d.z)*.029f,.21f,.79f);
                queue({Chamber,.19f,urgent?1.64f:1.32f,pan,.18f});
                queue({Note,.16f,urgent?2.06f:1.78f,pan,.18f});
            }
        }else if(edge && radio.phase==CallPhase::Jammed)queue({Spark,.21f,1.20f,.50f,.16f});
        else if(edge && radio.phase==CallPhase::Answered)queue({Boss,.29f,1.39f,.50f,.2f});
        lastCall=radio;
        if(int(p.element)!=lastElement && lastElement>=0)
            queue({Note,.088f,1.27f+.26f*int(p.element),.5f,.16f});
        lastElement=int(p.element);
        if(p.action==Action::Run && std::abs(p.stride-previousStride)>1.63f){
            previousStride=p.stride;
            queue({Hit,.059f,.88f+jitter(),.5f,.12f});
        }
        for(int i=0;i<s.eventCount;i++){
            auto& e=s.events[i];
            auto d=e.to-p.pos;
            const float pan=std::clamp(.5f-(d.x-d.z)*.032f,.15f,.85f);
            float gain=(e.slot==local?1.f:.76f)/(1.f+.015f*lengthSq(d));
            auto cue=[&](Cue c,float g,float pitch,float interval=.045f){
                queue({c,gain*g,pitch+jitter(),pan,interval});
            };
            // Pan weapon launches at the hands, not the far end of a beam.
            // The usual world cues still locate impacts at their targets.
            // A nearby ally firing first must not silence a local attack.
            auto weapon=[&](Cue c,float level,float pitch,float interval=.085f){
                const bool own=e.slot==local;
                const Vec2 origin=own?Vec2{}:e.from-p.pos;
                const float remote=c==Scatter?.29f:.41f;
                const float weight=own?1.f:remote/(1.f+.022f*lengthSq(origin));
                const float side=std::clamp(.5f-(origin.x-origin.z)*.041f,.13f,.87f);
                const float rate=e.kind==EventKind::Ultimate?pitch:pitch+jitter()*.65f;
                queue({c,level*weight,rate,side,interval},own);
            };
            const auto circuit=e.element==Element::Arc?Arc:e.element==Element::Fire?Flame:Rot;
            const auto diver=e.slot>=0&&e.slot<MaxPlayers?s.players[e.slot].diver:Diver::Vesper;
            const bool hammer=diver==Diver::Rook;
            switch(e.kind){
                case EventKind::Trigger:reaction(e,local,pan,lengthSq(d));break;
                case EventKind::Ultimate: {
                    if(e.slot<0||e.slot>=MaxPlayers||e.id>=std::size(ultimates))break;
                    const Cue release=ultimates[e.id];
                    weapon(release,.82f,1.f,.18f);
                    // skills.inl emits the rays, first slam or blast right
                    // after the announcement. Their sound is already in
                    // the release. Keep hits and later fault steps.
                    const auto companion=release==Skywire||release==Crossfire?EventKind::Rail:
                                         release==FaultLine?EventKind::Quake:EventKind::Blast;
                    while(i+1<s.eventCount){
                        const auto& next=s.events[i+1];
                        if(next.slot!=e.slot||next.kind!=companion)break;
                        // Skywire's outer lanes start to either side of the muzzle.
                        if(companion==EventKind::Rail ? next.value<2.f : next.from!=e.from)break;
                        ++i;
                        if(companion!=EventKind::Rail)break;
                    }
                    break;
                }
                case EventKind::Swing:
                    if(hammer){
                        const bool overhead=e.value>=1;
                        weapon(Piston,overhead?.52f:.44f,overhead?.83f:1.f);
                        cue(Sweep,overhead?.22f:.35f,overhead?.89f:1.20f,.13f);
                        break;
                    }
                    cue(e.value>=2?Cut:e.value>=1?Back:Sweep,.53f,e.value>=2?.78f:1.06f);
                    if(e.value>=2)cue(Sweep,.41f,.68f);
                    break;
                case EventKind::Quake: {
                    // Fault Line's later 2.25 m contacts occur only if the
                    // lane is clear. Follow them outwards, not at the hands.
                    if(e.id==4&&e.value==2.25f){
                        queue({Fracture,.65f*gain,1.f+jitter(),pan,.06f},e.slot==local);
                        break;
                    }
                    const float pressure=e.id?float(std::min(e.id-1,3u)):0.f;
                    weapon(Quake,e.id?.47f:.61f,e.id?.95f:1.f);
                    if(e.id){
                        weapon(Rupture,.39f+.055f*pressure,1.07f-.083f*pressure,.21f);
                        cue(circuit,.21f,1.12f,.24f);
                    }
                    break;
                }
                case EventKind::Rail: {
                    if(e.value>=2.f){
                        const float cells=std::min(e.value-2.f,3.f);
                        weapon(Lance,.55f+.038f*cells,1.13f-.083f*cells,.16f);
                        cue(circuit,.21f,1.19f,.24f);
                    }else{
                        const bool pierce=e.value>=1.f;
                        if(diver==Diver::Sable&&s.players[e.slot].alternate){
                            // Scatter fires left, right and centre before
                            // reporting hits. A guest may receive only part.
                            for(int ray=1;ray<3&&i+1<s.eventCount;++ray){
                                const auto& next=s.events[i+1];
                                if(next.kind!=EventKind::Rail||next.slot!=e.slot||
                                   next.value!=e.value||next.from!=e.from)break;
                                ++i;
                            }
                            weapon(Scatter,pierce?.72f:.67f,pierce?.87f:1.f);
                        }else weapon(Rail,pierce?.73f:.66f,pierce?.84f:.99f);
                        if(pierce)weapon(Lance,.16f,1.62f,.11f);
                    }
                    break;
                }
                case EventKind::Dash:cue(Dash,.53f,.89f);break;
                case EventKind::Hit:
                    if(hammer&&s.players[e.slot].action==Action::Attack
                       &&s.players[e.slot].combo==0)cue(Quake,.30f,1.21f,.28f);
                    cue(Hit,diver==Diver::Sable?.33f:.45f,e.value>40?.68f:1.03f);
                    cue(Metal,.24f,.87f,.117f);break;
                case EventKind::Kill:
                    cue(Hit,.50f,.57f,.057f);
                    cue(Cut,.35f,.57f,.13f);break;
                case EventKind::Cast:cue(circuit,.77f,.9f,.24f);break;
                case EventKind::Blast:
                    if(e.slot<0){
                        const Cue impact=circuit==Arc?Spark:circuit==Flame?Cinder:Spore;
                        offer(Contact,{impact,.22f*gain,1.f,pan,.11f});
                    }else cue(circuit,.47f,.9f,.24f);
                    break;
                case EventKind::Chain:cue(Arc,.29f,1.34f,.152f);break;
                case EventKind::Ignite:cue(Flame,.28f,1.18f,.34f);break;
                case EventKind::Corrupt:cue(Rot,.2f,1.26f,.67f);break;
                case EventKind::Hurt:case EventKind::Down:cue(Hit,.68f,.5f);cue(Arc,.23f,.51f,.135f);break;
                case EventKind::EnemyAttack: {
                    const auto* enemy=attacker(s,e.id);
                    if(enemy&&enemy->kind==EnemyKind::Boss)
                        bossAttack(s,*enemy,e.from-p.pos,false,e.value);
                    else if(const auto* t=enemy?threat(*enemy):nullptr)
                        hostile(*t,e.from-p.pos,false,e.id);
                    else offer(Pack,{Back,.29f*gain,.56f,pan,.125f});
                    break;
                }
                case EventKind::Spawn:
                    if(int(e.value)==int(EnemyKind::Boss))queue({Boss,.71f,.83f,.5f,3.f});
                    else if(int(e.value)==int(EnemyKind::Elite))cue(Boss,.53f,1.4f,2.f);
                    break;
                case EventKind::Pickup:cue(Note,.2f,1.65f,.3f);break;
                case EventKind::Revive:case EventKind::Boon:case EventKind::Clear:
                    queue({Note,.36f,1.f,.5f,.25f});break;
                case EventKind::Victory:queue({Note,.58f,.76f,.5f,.23f});break;
                case EventKind::Defeat:queue({Boss,.5f,.52f,.5f,.7f});break;
                default:break;
            }
        }
        commit(Warning,.08f);
        commit(Attack,.065f);
        commit(Pack,.32f);
        commit(Contact,.075f);
        commit(Rescue,1.f);
        commit(Status,.09f);
        commit(ActionProc,.09f);
        commit(Guest,.15f);
        launch();
    }
};
Mixer::Mixer(bool enabled):impl(std::make_unique<Impl>(enabled)){}
Mixer::~Mixer()=default;
bool Mixer::beginCapture(const std::filesystem::path& output){return impl->beginCapture(output);}
bool Mixer::endCapture(){return impl->endCapture();}
void Mixer::frame(float dt,bool play,bool pause,bool boss,bool mute){impl->frame(dt,play,pause,boss,mute);}
void Mixer::events(const State& s,int local){impl->events(s,local);}
void Mixer::reset(){impl->reset();}
void Mixer::confirm(){impl->queue({Note,.189f,1.71f,.5f,.12f});impl->launch();}
} // namespace ml
