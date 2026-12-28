// The simulation sends a contact, never a request to play a whole sequence.
// Baking the layers of each contact keeps an interrupted pin or chain silent.
struct OverdriveTone {
    Reaction reaction;
    Cue cue;
    Family family;
    float level,interval;
};
constexpr OverdriveTone overdriveTones[]{
    {Reaction::Scissor,    Shears,    MutationProc,.38f,.19f},
    {Reaction::Guillotine, DropBlade, MutationProc,.43f,.19f},
    {Reaction::Scrap,      ScrapGun,  MutationProc,.42f,.25f},
    {Reaction::Foundry,    Furnace,   MutationProc,.46f,.28f},
    {Reaction::Recall,     Reel,      MutationProc,.37f,.17f},
    {Reaction::Ricochet,   BankShot,  MutationProc,.35f,.17f},
    {Reaction::SparkRun,   SparkHop,  ReactorProc, .21f,.053f},
    {Reaction::Fireburst,  Flashover, ReactorProc, .30f,.21f},
    {Reaction::GravityRift,Collapse,  ReactorProc, .34f,.26f},
    {Reaction::Assist,     AssistLatch,ComboProc,  .32f,.40f}
};
static_assert(std::size(overdriveTones)==int(Reaction::StreetStart)-int(Reaction::Scissor));
static_assert([]{
    for(int i=0;i<int(std::size(overdriveTones));++i)
        if(int(overdriveTones[i].reaction)!=int(Reaction::Scissor)+i)return false;
    return true;
}());
constexpr Cue streetTones[]{Hauler,SandRush,AirDrop,VaultLock,Bloom,Bounty};
// The box is a single offer with three distinct authoritative receipts.
constexpr Cue marketTones[]{ReactorFit,SurgeTank,Pact,Rewire,TwinCore,EmptyBox,BoxCore,BoxSurge};
static_assert(std::size(streetTones)==unsigned(StreetKind::Hunter));
static_assert(std::size(marketTones)==maxDeal+2);

// Mimic telegraphs the borrowed weapon while the mark is still avoidable.
// Pattern comes from the release event, even if the next pose has arrived.
struct TyrantTone { Cue tell,release; };
constexpr TyrantTone tyrantTone(Tyrant kind,int pattern){
    switch(kind){
        case Tyrant::Engine:  return {EngineLoad,EngineFoot};
        case Tyrant::Prophet: return {ProphetBreath,pattern==3?Offering:BloodStrike};
        case Tyrant::Queen:   return pattern==2?TyrantTone{MineLock,MineBurst}:TyrantTone{QueenBrake,QueenPass};
        case Tyrant::Mimic:
            if(pattern==3)return {CopyRail,ReturnRail};
            if(pattern==2)return {CopyHammer,ReturnHammer};
            return {CopyBlade,ReturnBlade};
        default:return {Crown,Stamp};
    }
}

bool loadOverdriveSounds(Effects& clips){
    bool ok=true;
    auto layer=[&](Cue c,std::initializer_list<Stroke> body,std::initializer_list<Slice> materials,
                   unsigned tail=54){
        if(!synth(clips,c,tail,body)||!compose(clips,c,materials,true))ok=false;
    };
    // Trim the lead-in on impact.wav and metal.wav. A close click and the
    // contact body fit in one slot, separate from footsteps and injury.
    layer(ContactHit,{{0,17,6380,1810,.86f,1},{1,69,482,119,.80f,.32f},
                      {4,45,1740,1160,.36f,.17f}},
                     {{Hit,0,21,154,108,1.05f},{Metal,2,139,236,81,.66f}},32);
    layer(HammerHit,{{0,22,3540,850,.92f,.95f},{0,93,302,71,1.1f,.14f},
                     {18,47,713,585,.54f,.26f}},
                    {{Hit,0,24,143,105,.7f},{Quake,2,36,218,133,.92f},
                     {Metal,12,142,255,95,.51f}},38);

    // Vesper. Two thin cutting edges cross and close in a single sharp
    // pinch. Guillotine falls in one heavy stroke and rattles in its stop.
    layer(Shears,{{0,58,6390,1720,.86f,1},{0,79,2580,1800,.38f,.18f},
                  {8,49,910,5830,.85f,.98f,36},{44,23,7110,2200,1.15f,1},
                  {45,98,615,169,.96f,.18f},{48,112,1460,1371,.41f,.12f}},
                 {{Back,0,74,202,82,.69f,-.56f},{Cut,9,305,143,85,.62f,.56f},
                  {Metal,45,142,268,99,.53f}});
    layer(DropBlade,{{0,43,4130,615,.95f,.96f},{1,66,1420,169,.77f,.2f},
                     {9,187,329,56,1.18f,.13f},{14,111,1860,248,.95f,.97f},
                     {67,33,3270,870,.72f,.82f},{92,51,732,350,.39f,.35f}},
                    {{Cut,0,151,389,146,.88f},{Hit,8,26,198,170,.85f},
                     {Metal,66,139,251,121,.45f}});

    // Rook. A pressure dump spits out tumbling scrap. The planted charge
    // gets a wider, lower furnace roar only when it actually detonates.
    layer(ScrapGun,{{0,29,3570,720,.97f,.92f},{0,138,272,81,1.05f,.13f},
                    {12,155,2190,280,.91f,1},{42,69,907,741,.46f,.11f},
                    {89,41,4510,1370,.78f,.92f},{117,75,1410,1254,.36f,.12f},
                    {159,38,2640,917,.64f,.91f},{201,48,796,712,.34f,.2f}},
                   {{Piston,0,48,227,119,.79f},{Rupture,5,21,316,204,.68f},
                    {Metal,83,135,206,58,.59f,-.24f},{Metal,148,141,228,91,.44f,.32f}});
    layer(Furnace,{{0,55,4300,701,.94f,.98f},{1,262,216,42,1.14f,.17f},
                   {6,226,813,120,.98f,.9f},{23,230,110,72,.66f,.24f,48},
                   {77,201,571,3280,.75f,1,54},{174,98,1370,235,.54f,.94f}},
                  {{Quake,0,41,389,324,.73f},{Flame,9,86,470,337,.91f},
                   {Rupture,18,84,477,282,.46f}});

    // Sable. The slug winds back into a dry breech catch. A banked shot
    // glances off hard metal and whips down in pitch at the second body.
    layer(Reel,{{0,23,4120,1360,.86f,1},{0,130,366,2460,.77f,.21f,101},
                {7,120,1030,6020,.75f,.97f,84},{112,28,5940,1770,.87f,.99f},
                {116,81,512,167,.95f,.22f},{118,68,943,845,.38f,.11f}},
               {{Rail,0,321,20,119,.9f},{Lance,0,527,215,121,.44f},
                {Piston,111,49,174,85,.63f}});
    layer(BankShot,{{0,19,7160,2470,1,1},{0,136,3150,2461,.53f,.11f},
                    {3,150,1720,1184,.4f,.10f},{16,119,1140,251,.72f,.33f},
                    {35,43,4520,857,.83f,1},{39,82,487,120,.71f,.19f}},
                   {{Metal,0,143,284,85,.64f},{Rail,30,17,239,132,.62f}});

    // The first two hops can be just four ticks apart. Short dry arcs
    // leave space for the expanding flame and then the inward pressure drop.
    layer(SparkHop,{{0,12,7190,3190,.98f,1},{1,39,2630,612,.73f,.23f},
                    {16,22,4810,1250,.72f,.96f},{22,34,379,245,.53f,.26f}},
                   {{Arc,0,27,145,54,.64f}},23);
    layer(Flashover,{{0,35,3200,519,.91f,.99f},{1,145,248,64,1.f,.27f},
                     {9,119,631,3170,.86f,.97f,44},{43,132,1510,142,.72f,.95f}},
                    {{Flame,0,95,349,201,.95f},{Hit,0,26,147,87,.43f}},37);
    layer(Collapse,{{0,52,1010,139,.77f,.43f},{0,153,69,179,.81f,.12f,96},
                    {9,119,154,2030,.73f,.92f,93},{111,136,271,46,1.13f,.15f},
                    {115,68,3170,384,.70f,.92f}},
                   {{Rot,0,445,258,121,.62f},{Dash,5,329,177,105,.72f},
                    {Quake,107,48,219,130,.61f}},46);
    // Two unlike couplings join. The return pressure lifts as both players
    // recover, well above the low end of a simultaneous reactor discharge.
    layer(AssistLatch,{{0,28,4160,1390,.92f,.96f},{1,95,681,540,.54f,.16f},
                       {32,26,5670,1630,.96f,.94f},{34,105,1110,987,.45f,.13f},
                       {43,149,301,1321,.53f,.22f,28},{58,130,1010,3810,.67f,.96f,25}},
                      {{Piston,0,51,146,69,.7f,-.24f},{Metal,30,141,270,101,.56f,.24f},
                       {Arc,46,97,283,129,.35f}});

    // Two ultimates couple. Opposing contactors close on a rising whine,
    // then a single broad pulse clears the transients of the two releases.
    layer(PairPulse,{{0,27,6170,2140,.95f,.94f},{0,123,1290,846,.43f,.12f},
                     {32,27,4290,1470,.98f,.93f},{34,122,2140,1151,.41f,.11f},
                     {5,162,271,1573,.72f,.18f,127},{22,143,672,4130,.86f,.98f,115},
                     {146,42,6710,1200,1.f,1},{147,257,313,55,1.19f,.16f},
                     {151,292,1150,1079,.46f,.13f},{184,189,1960,325,.69f,.92f}},
                    {{Metal,0,142,283,109,.62f,-.51f},{Piston,33,50,204,114,.69f,.51f},
                     {Lance,2,535,74,144,.57f},{Arc,144,28,326,194,.53f},
                     {Quake,151,55,435,298,.68f}});
    // The chirp leaves a downed weapon and resolves at the mark. Both
    // halves start together with the flight time baked into the second.
    // Independent pans keep the two world positions exact at any frame rate.
    if(!synth(clips,DroneSend,16,{{0,12,4830,1760,.71f,.75f},
                                 {1,45,761,1570,.64f,.16f,9}}))ok=false;
    if(!synth(clips,DroneMark,20,{{42,14,5140,2300,.65f,.93f},
                                 {42,61,1960,1387,.57f,.13f},
                                 {47,39,513,257,.38f,.33f}}))ok=false;

    // Street jobs share a single direction at the current objective. These
    // are short introductions, so the threat and combat voices stay free.
    layer(Hauler,{{0,84,387,87,.92f,.21f},{18,272,126,144,.76f,.13f,29},
                  {20,285,178,194,.56f,.10f,24},{83,116,249,67,.56f,.29f},
                  {154,126,331,90,.69f,.25f},{221,132,382,93,.51f,.33f}},
                 {{Piston,0,53,376,317,.64f},{Quake,69,65,445,328,.54f}});
    layer(SandRush,{{0,68,3510,570,.74f,1},{2,351,240,3810,1.f,1,147},
                    {23,337,701,156,.77f,.92f,184},{52,246,481,629,.27f,.28f,134},
                    {188,180,4420,617,.62f,.99f}},
                   {{Dash,0,344,736,404,.7f},{Sweep,42,301,102,247,.48f}});
    layer(AirDrop,{{0,137,2310,239,.68f,.42f},{2,143,4120,560,.88f,1},
                   {105,38,2910,513,.96f,.93f},{106,130,265,64,1.f,.22f},
                   {179,38,3110,630,.91f,.91f},{181,162,341,78,.98f,.21f}},
                  {{Lance,0,661,205,135,.43f},{Piston,102,52,315,182,.7f,-.28f},
                   {Piston,176,53,286,168,.63f,.28f}});
    layer(VaultLock,{{0,23,2890,640,.91f,.72f},{47,20,3290,865,.83f,.71f},
                     {83,17,3790,941,.76f,.72f},{112,14,4270,1170,.69f,.72f},
                     {136,126,285,102,.97f,.16f},{137,222,931,912,.44f,.08f}},
                    {{Metal,0,139,242,133,.47f},{Piston,132,45,343,220,.78f}});
    layer(Bloom,{{0,91,742,121,.93f,.44f},{42,72,1150,313,.74f,.4f},
                 {104,154,449,97,.91f,.25f},{119,225,860,3090,.86f,.98f,43},
                 {147,83,1770,373,.51f,.57f},{186,97,1370,231,.48f,.49f}},
                {{Rot,0,258,781,365,.91f},{Rot,77,514,365,157,.46f}});
    layer(Bounty,{{0,32,5190,1340,.97f,.92f},{0,94,1012,919,.64f,.14f},
                  {68,31,4540,1230,.83f,.9f},{68,87,801,718,.57f,.12f},
                  {117,218,217,89,.86f,.38f},{124,139,531,203,.67f,.59f}},
                 {{Rail,0,18,117,58,.41f},{Boss,96,261,654,273,.86f}});
    layer(JobWon,{{0,24,4370,1430,.92f,.92f},{0,136,291,183,.74f,.16f},
                  {35,179,617,1790,.53f,.2f,35},{81,52,5710,1710,.88f,.96f},
                  {83,253,1270,1321,.43f,.08f}},
                 {{Metal,0,141,307,115,.7f},{Arc,78,27,262,136,.37f},
                  {Piston,156,47,247,159,.53f}});
    layer(JobLost,{{0,39,2210,581,.82f,.89f},{0,142,431,190,.73f,.21f},
                   {78,56,1920,452,.71f,.85f},{84,229,241,72,.78f,.28f},
                   {147,132,1120,131,.59f,.93f}},
                  {{Piston,0,55,296,221,.77f},{Rot,89,257,476,221,.48f}});

    // The four tyrants have separate preparation and release voices. No
    // later steps, lanes, offerings or copied blows are scheduled here.
    layer(EngineLoad,{{0,95,537,133,.95f,.38f},{0,404,91,135,.83f,.17f,223},
                      {36,391,184,284,.52f,.13f,194},{64,321,438,2860,.76f,.95f,191},
                      {129,71,1451,315,.74f,.79f},{243,74,1870,411,.64f,.79f}},
                     {{Piston,0,49,327,291,.62f},{Rupture,25,467,151,397,.51f}});
    layer(EngineFoot,{{0,33,4190,652,1.f,1},{0,245,343,44,1.21f,.2f},
                      {6,173,1450,113,.98f,.85f},{31,271,497,452,.37f,.11f},
                      {66,161,236,61,.68f,.47f}},
                     {{Quake,0,41,463,332,.79f},{Piston,11,54,256,193,.72f}});
    layer(JointBreak,{{0,25,6610,2030,1.f,.95f},{0,126,1490,1181,.53f,.12f},
                      {25,51,4350,1020,.81f,.97f},{32,174,2461,288,.94f,.98f},
                      {84,96,391,148,.64f,.25f}},
                     {{Metal,0,144,294,109,.68f},{Piston,27,49,315,201,.77f}});
    layer(ProphetBreath,{{0,101,1310,219,.75f,.63f},{0,431,182,276,.73f,.25f,249},
                         {51,380,368,537,.57f,.29f,183},{77,314,861,1117,.39f,.21f,147},
                         {134,265,631,3190,.74f,.98f,136}},
                        {{Rot,0,804,271,402,.69f},{Boss,33,682,303,377,.52f}});
    layer(BloodStrike,{{0,63,3060,587,.88f,.91f},{3,171,523,76,.96f,.33f},
                       {19,124,1170,211,.83f,.61f},{63,184,281,97,.62f,.29f},
                       {122,136,1540,176,.54f,.77f}},
                      {{Rot,0,258,709,288,.82f},{Hit,3,25,217,163,.58f}});
    layer(Offering,{{0,106,892,117,.85f,.51f},{0,166,251,1372,.68f,.56f,111},
                    {42,114,371,2072,.71f,.88f,87},{143,206,364,57,1.09f,.22f},
                    {146,172,1131,176,.83f,.74f}},
                   {{Rot,0,675,239,156,.8f},{Hit,140,27,194,207,.75f}});
    layer(QueenBrake,{{0,48,3120,599,.89f,.93f},{8,319,581,1910,.54f,.26f,144},
                      {36,339,1270,6140,.72f,.98f,201},{87,78,641,187,.77f,.25f},
                      {174,73,844,293,.72f,.22f},{250,63,1070,371,.61f,.18f}},
                     {{Metal,0,141,319,246,.5f},{Rail,61,312,40,287,.59f}});
    layer(QueenPass,{{0,31,6540,2360,.95f,1},{0,189,2790,318,.66f,.28f},
                     {3,159,372,71,.95f,.19f},{19,193,3970,374,.92f,.96f}},
                    {{Lance,0,32,433,221,.71f},{Rail,0,16,260,152,.52f}});
    layer(MineLock,{{0,34,4720,2610,.83f,.91f},{0,147,713,651,.58f,.16f},
                    {116,99,1610,1350,.53f,.1f},{201,72,1770,1650,.49f,.12f},
                    {259,52,1910,1803,.41f,.15f}},
                   {{Piston,0,50,306,227,.61f},{Rail,83,221,68,211,.46f}});
    layer(MineBurst,{{0,47,4310,717,.96f,.99f},{0,237,314,58,1.1f,.19f},
                     {9,181,1501,213,.92f,.92f},{46,86,3410,1030,.53f,.98f}},
                    {{Flame,3,98,411,255,.81f},{Rupture,0,13,241,224,.53f}});
    // A reversed imprint of the stolen implement leads into the same
    // hollow double resonance. Turn it forward again on the real release.
    auto copy=[&](Cue tell,Cue strike,Cue weapon,unsigned from,unsigned to){
        layer(tell,{{0,79,1370,183,.75f,.55f},{2,328,217,512,.61f,.13f,154},
                    {21,319,223,530,.56f,.12f,147},{79,247,1080,4130,.61f,.97f,165}},
                   {{weapon,0,to,from,271,.94f},{weapon,176,from,to,139,.38f}});
        layer(strike,{{0,38,4870,1350,.95f,.98f},{1,192,537,81,.81f,.23f},
                      {5,183,513,79,.75f,.24f},{37,174,2610,281,.59f,.95f}},
                     {{weapon,0,from,to,203,1.12f},{weapon,22,from,to,237,.48f,.31f}});
    };
    copy(CopyBlade,ReturnBlade,Cut,149,423);
    copy(CopyHammer,ReturnHammer,Quake,40,341);
    copy(CopyRail,ReturnRail,Rail,16,303);

    // A local sale closes on hardware, stored charge or a pulse drawn out
    // of the chest. Keeping scrap does not operate the machine.
    layer(ReactorFit,{{0,23,3410,917,.9f,.89f},{0,83,391,163,.77f,.19f},
                      {58,26,4110,1070,.86f,.9f},{60,237,121,209,.71f,.14f,51},
                      {84,136,418,2180,.64f,.88f,35}},
                     {{Piston,0,48,191,97,.68f},{Arc,60,28,316,227,.56f}});
    layer(SurgeTank,{{0,32,4160,1150,.88f,.96f},{1,161,269,1090,.72f,.18f,42},
                     {29,218,610,5320,.72f,.96f,73},{137,142,1730,1811,.32f,.14f}},
                    {{Lance,0,532,119,221,.51f},{Metal,131,143,262,146,.48f}});
    layer(Pact,{{0,127,252,59,.94f,.17f},{5,152,941,138,.72f,.75f},
                {88,175,183,46,1.04f,.14f},{96,139,491,233,.53f,.33f},
                {122,167,1560,147,.61f,.96f}},
               {{Rot,0,261,597,313,.73f},{Hit,84,22,192,167,.56f}});
    layer(Rewire,{{0,29,3470,830,.82f,.88f},{2,83,1590,367,.62f,.29f},
                  {62,96,437,2070,.61f,.26f,36},{139,24,5300,1560,.89f,.94f},
                  {140,83,738,225,.69f,.28f}},
                 {{Piston,0,185,54,83,.66f},{Arc,66,174,28,76,.53f},
                  {Metal,135,139,226,94,.58f}});
    layer(TwinCore,{{0,34,3110,910,.92f,.94f},{0,131,307,102,.81f,.17f},
                    {76,34,4120,1021,.88f,.93f},{76,167,449,134,.84f,.22f},
                    {90,216,213,369,.53f,.16f,51},{93,208,221,377,.45f,.17f,45}},
                   {{Piston,0,47,193,124,.68f,-.36f},{Piston,74,53,207,117,.69f,.36f},
                    {Lance,112,339,114,169,.48f}});
    // The same lid rattles open first. An empty box stops there.
    layer(EmptyBox,{{0,31,2820,711,.81f,.77f},{1,102,618,441,.49f,.22f},
                    {49,23,2110,518,.72f,.76f},{76,49,842,578,.42f,.35f}},
                   {{Metal,0,144,206,44,.58f},{Piston,44,52,134,86,.63f}},32);
    for(const auto& [box,prize]:{std::pair{BoxCore,TwinCore},std::pair{BoxSurge,SurgeTank}})
        if(!compose(clips,box,{{EmptyBox,0,0,149,149,.77f},{prize,111,0,302,278,1.f}}))ok=false;
    return ok;
}
