#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>
namespace tli {
struct Ammo { std::string id; int limit; };
struct Gun { std::string id, ammo, mode; bool heat; };
struct Registry { std::vector<Gun> guns; std::vector<Ammo> ammo; };
struct Settings { double gunChance=1; bool starter=true, regular=true; };
inline constexpr std::array<std::pair<std::string_view,std::string_view>,5> whitelist{{
    {"tacz:glock_17","tacz:9mm"},{"tacz:m1911","tacz:45acp"},{"tacz:cz75","tacz:9mm"},
    {"tacz:p320","tacz:45acp"},{"tacz:m9a4","tacz:9mm"}}};
enum class Kind { Gun, Ammo };
struct Reward { Kind kind; std::string id, mode; int count; bool heat=false; };
enum class Outcome { Ineligible, NoReward, InvalidRegistry, InsufficientSpace, Ready };
struct Plan { Outcome outcome; std::vector<Reward> rewards; };
inline bool valid(Settings s) { return std::isfinite(s.gunChance)&&s.gunChance>=0&&s.gunChance<=100; }
inline bool validMode(std::string_view s) {return s=="AUTO"||s=="SEMI"||s=="BURST";}
inline auto findAmmo(Registry const& r,std::string_view id) {return std::find_if(r.ammo.begin(),r.ammo.end(),[&](auto const& a){return a.id==id;});}
inline bool uniqueRegistry(Registry const& r) {
    for(auto const& g:r.guns) if(g.id.empty()||!validMode(g.mode)||std::count_if(r.guns.begin(),r.guns.end(),[&](auto const& x){return x.id==g.id;})!=1)return false;
    for(auto const& a:r.ammo) if(a.id.empty()||a.limit<1||a.limit>64||std::count_if(r.ammo.begin(),r.ammo.end(),[&](auto const& x){return x.id==a.id;})!=1)return false;
    return true;
}
inline bool starterValid(Registry const& r) {
    for(auto const& [id,ammo]:whitelist) {
        auto g=std::find_if(r.guns.begin(),r.guns.end(),[&](auto const& g){return g.id==id&&g.ammo==ammo&&validMode(g.mode);});
        auto a=findAmmo(r,ammo);
        if(g==r.guns.end()||a==r.ammo.end()||a->limit<60)return false;
    }
    return true;
}
struct Prepared {
    Registry registry;
    std::vector<std::size_t> guns, ammo;
    std::array<std::size_t,5> starters{};
    bool valid=false, starterReady=false;
    explicit Prepared(Registry r):registry(std::move(r)) {
        valid=uniqueRegistry(registry); if(!valid)return;
        for(std::size_t i=0;i<registry.guns.size();++i)if(findAmmo(registry,registry.guns[i].ammo)!=registry.ammo.end())guns.push_back(i);
        for(std::size_t i=0;i<registry.ammo.size();++i)ammo.push_back(i);
        starterReady=starterValid(registry);
        if(starterReady)for(std::size_t i=0;i<whitelist.size();++i)starters[i]=std::find_if(registry.guns.begin(),registry.guns.end(),[&](auto const& g){return g.id==whitelist[i].first;})-registry.guns.begin();
    }
};
template<class RNG> bool roll(double p,RNG& rng) {if(p<=0)return false;if(p>=100)return true;return std::bernoulli_distribution(p/100)(rng);}
template<class RNG> std::size_t choose(std::size_t n,RNG& rng){return std::uniform_int_distribution<std::size_t>(0,n-1)(rng);}
inline Reward gunReward(Gun const& g){return {Kind::Gun,g.id,g.mode,1,g.heat};}
inline Reward ammoReward(std::string id,int n){return {Kind::Ammo,std::move(id),{},n};}
// Accept conventional chest paths including addon-specific subdirectories. Other paths
// require exact, operator-verified allowlist entries; reject traversal and empty segments.
inline bool validLootPath(std::string_view path){
    if(!path.starts_with("loot_tables/")||!path.ends_with(".json")||path.size()>512)return false;
    while(!path.empty()){
        auto pos=path.find('/');auto segment=path.substr(0,pos);
        if(segment.empty()||segment=="."||segment==".."||segment.find_first_of("\\:\r\n")!=std::string_view::npos)return false;
        if(pos==std::string_view::npos)return true;
        path.remove_prefix(pos+1);
    }
    return false;
}
inline bool chestTable(std::string_view path){
    return validLootPath(path)&&(path.find("/chests/")!=std::string_view::npos||path.find("/chest/")!=std::string_view::npos);
}
// Caller must prove eligibility, authority and durable one-time generation. Pure function; never writes game state.
template<class RNG> Plan plan(Prepared const& p,Settings s,bool eligible,bool bonus,bool alreadyGenerated,int freeSlots,RNG& rng){
    if(!eligible||alreadyGenerated||!(bonus?s.starter:s.regular))return {Outcome::Ineligible,{}};
    if(!p.valid||!valid(s))return {Outcome::InvalidRegistry,{}};
    std::vector<Reward> rewards;
    if(bonus){
        if(!p.starterReady)return {Outcome::InvalidRegistry,{}};
        auto const& g=p.registry.guns[p.starters[choose(5,rng)]];
        rewards={gunReward(g),ammoReward(g.ammo,60)};
    }else{
        if(p.ammo.empty())return {Outcome::InvalidRegistry,{}};
        if(roll(s.gunChance,rng)&&!p.guns.empty()){
            auto const& g=p.registry.guns[p.guns[choose(p.guns.size(),rng)]];
            auto a=findAmmo(p.registry,g.ammo);
            if(a==p.registry.ammo.end())return {Outcome::InvalidRegistry,{}};
            rewards={gunReward(g),ammoReward(a->id,a->limit)};
        }else{
            auto const& a=p.registry.ammo[p.ammo[choose(p.ammo.size(),rng)]];
            rewards={ammoReward(a.id,a.limit)};
        }
    }
    if(rewards.empty())return {Outcome::NoReward,{}};
    if(freeSlots<static_cast<int>(rewards.size()))return {Outcome::InsufficientSpace,{}};
    return {Outcome::Ready,std::move(rewards)};
}
}
