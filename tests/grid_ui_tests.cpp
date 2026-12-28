// Test the actual view helpers without creating a window, as in ui_tests.
#include "../src/ui.cpp"
#include <cassert>
#include <iostream>

using namespace ml;

int main() {
    using gridUi::Site;
    State s{};
    s.seed=24017;
    s.grid.legacy=Drive::Graft;
    s.tick=600000; // Network and choice time must not drive the Trace meter.
    assert(gridUi::lastDrive(s)==Drive::None);
    constexpr std::string_view goals[]{"Survive 30s near the pad","Hunt the captain",
                                      "Clear all guards","Clear all guards"};
    for(int i=0;i<RoomCount-1;++i) {
        s.room=i;
        s.phase=RunPhase::Choice;
        assert(gridUi::status(s,i)==Site::Ahead);
        assert(gridUi::raidGoal(s,s.room)==goals[i]);
        ++s.room;
        s.phase=RunPhase::Travel;
        assert(gridUi::status(s,i)==Site::Open);
        assert(gridUi::raidGoal(s,s.room-1)==goals[i]);
        assert(gridUi::raidPrize(s,i)=="+10 RENOWN");
        s.phase=RunPhase::Combat;
        assert(gridUi::status(s,i)==Site::Passed);
        s.grid.raid=true;
        assert(gridUi::status(s,i)==Site::Raid);
        if(raidKind(s,i)==RaidKind::Survival) {
            s.grid.raidTicks=raidDuration;
            assert(combatObjective(s).find("0:30")!=std::string::npos);
            s.grid.raidTicks=0;
        } else if(raidKind(s,i)==RaidKind::Bounty) {
            s.grid.raidTarget=42;
            assert(combatObjective(s).find("captain")!=std::string::npos);
            s.grid.raidTarget=0;
        } else {
            const std::string prize=driveSpec(routeDrive(s,i)).name;
            s.remaining=1;s.reinforcements=2;
            assert(combatObjective(s)=="Kill 3 to steal "+prize);
            s.remaining=0;
            assert(combatObjective(s)=="More guards inbound");
            s.reinforcements=0;
            assert(combatObjective(s)=="Extracting "+prize);
        }
        s.grid.raid=false;
        s.wave=1;s.waveTotal=2;s.reinforcements=3;
        assert(combatObjective(s)=="Wave 1 / 2    3 inbound");
        s.reinforcements=0;
        assert(combatObjective(s)=="Next wave incoming");
        s.wave=2;
        assert(combatObjective(s)=="Securing sector");
        s.grid.taken|=std::uint8_t(1u<<i);
        s.phase=RunPhase::Travel;
        assert(gridUi::status(s,i)==Site::Taken);
        assert(gridUi::lastDrive(s)==routeDrive(s,i));
        for(int j=0;j<i;++j)assert(gridUi::status(s,j)==(j+1==i?Site::Taken:Site::Replaced));
        const auto oldest=i?routeDrive(s,i-1):s.grid.legacy;
        assert(displacedDrive(s.grid,s.seed)==oldest);
        assert(gridUi::replaceLabel(s)=="Replaces "+std::string(driveSpec(oldest).name));
        assert(hasDrive(s,s.grid.legacy)==(i==0));
    }
    {
        State route{};
        route.seed=24017;
        route.vaultRoad=2; // The unlocked Vault overrides B's Bounty only.
        assert(gridUi::raidGoal(route,1)=="Kill Static elite + guards");
        assert(gridUi::raidPrize(route,1)=="+10 RENOWN  +2 SCRAP");
        assert(gridUi::raidGoal(route,0)==goals[0] && gridUi::raidPrize(route,0)=="+10 RENOWN");
        route.depth=4;
        route.room=4;
        route.grid.raidTicks=61;
        assert(gridUi::blackoutRoad(route,3) && gridUi::raidGoal(route,3)==goals[0]);
        route.grid.raid=true;
        assert(gridUi::raidGoal(route,3)=="Survive 2s near the pad");
        route.seed=24018;
        assert(gridUi::blackoutRoad(route,3) && gridUi::raidGoal(route,3)==goals[3]);
        assert(gridUi::raidGoal(route,0)==goals[0]); // A different site's clock never leaks into the preview.
    }
    s.grid.taken=5; // The final road was skipped.
    assert(gridUi::lastDrive(s)==routeDrive(s,2));
    for(auto difficulty:{Difficulty::Standard,Difficulty::Onslaught,Difficulty::Cataclysm}) {
        s.difficulty=difficulty;
        const unsigned interval=heatInterval(difficulty);
        s.grid.ticks=interval*10;
        s.grid.traceTicks=0;
        assert(gridUi::nextTrace(s)==interval/60);
        assert(std::string_view(gridUi::cost(s))=="+1 TRACE");
        s.grid.traceTicks=std::uint16_t(interval-1);
        assert(gridUi::nextTrace(s)==1);
        s.grid.traceTicks=std::uint16_t(interval);
        assert(gridUi::nextTrace(s)==interval/60);
        s.grid.traceTicks=std::uint16_t(interval*(maxHeat-2));
        assert(gridUi::nextTrace(s)==0);
        assert(std::string_view(gridUi::cost(s))=="MAX TRACE");
    }
    s.difficulty=Difficulty::Story;
    assert(!gridUi::nextTrace(s));
    assert(std::string_view(gridUi::cost(s))=="NO TRACE");
    assert(gridUi::consequence(s,2).find("Same wave size")!=std::string::npos);
    s.difficulty=Difficulty::Standard;
    s.depth=1;
    s.grid={};
    s.grid.traceTicks=std::uint16_t(heatInterval(s.difficulty)*(eliteTrace-1));
    assert(gridUi::consequence(s,0).find("+2")!=std::string::npos);
    assert(gridUi::consequence(s,0).find("elite")!=std::string::npos);
    assert(gridUi::consequence(s,3).find("wave")==std::string::npos);
    s.grid.traceTicks=std::uint16_t(heatInterval(s.difficulty)*(laneTrace-1));
    assert(gridUi::consequence(s,2).find("can fire beams")!=std::string::npos);
    assert(gridUi::consequence(s,3).find("can fire beams")!=std::string::npos);
    assert(gridUi::consequence(s,3).find("wave")==std::string::npos);
    s.depth=2;
    assert(gridUi::consequence(s,3).find("can fire beams")!=std::string::npos);
    s.runTicks=clockRankTicks;
    assert(gridUi::consequence(s,3).find("cross beams")!=std::string::npos);
    s.runTicks=0;
    s.grid={};
    s.difficulty=Difficulty::Cataclysm;
    assert(gridUi::consequence(s,1).find("+3")!=std::string::npos);
    s.depth=4;
    s.difficulty=Difficulty::Standard;
    s.room=RoomCount-1;
    assert(gridUi::blackoutRoad(s,3) && !gridUi::blackoutRoad(s,2));
    assert(!blackoutContract(s)); // Direct route
    s.grid.taken=8;
    s.phase=RunPhase::Combat;
    s.remaining=1;
    assert(blackoutLive(s) && gridUi::blackoutGoal(s).find("both cyan")!=std::string::npos);
    // This offer is a damage window, independent of Blackout and phase
    // breaks. Read the enemy in the displayed snapshot, including on guests.
    Enemy guardian{};
    guardian.kind=EnemyKind::Boss;
    guardian.hp=777;
    guardian.action=EnemyAction::Recover;
    assert(guardianOpening(s,guardian)=="OPEN +50%");
    for(auto action:{EnemyAction::Idle,EnemyAction::Chase,EnemyAction::Windup,
                     EnemyAction::Strike,EnemyAction::Stagger,EnemyAction::Dead}) {
        guardian.action=action;
        assert(guardianOpening(s,guardian).empty());
    }
    guardian.action=EnemyAction::Recover;
    guardian.hp=0;
    assert(guardianOpening(s,guardian).empty());
    guardian.hp=100;
    guardian.kind=EnemyKind::Elite;
    assert(guardianOpening(s,guardian).empty());
    guardian.kind=EnemyKind::Boss;
    s.depth=2;
    assert(guardianOpening(s,guardian).empty());
    s.depth=3;
    assert(guardianOpening(s,guardian)=="OPEN +50%");
    s.difficulty=Difficulty::Story;
    assert(guardianOpening(s,guardian).empty());
    s.difficulty=Difficulty::Standard;
    s.grid.raid=true;
    assert(guardianOpening(s,guardian).empty());
    s.grid.raid=false;
    s.depth=8;
    assert(gridUi::blackoutGoal(s).find("beam")!=std::string::npos);
    s.grid.relays=2;
    assert(gridUi::blackoutGoal(s).find("last ring")!=std::string::npos);
    s.difficulty=Difficulty::Story;
    assert(gridUi::blackoutGoal(s).find("Dash")!=std::string::npos);
    s.difficulty=Difficulty::Standard;
    s.depth=4;
    s.grid.relays=2;
    assert(gridUi::severed(s)==1 && gridUi::blackoutGoal(s).find("last cyan")!=std::string::npos);
    assert(guardianOpening(s,guardian)=="OPEN +50%");
    s.grid.relays=3;
    assert(gridUi::severed(s)==2 && gridUi::blackoutGoal(s).find("Defeat the boss")!=std::string::npos);
    assert(guardianOpening(s,guardian)=="OPEN +50%");
    assert(gridUi::blackoutGoal(s).find(std::to_string(blackoutReward(s.depth,s.difficulty)))!=std::string::npos);
    s.phase=RunPhase::Victory;
    assert(blackoutWon(s) && !blackoutLive(s));
    const auto slot=[](Boon b){return 1u<<unsigned(b);};
    const auto rackMask=slot(Boon::Teeth)|slot(Boon::Adrenaline)|slot(Boon::Reclaim)|
                slot(Boon::GhostBlade)|slot(Boon::HighVoltage)|slot(Boon::Aftershock)|
                slot(Boon::Purge)|slot(Boon::BloodRoot);
    const FinishingRack rack(rackMask);
    assert(rack.count==8 && rack.links==3);
    std::uint32_t visible=0;
    for(int i=0;i<rack.count;++i){
        visible|=slot(rack.cards[i]);
        if(i<2*rack.links)assert(pairFor(rack.cards[i])->other(rack.cards[i])==rack.cards[i^1]);
    }
    assert(visible==rackMask && !FinishingRack(0).count);
    assert(FinishingRack(~0u).count==imprintCapacity);
    assert(guardianOpening(s,guardian).empty());
    s.phase=RunPhase::Travel;
    s.grid={};s.remaining=0;
    s.difficulty=Difficulty::Story;
    gridUi::DriveLights lights;
    s.players[2].active=true;
    for(int i=0;i<driveCount;++i) {
        auto rect=gridUi::region(Drive(i));
        assert(rect.y>=1152 && rect.y+rect.height<=1280);
        if(i)assert(!CheckCollisionRecs(rect,gridUi::region(Drive(i-1))));
        const auto d=Drive(i);
        s.grid.legacy=d;
        s.events[0]={EventKind::Trigger,Element::Arc,{},{},float(gridUi::DriveLights::signals[i]),2};
        s.eventCount=1;
        lights.events(s);
        s.eventCount=0;
        s.tick+=5;lights.events(s); // The event was cleared before draw.
        assert(lights.pulse(d,s.tick)==1);
        s.tick+=11;lights.events(s);
        assert(lights.pulse(d,s.tick)>0 && lights.pulse(d,s.tick)<1);
        s.tick+=11;
        assert(lights.pulse(d,s.tick)==0);
        s.events[0].value=float(Reaction::Execute);
        s.eventCount=1;
        lights.events(s);
        assert(lights.pulse(d,s.tick)==0);
        s.events[0].value=float(Reaction::DriveWon);
        s.events[0].id=unsigned(d);
        lights.events(s);
        assert(lights.pulse(d,s.tick)==1);
        s.eventCount=0;
        s.tick+=35;
    }

    Map map{};
    map.tiles.fill(Tile::Concrete);
    s.grid={};
    s.room=1;
    map.sites[0]={{14.75f,16.5f},6};
    UiFrame frame{s,map};
    frame.localSlot=2;
    auto& me=s.players[2];
    me.active=true;
    auto hint=[&]{return gridUi::interaction(frame);};
    assert(terminalHoldTicks(s)==30);
    me.pos={16.36f,16.5f};
    assert(!hint().showHold());
    me.pos={16.34f,16.5f};
    assert(hint().showHold());
    map.tiles[16*MapSize+15]=Tile::Block;
    assert(!hint().showHold() && !hint().stop);
    map.tiles[16*MapSize+15]=Tile::Concrete;
    me.pos={16.25f,16.5f};
    me.vel={1.51f,0};
    assert(!hint().showHold() && hint().stop);
    me.vel={1.5f,0};
    assert(hint().showHold() && !hint().stop);
    me.action=Action::Dash;
    assert(!hint().showHold() && hint().stop);
    me.action=Action::Idle;
    s.pickupCount=1;
    s.pickups[0]={1,PickupKind::Cache,{17.75f,16.5f}};
    assert(hint().cache<0 && hint().showHold()); // Terminal wins ties.
    s.pickups[0].pos={17.5f,16.5f};
    assert(hint().cache==0 && !hint().showHold());
    s.grid.operatorSlot=3;
    s.grid.hold=raidHoldTicks-1;
    assert(hint().cache==0 && !hint().showHold()); // Closest target wins even during a hold.
    auto& ally=s.players[3];
    ally.active=true;
    ally.pos=me.pos;
    ally.hp=0;
    ally.action=Action::Down;
    assert(hint().rescues==8 && !hint().showHold() && hint().cache<0);
    s.pickupCount=0;
    ally.hp=100;
    ally.action=Action::Idle;
    s.grid.operatorSlot=4;
    assert(terminalHoldTicks(s)==90);
    assert(hint().remote==4 && hint().showHold()); // Help the other operator.
    me.pos.x+=3;
    assert(hint().remote==4 && !hint().showHold());
    me.pos.x-=3;
    s.grid={};
    gridUi::GuestHold local;
    frame.multiplayer=true;frame.ping=350;
    me.vel={5,0};
    local.update(frame,true,TickDt);
    assert(!local.spent && !local.estimate);
    me.vel={};
    for(int i=0;i<60;++i)local.update(frame,true,TickDt);
    assert(local.estimate>23 && local.estimate<=24.01f && !s.grid.hold);
    s.grid.operatorSlot=4;s.grid.hold=38;
    local.update(frame,true,TickDt);
    assert(local.estimate>=38);
    local.update(frame,true,TickDt);
    assert(local.estimate>=41);
    s.grid={};
    local.update(frame,true,TickDt);
    assert(local.spent && !local.estimate);
    local.update(frame,false,TickDt);
    assert(!local.spent && !local.estimate);
    ally.action=Action::Down;
    local.update(frame,true,TickDt);
    ally.action=Action::Idle;
    local.update(frame,true,TickDt);
    assert(local.spent && !local.estimate);
    local.update(frame,false,TickDt);
    local.update(frame,true,TickDt);
    assert(local.estimate>0);
    frame.snapshotAge=.6f;
    local.update(frame,true,TickDt);
    assert(!local.estimate);
    frame.snapshotAge=0;frame.host=true;
    local.update(frame,true,TickDt);
    assert(!local.estimate);
    me.hp=0;
    assert(!hint().showHold());
    me.hp=100;
    s.grid.taken=1;
    assert(!hint().showHold());
    s.grid.taken=0;
    s.phase=RunPhase::Combat;
    assert(!hint().showHold());
    assert(!tracing(s)); // Story
    s.difficulty=Difficulty::Standard;
    assert(tracing(s));
    ally.action=Action::Down;
    assert(!tracing(s));
    ally.action=Action::Idle;
    s.phase=RunPhase::Travel;
    assert(!tracing(s));

    // In a full crew, the top center offer and clock both reserve space.
    AllyLayout layout;
    for(float width:{1600.f,2140.f}) {
        std::array<AllyPlate,MaxPlayers> plates{};
        plates[0]={{width*.5f,80},{width*.5f,112},{},true,true,true};
        plates[1]={{width-440,51},{width-440,85},{},true,true,false};
        layout.place(plates,width,900,false,true,true);
        for(const auto& plate:plates)if(plate.visible) {
            const auto bounds=plate.bounds(plate.at);
            assert(!CheckCollisionRecs(bounds,{width*.5f-259,17,518,98}));
            assert(!CheckCollisionRecs(bounds,{width-497,23,322,40}));
        }
        const Rectangle prompt{width*.5f-172,546,344,60};
        plates[0]={{width*.5f,570},{width*.5f,611},{},true,true,false};
        layout.place(plates,width,900,false,true,true,prompt);
        for(const auto& plate:plates)if(plate.visible)
            assert(!CheckCollisionRecs(plate.bounds(plate.at),prompt));
        for(Vector2 edge:std::array<Vector2,4>{{{74,450},{width-74,220},{width*.5f,220},{width*.5f,680}}}) {
            Bearings crew;
            for(int i=0;i<MaxPlayers+1;++i) {
                const auto a=crew.place(edge,width,900);
                assert(a.y>=205 && a.y<=695 && a.x>=60 && a.x<=width-60);
                if(!i)assert(a.x==edge.x && a.y==edge.y);
                for(int j=0;j<i;++j)
                    assert(std::abs(a.x-crew.occupied[j].x)>=59 || std::abs(a.y-crew.occupied[j].y)>=35);
            }
        }
    }
    std::cout<<"Grid HUD checks passed\n";
}
