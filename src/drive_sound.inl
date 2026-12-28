// The drive and reaction numbers travel separately. Only their order is
// shared. A perfect dodge, heal or kill streak wins over routine weapon hits.
struct DriveTone {
    Drive drive;
    Reaction reaction;
    float level,spacing;
    int priority;
};
constexpr DriveTone driveTones[]{
    {Drive::Wire,  Reaction::Wire,  .29f,.28f,0},
    {Drive::Mortar,Reaction::Mortar,.36f,.19f,0},
    {Drive::Graft, Reaction::Graft, .35f,.32f,3},
    {Drive::Lens,  Reaction::Lens,  .28f,.15f,1},
    {Drive::Hunter,Reaction::Hunter,.34f,.26f,2},
    {Drive::Vortex,Reaction::Vortex,.39f,.32f,4}
};
static_assert(std::size(driveTones)==driveCount);
static_assert(int(Reaction::RaidStart)-int(Reaction::Wire)==driveCount);
static_assert([]{
    for(int i=0;i<driveCount;++i)
        if(int(driveTones[i].drive)!=i||int(driveTones[i].reaction)!=int(Reaction::Wire)+i)
            return false;
    return true;
}());

bool loadGridSounds(Effects& clips){
    bool ok=true;
    auto layer=[&](Cue c,std::initializer_list<Stroke> body,std::initializer_list<Slice> materials){
        if(!synth(clips,c,70,body)||!compose(clips,c,materials))ok=false;
    };
    constexpr Cue wire=reactionCue(Reaction::Wire), mortar=reactionCue(Reaction::Mortar),
                  graft=reactionCue(Reaction::Graft), lens=reactionCue(Reaction::Lens),
                  hunter=reactionCue(Reaction::Hunter), vortex=reactionCue(Reaction::Vortex);

    // The cable snaps taut and buzzes between two crackling insulators.
    layer(wire,{{0,33,6260,2420,1,1},{2,158,2190,831,.62f,.14f},
                {15,242,152,193,.57f,.14f,17},{33,198,307,391,.29f,.33f,26},
                {83,28,6110,2680,.81f,1},{136,19,5430,1980,.64f,1},
                {165,22,5920,2930,.51f,1},{196,98,4150,806,.44f,.92f}},
               {{wire,0,0,362,362,.88f},{Arc,0,25,145,83,.46f,-.21f},
                {Arc,78,28,261,162,.29f,.23f}});

    // Mortar is an impact report. The short descending whistle is part of
    // the strike itself, followed by a few gravel hits in its wake.
    layer(mortar,{{0,61,2640,380,.59f,.31f},{0,58,4870,1010,1,1},
                  {7,243,287,48,1.16f,.12f},{15,162,1470,224,1,.95f},
                  {81,62,2670,820,.55f,.84f},{111,53,3710,1130,.62f,.95f},
                  {167,75,1810,522,.41f,.79f},{214,82,1360,290,.34f,.84f}},
                 {{mortar,0,0,365,365,1.f},{Rupture,12,20,339,405,.57f},
                  {Quake,38,57,251,204,.38f}});

    // A wet intake through a spring valve, then a heavier return stroke.
    layer(graft,{{0,108,269,68,.96f,.18f},{1,46,1360,311,.63f,.61f},
                 {19,130,143,1090,.81f,.86f,95},{44,98,333,710,.37f,.23f,59},
                 {142,186,212,61,1.12f,.14f},{147,128,586,273,.52f,.37f},
                 {164,96,1810,407,.41f,.92f},{173,137,710,824,.22f,.13f,17}},
                {{graft,0,0,397,397,1.f},{Rot,17,269,449,147,.48f},
                 {Hit,139,25,193,151,.32f}});

    // The hard leading edge belongs to the intercepted bolt. Two thin
    // resonances peel apart as the return shot leaves the lens.
    layer(lens,{{0,21,6470,2390,1,1},{0,154,2120,2050,.55f,.08f},
                {3,132,3473,3390,.33f,.09f},{12,113,871,2430,.41f,.12f,5},
                {27,107,917,2220,.32f,.11f,7},{39,55,4310,1840,.59f,.96f}},
               {{lens,0,0,223,223,.96f},{Metal,0,136,262,95,.43f}});

    // The tracker's narrowing search chatter breaks into a single dart.
    layer(hunter,{{0,73,892,493,.77f,.3f},{0,25,4050,1330,.86f,1},
                  {48,51,1218,572,.71f,.24f},{78,46,1650,790,.62f,.21f},
                  {96,31,4700,1630,.91f,1},{98,184,2060,236,.64f,.22f},
                  {101,145,610,130,.95f,.37f},{129,126,4270,420,.54f,.97f}},
                 {{hunter,0,0,351,351,1.f},{Rail,94,18,221,147,.62f},
                  {Back,98,52,231,203,.33f}});

    // Inward scrape, low pressure drop and the sound of the floor giving way.
    layer(vortex,{{0,64,1310,196,.75f,.64f},{1,121,200,3870,.9f,.99f,97},
                  {0,112,61,151,.87f,.15f,93},{95,237,421,45,1.29f,.19f},
                  {98,89,3720,760,.92f,.99f},{127,178,844,80,.73f,.78f}},
                 {{vortex,0,0,401,401,.96f},{Dash,0,354,203,106,.58f},
                  {Quake,90,39,336,319,.53f},{Hit,98,27,206,203,.47f}});

    // Vesper peels a hook off the shield and snaps the blade back. The
    // scrape accelerates into a dry release instead of Block's plate ring.
    layer(BladeCatch,{{0,34,3270,1180,.74f,.96f},{0,78,491,1870,.66f,.36f,24},
                      {13,67,1180,6640,.71f,.96f,42},{66,27,6870,1800,1,1},
                      {66,119,714,162,.88f,.29f},{73,73,2310,803,.49f,.68f}},
                     {{BladeCatch,0,0,254,254,.96f},{Back,0,173,64,77,.56f},
                      {Cut,61,142,316,136,.45f}});
    // Rook arrests the slam. Two heavy stops and a short pressure dump
    // leave no rumbling tail that might imply the marked impact landed.
    layer(SlamBrake,{{0,26,2850,426,.92f,.93f},{0,102,328,90,1.12f,.21f},
                     {36,32,2120,649,1,.9f},{38,142,249,70,1.16f,.14f},
                     {47,122,1287,235,.87f,.96f,28},{70,114,356,315,.44f,.19f}},
                    {{SlamBrake,0,0,253,253,1.f},{Piston,0,48,132,67,.58f},
                     {Piston,37,52,214,149,.48f}});
    // Sable's shoe skids under a crossing rail flick. Retain the target
    // pan so either shoulder gives the direction of the flanking enemy.
    layer(StepShot,{{0,46,3530,1210,.83f,.99f},{13,82,664,2730,.68f,.95f,34},
                    {39,36,2600,2000,.44f,.09f},{72,32,5180,1380,.82f,1},
                    {73,106,1360,417,.69f,.28f},{92,71,2700,1320,.44f,.63f}},
                   {{StepShot,0,0,248,248,.98f},{Dash,0,197,335,106,.41f,-.23f},
                    {Rail,69,17,166,108,.56f,.19f}});

    // A short, dry ratchet marks a rise in district heat. No siren or
    // directional information that could be mistaken for a nearby threat.
    if(!synth(clips,HeatTick,42,{{0,23,2790,1070,.87f,.86f},{0,88,419,289,.61f,.21f},
                                {53,27,3370,1470,.68f,.82f},{54,124,592,682,.45f,.27f},
                                {66,121,530,2220,.54f,.95f,17}}))ok=false;

    // One spring-loaded breaker parts with a short arc across the gap.
    layer(RelayCut,{{0,26,6040,1840,1,1},{0,113,428,126,.85f,.22f},
                    {3,64,1210,591,.49f,.26f},{26,19,4810,2290,.73f,1},
                    {39,31,6340,1120,.66f,.93f},{56,82,984,221,.51f,.47f}},
                   {{RelayCut,0,0,207,207,.92f},{Arc,0,28,142,74,.43f},
                    {Piston,14,51,178,107,.48f}});
    // A bank of contactors drops out. Reverse the rising motor through a
    // transformer thump so the pitch falls into silence in under 300 ms.
    // Keep the bright edge short to clear the next enemy tell.
    layer(GridFall,{{0,228,47,236,.96f,.11f,172},{3,213,86,687,.49f,.19f,161},
                    {19,193,160,2110,.49f,.85f,141},{54,155,283,1917,.24f,.47f,117}},
                   {{GridFall,6,232,0,288,.96f},{Piston,0,48,233,147,.65f},
                    {Arc,0,33,163,68,.35f},{Rupture,31,14,224,240,.51f},
                    {Rail,106,20,130,81,.32f,-.35f},{Piston,157,55,137,79,.26f,.31f}});

    // A terminal clamps shut on entry and vents on unlock. Both contain
    // a preview of the actual hardware. One baked voice per notification
    // leaves the drive itself available on the very next simulation tick.
    for(const auto& tone:driveTones){
        const auto i=int(tone.drive);
        const auto c=reactionCue(tone.reaction);
        const auto ms=clips[c].wave.frameCount/(SampleRate/1000);
        if(ms<2)return false;
        if(!compose(clips,Cue(FirstRaid+i),{
            {Piston,0,46,243,223,.78f},{Metal,63,136,293,198,.53f},
            {Dash,39,388,193,225,.58f},{c,109,0,ms-1,ms,.46f},
            {Piston,232,44,291,322,.68f},{Hit,231,21,202,203,.32f}}))ok=false;
        if(!compose(clips,Cue(FirstReward+i),{
            {Metal,0,138,287,111,.57f},{Piston,64,48,242,126,.66f},
            {c,129,0,ms-1,ms,.88f},{Note,131,44,543,437,.57f},
            {Dash,194,177,406,352,.33f},{Metal,305,161,371,307,.21f}}))ok=false;
    }
    return ok;
}
