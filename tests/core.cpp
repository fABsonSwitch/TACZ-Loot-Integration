#include "loot.hpp"
#include <iostream>
#include <stdexcept>
#include <map>
using namespace tli;
#define CHECK(x) do {if(!(x))throw std::runtime_error(#x);}while(0)
int main(){
 Registry r; for(auto [g,a]:whitelist)r.guns.push_back({std::string(g),std::string(a),"SEMI",false});
 r.ammo={{"tacz:9mm",60},{"tacz:45acp",60},{"test:low",16},{"test:min",6},{"test:max",64}};
 r.guns.push_back({"test:other","test:low","AUTO",false});
 Prepared p(r);CHECK(p.valid&&p.starterReady);CHECK(p.ammo.size()==5);std::mt19937 rng(420);Settings s;std::map<std::string,int> counts;
 for(int i=0;i<25000;++i){auto x=plan(p,s,true,true,false,2,rng);CHECK(x.outcome==Outcome::Ready&&x.rewards.size()==2);CHECK(x.rewards[0].count==1&&x.rewards[1].count==60);auto const& id=x.rewards[0].id;auto w=std::find_if(whitelist.begin(),whitelist.end(),[&](auto const& t){return t.first==id;});CHECK(w!=whitelist.end()&&w->second==x.rewards[1].id);counts[id]++;}
 CHECK(counts.size()==5);for(auto [id,n]:counts)CHECK(n>4700&&n<5300);
 CHECK(plan(p,s,true,true,false,1,rng).outcome==Outcome::InsufficientSpace);
 CHECK(plan(p,s,true,true,true,27,rng).outcome==Outcome::Ineligible);
 CHECK(plan(p,s,false,false,false,27,rng).outcome==Outcome::Ineligible);
 CHECK(plan(p,s,true,false,true,27,rng).outcome==Outcome::Ineligible);
 CHECK(plan(p,{0},true,false,false,0,rng).outcome==Outcome::InsufficientSpace);
 auto only=plan(p,{0},true,false,false,1,rng);CHECK(only.rewards.size()==1&&only.rewards[0].kind==Kind::Ammo);
 CHECK(plan(p,{100},true,false,false,1,rng).outcome==Outcome::InsufficientSpace);
 int g=0,a=0;std::map<std::string,int> randomAmmo;
 for(int i=0;i<100000;++i){auto x=plan(p,s,true,false,false,27,rng);CHECK(x.outcome==Outcome::Ready);CHECK(x.rewards.size()==1||x.rewards.size()==2);auto const& ammo=x.rewards.back();CHECK(ammo.kind==Kind::Ammo);auto def=findAmmo(r,ammo.id);CHECK(def!=r.ammo.end()&&ammo.count==def->limit);++a;
 if(x.rewards.size()==2){auto const& gun=x.rewards.front();CHECK(gun.kind==Kind::Gun&&gun.count==1);auto gd=std::find_if(r.guns.begin(),r.guns.end(),[&](auto const& item){return item.id==gun.id;});CHECK(gd!=r.guns.end()&&gd->ammo==ammo.id);++g;}else randomAmmo[ammo.id]++;}
 CHECK(g>850&&g<1150);CHECK(a==100000);CHECK(randomAmmo.size()==5);for(auto [id,n]:randomAmmo)CHECK(n>19000&&n<20600);
 for(int i=0;i<1000;++i){auto x=plan(p,{100},true,false,false,2,rng);CHECK(x.outcome==Outcome::Ready&&x.rewards.size()==2);auto gd=std::find_if(r.guns.begin(),r.guns.end(),[&](auto const& item){return item.id==x.rewards[0].id;});CHECK(gd!=r.guns.end()&&gd->ammo==x.rewards[1].id&&findAmmo(r,gd->ammo)->limit==x.rewards[1].count);}
 CHECK(chestTable("loot_tables/chests/village/test.json"));CHECK(chestTable("loot_tables/my_addon/chests/test.json"));CHECK(chestTable("loot_tables/chest/custom.json"));CHECK(!chestTable("loot_tables/entities/zombie.json"));CHECK(!chestTable("loot_tables/chests/../entities/zombie.json"));CHECK(!chestTable("loot_tables/chests//test.json"));CHECK(validLootPath("loot_tables/my_addon/dungeon.json"));CHECK(!chestTable("loot_tables/my_addon/dungeon.json"));
 Settings zero;zero.gunChance=0;zero.ammoChance=0;CHECK(plan(p,zero,true,false,false,27,rng).outcome==Outcome::NoReward);
 zero.gunChance=100;CHECK(plan(p,zero,true,false,false,27,rng).rewards.size()==2);
 zero.gunChance=0;zero.ammoChance=50;int half=0;for(int i=0;i<10000;++i)half+=plan(p,zero,true,false,false,27,rng).outcome==Outcome::Ready;CHECK(half>4700&&half<5300);
 Registry large=r;for(int i=0;i<500;++i){auto id="pack"+std::to_string(i);large.ammo.push_back({id+":ammo",1+i%64});large.guns.push_back({id+":gun",id+":ammo","SEMI",false});}
 Prepared big(large);CHECK(big.valid&&big.starterReady);int largeGuns=0;for(int i=0;i<100000;++i){auto x=plan(big,s,true,false,false,27,rng);CHECK(x.outcome==Outcome::Ready);auto const& a=x.rewards.back();CHECK(a.count==big.registry.ammo[big.ammoById.at(a.id)].limit);largeGuns+=x.rewards.size()==2;}CHECK(largeGuns>850&&largeGuns<1150);
 Registry low;low.ammo.push_back({"test:single",1});low.guns.push_back({"test:one","test:single","SEMI",false});Prepared single(low);
 auto lowAmmo=plan(single,{0},true,false,false,1,rng);CHECK(lowAmmo.outcome==Outcome::Ready&&lowAmmo.rewards.back().count==1);
 auto lowGun=plan(single,{100},true,false,false,2,rng);CHECK(lowGun.outcome==Outcome::Ready&&lowGun.rewards.size()==2&&lowGun.rewards.back().count==1&&lowGun.rewards.back().id=="test:single");
 CHECK(p.gunAmmo.size()==p.guns.size());for(std::size_t i=0;i<p.guns.size();++i)CHECK(p.registry.guns[p.guns[i]].ammo==p.registry.ammo[p.gunAmmo[i]].id);
 Settings fraction;fraction.gunChance=0.1;int fractional=0;for(int i=0;i<100000;++i){auto x=plan(p,fraction,true,false,false,27,rng);CHECK(x.outcome==Outcome::Ready);fractional+=x.rewards.size()==2;}CHECK(fractional>60&&fractional<145);
 Settings mixed;mixed.gunChance=50;mixed.ammoChance=0;int mixedCount=0;for(int i=0;i<10000;++i){auto x=plan(p,mixed,true,false,false,27,rng);if(x.outcome==Outcome::Ready){CHECK(x.rewards.size()==2);++mixedCount;}}CHECK(mixedCount>4700&&mixedCount<5300);
 r.guns[0].ammo="test:low";CHECK(plan(Prepared(r),s,true,true,false,27,rng).outcome==Outcome::InvalidRegistry);
 r.guns.push_back(r.guns[0]);CHECK(!Prepared(r).valid);CHECK(!valid({-1}));CHECK(!valid({101}));
 std::cout<<"PASS core: 25,000 starter rolls; 100,000 regular rolls; guns="<<g<<" guaranteed full ammo="<<a<<"; 1,000 forced matched pairs; chest paths passed; 100,000 expanded-pool rolls guns="<<largeGuns<<"\n";
}
