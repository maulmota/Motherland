// Included by ui_tests.cpp so all inputs pass through real navigation, selection,
// redraw and command handling, including the release guard on a fresh hand.
{
    const int oldWidth=input::width,oldHeight=input::height;
    const auto oldPos=input::pos;
    const bool oldPad=input::pad;
    input::pressed.clear();input::down.clear();input::taps.clear();input::buttons.clear();
    input::mouse=input::mouseDown=false;input::pad=false;input::delta={};
    input::axisX=input::axisY=0;
    Ui ui;
    State state{};
    Map map{};
    state.phase=RunPhase::Choice;
    auto& p=state.players[0];
    p.active=p.choosing=true;
    p.choices={Boon::Teeth,Boon::BloodRoot,Boon::HighVoltage};
    UiFrame f{state,map};
    Art art("");
    auto frame=[&](int key=0,double dt=.4){
        input::time+=dt;
        if(key)input::pressed.insert(key);
        const auto out=ui.update(f);
        input::mouse=false;input::delta={};
        input::pressed.clear();input::taps.clear();
        return out;
    };
    auto point=[&](const Canvas& c,Rectangle r) {
        input::pos=c.xy(r.x+r.width*.5f,r.y+r.height*.5f);
        input::mouse=true;input::delta={1,0};
        return frame();
    };
    using dealUi::Offer;
    ui.startPlay();
    for(auto [w,h]:{std::pair{640,360},{960,540},{960,720},{1600,900},{2560,1080}}) {
        input::width=w;input::height=h;
        state.room=0;p.mutation=Mutation::None;p.redrawn=false;p.fused=false;
        const Canvas c(art);
        const auto strip=dealUi::strip(c);
        const auto redraw=imprint::redrawControl(c);
        const auto cards=buildRows(c,View::Choice,f);
        CHECK(strip.x>0 && strip.x+strip.width<c.w && redraw.y>0 && redraw.y+redraw.height<strip.y);
        for(int i=0;i<3;++i)CHECK(strip.y+strip.height<cards.list[i].r.y-11);
        for(int i=0;i<dealUi::count(Offer::Weapon);++i) {
            auto slot=dealUi::option(c,Offer::Weapon,i);
            CHECK(slot.x>=strip.x && slot.x+slot.width<=strip.x+strip.width);
            CHECK(slot.height*c.s>=25 && !CheckCollisionRecs(slot,imprint::control(c)));
            if(i>0)CHECK(!CheckCollisionRecs(slot,dealUi::option(c,Offer::Weapon,i-1)));
        }
        ++state.seed;
        CHECK(frame(KEY_Q).action==UiAction::None);
        auto cmd=frame(KEY_ONE);
        CHECK(cmd.action==UiAction::Choose && cmd.choice==0 && cmd.deal==0);
        CHECK(point(c,dealUi::option(c,Offer::Weapon,1)).action==UiAction::None);
        cmd=frame(KEY_TWO);
        CHECK(cmd.action==UiAction::Choose && cmd.choice==1 && cmd.deal==1);
        CHECK(frame(KEY_Q).action==UiAction::None);
        CHECK(frame(KEY_THREE).deal==0);
        CHECK(frame(KEY_E).action==UiAction::None && frame(KEY_THREE).deal==0);
        input::pad=true;
        input::taps.insert(GAMEPAD_BUTTON_RIGHT_TRIGGER_1);
        CHECK(frame().action==UiAction::None && frame(KEY_THREE).deal==0);
        input::taps.insert(GAMEPAD_BUTTON_LEFT_TRIGGER_1);
        CHECK(frame().action==UiAction::None);
        input::taps.insert(GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        cmd=frame();
        CHECK(cmd.action==UiAction::Choose && cmd.deal==1);
        input::pad=false;
        cmd=frame(KEY_F);
        CHECK(cmd.choice==redrawChoice && cmd.deal==0);
        CHECK(frame(KEY_Q).action==UiAction::None);
        p.redrawn=true;frame();
        CHECK(frame(KEY_R).action==UiAction::None);
        cmd=frame(KEY_ENTER);
        CHECK(cmd.action==UiAction::Choose && cmd.choice==3 && cmd.deal==1);
        CHECK(p.mutation==Mutation::None);
        p.mutation=Mutation::Scissor;state.room=1;frame();
        CHECK(frame(KEY_Q).action==UiAction::None);
        CHECK(frame(KEY_ONE).deal==0);
        state.room=3;p.scrap=4;p.reactor=0;frame();
        const auto market=dealUi::counter(c);
        const auto shift=tradeShift(f);
        const auto marketCards=buildRows(c,View::Choice,f);
        const auto prices=dealUi::strip(c,shift);
        const auto marketRedraw=imprint::redrawControl(c,shift),risk=imprint::control(c,shift);
        CHECK(shift>0 && market.x>0 && market.y>0 && market.y+market.height<c.h);
        CHECK(market.x+market.width<prices.x && prices.x+prices.width<c.w);
        CHECK(!CheckCollisionRecs(market,risk) && !CheckCollisionRecs(market,marketRedraw));
        CHECK(marketRedraw.y+marketRedraw.height<prices.y);
        for(int i=0;i<3;++i){
            const auto box=marketCards.list[i].r;
            CHECK(box.x>market.x+market.width && box.x+box.width<c.w && box.y-11>prices.y+prices.height);
            CHECK(box.y+box.height<risk.y);
        }
        for(int i=0;i<=maxDeal;++i) {
            const auto cell=dealUi::option(c,Offer::Market,i);
            CHECK(cell.x>market.x && cell.x+cell.width<market.x+market.width && cell.height*c.s>=30);
            CHECK(cell.y+cell.height<dealUi::cycleControl(c,Offer::Market).y);
            if(i)CHECK(cell.y>dealUi::option(c,Offer::Market,i-1).y+cell.height);
        }
        CHECK(frame(KEY_ENTER).deal==0);
        const auto prev=dealUi::cycleControl(c,Offer::Market,true);
        const auto next=dealUi::cycleControl(c,Offer::Market,false);
        CHECK(prev.x+prev.width<next.x && prev.y==next.y);
        auto gap=prev;
        gap.x+=gap.width;gap.width=4;
        CHECK(point(c,gap).action==UiAction::None);
        CHECK(frame(KEY_ONE).deal==0);
        // All three inputs wrap at Keep scrap and skip the locked Twin core.
        const auto cycle=[&](bool back,auto press) {
            constexpr int order[]{0,1,2,3,4,6,0};
            for(int step=1;step<=6;++step) {
                CHECK(press().action==UiAction::None);
                if(input::pad)input::taps.insert(GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
                cmd=input::pad?frame():point(c,marketCards.list[1].r);
                CHECK(cmd.action==UiAction::Choose && cmd.deal==order[back?6-step:step]);
                CHECK(p.scrap==4 && !p.pact && p.reactor==0);
            }
        };
        for(bool back:{true,false}){
            cycle(back,[&]{return frame(back?KEY_Q:KEY_E);});
            cycle(back,[&]{return point(c,back?prev:next);});
            input::pad=true;
            cycle(back,[&]{
                input::taps.insert(back?GAMEPAD_BUTTON_LEFT_TRIGGER_1:GAMEPAD_BUTTON_RIGHT_TRIGGER_1);
                return frame();
            });
            input::pad=false;
        }
        p.scrap=8;
        CHECK(point(c,dealUi::option(c,Offer::Market,5)).action==UiAction::None);
        CHECK(frame(KEY_TWO).deal==5);
        CHECK(frame(KEY_Q).action==UiAction::None);
        CHECK(frame(KEY_ONE).deal==4);
        input::pad=true;
        input::taps.insert(GAMEPAD_BUTTON_RIGHT_TRIGGER_1);
        CHECK(frame().action==UiAction::None);
        input::taps.insert(GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        CHECK(frame().deal==5);
        input::taps.insert(GAMEPAD_BUTTON_LEFT_TRIGGER_1);
        CHECK(frame().action==UiAction::None);
        input::taps.insert(GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        CHECK(frame().deal==4);
        input::pad=false;
        CHECK(point(c,dealUi::option(c,Offer::Market,6)).action==UiAction::None);
        CHECK(frame(KEY_ONE).deal==6);
        p.fused=true;
        CHECK(frame(KEY_ONE).deal==0);
        CHECK(dealUi::bothMods(p).find("Scissor Cut")!=std::string::npos);
        CHECK(dealUi::bothMods(p).find("Guillotine")!=std::string::npos);
        for(int i:{4,5,6}) {
            CHECK(point(c,dealUi::option(c,Offer::Market,i)).action==UiAction::None);
            CHECK(frame(KEY_ENTER).deal==0);
        }
        CHECK(point(c,prev).action==UiAction::None);
        CHECK(frame(KEY_ENTER).deal==3);
        CHECK(frame(KEY_E).action==UiAction::None);
        CHECK(frame(KEY_ENTER).deal==0);
        p.fused=false;
        p.reactor=3;
        CHECK(point(c,dealUi::option(c,Offer::Market,1)).action==UiAction::None);
        CHECK(frame(KEY_ENTER).deal==0);
        frame(KEY_E);CHECK(frame(KEY_ENTER).deal==2);
        p.scrap=1;CHECK(frame(KEY_ENTER).deal==0);
        CHECK(point(c,dealUi::option(c,Offer::Market,2)).action==UiAction::None);
        CHECK(frame(KEY_ENTER).deal==0);
        CHECK(point(c,dealUi::option(c,Offer::Market,3)).action==UiAction::None);
        CHECK(frame(KEY_ENTER).deal==3);
        CHECK(point(c,risk).action==UiAction::None);
        CHECK(frame(KEY_THREE).action==UiAction::None);
        cmd=frame(KEY_ENTER);
        CHECK(cmd.action==UiAction::Choose && cmd.choice==5 && cmd.deal==3);
        CHECK(frame(KEY_F).action==UiAction::None); // already redrawn
        p.redrawn=false;p.scrap=8;frame();
        CHECK(point(c,dealUi::option(c,Offer::Market,5)).action==UiAction::None);
        cmd=point(c,marketRedraw);
        CHECK(cmd.choice==redrawChoice && cmd.deal==0);
        p.redrawn=true;frame();
        CHECK(frame(KEY_ONE).deal==5);
        ++state.depth;frame();
        CHECK(frame(KEY_ENTER).deal==0);
        p.mutation=Mutation::None;
        CHECK(dealUi::offer(state,p)==Offer::Weapon);
    }
    input::width=oldWidth;input::height=oldHeight;input::pos=oldPos;input::pad=oldPad;
}
