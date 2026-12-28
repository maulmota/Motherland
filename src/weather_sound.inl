// The same continuous generator feeds raylib and the offline mix. Keep
// this noise independent of combat jitter and out of the onset budget.
struct Weather {
    static constexpr int streamFrames=4096;
    Theme theme{};
    uint32_t seed{0x8eed318u};
    float snow{},rain{},snowGoal{},rainGoal{},gust{.8f},gustGoal{.8f};
    unsigned gustFrames{};
    struct Air {
        float bass{},wind{},whistle{},body{},spray{},drop{},splash{},water{},pitch{.24f};
    } air[2]{};

    float random(){
        seed=seed*1664525u+1013904223u;
        return float(seed>>8)/16777216.f;
    }
    void frame(bool playing,bool paused,bool boss,float dt){
        if(!playing)theme=Theme::Salt;
        if(dt<=0)return;
        const float gain=paused?.16f:boss?.68f:1.f;
        snowGoal=theme==Theme::Frost?gain:0.f;
        rainGoal=theme==Theme::Rain?gain:0.f;
    }
    bool audible()const{return snowGoal>0||rainGoal>0||snow>.0001f||rain>.0001f;}
    void mix(float* out,unsigned frames,float gain){
        if(!audible())return;
        for(unsigned i=0;i<frames;++i){
            // Sample ramps avoid block edges during a pause or a crossing.
            snow+=(snowGoal-snow)*.00014f;
            rain+=(rainGoal-rain)*.00014f;
            if(!gustFrames){
                gustGoal=.55f+.60f*random();
                gustFrames=18000u+unsigned(57000.f*random());
            }
            --gustFrames;
            gust+=(gustGoal-gust)*.000064f;
            for(auto& a:air){
                const float white=2.f*random()-1.f;
                a.bass+=.009f*(white-a.bass);
                a.wind+=.048f*(white-a.wind);
                // Wind across a pipe. A shared gust shifts both resonances,
                // with independent turbulence on either side of the player.
                const float f=.047f+.032f*gust;
                a.whistle+=f*(white-a.body-.10f*a.whistle);
                a.body+=f*a.whistle;
                const float drift=gust*(.080f*(a.wind-a.bass)+.0045f*a.whistle);

                // A broad sheet of rain, small spatters and occasional
                // resonant drops hitting standing water in the foreground.
                a.spray+=.42f*(white-a.spray);
                a.drop*=.996f;
                if(random()<.00068f){
                    a.drop=.018f+.032f*random();
                    a.pitch=.15f+.38f*random();
                    a.splash+=.014f*random();
                }
                a.splash-=a.pitch*(a.water+.053f*a.splash);
                a.water+=a.pitch*a.splash;
                const float shower=(.017f+a.drop)*(a.spray-a.wind)+a.water+.022f*a.wind;
                *out++ += gain*(snow*drift+rain*shower);
            }
        }
    }
    void feed(AudioStream stream){
        if(!IsAudioStreamValid(stream))return;
        if(!audible()){
            if(IsAudioStreamPlaying(stream))StopAudioStream(stream);
            return;
        }
        // Fill the two raylib sub-buffers on the main thread. No device
        // callback can retain a pointer to a retired session or snapshot.
        for(int i=0;i<2&&IsAudioStreamProcessed(stream);++i){
            std::array<float,2*streamFrames> block{};
            mix(block.data(),streamFrames,1.f);
            UpdateAudioStream(stream,block.data(),streamFrames);
        }
        if(!IsAudioStreamPlaying(stream))PlayAudioStream(stream);
    }
};

bool loadWeatherSounds(Effects& clips){
    bool ok=true;
    auto sound=[&](Cue c,std::initializer_list<Stroke> strokes,unsigned tail=55){
        if(!synth(clips,c,tail,strokes))ok=false;
    };
    auto edit=[&](Cue c,std::initializer_list<Slice> layers){
        if(!compose(clips,c,layers))ok=false;
    };

    // Edges gathering on ice, a double latch, a wet intake and a coil
    // buzzing under load. The windup contains no strike or delayed hit.
    sound(BladeIce,{{0,73,4530,1150,.74f,1},{6,197,1630,1480,.32f,.21f},
                    {78,178,860,5210,.67f,1,91},{102,136,2740,2880,.22f,.16f,43}});
    sound(Skate,{{0,48,6130,1280,.93f,1},{0,139,570,151,.81f,.26f},
                 {16,213,2400,430,.91f,.98f},{27,175,1820,1330,.29f,.12f}});
    sound(Breech,{{0,81,950,148,.85f,.44f},{0,35,3410,981,.86f,.96f},
                  {94,111,441,83,.92f,.25f},{94,77,3010,372,.91f,.92f},
                  {122,231,186,331,.41f,.33f,121}});
    sound(Shell,{{0,63,4150,271,1.1f,1},{0,236,266,51,1.23f,.22f},
                 {24,190,1360,183,.84f,.94f},{67,265,392,1431,.61f,.66f,41}},103);
    sound(Gurgle,{{0,137,189,71,.7f,.52f},{4,66,361,740,.45f,.39f},
                  {58,77,274,456,.53f,.41f},{109,125,131,328,.64f,.22f},
                  {131,157,432,1530,.52f,.91f,77}});
    sound(Drain,{{0,117,1510,240,.78f,.92f},{0,184,444,78,.66f,.31f},
                 {42,226,307,58,.71f,.44f},{62,184,1180,173,.49f,.85f,45}});
    sound(Coil,{{0,41,3720,1390,.64f,.83f},{2,315,217,444,.46f,.16f,127},
                {14,301,229,464,.41f,.22f,116},{158,39,5110,2070,.49f,.86f},
                {213,69,3810,1400,.57f,.94f}});
    sound(Discharge,{{0,49,7290,2390,.98f,1},{0,162,821,116,.68f,.44f},
                     {17,143,371,76,.75f,.29f},{41,51,4370,1490,.71f,.95f},
                     {77,130,1510,241,.67f,.86f}});

    // The drill spins up through a low motor. The siphon instead draws
    // air into a resonating chamber. Both leave time to dodge in silence.
    sound(IceMotor,{{0,110,1280,208,.87f,.86f},{0,493,71,168,.88f,.21f,177},
                    {63,380,311,752,.51f,.36f,147},{109,401,512,5270,.83f,.95f,265},
                    {145,245,1772,1690,.30f,.23f}},100);
    sound(Downpour,{{0,176,671,87,.78f,.51f},{0,472,273,118,.86f,.26f,51},
                    {27,448,180,93,.8f,.39f,120},{54,455,3870,243,.91f,1,249},
                    {80,191,186,421,.41f,.3f},{158,144,267,581,.43f,.28f}},102);

    // One voice for the release of each marked shape. Any later floor
    // fracture or discharge gets its own positional Blast at actual contact.
    edit(Drill,{{Shell,0,0,212,197,.72f},{Skate,9,0,236,415,1.f},
                {Piston,11,43,318,297,.87f},{IceMotor,28,398,113,458,.67f}});
    edit(Hail,{{Quake,0,22,518,562,.76f},{BladeIce,0,64,240,156,.82f,-.44f},
               {Skate,27,0,208,305,.74f,.44f},{Metal,7,142,303,211,.61f}});
    edit(Snowburst,{{Stamp,0,0,402,418,.88f},{Sweep,0,327,56,417,.83f},
                    {BladeIce,36,199,57,397,.63f},{Arc,56,25,512,524,.38f}});
    edit(Glacier,{{Rupture,0,11,634,662,.74f},{Breech,0,94,312,282,.87f},
                  {Skate,8,0,205,329,.78f,-.48f},{Skate,28,0,189,294,.78f,.48f},
                  {Metal,43,143,323,335,.43f}});
    edit(Lash,{{Drain,0,0,215,319,.71f},{Hit,0,19,270,330,.94f},
               {Back,4,59,313,291,.74f},{Rot,31,94,577,436,.49f}});
    edit(Impeller,{{Cut,0,138,426,358,.84f},{Gurgle,0,0,274,372,.73f},
                   {Piston,6,45,272,312,.78f},{Sweep,14,39,387,491,.79f}});
    edit(Torrent,{{Drain,0,0,248,358,.81f},{Rot,0,225,731,539,.65f},
                  {Rust,11,0,346,386,.68f},{Dash,23,65,373,424,.53f}});
    edit(TwinJet,{{Shell,0,0,297,366,.66f},{Lance,2,35,683,502,.70f,-.45f},
                  {Lance,23,71,661,482,.70f,.45f},{Drain,0,6,232,514,.94f},
                  {Downpour,47,116,444,553,.63f}});

    // Mote. A brittle ice needle, a low inward flex and a pair of
    // separated glass edges identify the active school on a miss too.
    sound(RimeBolt,{{0,34,4870,1710,.86f,.97f},{0,117,816,217,.63f,.34f},
                    {7,173,1920,1824,.35f,.11f},{13,102,2960,2910,.22f,.17f},
                    {27,121,2610,741,.48f,.9f}},44);
    sound(GravityBolt,{{0,57,2130,311,.82f,.8f},{0,141,301,60,.84f,.16f},
                       {6,107,261,1060,.45f,.8f,63},{55,121,467,81,.72f,.24f}},43);
    sound(PrismBolt,{{0,57,3940,971,.75f,.88f},{0,134,1370,906,.49f,.14f},
                     {15,136,770,325,.52f,.24f},{31,90,2760,1490,.41f,.37f},
                     {35,94,2270,3410,.47f,.9f,48}},45);
    // One centre-first Trident transient, even if a guest receives just
    // the first ray. Slightly different playback lengths spread the tips.
    for(const auto& [fan,bolt]:{std::pair{RimeFan,RimeBolt},std::pair{GravityFan,GravityBolt},
                                std::pair{PrismFan,PrismBolt}})
        edit(fan,{{bolt,0,0,186,186,.91f},{bolt,8,0,161,146,.46f,-.78f},
                  {bolt,17,0,158,177,.45f,.78f}});
    sound(Split,{{0,75,3310,891,.73f,.79f},{1,96,1670,1271,.46f,.16f},
                 {24,78,2510,2140,.36f,.18f}},34);
    sound(Freeze,{{0,42,3810,1590,.84f,.98f},{9,63,1790,2610,.36f,.23f},
                  {32,171,932,961,.46f,.18f},{61,114,3570,1980,.57f,.97f}},55);
    sound(Shatter,{{0,24,5240,1770,1.f,1},{0,152,374,83,.87f,.27f},
                   {4,176,2130,2004,.43f,.21f},{21,86,7120,1720,.81f,.97f},
                   {57,171,1610,1270,.38f,.24f},{76,112,3840,1170,.54f,.96f}},61);
    sound(Pulse,{{0,22,4210,1100,.74f,.89f},{0,85,627,146,.76f,.24f},
                 {6,79,1240,864,.32f,.21f}},32);
    sound(Nova,{{0,46,3910,938,.86f,.95f},{0,213,297,59,.89f,.27f},
                {27,156,370,2900,.61f,.95f,43},{35,149,1560,1472,.34f,.23f}});
    edit(Blink,{{Dash,0,287,118,92,.56f},{Split,0,84,1,77,.62f},
                {Pulse,69,0,99,105,.74f},{Dash,72,74,213,134,.49f}});

    // Starfall lands at the marked point. The two ultimates start at the
    // player. Leave subsequent channel pulses entirely to the simulation.
    edit(RimeCast,{{Shatter,0,0,277,352,.93f},{RimeBolt,8,0,169,229,.54f},
                   {Freeze,36,0,219,397,.67f},{Quake,0,22,364,390,.69f}});
    edit(GravityCast,{{GravityBolt,0,0,177,286,.94f},{Sweep,0,317,85,209,.59f},
                      {Nova,111,0,235,329,.77f},{Hit,114,19,290,313,.66f}});
    edit(PrismCast,{{PrismBolt,0,0,172,271,.81f},{Nova,3,0,234,412,.76f},
                    {Split,13,0,118,193,.67f,-.54f},{Split,52,0,108,229,.69f,.54f},
                    {Metal,8,143,323,291,.47f}});
    edit(Starbeam,{{Pulse,0,0,106,99,.66f},{PrismCast,0,0,392,511,.70f},
                   {Lance,6,59,571,479,.79f},{RimeBolt,25,8,161,304,.59f,-.42f},
                   {PrismBolt,18,0,148,315,.55f,.42f}});
    edit(Orbit,{{Pulse,0,0,106,126,.54f},{GravityCast,0,0,384,473,.78f},
                {Dash,13,103,370,407,.58f,-.64f},{Back,27,244,79,368,.66f,.64f},
                {Nova,12,0,218,410,.58f}});

    // A latch and the loose parts settling in the bag. The highest tier
    // rolled on this tick determines the length of the final resonance.
    sound(FindLatch,{{0,27,3810,1380,.87f,.91f},{0,94,772,310,.56f,.2f},
                     {44,23,4310,1170,.65f,.92f},{46,148,1410,1448,.35f,.1f}},42);
    edit(RareFind,{{FindLatch,0,0,209,212,.94f},{Metal,43,139,256,152,.58f},
                   {Freeze,54,30,197,223,.53f}});
    edit(RelicFind,{{RareFind,0,0,258,287,.92f},{Blink,85,11,192,265,.54f},
                    {PrismBolt,115,27,168,287,.44f}});
    return ok;
}
