#include "loot.hpp"
#include <iostream>
#include <stdexcept>
#include <map>
using namespace tli;
#define CHECK(x) do {if(!(x))throw std::runtime_error(#x);}while(0)
int main(){
 Registry r; for(auto [g,a]:whitelist)r.guns.push_back({std::string(g),std::string(a),"SEMI",false});
 r.ammo={{"tacz:9mm",60},{"tacz:45acp",60},{"test:low",20}};r.guns.push_back({"test:other","tacz:9mm","AUTO",false});
 Prepared p(r);CHECK(p.valid&&p.starterReady);std::mt19937 rng(420);Settings s;std::map<std::string,int> counts;
 for(int i=0;i<25000;++i){auto x=plan(p,s,true,true,false,2,rng);CHECK(x.outcome==Outcome::Ready&&x.rewards.size()==2);CHECK(x.rewards[0].count==1&&x.rewards[1].count==60);auto const& id=x.rewards[0].id;auto w=std::find_if(whitelist.begin(),whitelist.end(),[&](auto const& t){return t.first==id;});CHECK(w!=whitelist.end()&&w->second==x.rewards[1].id);counts[id]++;}
 CHECK(counts.size()==5);for(auto [id,n]:counts)CHECK(n>4700&&n<5300);
 CHECK(plan(p,s,true,true,false,1,rng).outcome==Outcome::InsufficientSpace);
 CHECK(plan(p,s,true,true,true,27,rng).outcome==Outcome::Ineligible);
 CHECK(plan(p,s,false,false,false,27,rng).outcome==Outcome::Ineligible);
 CHECK(plan(p,{0,0},true,false,false,27,rng).outcome==Outcome::NoReward);
 auto both=plan(p,{100,100},true,false,false,2,rng);CHECK(both.rewards.size()==2&&both.rewards[1].count==30);
 CHECK(plan(p,{100,100},true,false,false,1,rng).outcome==Outcome::InsufficientSpace);
 int g=0,a=0,b=0;for(int i=0;i<100000;++i){auto x=plan(p,s,true,false,false,27,rng);bool gg=false,aa=false;for(auto const& y:x.rewards){if(y.kind==Kind::Gun){gg=true;CHECK(y.count==1);}else{aa=true;CHECK(y.count==30&&y.id!="test:low");}}g+=gg;a+=aa;b+=gg&&aa;}
 CHECK(g>850&&g<1150);CHECK(a>19400&&a<20600);CHECK(b>140&&b<260);
 r.guns[0].ammo="test:low";CHECK(plan(Prepared(r),s,true,true,false,27,rng).outcome==Outcome::InvalidRegistry);
 r.guns.push_back(r.guns[0]);CHECK(!Prepared(r).valid);CHECK(!valid({-1,20}));CHECK(!valid({1,101}));
 std::cout<<"PASS core: 25,000 starter rolls; 100,000 regular rolls; guns="<<g<<" ammo="<<a<<" both="<<b<<"\n";
}
