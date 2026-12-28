#include "ui.hpp"
#include <set>
#include <utility>
#include <string>
#include <iostream>
#include <cstdlib>

// Inject frame-local device events into the real UI translation unit. No
// window, graphics context, display hardware or system clipboard is used.
// Link this test with ml_world, ml_draw and raylib. Do not also compile ui.cpp.
namespace input {
int width=1600,height=900;
int screenWidth() { return width; }
int screenHeight() { return height; }
std::set<int> pressed,down,taps,buttons;
bool pad{},mouse{},mouseDown{};
float axisX{},axisY{},axisRT{};
std::string chars,clipboard;
double time{};
Vector2 pos{},delta{};
bool isPressed(int k) {return pressed.count(k);}
bool isDown(int k) {return pressed.count(k)||down.count(k);}
bool repeat(int) {return false;}
bool click(int k) {return k==MOUSE_BUTTON_LEFT && mouse;}
bool hold(int k) {return k==MOUSE_BUTTON_LEFT && (mouseDown || mouse);}
int getChar() {if(chars.empty()) return 0; int ch=chars[0];chars.erase(0,1);return ch;}
bool hasPad(int) {return pad;}
bool pressPad(int,int b) {return taps.count(b);}
bool downPad(int,int b) {return taps.count(b)||buttons.count(b);}
int lastButton() {return taps.empty()?0:*taps.begin();}
float axis(int,int a) {
    return a==GAMEPAD_AXIS_LEFT_X?axisX:a==GAMEPAD_AXIS_LEFT_Y?axisY:a==GAMEPAD_AXIS_RIGHT_TRIGGER?axisRT:0;
}
float wheel{};
float scroll(){return std::exchange(wheel,0.f);}
Vector2 pointer() {return pos;}
Vector2 move() {return delta;}
double now() {return time;}
float step() {return 1/60.f;}
const char* clip() {return clipboard.c_str();}
void copy(const char *c) {clipboard=c;}
}
#define IsKeyPressed input::isPressed
#define IsKeyPressedRepeat input::repeat
#define IsKeyDown input::isDown
#define IsMouseButtonPressed input::click
#define IsMouseButtonDown input::hold
#define IsGamepadAvailable input::hasPad
#define IsGamepadButtonPressed input::pressPad
#define IsGamepadButtonDown input::downPad
#define GetGamepadButtonPressed input::lastButton
#define GetGamepadAxisMovement input::axis
#define GetMousePosition input::pointer
#define GetMouseDelta input::move
#define GetMouseWheelMove input::scroll
#define GetCharPressed input::getChar
#define GetTime input::now
#define GetFrameTime input::step
#define GetClipboardText input::clip
#define SetClipboardText input::copy
#define GetScreenWidth input::screenWidth
#define GetScreenHeight input::screenHeight
#include "../src/ui.cpp"
#undef GetScreenWidth
#undef GetScreenHeight
#undef IsKeyPressed
#undef IsKeyPressedRepeat
#undef IsKeyDown
#undef IsMouseButtonPressed
#undef IsMouseButtonDown
#undef IsGamepadAvailable
#undef IsGamepadButtonPressed
#undef IsGamepadButtonDown
#undef GetGamepadButtonPressed
#undef GetGamepadAxisMovement
#undef GetMousePosition
#undef GetMouseDelta
#undef GetMouseWheelMove
#undef GetCharPressed
#undef GetTime
#undef GetFrameTime
#undef GetClipboardText
#undef SetClipboardText
using namespace ml;

#define CHECK(cond) do { ++checks; if(!(cond)) { std::cerr << "failed " << __LINE__ << " " #cond << '\n'; std::exit(1); } } while(0)
int main() {
    int checks=0;
    {
        State s{};Map map{};UiFrame f{s,map};
        auto& local=s.players[0];
        local.active=true;s.tick=500;s.remaining=2;s.enemyCount=2;
        for(int i=0;i<2;++i) {
            auto& e=s.enemies[i];
            e.id=31+i;e.hp=e.maxHp=70;
        }
        CHECK(!focusUi::available(f));
        s.players[3].active=true;s.bots=8;
        CHECK(focusUi::available(f));
        s.tick=0;CHECK(!focusUi::available(f));
        s.tick=500;s.phase=RunPhase::Travel;CHECK(!focusUi::available(f));
        s.phase=RunPhase::Combat;s.remaining=0;CHECK(!focusUi::available(f));
        s.remaining=2;local.action=Action::Down;CHECK(!focusUi::available(f));
        local.action=Action::Idle;f.multiplayer=true;f.snapshotAge=.6f;
        CHECK(!focusUi::available(f));
        f.snapshotAge=0;CHECK(focusUi::available(f));
        local.focus=31;s.call.target=31;s.street.target=31;
        CHECK(!focusUi::target(s));
        s.focusOrder={32,1,focusTicks};
        CHECK(focusUi::target(s)==&s.enemies[1] && focusUi::tenths(s.focusOrder)==35);
        std::swap(s.enemies[0],s.enemies[1]);
        CHECK(focusUi::target(s)==&s.enemies[0]);
        s.focusOrder.owner=4;CHECK(!focusUi::target(s));
        s.bots=0;CHECK(focusUi::target(s)==&s.enemies[0]);
        s.players[3].active=false;CHECK(!focusUi::target(s));
        s.players[3].active=true;s.players[3].hp=0;CHECK(!focusUi::target(s));
        s.players[3].hp=100;s.enemies[0].action=EnemyAction::Dead;CHECK(!focusUi::target(s));
        s.enemies[0].action=EnemyAction::Idle;s.enemies[0].hp=0;CHECK(!focusUi::target(s));
        s.enemies[0].hp=1;
        s.focusOrder={};
        CHECK(!focusUi::target(s) && !focusUi::tenths(s.focusOrder));
        for(auto invalid:{FocusOrder{32,0,60},FocusOrder{32,5,60},FocusOrder{33,1,60},
                          FocusOrder{32,1,0},FocusOrder{32,1,211}}) {
            s.focusOrder=invalid;CHECK(!focusUi::target(s));
        }
        s.focusOrder={32,1,focusTicks};
        const auto opened=focusUi::brackets({800,375},481,39,s.focusOrder,true);
        const auto still=focusUi::brackets({800,375},481,39,s.focusOrder,false);
        CHECK(opened.width>still.width && opened.y>=387);
        s.focusOrder.ticks=1;
        const auto settled=focusUi::brackets({800,375},481,39,s.focusOrder,true);
        CHECK(settled.width==still.width && settled.y==still.y && focusUi::tenths(s.focusOrder)==1);
        CHECK(focusUi::clear(settled,1600,900,true));
        CHECK(!focusUi::clear({744,149,96,87},1600,900,true));
        CHECK(!focusUi::clear({1300,186,96,87},1600,900,false));
        CHECK(!focusUi::clear({75,168,96,87},1600,900,false));
        CHECK(!focusUi::clear({771,663,96,87},1600,900,false));
        for(int crew=2;crew<=MaxPlayers;++crew) {
            const auto row=focusUi::row(1600,crew);
            CHECK(row.y>127+(crew-2)*partyRow+12 && row.y+row.height<240);
            CHECK(row.x+row.width<1600 && row.x>1600-352);
        }
        Bearings crew;crew.focusRow=true;
        CHECK(crew.place({1524,222},1600,900).y>250);
        std::array<AllyPlate,MaxPlayers> plates{};
        plates[1]={{800,405},{800,440},{},true,true,false};
        AllyLayout layout;
        layout.place(plates,1600,900,true,false,false,settled);
        CHECK(!CheckCollisionRecs(plates[1].bounds(plates[1].at),settled));
        plates[2]={{1370,650},{1370,685},{},true,true,false};
        Art art("assets");Canvas canvas(art);
        layout.place(plates,1600,900,true,true,false,settled,teamPrompt(canvas,local,3));
        CHECK(!CheckCollisionRecs(plates[1].bounds(plates[1].at),settled));
        CHECK(!CheckCollisionRecs(plates[2].bounds(plates[2].at),{1170,625,394,49}));
        local.hp=0;
        const auto rescue=teamPrompt(canvas,local,-1);
        CHECK(rescue.y>canvas.mid+156 && rescue.y+rescue.height<canvas.h-165);
        plates[2]={{800,rescue.y+11},{800,rescue.y+43},{},true,true,false};
        layout.place(plates,1600,900,false,false,false,{},rescue);
        CHECK(!CheckCollisionRecs(plates[2].bounds(plates[2].at),rescue));
    }
    {
        State s{};Map map=generateMap(24017);UiFrame f{s,map};
        auto& local=s.players[0];auto& mate=s.players[3];
        s.tick=800;s.remaining=2;s.bots=8;
        local.active=mate.active=true;local.pos=mate.pos=map.spawn;
        local.ultimate=100;mate.linkTicks=linkWindowTicks;
        CHECK(overdriveUi::linkSeat(f)==3);
        // The input prompt and the roster marker must expire together, in
        // time for the cast to release while the other diver's pulse is live.
        mate.linkTicks=1;CHECK(overdriveUi::linkSeat(f)<0);
        mate.linkTicks=linkWindowTicks;local.ultimate=99;
        CHECK(overdriveUi::linkSeat(f)<0);
        local.ultimate=100;local.action=Action::Down;local.hp=0;
        CHECK(overdriveUi::linkSeat(f)<0 && overdriveUi::droneReady(f));
        Ui ui;ui.startPlay();ui.update(f);
        Navigation nav;
        input::pad=true;input::axisRT=.8f;
        CHECK(nav.poll().gamepad);
        CHECK(ui.update(f).action==UiAction::None && !ui.capturesInput(f));
        input::axisRT=0;input::mouse=true;
        CHECK(!nav.poll().gamepad);
        CHECK(ui.update(f).action==UiAction::None && !ui.capturesInput(f));
        input::pad=input::mouse=false;
        s.remaining=0;CHECK(!overdriveUi::droneReady(f));
        s.remaining=1;f.multiplayer=true;f.snapshotAge=.7f;
        CHECK(!overdriveUi::droneReady(f));
        f.snapshotAge=0;CHECK(overdriveUi::droneReady(f));
        mate.hp=0;CHECK(!overdriveUi::droneReady(f));
    }
    {
        // Logical HUD pixels are independent of the render resolution. Start
        // with an undisturbed duo, then converge on the same helmet in a boss fight.
        std::array<AllyPlate,MaxPlayers> plates{};
        AllyLayout layout;
        auto diver=[](float x,float y) {
            return AllyPlate{{x,y},{x,y+27},{},true,true,false};
        };
        plates[0]=diver(800,370);plates[0].visible=false;
        plates[1]=diver(650,385);
        layout.place(plates,1600,900,false);
        CHECK(plates[1].at.x==650 && plates[1].at.y==385);
        for(int i=1;i<4;++i) plates[i]=diver(800,370);
        layout.place(plates,1600,900,true);
        auto settled=plates;
        auto clear=[&] {
            for(int i=1;i<4;++i) if(plates[i].visible) {
                auto bounds=plates[i].bounds(plates[i].at);
                if(bounds.x<0 || bounds.x+bounds.width>1600 || bounds.y<0 || bounds.y+bounds.height>728 ||
                   CheckCollisionRecs(bounds,{450,0,700,165})) return false;
                for(int j=0;j<4;++j) {
                    auto h=plates[j].head;
                    if(plates[j].active && CheckCollisionRecs(bounds,{h.x-10,h.y-10,20,20})) return false;
                    if(j<i && plates[j].visible && CheckCollisionRecs(bounds,plates[j].bounds(plates[j].at))) return false;
                }
            }
            return true;
        };
        CHECK(clear());
        for(int i=1;i<4;++i) CHECK(std::abs(plates[i].at.x-800)<=84 && std::abs(plates[i].at.y-370)<2);
        // Subpixel changes around a tie must never invert two labels.
        for(int frame=0;frame<12;++frame) {
            for(int i=1;i<4;++i) {
                float f=(frame+i)%2?.25f:-.25f;
                plates[i]=diver(800+f,370-f);
            }
            layout.place(plates,1600,900,true);
            CHECK(clear());
            for(int i=1;i<4;++i) CHECK(std::abs(plates[i].at.x-settled[i].at.x)<1);
        }
        // Exercise HUD corners, a stacked revive prompt, and the boss strip.
        for(float x:{20.f,800.f,1580.f}) for(float y:{71.f,112.f,386.f,790.f}) {
            for(int i=1;i<4;++i) plates[i]=diver(x,y);
            plates[2].revive=true;
            layout.place(plates,1600,900,true);
            CHECK(clear());
        }
        plates[1].visible=false;
        layout.place(plates,1600,900,true);
        CHECK(layout.offset[1].x==0 && layout.offset[1].y==0);
        plates[2]=diver(654,482);plates[3]={};
        layout.place(plates,1600,900,false);
        CHECK(plates[2].at.x==654 && plates[2].at.y==482);
        plates[2]=diver(1424,710);
        layout.place(plates,1600,900,true,true);
        CHECK(!CheckCollisionRecs(plates[2].bounds(plates[2].at),{1235,686,365,42}));
        layout.place(plates,1600,900,true,false);
        CHECK(plates[2].at.x==1424 && plates[2].at.y==710);
    }
    {
        Ui ui;
        Map map{}; map.seed=10451;
        State state;
        auto& p=state.players[0];
        p.active=true;p.pos=map.spawn;
        UiFrame f{state,map};
        // The roster backing follows occupied rows, including sparse dedicated
        // seats, and never shades solo play, the map hint or the beacon lane.
        CHECK(partyBackdrop(f,1600).height==0);
        f.multiplayer=true;
        auto area=partyBackdrop(f,1600);
        CHECK(area.y>63 && area.y<92 && area.y+area.height<120);
        state.players[3].active=true;f.localSlot=3;f.dedicated=true;
        auto duo=partyBackdrop(f,1600);
        CHECK(duo.y+duo.height>133 && duo.y+duo.height<155);
        state.players[1].active=state.players[2].active=true;
        auto squad=partyBackdrop(f,1600);
        CHECK(squad.y+squad.height>189 && squad.y+squad.height<205);
        CHECK(squad.x+squad.width==duo.x+duo.width && squad.x==duo.x);
        f.snapshotAge=.7f;
        auto delayed=partyBackdrop(f,1600);
        CHECK(delayed.x<=1600-326 && delayed.height==squad.height);
        state.players[1].active=state.players[2].active=state.players[3].active=false;
        f.localSlot=0;f.dedicated=f.multiplayer=false;f.snapshotAge=0;
        // Offline allies get a real health list, but cannot start a lobby,
        // count as human voters or make an otherwise solo host unpausable.
        state.bots=0xe;
        CHECK(aiCount(state)==0 && !aiRescuer(state) && partyBackdrop(f,1600).height==0);
        for(int i=1;i<MaxPlayers;++i)state.players[i].active=true;
        CHECK(roster(state)==4 && humanCount(state)==1 && aiCount(state)==3);
        CHECK(!showAllyBar(state,2) && !showAllyBar(state,3));
        state.players[3].hp-=1;
        CHECK(!showAllyBar(state,2) && showAllyBar(state,3));
        CHECK(aiRescuer(state) && partyBackdrop(f,1600).height==squad.height);
        state.street.kind=StreetKind::Vault;state.street.phase=StreetPhase::Active;
        CHECK(beaconTop(state)==143);
        state.call.phase=CallPhase::Calling;
        CHECK(beaconTop(state)-42>157);
        state.call={};state.street={};
        CHECK(seatLabel(1,aiSeat(state,1))=="AI2" && seatLabel(0,aiSeat(state,0))=="P1");
        CHECK(!inLobby(f) && pausedAlone(f));
        f.host=f.multiplayer=true;
        CHECK(pausedAlone(f) && pauseHint(f)=="Resume and move to begin.");
        state.bots=0xc;
        CHECK(showAllyBar(state,1));
        CHECK(humanCount(state)==2 && !pausedAlone(f) && seatLabel(1,aiSeat(state,1))=="P2");
        f.host=false;f.dedicated=true;f.startParty=3;
        CHECK(partyHint(f)=="2 of 3 required players connected");
        state.players[2].hp=0;state.players[3].action=Action::Down;
        CHECK(!aiRescuer(state) && showAllyBar(state,2));
        for(int i=1;i<MaxPlayers;++i)state.players[i]={};
        state.bots=0;f.multiplayer=f.dedicated=false;f.startParty=1;
        auto clear=[&] {
            input::pressed.clear();input::down.clear();input::taps.clear();input::buttons.clear();
            input::mouse=input::mouseDown=false; input::chars.clear(); input::delta={};
            input::axisX=input::axisY=input::axisRT=0;
        };
        auto update=[&](int key=0,double advance=.017) {
            if(key) input::pressed.insert(key);
            input::time+=advance;
            auto out=ui.update(f);
            clear();return out;
        };
        auto click=[&](float x,float y) {
            input::delta={1,0};input::pos={x,y};input::mouse=true;
            return update();
        };
        auto historyControl=[&](View view) {
            Art mask("assets");
            CHECK(!f.runHistory && viewOf(ui.screen,f)==view);
            CHECK(update(KEY_F8).action==UiAction::RunHistory);
            input::down.insert(KEY_F8);
            CHECK(update().action==UiAction::None);
            for(auto [w,h]:{std::pair{960,540},{960,720},{1720,720},{1600,900}}){
                input::width=w;input::height=h;
                const Canvas scaled(mask);
                for(bool enabled:{false,true}){
                    f.runHistory=enabled;
                    const auto rows=buildRows(scaled,view,f);
                    const int index=rows.find(Item::RunHistory);
                    CHECK(index>=rows.nav && index<rows.n);
                    const auto& row=rows.list[index];
                    CHECK(std::string_view(row.caption)==(enabled?"ON":"OFF"));
                    const auto r=row.r;
                    CHECK(r.x>=0 && r.x+r.width<=scaled.w && r.y+r.height<=scaled.h);
                    // Clear the entire pause rack, multiplayer hint and key legend.
                    CHECK(r.y>scaled.mid+365 && r.height*scaled.s>=32);
                    for(int i=0;i<rows.n;++i)if(i!=index)CHECK(!CheckCollisionRecs(r,rows.list[i].r));
                    const auto pos=scaled.xy(r.x+r.width*(enabled?.8f:.1f),r.y+r.height*.5f);
                    CHECK(click(pos.x,pos.y).action==UiAction::RunHistory);
                    CHECK(viewOf(ui.screen,f)==view && f.runHistory==enabled);
                }
            }
            f.runHistory=false;
        };
        auto type=[&](std::string t) {input::chars=std::move(t);return update();};
        auto button=[&](int buttonId) {
            input::pad=true;input::taps.insert(buttonId);
            return update();
        };
        auto manualSetup=[&] {
            if(internetAvailable()) {
                update(KEY_DOWN);
                CHECK(update(KEY_ENTER).action==UiAction::None);
            }
        };

        {
            Art mask("assets");
            CHECK(ui.screen==UiScreen::Title && ui.capturesInput(f));
            CHECK(ui.difficulty()==Difficulty::Standard);
            Gallery gallery;
            Diver current=Diver::Vesper;
            CHECK(gallery.entrance(true)==0.f);
            gallery.pick(current,Diver::Sable);
            CHECK(current==Diver::Sable && gallery.entrance(true)==1.f && gallery.entrance(false)==0.f);
            input::time+=.065;
            CHECK(std::abs(gallery.entrance(true)-.5f)<.001f);
            gallery.pick(current,Diver::Sable); // A second click must not replay the entrance.
            input::time+=.066;
            CHECK(gallery.entrance(true)==0.f);
            CHECK(std::string_view(LoadoutPanel::powerName(Diver::Vesper))=="Elemental power");
            CHECK(std::string_view(LoadoutPanel::powerName(Diver::Rook))=="Rupture");
            CHECK(std::string_view(LoadoutPanel::powerName(Diver::Sable))=="Lance");
            CHECK(std::string_view(LoadoutPanel::powerName(Diver::Mote))=="Starfall");
            CHECK(std::string_view(Gallery::brief(Diver::Mote).mechanic)=="STARLIGHT");
            CHECK(kit(Diver::Mote).weapon==Mark::Orrery && kit(Diver::Mote).cast==Mark::Starfall);
            CHECK(*kit(Diver::Mote).resource);
            CHECK(std::size(gallery.portraits.pictures)==diverCount);
            // Check every glyph in the shared atlas, including the last row
            // where drive symbols sit alongside Mote's weapons and spells.
            std::array<Rectangle,int(Mark::Count)+driveCount+6*diverCount> cells{};
            int stored=0;
            auto include=[&](Rectangle r) {
                CHECK(r.x>=0 && r.y>=214 && r.width>0 && r.height>0);
                CHECK(r.x+r.width<=2048 && r.y+r.height<=1280);
                for(int i=0;i<stored;++i)CHECK(!CheckCollisionRecs(r,cells[i]));
                cells[stored++]=r;
            };
            for(int i=0;i<int(Mark::Count);++i)include(ml::area(Mark(i)));
            for(int i=0;i<driveCount;++i)include(gridUi::region(Drive(i)));
            for(int i=0;i<diverCount;++i)for(bool alt:{false,true})for(int j=0;j<3;++j)
                include(kitArt::region(Diver(i),alt,j));
            CHECK(stored==int(cells.size()));
            for(int i=0;i<diverCount;++i) {
                const auto d=Diver(i);
                const auto first=diverPartner(d,false),second=diverPartner(d,true);
                CHECK(first!=second && first!=d && second!=d);
                for(gallery.bots=0;gallery.bots<MaxPlayers;++gallery.bots) {
                    CHECK(gallery.withAlly(d,first)==(gallery.bots>=1));
                    CHECK(gallery.withAlly(d,second)==(gallery.bots>=2));
                    CHECK(gallery.withAlly(d,d==Diver::Mote?Diver::Sable:Diver::Mote)==(gallery.bots==3));
                    CHECK(!gallery.withAlly(d,d));
                    gallery.mode=Item::Join;
                    for(int j=0;j<diverCount;++j)CHECK(!gallery.withAlly(d,Diver(j)));
                    gallery.mode=Item::Solo;
                }
                gallery.crewSize(1);
                CHECK(gallery.partner(d)==first);
                const std::string firstTip=gallery.allyTip(d);
                CHECK(firstTip.starts_with(diverName(gallery.partner(d))));
                gallery.partnerIndex=1;
                CHECK(gallery.partner(d)==second);
                CHECK(firstTip!=gallery.allyTip(d) && std::string_view(gallery.allyTip(d)).starts_with(diverName(gallery.partner(d))));
                CHECK(gallery.withAlly(d,second) && !gallery.withAlly(d,first));
                CHECK(!gallery.withAlly(d,d));
                gallery.partnerIndex=2;
                const auto last=gallery.partner(d);
                CHECK(last!=d && last!=first && last!=second && gallery.withAlly(d,last));
                gallery.crewSize(1);CHECK(gallery.partnerIndex==2);
                gallery.crewSize(2);CHECK(!gallery.partnerIndex);
            }
            gallery.bots=0;
            CHECK(gallery.districtName("")=="ANY DISTRICT");
            for(auto t:{Theme::Frost,Theme::Rain}) {
                gallery.opener=int(t);
                CHECK(gallery.districtName("")==capitals(themeName(t)));
                gallery.opener=-1;
                CHECK(gallery.districtName(std::to_string(seedForTheme(24017,t)))==capitals(themeName(t)));
            }
            CHECK(gallery.districtName("4294967296")=="INVALID SEED");
            constexpr const char* openings[]{"10-13","18-21","34-37","54-57","162-171","216-228","270-285"};
            static_assert(std::size(openings)==difficultyCount);
            for(int i=0;i<difficultyCount;++i)CHECK(openingRange(1,Difficulty(i),1,0)==openings[i]);
            CHECK(openingRange(1,Difficulty::InsaneIII,4,3)=="470-495");
            const auto modes=buildRows(Canvas(mask),View::Title,f);
            CHECK(modes.nav==5 && modes.find(Item::Seed)<0 && modes.find(Item::Launch)<0);
            CHECK(modes.find(Item::Changelog)==3 && modes.find(Item::Quit)==4);
            CHECK(Changelog::count>=12 && std::string_view(updates[Changelog::count-1].version)=="0.1.0");
            std::set<std::string_view> releases;
            for(auto& build:updates){
                CHECK(releases.insert(build.version).second && *build.title);
                for(const auto& note:build.notes)CHECK(*note.text && *note.topic);
            }
            for(auto [width,height]:{std::pair{960,540},{1024,768},{1600,900},{2560,1080}}){
                input::width=width;input::height=height;
                Canvas scaled(mask);
                Changelog log;
                log.show();
                CHECK(log.open && log.index==0 && log.first==0);
                Controls events{};
                for(int i=0;i<Changelog::count;++i) {
                    auto r=log.row(scaled,i-log.first);
                    CHECK(r.x>=0 && r.x+r.width<scaled.w && r.y>=0 && r.y+r.height<scaled.h);
                    CHECK(!CheckCollisionRecs(r,log.back(scaled)));
                    input::wheel=-1;log.update(scaled,events);
                    CHECK(log.index==std::min(i+1,Changelog::count-1));
                }
                events.lb=true;log.update(scaled,events);
                CHECK(log.index==std::max(0,Changelog::count-1-Changelog::visible));
                events={};events.click=true;
                auto where=log.row(scaled,2);
                input::pos=scaled.xy(where.x+15,where.y+13);
                const auto index=log.first+2;
                log.update(scaled,events);
                CHECK(log.open && log.index==index);
                auto close=log.back(scaled);
                input::pos=scaled.xy(close.x+20,close.y+12);
                log.update(scaled,events);
                CHECK(!log.open);
            }
            input::width=1600;input::height=900;
            CHECK(click(230,640).action==UiAction::None);
            CHECK(update(KEY_F8).action==UiAction::None);
            CHECK(update(KEY_ENTER).action==UiAction::None && ui.screen==UiScreen::Title);
            update(KEY_END);update(KEY_UP);update(KEY_HOME);
            input::pressed.insert(KEY_ENTER);
            CHECK(update(KEY_ESCAPE).action==UiAction::None && ui.screen==UiScreen::Title);
            CHECK(update(KEY_ESCAPE).action==UiAction::None && update(KEY_ENTER).action==UiAction::Quit);
            ui.toTitle();
            CHECK(update(KEY_N).action==UiAction::None);
            CHECK(update(KEY_DOWN).action==UiAction::None && update(KEY_ENTER).action==UiAction::None);
            CHECK(update(KEY_ESCAPE).action==UiAction::None && ui.screen==UiScreen::Title);
            ui.toTitle();
            update(KEY_D);update(KEY_T);update(KEY_FOUR);update(KEY_RIGHT_BRACKET);
            CHECK(ui.screen==UiScreen::Title && ui.diver()==Diver::Vesper && ui.difficulty()==Difficulty::Standard);
            CHECK(update(KEY_ENTER).action==UiAction::None && ui.screen==UiScreen::Gallery);
            CHECK(update(KEY_ENTER).bots==0);
            // The collection owns all controls until dismissed, including
            // simultaneous launch presses. It never changes this loadout.
            input::pressed.insert(KEY_C);
            CHECK(update(KEY_ENTER).action==UiAction::None);
            update(KEY_RIGHT);update(KEY_FOUR);update(KEY_T);update(KEY_TAB);update(KEY_G);
            CHECK(update(KEY_ENTER).action==UiAction::None && ui.diver()==Diver::Vesper);
            CHECK(ui.difficulty()==Difficulty::Standard && ui.presets()==0);
            input::pressed.insert(KEY_ESCAPE);
            CHECK(update(KEY_ENTER).action==UiAction::None && ui.screen==UiScreen::Gallery);
            auto launch=update(KEY_ENTER);
            CHECK(launch.action==UiAction::Solo && launch.bots==0);
            button(GAMEPAD_BUTTON_RIGHT_FACE_LEFT);
            button(GAMEPAD_BUTTON_LEFT_FACE_RIGHT);
            CHECK(button(GAMEPAD_BUTTON_RIGHT_FACE_DOWN).action==UiAction::None);
            CHECK(button(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT).action==UiAction::None);
            CHECK(ui.screen==UiScreen::Gallery && ui.diver()==Diver::Vesper);
            input::pad=false;
            CHECK(update(KEY_ENTER).action==UiAction::Solo);
            input::down.insert(KEY_LEFT_CONTROL);
            update(KEY_C);
            CHECK(update(KEY_ENTER).action==UiAction::Solo);
            update(KEY_T);update(KEY_C);update(KEY_ESCAPE);
            CHECK(update(KEY_ENTER).action==UiAction::Solo);
            update(KEY_C);ui.toTitle();
            CHECK(update(KEY_ENTER).action==UiAction::None && ui.screen==UiScreen::Gallery);
            CHECK(update(KEY_ENTER).action==UiAction::Solo);
            {
                PairCollection ledger;
                const Canvas display(mask);
                Controls move{};
                CHECK(ledger.update(display,move,true) && ledger.focus==0);
                move.dy=-1;
                CHECK(ledger.update(display,move,false) && ledger.focus==7);
                move.dy=0;move.dx=1;
                CHECK(ledger.update(display,move,false) && ledger.focus==14);
                CHECK(ledger.update(display,move,false) && ledger.focus==14);
                move.dx=0;move.dy=1;
                CHECK(ledger.update(display,move,false) && ledger.focus==8);
                move.dy=-1;
                CHECK(ledger.update(display,move,false) && ledger.focus==14);
                move.dy=0;move.tab=true;
                CHECK(ledger.update(display,move,false) && ledger.focus==0);
            }
            for(auto d:{Diver::Sable,Diver::Mote}) {
                CHECK(PairCollection::cleared(f,d,true)==0);
                State run{};
                run.runSeed=24017;run.depth=4;run.room=RoomCount-1;run.grid.taken=8;
                run.phase=RunPhase::Combat;
                auto& diver=run.players[0];
                diver.active=true;diver.diver=d;diver.alternate=true;
                for(int i:{0,11,14}) {
                    const auto& link=imprintPairs[i];
                    diver.boons|=(1u<<unsigned(link.effect))|(1u<<unsigned(link.partner));
                }
                ExpeditionRecords records;
                records.enter(run,0,false,false);
                run.phase=RunPhase::Victory;run.grid.relays=3;run.tick=run.grid.ticks=900;
                CHECK(records.observe(run,0));
                f.records=&records;
                CHECK(PairCollection::cleared(f,d,true)==0x4801u);
                CHECK(PairCollection::cleared(f,d,false)==0);
                for(int j=0;j<diverCount;++j)if(Diver(j)!=d)CHECK(PairCollection::cleared(f,Diver(j),true)==0);
                f.records=nullptr;
            }
            // All hit regions scale with the artwork, including 4:3 and ultrawide.
            for(auto [width,height]:{std::pair{960,540},{960,720},{1720,720},{1920,1080},{1600,900}}) {
                input::width=width;input::height=height;
                Canvas scaled(mask);
                const auto cards=buildRows(scaled,View::Choice,f);
                const HandLayout hand(scaled);
                const auto redraw=hand.redraw();
                const auto risk=hand.risk();
                CHECK(redraw.y>0 && redraw.x+redraw.width<=scaled.w);
                CHECK(risk.x>redraw.x+redraw.width && risk.x+risk.width<scaled.w);
                CHECK(hand.details().y>hand.strip().y+hand.strip().height);
                CHECK(hand.confirm().y+hand.confirm().height<scaled.h);
                CHECK(!CheckCollisionRecs(hand.details(),hand.confirm()));
                for(int i=0;i<cards.n;++i) {
                    const auto& rectangle=cards.list[i].r;
                    CHECK(redraw.y+redraw.height<rectangle.y-8);
                    CHECK(risk.y+risk.height<rectangle.y-8);
                    CHECK(rectangle.y+rectangle.height<hand.strip().y);
                    CHECK(!i || !CheckCollisionRecs(rectangle,cards.list[i-1].r));
                }
                GalleryLayout g(scaled);
                const auto partner=Gallery::partnerArea(g);
                CHECK(!CheckCollisionRecs(partner,PairCollection::shortcut(scaled)));
                CHECK(partner.x==g.kit().x && partner.width==g.kit().width && partner.height*scaled.s>=30);
                CHECK(partner.y>g.crew(0).y+g.crew(0).height && partner.y+partner.height<g.seed().y);
                CHECK(g.kit().y+g.kit().height<g.level(0).y);
                const auto bottom=g.diver(diverCount-1);
                CHECK(PairCollection::shortcut(scaled).y>bottom.y+bottom.height);
                CHECK(!CheckCollisionRecs(LoadoutPanel::row(scaled,0),LoadoutPanel::row(scaled,1)));
                for(int j=0;j<2;++j) {
                    const auto swap=LoadoutPanel::swapArea(scaled,j);
                    CHECK(swap.x+swap.width<scaled.w && swap.height*scaled.s>=30);
                    CHECK(LoadoutPanel::row(scaled,j).y+LoadoutPanel::row(scaled,j).height<swap.y);
                    CHECK(swap.y+swap.height<LoadoutPanel::applyArea(scaled).y);
                    CHECK(!CheckCollisionRecs(swap,LoadoutPanel::swapArea(scaled,1-j)));
                }
                for(int i=0;i<diverCount;++i) {
                    const auto d=Diver(i);
                    auto preview=g.preview(d);
                    CHECK(!CheckCollisionRecs(partner,g.diver(int(d))));
                    CHECK(preview.x>0 && preview.y>0 && preview.x+preview.width<scaled.w);
                    CHECK(preview.y+preview.height<g.seed().y);
                }
                const auto rows=buildRows(scaled,View::Gallery,f);
                CHECK(rows.nav==3 && rows.find(Item::Launch)==0 && rows.find(Item::Seed)==1);
                CHECK(buildRows(scaled,View::Gallery,f,false,Item::Join).find(Item::Seed)<0);
                auto tap=[&](Rectangle r) {
                    const auto m=scaled.xy(r.x+r.width*.5f,r.y+r.height*.5f);
                    return click(m.x,m.y).action;
                };
                CHECK(tap(PairCollection::shortcut(scaled))==UiAction::None);
                CHECK(tap(rows.list[0].r)==UiAction::None);
                CHECK(tap(PairCollection::back(scaled))==UiAction::None && ui.screen==UiScreen::Gallery);
                CHECK(update(KEY_ENTER).action==UiAction::Solo);
                for(int i=0;i<PairCollection::count;++i) {
                    const auto r=PairCollection::card(scaled,i);
                    CHECK(r.x>0 && r.x+r.width<=scaled.w && r.y>0 && r.y+r.height<PairCollection::back(scaled).y);
                    const auto m=scaled.xy(r.x+r.width*.5f,r.y+r.height*.5f);
                    input::pos=m;
                    gallery.collection.open=true;
                    Controls point{};point.moved=true;
                    CHECK(gallery.collection.update(scaled,point,false) && gallery.collection.focus==i);
                }
                for(int i=0;i<diverCount;i++) {
                    auto r=g.diver(i);
                    CHECK(r.height*scaled.s>=30 && (!i || r.y>g.diver(i-1).y+g.diver(i-1).height));
                    for(int j=0;j<rows.n;j++) CHECK(!CheckCollisionRecs(r,rows.list[j].r));
                    auto m=scaled.xy(r.x+r.width*.5f,r.y+r.height*.5f);
                    auto action=click(m.x,m.y);
                    CHECK(action.action==UiAction::None && action.diver==static_cast<Diver>(i));
                }
                for(int i=0;i<difficultyCount;i++) {
                    auto r=g.level(i);
                    CHECK(r.x+r.width<=scaled.w && r.y>g.kit().y+g.kit().height);
                    for(int j=0;j<i;++j)CHECK(!CheckCollisionRecs(r,g.level(j)));
                    for(int j=0;j<MaxPlayers;++j)CHECK(!CheckCollisionRecs(r,g.crew(j)));
                    auto m=scaled.xy(r.x+r.width*.5f,r.y+r.height*.5f);
                    CHECK(click(m.x,m.y).action==UiAction::None && ui.difficulty()==Difficulty(i));
                    CHECK(update(KEY_ENTER).difficulty==Difficulty(i));
                    if(i>=MaxPlayers)continue;
                    const auto crew=g.crew(i);
                    CHECK(crew.y>r.y+r.height && crew.y+crew.height<g.seed().y);
                    CHECK(crew.x+crew.width<scaled.w && (i==0 || !CheckCollisionRecs(crew,g.crew(i-1))));
                    CHECK(tap(crew)==UiAction::None);
                    const auto solo=update(KEY_ENTER);
                    CHECK(solo.action==UiAction::Solo && solo.bots==i && solo.difficulty==Difficulty(i));
                    CHECK(!solo.partnerIndex);
                    CHECK(tap(partner)==UiAction::None);
                    CHECK(update(KEY_ENTER).partnerIndex==(i==1));
                }
                CHECK(tap(g.crew(0))==UiAction::None && update(KEY_ENTER).bots==0);
            }
            ui.setDiver(Diver::Vesper);
            ui.setDifficulty(Difficulty(255));CHECK(ui.difficulty()==Difficulty::Standard);
            for(int i=0;i<difficultyCount;i++) {
                CHECK(update(KEY_ONE+i).action==UiAction::None);
                CHECK(update(KEY_ENTER).difficulty==Difficulty(i));
            }
            ui.setDifficulty(Difficulty::Standard);
        }
        CHECK(ui.screen==UiScreen::Gallery);
        CHECK(ui.capturesInput(f));
        auto c=update(KEY_ENTER); CHECK(c.action==UiAction::Solo && !c.seed && c.diver==Diver::Vesper);
        // The gallery can be used entirely by keyboard. Both axes of the
        // roster wrap, while Tab and Shift+Tab retain the footer actions.
        CHECK(update(KEY_DOWN).diver==Diver::Rook);
        CHECK(update(KEY_S).diver==Diver::Sable);
        CHECK(update(KEY_DOWN).diver==Diver::Mote);
        CHECK(update(KEY_DOWN).diver==Diver::Vesper);
        CHECK(update(KEY_W).diver==Diver::Mote);
        CHECK(update(KEY_W).diver==Diver::Sable);
        CHECK(update(KEY_UP).diver==Diver::Rook);
        CHECK(update(KEY_W).diver==Diver::Vesper);
        CHECK(update(KEY_ENTER).action==UiAction::Solo);
        update(KEY_TAB);update(KEY_ENTER);
        type("24018");update(KEY_ENTER);
        c=update(KEY_ENTER);
        CHECK(c.action==UiAction::Solo && c.seed==24018u && c.diver==Diver::Vesper);
        for(int count:{1,2,3,0}) {
            CHECK(update(KEY_G).action==UiAction::None);
            c=update(KEY_ENTER);
            CHECK(c.bots==count && c.action==UiAction::Solo && c.seed==24018u && c.diver==Diver::Vesper);
            CHECK(!c.partnerIndex);
            if(count==1) {
                CHECK(update(KEY_F).action==UiAction::None);
                c=update(KEY_ENTER);
                CHECK(c.partnerIndex==1 && c.bots==1 && c.seed==24018u);
                update(KEY_F);CHECK(update(KEY_ENTER).partnerIndex==2);
                update(KEY_F);CHECK(!update(KEY_ENTER).partnerIndex);
                update(KEY_F);CHECK(update(KEY_ENTER).partnerIndex==1);
                ui.startPlay();ui.toTitle();update(KEY_ENTER);
                CHECK(ui.screen==UiScreen::Gallery && update(KEY_ENTER).partnerIndex);
                CHECK(update(KEY_D).diver==Diver::Rook && !update(KEY_ENTER).partnerIndex);
                update(KEY_A);update(KEY_F);
                CHECK(update(KEY_ENTER).partnerIndex);
            }
        }
        update(KEY_TAB);update(KEY_ENTER);update(KEY_BACKSPACE);update(KEY_ENTER);
        CHECK(!update(KEY_ENTER).seed);
        input::down.insert(KEY_LEFT_SHIFT);update(KEY_TAB);
        CHECK(update(KEY_ENTER).action==UiAction::None && ui.screen==UiScreen::Title);
        CHECK(update(KEY_ENTER).action==UiAction::None && ui.screen==UiScreen::Gallery);
        // Random worlds accept a theme filter, and the selector cycles both ways.
        for(int district=0;district<int(themeCount);++district){
            update(KEY_RIGHT_BRACKET);
            c=update(KEY_ENTER);
            CHECK(!c.seed && c.theme==district);
        }
        update(KEY_RIGHT_BRACKET);CHECK(update(KEY_ENTER).theme==-1);
        click(445,790);CHECK(update(KEY_ENTER).theme==int(Theme::Rain));
        click(445,790);CHECK(update(KEY_ENTER).theme==int(Theme::Frost));
        click(713,790);CHECK(update(KEY_ENTER).theme==int(Theme::Rain));
        click(713,790);CHECK(update(KEY_ENTER).theme==-1);
        // Locked kit is inspectable, never dispatches or equips.
        Career record;
        f.career=&record;
        update(KEY_T);update(KEY_DOWN);CHECK(update(KEY_ENTER).action==UiAction::None);
        CHECK(!ui.presets());update(KEY_ESCAPE);CHECK(!update(KEY_ENTER).alternate);
        for(int id=0;id<3;++id){
            auto d=Diver(id);
            ui.setDiver(d);
            CHECK(!update(KEY_ENTER).alternate);
            CHECK(record.record(d,100,1,true));
            update(KEY_T);update(KEY_DOWN);update(KEY_ENTER);
            c=update(KEY_ENTER);CHECK(c.action==UiAction::Solo && c.diver==d && c.alternate);
            CHECK(ui.presets()==(2u<<id)-1);
        }
        CHECK(ui.presets()==7);
        // Tuning is per diver, staged until confirmation and gated by Renown.
        ui.setPresets(32767);
        CHECK(update(KEY_ENTER).alternate && !update(KEY_ENTER).tune);
        ui.setPresets(7);
        CHECK(record.record(Diver::Sable,150,2,true));
        update(KEY_T);update(KEY_Q);update(KEY_E);update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(c.alternate && c.tune==1 && ui.presets()==2055);
        update(KEY_T);update(KEY_Q);update(KEY_ESCAPE);
        CHECK(update(KEY_ENTER).tune==1);
        CHECK(record.record(Diver::Sable,250,3,true));
        Art gearArt("assets");
        const Canvas gearCanvas(gearArt);
        auto pickKit=[&](Rectangle r) {
            const auto m=gearCanvas.xy(r.x+r.width*.5f,r.y+r.height*.5f);
            CHECK(click(m.x,m.y).action==UiAction::None);
        };
        update(KEY_T);pickKit(LoadoutPanel::swapArea(gearCanvas,1));update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(c.alternate && c.tune==3 && ui.presets()==18439);
        ui.setDiver(Diver::Rook);CHECK(!update(KEY_ENTER).tune);
        ui.setDiver(Diver::Sable);
        update(KEY_T);update(KEY_UP);update(KEY_E);update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(!c.alternate && c.tune==2);
        update(KEY_T);update(KEY_DOWN);update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(c.alternate && c.tune==3); // prior Ambush mix still saved
        ui.setPresets(7);
        pickKit(LoadoutPanel::shortcut(gearCanvas));pickKit(LoadoutPanel::row(gearCanvas,0));
        const auto secondTab=LoadoutPanel::row(gearCanvas,1);
        input::delta={1,2};input::pos={secondTab.x+12,secondTab.y+8};update();
        pickKit(LoadoutPanel::swapArea(gearCanvas,0));
        CHECK(ui.presets()==7);
        pickKit(LoadoutPanel::applyArea(gearCanvas));
        c=update(KEY_ENTER);CHECK(!c.alternate && c.tune==1);
        ui.setPresets(7);
        pickKit(LoadoutPanel::shortcut(gearCanvas));pickKit(LoadoutPanel::row(gearCanvas,0));
        CHECK(ui.presets()==7);
        pickKit(LoadoutPanel::applyArea(gearCanvas));CHECK(ui.presets()==3);
        // Mote occupies the new tail of the profile. Preserve every bit in
        // a fully tuned old profile while swapping the new kits independently.
        ui.setDiver(Diver::Mote);
        constexpr unsigned legacy=32767u;
        ui.setPresets(legacy);
        c=update(KEY_ENTER);CHECK(c.diver==Diver::Mote && !c.alternate && !c.tune);
        update(KEY_T);update(KEY_DOWN);update(KEY_ENTER);
        CHECK(ui.presets()==legacy);
        update(KEY_ESCAPE);
        CHECK(record.record(Diver::Mote,100,1,true));
        update(KEY_T);update(KEY_DOWN);update(KEY_Q);update(KEY_E);update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(c.alternate && !c.tune && ui.presets()==(legacy|(1u<<15)));
        CHECK(record.record(Diver::Mote,150,2,true));
        update(KEY_T);update(KEY_Q);update(KEY_E);update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(c.alternate && c.tune==1 && ui.presets()==(legacy|(1u<<15)|(1u<<18)));
        CHECK(record.record(Diver::Mote,250,3,true));
        update(KEY_T);update(KEY_E);update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(c.alternate && c.tune==3 && ui.presets()==(legacy|(1u<<15)|(3u<<18)));
        update(KEY_T);update(KEY_UP);update(KEY_E);update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(!c.alternate && c.tune==2 && ui.presets()==(legacy|(7u<<17)));
        update(KEY_T);update(KEY_Q);update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(!c.alternate && c.tune==3 && ui.presets()==(legacy|(15u<<16)));
        update(KEY_T);update(KEY_DOWN);update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(c.alternate && c.tune==3 && ui.presets()==0xfffffu);
        ui.setPresets(~0u);
        CHECK(ui.presets()==0xfffffu);
        ui.setDiver(Diver::Sable);
        c=update(KEY_ENTER);CHECK(c.alternate && c.tune==3);
        ui.setPresets(0);ui.setDiver(Diver::Vesper);f.career=nullptr;
        // Horizontal selection never hijacks Enter, vertical navigation or
        // the editable fields. The choice survives a trip through a run.
        CHECK(ui.diver()==Diver::Vesper);
        CHECK(update(KEY_RIGHT).action==UiAction::None && ui.diver()==Diver::Rook);
        c=update(KEY_ENTER);CHECK(c.action==UiAction::Solo && c.diver==Diver::Rook);
        update(KEY_D); CHECK(ui.diver()==Diver::Sable);
        update(KEY_D); CHECK(ui.diver()==Diver::Mote);
        update(KEY_D); CHECK(ui.diver()==Diver::Vesper);
        update(KEY_A); CHECK(ui.diver()==Diver::Mote);
        update(KEY_A); CHECK(ui.diver()==Diver::Sable);
        update(KEY_LEFT); CHECK(ui.diver()==Diver::Rook);
        CHECK(click(242,544).action==UiAction::None && ui.diver()==Diver::Mote);
        CHECK(click(242,446).action==UiAction::None && ui.diver()==Diver::Sable);
        CHECK(click(258,270).action==UiAction::None && ui.diver()==Diver::Vesper);
        CHECK(click(258,446).action==UiAction::None && ui.diver()==Diver::Sable);
        c=click(1277,795);CHECK(c.action==UiAction::Solo && c.diver==Diver::Sable);
        p.diver=Diver::Sable;ui.startPlay();update(KEY_D);click(1035,603);
        CHECK(ui.diver()==Diver::Sable && localDiver(f)==Diver::Sable);
        update(KEY_ESCAPE);c=click(245,459);
        CHECK(c.action==UiAction::Restart && c.diver==Diver::Sable);
        ui.toTitle();CHECK(ui.diver()==Diver::Sable);
        p.diver=Diver::Vesper;
        ui.setDiver(static_cast<Diver>(255));CHECK(ui.diver()==Diver::Vesper);
        ui.setDiver(Diver::Rook);
        CHECK(button(GAMEPAD_BUTTON_RIGHT_FACE_DOWN).action==UiAction::None && ui.screen==UiScreen::Gallery);
        CHECK(button(GAMEPAD_BUTTON_RIGHT_FACE_UP).difficulty==Difficulty::Onslaught);
        CHECK(button(GAMEPAD_BUTTON_RIGHT_FACE_UP).difficulty==Difficulty::Cataclysm);
        CHECK(button(GAMEPAD_BUTTON_RIGHT_FACE_UP).difficulty==Difficulty::Insane);
        CHECK(button(GAMEPAD_BUTTON_RIGHT_FACE_UP).difficulty==Difficulty::InsaneII);
        CHECK(button(GAMEPAD_BUTTON_RIGHT_FACE_UP).difficulty==Difficulty::InsaneIII);
        CHECK(button(GAMEPAD_BUTTON_RIGHT_FACE_UP).difficulty==Difficulty::Story);
        CHECK(button(GAMEPAD_BUTTON_RIGHT_FACE_UP).difficulty==Difficulty::Standard);
        CHECK(button(GAMEPAD_BUTTON_RIGHT_TRIGGER_1).diver==Diver::Sable);
        CHECK(button(GAMEPAD_BUTTON_RIGHT_TRIGGER_1).diver==Diver::Mote);
        CHECK(button(GAMEPAD_BUTTON_LEFT_TRIGGER_1).diver==Diver::Sable);
        CHECK(button(GAMEPAD_BUTTON_LEFT_TRIGGER_1).diver==Diver::Rook);
        CHECK(button(GAMEPAD_BUTTON_LEFT_FACE_LEFT).diver==Diver::Vesper);
        update();button(GAMEPAD_BUTTON_LEFT_FACE_DOWN);update();
        CHECK(ui.diver()==Diver::Vesper);
        button(GAMEPAD_BUTTON_RIGHT_FACE_DOWN); // edit seed
        button(GAMEPAD_BUTTON_RIGHT_FACE_DOWN); // 1
        button(GAMEPAD_BUTTON_RIGHT_FACE_UP); // finish, focus Start Run
        c=button(GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        CHECK(c.action==UiAction::Solo && c.seed==1u && c.difficulty==Difficulty::Standard);
        for(int count:{1,2,3,0}) {
            CHECK(button(GAMEPAD_BUTTON_MIDDLE_LEFT).action==UiAction::None);
            c=button(GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
            CHECK(c.action==UiAction::Solo && c.bots==count && c.seed==1u && c.diver==Diver::Vesper);
            CHECK(!c.partnerIndex);
            CHECK(button(GAMEPAD_BUTTON_RIGHT_TRIGGER_2).action==UiAction::None);
            CHECK(button(GAMEPAD_BUTTON_RIGHT_FACE_DOWN).partnerIndex==(count==1));
        }
        update();input::pad=false;
        CHECK(kit(Diver::Rook).weapon!=kit(Diver::Sable).weapon);
        CHECK(kit(Diver::Rook).cast!=kit(Diver::Vesper).cast);
        CHECK(*kit(Diver::Rook).resource && *kit(Diver::Sable).resource && !*kit(Diver::Vesper).resource);
        CHECK(update(KEY_M).action==UiAction::Mute);
        CHECK(update(KEY_F11).action==UiAction::Fullscreen);
        update(KEY_ESCAPE);CHECK(ui.screen==UiScreen::Title);
        historyControl(View::Title);
        CHECK(click(1155,845).action==UiAction::Mute);
        CHECK(click(1375,845).action==UiAction::Fullscreen);
        CHECK(click(295,443).action==UiAction::None && ui.screen==UiScreen::Gallery);
        CHECK(update(KEY_F8).action==UiAction::None);
        CHECK(click(893,802).action==UiAction::None);
        CHECK(update(KEY_F8).action==UiAction::None); // The seed editor keeps keyboard ownership.
        type("24018");click(220,446);
        CHECK(ui.diver()==Diver::Sable && update(KEY_ENTER).seed==24018u);
        click(357,153);CHECK(ui.diver()==Diver::Rook);
        click(357,153);CHECK(ui.diver()==Diver::Vesper);
        click(893,802);type("4294967296");
        update(KEY_ENTER);
        CHECK(update(KEY_ENTER).action==UiAction::None);
        click(893,802);type("4294967295");
        update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(c.action==UiAction::Solo && c.seed && *c.seed==4294967295u);
        click(893,802);
        update(KEY_BACKSPACE);update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(c.action==UiAction::Solo && !c.seed);
        input::mouseDown=true;ui.startPlay();
        CHECK(ui.capturesInput(f)); update(); CHECK(ui.capturesInput(f)); update();
        CHECK(!ui.capturesInput(f));
        CHECK(update(KEY_F8).action==UiAction::None && !ui.capturesInput(f));
        update(KEY_ESCAPE); CHECK(ui.screen==UiScreen::Pause && ui.capturesInput(f));
        historyControl(View::Pause);
        update(KEY_ESCAPE); CHECK(ui.screen==UiScreen::Playing && ui.capturesInput(f));
        update(); CHECK(!ui.capturesInput(f));
        update(KEY_ESCAPE); CHECK(click(245,459).action==UiAction::Restart);
        CHECK(click(245,524).action==UiAction::Title);
        ui.toTitle();update(KEY_DOWN);
        CHECK(update(KEY_ENTER).action==UiAction::None && ui.screen==UiScreen::Gallery);
        update(KEY_RIGHT);update(KEY_FOUR);
        click(899,799);type("50401");update(KEY_ENTER);
        update(KEY_G);update(KEY_F);
        CHECK(update(KEY_ENTER).action==UiAction::None && ui.screen==UiScreen::Host);
        c=update(KEY_ENTER);CHECK(c.action==UiAction::Host && c.bots==1 && c.partnerIndex && c.seed==50401u);
        update(KEY_ESCAPE);update(KEY_G);
        CHECK(update(KEY_ENTER).action==UiAction::None && ui.screen==UiScreen::Host);
        c=update(KEY_ENTER);CHECK(c.action==UiAction::Host && c.port==42963 && c.key.empty() && c.diver==Diver::Rook);
        CHECK(c.bots==2 && !c.partnerIndex && c.seed==50401u);
        CHECK(c.internet==internetAvailable());
        manualSetup();
        click(297,401);type("65536");
        CHECK(click(190,601).action==UiAction::None);
        click(297,401);type("56699");
        click(299,480);input::pressed.insert(KEY_A);type("maC-a34");
        update(KEY_LEFT);update(KEY_RIGHT);CHECK(ui.diver()==Diver::Rook);
        input::pressed.insert(KEY_M);CHECK(type("m").action==UiAction::None);
        c=click(290,600);CHECK(c.action==UiAction::Host && c.port==56699 && c.key=="MAC-A34M" && c.seed==50401u);
        CHECK(!c.internet && c.internetInvite.empty());
        CHECK(c.difficulty==Difficulty::Cataclysm && c.bots==2);
        update(KEY_ESCAPE);CHECK(ui.screen==UiScreen::Gallery);
        update(KEY_ESCAPE);CHECK(ui.screen==UiScreen::Title);
        click(260,579);CHECK(ui.screen==UiScreen::Gallery);
        CHECK(ui.diver()==Diver::Rook);
        update(KEY_G);button(GAMEPAD_BUTTON_MIDDLE_LEFT);click(1269,711);
        update(KEY_ONE);CHECK(ui.difficulty()==Difficulty::Cataclysm);
        CHECK(click(268,446).action==UiAction::None && ui.diver()==Diver::Sable);
        update(KEY_ENTER);CHECK(ui.screen==UiScreen::Join);
        manualSetup();
        CHECK(click(290,600).action==UiAction::None);
        click(295,322);
        input::clipboard="   localhost  ";input::down.insert(KEY_LEFT_CONTROL);update(KEY_V);
        update(KEY_TAB);type("42963");update(KEY_TAB);
        type("2jh");update(KEY_ENTER);CHECK(update(KEY_ENTER).action==UiAction::None);
        click(295,480);type("2jhA-B77");
        update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(c.action==UiAction::Join && c.address=="localhost" && c.port==42963 && c.key=="2JHA-B77" && c.diver==Diver::Sable);
        CHECK(c.bots==0 && c.deal==0 && !c.partnerIndex);
        click(290,323);type("abc.def.net");
        update(KEY_ESCAPE);CHECK(ui.screen==UiScreen::Join);
        c=click(290,600);CHECK(c.action==UiAction::Join && c.address=="localhost");
        f.multiplayer=true;f.host=true;f.invite="VESP-ERS";
        ui.startPlay();update(KEY_ESCAPE);CHECK(ui.screen==UiScreen::Pause);
        historyControl(View::Pause);
        click(240,634);CHECK(input::clipboard=="VESP-ERS");
        // The opening lobby stays safe even after someone joins. Its HUD
        // cue is derived from a fresh local slot, never from a queued notice.
        CHECK(pausedAlone(f));
        CHECK(inLobby(f) && pauseHint(f)=="Resume and move to begin.");
        f.localAddress="127.0.0.1"; CHECK(!hasAddress(f));
        f.localAddress="0.0.0.0"; CHECK(!hasAddress(f));
        f.localAddress="192.0.2.40";f.port=45678;
        CHECK(hasAddress(f));
        input::clipboard.clear();
        CHECK(click(611,630).action==UiAction::None);
        CHECK(input::clipboard=="Motherland 192.0.2.40:45678 VESP-ERS");
        state.players[1].active=true;CHECK(!pausedAlone(f));
        CHECK(inLobby(f) && pauseHint(f)=="Resume and move to begin.");
        f.snapshotAge=.8f;CHECK(!waitingForHost(f));
        f.host=false;f.localSlot=1;CHECK(waitingForHost(f));
        CHECK(!inLobby(f) && pauseHint(f).empty());
        f.snapshotAge=.55f;CHECK(!waitingForHost(f) && inLobby(f));
        f.snapshotAge=.551f;CHECK(waitingForHost(f) && !inLobby(f));
        f.snapshotAge=.1f;CHECK(!waitingForHost(f));
        CHECK(inLobby(f) && pauseHint(f)=="Waiting for the host to move.");
        CHECK(!pausedAlone(f));
        state.players[1].active=false;
        CHECK(!inLobby(f) && pauseHint(f).empty());
        state.players[1].active=true;
        f.localSlot=-1;CHECK(!inLobby(f) && pauseHint(f).empty());
        f.localSlot=MaxPlayers;CHECK(!inLobby(f));
        f.localSlot=1;
        state.tick=1;
        CHECK(!inLobby(f) && pauseHint(f)=="Online play continues while this menu is open.");
        f.localSlot=0;f.host=true;state.players[1].active=false;
        CHECK(!inLobby(f) && pauseHint(f)=="Paused until you resume or a guest joins.");
        state.tick=0;f.multiplayer=false;
        CHECK(!inLobby(f) && pauseHint(f).empty());
        f.multiplayer=true;f.host=false;state.players[1].active=true;f.localSlot=1;
        // Slots remain recognizable as the local perspective changes. Holes
        // in the roster never affect the mapping.
        for(int local=0;local<MaxPlayers;local++) {
            int coat=0;
            for(int slot=0;slot<MaxPlayers;slot++) {
                auto mark=diverMark(local,slot);
                if(local==slot) { CHECK(mark.r==ivory.r && mark.g==ivory.g && mark.b==ivory.b); continue; }
                constexpr unsigned expected[]{0x40C2FA,0xFF679C,0xB7ED55};
                CHECK(((unsigned(mark.r)<<16)|(unsigned(mark.g)<<8)|mark.b)==expected[coat++]);
            }
        }
        CHECK(click(230,456).action==UiAction::Title);
        ui.toTitle();click(260,579);update(KEY_ENTER);
        CHECK(ui.screen==UiScreen::Join);
        manualSetup();
        // A direct invite only fills fields. An explicit confirmation starts a join.
        CHECK(click(505,598).action==UiAction::None && ui.screen==UiScreen::Join);
        c=update(KEY_ENTER);
        CHECK(c.action==UiAction::Join && c.address=="192.0.2.40" && c.port==45678 && c.key=="VESP-ERS");
        // Replace a private address while leaving the port and key intact.
        click(371,322);type("host.example.net");
        c=click(192,600);
        CHECK(c.action==UiAction::Join && c.address=="host.example.net" && c.port==45678 && c.key=="VESP-ERS");
        // The macOS paste chord in Address handles the full invitation, too.
        click(305,323);input::clipboard="  Motherland party.example.org:49991 party-9\r\n";
        input::down.insert(KEY_LEFT_SUPER);
        CHECK(update(KEY_V).action==UiAction::None);
        c=update(KEY_ENTER);
        CHECK(c.action==UiAction::Join && c.address=="party.example.org" && c.port==49991 && c.key=="PARTY-9");
        input::clipboard="Motherland guest.example.net:45018 X1Y2Z3";
        input::down.insert(KEY_LEFT_CONTROL);
        CHECK(update(KEY_V).action==UiAction::None);
        c=update(KEY_ENTER);
        CHECK(c.action==UiAction::Join && c.address=="guest.example.net" && c.port==45018 && c.key=="X1Y2Z3");
        input::clipboard="Motherland bad.host:0 BAD";
        CHECK(click(505,598).action==UiAction::None);
        c=click(235,597);
        CHECK(c.action==UiAction::Join && c.address=="guest.example.net" && c.port==45018 && c.key=="X1Y2Z3");
        // Reproduce Session::network's asynchronous failure order. The first
        // update must preserve the error, block a stray confirm and leave the
        // last complete invite focused on Retry until a deliberate press.
        state.players[1].active=false;f.snapshotAge=0;
        f.localSlot=-1;
        ui.startPlay();CHECK(ui.capturesInput(f));update();
        ui.toTitle();ui.screen=UiScreen::Join;
        constexpr auto timeout="No reply. Check the UDP port or try a different host.";
        ui.notify(timeout);
        CHECK(joinHint(timeout).find("LAN or VPN")!=std::string_view::npos);
        CHECK(joinHint("Could not resolve an IPv4 address")==joinHint(timeout));
        CHECK(joinHint("Invite key did not match")!=joinHint(timeout));
        CHECK(update(KEY_ENTER).action==UiAction::None && ui.screen==UiScreen::Join);
        c=update(KEY_ENTER,7);
        CHECK(c.action==UiAction::Join && c.address=="guest.example.net" && c.port==45018 && c.key=="X1Y2Z3");
        // Replacing only the copied address leaves the port and key intact.
        ui.startPlay();ui.toTitle();ui.screen=UiScreen::Join;ui.notify(timeout);update(0,.3);
        click(307,320);type("reachable.example.org");
        c=click(223,597);
        CHECK(c.action==UiAction::Join && c.address=="reachable.example.org" && c.port==45018 && c.key=="X1Y2Z3");
        // Opening the host form cannot overwrite a guest's last port.
        ui.toTitle();click(260,512);update(KEY_ENTER);CHECK(ui.screen==UiScreen::Host);
        manualSetup();
        click(297,405);type("45679");update(KEY_ENTER);update(KEY_ESCAPE);update(KEY_ESCAPE);
        click(260,579);update(KEY_ENTER);CHECK(ui.screen==UiScreen::Join);
        manualSetup();
        c=click(223,597);
        CHECK(c.action==UiAction::Join && c.address=="reachable.example.org" && c.port==45018 && c.key=="X1Y2Z3");
        ui.startPlay(); CHECK(ui.capturesInput(f)); CHECK(update(KEY_ESCAPE).action==UiAction::Title);

        // A dedicated server can leave any three seats vacant. Even slot zero
        // is a guest and receives neither the host invite nor restart controls.
        f.multiplayer=true;f.dedicated=true;f.host=false;
        Art art("assets");Canvas canvas(art);
        CHECK(buildRows(canvas,View::Title,f).find(Item::JoinKey)<0);
        for(int local=0;local<MaxPlayers;local++) {
            for(int i=0;i<MaxPlayers;i++) state.players[i].active=(i==local);
            f.localSlot=local;state.tick=0;state.phase=RunPhase::Combat;
            ui.startPlay();update();
            CHECK(roster(state)==1 && inLobby(f) && !ui.capturesInput(f));
            CHECK(pauseHint(f)=="Any player can move or strike to begin.");
            state.players[local].diver=Diver::Sable;
            CHECK(pauseHint(f)=="Any player can move or shoot to begin.");
            state.players[local].diver=Diver::Vesper;
            f.startParty=3;
            CHECK(partyHint(f)=="1 of 3 required players connected");
            CHECK(pauseHint(f)=="Waiting for the rest of the party.");
            f.startParty=1;
            f.snapshotAge=.7f;CHECK(waitingForHost(f) && !inLobby(f) && pauseHint(f).empty());f.snapshotAge=0;
            update(KEY_ESCAPE); CHECK(ui.screen==UiScreen::Pause);
            auto options=buildRows(canvas,View::Pause,f);
            CHECK(options.find(Item::Retry)<0 && options.find(Item::Copy)<0);
            CHECK(click(215,456).action==UiAction::Title);
            update(KEY_ESCAPE);CHECK(ui.screen==UiScreen::Playing);
            state.tick=2;CHECK(!inLobby(f) && !pausedAlone(f));
            CHECK(pauseHint(f)=="Online play continues while this menu is open.");
            for(auto phase:{RunPhase::Victory,RunPhase::Defeat}) {
                state.phase=phase;
                // Results may outlive the socket. The session retains dedicated.
                f.multiplayer=phase==RunPhase::Victory;
                CHECK(update(KEY_ENTER).action==UiAction::None);
                CHECK(update(KEY_ENTER,.35).action==(phase==RunPhase::Victory?UiAction::Proceed:UiAction::Title));
                if(phase==RunPhase::Victory) {
                    f.serverClosed=true;
                    CHECK(update(KEY_ENTER,.55).action==UiAction::Title);
                    f.canRejoin=true;
                    CHECK(buildRows(canvas,View::Victory,f).find(Item::Proceed)<0);
                    CHECK(update(KEY_ENTER,.55).action==UiAction::Rejoin);
                    f.rejoining=true;
                    auto returning=buildRows(canvas,View::Victory,f);
                    CHECK(returning.find(Item::Rejoin)<0 && returning.find(Item::Menu)==1);
                    CHECK(update(KEY_ENTER,.55).action==UiAction::None);
                    f.rejoining=f.canRejoin=f.serverClosed=false;
                }
            }
            f.multiplayer=true;
        }
        for(auto& diver:state.players) diver.active=false;
        p.active=true;state.tick=0;state.phase=RunPhase::Combat;
        f.localSlot=0;
        f.multiplayer=true;f.dedicated=true;f.host=false;
        ui.startPlay();update();
        const auto oldDepth=state.depth;
        const int oldRoom=state.room;
        const auto oldGrid=state.grid;
        state.room=RoomCount-1;state.depth=4;state.grid.taken=8;state.grid.relays=3;
        state.phase=RunPhase::Victory;
        CHECK(update(KEY_ENTER).action==UiAction::None);
        CHECK(update(KEY_ENTER,.5).action==UiAction::None); // read the contract together
        CHECK(update(KEY_ENTER,3.6).action==UiAction::Proceed);
        const auto crew=buildRows(canvas,View::Victory,f);
        CHECK(crew.find(Item::Proceed)==0 && crew.find(Item::Menu)==1);
        CHECK(crew.find(Item::Assault)==2);
        const auto attack=crew.list[crew.find(Item::Assault)].r;
        auto assault=[&](Rectangle r){
            const auto center=canvas.xy(r.x+r.width*.5f,r.y+r.height*.5f);
            return click(center.x,center.y);
        };
        state.phase=RunPhase::Combat;update();
        state.phase=RunPhase::Victory;update();update(0,.5);
        CHECK(assault(attack).action==UiAction::None);
        update(0,3.6);c=assault(attack);
        CHECK(c.action==UiAction::Proceed && c.deal==1);
        CHECK(assault(attack).action==UiAction::None);
        f.serverClosed=true;f.canRejoin=true;
        CHECK(buildRows(canvas,View::Victory,f).find(Item::Assault)<0);
        f.serverClosed=f.canRejoin=false;
        f.dedicated=false;
        CHECK(buildRows(canvas,View::Victory,f).find(Item::Proceed)<0);
        CHECK(buildRows(canvas,View::Victory,f).find(Item::Assault)<0);
        f.host=true;
        CHECK(buildRows(canvas,View::Victory,f).find(Item::Proceed)==0);
        CHECK(buildRows(canvas,View::Victory,f).find(Item::Assault)==2);
        f.host=f.multiplayer=false;
        const auto solo=buildRows(canvas,View::Victory,f);
        CHECK(solo.find(Item::Menu)==0 && solo.find(Item::Proceed)==1);
        CHECK(solo.find(Item::Assault)==3 && solo.find(Item::Retry)==2);
        const auto target=solo.list[solo.find(Item::Assault)].r;
        CHECK(target.y+target.height<canvas.h-75);
        for(int i=0;i<solo.nav-1;++i)CHECK(!CheckCollisionRecs(target,solo.list[i].r));
        state.phase=RunPhase::Combat;update();state.phase=RunPhase::Victory;
        CHECK(assault(target).action==UiAction::None);
        update(0,.3);c=assault(target);
        CHECK(c.action==UiAction::Proceed && c.deal==1);
        update(0,.5);button(GAMEPAD_BUTTON_LEFT_FACE_UP);
        c=button(GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        CHECK(c.action==UiAction::Restart && c.deal==0);
        update(0,.5);button(GAMEPAD_BUTTON_LEFT_FACE_DOWN);
        c=button(GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        CHECK(c.action==UiAction::Proceed && c.deal==1);
        input::pad=false;
        update(KEY_UP,.5);update(KEY_UP);c=update(KEY_ENTER);
        CHECK(c.action==UiAction::Proceed && c.deal==0);
        state.depth=8;
        CHECK(buildRows(canvas,View::Victory,f).find(Item::Assault)==3);
        state.siege=true;state.depth=9;state.grid.relays=0;
        const auto completed=buildRows(canvas,View::Victory,f);
        CHECK(completed.find(Item::Assault)<0 && completed.find(Item::Menu)==0 && completed.find(Item::Proceed)==1);
        CHECK(std::string_view(completed.list[1].caption)=="CONTINUE");
        for(int role=0;role<4;++role) {
            f.multiplayer=role!=0;f.host=role==1;f.dedicated=role==2;
            state.phase=RunPhase::Combat;update();state.phase=RunPhase::Victory;update();
            if(f.dedicated) {
                CHECK(update(KEY_ENTER,.35).action==UiAction::None);
                update(0,.25);
            }else update(0,.6);
            const auto menu=buildRows(canvas,View::Victory,f);
            const int exit=menu.find(Item::Menu),next=menu.find(Item::Proceed);
            CHECK(exit==(role==1 || role==2?1:0));
            CHECK(std::string_view(menu.list[exit].caption)==(f.host?"END PARTY":"WALK OUT"));
            CHECK(menu.find(Item::Assault)<0 && menu.find(Item::Retry)<0);
            if(role==3)CHECK(next<0 && menu.nav==1);
            else {
                CHECK(next==(role==0?1:0) && menu.nav==2);
                c=assault(menu.list[next].r);
                CHECK(c.action==UiAction::Proceed && c.deal==0);
                update(0,.6);
            }
            CHECK(assault(menu.list[exit].r).action==UiAction::Title);
        }
        f.multiplayer=f.host=f.dedicated=false;
        state.siege=false;state.depth=7;
        CHECK(buildRows(canvas,View::Victory,f).find(Item::Assault)<0);
        state.depth=4;
        state.grid.relays=1;
        CHECK(buildRows(canvas,View::Victory,f).find(Item::Proceed)==0);
        CHECK(buildRows(canvas,View::Victory,f).find(Item::Assault)<0);
        state.grid=oldGrid;state.depth=oldDepth;state.room=oldRoom;
        state.phase=RunPhase::Combat;
        f.dedicated=false;f.localSlot=-1;
        ui.startPlay();update(0,.7);
        f.localSlot=0;f.multiplayer=false;
        // A held finishing blow must not select a reward on the transition.
        state.phase=RunPhase::Choice; p.choosing=true; p.choices={Boon::Teeth,Boon::BloodRoot,Boon::HighVoltage};
        CHECK(click(800,495).action==UiAction::None);
        CHECK(update(KEY_TWO,.18).action==UiAction::None);
        c=update(KEY_TWO,.13);CHECK(c.action==UiAction::Choose && c.choice==1);
        CHECK(click(460,590).action==UiAction::None);
        c=update(KEY_KP_3,.44); CHECK(c.action==UiAction::Choose && c.choice==2);
        update(0,.5);
        c=click(468,494); CHECK(c.action==UiAction::Choose && c.choice==0);
        update(KEY_R,.5);CHECK(update(KEY_THREE).action==UiAction::None);
        c=update(KEY_ENTER);CHECK(c.action==UiAction::Choose && c.choice==5);
        c=click(362,395);CHECK(c.action==UiAction::None);
        update(0,.4);c=click(362,395);CHECK(c.choice==3);
        update(KEY_R,.4);c=update(KEY_ONE);CHECK(c.choice==0);
        for(int risk=0;risk<contractCount;++risk){
            CHECK(!std::string_view(imprint::compactRiskText(risk)).empty());
            p.risk=risk;update(KEY_R,.4);c=update(KEY_TWO);CHECK(c.choice==1);
        }
        p.risk=-1;
        {
            auto sample=p;
            sample.diver=Diver::Sable;sample.alternate=true;
            CHECK(imprint::installedEffect(Boon::Aftershock,sample)=="22% Shockwave damage");
            sample.alternate=false;
            CHECK(imprint::installedEffect(Boon::Aftershock,sample)=="22% Shockwave damage");
            sample.risk=2;
            CHECK(imprint::installedEffect(Boon::Reclaim,sample)=="+0.5 Life per kill");
            sample.diver=Diver::Rook;
            CHECK(imprint::installedEffect(Boon::Longwave,sample).find("17.5 cm slam")!=std::string::npos);
            CHECK(imprint::installedEffect(Boon::Adrenaline,sample).find("+6% attack")!=std::string::npos);
        }
        {
            auto capped=p;
            capped.boons=(1u<<imprintCapacity)-1;
            CHECK(imprint::installedCount(capped).ends_with("30 / 30"));
            CHECK(imprint::redrawTip(capped,false)=="ONCE PER DISTRICT");
            CHECK(imprint::redrawTip(capped,true)=="DEALING NEW HAND");
            capped.redrawn=true;
            CHECK(imprint::redrawTip(capped,false)=="NEXT DISTRICT");
            for(int i=0;i<boonCount;++i) {
                const auto b=Boon(i);
                for(int rank=1;rank<=boonCap(b);++rank) {
                    capped.bonusRanks[i]=std::uint8_t(rank-1);
                    const auto amount=imprint::amountFor(b,capped,rank);
                    CHECK(!amount.empty() && imprint::installedEffect(b,capped).starts_with(amount));
                }
                CHECK(boonMaxed(capped,b));
            }
            CHECK(boonTotal(capped)==totalBoonRanks);
        }
        // Redrawing disarms Redline. A delayed host update must not let
        // another click install an unseen card, even after pausing.
        update(KEY_R,.4);
        c=update(KEY_F);CHECK(c.action==UiAction::Choose && c.choice==redrawChoice);
        CHECK(click(800,495).action==UiAction::None);
        CHECK(update(KEY_F,.5).action==UiAction::None);
        CHECK(update(KEY_THREE,.6).action==UiAction::None);
        update(KEY_ESCAPE);CHECK(ui.screen==UiScreen::Pause);
        update(KEY_ESCAPE);CHECK(ui.screen==UiScreen::Playing);
        update(0,.6);CHECK(click(468,494).action==UiAction::None);
        p.redrawn=true;p.choices={Boon::Aftershock,Boon::Reclaim,Boon::GhostBlade};
        CHECK(click(800,495).action==UiAction::None);
        CHECK(update(KEY_F,.3).action==UiAction::None);
        const auto redraw=HandLayout(canvas).redraw();
        const auto at=canvas.xy(redraw.x+redraw.width*.5f,redraw.y+redraw.height*.5f);
        CHECK(click(at.x,at.y).action==UiAction::None);
        c=update(KEY_TWO);CHECK(c.action==UiAction::Choose && c.choice==1);
        // Changing an offer in place invalidates an armed risk even if
        // the new cards arrive without a local request.
        update(KEY_R,.4);
        p.choices={Boon::HeatSink,Boon::Carapace,Boon::Counterpulse};
        CHECK(update(KEY_ENTER).action==UiAction::None);
        c=update(KEY_THREE,.3);CHECK(c.action==UiAction::Choose && c.choice==2);
        p.redrawn=false;
        update();update(0,.4);
        c=click(at.x,at.y);CHECK(c.action==UiAction::Choose && c.choice==redrawChoice);
        p.redrawn=true;
        CHECK(update(KEY_ENTER).action==UiAction::None);
        c=update(KEY_ONE,.4);CHECK(c.action==UiAction::Choose && c.choice==0);
        p.redrawn=false;
        for(int i=0;i<boonCount;++i) CHECK(!imprint::amountFor(Boon(i),p,1).empty());
        state.phase=RunPhase::Travel; p.choosing=false;
        input::mouseDown=true;update();CHECK(ui.capturesInput(f));
        update();CHECK(!ui.capturesInput(f));
        state.phase=RunPhase::Victory;
        CHECK(update(KEY_ENTER).action==UiAction::None);CHECK(update(KEY_ENTER,.5).action==UiAction::Proceed);
        update(KEY_DOWN,.55);CHECK(update(KEY_ENTER).action==UiAction::Restart);
        state.phase=RunPhase::Defeat;
        CHECK(update(KEY_ENTER).action==UiAction::None);CHECK(update(KEY_ENTER,.5).action==UiAction::Restart);
        state.phase=RunPhase::Combat;
        ui.toTitle();
        constexpr int A=GAMEPAD_BUTTON_RIGHT_FACE_DOWN,B=GAMEPAD_BUTTON_RIGHT_FACE_RIGHT,
          X=GAMEPAD_BUTTON_RIGHT_FACE_LEFT,Y=GAMEPAD_BUTTON_RIGHT_FACE_UP,
          Up=GAMEPAD_BUTTON_LEFT_FACE_UP,Down=GAMEPAD_BUTTON_LEFT_FACE_DOWN,
          Left=GAMEPAD_BUTTON_LEFT_FACE_LEFT,Right=GAMEPAD_BUTTON_LEFT_FACE_RIGHT,
          Start=GAMEPAD_BUTTON_MIDDLE_RIGHT;
        CHECK(button(X).action==UiAction::Mute);
        CHECK(button(Y).action==UiAction::Fullscreen);
        button(Down);update();button(Down);update();
        button(A);CHECK(ui.screen==UiScreen::Gallery);
        button(A);CHECK(ui.screen==UiScreen::Join);
        if(internetAvailable()) {button(Down);button(A);}
        button(A);button(A);button(Right);button(A);button(Down);button(A);
        button(Y);update();
        CHECK(ui.diver()==Diver::Sable);
        c=click(250,600);CHECK(c.action==UiAction::Join && c.address=="12B");
        button(B);CHECK(ui.screen==UiScreen::Gallery);
        button(B);CHECK(ui.screen==UiScreen::Title);
        button(Up);update();button(Up);update();
        button(A);CHECK(ui.screen==UiScreen::Gallery);
        c=button(A);CHECK(c.action==UiAction::Solo && c.seed==50401u);
        ui.startPlay();button(B);CHECK(ui.screen==UiScreen::Playing);
        button(Start);CHECK(ui.screen==UiScreen::Pause);
        button(B);CHECK(ui.screen==UiScreen::Playing);
        update();state.phase=RunPhase::Choice; p.choosing=true;
        update(); update(0,.4);button(Left);update();
        c=button(A); CHECK(c.action==UiAction::Choose && c.choice==2);
        update(0,.4);button(Y);
        c=button(X); CHECK(c.action==UiAction::Choose && c.choice==redrawChoice);
        update(0,.5);CHECK(button(A).action==UiAction::None);
        p.redrawn=true;p.choices={Boon::Teeth,Boon::BloodRoot,Boon::HighVoltage};
        CHECK(button(A).action==UiAction::None);
        update(0,.3);CHECK(button(X).action==UiAction::None);
        c=button(A);CHECK(c.action==UiAction::Choose && c.choice==0);
        state.phase=RunPhase::Combat; p.choosing=false;update();
        input::buttons.insert(GAMEPAD_BUTTON_MIDDLE_LEFT);
        update();
        // Form and editor boundaries, unsanitized pasted text, invalid seeds.
        SessionForm form;
        Editor editor;editor.start(Item::Address,form,false);
        input::clipboard="example.com:2999";CHECK(!editor.paste() && editor.draft.empty());
        input::clipboard=" "+std::string(253,'x')+"  ";CHECK(editor.paste() && editor.draft.size()==253);
        editor.finish(form,true);form.joinKey="FOUR";
        UiCommand dispatch;
        CHECK(!form.submit(Item::Connect,dispatch).empty() && dispatch.action==UiAction::None);
        form.address="192.168.1.22";
        CHECK(form.submit(Item::Connect,dispatch).empty() && dispatch.action==UiAction::Join);
        form.port="0";dispatch={};
        CHECK(!form.submit(Item::Connect,dispatch).empty() && dispatch.action==UiAction::None);
        form.port=""; form.seed="0";dispatch={};
        CHECK(form.submit(Item::Create,dispatch).empty() && dispatch.port==42963 && dispatch.seed==0u);
        form.seed="4294967296";dispatch={};
        CHECK(!form.submit(Item::Create,dispatch).empty() && dispatch.action==UiAction::None);
        CHECK(validAddress("192.168.1.34") && validAddress("localhost") && !validAddress("a..b") && !validAddress("."));
        CHECK(!validAddress("host/name") && !validAddress("bad host") && !validAddress("host:4212"));
        CHECK(form.fillInvite("Motherland sample.example.test:65535 abc-def"));
        for(const char* bad:{"", "VESP-ERS", "host:42 KEY1", "Motherland :1234 ABCD",
            "Motherland a..b:1234 ABCD", "Motherland host:abc ABCD", "Motherland host:33z ABCD",
            "Motherland host:65536 ABCD", "Motherland host:00000 ABCD", "Motherland host:3333 ABC",
            "Motherland host:3211 ABCDEFGHIJKLMNOPQRSTUVWXY", "Motherland host:3211 ABCD other",
            "Motherland host:3211 AB/C", "Motherland https://example.org:42963 ABCD",
            "Motherland bad host:42963 ABCD", "Motherland host:42963\nABCDF"}) {
            CHECK(!form.fillInvite(bad));
            CHECK(form.address=="sample.example.test" && form.port=="65535" && form.joinKey=="ABC-DEF");
        }
        input::clipboard=std::string(513,'A');
        CHECK(readClipboard().empty());
        CHECK(form.fillInvite("Motherland 198.51.100.50:1 ABCDEFGHIJKLMNOPQRSTUVWX"));
        CHECK(form.port=="1" && form.joinKey.size()==24);
        f.localSlot=-1;f.multiplayer=true;f.snapshotAge=1;
        CHECK(!waitingForHost(f));
    }

    #include "deal_ui_tests.inl"
    #include "invite_ui.inl"
    std::cout << checks << " assertions passed\n";
}
