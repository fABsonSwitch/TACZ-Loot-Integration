#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <utility>
namespace tli {
struct Ammo { std::string id; int limit; };
using Builtins = std::vector<std::pair<std::string,std::string>>;
struct Gun { std::string id, ammo, mode; bool heat; bool starterAllowed=true; Builtins builtins{}; };
struct Registry { std::vector<Gun> guns; std::vector<Ammo> ammo; };
struct Settings { double gunChance=1; bool starter=true, regular=true; double ammoChance=100; };
inline constexpr std::array<std::pair<std::string_view,std::string_view>,5> whitelist{{
    {"tacz:glock_17","tacz:9mm"},{"tacz:m1911","tacz:45acp"},{"tacz:cz75","tacz:9mm"},
    {"tacz:p320","tacz:45acp"},{"tacz:m9a4","tacz:9mm"}}};
enum class Kind { Gun, Ammo };
struct Reward { Kind kind; std::string id, mode; int count; bool heat=false; Builtins builtins{}; };
enum class Outcome { Ineligible, NoReward, InvalidRegistry, InsufficientSpace, Ready };
struct Plan { Outcome outcome; std::vector<Reward> rewards; };
inline bool valid(Settings s) { return std::isfinite(s.gunChance)&&s.gunChance>=0&&s.gunChance<=100&&std::isfinite(s.ammoChance)&&s.ammoChance>=0&&s.ammoChance<=100; }
inline bool validMode(std::string_view s) {return s=="AUTO"||s=="SEMI"||s=="BURST";}
inline auto findAmmo(Registry const& r,std::string_view id) {return std::find_if(r.ammo.begin(),r.ammo.end(),[&](auto const& a){return a.id==id;});}
inline bool uniqueRegistry(Registry const& r) {
    std::unordered_set<std::string> guns,ammo;
    for(auto const& g:r.guns) if(g.id.empty()||!validMode(g.mode)||!guns.insert(g.id).second)return false;
    for(auto const& a:r.ammo) if(a.id.empty()||a.limit<1||a.limit>64||!ammo.insert(a.id).second)return false;
    return true;
}
inline bool starterValid(Registry const& r) {
    for(auto const& [id,ammo]:whitelist) {
        auto g=std::find_if(r.guns.begin(),r.guns.end(),[&](auto const& g){return g.id==id&&g.ammo==ammo&&validMode(g.mode)&&g.starterAllowed&&g.builtins.empty();});
        auto a=findAmmo(r,ammo);
        if(g==r.guns.end()||a==r.ammo.end()||a->limit<60)return false;
    }
    return true;
}
struct Prepared {
    Registry registry;
    std::vector<std::size_t> guns, ammo, gunAmmo;
    std::unordered_map<std::string,std::size_t> ammoById;
    std::array<std::size_t,5> starters{};
    bool valid=false, starterReady=false;
    explicit Prepared(Registry r):registry(std::move(r)) {
        valid=uniqueRegistry(registry); if(!valid)return;
        ammo.reserve(registry.ammo.size());ammoById.reserve(registry.ammo.size());guns.reserve(registry.guns.size());gunAmmo.reserve(registry.guns.size());
        for(std::size_t i=0;i<registry.ammo.size();++i){ammo.push_back(i);ammoById.emplace(registry.ammo[i].id,i);}
        for(std::size_t i=0;i<registry.guns.size();++i){auto a=ammoById.find(registry.guns[i].ammo);if(a!=ammoById.end()){guns.push_back(i);gunAmmo.push_back(a->second);}}
        starterReady=starterValid(registry);
        if(starterReady)for(std::size_t i=0;i<whitelist.size();++i)starters[i]=std::find_if(registry.guns.begin(),registry.guns.end(),[&](auto const& g){return g.id==whitelist[i].first;})-registry.guns.begin();
    }
};
template<class RNG> bool roll(double p,RNG& rng) {if(p<=0)return false;if(p>=100)return true;return std::bernoulli_distribution(p/100)(rng);}
template<class RNG> std::size_t choose(std::size_t n,RNG& rng){return std::uniform_int_distribution<std::size_t>(0,n-1)(rng);}
inline Reward gunReward(Gun const& g){return {Kind::Gun,g.id,g.mode,1,g.heat,g.builtins};}
inline Reward ammoReward(std::string id,int n){return {Kind::Ammo,std::move(id),{},n};}
// Validate relative JSON loot paths; a namespaced path is allowed when the
// native generation event itself proves the container destination.
inline constexpr std::string_view bonusTable="loot_tables/chests/spawn_bonus_chest.json";
inline bool validLootPath(std::string_view path){
    if(path.empty()||path.size()>512||!path.ends_with(".json"))return false;
    auto ns=path.find(':');
    if(ns!=std::string_view::npos){
        if(ns==0||path.substr(0,ns).find('/')!=std::string_view::npos)return false;
        for(char c:path.substr(0,ns))if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'))return false;
        path.remove_prefix(ns+1);
    }
    while(!path.empty()){
        auto pos=path.find('/');auto segment=path.substr(0,pos);
        if(segment.empty()||segment=="."||segment=="..")return false;
        for(unsigned char c:segment)if(c<32||c==127||c=='\\'||c==':'||c=='?'||c=='#')return false;
        if(pos==std::string_view::npos)return true;
        path.remove_prefix(pos+1);
    }
    return false;
}
inline bool chestTable(std::string_view path){
    return validLootPath(path)&&(path.find("/chests/")!=std::string_view::npos||path.find("/chest/")!=std::string_view::npos);
}
inline std::string_view canonicalLootTable(std::string_view path){
    if(path.starts_with("minecraft:"))path.remove_prefix(10);
    return path;
}
inline bool sameLootTable(std::string_view a,std::string_view b){return validLootPath(a)&&validLootPath(b)&&canonicalLootTable(a)==canonicalLootTable(b);}
inline bool allowedGeneratedPath(std::string_view path,bool proven,bool starter,bool standard,bool custom,bool approved){
    if(!validLootPath(path))return false;
    auto canonical=canonicalLootTable(path);
    if(canonical==bonusTable)return starter;
    if(canonical.starts_with("loot_tables/chests/"))return standard;
    // A custom path is not proof on its own. Unscoped fills still need an exact
    // Lootr marker and a conventional or explicitly approved path.
    return custom&&(proven||chestTable(path)||approved);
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
            auto selected=choose(p.guns.size(),rng);
            auto const& g=p.registry.guns[p.guns[selected]];
            auto const& a=p.registry.ammo[p.gunAmmo[selected]];
            rewards={gunReward(g),ammoReward(a.id,a.limit)};
        }else if(roll(s.ammoChance,rng)){
            auto const& a=p.registry.ammo[p.ammo[choose(p.ammo.size(),rng)]];
            rewards={ammoReward(a.id,a.limit)};
        }
    }
    if(rewards.empty())return {Outcome::NoReward,{}};
    if(freeSlots<static_cast<int>(rewards.size()))return {Outcome::InsufficientSpace,{}};
    return {Outcome::Ready,std::move(rewards)};
}
}
