// Exercise both build configurations with the UI's simulated input and clipboard.
{
    Ui ui;
    State state{};
    Map map{};
    state.players[0].active=true;
    UiFrame f{state,map};
    Art art("");
    input::width=1600;input::height=900;
    input::pressed.clear();input::down.clear();input::taps.clear();input::buttons.clear();
    input::mouse=input::mouseDown=input::pad=false;input::delta={};input::chars.clear();
    input::axisX=input::axisY=input::axisRT=0;
    const Canvas canvas(art);
    auto frame=[&](int key=0,double dt=.017) {
        if(key) input::pressed.insert(key);
        input::time+=dt;
        auto result=ui.update(f);
        input::pressed.clear();input::down.clear();input::taps.clear();
        input::mouse=input::pad=false;input::delta={};input::chars.clear();
        return result;
    };
    auto clickRow=[&](const Rows& rows,Item id) {
        const int index=rows.find(id);
        CHECK(index>=0);
        const auto r=rows.list[index].r;
        input::mouse=true;input::delta={1,0};
        input::pos=canvas.xy(r.x+r.width/2,r.y+r.height/2);
        return frame();
    };
    auto confirm=[&] {
        input::pad=true;input::taps.insert(GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        return frame();
    };
    auto paste=[&](const std::string& text,int modifier=KEY_LEFT_CONTROL) {
        input::clipboard=text;input::down.insert(modifier);
        return frame(KEY_V);
    };

    const auto invite="Motherland ML1-"+std::string(76,'A');
    const auto other="Motherland ML1-a_9-"+std::string(72,'b');
    const auto host=buildRows(canvas,View::Host,f);
    const auto guest=buildRows(canvas,View::Join,f);
    CHECK((host.find(Item::HostPort)<0)==internetAvailable());
    CHECK((guest.find(Item::Address)<0)==internetAvailable());
    CHECK((host.find(Item::Manual)>=0)==internetAvailable());
    CHECK((guest.find(Item::Manual)>=0)==internetAvailable());
    CHECK(internetNote("Unexpected "+invite,"Hidden")=="Hidden");
    CHECK(internetNote(other.substr(InternetPrefix.size()),"Hidden")=="Hidden");
    CHECK(internetNote("No reply. Check the UDP port.","Unavailable")=="Unavailable");
    CHECK(internetNote("Connecting to host...","Hidden")=="Connecting to host...");

    ui.setDiver(Diver::Sable);
    ui.screen=UiScreen::Join;
    for(const auto& invalid:{invite.substr(0,invite.size()-1),invite+"A",invite+"\n"+other,
                             invite.substr(0,invite.size()-1)+"+",std::string("motherland")+invite.substr(10)}) {
        auto rejected=paste(invalid);
        CHECK(rejected.action==UiAction::None && !rejected.internet && rejected.internetInvite.empty());
    }
    auto cmd=paste("  "+other+"\r\n");
    if(!internetAvailable()) {
        CHECK(cmd.action==UiAction::None && cmd.internetInvite.empty());
        CHECK(host.find(Item::Create)==2 && guest.find(Item::Address)==0);
    } else {
        CHECK(cmd.action==UiAction::Join && cmd.internet && cmd.internetInvite==other);
        CHECK(cmd.diver==Diver::Sable && cmd.address.empty() && cmd.key.empty());
        CHECK(host.find(Item::Create)==0 && host.find(Item::HostKey)<0);
        CHECK(guest.find(Item::PasteInvite)==0 && guest.find(Item::JoinKey)<0 && guest.find(Item::Port)<0);
        CHECK(guest.list[0].inviteButton && guest.list[0].r.width>=500);

        // The connection can fail between frames. Retry uses the original
        // invite, even after a bad replacement paste or a clipboard change.
        ui.startPlay();f.internet=f.multiplayer=true;f.localSlot=-1;
        CHECK(viewOf(ui.screen,f)==View::Connecting && ui.capturesInput(f));
        CHECK(frame().action==UiAction::None);
        ui.toTitle();f.internet=f.multiplayer=false;f.localSlot=0;
        ui.screen=UiScreen::Join;ui.notify("No reply from the host.");
        CHECK(frame(KEY_ENTER).action==UiAction::None);
        CHECK(paste("wrong").action==UiAction::None);
        cmd=frame(KEY_ENTER,.4);
        CHECK(cmd.action==UiAction::Join && cmd.internet && cmd.internetInvite==other && cmd.diver==Diver::Sable);
        input::clipboard=invite;
        cmd=clickRow(buildRows(canvas,View::Join,f,true),Item::PasteInvite);
        CHECK(cmd.action==UiAction::Join && cmd.internetInvite==invite);
        frame(KEY_ESCAPE);CHECK(ui.screen==UiScreen::Gallery);
        cmd=paste(other,KEY_LEFT_SUPER);
        CHECK(cmd.action==UiAction::Join && cmd.internetInvite==other && cmd.diver==Diver::Sable);
        cmd=confirm();
        CHECK(cmd.action==UiAction::Join && cmd.internetInvite==other);
    }

    // A direct invite always opens the manual form for review. It must also
    // replace an internet retry, without inheriting any of its secret.
    CHECK(paste("Motherland local.example:49999 LAN-ONLY").action==UiAction::None);
    cmd=frame(KEY_ENTER);
    CHECK(cmd.action==UiAction::Join && !cmd.internet && cmd.internetInvite.empty());
    CHECK(cmd.address=="local.example" && cmd.port==49999 && cmd.key=="LAN-ONLY");
    ui.startPlay();ui.toTitle();ui.screen=UiScreen::Join;ui.notify("Timed out.");
    cmd=frame(KEY_ENTER,.4);
    CHECK(cmd.action==UiAction::Join && !cmd.internet && cmd.address=="local.example");
    if(internetAvailable()) {
        const auto direct=buildRows(canvas,View::Join,f,false,Item::Join,true);
        clickRow(direct,Item::Address);
        cmd=paste(invite);
        CHECK(cmd.action==UiAction::Join && cmd.internetInvite==invite && cmd.address.empty() && cmd.key.empty());
        ui.toTitle();frame();ui.screen=UiScreen::Join;
        input::clipboard=other;
        cmd=clickRow(guest,Item::PasteInvite);
        CHECK(cmd.action==UiAction::Join && cmd.internet && cmd.internetInvite==other);

        // Saved manual settings, including an invalid port, do not belong to
        // a new internet host. No secret is generated or typed by the UI.
        ui.toTitle();ui.screen=UiScreen::Host;
        clickRow(host,Item::Manual);
        const auto custom=buildRows(canvas,View::Host,f,false,Item::Host,true);
        clickRow(custom,Item::HostPort);input::chars="65536";frame();
        clickRow(custom,Item::HostKey);input::chars="CUSTOM";frame();
        CHECK(clickRow(custom,Item::Create).action==UiAction::None);
        clickRow(custom,Item::Internet);
        cmd=confirm();
        CHECK(cmd.action==UiAction::Host && cmd.internet && cmd.key.empty() && cmd.internetInvite.empty());
        CHECK(cmd.diver==Diver::Sable && cmd.port==42963);

        // A stale local key must never be copied while internet is starting
        // or after a failure, even if the previous invite is still present.
        f.host=f.multiplayer=f.internet=true;
        f.invite="LAN-ONLY";f.localAddress="192.0.2.15";f.internetStatus="Starting...";
        ui.startPlay();ui.screen=UiScreen::Pause;
        input::clipboard="unchanged";
        const auto preparing=buildRows(canvas,View::Pause,f);
        CHECK(preparing.find(Item::Preparing)==0 && preparing.find(Item::Copy)<0);
        CHECK(!hasAddress(f) && invitation(f).empty());
        CHECK(confirm().action==UiAction::None && input::clipboard=="unchanged");
        f.internetInvite="incomplete";
        CHECK(frame(KEY_ENTER).action==UiAction::None && input::clipboard=="unchanged");
        f.internetInvite=invite;
        const auto ready=buildRows(canvas,View::Pause,f);
        CHECK(ready.find(Item::Copy)==0 && ready.find(Item::Resume)==preparing.find(Item::Resume));
        CHECK(ready.list[0].inviteButton && ready.list[0].r.width>=500);
        for(const auto& rows:{host,guest,preparing,ready,buildRows(canvas,View::Join,f,true)}) {
            for(int i=0;i<rows.nav;++i) {
                const auto r=rows.list[i].r;
                CHECK(r.x>=0 && r.y>=0 && r.x+r.width<=canvas.w && r.y+r.height<=canvas.h);
                CHECK(rows.hit({r.x+r.width/2,r.y+r.height/2})==i);
                if(i) CHECK(rows.list[i-1].r.y+rows.list[i-1].r.height<=r.y);
            }
        }
        CHECK(ready.find(Item::RetryInternet)<0 && invitation(f)==invite);
        CHECK(confirm().action==UiAction::None && input::clipboard==invite);
        f.internetFailed=true;
        input::clipboard="unchanged";
        const auto failed=buildRows(canvas,View::Pause,f);
        CHECK(failed.find(Item::Copy)<0 && failed.find(Item::RetryInternet)==0 && invitation(f).empty());
        CHECK(frame().action==UiAction::None && input::clipboard=="unchanged");
        CHECK(confirm().action==UiAction::RetryInternet && input::clipboard=="unchanged");
        // A synchronous restart failure leaves the bridge inactive. The
        // loopback host still exists and must never offer its local key.
        f.internet=false;
        CHECK(!hasAddress(f) && invitation(f).empty());
        CHECK(buildRows(canvas,View::Pause,f).find(Item::RetryInternet)==0);
        state.players[1].active=true;
        CHECK(buildRows(canvas,View::Pause,f).find(Item::RetryInternet)<0);
        CHECK(confirm().action==UiAction::None && input::clipboard=="unchanged");
        state.bots=2;
        CHECK(confirm().action==UiAction::RetryInternet && input::clipboard=="unchanged");
        state.bots=0;state.players[1].active=false;
        f.internet=true;
        f.internetFailed=false;f.internetInvite={};
        frame(KEY_DOWN);f.internetInvite=other;
        CHECK(confirm().action==UiAction::None && ui.screen==UiScreen::Playing && input::clipboard=="unchanged");
        frame(KEY_ESCAPE);
        CHECK(clickRow(ready,Item::Copy).action==UiAction::None && input::clipboard==other);
        f.host=false;
        CHECK(buildRows(canvas,View::Pause,f).find(Item::Copy)<0 && invitation(f).empty());
        f.internetFailed=true;
        CHECK(buildRows(canvas,View::Pause,f).find(Item::RetryInternet)<0);
        f.host=f.dedicated=true;
        CHECK(buildRows(canvas,View::Pause,f).find(Item::RetryInternet)<0);
    }
}
