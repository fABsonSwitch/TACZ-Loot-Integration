#pragma once
#include <string_view>
namespace tli {
// Native adapter supplies evidence captured before origin(), never inferred from
// actor presence alone. No game pointers survive the enclosing generation call.
struct FillEvidence {
    bool host=false, path=false, deferred=false, repeated=false;
    int before=0, slots=0;
    int after=0, markers=0;
    bool markerMatches=false, existingTacz=false, actor=false, entityChest=false;
};
inline bool supportedSlots(int n){return n>=1&&n<=54;}
enum class Eligibility { Shared, Lootr, NotHost, BadPath, BadSize, Preexisting, Repeated, ExistingTacz, BadMarker, NoProvenance };
inline Eligibility classify(FillEvidence const& e) {
    if(!e.host)return Eligibility::NotHost;
    if(!e.path)return Eligibility::BadPath;
    if(!supportedSlots(e.slots))return Eligibility::BadSize;
    if(e.before!=0)return Eligibility::Preexisting;
    if(e.repeated)return Eligibility::Repeated;
    if(e.existingTacz)return Eligibility::ExistingTacz;
    if(e.markers){
        if(e.slots!=27||e.markers!=1||!e.markerMatches)return Eligibility::BadMarker;
        // Lootr 2.0.0 has no personal chest-minecart handler. A proven native
        // minecart generation is shared, even if its loot table contains a marker.
        if(e.entityChest)return e.deferred?Eligibility::Shared:Eligibility::NoProvenance;
        if(e.actor)return Eligibility::BadMarker;
        // Preserve the observed dev.2/dev.4 marker-backed hopper fill even if
        // the native outer hook is not on its call stack.
        return Eligibility::Lootr;
    }
    return e.deferred?Eligibility::Shared:Eligibility::NoProvenance;
}
inline std::string_view reason(Eligibility e){
    switch(e){
    case Eligibility::Shared:return "deferred-native";
    case Eligibility::Lootr:return "lootr-marker";
    case Eligibility::NotHost:return "not-host";
    case Eligibility::BadPath:return "not-chest-table";
    case Eligibility::BadSize:return "unsupported-size";
    case Eligibility::Preexisting:return "preexisting-items";
    case Eligibility::Repeated:return "repeated-native-fill";
    case Eligibility::ExistingTacz:return "existing-tacz-items";
    case Eligibility::BadMarker:return "ambiguous-marker";
    case Eligibility::NoProvenance:return "no-deferred-provenance";
    }
    return "unknown";
}
// Returns the number of actual reward slots required after preserving a Lootr
// hopper-return slot. A regular pair may degrade to ammo only, never a gun alone.
struct CapacityDecision { int rewards; bool dropGun; };
inline CapacityDecision fitRewards(bool bonus,bool lootr,int rewards,int vacancies){
    int usable=vacancies-(lootr?1:0);
    if(rewards<=usable)return {rewards,false};
    if(!bonus&&rewards==2&&usable>=1)return {1,true};
    return {0,false};
}
inline bool markerMatches(std::string_view table,std::string_view marker){
    if(!marker.starts_with("lootr:")||!table.ends_with(".json"))return false;
    marker.remove_prefix(6);table.remove_suffix(5);
    auto basename=table.substr(table.rfind('/')+1);
    if(marker==basename)return true;
    // Lootr also has nested markers e.g. trial_chambers/intersection_barrel.
    return !marker.empty()&&table.size()>marker.size()&&table.ends_with(marker)&&table[table.size()-marker.size()-1]=='/';
}
// Scope-local one-time claim, reused by nested fills without a persistent cache.
struct DeferredClaim {
    void const* level; void const* container; std::string_view table;
    bool claimed=false;
    bool matches(void const* l,void const* c,std::string_view t) const{return level==l&&container==c&&table==t;}
    bool claim(){if(claimed)return false;claimed=true;return true;}
};
inline bool canFinishDeferred(DeferredClaim const& claim,bool consumed,int before){return consumed&&!claim.claimed&&before==0;}
}
