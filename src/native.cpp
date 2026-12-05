// EXPERIMENTAL inventory writer. Use disposable worlds only.
#include <atomic>
#include <type_traits>
#include <string>
#include <memory>
#include <filesystem>
#include <fstream>
#include <cstdint>
#include <cctype>
#include <array>
#include <iterator>
#include <exception>
#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"
#include "ll/api/mod/ModManagerRegistry.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/Bedrock.h"
#include "mc/util/LootTableUtils.h"
#include "mc/world/level/dimension/DimensionType.h"
#include "mc/world/level/Level.h"
#include "mc/world/Container.h"
#include "mc/world/item/ItemStack.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/deps/nbt/CompoundTagVariant.h"
#include "mc/deps/nbt/StringTag.h"
#include "mc/deps/nbt/ByteTag.h"
#include "mc/deps/nbt/IntTag.h"
#include "mc/deps/nbt/FloatTag.h"
#include "loot.hpp"
#include "registry.hpp"
#include "mc/world/item/SaveContext.h"
namespace tli {
namespace {
namespace fs=std::filesystem;
ll::mod::NativeMod* self=nullptr;
std::weak_ptr<ll::mod::Mod> taczMod;
std::unique_ptr<Prepared> prepared;
Settings settings;
Config config;
std::vector<std::string> customTables;
std::atomic<unsigned> budget{128};
std::atomic<bool> fault{false};
thread_local bool insideFill=false;
struct FillGuard { FillGuard(){insideFill=true;} ~FillGuard(){insideFill=false;} };
using FillSignature=void(*)(Level&,Container&,Random&,std::string const&,DimensionType,Actor*);
static_assert(std::is_same_v<decltype(&Util::LootTableUtils::fillContainer),FillSignature>,"SDK loot hook signature changed");
bool logSample(){auto n=budget.load();while(n&&!budget.compare_exchange_weak(n,n-1)){}return n!=0;}
bool empty(ItemStack const& item){return item.isNull()||int(item.mCount)==0;}
bool same(ItemStack const& a,ItemStack const& b){
    if(empty(a)||empty(b))return empty(a)&&empty(b);
    return a.getTypeName()==b.getTypeName()&&a.getAuxValue()==b.getAuxValue()&&a.hasSameUserData(b)&&int(a.mCount)==int(b.mCount);
}
std::optional<ItemStack> makeCandidate(Reward const& r){
    if(r.id.empty()||r.count<1||r.count>64)return std::nullopt;
    if(r.kind==Kind::Gun&&(r.count!=1||!validMode(r.mode)))return std::nullopt;
    std::string name=r.kind==Kind::Gun?"tacz:modern_kinetic_gun":"tacz:ammo";
    ItemStack stack;stack.reinit(name,r.count,0);
    if(empty(stack)||stack.getTypeName()!=name)return std::nullopt;
    auto tag=std::make_unique<CompoundTag>();
    if(r.kind==Kind::Ammo)(*tag)["AmmoId"]=StringTag{r.id};
    else{
        (*tag)["GunId"]=StringTag{r.id};(*tag)["GunFireMode"]=StringTag{r.mode};
        (*tag)["GunCurrentAmmoCount"]=IntTag{0};(*tag)["HasBulletInBarrel"]=ByteTag{0};
        if(r.heat)(*tag)["HeatAmount"]=FloatTag{0.f};
        for(auto const& [key,id]:r.builtins){
            ItemStack att;att.reinit("tacz:attachment",1,0);
            if(empty(att)||att.getTypeName()!="tacz:attachment")return std::nullopt;
            auto data=std::make_unique<CompoundTag>();
            (*data)["AttachmentId"]=StringTag{id};(*data)["VirtualOemAttachment"]=ByteTag{1};
            att.setUserData(std::move(data));auto saved=att.save(SaveContext{});
            if(!saved)return std::nullopt;
            (*saved)["id"]=StringTag{std::string("tacz:attachment")};(*saved)["Count"]=ByteTag{1};(*tag)[key]=*saved;
        }
    }
    stack.setUserData(std::move(tag));
    if(empty(stack)||int(stack.mCount)!=r.count||int(stack.getMaxStackSize())<r.count)return std::nullopt;
    stack.serverInitNetId();
    return stack;
}
std::vector<int> vacancies(std::vector<ItemStack> const& slots,int minSlot){
    std::vector<int> out;for(int i=minSlot;i<int(slots.size());++i)if(empty(slots[i]))out.push_back(i);return out;
}
// Only merge plain, identical vanilla items; never alter tools, tagged items, TACZ items,
// Lootr markers, or nonidentical aux values. Stage in copies before changing the container.
void compactVanilla(std::vector<ItemStack>& slots,int minSlot,int need,std::array<bool,27>& touched){
    for(int j=int(slots.size())-1;j>=minSlot&&int(vacancies(slots,minSlot).size())<need;--j){
        auto& donor=slots[j];if(empty(donor)||donor.mUserData)continue;
        auto name=donor.getTypeName();if(!name.starts_with("minecraft:")||!donor.isStackable())continue;
        for(int i=0;i<j;++i){
            auto& target=slots[i];
            if(empty(target)||target.mUserData||!target.isStackable()||target.getTypeName()!=name||target.getAuxValue()!=donor.getAuxValue()||!target.hasSameUserData(donor))continue;
            int total=int(target.mCount)+int(donor.mCount);
            if(total>int(target.getMaxStackSize())||total>int(donor.getMaxStackSize()))continue;
            target.set(total);donor=ItemStack{};touched[i]=touched[j]=true;break;
        }
    }
}
void writeLoot(Container& container,std::string const& table,Actor* actor){
    if(container.getContainerSize()!=27)return; // first experiment: single containers only
    bool bonus=table=="loot_tables/chests/spawn_bonus_chest.json";
    int free=0,first=-1,markers=0;std::string marker;bool existingTacz=false;
    for(int i=0;i<27;++i){auto const& item=container.getItem(i);if(empty(item)){++free;continue;}
        if(first<0)first=i;
        auto name=item.getTypeName();if(name.starts_with("lootr:")){marker=name;++markers;}
        if(name.starts_with("tacz:"))existingTacz=true;
    }
    bool lootr=markers==1;
    // Observed native vanilla path has an actor; observed Lootr hopper path has one marker and no actor.
    // Reject unmarked automation and unknown/custom paths for this first writer.
    if(markers>1||existingTacz||(!actor&&!lootr)||(actor&&lootr)||(lootr&&bonus!=(marker=="lootr:spawn_bonus_chest"))){
        if(logSample())self->getLogger().info("[loot-write] skipped ambiguous/existing items table={} actor={} marker={}",table,actor!=nullptr,marker);
        return;
    }
    thread_local std::mt19937 rng(std::random_device{}());
    // Plan independently of space so bonus compaction can reserve space without rerolling.
    auto result=plan(*prepared,settings,true,bonus,false,27,rng);
    if(result.outcome!=Outcome::Ready){if(config.debug&&logSample())self->getLogger().info("[loot-write] no reward table={} free={} marker={}",table,free,marker);return;}
    std::vector<ItemStack> original;original.reserve(27);
    for(int i=0;i<27;++i)original.emplace_back(container.getItem(i));
    auto proposed=original;std::array<bool,27> touched{};
    // Do not put newly injected items before the first original occupied slot in Lootr's
    // temporary chest: its hopper takes the first available item before the JS copy step.
    int minSlot=lootr?std::max(0,first+1):0;
    int need=int(result.rewards.size())+(lootr?1:0); // reserve a spare for hopper return
    if(int(vacancies(proposed,minSlot).size())<need)compactVanilla(proposed,minSlot,need,touched);
    auto freeSlots=vacancies(proposed,minSlot);
    // If a rare regular gun cannot fit alongside its ammo, prioritize the ammo.
    // Do not do this for starters: the pistol and ammunition are an atomic pair.
    if(!bonus&&result.rewards.size()==2&&int(freeSlots.size())<need){
        result.rewards.erase(result.rewards.begin());
        --need;
        if(logSample())self->getLogger().warn("[loot-write] gun skipped to prioritize guaranteed ammo table={}",table);
    }
    if(int(freeSlots.size())<need){if(logSample())self->getLogger().warn("[loot-write] insufficient space; no changes table={} free={} available={} need={}",table,free,freeSlots.size(),need);return;}
    std::vector<ItemStack> candidates;
    for(std::size_t i=0;i<result.rewards.size();++i){
        auto stack=makeCandidate(result.rewards[i]);
        if(!stack){
            if(logSample())self->getLogger().warn("[loot-write] native candidate rejected id={}",result.rewards[i].id);
            // A rejected gun must not poison every future chest; preserve pair semantics.
            if(!bonus&&i==0&&result.rewards.size()==2&&roll(settings.ammoChance,rng)){
                result.rewards.erase(result.rewards.begin());
                auto ammo=makeCandidate(result.rewards.front());if(!ammo)return;
                candidates.push_back(std::move(*ammo));break;
            }
            return;
        }
        candidates.push_back(std::move(*stack));
    }
    for(std::size_t i=0;i<candidates.size();++i){auto slot=freeSlots[i];proposed[slot]=std::move(candidates[i]);touched[slot]=true;}
    // Verify the source still matches the captured generation before writing anything.
    for(int i=0;i<27;++i)if(!same(container.getItem(i),original[i])){
        if(logSample())self->getLogger().warn("[loot-write] container changed during preparation; skipped {}",table);return;
    }
    std::array<bool,27> attempted{};bool ok=true;
    try{
        for(int i=0;i<27;++i)if(touched[i]){attempted[i]=true;container.setItem(i,proposed[i]);}
        for(int i=0;i<27;++i)if(!same(container.getItem(i),proposed[i])){ok=false;break;}
    }catch(...){ok=false;}
    if(!ok){
        fault=true;bool restored=true;
        try{for(int i=0;i<27;++i)if(attempted[i])container.setItem(i,original[i]);
            for(int i=0;i<27;++i)if(!same(container.getItem(i),original[i]))restored=false;
        }catch(...){restored=false;}
        self->getLogger().error("[loot-write] readback failed table={} rollback={} writer disabled; do not use this test world",table,restored);return;
    }
    if(logSample())for(auto const& reward:result.rewards)self->getLogger().info("[loot-write] ADDED table={} id={} count={} marker={} actor={} (source container, copy/sync not yet verified)",table,reward.id,reward.count,marker,actor!=nullptr);
}
LL_TYPE_STATIC_HOOK(LootFillProbe,ll::memory::HookPriority::Normal,Util::LootTableUtils,&Util::LootTableUtils::fillContainer,void,Level& level,Container& container,Random& random,std::string const& table,DimensionType dimension,Actor* actor){
    bool standard=table.starts_with("loot_tables/chests/");
    bool bonus=table=="loot_tables/chests/spawn_bonus_chest.json";
    bool allowed=bonus||(standard?config.vanilla:config.custom);
    if(insideFill||fault.load()||!prepared||!self||!allowed||!(chestTable(table)||std::find(customTables.begin(),customTables.end(),table)!=customTables.end())){
        origin(level,container,random,table,dimension,actor);return;
    }
    auto host=ll::service::getLevel();
    if(!host||&*host!=&level){origin(level,container,random,table,dimension,actor);return;}
    auto mod=taczMod.lock();
    if(!mod||mod->getState()!=ll::mod::Mod::State::Enabled){origin(level,container,random,table,dimension,actor);return;}
    FillGuard guard;
    // Require a fresh empty source, before vanilla's own generation. No reroll of a
    // populated chest. Engine fill lifecycle is not a durable per-player receipt.
    bool fresh=container.getContainerSize()==27;
    if(fresh)for(int i=0;i<27;++i)if(!empty(container.getItem(i))){fresh=false;break;}
    origin(level,container,random,table,dimension,actor);
    if(!fresh){if(logSample())self->getLogger().info("[loot-write] skipped nonempty or unsupported source table={}",table);return;}
    try{writeLoot(container,table,actor);}catch(std::exception const& e){fault=true;self->getLogger().error("[loot-write] exception {}; writer disabled",e.what());}catch(...){fault=true;self->getLogger().error("[loot-write] unknown exception; writer disabled");}
}
} // namespace
class Probe {
    bool hooked=false;
public:
    static Probe& instance(){static Probe p;return p;}
    bool load(){self=ll::mod::NativeMod::current().get();return self!=nullptr;}
    bool enable(){
        budget=128;fault=false;settings=Settings{};customTables.clear();
        try{
            auto mod=ll::mod::ModManagerRegistry::getInstance().getMod("tacz");
            if(!mod||!mod->getManifest().version||*mod->getManifest().version!=ll::data::Version{"1.2.0-beta.1"}){
                self->getLogger().warn("[loot-write] exact TACZ 1.2.0-beta.1 required; inactive");return true;
            }
            auto warn=[](std::string const& msg){if(logSample())self->getLogger().warn("[registry] {}",msg);};
            config=readConfig(self->getModDir(),warn);settings=config.loot;
            auto discovery=discover(mod->getModDir()/"gunpacks",config.additional,warn);
            prepared=std::make_unique<Prepared>(std::move(discovery.registry));
            if(!prepared->valid||prepared->ammo.empty()){prepared.reset();self->getLogger().error("[loot-write] no usable registry; inactive");return true;}
            self->getLogger().info("[registry] packs={} guns={} ammo={} skipped={} starter-ready={}",discovery.packs,prepared->guns.size(),prepared->ammo.size(),discovery.skipped,prepared->starterReady);
            if(!prepared->starterReady)self->getLogger().warn("[registry] starter whitelist unavailable or overridden; starter disabled, regular loot remains active");
            budget=128;
            taczMod=mod;
            auto allowlist=self->getModDir()/"CUSTOM-CHEST-TABLES.txt";
            if(fs::is_regular_file(allowlist)&&fs::file_size(allowlist)<=65536){
                std::ifstream input(allowlist);std::string line;
                while(customTables.size()<128&&std::getline(input,line)){
                    if(!line.empty()&&line.back()=='\r')line.pop_back();
                    if(validLootPath(line)&&std::find(customTables.begin(),customTables.end(),line)==customTables.end())customTables.push_back(line);
                }
            }
            hooked=LootFillProbe::hook()==0;
            self->getLogger().info("TACZ Loot Integration 1.0.0-dev.4: EXPERIMENTAL writer hook={} guns={} ammo={} regular gun%={} ammo%={} full-stack=true matching=true custom-tables={}",hooked,prepared->guns.size(),prepared->ammo.size(),settings.gunChance,settings.ammoChance,customTables.size());
            return hooked;
        }catch(std::exception const& e){prepared.reset();self->getLogger().error("[loot-write] startup check failed: {}; inactive",e.what());return true;}
    }
    bool disable(){fault=true;if(hooked){LootFillProbe::unhook();hooked=false;}return true;}
    bool unload(){if(hooked)return false;prepared.reset();customTables.clear();taczMod.reset();self=nullptr;return true;}
};
} // namespace tli
LL_REGISTER_MOD(tli::Probe,tli::Probe::instance());
