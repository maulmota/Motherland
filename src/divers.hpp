#pragma once
#include <cstdint>
#include <string_view>

namespace ml {
// Stable identities are part of the join request and every visible player snapshot.
enum class Diver : std::uint8_t { Vesper, Rook, Sable, Mote };
inline constexpr int diverCount=int(Diver::Mote)+1;
constexpr bool diverRanged(Diver d) { return d==Diver::Sable || d==Diver::Mote; }
// Keep old pairs in the same order, then cycle to the remaining role.
constexpr Diver diverPartner(Diver d,int index) {
    if(index==2)return d==Diver::Mote?Diver::Sable:Diver::Mote;
    const unsigned offset=index==1?1u:0u;
    return Diver(d==Diver::Mote?offset:(unsigned(d)+1u+offset)%3u);
}
constexpr bool validDiver(Diver d) { return d<=Diver::Mote; }
constexpr const char* diverName(Diver d) {
    return d==Diver::Mote?"Mote":d==Diver::Rook ? "Rook" : d==Diver::Sable ? "Sable" : "Vesper";
}
constexpr const char* diverWeapon(Diver d) {
    return d==Diver::Mote?"Orrery staff":d==Diver::Rook ? "Piston hammer" : d==Diver::Sable ? "Rail carbine" : "Floodgate cutter";
}
constexpr float diverHp(Diver d) { return d==Diver::Mote?85.f:d==Diver::Rook?145.f:d==Diver::Sable?78.f:100.f; }
constexpr float diverReach(Diver d) { return d==Diver::Mote?9.25f:d==Diver::Rook?3.15f:d==Diver::Sable?10.5f:3.3f; }
constexpr float diverWalk(Diver d) { return d==Diver::Mote?6.45f:d==Diver::Rook?5.8f:d==Diver::Sable?7.6f:6.8f; }
constexpr float diverDashDistance(Diver d) { return d==Diver::Mote?4.5f:d==Diver::Rook?3.65f:d==Diver::Sable?4.8f:4.25f; }
constexpr float diverDashTime(Diver d) { return d==Diver::Mote?.18f:d==Diver::Rook?.24f:d==Diver::Sable?.16f:.20f; }
constexpr float diverDashCd(Diver d) { return d==Diver::Mote?1.32f:d==Diver::Rook?1.52f:d==Diver::Sable?.96f:1.25f; }
constexpr float diverCastTime(Diver d) { return d==Diver::Mote?.72f:d==Diver::Rook?.76f:d==Diver::Sable?.60f:.62f; }
constexpr float diverCastPhase(Diver d) { return d==Diver::Mote?.48f:d==Diver::Rook?.46f:d==Diver::Sable?.40f:.39f; }
constexpr float diverCastCost(Diver) { return 40.f; }
constexpr float diverCastCd(Diver d) { return d==Diver::Mote?4.65f:d==Diver::Rook?5.4f:d==Diver::Sable?4.25f:5.f; }
constexpr float diverAttackTime(Diver d,int combo) {
    if(d==Diver::Mote)return combo==2?.56f:.39f;
    if(d==Diver::Sable)return combo==2?.48f:.30f;
    if(d==Diver::Rook)return combo==1?.82f:.66f;
    return combo==0?.40f:combo==1?.42f:.56f;
}
// Shared by the authoritative step, the guest's short prediction window
// and the presentation turn into contact. Phases are normalized per swing.
constexpr float diverAttackPhase(Diver d,int combo) {
    if(d==Diver::Mote)return combo==2?.44f:.34f;
    if(d==Diver::Sable)return combo==2?.30f:.20f;
    if(d==Diver::Rook)return combo==1?.47f:.29f;
    return combo==2?.22f:.19f;
}
constexpr float diverAttackEnd(Diver d,int combo) {
    if(d==Diver::Mote)return diverAttackPhase(d,combo);
    if(d==Diver::Sable)return diverAttackPhase(d,combo);
    if(d==Diver::Rook)return combo==1?.47f:.61f;
    return combo==2?.69f:.55f;
}
constexpr float diverSteerAttack(Diver d,int combo,float phase) {
    if(d==Diver::Mote)return .68f;
    if(d==Diver::Sable)return .86f;
    const bool recovery=phase>diverAttackEnd(d,combo);
    if(d==Diver::Rook)return recovery?.56f:.20f;
    return recovery?.68f:.29f;
}
constexpr float diverSteerCast(Diver d) {
    return d==Diver::Mote?.38f:d==Diver::Rook?.14f:d==Diver::Sable?.46f:.33f;
}
} // namespace ml
