// One shared focus order. Read the live enemy by ID on every snapshot so
// the mark cannot stick to a recycled seat, an enemy array index or a corpse.
namespace focusUi {
bool available(const UiFrame& f) {
    const auto* p=player(f);
    const auto& s=f.world;
    return s.phase==RunPhase::Combat && s.tick && s.remaining>0 && !waitingForHost(f) &&
           p && p->active && p->hp>0 && p->action!=Action::Down && !aiSeat(s,f.localSlot) &&
           roster(s)>1;
}
const Enemy* target(const State& s) {
    const auto& order=s.focusOrder;
    const int owner=int(order.owner)-1;
    if(!order.target || !order.ticks || order.ticks>focusTicks || unsigned(owner)>=MaxPlayers ||
       !s.players[owner].active || s.players[owner].hp<=0 || s.players[owner].action==Action::Down ||
       aiSeat(s,owner))return nullptr;
    for(int i=0;i<s.enemyCount;++i) {
        const auto& e=s.enemies[i];
        if(e.id==order.target && e.hp>0 && e.action!=EnemyAction::Dead)return &e;
    }
    return nullptr;
}
int tenths(const FocusOrder& call) { return (int(call.ticks)+5)/6; }
Rectangle row(float width,int crew) {
    // One gap below the last occupied seat, even on a sparse server.
    return {width-316,117+partyRow*(crew-1),276,34};
}
Rectangle brackets(Vector2 name,float feetY,float radius,const FocusOrder& call,bool motion) {
    // Ease inward over the first quarter-second. Leave the name, rail
    // charges, operator glyph and health strip above the open frame.
    const float t=motion?fraction(float(call.ticks)-focusTicks+15,15):0.f;
    const float kick=12*t*t;
    const float half=std::clamp(radius+5,32.f,105.f)+kick;
    const float h=std::clamp(feetY-name.y-7,40.f,164.f);
    return {name.x-half,name.y+12+std::max(0.f,(feetY-name.y-7-h)*.5f),2*half,h+kick};
}
bool clear(Rectangle r,float w,float h,bool centerBusy) {
    if(r.x<18 || r.x+r.width>w-18 || r.y<89 || r.y+r.height>h-190)return false;
    if((r.x<478 && r.y<254) || (r.x+r.width>w-366 && r.y<246))return false;
    return !centerBusy || r.y>=172 || r.x+r.width<w*.5f-315 || r.x>w*.5f+315;
}
void corners(const Canvas& c,Rectangle r,float arm,float stroke,Color a,Color b) {
    for(int i=0;i<4;++i) {
        const bool right=i&1,bottom=i&2;
        const float x=r.x+(right?r.width:0),y=r.y+(bottom?r.height:0);
        const auto tone=right==bottom?a:b;
        for(float edge:{2.f,0.f}) {
            const auto paint=edge>0?tint(ink,.95f):tone;
            c.box(x-(right?arm:0)-edge,y-(bottom?stroke:0)-edge,arm+edge*2,stroke+edge*2,paint);
            c.box(x-(right?stroke:0)-edge,y-(bottom?arm:0)-edge,stroke+edge*2,arm+edge*2,paint);
        }
    }
}
// An off-screen target borrows the small reticle in the roster instead
// of adding another arrow to the lanes used by crew, radio and street jobs.
void panel(const Canvas& c,const UiFrame& f,bool pad,bool active,Vector2 bearing) {
    const auto& s=f.world;
    const auto r=row(c.w,roster(s));
    const float x=r.x,y=r.y+r.height*.5f;
    c.shard(x,r.y,r.width,r.height,8,tint(ink,active?.93f:.68f));
    const float cx=x+57;
    c.key(pad?"L3":"G",x+20,y,active?ivory:amber);
    corners(c,{cx-12,y-10,24,20},7,2.6f,active?amber:silver,active?ivory:silver);
    if(!active) {
        c.tag("FOCUS TARGET",x+84,y,20,silver,.8f,0,174);
        return;
    }
    const float d=std::hypot(bearing.x,bearing.y);
    if(d>0) {
        const float u=bearing.x/d,v=bearing.y/d;
        for(float sign:{-1.f,1.f})
            c.line(cx+6*u,y+6*v,cx-4*u-sign*5*v,y-4*v+sign*5*u,3,amber);
    }
    const auto& order=s.focusOrder;
    c.tag("MARK BY",x+82,y,19,ivory,.4f,0,84);
    c.tag(format("P%d",int(order.owner)),x+174,y,20,diverMark(f.localSlot,order.owner-1),.5f,0,28);
    c.tag(format("%.1fs",tenths(order)*.1),x+264,y,21,amber,.3f,1,63);
    c.box(x+82,y+14,180,3,tint(silver,.23f));
    c.box(x+82,y+14,180*fraction(order.ticks,focusTicks),3,amber);
}
template<class Project>
Rectangle draw(const Canvas& c,const UiFrame& f,bool pad,Project project) {
    const auto& s=f.world;
    const Enemy* e=target(s);
    if(!e) {
        panel(c,f,pad,false,{});
        return {};
    }
    const auto name=project(e->pos,healthBarY(e->kind));
    const auto feet=project(e->pos,0.f);
    auto r=brackets(name,feet.y,e->radius*c.h/f.camera.fovy,s.focusOrder,f.motion);
    if(!clear(r,c.w,c.h,overdriveUi::centerBusy(s) || bossFight(s))) {
        panel(c,f,pad,true,{name.x-c.w*.5f,(name.y+feet.y)*.5f-c.mid});
        return {};
    }
    panel(c,f,pad,true,{});
    corners(c,r,16,4,amber,ivory);
    // Keep ally plates out of the sight, including the operator's badge.
    const float above=s.call.marks(e->id)?57.f:17.f;
    return {r.x-5,r.y-above,r.width+10,r.height+above+5};
}
} // namespace focusUi
