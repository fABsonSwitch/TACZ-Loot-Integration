// Release candidate: validate native call paths in disposable worlds before production use.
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
#include "mc/world/level/storage/loot/LootTable.h"
#include "mc/world/level/storage/loot/LootTableContext.h"
#include "mc/world/level/block/actor/ChestBlockActor.h"
#include "mc/world/level/dimension/DimensionType.h"
#include "mc/world/level/Level.h"
#include "mc/world/actor/Actor.h"
#include "mc/world/Container.h"
#include "mc/world/item/ItemStack.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/deps/nbt/CompoundTagVariant.h"
#include "mc/deps/nbt/StringTag.h"
#include "mc/deps/nbt/ByteTag.h"
#include "mc/deps/nbt/IntTag.h"
#include "mc/deps/nbt/FloatTag.h"
#include "loot.hpp"
#include "eligibility.hpp"
#include "mc/world/level/block/actor/RandomizableBlockActorContainerBase.h"
#include "mc/entity/components_json_legacy/ContainerComponent.h"
#include "mc/world/level/levelgen/feature/BonusChestFeature.h"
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
std::atomic<unsigned> traceBudget{256};
// Bounded first-event diagnostics for the standalone validation build, independent of debug config.
std::atomic<unsigned> validationBudget{24};
std::atomic<bool> fault{false};
// Scoped evidence from documented deferred-loot entry points.
thread_local DeferredClaim* pending=nullptr;
thread_local bool* bonusPlacement=nullptr;
struct PendingScope {
    DeferredClaim claim; DeferredClaim* previous;
    PendingScope(Level& level,Container& c,std::string_view table):claim{&level,&c,table},previous(pending){pending=&claim;}
    ~PendingScope(){pending=previous;}
};
thread_local bool insideFill=false;
struct FillGuard { FillGuard(){insideFill=true;} ~FillGuard(){insideFill=false;} };
using FillSignature=void(*)(Level&,Container&,Random&,std::string const&,DimensionType,Actor*);
static_assert(std::is_same_v<decltype(&Util::LootTableUtils::fillContainer),FillSignature>,"SDK loot hook signature changed");
bool logSample(){auto n=budget.load();while(n&&!budget.compare_exchange_weak(n,n-1)){}return n!=0;}
bool traceSample(){if(!config.debug)return false;auto n=traceBudget.load();while(n&&!traceBudget.compare_exchange_weak(n,n-1)){}return n!=0;}
bool validationSample(){auto n=validationBudget.load();while(n&&!validationBudget.compare_exchange_weak(n,n-1)){}return n!=0;}
bool ready(){return !insideFill&&!fault.load()&&prepared&&self;}
bool authority(Level& level){
    if(level.isClientSide()||level.getTearingDown())return false;
    auto mod=taczMod.lock();return mod&&mod->getState()==ll::mod::Mod::State::Enabled;
}
bool target(Container& container){
    using CT=SharedTypes::Legacy::ContainerType;
    auto t=container.mContainerType;
    return (t==CT::Container||t==CT::MinecartChest||t==CT::DataDrivenContainer||t==CT::ChestBoat) && supportedSlots(container.getContainerSize());
}
bool allowedTable(std::string_view table,bool proven){
    return allowedGeneratedPath(table,proven,settings.starter,config.vanilla,config.custom,
        std::find(customTables.begin(),customTables.end(),table)!=customTables.end())&&
        (canonicalLootTable(table)==bonusTable||settings.gunChance!=0||settings.ammoChance!=0);
}
// An explicit engine container-fill call with a conventional chest table or
// explicitly approved table is evidence of a loot transaction, not merely an
// empty/open chest. Ordinary inventory operations do not enter these fill hooks.
// Unconventional paths still require matched deferred provenance.
bool explicitContainerTable(std::string_view table){
    return validLootPath(table)&&(chestTable(table)||std::find(customTables.begin(),customTables.end(),table)!=customTables.end());
}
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
struct Vacancies {
    std::array<int,54> slots{};std::size_t used=0;
    std::size_t size() const{return used;}
    int operator[](std::size_t i) const{return slots[i];}
};
Vacancies vacancies(std::vector<ItemStack> const& slots,int minSlot){
    Vacancies out;for(int i=minSlot;i<int(slots.size());++i)if(empty(slots[i]))out.slots[out.used++]=i;return out;
}
// Only merge plain, identical vanilla items; never alter tools, tagged items, TACZ items,
// Lootr markers, or nonidentical aux values. Stage in copies before changing the container.
void compactVanilla(std::vector<ItemStack>& slots,int minSlot,int need,std::array<bool,54>& touched){
    int free=int(vacancies(slots,minSlot).size());
    for(int j=int(slots.size())-1;j>=minSlot&&free<need;--j){
        auto& donor=slots[j];if(empty(donor)||donor.mUserData)continue;
        auto name=donor.getTypeName();if(!name.starts_with("minecraft:")||!donor.isStackable())continue;
        for(int i=minSlot;i<j;++i){
            auto& target=slots[i];
            if(empty(target)||target.mUserData||!target.isStackable()||target.getTypeName()!=name||target.getAuxValue()!=donor.getAuxValue()||!target.hasSameUserData(donor))continue;
            int total=int(target.mCount)+int(donor.mCount);
            if(total>int(target.getMaxStackSize())||total>int(donor.getMaxStackSize()))continue;
            target.set(total);donor=ItemStack{};touched[i]=touched[j]=true;++free;break;
        }
    }
}
void writeLoot(Container& container,std::string const& table,FillEvidence evidence,bool direct=false){
    int size=container.getContainerSize();
    if(size!=evidence.slots||!supportedSlots(size))return;
    bool bonus=canonicalLootTable(table)==bonusTable;
    int free=0,first=-1,markers=0;std::string marker;bool existingTacz=false;
    for(int i=0;i<size;++i){auto const& item=container.getItem(i);if(empty(item)){++free;continue;}
        if(first<0)first=i;
        auto name=item.getTypeName();if(name.starts_with("lootr:")){marker=name;++markers;}
        if(name.starts_with("tacz:"))existingTacz=true;
    }
    evidence.after=size-free;evidence.markers=markers;evidence.markerMatches=markerMatches(table,marker);evidence.existingTacz=existingTacz;
    // An unscoped direct fill must have actually materialized loot into the
    // previously empty target. Never infer generation from emptiness or opening.
    const bool directProof=direct&&!evidence.deferred&&evidence.before==0&&evidence.after>0;
    if(directProof)evidence.deferred=true;
    auto eligibility=classify(evidence);
    bool lootr=eligibility==Eligibility::Lootr;
    auto contextName=directProof&&eligibility==Eligibility::Shared?std::string_view{"explicit-native-fill"}:reason(eligibility);
    if(direct&&validationSample())self->getLogger().info("[standalone-check] table={} before={} after={} markers={} eligible={} context={}",table,evidence.before,evidence.after,markers,eligibility==Eligibility::Shared||lootr,contextName);
    if(eligibility!=Eligibility::Shared&&!lootr){
        if(config.debug&&logSample())self->getLogger().info("[loot-write] skipped reason={} table={} actor={} marker={} deferred={} pending-table={} before={} after={} slots={}",reason(eligibility),table,evidence.actor,marker,evidence.deferred,pending?pending->table:std::string_view{},evidence.before,evidence.after,size);
        return;
    }
    if(config.debug&&logSample())self->getLogger().info("[loot-write] eligible context={} table={} actor={} marker={} before={} after={} slots={} gun%={} ammo%={}",reason(eligibility),table,evidence.actor,marker,evidence.before,evidence.after,size,settings.gunChance,settings.ammoChance);
    thread_local std::mt19937 rng(std::random_device{}());
    // Plan independently of space so bonus compaction can reserve space without rerolling.
    auto result=plan(*prepared,settings,true,bonus,false,size,rng);
    if(result.outcome!=Outcome::Ready){if(config.debug&&logSample())self->getLogger().info("[loot-write] no reward table={} free={} marker={}",table,free,marker);return;}
    std::vector<ItemStack> original;original.reserve(size);
    for(int i=0;i<size;++i)original.emplace_back(container.getItem(i));
    std::vector<ItemStack> proposed;std::array<bool,54> touched{};
    // Do not put newly injected items before the first original occupied slot in Lootr's
    // temporary chest: its hopper takes the first available item before the JS copy step.
    int minSlot=lootr?std::max(0,first+1):0;
    int need=int(result.rewards.size())+(lootr?1:0); // reserve a spare for hopper return
    auto freeSlots=vacancies(original,minSlot);
    // The common path needs only the original snapshot and at most two new stacks.
    // Copy the full inventory only when compaction is actually necessary.
    if(int(freeSlots.size())<need){proposed=original;compactVanilla(proposed,minSlot,need,touched);freeSlots=vacancies(proposed,minSlot);}
    // If a rare regular gun cannot fit alongside its ammo, prioritize the ammo.
    // Do not do this for starters: the pistol and ammunition are an atomic pair.
    auto fit=fitRewards(bonus,lootr,int(result.rewards.size()),int(freeSlots.size()));
    if(fit.dropGun){
        result.rewards.erase(result.rewards.begin());
        if(logSample())self->getLogger().warn("[loot-write] gun skipped to prioritize guaranteed ammo table={}",table);
    }
    if(!fit.rewards){if(logSample())self->getLogger().warn("[loot-write] insufficient space; no changes table={} free={} available={} need={}",table,free,freeSlots.size(),need);return;}
    if(config.debug&&logSample())self->getLogger().info("[loot-write] capacity table={} free={} available={} planned={} compacted={}",table,free,freeSlots.size(),result.rewards.size(),std::count(touched.begin(),touched.end(),true));
    std::vector<ItemStack> candidates;candidates.reserve(result.rewards.size());
    for(std::size_t i=0;i<result.rewards.size();++i){
        auto stack=makeCandidate(result.rewards[i]);
        if(!stack){
            if(logSample())self->getLogger().warn("[loot-write] native candidate rejected id={}",result.rewards[i].id);
            // A rejected gun must not poison every future chest; preserve pair semantics.
            if(!bonus&&i==0&&result.rewards.size()==2){
                result.rewards.erase(result.rewards.begin());
                auto ammo=makeCandidate(result.rewards.front());if(!ammo)return;
                candidates.push_back(std::move(*ammo));break;
            }
            return;
        }
        candidates.push_back(std::move(*stack));
    }
    for(std::size_t i=0;i<candidates.size();++i){auto slot=freeSlots[i];if(!proposed.empty())proposed[slot]=std::move(candidates[i]);touched[slot]=true;}
    auto expected=[&](int slot)->ItemStack const&{
        if(!proposed.empty())return proposed[slot];
        for(std::size_t i=0;i<candidates.size();++i)if(freeSlots[i]==slot)return candidates[i];
        return original[slot];
    };
    // Verify the source still matches the captured generation before writing anything.
    if(container.getContainerSize()!=size)return;
    for(int i=0;i<size;++i)if(!same(container.getItem(i),original[i])){
        if(logSample())self->getLogger().warn("[loot-write] container changed during preparation; skipped {}",table);return;
    }
    std::array<bool,54> attempted{};bool ok=true;
    try{
        for(int i=0;i<size;++i)if(touched[i]){if(container.getContainerSize()!=size){ok=false;break;}attempted[i]=true;container.setItem(i,expected(i));}
        if(container.getContainerSize()!=size)ok=false;
        if(ok)for(int i=0;i<size;++i)if(!same(container.getItem(i),expected(i))){ok=false;break;}
    }catch(...){ok=false;}
    if(!ok){
        fault=true;bool restored=true;
        try{if(container.getContainerSize()!=size)restored=false;
            else{for(int i=0;i<size;++i)if(attempted[i]){if(container.getContainerSize()!=size){restored=false;break;}container.setItem(i,original[i]);}
            if(container.getContainerSize()!=size)restored=false;
            if(restored)for(int i=0;i<size;++i)if(!same(container.getItem(i),original[i]))restored=false;}
        }catch(...){restored=false;}
        self->getLogger().error("[loot-write] readback failed table={} rollback={} writer disabled; do not use this test world",table,restored);return;
    }
    if((config.debug&&logSample())||(direct&&validationSample()))for(auto const& reward:result.rewards)self->getLogger().info("[loot-write] ADDED table={} id={} count={} marker={} actor={} context={} (native readback passed; final sync not verified)",table,reward.id,reward.count,marker,evidence.actor,contextName);
}
// A separate, bounded snapshot is used only for deferred scopes. It is not a scan of the world.
int occupied(Container& c){int n=0;auto size=c.getContainerSize();if(!supportedSlots(size))return -1;for(int i=0;i<size;++i)if(!empty(c.getItem(i)))++n;return n;}
FillEvidence capture(Container& c,bool deferred,bool actor){
    FillEvidence e;e.host=true;e.path=true;e.deferred=deferred;e.actor=actor;e.slots=c.getContainerSize();
    e.entityChest=c.mContainerType==SharedTypes::Legacy::ContainerType::MinecartChest;
    try{if(supportedSlots(e.slots))e.before=occupied(c);}catch(...){e.before=-1;}return e;
}
// Known concrete filling containers expose their actual slot vector in the
// pinned SDK. Avoid virtual reads that could unpack deferred loot early.
FillEvidence captureKnown(FillingContainer& c,bool actor){
    FillEvidence e;e.host=true;e.path=true;e.deferred=true;e.actor=actor;e.slots=c.getContainerSize();
    e.entityChest=c.mContainerType==SharedTypes::Legacy::ContainerType::MinecartChest;
    auto const& items=c.mItems.get();
    if(!supportedSlots(e.slots)||items.size()!=static_cast<std::size_t>(e.slots)){e.before=-1;return e;}
    for(auto const& item:items)if(!empty(item))++e.before;
    return e;
}
void finish(Container& c,std::string const& table,FillEvidence e,char const* source,bool direct=false){
    if(traceSample())self->getLogger().info("[trace] finish source={} table={} deferred={} before={} slots={} repeated={}",source,table,e.deferred,e.before,e.slots,e.repeated);
    if(e.repeated||e.before||!supportedSlots(e.slots)||fault.load()){
        if(direct&&validationSample())self->getLogger().info("[standalone-check] skipped source={} table={} before={} slots={} repeated={}",source,table,e.before,e.slots,e.repeated);
        return;
    }
    try{writeLoot(c,table,e,direct);}catch(std::exception const& ex){fault=true;self->getLogger().error("[loot-write] exception {}; writer disabled",ex.what());}catch(...){fault=true;self->getLogger().error("[loot-write] unknown exception; writer disabled");}
}
// If the engine bypassed both fill hooks, a consumed deferred table in the SAME
// container is an alternative generation proof. Require nonempty generated output
// here to avoid confusing a discarded/invalid table with materialized loot.
void finishDeferred(PendingScope& scope,Container& c,std::string const& table,FillEvidence e,bool consumed,char const* source){
    if(traceSample())self->getLogger().info("[trace] deferred-return source={} table={} consumed={} claimed={} before={}",source,table,consumed,scope.claim.claimed,e.before);
    if(!canFinishDeferred(scope.claim,consumed,e.before)||!target(c)||!allowedTable(table,true)||fault.load())return;
    FillGuard guard;
    try{if(occupied(c)<=0)return;
    if(scope.claim.claim())finish(c,table,e,source);}catch(...){fault=true;self->getLogger().error("[loot-write] deferred fallback exception; writer disabled");}
}
// Signatures from the pinned v26.60.12 headers, not private offsets.
using BlockUnpackSignature=void(RandomizableBlockActorContainerBase::*)(Level&,Container&,DimensionType,Actor*);
static_assert(std::is_same_v<decltype(&RandomizableBlockActorContainerBase::unPackLootTable),BlockUnpackSignature>);
LL_TYPE_INSTANCE_HOOK(BlockUnpackProbe,ll::memory::HookPriority::Normal,RandomizableBlockActorContainerBase,&RandomizableBlockActorContainerBase::unPackLootTable,void,Level& level,Container& container,DimensionType dimension,Actor* actor){
    // Copy before the engine clears its deferred table. A same-container nested
    // call must not create a second claim for the same generation.
    if(insideFill||fault.load()||!prepared||!self||(pending&&pending->level==&level&&pending->container==&container)){
        origin(level,container,dimension,actor);return;
    }
    if(mLootTable.get().empty()){origin(level,container,dimension,actor);return;}
    auto const table=mLootTable.get();
    if(!authority(level)||!target(container)||!allowedTable(table,true)){origin(level,container,dimension,actor);return;}
    PendingScope scope(level,container,table);
    FillEvidence e;{FillGuard guard;e=capture(container,true,actor!=nullptr);}
    if(traceSample())self->getLogger().info("[trace] block-unpack table={} before={}",table,e.before);
    // getItem must not have consumed the deferred table during the snapshot.
    if(mLootTable.get()!=table){scope.claim.claim();if(traceSample())self->getLogger().warn("[trace] deferred table changed during snapshot table={}",table);origin(level,container,dimension,actor);return;}
    origin(level,container,dimension,actor);
    finishDeferred(scope,container,table,e,mLootTable.get().empty(),"block-unpack-post");
}
// MCNAPI declarations exist in the headers but are not imported by the
// client import library. Resolve the real MSVC symbols at runtime instead.
// Windows x64 member calls pass the explicit this pointer as the first argument.
using EntityUnpackSignature=void(ContainerComponent::*)(Level&,DimensionType,Actor&);
static_assert(std::is_same_v<decltype(&ContainerComponent::unpackLootTable),EntityUnpackSignature>);
constexpr ll::memory::SymbolView entityUnpackSymbol{"?unpackLootTable@ContainerComponent@@QEAAXAEAVLevel@@UDimensionType@@AEAVActor@@@Z"};
LL_STATIC_HOOK(EntityUnpackProbe,ll::memory::HookPriority::Normal,entityUnpackSymbol,void,ContainerComponent* component,Level& level,DimensionType dimension,Actor& owner){
    if(!component||insideFill||fault.load()||!prepared||!self){origin(component,level,dimension,owner);return;}
    Container& container=component->mContainer.get();
    if(pending&&pending->level==&level&&pending->container==&container){origin(component,level,dimension,owner);return;}
    if(component->mLootTable.get().empty()){origin(component,level,dimension,owner);return;}
    auto const table=component->mLootTable.get();
    if(!authority(level)||!target(container)||!allowedTable(table,true)){origin(component,level,dimension,owner);return;}
    PendingScope scope(level,container,table);
    FillEvidence e;{FillGuard guard;e=captureKnown(component->mContainer.get(),true);}
    if(traceSample())self->getLogger().info("[trace] entity-unpack table={} before={}",table,e.before);
    if(component->mLootTable.get()!=table){scope.claim.claim();origin(component,level,dimension,owner);return;}
    origin(component,level,dimension,owner);
    finishDeferred(scope,container,table,e,component->mLootTable.get().empty(),"entity-unpack-post");
}
// Pinned SDK declares openContainer MCAPI (unpackLootTable is MCNAPI).
// Fall back to a narrow interaction scope for entity deferred loot when the
// direct unpack symbol is unavailable. No item insertion outside LootFillProbe.
using EntityOpenSignature=bool(ContainerComponent::*)(Actor&,Player&);
static_assert(std::is_same_v<decltype(&ContainerComponent::openContainer),EntityOpenSignature>);
LL_TYPE_INSTANCE_HOOK(EntityOpenProbe,ll::memory::HookPriority::Normal,ContainerComponent,&ContainerComponent::openContainer,bool,Actor& owner,Player& player){
    if(insideFill||fault.load()||!prepared||!self||mLootTable.get().empty())return origin(owner,player);
    auto* ownerLevel=owner.mLevel;
    auto* host=ownerLevel?ownerLevel->asLevel():nullptr;
    if(!host)return origin(owner,player);
    Container& container=mContainer.get();
    if(pending&&pending->level==host&&pending->container==&container)return origin(owner,player);
    auto const table=mLootTable.get();
    if(!authority(*host)||!target(container)||!allowedTable(table,true))return origin(owner,player);
    PendingScope scope(*host,container,table);
    FillEvidence e;{FillGuard guard;e=captureKnown(mContainer.get(),true);}
    if(traceSample())self->getLogger().info("[trace] entity-open table={} before={}",table,e.before);
    if(mLootTable.get()!=table){scope.claim.claim();return origin(owner,player);}
    auto result=origin(owner,player);
    if(result)finishDeferred(scope,container,table,e,mLootTable.get().empty(),"entity-open-post");
    return result;
}
// Chest-specific open path for builds that inline the base unpack function.
// Only an existing deferred LootTable is eligible; opening ordinary storage never rolls.
using ChestOpenSignature=void(ChestBlockActor::*)(Actor&);
static_assert(std::is_same_v<decltype(&ChestBlockActor::$startOpen),ChestOpenSignature>);
LL_TYPE_INSTANCE_HOOK(ChestOpenProbe,ll::memory::HookPriority::Normal,ChestBlockActor,&ChestBlockActor::$startOpen,void,Actor& actor){
    if(!ready()||mLootTable.get().empty()){origin(actor);return;}
    auto* actorLevel=actor.mLevel;
    auto* host=actorLevel?actorLevel->asLevel():nullptr;
    Container& container=static_cast<Container&>(*this);
    if(!host||!authority(*host)||!target(container)||(pending&&pending->level==host&&pending->container==&container)){origin(actor);return;}
    auto const table=mLootTable.get();
    if(!allowedTable(table,true)){origin(actor);return;}
    PendingScope scope(*host,container,table);
    FillEvidence e;{FillGuard guard;e=captureKnown(static_cast<FillingContainer&>(*this),true);}
    if(traceSample())self->getLogger().info("[trace] chest-open table={} before={}",table,e.before);
    if(mLootTable.get()!=table){scope.claim.claim();origin(actor);return;}
    origin(actor);
    finishDeferred(scope,container,table,e,mLootTable.get().empty(),"chest-open-post");
}
// Use the actual virtual implementation symbol, not the generated $place thunk.
// The compiler-generated decorated name corresponds to the pinned SDK signature.
using BonusPlaceSignature=bool(BonusChestFeature::*)(BlockSource&,BlockPos const&,Random&) const;
static_assert(std::is_same_v<decltype(&BonusChestFeature::place),BonusPlaceSignature>);
constexpr ll::memory::SymbolView bonusPlaceSymbol{"?place@BonusChestFeature@@UEBA_NAEAVBlockSource@@AEBVBlockPos@@AEAVRandom@@@Z"};
LL_STATIC_HOOK(BonusPlaceProbe,ll::memory::HookPriority::Normal,bonusPlaceSymbol,bool,BonusChestFeature const* feature,BlockSource& region,BlockPos const& pos,Random& random){
    if(insideFill||bonusPlacement||fault.load()||!prepared||!self)return origin(feature,region,pos,random);
    bool claimed=false;
    struct Scope{bool* old;explicit Scope(bool& value):old(bonusPlacement){bonusPlacement=&value;}~Scope(){bonusPlacement=old;}} scope(claimed);
    return origin(feature,region,pos,random);
}
// The same pinned header also declares _place as a distinct nonvirtual member.
// This alternate name was independently derived with Clang's MSVC target.
// Resolve only if the primary placement hook is unavailable; no guessed address.
static_assert(std::is_same_v<decltype(&BonusChestFeature::_place),BonusPlaceSignature>);
constexpr ll::memory::SymbolView bonusInternalSymbol{"?_place@BonusChestFeature@@QEBA_NAEAVBlockSource@@AEBVBlockPos@@AEAVRandom@@@Z"};
LL_STATIC_HOOK(BonusInternalProbe,ll::memory::HookPriority::Normal,bonusInternalSymbol,bool,BonusChestFeature const* feature,BlockSource& region,BlockPos const& pos,Random& random){
    if(insideFill||bonusPlacement||fault.load()||!prepared||!self)return origin(feature,region,pos,random);
    bool claimed=false;
    struct Scope{bool* old;explicit Scope(bool& value):old(bonusPlacement){bonusPlacement=&value;}~Scope(){bonusPlacement=old;}} scope(claimed);
    return origin(feature,region,pos,random);
}
// LootTable::fill is an imported lower-level materialization entry point.
// It handles native callers that bypass the utility wrapper. The enclosing
// utility hook owns the transaction when it is active; never inject twice.
using TableFillSignature=void(LootTable::*)(Container&,Random&,LootTableContext&);
static_assert(std::is_same_v<decltype(&LootTable::fill),TableFillSignature>);
LL_TYPE_INSTANCE_HOOK(TableFillProbe,ll::memory::HookPriority::Normal,LootTable,&LootTable::fill,void,Container& container,Random& random,LootTableContext& context){
    if(!ready()){origin(container,random,context);return;}
    auto* level=context.mLevel;
    auto* host=level?level->asLevel():nullptr;
    if(!host||!authority(*host)||!target(container)){
        if(traceSample())self->getLogger().info("[trace] table-fill rejected host-or-container table={}",mDir.get());
        origin(container,random,context);return;
    }
    bool scoped=pending&&pending->level==host&&pending->container==&container;
    // mDir may be a directory rather than a full identifier. The exact deferred
    // table is authoritative only for the matched container within its scope.
    auto const& dir=mDir.get();
    if(scoped&&validLootPath(dir)&&!sameLootTable(dir,pending->table)){
        // A mismatch must not consume the outer deferred claim. Its post-return
        // fallback can still prove that the correct table was consumed.
        if(traceSample())self->getLogger().info("[trace] table-fill mismatched deferred={} actual={}",pending->table,dir);
        origin(container,random,context);return;
    }
    std::string_view path=scoped?pending->table:std::string_view(dir);
    bool bonus=canonicalLootTable(path)==bonusTable&&bonusPlacement;
    bool direct=!scoped&&!bonus&&explicitContainerTable(path)&&context.mKilledActor==nullptr&&context.mDeathSource==nullptr;
    if(traceSample())self->getLogger().info("[trace] table-fill table={} dir={} scoped={} bonus-scope={} source-block={}",path,dir,scoped,bonus,context.mSourceBlockActor!=nullptr);
    if(!allowedTable(path,scoped||bonus)){origin(container,random,context);return;}
    std::string table(path);
    FillGuard guard;
    auto e=capture(container,scoped||bonus,context.mKillerPlayer!=nullptr||context.mKilledActor!=nullptr);
    if(scoped)e.repeated=!pending->claim();
    if(bonus){e.repeated=e.repeated||*bonusPlacement;*bonusPlacement=true;}
    origin(container,random,context);
    finish(container,table,e,"table-fill",direct);
}
LL_TYPE_STATIC_HOOK(LootFillProbe,ll::memory::HookPriority::Normal,Util::LootTableUtils,&Util::LootTableUtils::fillContainer,void,Level& level,Container& container,Random& random,std::string const& table,DimensionType dimension,Actor* actor){
    if(!ready()){origin(level,container,random,table,dimension,actor);return;}
    bool scoped=pending&&pending->level==&level&&pending->container==&container;
    bool deferred=scoped&&sameLootTable(pending->table,table);
    bool bonus=canonicalLootTable(table)==bonusTable&&bonusPlacement;
    bool direct=!scoped&&!bonus&&explicitContainerTable(table);
    if(traceSample())self->getLogger().info("[trace] utility-fill table={} scoped={} matched={} bonus-scope={} actor={}",table,scoped,deferred,bonus,actor!=nullptr);
    if(scoped&&!deferred){origin(level,container,random,table,dimension,actor);return;}
    if(!allowedTable(table,deferred||bonus)||!authority(level)||!target(container)){
        if(traceSample())self->getLogger().info("[trace] utility-fill rejected path/authority/type table={}",table);
        origin(level,container,random,table,dimension,actor);return;
    }
    FillGuard guard;
    auto e=capture(container,deferred||bonus,actor!=nullptr);
    if(deferred)e.repeated=!pending->claim();
    if(bonus){e.repeated=e.repeated||*bonusPlacement;*bonusPlacement=true;}
    origin(level,container,random,table,dimension,actor);
    finish(container,table,e,"utility-fill",direct);
}
} // namespace
class Probe {
    bool hooked=false, blockHooked=false, entityHooked=false, bonusHooked=false, entityOpenHooked=false, bonusInternalHooked=false, tableFillHooked=false, chestOpenHooked=false;
public:
    static Probe& instance(){static Probe p;return p;}
    bool load(){self=ll::mod::NativeMod::current().get();return self!=nullptr;}
    bool enable(){
        if(hooked)return true;
        budget=128;traceBudget=256;validationBudget=24;fault=false;settings=Settings{};customTables.clear();
        try{
            auto mod=ll::mod::ModManagerRegistry::getInstance().getMod("tacz");
            if(!mod||!mod->getManifest().version||(*mod->getManifest().version!=ll::data::Version{"1.2.0-beta.1"}&&*mod->getManifest().version!=ll::data::Version{"1.2.0-beta.3"})){
                self->getLogger().warn("[loot-write] TACZ metadata/NBT contract not validated for this version; inactive");return true;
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
            blockHooked=BlockUnpackProbe::hook()==0;
            chestOpenHooked=ChestOpenProbe::hook()==0;
            tableFillHooked=TableFillProbe::hook()==0;
            entityHooked=entityUnpackSymbol.resolve(true)!=nullptr && EntityUnpackProbe::hook()==0;
            if(!entityHooked)entityOpenHooked=EntityOpenProbe::hook()==0;
            bonusHooked=bonusPlaceSymbol.resolve(true)!=nullptr && BonusPlaceProbe::hook()==0;
            if(!bonusHooked)bonusInternalHooked=bonusInternalSymbol.resolve(true)!=nullptr && BonusInternalProbe::hook()==0;
            hooked=LootFillProbe::hook()==0;
            if(!hooked){disable();self->getLogger().error("[loot-write] main hook unavailable; inactive");return false;}
            self->getLogger().info("[loot-write] provenance hooks block={} entity={} bonus={} entity-open-fallback={} bonus-internal-fallback={}",blockHooked,entityHooked,bonusHooked,entityOpenHooked,bonusInternalHooked);
            if(!entityHooked&&!entityOpenHooked)self->getLogger().warn("[loot-write] optional entity-unpack symbol/hook unavailable; unmarked entity fills may be skipped");
            if(!bonusHooked&&!bonusInternalHooked)self->getLogger().warn("[loot-write] optional bonus-placement symbol/hook unavailable; direct unmarked bonus fills may be skipped");
            if(!tableFillHooked)self->getLogger().warn("[loot-write] lower table-fill hook unavailable; direct materialization may be missed");
            if(!chestOpenHooked)self->getLogger().warn("[loot-write] chest-open scope unavailable; inlined deferred paths may be missed");
            if(!blockHooked)self->getLogger().warn("[loot-write] deferred block hook unavailable; unmarked block fills may be skipped");
            self->getLogger().info("TACZ Loot Integration 1.0.0-rc.3 beta.3 compatibility candidate: writer hook={} lower-fill={} chest-open={} guns={} ammo={} regular gun%={} ammo%={} starter={} standard={} custom={} debug={} custom-tables={}",hooked,tableFillHooked,chestOpenHooked,prepared->guns.size(),prepared->ammo.size(),settings.gunChance,settings.ammoChance,settings.starter,config.vanilla,config.custom,config.debug,customTables.size());
            return hooked;
        }catch(std::exception const& e){disable();prepared.reset();self->getLogger().error("[loot-write] startup check failed: {}; inactive",e.what());return true;}
    }
    bool disable(){fault=true;if(hooked){LootFillProbe::unhook();hooked=false;}if(tableFillHooked){TableFillProbe::unhook();tableFillHooked=false;}if(chestOpenHooked){ChestOpenProbe::unhook();chestOpenHooked=false;}if(bonusInternalHooked){BonusInternalProbe::unhook();bonusInternalHooked=false;}if(bonusHooked){BonusPlaceProbe::unhook();bonusHooked=false;}if(entityOpenHooked){EntityOpenProbe::unhook();entityOpenHooked=false;}if(entityHooked){EntityUnpackProbe::unhook();entityHooked=false;}if(blockHooked){BlockUnpackProbe::unhook();blockHooked=false;}return true;}
    bool unload(){if(hooked||blockHooked||entityHooked||bonusHooked||entityOpenHooked||bonusInternalHooked||tableFillHooked||chestOpenHooked)return false;prepared.reset();customTables.clear();taczMod.reset();self=nullptr;return true;}
};
} // namespace tli
LL_REGISTER_MOD(tli::Probe,tli::Probe::instance());
