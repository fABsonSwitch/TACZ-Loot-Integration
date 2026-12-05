#include "eligibility.hpp"
#include "loot.hpp"
#include <iostream>
#include <stdexcept>
using namespace tli;
#define CHECK(x) do {if(!(x))throw std::runtime_error(#x);}while(0)
int main(){
    FillEvidence e; e.host=true;e.path=true;e.deferred=true;e.slots=27;e.after=4;
    CHECK(classify(e)==Eligibility::Shared); // reproduced ruined portal actor=false markerless
    CHECK(chestTable("loot_tables/chests/ruined_portal.json"));
    CHECK(chestTable("loot_tables/chests/village/village_plains_house.json"));
    e.actor=true; CHECK(classify(e)==Eligibility::Shared);e.actor=false;
    CHECK(chestTable("loot_tables/addon/chests/treasure.json"));
    e.path=false; CHECK(classify(e)==Eligibility::BadPath); e.path=true;
    e.host=false; CHECK(classify(e)==Eligibility::NotHost);e.host=true;
    e.deferred=false;CHECK(classify(e)==Eligibility::NoProvenance); // empty storage/manual fill, actorless
    e.actor=true;CHECK(classify(e)==Eligibility::NoProvenance);e.actor=false; // actor alone insufficient
    e.markers=1;e.markerMatches=true;CHECK(classify(e)==Eligibility::Lootr); // existing observed path
    CHECK(markerMatches("loot_tables/chests/spawn_bonus_chest.json","lootr:spawn_bonus_chest"));
    CHECK(markerMatches("loot_tables/chests/village/village_plains_house.json","lootr:village_plains_house"));
    CHECK(markerMatches("loot_tables/chests/trial_chambers/intersection_barrel.json","lootr:intersection_barrel"));
    CHECK(markerMatches("loot_tables/chests/trial_chambers/intersection_barrel.json","lootr:trial_chambers/intersection_barrel"));
    CHECK(!markerMatches("loot_tables/chests/ruined_portal.json","lootr:spawn_bonus_chest"));
    CHECK(!markerMatches("loot_tables/chests/village_house.json","lootr:house"));
    e.markers=2;CHECK(classify(e)==Eligibility::BadMarker);e.markers=1;
    e.markerMatches=false;CHECK(classify(e)==Eligibility::BadMarker);e.markerMatches=true;
    e.actor=true;CHECK(classify(e)==Eligibility::BadMarker);e.actor=false;
    e.entityChest=true;e.deferred=false;CHECK(classify(e)==Eligibility::NoProvenance);
    e.deferred=true;e.actor=true;CHECK(classify(e)==Eligibility::Shared);
    e.actor=false;e.entityChest=false;e.deferred=false;
    e.deferred=true;e.repeated=true;CHECK(classify(e)==Eligibility::Repeated);e.repeated=false;
    e.before=1;CHECK(classify(e)==Eligibility::Preexisting);e.before=0;
    e.existingTacz=true;CHECK(classify(e)==Eligibility::ExistingTacz);e.existingTacz=false;
    e.slots=54;CHECK(classify(e)==Eligibility::BadMarker);e.markers=0;CHECK(classify(e)==Eligibility::Shared);
    e.slots=5;CHECK(classify(e)==Eligibility::Shared);
    e.slots=55;CHECK(classify(e)==Eligibility::BadSize);e.slots=0;CHECK(classify(e)==Eligibility::BadSize);
    int level=0,container=0,other=0;DeferredClaim claim{&level,&container,"loot_tables/chests/ruined_portal.json"};
    CHECK(claim.matches(&level,&container,"loot_tables/chests/ruined_portal.json"));
    CHECK(!claim.matches(&level,&other,"loot_tables/chests/ruined_portal.json"));
    CHECK(!claim.matches(&other,&container,"loot_tables/chests/ruined_portal.json"));
    CHECK(!claim.matches(&level,&container,"loot_tables/chests/spawn_bonus_chest.json"));
    CHECK(canFinishDeferred(claim,true,0));CHECK(!canFinishDeferred(claim,false,0));CHECK(!canFinishDeferred(claim,true,1));
    CHECK(claim.claim());CHECK(!claim.claim());CHECK(!canFinishDeferred(claim,true,0));
    CHECK(allowedGeneratedPath("loot_tables/kingdom/dungeon.json",true,true,true,true,false));
    CHECK(allowedGeneratedPath("soulcraft:loot_tables/ruins.json",true,true,true,true,false));
    CHECK(allowedGeneratedPath("rewards/tower.json",true,true,true,true,false));
    CHECK(!allowedGeneratedPath("loot_tables/kingdom/dungeon.json",false,true,true,true,false));
    CHECK(!allowedGeneratedPath("loot_tables/kingdom/dungeon.json",true,true,true,false,false));
    CHECK(!allowedGeneratedPath("loot_tables/chests/ruined_portal.json",true,true,false,true,false));
    CHECK(!allowedGeneratedPath("loot_tables/chests/spawn_bonus_chest.json",true,false,true,true,false));
    CHECK(!validLootPath("../storage.json"));CHECK(!validLootPath("C:/loot_tables/a.json"));
    CHECK(!validLootPath("loot_tables//a.json"));CHECK(!validLootPath("soulcraft:../a.json"));
    CHECK(sameLootTable("minecraft:loot_tables/chests/a.json","loot_tables/chests/a.json"));
    CHECK(!sameLootTable("soulcraft:loot_tables/chests/a.json","loot_tables/chests/a.json"));
    DeferredClaim next{&level,&container,"loot_tables/chests/ruined_portal.json"};CHECK(next.claim()); // later independent generation; no pointer cache
    CHECK(fitRewards(false,false,1,0).rewards==0);
    CHECK(fitRewards(false,false,1,1).rewards==1);
    CHECK(fitRewards(false,false,2,1).dropGun&&fitRewards(false,false,2,1).rewards==1);
    CHECK(fitRewards(false,false,2,2).rewards==2);
    CHECK(fitRewards(true,false,2,1).rewards==0);
    CHECK(fitRewards(true,false,2,2).rewards==2);
    CHECK(fitRewards(false,true,1,1).rewards==0);
    CHECK(fitRewards(false,true,1,2).rewards==1);
    CHECK(fitRewards(false,true,2,2).dropGun);
    CHECK(fitRewards(false,true,2,3).rewards==2);
    CHECK(fitRewards(true,true,2,2).rewards==0);
    CHECK(fitRewards(true,true,2,3).rewards==2);
    // Test after a safe compaction increases vacancies from zero to one.
    CHECK(fitRewards(false,false,1,0).rewards==0&&fitRewards(false,false,1,1).rewards==1);
    std::cout<<"PASS deferred provenance, actorless ruined portal regression, Lootr marker, storage exclusion, transaction claims and capacity policies (pure C++ model)\n";
}
