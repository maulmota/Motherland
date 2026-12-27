#include "ui.hpp"
#include <set>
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
float axisX{},axisY{};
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
float axis(int,int a) {return a==GAMEPAD_AXIS_LEFT_X?axisX:a==GAMEPAD_AXIS_LEFT_Y?axisY:0;}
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
                   CheckCollisionRecs(bounds,{518,0,564,94})) return false;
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
        auto clear=[&] {
            input::pressed.clear();input::down.clear();input::taps.clear();input::buttons.clear();
            input::mouse=input::mouseDown=false; input::chars.clear(); input::delta={};
            input::axisX=input::axisY=0;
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
        auto type=[&](std::string t) {input::chars=std::move(t);return update();};
        auto button=[&](int buttonId) {
            input::pad=true;input::taps.insert(buttonId);
            return update();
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
            CHECK(Gallery::powerName(Diver::Vesper)=="Elemental power");
            CHECK(Gallery::powerName(Diver::Rook)=="Rupture");
            CHECK(Gallery::powerName(Diver::Sable)=="Lance");
            const auto modes=buildRows(Canvas(mask),View::Title,f);
            CHECK(modes.nav==4 && modes.find(Item::Seed)<0 && modes.find(Item::Launch)<0);
            update(KEY_D);update(KEY_T);update(KEY_FOUR);update(KEY_RIGHT_BRACKET);
            CHECK(ui.screen==UiScreen::Title && ui.diver()==Diver::Vesper && ui.difficulty()==Difficulty::Standard);
            CHECK(update(KEY_ENTER).action==UiAction::None && ui.screen==UiScreen::Gallery);
            // All hit regions scale with the artwork, including 4:3 and ultrawide.
            for(auto [width,height]:{std::pair{960,720},{1720,720},{1920,1080},{1600,900}}) {
                input::width=width;input::height=height;
                Canvas scaled(mask);
                GalleryLayout g(scaled);
                for(auto d:{Diver::Vesper,Diver::Rook,Diver::Sable}) {
                    auto preview=g.preview(d);
                    CHECK(preview.x>0 && preview.y>0 && preview.x+preview.width<scaled.w);
                    CHECK(preview.y+preview.height<g.seed().y);
                }
                const auto rows=buildRows(scaled,View::Gallery,f);
                CHECK(rows.nav==3 && rows.find(Item::Launch)==0 && rows.find(Item::Seed)==1);
                CHECK(buildRows(scaled,View::Gallery,f,false,Item::Join).find(Item::Seed)<0);
                for(int i=0;i<3;i++) {
                    auto r=g.diver(i);
                    for(int j=0;j<rows.n;j++) CHECK(!CheckCollisionRecs(r,rows.list[j].r));
                    auto m=scaled.xy(r.x+r.width*.5f,r.y+r.height*.5f);
                    auto action=click(m.x,m.y);
                    CHECK(action.action==UiAction::None && action.diver==static_cast<Diver>(i));
                }
                for(int i=0;i<4;i++) {
                    auto r=g.level(i);
                    auto m=scaled.xy(r.x+r.width*.5f,r.y+r.height*.5f);
                    CHECK(click(m.x,m.y).action==UiAction::None && ui.difficulty()==Difficulty(i));
                    CHECK(update(KEY_ENTER).difficulty==Difficulty(i));
                }
            }
            ui.setDiver(Diver::Vesper);
            ui.setDifficulty(Difficulty(255));CHECK(ui.difficulty()==Difficulty::Standard);
            for(int i=0;i<4;i++) {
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
        CHECK(update(KEY_DOWN).diver==Diver::Vesper);
        CHECK(update(KEY_W).diver==Diver::Sable);
        CHECK(update(KEY_UP).diver==Diver::Rook);
        CHECK(update(KEY_W).diver==Diver::Vesper);
        CHECK(update(KEY_ENTER).action==UiAction::Solo);
        update(KEY_TAB);update(KEY_ENTER);
        type("24018");update(KEY_ENTER);
        c=update(KEY_ENTER);
        CHECK(c.action==UiAction::Solo && c.seed==24018u && c.diver==Diver::Vesper);
        update(KEY_TAB);update(KEY_ENTER);update(KEY_BACKSPACE);update(KEY_ENTER);
        CHECK(!update(KEY_ENTER).seed);
        input::down.insert(KEY_LEFT_SHIFT);update(KEY_TAB);
        CHECK(update(KEY_ENTER).action==UiAction::None && ui.screen==UiScreen::Title);
        CHECK(update(KEY_ENTER).action==UiAction::None && ui.screen==UiScreen::Gallery);
        // Random worlds accept a theme filter, and the selector cycles both ways.
        for(int district=0;district<4;++district){
            update(KEY_RIGHT_BRACKET);
            c=update(KEY_ENTER);
            CHECK(!c.seed && c.theme==district);
        }
        update(KEY_RIGHT_BRACKET);CHECK(update(KEY_ENTER).theme==-1);
        click(445,790);CHECK(update(KEY_ENTER).theme==3);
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
        update(KEY_T);click(1305,751);update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(c.alternate && c.tune==3 && ui.presets()==18439);
        ui.setDiver(Diver::Rook);CHECK(!update(KEY_ENTER).tune);
        ui.setDiver(Diver::Sable);
        update(KEY_T);update(KEY_UP);update(KEY_E);update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(!c.alternate && c.tune==2);
        update(KEY_T);update(KEY_DOWN);update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(c.alternate && c.tune==3); // prior Ambush mix still saved
        ui.setPresets(7);
        click(1110,345);click(882,291); // select, then cross the other weapon on the way to Swap
        input::delta={1,2};input::pos={1079,608};update();
        click(887,274);click(805,754);update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(!c.alternate && c.tune==1);
        ui.setPresets(7);click(1110,345);click(1408,226);CHECK(ui.presets()==3);
        ui.setPresets(0);ui.setDiver(Diver::Vesper);f.career=nullptr;
        // Horizontal selection never hijacks Enter, vertical navigation or
        // the editable fields. The choice survives a trip through a run.
        CHECK(ui.diver()==Diver::Vesper);
        CHECK(update(KEY_RIGHT).action==UiAction::None && ui.diver()==Diver::Rook);
        c=update(KEY_ENTER);CHECK(c.action==UiAction::Solo && c.diver==Diver::Rook);
        update(KEY_D); CHECK(ui.diver()==Diver::Sable);
        update(KEY_D); CHECK(ui.diver()==Diver::Vesper);
        update(KEY_A); CHECK(ui.diver()==Diver::Sable);
        update(KEY_LEFT); CHECK(ui.diver()==Diver::Rook);
        CHECK(click(242,518).action==UiAction::None && ui.diver()==Diver::Sable);
        CHECK(click(258,270).action==UiAction::None && ui.diver()==Diver::Vesper);
        CHECK(click(258,520).action==UiAction::None && ui.diver()==Diver::Sable);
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
        CHECK(button(GAMEPAD_BUTTON_RIGHT_FACE_UP).difficulty==Difficulty::Story);
        CHECK(button(GAMEPAD_BUTTON_RIGHT_FACE_UP).difficulty==Difficulty::Standard);
        CHECK(button(GAMEPAD_BUTTON_RIGHT_TRIGGER_1).diver==Diver::Sable);
        CHECK(button(GAMEPAD_BUTTON_LEFT_TRIGGER_1).diver==Diver::Rook);
        CHECK(button(GAMEPAD_BUTTON_LEFT_FACE_LEFT).diver==Diver::Vesper);
        update();button(GAMEPAD_BUTTON_LEFT_FACE_DOWN);update();
        CHECK(ui.diver()==Diver::Vesper);
        button(GAMEPAD_BUTTON_RIGHT_FACE_DOWN); // edit seed
        button(GAMEPAD_BUTTON_RIGHT_FACE_DOWN); // 1
        button(GAMEPAD_BUTTON_RIGHT_FACE_UP); // finish, focus Start Run
        c=button(GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        CHECK(c.action==UiAction::Solo && c.seed==1u && c.difficulty==Difficulty::Standard);
        update();input::pad=false;
        CHECK(kit(Diver::Rook).weapon!=kit(Diver::Sable).weapon);
        CHECK(kit(Diver::Rook).cast!=kit(Diver::Vesper).cast);
        CHECK(*kit(Diver::Rook).resource && *kit(Diver::Sable).resource && !*kit(Diver::Vesper).resource);
        CHECK(update(KEY_M).action==UiAction::Mute);
        CHECK(update(KEY_F11).action==UiAction::Fullscreen);
        update(KEY_ESCAPE);CHECK(ui.screen==UiScreen::Title);
        CHECK(click(1155,845).action==UiAction::Mute);
        CHECK(click(1375,845).action==UiAction::Fullscreen);
        CHECK(click(295,443).action==UiAction::None && ui.screen==UiScreen::Gallery);
        CHECK(click(893,802).action==UiAction::None);
        type("24018");click(220,521);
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
        update(KEY_ESCAPE); CHECK(ui.screen==UiScreen::Pause && ui.capturesInput(f));
        update(KEY_ESCAPE); CHECK(ui.screen==UiScreen::Playing && ui.capturesInput(f));
        update(); CHECK(!ui.capturesInput(f));
        update(KEY_ESCAPE); CHECK(click(245,459).action==UiAction::Restart);
        CHECK(click(245,524).action==UiAction::Title);
        ui.toTitle();update(KEY_DOWN);
        CHECK(update(KEY_ENTER).action==UiAction::None && ui.screen==UiScreen::Gallery);
        update(KEY_RIGHT);update(KEY_FOUR);
        click(899,799);type("50401");update(KEY_ENTER);
        CHECK(update(KEY_ENTER).action==UiAction::None && ui.screen==UiScreen::Host);
        c=update(KEY_ENTER);CHECK(c.action==UiAction::Host && c.port==42963 && c.key.empty() && c.diver==Diver::Rook);
        click(297,401);type("65536");
        CHECK(click(190,601).action==UiAction::None);
        click(297,401);type("56699");
        click(299,480);input::pressed.insert(KEY_A);type("maC-a34");
        update(KEY_LEFT);update(KEY_RIGHT);CHECK(ui.diver()==Diver::Rook);
        input::pressed.insert(KEY_M);CHECK(type("m").action==UiAction::None);
        c=click(290,600);CHECK(c.action==UiAction::Host && c.port==56699 && c.key=="MAC-A34M" && c.seed==50401u);
        CHECK(c.difficulty==Difficulty::Cataclysm);
        update(KEY_ESCAPE);CHECK(ui.screen==UiScreen::Gallery);
        update(KEY_ESCAPE);CHECK(ui.screen==UiScreen::Title);
        click(260,579);CHECK(ui.screen==UiScreen::Gallery);
        CHECK(ui.diver()==Diver::Rook);
        update(KEY_ONE);CHECK(ui.difficulty()==Difficulty::Cataclysm);
        CHECK(click(268,528).action==UiAction::None && ui.diver()==Diver::Sable);
        update(KEY_ENTER);CHECK(ui.screen==UiScreen::Join);
        CHECK(click(290,600).action==UiAction::None);
        click(295,322);
        input::clipboard="   localhost  ";input::down.insert(KEY_LEFT_CONTROL);update(KEY_V);
        update(KEY_TAB);type("42963");update(KEY_TAB);
        type("2jh");update(KEY_ENTER);CHECK(update(KEY_ENTER).action==UiAction::None);
        click(295,480);type("2jhA-B77");
        update(KEY_ENTER);
        c=update(KEY_ENTER);CHECK(c.action==UiAction::Join && c.address=="localhost" && c.port==42963 && c.key=="2JHA-B77" && c.diver==Diver::Sable);
        click(290,323);type("abc.def.net");
        update(KEY_ESCAPE);CHECK(ui.screen==UiScreen::Join);
        c=click(290,600);CHECK(c.action==UiAction::Join && c.address=="localhost");
        f.multiplayer=true;f.host=true;f.invite="VESP-ERS";
        ui.startPlay();update(KEY_ESCAPE);CHECK(ui.screen==UiScreen::Pause);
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
        // Paste only fills fields. An explicit confirmation starts a join.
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
        click(297,405);type("45679");update(KEY_ENTER);update(KEY_ESCAPE);update(KEY_ESCAPE);
        click(260,579);update(KEY_ENTER);CHECK(ui.screen==UiScreen::Join);c=click(223,597);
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
                    f.serverClosed=false;
                }
            }
            f.multiplayer=true;
        }
        for(auto& diver:state.players) diver.active=false;
        p.active=true;state.tick=0;state.phase=RunPhase::Combat;
        f.dedicated=false;f.localSlot=-1;
        ui.startPlay();update();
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
        for(int i=0;i<boonCount;++i) CHECK(sigil(Boon(i))<Mark::Count);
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

    std::cout << checks << " assertions passed\n";
}
