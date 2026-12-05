// Read-only ABI/lifecycle probe. No loot is written in this development build.
#include <atomic>
#include <type_traits>
#include <string>
#include <memory>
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
namespace tli {
namespace {
std::atomic<unsigned> budget{64};
ll::mod::NativeMod* self=nullptr;
using FillSignature=void(*)(Level&,Container&,Random&,std::string const&,DimensionType,Actor*);
static_assert(std::is_same_v<decltype(&Util::LootTableUtils::fillContainer),FillSignature>,"SDK loot hook signature changed; review before proceeding");
LL_TYPE_STATIC_HOOK(LootFillProbe,ll::memory::HookPriority::Normal,Util::LootTableUtils,&Util::LootTableUtils::fillContainer,void,Level& level,Container& container,Random& random,std::string const& table,DimensionType dimension,Actor* actor){
    origin(level,container,random,table,dimension,actor);
    // For observation only: compare against the loader's server level, not a client renderer level.
    auto host=ll::service::getLevel();
    if(!host || &*host!=&level || !self || table.empty() || budget.load()==0)return;
    auto n=budget.load();
    while(n && !budget.compare_exchange_weak(n,n-1)){}
    if(n==0)return;
    int size=container.getContainerSize(),free=0;std::string marker;
    if(size>=0&&size<=54)for(int i=0;i<size;++i){auto const& item=container.getItem(i);if(item.isNull()){++free;continue;}auto name=item.getTypeName();if(name.starts_with("lootr:"))marker=name;}
    self->getLogger().info("[loot-probe] table={} slots={} free={} marker={} actor={} (read only)",table,size,free,marker,actor!=nullptr);
}
}
// Native factory candidate: intentionally never called by the probe. Compiling it validates
// the public SDK method declarations; runtime NBT / inventory transfer remains a later gate.
std::optional<ItemStack> makeCandidate(Reward const& r){
    if(r.id.empty()||r.count<1||r.count>64)return std::nullopt;
    if(r.kind==Kind::Gun && (r.count!=1||!validMode(r.mode)))return std::nullopt;
    ItemStack stack;stack.reinit(r.kind==Kind::Gun?"tacz:modern_kinetic_gun":"tacz:ammo",r.count,0);
    if(stack.isNull())return std::nullopt;
    auto tag=std::make_unique<CompoundTag>();
    if(r.kind==Kind::Ammo)(*tag)["AmmoId"]=StringTag{r.id};
    else{
        (*tag)["GunId"]=StringTag{r.id};(*tag)["GunFireMode"]=StringTag{r.mode};
        (*tag)["GunCurrentAmmoCount"]=IntTag{0};(*tag)["HasBulletInBarrel"]=ByteTag{0};
        if(r.heat)(*tag)["HeatAmount"]=FloatTag{0.f};
    }
    stack.setUserData(std::move(tag));return stack;
}
class Probe {
    bool hooked=false;
public:
    static Probe& instance(){static Probe p;return p;}
    bool load(){self=ll::mod::NativeMod::current().get();return self!=nullptr;}
    bool enable(){
        budget=64;
        if(!ll::mod::ModManagerRegistry::getInstance().hasMod("tacz")){
            self->getLogger().warn("TACZ not present in mod registry; probe inactive");return true;
        }
        hooked=LootFillProbe::hook()==0;
        self->getLogger().info("TACZ Loot Integration 1.0.0-dev.1: diagnostic only; hook={} ; no loot mutation",hooked);
        return hooked;
    }
    bool disable(){if(hooked){LootFillProbe::unhook();hooked=false;}return true;}
    bool unload(){if(hooked)return false;self=nullptr;return true;}
};
}
LL_REGISTER_MOD(tli::Probe,tli::Probe::instance());
