// These marks repeat the shape and colour worn by each elite. Keep the
// lettering outside the play area except for the actual source and rail mark.
constexpr Color statusHue(Affix a){
    switch(a){
        case Affix::Snare:return {92,229,252,255};
        case Affix::Siphon:return {179,239,90,255};
        case Affix::Static:return {202,128,255,255};
        case Affix::Rupture:return {255,101,83,255};
        default:return ivory;
    }
}
void statusGlyph(const Canvas& c,Affix a,float x,float y,float radius,Color hue){
    const auto stroke=[&](float u,float v,float w,float z){
        c.line(x+radius*u,y+radius*v,x+radius*w,y+radius*z,std::max(2.f,radius*.29f),hue);
    };
    switch(a) {
    case Affix::Snare:
        stroke(-1,-.8f,-.32f,0);stroke(-.32f,0,-1,.8f);
        stroke(1,-.8f,.32f,0);stroke(.32f,0,1,.8f);break;
    case Affix::Siphon:
        stroke(0,-1,-.78f,.28f);stroke(-.78f,.28f,0,1);
        stroke(0,1,.78f,.28f);stroke(.78f,.28f,0,-1);
        c.diamond(x,y+.23f*radius,.43f*radius,hue);break;
    case Affix::Static:
        stroke(.54f,-1,-.65f,.05f);stroke(-.65f,.05f,.64f,-.05f);
        stroke(.64f,-.05f,-.54f,1);break;
    case Affix::Rupture:
        stroke(-1,.7f,-.38f,-.8f);stroke(-.34f,1,.37f,-1);stroke(.37f,.8f,1,-.7f);break;
    default:break;
    }
}
// Special objectives occupy the boss strip only in the outer sectors.
void drawBanditCall(const Canvas& c,const BanditCall& call){
    if(call.phase==CallPhase::Quiet)return;
    const bool live=call.phase==CallPhase::Calling;
    const bool jammed=call.phase==CallPhase::Jammed;
    const float x=c.w*.5f;
    const float wide=std::min(215.f,c.w*.19f);
    const Color glow=jammed?aqua:live && call.ticks>90?amber:orange;
    c.shard(x-wide,21,wide*2,live?75.f:55.f,12,tint(ink,.82f));
    c.icon(Mark::Host,x-wide+29,live?55.f:48.f,32,glow);
    if(live){
        c.tag("KILL THE OPERATOR",x-wide+56,44,22,glow,1,0,wide*2-140);
        c.tag(format("%.1fs",std::ceil(call.ticks/6.f)*.1f),x+wide-21,44,23,ivory,.5f,1,61);
        c.text(format("Stop %d reinforcements  /  +%d%% ultimate",call.strength,BanditCall::bonus),
               x-wide+56,72,21,ivory,.1f,0,false,wide*2-74);
        c.box(x-wide+12,93,wide*2-24,3,tint(silver,.2f));
        c.box(x-wide+12,93,(wide*2-24)*float(call.ticks)/BanditCall::duration,3,glow);
    }else{
        const auto message=jammed?format("JAMMED    +%d%% TEAM ULTIMATE",BanditCall::bonus):
            format("CALL SENT    +%d TO WAVE",call.strength);
        c.tag(message,x-wide+56,48,22,glow,.6f,0,wide*2-72);
    }
}
void drawCombatStatus(const Canvas& c,const UiFrame& f,bool survey) {
    const Player* self=player(f);
    if(!self || self->hp<=0 || survey)return;
    const Player& p=*self;
    const auto& s=f.world;
    if(s.phase==RunPhase::Combat && s.room<RoomCount-1)drawBanditCall(c,s.call);
    const bool guard=p.diver==Diver::Rook, marksman=p.diver==Diver::Sable;
    const Color tone=kit(p.diver).accent;
    const float base=c.h-167;
    const bool primed=!guard && !marksman && p.trait>=99.9f;
    const auto title=guard?"BASTION":marksman?"LOCK-ON":"CADENCE";
    c.tag(title,48,base,21,primed?ivory:tone,.8f,0,110);
    for(int i=0;i<4;++i){
        const float x=172.f+37*i;
        const float q=std::clamp((p.trait-25.f*i)/25.f,0.f,1.f);
        c.shard(x,base-5,34,10,5,tint(silver,.33f));
        if(q>0)c.shard(x,base-5,34*q,10,std::min(5.f,34*q),primed?ivory:tone);
        if(primed)c.box(x,base-6,33,2,tone);
    }
    if(!guard && p.tempo>0 && p.trait>0)
        c.box(172,base+9,145*std::min(1.f,p.tempo/(marksman?2.15f:2.25f)),2,tone);
    const std::string reading=guard ? (p.shield>0?format("+%.0f",std::ceil(p.shield)):
        p.tempo>0?format("%.1fs",p.tempo):"0") : primed?"READY":format("%d/4",int(p.trait/25.f+.5f));
    c.tag(reading,408,base,21,p.trait>0?ivory:silver,.5f,1,76);
    if(p.shield>0) {
        const float width=360.f*std::clamp(p.shield/p.maxHp,0.f,1.f);
        c.box(48,c.h-97,width,5,aqua);
        if(!guard)c.tag(format("+%.0f",std::ceil(p.shield)),422,c.h-82,20,aqua);
    }

    // Show each penalty's actual consequence while it is active. Slots close
    // up as they expire. Each underline counts down the final second.
    int n=0;
    constexpr const char* effects[]{"-30% MOVE","-10 ENERGY/S","HALF RECHARGE","+30% DMG IN"};
    for(unsigned i=0;i<p.afflictions.size();++i) {
        const float time=p.afflictions[i];
        if(time<=0)continue;
        const float x=45.f+216.f*(n%2), y=(p.risk<0?147.f:185.f)+42.f*(n/2);
        const Affix a=Affix(i+1);
        const Color hue=statusHue(a);
        c.fadeH(x-6,y-17,219,36,tint(ink,.90f),tint(ink,.46f));
        c.box(x-6,y-16,3,32,hue);
        statusGlyph(c,a,x+12,y,9,hue);
        c.tag(effects[i],x+29,y,19,hue,.1f,0,131);
        c.tag(format("%.1f",std::ceil(time*10.f)*.1f),x+202,y,19,ivory,0,1,37);
        c.box(x+28,y+13,171.f*std::min(1.f,time),1.8f,tint(hue,.84f));
        ++n;
    }
    if(s.phase!=RunPhase::Combat || f.camera.fovy<=0)return;
    // A fixed screen-space budget avoids painting the whole horde with labels.
    // Reject overlapping badges and retain the selected target's mark.
    std::array<Vector2,6> shown{};
    int used=0;
    for(int i=0;i<s.enemyCount;++i) {
        const Enemy& e=s.enemies[i];
        if(e.hp<=0)continue;
        const bool locked=marksman && p.focus && p.focus==e.id && p.trait>0;
        const Affix a=e.kind==EnemyKind::Hexer ? Affix::Static : e.affix;
        if(!locked && (a==Affix::None || e.kind!=EnemyKind::Elite))continue;
        const Vector2 pos=GetWorldToScreen({e.pos.x,healthBarY(e.kind),e.pos.z},f.camera);
        const float x=pos.x/c.s,y=pos.y/c.s;
        if(x<64 || x>c.w-64 || y<106 || y>c.h-120 || (x<458 && y<255) || (x>c.w-367 && y<151))continue;
        bool badge=a!=Affix::None && e.kind==EnemyKind::Elite && used<int(shown.size());
        for(int j=0;j<used && badge;++j)
            if(std::abs(x-shown[j].x)<120.f && std::abs(y-shown[j].y)<37.f)badge=false;
        if(badge) {
            const Color hue=statusHue(a);
            shown[used++]={x,y};
            c.shard(x-56,y-30,114,24,9,tint(ink,.89f));
            statusGlyph(c,a,x-42,y-18,7.7f,hue);
            c.tag(affixName(a),x-26,y-18,18,hue,.6f,0,76);
        }
        if(locked){
            const float yy=s.call.marks(e.id)?y-53:badge?y-43:y-13;
            for(int j=0;j<4;++j) {
                const float xx=x+(j-1.5f)*14;
                c.diamond(xx,yy,11,ink);
                c.diamond(xx,yy,7.2f,p.trait>25*j?violet:tint(silver,.37f));
            }
        }
    }
}
