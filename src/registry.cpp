#include "registry.hpp"
#include <nlohmann/json.hpp>
#include <minizip/unzip.h>
#include <fstream>
#include <map>
#include <set>
#include <limits>
#include <stdexcept>
#include <cctype>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace tli {
namespace {
namespace fs=std::filesystem;
using J=nlohmann::json;
constexpr std::size_t MaxJson=2*1024*1024;
std::string utf8(fs::path const& p){auto x=p.generic_u8string();return {x.begin(),x.end()};}
std::string lower(std::string s){for(auto& c:s)c=char(std::tolower(static_cast<unsigned char>(c)));return s;}
std::string readFile(fs::path const& p){
    auto n=fs::file_size(p);if(n>MaxJson)throw std::runtime_error("metadata too large");
    std::ifstream f(p,std::ios::binary);std::string s(static_cast<std::size_t>(n),'\0');
    if(!f||!f.read(s.data(),static_cast<std::streamsize>(n)))throw std::runtime_error("cannot read metadata");
    return s;
}
J parse(std::string const& s){auto j=J::parse(s,nullptr,true,true);if(!j.is_object())throw std::runtime_error("expected JSON object");return j;}
std::string rid(std::string s){
    if(s.empty())throw std::runtime_error("empty resource ID");
    if(s.find(':')==std::string::npos)s="minecraft:"+s;
    auto p=s.find(':');if(!p||p+1>=s.size())throw std::runtime_error("empty resource ID");
    for(std::size_t i=0;i<s.size();++i){char c=s[i];if(i==p)continue;if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='.'||c=='-'||(i>p&&c=='/')))throw std::runtime_error("invalid resource ID");}
    return s;
}
using Texts=std::map<std::string,std::string>;
constexpr std::array<std::string_view,5> dirs={"index/guns/","index/ammo/","data/guns/","index/attachments/","data/attachments/"};
struct Key{int kind;std::string id;};
std::optional<Key> key(std::string_view path){
    if(!path.starts_with("data/")||!path.ends_with(".json"))return {};
    path.remove_prefix(5);auto slash=path.find('/');if(slash==std::string_view::npos)return {};
    auto ns=path.substr(0,slash);path.remove_prefix(slash+1);
    for(int i=0;i<int(dirs.size());++i)if(path.starts_with(dirs[i])){
        auto name=path.substr(dirs[i].size());name.remove_suffix(5);
        try{return Key{i,rid(std::string(ns)+":"+std::string(name))};}catch(...){return {};}
    }return {};
}
struct Zip { unzFile z; explicit Zip(fs::path const& p):z(unzOpen64(p.string().c_str())){if(!z)throw std::runtime_error("cannot open ZIP (path/format)");} ~Zip(){unzClose(z);} Zip(Zip const&)=delete; };
std::string readEntry(unzFile z,unz_file_info64 const& info){
    if(info.uncompressed_size>MaxJson||(info.flag&1)||(info.compression_method!=0&&info.compression_method!=8))throw std::runtime_error("unsupported ZIP metadata entry");
    if(unzOpenCurrentFile(z)!=UNZ_OK)throw std::runtime_error("cannot open entry");
    struct Guard{unzFile z;bool open=true;~Guard(){if(open)unzCloseCurrentFile(z);}} guard{z};
    std::string s(static_cast<std::size_t>(info.uncompressed_size),'\0');std::size_t pos=0;
    while(pos<s.size()){int n=unzReadCurrentFile(z,s.data()+pos,static_cast<unsigned>(s.size()-pos));if(n<=0)throw std::runtime_error("short ZIP entry");pos+=static_cast<std::size_t>(n);}
    char extra;if(unzReadCurrentFile(z,&extra,1)!=0)throw std::runtime_error("ZIP size mismatch");
    auto rc=unzCloseCurrentFile(z);guard.open=false;if(rc!=UNZ_OK)throw std::runtime_error("ZIP CRC error");return s;
}
Texts packFiles(fs::path const& p,Log const& warn){
    Texts out;
    if(fs::is_directory(p)){
        if(!fs::is_regular_file(p/"gunpack.meta.json"))return {};
        out.emplace("gunpack.meta.json",readFile(p/"gunpack.meta.json"));
        auto data=p/"data";if(fs::is_directory(data))for(auto const& entry:fs::recursive_directory_iterator(data,fs::directory_options::skip_permission_denied)){
            if(!entry.is_regular_file()||entry.is_symlink())continue;
            auto rel=utf8(entry.path().lexically_relative(p));if(!key(rel))continue;
            try{out[rel]=readFile(entry.path());}catch(std::exception const& e){out[rel]="";warn(rel+": "+e.what());}
        }
    }else if(fs::is_regular_file(p)&&lower(p.extension().string())==".zip"){
        Zip zip(p);
        for(int rc=unzGoToFirstFile(zip.z);rc!=UNZ_END_OF_LIST_OF_FILE;rc=unzGoToNextFile(zip.z)){
            if(rc!=UNZ_OK)throw std::runtime_error("ZIP directory error");
            unz_file_info64 info{};if(unzGetCurrentFileInfo64(zip.z,&info,nullptr,0,nullptr,0,nullptr,0)!=UNZ_OK)throw std::runtime_error("ZIP info error");
            if(info.size_filename>65535)continue;
            std::string path(static_cast<std::size_t>(info.size_filename)+1,'\0');
            if(unzGetCurrentFileInfo64(zip.z,&info,path.data(),static_cast<unsigned>(path.size()),nullptr,0,nullptr,0)!=UNZ_OK)throw std::runtime_error("ZIP filename error");
            path.resize(static_cast<std::size_t>(info.size_filename));std::replace(path.begin(),path.end(),'\\','/');while(path.starts_with("./"))path.erase(0,2);while(path.starts_with('/'))path.erase(0,1);
            if(path.find('\0')!=std::string::npos||path.find("/../")!=std::string::npos||path.find("/./")!=std::string::npos)continue;
            if(path!="gunpack.meta.json"&&!key(path))continue;
            if(out.contains(path))throw std::runtime_error("duplicate ZIP path: "+path);
            try{out.emplace(path,readEntry(zip.z,info));}catch(std::exception const& e){out.emplace(path,"");warn(path+": "+e.what());}
        }
    }
    return out;
}
struct Def{J j;bool original;};
using Table=std::map<std::string,Def>;
int number(J const& j,char const* k,int fallback){if(!j.contains(k)||j[k].is_null())return fallback;auto const& v=j[k];if(!v.is_number_integer())throw std::runtime_error(std::string("invalid integer ")+k);if(v.is_number_unsigned()){auto n=v.get<unsigned long long>();if(n>static_cast<unsigned long long>(std::numeric_limits<int>::max()))throw std::runtime_error("integer out of range");return int(n);}auto n=v.get<long long>();if(n<std::numeric_limits<int>::min()||n>std::numeric_limits<int>::max())throw std::runtime_error("integer out of range");return int(n);}
std::string str(J const& j,char const* k,std::string fallback={}){if(!j.contains(k)||j[k].is_null())return fallback;return j[k].get<std::string>();}
void fields(J const& j,std::initializer_list<char const*> keys){for(auto k:keys)if(j.contains(k)&&!j[k].is_null()&&!j[k].is_string())throw std::runtime_error(std::string("invalid field ")+k);}
std::string mode(std::string const& s){if(s=="auto")return "AUTO";if(s=="semi")return "SEMI";if(s=="burst")return "BURST";throw std::runtime_error("unknown fire mode");}
}
Discovery discover(fs::path const& root,bool additional,Log const& warn){
    Discovery d;std::array<Table,5> tables;
    // Keep filesystem delegate order, as used by upstream 1.2.0-beta.1.
    for(auto const& entry:fs::directory_iterator(root)){
        auto p=entry.path();bool original=p.filename()=="tacz_default_gun"&&entry.is_directory();
        try{
            auto files=packFiles(p,warn);auto m=files.find("gunpack.meta.json");if(m==files.end())continue;
            auto meta=parse(m->second);fields(meta,{"namespace"});if(meta.contains("dependencies")&&!meta["dependencies"].is_null()){if(!meta["dependencies"].is_object())throw std::runtime_error("invalid dependencies");for(auto const& v:meta["dependencies"])if(!v.is_string())throw std::runtime_error("invalid dependency version");}
            ++d.packs;
            for(auto const& [path,bytes]:files){auto k=key(path);if(!k)continue;
                // A later malformed definition still shadows the earlier entry; never fall back to a stale definition.
                tables[k->kind].erase(k->id);
                try{tables[k->kind].emplace(k->id,Def{parse(bytes),original});}catch(std::exception const& e){++d.skipped;warn(k->id+" ("+path+"): "+e.what());}
            }
        }catch(std::exception const& e){++d.skipped;warn(utf8(p.filename())+": "+e.what());}
    }
    std::map<std::string,bool> ammoOrigins;
    for(auto const& [id,def]:tables[1])try{
        fields(def.j,{"name","display","tooltip"});if(!str(def.j,"display").empty())(void)rid(str(def.j,"display"));(void)number(def.j,"sort",0);
        auto n=number(def.j,"stack_size",0);int limit=n<=0?64:std::min(n,64);
        if(additional||def.original){d.registry.ammo.push_back({id,limit});ammoOrigins[id]=def.original;}
    }catch(std::exception const& e){++d.skipped;warn(id+": "+e.what());}
    std::set<std::string> attachments;
    for(auto const& [id,def]:tables[3])try{
        auto t=str(def.j,"type"), data=rid(str(def.j,"data"));
        if((t=="scope"||t=="muzzle"||t=="stock"||t=="grip"||t=="laser"||t=="extended_mag"||t=="NONE")&&tables[4].contains(data))attachments.insert(id);
    }catch(...){ }
    for(auto const& [id,def]:tables[0])try{
        auto const& j=def.j;fields(j,{"name","tooltip","type","display","data","item_type"});
        if(!str(j,"display").empty())(void)rid(str(j,"display"));(void)number(j,"sort",0);
        if(str(j,"type").find_first_not_of(" \t\r\n")==std::string::npos)throw std::runtime_error("missing gun type");
        if(str(j,"item_type","modern_kinetic")!="modern_kinetic")throw std::runtime_error("unsupported item type");
        auto it=tables[2].find(rid(str(j,"data")));if(it==tables[2].end())throw std::runtime_error("missing gun data");auto const& data=it->second.j;
        auto a=rid(str(data,"ammo"));if(!ammoOrigins.contains(a))throw std::runtime_error("missing or excluded ammunition");
        bool original=def.original&&it->second.original&&ammoOrigins.at(a);
        if(!additional&&!original)continue;
        if(number(data,"ammo_amount",30)<1||number(data,"rpm",300)<1)throw std::runtime_error("invalid basic gun data");
        auto bolt=str(data,"bolt","open_bolt");if(bolt!="open_bolt"&&bolt!="closed_bolt"&&bolt!="manual_action")throw std::runtime_error("invalid bolt");
        if(data.contains("reload")&&!data["reload"].is_null()){if(!data["reload"].is_object())throw std::runtime_error("invalid reload object");auto feed=str(data["reload"],"type","magazine");if(feed!="magazine"&&feed!="manual"&&feed!="fuel"&&feed!="inventory")throw std::runtime_error("invalid reload");}
        if(data.contains("extended_mag_ammo_amount")&&!data["extended_mag_ammo_amount"].is_null()&&(!data["extended_mag_ammo_amount"].is_array()||data["extended_mag_ammo_amount"].size()<3))throw std::runtime_error("invalid extended mag");
        if(data.contains("recoil")&&!data["recoil"].is_null()){
            auto const& recoil=data["recoil"];if(!recoil.is_object())throw std::runtime_error("invalid recoil");
            for(auto axis:{"pitch","yaw"})if(recoil.contains(axis)&&!recoil[axis].is_null()){
                if(!recoil[axis].is_array())throw std::runtime_error("invalid recoil frames");
                for(auto const& frame:recoil[axis]){auto const& v=frame.at("value");if(!v.is_array()||v.size()!=2||!v[0].is_number()||!v[1].is_number()||v[0].get<double>()>v[1].get<double>()||frame.value("time",0.0)<0)throw std::runtime_error("invalid recoil frame");}
            }
        }
        auto const& modes=data.at("fire_mode");if(!modes.is_array()||modes.empty())throw std::runtime_error("no fire mode");for(auto const& v:modes)(void)mode(v.get<std::string>());
        Gun g{id,a,mode(modes.at(0).get<std::string>()),data.contains("heat")&&data["heat"].is_object()};g.starterAllowed=original;
        if(data.contains("builtin_attachments")&&!data["builtin_attachments"].is_null()){
            auto const& built=data["builtin_attachments"];if(!built.is_object())throw std::runtime_error("invalid built-in attachment map");
            for(auto const& [slot,spec]:built.items()){
                auto name=lower(slot);if(name!="scope"&&name!="muzzle"&&name!="stock"&&name!="grip"&&name!="laser"&&name!="extended_mag")continue;
                if(!spec.is_object()){
                    if(spec.is_null())continue;
                    if(spec.is_string()){(void)rid(spec.get<std::string>());continue;}
                    if(spec.is_array()){for(auto const& v:spec)(void)rid(v.get<std::string>());continue;}
                    throw std::runtime_error("unsupported built-in attachment spec");
                }
                if(spec.contains("attachments")&&!spec["attachments"].is_null()){
                    auto const& x=spec["attachments"];if(x.is_string())(void)rid(x.get<std::string>());else if(x.is_array()){for(auto const& v:x)(void)rid(v.get<std::string>());}else throw std::runtime_error("invalid attachments list");
                }
                if(!str(spec,"display_attachment").empty())(void)rid(str(spec,"display_attachment"));
                auto defId=str(spec,"default_attached",str(spec,"default"));if(defId.empty())continue;
                auto attachment=rid(defId);if(!attachments.contains(attachment))throw std::runtime_error("missing default attachment "+attachment);
                for(auto& c:name)c=char(std::toupper(static_cast<unsigned char>(c)));g.builtins.emplace_back("Attachment"+name,attachment);
            }
        }
        d.registry.guns.push_back(std::move(g));
    }catch(std::exception const& e){++d.skipped;warn(id+": "+e.what());}
    return d;
}
namespace {
J defaults(){return {{"gun_spawn_chance",1.0},{"ammo_spawn_chance",100.0},{"guaranteed_starter_pistol",true},{"include_additional_gunpacks",true},{"vanilla_chest_loot",true},{"custom_addon_chest_loot",true},{"debug_logging",false},{"restore_defaults_on_restart",false}};}
void atomicWrite(fs::path const& path,J const& j){
    fs::create_directories(path.parent_path());auto tmp=path;tmp+=".tmp";
    {std::ofstream f(tmp,std::ios::binary|std::ios::trunc);f<<j.dump(2)<<'\n';f.close();if(!f)throw std::runtime_error("cannot write config");}
#ifdef _WIN32
    if(!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("cannot atomically replace config");
#else
    fs::rename(tmp,path);
#endif
}
}
Config readConfig(fs::path const& mod,Log const& warn){
    Config c;auto path=mod/"config"/"config.json";
    try{
        if(!fs::exists(path))atomicWrite(path,defaults());
        auto j=parse(readFile(path));
        if(j.contains("restore_defaults_on_restart")&&j["restore_defaults_on_restart"].is_boolean()&&j["restore_defaults_on_restart"].get<bool>()){
            atomicWrite(path,defaults());return c;
        }
        auto prob=[&](char const* k,double def){if(!j.contains(k))return def;if(!j[k].is_number()){warn(std::string("invalid config ")+k);return def;}auto n=j[k].get<double>();if(!std::isfinite(n)){warn(std::string("non-finite config ")+k);return def;}if(n<0||n>100)warn(std::string("clamped config ")+k);return std::clamp(n,0.,100.);};
        auto flag=[&](char const* k,bool def){if(!j.contains(k))return def;if(!j[k].is_boolean()){warn(std::string("invalid config ")+k);return def;}return j[k].get<bool>();};
        c.loot.gunChance=prob("gun_spawn_chance",1);c.loot.ammoChance=prob("ammo_spawn_chance",100);c.loot.starter=flag("guaranteed_starter_pistol",true);c.additional=flag("include_additional_gunpacks",true);c.vanilla=flag("vanilla_chest_loot",true);c.custom=flag("custom_addon_chest_loot",true);c.debug=flag("debug_logging",false);
    }catch(std::exception const& e){warn(std::string("config not loaded; defaults used; existing file retained: ")+e.what());}
    return c;
}
}
