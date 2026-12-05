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
namespace tli {
namespace {
namespace fs=std::filesystem;
ll::mod::NativeMod* self=nullptr;
std::weak_ptr<ll::mod::Mod> taczMod;
std::unique_ptr<Prepared> prepared;
Settings settings;
std::vector<std::string> customTables;
std::atomic<unsigned> budget{128};
std::atomic<bool> fault{false};
thread_local bool insideFill=false;
struct FillGuard { FillGuard(){insideFill=true;} ~FillGuard(){insideFill=false;} };
using FillSignature=void(*)(Level&,Container&,Random&,std::string const&,DimensionType,Actor*);
static_assert(std::is_same_v<decltype(&Util::LootTableUtils::fillContainer),FillSignature>,"SDK loot hook signature changed");
// Exact default pack metadata, excluding 18 guns with OEM default attachments.
static Registry defaultRegistry() { return Registry{ {
    {"tacz:aa12","tacz:12g","SEMI",false},
    {"tacz:ai_awp","tacz:338","SEMI",false},
    {"tacz:ak12","tacz:545x39","AUTO",false},
    {"tacz:ak74m","tacz:545x39","AUTO",false},
    {"tacz:aug","tacz:556x45","AUTO",false},
    {"tacz:b93r","tacz:9mm","BURST",false},
    {"tacz:cz75","tacz:9mm","AUTO",false},
    {"tacz:db_long","tacz:12g","SEMI",false},
    {"tacz:deagle","tacz:50ae","SEMI",false},
    {"tacz:deagle_golden","tacz:357mag","SEMI",false},
    {"tacz:fn_evolys","tacz:308","AUTO",false},
    {"tacz:fn_fal","tacz:308","SEMI",false},
    {"tacz:g36k","tacz:556x45","AUTO",false},
    {"tacz:glock_17","tacz:9mm","SEMI",false},
    {"tacz:hk416d","tacz:556x45","AUTO",false},
    {"tacz:hk_mk23","tacz:45acp","SEMI",false},
    {"tacz:kar98","tacz:792x57","SEMI",false},
    {"tacz:lonetrail","tacz:30_06","SEMI",false},
    {"tacz:m1014","tacz:12g","SEMI",false},
    {"tacz:m107","tacz:50bmg","SEMI",false},
    {"tacz:m16a1","tacz:556x45","AUTO",false},
    {"tacz:m16a4","tacz:556x45","BURST",false},
    {"tacz:m1866","tacz:45acp","AUTO",false},
    {"tacz:m1897","tacz:12g","AUTO",false},
    {"tacz:m1911","tacz:45acp","SEMI",false},
    {"tacz:m249","tacz:556x45","AUTO",false},
    {"tacz:m320","tacz:40mm","SEMI",false},
    {"tacz:m700","tacz:30_06","SEMI",false},
    {"tacz:m870","tacz:12g","SEMI",false},
    {"tacz:m95","tacz:50bmg","SEMI",false},
    {"tacz:m9a4","tacz:9mm","SEMI",false},
    {"tacz:minigun","tacz:308","AUTO",true},
    {"tacz:mk14","tacz:308","SEMI",false},
    {"tacz:mrad","tacz:338","SEMI",false},
    {"tacz:p320","tacz:45acp","SEMI",false},
    {"tacz:p90","tacz:57x28","AUTO",false},
    {"tacz:pkm","tacz:762x54","AUTO",false},
    {"tacz:qbz_191","tacz:58x42","AUTO",false},
    {"tacz:qbz_95","tacz:58x42","AUTO",false},
    {"tacz:qr_24","tacz:545x39","AUTO",false},
    {"tacz:rhino357","tacz:357mag","SEMI",false},
    {"tacz:rpg7","tacz:rpg_rocket","SEMI",false},
    {"tacz:scar_mk20","tacz:308","SEMI",false},
    {"tacz:spas_12","tacz:12g","SEMI",false},
    {"tacz:spr15hb","tacz:556x45","SEMI",false},
    {"tacz:springfield1873","tacz:45_70","SEMI",false},
    {"tacz:taurus500","tacz:500mag","SEMI",false},
    {"tacz:taurus943","tacz:22wmr","SEMI",false},
    {"tacz:tec_9","tacz:9mm","AUTO",false},
    {"tacz:timeless50","tacz:50ae","SEMI",false},
    {"tacz:type_81","tacz:762x39","AUTO",false},
    {"tacz:ump45","tacz:45acp","AUTO",false},
}, {
    {"tacz:12g",36},
    {"tacz:22wmr",64},
    {"tacz:300blk",50},
    {"tacz:308",48},
    {"tacz:30_06",36},
    {"tacz:338",30},
    {"tacz:357mag",48},
    {"tacz:40mm",6},
    {"tacz:45_70",48},
    {"tacz:45acp",60},
    {"tacz:46x30",60},
    {"tacz:500mag",42},
    {"tacz:50ae",48},
    {"tacz:50bmg",30},
    {"tacz:545x39",60},
    {"tacz:556x45",60},
    {"tacz:57x28",60},
    {"tacz:58x42",60},
    {"tacz:68x51fury",60},
    {"tacz:762x25",60},
    {"tacz:762x39",60},
    {"tacz:762x54",60},
    {"tacz:792x57",36},
    {"tacz:9mm",60},
    {"tacz:rpg_rocket",6},
} }; }
struct FileFingerprint { const char* relative; std::uint64_t size, hash; };
static constexpr FileFingerprint packFiles[] = {
    {"data/tacz/data/guns/aa12_data.json",2569ULL,0x3baa22e897dd42cdULL},
    {"data/tacz/data/guns/ai_awp_data.json",2944ULL,0xbb8609a9813f6b8bULL},
    {"data/tacz/data/guns/ak12_data.json",2761ULL,0x178945cac0a59a8eULL},
    {"data/tacz/data/guns/ak47_data.json",13484ULL,0xdc428a7d940e1ea3ULL},
    {"data/tacz/data/guns/ak74m_data.json",2875ULL,0xe2de67d5bf9dec00ULL},
    {"data/tacz/data/guns/aug_data.json",3629ULL,0xab0c4687b62fe455ULL},
    {"data/tacz/data/guns/b93r_data.json",2612ULL,0xe8857f883a8261afULL},
    {"data/tacz/data/guns/cz75_data.json",1731ULL,0x2475e448d8749160ULL},
    {"data/tacz/data/guns/db_long_data.json",2462ULL,0xebe8f5f8b8a951d3ULL},
    {"data/tacz/data/guns/db_short_data.json",3711ULL,0x98606daf82438566ULL},
    {"data/tacz/data/guns/deagle_data.json",2522ULL,0x1d7e585176ebf2a2ULL},
    {"data/tacz/data/guns/deagle_golden_data.json",2604ULL,0xf3fa30cb35590613ULL},
    {"data/tacz/data/guns/fn_evolys_data.json",2572ULL,0x5159912ac5155be5ULL},
    {"data/tacz/data/guns/fn_fal_data.json",3198ULL,0x74389fba4793d27bULL},
    {"data/tacz/data/guns/g36k_data.json",3082ULL,0x11a30ebeb1fb23b4ULL},
    {"data/tacz/data/guns/glock_17_data.json",2311ULL,0x0990ea93edde9bddULL},
    {"data/tacz/data/guns/hcar_data.json",3925ULL,0x63311eeece1eea01ULL},
    {"data/tacz/data/guns/hk416d_data.json",3248ULL,0xe27fbef2e292fa59ULL},
    {"data/tacz/data/guns/hk_g3_data.json",3675ULL,0x471ac425822731abULL},
    {"data/tacz/data/guns/hk_mk23_data.json",3185ULL,0xbaffcb97af063579ULL},
    {"data/tacz/data/guns/hk_mp5a5_data.json",3684ULL,0x8c520fb98416a5e9ULL},
    {"data/tacz/data/guns/hk_mp7a1_data.json",2968ULL,0x44b473ad0165c18eULL},
    {"data/tacz/data/guns/hm50b_data.json",2674ULL,0x6355b90fb1be1625ULL},
    {"data/tacz/data/guns/kar98_data.json",3085ULL,0x5158c5caa42b32d8ULL},
    {"data/tacz/data/guns/lonetrail_data.json",2755ULL,0xf6f9ce5ccfcc5eaaULL},
    {"data/tacz/data/guns/m1014_data.json",2816ULL,0x060b728bf8148136ULL},
    {"data/tacz/data/guns/m107_data.json",3132ULL,0xa3709094cb1eb3daULL},
    {"data/tacz/data/guns/m16a1_data.json",2751ULL,0xa98cd2835e8d7b7fULL},
    {"data/tacz/data/guns/m16a4_data.json",2647ULL,0xa7d075373e67b10fULL},
    {"data/tacz/data/guns/m1866_data.json",2369ULL,0x36a4357a355b8309ULL},
    {"data/tacz/data/guns/m1897_data.json",3196ULL,0xb9e92891208f3afbULL},
    {"data/tacz/data/guns/m1911_data.json",1721ULL,0xaca9cbc53a934fc7ULL},
    {"data/tacz/data/guns/m249_data.json",2554ULL,0x096a1ad2334f20beULL},
    {"data/tacz/data/guns/m320_data.json",2210ULL,0x576f03fb93b09f17ULL},
    {"data/tacz/data/guns/m4a1_data.json",4919ULL,0x5a850e8ca7a50f88ULL},
    {"data/tacz/data/guns/m700_data.json",2804ULL,0x471a1f3a89f99aa5ULL},
    {"data/tacz/data/guns/m870_data.json",3024ULL,0xe4f7559be83f7b4fULL},
    {"data/tacz/data/guns/m95_data.json",3214ULL,0xd2908289eed44091ULL},
    {"data/tacz/data/guns/m9a4_data.json",2608ULL,0xa6187a1acb4a4512ULL},
    {"data/tacz/data/guns/mcx_spear_lt_data.json",3389ULL,0x485843704b9d2f54ULL},
    {"data/tacz/data/guns/minigun_data.json",2880ULL,0xb4a244e637863166ULL},
    {"data/tacz/data/guns/mk14_data.json",3087ULL,0xabf28385fff95bafULL},
    {"data/tacz/data/guns/mk18_data.json",3938ULL,0x352e850629225937ULL},
    {"data/tacz/data/guns/mrad_data.json",3351ULL,0x9ffb33519bc05da0ULL},
    {"data/tacz/data/guns/p320_data.json",1704ULL,0x1861687f56a921c4ULL},
    {"data/tacz/data/guns/p90_data.json",3172ULL,0x7fa08d5b71b0febaULL},
    {"data/tacz/data/guns/pkm_data.json",2590ULL,0x85ed700f4f6e3d68ULL},
    {"data/tacz/data/guns/qbz_191_data.json",3039ULL,0xf219dbd6e1f18000ULL},
    {"data/tacz/data/guns/qbz_95_data.json",2571ULL,0xe8376032ec9df136ULL},
    {"data/tacz/data/guns/qr_24_data.json",3972ULL,0xb027cc7b91471ecbULL},
    {"data/tacz/data/guns/rhino357_data.json",3350ULL,0x05f92e872803db1bULL},
    {"data/tacz/data/guns/rpg7_data.json",2323ULL,0x760e6571f623c43dULL},
    {"data/tacz/data/guns/rpk_data.json",6069ULL,0x1bacdde84e58cb79ULL},
    {"data/tacz/data/guns/scar_h_data.json",3753ULL,0x0018e7e96c46b1f6ULL},
    {"data/tacz/data/guns/scar_l_data.json",3598ULL,0x85724ed73b5d15a1ULL},
    {"data/tacz/data/guns/scar_mk20_data.json",3456ULL,0xb2bfc4498cab1eaaULL},
    {"data/tacz/data/guns/sks_tactical_data.json",3332ULL,0x3abcb4791f7f29ffULL},
    {"data/tacz/data/guns/spas_12_data.json",3485ULL,0x60a09171b0b2738bULL},
    {"data/tacz/data/guns/spr15hb_data.json",3547ULL,0x70f16a1462f4fd32ULL},
    {"data/tacz/data/guns/springfield1873_data.json",3270ULL,0xe26bb5ab64d97080ULL},
    {"data/tacz/data/guns/svd_data.json",3678ULL,0x1c2212fcc177c3d6ULL},
    {"data/tacz/data/guns/taurus500_data.json",3373ULL,0xf69ff21f31c0dba2ULL},
    {"data/tacz/data/guns/taurus943_data.json",3338ULL,0x8907bb67c33a69fcULL},
    {"data/tacz/data/guns/tec_9_data.json",2615ULL,0x882c3a513fd27348ULL},
    {"data/tacz/data/guns/timeless50_data.json",2360ULL,0x984142b696837df4ULL},
    {"data/tacz/data/guns/type_81_data.json",3386ULL,0x6b1a908541e14569ULL},
    {"data/tacz/data/guns/ump45_data.json",2607ULL,0x84a78eedf7e1608cULL},
    {"data/tacz/data/guns/urgi_data.json",5130ULL,0x5b6fa00d2aadc492ULL},
    {"data/tacz/data/guns/uzi_data.json",2813ULL,0x183e52f3c06ce19dULL},
    {"data/tacz/data/guns/vector45_data.json",3001ULL,0xb5f5b54ba390a90bULL},
    {"data/tacz/index/ammo/12g.json",111ULL,0xf15826706384cb70ULL},
    {"data/tacz/index/ammo/22wmr.json",111ULL,0x6c52c27df693f3c7ULL},
    {"data/tacz/index/ammo/300blk.json",117ULL,0xde216ab488464974ULL},
    {"data/tacz/index/ammo/308.json",111ULL,0x3617f28747ba3ccaULL},
    {"data/tacz/index/ammo/30_06.json",111ULL,0xcaac379c9f3fb132ULL},
    {"data/tacz/index/ammo/338.json",107ULL,0x1b69bb73dcb74d60ULL},
    {"data/tacz/index/ammo/357mag.json",113ULL,0x571122fd87917badULL},
    {"data/tacz/index/ammo/40mm.json",106ULL,0x312369e9d5769e0fULL},
    {"data/tacz/index/ammo/45_70.json",111ULL,0x0daa7bf94f4d6c4fULL},
    {"data/tacz/index/ammo/45acp.json",115ULL,0xb2986d40dd0a2025ULL},
    {"data/tacz/index/ammo/46x30.json",115ULL,0x9b011b64f0dc4be6ULL},
    {"data/tacz/index/ammo/500mag.json",113ULL,0x00de180aca5f4a73ULL},
    {"data/tacz/index/ammo/50ae.json",109ULL,0x98fc615837768b0dULL},
    {"data/tacz/index/ammo/50bmg.json",115ULL,0x79d8ca403c8519ceULL},
    {"data/tacz/index/ammo/545x39.json",130ULL,0xbe1440564ecc9ea0ULL},
    {"data/tacz/index/ammo/556x45.json",117ULL,0xbe61f620dfb7a9adULL},
    {"data/tacz/index/ammo/57x28.json",115ULL,0x90edfcdc9bcc617cULL},
    {"data/tacz/index/ammo/58x42.json",115ULL,0x81ed6cd72a0711f3ULL},
    {"data/tacz/index/ammo/68x51fury.json",123ULL,0xfa63999ffe15cc2eULL},
    {"data/tacz/index/ammo/762x25.json",117ULL,0x16f2d0c8f9d231c3ULL},
    {"data/tacz/index/ammo/762x39.json",130ULL,0x6babaf50fd142724ULL},
    {"data/tacz/index/ammo/762x54.json",117ULL,0x10babcf59e3ad432ULL},
    {"data/tacz/index/ammo/792x57.json",113ULL,0x875d242216f1910fULL},
    {"data/tacz/index/ammo/9mm.json",111ULL,0x47732251af7274c1ULL},
    {"data/tacz/index/ammo/rpg_rocket.json",118ULL,0x920b166f9c0919f7ULL},
    {"data/tacz/index/guns/aa12.json",172ULL,0xd1406040b95abdb6ULL},
    {"data/tacz/index/guns/ai_awp.json",179ULL,0x9d6c6a2deabf4a1aULL},
    {"data/tacz/index/guns/ak12.json",185ULL,0xdd472d6543dcaca5ULL},
    {"data/tacz/index/guns/ak47.json",634ULL,0x437de59145dfa226ULL},
    {"data/tacz/index/guns/ak74m.json",189ULL,0x3fad2c439fdb2415ULL},
    {"data/tacz/index/guns/aug.json",167ULL,0x5b75bb99fa4fc87fULL},
    {"data/tacz/index/guns/b93r.json",171ULL,0x12b8b2a7173765acULL},
    {"data/tacz/index/guns/cz75.json",171ULL,0x35ca385e5445e4d4ULL},
    {"data/tacz/index/guns/db_long.json",170ULL,0x206eddef25442b0fULL},
    {"data/tacz/index/guns/db_short.json",174ULL,0x7fbafd1f20817e3dULL},
    {"data/tacz/index/guns/deagle.json",179ULL,0x1c8a34695b8c1a21ULL},
    {"data/tacz/index/guns/deagle_golden.json",207ULL,0x9f02f627325396b9ULL},
    {"data/tacz/index/guns/fn_evolys.json",187ULL,0x803fda182956fa66ULL},
    {"data/tacz/index/guns/fn_fal.json",641ULL,0x2b7f43a61cd6bd23ULL},
    {"data/tacz/index/guns/g36k.json",171ULL,0x683d14b6ca8d65dbULL},
    {"data/tacz/index/guns/glock_17.json",187ULL,0xb1b3b5f746b0cbfeULL},
    {"data/tacz/index/guns/hcar.json",173ULL,0xe8e71b79521b64cdULL},
    {"data/tacz/index/guns/hk416d.json",178ULL,0x3c1f475532a50e61ULL},
    {"data/tacz/index/guns/hk_g3.json",174ULL,0x6cbf2d1ef5755489ULL},
    {"data/tacz/index/guns/hk_mk23.json",184ULL,0xcfeb9472c741b676ULL},
    {"data/tacz/index/guns/hk_mp5a5.json",184ULL,0x94d47b8058f16be2ULL},
    {"data/tacz/index/guns/hk_mp7a1.json",184ULL,0xa44a08a7121e6a01ULL},
    {"data/tacz/index/guns/hm50b.json",175ULL,0xd46f2faab5d83431ULL},
    {"data/tacz/index/guns/kar98.json",175ULL,0x803da4513662ce53ULL},
    {"data/tacz/index/guns/lonetrail.json",192ULL,0x26e0e2cdc02bac41ULL},
    {"data/tacz/index/guns/m1014.json",224ULL,0xf1dabca8f1bffb57ULL},
    {"data/tacz/index/guns/m107.json",171ULL,0xd4a62a15080da023ULL},
    {"data/tacz/index/guns/m16a1.json",174ULL,0x60a4c3102b78a933ULL},
    {"data/tacz/index/guns/m16a4.json",174ULL,0xc0c95d04f65c8e40ULL},
    {"data/tacz/index/guns/m1866.json",175ULL,0xfca4408b97584cf5ULL},
    {"data/tacz/index/guns/m1897.json",224ULL,0xea2c6f8df4558c41ULL},
    {"data/tacz/index/guns/m1911.json",175ULL,0xef3f1a93497e5aa7ULL},
    {"data/tacz/index/guns/m249.json",167ULL,0xdea5e4f7fbd71501ULL},
    {"data/tacz/index/guns/m320.json",154ULL,0x6a53b5743c2feaacULL},
    {"data/tacz/index/guns/m4a1.json",170ULL,0x8812d19fc13cbf02ULL},
    {"data/tacz/index/guns/m700.json",171ULL,0xe35cebcff04d9d28ULL},
    {"data/tacz/index/guns/m870.json",220ULL,0xdfaa7328768b69cfULL},
    {"data/tacz/index/guns/m95.json",167ULL,0xb800f8f9911d0c7fULL},
    {"data/tacz/index/guns/m9a4.json",172ULL,0x4f06a93519251f2eULL},
    {"data/tacz/index/guns/mcx_spear_lt.json",203ULL,0x028e08611833771eULL},
    {"data/tacz/index/guns/minigun.json",641ULL,0x99e931050b5dd199ULL},
    {"data/tacz/index/guns/mk14.json",169ULL,0x2e4d652a72ecb279ULL},
    {"data/tacz/index/guns/mk18.json",173ULL,0x878f64fbcb784762ULL},
    {"data/tacz/index/guns/mrad.json",171ULL,0x1d4d350505eadd53ULL},
    {"data/tacz/index/guns/p320.json",171ULL,0x366dce08b9e80a6aULL},
    {"data/tacz/index/guns/p90.json",164ULL,0x57806b5208e57080ULL},
    {"data/tacz/index/guns/pkm.json",163ULL,0xeba9d3f29fb54c56ULL},
    {"data/tacz/index/guns/qbz_191.json",645ULL,0x37b992df569da303ULL},
    {"data/tacz/index/guns/qbz_95.json",641ULL,0xdcb314f2904a47e4ULL},
    {"data/tacz/index/guns/qr_24.json",175ULL,0x5cb23fca059be62dULL},
    {"data/tacz/index/guns/rhino357.json",188ULL,0xf430ce56a2d6105eULL},
    {"data/tacz/index/guns/rpg7.json",154ULL,0x85d4e632d0b5a70cULL},
    {"data/tacz/index/guns/rpk.json",199ULL,0x38ee58d17528c609ULL},
    {"data/tacz/index/guns/scar_h.json",178ULL,0x65a89034dbefe7bdULL},
    {"data/tacz/index/guns/scar_l.json",178ULL,0x736e2121f573e9a6ULL},
    {"data/tacz/index/guns/scar_mk20.json",190ULL,0x125bfd7631b7047cULL},
    {"data/tacz/index/guns/sks_tactical.json",202ULL,0x3e5708537956184aULL},
    {"data/tacz/index/guns/spas_12.json",220ULL,0xbbb97406878542c5ULL},
    {"data/tacz/index/guns/spr15hb.json",181ULL,0xc225b2fb2812353fULL},
    {"data/tacz/index/guns/springfield1873.json",215ULL,0xf6eb572bac9384acULL},
    {"data/tacz/index/guns/svd.json",167ULL,0x82d2e2663234596eULL},
    {"data/tacz/index/guns/taurus500.json",192ULL,0x2e8206b18f762097ULL},
    {"data/tacz/index/guns/taurus943.json",191ULL,0x0f6535cba90e23a4ULL},
    {"data/tacz/index/guns/tec_9.json",176ULL,0x98799c757f7bfa79ULL},
    {"data/tacz/index/guns/timeless50.json",195ULL,0x3f92f28aa5118367ULL},
    {"data/tacz/index/guns/type_81.json",645ULL,0x29c7703bb9f1c693ULL},
    {"data/tacz/index/guns/ump45.json",172ULL,0xf2ae5f670e1ba921ULL},
    {"data/tacz/index/guns/urgi.json",171ULL,0x7ee31dabc6e3255cULL},
    {"data/tacz/index/guns/uzi.json",164ULL,0xd4fb6706288649c7ULL},
    {"data/tacz/index/guns/vector45.json",184ULL,0x1883bafba1059c40ULL},
    {"gunpack.meta.json",27ULL,0x4227dc7498e1e9d8ULL},
};
// Startup-only verification of the exact supplied default pack. Reject other packs/overrides
// rather than create unknown items. This is not a general-purpose TACZ registry reader.
bool verifyPack(fs::path const& root){
    auto pack=root/"tacz_default_gun";
    if(!fs::is_directory(pack))return false;
    for(auto const& e:fs::directory_iterator(root)){
        if(e.path()==pack)continue;
        auto ext=e.path().extension().string();
        std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
        if(e.is_directory()||ext==".zip"||ext==".jar")return false;
    }
    for(auto const& expected:packFiles){
        auto p=pack/expected.relative;
        if(!fs::is_regular_file(p)||fs::file_size(p)!=expected.size)return false;
        std::ifstream stream(p,std::ios::binary); if(!stream)return false;
        std::uint64_t hash=14695981039346656037ULL,count=0;
        char ch;while(stream.get(ch)){hash^=static_cast<unsigned char>(ch);hash*=1099511628211ULL;++count;}
        if(count!=expected.size||hash!=expected.hash)return false;
    }
    std::size_t definitions=1, visited=0;
    for(auto const& e:fs::recursive_directory_iterator(pack/"data")){
        if(++visited>10000)return false;
        if(!e.is_regular_file()||e.path().extension()!=".json")continue;
        auto path=e.path().lexically_relative(pack).generic_string();
        if(path.find("/index/guns/")!=std::string::npos||path.find("/index/ammo/")!=std::string::npos||path.find("/data/guns/")!=std::string::npos)++definitions;
    }
    return definitions==std::size(packFiles);
}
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
    if(result.outcome!=Outcome::Ready){if(logSample())self->getLogger().info("[loot-write] no reward table={} free={} marker={}",table,free,marker);return;}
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
    for(std::size_t i=0;i<result.rewards.size();++i){
        auto stack=makeCandidate(result.rewards[i]);
        if(!stack){fault=true;self->getLogger().error("[loot-write] native item construction failed id={}; writer disabled",result.rewards[i].id);return;}
        auto slot=freeSlots[i];proposed[slot]=std::move(*stack);touched[slot]=true;
    }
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
    if(insideFill||fault.load()||!prepared||!self||!(chestTable(table)||std::find(customTables.begin(),customTables.end(),table)!=customTables.end())){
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
            if(!verifyPack(mod->getModDir()/"gunpacks")){self->getLogger().warn("[loot-write] default gunpack verification failed; inactive (dev.3 only supports the supplied unmodified default pack)");return true;}
            prepared=std::make_unique<Prepared>(defaultRegistry());
            if(!prepared->valid||!prepared->starterReady){prepared.reset();self->getLogger().error("[loot-write] invalid embedded registry; inactive");return true;}
            taczMod=mod;
            auto config=self->getModDir()/"CUSTOM-CHEST-TABLES.txt";
            if(fs::is_regular_file(config)&&fs::file_size(config)<=65536){
                std::ifstream input(config);std::string line;
                while(customTables.size()<128&&std::getline(input,line)){
                    if(!line.empty()&&line.back()=='\r')line.pop_back();
                    if(validLootPath(line)&&std::find(customTables.begin(),customTables.end(),line)==customTables.end())customTables.push_back(line);
                }
            }
            if(fs::is_regular_file(self->getModDir()/"TEST-GUARANTEED-REGULAR.txt"))settings.gunChance=100;
            hooked=LootFillProbe::hook()==0;
            self->getLogger().info("TACZ Loot Integration 1.0.0-dev.3: EXPERIMENTAL writer hook={} guns={} ammo={} regular gun%={} ammo%=100 full-stack=true matching=true custom-tables={}",hooked,prepared->guns.size(),prepared->ammo.size(),settings.gunChance,customTables.size());
            return hooked;
        }catch(std::exception const& e){prepared.reset();self->getLogger().error("[loot-write] startup check failed: {}; inactive",e.what());return true;}
    }
    bool disable(){fault=true;if(hooked){LootFillProbe::unhook();hooked=false;}return true;}
    bool unload(){if(hooked)return false;prepared.reset();customTables.clear();taczMod.reset();self=nullptr;return true;}
};
} // namespace tli
LL_REGISTER_MOD(tli::Probe,tli::Probe::instance());
