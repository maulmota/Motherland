// Included in fx_detail. The two endpoints are ground contacts from the
// authority. Keep the cut there even if the next snapshot has no guardian.
namespace relay {
constexpr Palette Glass{
    pigment(0xeaffff),pigment(0x21f9f0),pigment(0x295cff),pigment(0xa2ccff)
};
constexpr float Flight=10.f*TickDt;

// The live end whips back toward the guardian. The short, split tails
// trail the moving contact, leaving empty space back to the broken socket.
P cable(Canvas& c,P socket,P target,float age,float gain,float hand) {
    const float u=sat(age/Flight);
    const float travel=u*(.65f+.35f*u);
    const P axis=unit(target-socket), side=unit(cross3(axis,c.view),c.right)*hand;
    // Match relays::tether at the handoff, including its asymmetric bow.
    const float span=mag(target-socket);
    const float bow=std::min(1.f,span*.32f);
    const auto path=[&](float f) {
        return between(socket,target,f)+Up*(bow*4.f*f*(1.f-f)*(.56f-.22f*f));
    };
    const P head=path(travel);
    // Run the pulse into the shield for four more ticks. Pulling the
    // filament and extinguishing the pulse on one frame reads as a blink.
    gain*=1.f-smooth((age-Flight)/(4.f*TickDt));
    if (gain<.005f) return head;
    const Mat hot=plasma(Glass.core,2.77f,gain), rim=plasma(Glass.rim,2.08f,gain);
    const Mat dim=plasma(Glass.wake,1.31f,gain*.76f), clear=plasma(Glass.wake,.72f,0);
    P prev=head;
    // A roaming boss can be well across the arena. Sample long conductors
    // finely enough to leave a gap over the local diver's silhouette.
    const int steps=std::clamp(int(span*2.f),10,30);
    for (int i=1;i<=steps && u<1.f;++i) {
        const float f=float(i)/float(steps);
        const P next=path(lerp(travel,1.f,f));
        const float width=.041f-.019f*f;
        c.streak(prev,next,.112f,dim,dim,1.f);
        c.strip(prev,next,width+.002f,width,rim,rim);
        prev=next;
    }
    const float recoil=out(age/.092f);
    for (float s:{-1.f,1.f}) {
        const P across=side*s;
        if (u<1.f) {
            const P stub=socket+across*(.18f+.34f*recoil)-axis*(.35f*recoil);
            const Mat end=plasma(Glass.rim,2.17f,gain*(1.f-smooth(u)));
            c.strip(stub,stub-axis*.41f-Up*(.74f*recoil),.055f,.018f,end,clear);
            c.streak(stub,stub+across*.49f+Up*(s*.31f),.065f,end,clear);
            c.strip(stub,stub+across*.14f+axis*.21f,.037f,.012f,end,clear);
        }
        const P torn=head+across*(.17f+.11f*recoil)-axis*.31f;
        c.strip(head,torn,.057f,.029f,hot,rim);
        c.streak(torn,torn-axis*(.39f+.53f*recoil)+across*.21f,.068f,rim,clear);
    }
    const P nose=head+axis*(.28f*(1.f-u)), tail=head-axis*.31f;
    c.glow.quad(nose,head+side*.134f,tail,head-side*.134f,hot,rim,hot,rim);
    c.halo(head,.46f,plasma(Glass.rim,1.89f,gain),.84f,8);
    return head;
}

// Each pane has a bright cut bevel, a translucent flank and a splinter
// peeling off its leading edge. Closing the collar precedes the shear.
void fracture(Canvas& c,P foot,P source,bool final,float age,float gain,float hand) {
    const float close=smooth((age-.083f)/.094f);
    if (close<=0.f) return;
    const int count=final?11:3;
    const float bearing=std::atan2(source.z-foot.z,source.x-foot.x);
    const Mat clear=plasma(Glass.wake,.76f,0);
    Random rnd{final?3719u:811u};
    for (int i=0;i<count;++i) {
        const float spin=hand*rnd.range(.13f,.57f);
        const float t=sat((age-Flight-rnd.range(0.f,.032f))/(final?.40f:.25f));
        const float peel=out(t), arc=4.f*t*(1.f-t);
        const float turn=final ? Tau*float(i)/float(count) : float(i-1)*.43f;
        const P d=radial(bearing+turn+spin*peel), side=cross3(d,Up)*hand;
        const float span=lerp(2.92f,1.86f,close)+rnd.range(1.09f,1.97f)*peel;
        const P joint=foot+d*span+Up*(2.09f+arc*rnd.range(.13f,1.38f)-.57f*t);
        const float size=(final?1.f:.76f)*(1.f-smooth((t-.43f)/.57f)*.78f);
        // The outer skin breaks along different fault lines. Each sliver
        // keeps rotating about its own bevel even as the whole shell unwinds.
        const float lean=rnd.range(-.27f,.24f);
        const float tilt=lean+peel*rnd.range(-.41f,1.12f);
        const P blade=unit(Up*(1.f-.79f*peel)+d*(.22f+.89f*peel)+side*tilt);
        const P across=unit(cross3(Up+d*.34f,c.view),c.right)*hand;
        const P tip=joint+blade*(rnd.range(.71f,1.77f)*size);
        const P heel=joint-blade*(rnd.range(.47f,.94f)*size);
        const P left=joint-across*(rnd.range(.28f,.55f)*size)+blade*(.35f*size);
        const P right=joint+across*(.29f*size)-blade*(.14f*size);
        const float cover=std::max({c.overlap(tip),c.overlap(joint),c.overlap(heel)});
        const float strength=gain*close*(i%3==1?.71f:1.f)*(1.f-.86f*cover);
        const Mat hot=plasma(Glass.core,2.27f,strength);
        const Mat rim=plasma(Glass.rim,1.89f,strength);
        const Mat face=plasma(Glass.wake,1.32f,.61f*strength);
        const Mat silk=plasma(Glass.mote,1.11f,.43f*strength);
        const P ridge=joint+d*(.19f*size);
        c.glow.tri(tip,left,ridge,silk,face,rim);
        c.glow.tri(left,heel,ridge,face,clear,face);
        c.glow.tri(tip,right,ridge,face,clear,silk);
        c.glow.tri(right,heel,ridge,clear,silk,face);
        c.strip(tip,left,.012f,.047f,hot,rim);
        c.strip(left,heel,.044f,.007f,rim,clear);
        c.strip(tip,right,.023f,.012f,rim,face);
        c.strip(ridge,tip,.017f,.009f,face,hot);
        if (t>0.f) {
            const P chip=right+(d*.54f+side*.61f+Up*.27f)*peel;
            c.glow.tri(chip,chip+(blade-side*peel)*(.48f*size),chip-across*(.14f*size),rim,hot,face);
            c.streak(left,left-(d+side*.79f)*(1.09f*peel),.098f,rim,clear);
        }
    }
}

void cut(Canvas& c,P from,P to,bool final,float age,float gain,U id) {
    const float hand=id==1 ? -1.f : 1.f;
    const P socket{from.x,relays::socketY,from.z}, target{to.x,relays::crownY,to.z};
    const P point=cable(c,socket,target,age,gain,hand);
    fracture(c,to,from,final,age,gain,hand);
    const float impact=1.f-smooth(std::abs(age-Flight)/.127f);
    c.light(point,Glass.rim,final?3.06f:2.14f,gain*(.51f+(final?.82f:.51f)*impact));
}
} // namespace relay
